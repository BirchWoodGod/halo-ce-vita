/*
H3_LEVEL.C

A Halo 3 level made in memory as it loads (h3_level.h: no level file), from
the player's MCC Halo 3 map read by h3_cache.c.

What is read, and how (the layouts read against the owner's zanzibar.map;
field names from Assembly's Halo3MCC plugins, read as a reference):
- the structure BSP (sbsp): collision materials at 0x28 (0x18 each: a
  render method first), each collision leaf's cluster at 0x34 (a byte
  each), world bounds at 0x40, cluster portals at 0x7C (0x28 each: back and
  front cluster, plane, centroid, radius, flags at 0x18, vertices at 0x1C),
  clusters at 0xC4 (0x118 each: bounds first, portals at 0x3C, mesh at
  0xD8), materials at 0xD0 (0x24 each: a render method first), the
  instanced geometry's instances at 0x1C0 (0x78 each: scale, forward,
  left, up, position, definition at 0x34, name at 0x54), and the resource
  of its collision (0x38C);
- that resource's control: its root's first block the collision BSPs (the
  first one the level's), its third the instanced geometry definitions
  (0xC4 each: checksum, bounding sphere, then their collision BSP at 0x14);
  a collision BSP is eight blocks (3D nodes of 8 bytes, planes 16, leaves 8,
  2D references 4, 2D nodes 16, surfaces 12, edges 12, vertices 16), its
  elements in the resource's page: Halo 2's layout (h2_level.c) but for its
  8-byte leaves and 12-byte surfaces;
- the lightmap BSP (Lbsp): its lightprobe texture (0xE0, a 1024 x 1024
  array of DXT5 slices: the first the light's colour) and its intensity
  (0xF0: the first slice its brightness), the per-vertex lighting (0x100,
  0x10 each: the vertex buffer at 0xC, five words a vertex, the first the
  light's colour), each instance's (0x118, 8 each: the per-vertex block at
  2), the meshes (0x134, 0x4C each: parts at 0 - 0x10 each: material,
  index start and count, type, flags -, vertex buffers at 0x18, index
  buffer at 0x28), their compression (0x140, 0x2C each: the bounds of the
  16-bit positions and texture coordinates) and the geometry's resource
  (0x1AC): vertex buffers (count, declaration, stride, size, data at 0x14)
  and index buffers (type: 3 lists, 5 strips; size; data at 0x10). The
  clusters' meshes are of declaration 1 (floats: position, texture
  coordinates), the instanced geometry's of declaration 2 (16-bit fractions
  of the mesh's bounds, texture coordinates at 8), their lightmap
  coordinates (the clusters') two 16-bit fractions of the lightprobe
  texture;
- render methods: their postprocess definition (0x28, 0x8C each: the
  template at 0, textures at 0x10 - 0x1C each: the bitmap at 0, the
  transform's float constant at 0x16 -, float constants at 0x1C, the blend
  mode at 0x68); the template's (rmt2) texture names at 0x6C (string ids)
  say which is which (base_map, detail_map, alpha_test_map ...);
- bitmaps: their images at 0x60 (0x30 each: width, height, depth, type,
  format, flags, mipmap count at 0x14), their resources at 0x8C: the
  control's sizes of the required (0) and optional (0x14) data, the top mip
  in the optional page when there is one, the others in the required one;
- models (mode): nodes at 0x30, materials at 0x48, meshes at 0x68,
  compression at 0x74, the geometry's resource at 0xE0.

The lighting is baked as this engine's lightmaps, no more (the owner's
rule: Halo CE's lightmap pass on the Vita): the lightprobe texture's colour
slice times its intensity for the clusters, each instance's per-vertex
lighting averaged into a small patch of its own, the rest neutral.
*/


/* ---------- headers */

#include "cseries.h"
#include "cseries_windows.h"
#include "h3_level.h"
#include "h3_cache.h"
#include "h3_x360.h"
#include "h2_level.h"
#include "h3_sandbox.h"
#include "h3_forge.h"
#include "h3_frame.h"
#include "h3_object_light.h"
#include "h3_equipment.h"
#include "h3_water.h"
#include "h3_animation.h"
#include "h3_campaign.h"
#include "h2_animation.h"
#include "h2_biped.h"
#include "h2_lighting.h"
#include "h2_materials.h"
#include "scene_pack.h"
#include "tag_schema.h"
#include "cache/physical_memory_map.h"

#include "tag_relocate.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#undef malloc
#undef free
#undef realloc
#undef calloc

/* (h3up: the Vita tier - what a Halo 3 level's make allocates is the
builder's own heap's, user RAM outside newlib's 48 MB C heap, as Halo 2's
make's: h2_build_heap.h; the desktop's PC tier as before) */
#define H2_BUILD_HEAP_WRAP
#include "h2_build_heap.h"

#define H3_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
unsigned long long vita_host_time_us(void);
void tag_validate_pack_allow_globals(boolean allowed);

/* ---------- constants */

/* Halo 3: ODST (desktop). An MCC ODST map is read by this same reader: its
header, tag index, zone and play tags are Halo 3's. What differs, read
against the ODST kit's own tag layouts (the layout strings its tag files
carry - a private reference, as the Halo 3 kit's are) and checked against
the maps:
- the structure BSP has one surface block where MCC Halo 3 has two ("large
  structure surfaces" alone): every field from the cluster portals on lies
  12 bytes lower (portals 0x70, clusters 0xB8, materials 0xC4, instances
  0x1B4, decorator sets 0x1C0, the resource 0x380);
- its resource's level collision is the LARGE collision BSP, the root's
  second block (the first is empty): h3_collision_large_sizes.
An ODST map is known by its tag groups (achievements, 'achi'; AI globals,
'aigl': Halo 3 has neither). HALO_H3_ODST=0: read as Halo 3 (the level
refused, as before) */
static boolean h3_odst;
/* (an Xbox 360 map, h3_x360.h: its resources' page data big-endian, swapped
as it arrives) */
static boolean h3_x360;
/* (the lightprobe texture's side: 1024 in every Halo 3 map; ODST's levels
have smaller ones - Kikowani Station's first structure BSP's is 768 -, which
read as 1024 came out as bands of rainbow colors. The side is the bitmap
tag's own; HALO_H3_LIGHTPROBE_SIZE_FIXED=1: 1024 whatever the tag says) */
static long h3_lightprobe_size = 1024;
/* (a 360 map's "fake lightmap" - the main menu's: its lightprobe textures
16 x 16, each slice a tiled texture padded to its tile - its side, else 0:
read and spread over a standard texture, lightprobe_small_spread) */
static long h3_lightprobe_small_side;
#define H3_LIGHTPROBE_SIZE h3_lightprobe_size
#define LIGHTPROBE_KEPT h3_lightprobe_size

#define H3_SBSP_FIELD(h3) ((unsigned long)(h3) - (h3_odst ? 0xC : 0))
#define H3_SBSP_CLUSTER_PORTALS H3_SBSP_FIELD(0x7C)
#define H3_SBSP_CLUSTERS H3_SBSP_FIELD(0xC4)
#define H3_SBSP_MATERIALS H3_SBSP_FIELD(0xD0)
#define H3_SBSP_INSTANCES H3_SBSP_FIELD(0x1C0)
#define H3_SBSP_DECORATOR_SETS H3_SBSP_FIELD(0x1CC)
#define H3_SBSP_DECORATOR_MESHES H3_SBSP_FIELD(0x1DC)
#define H3_SBSP_DECORATOR_COMPRESSION H3_SBSP_FIELD(0x1E8)
#define H3_SBSP_DECORATOR_RESOURCE H3_SBSP_FIELD(0x254)
#define H3_SBSP_COLLISION_RESOURCE H3_SBSP_FIELD(0x38C)
/* (an instanced geometry definition: ODST's 0xB8 bytes - the kit's
structure_bsp_instanced_geometry_definition_block -, MCC Halo 3's 0xC4;
the same through the collision BSP at 0x14) */
/* (an Xbox 360 map's are ODST's size, 0xB8, and its structure BSP
resource's root two blocks: the collision BSPs, the definitions) */
#define H3_DEFINITION_SIZE ((h3_odst || h3_x360) ? 0xB8UL : 0xC4UL)
#define H3_DEFINITIONS_FIELD (h3_x360 ? 0xCUL : 0x18UL)

/* (a scenario root field: ODST's scenario has blocks Halo 3's has not - its
PDA definitions and campaign players before the skies, ARG devices before
the controls, squad patrols before the character palette -: an MCC Halo 3
offset from the skies on lies 0x1C higher, from the controls on 0x34, from
the character palette on 0x40. Read against both games' maps block by block
(the palettes' groups, the element sizes); a player starting location is
0x1C bytes, the insertion point it belongs to at 0x14) */
#define H3_SCNR(h3) ((unsigned long)(h3) + (!h3_odst || (h3) < 0x34 ? 0 : (h3) < 0x168 ? 0x1C : (h3) < 0x39C ? 0x34 : 0x40))
#define H3_PLAYER_START_SIZE (h3_odst ? 0x1CUL : 0x18UL)
/* (a render method's postprocess texture: ODST's 0x18 bytes - the bitmap,
its index, the address and filter modes, the extern mode, then the
transform's float constant at 0x15 -, MCC Halo 3's 0x1C with it at 0x16.
Read as Halo 3's, an ODST shader's first texture alone was right: its detail
and bump maps and every terrain material after the blend map were another
texture's bytes) */
#define H3_TEXTURE_SIZE (h3_odst ? 0x18UL : 0x1CUL)
#define H3_TEXTURE_TRANSFORM (h3_odst ? 0x15 : 0x16)

enum
{
	/* the structure BSP (sbsp) */
	H3_SBSP_COLLISION_MATERIALS = 0x28,
	H3_SBSP_LEAF_CLUSTERS = 0x34,
	H3_SBSP_WORLD_BOUNDS = 0x40,
	/* (H3_SBSP_CLUSTER_PORTALS and the fields after it: macros below, ODST's lie 12 bytes lower) */
	H3_COLLISION_MATERIAL_SIZE = 0x18,
	H3_PORTAL_SIZE = 0x28,
	H3_CLUSTER_SIZE = 0x118,
	H3_MATERIAL_SIZE = 0x24,
	H3_INSTANCE_SIZE = 0x78,

	/* the lightmap BSP (Lbsp) */
	H3_LBSP_LIGHTPROBE_TEXTURE = 0xE0,
	H3_LBSP_INTENSITY_TEXTURE = 0xF0,
	H3_LBSP_PER_VERTEX = 0x100,
	H3_LBSP_CLUSTERS = 0x10C,
	H3_LBSP_INSTANCES = 0x118,
	H3_LBSP_MESHES = 0x134,
	H3_LBSP_COMPRESSION = 0x140,
	H3_LBSP_INSTANCE_TEXCOORDS = 0x1A0,
	H3_LBSP_GEOMETRY_RESOURCE = 0x1AC,
	H3_MESH_SIZE = 0x4C,
	H3_PART_SIZE = 0x10,
	H3_COMPRESSION_SIZE = 0x2C,

	/* models (mode) */
	H3_MODE_NODES = 0x30,
	H3_MODE_MATERIALS = 0x48,
	H3_MODE_MESHES = 0x68,
	H3_MODE_COMPRESSION = 0x74,
	H3_MODE_RESOURCE = 0xE0,

	/* the scenario (scnr) */
	H3_SCNR_SKIES = 0x34,
	H3_SCNR_SCENERY = 0xB4,
	H3_SCNR_SCENERY_PALETTE = 0xC0,
	H3_SCNR_VEHICLES = 0xE4,
	H3_SCNR_VEHICLE_PALETTE = 0xF0,
	H3_SCNR_EQUIPMENT = 0xFC,
	H3_SCNR_EQUIPMENT_PALETTE = 0x108,
	H3_SCNR_WEAPONS = 0x114,
	H3_SCNR_WEAPON_PALETTE = 0x120,
	H3_SCNR_MACHINES = 0x138,
	H3_SCNR_MACHINE_PALETTE = 0x144,
	H3_SCNR_PLAYER_STARTS = 0x24C,

	/* this engine's (the Xbox cache's) */
	XBOX_TAG_HEADER_SIZE = 0x24,
	XBOX_TAG_INSTANCE_SIZE = 0x20,
	CACHE_HEADER_SIZE = 0x800,
	MAXIMUM_MATERIAL_VERTICES = 32000,
	MAXIMUM_MATERIAL_SURFACES = 20000,
	MAXIMUM_SUBCLUSTER_SURFACES = 128,
	LIGHTMAP_ATLAS = 1024,
	COMPRESSED_VERTEX_SIZE = 32,
	COMPRESSED_LIGHTMAP_VERTEX_SIZE = 8,
	MAXIMUM_SHADERS = 1024,
	MAXIMUM_ATLASES = 8,
	MAXIMUM_OBJECT_PALETTE = 100,
	MAXIMUM_PARTS_PER_GEOMETRY = 32,      /* a model geometry's parts, a model's shaders and regions */
	/* the H3 lightprobe atlas, kept at its size: 8 slices (two for each of
	the four spherical harmonics' coefficients), its intensity's 2 */
	H3_LIGHTPROBE_SIZE_STANDARD = 1024,
	H3_LIGHTPROBE_SLICES = 8,
	H3_INTENSITY_SLICES = 2,
	/* the vertices the BSP may hold (the tag cache: about 40 bytes each)
	and its surfaces (this engine's most: the PC tier's 524288 a structure
	BSP, halo_port_capacity.h - the Xbox's 131072 left out 16 to 340
	instances of nine levels, their geometry missing: Longshore's BSP is
	361236 surfaces, 502917 vertices with all of them) */
	DEFAULT_VERTEX_BUDGET = 900000,
	MAXIMUM_BSP_SURFACES = HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE,
	DEFAULT_SURFACE_BUDGET = HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE - 3072,
};

/* ---------- structures */

struct bytes
{
	unsigned char *data;
	unsigned long size;
	unsigned long capacity;
	boolean failed;
	/* (memory not its own - the tag cache the tags are made into: never
	grown past its capacity, never freed) */
	boolean fixed;
};

/* a resource's vertex and index buffers: where they are in its required
page and, once read, their bytes */
struct vertex_buffer
{
	short declaration;
	short stride;
	long count;
	unsigned long offset;
	unsigned long size;
	unsigned char *data;
	float light[3];          /* (per-vertex lighting's) its average */
	boolean light_done;
	float *sh;               /* (per-vertex lighting) each vertex's light: the dominant light's intensity, then the four coefficients, RGB each (15 floats) */
};

struct index_buffer
{
	long type;
	unsigned long offset;
	unsigned long size;
	unsigned char *data;
};

struct geometry
{
	struct h3_resource resource;
	long vertex_buffer_count;
	struct vertex_buffer *vertex_buffers;
	long index_buffer_count;
	struct index_buffer *index_buffers;
	unsigned long meshes;
	long mesh_count;
	unsigned long compression;
	long compression_count;
};

/* a mesh decoded: positions, texture coordinates, packed normal, binormal
and tangent, lightmap coordinates; its triangles as a list; its parts */
/* (a cloud's light over its map: haze_grid's cells a side) */
enum { HAZE_GRID = 64 };
/* (round 12: the main menu's far terrain's and skyline's haze over their maps, haze_cells' cells a side) */
enum { TEXEL_GRID = 256 };

struct section
{
	long vertex_count;
	float *positions;
	float *coordinates;
	unsigned long *packed;
	float *lightmap_coordinates;
	float *colours;              /* (a mesh drawn by its per-vertex colour - a sky's: its vertex buffer of declaration 14, three reals a vertex) NULL none */
	/* (a posed mesh's - section_skin -: each vertex's place before the pose, its four nodes and
	their weights (a rigid mesh's one node, 255): the main menu's characters' idles, played
	on the made model's vertices - h3_menu_characters.c) NULL none */
	float *rest;
	unsigned char *skin_nodes, *skin_weights;
	long index_count;
	unsigned short *indices;
	long part_count;
	struct section_part
	{
		short type;
		short material;
		long first;
		long count;
	} *parts;
};

struct shader
{
	long h3_tag;
	short h3_water;              /* its Halo 3 water (h3_waters') + 1; 0 none */
	long bitmap;                /* base map */
	long detail;                /* primary detail map, or NONE */
	long detail2;               /* secondary detail map, or NONE */
	float base_scale[2];        /* the base map's (baked into the texture coordinates) */
	float detail_scale;
	float detail2_scale;
	/* (round 14: two_detail's second detail, the environment shader's micro detail - biased
	multiply -: its bitmap + 1, 0 none; its scale over the base's) */
	long micro_plus_one;
	float micro_scale;
	unsigned long group;        /* 'senv' or 'schi' */
	boolean alpha_tested;
	boolean water;
	boolean scrolled;
	float slide_period;          /* (a transparent shader's map sliding along u, a turn each this many seconds; 0 none) */
	/* (a transparent shader's second map - the main menu's storm's rings: their detail map (detail, at
	detail_scale) times the base twice over, sliding along u and v a repeat each this many seconds,
	the way their signs say; 0 0: one map) */
	float detail_slide[2];
	boolean detail_added;        /* (the storm's wall: its second map - its self-illumination - added, not multiplied) */
	boolean dome;
	boolean blended;            /* this engine's blended type: base map alpha picks the detail */
	long ripple;                /* (swat) its ripple map, reflection cube */
	long reflection;
	short blend;
	boolean edge_fade;          /* (a halogram) faded edge-on: this engine's framebuffer fade */
	boolean rendered;
	short character_variant;    /* (a main menu lobby character's material, made once for each lobby's characters: 1 the custom games', 2 the campaign's; 0 anything else's) */
	short character_light;      /* (a main menu lobby character's) 1 the custom games lobby's light cube, 2 the campaign's and the appearance screen's; 0 none */
	/* (a main menu lobby character's material lit per pixel, h3_menu_characters.c's pass: its
	change colour map (red the primary colour's, green the secondary's, blue the detail's - a
	four_change_color albedo's), NONE none or dyed already; its material model's values) */
	boolean pixel_lit;
	boolean pixel_decal;        /* (the emblem's mesh: a model shader's alpha blended decal, drawn by the pass) */
	long change_map;
	float pixel_values[12];     /* (8..10 its specular tint, 11 its diffuse coefficient) */      /* (4..7: its fresnel colour and albedo blend - the highlight's tint) */ /* specular coefficient (its analytical share), roughness, flags (1 a bump map, 2 change colours, 4 the third and fourth colours too), its environment's share */
	char path[256];
	/* (Halo 3's material on this engine's environment shader: the Halo 2
	extension's passes - h2_materials.h) */
	long bump;                  /* its bump map (mode 7: this engine's P8 bump), NONE none */
	float bump_scale[2];        /* over the base map's */
	float detail_aspect;        /* the primary detail's v scale over its u scale (1 the same) */
	unsigned long specular_color;   /* X8R8G8B8, 0 none: its cook-torrance's analytical highlight */
	unsigned char lightmap_type;    /* _h2_lightmap_type_*: its highlight's curve */
	long terrain_bumps[4];      /* (a terrain) its materials' bump maps: the most used one's its bump */
	/* (h3/glow) an opaque material's self-illumination as this engine's
	environment shader has it: light in the lightmap pass, its map's red
	(and green) times a colour */
	boolean has_illum;
	long illum;
	float illum_scale;          /* over the base map's */
	float illum_colours[2][3];  /* the map's red's, green's */
	float terrain_bump_scales[4][2];
};

struct bitmap
{
	long h3_tag;
	char path[256];
	unsigned short width, height, mipmaps, format;
	long page;
	unsigned long offset, size;  /* the pixels wanted in the page */
	unsigned long file_offset;   /* in the cache file */
	unsigned long file_size;
	unsigned short tint;         /* (water's) its colours this one, R5G6B5; 0 none */
	unsigned char alpha;         /* (water's) its alpha this one; 0 its own */
	boolean written;
	boolean convert;             /* made again: decoded, resized, encoded */
	boolean x360_tiled;          /* (an Xbox 360 map's: its top level as the 360 tiles it, h3_x360.h) */
	boolean x360_linear;         /* (and stored linear, not tiled) */
	boolean generated;           /* made here (the sky's gradient) */
	short mode;                  /* 0 as it is; 1 a detail (grey, its mean a half); 2 read and kept, not written */
	unsigned long tint_key;      /* (h3/light-1) 0 none; its material's tint (bitmap_tint_wanted): a map a tint */
	boolean premultiplied;       /* its colour made times its alpha (light x alpha: the drawn colour x its square root), drawn added */
	float material_tint[3];      /* its albedo color times its diffuse coefficient (linear light) */
	float material_add;          /* (h3/env) linear light added to its texels: its environment map's share, as the light */
	boolean add_by_alpha;        /* (h3/env) the add times the texel's alpha (a specular mask from the base's alpha) */
	unsigned char *kept;         /* (mode 2) its RGBA at its made size */
	float mean[4];               /* its texels' mean colour and lightness (made ones) */
	boolean composite;           /* a terrain's base map made of its materials (bitmap_composite_write) */
	long sources[6];             /* (composite) its overlay, blend map, materials' textures */
	long scale_source;           /* (mode 3) the detail whose mean lightness scales it */
	long scale_source2_plus_one; /* (mode 3, round 14) two_detail's second detail + 1 (0 none): its mean too, times 4.59 */
	short type;                  /* 0 2D, 2 a cube (the water's reflection) */
	boolean swizzled;            /* its pixels swizzled already */
	short generated_kind;        /* (generated) 0 the sky's gradient, 1 the water's reflection cube, 2 a flat colour, 3/4 the water's slopes and cube, 5 a halogram's glow */
	float source_scales[4];
	long detail_sources[4];
	boolean needs_alpha;         /* a shader of it draws its alpha (alpha tested, transparent, water, blended) */
	short force_alpha;           /* its alpha made this (0: its own): water made a colour */
	boolean keep;                /* (mode 1) its pixels kept too, for a terrain's composite */
	boolean additive;            /* a sky's additive cloud: its colour times its alpha, dimmed */
	boolean white;               /* a cloud's mask: its colour made a cloud's white, its alpha kept */
	boolean sprite;              /* a detail object collection's: its sequence a sprite of all of it */      /* (composite, no overlay) its materials' own detail maps: their mean colours only */
	short shader;
	unsigned short made_width, made_height;
	unsigned char curve;         /* its image's curve (0x15): 0 unknown, 1 xRGB, 2 gamma 2, 3 linear, 5 sRGB */
	boolean not_colour;          /* (a terrain's blend map) weights, not colours: no curve */
	boolean product;             /* a render method's albedo made one map (bitmap_product_write): sources base, detail, detail 2; source_scales their scales over the base's; product_option its albedo option */
	short product_option;
	float channel_tints[2][3];   /* (product option 103, 3-channel self-illumination: channels b and c; a in product_tint) */
	boolean character_own_colours; /* (product option 110) dyed in its object's own change colours, not the player's */
	short armor;                 /* (product option 110, the player's: its h3_menu_armors record + 1) */
	short flash;                 /* (product option 103 on the main menu: its h3_menu_flashes record + 1 - made again as it flashes) */
	float product_tint[3];       /* (product options 100, 101: a halogram's self-illumination) its colour times its intensity */
	float product_light[3];      /* (the main menu's storm: a blended albedo product made in this light; 0 0 0: as it is) */
	boolean sky_illum;           /* (ODST) a sky layer drawn by its self-illumination alone: held, then its light times illum_gain through the sky's atmosphere at the sky's exposure (sky_haze_write) */
	boolean sky_lit;             /* (ODST) a blended sky layer's albedo made one map: held, then lit by the sky atmosphere's sun (sky_haze_write) */
	boolean sky_illum_added;     /* (sky_illum) an additive layer: no inscatter */
	float illum_gain;            /* (sky_illum) what the held texels' light is times: the part of colour x intensity past 1 */
	boolean hazed;               /* a sky material's map: held (held_rgba) until its haze is known, then written (sky_haze_write) */
	unsigned char *held_rgba;    /* (hazed) its RGBA at its made size, drawn colours */
	double haze_sum[7];          /* (hazed) its sky vertices' extinction, inscatter (linear), and their count */
	boolean cloud;               /* (hazed, mode 5) a sky's cloud held as it is: drawn by its vertices' colours through the atmosphere if they have them (haze_coloured), else brightened as before (sky_haze_write) */
	boolean haze_coloured;       /* (hazed) its sky vertices have colours: haze_sum's extinction is times them */
	boolean haze_added;          /* (haze_texel) an added layer: its light through the extinction, no inscatter */
	boolean haze_texel;          /* (round 12, the main menu's far terrain and skyline) hazed vertex by vertex over its map: haze_cells */
	float *haze_cells;           /* (haze_texel) its sky vertices' extinction and inscatter spread over its map, TEXEL_GRID x TEXEL_GRID
	                                cells of 7 (extinction 3, inscatter 3, weight) */
	float *haze_grid;            /* (a coloured cloud, menu_rule HALO_H3_CLOUD_TEXEL_LIGHT) its vertices' extinction x colour and inscatter
	                                spread over its map, HAZE_GRID x HAZE_GRID cells of 7 (extinction 3, inscatter 3, weight) */
	boolean native;              /* (HALO_H3_NATIVE_BITMAPS) its pixels read from the map where they are used, nothing made or kept at the make (native_bitmap_read) */
	boolean native_stats;        /* (native) read at the make for its means and alpha alone (bitmap_needs_stats) */
	boolean stats_known;         /* (native_stats) read: its means and stats_alpha as the whole make has them */
	boolean stats_alpha;         /* its made texels' alpha under 250 somewhere: made DXT5 (image_encode's choice) */
	long native_record;          /* (native) its record (native.records) */
};

struct material
{
	short shader;
	short atlas;
	struct bytes vertices;
	struct bytes lightmap_vertices;
	struct bytes triangles;
	struct bytes clusters;
	struct bytes bounds;
	long vertex_count;
	long triangle_count;
	double centroid[3];
};

struct atlas
{
	unsigned char *rgb;
	long x, y, row;
	/* (per-vertex lighting's texels, linear light as Halo 3's, encoded once
	the exposure is known: lightprobe_bake) each texel written, in order - a
	texel written again takes the later value, as when they were a 12 MB
	array of the whole atlas's texels (h3vita: an eighth of them are
	written, 2 MB) */
	struct atlas_pending_light *pending;
	long pending_count, pending_capacity;
};

struct atlas_pending_light
{
	long index;
	float light[3];
};

struct placed_page
{
	short atlas;
	long x, y, w, h;
	boolean whole;      /* the H3 lightprobe atlas: lightmap coordinates used */
};

struct model_part_made
{
	short shader;
	long vertex_count;
	long triangle_count;
	unsigned char *vertices;
	unsigned long vertex_bytes;
	unsigned char *strip;
	unsigned long strip_bytes;
	float centroid[3];
	long *sources;               /* (model_sources_wanted: each made vertex's vertex of its section; else NULL) */
};

/* an instanced geometry definition made a model */
struct model_made
{
	long part_count;
	struct model_part_made *parts;
	float scale;
	float radius;
};

/* an object: a definition at a scale (hundredths), its slot in the
palettes (NONE: none), its model (NONE: drawn in the BSP) */
struct object_key
{
	short definition;
	long scale;
	long uses;
	long slot;
	long model;
	float radius;
	/* its bounding sphere's centre (this engine's object's bounding
	offset) and whether a placement of it would not be placed as scenery
	(object_types_place_objects: its origin and that centre both outside
	the level's leaves) */
	float centre[3];
	boolean outside;
	long prop;               /* (a scenario object's: its prop, else NONE) */
	boolean equipment;       /* (Halo 3 equipment's - h3_equipment.c makes and deletes its objects -: a scenery slot always) */
};

/* where the tags written by objects_write are */
struct tag_layout
{
	long shader_first;
	long soso_first;
	long model_first;
	long object_first;
	long *slot_collision;
	short *shader_soso;
	unsigned long kit_offset;
	unsigned long kit_size;
	long gear_object;          /* the gear's machine tag, NONE */
	long gear_graph;           /* its animation graph's */
};

struct collision_bsp
{
	long counts[8];
	unsigned char *arrays[8];
	boolean large;   /* ODST's large collision BSP: 32-bit indices (h3_collision_large_sizes) */
};

struct stream;

/* a Halo 3 atmosphere setting (sky_atm_parameters' atmosphere settings,
0xA4 each - field names from the kit's own tag definition: flags, name,
the sun's pitch and heading, its colour and intensity, sea level, the
Rayleigh and Mie height scales and multipliers, the sun phase function,
de-saturation, distance bias, maximum fog thickness, beta_m, beta_p and
their theta prefixes) as atmosphere.fx's compute_scattering takes it */
struct atmosphere
{
	boolean on;
	char name[32];
	float sun[3];               /* toward the sun */
	float sun_intensity[3];     /* colour times intensity */
	float rayleigh[3], mie[3];  /* beta_m, beta_p: the totals */
	float rayleigh_theta[3], mie_theta[3];
	float g;                    /* the Henyey-Greenstein constant (sun phase function) */
	float sea_level, rayleigh_height, mie_height, distance_bias, maximum_thickness;
};

enum { SKY_DOME_SIDE = 256 };

/* (round 11: the main menu's light on a surface facing down - the storm's rings' underside; see their shader and the
fake lightmap's bake, which checks it) */
static float const menu_light_down[3] = { 0.120f, 0.098f, 0.049f };
/* (round 12: the same light on a surface facing up - level ground; the make's log gives both) */
static float const menu_light_up[3] = { 0.389f, 0.353f, 0.324f };

struct build
{
	struct h3_cache *cache;
	struct h3_level_build_result *result;
	struct stream *stream;
	unsigned long sbsp;
	unsigned long lbsp;
	unsigned long scenario;
	/* (h3_sandbox.c) the sandbox's models' parts: buffer entries after the
	level's own - their count, and (objects_write) the tables written and the
	first entry free past the level's */
	long sandbox_buffer_count;
	unsigned long vertex_table, index_table;
	long buffer_next;

	long material_count;
	short *material_shader;
	struct shader shaders[MAXIMUM_SHADERS];
	long shader_count;
	struct bitmap *bitmaps;
	long bitmap_count;
	unsigned long bitmap_planned;   /* (their bytes as planned: bitmap_for) */

	struct material *materials;
	long ce_material_count;
	long ce_material_capacity;

	struct atlas atlases[MAXIMUM_ATLASES];
	short atlas_count;
	struct placed_page lightprobe;
	struct placed_page neutral;
	boolean neutral_made;
	struct placed_page bright;
	boolean bright_made;
	unsigned char *lightprobe_slices;   /* the 8 slices, as read */
	unsigned char *intensity_slices;    /* the 2 slices, as read */
	float *lightprobe_normals;   /* LIGHTPROBE_KEPT^2 * 3: each texel's surface's normal, 0 none */
	float lightprobe_ranges[5];  /* the Lbsp's compression: each coefficient's, then the intensity's */
	float lightmap_scale;
	float vertex_light_scale;
	boolean exposure_set;        /* HALO_H3_LIGHTMAP_SCALE given: no auto exposure */
	float exposure;              /* the level's (lightprobe_bake) */
	struct atmosphere atmosphere_level, atmosphere_sky;
	double sky_extinction_sum;   /* (sky_add, h3/pc-acc) the sky setting's extinction to the sky model's vertices, rgb's mean, summed */
	long sky_extinction_count;
	float view_point[3];         /* (the atmosphere's) the level's middle */
	float start_point[3];        /* (ODST) the player's first starting location: the atmosphere's view point there */
	boolean start_known;
	/* (the sky dome as Halo 3 draws it, static_per_vertex_color: its vertices'
	colour times its albedo through the sky's atmosphere - times the
	extinction, plus the inscatter -, its triangles drawn into a map
	SKY_DOME_SIDE a side, the zenith its middle and the horizon a circle
	(sky_dome_coordinates): rgb and whether drawn, four reals a texel) */
	float *sky_dome_image;
	float sky_dome_albedo[3];    /* (the sky dome's render method's albedo colour: what the atmosphere's extinction shows of space) */
	float *instance_probes;      /* (the objects' light) each instance placed as an object: its position, then its per-vertex lighting's mean (15 floats) */
	long instance_probe_count;
	float exposure_range[3];     /* the level's camera fx (cfxs): exposure stops, least and most, and its target (log2) */
	boolean menu_level;          /* the main menu's level (levels\ui\mainmenu\mainmenu): its own sky rules, menu_rule */
	double fake_light_sum[3];    /* (a fake lightmap's: its texels' light summed, lightprobe_bake - the main menu's one light) */
	long fake_light_count;
	double fake_light_up[3], fake_light_down[3];   /* (the same on a surface facing up / down) */
	float sky_exposure;          /* (h3/light-1) the exposure the sky's maps are made at: the frame pass's own for the sky's pixels; 0 the level's */
	float sky_light;             /* (round 5) the brightest broad sky layer's mean light (luminance, at exposure 1): the frame pass's sky ceiling (h3_frame.c); 0 not known */
	float self_illum_scale;      /* (the camera fx's self-illumination scale, 0xD8; 0 not read) */
	boolean exposure_known;

	struct geometry bsp_geometry;
	struct geometry sky_geometry;

	/* collision */
	struct h3_resource collision_resource;
	struct collision_bsp collision;
	long definition_count;
	struct collision_bsp *definition_collision;
	float *definition_radius;
	float *definition_centre;
	struct object_key *keys;
	long key_count;
	struct model_made *models;
	long model_count;
	struct model_made sky_model;    /* the sky's, being made */
	/* the map's gear machine (Zanzibar's windmill): where it is, its model,
	its turn (a key's quaternions from its device position animation), its
	turn's speed */
	struct gear
	{
		boolean found;
		long mode_tag;
		float position[3];
		float rotation[3];
		float velocity;              /* turns a second */
		long frame_count;
		unsigned char *animation;    /* its animation resource's first bytes */
		unsigned long animation_size;
		struct geometry geometry;
		struct model_made model;
		long model_index;
		float axis[3];
		float radius;
		char name[64];
	} gear;
	long sky_model_index;           /* its model's index among the models, NONE */
	long slot_key[3 * MAXIMUM_OBJECT_PALETTE];
	long slot_count;

	long cluster_count;
	unsigned long clusters;
	short *leaf_cluster;
	long leaf_count;

	long instance_count;
	struct instance { short definition; long key; boolean placed; float matrix[13]; } *instances;
	/* each cluster's surfaces so far (this engine's most a cluster:
	MAXIMUM_SURFACES_PER_CLUSTER, 32768 - past it the cluster is not drawn) */
	long cluster_surfaces[512];

	/* the scenario's static objects (its crates, scenery, and machines and
	controls but the gear) made this engine's scenery as the instanced
	geometry's are: each object's model, and of its collision the largest BSP
	whose node is not turned (moved to the model's space) */
	struct prop
	{
		long object_tag;
		char name[64];
		struct geometry geometry;
		boolean geometry_open;
		struct collision_bsp collision;
		long collision_bsps_left_out;   /* (the object's others) */
		/* (round 6: a giant's other collision BSPs - the Scarab's legs, its
		turret's -, each in the model's space at its node's default place:
		written as more BSPs of the collision model's one node) */
		struct collision_bsp *more_collision;
		long more_collision_count;
		short *shaders;
		long material_count;
		long placement_count;
		struct prop_placement
		{
			float position[3]; float angles[3]; float scale;
			char name[32];           /* (the scenario's name of the object, "" none) */
			boolean basis_set;       /* (held at a marker of another: its axes - forward, left, up - instead of the angles) */
			float basis[9];
		} *placements;
		/* (the main menu's characters, prop_pose: each model node's way from its default place to
		the pose's - a turn (i j k w) then a move -, and its place in the pose) */
		float (*skin)[7];
		float (*posed)[7];
		long skin_count;
		/* (and every frame of the idle: frame_count x skin_count of each, for h3_menu_characters.c) */
		float (*skin_frames)[7];
		/* (round 9: the appearance panes' card's pose - the script's appearance scene's idle - beside the lobby's) */
		float (*card_skin_frames)[7], (*card_posed_frames)[7];
		long card_frame_count;
		float (*posed_frames)[7];
		long frame_count;
		/* (Halo 3 equipment, h3_equipment.c: its kind there + 1 - 0 none -,
		and whether this is the pickup, 0, or what it deploys, 1) */
		short equipment_kind, equipment_role;
		/* (h3 campaign: a dropship of the scenario's vehicle palette - the
		Phantom, the Pelican -, this engine has no vehicle for: a scenery kind
		of no placements h3_campaign.c places and flies along the mission's
		command scripts. Its palette index + 1, 0 none) */
		short dropship_palette;
		/* (multiplayer round 12, Halo 3 Forge: a kind of the map's Map Variant
		palettes no placement makes - made all the same, for Forge to spawn) */
		boolean forge_kind;
	} *props;
	long prop_count;

	/* the structure BSP's decorators kept as geometry (decorators_find):
	each wanted set's model, its shader (its texture alpha tested), and the
	placements' buffer (the sbsp's decorator resource) */
	struct decorator_set
	{
		long set_index;
		char name[64];
		struct geometry geometry;
		boolean geometry_open;
		short shader;
		long budget;                 /* the triangles it may take */
		long placed, total;
	} *decorators;
	long decorator_count;
	struct geometry decorator_buffers;
	boolean decorator_buffers_open;
	unsigned char *decorator_wanted_buffers;
	long decorator_triangles;
	/* the decorators' grass as detail objects (grass_gather) */
	struct grass_set { long set_index; char name[64]; long bitmap; } grass_sets[4];
	long grass_set_count;
	struct grass_cell { short x, y, z; unsigned long layers; long start, count_index; } *grass_cells;
	long grass_cell_count;
	unsigned char *grass_objects;
	long grass_object_count;
	unsigned short *grass_counts;
	long grass_count_count;
};

/* ---------- private code: buffers */

H3_ALIGN static void *bytes_grow(struct bytes *b, unsigned long size)
{
	if (b->failed)
		return NULL;
	if (b->size + size > b->capacity && b->fixed)
	{
		b->failed = TRUE;
		return NULL;
	}
	if (b->size + size > b->capacity)
	{
		unsigned long capacity = b->capacity ? b->capacity : 4096;
		unsigned char *data;

		while (capacity < b->size + size)
			capacity = capacity < 4 * 1024 * 1024 ? capacity * 2 : capacity + capacity / 4;
		data = realloc(b->data, capacity);
		if (!data)
		{
			b->failed = TRUE;
			return NULL;
		}
		b->data = data;
		b->capacity = capacity;
	}
	b->size += size;

	return b->data + b->size - size;
}

H3_ALIGN static boolean bytes_put(struct bytes *b, void const *data, unsigned long size)
{
	void *p = bytes_grow(b, size);

	if (p)
		memcpy(p, data, size);
	return p != NULL;
}

H3_ALIGN static void bytes_free(struct bytes *b)
{
	if (!b->fixed)
		free(b->data);
	memset(b, 0, sizeof(*b));
}

H3_ALIGN static unsigned long read32(void const *p)
{
	unsigned char const *b = p;

	return (unsigned long)b[0] | ((unsigned long)b[1] << 8) | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}

H3_ALIGN static short read16(void const *p)
{
	unsigned char const *b = p;

	return (short)(b[0] | (b[1] << 8));
}

H3_ALIGN static float readf(void const *p)
{
	float f;

	memcpy(&f, p, 4);
	return f;
}

H3_ALIGN static void write32(void *p, unsigned long v)
{
	unsigned char *b = p;

	b[0] = (unsigned char)v;
	b[1] = (unsigned char)(v >> 8);
	b[2] = (unsigned char)(v >> 16);
	b[3] = (unsigned char)(v >> 24);
}

H3_ALIGN static void write16(void *p, long v)
{
	unsigned char *b = p;

	b[0] = (unsigned char)v;
	b[1] = (unsigned char)(v >> 8);
}

H3_ALIGN static void writef(void *p, float f)
{
	memcpy(p, &f, 4);
}

H3_ALIGN static void build_fail(struct build *build, char const *why)
{
	if (!build->result->why[0])
		snprintf(build->result->why, sizeof(build->result->why), "%s", why);
}

H3_ALIGN static char const *tag_short_name(char const *path)
{
	char const *slash = strrchr(path, '\\');

	return slash ? slash + 1 : path;
}

H3_ALIGN static float env_float(char const *name, float fallback)
{
	char const *text = getenv(name);

	return text ? (float)atof(text) : fallback;
}

/* ---------- private code: vectors */

/* this engine's 11:11:10 packing (the Xbox's NORMPACKED3) */
H3_ALIGN static unsigned long pack_component(float f, int bits)
{
	unsigned long sign = 1UL << (bits - 1);
	unsigned long mask = sign - 1;

	if (f > 1.0f)
		f = 1.0f;
	if (f < -1.0f)
		f = -1.0f;
	if (f >= 0.0f)
		return (unsigned long)(f * mask + 0.5f);
	return ((unsigned long)((1.0f + f) * mask + 0.5f)) | sign;
}

H3_ALIGN static unsigned long pack_vector(float const v[3])
{
	return pack_component(v[0], 11) | (pack_component(v[1], 11) << 11) | (pack_component(v[2], 10) << 22);
}

H3_ALIGN static float unpack_component(unsigned long v, int bits)
{
	unsigned long sign = 1UL << (bits - 1);
	unsigned long mask = sign - 1;
	long value = (long)(v & (sign | mask));

	if (value & sign)
		value -= (long)(sign << 1);
	return (float)value / (float)mask;
}

H3_ALIGN static void unpack_vector(unsigned long v, float out[3])
{
	out[0] = unpack_component(v, 11);
	out[1] = unpack_component(v >> 11, 11);
	out[2] = unpack_component(v >> 22, 10);
}

H3_ALIGN static void normalize3(float v[3])
{
	float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

	if (length > 1e-12f)
	{
		v[0] /= length;
		v[1] /= length;
		v[2] /= length;
	}
	else
	{
		v[0] = 0.0f;
		v[1] = 0.0f;
		v[2] = 1.0f;
	}
}

/* ---------- private code: geometry resources */

/* a render geometry's resource read (its control: the vertex and index
buffers' descriptions; their bytes are asked for later), its meshes and
compression at the tag's addresses */
H3_ALIGN static boolean geometry_open(struct build *build, struct geometry *g, unsigned long resource_datum,
	unsigned long meshes_field, unsigned long compression_field)
{
	struct h3_cache *cache = build->cache;
	struct h3_resource *r = &g->resource;
	unsigned long kind, at;
	long count, i;

	memset(g, 0, sizeof(*g));
	if (!h3_cache_block(cache, meshes_field, H3_MESH_SIZE, &g->mesh_count, &g->meshes) ||
		!h3_cache_block(cache, compression_field, H3_COMPRESSION_SIZE, &g->compression_count, &g->compression) ||
		resource_datum == 0xFFFFFFFFUL || !h3_cache_resource_get(cache, (long)(resource_datum & 0xFFFF), r) ||
		r->page[0] == NONE)
	{
		return FALSE;
	}
	/* (the root: vertex buffers at 0x18, index buffers at 0x24) */
	count = (long)h3_resource_read32(r, r->root + 0x18);
	if (count < 0 || count > 0x10000 || (count && !h3_resource_pointer(r, r->root + 0x1C, &kind, &at)) ||
		(count && (kind != 2 || at + 12 * (unsigned long)count > r->control_size)))
	{
		return FALSE;
	}
	g->vertex_buffers = calloc(count + 1, sizeof(*g->vertex_buffers));
	if (!g->vertex_buffers)
		return FALSE;
	g->vertex_buffer_count = count;
	for (i = 0; i < count; i++)
	{
		unsigned long definition, data_kind, data;
		struct vertex_buffer *v = &g->vertex_buffers[i];

		if (!h3_resource_pointer(r, at + 12 * i, &kind, &definition) || kind != 2 ||
			definition + 0x18 > r->control_size ||
			!h3_resource_pointer(r, definition + 0x14, &data_kind, &data) || data_kind != 4)
		{
			v->declaration = -1;
			continue;
		}
		v->count = (long)h3_resource_read32(r, definition);
		v->declaration = (short)(h3_resource_read32(r, definition + 4) & 0xFFFF);
		v->stride = (short)(h3_resource_read32(r, definition + 4) >> 16);
		v->size = h3_resource_read32(r, definition + 8);
		v->offset = data;
		if (v->stride <= 0 || v->count < 0 || (unsigned long)v->count * (unsigned long)v->stride > v->size ||
			v->offset > r->size[0] || v->size > r->size[0] - v->offset)
		{
			v->declaration = -1;
		}
	}
	count = (long)h3_resource_read32(r, r->root + 0x24);
	if (count < 0 || count > 0x10000 || (count && !h3_resource_pointer(r, r->root + 0x28, &kind, &at)) ||
		(count && (kind != 2 || at + 12 * (unsigned long)count > r->control_size)))
	{
		return FALSE;
	}
	g->index_buffers = calloc(count + 1, sizeof(*g->index_buffers));
	if (!g->index_buffers)
		return FALSE;
	g->index_buffer_count = count;
	for (i = 0; i < count; i++)
	{
		unsigned long definition, data_kind, data;
		struct index_buffer *b = &g->index_buffers[i];

		if (!h3_resource_pointer(r, at + 12 * i, &kind, &definition) || kind != 2 ||
			definition + 0x14 > r->control_size ||
			!h3_resource_pointer(r, definition + 0x10, &data_kind, &data) || data_kind != 4)
		{
			b->type = -1;
			continue;
		}
		b->type = (long)h3_resource_read32(r, definition);
		b->size = h3_resource_read32(r, definition + 4);
		b->offset = data;
		if (b->offset > r->size[0] || b->size > r->size[0] - b->offset)
			b->type = -1;
	}

	return TRUE;
}

H3_ALIGN static void geometry_close(struct geometry *g)
{
	long i;

	for (i = 0; i < g->vertex_buffer_count; i++)
	{
		free(g->vertex_buffers[i].data);
		free(g->vertex_buffers[i].sh);
	}
	for (i = 0; i < g->index_buffer_count; i++)
		free(g->index_buffers[i].data);
	free(g->vertex_buffers);
	free(g->index_buffers);
	h3_resource_free(&g->resource);
	memset(g, 0, sizeof(*g));
}

/* the requests a geometry's buffers want: those its meshes use (a mesh's
vertex buffers 0 and 1 - positions, lightmap coordinates - and its index
buffer), each its own buffer */
H3_ALIGN static void geometry_request_some(struct build *build, struct geometry *g, unsigned char const *mesh_wanted,
	struct h3_page_request **requests, long *count, long *capacity);

H3_ALIGN static void geometry_request(struct build *build, struct geometry *g, struct h3_page_request **requests,
	long *count, long *capacity)
{
	geometry_request_some(build, g, NULL, requests, count, capacity);
}

/* (round 6) the same for the meshes mesh_wanted names alone (NULL all: a
neighbouring BSP's clusters, h3_level_neighbours.inc) */
H3_ALIGN static void geometry_request_some(struct build *build, struct geometry *g, unsigned char const *mesh_wanted,
	struct h3_page_request **requests, long *count, long *capacity)
{
	long m, k;
	unsigned char *want_vertices = calloc(g->vertex_buffer_count + 1, 1);
	unsigned char *want_indices = calloc(g->index_buffer_count + 1, 1);

	if (!want_vertices || !want_indices)
	{
		free(want_vertices);
		free(want_indices);
		return;
	}
	for (m = 0; m < g->mesh_count; m++)
	{
		unsigned char const *mesh = h3_cache_at(build->cache, g->meshes + H3_MESH_SIZE * m, H3_MESH_SIZE);
		int slot;
		short ib;

		if (!mesh || (mesh_wanted && !mesh_wanted[m]))
			continue;
		for (slot = 0; slot < 8; slot++)
		{
			short vb = read16(mesh + 0x18 + 2 * slot);

			/* (0 its vertices, 1 its lightmap coordinates; 6 and 7 its
			water's: each triangle's vertices and the water vertices'
			parameters) */
			if (slot >= 2 && slot < 6 && !(vb >= 0 && vb < g->vertex_buffer_count && g->vertex_buffers[vb].declaration == 14))
				continue;
			if (vb >= 0 && vb < g->vertex_buffer_count && g->vertex_buffers[vb].declaration >= 0)
				want_vertices[vb] = 1;
		}
		ib = read16(mesh + 0x28);
		if (ib >= 0 && ib < g->index_buffer_count && g->index_buffers[ib].type >= 0)
			want_indices[ib] = 1;
	}
	for (k = 0; k < g->vertex_buffer_count + g->index_buffer_count; k++)
	{
		boolean vertex = k < g->vertex_buffer_count;
		long n = vertex ? k : k - g->vertex_buffer_count;
		struct h3_page_request *r;

		if (!(vertex ? want_vertices[n] : want_indices[n]))
			continue;
		if (*count >= *capacity)
		{
			long grown_capacity = *capacity ? *capacity * 2 : 256;
			struct h3_page_request *grown = realloc(*requests, grown_capacity * sizeof(**requests));

			if (!grown)
				break;
			*requests = grown;
			*capacity = grown_capacity;
		}
		r = &(*requests)[(*count)++];
		memset(r, 0, sizeof(*r));
		r->page = g->resource.page[0];
		r->offset = g->resource.offset[0] + (vertex ? g->vertex_buffers[n].offset : g->index_buffers[n].offset);
		r->size = vertex ? g->vertex_buffers[n].size : g->index_buffers[n].size;
		r->tag = vertex ? n : -1 - n;
		r->context = g;
	}
	free(want_vertices);
	free(want_indices);
}

/* a request of a geometry's, done: its bytes the buffer's */
H3_ALIGN static void geometry_got(struct geometry *g, struct h3_page_request *r)
{
	if (r->tag >= 0 && r->tag < g->vertex_buffer_count)
	{
		g->vertex_buffers[r->tag].data = r->out;
		if (h3_x360)
			h3x_swap_vertices(g->vertex_buffers[r->tag].declaration, g->vertex_buffers[r->tag].stride, r->out, r->size);
	}
	else if (r->tag < 0 && -1 - r->tag < g->index_buffer_count)
	{
		g->index_buffers[-1 - r->tag].data = r->out;
		if (h3_x360)
			h3x_swap16(r->out, r->size);
	}
	else
		free(r->out);
	r->out = NULL;
}

H3_ALIGN static void section_free(struct section *s)
{
	free(s->positions);
	free(s->coordinates);
	free(s->packed);
	free(s->lightmap_coordinates);
	free(s->colours);
	free(s->rest);
	free(s->skin_nodes);
	free(s->skin_weights);
	free(s->indices);
	free(s->parts);
	memset(s, 0, sizeof(*s));
}

/* a section's normals from its faces (Halo 3's counter-clockwise) and a
tangent frame from its texture coordinates, packed */
H3_ALIGN static void section_frame(struct section *s)
{
	long i, n;

	/* normals from the faces (Halo 3's counter-clockwise), a tangent frame
	from the texture coordinates */
	{
		float *normals = calloc(s->vertex_count * 3, sizeof(float));
		float *tangents = calloc(s->vertex_count * 3, sizeof(float));

		if (normals && tangents)
		{
			for (i = 0; i + 2 < s->index_count; i += 3)
			{
				float const *a = s->positions + 3 * s->indices[i], *b = s->positions + 3 * s->indices[i + 1], *c = s->positions + 3 * s->indices[i + 2];
				float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
				float f[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
				float const *ta = s->coordinates + 2 * s->indices[i], *tb = s->coordinates + 2 * s->indices[i + 1], *tc = s->coordinates + 2 * s->indices[i + 2];
				float du1 = tb[0] - ta[0], dv1 = tb[1] - ta[1], du2 = tc[0] - ta[0], dv2 = tc[1] - ta[1];
				float det = du1 * dv2 - du2 * dv1, t[3];
				int j, k;

				for (k = 0; k < 3; k++)
					t[k] = fabsf(det) > 1e-12f ? (e1[k] * dv2 - e2[k] * dv1) / det : 0.0f;
				for (j = 0; j < 3; j++)
				{
					for (k = 0; k < 3; k++)
					{
						normals[3 * s->indices[i + j] + k] += f[k];
						tangents[3 * s->indices[i + j] + k] += t[k];
					}
				}
			}
			for (n = 0; n < s->vertex_count; n++)
			{
				float *nn = normals + 3 * n, *tt = tangents + 3 * n, b[3], d;

				normalize3(nn);
				d = tt[0] * nn[0] + tt[1] * nn[1] + tt[2] * nn[2];
				tt[0] -= d * nn[0];
				tt[1] -= d * nn[1];
				tt[2] -= d * nn[2];
				if (tt[0] * tt[0] + tt[1] * tt[1] + tt[2] * tt[2] < 1e-12f)
				{
					tt[0] = fabsf(nn[2]) < 0.9f ? 0.0f : 1.0f;
					tt[1] = 0.0f;
					tt[2] = fabsf(nn[2]) < 0.9f ? 1.0f : 0.0f;
				}
				normalize3(tt);
				b[0] = nn[1] * tt[2] - nn[2] * tt[1];
				b[1] = nn[2] * tt[0] - nn[0] * tt[2];
				b[2] = nn[0] * tt[1] - nn[1] * tt[0];
				s->packed[3 * n] = pack_vector(nn);
				s->packed[3 * n + 1] = pack_vector(b);
				s->packed[3 * n + 2] = pack_vector(tt);
			}
		}
		free(normals);
		free(tangents);
	}

}

/* (the water's maps' coordinates' fit, below) */
static double h3_water_fit[14];
/* (and its vertices' lightmap coordinates, some of them: the lightmap's light on the water) */
enum { H3_WATER_LIGHT_SAMPLES = 4096 };
static float h3_water_light_at[H3_WATER_LIGHT_SAMPLES][2];
static long h3_water_light_count;

/* (a posed prop's meshes, prop_pose: each vertex moved by its nodes' ways - a skinned mesh's four
nodes and weights after its frame, a rigid mesh's one node) */
/* (a main menu character's model, prop_model: its made vertices' sources kept for its idle) */
static boolean model_sources_wanted;
static float (*section_skin)[7];
static long section_skin_count;

H3_ALIGN static void pose_turn(float const *q, float const *v, float *out)
{
	float t[3], x, y, z;

	t[0] = 2.0f * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2.0f * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2.0f * (q[0] * v[1] - q[1] * v[0]);
	x = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
	y = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
	z = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
	out[0] = x, out[1] = y, out[2] = z;
}

H3_ALIGN static void pose_product(float const *a, float const *b, float *out)
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];

	out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

/* a geometry's mesh decoded (its positions and texture coordinates out of
their compression, its strips as lists, its normals from its faces);
FALSE if it cannot be */
H3_ALIGN static boolean section_read(struct build *build, struct geometry *g, long mesh_index, struct section *s)
{
	struct h3_cache *cache = build->cache;
	unsigned char mesh[H3_MESH_SIZE];
	struct vertex_buffer *vb, *lb = NULL;
	struct index_buffer *ib;
	float bounds[10] = { 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f };
	long part_count, i, n;
	unsigned long parts;
	short vb_index, lb_index, ib_index;
	unsigned short *list;
	long used = 0;

	memset(s, 0, sizeof(*s));
	if (mesh_index < 0 || mesh_index >= g->mesh_count ||
		!h3_cache_read(cache, g->meshes + H3_MESH_SIZE * mesh_index, H3_MESH_SIZE, mesh) ||
		!h3_cache_block(cache, g->meshes + H3_MESH_SIZE * mesh_index, H3_PART_SIZE, &part_count, &parts))
	{
		return FALSE;
	}
	vb_index = read16(mesh + 0x18);
	lb_index = read16(mesh + 0x1A);
	ib_index = read16(mesh + 0x28);
	if (vb_index < 0 || vb_index >= g->vertex_buffer_count || ib_index < 0 || ib_index >= g->index_buffer_count)
		return FALSE;
	vb = &g->vertex_buffers[vb_index];
	ib = &g->index_buffers[ib_index];
	if (lb_index >= 0 && lb_index < g->vertex_buffer_count && g->vertex_buffers[lb_index].declaration == 4 &&
		g->vertex_buffers[lb_index].data && g->vertex_buffers[lb_index].count == vb->count)
	{
		lb = &g->vertex_buffers[lb_index];
	}
	if (!vb->data || !ib->data || vb->count <= 0 || vb->count > 0xFFFF ||
		!((vb->declaration == 1 && vb->stride >= 20) || ((vb->declaration == 2 || vb->declaration == 3) && vb->stride >= 12)) ||
		!(ib->type == 3 || ib->type == 5))
	{
		return FALSE;
	}
	if (vb->declaration != 1)
	{
		/* (the mesh's compression, else the first; a skinned mesh's - 3 -
		as a rigid one's, its vertices in the model's space at its default
		pose, its nodes and weights after) */
		long c = mesh_index < g->compression_count ? mesh_index : 0;
		unsigned char const *comp = g->compression_count ? h3_cache_at(cache, g->compression + H3_COMPRESSION_SIZE * c,
			H3_COMPRESSION_SIZE) : NULL;

		if (!comp)
			return FALSE;
		for (i = 0; i < 10; i++)
			bounds[i] = readf(comp + 4 + 4 * i);
	}
	s->vertex_count = vb->count;
	s->positions = malloc(s->vertex_count * 12);
	s->coordinates = malloc(s->vertex_count * 8);
	s->packed = calloc(s->vertex_count, 12);
	s->lightmap_coordinates = lb ? malloc(s->vertex_count * 8) : NULL;
	/* (its per-vertex colours: Halo 3's static_per_vertex_color meshes - the
	vertex buffer of its slots 1..5 of declaration 14, three reals a vertex) */
	{
		int slot;

		for (slot = 1; slot < 6 && !s->colours; slot++)
		{
			short cb = read16(mesh + 0x18 + 2 * slot);

			if (cb >= 0 && cb < g->vertex_buffer_count && g->vertex_buffers[cb].declaration == 14 && g->vertex_buffers[cb].stride == 12 &&
				g->vertex_buffers[cb].data && g->vertex_buffers[cb].count == vb->count && (s->colours = malloc(s->vertex_count * 12)) != NULL)
			{
				for (n = 0; n < s->vertex_count * 3; n++)
					s->colours[n] = readf(g->vertex_buffers[cb].data + 4 * n);
			}
		}
	}
	s->parts = calloc(part_count + 1, sizeof(*s->parts));
	list = malloc((ib->size / 2) * 3 * sizeof(unsigned short) + 6);
	if (!s->positions || !s->coordinates || !s->packed || (lb && !s->lightmap_coordinates) || !s->parts || !list)
	{
		free(list);
		section_free(s);
		return FALSE;
	}
	for (n = 0; n < s->vertex_count; n++)
	{
		unsigned char const *v = vb->data + (unsigned long)vb->stride * n;
		int k;

		if (vb->declaration == 1)
		{
			for (k = 0; k < 3; k++)
				s->positions[3 * n + k] = readf(v + 4 * k);
			s->coordinates[2 * n] = readf(v + 12);
			s->coordinates[2 * n + 1] = readf(v + 16);
		}
		else
		{
			for (k = 0; k < 3; k++)
			{
				s->positions[3 * n + k] = bounds[2 * k] +
					(float)(unsigned short)read16(v + 2 * k) / 65535.0f * (bounds[2 * k + 1] - bounds[2 * k]);
			}
			for (k = 0; k < 2; k++)
			{
				s->coordinates[2 * n + k] = bounds[6 + 2 * k] +
					(float)(unsigned short)read16(v + 8 + 2 * k) / 65535.0f * (bounds[6 + 2 * k + 1] - bounds[6 + 2 * k]);
			}
		}
		if (lb)
		{
			s->lightmap_coordinates[2 * n] = (float)(unsigned short)read16(lb->data + 4 * n) / 65535.0f;
			s->lightmap_coordinates[2 * n + 1] = (float)(unsigned short)read16(lb->data + 4 * n + 2) / 65535.0f;
		}
	}
	if (section_skin && vb->declaration != 1)
	{
		boolean skinned = vb->declaration == 3 && (vb->stride == 32 || vb->stride >= 44);
		long rigid = (long)(signed char)mesh[0x2D];

		s->rest = malloc(s->vertex_count * 12 + 12);
		s->skin_nodes = calloc(s->vertex_count + 1, 4);
		s->skin_weights = calloc(s->vertex_count + 1, 4);
		if (s->rest)
			memcpy(s->rest, s->positions, s->vertex_count * 12);
		for (n = 0; n < s->vertex_count; n++)
		{
			unsigned char const *v = vb->data + (unsigned long)vb->stride * n;
			float moved[3] = { 0.0f, 0.0f, 0.0f }, total = 0.0f;
			int k, c;

			for (k = 0; k < (skinned ? 4 : 1); k++)
			{
				/* (an Xbox 360 map's nodes and weights were swapped as words: their bytes are in reverse) */
				long node = !skinned ? rigid : vb->stride == 32 ? (long)v[24 + 3 - k] : (long)v[36 + k];
				float weight = !skinned ? 1.0f : (float)(vb->stride == 32 ? v[28 + 3 - k] : v[40 + k]) / 255.0f, turned[3];

				if (skinned && k == 3 && total == 0.0f)
					node = vb->stride == 32 ? (long)v[24 + 3] : (long)v[36], weight = 1.0f;
				if (weight <= 0.0f || node < 0 || node >= section_skin_count)
					continue;
				pose_turn(section_skin[node] + 3, s->positions + 3 * n, turned);
				for (c = 0; c < 3; c++)
					moved[c] += weight * (turned[c] + section_skin[node][c]);
				total += weight;
				if (s->skin_nodes && s->skin_weights)
				{
					s->skin_nodes[4 * n + k] = (unsigned char)node;
					s->skin_weights[4 * n + k] = (unsigned char)(weight * 255.0f + 0.5f);
				}
			}
			if (total > 0.0f)
			{
				for (c = 0; c < 3; c++)
					s->positions[3 * n + c] = moved[c] / total;
			}
		}
	}
	/* the parts' triangles, as lists */
	for (i = 0; i < part_count; i++)
	{
		unsigned char const *p = h3_cache_at(cache, parts + H3_PART_SIZE * i, H3_PART_SIZE);
		long first = p ? (unsigned short)read16(p + 4) : 0, count = p ? (unsigned short)read16(p + 6) : 0;
		long total = (long)(ib->size / 2), start = used, k;
		unsigned short const *indices = (unsigned short const *)ib->data;

		s->parts[i].material = p ? read16(p) : NONE;
		s->parts[i].type = p ? (short)p[0xC] : 0;
		s->parts[i].first = start;
		s->parts[i].count = 0;
		if (!p || first > total || count > total - first)
			continue;
		if (ib->type == 3)
		{
			for (k = 0; k + 2 < count; k += 3)
			{
				unsigned short a = indices[first + k], b = indices[first + k + 1], c = indices[first + k + 2];

				if (a >= s->vertex_count || b >= s->vertex_count || c >= s->vertex_count || a == b || b == c || a == c)
					continue;
				list[used++] = a;
				list[used++] = b;
				list[used++] = c;
			}
		}
		else
		{
			for (k = 0; k + 2 < count; k++)
			{
				unsigned short a = indices[first + k], b = indices[first + k + 1], c = indices[first + k + 2];

				if (a >= s->vertex_count || b >= s->vertex_count || c >= s->vertex_count || a == b || b == c || a == c)
					continue;
				list[used++] = a;
				list[used++] = (k & 1) ? c : b;
				list[used++] = (k & 1) ? b : c;
			}
		}
		s->parts[i].count = used - start;
	}
	/* the level's water: each triangle corner's water values (the mesh's
	eighth buffer: 24 bytes a corner of its index list - the scale of its
	waves and the water's depth there, then its colour and shape maps'
	coordinates -, zeros for a corner that is not water's; the buffer's own
	stride says 36) - the coordinates' fit to the world's x y gathered
	(h3_water_fit: water_shading.fx reads the maps at them) */
	if (g == &build->bsp_geometry && ib->type == 3)
	{
		short wi = read16(mesh + 0x18 + 2 * 7);
		struct vertex_buffer *w = wi >= 0 && wi < g->vertex_buffer_count ? &g->vertex_buffers[wi] : NULL;

		if (w && w->data && w->declaration >= 0)
		{
			long records = (long)(w->size / 24), total = (long)(ib->size / 2), j;
			unsigned short const *indices = (unsigned short const *)ib->data;

			for (j = 0; j < records && j < total; j++)
			{
				unsigned char const *e = w->data + 24 * j;
				double x, y, u, v;

				if (!read32(e) || indices[j] >= s->vertex_count)
					continue;
				x = s->positions[3 * indices[j]];
				y = s->positions[3 * indices[j] + 1];
				u = readf(e + 12);
				v = readf(e + 16);
				h3_water_fit[0] += x * x; h3_water_fit[1] += x * y; h3_water_fit[2] += x;
				h3_water_fit[3] += y * y; h3_water_fit[4] += y; h3_water_fit[5] += 1.0;
				h3_water_fit[6] += u * x; h3_water_fit[7] += u * y; h3_water_fit[8] += u;
				h3_water_fit[9] += v * x; h3_water_fit[10] += v * y; h3_water_fit[11] += v;
				h3_water_fit[12] += u * u; h3_water_fit[13] += v * v;
				if (s->lightmap_coordinates && h3_water_light_count < H3_WATER_LIGHT_SAMPLES)
				{
					h3_water_light_at[h3_water_light_count][0] = s->lightmap_coordinates[2 * indices[j]];
					h3_water_light_at[h3_water_light_count][1] = s->lightmap_coordinates[2 * indices[j] + 1];
					h3_water_light_count++;
				}
			}
		}
	}
	s->part_count = part_count;
	s->indices = list;
	s->index_count = used;
	section_frame(s);

	return used > 0;
}

/* ---------- private code: bitmaps */

/* the bytes of a mip of a format (0: not a format read here) */
H3_ALIGN static unsigned long mip_bytes(unsigned short format, unsigned long w, unsigned long h)
{
	if (w < 1)
		w = 1;
	if (h < 1)
		h = 1;
	switch (format)
	{
		case 14: case 31: case 34: case 35: case 36: case 37: case 38:
			return ((w + 3) / 4) * ((h + 3) / 4) * 8;
		case 15: case 16: case 33: case 39:
			return ((w + 3) / 4) * ((h + 3) / 4) * 16;
		case 10: case 11: return w * h * 4;
		case 3: case 6: case 8: case 9: return w * h * 2;
		case 0: case 1: case 2: return w * h;
	}
	return 0;
}

H3_ALIGN static boolean is_power_of_two(unsigned long v)
{
	return v && !(v & (v - 1));
}

/* the side a texture is made (a power of two, at most limit): the largest
power of two not more than side, or the next one when side is half as big
again (384 -> 512) */
H3_ALIGN static unsigned long side_made(unsigned long side, unsigned long limit)
{
	unsigned long p = 1;

	while (p * 2 <= side)
		p *= 2;
	if (p != side && side * 10 >= p * 14)
		p *= 2;
	while (p > limit)
		p /= 2;
	return p < 4 ? 4 : p;
}

/* the bitmap of an H3 bitmap tag (its first image), NONE if it cannot be
used. A DXT image whose sides are powers of two goes as it is (the first
mip not more than HALO_H3_MAXIMUM_TEXTURE, 512 by default, a side, and the
ones below it); any other (Halo 3's sides of 384, 640, 768; its 32-bit,
8-bit and DXT5a ones) is made again when it is read: decoded, resized to
powers of two, encoded DXT1 or DXT5 with its mips (bitmap_got) */
H3_ALIGN static long bitmap_for_mode(struct build *build, long tag, short mode);
H3_ALIGN static boolean menu_rule(struct build const *build, char const *setting);
H3_ALIGN static float sky_exposure_of(struct build *build);
H3_ALIGN static float additive_drawn(struct build *build, float light);

/* (h3/light-1) the tint the next bitmap asked for is wanted in: a
material's albedo color times its diffuse coefficient (Halo 3's
calc_albedo_default_ps: base x detail x 4.59 x albedo_color; its material
models: the diffuse light times diffuse_coefficient). This engine's opaque
shader has no tint of its own, so the base map is made in the tint - a map
a tint, each its own bitmap. Key 0: none */
static unsigned long bitmap_tint_key;
static float bitmap_tint_wanted[3];
/* (a scenario object's materials being asked for: prop_shaders_ask) */
static boolean shader_asked_by_prop;
/* (and of those, a main menu lobby's character's: prop_pose) */
static boolean shader_asked_by_character;
static float character_armor_gain = 1.0f;
static short character_light_set;
static float character_colours[2][3];
static boolean character_colours_set;
static float bitmap_add_wanted;
static boolean bitmap_add_by_alpha;

/* (round 8: the main menu's lobby characters lit per pixel - their armour's bump maps, Halo 3's
material model's highlight, the player's three colours by the change colour map - by a pass of
h3_menu_characters.c's own over this engine's model vertex program; their materials are made for
it: the albedo undyed, the bump map in the model shader's detail slot, the change colour map in
its multipurpose slot, the material's values in its reflection tints. HALO_H3_MENU_PIXEL_LIGHT=0:
round 7's characters) */
extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);
H3_ALIGN static boolean menu_pixel_light(void)
{
	return halo_custom_fragment_program != NULL && env_float("HALO_H3_MENU_PIXEL_LIGHT", 1.0f) != 0.0f;
}
/* (the armour maps' gain: round 6's stand-in for the specular light, 3; none when lit per pixel) */
H3_ALIGN static float menu_armor_gain(void)
{
	return env_float("HALO_H3_MENU_ARMOR", menu_pixel_light() ? 1.0f : 3.0f);
}

/* (the lobby characters' flat dye, round 5's stand-in: with HALO_H3_MENU_CHANGE_COLORS=0 alone -
the armour's change colour maps are followed now, bitmap_change_color) */
H3_ALIGN static boolean menu_flat_dye(void)
{
	return env_float("HALO_H3_MENU_CHANGE_COLORS", 1.0f) == 0.0f && env_float("HALO_H3_MENU_ARMOR", 2.0f) != 0.0f;
}

H3_ALIGN static void bitmap_tint_set(float const *tint, float add)
{
	bitmap_tint_key = 0;
	bitmap_add_wanted = 0.0f;
	bitmap_add_by_alpha = add < 0.0f;
	if (add < 0.0f)
		add = -add;
	if (tint)
	{
		int k;
		unsigned long key = 0;

		for (k = 0; k < 3; k++)
		{
			float v = tint[k] < 0.0f ? 0.0f : tint[k] > 4.0f ? 4.0f : tint[k];

			bitmap_tint_wanted[k] = v;
			key = key << 10 | (unsigned long)(v * 255.0f + 0.5f);
		}
		/* (white: no tint) */
		if (key != ((255UL << 20) | (255UL << 10) | 255UL) || add > 0.0f)
			bitmap_tint_key = key | 0x80000000UL;
		/* (in steps of a thousandth: the same add, the same bitmap) */
		if (add > 0.0f)
			bitmap_add_wanted = (float)(int)(add * 1000.0f + 0.5f) / 1000.0f;
	}
}

H3_ALIGN static long bitmap_for(struct build *build, long tag)
{
	return bitmap_for_mode(build, tag, 0);
}

H3_ALIGN static long bitmap_for_mode(struct build *build, long tag, short mode)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count, i, resources_count;
	unsigned long images, resources;
	unsigned char image[0x30];
	struct h3_resource r;
	struct bitmap *b;
	unsigned long top_w, top_h, limit, skip = 0, chain = 0, req_size, opt_size;
	long level, levels, page, optional_levels = 0;
	unsigned long offset;
	unsigned short format;
	boolean optional, convert;

	if (tag == NONE)
		return NONE;
	for (i = 0; i < build->bitmap_count; i++)
	{
		if (build->bitmaps[i].h3_tag == tag && build->bitmaps[i].mode == mode &&
			build->bitmaps[i].tint_key == ((mode == 0 || mode == 3) ? bitmap_tint_key : 0) &&
			build->bitmaps[i].material_add == ((mode == 0 || mode == 3) && bitmap_tint_key ? bitmap_add_wanted : 0.0f) &&
			build->bitmaps[i].add_by_alpha == ((mode == 0 || mode == 3) && bitmap_tint_key && bitmap_add_wanted > 0.0f && bitmap_add_by_alpha))
		{
			return i;
		}
	}
	if (!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count < 1 ||
		!h3_cache_read(cache, images, 0x30, image) ||
		!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resources) || resources_count < 1)
	{
		return NONE;
	}
	format = (unsigned short)read16(image + 0xC);
	top_w = (unsigned short)read16(image + 4);
	top_h = (unsigned short)read16(image + 6);
	levels = 1 + image[0x14];
	/* (HALO_H3_CTX1_DXNMA=0: CTX1 and DXN mono+alpha refused, as before -
	before/after shots) */
	if (read16(image + 0xA) != 0 || image[8] > 1 || !mip_bytes(format, 4, 4) || top_w < 1 || top_h < 1 ||
		top_w > 4096 || top_h > 4096 || ((format == 34 || format == 39) && getenv("HALO_H3_CTX1_DXNMA") && !atoi(getenv("HALO_H3_CTX1_DXNMA"))))
	{
		/* (logged: a refused bitmap leaves its shader undrawn) */
		platform_log("h3 level: bitmap %s REFUSED: format 0x%x, %lux%lu, type %d, depth %d", h3_cache_tag_name(cache, tag), (unsigned)format,
			top_w, top_h, (int)image[8], (int)read16(image + 0xA));
		return NONE;
	}
	if (!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resources) & 0xFFFF), &r))
		return NONE;
	req_size = h3_resource_read32(&r, 0);
	opt_size = h3_resource_read32(&r, 0x14);
	optional = r.page[1] != NONE && opt_size > 0;
	/* (512 a side; the Vita's texture cache: 256) */
#ifdef HALO_VITA
	limit = getenv("HALO_H3_MAXIMUM_TEXTURE") ? (unsigned long)atol(getenv("HALO_H3_MAXIMUM_TEXTURE")) : 256;
#else
	limit = getenv("HALO_H3_MAXIMUM_TEXTURE") ? (unsigned long)atol(getenv("HALO_H3_MAXIMUM_TEXTURE")) : 1024;
#endif
	if (limit < 4)
		limit = 4;
	/* (once the bitmaps planned pass the budget - HALO_H3_TEXTURE_BUDGET,
	20 MB: this engine's texture cache is 22 MB and a wide view of the level
	wants most of them at once, the rest drawn as the cache's stand-in when
	it is full - the later ones at half the side, not less than 256: the
	scenario's objects', planned last; the Vita's 256 are not touched) */
	if (limit > 256 && build->bitmap_planned > (getenv("HALO_H3_TEXTURE_BUDGET") ?
		(unsigned long)atol(getenv("HALO_H3_TEXTURE_BUDGET")) : 64UL << 20))
	{
		limit /= 2;
	}
	if (mode == 4)
		limit = 128;
	if (mode == 6)
		limit = 64;
	/* (a bump map: this engine's P8 bump, a byte a texel, 512 a side at most) */
	if (mode == 7 && limit > 512)
		limit = 512;
	convert = !(format >= 14 && format <= 16) || !is_power_of_two(top_w) || !is_power_of_two(top_h) || mode != 0;
	/* (h3/env: an add by the texels' alpha is made on decoded texels) */
	if ((mode == 0 || mode == 3) && bitmap_tint_key && bitmap_add_wanted > 0.0f && bitmap_add_by_alpha)
		convert = TRUE;
	/* (an Xbox 360 map: its top level alone, tiled - the 360 packs its
	smaller levels in its own way -, untiled as it arrives, made again at the
	limit's side when it is more) */
	if (h3_x360)
	{
		unsigned long side = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1;
		unsigned long block = mip_bytes(format, side, side);
		/* (or linear, where its resource says so: h3_x360.h) */
		boolean stored_linear = !(h3_resource_read32(&r, H3X_TEXTURE_TILED_WORD) & H3X_TEXTURE_TILED_BIT);
		unsigned long tiled = stored_linear ? h3x_linear_size((top_w + side - 1) / side, (top_h + side - 1) / side, block) :
			h3x_tiled_extent((top_w + side - 1) / side, (top_h + side - 1) / side, block);

		if (top_w > limit || top_h > limit)
			convert = TRUE;
		level = 0;
		if (optional && tiled <= r.size[1])
		{
			page = r.page[1];
			offset = r.offset[1];
		}
		else if (r.page[0] != NONE && tiled <= r.size[0])
		{
			page = r.page[0];
			offset = r.offset[0];
		}
		else
		{
			platform_log("h3 level: bitmap %s REFUSED: its %s top level (%lu bytes, format 0x%x, %lux%lu) is not in its pages (%lu, %lu)",
				h3_cache_tag_name(cache, tag), stored_linear ? "linear" : "tiled", tiled, (unsigned)format, top_w, top_h,
				(unsigned long)r.size[0], (unsigned long)r.size[1]);
			h3_resource_free(&r);
			return NONE;
		}
		/* (tests: HALO_H3_BITMAP_LOG=part-of-a-path - the 360 bitmap's pages and the top level's place) */
		if (getenv("HALO_H3_BITMAP_LOG") && strstr(h3_cache_tag_name(cache, tag), getenv("HALO_H3_BITMAP_LOG")))
			platform_log("h3 level: bitmap %s: %lux%lu format 0x%x levels %ld flags %02x, %s, tiled %lu; pages %ld (%lu at %lu) %ld (%lu at %lu), "
				"read from %ld at %lu, resource words %08lx %08lx %08lx %08lx %08lx %08lx", h3_cache_tag_name(cache, tag), top_w, top_h, (unsigned)format,
				levels, (unsigned long)image[9], stored_linear ? "linear" : "tiled", tiled, (long)r.page[0], (unsigned long)r.size[0],
				(unsigned long)r.offset[0], (long)r.page[1], (unsigned long)r.size[1], (unsigned long)r.offset[1], (long)page, (unsigned long)offset,
				h3_resource_read32(&r, 0), h3_resource_read32(&r, 4), h3_resource_read32(&r, 8), h3_resource_read32(&r, 0xC),
				h3_resource_read32(&r, 0x10), h3_resource_read32(&r, 0x14));
		/* (tests: HALO_H3_TILE_LOG=1 - each tiled top level that reaches less
		than its padded tiles: before h3x_tiled_extent it was read from the
		wrong page when its optional page held just that much) */
		if (!stored_linear && getenv("HALO_H3_TILE_LOG") && tiled < h3x_tiled_size((top_w + side - 1) / side, (top_h + side - 1) / side, block))
			platform_log("h3 level: bitmap %s %lux%lu format 0x%x: tiles reach %lu of %lu bytes; optional page %lu: %s", h3_cache_tag_name(cache, tag),
				top_w, top_h, (unsigned)format, tiled, h3x_tiled_size((top_w + side - 1) / side, (top_h + side - 1) / side, block),
				optional ? (unsigned long)r.size[1] : 0UL, page == r.page[1] && optional ? "optional" : "required");
		if (getenv("HALO_H3_BITMAP_RAW") && strstr(h3_cache_tag_name(cache, tag), getenv("HALO_H3_BITMAP_RAW")))
			platform_log("h3 level: bitmap %s %lux%lu format 0x%x levels %ld: req %lu opt %lu, pages (%ld %lu) (%ld %lu), top %lu bytes from page %ld",
				h3_cache_tag_name(cache, tag), top_w, top_h, (unsigned)format, levels, req_size, opt_size, (long)r.page[0],
				(unsigned long)r.size[0], (long)r.page[1], (unsigned long)r.size[1], tiled, page);
		h3_resource_free(&r);
		b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
		if (!b)
			return NONE;
		build->bitmaps = b;
		b = &build->bitmaps[build->bitmap_count];
		memset(b, 0, sizeof(*b));
		b->h3_tag = tag;
		b->format = format;
		b->width = (unsigned short)top_w;
		b->height = (unsigned short)top_h;
		b->page = page;
		b->offset = offset;
		b->size = tiled;
		b->x360_tiled = TRUE;
		b->x360_linear = stored_linear;
		b->convert = convert;
		if (convert)
		{
			b->made_width = (unsigned short)side_made(top_w, limit);
			b->made_height = (unsigned short)side_made(top_h, limit);
		}
		goto planned;
	}
	if (convert)
	{
		unsigned long made_w = side_made(top_w, limit), made_h = side_made(top_h, limit);

		for (level = 0; level + 1 < levels && (top_w >> (level + 1)) >= made_w && (top_h >> (level + 1)) >= made_h; level++)
			;
	}
	else
	{
		for (level = 0; level + 1 < levels && ((top_w >> level) > limit || (top_h >> level) > limit); level++)
			;
	}
	/* (the top levels are in the optional page, as many as its bytes make -
	one, or two on a 2048 -, the others in the required one) */
	if (optional)
	{
		unsigned long bytes = 0;

		for (optional_levels = 0; optional_levels < levels && bytes < opt_size; optional_levels++)
		{
			if (level == optional_levels)
				skip = bytes;
			bytes += mip_bytes(format, top_w >> optional_levels, top_h >> optional_levels);
		}
		if (bytes != opt_size)
			optional_levels = 1, skip = 0;
	}
	if (level < optional_levels)
	{
		page = r.page[1];
		offset = r.offset[1] + skip;
		chain = mip_bytes(format, top_w >> level, top_h >> level);
		if (skip + chain > opt_size || skip + chain > r.size[1])
		{
			h3_resource_free(&r);
			return NONE;
		}
	}
	else
	{
		skip = 0;
		for (i = optional_levels; i < level; i++)
			skip += mip_bytes(format, top_w >> i, top_h >> i);
		page = r.page[0];
		offset = r.offset[0] + skip;
		chain = mip_bytes(format, top_w >> level, top_h >> level);
		if (page == NONE || skip + chain > req_size || skip + chain > r.size[0])
		{
			h3_resource_free(&r);
			return NONE;
		}
	}
	h3_resource_free(&r);
	if (getenv("HALO_H3_DEBUG"))
		platform_log("h3 level: bitmap %s mode %d: %lux%lu fmt %d level %ld of %ld, pages %ld %ld, sizes %lu %lu chain %lu skip %lu", h3_cache_tag_name(cache, tag),
			(int)mode, top_w, top_h, (int)format, level, levels, r.page[0], r.page[1], req_size, opt_size, chain, skip);
	b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
	if (!b)
		return NONE;
	build->bitmaps = b;
	b = &build->bitmaps[build->bitmap_count];
	memset(b, 0, sizeof(*b));
	b->h3_tag = tag;
	b->format = format;
	b->width = (unsigned short)(top_w >> level ? top_w >> level : 1);
	b->height = (unsigned short)(top_h >> level ? top_h >> level : 1);
	b->page = page;
	b->offset = offset;
	b->size = chain;
	b->mipmaps = 0;
	b->convert = convert;
	if (convert)
	{
		b->made_width = (unsigned short)side_made(top_w, limit);
		b->made_height = (unsigned short)side_made(top_h, limit);
	}
	/* (DXT as it is: the smaller mips too, when they follow in the same page) */
	if (!convert && page == r.page[0] && level + 1 < levels)
	{
		long m;
		unsigned long more = 0;

		for (m = level + 1; m < levels && (top_w >> m) >= 4 && (top_h >> m) >= 4; m++)
		{
			unsigned long bytes = mip_bytes(format, top_w >> m, top_h >> m);

			if (skip + chain + more + bytes > req_size || skip + chain + more + bytes > r.size[0])
				break;
			more += bytes;
			b->mipmaps++;
		}
		b->size += more;
	}
planned:
	b->mode = mode;
	if ((mode == 0 || mode == 3) && bitmap_tint_key)
	{
		b->tint_key = bitmap_tint_key;
		memcpy(b->material_tint, bitmap_tint_wanted, sizeof(b->material_tint));
		b->material_add = bitmap_add_wanted;
		b->add_by_alpha = bitmap_add_wanted > 0.0f && bitmap_add_by_alpha;
	}
	b->curve = image[0x15];
	b->scale_source = NONE;
	/* (what it will be: a DXT5's bytes at its made sides, its mips a third) */
	build->bitmap_planned += convert ? mip_bytes(16, b->made_width, b->made_height) * 4 / 3 : b->size;
	snprintf(b->path, sizeof(b->path), "h3\\bitmaps\\%s%s", tag_short_name(h3_cache_tag_name(cache, tag)),
		mode == 1 ? " detail" : mode == 2 ? " source" : mode == 6 ? " mean" : mode == 3 ? " lit" : mode == 4 ? " ripples" : mode == 5 ? " bright" :
		mode == 7 ? " bump" : "");
	if (b->tint_key)
	{
		size_t length = strlen(b->path);

		snprintf(b->path + length, sizeof(b->path) - length, " tint %08lx", b->tint_key & 0x3FFFFFFFUL);
		if (b->material_add > 0.0f)
		{
			length = strlen(b->path);
			snprintf(b->path + length, sizeof(b->path) - length, " env %03d%s", (int)(b->material_add * 1000.0f + 0.5f), b->add_by_alpha ? "a" : "");
		}
	}

	return build->bitmap_count++;
}

/* ---------- private code: textures made again */

/* a BC4 (DXT5's alpha) block's 16 values */
H3_ALIGN static void bc4_decode(unsigned char const *block, unsigned char out[16])
{
	unsigned char a0 = block[0], a1 = block[1], values[8];
	unsigned long long bits = 0;
	int i;

	for (i = 0; i < 6; i++)
		bits |= (unsigned long long)block[2 + i] << (8 * i);
	values[0] = a0;
	values[1] = a1;
	for (i = 1; i < 7; i++)
	{
		if (a0 > a1)
			values[1 + i] = (unsigned char)(((7 - i) * a0 + i * a1 + 3) / 7);
		else if (i < 5)
			values[1 + i] = (unsigned char)(((5 - i) * a0 + i * a1 + 2) / 5);
	}
	if (a0 <= a1)
	{
		values[6] = 0;
		values[7] = 255;
	}
	for (i = 0; i < 16; i++)
		out[i] = values[(bits >> (3 * i)) & 7];
}

/* a DXT colour block's 16 RGBA texels (four-colour always: DXT3 and DXT5) */
H3_ALIGN static void bc1_decode(unsigned char const *block, unsigned char out[16][4], boolean dxt1)
{
	unsigned long c0 = (unsigned long)block[0] | ((unsigned long)block[1] << 8);
	unsigned long c1 = (unsigned long)block[2] | ((unsigned long)block[3] << 8);
	unsigned long bits = read32(block + 4);
	unsigned char colors[4][4];
	int i, k;

	colors[0][0] = (unsigned char)(((c0 >> 11) & 31) * 255 / 31);
	colors[0][1] = (unsigned char)(((c0 >> 5) & 63) * 255 / 63);
	colors[0][2] = (unsigned char)((c0 & 31) * 255 / 31);
	colors[1][0] = (unsigned char)(((c1 >> 11) & 31) * 255 / 31);
	colors[1][1] = (unsigned char)(((c1 >> 5) & 63) * 255 / 63);
	colors[1][2] = (unsigned char)((c1 & 31) * 255 / 31);
	colors[0][3] = colors[1][3] = colors[2][3] = colors[3][3] = 255;
	for (k = 0; k < 3; k++)
	{
		if (!dxt1 || c0 > c1)
		{
			colors[2][k] = (unsigned char)((2 * colors[0][k] + colors[1][k] + 1) / 3);
			colors[3][k] = (unsigned char)((colors[0][k] + 2 * colors[1][k] + 1) / 3);
		}
		else
		{
			colors[2][k] = (unsigned char)((colors[0][k] + colors[1][k]) / 2);
			colors[3][k] = 0;
		}
	}
	if (dxt1 && c0 <= c1)
		colors[3][3] = 0;
	for (i = 0; i < 16; i++)
		memcpy(out[i], colors[(bits >> (2 * i)) & 3], 4);
}

/* an image of a format decoded to RGBA (w x h) */
H3_ALIGN static boolean image_decode(unsigned short format, unsigned long w, unsigned long h, unsigned char const *p,
	unsigned long size, unsigned char *rgba)
{
	unsigned long x, y;

	if (size < mip_bytes(format, w, h))
		return FALSE;
	if (format == 14 || format == 15 || format == 16 || format == 31 || (format >= 33 && format <= 39))
	{
		unsigned long bw = (w + 3) / 4, bh = (h + 3) / 4, bx, by;
		unsigned long block_size = format == 15 || format == 16 || format == 33 || format == 39 ? 16 : 8;

		for (by = 0; by < bh; by++)
		{
			for (bx = 0; bx < bw; bx++)
			{
				unsigned char const *block = p + block_size * (by * bw + bx);
				unsigned char texels[16][4], alpha[16];
				int i;

				if (format == 33)
				{
					/* (DXN: x then y, each a BC4 block) */
					unsigned char nx[16], ny[16];

					bc4_decode(block, nx);
					bc4_decode(block + 8, ny);
					for (i = 0; i < 16; i++)
					{
						texels[i][0] = nx[i];
						texels[i][1] = ny[i];
						texels[i][2] = 255;
						texels[i][3] = 255;
					}
				}
				else if (format == 39)
				{
					/* (DXN mono+alpha: a BC4 block of grey, then one of alpha -
					Construct's, Epitaph's panels' diffuse maps; refused before,
					their shaders undrawn) */
					unsigned char grey[16];

					bc4_decode(block, grey);
					bc4_decode(block + 8, alpha);
					for (i = 0; i < 16; i++)
					{
						texels[i][0] = texels[i][1] = texels[i][2] = grey[i];
						texels[i][3] = alpha[i];
					}
				}
				else if (format == 34)
				{
					/* (CTX1, the 360's two-channel normal map: two x y end
					points, a byte each, then two bits a texel - the end points
					and the thirds between -; z made from x and y. Layout after
					Xenia's texture conversion (BSD-3), on the word-swapped
					bytes) */
					unsigned char points[4][2];
					unsigned long bits = (unsigned long)block[4] | ((unsigned long)block[5] << 8) | ((unsigned long)block[6] << 16) |
						((unsigned long)block[7] << 24);
					int c;

					for (c = 0; c < 2; c++)
					{
						points[0][c] = block[c];
						points[1][c] = block[2 + c];
						points[2][c] = (unsigned char)((2 * block[c] + block[2 + c] + 1) / 3);
						points[3][c] = (unsigned char)((block[c] + 2 * block[2 + c] + 1) / 3);
					}
					for (i = 0; i < 16; i++)
					{
						unsigned char const *q = points[(bits >> (2 * i)) & 3];
						float nx = q[0] / 127.5f - 1.0f, ny = q[1] / 127.5f - 1.0f, zz = 1.0f - nx * nx - ny * ny;

						texels[i][0] = q[0];
						texels[i][1] = q[1];
						texels[i][2] = (unsigned char)(127.5f + 127.5f * (zz > 0.0f ? sqrtf(zz) : 0.0f));
						texels[i][3] = 255;
					}
				}
				else if (format == 14)
					bc1_decode(block, texels, TRUE);
				else if (format == 15 || format == 16)
				{
					bc1_decode(block + 8, texels, FALSE);
					if (format == 16)
						bc4_decode(block, alpha);
					else
					{
						for (i = 0; i < 16; i++)
							alpha[i] = (unsigned char)(((block[i / 2] >> (4 * (i & 1))) & 15) * 17);
					}
					for (i = 0; i < 16; i++)
						texels[i][3] = alpha[i];
				}
				else
				{
					/* (one channel: DXT5a's and DXT3a's, grey or alpha) */
					boolean alpha_only = format == 35 || format == 37;

					if (format == 35 || format == 36)
					{
						for (i = 0; i < 16; i++)
							alpha[i] = (unsigned char)(((block[i / 2] >> (4 * (i & 1))) & 15) * 17);
					}
					else
						bc4_decode(block, alpha);
					for (i = 0; i < 16; i++)
					{
						texels[i][0] = texels[i][1] = texels[i][2] = alpha_only ? 255 : alpha[i];
						texels[i][3] = alpha_only ? alpha[i] : 255;
					}
				}
				for (i = 0; i < 16; i++)
				{
					x = bx * 4 + (i & 3);
					y = by * 4 + (i >> 2);
					if (x < w && y < h)
						memcpy(rgba + 4 * (y * w + x), texels[i], 4);
				}
			}
		}
		return TRUE;
	}
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			unsigned char *o = rgba + 4 * (y * w + x);
			unsigned long i = y * w + x;
			unsigned long v;

			switch (format)
			{
				case 10: case 11:
					o[0] = p[4 * i + 2]; o[1] = p[4 * i + 1]; o[2] = p[4 * i]; o[3] = format == 11 ? p[4 * i + 3] : 255;
					break;
				case 0: o[0] = o[1] = o[2] = 255; o[3] = p[i]; break;
				case 1: o[0] = o[1] = o[2] = p[i]; o[3] = 255; break;
				case 2: o[0] = o[1] = o[2] = o[3] = p[i]; break;
				case 3: o[0] = o[1] = o[2] = p[2 * i]; o[3] = p[2 * i + 1]; break;
				case 6:
					v = (unsigned long)p[2 * i] | ((unsigned long)p[2 * i + 1] << 8);
					o[0] = (unsigned char)(((v >> 11) & 31) * 255 / 31); o[1] = (unsigned char)(((v >> 5) & 63) * 255 / 63);
					o[2] = (unsigned char)((v & 31) * 255 / 31); o[3] = 255;
					break;
				case 8:
					v = (unsigned long)p[2 * i] | ((unsigned long)p[2 * i + 1] << 8);
					o[0] = (unsigned char)(((v >> 10) & 31) * 255 / 31); o[1] = (unsigned char)(((v >> 5) & 31) * 255 / 31);
					o[2] = (unsigned char)((v & 31) * 255 / 31); o[3] = (v & 0x8000) ? 255 : 0;
					break;
				case 9:
					v = (unsigned long)p[2 * i] | ((unsigned long)p[2 * i + 1] << 8);
					o[0] = (unsigned char)(((v >> 8) & 15) * 17); o[1] = (unsigned char)(((v >> 4) & 15) * 17);
					o[2] = (unsigned char)((v & 15) * 17); o[3] = (unsigned char)(((v >> 12) & 15) * 17);
					break;
				default:
					return FALSE;
			}
		}
	}
	return TRUE;
}

/* an RGBA image resized (each made texel the average of the source's
texels it covers, bilinear when it is made larger) */
H3_ALIGN static void image_resize_reference(unsigned char const *in, unsigned long w, unsigned long h, unsigned char *out,
	unsigned long nw, unsigned long nh)
{
	unsigned long x, y;

	for (y = 0; y < nh; y++)
	{
		for (x = 0; x < nw; x++)
		{
			float fx0 = (float)x * w / nw, fx1 = (float)(x + 1) * w / nw;
			float fy0 = (float)y * h / nh, fy1 = (float)(y + 1) * h / nh;
			float sum[4] = { 0, 0, 0, 0 }, total = 0.0f;
			long sx, sy;
			int k;

			if (fx1 - fx0 < 1.0f || fy1 - fy0 < 1.0f)
			{
				/* (larger: bilinear at the texel's middle) */
				float cx = (x + 0.5f) * w / nw - 0.5f, cy = (y + 0.5f) * h / nh - 0.5f;
				long x0 = (long)floorf(cx), y0 = (long)floorf(cy);
				float ax = cx - x0, ay = cy - y0;
				long xs[2], ys[2];
				int i, j;

				xs[0] = x0 < 0 ? 0 : x0; xs[1] = x0 + 1 >= (long)w ? (long)w - 1 : x0 + 1;
				ys[0] = y0 < 0 ? 0 : y0; ys[1] = y0 + 1 >= (long)h ? (long)h - 1 : y0 + 1;
				if (xs[0] >= (long)w) xs[0] = (long)w - 1;
				if (ys[0] >= (long)h) ys[0] = (long)h - 1;
				for (j = 0; j < 2; j++)
				{
					for (i = 0; i < 2; i++)
					{
						float weight = (i ? ax : 1.0f - ax) * (j ? ay : 1.0f - ay);

						for (k = 0; k < 4; k++)
							sum[k] += weight * in[4 * (ys[j] * w + xs[i]) + k];
						total += weight;
					}
				}
			}
			else
			{
				for (sy = (long)fy0; sy < (long)ceilf(fy1) && sy < (long)h; sy++)
				{
					float wy = fminf(fy1, (float)sy + 1.0f) - fmaxf(fy0, (float)sy);

					for (sx = (long)fx0; sx < (long)ceilf(fx1) && sx < (long)w; sx++)
					{
						float weight = wy * (fminf(fx1, (float)sx + 1.0f) - fmaxf(fx0, (float)sx));

						if (weight <= 0.0f)
							continue;
						for (k = 0; k < 4; k++)
							sum[k] += weight * in[4 * (sy * w + sx) + k];
						total += weight;
					}
				}
			}
			for (k = 0; k < 4; k++)
				out[4 * (y * nw + x) + k] = (unsigned char)(total > 0.0f ? sum[k] / total + 0.5f : 0);
		}
	}
}

/* image_resize_reference's texels, its sums made in the same order of the
same floats - each column's and row's spans and weights worked once, not at
every texel: the bytes are the same (HALO_H3_RESIZE_CHECK=1 compares the
two). The same sides and half the sides are copies and fours' means */
H3_ALIGN static void image_resize_worked(unsigned char const *in, unsigned long w, unsigned long h, unsigned char *out,
	unsigned long nw, unsigned long nh)
{
	struct resize_axis
	{
		boolean bilinear;            /* the span under a texel: the middle's two, by a */
		long at[2];
		float a;
		long first, count;           /* (box) its texels from first, their weights in weights[] */
		long weight_at;
	};
	struct resize_axis *xs, *ys;
	float *weights;
	long span = (long)(w > nw ? (w + nw - 1) / nw : 1) + 2, spany = (long)(h > nh ? (h + nh - 1) / nh : 1) + 2;
	unsigned long x, y;

	if (nw == w && nh == h)
	{
		/* (one texel of weight 1: v / 1 + 0.5 cut to v) */
		memcpy(out, in, w * h * 4);
		return;
	}
	if (nw * 2 == w && nh * 2 == h)
	{
		/* (four of weight 1: s / 4 + 0.5 cut, exact in floats - (s + 2) / 4) */
		for (y = 0; y < nh; y++)
		{
			unsigned char const *row0 = in + 4 * (2 * y * w), *row1 = row0 + 4 * w;
			unsigned char *o = out + 4 * y * nw;

			for (x = 0; x < nw; x++, row0 += 8, row1 += 8, o += 4)
			{
				int k;

				for (k = 0; k < 4; k++)
					o[k] = (unsigned char)((row0[k] + row0[4 + k] + row1[k] + row1[4 + k] + 2) >> 2);
			}
		}
		return;
	}
	xs = malloc(nw * sizeof(*xs));
	ys = malloc(nh * sizeof(*ys));
	weights = malloc(((size_t)nw * span + (size_t)nh * spany) * sizeof(float));
	if (!xs || !ys || !weights)
	{
		free(xs);
		free(ys);
		free(weights);
		image_resize_reference(in, w, h, out, nw, nh);
		return;
	}
	{
		long next = 0;
		int axis;

		for (axis = 0; axis < 2; axis++)
		{
			unsigned long n = axis ? nh : nw, size = axis ? h : w, i;
			struct resize_axis *a = axis ? ys : xs;

			for (i = 0; i < n; i++)
			{
				float f0 = (float)i * size / n, f1 = (float)(i + 1) * size / n;
				float c = (i + 0.5f) * size / n - 0.5f;
				long c0 = (long)floorf(c), s;

				a[i].bilinear = f1 - f0 < 1.0f;
				a[i].a = c - c0;
				a[i].at[0] = c0 < 0 ? 0 : c0;
				a[i].at[1] = c0 + 1 >= (long)size ? (long)size - 1 : c0 + 1;
				if (a[i].at[0] >= (long)size)
					a[i].at[0] = (long)size - 1;
				a[i].first = (long)f0;
				a[i].count = 0;
				a[i].weight_at = next;
				for (s = (long)f0; s < (long)ceilf(f1) && s < (long)size; s++)
					weights[next + a[i].count++] = fminf(f1, (float)s + 1.0f) - fmaxf(f0, (float)s);
				next += a[i].count;
			}
		}
	}
	for (y = 0; y < nh; y++)
	{
		struct resize_axis const *ay = &ys[y];

		for (x = 0; x < nw; x++)
		{
			struct resize_axis const *ax = &xs[x];
			float sum[4] = { 0, 0, 0, 0 }, total = 0.0f;
			int k;

			if (ax->bilinear || ay->bilinear)
			{
				int i, j;

				for (j = 0; j < 2; j++)
				{
					for (i = 0; i < 2; i++)
					{
						float weight = (i ? ax->a : 1.0f - ax->a) * (j ? ay->a : 1.0f - ay->a);
						unsigned char const *t = in + 4 * (ay->at[j] * w + ax->at[i]);

						for (k = 0; k < 4; k++)
							sum[k] += weight * t[k];
						total += weight;
					}
				}
			}
			else
			{
				long sy, sx;

				for (sy = 0; sy < ay->count; sy++)
				{
					float wy = weights[ay->weight_at + sy];
					unsigned char const *row = in + 4 * ((ay->first + sy) * w + ax->first);

					for (sx = 0; sx < ax->count; sx++)
					{
						float weight = wy * weights[ax->weight_at + sx];

						if (weight <= 0.0f)
							continue;
						for (k = 0; k < 4; k++)
							sum[k] += weight * row[4 * sx + k];
						total += weight;
					}
				}
			}
			for (k = 0; k < 4; k++)
				out[4 * (y * nw + x) + k] = (unsigned char)(total > 0.0f ? sum[k] / total + 0.5f : 0);
		}
	}
	free(xs);
	free(ys);
	free(weights);
}

H3_ALIGN static void image_resize(unsigned char const *in, unsigned long w, unsigned long h, unsigned char *out,
	unsigned long nw, unsigned long nh)
{
	image_resize_worked(in, w, h, out, nw, nh);
	if (getenv("HALO_H3_RESIZE_CHECK"))
	{
		unsigned char *check = malloc(nw * nh * 4);

		if (check)
		{
			image_resize_reference(in, w, h, check, nw, nh);
			platform_log("h3 level: resize %lux%lu to %lux%lu: %s", w, h, nw, nh, memcmp(check, out, nw * nh * 4) ? "DIFFERENT" : "the same");
			free(check);
		}
	}
}

H3_ALIGN static unsigned long rgb565(unsigned char const *c)
{
	return ((unsigned long)(c[0] >> 3) << 11) | ((unsigned long)(c[1] >> 2) << 5) | (c[2] >> 3);
}

/* a 4x4 block encoded: its colours (DXT1's four-colour mode: the ends the
texels' bounding box's along its longest diagonal, each texel the nearest
of the four) and, for DXT5, its alpha (the ends its least and most) */
H3_ALIGN static void block_encode(unsigned char const texels[16][4], unsigned char *out, boolean dxt5)
{
	unsigned char lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 }, ends[2][3];
	unsigned long c0, c1, bits = 0;
	float palette[4][3];
	int i, k;

	if (dxt5)
	{
		unsigned char a_lo = 255, a_hi = 0;
		unsigned long long abits = 0;

		for (i = 0; i < 16; i++)
		{
			if (texels[i][3] < a_lo) a_lo = texels[i][3];
			if (texels[i][3] > a_hi) a_hi = texels[i][3];
		}
		out[0] = a_hi;
		out[1] = a_lo;
		for (i = 0; i < 16; i++)
		{
			unsigned long index;

			if (a_hi == a_lo)
				index = 0;
			else
			{
				/* (a0 > a1: 0 is a0, 1 is a1, 2..7 between, from a0 toward a1) */
				long step = (long)((float)(a_hi - texels[i][3]) * 7.0f / (float)(a_hi - a_lo) + 0.5f);

				index = step == 0 ? 0 : step == 7 ? 1 : (unsigned long)(step + 1);
			}
			abits |= (unsigned long long)index << (3 * i);
		}
		for (i = 0; i < 6; i++)
			out[2 + i] = (unsigned char)(abits >> (8 * i));
		out += 8;
	}
	for (i = 0; i < 16; i++)
	{
		for (k = 0; k < 3; k++)
		{
			if (texels[i][k] < lo[k]) lo[k] = texels[i][k];
			if (texels[i][k] > hi[k]) hi[k] = texels[i][k];
		}
	}
	/* (the diagonal: the box's, its sign per channel by the texels' co-variance with green) */
	{
		float mean[3] = { 0, 0, 0 }, cov[3] = { 0, 0, 0 };

		for (i = 0; i < 16; i++)
			for (k = 0; k < 3; k++)
				mean[k] += texels[i][k] / 16.0f;
		for (i = 0; i < 16; i++)
		{
			float g = texels[i][1] - mean[1];

			for (k = 0; k < 3; k++)
				cov[k] += (texels[i][k] - mean[k]) * g;
		}
		for (k = 0; k < 3; k++)
		{
			boolean flip = k != 1 && cov[k] < 0.0f;

			ends[0][k] = flip ? lo[k] : hi[k];
			ends[1][k] = flip ? hi[k] : lo[k];
		}
	}
	c0 = rgb565(ends[0]);
	c1 = rgb565(ends[1]);
	if (c0 < c1)
	{
		unsigned long swap = c0;

		c0 = c1;
		c1 = swap;
	}
	for (k = 0; k < 3; k++)
	{
		float e0 = k == 0 ? ((c0 >> 11) & 31) * 255.0f / 31.0f : k == 1 ? ((c0 >> 5) & 63) * 255.0f / 63.0f : (c0 & 31) * 255.0f / 31.0f;
		float e1 = k == 0 ? ((c1 >> 11) & 31) * 255.0f / 31.0f : k == 1 ? ((c1 >> 5) & 63) * 255.0f / 63.0f : (c1 & 31) * 255.0f / 31.0f;

		palette[0][k] = e0;
		palette[1][k] = e1;
		palette[2][k] = (2.0f * e0 + e1) / 3.0f;
		palette[3][k] = (e0 + 2.0f * e1) / 3.0f;
	}
	for (i = 0; i < 16; i++)
	{
		float best = 1e30f;
		int choice = 0, j;

		for (j = 0; j < 4; j++)
		{
			float d = 0.0f;

			for (k = 0; k < 3; k++)
				d += (texels[i][k] - palette[j][k]) * (texels[i][k] - palette[j][k]);
			if (d < best)
			{
				best = d;
				choice = j;
			}
		}
		/* (c0 == c1: all the first) */
		if (c0 == c1)
			choice = 0;
		bits |= (unsigned long)choice << (2 * i);
	}
	write16(out, (long)c0);
	write16(out + 2, (long)c1);
	write32(out + 4, bits);
}

/* an RGBA image (power-of-two sides) encoded with its mips down to 4 a
side: DXT5 if any texel is not opaque, else DXT1; the bytes in *out (the
caller frees), its format and mip count */
H3_ALIGN static boolean image_encode(unsigned char *rgba, unsigned long w, unsigned long h, unsigned char **out,
	unsigned long *out_size, unsigned short *format, unsigned short *mipmaps)
{
	boolean dxt5 = FALSE;
	unsigned long i, total = 0, at = 0, mw = w, mh = h;
	unsigned short levels = 0;
	unsigned char *level = rgba;

	for (i = 0; i < w * h && !dxt5; i++)
		dxt5 = rgba[4 * i + 3] < 250;
	for (mw = w, mh = h; ; mw /= 2, mh /= 2)
	{
		total += ((mw + 3) / 4) * ((mh + 3) / 4) * (dxt5 ? 16 : 8);
		if (mw <= 4 || mh <= 4)
			break;
		levels++;
	}
	*out = malloc(total);
	if (!*out)
		return FALSE;
	for (mw = w, mh = h; ; )
	{
		unsigned long bx, by;
		unsigned char *smaller;

		for (by = 0; by < (mh + 3) / 4; by++)
		{
			for (bx = 0; bx < (mw + 3) / 4; bx++)
			{
				unsigned char texels[16][4];
				int t;

				for (t = 0; t < 16; t++)
				{
					unsigned long x = bx * 4 + (t & 3), y = by * 4 + (t >> 2);

					if (x >= mw) x = mw - 1;
					if (y >= mh) y = mh - 1;
					memcpy(texels[t], level + 4 * (y * mw + x), 4);
				}
				block_encode(texels, *out + at, dxt5);
				at += dxt5 ? 16 : 8;
			}
		}
		if (mw <= 4 || mh <= 4)
			break;
		/* (the next mip: 2x2 averaged, in place) */
		smaller = level;
		for (by = 0; by < mh / 2; by++)
		{
			for (bx = 0; bx < mw / 2; bx++)
			{
				int k;

				for (k = 0; k < 4; k++)
				{
					unsigned long sum = level[4 * ((2 * by) * mw + 2 * bx) + k] + level[4 * ((2 * by) * mw + 2 * bx + 1) + k] +
						level[4 * ((2 * by + 1) * mw + 2 * bx) + k] + level[4 * ((2 * by + 1) * mw + 2 * bx + 1) + k];

					smaller[4 * (by * (mw / 2) + bx) + k] = (unsigned char)((sum + 2) / 4);
				}
			}
		}
		mw /= 2;
		mh /= 2;
	}
	*out_size = total;
	*format = dxt5 ? 16 : 14;
	*mipmaps = levels;

	return TRUE;
}

H3_ALIGN static unsigned long morton(unsigned long x, unsigned long y);
H3_ALIGN static boolean menu_rule(struct build const *build, char const *setting);

/* an image made A8R8G8B8 (B G R A in memory), swizzled as this engine's
Xbox textures are, its mips 2x2 averaged - not DXT. A sky's smooth layers
(the main menu's storm, cloud wrap, dome) were DXT1/5: 5-6 bits an end
colour a 4x4 block, and moved from the bake's exposure to the frame's they
showed hard bands and blocky steps. On the desktop (4 bytes a texel), the
main menu's rule (menu_rule: HALO_H3_SKY_ARGB); else image_encode's DXT */
H3_ALIGN static boolean image_encode_argb(unsigned char *rgba, unsigned long w, unsigned long h,
	unsigned char **out, unsigned long *out_size, unsigned short *format, unsigned short *mipmaps)
{
	if (w >= 4 && h >= 4 && !(w & (w - 1)) && !(h & (h - 1)))
	{
		unsigned long total = 0, at = 0, mw, mh, x, y;
		unsigned short levels = 0;
		unsigned char *level = rgba;

		for (mw = w, mh = h; ; mw /= 2, mh /= 2)
		{
			total += mw * mh * 4;
			if (mw <= 4 || mh <= 4)
				break;
			levels++;
		}
		*out = malloc(total);
		if (!*out)
			return FALSE;
		for (mw = w, mh = h; ; )
		{
			unsigned long m = mw < mh ? mw : mh;

			for (y = 0; y < mh; y++)
			{
				for (x = 0; x < mw; x++)
				{
					unsigned char *o = *out + at + 4 * ((x / m + (y / m) * (mw / m)) * m * m + morton(x % m, y % m));
					unsigned char const *t = level + 4 * (y * mw + x);

					o[0] = t[2];
					o[1] = t[1];
					o[2] = t[0];
					o[3] = t[3];
				}
			}
			at += mw * mh * 4;
			if (mw <= 4 || mh <= 4)
				break;
			for (y = 0; y < mh / 2; y++)
			{
				for (x = 0; x < mw / 2; x++)
				{
					int k;

					for (k = 0; k < 4; k++)
						level[4 * (y * (mw / 2) + x) + k] = (unsigned char)((level[4 * ((2 * y) * mw + 2 * x) + k] +
							level[4 * ((2 * y) * mw + 2 * x + 1) + k] + level[4 * ((2 * y + 1) * mw + 2 * x) + k] +
							level[4 * ((2 * y + 1) * mw + 2 * x + 1) + k] + 2) / 4);
				}
			}
			mw /= 2;
			mh /= 2;
		}
		*out_size = total;
		*format = 11;
		*mipmaps = levels;
		if (getenv("HALO_H3_SKY_DEBUG"))
			platform_log("h3 level: a sky image %lux%lu made A8R8G8B8 (%lu bytes)", w, h, total);
		return TRUE;
	}
	return FALSE;
}

H3_ALIGN static boolean image_encode_sky(struct build const *build, unsigned char *rgba, unsigned long w, unsigned long h,
	unsigned char **out, unsigned long *out_size, unsigned short *format, unsigned short *mipmaps)
{
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	if (menu_rule(build, "HALO_H3_SKY_ARGB") && image_encode_argb(rgba, w, h, out, out_size, format, mipmaps))
		return TRUE;
#endif
	return image_encode(rgba, w, h, out, out_size, format, mipmaps);
}

/* a bitmap made here: the sky dome's gradient (4 x 64: zenith at the top,
the horizon at the bottom, then the haze below it), DXT1, written once the
pages are read */
H3_ALIGN static long bitmap_generated(struct build *build, char const *path, short kind)
{
	struct bitmap *b;
	long i;

	for (i = 0; i < build->bitmap_count; i++)
	{
		if (build->bitmaps[i].generated && !strcmp(build->bitmaps[i].path, path))
			return i;
	}
	b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
	if (!b)
		return NONE;
	build->bitmaps = b;
	b = &build->bitmaps[build->bitmap_count];
	memset(b, 0, sizeof(*b));
	b->h3_tag = NONE;
	b->generated = TRUE;
	b->page = NONE;
	b->generated_kind = kind;
	/* (kinds 3 and 4: Halo 3's water's wave slope sheet and environment cube,
	their h3_tag the caller's) */
	b->width = kind == 1 || kind == 4 || kind == 7 || kind == 8 ? 64 : kind == 3 ? 512 : kind == 6 ? 64 : 4;
	b->height = kind == 3 ? 512 : 64;
	b->type = kind == 1 || kind == 4 || kind == 7 || kind == 8 ? 2 : 0;
	snprintf(b->path, sizeof(b->path), "%s", path);

	return build->bitmap_count++;
}

H3_ALIGN static long shader_texture(struct build *build, unsigned long postprocess, long template_tag, char const *name,
	float scale[2]);
H3_ALIGN static boolean bitmap_is_real(struct build *build, long tag);

/* ---------- private code: Halo 3's water (h3_level_water) */

enum { H3_MAXIMUM_WATERS = 8 };

static struct h3_level_water h3_waters[H3_MAXIMUM_WATERS];
static long h3_water_count;
/* (the fit of the water vertices' colour map coordinates to their world x y:
the sums of x x, x y, x, y y, y, 1, then u's and v's with x, y, 1, then u u
and v v) */
static double h3_water_fit[14];

#include "h3_level_parts_state.inc"

H3_ALIGN static boolean water_cube_readable(unsigned char const *image);
H3_ALIGN static unsigned char *bitmap_bytes_now(struct build *build, long tag, unsigned char image[0x30], unsigned long *size);

/* ---------- private code: Halo 3's water splashes (h3_water.h) */

/* (a particle property's function data: big-endian as the 360 stores it,
even in the cache's layout) */
H3_ALIGN static float splash_be_float(unsigned char const *p)
{
	unsigned char s[4] = { p[3], p[2], p[1], p[0] };

	return readf(s);
}

H3_ALIGN static unsigned long splash_be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

/* a particle property (0x20: input, range input, output modifier and its
input bytes, the function's data at 4, its constant at 0x18) read as Halo
3's function (h3_water.h struct h3_water_function) */
H3_ALIGN static void splash_function(struct h3_cache *cache, unsigned long at, struct h3_water_function *f)
{
	unsigned long size = 0, bytes = 0, o = 0x20;
	unsigned char header[4], d[0x140];
	int c;

	memset(f, 0, sizeof(*f));
	f->type = 1;
	f->lo = f->hi = h3_cache_readf(cache, at + 0x18);
	if (!h3_cache_read(cache, at, 4, header))
		return;
	f->input = header[0], f->range = header[1], f->modifier = header[2], f->modifier_input = header[3];
	if (!h3_cache_data(cache, at + 4, &size, &bytes) || size < 0x20)
		return;
	if (size > sizeof(d))
		size = sizeof(d);
	if (!h3_cache_read(cache, bytes, size, d))
		return;
	f->type = d[0];
	f->ranged = d[1] & 1;
	f->colour = d[2];
	f->lo = splash_be_float(d + 4);
	f->hi = splash_be_float(d + 8);
	if (!(fabsf(f->lo) < 1e6f) || !(fabsf(f->hi) < 1e6f))
		f->lo = f->hi = 0.0f;
	/* (a colour's: its first colour at 4, its last at 0x10 - A R G B) */
	if (f->colour)
	{
		for (c = 0; c < 3; c++)
		{
			f->colours[0][c] = d[5 + c] / 255.0f;
			f->colours[1][c] = d[0x11 + c] / 255.0f;
		}
	}
	/* (a curve's: its curves - the ranged one's two - from 0x20) */
	for (c = 0; f->type == 8 && c < 2 && o + 4 <= size; c++)
	{
		unsigned long count = splash_be32(d + o), k;

		o += 4;
		if (count < 1 || count > H3_WATER_FUNCTION_SEGMENTS)
			break;
		for (k = 0; k < count; k++)
		{
			unsigned char kind = d[o];
			/* (kind 10, as the campaign's effects reader found it - h3_effects.inc
			h3fx_segments_value: a cubic of the segment's own 0..1, then its start
			x, its width and a word not read) */
			int terms = kind == 4 ? 2 : kind == 7 ? 4 : kind == 10 ? 7 : 0, t;

			if (!terms || o + 8 + 4 * terms > size)
				break;
			f->segments[c][k].kind = kind;
			f->segments[c][k].end = splash_be_float(d + o + 4);
			for (t = 0; t < terms && t < 4; t++)
				f->segments[c][k].terms[t] = splash_be_float(d + o + 8 + 4 * t);
			f->segments[c][k].start = kind == 10 ? splash_be_float(d + o + 8 + 16) : 0.0f;
			f->segments[c][k].width = kind == 10 ? splash_be_float(d + o + 8 + 20) : 0.0f;
			o += 8 + 4 * terms;
		}
		if (k < count)
			break;
		f->segment_count[c] = (unsigned char)count;
		f->curve_count = (unsigned char)(c + 1);
	}
}

/* (a property's range, for the log: its least and most) */
H3_ALIGN static char const *splash_function_text(struct h3_water_function const *f)
{
	static char text[16][96];
	static int next;
	char *t = text[next++ & 15];

	snprintf(t, 96, "%s%d/%d %.3g..%.3g%s", f->type == 8 ? "curve" : "basic", f->input, f->range, f->lo, f->hi,
		f->ranged ? " ranged" : "");
	return t;
}

/* a render water ripple (rwrd) read */
H3_ALIGN static boolean splash_ripple(struct h3_cache *cache, long tag, struct h3_water_ripple_definition *r)
{
	struct h3_cache_tag t;
	unsigned long a;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'rwrd' || !t.address)
		return FALSE;
	a = t.address;
	r->flags = h3_cache_read32(cache, a);
	r->radius = h3_cache_readf(cache, a + 4);
	r->amplitude = h3_cache_readf(cache, a + 8);
	r->spread = h3_cache_readf(cache, a + 0xC);
	r->bias = h3_cache_readf(cache, a + 0x10);
	r->random = h3_cache_readf(cache, a + 0x14);
	r->duration[1] = h3_cache_readf(cache, a + 0x18);
	r->duration[0] = h3_cache_readf(cache, a + 0x1C);
	r->rise = h3_cache_readf(cache, a + 0x20);
	r->rise_function = h3_cache_read16(cache, a + 0x24);
	r->descend_function = h3_cache_read16(cache, a + 0x26);
	r->phase_speed = h3_cache_readf(cache, a + 0x28);
	r->phase_repeat = h3_cache_readf(cache, a + 0x2C);
	r->pattern[0] = h3_cache_readf(cache, a + 0x30);
	r->pattern[1] = h3_cache_readf(cache, a + 0x34);
	r->pattern_function = h3_cache_read16(cache, a + 0x38);
	r->foam_radius = h3_cache_readf(cache, a + 0x3C);
	r->foam_fade = h3_cache_readf(cache, a + 0x40);
	r->foam_duration = h3_cache_readf(cache, a + 0x44);
	r->foam_function = h3_cache_read16(cache, a + 0x48);
	if (r->duration[0] > r->duration[1])
	{
		float swap = r->duration[0];

		r->duration[0] = r->duration[1], r->duration[1] = swap;
	}
	return r->radius > 0.0f && r->duration[1] > 0.0f;
}

/* a particle (prt3) into its emitters' look: its sprite (its render
method's base_map - parameters at 0x58, 0x3C each: 0 name, 8 bitmap -, made a
bitmap of the level), its bitmap's sequence's sprites (bitm 0x54, 0x40 each:
0x34 sprites, 0x20 each - 0 image, 8 left right top bottom; the prt3's first
sequence at 0x16), its blend (its render method's options, 0x4C: [1] the
blend mode - 1 additive, 8/9 added by alpha, 6 maximum, 7 multiply-add: added;
[6] the black point), its billboard (0x14), appearance (0x10: bit 2 random
starting rotation) and its functions (0x9C colour, 0xBC intensity, 0xDC
alpha, 0x100 frame index) */
H3_ALIGN static long splash_particle(struct build *build, long prt3, struct h3_water_emitter *m)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count = 0, i, bitmap = NONE, options = 0, first_sequence;
	unsigned long params, at;

	m->additive = m->multiply = m->black_point = FALSE;
	m->sprite_count = 0;
	if (prt3 == NONE || !h3_cache_tag_get(cache, prt3, &t) || t.group_tag != 'prt3' || !t.address)
		return NONE;
	if (h3_cache_block(cache, t.address + 0x58, 0x3C, &count, &params))
	{
		for (i = 0; i < count && bitmap == NONE; i++)
		{
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, params + 0x3C * i));

			if (!strcmp(name, "base_map"))
				bitmap = h3_cache_reference(cache, params + 0x3C * i + 8);
		}
	}
	if (h3_cache_block(cache, t.address + 0x4C, 2, &options, &at) && options > 1)
	{
		short blend = h3_cache_read16(cache, at + 2);

		m->additive = blend == 1 || blend == 6 || blend == 7 || blend == 8 || blend == 9;
		m->multiply = blend == 2 || blend == 4;
		m->black_point = options > 6 && h3_cache_read16(cache, at + 2 * 6) != 0;
	}
	m->billboard = h3_cache_read16(cache, t.address + 0x14);
	first_sequence = h3_cache_read16(cache, t.address + 0x16);
	m->random_rotation = (h3_cache_read32(cache, t.address + 0x10) & 4) != 0;
	splash_function(cache, t.address + 0x9C, &m->colour);
	splash_function(cache, t.address + 0xBC, &m->intensity);
	splash_function(cache, t.address + 0xDC, &m->particle_alpha);
	splash_function(cache, t.address + 0x100, &m->frame);
	/* (its sprites: its first sequence's, those of the bitmap's first image;
	its format - 0x60 its images, 0xC of the first: 1 y8, 2 ay8 - a grey one's
	alpha its grey) */
	m->grey = FALSE;
	if (bitmap != NONE && h3_cache_tag_get(cache, bitmap, &t) && t.address)
	{
		long images = 0;
		unsigned long image_at;

		if (h3_cache_block(cache, t.address + 0x60, 0x30, &images, &image_at) && images > 0)
		{
			short format = h3_cache_read16(cache, image_at + 0xC);

			m->grey = format == 1 || format == 2;
		}
	}
	if (bitmap != NONE && h3_cache_tag_get(cache, bitmap, &t) && t.address)
	{
		long sequences = 0, sprites = 0, first = 0;
		unsigned long sequence_at, sprite_at;

		if (h3_cache_block(cache, t.address + 0x54, 0x40, &sequences, &sequence_at) && sequences > 0)
		{
			first = first_sequence >= 0 && first_sequence < sequences ? first_sequence : 0;
			if (h3_cache_block(cache, sequence_at + 0x40 * first + 0x34, 0x20, &sprites, &sprite_at))
			{
				for (i = 0; i < sprites && m->sprite_count < H3_WATER_SPRITES; i++)
				{
					unsigned long s = sprite_at + 0x20 * i;

					if (h3_cache_read16(cache, s) != 0)
						continue;
					m->sprites[m->sprite_count][0] = h3_cache_readf(cache, s + 8);
					m->sprites[m->sprite_count][1] = h3_cache_readf(cache, s + 0xC);
					m->sprites[m->sprite_count][2] = h3_cache_readf(cache, s + 0x10);
					m->sprites[m->sprite_count][3] = h3_cache_readf(cache, s + 0x14);
					m->sprite_count++;
				}
			}
		}
		/* (one sprite over the whole image - a lone import's -: the image) */
		if (m->sprite_count == 1)
			m->sprite_count = 0;
	}
	return bitmap != NONE ? bitmap_for(build, bitmap) : NONE;
}

/* a movement's physics parameters (its movements block: 0x18 each - 0 type,
4 parameters, 0x24 each: 0 id, 4 its property): 0 gravity scale, 1 drag */
H3_ALIGN static void splash_movement(struct h3_cache *cache, unsigned long block, float *gravity, float *drag)
{
	long movements = 0, parameters = 0, i, k;
	unsigned long at, p;

	if (!h3_cache_block(cache, block, 0x18, &movements, &at))
		return;
	for (i = 0; i < movements; i++)
	{
		if (h3_cache_read16(cache, at + 0x18 * i) != 0 || !h3_cache_block(cache, at + 0x18 * i + 4, 0x24, &parameters, &p))
			continue;
		for (k = 0; k < parameters; k++)
		{
			struct h3_water_function f;
			long id = (long)h3_cache_read32(cache, p + 0x24 * k);
			float value;

			splash_function(cache, p + 0x24 * k + 4, &f);
			value = f.ranged ? 0.5f * (f.lo + f.hi) : f.lo;
			if (id == 0)
				*gravity = value;
			else if (id == 1)
				*drag = value;
		}
	}
}

/* one kind's effect (effe: its events' parts - a rwrd - and particle
systems' emitters) or ripple read; no_air: its systems "air only" left out
(a detonation under the water) */
H3_ALIGN static void splash_read(struct build *build, int kind, char const *name, boolean no_air)
{
	struct h3_cache *cache = build->cache;
	struct h3_water_splash s;
	long tag = h3_cache_find_tag(cache, 'effe', name), events = 0, e;
	unsigned long event_at;
	struct h3_cache_tag t;

	memset(&s, 0, sizeof(s));
	snprintf(s.name, sizeof(s.name), "%s", name);
	if (tag == NONE)
	{
		s.has_ripple = splash_ripple(cache, h3_cache_find_tag(cache, 'rwrd', name), &s.ripple);
		if (s.has_ripple)
			h3_water_splash_set(kind, &s);
		else
			platform_log("h3 water: splash %s: not in the map", name);
		return;
	}
	if (!h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + 0x2C, 0x44, &events, &event_at))
		return;
	for (e = 0; e < events; e++)
	{
		unsigned long ev = event_at + 0x44 * e, parts_at, systems_at;
		long parts = 0, systems = 0, p;
		float delay = h3_cache_readf(cache, ev + 0x10);

		if (h3_cache_block(cache, ev + 0x20, 0x60, &parts, &parts_at))
		{
			for (p = 0; p < parts && !s.has_ripple; p++)
				s.has_ripple = splash_ripple(cache, h3_cache_reference(cache, parts_at + 0x60 * p + 0x10), &s.ripple);
		}
		if (!h3_cache_block(cache, ev + 0x38, 0x5C, &systems, &systems_at))
			continue;
		for (p = 0; p < systems; p++)
		{
			unsigned long system = systems_at + 0x5C * p, emitters_at;
			long emitters = 0, k, prt3 = h3_cache_reference(cache, system + 4);
			short environment = h3_cache_read16(cache, system + 0x1A);
			boolean inherit = (h3_cache_read16(cache, system + 0x22) & 0x40) != 0;

			if ((no_air && environment == 1) || !h3_cache_block(cache, system + 0x4C, 0x2F0, &emitters, &emitters_at))
				continue;
			for (k = 0; k < emitters && s.emitter_count < H3_WATER_SPLASH_EMITTERS; k++)
			{
				unsigned long a = emitters_at + 0x2F0 * k;
				struct h3_water_emitter *m = &s.emitters[s.emitter_count];
				unsigned char shape = 0;

				memset(m, 0, sizeof(*m));
				m->bitmap = splash_particle(build, prt3, m);
				m->environment = environment;
				m->inherit_velocity = inherit;
				m->delay = delay > 0.0f && delay < 5.0f ? delay : 0.0f;
				h3_cache_read(cache, a + 4, 1, &shape);
				m->shape = shape;
				splash_function(cache, a + 0x88, &m->radius);
				splash_function(cache, a + 0xA8, &m->angle);
				splash_function(cache, a + 0xE8, &m->start);
				splash_function(cache, a + 0x108, &m->maximum);
				splash_function(cache, a + 0x128, &m->rate);
				splash_function(cache, a + 0x148, &m->life);
				splash_function(cache, a + 0x1C0, &m->velocity);
				splash_function(cache, a + 0x1E0, &m->rotation);
				splash_function(cache, a + 0x200, &m->spin);
				splash_function(cache, a + 0x220, &m->size);
				splash_function(cache, a + 0x240, &m->scale);
				splash_function(cache, a + 0x260, &m->tint);
				splash_function(cache, a + 0x280, &m->alpha);
				splash_function(cache, a + 0x2A0, &m->alpha_black);
				/* (its movement: the template's physics, then its own) */
				m->gravity = 1.0f, m->drag = 0.0f;
				{
					long template_tag = h3_cache_reference(cache, a + 0x168);
					struct h3_cache_tag template_t;

					if (template_tag != NONE && h3_cache_tag_get(cache, template_tag, &template_t) && template_t.address)
						splash_movement(cache, template_t.address + 0x14, &m->gravity, &m->drag);
					splash_movement(cache, a + 0x17C, &m->gravity, &m->drag);
				}
				platform_log("h3 water: splash %s: %s emitter %ld shape %d env %d billboard %d%s%s%s: start %s rate %s life %s radius %s "
					"angle %s speed %s size %s scale %s alpha %s black %s; gravity %.2f drag %.2f delay %.2f, sprite %ld (%d sprites)",
					name, tag_short_name(h3_cache_tag_name(cache, prt3)), k, (int)m->shape, (int)environment, (int)m->billboard,
					m->additive ? " added" : "", m->black_point ? " black-point" : "", inherit ? " inherits" : "",
					splash_function_text(&m->start), splash_function_text(&m->rate), splash_function_text(&m->life),
					splash_function_text(&m->radius), splash_function_text(&m->angle), splash_function_text(&m->velocity),
					splash_function_text(&m->size), splash_function_text(&m->scale), splash_function_text(&m->alpha),
					splash_function_text(&m->alpha_black), m->gravity, m->drag, m->delay, m->bitmap, (int)m->sprite_count);
				if (m->bitmap != NONE)
					s.emitter_count++;
			}
		}
	}
	if (s.has_ripple)
		platform_log("h3 water: splash %s: ripple radius %.3f amplitude %.3f spread %.3f, %.2f..%.2f s, flags %lx, pendulum %.2f %.2f, "
			"pattern %.1f..%.1f, foam %.3f/%.3f %.2f s", name, s.ripple.radius, s.ripple.amplitude, s.ripple.spread, s.ripple.duration[0],
			s.ripple.duration[1], s.ripple.flags, s.ripple.phase_speed, s.ripple.phase_repeat, s.ripple.pattern[0], s.ripple.pattern[1],
			s.ripple.foam_radius, s.ripple.foam_fade, s.ripple.foam_duration);
	h3_water_splash_set(kind, &s);
}

/* the ripple pattern array (the rasterizer globals' default bitmap 11: on
the owner's disc levels\shared\bitmaps\nature\water\water_ripples, an array
of 3 slices of 256x256 A8R8G8B8, each slice's top level a tiled texture of
its own on the 360): each slice's height (its red, signed about 128 - see
HALO_H3_WATER_PATTERN_CHANNEL) made 64 a side into h3_water.c */
H3_ALIGN static void water_ripple_pattern_read(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long rasg = h3_cache_find_tag(cache, 'rasg', "globals\\rasterizer_globals"), count = 0, tag;
	unsigned long at, size = 0, tiled, chain;
	struct h3_cache_tag t;
	unsigned char image[0x30], *bytes, *linear;
	long width, height, slices, k, x, y;
	enum { SIDE = 64 };
	static float heights[8 * SIDE * SIDE];
	int channel = (int)env_float("HALO_H3_WATER_PATTERN_CHANNEL", 2.0f);

	if (rasg == NONE || !h3_cache_tag_get(cache, rasg, &t) || !t.address || !h3_cache_block(cache, t.address, 0x14, &count, &at) || count < 12)
	{
		platform_log("h3 water: no ripple pattern array (rasterizer globals)");
		return;
	}
	tag = h3_cache_reference(cache, at + 0x14 * 11 + 4);
	bytes = bitmap_bytes_now(build, tag, image, &size);
	width = (unsigned short)read16(image + 4), height = (unsigned short)read16(image + 6), slices = image[8];
	if (!bytes || read16(image + 0xC) != 11 || width < SIDE || height < SIDE || slices < 1 || slices > 8)
	{
		platform_log("h3 water: ripple pattern %s not read (%ldx%ld x%ld, format %d, %lu bytes)", h3_cache_tag_name(cache, tag), width, height,
			slices, (int)read16(image + 0xC), size);
		free(bytes);
		return;
	}
	chain = (unsigned long)width * height * 4;
	tiled = h3_x360 ? h3x_tiled_size((unsigned long)width, (unsigned long)height, 4) : chain;
	linear = malloc(chain);
	for (k = 0; linear && k < slices; k++)
	{
		unsigned char const *in = bytes + (unsigned long)k * tiled;

		if ((unsigned long)(k + 1) * tiled > size)
			break;
		if (h3_x360)
		{
			if (!h3x_untile(in, tiled, linear, (unsigned long)width, (unsigned long)height, 4, 4))
				break;
		}
		else
			memcpy(linear, in, chain);
		/* (each texel of the made slice the mean of its square) */
		for (y = 0; y < SIDE; y++)
		{
			for (x = 0; x < SIDE; x++)
			{
				long sx, sy, step = width / SIDE, n = 0;
				float sum = 0.0f;

				for (sy = y * step; sy < (y + 1) * step; sy++)
				{
					for (sx = x * step; sx < (x + 1) * step; sx++, n++)
						sum += linear[(sy * width + sx) * 4 + (channel & 3)];
				}
				heights[(k * SIDE + y) * SIDE + x] = (sum / (float)MAX(n, 1) - 128.0f) / 127.0f;
			}
		}
		/* (the log: each byte's values on a grid of 16 across the slice's
		middle row and down its middle column) */
		if (env_float("HALO_H3_WATER_LOG", 0.0f) > 0.0f)
		{
			int byte;

			for (byte = 0; byte < 4; byte++)
			{
				char line[200];
				int o = 0, i;

				for (i = 0; i < 16; i++)
					o += snprintf(line + o, sizeof(line) - o, "%4d", linear[((height / 2) * width + i * width / 16) * 4 + byte]);
				o += snprintf(line + o, sizeof(line) - o, "  |");
				for (i = 0; i < 16; i++)
					o += snprintf(line + o, sizeof(line) - o, "%4d", linear[((i * height / 16) * width + width / 2) * 4 + byte]);
				platform_log("h3 water: ripple pattern slice %ld byte %d: %s", k, byte, line);
			}
		}
		if (getenv("HALO_H3_WATER_PATTERN_DUMP"))
		{
			char path[512];
			FILE *f;

			snprintf(path, sizeof(path), "%s-%ld.ppm", getenv("HALO_H3_WATER_PATTERN_DUMP"), k);
			if ((f = fopen(path, "wb")) == NULL)
				platform_log("h3 water: %s not written", path);
			if (f != NULL)
			{
				long i;

				fprintf(f, "P6\n%ld %ld\n255\n", width * 2, height);
				for (y = 0; y < height; y++)
				{
					for (x = 0; x < width * 2; x++)
					{
						unsigned char const *texel = linear + (y * width + (x % width)) * 4;
						unsigned char rgb[3];

						/* (left: bytes 1 2 3, right: byte 0 as grey) */
						for (i = 0; i < 3; i++)
							rgb[i] = x < width ? texel[1 + i] : texel[0];
						fwrite(rgb, 1, 3, f);
					}
				}
				fclose(f);
			}
		}
	}
	if (k == slices)
	{
		h3_water_pattern_set(slices, SIDE, heights);
		platform_log("h3 water: ripple pattern %s: %ld slices of %ldx%ld (channel %d)", h3_cache_tag_name(cache, tag), slices, width, height, channel);
	}
	else
		platform_log("h3 water: ripple pattern %s: slice %ld not untiled (%lu bytes, %lu a slice)", h3_cache_tag_name(cache, tag), k, size, tiled);
	free(linear);
	free(bytes);
}

/* every kind's (h3_water.h H3_WATER_SPLASH_*): the material effects' water
entries found on the owner's riverworld.map (work/h3-water/tools/
water_effects.py) and the globals' moving-object ripples */
H3_ALIGN static void water_splashes_read(struct build *build)
{
	static struct { int kind; char const *name; } const kinds[] =
	{
		{ H3_WATER_SPLASH_STEP_WALK, "fx\\material_effects\\objects\\characters\\contact\\walk\\footsteps_water" },
		{ H3_WATER_SPLASH_STEP_RUN, "fx\\material_effects\\objects\\characters\\contact\\run\\footsteps_water" },
		{ H3_WATER_SPLASH_LAND, "fx\\material_effects\\objects\\characters\\contact\\jump_land\\water_land" },
		{ H3_WATER_SPLASH_BODY, "fx\\material_effects\\objects\\characters\\contact\\collision\\collision_water" },
		{ H3_WATER_SPLASH_ROLL, "fx\\material_effects\\objects\\vehicles\\contact\\rolling\\vehicle_water" },
		{ H3_WATER_SPLASH_ROLL_SMALL, "fx\\material_effects\\objects\\vehicles\\contact\\rolling\\vehicle_water_small" },
		{ H3_WATER_SPLASH_VEHICLE_HIT, "fx\\material_effects\\objects\\vehicles\\contact\\collision\\collision_water" },
		{ H3_WATER_SPLASH_VEHICLE_HIT_SMALL, "fx\\material_effects\\objects\\vehicles\\contact\\collision\\collision_water_small" },
		{ H3_WATER_SPLASH_BULLET_SMALL, "fx\\material_effects\\objects\\weapons\\impact\\impact_bullet_small\\liquid" },
		{ H3_WATER_SPLASH_BULLET_MEDIUM, "fx\\material_effects\\objects\\weapons\\impact\\impact_bullet_medium\\liquid" },
		{ H3_WATER_SPLASH_BULLET_LARGE, "fx\\material_effects\\objects\\weapons\\impact\\impact_bullet_large\\liquid" },
		{ H3_WATER_SPLASH_PLASMA_MEDIUM, "fx\\material_effects\\objects\\weapons\\impact\\impact_plasma_medium\\liquid" },
		{ H3_WATER_SPLASH_PLASMA_LARGE, "fx\\material_effects\\objects\\weapons\\impact\\impact_plasma_large\\liquid" },
		{ H3_WATER_SPLASH_EXPLOSION_SMALL, "fx\\material_effects\\objects\\weapons\\impact\\impact_explosion_small\\bounce_water" },
		{ H3_WATER_SPLASH_EXPLOSION_MEDIUM, "fx\\material_effects\\objects\\weapons\\impact\\impact_explosion_medium\\bounce_water" },
		{ H3_WATER_SPLASH_EXPLOSION_LARGE, "fx\\material_effects\\objects\\weapons\\impact\\impact_explosion_large\\bounce_water_wide" },
		{ H3_WATER_SPLASH_TINY, "fx\\material_effects\\objects\\havok\\contact\\collision\\collision_water_tiny" },
		{ H3_WATER_SPLASH_MOVE_SMALL, "fx\\water\\default_small" },
		{ H3_WATER_SPLASH_MOVE_MEDIUM, "fx\\water\\default_medium" },
		{ H3_WATER_SPLASH_MOVE_LARGE, "fx\\water\\default_large" },
		{ H3_WATER_SPLASH_FRAG_DETONATION, "objects\\weapons\\grenade\\frag_grenade\\fx\\detonation" },
		{ H3_WATER_SPLASH_PLASMA_DETONATION, "objects\\weapons\\grenade\\plasma_grenade\\fx\\detonation" },
		{ H3_WATER_SPLASH_EXPLOSION_RIPPLE, "fx\\water\\explosion_medium" },
	};
	int i;

	if (env_float("HALO_H3_WATER_SPLASHES", 1.0f) == 0.0f)
		return;
	for (i = 0; i < (int)(sizeof(kinds) / sizeof(kinds[0])); i++)
		splash_read(build, kinds[i].kind, kinds[i].name, kinds[i].kind == H3_WATER_SPLASH_FRAG_DETONATION || kinds[i].kind == H3_WATER_SPLASH_PLASMA_DETONATION);
	water_ripple_pattern_read(build);
}

/* the water volumes of the scenario's structure BSPs' structure design tags
(h3_water.h: sddt 0x34 instances - 0 group, 4 flow, 0x10 angle, 0x14 planes,
0x20 debug triangles -, every BSP's: they are in world space), into
h3_water's list begun */
H3_ALIGN static void water_volumes_read(struct h3_cache *cache, unsigned long scenario)
{
	long bsp_count = 0, b;
	unsigned long bsps;

	h3_water_begin();
	/* (the objects' water density, object definition 0x1B, by name: the
	weapons, equipment, vehicles and crates the level may make. The
	globals' water material - flotation ratios 0.3 0.7 1.0 1.3 1.7, drag k
	0.5 q 2 e 1.65 on the owner's riverworld.map, Assembly's matg plugin -
	is h3_water.c's defaults: not read here) */
	{
		long n = h3_cache_tag_count(cache), i;

		for (i = 0; i < n; i++)
		{
			struct h3_cache_tag t;
			unsigned char density;

			if (!h3_cache_tag_get(cache, i, &t) || !t.address ||
				(t.group_tag != 'weap' && t.group_tag != 'eqip' && t.group_tag != 'vehi' && t.group_tag != 'bloc'))
			{
				continue;
			}
			if (!h3_cache_read(cache, t.address + 0x1B, 1, &density) || density > 6)
				continue;
			h3_water_density_add(h3_cache_tag_name(cache, i), density);
			if (env_float("HALO_H3_WATER_LOG", 0.0f) > 0.0f && t.group_tag != 'bloc')
				platform_log("h3 water: %s water density %d", h3_cache_tag_name(cache, i), (int)density);
		}
	}
	if (!h3_cache_block(cache, scenario + H3_SCNR(0x18), 0x6C, &bsp_count, &bsps))
		return;
	for (b = 0; b < bsp_count; b++)
	{
		long design = h3_cache_reference(cache, bsps + 0x6C * b + 0x10);
		struct h3_cache_tag t;
		long count = 0, i;
		unsigned long instances;

		if (design == NONE || !h3_cache_tag_get(cache, design, &t) || t.group_tag != 'sddt' || !t.address ||
			!h3_cache_block(cache, t.address + 0x34, 0x2C, &count, &instances))
		{
			continue;
		}
		for (i = 0; i < count; i++)
		{
			unsigned long e = instances + 0x2C * i, planes, triangles;
			long plane_count = 0, triangle_count = 0, k;
			float p[H3_WATER_MAXIMUM_PLANES][4], flow[3], lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };

			if (!h3_cache_block(cache, e + 0x14, 0x10, &plane_count, &planes) || plane_count < 1 ||
				plane_count > H3_WATER_MAXIMUM_PLANES)
			{
				platform_log("h3 water: %s instance %ld: %ld planes: left out", h3_cache_tag_name(cache, design), i, plane_count);
				continue;
			}
			for (k = 0; k < plane_count; k++)
			{
				int c;

				for (c = 0; c < 4; c++)
					p[k][c] = h3_cache_readf(cache, planes + 0x10 * k + 4 * c);
			}
			for (k = 0; k < 3; k++)
				flow[k] = h3_cache_readf(cache, e + 4 + 4 * k);
			if (h3_cache_block(cache, e + 0x20, 0x24, &triangle_count, &triangles))
			{
				for (k = 0; k < triangle_count * 3; k++)
				{
					int c;

					for (c = 0; c < 3; c++)
					{
						float x = h3_cache_readf(cache, triangles + 0xC * k + 4 * c);

						lo[c] = x < lo[c] ? x : lo[c];
						hi[c] = x > hi[c] ? x : hi[c];
					}
				}
			}
			if (!h3_water_add((float const (*)[4])p, plane_count, triangle_count > 0 ? lo : NULL, triangle_count > 0 ? hi : NULL, flow,
				h3_cache_readf(cache, e + 0x10)))
			{
				platform_log("h3 water: %s instance %ld: not added (no surface plane, or the list is full)",
					h3_cache_tag_name(cache, design), i);
			}
		}
	}
}
H3_ALIGN static boolean bitmap_image_header(struct build *build, long tag, unsigned char image[0x30]);

const struct h3_level_water *h3_level_water(long shader_tag_index)
{
	long i;

	for (i = 0; i < h3_water_count_live; i++)
	{
		if (h3_waters_live[i].shader_tag == shader_tag_index)
			return &h3_waters_live[i];
	}
	return NULL;
}

/* (the desktop's device sets it: a custom fragment program's textures past
the device's four stages, d3d8_gl.c) */
void (*halo_custom_fragment_extra)(int slot, int stage, int wrap) = NULL;
/* (and its extra texture from bytes - the water's ripple buffer -, and the
water splashes' sprites drawn into the frame) */
void (*halo_custom_fragment_image)(int slot, int width, int height, const unsigned char *rgba) = NULL;
void (*halo_custom_billboards)(const float *vertices, int vertex_count, int stage, int additive, const float *parameters) = NULL;

const struct h3_level_water *h3_level_water_by_index(long index)
{
	return index >= 0 && index < h3_water_count_live && h3_waters_live[index].shader_tag != NONE ? &h3_waters_live[index] : NULL;
}

/* (rasterizer_xbox_water.c's Halo 3 water pass) water index's own values
packed as its fragment program reads them (u[4..20], u[22].w, u[23];
u[6].w the most light it writes): the caller adds the camera's (u[0..3],
u[9].zw), the fog's (u[21]) and the ripples'; maps[0] its foam, maps[1] its
shape map (NONE). has_base_map: whether its shader has a colour texture.
FALSE if it is not a Halo 3 water (or HALO_H3_WATER_PASS=0) */
boolean h3_level_water_pass_values(long index, float time, int has_base_map, float u[24][4], long maps[2])
{
	const struct h3_level_water *w = h3_level_water_by_index(index);
	static float pass = -1.0f, reflection, cube_gamma, cube_mips, slope_scale, light, debug, fresnel_power;

	if (pass < 0.0f)
	{
		pass = env_float("HALO_H3_WATER_PASS", 1.0f);
		/* (the reflection's strength and the fresnel's power: matched to the
		public Halo 3 captures of Valhalla's river - a grey-green clear water,
		the bed through it, the sky's reflection faint but at grazing angles -
		work/h3-water/ref-web, the notes) */
		reflection = env_float("HALO_H3_WATER_REFLECTION", 1.5f);
		fresnel_power = env_float("HALO_H3_WATER_FRESNEL_POWER", 5.0f);
		cube_gamma = env_float("HALO_H3_WATER_CUBE_GAMMA", 1.0f);
		cube_mips = env_float("HALO_H3_WATER_CUBE_MIPS", -1000.0f);
		slope_scale = env_float("HALO_H3_WATER_SLOPE_SCALE", 1.0f);
		light = env_float("HALO_H3_WATER_LIGHT", 0.0f);
		debug = env_float("HALO_H3_WATER_PASS_DEBUG", 0.0f);
	}
	if (!w || pass == 0.0f)
		return FALSE;
	maps[0] = w->foam_tag;
	maps[1] = w->shape_tag;
	/* the waves: the two transforms (the slope array's scrolled), the time
	warps (a turn of the array each period), the slices */
	memcpy(u[4], w->wave_xform, sizeof(u[4]));
	u[5][0] = w->slope_xform[0], u[5][1] = w->slope_xform[1];
	u[5][2] = w->slope_xform[2] + (float)fmod(w->slope_scroll[0] * time, 1.0);
	u[5][3] = w->slope_xform[3] + (float)fmod(w->slope_scroll[1] * time, 1.0);
	u[6][0] = w->time_warp_period != 0.0f ? (float)fmod(time / w->time_warp_period, 1.0) : 0.0f;
	u[6][1] = w->time_warp_aux_period != 0.0f ? (float)fmod(time / w->time_warp_aux_period, 1.0) : 0.0f;
	if (u[6][0] < 0.0f) u[6][0] += 1.0f;
	if (u[6][1] < 0.0f) u[6][1] += 1.0f;
	u[6][2] = w->slices;
	/* (the most light the water writes: white, or into the frame pass's
	float target what the level's surfaces reach) */
	u[6][3] = h3_frame_enabled() ? 4.0f : 1.0f;
	u[7][0] = w->slope_range[0], u[7][1] = w->slope_range[1], u[7][2] = w->detail_slope_steepness, u[7][3] = w->minimal_wave_disturbance;
	u[8][0] = w->detail_slope_scale[0], u[8][1] = w->detail_slope_scale[1], u[8][2] = w->detail_slope_scale[2];
	u[8][3] = w->wave_visual_damping_distance > 0.0f ? w->wave_visual_damping_distance : 8.0f;
	u[9][0] = w->wave_height, u[9][1] = w->wave_height_aux;
	u[10][0] = w->water_color_pure[0], u[10][1] = w->water_color_pure[1], u[10][2] = w->water_color_pure[2], u[10][3] = w->watercolor_coefficient;
	u[11][0] = w->water_diffuse[0], u[11][1] = w->water_diffuse[1], u[11][2] = w->water_diffuse[2], u[11][3] = w->water_murkiness;
	u[12][0] = w->fresnel_coefficient, u[12][1] = w->reflection_coefficient * reflection;
	u[12][2] = w->sunspot_cut, u[12][3] = w->shadow_intensity_mark;
	u[13][0] = w->refraction_texcoord_shift, u[13][1] = w->refraction_extinct_distance > 0.0f ? w->refraction_extinct_distance : 1000.0f;
	u[13][2] = w->refraction_depth_dominant_ratio, u[13][3] = w->bankalpha_infuence_depth;
	/* (the exposure: 1 - the light on the water, u[23], is the lightmap's,
	already at the bake's exposure (3.96 on Valhalla); the level's exposure
	on top of it made the river a pale opaque teal. HALO_H3_WATER_EXPOSURE
	sets it. The reflection's strength (1.5, x600 the shader's own) matched
	to the captures with it) */
	u[14][0] = w->foam_height, u[14][1] = w->foam_pow, u[14][2] = w->globalshape_infuence_depth, u[14][3] = env_float("HALO_H3_WATER_EXPOSURE", 1.0f);
	u[15][0] = w->foam_xform[0], u[15][1] = w->foam_xform[1];
	u[15][2] = w->foam_xform[2] + (float)fmod(w->foam_scroll[0] * time, 1.0);
	u[15][3] = w->foam_xform[3] + (float)fmod(w->foam_scroll[1] * time, 1.0);
	u[16][0] = w->foam_detail_xform[0], u[16][1] = w->foam_detail_xform[1];
	u[16][2] = w->foam_detail_xform[2] + (float)fmod(w->foam_detail_scroll[0] * time, 1.0);
	u[16][3] = w->foam_detail_xform[3] + (float)fmod(w->foam_detail_scroll[1] * time, 1.0);
	u[17][0] = w->base_map[0], u[17][1] = w->base_map[1], u[17][2] = w->base_map[2], u[17][3] = w->base_map_fitted ? 1.0f : 0.0f;
	u[18][0] = w->base_map[3], u[18][1] = w->base_map[4], u[18][2] = w->base_map[5];
	/* (HALO_H3_WATER_PASS_DEBUG=-1: the views in turn, 3 s each of game time -
	the water, its reflection, the bed, the depth, the fresnel) */
	if (debug < 0.0f)
	{
		static float const views[5] = { 0.0f, 4.0f, 5.0f, 3.0f, 8.0f };

		u[18][3] = views[(long)(time / 3.0f) % 5];
	}
	else
		u[18][3] = debug;
	u[19][0] = (float)w->waveshape, u[19][1] = (float)w->watercolor, u[19][2] = (float)w->reflection, u[19][3] = (float)w->refraction;
	/* (bank alpha: 1 by depth, 2 painted; the global shape: 1 painted, 2 by
	depth; the foam: 2 painted or both - by the waves' height alone, none
	here; whether there is a shape map) */
	u[20][0] = w->bankalpha == 1 ? 1.0f : w->bankalpha == 2 && has_base_map ? 2.0f : 0.0f;
	if (w->watercolor == 1 && !has_base_map)
		u[19][1] = 0.0f;
	u[20][1] = w->global_shape == 1 && w->shape_tag != NONE ? 1.0f : w->global_shape == 2 ? 2.0f : 0.0f;
	u[20][2] = (w->foam == 2 || w->foam == 3) && w->shape_tag != NONE && w->foam_tag != NONE ? 2.0f : 0.0f;
	u[20][3] = w->shape_tag != NONE ? 1.0f : 0.0f;
	/* (no fit of the maps' coordinates - Valhalla's river: error 1.78 -: the
	pass reads the colour and shape maps' means (their smallest levels), not
	their middles - the colour map's middle is the rapid's white. And
	shape map would be read at its middle for the whole water, its foam 0.7
	everywhere, a milky white river. Then no painted foam: Halo 3's foam where
	its ripples flash it; the middle's wave height kept (the waves at full
	height were choppy white).
	HALO_H3_WATER_PAINTED=1 as before) */
	if (!w->base_map_fitted && env_float("HALO_H3_WATER_PAINTED", 0.0f) == 0.0f)
	{
		u[20][2] = 0.0f;
		/* (and its colour not the colour map's - its mean is the rapid's pale
		paint too - but its diffuse colour when it has no pure colour:
		Valhalla's 0.067 0.114 0.137, a dark teal; the bed shows through it
		by the murkiness as in the captures) */
		u[19][1] = 0.0f;
		/* (times HALO_H3_WATER_COLOUR_SCALE, 1) */
		if (u[10][0] + u[10][1] + u[10][2] < 0.01f)
		{
			float scale = env_float("HALO_H3_WATER_COLOUR_SCALE", 1.0f);

			u[10][0] = w->water_diffuse[0] * scale, u[10][1] = w->water_diffuse[1] * scale, u[10][2] = w->water_diffuse[2] * scale;
		}
	}
	u[21][3] = cube_gamma;
	/* (the reflection's most blur: the environment map's own smallest level) */
	u[22][3] = cube_mips > -999.0f ? cube_mips : w->cube_mips;
	u[22][0] = fresnel_power;
	u[23][0] = w->light[0], u[23][1] = w->light[1], u[23][2] = w->light[2];
	u[23][3] = slope_scale;
	if (light > 0.0f)
		u[23][0] = u[23][1] = u[23][2] = light;
	return TRUE;
}

/* a bitmap's first image and its required page's bytes, read now (the
caller's to free); NULL if they cannot be */
H3_ALIGN static unsigned char *bitmap_bytes_now(struct build *build, long tag, unsigned char image[0x30], unsigned long *size)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count, resources_count;
	unsigned long images, resources;
	struct h3_resource r;
	struct h3_page_request request;
	char why[160];

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count < 1 ||
		!h3_cache_read(cache, images, 0x30, image) ||
		!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resources) || resources_count < 1 ||
		!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resources) & 0xFFFF), &r))
	{
		return NULL;
	}
	memset(&request, 0, sizeof(request));
	request.page = r.page[0];
	request.offset = r.offset[0];
	request.size = h3_resource_read32(&r, 0);
	if (request.size > r.size[0])
		request.size = r.size[0];
	/* (an Xbox 360 map's top levels are in the optional page when it has one:
	read from there, tiled - the caller untiles) */
	if (h3_x360 && r.page[1] != NONE && h3_resource_read32(&r, 0x14) > 0)
	{
		request.page = r.page[1];
		request.offset = r.offset[1];
		request.size = h3_resource_read32(&r, 0x14);
		if (request.size > r.size[1])
			request.size = r.size[1];
	}
	h3_resource_free(&r);
	if (request.page == NONE || !request.size || request.size > (64UL << 20) ||
		!h3_cache_pages_read(cache, &request, 1, why, sizeof(why), NULL) || !request.got)
	{
		free(request.out);
		return NULL;
	}
	*size = request.size;
	return request.out;
}

/* (tests, HALO_H3_BITMAP_PAGES=folder: a bitmap's first image header and each of its resource's two pages as
they are on the disc, written there as NAME.header / NAME.page0 / NAME.page1) */
H3_ALIGN static void bitmap_pages_dump(struct build *build, long tag, char const *name)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count, resources_count, k;
	unsigned long images, resources;
	unsigned char image[0x30];
	struct h3_resource r;
	char file[256], why[160];
	FILE *f;

	if (!getenv("HALO_H3_BITMAP_PAGES") || tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count < 1 || !h3_cache_read(cache, images, 0x30, image) ||
		!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resources) || resources_count < 1 ||
		!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resources) & 0xFFFF), &r))
	{
		return;
	}
	snprintf(file, sizeof(file), "%s/%s.header", getenv("HALO_H3_BITMAP_PAGES"), name);
	if ((f = fopen(file, "wb")) != NULL)
	{
		fwrite(image, 1, 0x30, f);
		fclose(f);
	}
	platform_log("h3 level: bitmap pages %s: images %ld, resource words %lu %lu %lu %lu %lu %lu, pages (%ld +%lu %lu) (%ld +%lu %lu)", name, count,
		(unsigned long)h3_resource_read32(&r, 0), (unsigned long)h3_resource_read32(&r, 4), (unsigned long)h3_resource_read32(&r, 8),
		(unsigned long)h3_resource_read32(&r, 0xC), (unsigned long)h3_resource_read32(&r, 0x10), (unsigned long)h3_resource_read32(&r, 0x14),
		(long)r.page[0], (unsigned long)r.offset[0], (unsigned long)r.size[0], (long)r.page[1], (unsigned long)r.offset[1], (unsigned long)r.size[1]);
	for (k = 0; k < 2; k++)
	{
		struct h3_page_request request;

		memset(&request, 0, sizeof(request));
		request.page = r.page[k];
		request.offset = r.offset[k];
		request.size = r.size[k];
		if (request.page == NONE || !request.size || request.size > (64UL << 20) ||
			!h3_cache_pages_read(cache, &request, 1, why, sizeof(why), NULL) || !request.got)
		{
			free(request.out);
			continue;
		}
		snprintf(file, sizeof(file), "%s/%s.page%ld", getenv("HALO_H3_BITMAP_PAGES"), name, k);
		if ((f = fopen(file, "wb")) != NULL)
		{
			fwrite(request.out, 1, request.size, f);
			fclose(f);
		}
		free(request.out);
	}
	h3_resource_free(&r);
}

/* a terrain's composite base map: its blend map and overlay read and kept,
its materials' textures (the overlay's detail maps, or their own base maps)
as grey details; NONE if it has no blend map */
H3_ALIGN static long bitmap_composite(struct build *build, unsigned long postprocess, long template_tag, char const *name)
{
	long base[4], detail[4], blend, i, count = 0, first_base = NONE;
	float base_scale[4][2], detail_scale[4][2], blend_scale[2];
	boolean overlay = TRUE;
	struct bitmap *b;
	long index;

	blend = shader_texture(build, postprocess, template_tag, "blend_map", blend_scale);
	for (i = 0; i < 4; i++)
	{
		static char const *const base_names[4] = { "base_map_m_0", "base_map_m_1", "base_map_m_2", "base_map_m_3" };
		static char const *const detail_names[4] = { "detail_map_m_0", "detail_map_m_1", "detail_map_m_2", "detail_map_m_3" };

		base[i] = shader_texture(build, postprocess, template_tag, base_names[i], base_scale[i]);
		detail[i] = shader_texture(build, postprocess, template_tag, detail_names[i], detail_scale[i]);
		/* (a material may be off, a later one on: Valhalla's _m_0 and _m_2;
		each blend channel is its material's) */
		if (base[i] == NONE)
			continue;
		if (count && base[i] != first_base)
			overlay = FALSE;
		if (!bitmap_is_real(build, detail[i]))
			overlay = FALSE;
		if (!count)
			first_base = base[i];
		count++;
	}
	if (count < 2)
		overlay = FALSE;
	if (getenv("HALO_H3_DEBUG"))
		platform_log("h3 level: terrain %s: blend %ld, %ld materials: %ld %ld %ld %ld overlay %d", name, blend, count, base[0],
			base[1], base[2], base[3], (int)overlay);
	if (blend == NONE || count < 1)
		return NONE;
	/* (one real material - the others Halo 3's default grey -: no composite,
	the material drawn as a plain environment shader. Valhalla's distant
	hills, its distant cliff map alone at 10 and two grey defaults, came out
	of the composite one flat grey slab) */
	{
		long real = 0;

		for (i = 0; i < 4; i++)
			real += base[i] != NONE && bitmap_is_real(build, base[i]);
		if (real <= 1 && base[0] != NONE && bitmap_is_real(build, base[0]))
			return NONE;
	}
	b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
	if (!b)
		return NONE;
	build->bitmaps = b;
	index = build->bitmap_count++;
	b = &build->bitmaps[index];
	memset(b, 0, sizeof(*b));
	b->h3_tag = NONE;
	b->composite = TRUE;
	b->page = NONE;
	snprintf(b->path, sizeof(b->path), "h3\\bitmaps\\%s terrain", name);
	for (i = 0; i < 6; i++)
		b->sources[i] = NONE;
	for (i = 0; i < 4; i++)
		b->detail_sources[i] = NONE;
	/* (the sources: bitmap_for_mode may move the bitmaps: indices only) */
	{
		long sources[6], details[4];
		float scales[4];

		sources[0] = overlay ? bitmap_for_mode(build, first_base, 2) : NONE;
		sources[1] = bitmap_for_mode(build, blend, 2);
		for (i = 0; i < 4; i++)
		{
			long texture = base[i] != NONE ? (overlay ? detail[i] : base[i]) : NONE;

			scales[i] = base[i] != NONE ? (overlay ? detail_scale[i][0] : base_scale[i][0]) : 1.0f;
			sources[2 + i] = texture != NONE && bitmap_is_real(build, texture) ? bitmap_for_mode(build, texture, 1) : NONE;
			if (sources[2 + i] != NONE && !overlay)
				build->bitmaps[sources[2 + i]].keep = TRUE;
		}
		/* (no overlay: each material's base map is drawn as its detail;
		Halo 3's detail map tints it, by its mean colour - mode 6, read for
		its mean alone) */
		for (i = 0; i < 4; i++)
			details[i] = !overlay && base[i] != NONE && detail[i] != NONE && bitmap_is_real(build, detail[i]) ?
				bitmap_for_mode(build, detail[i], 6) : NONE;
		if (sources[1] != NONE)
			build->bitmaps[sources[1]].not_colour = TRUE;
		b = &build->bitmaps[index];
		memcpy(b->detail_sources, details, sizeof(details));
		memcpy(b->sources, sources, sizeof(sources));
		memcpy(b->source_scales, scales, sizeof(scales));
	}
	if (b->sources[1] == NONE)
		return NONE;
	b->width = build->bitmaps[b->sources[1]].made_width;
	b->height = build->bitmaps[b->sources[1]].made_height;
	b->made_width = b->width;
	b->made_height = b->height;

	return index;
}

/* ---------- private code: shaders */

/* a render method's postprocess texture named name: its bitmap tag (NONE)
and its transform's scale */
H3_ALIGN static long shader_texture(struct build *build, unsigned long postprocess, long template_tag, char const *name,
	float scale[2])
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, texture_count, constant_count, i;
	unsigned long names, textures, constants;

	scale[0] = scale[1] = 1.0f;
	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x10, H3_TEXTURE_SIZE, &texture_count, &textures) ||
		!h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants))
	{
		return NONE;
	}
	for (i = 0; i < name_count && i < texture_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			unsigned char const *texture = h3_cache_at(cache, textures + H3_TEXTURE_SIZE * i, H3_TEXTURE_SIZE);
			signed char transform = texture ? (signed char)texture[H3_TEXTURE_TRANSFORM] : -1;

			if (!texture)
				return NONE;
			if (transform >= 0 && transform < constant_count)
			{
				scale[0] = h3_cache_readf(cache, constants + 0x10 * transform);
				scale[1] = h3_cache_readf(cache, constants + 0x10 * transform + 4);
				if (!(scale[0] > 0.001f && scale[0] < 1000.0f))
					scale[0] = 1.0f;
				if (!(scale[1] > 0.001f && scale[1] < 1000.0f))
					scale[1] = 1.0f;
			}
			return h3_cache_tag_from_datum(cache, read32(texture + 0xC));
		}
	}
	return NONE;
}

/* a render method's float parameter named name (its template's parameters
at 0x48, its float constants one each in that order - a texture's its
transform - when there are as many; FALSE when not) */
H3_ALIGN static boolean shader_constant(struct build *build, unsigned long postprocess, long template_tag, char const *name,
	float value[4])
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, constant_count, i;
	unsigned long names, constants;

	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants) || constant_count != name_count)
	{
		return FALSE;
	}
	for (i = 0; i < name_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			int k;

			for (k = 0; k < 4; k++)
				value[k] = h3_cache_readf(cache, constants + 0x10 * i + 4 * k);
			return TRUE;
		}
	}
	return FALSE;
}


/* a render method's parameter's largest value its animation reaches (the
postprocess's functions at 0x5C, 0x24 each - the kind at 0, the function's
bytes at 0x10: its type at 0, its range at 4 and 8 -, routed to parameters
by the table at 0x50: the function its third byte, the parameter its last);
FALSE when none drives it. kind: the function's kind wanted, -1 any */
H3_ALIGN static boolean shader_animated_most(struct build *build, unsigned long postprocess, long template_tag, char const *wanted,
	long kind_wanted, float *most)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, function_count, route_count, i;
	unsigned long names, functions, routes;
	boolean found = FALSE;

	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x5C, 0x24, &function_count, &functions) ||
		!h3_cache_block(cache, postprocess + 0x50, 4, &route_count, &routes))
	{
		return FALSE;
	}
	for (i = 0; i < function_count; i++)
	{
		unsigned char e[0x24], d[0x20];
		unsigned long size = 0, at = 0;
		long r, parameter = NONE;

		if (!h3_cache_read(cache, functions + 0x24 * i, sizeof(e), e) ||
			!h3_cache_data(cache, functions + 0x24 * i + 0x10, &size, &at) || size < 0xC || !h3_cache_read(cache, at, 0xC, d))
		{
			continue;
		}
		for (r = 0; r < route_count && parameter == NONE; r++)
		{
			unsigned char route[4];

			if (h3_cache_read(cache, routes + 4 * r, 4, route) && route[2] == i)
				parameter = route[3];
		}
		if (parameter == NONE || parameter >= name_count ||
			strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * parameter)), wanted))
		{
			continue;
		}
		if (kind_wanted >= 0 && (long)read32(e) != kind_wanted)
			continue;
		{
			/* (the function's bytes are as the 360 stores them: big-endian) */
			union { unsigned long u; float f; } lo, hi;
			float a, b, m;

			lo.u = (unsigned long)d[4] << 24 | (unsigned long)d[5] << 16 | (unsigned long)d[6] << 8 | d[7];
			hi.u = (unsigned long)d[8] << 24 | (unsigned long)d[9] << 16 | (unsigned long)d[10] << 8 | d[11];
			a = fabsf(lo.f);
			b = fabsf(hi.f);
			m = a > b ? a : b;

			if (m < 1e6f && (!found || m > *most))
				*most = m;
			found = TRUE;
		}
	}
	return found;
}

/* The main menu's sky explosions flash: each fx_explosion_* material's channels' alphas (and its
intensity) are functions of time - a curve of straight pieces over a period of 40 seconds: dark,
a burst in a thirtieth of a second, then a fade over a quarter to six seconds, each material at
its own moment. The function's bytes (big-endian as the 360 stores them): its type at 0 (8, a
curve), its range at 4 and 8, its pieces' count at 0x20, a piece 16 bytes from 0x24: its kind at
0 (4: a line), the end of its span at 4, the line's slope and offset at 8 and 12 (the value a x +
b, of the range). The level's bake cannot play them, so each such product's source texels and
curves are kept here, past the make, and h3_menu_scene.c makes the map again as it changes
(h3_level_menu_flash_bytes). */
enum { H3_MENU_FLASHES = 8, H3_MENU_CURVE_PIECES = 8 };
struct h3_menu_curve
{
	boolean present;
	float period, low, high;
	short count;
	float end[H3_MENU_CURVE_PIECES], slope[H3_MENU_CURVE_PIECES], offset[H3_MENU_CURVE_PIECES];
};
static struct h3_menu_flash
{
	char path[128];
	unsigned long w, h;
	unsigned char *source;       /* (w x h texels: the illumination map's red, green, blue) */
	float colour[3][3];          /* (a channel's colour times the intensity's constant and the scale) */
	float alpha[3], intensity;   /* (the constants, where no function drives them) */
	struct h3_menu_curve alpha_curve[3], intensity_curve;
	float exposure, background;  /* (the sky's exposure; the sky's light the layer is added over, < 0: none) */
	float extinction[3];         /* (its light through the sky's atmosphere: sky_haze_write's) */
	boolean argb;                /* (made A8R8G8B8, else DXT) */
	float made[3][3];
	boolean made_once;
	/* (the main menu's storm's wall, product option 104: its channels' colours and its intensity
	periodic functions - h3_menu_wave -, read with this engine's periodic functions; the light of
	its channels alone, black where they are dark - the wall's albedo is the shader's first map) */
	struct h3_menu_wave
	{
		boolean present;
		float period;            /* (the function's time: seconds a cycle of its input) */
		short function;          /* (the periodic function: 8 noise, 10 wander ...) */
		float frequency, phase, low, high;
		short colours;           /* (a colour's: 2, 3 or 4 colours along its value; 0: a value in range) */
		float colour[4][3];
		float range[2];
	} wave[4];                   /* (channels a, b, c; the intensity) */
	boolean waves;
} h3_menu_flashes[H3_MENU_FLASHES];
static long h3_menu_flash_count;

/* the main menu's player's armour maps (bitmap_change_color's, the custom games lobby's Spartan's
and Elite's): each one's texels kept as they are before the dye - the base times its detail and
its light's gain, square root, half (2 is 255); the change colour map's primary and secondary
masks - so the front end can make it again in other colours (h3_level_menu_armor_bytes: the
settings' appearance screens). The records outlive the makes, as the flashes'. */
enum { H3_MENU_ARMORS = 40 };
static struct h3_menu_armor
{
	char path[128];
	unsigned long w, h;
	unsigned char *source;       /* (w x h texels, 5 bytes each: r g b, primary, secondary) */
	boolean argb;
} h3_menu_armors[H3_MENU_ARMORS];
static long h3_menu_armor_count;

H3_ALIGN static float h3_menu_curve_at(struct h3_menu_curve const *c, float seconds, float constant)
{
	float phase, value = 0.0f;
	short k;

	if (!c->present || c->period <= 0.0f)
		return constant;
	phase = fmodf(seconds, c->period) / c->period;
	for (k = 0; k < c->count; k++)
	{
		if (phase <= c->end[k] || k == c->count - 1)
		{
			value = c->slope[k] * phase + c->offset[k];
			break;
		}
	}
	value = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
	return c->low + value * (c->high - c->low);
}

/* a render method's parameter's function, a curve of lines over a period (shader_animated_most's
walk): FALSE when none drives it or it is not such a curve */
H3_ALIGN static boolean shader_function_curve(struct build *build, unsigned long postprocess, long template_tag, char const *wanted,
	struct h3_menu_curve *curve)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, function_count, route_count, i;
	unsigned long names, functions, routes;

	memset(curve, 0, sizeof(*curve));
	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x5C, 0x24, &function_count, &functions) ||
		!h3_cache_block(cache, postprocess + 0x50, 4, &route_count, &routes))
	{
		return FALSE;
	}
	for (i = 0; i < function_count; i++)
	{
		unsigned char e[0x24], d[0x24 + 16 * H3_MENU_CURVE_PIECES];
		unsigned long size = 0, at = 0, pieces;
		long r, parameter = NONE;
		short k;

		if (!h3_cache_read(cache, functions + 0x24 * i, sizeof(e), e) ||
			!h3_cache_data(cache, functions + 0x24 * i + 0x10, &size, &at) || size < 0x24 + 16 || size > sizeof(d) ||
			!h3_cache_read(cache, at, size, d))
		{
			continue;
		}
		for (r = 0; r < route_count && parameter == NONE; r++)
		{
			unsigned char route[4];

			if (h3_cache_read(cache, routes + 4 * r, 4, route) && route[2] == i)
				parameter = route[3];
		}
		if (parameter == NONE || parameter >= name_count ||
			strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * parameter)), wanted))
		{
			continue;
		}
		pieces = (unsigned long)d[0x20] << 24 | (unsigned long)d[0x21] << 16 | (unsigned long)d[0x22] << 8 | d[0x23];
		if (d[0] != 8 || pieces < 1 || pieces > H3_MENU_CURVE_PIECES || 0x24 + 16 * pieces > size)
		{
			platform_log("h3 level: %s's function is not a curve of lines (type %d, %lu pieces): held", wanted, (int)d[0], pieces);
			continue;
		}
#define H3_BE_FLOAT(p, out) do { union { unsigned long u; float f; } v_; v_.u = (unsigned long)(p)[0] << 24 | (unsigned long)(p)[1] << 16 | \
	(unsigned long)(p)[2] << 8 | (p)[3]; (out) = v_.f; } while (0)
		H3_BE_FLOAT(d + 4, curve->low);
		H3_BE_FLOAT(d + 8, curve->high);
		curve->period = readf(e + 0xC);
		curve->count = (short)pieces;
		for (k = 0; k < curve->count; k++)
		{
			unsigned char const *piece = d + 0x24 + 16 * k;

			H3_BE_FLOAT(piece + 4, curve->end[k]);
			H3_BE_FLOAT(piece + 8, curve->slope[k]);
			H3_BE_FLOAT(piece + 12, curve->offset[k]);
			if (piece[0] != 4)
			{
				/* (not a line: its offset held) */
				curve->slope[k] = 0.0f;
			}
		}
#undef H3_BE_FLOAT
		curve->present = curve->period > 0.0f;
		return curve->present;
	}
	return FALSE;
}

/* a render method's parameter's function of a kind (0 a value, 1 a colour, 5 / 6 a translation along
x / y ...; -1 any): its period and its first bytes, big-endian as the 360 stores them
(shader_animated_most's walk) */
H3_ALIGN static boolean shader_function_bytes(struct build *build, unsigned long postprocess, long template_tag, char const *wanted,
	long kind_wanted, float *period, unsigned char *bytes, unsigned long room, unsigned long *got)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, function_count, route_count, i;
	unsigned long names, functions, routes;

	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x5C, 0x24, &function_count, &functions) ||
		!h3_cache_block(cache, postprocess + 0x50, 4, &route_count, &routes))
	{
		return FALSE;
	}
	for (i = 0; i < function_count; i++)
	{
		unsigned char e[0x24];
		unsigned long size = 0, at = 0;
		long r, parameter = NONE;

		if (!h3_cache_read(cache, functions + 0x24 * i, sizeof(e), e) || !h3_cache_data(cache, functions + 0x24 * i + 0x10, &size, &at) || size < 0x20)
			continue;
		for (r = 0; r < route_count && parameter == NONE; r++)
		{
			unsigned char route[4];

			if (h3_cache_read(cache, routes + 4 * r, 4, route) && route[2] == i)
				parameter = route[3];
		}
		if (parameter == NONE || parameter >= name_count ||
			strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * parameter)), wanted))
		{
			continue;
		}
		if (kind_wanted >= 0 && (long)read32(e) != kind_wanted)
			continue;
		if (size > room)
			size = room;
		if (!h3_cache_read(cache, at, size, bytes))
			continue;
		*period = readf(e + 0xC);
		*got = size;
		return TRUE;
	}
	return FALSE;
}

H3_ALIGN static float be_float(unsigned char const *p)
{
	union { unsigned long u; float f; } v;

	v.u = (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
	return v.f;
}

/* a render method's parameter's periodic function (a function's bytes: its type at 0 - 3, periodic
-, its colours' count at 2 and the colours at 4 (A R G B a byte each; two colours are the first
and the last, three the first, second and last), or a value's range at 4 and 8; then at 0x20 the
periodic function, at 0x24 its frequency, phase, least and most) */
H3_ALIGN static boolean shader_function_wave(struct build *build, unsigned long postprocess, long template_tag, char const *wanted, long kind,
	struct h3_menu_wave *wave)
{
	unsigned char d[0x40];
	unsigned long got = 0;
	float period = 0.0f;
	int j, c;

	memset(wave, 0, sizeof(*wave));
	if (!shader_function_bytes(build, postprocess, template_tag, wanted, kind, &period, d, sizeof(d), &got) || got < 0x34 || d[0] != 3 || period <= 0.0f)
		return FALSE;
	wave->period = period;
	wave->function = (short)d[0x20];
	wave->frequency = be_float(d + 0x24);
	wave->phase = be_float(d + 0x28);
	wave->low = be_float(d + 0x2C);
	wave->high = be_float(d + 0x30);
	if (kind == 1)
	{
		wave->colours = (short)(d[2] < 2 ? 2 : d[2] > 4 ? 4 : d[2]);
		for (j = 0; j < 4; j++)
			for (c = 0; c < 3; c++)
				wave->colour[j][c] = (float)d[4 + 4 * j + 1 + c] / 255.0f;
	}
	else
	{
		wave->range[0] = be_float(d + 4);
		wave->range[1] = be_float(d + 8);
	}
	wave->present = TRUE;
	return TRUE;
}

real periodic_function_evaluate(short function_type, real input);
H3_ALIGN static float detail_multiplier_drawn(void);

/* a wave's value at a time, 0..1 (its periodic function between its least and most, held to 0..1) */
H3_ALIGN static float h3_menu_wave_at(struct h3_menu_wave const *wave, float seconds)
{
	float v = (float)periodic_function_evaluate(wave->function, seconds / wave->period * wave->frequency + wave->phase);

	v = wave->low + v * (wave->high - wave->low);
	return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

/* (and its colour there: along its two, three or four colours; linear light, the colours as stored squared) */
H3_ALIGN static void h3_menu_wave_colour(struct h3_menu_wave const *wave, float seconds, float *out)
{
	float v = h3_menu_wave_at(wave, seconds), t;
	float const *a, *b;
	int c;

	if (wave->colours <= 2)
		a = wave->colour[0], b = wave->colour[3], t = v;
	else if (wave->colours == 3)
		a = v < 0.5f ? wave->colour[0] : wave->colour[1], b = v < 0.5f ? wave->colour[1] : wave->colour[3], t = v < 0.5f ? v * 2.0f : v * 2.0f - 1.0f;
	else
	{
		int piece = v >= 1.0f ? 2 : (int)(v * 3.0f);

		a = wave->colour[piece], b = wave->colour[piece + 1], t = v * 3.0f - (float)piece;
	}
	for (c = 0; c < 3; c++)
	{
		float x = a[c] + (b[c] - a[c]) * t;

		out[c] = x * x;
	}
}

/* (the main menu's storm as its render methods draw it - HALO_H3_MENU_STORM_LAYERS, 1: its rings
two maps, the base and its sliding detail; its wall drawn, its channels flashing. 0: round 8's) */
H3_ALIGN static boolean menu_storm_layers(struct build *build)
{
	return build->menu_level && env_float("HALO_H3_MENU_STORM_LAYERS", 1.0f) != 0.0f;
}

H3_ALIGN static boolean menu_storm_ring(struct build *build, char const *name)
{
	return menu_storm_layers(build) && (!strcmp(name, "storm_outer") || !strcmp(name, "storm_mid") || !strcmp(name, "storm_inner"));
}

/* a render method template's option in a category (its name's numbers:
shader_templates\_A_B_C..., A the albedo's, B the bump mapping's ...); -1 */
H3_ALIGN static int template_option(struct build *build, long template_tag, int category)
{
	char const *name = tag_short_name(h3_cache_tag_name(build->cache, template_tag));
	int i;

	for (i = 0; *name && i <= category; i++)
	{
		if (*name != '_')
			return -1;
		name++;
		if (i == category)
			return atoi(name);
		while (*name && *name != '_')
			name++;
	}
	return -1;
}

H3_ALIGN static boolean bitmap_is_real(struct build *build, long tag);

/* (h3/env) the light an opaque material's environment map gives back, as a
share of the light that falls on it: this engine draws no environment map
on its environment shader, so a reflective material - Epitaph's Forerunner
panels, two-lobe phong with a dynamic environment map, env share 0.5 x
specular 0.4..1 of a dark base map - was drawn as its dark base alone. The
dynamic environment map is the surroundings' light, so its mean is about
the light at the surface: the reflection is folded into the base map as
specular_coefficient x environment_map_specular_contribution x
env_tint_color (their mean), times the light (bitmap_tables adds it in
linear light; by the texel's alpha where the specular mask is the base's
alpha: returned negative). Not for materials without an environment map.
HALO_H3_ENV_AS_LIGHT: its scale (0: none, as before) */
H3_ALIGN static boolean menu_cube_light(struct build *build, long tag, float light[3]);
H3_ALIGN static float material_env_share(struct build *build, unsigned long postprocess, long template_tag)
{
	float scale = env_float("HALO_H3_ENV_AS_LIGHT", 1.0f), coefficient[4], contribution[4], tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, share;
	int env = template_option(build, template_tag, 5), model = template_option(build, template_tag, 4);

	/* (round 11: on the main menu a single lobe phong material (7) too - the Ark's dome, the plain under the cliff:
	its Forerunner lines are its specular mask (the base's alpha) under its own sky cube, and with its diffuse half
	alone it was a flat sea. Other levels' single lobe phong materials are left as they were: not looked at.
	HALO_H3_MENU_ARK_ENV=0: as before) */
	if (scale <= 0.0f || env <= 0 || (model != 1 && model != 2 && !(model == 7 && build->menu_level && env_float("HALO_H3_MENU_ARK_ENV", 1.0f) != 0.0f)) ||
		!shader_constant(build, postprocess, template_tag, "specular_coefficient", coefficient) ||
		!shader_constant(build, postprocess, template_tag, "environment_map_specular_contribution", contribution))
	{
		return 0.0f;
	}
	shader_constant(build, postprocess, template_tag, "env_tint_color", tint);
	share = scale * coefficient[0] * contribution[0] * (tint[0] + tint[1] + tint[2]) / 3.0f;
	share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
	/* (round 12: the Ark's dome's environment map is not the surroundings' light at the surface but its own sky
	cube (ark_cheap_sky_cubemap, a per-pixel static map): what it gives back is the cube's light toward the
	horizon - the dome is seen at a grazing angle from the cliff - times the tint and the coefficients, whatever
	falls on the dome. As a share of the light that does fall on it (the menu's fake lightmap's on level ground,
	menu_light_up) it is several times round 11's: the plain brighter than its diffuse half, its lines - the
	mask's gaps - dark on it, as the 360's captures. HALO_H3_MENU_ARK_CUBE=0: round 11's share; n: the cube's
	light times n) */
	if (model == 7 && build->menu_level && env_float("HALO_H3_MENU_ARK_CUBE", 1.0f) > 0.0f)
	{
		float cube[3], cube_scale[2], sum = 0.0f;
		int k;

		if (menu_cube_light(build, shader_texture(build, postprocess, template_tag, "environment_map", cube_scale), cube))
		{
			for (k = 0; k < 3; k++)
				sum += coefficient[0] * contribution[0] * tint[k] * cube[k] / menu_light_up[k];
			platform_log("h3 level: a single lobe phong material: its cube's light toward the horizon %.3f %.3f %.3f, its environment share %.3f of the light on it (was %.3f)",
				cube[0], cube[1], cube[2], sum / 3.0f * env_float("HALO_H3_MENU_ARK_CUBE", 1.0f), share);
			share = scale * sum / 3.0f * env_float("HALO_H3_MENU_ARK_CUBE", 1.0f);
			/* (its other mirrored light, under the same mask: the single lobe phong's area specular - the
			lightprobe's light about the mirror direction, taken as the light on the surface (INFERRED, as the
			dynamic environment maps above) - times specular_coefficient x area_specular_contribution x
			specular_tint: 0.6 x 0.6 x 0.82. The analytical highlight (the sun's, x 2) is not drawn: from
			the cliff the low sun's half vector is 66 degrees off the dome's normal.
			HALO_H3_MENU_ARK_AREA=0: none) */
			{
				float area[4], specular_tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

				if (shader_constant(build, postprocess, template_tag, "area_specular_contribution", area))
				{
					shader_constant(build, postprocess, template_tag, "specular_tint", specular_tint);
					share += scale * coefficient[0] * area[0] * (specular_tint[0] + specular_tint[1] + specular_tint[2]) / 3.0f *
						env_float("HALO_H3_MENU_ARK_AREA", 1.0f);
				}
			}
			share = share < 0.0f ? 0.0f : share > 8.0f ? 8.0f : share;
			platform_log("h3 level: a single lobe phong material: its mirrored share %.3f of the light on it, by its mask", share);
		}
	}
	/* (negative: by the base's alpha, the specular mask from the diffuse) */
	return template_option(build, template_tag, 3) == 1 ? -share : share;
}

H3_ALIGN static unsigned char *bitmap_bytes_now(struct build *build, long tag, unsigned char image[0x30], unsigned long *size);
H3_ALIGN static boolean water_cube_readable(unsigned char const *image);

/* (round 12) a cube map's light toward the horizon: the mean of its four side faces' top levels (linear: its
colours squared, as this engine draws a map), read as the water's cube is (bitmap_water_cube_write: six face
chains). FALSE when it is not read. HALO_H3_MENU_CUBE_PPM=1: each face written, cube-NAME-N.ppm, in the data folder */
H3_ALIGN static boolean menu_cube_light(struct build *build, long tag, float light[3])
{
	unsigned char image[0x30];
	unsigned long size = 0, chain = 0, n;
	unsigned char *bytes = tag != NONE ? bitmap_bytes_now(build, tag, image, &size) : NULL;
	unsigned long side = bytes ? (unsigned short)read16(image + 4) : 0;
	unsigned short format = bytes ? (unsigned short)read16(image + 0xC) : 0;
	long levels = bytes ? 1 + image[0x14] : 0, k;
	unsigned char *rgba = side ? malloc(side * side * 4) : NULL, *linear = NULL;
	unsigned long tile = 0, top = 0;
	double sum[3] = { 0.0, 0.0, 0.0 };
	long counted = 0;
	int face;

	for (k = 0; k < levels; k++)
		chain += mip_bytes(format, side >> k, side >> k);
	if (!bytes || !rgba || !water_cube_readable(image) || size < 6 * chain)
	{
		platform_log("h3 level: cube %s: not read (%lu bytes of %lu, format %d, side %lu, %ld levels)", h3_cache_tag_name(build->cache, tag),
			size, 6 * chain, (int)format, side, levels);
		free(bytes);
		free(rgba);
		return FALSE;
	}
	/* (an Xbox 360 map's cube: the six faces' top levels, each tiled as a texture of its own in whole 32 x 32 block
	tiles - bitmap_water_cube_write's reading, round 12) */
	if (h3_x360 && env_float("HALO_H3_X360_CUBE", 1.0f) != 0.0f)
	{
		unsigned long unit = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1, block = mip_bytes(format, unit, unit);
		unsigned long across = (side + unit - 1) / unit;

		tile = h3x_tiled_size(across, across, block);
		top = mip_bytes(format, side, side);
		linear = top && size >= 5 * tile + h3x_tiled_extent(across, across, block) ? malloc(top) : NULL;
	}
	for (face = 0; face < 6; face++)
	{
		double face_sum[3] = { 0.0, 0.0, 0.0 };

		if (linear)
		{
			unsigned long unit = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1, block = mip_bytes(format, unit, unit);
			unsigned long across = (side + unit - 1) / unit, have = size - (unsigned long)face * tile;

			if (!h3x_untile(bytes + (unsigned long)face * tile, have < tile ? have : tile, linear, across, across, block, block == 4 && unit == 1 ? 4 : 2) ||
				!image_decode(format, side, side, linear, top, rgba))
			{
				continue;
			}
		}
		else if (!image_decode(format, side, side, bytes + (unsigned long)face * chain, chain, rgba))
			continue;
		for (n = 0; n < side * side; n++)
			for (k = 0; k < 3; k++)
				face_sum[k] += (rgba[4 * n + k] / 255.0) * (rgba[4 * n + k] / 255.0);
		{
			double alpha = 0.0;
			unsigned char low = 255, high = 0;

			for (n = 0; n < side * side; n++)
			{
				alpha += rgba[4 * n + 3];
				low = rgba[4 * n + 3] < low ? rgba[4 * n + 3] : low;
				high = rgba[4 * n + 3] > high ? rgba[4 * n + 3] : high;
			}
			platform_log("h3 level: cube %s face %d: light %.3f %.3f %.3f, alpha %.0f (%d..%d), format %d side %lu", tag_short_name(h3_cache_tag_name(build->cache, tag)), face,
				face_sum[0] / (side * side), face_sum[1] / (side * side), face_sum[2] / (side * side), alpha / (side * side), (int)low, (int)high,
				(int)format, side);
		}
		if (getenv("HALO_H3_MENU_CUBE_PPM"))
		{
			char file[320];
			FILE *f;

			snprintf(file, sizeof(file), "cube-%s-%d.ppm", tag_short_name(h3_cache_tag_name(build->cache, tag)), face);
			if ((f = fopen(file, "wb")) != NULL)
			{
				fprintf(f, "P6 %lu %lu 255\n", side, side);
				for (n = 0; n < side * side; n++)
					fwrite(rgba + 4 * n, 1, 3, f);
				fclose(f);
			}
		}
		/* (D3D's order: +x -x +y -y +z -z; Halo 3's up is z: the sides are the first four) */
		if (face < 4)
		{
			for (k = 0; k < 3; k++)
				sum[k] += face_sum[k] / (side * side);
			counted++;
		}
	}
	free(bytes);
	free(rgba);
	free(linear);
	if (!counted)
		return FALSE;
	for (k = 0; k < 3; k++)
		light[k] = (float)(sum[k] / counted);
	return TRUE;
}

/* a render method's albedo of maps made one map (a blended material - this
engine's transparent shader takes one): Halo 3's albedo option (albedo.fx,
read for its rules) of the base, detail and second detail at their scales
over the base's; NONE when its option is not one of these: 0 default (base
x detail x 4.59, alpha their product), 1 detail blend (the details blended
by the base's alpha), 7 two detail and 9 two detail black point (base x
detail x detail 2 x 4.59 squared; 9's alpha the base's black point) */
H3_ALIGN static long bitmap_product(struct build *build, int option, long base_tag, float const *base_scale, long detail_tag,
	float const *detail_scale, long detail2_tag, float const *detail2_scale)
{
	struct bitmap *b;
	long index, sources[3];
	int i;

	if (option == 101 || option == 102 || option == 103 || option == 104)
	{
		/* (a self-illumination map alone, tinted: no detail) */
		if (getenv("HALO_H3_NO_PRODUCT") || base_tag == NONE)
			return NONE;
	}
	else if (getenv("HALO_H3_NO_PRODUCT") || base_tag == NONE || !bitmap_is_real(build, detail_tag) ||
		!(option == 0 || option == 1 || option == 7 || option == 9 || option == 100 || option == 105) ||
		((option == 1 || (option >= 7 && option < 100)) && detail2_tag == NONE))
	{
		return NONE;
	}
	for (i = 0; i < build->bitmap_count; i++)
	{
		struct bitmap const *o = &build->bitmaps[i];

		if (o->product && o->product_option == option && option < 100 && o->sources[3] == base_tag && o->sources[4] == detail_tag &&
			o->sources[5] == (option ? detail2_tag : NONE))
		{
			return i;
		}
	}
	sources[0] = bitmap_for_mode(build, base_tag, 2);
	sources[1] = option >= 101 && option != 105 ? NONE : bitmap_for_mode(build, detail_tag, 2);
	sources[2] = option && option < 100 ? bitmap_for_mode(build, detail2_tag, 2) : NONE;
	if (sources[0] == NONE || ((option < 101 || option == 105) && sources[1] == NONE) || (option && option < 100 && sources[2] == NONE))
		return NONE;
	b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
	if (!b)
		return NONE;
	build->bitmaps = b;
	index = build->bitmap_count++;
	b = &build->bitmaps[index];
	memset(b, 0, sizeof(*b));
	b->h3_tag = NONE;
	b->composite = TRUE;
	b->product = TRUE;
	b->product_option = (short)option;
	b->page = NONE;
	b->scale_source = NONE;
	b->shader = NONE;
	for (i = 0; i < 4; i++)
		b->detail_sources[i] = NONE;
	b->sources[0] = sources[0];
	b->sources[1] = sources[1];
	b->sources[2] = sources[2];
	b->sources[3] = base_tag;
	b->sources[4] = detail_tag;
	b->sources[5] = option && option < 100 ? detail2_tag : NONE;
	b->source_scales[0] = detail_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
	b->source_scales[1] = detail_scale[1] / (base_scale[1] > 0.0f ? base_scale[1] : 1.0f);
	b->source_scales[2] = option && option < 100 && detail2_scale ? detail2_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f) : 1.0f;
	b->source_scales[3] = option && option < 100 && detail2_scale ? detail2_scale[1] / (base_scale[1] > 0.0f ? base_scale[1] : 1.0f) : 1.0f;
	b->product_tint[0] = b->product_tint[1] = b->product_tint[2] = 1.0f;
	b->needs_alpha = TRUE;
	/* (its maps' alpha kept for it: a map no shader draws the alpha of is
	read opaque, and the product's alpha - the base's times the detail's -
	came out 1 everywhere: the main menu's cloud wrap a solid band with a
	hard top. The main menu's rule, menu_rule: HALO_H3_PRODUCT_ALPHA) */
	if (option < 100 && menu_rule(build, "HALO_H3_PRODUCT_ALPHA"))
	{
		for (i = 0; i < 3; i++)
			if (sources[i] != NONE)
				build->bitmaps[sources[i]].needs_alpha = TRUE;
	}
	if (option == 105)
		build->bitmaps[sources[0]].needs_alpha = TRUE;
	snprintf(b->path, sizeof(b->path), "h3\\bitmaps\\%s %s", tag_short_name(h3_cache_tag_name(build->cache, base_tag)),
		option >= 100 ? "illumination" : "albedo");

	return index;
}

/* a main menu lobby character's armour albedo made one map (product option 110): the base
(times its detail, times the detail multiplier) times the player's primary colour where the
change colour map's red is set and the secondary where its green is - Halo 3's albedo
two_change_color (albedo.fx's rule: lerp(1, primary, map.r) x lerp(1, secondary, map.g)).
The colours: HALO_H3_PLAYER_COLOR and HALO_H3_PLAYER_COLOR2 (RRGGBB; steel 5E6A73, Halo
3's default, both - this engine's profile holds no Halo 3 colours: a STAND-IN), times
HALO_H3_MENU_ARMOR (3: a STAND-IN for the armour's specular and environment light, which this
engine's opaque shader does not draw - at 1 the Spartans were near black against the reference) */
H3_ALIGN static long bitmap_change_color(struct build *build, long base_tag, long change_tag, long detail_tag, float detail_u, float detail_v,
	float diffuse)
{
	struct bitmap *b;
	long index, sources[3];
	unsigned long colours[2];
	int i, k;

	if (getenv("HALO_H3_NO_PRODUCT"))
		return NONE;
	for (i = 0; i < build->bitmap_count; i++)
	{
		struct bitmap const *o = &build->bitmaps[i];

		if (o->product && o->product_option == 110 && o->sources[3] == base_tag && o->sources[4] == change_tag && o->sources[5] == detail_tag &&
			fabsf(o->product_tint[0] - diffuse * menu_armor_gain() * character_armor_gain) < 1e-4f &&
			o->character_own_colours == character_colours_set)
			return i;
	}
	sources[0] = bitmap_for_mode(build, base_tag, 2);
	sources[1] = bitmap_for_mode(build, change_tag, 2);
	sources[2] = detail_tag != NONE ? bitmap_for_mode(build, detail_tag, 2) : NONE;
	if (sources[0] == NONE || sources[1] == NONE || (detail_tag != NONE && sources[2] == NONE))
		return NONE;
	b = realloc(build->bitmaps, (build->bitmap_count + 1) * sizeof(*b));
	if (!b)
		return NONE;
	build->bitmaps = b;
	index = build->bitmap_count++;
	b = &build->bitmaps[index];
	memset(b, 0, sizeof(*b));
	b->h3_tag = NONE;
	b->composite = TRUE;
	b->product = TRUE;
	b->product_option = 110;
	b->page = NONE;
	b->scale_source = NONE;
	b->shader = NONE;
	for (i = 0; i < 4; i++)
		b->detail_sources[i] = NONE;
	b->sources[0] = sources[0];
	b->sources[1] = sources[1];
	b->sources[2] = sources[2];
	b->sources[3] = base_tag;
	b->sources[4] = change_tag;
	b->sources[5] = detail_tag;
	b->source_scales[0] = b->source_scales[1] = 1.0f;
	b->source_scales[2] = detail_u;
	b->source_scales[3] = detail_v;
	colours[0] = getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;
	colours[1] = getenv("HALO_H3_PLAYER_COLOR2") ? strtoul(getenv("HALO_H3_PLAYER_COLOR2"), NULL, 16) : 0x5E6A73UL;
	for (k = 0; k < 3; k++)
	{
		b->product_tint[k] = diffuse * menu_armor_gain() * character_armor_gain;
		for (i = 0; i < 2; i++)
		{
			float c = (float)((colours[i] >> (16 - 8 * k)) & 0xFF) / 255.0f;

			/* (lit per pixel: the player's colours are the pass's - the map undyed) */
			if (menu_pixel_light())
				c = 1.0f;

			/* (a character that is not the player's - the campaign lobby's Chief -: its object's own
			change colours, read by the prop's maker) */
			if (character_colours_set)
				c = character_colours[i][k];
			b->channel_tints[i][k] = c * c;
		}
	}
	b->character_own_colours = character_colours_set;
	/* (marked: the flat dye is not for it) */
	b->tint_key = 0x80000002UL;
	snprintf(b->path, sizeof(b->path), "h3\\bitmaps\\%s armour%s", tag_short_name(h3_cache_tag_name(build->cache, base_tag)),
		character_colours_set ? " own" : "");
	/* (the player's: its texels kept for another dye. HALO_H3_MENU_ARMOR_LIVE=0: not kept) */
	if (!character_colours_set && env_float("HALO_H3_MENU_ARMOR_LIVE", 1.0f) != 0.0f && !menu_pixel_light())
	{
		long slot;

		for (slot = 0; slot < h3_menu_armor_count && strcmp(h3_menu_armors[slot].path, b->path); slot++)
			;
		if (slot < H3_MENU_ARMORS)
		{
			struct h3_menu_armor *armor = &h3_menu_armors[slot];

			if (slot < h3_menu_armor_count)
				free(armor->source);
			memset(armor, 0, sizeof(*armor));
			snprintf(armor->path, sizeof(armor->path), "%s", b->path);
			if (slot == h3_menu_armor_count)
				h3_menu_armor_count++;
			b->armor = (short)(slot + 1);
		}
	}
	return index;
}

/* a Halo 3 water shader's (shader_water) own values gathered for this
engine's Halo 3 water pass (rasterizer_xbox_water.c, the desktop's): its
options (the template's name: wave shape, water colour, reflection,
refraction, bank alpha, appearance, global shape, foam), its parameters by
name, its animated ones' periods (the postprocess's functions at 0x5C, 0x24
each: the kind at 0 - 0 a value, 5 and 6 a transform's x and y translation -,
the period in seconds at 0xC, the function's bytes at 0x10 - an identity
from the value at 4 to the one at 8; the parameter each drives the last
byte of its entry in the table at 0x50), its wave slope array as a sheet
and its environment cube. The water's index + 1; 0 if it cannot be drawn so
(no slope array or cube read: the level's water as before) */
H3_ALIGN static short water_gather(struct build *build, struct shader *s, unsigned long postprocess, long template_tag)
{
	struct h3_cache *cache = build->cache;
	struct h3_level_water *w;
	struct h3_cache_tag template_info;
	float v[4], unused[2];
	long slope_tag, cube_tag, function_count = 0, route_count = 0, name_count = 0, i;
	unsigned long functions = 0, routes = 0, names = 0;
	char path[256];

	if (h3_water_count >= H3_MAXIMUM_WATERS || env_float("HALO_H3_WATER", 1.0f) == 0.0f)
		return 0;
	w = &h3_waters[h3_water_count];
	memset(w, 0, sizeof(*w));
	w->shader_tag = w->foam_tag = w->shape_tag = NONE;
	w->waveshape = template_option(build, template_tag, 0);
	w->watercolor = template_option(build, template_tag, 1);
	w->reflection = template_option(build, template_tag, 2);
	w->refraction = template_option(build, template_tag, 3);
	w->bankalpha = template_option(build, template_tag, 4);
	w->global_shape = template_option(build, template_tag, 6);
	w->foam = template_option(build, template_tag, 7);
	slope_tag = shader_texture(build, postprocess, template_tag, "wave_slope_array", unused);
	cube_tag = shader_texture(build, postprocess, template_tag, "environment_map", unused);
	{
		unsigned char image[0x30];

		/* (the maps as this reads them: 16 slices of 128, two bytes a texel;
		a cube of A8R8G8B8) */
		if (slope_tag != NONE && (!bitmap_image_header(build, slope_tag, image) || read16(image + 4) != 128 || read16(image + 6) != 128 ||
				image[8] != 16 || read16(image + 0xC) != 22))
		{
			slope_tag = NONE;
		}
		if (cube_tag != NONE && (!bitmap_image_header(build, cube_tag, image) || !water_cube_readable(image)))
		{
			platform_log("h3 level: water: environment map %s: %dx%d type %d format %d - not read here", h3_cache_tag_name(cache, cube_tag),
				(int)read16(image + 4), (int)read16(image + 6), (int)read16(image + 0xA), (int)read16(image + 0xC));
			cube_tag = NONE;
		}
		/* (its environment map's own levels under the first: Halo 3 blurs the
		reflection no further than the map's smallest level) */
		w->cube_mips = cube_tag != NONE ? (float)image[0x14] : 16.0f;
	}
	if (w->waveshape != 0 || slope_tag == NONE || w->reflection != 1 || cube_tag == NONE)
	{
		platform_log("h3 level: water: %s: not drawn as Halo 3's (wave shape %d, reflection %d, slope array %s, environment map %s)",
			tag_short_name(h3_cache_tag_name(cache, template_tag)), w->waveshape, w->reflection, slope_tag == NONE ? "none" : "there",
			cube_tag == NONE ? "none" : "there");
		return 0;
	}
#define WATER_VALUE(name, field, fallback) field = shader_constant(build, postprocess, template_tag, name, v) ? v[0] : (fallback)
#define WATER_XFORM(name, field) \
	if (shader_constant(build, postprocess, template_tag, name, v)) memcpy(field, v, sizeof(v)); \
	else field[0] = field[1] = 1.0f, field[2] = field[3] = 0.0f
	WATER_XFORM("wave_displacement_array", w->wave_xform);
	WATER_XFORM("wave_slope_array", w->slope_xform);
	WATER_XFORM("foam_texture", w->foam_xform);
	WATER_XFORM("foam_texture_detail", w->foam_detail_xform);
	WATER_VALUE("slope_range_x", w->slope_range[0], 1.0f);
	WATER_VALUE("slope_range_y", w->slope_range[1], 1.0f);
	WATER_VALUE("detail_slope_scale_x", w->detail_slope_scale[0], 1.0f);
	WATER_VALUE("detail_slope_scale_y", w->detail_slope_scale[1], 1.0f);
	WATER_VALUE("detail_slope_scale_z", w->detail_slope_scale[2], 1.0f);
	WATER_VALUE("detail_slope_steepness", w->detail_slope_steepness, 0.0f);
	WATER_VALUE("wave_height", w->wave_height, 1.0f);
	WATER_VALUE("wave_height_aux", w->wave_height_aux, 1.0f);
	WATER_VALUE("wave_visual_damping_distance", w->wave_visual_damping_distance, 8.0f);
	WATER_VALUE("minimal_wave_disturbance", w->minimal_wave_disturbance, 0.0f);
	WATER_VALUE("watercolor_coefficient", w->watercolor_coefficient, 1.0f);
	WATER_VALUE("water_murkiness", w->water_murkiness, 1.0f);
	WATER_VALUE("fresnel_coefficient", w->fresnel_coefficient, 0.1f);
	WATER_VALUE("reflection_coefficient", w->reflection_coefficient, 1.0f);
	WATER_VALUE("sunspot_cut", w->sunspot_cut, 1.0f);
	WATER_VALUE("shadow_intensity_mark", w->shadow_intensity_mark, 0.0f);
	WATER_VALUE("refraction_texcoord_shift", w->refraction_texcoord_shift, 0.0f);
	WATER_VALUE("refraction_extinct_distance", w->refraction_extinct_distance, 1000.0f);
	WATER_VALUE("refraction_depth_dominant_ratio", w->refraction_depth_dominant_ratio, 1.0f);
	WATER_VALUE("bankalpha_infuence_depth", w->bankalpha_infuence_depth, 0.0f);
	WATER_VALUE("globalshape_infuence_depth", w->globalshape_infuence_depth, 0.0f);
	WATER_VALUE("foam_height", w->foam_height, 0.0f);
	WATER_VALUE("foam_pow", w->foam_pow, 1.0f);
	if (shader_constant(build, postprocess, template_tag, "water_color_pure", v))
		memcpy(w->water_color_pure, v, 12);
	if (shader_constant(build, postprocess, template_tag, "water_diffuse", v))
		memcpy(w->water_diffuse, v, 12);
#undef WATER_VALUE
#undef WATER_XFORM
	/* the animated parameters */
	if (h3_cache_tag_get(cache, template_tag, &template_info) &&
		h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) &&
		h3_cache_block(cache, postprocess + 0x5C, 0x24, &function_count, &functions) &&
		h3_cache_block(cache, postprocess + 0x50, 4, &route_count, &routes))
	{
		for (i = 0; i < function_count; i++)
		{
			unsigned char e[0x24], d[0x20];
			unsigned long size = 0, at = 0;
			long kind, r, parameter = NONE;
			float period, span, rate;
			char const *name;

			if (!h3_cache_read(cache, functions + 0x24 * i, sizeof(e), e) ||
				!h3_cache_data(cache, functions + 0x24 * i + 0x10, &size, &at) || size < 0xC || !h3_cache_read(cache, at, 0xC, d))
			{
				continue;
			}
			for (r = 0; r < route_count && parameter == NONE; r++)
			{
				unsigned char route[4];

				if (h3_cache_read(cache, routes + 4 * r, 4, route) && route[2] == i)
					parameter = route[3];
			}
			kind = (long)read32(e);
			period = readf(e + 0xC);
			span = readf(d + 8) - readf(d + 4);
			if (parameter == NONE || parameter >= name_count || d[0] != 0 || !(period > 0.0f) || span == 0.0f)
				continue;
			name = h3_cache_string(cache, h3_cache_read32(cache, names + 4 * parameter));
			rate = span / period;
			if (kind == 0 && !strcmp(name, "time_warp"))
				w->time_warp_period = 1.0f / rate;
			else if (kind == 0 && !strcmp(name, "time_warp_aux"))
				w->time_warp_aux_period = 1.0f / rate;
			else if ((kind == 5 || kind == 6) && !strcmp(name, "wave_slope_array"))
				w->slope_scroll[kind - 5] = rate;
			else if ((kind == 5 || kind == 6) && !strcmp(name, "foam_texture"))
				w->foam_scroll[kind - 5] = rate;
			else if ((kind == 5 || kind == 6) && !strcmp(name, "foam_texture_detail"))
				w->foam_detail_scroll[kind - 5] = rate;
			else
				platform_log("h3 level: water: animated %s (kind %ld, %.2f s) not followed", name, kind, period);
		}
	}
	/* its maps: the slope sheet and the environment cube made here, the foam
	and shape maps as they are */
	snprintf(path, sizeof(path), "h3\\bitmaps\\%s slope sheet", tag_short_name(h3_cache_tag_name(cache, slope_tag)));
	i = bitmap_generated(build, path, 3);
	if (i == NONE)
		return 0;
	build->bitmaps[i].h3_tag = slope_tag;
	s->ripple = i;
	w->slices = 16.0f;
	snprintf(path, sizeof(path), "h3\\bitmaps\\%s water cube", tag_short_name(h3_cache_tag_name(cache, cube_tag)));
	i = bitmap_generated(build, path, 4);
	if (i == NONE)
		return 0;
	build->bitmaps[i].h3_tag = cube_tag;
	s->reflection = i;
	w->foam_tag = bitmap_for(build, shader_texture(build, postprocess, template_tag, "foam_texture", unused));
	w->shape_tag = bitmap_for(build, shader_texture(build, postprocess, template_tag, "global_shape_texture", unused));
	if (getenv("HALO_H3_WATER_DEBUG"))
	{
		unsigned char image[0x30];
		unsigned long size = 0;
		long shape = shader_texture(build, postprocess, template_tag, "global_shape_texture", unused);
		unsigned char *bytes = bitmap_bytes_now(build, shape, image, &size);

		if (bytes)
		{
			unsigned long sw = (unsigned short)read16(image + 4) / 2, sh = (unsigned short)read16(image + 6) / 2;
			unsigned char *rgba = malloc(sw * sh * 4);

			if (rgba && image_decode((unsigned short)read16(image + 0xC), sw, sh, bytes, size, rgba))
			{
				unsigned long gx, gy;

				platform_log("h3 level: water: shape map %lux%lu (its second level), red x10 on a grid of 8 across, 16 down:", sw, sh);
				for (gy = 0; gy < 16; gy++)
				{
					char line[128];
					int at = 0;

					for (gx = 0; gx < 8; gx++)
					{
						unsigned char const *c = rgba + 4 * ((gy * sh / 16 + sh / 32) * sw + gx * sw / 8 + sw / 16);

						at += snprintf(line + at, sizeof(line) - at, "%d%d%d ", c[0] * 10 / 256, c[1] * 10 / 256, c[2] * 10 / 256);
					}
					platform_log("h3 level: water:   %s", line);
				}
				platform_log("h3 level: water: corners (0,0) %d %d %d, (1,0) %d %d %d, (0,1) %d %d %d, (1,1) %d %d %d", rgba[0], rgba[1], rgba[2],
					rgba[4 * (sw - 1)], rgba[4 * (sw - 1) + 1], rgba[4 * (sw - 1) + 2], rgba[4 * (sh - 1) * sw], rgba[4 * (sh - 1) * sw + 1],
					rgba[4 * (sh - 1) * sw + 2], rgba[4 * (sh * sw - 1)], rgba[4 * (sh * sw - 1) + 1], rgba[4 * (sh * sw - 1) + 2]);
			}
			free(rgba);
			free(bytes);
		}
	}
	/* (the foam's alpha is how much of it there is; the shape map's channels are its values) */
	if (w->foam_tag != NONE)
		build->bitmaps[w->foam_tag].needs_alpha = TRUE;
	if (w->shape_tag != NONE)
		build->bitmaps[w->shape_tag].needs_alpha = TRUE;
	platform_log("h3 level: water: %s: options wave %d colour %d reflection %d refraction %d bank %d shape %d foam %d; time warp %.2f s (aux %.2f s), "
		"slopes scroll %.3f %.3f, foam %.3f %.3f; murkiness %.2f, fresnel %.2f, reflection x%.0f (sun spot above %.3f), bank depth %.2f",
		tag_short_name(h3_cache_tag_name(cache, template_tag)), w->waveshape, w->watercolor, w->reflection, w->refraction, w->bankalpha,
		w->global_shape, w->foam, w->time_warp_period, w->time_warp_aux_period, w->slope_scroll[0], w->slope_scroll[1], w->foam_scroll[0],
		w->foam_scroll[1], w->water_murkiness, w->fresnel_coefficient, w->reflection_coefficient, w->sunspot_cut, w->bankalpha_infuence_depth);
	platform_log("h3 level: water: colour pure %.3f %.3f %.3f x%.2f, diffuse %.3f %.3f %.3f, extinct %.2f, depth dominant %.2f, exposure %.2f, "
		"colour map middle %.3f %.3f %.3f", w->water_color_pure[0], w->water_color_pure[1], w->water_color_pure[2], w->watercolor_coefficient,
		w->water_diffuse[0], w->water_diffuse[1], w->water_diffuse[2], w->refraction_extinct_distance, w->refraction_depth_dominant_ratio,
		w->exposure, w->base_map[0], w->base_map[1], w->base_map[2]);
	return (short)++h3_water_count;
}

/* a bitmap not one of Halo 3's stand-ins (default_*, color_* ...) */
H3_ALIGN static boolean bitmap_is_real(struct build *build, long tag)
{
	char const *name = tag != NONE ? tag_short_name(h3_cache_tag_name(build->cache, tag)) : "";

	return tag != NONE && strncmp(name, "default", 7) && strncmp(name, "color_", 6) && strcmp(name, "gray_50_percent") &&
		strcmp(name, "white") && strcmp(name, "black");
}

static short shader_index(struct build *build, long tag);

H3_ALIGN static short shader_for(struct build *build, long tag)
{
	short index = shader_index(build, tag);

	return index != NONE && build->shaders[index].rendered ? index : NONE;
}

H3_ALIGN static short shader_index(struct build *build, long tag)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	struct shader *s;
	long i, count, template_tag = NONE, base_tag = NONE, detail_tag = NONE, detail2_tag = NONE;
	boolean plain_water = FALSE, flat_colour = FALSE;
	unsigned long postprocess;
	float base_scale[2] = { 1.0f, 1.0f }, detail_scale[2] = { 1.0f, 1.0f }, detail2_scale[2] = { 1.0f, 1.0f };
	long blend_mode = 0;
	char const *name;

	if (tag == NONE)
		return NONE;
	/* (a main menu lobby character's material is made for its lobby: the campaign lobby's Chief
	and the custom games lobby's Spartan share their materials' tags, and the first asked - the
	Chief's - was drawn on both: one's colours and light on the other) */
	short variant = (short)(build->menu_level && shader_asked_by_character ? character_light_set : 0);

	for (i = 0; i < build->shader_count; i++)
	{
		if (build->shaders[i].h3_tag == tag && build->shaders[i].character_variant == variant)
			return (short)i;
	}
	if (build->shader_count >= MAXIMUM_SHADERS || !h3_cache_tag_get(cache, tag, &t))
		return NONE;
	s = &build->shaders[build->shader_count];
	memset(s, 0, sizeof(*s));
	s->h3_tag = tag;
	s->character_variant = variant;
	s->change_map = NONE;
	s->bitmap = s->detail = s->detail2 = NONE;
	s->ripple = s->reflection = NONE;
	s->base_scale[0] = s->base_scale[1] = 1.0f;
	s->bump = NONE;
	s->bump_scale[0] = s->bump_scale[1] = 1.0f;
	s->detail_aspect = 1.0f;
	for (i = 0; i < 4; i++)
		s->terrain_bumps[i] = NONE;
	s->group = 'senv';
	name = tag_short_name(h3_cache_tag_name(cache, tag));
	if (getenv("HALO_H3_SHADER_DUMP") && strstr(name, getenv("HALO_H3_SHADER_DUMP")) &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0)
	{
		struct h3_cache_tag tt;
		long n, j, f;
		unsigned long block;

		fprintf(stderr, "h3 dump: %s template %s\n", name, h3_cache_tag_name(cache, h3_cache_reference(cache, postprocess)));
		if (h3_cache_tag_get(cache, h3_cache_reference(cache, postprocess), &tt))
		{
			for (f = 0x3C; f <= 0x9C; f += 12)
			{
				if (!h3_cache_block(cache, tt.address + f, 4, &n, &block) || n <= 0 || n > 64)
					continue;
				fprintf(stderr, "h3 dump:  template +%lx:", f);
				for (j = 0; j < n; j++)
					fprintf(stderr, " %s", h3_cache_string(cache, h3_cache_read32(cache, block + 4 * j)));
				fprintf(stderr, "\n");
			}
		}
		if (h3_cache_block(cache, postprocess + 0x1C, 0x10, &n, &block))
		{
			for (j = 0; j < n; j++)
				fprintf(stderr, "h3 dump:  constant %ld: %.3f %.3f %.3f %.3f\n", j, h3_cache_readf(cache, block + 16 * j),
					h3_cache_readf(cache, block + 16 * j + 4), h3_cache_readf(cache, block + 16 * j + 8), h3_cache_readf(cache, block + 16 * j + 12));
		}
	}
	if (h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0)
	{
		template_tag = h3_cache_reference(cache, postprocess);
		if (getenv("HALO_H3_SHADER_DEBUG") && strstr(h3_cache_tag_name(cache, tag), getenv("HALO_H3_SHADER_DEBUG")))
		{
			struct h3_cache_tag ti;
			long nc = 0, cc = 0, tn = 0, tc = 0, q;
			unsigned long names = 0, constants = 0, tnames = 0, textures = 0;

			platform_log("h3 shader: %s template %s", h3_cache_tag_name(cache, tag), h3_cache_tag_name(cache, template_tag));
			if (h3_cache_tag_get(cache, template_tag, &ti) && h3_cache_block(cache, ti.address + 0x48, 4, &nc, &names) &&
				h3_cache_block(cache, postprocess + 0x1C, 0x10, &cc, &constants) &&
				h3_cache_block(cache, ti.address + 0x6C, 4, &tn, &tnames) &&
				h3_cache_block(cache, postprocess + 0x10, H3_TEXTURE_SIZE, &tc, &textures))
			{
				for (q = 0; q < nc && q < cc; q++)
					platform_log("h3 shader:   %s = %g %g %g %g", h3_cache_string(cache, h3_cache_read32(cache, names + 4 * q)),
						h3_cache_readf(cache, constants + 0x10 * q), h3_cache_readf(cache, constants + 0x10 * q + 4),
						h3_cache_readf(cache, constants + 0x10 * q + 8), h3_cache_readf(cache, constants + 0x10 * q + 12));
				for (q = 0; q < tn && q < tc; q++)
				{
					unsigned char const *texture = h3_cache_at(cache, textures + H3_TEXTURE_SIZE * q, H3_TEXTURE_SIZE);

					platform_log("h3 shader:   texture %s = %s", h3_cache_string(cache, h3_cache_read32(cache, tnames + 4 * q)),
						texture ? h3_cache_tag_name(cache, h3_cache_tag_from_datum(cache, read32(texture + 0xC))) : "?");
				}
			}
		}
		blend_mode = (long)h3_cache_read32(cache, postprocess + 0x68);
		if (t.group_tag == 'rmtr' && !getenv("HALO_H3_NO_TERRAIN"))
		{
			/* terrain: its materials (up to four, a blend map's channels each)
			made one base map (bitmap_composite_write), this engine's blended
			environment shader: the two most used materials' textures its
			details, the base map's alpha choosing between them */
			long composite = bitmap_composite(build, postprocess, template_tag, name);

			if (composite != NONE)
			{
				static char const *const bump_names[4] = { "bump_map_m_0", "bump_map_m_1", "bump_map_m_2", "bump_map_m_3" };

				for (i = 0; i < 4 && !getenv("HALO_H3_NO_BUMP"); i++)
				{
					long bump_tag = shader_texture(build, postprocess, template_tag, bump_names[i], s->terrain_bump_scales[i]);

					s = &build->shaders[build->shader_count];
					if (bump_tag != NONE && bitmap_is_real(build, bump_tag))
						s->terrain_bumps[i] = bitmap_for_mode(build, bump_tag, 7);
					s = &build->shaders[build->shader_count];
				}
				build->bitmaps[composite].shader = (short)build->shader_count;
				s->bitmap = composite;
				s->blended = TRUE;
				s->rendered = TRUE;
				snprintf(s->path, sizeof(s->path), "h3\\shaders\\%s", name);
				if (getenv("HALO_H3_SHADER_AUDIT"))
					platform_log("h3 audit: rmtr %s terrain blend %ld %s", tag_short_name(h3_cache_tag_name(cache, template_tag)), blend_mode,
						h3_cache_tag_name(cache, tag));
				build->shader_count++;
				return (short)(build->shader_count - 1);
			}
			base_tag = shader_texture(build, postprocess, template_tag, "base_map_m_0", base_scale);
			detail_tag = shader_texture(build, postprocess, template_tag, "detail_map_m_0", detail_scale);
		}
		else if (t.group_tag == 'rmtr')
		{
			base_tag = shader_texture(build, postprocess, template_tag, "base_map_m_0", base_scale);
			detail_tag = shader_texture(build, postprocess, template_tag, "detail_map_m_0", detail_scale);
		}
		else if (t.group_tag == 'rmw ')
		{
			/* water (its waves, colour and reflection Halo 3's shaders' own):
			the level's sky's ocean's base map (an rmsh named water, beside the
			sky), else its foam - scrolled, blended (below) */
			long ocean = NONE;

			for (i = 0; i < h3_cache_tag_count(cache) && ocean == NONE; i++)
			{
				char const *other = h3_cache_tag_name(cache, i);
				size_t length = strlen(other);
				struct h3_cache_tag o;

				if (length > 6 && !strcmp(other + length - 6, "\\water") && h3_cache_tag_get(cache, i, &o) &&
					o.group_tag == 'rmsh')
				{
					unsigned long ocean_postprocess;
					long ocean_count;

					if (h3_cache_block(cache, o.address + 0x28, 0x8C, &ocean_count, &ocean_postprocess) && ocean_count > 0)
					{
						float unused[2];
						long bump = shader_texture(build, ocean_postprocess, h3_cache_reference(cache, ocean_postprocess), "bump_map", unused);

						ocean = shader_texture(build, ocean_postprocess, h3_cache_reference(cache, ocean_postprocess), "base_map", base_scale);
						if (bump != NONE && !getenv("HALO_H3_WATER_SCHI"))
						{
							s->ripple = bitmap_for_mode(build, bump, 4);
							s->reflection = bitmap_generated(build, "h3\\bitmaps\\water reflection", 1);
						}
					}
				}
			}
			base_tag = ocean;
			/* (no ocean: a river's or lake's own colour, see through to its bed) */
			if (base_tag == NONE)
			{
				base_tag = shader_texture(build, postprocess, template_tag, "watercolor_texture", base_scale);
				plain_water = base_tag != NONE && bitmap_is_real(build, base_tag);
			}
			if (base_tag == NONE)
				base_tag = shader_texture(build, postprocess, template_tag, "foam_texture", base_scale);
			s->water = TRUE;
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
			/* (the desktop: Halo 3's own water pass - its colour texture the
			base map, where it has one) */
			{
				long before_ripple = s->ripple, before_reflection = s->reflection;

				s->h3_water = water_gather(build, s, postprocess, template_tag);
				if (s->h3_water)
				{
					long colour = shader_texture(build, postprocess, template_tag, "watercolor_texture", base_scale);

					if (colour != NONE)
						base_tag = colour;
					plain_water = FALSE;
				}
				else
					s->ripple = before_ripple, s->reflection = before_reflection;
			}
#endif
		}
		else
		{
			base_tag = shader_texture(build, postprocess, template_tag, "base_map", base_scale);
			detail_tag = shader_texture(build, postprocess, template_tag, "detail_map", detail_scale);
			detail2_tag = shader_texture(build, postprocess, template_tag, "detail_map2", detail2_scale);
			{
				float unused[2];

				if (shader_texture(build, postprocess, template_tag, "alpha_test_map", unused) != NONE)
					s->alpha_tested = TRUE;
			}
			/* (its bump map, at its scale over the base's; its cook-torrance
			highlight - material model 2 - its normal specular tint times its
			specular coefficient times its analytical (dominant light) share,
			its curve by its power) */
			if (t.group_tag == 'rmsh' && !getenv("HALO_H3_NO_BUMP"))
			{
				float bump_scale[2];
				long bump_tag = shader_texture(build, postprocess, template_tag, "bump_map", bump_scale);

				if (bump_tag != NONE && bitmap_is_real(build, bump_tag))
				{
					s->bump = bitmap_for_mode(build, bump_tag, 7);
					s = &build->shaders[build->shader_count];
					s->bump_scale[0] = bump_scale[0];
					s->bump_scale[1] = bump_scale[1];
				}
			}
			if (t.group_tag == 'rmsh' && template_option(build, template_tag, 4) == 2 && !getenv("HALO_H3_NO_SPECULAR"))
			{
				float tint[4], coefficient[4], analytical[4], power[4];

				if (shader_constant(build, postprocess, template_tag, "normal_specular_tint", tint) &&
					shader_constant(build, postprocess, template_tag, "specular_coefficient", coefficient) &&
					shader_constant(build, postprocess, template_tag, "analytical_specular_contribution", analytical))
				{
					float k = coefficient[0] * analytical[0];
					int c;

					s->specular_color = 0;
					for (c = 0; c < 3; c++)
					{
						float v = tint[c] * k;

						s->specular_color |= (unsigned long)(v > 1.0f ? 255.0f : v < 0.0f ? 0.0f : v * 255.0f + 0.5f) << (16 - 8 * c);
					}
					s->lightmap_type = _h2_lightmap_type_default;
					if (shader_constant(build, postprocess, template_tag, "normal_specular_power", power))
						s->lightmap_type = power[0] >= 30.0f ? _h2_lightmap_type_shiny : power[0] < 6.0f ? _h2_lightmap_type_dull :
							_h2_lightmap_type_default;
				}
			}
		}
	}
	/* (a halogram - Sierra 117's god rays - whose look is its self-illumination
	alone: its base map a stand-in grey, its albedo colour black. Halo 3 draws
	the illumination map (times its detail and the detail multiplier, option 5
	illum_detail; alone, option 1 simple) times its colour and intensity, added,
	and fades it edge-on (edge fade: the edge's tint to the centre's by the
	view's angle to the surface). Drawn before as its grey base added: large
	white see-through sheets. HALO_H3_HALOGRAM_ILLUM=0: as before) */
	/* (h3pc5: HALO_H3_DEBUG logs every halogram's options, maps and colors -
	the bubble shield's shell: options 0 1 1 0 0 0 1 0, additive, its base and
	illumination maps the gray stand-in, albedo white, illumination amber
	0.52 0.35 0.11 at intensity 0 - its look made by functions of the object
	at run time, which this renderer does not drive) */
	if (t.group_tag == 'rmhg' && getenv("HALO_H3_DEBUG") && h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0)
	{
		float unused[2], albedo[4] = { 0, 0, 0, 0 }, color[4] = { 0, 0, 0, 0 }, intensity[4] = { 0, 0, 0, 0 };
		long illum = shader_texture(build, postprocess, template_tag, "self_illum_map", unused);
		long overlay = shader_texture(build, postprocess, template_tag, "overlay_map", unused);

		shader_constant(build, postprocess, template_tag, "albedo_color", albedo);
		shader_constant(build, postprocess, template_tag, "self_illum_color", color);
		shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
		platform_log("h3 level: halogram %s: options %d %d %d %d %d %d %d %d, blend %d, base %s, illum %s, overlay %s, albedo %.2f %.2f %.2f, "
			"illum color %.2f %.2f %.2f x %.2f", name, template_option(build, template_tag, 0), template_option(build, template_tag, 1),
			template_option(build, template_tag, 2), template_option(build, template_tag, 3), template_option(build, template_tag, 4),
			template_option(build, template_tag, 5), template_option(build, template_tag, 6), template_option(build, template_tag, 7), blend_mode,
			base_tag != NONE ? tag_short_name(h3_cache_tag_name(cache, base_tag)) : "-", illum != NONE ? tag_short_name(h3_cache_tag_name(cache, illum)) : "-",
			overlay != NONE ? tag_short_name(h3_cache_tag_name(cache, overlay)) : "-", albedo[0], albedo[1], albedo[2], color[0], color[1], color[2],
			intensity[0]);
	}
	if (t.group_tag == 'rmhg' && blend_mode == 1 && (base_tag == NONE || !bitmap_is_real(build, base_tag)) &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0 &&
		(template_option(build, template_tag, 1) == 5 || template_option(build, template_tag, 1) == 1) &&
		env_float("HALO_H3_HALOGRAM_ILLUM", 1.0f) != 0.0f)
	{
		float illum_scale[2] = { 1.0f, 1.0f }, illum_detail_scale[2] = { 1.0f, 1.0f }, colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, albedo[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
		long illum_detail_tag = shader_texture(build, postprocess, template_tag, "self_illum_detail_map", illum_detail_scale);
		int option = template_option(build, template_tag, 1) == 5 && bitmap_is_real(build, illum_detail_tag) ? 100 : 101;

		shader_constant(build, postprocess, template_tag, "albedo_color", albedo);
		if (illum_tag != NONE && bitmap_is_real(build, illum_tag) && albedo[0] + albedo[1] + albedo[2] < 0.05f)
		{
			long product = bitmap_product(build, option, illum_tag, illum_scale, illum_detail_tag, illum_detail_scale, NONE, NULL);

			s = &build->shaders[build->shader_count];
			if (product != NONE)
			{
				float edge[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, centre[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
				int c;

				shader_constant(build, postprocess, template_tag, "self_illum_color", colour);
				shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
				for (c = 0; c < 3; c++)
					build->bitmaps[product].product_tint[c] = colour[c] * intensity[0] * env_float("HALO_H3_HALOGRAM_SCALE", 1.0f);
				s->bitmap = product;
				base_tag = illum_tag;
				base_scale[0] = illum_scale[0];
				base_scale[1] = illum_scale[1];
				detail_tag = NONE;
				/* (its edge fade: option 6, simple - dark edge-on, whole face-on) */
				if (template_option(build, template_tag, 6) == 1 &&
					shader_constant(build, postprocess, template_tag, "edge_fade_edge_tint", edge) &&
					shader_constant(build, postprocess, template_tag, "edge_fade_center_tint", centre) &&
					edge[0] + edge[1] + edge[2] < 0.3f && centre[0] + centre[1] + centre[2] > 1.5f)
				{
					s->edge_fade = TRUE;
				}
				platform_log("h3 level: %s: a halogram drawn by its self-illumination (%s%s, colour %.3f %.3f %.3f x %.2f%s)", name,
					tag_short_name(h3_cache_tag_name(cache, illum_tag)), option == 100 ? " x its detail" : "", colour[0], colour[1], colour[2],
					intensity[0], s->edge_fade ? ", faded edge-on" : "");
			}
		}
	}
	/* (the main menu's matchmaking Earth, earth_holo: a halogram of self-
	illumination multilayer_additive (option 8) - its map earth_color, grey
	continents and a grid, white x 6, layer contrast 3.3, edge fade dark at
	the rim -, drawn before as its base map lit and added: a solid white
	disc filling the view. Drawn now as that map to its contrast times its
	colour and intensity, added, unlit, faded edge-on.
	HALO_H3_HALOGRAM_LAYERS=0: as before; =n a scale of the intensity) */
	if (t.group_tag == 'rmhg' && blend_mode == 1 && s->bitmap == NONE && template_option(build, template_tag, 1) == 8 &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0 &&
		env_float("HALO_H3_HALOGRAM_LAYERS", 1.0f) > 0.0f)
	{
		float illum_scale[2] = { 1.0f, 1.0f }, colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float contrast[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, layers[4] = { 4.0f, 0, 0, 0 }, edge[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float centre[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
		long product = illum_tag != NONE && bitmap_is_real(build, illum_tag) ?
			bitmap_product(build, 102, illum_tag, illum_scale, NONE, illum_scale, NONE, NULL) : NONE;

		if (product != NONE)
		{
			int c;

			shader_constant(build, postprocess, template_tag, "self_illum_color", colour);
			shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
			shader_constant(build, postprocess, template_tag, "layer_contrast", contrast);
			shader_constant(build, postprocess, template_tag, "layers_of_4", layers);
			build->bitmaps[product].source_scales[2] = contrast[0] > 0.1f && contrast[0] < 10.0f ? contrast[0] : 1.0f;
			for (c = 0; c < 3; c++)
				/* (HALO_H3_EARTH_DIM, 0.3 over its dark core - 0.35 before, without one: under the menu's screen effect and its gain the globe was a pale
					wash; the 360's matchmaking lobby shows it dark navy with bright coasts and grid - a
					STAND-IN fitted to that reference) */
					build->bitmaps[product].product_tint[c] = colour[c] * intensity[0] * env_float("HALO_H3_HALOGRAM_LAYERS", 1.0f) *
						(build->menu_level ? env_float("HALO_H3_EARTH_DIM", 0.3f) : 1.0f);
			s = &build->shaders[build->shader_count];
			s->bitmap = product;
			base_tag = illum_tag;
			base_scale[0] = illum_scale[0];
			base_scale[1] = illum_scale[1];
			detail_tag = NONE;
			if (template_option(build, template_tag, 6) == 1 &&
				shader_constant(build, postprocess, template_tag, "edge_fade_edge_tint", edge) &&
				shader_constant(build, postprocess, template_tag, "edge_fade_center_tint", centre) &&
				edge[0] + edge[1] + edge[2] < 0.3f && centre[0] + centre[1] + centre[2] > 1.5f)
			{
				s->edge_fade = TRUE;
			}
			platform_log("h3 level: %s: a multilayer halogram drawn by its illumination (%s to %.2f, x %.2f, %.0f layers%s)", name,
				tag_short_name(h3_cache_tag_name(cache, illum_tag)), contrast[0], intensity[0], layers[0] * 4.0f,
				s->edge_fade ? ", faded edge-on" : "");
		}
	}
	/* An additive halogram with no texture of its own (its base and
	self-illumination maps the grey stand-in) whose look Halo 3 makes at run
	time from the object's functions: the bubble shield's sphere
	(bubbleshield_physical: self-illumination 0.52 0.35 0.11 at intensity 0,
	edge fade tints 0 and 0.004 - near black as stored). Its stand-in base was
	added whole, 50% grey through the level's exposure: a solid white dome.
	Drawn now as its self-illumination colour at HALO_H3_HALOGRAM_GLOW (0.25;
	0: the old look), added: a faint gold sphere one sees through */
	if (t.group_tag == 'rmhg' && blend_mode == 1 && s->bitmap == NONE && (base_tag == NONE || !bitmap_is_real(build, base_tag)) &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0 && env_float("HALO_H3_HALOGRAM_GLOW", 0.25f) > 0.0f)
	{
		float unused[2], colour[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, k = env_float("HALO_H3_HALOGRAM_GLOW", 0.25f);
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", unused);

		if ((illum_tag == NONE || !bitmap_is_real(build, illum_tag)) &&
			shader_constant(build, postprocess, template_tag, "self_illum_color", colour) && colour[0] + colour[1] + colour[2] > 0.05f)
		{
			char path[64];
			long glow;
			int c;

			snprintf(path, sizeof(path), "h3\\bitmaps\\glow %02x%02x%02x", (int)(colour[0] * 255.0f) & 0xFF, (int)(colour[1] * 255.0f) & 0xFF,
				(int)(colour[2] * 255.0f) & 0xFF);
			glow = bitmap_generated(build, path, 5);
			s = &build->shaders[build->shader_count];
			if (glow != NONE)
			{
				for (c = 0; c < 3; c++)
					build->bitmaps[glow].product_tint[c] = colour[c] * k > 1.0f ? 1.0f : colour[c] * k;
				s->bitmap = glow;
				base_tag = detail_tag = NONE;
				platform_log("h3 level: %s: an additive halogram of no texture drawn as its glow (%.2f %.2f %.2f x %.2f)", name,
					colour[0], colour[1], colour[2], k);
			}
		}
	}
	/* (the main menu's sky explosions, fx_explosion_*: albedo a constant
	colour (black), self-illumination 3-channel - its map's red, green and
	blue times channels a, b, c (each colour times its alpha: 150, 5, 10)
	times the intensity -, added. No base map: not drawn before. Drawn now as
	that product, times the sky's exposure (when written), held to white. The main menu's
	rule, menu_rule: HALO_H3_THREE_CHANNEL_ILLUM; HALO_H3_THREE_CHANNEL_SCALE a scale) */
	if (t.group_tag == 'rmsh' && blend_mode == 1 && s->bitmap == NONE && template_option(build, template_tag, 6) == 2 &&
		(base_tag == NONE || !bitmap_is_real(build, base_tag)) && menu_rule(build, "HALO_H3_THREE_CHANNEL_ILLUM") &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0)
	{
		float illum_scale[2] = { 1.0f, 1.0f }, channel[3][4], intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
		long product = illum_tag != NONE && bitmap_is_real(build, illum_tag) ?
			bitmap_product(build, 103, illum_tag, illum_scale, NONE, illum_scale, NONE, NULL) : NONE;
		static char const *const names[3] = { "channel_a", "channel_b", "channel_c" };
		int j, c;

		if (product != NONE)
		{
			float exposure = env_float("HALO_H3_THREE_CHANNEL_SCALE", 1.0f);

			shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
			for (j = 0; j < 3; j++)
			{
				channel[j][0] = channel[j][1] = channel[j][2] = channel[j][3] = 0.0f;
				shader_constant(build, postprocess, template_tag, names[j], channel[j]);
				/* (an explosion's flash is its channel's alpha animated (a 40 s
				curve: a burst, then dark) - often a constant 0 as stored. This
				bake cannot animate it: the most it reaches times
				HALO_H3_EXPLOSION_HOLD (0.25), held - a STAND-IN; full, they were
				second suns) */
				{
					float most = 0.0f;

					if (shader_animated_most(build, postprocess, template_tag, names[j], -1, &most))
						channel[j][3] = most * env_float("HALO_H3_EXPLOSION_HOLD", 0.25f);
				}
				for (c = 0; c < 3; c++)
				{
					float v = channel[j][c] * channel[j][3] * intensity[0] * exposure;

					if (j == 0)
						build->bitmaps[product].product_tint[c] = v;
					else
						build->bitmaps[product].channel_tints[j - 1][c] = v;
				}
			}
			/* (the main menu's: flashed as its functions say - the make's map black, its record kept for
			h3_menu_scene.c to make it again as it changes. HALO_H3_EXPLOSIONS=0: held, as before) */
			if (build->menu_level && env_float("HALO_H3_EXPLOSIONS", 1.0f) != 0.0f)
			{
				/* (its record: the one of its name from a make before - the records outlive the makes -, else a new one) */
				struct h3_menu_flash *flash;
				boolean any = FALSE;
				char flash_path[128];
				long slot;

				snprintf(flash_path, sizeof(flash_path), "h3\\bitmaps\\%s flash", name);
				for (slot = 0; slot < h3_menu_flash_count && strcmp(h3_menu_flashes[slot].path, flash_path); slot++)
					;
				if (slot >= H3_MENU_FLASHES)
					goto flash_done;
				flash = &h3_menu_flashes[slot];
				if (slot < h3_menu_flash_count && flash->source)
					free(flash->source);
				memset(flash, 0, sizeof(*flash));
				flash->extinction[0] = flash->extinction[1] = flash->extinction[2] = 1.0f;
				for (j = 0; j < 3; j++)
				{
					float held[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

					shader_constant(build, postprocess, template_tag, names[j], held);
					flash->alpha[j] = held[3];
					for (c = 0; c < 3; c++)
						flash->colour[j][c] = held[c] * exposure;
					any |= shader_function_curve(build, postprocess, template_tag, names[j], &flash->alpha_curve[j]);
				}
				flash->intensity = intensity[0];
				shader_function_curve(build, postprocess, template_tag, "self_illum_intensity", &flash->intensity_curve);
				if (any)
				{
					snprintf(flash->path, sizeof(flash->path), "%s", flash_path);
					if (slot == h3_menu_flash_count)
						h3_menu_flash_count++;
					snprintf(build->bitmaps[product].path, sizeof(build->bitmaps[product].path), "%s", flash->path);
					build->bitmaps[product].flash = (short)(slot + 1);
					for (j = 0; j < 3; j++)
						platform_log("h3 level: %s: channel %c flashes: colour %.2f %.2f %.2f, alpha %.1f..%.1f over %.0f s, %d pieces, the burst at %.1f s%s",
							name, 'a' + j, flash->colour[j][0], flash->colour[j][1], flash->colour[j][2], flash->alpha_curve[j].low,
							flash->alpha_curve[j].high, flash->alpha_curve[j].period, (int)flash->alpha_curve[j].count,
							flash->alpha_curve[j].present ? flash->alpha_curve[j].end[0] * flash->alpha_curve[j].period : -1.0f,
							flash->intensity_curve.present ? " (its intensity a function too)" : "");
				}
			}
flash_done:
			s = &build->shaders[build->shader_count];
			s->bitmap = product;
			base_tag = illum_tag;
			base_scale[0] = illum_scale[0];
			base_scale[1] = illum_scale[1];
			detail_tag = NONE;
			platform_log("h3 level: %s: drawn by its 3-channel self-illumination (%s, a %.2f %.2f %.2f x %.0f, scale %.3f)", name,
				tag_short_name(h3_cache_tag_name(cache, illum_tag)), channel[0][0], channel[0][1], channel[0][2], channel[0][3], exposure);
		}
	}
	/* An object's render method with no base map whose look is its
	self-illumination alone (the regenerator's gem, regenerator_gem: albedo
	and diffuse 0, its illumination map times its detail, green): no base, so
	it was not drawn. Drawn now as that product, as the halograms' above.
	HALO_H3_ILLUM_ONLY=0: not */
	if (t.group_tag == 'rmsh' && blend_mode == 0 && base_tag == NONE && s->bitmap == NONE && !s->water && !h3_odst &&
		!strstr(h3_cache_tag_name(cache, tag), "\\sky\\") && h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) &&
		count > 0 && env_float("HALO_H3_ILLUM_ONLY", 1.0f) != 0.0f)
	{
		float illum_scale[2] = { 1.0f, 1.0f }, illum_detail_scale[2] = { 1.0f, 1.0f }, colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
		long illum_detail_tag = shader_texture(build, postprocess, template_tag, "self_illum_detail_map", illum_detail_scale);

		if (illum_tag != NONE && bitmap_is_real(build, illum_tag))
		{
			int option = bitmap_is_real(build, illum_detail_tag) ? 100 : 101, c;
			long product = bitmap_product(build, option, illum_tag, illum_scale, illum_detail_tag, illum_detail_scale, NONE, NULL);

			s = &build->shaders[build->shader_count];
			if (product != NONE)
			{
				shader_constant(build, postprocess, template_tag, "self_illum_color", colour);
				shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
				for (c = 0; c < 3; c++)
					build->bitmaps[product].product_tint[c] = colour[c] * intensity[0];
				s->bitmap = product;
				base_tag = illum_tag;
				base_scale[0] = illum_scale[0];
				base_scale[1] = illum_scale[1];
				detail_tag = NONE;
				platform_log("h3 level: %s: no base map, drawn by its self-illumination (%s%s, colour %.3f %.3f %.3f x %.2f)", name,
					tag_short_name(h3_cache_tag_name(cache, illum_tag)), option == 100 ? " x its detail" : "", colour[0], colour[1], colour[2],
					intensity[0]);
			}
		}
	}
	/* An added (blend 1) render method of no base map, its look its
	self-illumination - constant colour albedo, the most used of the
	templates this engine left undrawn (audit, round 10): Narrows' and
	Isolation's plasma walls, Narrows' light bridge, the lifts' plasma
	(Guardian's minilift, Construct's and Guardian's orange lifts), the
	fusion coils' glow. "simple" (1) and "illum detail" (5): the
	illumination map (times its detail) times its colour and intensity.
	"plasma" (3) is bands where two scrolling noise maps meet, each colour
	sharper by its thinness (self_illumination.fx, H3EK): drawn still, its
	alpha mask (else its first noise) times its intensity times each
	colour over its thinness - the bands' mean. Sky layers are left as they
	are (lightning flashes by functions). HALO_H3_ADDED_ILLUM=0: not drawn */
	if (t.group_tag == 'rmsh' && blend_mode == 1 && base_tag == NONE && s->bitmap == NONE && !s->water && !h3_odst &&
		!strstr(h3_cache_tag_name(cache, tag), "\\sky\\") && h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) &&
		count > 0 && env_float("HALO_H3_ADDED_ILLUM", 1.0f) != 0.0f)
	{
		int illum = template_option(build, template_tag, 6), c;
		float map_scale[2] = { 1.0f, 1.0f }, detail_scale[2] = { 1.0f, 1.0f }, tint[3] = { 0.0f, 0.0f, 0.0f };
		float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long map = NONE, detail = NONE;

		shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
		if (illum == 1 || illum == 5)
		{
			float colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

			map = shader_texture(build, postprocess, template_tag, "self_illum_map", map_scale);
			if (illum == 5)
				detail = shader_texture(build, postprocess, template_tag, "self_illum_detail_map", detail_scale);
			shader_constant(build, postprocess, template_tag, "self_illum_color", colour);
			for (c = 0; c < 3; c++)
				tint[c] = colour[c] * intensity[0];
		}
		else if (illum == 3)
		{
			static char const *const colours[3] = { "color_medium", "color_wide", "color_sharp" };
			static char const *const thinness[3] = { "thinness_medium", "thinness_wide", "thinness_sharp" };
			int j;

			map = shader_texture(build, postprocess, template_tag, "alpha_mask_map", map_scale);
			if (map == NONE || !bitmap_is_real(build, map))
				map = shader_texture(build, postprocess, template_tag, "noise_map_a", map_scale);
			for (j = 0; j < 3; j++)
			{
				float colour[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, thin[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

				shader_constant(build, postprocess, template_tag, colours[j], colour);
				shader_constant(build, postprocess, template_tag, thinness[j], thin);
				for (c = 0; c < 3; c++)
					tint[c] += colour[c] * intensity[0] / (thin[0] > 1.0f ? thin[0] : 1.0f);
			}
		}
		if (map != NONE && bitmap_is_real(build, map) && tint[0] + tint[1] + tint[2] > 0.01f)
		{
			int option = illum == 5 && bitmap_is_real(build, detail) ? 100 : 101;
			long product = bitmap_product(build, option, map, map_scale, detail, detail_scale, NONE, NULL);

			s = &build->shaders[build->shader_count];
			if (product != NONE)
			{
				for (c = 0; c < 3; c++)
					build->bitmaps[product].product_tint[c] = tint[c] > 1.0f ? 1.0f : tint[c];
				s->bitmap = product;
				base_tag = map;
				base_scale[0] = map_scale[0];
				base_scale[1] = map_scale[1];
				detail_tag = NONE;
				platform_log("h3 level: %s: added, no base map: drawn by its %s self-illumination (%s, %.2f %.2f %.2f)", name,
					illum == 3 ? "plasma" : illum == 5 ? "detail" : "simple", tag_short_name(h3_cache_tag_name(cache, map)), tint[0], tint[1],
					tint[2]);
			}
		}
	}
	/* (ODST) a sky layer that is its self-illumination alone. ODST's skies are
	stacks of such layers - the fire-lit clouds and flames over Mombasa
	Streets, the night dome, Tayari Plaza's blue slipspace clouds and horizon
	band: render methods whose material model is "none" (the kit's
	material_model_none: diffuse radiance 0) or whose base map is the black
	stand-in, with self-illumination "simple" (1: map x color x intensity) or
	"illum_detail" (5: map x detail x 4.59 x color x intensity). They have no
	base map, so none was drawn. Drawn now as that product, by the render
	method's blend mode, through the sky's atmosphere at the sky's exposure
	(sky_haze_write). HALO_ODST_SKY_ILLUM=0: as before */
	if (h3_odst && t.group_tag == 'rmsh' && strstr(h3_cache_tag_name(cache, tag), "\\sky\\") &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0 &&
		(template_option(build, template_tag, 6) == 5 || template_option(build, template_tag, 6) == 1) &&
		(template_option(build, template_tag, 4) == 4 || base_tag == NONE || !bitmap_is_real(build, base_tag)) &&
		env_float("HALO_ODST_SKY_ILLUM", 1.0f) != 0.0f)
	{
		float illum_scale[2] = { 1.0f, 1.0f }, illum_detail_scale[2] = { 1.0f, 1.0f }, colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
		long illum_detail_tag = shader_texture(build, postprocess, template_tag, "self_illum_detail_map", illum_detail_scale);
		int option = template_option(build, template_tag, 6) == 5 && bitmap_is_real(build, illum_detail_tag) ? 100 : 101;

		if (illum_tag != NONE && bitmap_is_real(build, illum_tag))
		{
			long product = bitmap_product(build, option, illum_tag, illum_scale, illum_detail_tag, illum_detail_scale, NONE, NULL);

			s = &build->shaders[build->shader_count];
			if (product != NONE)
			{
				float gain = 1.0f;
				int c;

				shader_constant(build, postprocess, template_tag, "self_illum_color", colour);
				shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
				for (c = 0; c < 3; c++)
					gain = fmaxf(gain, colour[c] * intensity[0]);
				for (c = 0; c < 3; c++)
					build->bitmaps[product].product_tint[c] = colour[c] * intensity[0] / gain;
				build->bitmaps[product].sky_illum = TRUE;
				build->bitmaps[product].sky_illum_added = blend_mode == 1;
				build->bitmaps[product].illum_gain = gain;
				s->bitmap = product;
				base_tag = illum_tag;
				base_scale[0] = illum_scale[0];
				base_scale[1] = illum_scale[1];
				detail_tag = NONE;
				platform_log("h3 level: %s: a sky layer drawn by its self-illumination (%s%s, color %.3f %.3f %.3f x %.2f, blend %ld, template %s)", name,
					tag_short_name(h3_cache_tag_name(cache, illum_tag)), option == 100 ? " x its detail" : "", colour[0], colour[1], colour[2],
					intensity[0], blend_mode, tag_short_name(h3_cache_tag_name(cache, template_tag)));
			}
		}
	}
	/* (a scenario object's opaque render method of no map, its look its
	albedo colour alone - the main menu's Forerunner ship, all of it
	levels\shared\shaders\simple\grey100 -: no base, so not drawn, and its
	object never made (a model of no drawn part). Drawn now as a map of that
	colour (its square root, lit as the rest are). HALO_H3_PLAIN_ALBEDO=0:
	not) */
	if (base_tag == NONE && t.group_tag == 'rmsh' && blend_mode == 0 && shader_asked_by_prop && s->bitmap == NONE &&
		strncmp(name, "z_", 2) && strncmp(name, "skydome", 7) && env_float("HALO_H3_PLAIN_ALBEDO", 1.0f) != 0.0f &&
		h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0)
	{
		float albedo[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
		char path[64];
		long plain;
		int c;

		if (!shader_constant(build, postprocess, template_tag, "albedo_color", albedo) || albedo[0] + albedo[1] + albedo[2] <= 0.0f)
			albedo[0] = albedo[1] = albedo[2] = 0.5f;
		snprintf(path, sizeof(path), "h3\bitmaps\plain %02x%02x%02x", (int)(albedo[0] * 255.0f) & 0xFF, (int)(albedo[1] * 255.0f) & 0xFF,
			(int)(albedo[2] * 255.0f) & 0xFF);
		plain = bitmap_generated(build, path, 5);
		s = &build->shaders[build->shader_count];
		if (plain != NONE)
		{
			for (c = 0; c < 3; c++)
				build->bitmaps[plain].product_tint[c] = sqrtf(albedo[c] < 0.0f ? 0.0f : albedo[c] > 1.0f ? 1.0f : albedo[c]);
			s->bitmap = plain;
			platform_log("h3 level: %s: no map: drawn as its albedo colour %.2f %.2f %.2f", name, albedo[0], albedo[1], albedo[2]);
		}
	}
	/* (a surface of a colour alone, its bump map its only texture: a lake's
	bed - not the invisible z_ ones) */
	if (base_tag == NONE && t.group_tag == 'rmsh' && strncmp(name, "z_", 2) && strstr(name, "lake"))
		flat_colour = TRUE;
	if (base_tag != NONE && !bitmap_is_real(build, base_tag) && bitmap_is_real(build, detail_tag))
	{
		/* (a stand-in base: its detail is the look) */
		base_tag = detail_tag;
		base_scale[0] = detail_scale[0];
		base_scale[1] = detail_scale[1];
		detail_tag = NONE;
	}
	if (strstr(name, "invis") || strstr(name, "nodraw") || strstr(name, "portal") || strstr(name, "seamsealer") ||
		strstr(name, "sky_override") || strstr(name, "collision_only") ||
		/* (tests: HALO_H3_HIDE="a b ..." - render methods left undrawn, by name) */
		(getenv("HALO_H3_HIDE") && strstr(getenv("HALO_H3_HIDE"), name)))
	{
		base_tag = NONE;
	}
	/* (Halo 3's albedo with a detail map: the base times the detail times
	its detail multiplier, 4.59 - this engine's: the base times twice the
	detail. So the detail made a half on average (bitmap mode 1) and the
	base times 4.59 times the detail's mean lightness (mode 3, read once the
	details are: level_read's second pass)) */
	/* (a blended material of more than one map: its albedo made one map,
	this engine's transparent shader's - Guardian's canopy, Valhalla's
	horizon clouds: their masks drawn alone were flat grey and white cards) */
	if (base_tag != NONE && t.group_tag == 'rmsh' && !s->water && s->bitmap == NONE && (blend_mode == 1 || blend_mode == 2 || blend_mode == 3 || blend_mode == 5) &&
		!(menu_storm_ring(build, name) && shader_asked_by_prop))
	{
		long product = bitmap_product(build, template_option(build, template_tag, 0), base_tag, base_scale, detail_tag, detail_scale,
			detail2_tag, detail2_scale);

		if (product != NONE)
		{
			s->bitmap = product;
			if (getenv("HALO_H3_DEBUG"))
				platform_log("h3 level: %s: its albedo made one map (option %d)", name, template_option(build, template_tag, 0));
			/* (ODST: a sky's blended albedo layer - Mombasa Streets' cloud deck -
			was drawn unlit, at night a bright grey storm. Lit by the sky
			atmosphere's sun color, at most 1: nothing at night.
			HALO_ODST_CLOUD_SUN=0: as before) */
			if (h3_odst && strstr(h3_cache_tag_name(cache, tag), "\\sky\\") && env_float("HALO_ODST_CLOUD_SUN", 1.0f) != 0.0f)
				build->bitmaps[product].sky_lit = TRUE;
			/* (the main menu's storm - the hurricane over the Ark's portal, its rings' albedo alpha-
			blended - and the Ark's clouds (clouds_ark): lit in Halo 3, drawn here unlit - the storm a
			pale lid over the sky, the Ark's clouds a white blob under the camera (the "bright
			cloud" no 360 capture shows: their albedo_color is 0.2 0.2 0.23, which the one-map
			albedo left out). Their maps made times their albedo_color, in the menu's light at the
			sky's exposure - as the other blended props above - times HALO_H3_MENU_STORM_LIGHT (3 - at 1,
			round 7's, the rings were a dark lid over a sky brighter than they: the 360's captures show
			them paler than the sky between them, swirl arcs; a STAND-IN fitted by eye under round 8's colour;
			0: unlit, as before) */
			if (build->menu_level && blend_mode == 3 && (!strncmp(name, "storm_", 6) || !strcmp(name, "clouds_ark")) &&
				env_float("HALO_H3_MENU_STORM_LIGHT", 0.25f) > 0.0f)
			{
				static float const light[3] = { 0.83f, 0.70f, 0.55f };
				float exposure = (h3_frame_enabled() ? env_float("HALO_H3_SKY_BAKE", 0.5f) : 1.0f) * env_float("HALO_H3_MENU_STORM_LIGHT", 0.25f);
				float albedo[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
				int c;

				if (template_option(build, template_tag, 0) == 0)
					shader_constant(build, postprocess, template_tag, "albedo_color", albedo);
				for (c = 0; c < 3; c++)
					build->bitmaps[product].product_light[c] = light[c] * exposure * albedo[c];
				platform_log("h3 level: %s: its one-map albedo made in the menu's light, albedo color %.2f %.2f %.2f", name, albedo[0], albedo[1], albedo[2]);
			}
		}
	}
	/* (h3/glow) an opaque material's self-illumination, which this engine
	drew as its base alone (round 10's audit: simple 158, illum detail 58,
	3 channel 15 on the 11 MP maps - Epitaph's light strips and panels,
	Construct's and The Pit's light panels, consoles). Halo 3 adds
	map x self_illum_color x self_illum_intensity after the light
	(self_illumination.fx, H3EK); this engine's environment shader has
	self-illumination as light in its lightmap pass, its map's red times
	the primary colour and green times the secondary, times the base map
	after - the nearest it has: the map read as it is (its red), the colour
	times the intensity, held to 1 by its brightest channel. "simple" (1),
	"illum detail" (5: its detail left out), "times diffuse" (7, this
	engine's own rule) and "3 channel" (2: channels a and b on red and
	green; c left out). HALO_H3_OPAQUE_ILLUM=0: none, as before; a number:
	the colour's scale */
	if (t.group_tag == 'rmsh' && blend_mode == 0 && base_tag != NONE && s->bitmap == NONE && !s->water && count > 0 &&
		env_float("HALO_H3_OPAQUE_ILLUM", 1.0f) > 0.0f)
	{
		int option = template_option(build, template_tag, 6);

		if (option == 1 || option == 2 || option == 5 || option == 7)
		{
			float illum_scale[2] = { 1.0f, 1.0f }, colour[2][4] = { { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
			float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, k = env_float("HALO_H3_OPAQUE_ILLUM", 1.0f);
			long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
			int c, j;

			if (option == 2)
			{
				shader_constant(build, postprocess, template_tag, "channel_a", colour[0]);
				shader_constant(build, postprocess, template_tag, "channel_b", colour[1]);
				/* (each channel's own intensity in its colour's alpha) */
				for (j = 0; j < 2; j++)
					for (c = 0; c < 3; c++)
						colour[j][c] *= colour[j][3];
			}
			else
				shader_constant(build, postprocess, template_tag, "self_illum_color", colour[0]);
			shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
			if (illum_tag != NONE && bitmap_is_real(build, illum_tag) && intensity[0] > 0.0f)
			{
				long illum;

				bitmap_tint_set(NULL, 0.0f);
				illum = bitmap_for(build, illum_tag);
				s = &build->shaders[build->shader_count];
				if (illum != NONE)
				{
					s->has_illum = TRUE;
					s->illum = illum;
					s->illum_scale = illum_scale[0];
					for (j = 0; j < 2; j++)
					{
						float top = 0.0f;

						for (c = 0; c < 3; c++)
						{
							s->illum_colours[j][c] = colour[j][c] * intensity[0] * k;
							if (s->illum_colours[j][c] > top)
								top = s->illum_colours[j][c];
						}
						if (top > 1.0f)
							for (c = 0; c < 3; c++)
								s->illum_colours[j][c] /= top;
					}
					if (getenv("HALO_H3_SHADER_AUDIT"))
						platform_log("h3 level: %s: its self-illumination (option %d, %s) in the lightmap pass, colour %.2f %.2f %.2f",
							name, option, tag_short_name(h3_cache_tag_name(cache, illum_tag)), s->illum_colours[0][0], s->illum_colours[0][1],
							s->illum_colours[0][2]);
				}
			}
		}
	}
	/* (the main menu's lobby characters: Halo 3's armour takes the player's colours where its
	change colour map says - albedo two_change_color (3) and four_change_color (4): the base
	(times its detail) times the primary colour by the map's red and the secondary by its
	green, the undersuit and the visor's own maps left as they are. The albedo made one map
	so (bitmap_change_color). Before: every map of a character dyed whole in one colour.
	HALO_H3_MENU_CHANGE_COLORS=0: the flat dye as before) */
	if (build->menu_level && shader_asked_by_character && base_tag != NONE && s->bitmap == NONE && t.group_tag == 'rmsh' && count > 0 &&
		env_float("HALO_H3_MENU_CHANGE_COLORS", 1.0f) != 0.0f)
	{
		float change_scale[2], diffuse[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		long change_tag = shader_texture(build, postprocess, template_tag, "change_color_map", change_scale);
		int option = template_option(build, template_tag, 0);

		if (getenv("HALO_H3_MENU_LOG") || getenv("HALO_H3_DEBUG"))
			platform_log("h3 level: character material %s: albedo option %d, blend %ld, base %s, detail %s, change colour map %s", name, option,
				blend_mode, tag_short_name(h3_cache_tag_name(cache, base_tag)),
				detail_tag != NONE ? tag_short_name(h3_cache_tag_name(cache, detail_tag)) : "-",
				change_tag != NONE ? tag_short_name(h3_cache_tag_name(cache, change_tag)) : "-");
		if (change_tag != NONE && bitmap_is_real(build, change_tag) && !blend_mode)
		{
			long made;

			if (!shader_constant(build, postprocess, template_tag, "diffuse_coefficient", diffuse) || diffuse[0] < 0.0f)
				diffuse[0] = 1.0f;
			made = bitmap_change_color(build, base_tag, change_tag, bitmap_is_real(build, detail_tag) ? detail_tag : NONE,
				detail_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f), detail_scale[1] / (base_scale[1] > 0.0f ? base_scale[1] : 1.0f),
				diffuse[0]);
			s = &build->shaders[build->shader_count];
			if (made != NONE)
				s->bitmap = made;
			/* (lit per pixel: the change colour map drawn with it - the player's own, not a
			character's dyed in its object's colours) */
			if (made != NONE && menu_pixel_light() && !character_colours_set)
			{
				long change = bitmap_for(build, change_tag);

				s = &build->shaders[build->shader_count];
				s->change_map = change;
				s->pixel_values[2] = change != NONE ? (option == 4 ? 6.0f : 2.0f) : 0.0f;
			}
		}
	}
	/* (h3/light-1) the material's tint, the base map made in it: Halo 3's
	albedo color (its default albedo's: base x detail x 4.59 x albedo_color)
	times its material model's diffuse coefficient (the diffuse light times
	it: cook_torrance.fx and the others). Guardian's walls are 0.23 0.27
	0.27 x 0.8 of their maps - drawn white-grey before.
	HALO_H3_MATERIAL_TINT=0: none, as before */
	if (base_tag != NONE && s->bitmap == NONE && t.group_tag == 'rmsh' && !s->water && count > 0 &&
		env_float("HALO_H3_MATERIAL_TINT", 1.0f) != 0.0f)
	{
		float tint[3] = { 1.0f, 1.0f, 1.0f }, albedo[4], diffuse[4];
		int k;

		if (template_option(build, template_tag, 0) == 0 && shader_constant(build, postprocess, template_tag, "albedo_color", albedo))
			for (k = 0; k < 3; k++)
				tint[k] = albedo[k];
		if (shader_constant(build, postprocess, template_tag, "diffuse_coefficient", diffuse) && diffuse[0] >= 0.0f)
			for (k = 0; k < 3; k++)
				tint[k] *= diffuse[0];
		/* (the main menu's Ark - ark_dome_cheap, the portal's dome that fills the plain under the
		cliff: a single lobe phong metal under a per-pixel environment map, its own sky cube
		(ark_cheap_sky_cubemap): in Halo 3 it shines with the sky - the 360's captures show the
		plain as bright as the sky over it (27 41 73 under 19 30 58). Here its diffuse half alone:
		a dark sea, 12 18 35. Its map times HALO_H3_MENU_ARK_LIGHT (3.3; 1: as before) - a
		STAND-IN for the reflection this engine's opaque shader does not draw) */
		if (build->menu_level && !strcmp(name, "ark_dome_cheap"))
			for (k = 0; k < 3; k++)
				tint[k] *= env_float("HALO_H3_MENU_ARK_LIGHT", 1.0f);
		/* (the main menu's lobby characters: their armour takes the player's colours in Halo 3
		(its change colours); undyed here they were white - bright light blue through the menu's
		screen effect where the references' Spartans are dark. Made in the player's colour, the
		roster bar's (HALO_H3_PLAYER_COLOR, steel 5E6A73 by default) - a STAND-IN: the colour is
		not the profile's and dyes the whole map, not its change-colour mask.
		HALO_H3_MENU_ARMOR=0: as stored) */
		if (build->menu_level && shader_asked_by_character && menu_flat_dye())
		{
			unsigned long colour = getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;

			for (k = 0; k < 3; k++)
			{
				float c = (float)((colour >> (16 - 8 * k)) & 0xFF) / 255.0f;

				tint[k] *= c * c * env_float("HALO_H3_MENU_ARMOR", 2.0f);
			}
		}
		/* (the main menu's alpha-blended materials - the matchmaking Earth's
		earth_core, a white glow inside the globe -: lit in Halo 3 by the
		level's light, drawn here by this engine's unlit transparent shader,
		so made in that light: the fake lightmap's (0.83 0.70 0.55), at the
		sky's exposure, as they are drawn over the sky. White before: the
		core hid the globe, so it was left out. HALO_H3_MENU_BLEND_LIGHT=0:
		as before) */
		if (build->menu_level && blend_mode == 3 && shader_asked_by_prop && env_float("HALO_H3_MENU_BLEND_LIGHT", 1.0f) != 0.0f)
		{
			float light[3] = { 0.83f, 0.70f, 0.55f };
			/* (the sky's exposure is not known yet: its rule's, the camera fx's
			least stops 0 on the main menu) */
			float exposure = h3_frame_enabled() ? env_float("HALO_H3_SKY_BAKE", 0.5f) : 1.0f;

			if (build->fake_light_count > 0)
				for (k = 0; k < 3; k++)
					light[k] = (float)(build->fake_light_sum[k] / build->fake_light_count);
			for (k = 0; k < 3; k++)
				tint[k] *= light[k] * exposure * env_float("HALO_H3_MENU_BLEND_LIGHT", 1.0f);
			/* (the matchmaking Earth's core as Halo 3 draws it - lit, alpha-blended, under its shell:
			out there no light reaches it, and it darkens what is behind the globe: the 360's
			"dark navy globe", its grid and coasts the shell's faint light over it. Before it was
			added, a pale wash over a bright sky. Its light HALO_H3_EARTH_CORE_DARK (0.05) of the
			menu's - a STAND-IN: the object's own light is not worked. HALO_H3_EARTH_CORE=1: added,
			as before; 0: none) */
			if (!strcmp(name, "earth_core") && env_float("HALO_H3_EARTH_CORE", 2.0f) == 2.0f)
				for (k = 0; k < 3; k++)
					tint[k] *= env_float("HALO_H3_EARTH_CORE_DARK", 0.05f);
			/* (the core added: in the square-root frame, additive_drawn) */
			if (!strcmp(name, "earth_core") && env_float("HALO_H3_EARTH_CORE", 2.0f) != 2.0f)
				for (k = 0; k < 3; k++)
					tint[k] = additive_drawn(build, tint[k] * env_float("HALO_H3_EARTH_CORE_LIGHT", 0.12f));
			/* (the storm's rings and wall: times HALO_H3_MENU_STORM_LIGHT, as round 8's one-map rings were -
			a STAND-IN by the captures) */
			/* (round 11: the rings are seen from UNDER - the menu's camera is 520 units below them - and what the
			menu's light leaves on a surface facing down is 0.120 0.098 0.049 (the fake lightmap's harmonics at that
			normal; logged at the bake as "facing ... down", which comes after the shaders: the numbers are written
			here and checked there). The rings took the whole light before, 0.83 0.70 0.55: five times brighter
			against the sky than MobyGames' capture, where they are the dark arcs (16 25 50) round a paler eye.
			HALO_H3_MENU_STORM_UNDER=0: the whole light. The lid (storm_thickness) keeps the whole light: it is
			the eye's own light seen through the hole - a STAND-IN) */
			if (menu_storm_layers(build) && !strncmp(name, "storm_", 6) && strcmp(name, "storm_thickness") &&
				env_float("HALO_H3_MENU_STORM_UNDER", 1.0f) != 0.0f)
			{
				for (k = 0; k < 3; k++)
					tint[k] *= menu_light_down[k] / light[k];
			}
			if (menu_storm_layers(build) && !strncmp(name, "storm_", 6) && env_float("HALO_H3_MENU_STORM_LIGHT", 0.25f) > 0.0f)
				for (k = 0; k < 3; k++)
					tint[k] *= env_float(!strcmp(name, "storm_thickness") ? "HALO_H3_MENU_STORM_WALL_LIGHT" : "HALO_H3_MENU_STORM_LIGHT",
						1.0f);
			platform_log("h3 level: %s: alpha-blended, made in the menu's light %.2f %.2f %.2f at the sky's exposure %.2f", name,
				light[0], light[1], light[2], exposure);
		}
		bitmap_tint_set(tint, material_env_share(build, postprocess, template_tag));
		/* (round 12, the white visor: a main menu character's material that the per-pixel pass will light
		(h3_menu_characters.c) mirrors its environment there - the level's cube map. Folding the environment's share
		into its base map as light as well (material_env_share: made for this engine's environment shader, which draws
		no environment map) counted it twice, and a visor's share is the most there is - specular coefficient 1 x
		environment contribution 2, read -: its albedo, the helmet's map times the tag's albedo colour 0.43 0.29 0.17
		(an amber, read), was made white whatever the light. Not folded for these. The condition is the one the
		pass's own is set by further down. HALO_H3_MENU_PIXEL_ENV_FOLD=1: folded, as before) */
		if (build->menu_level && shader_asked_by_character && character_light_set && menu_pixel_light() && t.group_tag == 'rmsh' &&
			env_float("HALO_H3_MENU_PIXEL_ENV_FOLD", 0.0f) == 0.0f)
		{
			bitmap_tint_set(tint, 0.0f);
		}
		/* (the main menu's storm's rings, storm_outer / mid / inner - Halo 3's default albedo, alpha
		blended: the base map (a grey cloud, the swirl in its alpha) times its detail map
		(cloud_detail, 10 / 3 / 4 repeats) times the detail multiplier, and the detail SLIDES: its
		translation's functions run x from 0 to -1 and y from 0 to 1, each over its own period
		(35 / 30, 30 / 40, 15 / 20 seconds). Round 8 made base x detail one still map. Now this
		engine's transparent shader with two maps: the base in the menu's light, and the detail -
		made times a quarter of the multiplier, multiplied twice over (double multiply: x 4 in
		light) - sliding by the shader's own animation. Its height map's parallax and its bump map
		are not drawn. HALO_H3_MENU_STORM_LAYERS=0: round 8's) */
		if (menu_storm_ring(build, name) && shader_asked_by_prop && blend_mode == 3 && bitmap_is_real(build, detail_tag))
		{
			float quarter[3], period = 0.0f;
			unsigned char d[0x30];
			unsigned long got = 0;
			long lit = bitmap_for(build, base_tag), detail;

			for (k = 0; k < 3; k++)
				quarter[k] = detail_multiplier_drawn() * detail_multiplier_drawn() * 0.25f;
			bitmap_tint_set(quarter, 0.0f);
			detail = bitmap_for(build, detail_tag);
			bitmap_tint_set(tint, material_env_share(build, postprocess, template_tag));
			s = &build->shaders[build->shader_count];
			if (lit != NONE && detail != NONE)
			{
				s->bitmap = lit;
				s->detail = detail;
				s->detail_scale = detail_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
				/* (a translation: type 2, a transition from its first value to its second over the period) */
				for (k = 0; k < 2; k++)
					if (shader_function_bytes(build, postprocess, template_tag, "detail_map", 5 + k, &period, d, sizeof(d), &got) && got >= 0xC &&
						period > 0.0f && be_float(d + 8) != be_float(d + 4))
					{
						s->detail_slide[k] = period / (be_float(d + 8) - be_float(d + 4));
					}
				platform_log("h3 level: %s: two maps: %s in the menu's light, %s x %.1f sliding a repeat in %.0f s along u, %.0f s along v", name,
					build->bitmaps[lit].path, build->bitmaps[detail].path, s->detail_scale, s->detail_slide[0], s->detail_slide[1]);
				detail_tag = NONE;
			}
		}
		/* (the storm's wall, storm_thickness - the cloud deck over the rings, the menu's sky overhead:
		its albedo alpha blended, and a 3-channel self-illumination whose channels' colours and
		intensity are periodic functions (the colours wander between black and blues over 40, 25
		and 35 seconds, the intensity a noise from 1 to 20): light flashing inside the cloud. Round
		7 and 8 left it out (its albedo alone was a flat lid). Now two maps: its albedo in the menu's
		light, and its illumination map's channels in their colours of the moment, added -
		h3_menu_scene.c makes that map again as the functions run (product option 104, a flash's
		record with waves). HALO_H3_MENU_STORM_WALL=0: left out) */
		if (menu_storm_layers(build) && !strcmp(name, "storm_thickness") && shader_asked_by_prop && blend_mode == 3 &&
			template_option(build, template_tag, 6) == 2)
		{
			float illum_scale[2] = { 1.0f, 1.0f }, intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			long illum_tag = shader_texture(build, postprocess, template_tag, "self_illum_map", illum_scale);
			float bump_scale[2] = { 1.0f, 1.0f };
			long bump_tag = shader_texture(build, postprocess, template_tag, "bump_map", bump_scale);
			long relief = bump_tag != NONE && bitmap_is_real(build, bump_tag) && env_float("HALO_H3_MENU_STORM_WALL_BUMP", 1.0f) != 0.0f ?
				bitmap_product(build, 105, base_tag, base_scale, bump_tag, bump_scale, NONE, NULL) : NONE;
			long lit = relief != NONE ? relief : bitmap_for(build, base_tag);
			long product = illum_tag != NONE && bitmap_is_real(build, illum_tag) && h3_menu_flash_count < H3_MENU_FLASHES ?
				bitmap_product(build, 104, illum_tag, illum_scale, NONE, illum_scale, NONE, NULL) : NONE;
			static char const *const names[4] = { "channel_a", "channel_b", "channel_c", "self_illum_intensity" };

			s = &build->shaders[build->shader_count];
			if (lit != NONE)
				s->bitmap = lit;
			if (relief != NONE)
			{
				snprintf(build->bitmaps[relief].path, sizeof(build->bitmaps[relief].path), "h3\\bitmaps\\%s lit", name);
				for (k = 0; k < 3; k++)
					build->bitmaps[relief].product_light[k] = tint[k];
			}
			if (lit != NONE && product != NONE)
			{
				struct h3_menu_flash *flash;
				char flash_path[128];
				long slot;
				int j;

				snprintf(flash_path, sizeof(flash_path), "h3\\bitmaps\\%s flash", name);
				for (slot = 0; slot < h3_menu_flash_count && strcmp(h3_menu_flashes[slot].path, flash_path); slot++)
					;
				flash = &h3_menu_flashes[slot];
				if (slot < h3_menu_flash_count && flash->source)
					free(flash->source);
				memset(flash, 0, sizeof(*flash));
				flash->extinction[0] = flash->extinction[1] = flash->extinction[2] = 1.0f;
				shader_constant(build, postprocess, template_tag, "self_illum_intensity", intensity);
				flash->intensity = intensity[0];
				flash->waves = TRUE;
				for (j = 0; j < 4; j++)
				{
					shader_function_wave(build, postprocess, template_tag, names[j], j < 3 ? 1 : 0, &flash->wave[j]);
					platform_log("h3 level: %s: %s %s: function %d, %.1f cycles in %.0f s, from %.2f to %.2f; %d colours %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f; range %.1f..%.1f",
						name, names[j], flash->wave[j].present ? "a periodic function" : "held", (int)flash->wave[j].function, flash->wave[j].frequency,
						flash->wave[j].period, flash->wave[j].low, flash->wave[j].high, (int)flash->wave[j].colours, flash->wave[j].colour[0][0],
						flash->wave[j].colour[0][1], flash->wave[j].colour[0][2], flash->wave[j].colour[1][0], flash->wave[j].colour[1][1],
						flash->wave[j].colour[1][2], flash->wave[j].colour[2][0], flash->wave[j].colour[2][1], flash->wave[j].colour[2][2],
						flash->wave[j].colour[3][0], flash->wave[j].colour[3][1], flash->wave[j].colour[3][2], flash->wave[j].range[0],
						flash->wave[j].range[1]);
				}
				snprintf(flash->path, sizeof(flash->path), "%s", flash_path);
				if (slot == h3_menu_flash_count)
					h3_menu_flash_count++;
				snprintf(build->bitmaps[product].path, sizeof(build->bitmaps[product].path), "%s", flash->path);
				build->bitmaps[product].flash = (short)(slot + 1);
				s->detail = product;
				s->detail_scale = illum_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
				s->detail_added = TRUE;
			}
			detail_tag = NONE;
		}
	}
	if (base_tag != NONE && s->bitmap == NONE && !getenv("HALO_H3_NO_DETAIL") && bitmap_is_real(build, detail_tag) && !s->water)
	{
		long detail = bitmap_for_mode(build, detail_tag, 1);
		long base = detail != NONE ? bitmap_for_mode(build, base_tag, 3) : NONE;

		if (base != NONE)
		{
			s->bitmap = base;
			s->detail = detail;
			s->detail_scale = detail_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
			/* (its v scale apart from its u: Sandtrap's copper's base 1 x 0.25
			under a detail of 0.25 x 0.25 - the detail 0.25 along u and 1 along
			v over the base) */
			if (detail_scale[0] > 0.0f && base_scale[1] > 0.0f)
				s->detail_aspect = (detail_scale[1] / base_scale[1]) / (detail_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f));
			if (build->bitmaps[base].scale_source == NONE || build->bitmaps[base].scale_source == detail)
				build->bitmaps[base].scale_source = detail;
			/* (round 14: two_detail (7) and two_detail_black_point (9) - Halo 3's base x detail x
			detail 2 x 4.59 squared, the second detail dropped before (81 render methods on the MP
			maps) -: the second detail the environment shader's micro detail (biased multiply, made
			a half on average as the first) and the base times 4.59 x its mean lightness too.
			HALO_H3_TWO_DETAIL_SECOND=0: dropped, as before) */
			{
				int albedo = template_option(build, template_tag, 0);

				if ((albedo == 7 || albedo == 9) && bitmap_is_real(build, detail2_tag) && env_float("HALO_H3_TWO_DETAIL_SECOND", 1.0f) != 0.0f)
				{
					long micro = bitmap_for_mode(build, detail2_tag, 1);

					if (micro != NONE && (build->bitmaps[base].scale_source2_plus_one == 0 || build->bitmaps[base].scale_source2_plus_one == micro + 1))
					{
						build->bitmaps[base].scale_source2_plus_one = micro + 1;
						s->micro_plus_one = micro + 1;
						s->micro_scale = detail2_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
						if (getenv("HALO_H3_DEBUG"))
							platform_log("h3 level: %s: two detail: its second detail the micro detail (scale %.2f)", name, s->micro_scale);
					}
				}
			}
			/* (albedo two_detail_overlay (6) - the main menu's desert: Halo 3
			blends its two details by the base map's alpha (lerp(detail,
			detail 2, base alpha)), times an overlay. Drawn before with the
			first detail alone. Now this engine's blended environment shader:
			alpha 1 its primary detail (here detail 2), 0 its secondary (the
			first) - the overlay left out. HALO_H3_TWO_DETAIL=0: as before) */
			if (t.group_tag == 'rmsh' && template_option(build, template_tag, 0) == 6 && bitmap_is_real(build, detail2_tag) &&
				env_float("HALO_H3_TWO_DETAIL", 1.0f) != 0.0f)
			{
				long second = bitmap_for_mode(build, detail2_tag, 1);

				s = &build->shaders[build->shader_count];
				if (second != NONE)
				{
					s->detail2 = s->detail;
					s->detail2_scale = s->detail_scale;
					s->detail = second;
					s->detail_scale = detail2_scale[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
					s->blended = TRUE;
					platform_log("h3 level: %s: two details blended by the base's alpha (%s x %.1f, %s x %.1f)", name,
						build->bitmaps[s->detail].path, s->detail_scale, build->bitmaps[s->detail2].path, s->detail2_scale);
				}
			}
		}
	}
	if (base_tag != NONE && s->bitmap == NONE)
		s->bitmap = bitmap_for(build, base_tag);
	bitmap_tint_set(NULL, 0.0f);
	s->base_scale[0] = base_scale[0];
	s->base_scale[1] = base_scale[1];
	if (s->has_illum)
		s->illum_scale /= base_scale[0] > 0.0f ? base_scale[0] : 1.0f;
	if (s->bump != NONE)
	{
		s->bump_scale[0] /= base_scale[0] > 0.0f ? base_scale[0] : 1.0f;
		s->bump_scale[1] /= base_scale[1] > 0.0f ? base_scale[1] : 1.0f;
	}
	(void)detail2_tag;
	(void)detail2_scale;
	if (s->water && s->ripple != NONE && s->reflection != NONE)
	{
		/* water: this engine's own (shader_transparent_water: ripples,
		reflection, the view's tints - water_shader_write) */
		s->group = 'swat';
		s->rendered = TRUE;
	}
	else if (s->water)
	{
		/* water: blended over the sea bed, scrolled (shader_transparent_chicago) */
		s->group = 'schi';
		s->blend = 0 | 0x100;
		if (plain_water && s->bitmap != NONE)
			build->bitmaps[s->bitmap].force_alpha = (short)env_float("HALO_H3_WATER_ALPHA", 170.0f);
	}
	else if (!strcmp(name, "water") && s->bitmap != NONE)
	{
		/* (the sky's ocean: opaque, scrolled as the level's water is) */
		s->scrolled = TRUE;
	}
	else if (flat_colour)
	{
		s->bitmap = bitmap_generated(build, "h3\\bitmaps\\flat colour", 2);
		s->rendered = s->bitmap != NONE;
	}
	else if (!strncmp(name, "skydome", 7) && t.group_tag == 'rmsh' && base_tag == NONE)
	{
		/* (Halo 3's sky dome: a constant albedo its atmosphere lights; here a
		gradient made for it, horizon to zenith) */
		s->dome = TRUE;
		s->bitmap = bitmap_generated(build, "h3\\bitmaps\\sky_gradient", 0);
		{
			float albedo[4];

			if (h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) && count > 0 &&
				shader_constant(build, postprocess, h3_cache_reference(cache, postprocess), "albedo_color", albedo))
			{
				memcpy(build->sky_dome_albedo, albedo, sizeof(build->sky_dome_albedo));
			}
		}
	}
	else if (blend_mode == 1 || blend_mode == 2 || blend_mode == 3 || blend_mode == 5)
	{
		/* (Halo 3's blend modes: 1 additive, 2 multiply, 3 alpha blend, 5
		pre-multiplied alpha) - this engine's: 3 add, 1 multiply, 0 alpha */
		s->group = 'schi';
		s->blend = blend_mode == 1 ? 3 : blend_mode == 2 ? 1 : 0;
		/* (the matchmaking Earth's earth_core - an alpha-blended glow at the
		middle of its added shell: Halo 3 draws it before the shell, far to
		near; this engine sorts an object's blended parts by their centroids,
		the same point for both, so the core came over the shell and hid it.
		Drawn added, its map's colour times its alpha (premultiplied: the
		light times the alpha, bitmap premultiplied), which needs no order) */
		if (build->menu_level && blend_mode == 3 && shader_asked_by_prop && !strcmp(name, "earth_core") &&
			env_float("HALO_H3_EARTH_CORE", 2.0f) != 2.0f && s->bitmap != NONE)
		{
			s->blend = 3;
			build->bitmaps[s->bitmap].premultiplied = TRUE;
		}
		if (s->edge_fade)
			s->blend |= 0x200;
	}
	/* (the main menu's sky's alpha-blended solids - the space tether's debris on the cliff, the
	skyline along the horizon, the cruisers' plates: lit in Halo 3, dark shapes against the storm
	on the references; this engine's transparent shader draws them unlit - the debris a pale ghost
	(its map's alpha is not its opacity), the skyline a white strip. Their maps made in the
	menu's light at the sky's exposure times HALO_H3_MENU_SKY_SOLID (0.6; 0: as before), the
	debris opaque - a STAND-IN: no atmosphere on them) */
	if (build->menu_level && s->group == 'schi' && s->blend == 0 && base_tag != NONE && !shader_asked_by_prop &&
		(!strcmp(name, "tether_debris") || !strcmp(name, "skyline") || !strcmp(name, "cruiser_plate")) &&
		env_float("HALO_H3_MENU_SKY_SOLID", 0.6f) > 0.0f)
	{
		float tint[3] = { 0.83f, 0.70f, 0.55f };
		long lit;
		int k;

		for (k = 0; k < 3; k++)
			tint[k] *= (h3_frame_enabled() ? env_float("HALO_H3_SKY_BAKE", 0.5f) : 1.0f) * env_float("HALO_H3_MENU_SKY_SOLID", 0.6f);
		/* (round 12, the skyline: its cards stand upright facing the cliff, square to the menu's low light - the fake
		lightmap's light at such a normal is 0.088 0.088 0.085 (the objects' log: "square"), a ninth of the light on
		a surface facing it, which the stand-in above gives them: a dark city, hazed in the make (haze_texel).
		HALO_H3_MENU_SKYLINE_LIGHT=0: the stand-in) */
		if (!strcmp(name, "skyline") && env_float("HALO_H3_MENU_SKYLINE_LIGHT", 1.0f) != 0.0f)
		{
			static float const square[3] = { 0.088f, 0.088f, 0.085f };

			for (k = 0; k < 3; k++)
				tint[k] = square[k] * (h3_frame_enabled() ? env_float("HALO_H3_SKY_BAKE", 0.5f) : 1.0f) * env_float("HALO_H3_MENU_SKYLINE_LIGHT", 1.0f);
		}
		bitmap_tint_set(tint, 0.0f);
		lit = bitmap_for(build, base_tag);
		bitmap_tint_set(NULL, 0.0f);
		if (lit != NONE)
		{
			s->bitmap = lit;
			if (!strcmp(name, "tether_debris"))
				build->bitmaps[lit].force_alpha = 255;
		}
	}
	/* (a lobby character's material whose base map was made untinted - one with a detail map, the
	Chief's and the Arbiter's: the armour's colour as above, the map made again in it) */
	if (build->menu_level && shader_asked_by_character && s->bitmap != NONE && base_tag != NONE && !build->bitmaps[s->bitmap].tint_key &&
		!build->bitmaps[s->bitmap].product && s->group != 'schi' && menu_flat_dye())
	{
		unsigned long colour = getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;
		float tint[3];
		long dyed;
		int k;

		for (k = 0; k < 3; k++)
		{
			float c = (float)((colour >> (16 - 8 * k)) & 0xFF) / 255.0f;

			tint[k] = c * c * env_float("HALO_H3_MENU_ARMOR", 2.0f);
		}
		bitmap_tint_set(tint, 0.0f);
		dyed = bitmap_for_mode(build, base_tag, s->detail != NONE ? 3 : 0);
		bitmap_tint_set(NULL, 0.0f);
		if (dyed != NONE)
			s->bitmap = dyed;
	}
	/* (and one whose albedo is made one map of several - the product's own tint; once a map) */
	else if (build->menu_level && shader_asked_by_character && s->bitmap != NONE && build->bitmaps[s->bitmap].product &&
		build->bitmaps[s->bitmap].product_option < 100 && !build->bitmaps[s->bitmap].tint_key && s->group != 'schi' &&
		menu_flat_dye())
	{
		unsigned long colour = getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;
		int k;

		for (k = 0; k < 3; k++)
		{
			float c = (float)((colour >> (16 - 8 * k)) & 0xFF) / 255.0f;

			build->bitmaps[s->bitmap].product_tint[k] *= c * c * env_float("HALO_H3_MENU_ARMOR", 2.0f);
		}
		/* (marked: not dyed again by another material of the same map) */
		build->bitmaps[s->bitmap].tint_key = 0x80000001UL;
	}
	/* (the matchmaking Earth's hologram: its maps - earth_color, light_detail - slide in Halo 3
	(their translations animated), the globe's continents drifting round it; here its one made
	map slides along u, a turn each HALO_H3_EARTH_TURN seconds (90; 0: still, as before) - a
	STAND-IN for the tag's own function, which is not read) */
	if (build->menu_level && shader_asked_by_prop && !strcmp(name, "earth_holo") && s->group == 'schi')
		s->slide_period = env_float("HALO_H3_EARTH_TURN", 90.0f);
	/* (the tether's debris: solid) */
	if (build->menu_level && !shader_asked_by_prop && !strcmp(name, "tether_debris") && s->group == 'schi' && s->blend == 0 &&
		s->bitmap != NONE && env_float("HALO_H3_MENU_SKY_SOLID", 0.6f) > 0.0f)
	{
		s->group = 'senv';
	}
	/* (the main menu's lobby characters' emblem: their models' "decals" region is a mesh of the
	player's emblem on the armour - the Spartan's shoulder and chest, the Elite's -, its
	material (mp_personal_decals, the campaign Chief's mc_emblem) a decal whose maps Halo 3
	sets at run time: no map of its own, so it was not drawn. Now the emblem made a map
	(bitmap_emblem_write), alpha-blended. HALO_H3_MENU_EMBLEM=0: not drawn, as before) */
	if (build->menu_level && shader_asked_by_character && s->bitmap == NONE && (!strcmp(name, "mp_personal_decals") || !strcmp(name, "mc_emblem")) &&
		env_float("HALO_H3_MENU_EMBLEM", 1.0f) != 0.0f)
	{
		long emblem = bitmap_generated(build, "h3\\bitmaps\\emblem", 6);

		s = &build->shaders[build->shader_count];
		if (emblem != NONE)
		{
			s->bitmap = emblem;
			s->group = 'schi';
			s->blend = 0;
			/* (lit per pixel: a model shader's decal - drawn by the pass with the armour, in its light) */
			if (menu_pixel_light() && character_light_set)
			{
				s->group = 'senv';
				s->pixel_decal = TRUE;
			}
		}
	}
	/* (a main menu lobby character's opaque material: its lobby's light cube, bitmap_light_cube_write.
	HALO_H3_MENU_SPECULAR=0: none, as before) */
	if (build->menu_level && shader_asked_by_character && character_light_set && s->bitmap != NONE && s->group == 'senv' && !s->water &&
		env_float("HALO_H3_MENU_SPECULAR", 1.7f) != 0.0f)
	{
		long cube = bitmap_generated(build, character_light_set == 1 ? "h3\\bitmaps\\menu light custom" : "h3\\bitmaps\\menu light campaign",
			(short)(character_light_set == 1 ? 7 : 8));

		s = &build->shaders[build->shader_count];
		if (cube != NONE)
		{
			s->character_light = character_light_set;
			s->reflection = cube;
		}
		/* (lit per pixel: its material model's values - cook_torrance's (option 2) specular
		coefficient times its analytical share, roughness, environment map share; another
		model's: a dull stand-in) */
		if (cube != NONE && menu_pixel_light() && s->pixel_decal)
		{
			s->pixel_lit = TRUE;
			s->pixel_values[0] = 0.0f;
			s->pixel_values[1] = 0.5f;
			s->pixel_values[2] = 8.0f;
			s->pixel_values[3] = 0.0f;
			s->pixel_values[11] = 1.0f;
		}
		else if (cube != NONE && menu_pixel_light() && t.group_tag == 'rmsh' && count > 0)
		{
			float coefficient[4] = { 0.0f }, analytical[4] = { 1.0f }, roughness[4] = { 0.4f }, environment[4] = { 0.0f }, area[4] = { 0.0f },
				fresnel[4] = { 0.5f, 0.5f, 0.5f }, albedo_blend[4] = { 0.0f };
			int model = template_option(build, template_tag, 4);
			boolean read = shader_constant(build, postprocess, template_tag, "specular_coefficient", coefficient);

			shader_constant(build, postprocess, template_tag, "analytical_specular_contribution", analytical);
			shader_constant(build, postprocess, template_tag, "roughness", roughness);
			shader_constant(build, postprocess, template_tag, "environment_map_specular_contribution", environment);
			shader_constant(build, postprocess, template_tag, "area_specular_contribution", area);
			shader_constant(build, postprocess, template_tag, "fresnel_color", fresnel);
			shader_constant(build, postprocess, template_tag, "albedo_blend", albedo_blend);
			s = &build->shaders[build->shader_count];
			s->pixel_lit = TRUE;
			s->pixel_values[0] = read ? coefficient[0] * analytical[0] : 0.1f;
			s->pixel_values[1] = roughness[0];
			if (s->bump != NONE)
				s->pixel_values[2] += 1.0f;
			s->pixel_values[3] = read ? coefficient[0] * (environment[0] + area[0]) : 0.05f;
			s->pixel_values[4] = fresnel[0], s->pixel_values[5] = fresnel[1], s->pixel_values[6] = fresnel[2];
			s->pixel_values[7] = albedo_blend[0];
			/* (round 9: its specular tint - the highlight's colour face on -, its diffuse coefficient, and its
			environment's tint taken into the environment's share by its brightness) */
			{
				float tint[4] = { 0.5f, 0.5f, 0.5f }, diffuse[4] = { 1.0f }, env_tint[4] = { 1.0f, 1.0f, 1.0f };

				shader_constant(build, postprocess, template_tag, "specular_tint", tint);
				shader_constant(build, postprocess, template_tag, "diffuse_coefficient", diffuse);
				shader_constant(build, postprocess, template_tag, "env_tint_color", env_tint);
				s->pixel_values[8] = tint[0], s->pixel_values[9] = tint[1], s->pixel_values[10] = tint[2];
				s->pixel_values[11] = diffuse[0];
				if (read && env_float("HALO_H3_MENU_ENV_TINT", 1.0f) != 0.0f)
					s->pixel_values[3] = coefficient[0] * (environment[0] * (0.299f * env_tint[0] + 0.587f * env_tint[1] + 0.114f * env_tint[2]) + area[0]);
				/* (tests, HALO_H3_SHADER_CONSTANTS=part-of-a-name: every real constant of the material as its tag holds it) */
				if (getenv("HALO_H3_SHADER_CONSTANTS") && strstr(name, getenv("HALO_H3_SHADER_CONSTANTS")))
				{
					struct h3_cache_tag template_info;
					long name_count, constant_count, i;
					unsigned long names, constants;

					if (h3_cache_tag_get(cache, template_tag, &template_info) && h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) &&
						h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants) && constant_count == name_count)
					{
						for (i = 0; i < name_count; i++)
							platform_log("h3 level: character material %s: constant %s = %.3f %.3f %.3f %.3f (template %s)", name,
								h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), h3_cache_readf(cache, constants + 0x10 * i),
								h3_cache_readf(cache, constants + 0x10 * i + 4), h3_cache_readf(cache, constants + 0x10 * i + 8),
								h3_cache_readf(cache, constants + 0x10 * i + 12), h3_cache_tag_name(cache, template_tag));
					}
				}
				if (getenv("HALO_H3_MENU_LOG") || getenv("HALO_H3_DEBUG"))
					platform_log("h3 level: character material %s: diffuse coefficient %.3f, specular tint %.2f %.2f %.2f, environment tint %.2f %.2f %.2f",
						name, diffuse[0], tint[0], tint[1], tint[2], env_tint[0], env_tint[1], env_tint[2]);
			}
			if (getenv("HALO_H3_MENU_LOG") || getenv("HALO_H3_DEBUG"))
				platform_log("h3 level: character material %s lit per pixel: material model %d, specular coefficient %.3f (analytical %.3f, area %.3f, environment %.3f), roughness %.3f, fresnel %.2f %.2f %.2f, albedo blend %.2f, bump %s, change colours %s",
					name, model, coefficient[0], analytical[0], area[0], environment[0], roughness[0], fresnel[0], fresnel[1], fresnel[2], albedo_blend[0],
					s->bump != NONE ? "yes" : "no", s->change_map != NONE ? "yes" : "no");
		}
	}
	s->rendered = s->bitmap != NONE || s->group == 'swat';
	snprintf(s->path, sizeof(s->path), "h3\\shaders\\%s", name);
	if (getenv("HALO_H3_DEBUG"))
	{
		fprintf(stderr, "h3 level: shader %ld %s (%c%c%c%c) base %s (%.2f) detail %s (%.2f) blend %ld%s%s\n",
			build->shader_count, name, (char)(t.group_tag >> 24), (char)(t.group_tag >> 16), (char)(t.group_tag >> 8),
			(char)t.group_tag, s->bitmap != NONE ? build->bitmaps[s->bitmap].path : "-", s->base_scale[0],
			s->detail != NONE ? build->bitmaps[s->detail].path : "-", s->detail_scale, blend_mode,
			s->alpha_tested ? " alpha-tested" : "", s->water ? " water" : "");
	}
	/* (its base map's alpha drawn: kept; else the base made DXT1 when it is
	written, bitmap_got) */
	if (s->bitmap != NONE && (s->alpha_tested || s->group == 'schi' || s->water || s->blended || s->blend || s->dome))
		build->bitmaps[s->bitmap].needs_alpha = TRUE;
	/* (HALO_H3_SHADER_AUDIT=1: one line a render method - its group, its
	template (the options of each category, Halo 3's render_method_definition
	order) and how this engine draws it; tools/shader_audit.py adds them up) */
	if (getenv("HALO_H3_SHADER_AUDIT"))
	{
		struct bitmap const *b = s->bitmap != NONE ? &build->bitmaps[s->bitmap] : NULL;
		char const *kind = s->group == 'swat' || s->h3_water ? "water" : s->water ? "water-blended" : s->dome ? "dome" :
			flat_colour ? "flat" : !b ? "NOT-DRAWN" : b->generated_kind == 5 && b->h3_tag == NONE ? "glow" :
			b->product && b->product_option >= 100 ? "illum" : b->product ? "albedo-product" :
			s->detail != NONE ? "base+detail" : "base";

		platform_log("h3 audit: %c%c%c%c %s %s blend %ld %s%s", (char)(t.group_tag >> 24), (char)(t.group_tag >> 16),
			(char)(t.group_tag >> 8), (char)t.group_tag, template_tag != NONE ? tag_short_name(h3_cache_tag_name(cache, template_tag)) : "-",
			kind, blend_mode, h3_cache_tag_name(cache, tag), base_tag != NONE && !bitmap_is_real(build, base_tag) ? " (stand-in base)" : "");
	}
	build->shader_count++;

	return (short)(build->shader_count - 1);
}

/* ---------- private code: the atmosphere */

/* one atmosphere setting (0xA4 bytes of the sky_atm_parameters' block) */
H3_ALIGN static void atmosphere_setting_read(struct h3_cache *cache, unsigned long at, struct atmosphere *a)
{
	float pitch = h3_cache_readf(cache, at + 0x08) * 3.1415926535f / 180.0f;
	float heading = h3_cache_readf(cache, at + 0x0C) * 3.1415926535f / 180.0f;
	float intensity = h3_cache_readf(cache, at + 0x1C);
	int k;

	a->on = (h3_cache_read16(cache, at) & 1) != 0;
	snprintf(a->name, sizeof(a->name), "%s", h3_cache_string(cache, h3_cache_read32(cache, at + 4)));
	/* (heading from x toward y, pitch up: Last Resort's 175 and 40 are its
	lightprobe's dominant light, measured) */
	a->sun[0] = cosf(pitch) * cosf(heading);
	a->sun[1] = cosf(pitch) * sinf(heading);
	a->sun[2] = sinf(pitch);
	for (k = 0; k < 3; k++)
	{
		a->sun_intensity[k] = h3_cache_readf(cache, at + 0x10 + 4 * k) * intensity;
		a->rayleigh[k] = h3_cache_readf(cache, at + 0x44 + 4 * k);
		a->mie[k] = h3_cache_readf(cache, at + 0x50 + 4 * k);
		a->rayleigh_theta[k] = h3_cache_readf(cache, at + 0x5C + 4 * k);
		a->mie_theta[k] = h3_cache_readf(cache, at + 0x68 + 4 * k);
	}
	a->sea_level = h3_cache_readf(cache, at + 0x20);
	a->rayleigh_height = h3_cache_readf(cache, at + 0x24);
	a->mie_height = h3_cache_readf(cache, at + 0x28);
	a->g = h3_cache_readf(cache, at + 0x34);
	a->distance_bias = h3_cache_readf(cache, at + 0x3C);
	a->maximum_thickness = h3_cache_readf(cache, at + 0x40);
	if (a->rayleigh_height <= 0.0f || a->mie_height <= 0.0f || getenv("HALO_H3_NO_ATMOSPHERE"))
		a->on = FALSE;
}

/* the level's atmosphere settings (its sky_atm_parameters' block at 0x34):
the level's the first, the sky's the first named for the sky dome
("skydome"), else the level's; off when the tag or its flag (enable
atmosphere, bit 0) is not there */
H3_ALIGN static void atmosphere_read(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long tag = h3_cache_find_tag(cache, 'skya', NULL), count, i, sky = NONE;
	unsigned long settings;
	struct h3_cache_tag t;

	memset(&build->atmosphere_level, 0, sizeof(build->atmosphere_level));
	memset(&build->atmosphere_sky, 0, sizeof(build->atmosphere_sky));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x34, 0xA4, &count, &settings) || count < 1)
		return;
	for (i = 0; i < count && sky == NONE; i++)
	{
		if (strstr(h3_cache_string(cache, h3_cache_read32(cache, settings + 0xA4 * i + 4)), "skydome"))
			sky = i;
	}
	for (i = 0; i < 2; i++)
	{
		struct atmosphere *a = i ? &build->atmosphere_sky : &build->atmosphere_level;

		atmosphere_setting_read(cache, settings + 0xA4 * (i && sky != NONE ? sky : 0), a);
		platform_log("h3 level: atmosphere (%s) %s: %s, sun %.2f %.2f %.2f x %.2f %.2f %.2f, rayleigh %.5f %.5f %.5f height %.0f, mie %.5f %.5f %.5f height %.1f, g %.2f",
			i ? "sky" : "level", a->name, a->on ? "on" : "off", a->sun[0], a->sun[1], a->sun[2], a->sun_intensity[0], a->sun_intensity[1],
			a->sun_intensity[2], a->rayleigh[0], a->rayleigh[1], a->rayleigh[2], a->rayleigh_height, a->mie[0], a->mie[1], a->mie[2],
			a->mie_height, a->g);
	}
}

H3_ALIGN static void frame_atmosphere_copy(struct atmosphere const *a, struct halo_h3_frame_atmosphere *o)
{
	int k;

	o->on = a->on;
	for (k = 0; k < 3; k++)
	{
		o->sun[k] = a->sun[k];
		o->sun_intensity[k] = a->sun_intensity[k];
		o->rayleigh[k] = a->rayleigh[k];
		o->mie[k] = a->mie[k];
		o->rayleigh_theta[k] = a->rayleigh_theta[k];
		o->mie_theta[k] = a->mie_theta[k];
	}
	o->sea_level = a->sea_level;
	o->rayleigh_height = a->rayleigh_height;
	o->mie_height = a->mie_height;
	o->g = a->g;
	o->distance_bias = a->distance_bias;
	o->maximum_thickness = a->maximum_thickness;
}

/* (h3/light-1) the frame pass's atmospheres: every setting of the level's
sky_atm_parameters, and which each cluster is drawn through - the structure
BSP's atmosphere palette (0x94: a name and the setting's index, 8 bytes
each) by the cluster's atmosphere index (the cluster's byte 0x19; its sky
index 0x18 and camera fx index 0x1A beside it, the kit's own tag's field
names). A cluster with none, and a level with no palette (the multiplayer
maps), take the first setting */
H3_ALIGN static void frame_atmospheres_write(struct build *build, struct h3_frame_level *f)
{
	struct h3_cache *cache = build->cache;
	long tag = h3_cache_find_tag(cache, 'skya', NULL), count = 0, palette_count = 0, cluster_count = 0, i, used[H3_FRAME_SETTINGS];
	unsigned long settings = 0, palette = 0, clusters = 0;
	struct h3_cache_tag t;

	frame_atmosphere_copy(&build->atmosphere_level, &f->level);
	frame_atmosphere_copy(&build->atmosphere_sky, &f->sky);
	f->setting_count = 0;
	memset(f->cluster_setting, 0xFF, sizeof(f->cluster_setting));
	memset(used, 0, sizeof(used));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x34, 0xA4, &count, &settings) || count < 1)
		return;
	for (i = 0; i < count && i < H3_FRAME_SETTINGS; i++)
	{
		struct atmosphere a;

		memset(&a, 0, sizeof(a));
		atmosphere_setting_read(cache, settings + 0xA4 * i, &a);
		frame_atmosphere_copy(&a, &f->settings[i]);
		snprintf(f->setting_names[i], sizeof(f->setting_names[i]), "%s", a.name);
	}
	f->setting_count = (int)(count < H3_FRAME_SETTINGS ? count : H3_FRAME_SETTINGS);
	if (!h3_cache_block(cache, build->sbsp + 0x94, 8, &palette_count, &palette))
		palette_count = 0;
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
		cluster_count = 0;
	for (i = 0; i < cluster_count && i < H3_FRAME_CLUSTERS; i++)
	{
		unsigned char const *c = h3_cache_at(cache, clusters + H3_CLUSTER_SIZE * i + 0x18, 4);
		int index = c ? (signed char)c[1] : -1, setting = 0;

		if (index >= 0 && index < palette_count)
			setting = h3_cache_read16(cache, palette + 8 * index + 4);
		if (setting < 0 || setting >= f->setting_count)
			setting = 0;
		f->cluster_setting[i] = (signed char)setting;
		used[setting]++;
	}
	for (i = 0; i < f->setting_count; i++)
	{
		if (used[i])
			platform_log("h3 level: atmosphere setting %ld %s: %ld clusters (sun x %.2f %.2f %.2f, mie %.5f height %.1f)", i, f->setting_names[i], used[i],
				f->settings[i].sun_intensity[0], f->settings[i].sun_intensity[1], f->settings[i].sun_intensity[2], f->settings[i].mie[1],
				f->settings[i].mie_height);
	}
}

/* Halo 3's scattering between a view point and a point of the scene
(atmosphere.fx compute_scattering, read for its rule): the extinction
(times the scene's light) and the inscatter (added), linear light */
H3_ALIGN static void atmosphere_scatter(struct atmosphere const *a, float const *view, float const *scene, float extinction[3],
	float inscatter[3])
{
	float v[3], dist, c, view_height, scene_height, diff, dp, dm, hg;
	int k;

	if (!a->on)
	{
		extinction[0] = extinction[1] = extinction[2] = 1.0f;
		inscatter[0] = inscatter[1] = inscatter[2] = 0.0f;
		return;
	}
	for (k = 0; k < 3; k++)
		v[k] = view[k] - scene[k];
	dist = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	if (dist > 1e-4f)
		for (k = 0; k < 3; k++)
			v[k] /= dist;
	c = -(v[0] * a->sun[0] + v[1] * a->sun[1] + v[2] * a->sun[2]);
	dist = dist + a->distance_bias > 0.0f ? dist + a->distance_bias : 0.0f;
	if (dist > a->maximum_thickness)
		dist = a->maximum_thickness;
	view_height = view[2] - a->sea_level > 0.0f ? view[2] - a->sea_level : 0.0f;
	scene_height = scene[2] - a->sea_level > 0.0f ? scene[2] - a->sea_level : 0.0f;
	diff = view_height - scene_height;
	if (diff * diff > 0.001f)
	{
		dp = -(expf(-view_height / a->mie_height) - expf(-scene_height / a->mie_height)) * dist * a->mie_height / diff;
		dm = -(expf(-view_height / a->rayleigh_height) - expf(-scene_height / a->rayleigh_height)) * dist * a->rayleigh_height / diff;
	}
	else
	{
		dp = expf(-view_height / a->mie_height) * dist;
		dm = expf(-view_height / a->rayleigh_height) * dist;
	}
	/* (h3/light-1: Halo 3's constant here is its "Heyey-Greenstein constant
	plus one", 1 + g, not the textbook's 1 + g squared - with it the far
	haze of Guardian comes out the tag test's, 0.034 0.158 0.118 against
	0.036 0.167 0.123 measured at 1.77 stops; with g squared it is 1.24 x
	that. The old term with the frame pass off, the look before) */
	hg = powf(1.0f + (h3_frame_enabled() ? a->g : a->g * a->g) - 2.0f * a->g * c, -1.5f);
	for (k = 0; k < 3; k++)
	{
		float total = a->rayleigh[k] + a->mie[k];

		extinction[k] = expf(-(a->rayleigh[k] * dm + a->mie[k] * dp));
		inscatter[k] = total > 0.0f ? a->sun_intensity[k] / total *
			(a->rayleigh_theta[k] * (1.0f + c * c) + a->mie_theta[k] * (1.0f - a->g * a->g) * hg) * (1.0f - extinction[k]) : 0.0f;
	}
}

/* ---------- private code: lightmaps */

H3_ALIGN static struct atlas *atlas_new(struct build *build)
{
	struct atlas *a;

	if (build->atlas_count >= MAXIMUM_ATLASES)
		return NULL;
	a = &build->atlases[build->atlas_count];
	a->rgb = calloc((unsigned long)LIGHTMAP_ATLAS * LIGHTMAP_ATLAS, 3);
	if (!a->rgb)
		return NULL;
	a->x = a->y = a->row = 0;
	build->atlas_count++;

	return a;
}

H3_ALIGN static short atlas_place(struct build *build, long w, long h, long *x, long *y)
{
	struct atlas *a = build->atlas_count ? &build->atlases[build->atlas_count - 1] : atlas_new(build);

	if (!a || w > LIGHTMAP_ATLAS || h > LIGHTMAP_ATLAS)
		return NONE;
	if (a->x + w > LIGHTMAP_ATLAS)
	{
		a->x = 0;
		a->y += a->row;
		a->row = 0;
	}
	if (a->y + h > LIGHTMAP_ATLAS)
	{
		a = atlas_new(build);
		if (!a)
			return NONE;
	}
	*x = a->x;
	*y = a->y;
	a->x += w;
	if (h > a->row)
		a->row = h;

	return (short)(build->atlas_count - 1);
}

/* a light (0..: Halo 3's linear light, times the exposure) as this
engine's lightmap texel. Halo 3 lights in linear space - its albedo maps
decoded from their curve (xRGB, about gamma 2), the light times the
albedo, the frame encoded again for the screen (final_composite) - while
this engine multiplies the colours as they are on the screen: the texel
is the light's square root, which makes the product the same (the square
root of a product the product of the square roots). With the overbright
pass (h2_lighting_h3_overbright: the texture pass doubles it) the texel
holds half, so the light reaches twice its albedo, as Halo 3's sun does;
without it, it stops at the albedo */
/* the lightmap's response (HALO_H3_LIGHTMAP_GAMMA): the light to this
power first (a test) */
static float light_gamma = 1.0f;
static float light_texel_scale = 1.0f;   /* 0.5 overbright (light_texel_begin) */

H3_ALIGN static void light_texel_begin(void)
{
	light_texel_scale = h2_lighting_h3_overbright() ? 0.5f : 1.0f;
}

/* (the main menu's ground and its sky's opaque layers - the plain, the mountains: its fake
lightmap holds one dim light (0.83 0.70 0.55 x the bake) and the scene's sun is not in it, so the
desert came out near black under the menu's screen effect where a 360 shows it as bright as the
sky or brighter (the references' main menu and lobby captures). Their light times this
(HALO_H3_MENU_SUN; 1: as before) - a STAND-IN: the scene's own sun and exposure are not read) */
H3_ALIGN static float menu_sun_of(struct build const *build)
{
	/* (round 10: 1. Rounds 5-9 multiplied the menu's lightmap and sky layers by 5, the Ark by 3.3, the far plain by 3,
	the storm by 3, and lifted the exposure 1.2 stops - stand-ins, each fitted to the captures. With the scene's light
	as it is made and the camera fx's exposure at the TOP of its range, 3 stops (h3_frame.c), the picture is the
	captures' without any of them;)*/
	return build->menu_level ? env_float("HALO_H3_MENU_SUN", 1.0f) : 1.0f;
}

H3_ALIGN static unsigned char light_texel(float value)
{
	if (value > 0.0f && light_gamma != 1.0f)
		value = powf(value, light_gamma);
	if (value < 0.0f)
		value = 0.0f;
	value = sqrtf(value) * light_texel_scale;
	if (value > 1.0f)
		value = 1.0f;
	return (unsigned char)(value * 255.0f + 0.5f);
}

/* a patch of one light (4 x 4 texels, its middle used) */
H3_ALIGN static struct placed_page patch_place(struct build *build, float const light[3])
{
	struct placed_page p;
	long i, j;

	memset(&p, 0, sizeof(p));
	p.atlas = atlas_place(build, 4, 4, &p.x, &p.y);
	p.w = p.h = 4;
	if (p.atlas != NONE)
	{
		for (j = 0; j < 4; j++)
		{
			for (i = 0; i < 4; i++)
			{
				unsigned char *o = build->atlases[p.atlas].rgb + 3 * ((p.y + j) * LIGHTMAP_ATLAS + p.x + i);

				o[0] = light_texel(light[0]);
				o[1] = light_texel(light[1]);
				o[2] = light_texel(light[2]);
			}
		}
	}
	return p;
}

H3_ALIGN static struct placed_page const *page_neutral(struct build *build)
{
	if (!build->neutral_made)
	{
		float light[3];

		light[0] = light[1] = light[2] = env_float("HALO_H3_NEUTRAL_LIGHT", 0.7f);
		build->neutral = patch_place(build, light);
		build->neutral_made = TRUE;
	}
	return &build->neutral;
}

/* the full light patch (the sky's: drawn as bright as its maps) */
H3_ALIGN static struct placed_page const *page_bright(struct build *build)
{
	if (!build->bright_made)
	{
		float light[3];

		light[0] = light[1] = light[2] = env_float("HALO_H3_SKY_LIGHT", 1.0f);
		build->bright = patch_place(build, light);
		build->bright_made = TRUE;
	}
	return &build->bright;
}

/* DXT5's colour block decoded (16 RGB texels, 0..1) */
H3_ALIGN static void dxt_colors(unsigned char const *block, float out[16][3])
{
	unsigned long c0 = (unsigned long)block[0] | ((unsigned long)block[1] << 8);
	unsigned long c1 = (unsigned long)block[2] | ((unsigned long)block[3] << 8);
	unsigned long bits = read32(block + 4);
	float colors[4][3];
	int i, k;

	colors[0][0] = ((c0 >> 11) & 31) / 31.0f; colors[0][1] = ((c0 >> 5) & 63) / 63.0f; colors[0][2] = (c0 & 31) / 31.0f;
	colors[1][0] = ((c1 >> 11) & 31) / 31.0f; colors[1][1] = ((c1 >> 5) & 63) / 63.0f; colors[1][2] = (c1 & 31) / 31.0f;
	for (k = 0; k < 3; k++)
	{
		{
			colors[2][k] = (2.0f * colors[0][k] + colors[1][k]) / 3.0f;
			colors[3][k] = (colors[0][k] + 2.0f * colors[1][k]) / 3.0f;
		}
	}
	for (i = 0; i < 16; i++)
	{
		int index = (int)((bits >> (2 * i)) & 3);

		for (k = 0; k < 3; k++)
			out[i][k] = colors[index][k];
	}
}

/* the lightprobe atlas: its place in the first atlas (baked once the
geometry has said each texel's normal, lightprobe_bake) */
H3_ALIGN static void lightprobe_place(struct build *build)
{
	struct placed_page *p = &build->lightprobe;

	if (!build->lightprobe_slices || !build->intensity_slices)
		return;
	p->atlas = atlas_place(build, LIGHTPROBE_KEPT, LIGHTPROBE_KEPT, &p->x, &p->y);
	p->w = p->h = LIGHTPROBE_KEPT;
	p->whole = TRUE;
	if (p->atlas != NONE)
		build->lightprobe_normals = calloc((unsigned long)LIGHTPROBE_KEPT * LIGHTPROBE_KEPT, 3 * sizeof(float));
}

/* (round 12) the main menu's fake lightmap as a palette of normals. Its level has ONE light - a 16 x 16 lightprobe
texture, the same everywhere - and its surfaces have no lightmap coordinates, so every surface took one texel's
colour: level ground's (round 11), whichever way it faced. The tether's wreck - level geometry, not an object: the
objects' light and its stand-in gain never reached it - stood as bright as flat ground of its albedo, 0.42 against
the terrain's 0.20: the palest thing in a picture where the 360 has it the darkest. Halo 3 lights each pixel of
such a level by that one light at its own normal. Here: the lightmap's page holds the light at every normal - a
stereographic chart of the sphere about straight up, as far as 152 degrees from it -, and each vertex's lightmap
coordinates are its normal's place on the chart. The make's statistics stay level ground's (the exposure and
everything fitted to them are as they were). HALO_H3_MENU_NORMAL_LIGHT=0: one colour, round 11 */
enum { NORMAL_CHART_REACH = 4 };
H3_ALIGN static boolean menu_normal_light(struct build const *build)
{
	return build->menu_level && h3_lightprobe_small_side && env_float("HALO_H3_MENU_NORMAL_LIGHT", 1.0f) != 0.0f;
}

H3_ALIGN static void normal_chart_place(float const *normal, float *u, float *v)
{
	float length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
	float n[3] = { 0.0f, 0.0f, 1.0f }, x, y, r;

	if (length > 1e-4f)
		n[0] = normal[0] / length, n[1] = normal[1] / length, n[2] = normal[2] / length;
	x = n[0] / (1.0f + n[2] > 1e-3f ? 1.0f + n[2] : 1e-3f);
	y = n[1] / (1.0f + n[2] > 1e-3f ? 1.0f + n[2] : 1e-3f);
	r = sqrtf(x * x + y * y);
	if (r > (float)NORMAL_CHART_REACH)
		x *= (float)NORMAL_CHART_REACH / r, y *= (float)NORMAL_CHART_REACH / r;
	*u = 0.5f + 0.48f * x / (float)NORMAL_CHART_REACH;
	*v = 0.5f + 0.48f * y / (float)NORMAL_CHART_REACH;
}

H3_ALIGN static void normal_chart_normal(float u, float v, float normal[3])
{
	float x = (u - 0.5f) / 0.48f * (float)NORMAL_CHART_REACH, y = (v - 0.5f) / 0.48f * (float)NORMAL_CHART_REACH, q = x * x + y * y;

	normal[0] = 2.0f * x / (1.0f + q);
	normal[1] = 2.0f * y / (1.0f + q);
	normal[2] = (1.0f - q) / (1.0f + q);
}

/* a triangle's normals into the texels its lightmap coordinates cover (a
texel of the triangle's rim too: the sampler reads a little past it) */
H3_ALIGN static void lightprobe_normals_add(struct build *build, float const *uv, float const *normals)
{
	float x[3], y[3], area, margin;
	long x0, x1, y0, y1, px, py;
	int k;

	if (!build->lightprobe_normals)
		return;
	for (k = 0; k < 3; k++)
	{
		x[k] = uv[2 * k] * LIGHTPROBE_KEPT - 0.5f;
		y[k] = uv[2 * k + 1] * LIGHTPROBE_KEPT - 0.5f;
	}
	area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
	if (fabsf(area) < 1e-4f)
		return;
	x0 = (long)floorf(fminf(x[0], fminf(x[1], x[2]))) - 1;
	x1 = (long)ceilf(fmaxf(x[0], fmaxf(x[1], x[2]))) + 1;
	y0 = (long)floorf(fminf(y[0], fminf(y[1], y[2]))) - 1;
	y1 = (long)ceilf(fmaxf(y[0], fmaxf(y[1], y[2]))) + 1;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= LIGHTPROBE_KEPT) x1 = LIGHTPROBE_KEPT - 1;
	if (y1 >= LIGHTPROBE_KEPT) y1 = LIGHTPROBE_KEPT - 1;
	margin = 1.5f * (fabsf(x[1] - x[0]) + fabsf(y[1] - y[0]) + fabsf(x[2] - x[1]) + fabsf(y[2] - y[1]) +
		fabsf(x[0] - x[2]) + fabsf(y[0] - y[2])) / fabsf(area);
	if (margin > 0.5f)
		margin = 0.5f;
	for (py = y0; py <= y1; py++)
	{
		for (px = x0; px <= x1; px++)
		{
			float w1 = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / area;
			float w2 = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / area;
			float w0 = 1.0f - w1 - w2;

			if (w0 >= -margin && w1 >= -margin && w2 >= -margin)
			{
				float *o = build->lightprobe_normals + 3 * (py * LIGHTPROBE_KEPT + px);

				/* (the texel's own triangle wins over a neighbour's rim) */
				if (o[0] == 0.0f && o[1] == 0.0f && o[2] == 0.0f || (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f))
				{
					for (k = 0; k < 3; k++)
						o[k] = w0 * normals[k] + w1 * normals[3 + k] + w2 * normals[6 + k];
				}
			}
		}
	}
}

/* two DXT5 slices' block as Halo 3 reads them (lightmap_sampling's
decode_bpp16_luvw): (uvw * 2 - 2) * L, L their alphas times the range */
H3_ALIGN static void luvw_decode(unsigned char const *block0, unsigned char const *block1, float range, float out[16][3])
{
	float c0[16][3], c1[16][3];
	unsigned char a0[16], a1[16];
	int i, k;

	dxt_colors(block0 + 8, c0);
	dxt_colors(block1 + 8, c1);
	bc4_decode(block0, a0);
	bc4_decode(block1, a1);
	for (i = 0; i < 16; i++)
	{
		float l = a0[i] / 255.0f * (a1[i] / 255.0f) * range;

		for (k = 0; k < 3; k++)
			out[i][k] = (c0[i][k] + c1[i][k]) * 2.0f - 2.0f;
		for (k = 0; k < 3; k++)
			out[i][k] *= l;
	}
}

static int float_compare(void const *a, void const *b)
{
	float x = *(float const *)a, y = *(float const *)b;

	return x < y ? -1 : x > y;
}

/* Halo 3's static light at a surface of normal n (unit): its
ravi_order_2_with_dominant_light (the kit's spherical_harmonics.fx, read
for its rule) - the order-2 spherical harmonics less the dominant light,
the dominant light's cosine lobe. sh[c][k]: coefficient c (0 the
constant, 1 2 3 the linear y z x as Halo 3 orders them), channel k;
intensity the dominant light's; its direction the linear terms' luminance */
H3_ALIGN static void ravi_light(float const sh[4][3], float const intensity[3], float const *normal, float light[3])
{
	float d[3], n[3], length, cosine;
	int k;

	d[0] = -(sh[3][0] * 0.212656f + sh[3][1] * 0.715158f + sh[3][2] * 0.0721856f);
	d[1] = -(sh[1][0] * 0.212656f + sh[1][1] * 0.715158f + sh[1][2] * 0.0721856f);
	d[2] = sh[2][0] * 0.212656f + sh[2][1] * 0.715158f + sh[2][2] * 0.0721856f;
	length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (length > 1e-5f)
	{
		d[0] /= length;
		d[1] /= length;
		d[2] /= length;
	}
	else
	{
		d[0] = d[1] = 0.0f;
		d[2] = 1.0f;
	}
	n[0] = d[0];
	n[1] = d[1];
	n[2] = d[2];
	if (normal)
	{
		length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
		if (length > 1e-3f)
		{
			n[0] = normal[0] / length;
			n[1] = normal[1] / length;
			n[2] = normal[2] / length;
		}
	}
	cosine = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
	if (cosine < 0.0f)
		cosine = 0.0f;
	for (k = 0; k < 3; k++)
	{
		/* (each channel's linear terms, the dominant light out of them) */
		float lx = sh[3][k] + 0.4886025f * d[0] * intensity[k];
		float ly = sh[1][k] + 0.4886025f * d[1] * intensity[k];
		float lz = -sh[2][k] + 0.4886025f * d[2] * intensity[k];
		float linear = n[0] * lx + n[1] * ly + n[2] * lz;
		float constant = sh[0][k] - 0.2820948f * intensity[k];

		light[k] = (0.886227f * constant - 2.0f * 0.511664f * linear) / 3.1415926535f + cosine * intensity[k] * 0.281f;
	}
}

/* a vertex's light from its per-vertex lighting (15 floats: intensity,
then the coefficients) at its normal */
H3_ALIGN static void vertex_light(float const *vertex_sh, float const *normal, float light[3])
{
	float sh[4][3];
	int c, k;

	for (c = 0; c < 4; c++)
		for (k = 0; k < 3; k++)
			sh[c][k] = vertex_sh[3 + 3 * c + k];
	ravi_light(sh, vertex_sh, normal, light);
}

H3_ALIGN static float detail_multiplier_drawn(void);
/* (mode 3) a lit base's scale: its detail's mean lightness, times (two_detail, round 14) 4.59 x
its second detail's - Halo 3's base x detail x detail 2 x 4.59 squared -; 0 none */
H3_ALIGN static float bitmap_scale_mean(struct build const *build, struct bitmap const *b);
H3_ALIGN static float level_albedo(struct build *build);

/* the exposure the sky's maps and colours are made at: the level's, or -
with the frame pass, which shows the sky's pixels from their own exposure -
a quarter of the camera fx's least (a sky texel holds no more than 1: the
quarter leaves it two stops over white at the least exposure - round 5; a
half clipped The Covenant's sky dome at its bake. ODST: a half, as before;
HALO_H3_SKY_BAKE=x the share) */
/* (round 10: the main menu's sky is self-illuminated - its dome by its vertices' colours, its clouds, its
explosions -, and the camera fx carries a self-illumination scale: 0.3 (0xD8; its block's flags 0x11). At the
menu's exposure, 3 stops (h3_frame.c), the sky is the 360's lobby sky with that scale: 8 x 0.3 = 2.4 over the
tag's light - what rounds 8-9 called the "2.3 x gap" and lifted the whole scene by, the lit surfaces multiplied
3..5 times besides. How Halo 3 works the scale against an automatic exposure is not known: the menu's fixed
one only. The sky's lit layers (the fake lightmap's light: the far plain) are not scaled.
HALO_H3_MENU_SELF_ILLUM: the scale) */
H3_ALIGN static float menu_self_illum_of(struct build const *build)
{
	if (!build->menu_level || !h3_frame_enabled())
		return 1.0f;
	return env_float("HALO_H3_MENU_SELF_ILLUM", build->self_illum_scale > 0.0f && build->self_illum_scale <= 1.0f ? build->self_illum_scale : 0.3f);
}

/* (the exposure the frame pass is told the sky's maps are made at) */
H3_ALIGN static float sky_exposure_told(struct build *build)
{
	if (build->sky_exposure > 0.0f)
		return build->sky_exposure;
	return build->exposure > 0.0f ? build->exposure : 1.0f;
}

H3_ALIGN static float sky_exposure_of(struct build *build)
{
	return sky_exposure_told(build) * menu_self_illum_of(build);
}
H3_ALIGN static void bitmap_generated_write(struct build *build, struct bitmap *b);

/* the light's incident direction at a surface as this engine's lightmap
vertex carries it (h2_materials.h: the relief pass, c(1 + a(N.L - Lz))):
Halo 3's dominant light's direction, its length the square root of a -
the dominant light's share of the surface's light (its cosine lobe's
slope over the light: Halo 3 evaluates the whole at the bump's normal,
ravi_order_2_with_dominant_light, whose change with the normal is the
dominant light's alone). A surface of no light keeps its normal */
H3_ALIGN static unsigned long incident_pack(float const sh[4][3], float const intensity[3], float const *normal)
{
	float d[3], light[3], length, total, share;
	int k;

	d[0] = -(sh[3][0] * 0.212656f + sh[3][1] * 0.715158f + sh[3][2] * 0.0721856f);
	d[1] = -(sh[1][0] * 0.212656f + sh[1][1] * 0.715158f + sh[1][2] * 0.0721856f);
	d[2] = sh[2][0] * 0.212656f + sh[2][1] * 0.715158f + sh[2][2] * 0.0721856f;
	length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	ravi_light(sh, intensity, normal, light);
	total = 0.2126f * light[0] + 0.7152f * light[1] + 0.0722f * light[2];
	if (length < 1e-5f || total <= 1e-4f || getenv("HALO_H3_NO_INCIDENT"))
		return pack_vector(normal);
	share = (0.2126f * intensity[0] + 0.7152f * intensity[1] + 0.0722f * intensity[2]) * 0.281f / total;
	share = share > 1.0f ? 1.0f : share < 0.0f ? 0.0f : share;
	for (k = 0; k < 3; k++)
		d[k] = d[k] / length * sqrtf(share);
	return pack_vector(d);
}

/* the lightprobe's coefficients at a lightmap coordinate (its texel's
4 x 4 block decoded); FALSE when not read */
H3_ALIGN static boolean lightprobe_sample(struct build *build, float u, float v, float sh[4][3], float intensity[3])
{
	long blocks = H3_LIGHTPROBE_SIZE / 4, x, y, t;
	unsigned long slice = (unsigned long)blocks * blocks * 16, at;
	float block_sh[16][3], block_intensity[16][3];
	int c, k;

	if (!build->lightprobe_slices || !build->intensity_slices)
		return FALSE;
	x = (long)(u * H3_LIGHTPROBE_SIZE);
	y = (long)(v * H3_LIGHTPROBE_SIZE);
	x = x < 0 ? 0 : x >= H3_LIGHTPROBE_SIZE ? H3_LIGHTPROBE_SIZE - 1 : x;
	y = y < 0 ? 0 : y >= H3_LIGHTPROBE_SIZE ? H3_LIGHTPROBE_SIZE - 1 : y;
	at = 16UL * ((y / 4) * blocks + x / 4);
	t = (y & 3) * 4 + (x & 3);
	for (c = 0; c < 4; c++)
	{
		luvw_decode(build->lightprobe_slices + slice * (2 * c) + at, build->lightprobe_slices + slice * (2 * c + 1) + at,
			build->lightprobe_ranges[c], block_sh);
		for (k = 0; k < 3; k++)
			sh[c][k] = block_sh[t][k];
	}
	luvw_decode(build->intensity_slices + at, build->intensity_slices + slice + at, build->lightprobe_ranges[4], block_intensity);
	for (k = 0; k < 3; k++)
		intensity[k] = block_intensity[t][k];
	return TRUE;
}

/* the exposure the light is drawn at (the texels' light times it).
Halo 3 exposes each frame automatically (exposure_downsample.hlsl: the
frame's mean log intensity) toward its camera fx's target, within the
level's least and most stops (cfxs: 0x10, 0x14 stops, 0x18 the target's
log2 - the owner's maps: Last Resort 0..3 and -4.47, Valhalla 0..3 and
-4.84, Guardian 1.25..2.5, Narrows -0.5..3, Foundry 0.5..1.5). Here once
for the level, the exposure that brings its middle - its lit texels'
median light times its surfaces' albedo (level_albedo) - to the target:
Last Resort comes out at its least stop, 1, where the owner's MCC frames
of its sand and seawall are met (measured); Valhalla 1, Guardian 2.8,
Narrows 1.2, Foundry 2.2, Sandtrap its least, 1.19.
HALO_H3_LIGHTMAP_SCALE a fixed one (a test), HALO_H3_SCENE_ALBEDO a fixed
albedo */
H3_ALIGN static float exposure_auto(struct build *build, float median)
{
	float albedo = getenv("HALO_H3_SCENE_ALBEDO") ? env_float("HALO_H3_SCENE_ALBEDO", 0.15f) : level_albedo(build), stops;

	if (albedo <= 0.0f)
		albedo = 0.15f;
	if (build->exposure_set || !build->exposure_known || median <= 0.0f)
		return build->lightmap_scale;
	stops = build->exposure_range[2] - log2f(albedo * median);
	if (stops < build->exposure_range[0])
		stops = build->exposure_range[0];
	if (stops > build->exposure_range[1])
		stops = build->exposure_range[1];
	return exp2f(stops);
}

/* the level's albedo (linear, as Halo 3 lights it): its surfaces' base
maps' mean colours as drawn (squared back to light), weighted by area -
the drawn mean is the base's (its detail averages out), times its lit
factor (a detail's mean, mode 3); terrains' composites, water and the
sky's left out. 0 none known */
H3_ALIGN static float level_albedo(struct build *build)
{
	double area_sum = 0.0, albedo_sum = 0.0;
	long i, t;

	for (i = 0; i < build->ce_material_count; i++)
	{
		struct material const *m = &build->materials[i];
		struct shader const *sh = m->shader >= 0 && m->shader < build->shader_count ? &build->shaders[m->shader] : NULL;
		struct bitmap const *b = sh && sh->bitmap != NONE ? &build->bitmaps[sh->bitmap] : NULL;
		double area = 0.0;
		float drawn;

		if (!b || b->composite || b->generated || sh->water || sh->dome || sh->group != 'senv' || b->mean[3] <= 0.0f)
			continue;
		drawn = b->mean[3];
		if (b->mode == 3 && b->scale_source != NONE)
			drawn *= detail_multiplier_drawn() * bitmap_scale_mean(build, b);
		for (t = 0; t < m->triangle_count; t++)
		{
			unsigned char const *tri = m->triangles.data + 6 * t;
			float p[3][3], u[3], v[3], c[3];
			int k, j;

			for (k = 0; k < 3; k++)
			{
				unsigned short index = (unsigned short)read16(tri + 2 * k);

				for (j = 0; j < 3; j++)
					p[k][j] = readf(m->vertices.data + (unsigned long)index * COMPRESSED_VERTEX_SIZE + 4 * j);
			}
			for (j = 0; j < 3; j++)
			{
				u[j] = p[1][j] - p[0][j];
				v[j] = p[2][j] - p[0][j];
			}
			c[0] = u[1] * v[2] - u[2] * v[1];
			c[1] = u[2] * v[0] - u[0] * v[2];
			c[2] = u[0] * v[1] - u[1] * v[0];
			area += 0.5 * sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
		}
		area_sum += area;
		albedo_sum += area * drawn * drawn;
	}
	return area_sum > 0.0 ? (float)(albedo_sum / area_sum) : 0.0f;
}

/* a texel's light kept for later (per-vertex lighting's: the exposure is
the lightprobe's, lightprobe_bake) */
H3_ALIGN static void light_pending(struct build *build, short atlas, long x, long y, float const light[3])
{
	struct atlas *a = &build->atlases[atlas];
	struct atlas_pending_light *e;

	if (a->pending_count >= a->pending_capacity)
	{
		long capacity = a->pending_capacity ? 2 * a->pending_capacity : 4096;
		struct atlas_pending_light *grown = realloc(a->pending, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return;
		a->pending = grown;
		a->pending_capacity = capacity;
	}
	e = &a->pending[a->pending_count++];
	e->index = y * LIGHTMAP_ATLAS + x;
	memcpy(e->light, light, 3 * sizeof(float));
}

/* the lightprobe atlas baked: each texel's light as Halo 3's static lighting
makes it at that texel's surface's normal (ravi_light). The bump maps'
normals are not here: this engine's lightmap is one colour a texel. A texel
of no surface takes its dominant light's direction. Then the exposure
(exposure_auto), then every texel encoded (light_texel), the per-vertex
lighting's too */
H3_ALIGN static void lightprobe_bake(struct build *build)
{
	struct placed_page *p = &build->lightprobe;
	long blocks = H3_LIGHTPROBE_SIZE / 4, bx, by, i;
	unsigned long slice = (unsigned long)blocks * blocks * 16;
	float ambient = env_float("HALO_H3_LIGHTMAP_AMBIENT", 0.0f);
	float *grown, *light_stats = NULL, *lights = NULL, exposure;
	long stats_count = 0, a;
	boolean debug = getenv("HALO_H3_VERTEX_DEBUG") != NULL;

	boolean baking = p->atlas != NONE && p->whole && build->lightprobe_slices;
	/* (h3vita) the texels' light in two passes - the first for the exposure's
	statistics, the second computing each texel again and encoding it at once
	- rather than every texel's light held in 12 MB of floats between the
	two: the same floats come out of the same inputs, the lightmap is the
	same byte for byte, the probe sampling runs twice (the Vita tier's, where
	the make's memory is the blocker; HALO_H3_LIGHT_TWO_PASS 0/1 either tier) */
	boolean two_pass = getenv("HALO_H3_LIGHT_TWO_PASS") ? atoi(getenv("HALO_H3_LIGHT_TWO_PASS")) != 0 : H2_BUILD_HEAP != 0;
	int round;

	if (baking)
	{
		lights = two_pass ? NULL : malloc((unsigned long)LIGHTPROBE_KEPT * LIGHTPROBE_KEPT * 3 * sizeof(float));
		light_stats = malloc((unsigned long)LIGHTPROBE_KEPT * LIGHTPROBE_KEPT * sizeof(float));
		if (!two_pass && !lights)
			baking = FALSE;
	}
	/* (two rounds of a chart's normals past its rim: each texel with no normal
	takes the sum of its eight neighbours' as they were before the round. The
	rows before and at the one worked are kept as they were - 24 KB -, the
	row after is not yet touched: the same sums as from a copy of the whole
	12 MB, h3vita) */
	grown = baking && build->lightprobe_normals ? malloc(2 * (unsigned long)LIGHTPROBE_KEPT * 3 * sizeof(float)) : NULL;
	for (i = 0; grown && i < 2; i++)
	{
		long x, y;
		float *row_before = grown, *row_at = grown + 3 * LIGHTPROBE_KEPT;

		memcpy(row_before, build->lightprobe_normals, (unsigned long)LIGHTPROBE_KEPT * 3 * sizeof(float));
		for (y = 1; y + 1 < LIGHTPROBE_KEPT; y++)
		{
			float *swap;

			memcpy(row_at, build->lightprobe_normals + 3 * (y * LIGHTPROBE_KEPT), (unsigned long)LIGHTPROBE_KEPT * 3 * sizeof(float));
			for (x = 1; x + 1 < LIGHTPROBE_KEPT; x++)
			{
				float const *q = row_at + 3 * x;
				float *o = build->lightprobe_normals + 3 * (y * LIGHTPROBE_KEPT + x);
				long dx, dy;

				if (q[0] != 0.0f || q[1] != 0.0f || q[2] != 0.0f)
					continue;
				for (dy = -1; dy <= 1; dy++)
				{
					for (dx = -1; dx <= 1; dx++)
					{
						float const *n = dy < 0 ? row_before + 3 * (x + dx) : dy == 0 ? row_at + 3 * (x + dx) :
							build->lightprobe_normals + 3 * ((y + 1) * LIGHTPROBE_KEPT + x + dx);

						o[0] += n[0];
						o[1] += n[1];
						o[2] += n[2];
					}
				}
			}
			swap = row_before;
			row_before = row_at;
			row_at = swap;
		}
	}
	free(grown);
	exposure = build->lightmap_scale;
	build->exposure = exposure;
	for (round = 0; baking && round < (two_pass ? 2 : 1); round++)
	{
		for (by = 0; by < blocks; by++)
		{
			for (bx = 0; bx < blocks; bx++)
			{
				unsigned long at = 16UL * (by * blocks + bx);
				float sh[4][16][3], intensity[16][3];
				int c, t;

				for (c = 0; c < 4; c++)
				{
					luvw_decode(build->lightprobe_slices + slice * (2 * c) + at, build->lightprobe_slices + slice * (2 * c + 1) + at,
						build->lightprobe_ranges[c], sh[c]);
				}
				luvw_decode(build->intensity_slices + at, build->intensity_slices + slice + at, build->lightprobe_ranges[4], intensity);
				for (t = 0; t < 16; t++)
				{
					long x = bx * 4 + (t & 3), y = by * 4 + (t >> 2);
					float const *normal = build->lightprobe_normals ? build->lightprobe_normals + 3 * (y * LIGHTPROBE_KEPT + x) : NULL;
					float texel_sh[4][3], own[3], *light = lights ? lights + 3 * (y * LIGHTPROBE_KEPT + x) : own;
					static float const level_normal[3] = { 0.0f, 0.0f, 1.0f };
					float chart_normal[3];
					float const *lit_normal = normal;
					int k;

					/* (round 11, the main menu's ground: a fake lightmap's texels have no surface under them here (no
					normal), and a texel without one took its light as if it faced the light itself - 0.83 0.70 0.55,
					the most there is. The menu's light comes in low: a level surface holds 0.39 0.35 0.32 of it, half
					- and the ground stood twice as bright against the sky as MobyGames' capture has it (29 41 77
					against 19 28 55). Such a texel is level ground now. Slopes are not told apart.
					HALO_H3_MENU_GROUND_NORMAL=0: as before) */
					if (h3_lightprobe_small_side && build->menu_level && (!normal || (normal[0] == 0.0f && normal[1] == 0.0f && normal[2] == 0.0f)) &&
						env_float("HALO_H3_MENU_GROUND_NORMAL", 1.0f) != 0.0f)
					{
						lit_normal = level_normal;
					}
					/* (round 12: the written texel is the chart's - the light at its place's normal; the statistics'
					round stays level ground's) */
					if (menu_normal_light(build))
					{
						normal_chart_normal(((float)x + 0.5f) / (float)(blocks * 4), ((float)y + 0.5f) / (float)(blocks * 4), chart_normal);
						if (round == 1)
							lit_normal = chart_normal;
					}

					for (c = 0; c < 4; c++)
						for (k = 0; k < 3; k++)
							texel_sh[c][k] = sh[c][t][k];
					ravi_light(texel_sh, intensity[t], lit_normal, light);
					if (round == 1)
					{
						unsigned char *o = build->atlases[p->atlas].rgb + 3 * ((p->y + y) * LIGHTMAP_ATLAS + p->x + x);

						for (k = 0; k < 3; k++)
							o[k] = light_texel(light[k] * exposure * menu_sun_of(build) + ambient);
						continue;
					}
					if (debug && (x % 128) == 64 && (y % 128) == 64 && normal && (normal[0] != 0.0f || normal[1] != 0.0f))
						platform_log("h3 texel light: %ld %ld normal %.2f %.2f %.2f light %.3f %.3f %.3f I %.3f %.3f %.3f sh0 %.3f %.3f %.3f dir %.2f %.2f %.2f", x, y,
							normal[0], normal[1], normal[2], light[0], light[1], light[2], intensity[t][0], intensity[t][1], intensity[t][2],
							texel_sh[0][0], texel_sh[0][1], texel_sh[0][2], -texel_sh[3][1], -texel_sh[1][1], texel_sh[2][1]);
					if (round == 0 && h3_lightprobe_small_side)
					{
						static float const up[3] = { 0.0f, 0.0f, 1.0f }, down[3] = { 0.0f, 0.0f, -1.0f };
						float faced[3];

						for (k = 0; k < 3; k++)
							build->fake_light_sum[k] += light[k];
						build->fake_light_count++;
						/* (round 11: the same light on a level surface facing up, and on one facing down - the
						underside of the storm's rings) */
						ravi_light(texel_sh, intensity[t], up, faced);
						for (k = 0; k < 3; k++)
							build->fake_light_up[k] += faced[k];
						ravi_light(texel_sh, intensity[t], down, faced);
						for (k = 0; k < 3; k++)
							build->fake_light_down[k] += faced[k];
					}
					/* (the median of the texels of a surface: the exposure's) */
					if (light_stats && normal && (normal[0] != 0.0f || normal[1] != 0.0f || normal[2] != 0.0f))
						light_stats[stats_count++] = 0.2126f * light[0] + 0.7152f * light[1] + 0.0722f * light[2];
					/* (round 12: the kept light, written after this round, is the chart's) */
					if (lights && menu_normal_light(build))
						ravi_light(texel_sh, intensity[t], chart_normal, light);
				}
			}
		}
		if (round == 0 && build->fake_light_count)
			platform_log("h3 level: lighting: the fake lightmap's light %.3f %.3f %.3f (%ld texels)",
				build->fake_light_sum[0] / build->fake_light_count, build->fake_light_sum[1] / build->fake_light_count,
				build->fake_light_sum[2] / build->fake_light_count, build->fake_light_count);
		if (round == 0 && build->fake_light_count && build->menu_level &&
			fabs(build->fake_light_down[1] / build->fake_light_count - menu_light_down[1]) > 0.01)
		{
			platform_log("h3 level: lighting: the menu's light facing down is not the storm's rings' (%.3f): see menu_light_down", menu_light_down[1]);
		}
		if (round == 0 && build->fake_light_count)
			platform_log("h3 level: lighting: the fake lightmap's light on a surface facing up %.3f %.3f %.3f, down %.3f %.3f %.3f",
				build->fake_light_up[0] / build->fake_light_count, build->fake_light_up[1] / build->fake_light_count,
				build->fake_light_up[2] / build->fake_light_count, build->fake_light_down[0] / build->fake_light_count,
				build->fake_light_down[1] / build->fake_light_count, build->fake_light_down[2] / build->fake_light_count);
		if (round == 0 && light_stats && stats_count)
		{
			qsort(light_stats, (size_t)stats_count, sizeof(float), float_compare);
			exposure = exposure_auto(build, light_stats[stats_count / 2]);
			/* (h3/light-1) with the frame pass (h3_frame.c) the exposure is the
			frame's own, set there every frame; the bake's only places the
			light in the texel's range - a texel holds up to 4 of light times
			exposure (the doubling pass), in 8 bits of its square root: the
			exposure that puts the level's brightest texels (their 99.5th
			percentile) just under the top, so the sun-lit ones keep their
			light when the frame is shown darker than the bake and the shade's
			steps are the smallest they can be. HALO_H3_LIGHTMAP_SCALE still
			fixes it */
			if (h3_frame_enabled() && !build->exposure_set && build->exposure_known)
			{
				float bright = light_stats[(long)((double)stats_count * 0.995)];

				exposure = env_float("HALO_H3_BAKE_HEADROOM", 3.6f) / (bright > 0.001f ? bright : 0.001f);
				if (exposure < 0.25f)
					exposure = 0.25f;
				if (exposure > 64.0f)
					exposure = 64.0f;
				platform_log("h3 level: lighting: the bake's exposure %.2f (the brightest texels' light %.3f); the frame pass sets the frame's", exposure, bright);
			}
			build->exposure = exposure;
			platform_log("h3 level: lighting: %ld lit texels, median light %.3f (p90 %.3f, p99 %.3f), albedo %.3f; exposure %.2f (stops %.2f..%.2f, target %.2f)%s%s",
				stats_count, light_stats[stats_count / 2], light_stats[stats_count * 9 / 10], light_stats[stats_count * 99 / 100], level_albedo(build), exposure,
				build->exposure_range[0], build->exposure_range[1], build->exposure_range[2], build->exposure_set ? " (set)" : "",
				two_pass ? " (two passes)" : "");
		}
		if (round == 0)
		{
			free(light_stats);
			light_stats = NULL;
		}
	}
	free(light_stats);
	for (i = 0; lights && i < (long)LIGHTPROBE_KEPT * LIGHTPROBE_KEPT; i++)
	{
		long x = i % LIGHTPROBE_KEPT, y = i / LIGHTPROBE_KEPT;
		unsigned char *o = build->atlases[p->atlas].rgb + 3 * ((p->y + y) * LIGHTMAP_ATLAS + p->x + x);
		int k;

		for (k = 0; k < 3; k++)
			o[k] = light_texel(lights[3 * i + k] * exposure * menu_sun_of(build) + ambient);
	}
	free(lights);
	/* (the per-vertex lighting's texels) */
	for (a = 0; a < build->atlas_count; a++)
	{
		struct atlas *atlas = &build->atlases[a];

		for (i = 0; i < atlas->pending_count; i++)
		{
			struct atlas_pending_light const *e = &atlas->pending[i];
			int k;

			for (k = 0; k < 3; k++)
				atlas->rgb[3 * e->index + k] = light_texel(e->light[k] * exposure * menu_sun_of(build) + ambient);
		}
		/* (tests: HALO_H3_ATLAS_PPM=1 - each lightmap atlas as baked, PPM,
		in the working directory) */
		if (getenv("HALO_H3_ATLAS_PPM") && atlas->rgb)
		{
			char file[32];
			FILE *f;

			snprintf(file, sizeof(file), "atlas-%ld.ppm", a);
			if ((f = fopen(file, "wb")) != NULL)
			{
				fprintf(f, "P6 %d %d 255\n", (int)LIGHTMAP_ATLAS, (int)LIGHTMAP_ATLAS);
				fwrite(atlas->rgb, 3, (size_t)LIGHTMAP_ATLAS * LIGHTMAP_ATLAS, f);
				fclose(f);
			}
		}
		if (atlas->pending && getenv("HALO_H3_HEAP_LOG"))
			platform_log("h3 level: lighting: atlas %ld: %ld texels of per-vertex light held (%lu KB)", a, atlas->pending_count,
				(unsigned long)atlas->pending_capacity * sizeof(*atlas->pending) / 1024);
		free(atlas->pending);
		atlas->pending = NULL;
		atlas->pending_count = atlas->pending_capacity = 0;
	}
}

/* ---------- private code: the objects' light probes (h3_object_light.c) */

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
/* the level's lightprobe texture kept after its make (a copy: 10 MB), for
the light under an object */
static struct
{
	unsigned char *lightprobe_slices, *intensity_slices;
	float ranges[5];
} object_lightprobe;

boolean h3_level_lightprobe_at(float u, float v, float sh[4][3], float intensity[3])
{
	long blocks = H3_LIGHTPROBE_SIZE / 4, x, y, t;
	unsigned long slice = (unsigned long)blocks * blocks * 16, at;
	float block_sh[16][3];
	int c, k;

	if (!object_lightprobe.lightprobe_slices || !object_lightprobe.intensity_slices)
		return FALSE;
	x = (long)(u * H3_LIGHTPROBE_SIZE);
	y = (long)(v * H3_LIGHTPROBE_SIZE);
	x = x < 0 ? 0 : x >= H3_LIGHTPROBE_SIZE ? H3_LIGHTPROBE_SIZE - 1 : x;
	y = y < 0 ? 0 : y >= H3_LIGHTPROBE_SIZE ? H3_LIGHTPROBE_SIZE - 1 : y;
	at = 16UL * ((y / 4) * blocks + x / 4);
	t = (y & 3) * 4 + (x & 3);
	for (c = 0; c < 4; c++)
	{
		luvw_decode(object_lightprobe.lightprobe_slices + slice * (2 * c) + at,
			object_lightprobe.lightprobe_slices + slice * (2 * c + 1) + at, object_lightprobe.ranges[c], block_sh);
		for (k = 0; k < 3; k++)
			sh[c][k] = block_sh[t][k];
	}
	luvw_decode(object_lightprobe.intensity_slices + at, object_lightprobe.intensity_slices + slice + at,
		object_lightprobe.ranges[4], block_sh);
	for (k = 0; k < 3; k++)
		intensity[k] = block_sh[t][k];
	return TRUE;
}

/* a 16-bit float */
H3_ALIGN static float half_value(unsigned char const *p)
{
	unsigned long h = (unsigned long)p[0] | ((unsigned long)p[1] << 8);
	long exponent = (long)((h >> 10) & 31);
	float mantissa = (float)(h & 1023) / 1024.0f, value;

	if (exponent == 0)
		value = ldexpf(mantissa, -14);
	else if (exponent == 31)
		value = 0.0f;
	else
		value = ldexpf(1.0f + mantissa, (int)exponent - 15);
	return (h & 0x8000) ? -value : value;
}

/* the scenario lightmap's (sLdT) probes given to h3_object_light.c: the air
probes at 0x1C (0x5C each: position, name, flags, then the probe) and the
scenery probes at 0x28 (0x50 each: the placement's object id - unique id,
origin BSP, type, source -, then the probe). A probe is 36 16-bit floats:
the dominant light's direction and a pad, its intensity and a pad, nine
red, nine green and nine blue coefficients, a pad (the kit's tag names
them; the directions read are unit vectors and the linear coefficients'
luminance points along them). A scenery probe's place is its placement's
(the scenario's scenery, its object id at 0x38). The device machines'
probes (0x34) are not read. Then the lightprobe texture kept */
H3_ALIGN static void object_light_gather(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long sldt = h3_cache_find_tag(cache, 'sLdT', NULL), count, i, air = 0, scenery = 0, unplaced = 0;
	long placement_count = 0;
	unsigned long elements, placements = 0;
	struct h3_cache_tag t;
	int pass;

	h3_object_light_begin();
	free(object_lightprobe.lightprobe_slices);
	free(object_lightprobe.intensity_slices);
	object_lightprobe.lightprobe_slices = object_lightprobe.intensity_slices = NULL;
	if (getenv("HALO_H3_OBJECT_LIGHT") && !atoi(getenv("HALO_H3_OBJECT_LIGHT")))
		return;
	h3_cache_block(cache, build->scenario + H3_SCNR_SCENERY, 0xB4, &placement_count, &placements);
	for (pass = 0; pass < 2 && sldt != NONE && h3_cache_tag_get(cache, sldt, &t); pass++)
	{
		unsigned long size = pass ? 0x50 : 0x5C, probe_at = pass ? 8 : 0x14;

		if (!h3_cache_block(cache, t.address + (pass ? 0x28 : 0x1C), size, &count, &elements))
			continue;
		for (i = 0; i < count; i++)
		{
			unsigned char e[0x5C];
			float position[3], direction[3], intensity[3], terms[9][3];
			int c, k;

			if (!h3_cache_read(cache, elements + size * i, size, e))
				continue;
			for (k = 0; k < 3; k++)
			{
				direction[k] = half_value(e + probe_at + 2 * k);
				intensity[k] = half_value(e + probe_at + 8 + 2 * k);
				for (c = 0; c < 9; c++)
					terms[c][k] = half_value(e + probe_at + 16 + 2 * (9 * k + c));
			}
			if (!pass)
			{
				memcpy(position, e, 12);
				air++;
			}
			else
			{
				long q;

				for (q = 0; q < placement_count; q++)
				{
					unsigned char p[0x40];

					if (h3_cache_read(cache, placements + 0xB4 * q, 0x40, p) && !memcmp(p + 0x38, e, 4))
					{
						memcpy(position, p + 8, 12);
						break;
					}
				}
				if (q == placement_count)
				{
					unplaced++;
					continue;
				}
				scenery++;
			}
			h3_object_light_probe_add(pass ? _h3_object_light_probe_scenery : _h3_object_light_probe_air, position, direction,
				intensity, terms);
		}
	}
	/* (the instances placed as objects: their per-vertex lighting's mean,
	order 2 with the dominant light as the level's surfaces') */
	for (i = 0; i < build->instance_probe_count; i++)
	{
		float const *o = build->instance_probes + 18 * i;
		float terms[9][3], direction[3] = { 0.0f, 0.0f, 1.0f };
		int c, k;

		memset(terms, 0, sizeof(terms));
		for (c = 0; c < 4; c++)
			for (k = 0; k < 3; k++)
				terms[c][k] = o[6 + 3 * c + k];
		h3_object_light_probe_add(_h3_object_light_probe_instance, o, direction, o + 3, terms);
	}
	if (build->lightprobe_slices && build->intensity_slices && build->lightprobe.atlas != NONE && build->lightprobe.whole &&
		build->lightprobe.x == 0 && build->lightprobe.y == 0 && build->lightprobe.w == LIGHTMAP_ATLAS)
	{
		unsigned long texels = (unsigned long)H3_LIGHTPROBE_SIZE * H3_LIGHTPROBE_SIZE;

		object_lightprobe.lightprobe_slices = malloc(texels * H3_LIGHTPROBE_SLICES);
		object_lightprobe.intensity_slices = malloc(texels * H3_INTENSITY_SLICES);
		if (object_lightprobe.lightprobe_slices && object_lightprobe.intensity_slices)
		{
			memcpy(object_lightprobe.lightprobe_slices, build->lightprobe_slices, texels * H3_LIGHTPROBE_SLICES);
			memcpy(object_lightprobe.intensity_slices, build->intensity_slices, texels * H3_INTENSITY_SLICES);
			memcpy(object_lightprobe.ranges, build->lightprobe_ranges, sizeof(object_lightprobe.ranges));
		}
		else
		{
			free(object_lightprobe.lightprobe_slices);
			free(object_lightprobe.intensity_slices);
			object_lightprobe.lightprobe_slices = object_lightprobe.intensity_slices = NULL;
		}
	}
	h3_object_light_end(build->exposure, build->lightprobe.atlas);
	platform_log("h3 level: objects' light: %ld air probes, %ld scenery probes at their placements (%ld with no placement), %ld instances' per-vertex lighting, the lightprobe texture %s, exposure %.2f",
		air, scenery, unplaced, build->instance_probe_count, object_lightprobe.lightprobe_slices ? "kept" : "not kept", build->exposure);
}
#endif

/* ---------- private code: render geometry */

H3_ALIGN static struct material *material_for(struct build *build, short shader, short atlas, long vertices, long triangles)
{
	long i;
	struct material *m;

	for (i = build->ce_material_count - 1; i >= 0; i--)
	{
		m = &build->materials[i];
		if (m->shader == shader && m->atlas == atlas)
		{
			if (m->vertex_count + vertices <= MAXIMUM_MATERIAL_VERTICES &&
				m->triangle_count + triangles <= MAXIMUM_MATERIAL_SURFACES)
			{
				return m;
			}
			break;
		}
	}
	if (build->ce_material_count >= build->ce_material_capacity)
	{
		long capacity = build->ce_material_capacity ? build->ce_material_capacity * 2 : 64;
		struct material *grown = realloc(build->materials, capacity * sizeof(*grown));

		if (!grown)
			return NULL;
		build->materials = grown;
		build->ce_material_capacity = capacity;
	}
	m = &build->materials[build->ce_material_count++];
	memset(m, 0, sizeof(*m));
	m->shader = shader;
	m->atlas = atlas;

	return m;
}

/* a section's parts added to the materials, in cluster, transformed by
matrix (forward, left, up, position, scale) when it is placed: its texture
coordinates scaled by each shader's base map scale; its lightmap
coordinates the lightprobe atlas's (page whole) or the page's middle */
H3_ALIGN static void geometry_add(struct build *build, struct section const *s, short cluster, float const *matrix,
	struct placed_page const *page_given)
{
	long p;

	for (p = 0; p < s->part_count; p++)
	{
		struct section_part const *part = &s->parts[p];
		struct placed_page const *page = page_given;
		short shader;
		long first = part->first, count = part->count, t, n;
		long *remap;
		struct material *m;
		long used = 0;

		if (part->material < 0 || part->material >= build->material_count || count < 3)
		{
			if (getenv("HALO_H3_DEBUG"))
				fprintf(stderr, "h3 level: dropped part: material %d of %ld, %ld triangles\n", part->material, build->material_count, count / 3);
			continue;
		}
		shader = build->material_shader[part->material];
		if (shader == NONE)
		{
			if (getenv("HALO_H3_DEBUG"))
				fprintf(stderr, "h3 level: dropped part: material %d has no shader, %ld triangles\n", part->material, count / 3);
			continue;
		}
		if (first < 0 || first > s->index_count || count > s->index_count - first)
			continue;
		/* (tests: the shaders named left out) */
		if (getenv("HALO_H3_SKIP") && strstr(getenv("HALO_H3_SKIP"), tag_short_name(build->shaders[shader].path)))
			continue;
		/* (round 12, the main menu: an instance - the tether's wreck, in pieces - has a page of its own, one colour
		for the whole piece (4 x 4 texels): on the level's chart of normals instead, menu_normal_light. Not the
		decorators: they are drawn unlit, their maps made in the ground's light) */
		page = page_given;
		if (menu_normal_light(build) && !page->whole && build->lightprobe.atlas != NONE && build->lightprobe.whole &&
			strncmp(build->shaders[shader].path, "h3\\shaders\\decorator", 19))
		{
			page = &build->lightprobe;
		}
		count -= count % 3;
		if (cluster >= 0 && cluster < 512)
			build->cluster_surfaces[cluster] += count / 3;
		if (getenv("HALO_H3_DEBUG"))
			fprintf(stderr, "h3 level: kept part: shader %d %s, cluster %d, %s, %ld triangles\n", shader,
				tag_short_name(build->shaders[shader].path), cluster, matrix ? "instance" : "cluster", count / 3);
		remap = malloc(s->vertex_count * sizeof(long));
		if (!remap)
			continue;
		for (n = 0; n < s->vertex_count; n++)
			remap[n] = -1;
		for (t = 0; t < count; t++)
		{
			long v = s->indices[first + t];

			if (remap[v] < 0)
				remap[v] = used++;
		}
		m = material_for(build, shader, page->atlas, used, count / 3);
		if (!m)
		{
			free(remap);
			build_fail(build, "out of memory");
			return;
		}
		{
			long base = m->vertex_count;
			unsigned char *out = bytes_grow(&m->vertices, (unsigned long)used * COMPRESSED_VERTEX_SIZE);
			unsigned char *lightmap_out = bytes_grow(&m->lightmap_vertices,
				(unsigned long)used * COMPRESSED_LIGHTMAP_VERTEX_SIZE);
			float const *scale = build->shaders[shader].base_scale;
			float *bake_normals = page->whole && s->lightmap_coordinates && build->lightprobe_normals ?
				malloc((unsigned long)used * 3 * sizeof(float)) : NULL;

			if (!out || !lightmap_out)
			{
				free(bake_normals);
				free(remap);
				build_fail(build, "out of memory");
				return;
			}
			for (n = 0; n < s->vertex_count; n++)
			{
				unsigned char *o, *lo;
				float position[3], lu, lv;
				unsigned long packed[3];
				int k;

				if (remap[n] < 0)
					continue;
				o = out + remap[n] * COMPRESSED_VERTEX_SIZE;
				lo = lightmap_out + remap[n] * COMPRESSED_LIGHTMAP_VERTEX_SIZE;
				for (k = 0; k < 3; k++)
				{
					position[k] = s->positions[3 * n + k];
					packed[k] = s->packed[3 * n + k];
				}
				/* (water's: straight up - its faces' would show each facet) */
				if (build->shaders[shader].group == 'swat')
				{
					static float const up[3] = { 0.0f, 0.0f, 1.0f }, x_axis[3] = { 1.0f, 0.0f, 0.0f }, y_axis[3] = { 0.0f, 1.0f, 0.0f };

					packed[0] = pack_vector(up);
					packed[1] = pack_vector(y_axis);
					packed[2] = pack_vector(x_axis);
				}
				if (matrix)
				{
					float world[3], vector[3], turned[3];
					int axis;

					for (k = 0; k < 3; k++)
					{
						world[k] = matrix[9 + k] + matrix[12] *
							(position[0] * matrix[k] + position[1] * matrix[3 + k] + position[2] * matrix[6 + k]);
					}
					memcpy(position, world, sizeof(world));
					for (axis = 0; axis < 3; axis++)
					{
						unpack_vector(packed[axis], vector);
						for (k = 0; k < 3; k++)
							turned[k] = vector[0] * matrix[k] + vector[1] * matrix[3 + k] + vector[2] * matrix[6 + k];
						packed[axis] = pack_vector(turned);
					}
				}
				for (k = 0; k < 3; k++)
				{
					writef(o + 4 * k, position[k]);
					write32(o + 12 + 4 * k, packed[k]);
					m->centroid[k] += position[k];
				}
				writef(o + 24, s->coordinates[2 * n] * scale[0]);
				writef(o + 28, s->coordinates[2 * n + 1] * scale[1]);
				lu = page->whole && s->lightmap_coordinates ? s->lightmap_coordinates[2 * n] : 0.5f;
				lv = page->whole && s->lightmap_coordinates ? s->lightmap_coordinates[2 * n + 1] : 0.5f;
				if (lu < 0.0f) lu = 0.0f;
				if (lu > 1.0f) lu = 1.0f;
				if (lv < 0.0f) lv = 0.0f;
				if (lv > 1.0f) lv = 1.0f;
				/* (round 12, the main menu: its normal's place on the page's chart, menu_normal_light) */
				if (menu_normal_light(build))
				{
					float normal[3];

					unpack_vector(packed[0], normal);
					normal_chart_place(normal, &lu, &lv);
					if (getenv("HALO_H3_VERTEX_DEBUG") && n % 97 == 0)
						platform_log("h3 normal light: %s vertex %ld normal %.2f %.2f %.2f at %.3f %.3f, page %ld %ld %ld x %ld%s", build->shaders[shader].path, (long)n,
							normal[0], normal[1], normal[2], lu, lv, (long)page->x, (long)page->y, (long)page->w, (long)page->h, page->whole ? " whole" : "");
				}
				lu = (page->x + lu * page->w) / (float)LIGHTMAP_ATLAS;
				lv = (page->y + lv * page->h) / (float)LIGHTMAP_ATLAS;
				if (bake_normals)
				{
					float normal[3];

					unpack_vector(packed[0], normal);
					memcpy(bake_normals + 3 * remap[n], normal, sizeof(normal));
				}
				/* (its incident direction: the lightprobe's dominant light there) */
				{
					float sh[4][3], intensity[3], normal[3];
					unsigned long incident = packed[0];

					if (page->whole && s->lightmap_coordinates &&
						lightprobe_sample(build, s->lightmap_coordinates[2 * n], s->lightmap_coordinates[2 * n + 1], sh, intensity))
					{
						unpack_vector(packed[0], normal);
						incident = incident_pack(sh, intensity, normal);
					}
					write32(lo, incident);
				}
				write16(lo + 4, (long)(lu * 32767.0f + 0.5f));
				write16(lo + 6, (long)(lv * 32767.0f + 0.5f));
			}
			/* the triangles: Halo 3's counter-clockwise, this engine's clockwise */
			for (t = 0; t < count; t += 3)
			{
				unsigned char triangle[6];
				long a = remap[s->indices[first + t]];
				long b = remap[s->indices[first + t + 1]];
				long c = remap[s->indices[first + t + 2]];
				float bounds[6];
				int k;

				if (a == b || b == c || a == c)
					continue;
				if (bake_normals)
				{
					float uv[6], normals[9];
					long const corners[3] = { s->indices[first + t], s->indices[first + t + 1], s->indices[first + t + 2] };
					long const used_corners[3] = { a, b, c };

					for (k = 0; k < 3; k++)
					{
						uv[2 * k] = s->lightmap_coordinates[2 * corners[k]];
						uv[2 * k + 1] = s->lightmap_coordinates[2 * corners[k] + 1];
						memcpy(normals + 3 * k, bake_normals + 3 * used_corners[k], 3 * sizeof(float));
					}
					lightprobe_normals_add(build, uv, normals);
				}
				write16(triangle, base + a);
				write16(triangle + 2, base + c);
				write16(triangle + 4, base + b);
				bytes_put(&m->triangles, triangle, 6);
				bytes_put(&m->clusters, &cluster, sizeof(cluster));
				for (k = 0; k < 3; k++)
				{
					float pa = readf(out + a * COMPRESSED_VERTEX_SIZE + 4 * k);
					float pb = readf(out + b * COMPRESSED_VERTEX_SIZE + 4 * k);
					float pc = readf(out + c * COMPRESSED_VERTEX_SIZE + 4 * k);

					bounds[k] = fminf(pa, fminf(pb, pc));
					bounds[3 + k] = fmaxf(pa, fmaxf(pb, pc));
				}
				bytes_put(&m->bounds, bounds, sizeof(bounds));
				m->triangle_count++;
				build->result->surfaces++;
			}
			m->vertex_count += used;
			build->result->vertices += used;
			free(bake_normals);
		}
		free(remap);
	}
}

/* a section's parts added with its per-vertex lighting (Halo 3's
static_per_vertex: each vertex's own order-2 light, vertex_sh 15 floats a
vertex): each triangle its own 2 x 2 texels of a block of the atlas, its
corners' light at three of them (the light at the vertex's normal, placed)
and the fourth their plane's (b + c - a), its lightmap coordinates the
three texels' centres - the bilinear filter then draws the light across
the triangle as Halo 3's interpolation does. Its vertices are its
triangles' corners, unshared. FALSE when the atlas has no room (the
caller's patch then) */
H3_ALIGN static boolean geometry_add_per_vertex(struct build *build, struct section const *s, short cluster, float const *matrix,
	float const *vertex_sh)
{
	long p;
	boolean added = FALSE;

	for (p = 0; p < s->part_count; p++)
	{
		struct section_part const *part = &s->parts[p];
		long first = part->first, count = part->count, t, triangles, all, columns, rows, bx, by, done;
		short shader, atlas;
		struct material *m;
		unsigned char *out, *lightmap_out;
		long base;
		float const *scale;

		if (part->material < 0 || part->material >= build->material_count || count < 3 ||
			first < 0 || first > s->index_count || count > s->index_count - first)
		{
			continue;
		}
		shader = build->material_shader[part->material];
		if (shader == NONE || (getenv("HALO_H3_SKIP") && strstr(getenv("HALO_H3_SKIP"), tag_short_name(build->shaders[shader].path))))
			continue;
		all = (count - count % 3) / 3;
		/* (in pieces a material holds: 3 vertices a triangle) */
		for (; all > 0; all -= triangles, first += 3 * triangles)
		{
		done = 0;
		triangles = all < MAXIMUM_MATERIAL_VERTICES / 3 - 1 ? all : MAXIMUM_MATERIAL_VERTICES / 3 - 1;
		columns = (long)ceilf(sqrtf((float)triangles));
		rows = (triangles + columns - 1) / columns;
		atlas = atlas_place(build, 2 * columns, 2 * rows, &bx, &by);
		if (atlas == NONE)
		{
			/* (no room: nothing added yet, the caller's patch; else this
			piece left out, logged) */
			if (!added)
				return FALSE;
			platform_log("h3 level: no lightmap room for %ld triangles of per-vertex light: left out", triangles);
			continue;
		}
		added = TRUE;
		if (cluster >= 0 && cluster < 512)
			build->cluster_surfaces[cluster] += triangles;
		m = material_for(build, shader, atlas, 3 * triangles, triangles);
		if (!m)
		{
			build_fail(build, "out of memory");
			return FALSE;
		}
		base = m->vertex_count;
		out = bytes_grow(&m->vertices, (unsigned long)3 * triangles * COMPRESSED_VERTEX_SIZE);
		lightmap_out = bytes_grow(&m->lightmap_vertices, (unsigned long)3 * triangles * COMPRESSED_LIGHTMAP_VERTEX_SIZE);
		if (!out || !lightmap_out)
		{
			build_fail(build, "out of memory");
			return FALSE;
		}
		scale = build->shaders[shader].base_scale;
		for (t = 0; t < triangles; t++)
		{
			long cx = bx + 2 * (t % columns), cy = by + 2 * (t / columns);
			float corner_light[3][3], fourth[3], bounds[6];
			unsigned char triangle[6];
			int c, k;

			for (c = 0; c < 3; c++)
			{
				long n = s->indices[first + 3 * t + c];
				unsigned char *o = out + (3 * done + c) * COMPRESSED_VERTEX_SIZE;
				unsigned char *lo = lightmap_out + (3 * done + c) * COMPRESSED_LIGHTMAP_VERTEX_SIZE;
				float position[3], normal[3], lu, lv;
				unsigned long packed[3];

				for (k = 0; k < 3; k++)
				{
					position[k] = s->positions[3 * n + k];
					packed[k] = s->packed[3 * n + k];
				}
				if (matrix)
				{
					float world[3], vector[3], turned[3];
					int axis;

					for (k = 0; k < 3; k++)
					{
						world[k] = matrix[9 + k] + matrix[12] *
							(position[0] * matrix[k] + position[1] * matrix[3 + k] + position[2] * matrix[6 + k]);
					}
					memcpy(position, world, sizeof(world));
					for (axis = 0; axis < 3; axis++)
					{
						unpack_vector(packed[axis], vector);
						for (k = 0; k < 3; k++)
							turned[k] = vector[0] * matrix[k] + vector[1] * matrix[3 + k] + vector[2] * matrix[6 + k];
						packed[axis] = pack_vector(turned);
					}
				}
				for (k = 0; k < 3; k++)
				{
					writef(o + 4 * k, position[k]);
					write32(o + 12 + 4 * k, packed[k]);
					m->centroid[k] += position[k];
				}
				writef(o + 24, s->coordinates[2 * n] * scale[0]);
				writef(o + 28, s->coordinates[2 * n + 1] * scale[1]);
				unpack_vector(packed[0], normal);
				vertex_light(vertex_sh + 15 * n, normal, corner_light[c]);
				if (getenv("HALO_H3_VERTEX_DEBUG") && t == 0 && c == 0)
				{
					float const *v = vertex_sh + 15 * n;
					float d[3] = { -(v[12] * 0.2127f + v[13] * 0.7152f + v[14] * 0.0722f), -(v[6] * 0.2127f + v[7] * 0.7152f + v[8] * 0.0722f),
						v[9] * 0.2127f + v[10] * 0.7152f + v[11] * 0.0722f };

					platform_log("h3 vertex light: at %.1f %.1f %.1f normal %.2f %.2f %.2f light %.3f %.3f %.3f I %.3f %.3f %.3f sh0 %.3f %.3f %.3f dir %.2f %.2f %.2f",
						position[0], position[1], position[2], normal[0], normal[1], normal[2], corner_light[c][0], corner_light[c][1],
						corner_light[c][2], v[0], v[1], v[2], v[3], v[4], v[5], d[0], d[1], d[2]);
				}
				for (k = 0; k < 3; k++)
					if (corner_light[c][k] < 0.0f)
						corner_light[c][k] = 0.0f;
				light_pending(build, atlas, cx + (c == 1), cy + (c == 2), corner_light[c]);
				lu = (cx + (c == 1) + 0.5f) / (float)LIGHTMAP_ATLAS;
				lv = (cy + (c == 2) + 0.5f) / (float)LIGHTMAP_ATLAS;
				{
					float const *v = vertex_sh + 15 * n;
					float sh[4][3];
					int q;

					for (q = 0; q < 4; q++)
						for (k = 0; k < 3; k++)
							sh[q][k] = v[3 + 3 * q + k];
					write32(lo, incident_pack(sh, v, normal));
				}
				write16(lo + 4, (long)(lu * 32767.0f + 0.5f));
				write16(lo + 6, (long)(lv * 32767.0f + 0.5f));
			}
			for (k = 0; k < 3; k++)
			{
				fourth[k] = corner_light[1][k] + corner_light[2][k] - corner_light[0][k];
				if (fourth[k] < 0.0f)
					fourth[k] = 0.0f;
			}
			light_pending(build, atlas, cx + 1, cy + 1, fourth);
			/* the triangle: Halo 3's counter-clockwise, this engine's clockwise */
			write16(triangle, base + 3 * done);
			write16(triangle + 2, base + 3 * done + 2);
			write16(triangle + 4, base + 3 * done + 1);
			bytes_put(&m->triangles, triangle, 6);
			bytes_put(&m->clusters, &cluster, sizeof(cluster));
			for (k = 0; k < 3; k++)
			{
				float pa = readf(out + (3 * done) * COMPRESSED_VERTEX_SIZE + 4 * k);
				float pb = readf(out + (3 * done + 1) * COMPRESSED_VERTEX_SIZE + 4 * k);
				float pc = readf(out + (3 * done + 2) * COMPRESSED_VERTEX_SIZE + 4 * k);

				bounds[k] = fminf(pa, fminf(pb, pc));
				bounds[3 + k] = fmaxf(pa, fmaxf(pb, pc));
			}
			bytes_put(&m->bounds, bounds, sizeof(bounds));
			m->triangle_count++;
			build->result->surfaces++;
			done++;
		}
		m->vertex_count += 3 * done;
		build->result->vertices += 3 * done;
		}
	}
	return TRUE;
}

/* ---------- private code: laying tags out (h2_level.c's) */

struct region
{
	struct bytes b;
	unsigned long link;
};

H3_ALIGN static unsigned long region_alloc(struct region *r, unsigned long size)
{
	unsigned long offset;

	while (r->b.size & 3)
		bytes_grow(&r->b, 1), r->b.data[r->b.size - 1] = 0;
	offset = r->b.size;
	if (bytes_grow(&r->b, size))
		memset(r->b.data + offset, 0, size);

	return offset;
}

H3_ALIGN static unsigned char *region_at(struct region *r, unsigned long offset)
{
	return r->b.data + offset;
}

H3_ALIGN static unsigned long region_block(struct region *r, unsigned long field, long count, unsigned long size)
{
	unsigned long offset = count ? region_alloc(r, (unsigned long)count * size) : 0;

	if (r->b.failed)
		return 0;
	write32(region_at(r, field), (unsigned long)count);
	write32(region_at(r, field + 4), count ? r->link + offset : 0);
	write32(region_at(r, field + 8), 0);

	return offset;
}

H3_ALIGN static void region_data(struct region *r, unsigned long field, void const *data, unsigned long size)
{
	unsigned long offset = size ? region_alloc(r, size) : 0;

	if (r->b.failed)
		return;
	if (size)
		memcpy(region_at(r, offset), data, size);
	write32(region_at(r, field), size);
	write32(region_at(r, field + 4), 0);
	write32(region_at(r, field + 8), 0);
	write32(region_at(r, field + 12), size ? r->link + offset : 0);
	write32(region_at(r, field + 16), 0);
}

static unsigned long *reference_names;
static long reference_name_count;

H3_ALIGN static void region_reference(struct region *r, unsigned long field, unsigned long group, unsigned long id)
{
	unsigned char *p = region_at(r, field);
	long index = (long)(id & 0xFFFF);

	write32(p, id == 0xFFFFFFFFUL ? 0xFFFFFFFFUL : group);
	write32(p + 4, id != 0xFFFFFFFFUL && index < reference_name_count ? reference_names[index] : 0);
	write32(p + 8, 0);
	write32(p + 12, id);
}

/* ---------- private code: collision */

static unsigned long const h3_collision_sizes[8] = { 8, 16, 8, 4, 16, 12, 12, 16 };

/* ODST's large collision BSP (its levels' own: the structure BSP resource's
second block, the first then empty), the layout of the ODST kit's
global_large_collision_bsp_block: 3D nodes of 12 bytes (plane, back child,
front child: longs), planes 16, leaves 8 (flags, 2D reference count, first
2D reference), 2D references 8 (plane, 2D node), 2D nodes 20 (a 2D plane,
left and right child), surfaces 16 (plane, first edge, then the material,
breakable surface set and breakable surface - shorts - and the flags at
14), edges 24 (start and end vertex, forward and reverse edge, left and
right surface), vertices 20 (point, first edge, sink). Its indices are
longs, a child or plane's top bit its flag: this engine's own layout but
for the surfaces' tail and the vertices' sink */
static unsigned long const h3_collision_large_sizes[8] = { 12, 16, 8, 8, 20, 16, 24, 20 };

#define COLLISION_SIZE(bsp, k) ((bsp)->large ? h3_collision_large_sizes[k] : h3_collision_sizes[k])

/* a collision BSP's eight blocks (at control offset field of the collision
resource): the requests for their elements */
H3_ALIGN static boolean collision_request(struct build *build, unsigned long field, struct collision_bsp *bsp,
	struct h3_page_request **requests, long *count, long *capacity, boolean large)
{
	struct h3_resource *r = &build->collision_resource;
	int k;

	memset(bsp, 0, sizeof(*bsp));
	bsp->large = large;
	for (k = 0; k < 8; k++)
	{
		long n = (long)h3_resource_read32(r, field + 12 * k);
		unsigned long kind, at;
		struct h3_page_request *q;

		if (n < 0 || n > 0x800000)
			return FALSE;
		bsp->counts[k] = n;
		if (!n)
			continue;
		if (!h3_resource_pointer(r, field + 12 * k + 4, &kind, &at) || kind != 4 ||
			at > r->size[0] || (unsigned long)n * COLLISION_SIZE(bsp, k) > r->size[0] - at)
		{
			return FALSE;
		}
		if (*count >= *capacity)
		{
			long grown_capacity = *capacity ? *capacity * 2 : 256;
			struct h3_page_request *grown = realloc(*requests, grown_capacity * sizeof(**requests));

			if (!grown)
				return FALSE;
			*requests = grown;
			*capacity = grown_capacity;
		}
		q = &(*requests)[(*count)++];
		memset(q, 0, sizeof(*q));
		q->page = r->page[0];
		q->offset = r->offset[0] + at;
		q->size = (unsigned long)n * COLLISION_SIZE(bsp, k);
		q->context = bsp;
		q->tag = 1000 + k;
	}
	return TRUE;
}

H3_ALIGN static void collision_free(struct collision_bsp *bsp)
{
	int k;

	for (k = 0; k < 8; k++)
		free(bsp->arrays[k]);
	memset(bsp, 0, sizeof(*bsp));
}

/* Halo 3's collision surfaces may have more than eight edges (Edge's and
Narrows' long flat faces: 9 to 23 of them); this engine walks at most
MAXIMUM_EDGES_PER_COLLISION_SURFACE (8: its polygons, prisms and the map
checker's ring test, tag_schema_collision.c). Such a surface - a convex
polygon - is cut here into a fan of pieces of at most eight edges from its
first corner: each cut a new edge (the two pieces either side of it), each
piece after the first a new surface of the same plane, material and flags,
and in every 2D BSP that ends in the surface a chain of new nodes along the
cuts (the line through the cut, in that reference's projection) choosing the
piece. The collision geometry is the same; only its bookkeeping is split */
enum
{
	SPLIT_EDGES = 8,                 /* MAXIMUM_EDGES_PER_COLLISION_SURFACE */
	SPLIT_RING_MOST = 4096
};

struct collision_split
{
	long *pieces;        /* a surface's piece count (1 if not cut), NULL if none is */
	long extra_nodes;    /* the most new 2D nodes the cuts need */
};

extern short const global_projection3d_mappings[3][2][2];

H3_ALIGN static long split_piece_count(long edges)
{
	return edges <= SPLIT_EDGES ? 1 : 1 + (edges - SPLIT_EDGES + (SPLIT_EDGES - 3)) / (SPLIT_EDGES - 2);
}

/* (the same count over ODST's large arrays) */
H3_ALIGN static long collision_split_count_large(struct collision_bsp const *bsp, struct collision_split *split)
{
	long i, extra = 0;

	for (i = 0; i < bsp->counts[5]; i++)
	{
		unsigned char const *surface = bsp->arrays[5] + 16 * i;
		unsigned long first = read32(surface + 4), e = first;
		long n = 0;

		if (first == 0xFFFFFFFFUL)
			continue;
		while (e < (unsigned long)bsp->counts[6] && n < SPLIT_RING_MOST)
		{
			unsigned char const *edge = bsp->arrays[6] + 24 * e;

			n++;
			e = read32(edge + 8 + 4 * (read32(edge + 20) == (unsigned long)i));
			if (e == first)
				break;
		}
		if (e != first || n <= SPLIT_EDGES)
			continue;
		if (!split->pieces)
		{
			split->pieces = calloc(bsp->counts[5], sizeof(long));
			if (!split->pieces)
				return 0;
		}
		split->pieces[i] = split_piece_count(n);
		extra += split->pieces[i] - 1;
	}
	if (!split->pieces)
		return 0;
	for (i = 0; i < bsp->counts[4]; i++)
	{
		unsigned char const *node = bsp->arrays[4] + 20 * i;
		int c;

		for (c = 0; c < 2; c++)
		{
			unsigned long child = read32(node + 12 + 4 * c);

			if ((child & 0x80000000UL) && (long)(child & 0x7FFFFFFFUL) < bsp->counts[5] && split->pieces[child & 0x7FFFFFFFUL] > 1)
				split->extra_nodes += split->pieces[child & 0x7FFFFFFFUL] - 1;
		}
	}
	for (i = 0; i < bsp->counts[3]; i++)
	{
		unsigned long root = read32(bsp->arrays[3] + 8 * i + 4);

		if ((root & 0x80000000UL) && (long)(root & 0x7FFFFFFFUL) < bsp->counts[5] && split->pieces[root & 0x7FFFFFFFUL] > 1)
			split->extra_nodes += split->pieces[root & 0x7FFFFFFFUL] - 1;
	}
	return extra;
}

/* the surfaces to cut (Halo 3's arrays): the new surfaces (and edges) they
need; split->extra_nodes the 2D nodes, counting each place a surface ends a
2D BSP (a node's child or a reference's root) */
H3_ALIGN static long collision_split_count(struct collision_bsp const *bsp, struct collision_split *split)
{
	long i, extra = 0;

	memset(split, 0, sizeof(*split));
	if (bsp->large)
		return collision_split_count_large(bsp, split);
	for (i = 0; i < bsp->counts[5]; i++)
	{
		unsigned char const *surface = bsp->arrays[5] + 12 * i;
		long first = (long)(unsigned short)read16(surface + 2), e = first, n = 0;

		if (first == 0xFFFF)
			continue;
		while (e >= 0 && e < bsp->counts[6] && n < SPLIT_RING_MOST)
		{
			unsigned char const *edge = bsp->arrays[6] + 12 * e;

			n++;
			e = (long)(unsigned short)read16(edge + 4 + 2 * ((unsigned short)read16(edge + 10) == i));
			if (e == first)
				break;
		}
		if (e != first || n <= SPLIT_EDGES)
			continue;
		if (!split->pieces)
		{
			split->pieces = calloc(bsp->counts[5], sizeof(long));
			if (!split->pieces)
				return 0;
		}
		split->pieces[i] = split_piece_count(n);
		extra += split->pieces[i] - 1;
	}
	if (!split->pieces)
		return 0;
	for (i = 0; i < bsp->counts[4]; i++)
	{
		unsigned char const *node = bsp->arrays[4] + 16 * i;
		int c;

		for (c = 0; c < 2; c++)
		{
			unsigned long child = (unsigned short)read16(node + 12 + 2 * c);

			if ((child & 0x8000) && (long)(child & 0x7FFF) < bsp->counts[5] && split->pieces[child & 0x7FFF] > 1)
				split->extra_nodes += split->pieces[child & 0x7FFF] - 1;
		}
	}
	for (i = 0; i < bsp->counts[3]; i++)
	{
		unsigned long root = (unsigned short)read16(bsp->arrays[3] + 4 * i + 2);

		if ((root & 0x8000) && (long)(root & 0x7FFF) < bsp->counts[5] && split->pieces[root & 0x7FFF] > 1)
			split->extra_nodes += split->pieces[root & 0x7FFF] - 1;
	}
	return extra;
}

H3_ALIGN static void collision_split_free(struct collision_split *split)
{
	free(split->pieces);
	split->pieces = NULL;
}

/* (a cut surface's pieces: its first surface index, and its corners) */
struct split_surface
{
	long first_piece;    /* the second piece's surface; the rest follow */
	long count;
	long corners;        /* its ring's edge count */
	long *vertices;      /* each edge's first corner, in ring order */
};

/* the cuts made in this engine's arrays (out[k] each block, counts Halo
3's, the blocks counts plus the new elements) */
H3_ALIGN static void collision_split_surfaces(struct region *r, unsigned long field, unsigned long const *out,
	long const *counts, struct collision_split const *split)
{
	static unsigned long const ce_sizes[8] = { 12, 16, 8, 8, 20, 12, 24, 16 };
	long surface_next = counts[5], edge_next = counts[6], node_next = counts[4], node_most;
	long i, t, k;
	struct split_surface *cut = calloc(counts[5], sizeof(*cut));
	long *ring = malloc(SPLIT_RING_MOST * sizeof(long));
	long *stack = NULL, stack_size = 0, stack_capacity = 0;
	long cut_surfaces = 0;

	node_most = counts[4] + split->extra_nodes;
#define AT(k, i) (region_at(r, out[k] + ce_sizes[k] * (unsigned long)(i)))
	if (!cut || !ring)
		goto done;
	/* the surfaces and edges */
	for (i = 0; i < counts[5]; i++)
	{
		long n = 0, e, first, pieces = split->pieces[i], piece;
		unsigned char *surface;

		if (pieces <= 1)
			continue;
		surface = AT(5, i);
		first = (long)read32(surface + 4);
		e = first;
		do
		{
			unsigned char *edge = AT(6, e);

			ring[n++] = e;
			e = (long)read32(edge + 8 + 4 * (read32(edge + 20) == (unsigned long)i));
		} while (e != first && n < SPLIT_RING_MOST);
		cut[i].vertices = malloc(n * sizeof(long));
		if (!cut[i].vertices)
			continue;
		cut[i].first_piece = surface_next;
		cut[i].count = pieces;
		cut[i].corners = n;
		for (t = 0; t < n; t++)
		{
			unsigned char *edge = AT(6, ring[t]);

			cut[i].vertices[t] = (long)read32(edge + 4 * (read32(edge + 20) == (unsigned long)i));
		}
		/* piece 0: edges 0..6 then cut 0 (corner 7 to corner 0); piece p
		(0 < p < last): cut p-1 the other way, edges 7+6(p-1).. six of them,
		cut p; the last: cut p-1 the other way and the edges left */
		for (piece = 0; piece < pieces; piece++)
		{
			long surface_index = piece ? surface_next + piece - 1 : i;
			long from = piece ? SPLIT_EDGES - 1 + (SPLIT_EDGES - 2) * (piece - 1) : 0;
			long to = piece == pieces - 1 ? n : SPLIT_EDGES - 1 + (SPLIT_EDGES - 2) * piece;  /* edges [from, to) */
			long cut_in = piece ? edge_next + piece - 1 : NONE, cut_out = piece < pieces - 1 ? edge_next + piece : NONE;
			long first_edge = piece ? cut_in : ring[0];

			if (piece)
			{
				memcpy(AT(5, surface_index), surface, 12);
				write32(AT(5, surface_index) + 4, (unsigned long)cut_in);
			}
			for (t = from; t < to; t++)
			{
				unsigned char *edge = AT(6, ring[t]);
				int side = read32(edge + 20) == (unsigned long)i;

				write32(edge + 16 + 4 * side, (unsigned long)surface_index);
				if (t == to - 1)
					write32(edge + 8 + 4 * side, (unsigned long)(cut_out != NONE ? cut_out : first_edge));
			}
			if (cut_in != NONE)
			{
				/* (the cut into this piece: its side 1, corner 0 to corner from) */
				unsigned char *edge = AT(6, cut_in);

				write32(edge + 12, (unsigned long)ring[from]);
				write32(edge + 20, (unsigned long)surface_index);
			}
			if (cut_out != NONE)
			{
				/* (the cut out of it: side 0, corner to back to corner 0) */
				unsigned char *edge = AT(6, cut_out);

				write32(edge, (unsigned long)cut[i].vertices[to]);
				write32(edge + 4, (unsigned long)cut[i].vertices[0]);
				write32(edge + 8, (unsigned long)first_edge);
				write32(edge + 16, (unsigned long)surface_index);
			}
		}
		surface_next += pieces - 1;
		edge_next += pieces - 1;
		cut_surfaces++;
	}
	/* the 2D BSPs: each reference's tree walked; a child (or the root) that
	is a cut surface becomes a chain of nodes along its cuts */
	for (i = 0; i < counts[3]; i++)
	{
		unsigned char *reference = AT(3, i);
		unsigned long designator = read32(reference);
		long plane = (long)(designator & 0x7FFFFFFFUL);
		float n3[3];
		short projection, sign;
		short const *mapping;

		if (plane >= (long)read32(region_at(r, field + 12 * 1)))
			continue;
		for (k = 0; k < 3; k++)
			n3[k] = readf(AT(1, plane) + 4 * k);
		projection = fabsf(n3[2]) >= fabsf(n3[1]) && fabsf(n3[2]) >= fabsf(n3[0]) ? 2 : fabsf(n3[1]) >= fabsf(n3[0]) ? 1 : 0;
		sign = (n3[projection] > 0.0f) != ((designator & 0x80000000UL) != 0);
		mapping = global_projection3d_mappings[projection][sign];
		stack_size = 0;
		/* (slots to look at: the root's (-1 - i) or a node's child (node * 2 + c)) */
		for (t = -1; ; )
		{
			unsigned char *slot = t < 0 ? reference + 4 : AT(4, t / 2) + 12 + 4 * (t & 1);
			unsigned long child = read32(slot);

			if (child & 0x80000000UL)
			{
				long surface_index = (long)(child & 0x7FFFFFFFUL);

				if (child != 0xFFFFFFFFUL && surface_index < counts[5] && cut[surface_index].count > 1 &&
					node_next + cut[surface_index].count - 1 <= node_most)
				{
					struct split_surface const *c = &cut[surface_index];
					long piece;

					write32(slot, (unsigned long)node_next);
					for (piece = 0; piece < c->count - 1; piece++)
					{
						unsigned char *node = AT(4, node_next);
						long corner = SPLIT_EDGES - 1 + (SPLIT_EDGES - 2) * piece;
						unsigned char *a = AT(7, c->vertices[0]), *b = AT(7, c->vertices[corner]);
						unsigned char *inside = AT(7, c->vertices[corner - 1]);
						float ax = readf(a + 4 * mapping[0]), ay = readf(a + 4 * mapping[1]);
						float bx = readf(b + 4 * mapping[0]), by = readf(b + 4 * mapping[1]);
						float nx = by - ay, ny = ax - bx, length = sqrtf(nx * nx + ny * ny), d, in;
						long other = piece == c->count - 2 ? (long)(0x80000000UL | (unsigned long)(c->first_piece + piece)) :
							node_next + 1;

						if (length > 0.0f)
							nx /= length, ny /= length;
						d = nx * ax + ny * ay;
						in = nx * readf(inside + 4 * mapping[0]) + ny * readf(inside + 4 * mapping[1]) - d;
						writef(node, nx);
						writef(node + 4, ny);
						writef(node + 8, d);
						/* (this piece where its inside corner is; the rest the other side) */
						write32(node + 12 + 4 * (in >= 0.0f), piece ? 0x80000000UL | (unsigned long)(c->first_piece + piece - 1) :
							0x80000000UL | (unsigned long)surface_index);
						write32(node + 12 + 4 * (in < 0.0f), (unsigned long)other);
						node_next++;
					}
				}
			}
			else if ((long)child < counts[4])
			{
				/* (a node of the map's: its two children looked at) */
				if (stack_size + 2 > stack_capacity)
				{
					long grown_capacity = stack_capacity ? stack_capacity * 2 : 256;
					long *grown = realloc(stack, grown_capacity * sizeof(long));

					if (!grown)
						break;
					stack = grown;
					stack_capacity = grown_capacity;
				}
				stack[stack_size++] = (long)child * 2;
				stack[stack_size++] = (long)child * 2 + 1;
			}
			if (!stack_size)
				break;
			t = stack[--stack_size];
		}
	}
	/* (the 2D nodes block as many as made: a node shared by references is
	cut once) */
	write32(region_at(r, field + 12 * 4), (unsigned long)node_next);
	if (getenv("HALO_H3_DEBUG"))
		fprintf(stderr, "h3 level: collision: %ld surfaces of more than %d edges cut into %ld more, %ld 2D nodes added (of %ld)\n",
			cut_surfaces, SPLIT_EDGES, surface_next - counts[5], node_next - counts[4], split->extra_nodes);
done:
#undef AT
	if (cut)
	{
		for (i = 0; i < counts[5]; i++)
			free(cut[i].vertices);
	}
	free(cut);
	free(ring);
	free(stack);
}

/* this engine's collision BSP (0x60 bytes) at field from a Halo 3 one (its
arrays read), its surfaces' material material unless NONE */
H3_ALIGN static boolean collision_convert(struct region *r, unsigned long field, struct collision_bsp const *bsp,
	short material, long material_count, float scale)
{
	static unsigned long const ce_sizes[8] = { 12, 16, 8, 8, 20, 12, 24, 16 };
	unsigned long out[8];
	long i, k;

	struct collision_split split;
	long extra_surfaces;

	for (k = 0; k < 8; k++)
	{
		if (bsp->counts[k] && !bsp->arrays[k])
			return FALSE;
	}
	extra_surfaces = collision_split_count(bsp, &split);
	for (k = 0; k < 8; k++)
	{
		long extra = k == 5 || k == 6 ? extra_surfaces : k == 4 ? split.extra_nodes : 0;

		out[k] = region_block(r, field + 12 * k, bsp->counts[k] + extra, ce_sizes[k]);
	}
	if (r->b.failed)
	{
		collision_split_free(&split);
		return FALSE;
	}
#define H3_AT(k, i) (bsp->arrays[k] + COLLISION_SIZE(bsp, k) * (i))
#define CE_AT(k, i) (region_at(r, out[k] + ce_sizes[k] * (i)))
	if (bsp->large)
	{
		/* (ODST's large collision BSP: this engine's own arrays but for the
		surfaces - the flags at 14, the material at 8 - and the vertices'
		sink) */
		for (i = 0; i < bsp->counts[0]; i++)
			memcpy(CE_AT(0, i), H3_AT(0, i), 12);
		for (i = 0; i < bsp->counts[1]; i++)
		{
			memcpy(CE_AT(1, i), H3_AT(1, i), 16);
			writef(CE_AT(1, i) + 12, readf(H3_AT(1, i) + 12) * scale);
		}
		for (i = 0; i < bsp->counts[2]; i++)
		{
			unsigned char const *l = H3_AT(2, i);
			unsigned char *o = CE_AT(2, i);

			write16(o, read16(l) & 1);
			write16(o + 2, read16(l + 2));
			write32(o + 4, read32(l + 4));
		}
		for (i = 0; i < bsp->counts[3]; i++)
			memcpy(CE_AT(3, i), H3_AT(3, i), 8);
		for (i = 0; i < bsp->counts[4]; i++)
		{
			memcpy(CE_AT(4, i), H3_AT(4, i), 20);
			writef(CE_AT(4, i) + 8, readf(H3_AT(4, i) + 8) * scale);
		}
		for (i = 0; i < bsp->counts[5]; i++)
		{
			unsigned char const *s = H3_AT(5, i);
			unsigned char *o = CE_AT(5, i);
			short m = read16(s + 8);

			write32(o, read32(s));
			write32(o + 4, read32(s + 4));
			o[8] = s[14] & 0x0F;
			o[9] = 0xFF;
			if (material != NONE)
				m = material;
			else if (m < 0 || m >= material_count)
				m = 0;
			write16(o + 10, m);
		}
		for (i = 0; i < bsp->counts[6]; i++)
			memcpy(CE_AT(6, i), H3_AT(6, i), 24);
		for (i = 0; i < bsp->counts[7]; i++)
		{
			unsigned char const *v = H3_AT(7, i);
			unsigned char *o = CE_AT(7, i);

			writef(o, readf(v) * scale);
			writef(o + 4, readf(v + 4) * scale);
			writef(o + 8, readf(v + 8) * scale);
			write32(o + 12, read32(v + 12));
		}
		goto converted;
	}
#define FLAG16(v) (((unsigned long)(v) & 0x8000) ? (0x80000000UL | ((unsigned long)(v) & 0x7FFF)) : ((unsigned long)(v) & 0x7FFF))
#define INDEX16(v) ((unsigned short)(v) == 0xFFFF ? 0xFFFFFFFFUL : (unsigned long)(unsigned short)(v))
	for (i = 0; i < bsp->counts[0]; i++)
	{
		unsigned char const *n = H3_AT(0, i);
		unsigned long back = n[2] | (n[3] << 8) | ((unsigned long)n[4] << 16);
		unsigned long front = n[5] | (n[6] << 8) | ((unsigned long)n[7] << 16);
		unsigned char *o = CE_AT(0, i);

		write32(o, INDEX16(read16(n)));
		write32(o + 4, back == 0xFFFFFF ? 0xFFFFFFFFUL : (back & 0x800000) ? (0x80000000UL | (back & 0x7FFFFF)) : back);
		write32(o + 8, front == 0xFFFFFF ? 0xFFFFFFFFUL : (front & 0x800000) ? (0x80000000UL | (front & 0x7FFFFF)) : front);
	}
	for (i = 0; i < bsp->counts[1]; i++)
	{
		memcpy(CE_AT(1, i), H3_AT(1, i), 16);
		writef(CE_AT(1, i) + 12, readf(H3_AT(1, i) + 12) * scale);
	}
	for (i = 0; i < bsp->counts[2]; i++)
	{
		unsigned char const *l = H3_AT(2, i);
		unsigned char *o = CE_AT(2, i);

		/* (flags, 2D reference count, first 2D reference) */
		write16(o, read16(l) & 1);
		write16(o + 2, read16(l + 2));
		write32(o + 4, read32(l + 4));
	}
	for (i = 0; i < bsp->counts[3]; i++)
	{
		unsigned char const *f = H3_AT(3, i);
		unsigned char *o = CE_AT(3, i);

		write32(o, FLAG16(read16(f)));
		write32(o + 4, FLAG16(read16(f + 2)));
	}
	for (i = 0; i < bsp->counts[4]; i++)
	{
		unsigned char const *n = H3_AT(4, i);
		unsigned char *o = CE_AT(4, i);

		memcpy(o, n, 12);
		writef(o + 8, readf(n + 8) * scale);
		write32(o + 12, FLAG16(read16(n + 12)));
		write32(o + 16, FLAG16(read16(n + 14)));
	}
	for (i = 0; i < bsp->counts[5]; i++)
	{
		/* (plane with its flag, first edge, material, breakable surface,
		then the flags at 10) */
		unsigned char const *s = H3_AT(5, i);
		unsigned char *o = CE_AT(5, i);
		short m = read16(s + 4);

		write32(o, FLAG16(read16(s)));
		write32(o + 4, INDEX16(read16(s + 2)));
		o[8] = s[10] & 0x0F;
		o[9] = 0xFF;
		if (material != NONE)
			m = material;
		else if (m < 0 || m >= material_count)
			m = 0;
		write16(o + 10, m);
	}
	for (i = 0; i < bsp->counts[6]; i++)
	{
		unsigned char const *e = H3_AT(6, i);
		unsigned char *o = CE_AT(6, i);

		for (k = 0; k < 6; k++)
			write32(o + 4 * k, INDEX16(read16(e + 2 * k)));
	}
	for (i = 0; i < bsp->counts[7]; i++)
	{
		unsigned char const *v = H3_AT(7, i);
		unsigned char *o = CE_AT(7, i);

		writef(o, readf(v) * scale);
		writef(o + 4, readf(v + 4) * scale);
		writef(o + 8, readf(v + 8) * scale);
		write32(o + 12, INDEX16(read16(v + 12)));
	}
converted:
	if (extra_surfaces)
		collision_split_surfaces(r, field, out, bsp->counts, &split);
	collision_split_free(&split);
#undef H3_AT
#undef CE_AT
#undef FLAG16
#undef INDEX16

	return TRUE;
}

/* ---------- private code: the structure BSP */

struct surface_ref
{
	long surface;
	float center;
	float bounds[6];
};

H3_ALIGN static int surface_ref_compare(void const *a, void const *b)
{
	float x = ((struct surface_ref const *)a)->center, y = ((struct surface_ref const *)b)->center;

	return x < y ? -1 : x > y ? 1 : 0;
}

H3_ALIGN static int material_compare(void const *a, void const *b)
{
	struct material const *x = a, *y = b;

	return x->atlas != y->atlas ? x->atlas - y->atlas : x->shader - y->shader;
}

struct tag_ids
{
	unsigned long lightmap_bitmap;
	unsigned long first_shader;
};

/* the structure BSP laid out in r (h2_level.c's bsp_write, from Halo 3's) */
/* the pathfinding surfaces (a byte each collision surface: bit 6 walkable -
the bots' searches and lanes, bots_nav.c / bots_routes.c), h2_level.c's
rule: a surface facing up (within about 46 degrees) that is not invisible,
and a step's riser (steep, at most 0.35 units from bottom to top) */
H3_ALIGN static void pathfinding_write(struct region *r, unsigned long root, unsigned long field)
{
	long surface_count = (long)read32(region_at(r, field + 12 * 5));
	long plane_count = (long)read32(region_at(r, field + 12 * 1));
	long edge_count = (long)read32(region_at(r, field + 12 * 6)), vertex_count = (long)read32(region_at(r, field + 12 * 7));
	unsigned long surfaces = surface_count ? read32(region_at(r, field + 12 * 5 + 4)) - r->link : 0;
	unsigned long planes = plane_count ? read32(region_at(r, field + 12 * 1 + 4)) - r->link : 0;
	unsigned long edges = edge_count ? read32(region_at(r, field + 12 * 6 + 4)) - r->link : 0;
	unsigned long vertices = vertex_count ? read32(region_at(r, field + 12 * 7 + 4)) - r->link : 0;
	unsigned long flags = region_block(r, root + 0x1E4, surface_count, 1);
	long i, walkable = 0, risers = 0;

	if (r->b.failed)
		return;
	for (i = 0; i < surface_count; i++)
	{
		unsigned char const *surface = region_at(r, surfaces + 12 * i);
		unsigned long designator = read32(surface);
		long plane = (long)(designator & 0x7FFFFFFFUL);
		float up;

		if (plane >= plane_count || (surface[8] & 2))
			continue;
		up = readf(region_at(r, planes + 16 * plane + 8));
		if (designator & 0x80000000UL)
			up = -up;
		if (up <= 0.7f && up > -0.2f && edge_count > 0)
		{
			unsigned long first = read32(surface + 4), edge = first;
			float low = 1e30f, high = -1e30f;
			int corners = 0;

			do
			{
				unsigned char const *e;
				int right;
				unsigned long vertex;

				if (edge >= (unsigned long)edge_count)
				{
					corners = 0;
					break;
				}
				e = region_at(r, edges + 24 * edge);
				right = read32(e + 20) == (unsigned long)i;
				vertex = read32(e + 4 * right);
				if (vertex >= (unsigned long)vertex_count)
				{
					corners = 0;
					break;
				}
				{
					float z = readf(region_at(r, vertices + 16 * vertex + 8));

					low = z < low ? z : low;
					high = z > high ? z : high;
				}
				edge = read32(e + 8 + 4 * right);
			} while (edge != first && ++corners < 16);
			if (corners >= 2 && high - low <= 0.35f)
				up = 1.0f, risers++;
		}
		if (up > 0.7f)
		{
			region_at(r, flags)[i] = 1 << 6;
			walkable++;
		}
	}
	platform_log("h3 level: pathfinding: %ld of %ld surfaces walkable (%ld steps' risers)", walkable, surface_count, risers);
}


/* ---------- private code: instanced collision merged into the level's BSP

The instanced geometry kinds with collision that no scenery or machine slot
holds (the engine's palettes keep 100 kinds each, and its bipeds pass
through light fixtures) have their collision merged into the level's own
collision BSP: each placement's BSP (translated: those turned or scaled are
left as they are) is put in the place of every empty leaf of the level's
that its bounding sphere reaches, its leaves given that leaf's 2D
references after their own and that leaf's cluster - solid where either is
solid. Built in ODST's large layout (32-bit indices: collision_convert's
large path), the level's arrays first. HALO_H3_COLLISION_MERGE=0: not. */

struct object_key;
H3_ALIGN static struct collision_bsp const *key_collision(struct build const *build, struct object_key const *key);
H3_ALIGN static unsigned long slot_group(long slot);

struct merged_bsp
{
	struct collision_bsp bsp;   /* large */
	long level_nodes;           /* the level's own nodes: the first ones */
	long capacity[8];
	short *leaf_cluster;
	long leaf_cluster_capacity;
};

static unsigned long const merge_sizes[8] = { 12, 16, 8, 8, 20, 16, 24, 20 };

H3_ALIGN static unsigned char *merge_add(struct merged_bsp *m, int k, long count)
{
	unsigned char *at;

	if (m->bsp.counts[k] + count > m->capacity[k])
	{
		long want = m->capacity[k] ? m->capacity[k] : 1024;
		unsigned char *grown;

		while (want < m->bsp.counts[k] + count)
			want *= 2;
		grown = realloc(m->bsp.arrays[k], (size_t)want * merge_sizes[k]);
		if (!grown)
			return NULL;
		m->bsp.arrays[k] = grown;
		m->capacity[k] = want;
	}
	at = m->bsp.arrays[k] + merge_sizes[k] * (unsigned long)m->bsp.counts[k];
	memset(at, 0, (size_t)count * merge_sizes[k]);
	m->bsp.counts[k] += count;
	return at;
}

#define MERGE_FLAG16(v) (((unsigned long)(v) & 0x8000) ? (0x80000000UL | ((unsigned long)(v) & 0x7FFF)) : ((unsigned long)(v) & 0x7FFF))
#define MERGE_INDEX16(v) ((unsigned short)(v) == 0xFFFF ? 0xFFFFFFFFUL : (unsigned long)(unsigned short)(v))
#define MERGE_CHILD24(v) ((v) == 0xFFFFFFUL ? 0xFFFFFFFFUL : ((v) & 0x800000UL) ? (0x80000000UL | ((v) & 0x7FFFFFUL)) : (v))
/* an index of the large layout moved by base (none and flags kept) */
#define MERGE_MOVE(v, flagged_base, base) ((v) == 0xFFFFFFFFUL ? (v) : ((v) & 0x80000000UL) ? \
	(0x80000000UL | (((v) & 0x7FFFFFFFUL) + (flagged_base))) : (v) + (base))

/* a point of a placement's (matrix: forward, left, up, position, scale - an
instance's) in the world */
H3_ALIGN static void merge_point(float const *x, float const p[3], float out[3])
{
	int j;

	for (j = 0; j < 3; j++)
		out[j] = x[9 + j] + x[12] * (p[0] * x[j] + p[1] * x[3 + j] + p[2] * x[6 + j]);
}

/* a BSP (normal or large) appended to m in the large layout, placed by
matrix (an instance's; NULL: as it is): its planes, vertices and 2D nodes
(each 2D tree through the affine map its plane's projection takes before
and after the placing); its index bases into base[8]. Its leaves and 3D
nodes appended too (the level's, as they are; a piece's are copied again
for each leaf it is put in: merge_put) */
H3_ALIGN static boolean merge_append(struct merged_bsp *m, struct collision_bsp const *b, float const *matrix, long base[8])
{
	static short const mappings[3][2][2] = { { { 2, 1 }, { 1, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 } } };
	long i, k;
	unsigned char *o;
	float *map2d = NULL;   /* each 2D node's: a b c d (the inverse transpose), e f (the origin) */
	unsigned char *mapped = NULL;

	for (k = 0; k < 8; k++)
		base[k] = m->bsp.counts[k];
	/* (a large one - the level's, ODST's - as it is) */
	if (b->large)
	{
		for (k = 0; k < 8; k++)
		{
			if (b->counts[k] && !(o = merge_add(m, (int)k, b->counts[k])))
				return FALSE;
			if (b->counts[k])
				memcpy(o, b->arrays[k], (size_t)b->counts[k] * merge_sizes[k]);
		}
		return TRUE;
	}
	/* (the 2D nodes' maps, by the reference that reaches them) */
	if (matrix && b->counts[4])
	{
		map2d = calloc((size_t)b->counts[4] * 6 + 6, sizeof(float));
		mapped = calloc((size_t)b->counts[4] + 1, 1);
		for (i = 0; map2d && mapped && i < b->counts[3]; i++)
		{
			unsigned char const *reference = b->arrays[3] + 4 * i;
			unsigned short designator = (unsigned short)read16(reference), root = (unsigned short)read16(reference + 2), stack[256];
			unsigned char const *plane;
			float n[3], nn[3], d, q[3][3], w[3][3], uv[3][2], a[4], det, inverse[4];
			int axis, sign, axis2, sign2, depth = 0, c, j;
			short const *m0, *m1;

			if ((designator & 0x7FFF) >= b->counts[1] || (root & 0x8000))
				continue;
			plane = b->arrays[1] + 16 * (designator & 0x7FFF);
			for (k = 0; k < 3; k++)
				n[k] = readf(plane + 4 * k);
			d = readf(plane + 12);
			axis = fabsf(n[2]) >= fabsf(n[1]) && fabsf(n[2]) >= fabsf(n[0]) ? 2 : fabsf(n[1]) >= fabsf(n[0]) ? 1 : 0;
			sign = (n[axis] > 0.0f) != ((designator & 0x8000) != 0);
			m0 = mappings[axis][sign];
			for (j = 0; j < 3; j++)
				nn[j] = n[0] * matrix[j] + n[1] * matrix[3 + j] + n[2] * matrix[6 + j];
			axis2 = fabsf(nn[2]) >= fabsf(nn[1]) && fabsf(nn[2]) >= fabsf(nn[0]) ? 2 : fabsf(nn[1]) >= fabsf(nn[0]) ? 1 : 0;
			sign2 = (nn[axis2] > 0.0f) != ((designator & 0x8000) != 0);
			m1 = mappings[axis2][sign2];
			/* three points of the plane: (u, v) = (0, 0), (1, 0), (0, 1) */
			for (c = 0; c < 3; c++)
			{
				float u = c == 1 ? 1.0f : 0.0f, v = c == 2 ? 1.0f : 0.0f;

				q[c][m0[0]] = u;
				q[c][m0[1]] = v;
				q[c][axis] = (d - n[m0[0]] * u - n[m0[1]] * v) / n[axis];
				merge_point(matrix, q[c], w[c]);
				uv[c][0] = w[c][m1[0]];
				uv[c][1] = w[c][m1[1]];
			}
			/* (u', v') = A (u, v) + o */
			a[0] = uv[1][0] - uv[0][0];
			a[1] = uv[2][0] - uv[0][0];
			a[2] = uv[1][1] - uv[0][1];
			a[3] = uv[2][1] - uv[0][1];
			det = a[0] * a[3] - a[1] * a[2];
			if (fabsf(det) < 1e-12f)
				continue;
			/* a line (i j) . x = c becomes (A^-T (i j)) . x' = c + (A^-T (i j)) . o */
			inverse[0] = a[3] / det;
			inverse[1] = -a[2] / det;
			inverse[2] = -a[1] / det;
			inverse[3] = a[0] / det;
			stack[depth++] = root;
			while (depth > 0)
			{
				unsigned short node = stack[--depth];
				unsigned char const *n2;

				if ((node & 0x8000) || node >= b->counts[4] || mapped[node])
					continue;
				mapped[node] = 1;
				for (c = 0; c < 4; c++)
					map2d[6 * node + c] = inverse[c];
				map2d[6 * node + 4] = uv[0][0];
				map2d[6 * node + 5] = uv[0][1];
				n2 = b->arrays[4] + 16 * node;
				for (c = 0; c < 2; c++)
				{
					unsigned short child = (unsigned short)read16(n2 + 12 + 2 * c);

					if (!(child & 0x8000) && depth < 256)
						stack[depth++] = child;
				}
			}
		}
	}
	/* 3D nodes (the level's: as they are; a piece's are copied per leaf) */
	if (b->counts[0] && !(o = merge_add(m, 0, b->counts[0])))
		goto failed;
	for (i = 0; i < b->counts[0]; i++)
	{
		unsigned char const *n = b->arrays[0] + 8 * i;
		unsigned long back = n[2] | (n[3] << 8) | ((unsigned long)n[4] << 16), front = n[5] | (n[6] << 8) | ((unsigned long)n[7] << 16);

		write32(o + 12 * i, (unsigned long)(unsigned short)read16(n) + base[1]);
		write32(o + 12 * i + 4, MERGE_MOVE(MERGE_CHILD24(back), base[2], base[0]));
		write32(o + 12 * i + 8, MERGE_MOVE(MERGE_CHILD24(front), base[2], base[0]));
	}
	if (b->counts[1] && !(o = merge_add(m, 1, b->counts[1])))
		goto failed;
	for (i = 0; i < b->counts[1]; i++)
	{
		unsigned char const *p = b->arrays[1] + 16 * i;

		memcpy(o + 16 * i, p, 16);
		if (matrix)
		{
			float n[3], nn[3], length;
			int j;

			for (k = 0; k < 3; k++)
				n[k] = readf(p + 4 * k);
			for (j = 0; j < 3; j++)
				nn[j] = n[0] * matrix[j] + n[1] * matrix[3 + j] + n[2] * matrix[6 + j];
			length = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
			if (length > 1e-6f)
			{
				for (j = 0; j < 3; j++)
					nn[j] /= length;
			}
			for (j = 0; j < 3; j++)
				writef(o + 16 * i + 4 * j, nn[j]);
			writef(o + 16 * i + 12, readf(p + 12) * matrix[12] + nn[0] * matrix[9] + nn[1] * matrix[10] + nn[2] * matrix[11]);
		}
	}
	if (b->counts[2] && !(o = merge_add(m, 2, b->counts[2])))
		goto failed;
	for (i = 0; i < b->counts[2]; i++)
	{
		unsigned char const *l = b->arrays[2] + 8 * i;

		write16(o + 8 * i, read16(l) & 1);
		write16(o + 8 * i + 2, read16(l + 2));
		write32(o + 8 * i + 4, read32(l + 4) + base[3]);
	}
	if (b->counts[3] && !(o = merge_add(m, 3, b->counts[3])))
		goto failed;
	for (i = 0; i < b->counts[3]; i++)
	{
		unsigned char const *f = b->arrays[3] + 4 * i;
		unsigned long plane = MERGE_FLAG16(read16(f)), node = MERGE_FLAG16(read16(f + 2));

		write32(o + 8 * i, (plane & 0x80000000UL) | ((plane & 0x7FFFFFFFUL) + base[1]));
		write32(o + 8 * i + 4, MERGE_MOVE(node, base[5], base[4]));
	}
	if (b->counts[4] && !(o = merge_add(m, 4, b->counts[4])))
		goto failed;
	for (i = 0; i < b->counts[4]; i++)
	{
		unsigned char const *n = b->arrays[4] + 16 * i;

		memcpy(o + 20 * i, n, 12);
		if (map2d && mapped[i])
		{
			float const *t = map2d + 6 * i;
			float a = readf(n), b2 = readf(n + 4), c = readf(n + 8);
			float a2 = t[0] * a + t[1] * b2, b3 = t[2] * a + t[3] * b2, length = sqrtf(a2 * a2 + b3 * b3);
			float c2 = c + a2 * t[4] + b3 * t[5];

			if (length > 1e-9f)
			{
				writef(o + 20 * i, a2 / length);
				writef(o + 20 * i + 4, b3 / length);
				writef(o + 20 * i + 8, c2 / length);
			}
		}
		write32(o + 20 * i + 12, MERGE_MOVE(MERGE_FLAG16(read16(n + 12)), base[5], base[4]));
		write32(o + 20 * i + 16, MERGE_MOVE(MERGE_FLAG16(read16(n + 14)), base[5], base[4]));
	}
	if (b->counts[5] && !(o = merge_add(m, 5, b->counts[5])))
		goto failed;
	for (i = 0; i < b->counts[5]; i++)
	{
		unsigned char const *f = b->arrays[5] + 12 * i;
		unsigned long plane = MERGE_FLAG16(read16(f));

		write32(o + 16 * i, (plane & 0x80000000UL) | ((plane & 0x7FFFFFFFUL) + base[1]));
		write32(o + 16 * i + 4, MERGE_MOVE(MERGE_INDEX16(read16(f + 2)), 0, base[6]));
		write16(o + 16 * i + 8, read16(f + 4));
		write16(o + 16 * i + 10, read16(f + 6));
		write16(o + 16 * i + 12, read16(f + 8));
		o[16 * i + 14] = f[10];
	}
	if (b->counts[6] && !(o = merge_add(m, 6, b->counts[6])))
		goto failed;
	for (i = 0; i < b->counts[6]; i++)
	{
		unsigned char const *e = b->arrays[6] + 12 * i;

		for (k = 0; k < 6; k++)
		{
			unsigned long v = MERGE_INDEX16(read16(e + 2 * k));

			write32(o + 24 * i + 4 * k, v == 0xFFFFFFFFUL ? v : v + (k < 2 ? base[7] : k < 4 ? base[6] : base[5]));
		}
	}
	if (b->counts[7] && !(o = merge_add(m, 7, b->counts[7])))
		goto failed;
	for (i = 0; i < b->counts[7]; i++)
	{
		unsigned char const *v = b->arrays[7] + 16 * i;
		unsigned long first = MERGE_INDEX16(read16(v + 12)), sink = MERGE_INDEX16(read16(v + 14));

		if (matrix)
		{
			float p[3], w[3];

			for (k = 0; k < 3; k++)
				p[k] = readf(v + 4 * k);
			merge_point(matrix, p, w);
			for (k = 0; k < 3; k++)
				writef(o + 20 * i + 4 * k, w[k]);
		}
		else
		{
			for (k = 0; k < 3; k++)
				writef(o + 20 * i + 4 * k, readf(v + 4 * k));
		}
		write32(o + 20 * i + 12, first == 0xFFFFFFFFUL ? first : first + base[6]);
		write32(o + 20 * i + 16, sink == 0xFFFFFFFFUL ? sink : sink + base[7]);
	}
	free(map2d);
	free(mapped);
	return TRUE;

failed:
	free(map2d);
	free(mapped);
	return FALSE;
}

/* a piece (appended at base, its root node there) put in the place of the
level's leaf child (a node's child word at child_at): its nodes copied, its
leaves new ones of its own 2D references then the level's leaf's; its
leaves' cluster the leaf's */
H3_ALIGN static boolean merge_put(struct merged_bsp *m, long base[8], long node_count, long leaf_count, unsigned long child_at,
	unsigned long level_leaf, short cluster, long box_plane)
{
	long first_node, first_leaf = m->bsp.counts[2], i, box_node = NONE;
	unsigned char *o, *leaves;
	unsigned long level_ref_count, level_first_ref;

	if (!node_count || level_leaf >= (unsigned long)m->bsp.counts[2])
		return FALSE;
	level_ref_count = (unsigned short)read16(m->bsp.arrays[2] + 8 * level_leaf + 2);
	level_first_ref = read32(m->bsp.arrays[2] + 8 * level_leaf + 4);
	/* (the piece's box first: six nodes, outside each face the level's
	leaf as it was, inside the next face, then the piece) */
	if (box_plane != NONE)
	{
		box_node = m->bsp.counts[0];
		if (!(o = merge_add(m, 0, 6)))
			return FALSE;
		for (i = 0; i < 6; i++)
		{
			write32(o + 12 * i, (unsigned long)(box_plane + i));
			write32(o + 12 * i + 4, (unsigned long)(box_node + i + 1));
			write32(o + 12 * i + 8, 0x80000000UL | level_leaf);
		}
	}
	first_node = m->bsp.counts[0];
	if (!(o = merge_add(m, 0, node_count)))
		return FALSE;
	for (i = 0; i < node_count; i++)
	{
		unsigned char const *n = m->bsp.arrays[0] + 12 * (base[0] + i);
		int c;

		write32(o + 12 * i, read32(n));
		for (c = 0; c < 2; c++)
		{
			unsigned long child = read32(n + 4 + 4 * c);

			if (child != 0xFFFFFFFFUL && (child & 0x80000000UL))
				child = 0x80000000UL | ((child & 0x7FFFFFFFUL) - base[2] + first_leaf);
			else if (child != 0xFFFFFFFFUL)
				child = child - base[0] + first_node;
			write32(o + 12 * i + 4 + 4 * c, child);
		}
	}
	if (!(leaves = merge_add(m, 2, leaf_count)))
		return FALSE;
	for (i = 0; i < leaf_count; i++)
	{
		unsigned char const *piece = m->bsp.arrays[2] + 8 * (base[2] + i);
		unsigned long count = (unsigned short)read16(piece + 2), first = read32(piece + 4), k;
		unsigned char *refs, *l = m->bsp.arrays[2] + 8 * (first_leaf + i);

		if (!(refs = merge_add(m, 3, (long)(count + level_ref_count))))
			return FALSE;
		l = m->bsp.arrays[2] + 8 * (first_leaf + i);
		piece = m->bsp.arrays[2] + 8 * (base[2] + i);
		for (k = 0; k < count; k++)
			memcpy(refs + 8 * k, m->bsp.arrays[3] + 8 * (first + k), 8);
		for (k = 0; k < level_ref_count; k++)
			memcpy(refs + 8 * (count + k), m->bsp.arrays[3] + 8 * (level_first_ref + k), 8);
		write16(l, (read16(piece) | read16(m->bsp.arrays[2] + 8 * level_leaf)) & 1);
		write16(l + 2, (short)(count + level_ref_count));
		write32(l + 4, (unsigned long)(m->bsp.counts[3] - (long)(count + level_ref_count)));
	}
	if (m->bsp.counts[2] > m->leaf_cluster_capacity)
	{
		long want = m->bsp.counts[2] * 2;
		short *grown = realloc(m->leaf_cluster, (size_t)want * sizeof(short));

		if (!grown)
			return FALSE;
		m->leaf_cluster = grown;
		m->leaf_cluster_capacity = want;
	}
	for (i = 0; i < leaf_count; i++)
		m->leaf_cluster[first_leaf + i] = cluster;
	/* (the level's node now leads to the piece's box, or root) */
	write32(m->bsp.arrays[0] + child_at, (unsigned long)(box_node != NONE ? box_node : first_node));
	return TRUE;
}

/* A piece's BSP calls the space behind its open faces outside (none), and
the merge makes that solid (the engine meets a surface going from a leaf
into solid only). Past the piece's own body that solid reached as far as
its bounding sphere: Valhalla's base A deck (merged, z 9-10) made the
level's leaves under it solid down to the base's floor, so the floor, the
flag stand and the players there were outside the level (no leaf at z
1.5-5; the 360 BSP has leaves 38906, 38889 there) and fell through. So a
piece is boxed: its vertices' bounds and a quarter unit; outside them the
level's leaf stands. HALO_H3_MERGE_BOX=0: not (the old merge). These are
the box's six planes, appended; NONE: none */
H3_ALIGN static long merge_box_planes(struct merged_bsp *m, long first_vertex, long vertex_count)
{
	float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f };
	char const *setting = getenv("HALO_H3_MERGE_BOX");
	unsigned char *o;
	long i, first;
	int k;

	if ((setting && !atoi(setting)) || vertex_count <= 0)
		return NONE;
	for (i = 0; i < vertex_count; i++)
	{
		unsigned char const *v = m->bsp.arrays[7] + 20 * (first_vertex + i);

		for (k = 0; k < 3; k++)
		{
			float c = readf(v + 4 * k);

			if (c < low[k])
				low[k] = c;
			if (c > high[k])
				high[k] = c;
		}
	}
	if (getenv("HALO_H3_MERGE_LOG"))
		platform_log("h3 level: collision: a merged piece's box %.2f %.2f %.2f .. %.2f %.2f %.2f (%ld vertices)", low[0], low[1], low[2],
			high[0], high[1], high[2], vertex_count);
	first = m->bsp.counts[1];
	if (!(o = merge_add(m, 1, 6)))
		return NONE;
	/* (each plane's front the outside: x >= high, then -x >= -low, ...) */
	for (k = 0; k < 3; k++)
	{
		int j;

		for (j = 0; j < 3; j++)
		{
			writef(o + 32 * k + 4 * j, j == k ? 1.0f : 0.0f);
			writef(o + 32 * k + 16 + 4 * j, j == k ? -1.0f : 0.0f);
		}
		writef(o + 32 * k + 12, high[k] + 0.25f);
		writef(o + 32 * k + 16 + 12, -(low[k] - 0.25f));
	}
	return first;
}

/* the level's leaves a sphere reaches: each one's parent's child word */
H3_ALIGN static void merge_reach(struct merged_bsp const *m, unsigned long node, float const centre[3], float radius,
	unsigned long *children, long *count, long most, int depth)
{
	unsigned char const *n;
	unsigned char const *plane;
	float d;
	int c;

	if (depth > 256 || node >= (unsigned long)m->bsp.counts[0] || *count >= most)
		return;
	n = m->bsp.arrays[0] + 12 * node;
	plane = m->bsp.arrays[1] + 16 * (read32(n) & 0x7FFFFFFFUL);
	d = readf(plane) * centre[0] + readf(plane + 4) * centre[1] + readf(plane + 8) * centre[2] - readf(plane + 12);
	for (c = 0; c < 2; c++)
	{
		unsigned long child = read32(n + 4 + 4 * c);

		/* (back 0, front 1) */
		if ((c == 0 && d > radius) || (c == 1 && d < -radius))
			continue;
		if (child == 0xFFFFFFFFUL)
			continue;
		if (child & 0x80000000UL)
		{
			if (*count < most)
				children[(*count)++] = 12 * node + 4 + 4 * (unsigned long)c;
		}
		/* (the level's own nodes alone: a piece is not put into another's
		leaves - where two overlap, the first one's stands - so that the
		pieces' copies add up, not multiply) */
		else if (child < (unsigned long)m->level_nodes)
			merge_reach(m, child, centre, radius, children, count, most, depth + 1);
	}
}

/* the merged BSP made (FALSE: none - nothing to merge, or the switch off) */
H3_ALIGN static boolean collision_merge(struct build *build, struct merged_bsp *m)
{
	long i, merged = 0, places = 0;
	long base[8];
	char const *setting = getenv("HALO_H3_COLLISION_MERGE");
	unsigned long *children = NULL;

	memset(m, 0, sizeof(*m));
	if ((setting && !atoi(setting)) || !build->collision.counts[0])
		return FALSE;
	for (i = 0; i < build->instance_count; i++)
	{
		struct instance const *instance = &build->instances[i];

		if (instance->key != NONE && build->keys[instance->key].definition >= 0 && build->keys[instance->key].slot != NONE &&
			slot_group(build->keys[instance->key].slot) == 'lifi' && key_collision(build, &build->keys[instance->key]))
		{
			break;
		}
	}
	if (i == build->instance_count)
		return FALSE;
	if (!merge_append(m, &build->collision, NULL, base))
		goto failed;
	m->level_nodes = m->bsp.counts[0];
	m->leaf_cluster_capacity = m->bsp.counts[2] + 1024;
	m->leaf_cluster = calloc((size_t)m->leaf_cluster_capacity, sizeof(short));
	children = malloc(4096 * sizeof(*children));
	if (!m->leaf_cluster || !children)
		goto failed;
	for (i = 0; i < m->bsp.counts[2]; i++)
		m->leaf_cluster[i] = i < build->leaf_count ? build->leaf_cluster[i] : 0;
	for (i = 0; i < build->instance_count; i++)
	{
		struct instance const *instance = &build->instances[i];
		struct object_key const *key = instance->key != NONE ? &build->keys[instance->key] : NULL;
		struct collision_bsp const *piece;
		float const *x = instance->matrix;
		float centre[3], radius;
		long count = 0, k, box_plane;

		if (!key || key->definition < 0 || key->slot == NONE || slot_group(key->slot) != 'lifi' || !(piece = key_collision(build, key)))
			continue;
		if (getenv("HALO_H3_MERGE_LOG"))
			platform_log("h3 level: collision: merging definition %d at %.2f %.2f %.2f (skip %s)", key->definition, x[9], x[10], x[11],
				getenv("HALO_H3_MERGE_SKIP") ? getenv("HALO_H3_MERGE_SKIP") : "-");
		if (!merge_append(m, piece, x, base))
			goto failed;
		box_plane = merge_box_planes(m, base[7], piece->counts[7]);
		/* (tests: HALO_H3_MERGE_SKIP=x,y,r - the placements whose box's middle is within r of x y left out) */
		{
			char const *skip = getenv("HALO_H3_MERGE_SKIP");
			float sx, sy, sr, mx, my;

			if (skip && box_plane != NONE && sscanf(skip, "%f,%f,%f", &sx, &sy, &sr) == 3)
			{
				mx = 0.5f * (readf(m->bsp.arrays[1] + 16 * box_plane + 12) - readf(m->bsp.arrays[1] + 16 * (box_plane + 1) + 12));
				my = 0.5f * (readf(m->bsp.arrays[1] + 16 * (box_plane + 2) + 12) - readf(m->bsp.arrays[1] + 16 * (box_plane + 3) + 12));
				if ((mx - sx) * (mx - sx) + (my - sy) * (my - sy) < sr * sr)
				{
					platform_log("h3 level: collision: definition %d (box middle %.1f %.1f) skipped (HALO_H3_MERGE_SKIP)", key->definition, mx, my);
					continue;
				}
			}
		}
		merge_point(x, build->definition_centre + 3 * key->definition, centre);
		radius = build->definition_radius[key->definition] * (x[12] > 0.0f ? x[12] : 1.0f) + 0.5f;
		merge_reach(m, 0, centre, radius, children, &count, 4096, 0);
		/* (a piece copied into more leaves than this costs: left out, logged;
		a cheap one - 20000 nodes copied at most - past the whole's limit,
		which the large ones merged first had used up: Guardian's three small
		pieces, its bot's falls near the first spawn) */
		if (count * piece->counts[0] > 60000L ||
			(count * piece->counts[0] > 20000L && m->bsp.counts[0] + count * piece->counts[0] > 3 * m->level_nodes + 100000L))
		{
			platform_log("h3 level: collision: definition %d at %.1f %.1f %.1f reaches %ld leaves (%ld nodes each): not merged",
				key->definition, x[9], x[10], x[11], count, piece->counts[0]);
			continue;
		}
		/* (round 13: the merged BSP kept within the game's own maxima - 131072 3D nodes, 65536 leaves,
		131072 2D references a collision BSP, tag_schema_collision.c: past them the map's check cut the
		blocks, and every point whose walk went through a node past the cut was solid - Narrows' flag
		rooms, the players there outside the level, the flags never picked up; 2D references past the
		cut lost their surfaces. A piece that would go past them is not merged (its fixture has no
		collision). HALO_H3_MERGE_LIMITS=0: as before) */
		if (!(getenv("HALO_H3_MERGE_LIMITS") && !atoi(getenv("HALO_H3_MERGE_LIMITS"))))
		{
			long add_nodes = 0, add_leaves = 0, add_refs = 0;

			for (k = 0; k < count; k++)
			{
				unsigned long leaf = read32(m->bsp.arrays[0] + children[k]) & 0x7FFFFFFFUL;
				long level_refs = leaf < (unsigned long)m->bsp.counts[2] ? (unsigned short)read16(m->bsp.arrays[2] + 8 * leaf + 2) : 0;

				add_nodes += piece->counts[0] + (box_plane != NONE ? 6 : 0);
				add_leaves += piece->counts[2];
				add_refs += piece->counts[3] + piece->counts[2] * level_refs;
			}
			if (m->bsp.counts[0] + add_nodes > 0x20000L || m->bsp.counts[2] + add_leaves > 0x10000L || m->bsp.counts[3] + add_refs > 131072L)
			{
				platform_log("h3 level: collision: definition %d at %.1f %.1f %.1f not merged: past the game's maxima (%ld + %ld nodes, %ld + %ld "
					"leaves, %ld + %ld 2D references)", key->definition, x[9], x[10], x[11], m->bsp.counts[0], add_nodes, m->bsp.counts[2], add_leaves,
					m->bsp.counts[3], add_refs);
				continue;
			}
		}
		for (k = 0; k < count; k++)
		{
			unsigned long leaf = read32(m->bsp.arrays[0] + children[k]) & 0x7FFFFFFFUL;

			if (!merge_put(m, base, piece->counts[0], piece->counts[2], children[k], leaf,
				leaf < (unsigned long)m->leaf_cluster_capacity ? m->leaf_cluster[leaf] : 0, box_plane))
			{
				goto failed;
			}
		}
		places += count;
		merged++;
	}
	m->bsp.large = TRUE;
	free(children);
	/* (tests: HALO_H3_MERGE_PROBE=x,y,z - the merged BSP walked at that point, each step logged) */
	{
		char const *probe = getenv("HALO_H3_MERGE_PROBE");
		float p[3];

		if (probe && sscanf(probe, "%f,%f,%f", &p[0], &p[1], &p[2]) == 3)
		{
			unsigned long node = 0;
			int step;

			for (step = 0; step < 200; step++)
			{
				unsigned char const *n = m->bsp.arrays[0] + 12 * node, *pl;
				unsigned long plane = read32(n), child;
				float dist;

				pl = m->bsp.arrays[1] + 16 * (plane & 0x7FFFFFFFUL);
				dist = readf(pl) * p[0] + readf(pl + 4) * p[1] + readf(pl + 8) * p[2] - readf(pl + 12);
				if (plane & 0x80000000UL)
					dist = -dist;
				child = read32(n + 4 + 4 * (dist >= 0.0f));
				platform_log("h3 level: merge probe: node %lu%s plane %lu (%.3f %.3f %.3f %.3f) dist %.3f -> %08lx", node,
					node >= (unsigned long)m->level_nodes ? " (merged)" : "", plane, readf(pl), readf(pl + 4), readf(pl + 8), readf(pl + 12),
					dist, child);
				if (child == 0xFFFFFFFFUL || (child & 0x80000000UL))
					break;
				node = child;
			}
		}
	}
	platform_log("h3 level: collision: %ld placements of light fixtures' kinds merged into the level's BSP (%ld leaves reached): "
		"%ld nodes, %ld leaves, %ld surfaces", merged, places, m->bsp.counts[0], m->bsp.counts[2], m->bsp.counts[5]);
	return merged > 0;

failed:
	free(children);
	return FALSE;
}

H3_ALIGN static void collision_merge_free(struct merged_bsp *m)
{
	int k;

	for (k = 0; k < 8; k++)
		free(m->bsp.arrays[k]);
	free(m->leaf_cluster);
	memset(m, 0, sizeof(*m));
}

H3_ALIGN static boolean bsp_write(struct build *build, struct region *r, struct tag_ids const *ids)
{
	struct h3_cache *cache = build->cache;
	struct merged_bsp merged;
	boolean have_merged = FALSE;
	unsigned long header = region_alloc(r, 0x18);
	unsigned long root = region_alloc(r, 0x288);
	unsigned long field;
	long i, k, count;
	unsigned long elements;
	long total_surfaces = 0, total_vertices = 0;
	short lightmap_count = 0;
	long *material_first;
	struct surface_ref **cluster_surfaces;
	long *cluster_surface_counts;
	long collision_material_count;

	region_reference(r, root + 0x00, 'bitm', ids->lightmap_bitmap);
	/* the grass's detail objects (grass_gather; structure_detail_objects.c):
	one data block - cells (0x20: x, y, z, z offset, valid layers, first
	object, first count), objects (6), counts (a word a cell's layer), no z
	reference vectors (the default: z up), valid */
	if (build->grass_object_count)
	{
		unsigned long data = region_block(r, root + 0x24C, 1, 0x40);
		unsigned long cells = r->b.failed ? 0 : region_block(r, data + 0x00, build->grass_cell_count, 0x20);
		unsigned long objects = r->b.failed ? 0 : region_block(r, data + 0x0C, build->grass_object_count, 6);
		unsigned long counts = r->b.failed ? 0 : region_block(r, data + 0x18, build->grass_count_count, 2);

		if (!r->b.failed)
		{
			for (i = 0; i < build->grass_cell_count; i++)
			{
				unsigned char *o = region_at(r, cells + 0x20 * i);
				struct grass_cell const *c = &build->grass_cells[i];

				write16(o, c->x);
				write16(o + 2, c->y);
				write16(o + 4, c->z);
				write16(o + 6, 0);
				write32(o + 8, c->layers);
				write32(o + 12, (unsigned long)c->start);
				write32(o + 16, (unsigned long)c->count_index);
			}
			memcpy(region_at(r, objects), build->grass_objects, 6 * (unsigned long)build->grass_object_count);
			for (i = 0; i < build->grass_count_count; i++)
				write16(region_at(r, counts + 2 * i), build->grass_counts[i]);
			region_at(r, data + 0x30)[0] = 1;
		}
	}
	writef(region_at(r, root + 0x10), -1000.0f);
	writef(region_at(r, root + 0x14), 1000.0f);
	{
		static float const lighting[] = {
			0.2f, 0.2f, 0.2f, 0.0f,
			1.0f, 1.0f, 1.0f, -0.577f, -0.577f, -0.577f,
			0.4f, 0.4f, 0.5f, 1.0f, 0.0f, 0.0f,
		};
		for (k = 0; k < 3; k++)
			writef(region_at(r, root + 0x2C + 4 * k), lighting[k]);
		for (k = 0; k < 12; k++)
			writef(region_at(r, root + 0x3C + 4 * k), lighting[4 + k]);
		writef(region_at(r, root + 0x78), 0.5f);
		writef(region_at(r, root + 0x7C), 1.0f);
		writef(region_at(r, root + 0x80), 1.0f);
		writef(region_at(r, root + 0x84), 1.0f);
		writef(region_at(r, root + 0x90), -1.0f);
	}
	{
		unsigned char const *bounds = h3_cache_at(cache, build->sbsp + H3_SBSP_WORLD_BOUNDS, 24);

		if (bounds)
			memcpy(region_at(r, root + 0xC8), bounds, 24);
	}

	/* collision materials: each one's render method's shader */
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_COLLISION_MATERIALS, H3_COLLISION_MATERIAL_SIZE, &count, &elements))
		return build_fail(build, "its collision materials are damaged"), FALSE;
	collision_material_count = count ? count : 1;
	field = region_block(r, root + 0xA4, collision_material_count, 20);
	for (i = 0; i < collision_material_count; i++)
	{
		short shader = i < count ? shader_index(build, h3_cache_reference(cache, elements + H3_COLLISION_MATERIAL_SIZE * i)) : NONE;

		if (shader == NONE)
			shader = 0;
		region_reference(r, field + 20 * i, build->shaders[shader].group, ids->first_shader + ((unsigned long)shader << 16) + shader);
	}

	/* the collision BSP */
	field = region_block(r, root + 0xB0, 1, 0x60);
	have_merged = collision_merge(build, &merged);
	if (r->b.failed || !collision_convert(r, field, have_merged ? &merged.bsp : &build->collision, NONE, collision_material_count, 1.0f))
	{
		collision_merge_free(&merged);
		return build_fail(build, "its collision BSP is damaged"), FALSE;
	}
	pathfinding_write(r, root, field);
	{
		long node_count = have_merged ? merged.bsp.counts[0] : build->collision.counts[0];

		field = region_block(r, root + 0xBC, node_count, 6);
		/* (a region that could not grow: no writing through it - 070_waste's
		part on the worker wrote past it and the game fell over) */
		if (r->b.failed)
		{
			collision_merge_free(&merged);
			return build_fail(build, "out of memory for its BSP's nodes"), FALSE;
		}
		for (i = 0; i < node_count; i++)
		{
			unsigned char *n = region_at(r, field + 6 * i);

			n[1] = n[3] = n[5] = 255;
		}
	}

	/* leaves: each one's cluster */
	field = region_block(r, root + 0xE0, have_merged ? merged.bsp.counts[2] : build->collision.counts[2], 16);
	if (r->b.failed)
	{
		collision_merge_free(&merged);
		return build_fail(build, "out of memory for its BSP's leaves"), FALSE;
	}
	for (i = 0; i < (have_merged ? merged.bsp.counts[2] : build->collision.counts[2]); i++)
	{
		unsigned char *l = region_at(r, field + 16 * i);

		l[1] = l[3] = l[5] = 255;
		/* (h3/campaign round 4: a merged leaf past the cluster table's room
		reads 0 - 070's BSP 3, light fixtures merged, 226362 leaves, faulted
		here on its make) */
		write16(l + 8, have_merged ? (i < merged.leaf_cluster_capacity && merged.leaf_cluster ? merged.leaf_cluster[i] : 0) :
			i < build->leaf_count ? build->leaf_cluster[i] : 0);
	}
	collision_merge_free(&merged);

	/* surfaces and lightmaps: the materials in atlas order */
	qsort(build->materials, build->ce_material_count, sizeof(*build->materials), material_compare);
	material_first = calloc(build->ce_material_count + 1, sizeof(long));
	if (!material_first)
		return build_fail(build, "out of memory"), FALSE;
	for (i = 0; i < build->ce_material_count; i++)
	{
		material_first[i] = total_surfaces;
		total_surfaces += build->materials[i].triangle_count;
		total_vertices += build->materials[i].vertex_count;
	}
	field = region_block(r, root + 0xF8, total_surfaces, 6);
	for (i = 0; i < build->ce_material_count; i++)
	{
		if (build->materials[i].triangle_count)
			memcpy(region_at(r, field + 6 * material_first[i]), build->materials[i].triangles.data,
				(unsigned long)build->materials[i].triangle_count * 6);
		bytes_free(&build->materials[i].triangles);
	}
	for (i = 0; i < build->ce_material_count; i++)
	{
		if (i == 0 || build->materials[i].atlas != build->materials[i - 1].atlas)
			lightmap_count++;
	}
	{
		unsigned long lightmaps = region_block(r, root + 0x104, lightmap_count, 32);
		short lightmap = -1;
		long first = 0;

		for (i = 0; i < build->ce_material_count; i = first)
		{
			long n;
			unsigned long materials;

			lightmap++;
			for (first = i; first < build->ce_material_count && build->materials[first].atlas == build->materials[i].atlas; first++)
				;
			write16(region_at(r, lightmaps + 32 * lightmap), build->materials[i].atlas);
			materials = region_block(r, lightmaps + 32 * lightmap + 0x14, first - i, 256);
			for (n = i; n < first; n++)
			{
				struct material *m = &build->materials[n];
				unsigned char *o;
				unsigned long data;

				region_reference(r, materials + 256 * (n - i), build->shaders[m->shader].group,
					ids->first_shader + ((unsigned long)m->shader << 16) + m->shader);
				o = region_at(r, materials + 256 * (n - i));
				write32(o + 0x14, material_first[n]);
				write32(o + 0x18, m->triangle_count);
				for (k = 0; k < 3; k++)
					writef(o + 0x1C + 4 * k, m->vertex_count ? (float)(m->centroid[k] / m->vertex_count) : 0.0f);
				writef(o + 0x28, 0.2f); writef(o + 0x2C, 0.2f); writef(o + 0x30, 0.2f);
				write16(o + 0x34, 2);
				writef(o + 0x38, 1.0f); writef(o + 0x3C, 1.0f); writef(o + 0x40, 1.0f);
				writef(o + 0x44, -0.577f); writef(o + 0x48, -0.577f); writef(o + 0x4C, -0.577f);
				writef(o + 0x50, 0.4f); writef(o + 0x54, 0.4f); writef(o + 0x58, 0.5f);
				writef(o + 0x5C, 1.0f);
				writef(o + 0x74, 0.5f); writef(o + 0x78, 1.0f); writef(o + 0x7C, 1.0f); writef(o + 0x80, 1.0f);
				writef(o + 0x8C, -1.0f);
				write16(o + 0xAC, -1);
				write16(o + 0xB0, 1);
				write32(o + 0xB4, m->vertex_count);
				write16(o + 0xC4, 3);
				write32(o + 0xC8, m->vertex_count);
				data = region_alloc(r, m->vertices.size + m->lightmap_vertices.size);
				if (r->b.failed)
					break;
				memcpy(region_at(r, data), m->vertices.data, m->vertices.size);
				memcpy(region_at(r, data + m->vertices.size), m->lightmap_vertices.data, m->lightmap_vertices.size);
				free(m->vertices.data);
				free(m->lightmap_vertices.data);
				m->vertices.data = m->lightmap_vertices.data = NULL;
				m->vertices.capacity = m->lightmap_vertices.capacity = 0;
				o = region_at(r, materials + 256 * (n - i));
				write32(o + 0xB8, m->vertices.size);
				write32(o + 0xEC, m->vertices.size + m->lightmap_vertices.size);
				write32(o + 0xEC + 12, r->link + data);
			}
		}
	}

	/* clusters: their surfaces in subclusters of 128, their portals */
	cluster_surfaces = calloc(build->cluster_count + 1, sizeof(*cluster_surfaces));
	cluster_surface_counts = calloc(build->cluster_count + 1, sizeof(long));
	if (!cluster_surfaces || !cluster_surface_counts)
		return build_fail(build, "out of memory"), FALSE;
	for (i = 0; i < build->ce_material_count; i++)
	{
		struct material *m = &build->materials[i];
		short const *clusters = (short const *)m->clusters.data;

		for (k = 0; k < m->triangle_count; k++)
		{
			short c = clusters[k];

			if (c >= 0 && c < build->cluster_count)
				cluster_surface_counts[c]++;
		}
	}
	for (i = 0; i < build->cluster_count; i++)
	{
		cluster_surfaces[i] = malloc((cluster_surface_counts[i] + 1) * sizeof(struct surface_ref));
		cluster_surface_counts[i] = 0;
	}
	for (i = 0; i < build->ce_material_count; i++)
	{
		struct material *m = &build->materials[i];
		short const *clusters = (short const *)m->clusters.data;
		float const *bounds = (float const *)m->bounds.data;

		for (k = 0; k < m->triangle_count; k++)
		{
			short c = clusters[k];
			struct surface_ref *s;

			if (c < 0 || c >= build->cluster_count || !cluster_surfaces[c])
				continue;
			s = &cluster_surfaces[c][cluster_surface_counts[c]++];
			s->surface = material_first[i] + k;
			memcpy(s->bounds, bounds + 6 * k, sizeof(s->bounds));
		}
		bytes_free(&m->clusters);
		bytes_free(&m->bounds);
	}
	field = region_block(r, root + 0x134, build->cluster_count, 104);
	for (i = 0; i < build->cluster_count; i++)
	{
		unsigned long cluster = build->clusters + H3_CLUSTER_SIZE * i;
		unsigned char *o = region_at(r, field + 104 * i);
		struct surface_ref *s = cluster_surfaces[i];
		long n = cluster_surface_counts[i];
		float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
		int axis = 0;
		long portal_count;
		unsigned long portals;
		unsigned long subclusters;

		write16(o + 0, build->sky_model_index != NONE ? 0 : -1);
		write16(o + 2, -1);
		write16(o + 4, -1);
		write16(o + 6, -1);
		write16(o + 8, -1);
		for (k = 0; k < n && s; k++)
		{
			int j;

			for (j = 0; j < 3; j++)
			{
				float c = 0.5f * (s[k].bounds[j] + s[k].bounds[3 + j]);

				lo[j] = fminf(lo[j], c);
				hi[j] = fmaxf(hi[j], c);
			}
		}
		if (hi[1] - lo[1] > hi[axis] - lo[axis])
			axis = 1;
		if (hi[2] - lo[2] > hi[axis] - lo[axis])
			axis = 2;
		for (k = 0; k < n && s; k++)
			s[k].center = 0.5f * (s[k].bounds[axis] + s[k].bounds[3 + axis]);
		if (n && s)
			qsort(s, n, sizeof(*s), surface_ref_compare);
		if (getenv("HALO_H3_DEBUG"))
			fprintf(stderr, "h3 level: cluster %ld: %ld surfaces, centres %.1f %.1f %.1f .. %.1f %.1f %.1f\n", i, n, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
		/* (an empty cluster keeps one empty subcluster: this engine takes the
		first cluster's having none as a level without them, and then draws no
		surface - Valhalla's clusters 0 and 1 are empty) */
		subclusters = region_block(r, field + 104 * i + 0x34, n ? (n + MAXIMUM_SUBCLUSTER_SURFACES - 1) / MAXIMUM_SUBCLUSTER_SURFACES : 1, 36);
		/* (h3pc5: that empty subcluster's bounds an empty box, which no
		sphere or frustum test reaches - left zero they were a point at the
		world's origin, and a light whose sphere took in the origin asked
		the subcluster's first surface: Sandtrap's Mongoose headlight, Last
		Resort's, halted in tag_groups.c. HALO_H3_EMPTY_SUBCLUSTER_BOUNDS=0:
		the zero box again) */
		if (!n && !r->b.failed && !(getenv("HALO_H3_EMPTY_SUBCLUSTER_BOUNDS") && !atoi(getenv("HALO_H3_EMPTY_SUBCLUSTER_BOUNDS"))))
		{
			int c;

			for (c = 0; c < 3; c++)
			{
				writef(region_at(r, subclusters + 8 * c), 1e30f);
				writef(region_at(r, subclusters + 8 * c + 4), -1e30f);
			}
		}
		for (k = 0; k < n && !r->b.failed; k += MAXIMUM_SUBCLUSTER_SURFACES)
		{
			long sub = k / MAXIMUM_SUBCLUSTER_SURFACES;
			long m = n - k < MAXIMUM_SUBCLUSTER_SURFACES ? n - k : MAXIMUM_SUBCLUSTER_SURFACES;
			float blo[3] = { 1e30f, 1e30f, 1e30f }, bhi[3] = { -1e30f, -1e30f, -1e30f };
			unsigned long indices;
			long j;
			int c;

			for (j = 0; j < m; j++)
			{
				for (c = 0; c < 3; c++)
				{
					blo[c] = fminf(blo[c], s[k + j].bounds[c]);
					bhi[c] = fmaxf(bhi[c], s[k + j].bounds[3 + c]);
				}
			}
			for (c = 0; c < 3; c++)
			{
				writef(region_at(r, subclusters + 36 * sub + 8 * c), blo[c]);
				writef(region_at(r, subclusters + 36 * sub + 8 * c + 4), bhi[c]);
			}
			indices = region_block(r, subclusters + 36 * sub + 0x18, m, 4);
			for (j = 0; j < m && !r->b.failed; j++)
				write32(region_at(r, indices + 4 * j), s[k + j].surface);
		}
		if (h3_cache_block(cache, cluster + 0x3C, 2, &portal_count, &portals))
		{
			unsigned long out = region_block(r, field + 104 * i + 0x5C, portal_count, 2);

			for (k = 0; k < portal_count && !r->b.failed; k++)
				write16(region_at(r, out + 2 * k), h3_cache_read16(cache, portals + 2 * k));
		}
	}
	for (i = 0; i < build->cluster_count; i++)
		free(cluster_surfaces[i]);
	free(cluster_surfaces);
	free(cluster_surface_counts);
	free(material_first);

	/* every cluster sees every other (the portals cull) */
	{
		long words = (build->cluster_count + 31) / 32;
		unsigned long size = (unsigned long)build->cluster_count * words * 4;
		unsigned char *all = malloc(size + 1);

		if (all)
		{
			memset(all, 0xFF, size);
			region_data(r, root + 0x140, all, size);
			free(all);
		}
	}
	/* cluster portals */
	if (h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTER_PORTALS, H3_PORTAL_SIZE, &count, &elements))
	{
		field = region_block(r, root + 0x154, count, 64);
		for (i = 0; i < count && !r->b.failed; i++)
		{
			unsigned char p[H3_PORTAL_SIZE];
			unsigned char *o;
			long vertex_count;
			unsigned long vertices, out;

			if (!h3_cache_read(cache, elements + H3_PORTAL_SIZE * i, H3_PORTAL_SIZE, p))
				continue;
			o = region_at(r, field + 64 * i);
			write16(o, read16(p));
			write16(o + 2, read16(p + 2));
			memcpy(o + 4, p + 4, 20);
			write32(o + 0x18, read32(p + 0x18) & 3);
			if (h3_cache_block(cache, elements + H3_PORTAL_SIZE * i + 0x1C, 12, &vertex_count, &vertices))
			{
				/* (a vertex repeated - Halo 3's polygons close on their first, some
				repeat one - makes this engine's hull intersection fail: the
				cluster behind it is not drawn) */
				{
					float *kept = malloc(((unsigned long)vertex_count + 1) * 12);
					long used = 0;

					for (k = 0; kept && k < vertex_count; k++)
					{
						float q[3];
						long j;
						boolean again = FALSE;

						if (!h3_cache_read(cache, vertices + 12 * k, 12, q))
							continue;
						for (j = 0; j < used && !again; j++)
						{
							again = fabsf(q[0] - kept[3 * j]) < 0.01f && fabsf(q[1] - kept[3 * j + 1]) < 0.01f &&
								fabsf(q[2] - kept[3 * j + 2]) < 0.01f;
						}
						if (!again)
						{
							memcpy(kept + 3 * used, q, 12);
							used++;
						}
					}
					vertex_count = used;
					out = region_block(r, field + 64 * i + 0x34, vertex_count, 12);
					if (kept && !r->b.failed)
						memcpy(region_at(r, out), kept, (unsigned long)vertex_count * 12);
					free(kept);
				}
				if (getenv("HALO_H3_DEBUG"))
				{
					long plane = (long)read32(p + 4) & 0x7FFFFFFF;
					float worst = 0.0f;

					if (plane < build->collision.counts[1])
					{
						unsigned char const *q = build->collision.arrays[1] + 16 * plane;

						for (k = 0; k < vertex_count; k++)
						{
							float const *v = (float const *)region_at(r, out + 12 * k);
							float d = v[0] * readf(q) + v[1] * readf(q + 4) + v[2] * readf(q + 8) - readf(q + 12);

							if (fabsf(d) > fabsf(worst))
								worst = d;
						}
						fprintf(stderr, "h3 level: portal %ld clusters %d %d plane %ld of %ld (%.2f %.2f %.2f %.2f) vertices %ld worst %.2f\n", i,
							(int)read16(p), (int)read16(p + 2), plane, build->collision.counts[1], readf(q), readf(q + 4), readf(q + 8), readf(q + 12),
							vertex_count, worst);
					}
					else
						fprintf(stderr, "h3 level: portal %ld clusters %d %d plane %ld of %ld: none\n", i, (int)read16(p), (int)read16(p + 2), plane,
							build->collision.counts[1]);
				}
			}
		}
	}
	{
		unsigned long size = (unsigned long)build->cluster_count * (build->cluster_count - 1) / 2 + 4;
		unsigned char *zeros = calloc(size, 1);

		if (zeros)
		{
			region_data(r, root + 0x214, zeros, size);
			free(zeros);
		}
	}

	/* the header: the BSP, then each material's vertex and lightmap vertex buffers */
	{
		unsigned long vertex_buffers = region_alloc(r, 12UL * build->ce_material_count);
		unsigned long lightmap_buffers = region_alloc(r, 12UL * build->ce_material_count);
		unsigned long lightmaps = read32(region_at(r, root + 0x104 + 4)) - r->link;
		long material = 0;

		if (r->b.failed)
			return build_fail(build, "out of memory"), FALSE;
		for (i = 0; i < lightmap_count; i++)
		{
			long n = (long)read32(region_at(r, lightmaps + 32 * i + 0x14));
			unsigned long materials = read32(region_at(r, lightmaps + 32 * i + 0x18)) - r->link;

			for (k = 0; k < n; k++, material++)
			{
				unsigned char *o = region_at(r, materials + 256 * k);
				unsigned long data = read32(o + 0xEC + 12);
				unsigned long vertices_size = read32(o + 0xB8);

				write32(region_at(r, vertex_buffers + 12 * material + 4), data);
				write32(region_at(r, lightmap_buffers + 12 * material + 4), data + vertices_size);
				write32(o + 0xB8, 0);
				write32(o + 0xC0, r->link + vertex_buffers + 12 * material);
				write32(o + 0xD4, r->link + lightmap_buffers + 12 * material);
			}
		}
		write32(region_at(r, header), r->link + root);
		write32(region_at(r, header + 4), build->ce_material_count);
		write32(region_at(r, header + 8), r->link + vertex_buffers);
		write32(region_at(r, header + 12), build->ce_material_count);
		write32(region_at(r, header + 16), r->link + lightmap_buffers);
		write32(region_at(r, header + 20), 'sbsp');
	}
	build->result->surfaces = total_surfaces;
	build->result->vertices = total_vertices;
	build->result->materials = build->ce_material_count;
	build->result->clusters = build->cluster_count;

	return !r->b.failed;
}

/* ---------- private code: the other tags (h2_level.c's) */

/* an environment shader of the base map bitmap_id, its details */
H3_ALIGN static void shader_write(struct region *r, unsigned long root, unsigned long bitmap_id,
	unsigned long detail_id, float detail_scale, unsigned long detail2_id, float detail2_scale)
{
	unsigned char *o = region_at(r, root);
	static unsigned long const one_offsets[] = {
		0xB4, 0xC8, 0xF8, 0x154, 0x158, 0x160, 0x164, 0x1B8, 0x1F4, 0x230, 0x250,
	};
	int k;

	write16(o + 0x02, 2);
	write16(o + 0x22, 7);
	write16(o + 0x24, 3);
	write16(o + 0x28, 0);
	write16(o + 0x2A, 0);
	region_reference(r, root + 0x30, 'lens', 0xFFFFFFFFUL);
	region_reference(r, root + 0x88, 'bitm', bitmap_id);
	region_reference(r, root + 0xB8, 'bitm', detail_id);
	region_reference(r, root + 0xCC, 'bitm', detail2_id);
	region_reference(r, root + 0xFC, 'bitm', 0xFFFFFFFFUL);
	region_reference(r, root + 0x128, 'bitm', 0xFFFFFFFFUL);
	region_reference(r, root + 0x254, 'bitm', 0xFFFFFFFFUL);
	region_reference(r, root + 0x324, 'bitm', 0xFFFFFFFFUL);
	o = region_at(r, root);
	for (k = 0; k < (int)(sizeof(one_offsets) / sizeof(one_offsets[0])); k++)
		writef(o + one_offsets[k], 1.0f);
	/* (the details: biased multiply, at their scale over the base map's) */
	write16(o + 0xB0, 0);
	if (detail_id != 0xFFFFFFFFUL)
		writef(o + 0xB4, detail_scale > 0.0f ? detail_scale : 1.0f);
	if (detail2_id != 0xFFFFFFFFUL)
		writef(o + 0xC8, detail2_scale > 0.0f ? detail2_scale : 1.0f);
	writef(o + 0x10C, 1.0f); writef(o + 0x110, 1.0f); writef(o + 0x114, 1.0f);
	writef(o + 0x2A8, 0.447f); writef(o + 0x2AC, 0.455f); writef(o + 0x2B0, 0.553f);
	writef(o + 0x2B4, 0.243f); writef(o + 0x2B8, 0.294f); writef(o + 0x2BC, 0.302f);
}

/* a transparent shader (shader_transparent_chicago) of one map; water's
scrolled (its map sliding along u and v) */
H3_ALIGN static void transparent_shader_write(struct region *r, unsigned long root, unsigned long bitmap_id, short blend,
	boolean water, float map_scale, float slide_period, unsigned long second_id, float second_scale, float const *second_slide, boolean second_added)
{
	unsigned long maps;
	unsigned char *o;

	write16(region_at(r, root + 0x02), 2);
	write16(region_at(r, root + 0x24), 6);
	write16(region_at(r, root + 0x2C), blend & 0xFF);
	if (blend & 0x100)
		write16(region_at(r, root + 0x28), 1 << 2);
	/* (framebuffer fade mode: 0x200 faded edge-on, a halogram's edge fade - this
	engine's "fade when parallel", 2: whole face-on, dark edge-on) */
	if (blend & 0x200)
		write16(region_at(r, root + 0x2E), (short)env_float("HALO_H3_HALOGRAM_FADE_MODE", 2.0f));
	region_reference(r, root + 0x38, 'lens', 0xFFFFFFFFUL);
	maps = region_block(r, root + 0x54, second_id != 0xFFFFFFFFUL ? 2 : 1, 220);
	if (r->b.failed)
		return;
	/* (a second map - the main menu's storm's: the first map's colour function says how the two are
	put together, 3 double multiply or 4 add; its alpha the first's. The second at its scale, its u
	and v sliding (function 6) a repeat each period, backwards where the period is negative) */
	if (second_id != 0xFFFFFFFFUL)
	{
		o = region_at(r, maps + 220);
		writef(o + 0x54, second_scale);
		writef(o + 0x58, second_scale);
		writef(o + 0xA8, 1.0f);
		writef(o + 0xB0, 1.0f);
		writef(o + 0xB8, 1.0f);
		writef(o + 0xC0, 1.0f);
		writef(o + 0xC8, 1.0f);
		writef(o + 0xD0, 1.0f);
		if (second_slide && second_slide[0] != 0.0f)
		{
			write16(o + 0xA6, 6);
			writef(o + 0xA8, fabsf(second_slide[0]));
			writef(o + 0xB0, second_slide[0] < 0.0f ? -1.0f : 1.0f);
		}
		if (second_slide && second_slide[1] != 0.0f)
		{
			write16(o + 0xB6, 6);
			writef(o + 0xB8, fabsf(second_slide[1]));
			writef(o + 0xC0, second_slide[1] < 0.0f ? -1.0f : 1.0f);
		}
		region_reference(r, maps + 220 + 0x6C, 'bitm', second_id);
		write16(region_at(r, maps) + 0x2C, second_added ? 4 : 3);
	}
	o = region_at(r, maps);
	writef(o + 0x54, map_scale);
	writef(o + 0x58, map_scale);
	writef(o + 0xA8, 1.0f);
	writef(o + 0xB0, 1.0f);
	writef(o + 0xB8, 1.0f);
	writef(o + 0xC0, 1.0f);
	writef(o + 0xC8, 1.0f);
	writef(o + 0xD0, 1.0f);
	if (water)
	{
		/* (u slides over 40 seconds, v over 55: the swell's drift) */
		write16(o + 0xA6, 6);
		writef(o + 0xA8, env_float("HALO_H3_WATER_U_PERIOD", 40.0f));
		write16(o + 0xB6, 6);
		writef(o + 0xB8, env_float("HALO_H3_WATER_V_PERIOD", 55.0f));
	}
	else if (slide_period > 0.0f)
	{
		write16(o + 0xA6, 6);
		writef(o + 0xA8, slide_period);
	}
	region_reference(r, maps + 0x6C, 'bitm', bitmap_id);
}

/* this engine's water (shader_transparent_water, 0x140 bytes; h2_level.c's
water_shader_write, its values Zanzibar's own where Halo 3 has them): four
ripple layers of the ripple map, the reflection cube, looking down the
water's colour (water_color_pure, its fresnel coefficient 0.1: dim), along
it the sky's */
H3_ALIGN static void water_shader_write(struct region *r, unsigned long root, unsigned long ripple_id,
	unsigned long reflection_id, unsigned long base_id)
{
	unsigned long ripples;
	unsigned char *o;
	static float const angles[4] = { 0.0f, 2.0944f, 1.5708f, -1.5708f };
	static float const speeds[4] = { 0.03f, 0.02f, 0.05f, 0.025f };
	static float const offsets[4][2] = { { 0.0f, 0.0f }, { 0.0f, 0.5f }, { 0.5f, 0.0f }, { 0.25f, 0.25f } };
	int k;

	write16(region_at(r, root + 0x02), 2);
	write16(region_at(r, root + 0x22), 0x13);
	write16(region_at(r, root + 0x24), 7);
	write16(region_at(r, root + 0x28), 1 << 2);
	region_reference(r, root + 0x4C, 'bitm', base_id);
	region_reference(r, root + 0x9C, 'bitm', reflection_id);
	region_reference(r, root + 0xC8, 'bitm', ripple_id);
	o = region_at(r, root);
	writef(o + 0x6C, env_float("HALO_H3_WATER_PERPENDICULAR", 0.35f));
	writef(o + 0x70, 0.035f * 3.0f); writef(o + 0x74, 0.133f * 3.0f); writef(o + 0x78, 0.129f * 3.0f);
	writef(o + 0x7C, env_float("HALO_H3_WATER_PARALLEL", 0.7f));
	writef(o + 0x80, 0.72f); writef(o + 0x84, 0.86f); writef(o + 0x88, 0.90f);
	writef(o + 0xBC, 4.712389f);
	writef(o + 0xC0, 0.03f);
	writef(o + 0xC4, env_float("HALO_H3_WATER_RIPPLE_SCALE", 16.0f));
	write16(o + 0xD8, 4);
	writef(o + 0xDC, 0.9f);
	writef(o + 0xE0, 0.6f);
	ripples = region_block(r, root + 0x124, 4, 0x4C);
	if (r->b.failed)
		return;
	for (k = 0; k < 4; k++)
	{
		o = region_at(r, ripples + 0x4C * k);
		writef(o + 0x04, 0.3f);
		writef(o + 0x28, angles[k]);
		writef(o + 0x2C, speeds[k]);
		writef(o + 0x30, offsets[k][0]);
		writef(o + 0x34, offsets[k][1]);
		write16(o + 0x38, 1);
		write16(o + 0x3A, 0);
	}
}

H3_ALIGN static void bitmap_write(struct region *r, unsigned long root, unsigned long id, unsigned short width,
	unsigned short height, unsigned short format, unsigned short flags, unsigned short mipmaps,
	unsigned long file_offset, unsigned long size, unsigned short usage, short type)
{
	unsigned long sequence, data;
	unsigned char *o;

	write16(region_at(r, root + 0x04), usage);
	write16(region_at(r, root + 0x4C), mipmaps);
	sequence = region_block(r, root + 0x54, 1, 64);
	data = region_block(r, root + 0x60, 1, 48);
	if (r->b.failed)
		return;
	write16(region_at(r, sequence + 0x22), 1);
	o = region_at(r, data);
	write32(o, 'bitm');
	write16(o + 4, width);
	write16(o + 6, height);
	write16(o + 8, 1);
	write16(o + 0xA, type);
	write16(o + 0xC, format);
	write16(o + 0xE, flags);
	write16(o + 0x10, width / 2);
	write16(o + 0x12, height / 2);
	write16(o + 0x14, mipmaps);
	write32(o + 0x18, file_offset);
	write32(o + 0x1C, size);
	write32(o + 0x20, id);
	write32(o + 0x24, 0xFFFFFFFFUL);
}

/* ---------- private code: the level's virtual file (h2_level.c's direct level)

No file is written: the offsets a level file would have had (the kit's
data, the bitmaps' pixels, the lightmaps, the structure BSP) are counted by
the stream as the make goes, and each range remembers where its bytes really
are - the kit's in h2kit.pack's data, the rest in memory kept for the game -
for the cache file thread's reads (h3_level_direct_read). Padding is zeros,
held nowhere */

#include <pthread.h>

enum direct_range_kind
{
	_direct_range_memory,           /* memory: the C heap's, freed with free */
	_direct_range_pack,             /* h2kit.pack's data at pack_offset */
	_direct_range_kept,             /* memory: the kept pieces' (kept_alloc), let go all at once */
	_direct_range_in_place,         /* memory: the tag cache, where the loader reads it to (the BSP): nothing to copy, nothing freed */
	_direct_range_native_bitmap,    /* a native bitmap's pixels, read from the map when asked (native_bitmap_read): its record at pack_offset */
	_direct_range_spilled           /* the spill's (spill_write): its page there at pack_offset - none of the address space */
};

struct direct_range
{
	unsigned long offset, size;
	short kind;
	unsigned char *memory;
	unsigned long pack_offset;
};

static struct
{
	pthread_mutex_t lock;
	boolean prepared;               /* its header made (h3_level_direct_prepare) */
	boolean made;                   /* its tags made into the tag cache */
	char name[64];
	char maps_directory[512];
	unsigned char header[CACHE_HEADER_SIZE];
	struct direct_range *ranges;
	long range_count, range_capacity;
	unsigned long end;              /* the virtual file's length */
	FILE *pack;                     /* h2kit.pack, open for the kit's data */
	unsigned long kept_bytes;       /* (the log) memory kept */
	unsigned long spilled_bytes;    /* (the log) the spill's */
} direct = { PTHREAD_MUTEX_INITIALIZER };

/* (the desktop's 32-bit build) the virtual file's large ranges - the made
bitmaps' pixels, the sandbox's, the lightmaps, a BSP: 120-160 MB a level
and 60-100 MB more for each part of a mission made in parts - kept in an
anonymous memory file of Linux's (memfd_create, as h2_memory_files.c keeps
Halo 2 mode's files): the kernel's memory, none of the 32-bit process's
address space. Before, each was a block of the C heap for as long as the
level was loaded: with the parts of a long mission, the renderer's and the
game's own, the heap reached a gigabyte, its free space in pieces, and the
next mission's 50 MB tag section found no room ("out of memory for its
tags"). Each range is written once as it is made and read as the loader
asks for it (h3_level_direct_read); a range let go gives its pages back
(fallocate's hole). HALO_H3_SPILL=0: in the heap, as before */
enum
{
	SPILL_PAGE = 4096,
	SPILL_MINIMUM = 32 * 1024       /* (smaller ranges stay in the heap) */
};

int memfd_create(char const *name, unsigned int flags);
long pread64(int fd, void *buffer, unsigned long count, long long offset);
long pwrite64(int fd, void const *buffer, unsigned long count, long long offset);
int fallocate64(int fd, int mode, long long offset, long long length);

static struct
{
	pthread_mutex_t lock;
	int fd;
	boolean tried;
	long long end;                  /* (the next range's place: page-aligned, never reused) */
	unsigned long long bytes, peak; /* held now, the most held */
} spill = { PTHREAD_MUTEX_INITIALIZER, -1 };

H3_ALIGN static boolean spill_wanted(void)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return FALSE;
#else
	char const *setting = getenv("HALO_H3_SPILL");

	return !(setting && !atoi(setting));
#endif
}

/* size bytes of data written to the spill: their page there, or -1 */
H3_ALIGN static long spill_write(void const *data, unsigned long size)
{
	long long at;
	unsigned long done = 0;

	if (!spill_wanted() || size < SPILL_MINIMUM)
		return -1;
	pthread_mutex_lock(&spill.lock);
	if (spill.fd < 0 && !spill.tried)
	{
		spill.tried = TRUE;
		spill.fd = memfd_create("h3 level ranges", 1 /* MFD_CLOEXEC */);
		if (spill.fd < 0)
			platform_log("h3 level: no anonymous memory file for the level's ranges: kept in the heap");
	}
	if (spill.fd < 0)
	{
		pthread_mutex_unlock(&spill.lock);
		return -1;
	}
	at = spill.end;
	spill.end += ((long long)size + SPILL_PAGE - 1) & ~(long long)(SPILL_PAGE - 1);
	pthread_mutex_unlock(&spill.lock);
	while (done < size)
	{
		long n = pwrite64(spill.fd, (unsigned char const *)data + done, size - done, at + (long long)done);

		if (n <= 0)
		{
			platform_log("h3 level: the spill's write of %lu bytes failed: kept in the heap", size);
			return -1;
		}
		done += (unsigned long)n;
	}
	pthread_mutex_lock(&spill.lock);
	spill.bytes += size;
	if (spill.bytes > spill.peak)
		spill.peak = spill.bytes;
	pthread_mutex_unlock(&spill.lock);
	return (long)(at / SPILL_PAGE);
}

/* (under direct.lock: its bounce) size bytes at offset of the range at page, to out */
H3_ALIGN static boolean spill_read(unsigned long page, unsigned long offset, unsigned long size, unsigned char *out)
{
	/* (through a buffer: out may be texture cache pages the memory watch
	has write-protected, where read() fails - h3_level_direct_read's kit reads) */
	static unsigned char bounce[0x10000];
	unsigned long done = 0;

	while (done < size)
	{
		unsigned long n = size - done < sizeof(bounce) ? size - done : sizeof(bounce);
		long got = pread64(spill.fd, bounce, n, (long long)page * SPILL_PAGE + (long long)(offset + done));

		if (got <= 0)
			return FALSE;
		memcpy(out + done, bounce, (size_t)got);
		done += (unsigned long)got;
	}
	return TRUE;
}

/* a spilled range let go: its pages given back */
H3_ALIGN static void spill_release(unsigned long page, unsigned long size)
{
	long long length = ((long long)size + SPILL_PAGE - 1) & ~(long long)(SPILL_PAGE - 1);

	if (spill.fd < 0)
		return;
	/* (FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE) */
	fallocate64(spill.fd, 0x02 | 0x01, (long long)page * SPILL_PAGE, length);
	pthread_mutex_lock(&spill.lock);
	spill.bytes = spill.bytes > size ? spill.bytes - size : 0;
	pthread_mutex_unlock(&spill.lock);
}

/* (h3_memory.c's log) the spill's bytes held now and at most */
void h3_level_spill_figures(unsigned long *held_kb, unsigned long *peak_kb)
{
	pthread_mutex_lock(&spill.lock);
	*held_kb = (unsigned long)(spill.bytes / 1024);
	*peak_kb = (unsigned long)(spill.peak / 1024);
	pthread_mutex_unlock(&spill.lock);
}

/* (HALO_H3_NATIVE_BITMAPS) the level's bitmaps read where they are used:
each one's record - the bitmap as planned, its lit base's scale, what its
tag says it is - and the map, kept open for their reads (the cache file
thread's alone once the level is made); let go with the virtual file */
static struct
{
	struct h3_cache *cache;
	struct native_bitmap
	{
		struct bitmap source;
		float scale_mean;
		boolean scaled;
		unsigned long size;
		unsigned short width, height, format, mipmaps;
		unsigned long tag_datum;    /* its bitmap tag in the made level (h3_level_native_bitmaps_warm) */
	} *records;
	long count, capacity;
	/* (the log) */
	long reads, failures, mismatches;
	unsigned long long read_us, most_us, read_bytes;
} native;

/* (the cache file thread's texture reads of native bitmaps) made by workers
beside it, not one after another on it: a read parked (h3_level_direct_park)
lets its request go, and a worker finishes it - cache_file_request_finish,
as Halo 2's derived bitmaps' are. Not a blocking read. HALO_H3_NATIVE_WORKERS:
how many (6; 0: on the cache file thread) */
enum { NATIVE_WORKERS_MAXIMUM = 16 };

struct native_job
{
	long record;
	unsigned long start, size, zeros;   /* the bitmap's bytes from start, then zeros */
	unsigned char *out;
	void *completion;
	struct native_job *next;
};

static struct
{
	pthread_mutex_t lock;               /* the queue, the counts, native's log counts */
	pthread_cond_t wake, idle;
	pthread_mutex_t read_lock;          /* native.cache's reads */
	int count;
	boolean started;
	struct native_job *head, *tail;
	long queued, running;
} native_workers = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_MUTEX_INITIALIZER };

/* (h3pc6, the desktop) the native bitmaps' made bytes kept for their next
read, up to a budget, the least recently read let go first. The texture
cache holds the Xbox's 22 MB; a level's native bitmaps are 30-90 MB made,
so a match evicts and asks for the same ones again and again (Last Resort
with vehicles made: 2,048 reads, 460 MB made, 1.1 GB of the map's pages
inflated in 70 s). Each such read took a worker 5-60 ms, and the texture
cache draws its default - the red and green 4 x 4 - in the frames a texture
is not there (rasterizer_get_bitmap_default_hardware_format): the red and
green ground and walls. With the bytes kept, a read asked again is a copy
on the cache file thread, as a made level's (HALO_H3_NATIVE_BITMAPS=0) is.
HALO_H3_NATIVE_KEEP_MB: the budget (the desktop 192, the Vita's tiers 0);
0: none kept, every read made again, as before */
static struct
{
	struct native_kept_entry
	{
		unsigned char *bytes;
		unsigned long size;
		unsigned long long used;    /* (the last read's serial: the least let go first) */
	} *entries;                     /* (native.count of them, from the first read) */
	long count;
	unsigned long bytes, budget;
	unsigned long long serial;
	boolean budget_known;
	/* (the log) */
	long hits, kept_count, let_go;
} native_kept;

/* (h3vita) what the virtual file keeps in memory for the game - the pixels,
the lightmaps, the BSP: 30-70 MB - lives in memory blocks of its own
(h2_build_heap.h: on the Vita sceKernel blocks of the physically contiguous
main memory first - its 26 MB are otherwise the movie decoder's alone -,
then user RAM, outside the C heap and the builder's heap; on the harness
mmap), in
pieces of KEPT_PIECE bytes filled one after another, a range larger than
half a piece a block of its own; all let go with the level. Before, each
kept range was a malloc of the builder's heap: the heap's blocks could not
be given back after the make (72 MB held kept 98 MB of blocks: a quarter
lost to what lay between), and the Vita's C heap was the fallback. Where no
block can be had (the desktop's tier, or no user RAM) the heap's malloc as
before (_direct_range_memory). HALO_H3_KEPT_BLOCKS=0: the heap's always */
enum
{
	KEPT_PIECE = 4 << 20,
	KEPT_PIECES_MAXIMUM = 64,
	KEPT_ALIGNMENT = 128
};

static struct
{
	struct { unsigned char *base; unsigned long size, used; } pieces[KEPT_PIECES_MAXIMUM];
	long count;
	unsigned long bytes;            /* (the log) the pieces' bytes */
} kept;

H3_ALIGN static unsigned char *kept_alloc(unsigned long size)
{
	unsigned char *at;
	long i;

#if !H2_BUILD_HEAP
	if (!getenv("HALO_H3_KEPT_BLOCKS") || !atoi(getenv("HALO_H3_KEPT_BLOCKS")))
		return NULL;
#else
	if (getenv("HALO_H3_KEPT_BLOCKS") && !atoi(getenv("HALO_H3_KEPT_BLOCKS")))
		return NULL;
#endif
	if (!size || kept.count >= KEPT_PIECES_MAXIMUM || make_part.active)
		return NULL;
	size = (size + KEPT_ALIGNMENT - 1) & ~(unsigned long)(KEPT_ALIGNMENT - 1);
	if (size > KEPT_PIECE / 2)
	{
		at = h2_phycont_block_alloc_named("h3 level kept", size);
		if (!at)
			at = h2_user_block_alloc_named("h3 level kept", size);
		/* (then video memory - the Vita's CDRAM, which the CPU reads
		uncached: the kept pixels and lightmaps are read once each, into the
		texture cache - rather than the make stopping for the room) */
		if (!at)
			at = h2_video_block_alloc_named("h3 level kept", size);
		if (!at)
			return NULL;
		kept.pieces[kept.count].base = at;
		kept.pieces[kept.count].size = kept.pieces[kept.count].used = size;
		kept.count++;
		kept.bytes += size;
		return at;
	}
	/* (the last piece with room: the pieces fill in order) */
	for (i = kept.count - 1; i >= 0; i--)
	{
		if (kept.pieces[i].size - kept.pieces[i].used >= size && kept.pieces[i].size == KEPT_PIECE)
		{
			at = kept.pieces[i].base + kept.pieces[i].used;
			kept.pieces[i].used += size;
			return at;
		}
		if (kept.pieces[i].size == KEPT_PIECE)
			break;
	}
	/* (the Vita's contiguous main memory first - 26 MB nothing else of a
	multiplayer level's uses -, user RAM when it is gone) */
	at = h2_phycont_block_alloc_named("h3 level kept", KEPT_PIECE);
	if (!at)
		at = h2_user_block_alloc_named("h3 level kept", KEPT_PIECE);
	/* (then video memory: see above) */
	if (!at)
		at = h2_video_block_alloc_named("h3 level kept", KEPT_PIECE);
	if (!at)
		return NULL;
	kept.pieces[kept.count].base = at;
	kept.pieces[kept.count].size = KEPT_PIECE;
	kept.pieces[kept.count].used = size;
	kept.count++;
	kept.bytes += KEPT_PIECE;
	return at;
}

H3_ALIGN static void kept_free_all(void)
{
	long i;

	for (i = 0; i < kept.count; i++)
		h2_user_block_free(kept.pieces[i].base);
	memset(&kept, 0, sizeof(kept));
}

H3_ALIGN static void native_workers_drain(void);
H3_ALIGN static void native_kept_free(void);

/* (under the lock, or before any read) every range let go, the pack closed */
H3_ALIGN static void direct_ranges_free(void)
{
	long i;

	for (i = 0; i < direct.range_count; i++)
	{
		if (direct.ranges[i].kind == _direct_range_memory)
			free(direct.ranges[i].memory);
		else if (direct.ranges[i].kind == _direct_range_spilled)
			spill_release(direct.ranges[i].pack_offset, direct.ranges[i].size);
	}
	kept_free_all();
	native_workers_drain();
	if (native.reads || native.failures)
		platform_log("h3 level: native bitmaps: %ld reads where they were used in %.0f ms (the longest %.1f ms), %llu KB made; the map's "
			"pages %llu KB inflated, %lu KB of access points; %ld failed, %ld not as their tags said", native.reads, native.read_us / 1e3,
			native.most_us / 1e3, native.read_bytes / 1024, h3_cache_access_inflated(native.cache) / 1024,
			h3_cache_access_bytes(native.cache) / 1024, native.failures, native.mismatches);
	native_kept_free();
	h3_cache_close(native.cache);
	free(native.records);
	memset(&native, 0, sizeof(native));
	free(direct.ranges);
	direct.ranges = NULL;
	direct.range_count = direct.range_capacity = 0;
	direct.end = 0;
	direct.kept_bytes = 0;
	direct.spilled_bytes = 0;
	if (direct.pack)
		fclose(direct.pack);
	direct.pack = NULL;
}

/* a range of the virtual file at offset: memory's (taken: freed at unload)
or the pack's */
H3_ALIGN static boolean part_range_add(unsigned long offset, unsigned long size, short kind, unsigned char *memory,
	unsigned long pack_offset);

H3_ALIGN static boolean direct_range_add(unsigned long offset, unsigned long size, short kind, unsigned char *memory,
	unsigned long pack_offset)
{
	struct direct_range *r;

	/* (a part being made: its own ranges, put in the virtual file as it is
	published - part_publish) */
	if (make_part.active)
		return part_range_add(offset, size, kind, memory, pack_offset);
	if (!size)
	{
		if (kind == _direct_range_memory)
			free(memory);
		return TRUE;
	}
	/* (a large range of the heap's: to the spill, the heap's block freed) */
	if (kind == _direct_range_memory && memory)
	{
		long page = spill_write(memory, size);

		if (page >= 0)
		{
			free(memory);
			memory = NULL;
			kind = _direct_range_spilled;
			pack_offset = (unsigned long)page;
		}
	}
	if (direct.range_count >= direct.range_capacity)
	{
		long capacity = direct.range_capacity ? 2 * direct.range_capacity : 1024;
		struct direct_range *grown = realloc(direct.ranges, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return FALSE;
		direct.ranges = grown;
		direct.range_capacity = capacity;
	}
	r = &direct.ranges[direct.range_count++];
	r->offset = offset;
	r->size = size;
	r->kind = kind;
	r->memory = memory;
	r->pack_offset = pack_offset;
	if (kind == _direct_range_memory || kind == _direct_range_kept)
		direct.kept_bytes += size;
	if (kind == _direct_range_spilled)
		direct.spilled_bytes += size;
	if (offset + size > direct.end)
		direct.end = offset + size;
	return TRUE;
}

/* size bytes at data kept for the game at the virtual file's offset: in the
kept pieces (data copied there and freed), else data itself adopted (freed
at unload); FALSE if neither could be */
H3_ALIGN static boolean direct_range_keep(unsigned long offset, unsigned char *data, unsigned long size)
{
	unsigned char *at = kept_alloc(size);

	if (at)
	{
		memcpy(at, data, size);
		free(data);
		return direct_range_add(offset, size, _direct_range_kept, at, 0);
	}
	return direct_range_add(offset, size, _direct_range_memory, data, 0);
}

struct stream
{
	unsigned long total;
	boolean failed;
	unsigned long base;             /* (a part's: its window's offset; 0 the level's, from its header) */
};

H3_ALIGN static unsigned long stream_offset(struct stream const *s);

/* size bytes of data at the stream's end: a copy kept (data NULL: zeros,
kept nowhere) */
H3_ALIGN static void stream_put(struct stream *s, void const *data, unsigned long size)
{
	if (s->failed)
		return;
	if (data && size)
	{
		unsigned char *copy = kept_alloc(size);
		long page;

		/* (a large one straight to the spill: no copy in the heap) */
		if (!copy && (page = spill_write(data, size)) >= 0)
		{
			if (!direct_range_add(stream_offset(s), size, _direct_range_spilled, NULL, (unsigned long)page))
			{
				spill_release((unsigned long)page, size);
				s->failed = TRUE;
				return;
			}
		}
		else if (copy)
		{
			memcpy(copy, data, size);
			if (!direct_range_add(stream_offset(s), size, _direct_range_kept, copy, 0))
			{
				s->failed = TRUE;
				return;
			}
		}
		else
		{
			copy = malloc(size);
			if (!copy)
			{
				s->failed = TRUE;
				return;
			}
			memcpy(copy, data, size);
			if (!direct_range_add(stream_offset(s), size, _direct_range_memory, copy, 0))
			{
				free(copy);
				s->failed = TRUE;
				return;
			}
		}
	}
	s->total += size;
}

/* size bytes of the kit pack's data (at pack_offset in h2kit.pack) at the
stream's end, read from the pack when asked */
H3_ALIGN static void stream_put_pack(struct stream *s, unsigned long pack_offset, unsigned long size)
{
	if (!s->failed && !direct_range_add(stream_offset(s), size, _direct_range_pack, NULL, pack_offset))
		s->failed = TRUE;
	s->total += size;
}

/* size bytes of a native bitmap's pixels (its record) at the stream's end,
made from the map when asked */
H3_ALIGN static void stream_put_native(struct stream *s, long record, unsigned long size)
{
	if (!s->failed && !direct_range_add(stream_offset(s), size, _direct_range_native_bitmap, NULL, (unsigned long)record))
		s->failed = TRUE;
	s->total += size;
}

H3_ALIGN static void stream_pad(struct stream *s, unsigned long alignment)
{
	while (stream_offset(s) & (alignment - 1))
		s->total++;
}

H3_ALIGN static unsigned long stream_offset(struct stream const *s)
{
	return (s->base ? s->base : CACHE_HEADER_SIZE) + s->total;
}

#if defined(__GLIBC__) && !defined(HALO_VITA)
struct h3_mallinfo2 { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
extern struct h3_mallinfo2 h3_mallinfo2(void) __asm__("mallinfo2");
static unsigned long heap_in_use(void)
{
	struct h3_mallinfo2 info = h3_mallinfo2();

	return (unsigned long)(info.uordblks + info.hblkhd);
}
#else
static unsigned long heap_in_use(void)
{
	return 0;
}
#endif
static unsigned long heap_base, heap_peak;

/* (the log) where a make's time goes, microseconds: the level's read (of it
the pages' reads - their inflating and the requests' work -, the bitmaps'
pixels made from what was read, and the made albedos and terrains), the
gather, the lighting, the sky's maps, the sandbox, the tags' writes; and the
bitmaps' reads at the make, their bytes */
static struct make_times
{
	unsigned long long read, pages, bitmaps, products, gather, light, sky, sandbox, writes;
	unsigned long long decode, resize;
	long bitmap_reads;
	unsigned long long bitmap_read_bytes;
} make_times;
/* (h3vita, HALO_H3_HEAP_LOG=1) each sample logged with the builder's heap's
figures (h2_build_heap.h: the Vita tier's; 0 on the desktop) and its line:
where the make's peak lies */
H3_ALIGN static void heap_sample_log(long line)
{
	unsigned long in_use = 0, peak = 0, blocks = 0;

	if (!getenv("HALO_H3_HEAP_LOG"))
		return;
	h2_build_heap_figures(&in_use, &peak, &blocks);
	platform_log("h3 level: heap at line %ld: the build's heap %lu KB in use (%lu KB at most, %lu KB of blocks), the C heap %lu KB", line,
		in_use / 1024, peak / 1024, blocks / 1024, heap_in_use() / 1024);
	/* (HALO_H3_TRACE_LINE=<line> with HALO_H2_BUILD_HEAP_TRACE=1: what the
	heap holds at that sample, by caller) */
	if (getenv("HALO_H3_TRACE_LINE") && atol(getenv("HALO_H3_TRACE_LINE")) == line)
		h2_build_heap_trace_log("an h3 heap sample");
}
#define HEAP_SAMPLE() do { unsigned long in_use_ = heap_in_use(); if (in_use_ > heap_peak) heap_peak = in_use_; heap_sample_log(__LINE__); } while (0)

/* ---------- private code: the bitmaps' pixels, as they are read */

/* the Xbox's swizzle of a power-of-two texture (h2_level.c's) */
H3_ALIGN static unsigned long morton(unsigned long x, unsigned long y)
{
	unsigned long r = 0;
	int i;

	for (i = 0; i < 16; i++)
		r |= ((x >> i) & 1) << (2 * i) | ((y >> i) & 1) << (2 * i + 1);
	return r;
}

/* a colour as this engine draws it from Halo 3's texel of a curve. Halo 3
reads its maps as linear light (each decoded from its image's curve: xRGB
and gamma 2 squared, sRGB its curve, linear as they are), lights them,
and encodes the frame about gamma 2 for the screen (final_composite); this
engine multiplies the colours as they are on the screen. So a texel of the
linear curve - most of Halo 3's level maps - is drawn as its square root,
an sRGB one as its light's square root, xRGB and gamma 2 as they are
(HALO_H3_CURVES=0: every map as it is, as before) */
static unsigned char curve_tables[6][256];
static boolean curve_tables_made;

H3_ALIGN static unsigned char const *curve_table(unsigned char curve)
{
	if (getenv("HALO_H3_CURVES") && !atoi(getenv("HALO_H3_CURVES")))
		return NULL;
	if (curve != 3 && curve != 5)
		return NULL;
	if (!curve_tables_made)
	{
		int i;

		for (i = 0; i < 256; i++)
		{
			float v = i / 255.0f;
			float srgb = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);

			curve_tables[3][i] = (unsigned char)(sqrtf(v) * 255.0f + 0.5f);
			curve_tables[5][i] = (unsigned char)(sqrtf(srgb) * 255.0f + 0.5f);
		}
		curve_tables_made = TRUE;
	}
	return curve_tables[curve];
}

/* Halo 3's detail multiplier (DETAIL_MULTIPLIER, 4.59479: a detail map's
grey, linear, made 1) as this engine's colours take it: its square root
(the drawn colours the light's square roots, curve_table) */
H3_ALIGN static float detail_multiplier_drawn(void)
{
	float multiplier = env_float("HALO_H3_DETAIL_MULTIPLIER", 4.59479f);

	return getenv("HALO_H3_CURVES") && !atoi(getenv("HALO_H3_CURVES")) ? multiplier : sqrtf(multiplier);
}

H3_ALIGN static float bitmap_scale_mean(struct build const *build, struct bitmap const *b)
{
	float mean;

	if (b->scale_source == NONE)
		return 0.0f;
	mean = build->bitmaps[b->scale_source].mean[3];
	if (b->scale_source2_plus_one > 0)
		mean *= detail_multiplier_drawn() * build->bitmaps[b->scale_source2_plus_one - 1].mean[3];
	return mean;
}

/* (h3/light-1) a bitmap's three channels' tables: its curve's (curve_table)
and its material's tint - drawn, the tint's square root, as the light's is.
FALSE: neither, the texels as they are */
H3_ALIGN static boolean bitmap_tables(struct bitmap const *b, unsigned char tables[3][256])
{
	unsigned char const *curve = b->not_colour ? NULL : curve_table(b->curve);
	int k, i;

	if (!curve && !b->tint_key)
		return FALSE;
	for (k = 0; k < 3; k++)
	{
		float tint = b->tint_key ? sqrtf(b->material_tint[k]) : 1.0f;

		for (i = 0; i < 256; i++)
		{
			float v = (float)(curve ? curve[i] : i) * tint;

			/* (h3/env: the add in linear light, the drawn colour its square root) */
			if (b->tint_key && b->material_add > 0.0f && !b->add_by_alpha)
				v = 255.0f * sqrtf((v / 255.0f) * (v / 255.0f) + b->material_add);

			tables[k][i] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
		}
	}
	return TRUE;
}

/* a 5- or 6-bit channel through the table */
H3_ALIGN static unsigned long curve_channel(unsigned char const *table, unsigned long value, unsigned long top)
{
	unsigned long v = table[(value * 255 + top / 2) / top];

	return (v * top + 127) / 255;
}

H3_ALIGN static unsigned long curve_565(unsigned char tables[3][256], unsigned long c)
{
	return curve_channel(tables[0], c >> 11 & 31, 31) << 11 | curve_channel(tables[1], c >> 5 & 63, 63) << 5 | curve_channel(tables[2], c & 31, 31);
}

/* DXT1/3/5 blocks' colours through the table (their two end colours: the
texels between them follow; a DXT1 block keeps its kind - four colours
when the first is the greater, three and transparent black when not) */
H3_ALIGN static void curve_blocks(unsigned char table[3][256], unsigned char *p, unsigned long size, unsigned short format)
{
	unsigned long step = format == 14 ? 8 : 16, colour = format == 14 ? 0 : 8, k;

	for (k = 0; k + step <= size; k += step)
	{
		unsigned char *b = p + k + colour;
		unsigned long c0 = read16(b), c1 = read16(b + 2), n0 = curve_565(table, c0), n1 = curve_565(table, c1);
		unsigned long bits = read32(b + 4), swapped = 0;
		int i;

		if (format == 14 && (c0 > c1) != (n0 > n1))
		{
			if (n0 == n1)
			{
				/* (one colour now: every texel the first) */
				if (c0 > c1)
					bits = 0;
			}
			else
			{
				unsigned long t = n0;

				n0 = n1;
				n1 = t;
				for (i = 0; i < 16; i++)
				{
					unsigned long index = bits >> (2 * i) & 3;

					/* (four colours: 0 1 2 3 -> 1 0 3 2; three: 0 1 -> 1 0, 2 and 3 kept) */
					index = index < 2 ? index ^ 1 : c0 > c1 ? index ^ 1 : index;
					swapped |= index << (2 * i);
				}
				bits = swapped;
			}
		}
		write16(b, (unsigned short)n0);
		write16(b + 2, (unsigned short)n1);
		write32(b + 4, bits);
	}
}

static boolean dxn_unsigned;

/* a signed BC4 block (BC5's halves: Halo 3's DXN normal maps are signed,
-1..1 - read unsigned, Last Resort's cliff bump's endpoints fall about 0
and 255) as unsigned bytes about 128 */
H3_ALIGN static void bc4_signed_decode(unsigned char const *block, unsigned char out[16])
{
	float a0 = (signed char)block[0] < -127 ? -1.0f : (signed char)block[0] / 127.0f;
	float a1 = (signed char)block[1] < -127 ? -1.0f : (signed char)block[1] / 127.0f, values[8];
	unsigned long long bits = 0;
	int i;

	for (i = 0; i < 6; i++)
		bits |= (unsigned long long)block[2 + i] << (8 * i);
	values[0] = a0;
	values[1] = a1;
	if ((signed char)block[0] > (signed char)block[1])
	{
		for (i = 1; i < 7; i++)
			values[i + 1] = ((7 - i) * a0 + i * a1) / 7.0f;
	}
	else
	{
		for (i = 1; i < 5; i++)
			values[i + 1] = ((5 - i) * a0 + i * a1) / 5.0f;
		values[6] = -1.0f;
		values[7] = 1.0f;
	}
	for (i = 0; i < 16; i++)
	{
		float v = values[(bits >> (3 * i)) & 7];

		out[i] = (unsigned char)(v * 127.5f + 127.5f + 0.5f);
	}
}

H3_ALIGN static boolean bc5_signed_decode(unsigned long w, unsigned long h, unsigned char const *p, unsigned long size,
	unsigned char *rgba)
{
	unsigned long bw = (w + 3) / 4, bh = (h + 3) / 4, bx, by;

	if (size < bw * bh * 16)
		return FALSE;
	for (by = 0; by < bh; by++)
	{
		for (bx = 0; bx < bw; bx++)
		{
			unsigned char nx[16], ny[16];
			int i;

			bc4_signed_decode(p + 16 * (by * bw + bx), nx);
			bc4_signed_decode(p + 16 * (by * bw + bx) + 8, ny);
			for (i = 0; i < 16; i++)
			{
				unsigned long x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);

				if (x < w && y < h)
				{
					unsigned char *o = rgba + 4 * (y * w + x);

					o[0] = nx[i];
					o[1] = ny[i];
					o[2] = 255;
					o[3] = 255;
				}
			}
		}
	}
	return TRUE;
}

/* a normal map (RGBA: x, y about 128; z made) as this engine's P8 bump:
each texel the nearest of its vector palette (bitmaps.c's; h2_level.c's
lookup), its mips the normals averaged, swizzled - the caller frees it */
H3_ALIGN static unsigned char *bump_p8_make(unsigned char const *rgba, unsigned long w, unsigned long h, unsigned long *size,
	unsigned short *mipmaps)
{
	extern unsigned long global_vector_palette[];
	static unsigned char lookup[32][32][32];
	static boolean lookup_made;
	unsigned long total = 0, lw, lh, at = 0, x, y;
	float *normals, *next;
	unsigned char *out;
	short levels = 0;

	if (!lookup_made)
	{
		int r, g, bl;

		for (r = 0; r < 32; r++)
			for (g = 0; g < 32; g++)
				for (bl = 0; bl < 32; bl++)
				{
					long best = 0, k;
					unsigned long best_distance = 0xFFFFFFFFUL;

					for (k = 0; k < 256; k++)
					{
						long dr = (long)((global_vector_palette[k] >> 16) & 255) - (r * 8 + 4);
						long dg = (long)((global_vector_palette[k] >> 8) & 255) - (g * 8 + 4);
						long db = (long)(global_vector_palette[k] & 255) - (bl * 8 + 4);
						unsigned long distance = (unsigned long)(dr * dr + dg * dg + db * db);

						if (distance < best_distance)
							best_distance = distance, best = k;
					}
					lookup[r][g][bl] = (unsigned char)best;
				}
		lookup_made = TRUE;
	}
	if ((w & (w - 1)) || (h & (h - 1)) || !w || !h)
		return NULL;
	for (lw = w, lh = h; ; lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1)
	{
		total += lw * lh;
		levels++;
		if (lw == 1 && lh == 1)
			break;
	}
	out = malloc(total);
	normals = malloc(w * h * 3 * sizeof(float));
	next = malloc(w * h * 3 * sizeof(float));
	if (!out || !normals || !next)
	{
		free(out);
		free(normals);
		free(next);
		return NULL;
	}
	for (y = 0; y < h * w; y++)
	{
		float nx = rgba[4 * y] / 127.5f - 1.0f, ny = rgba[4 * y + 1] / 127.5f - 1.0f, nz = 1.0f - nx * nx - ny * ny;

		normals[3 * y] = nx;
		normals[3 * y + 1] = ny;
		normals[3 * y + 2] = nz > 0.0f ? sqrtf(nz) : 0.0f;
	}
	for (lw = w, lh = h; ; )
	{
		unsigned long m = lw < lh ? lw : lh;

		for (y = 0; y < lh; y++)
		{
			for (x = 0; x < lw; x++)
			{
				float const *n = normals + 3 * (y * lw + x);
				float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
				int c[3], k;

				for (k = 0; k < 3; k++)
				{
					float v = length > 1e-5f ? n[k] / length : (k == 2 ? 1.0f : 0.0f);

					c[k] = (int)((v * 0.5f + 0.5f) * 255.0f + 0.5f);
					c[k] = c[k] < 0 ? 0 : c[k] > 255 ? 255 : c[k];
				}
				out[at + (x / m + (y / m) * (lw / m)) * m * m + morton(x % m, y % m)] = lookup[c[0] >> 3][c[1] >> 3][c[2] >> 3];
			}
		}
		at += lw * lh;
		if (lw == 1 && lh == 1)
			break;
		{
			unsigned long nw = lw > 1 ? lw / 2 : 1, nh = lh > 1 ? lh / 2 : 1;

			for (y = 0; y < nh; y++)
			{
				for (x = 0; x < nw; x++)
				{
					int k;

					unsigned long x0 = lw > 1 ? 2 * x : x, x1 = lw > 1 ? 2 * x + 1 : x;
					unsigned long y0 = lh > 1 ? 2 * y : y, y1 = lh > 1 ? 2 * y + 1 : y;

					for (k = 0; k < 3; k++)
					{
						next[3 * (y * nw + x) + k] = 0.25f * (normals[3 * (y0 * lw + x0) + k] + normals[3 * (y0 * lw + x1) + k] +
							normals[3 * (y1 * lw + x0) + k] + normals[3 * (y1 * lw + x1) + k]);
					}
				}
			}
			memcpy(normals, next, nw * nh * 3 * sizeof(float));
			lw = nw;
			lh = nh;
		}
	}
	free(normals);
	free(next);
	*size = total;
	*mipmaps = (unsigned short)(levels - 1);
	return out;
}

/* whether a bitmap's alpha is let go (a DXT3/5 whose alpha no shader
draws: made DXT1, half its bytes - Halo 3 keeps specular masks there;
HALO_H3_KEEP_ALPHA keeps them), and whether it is made again (b->convert,
its made sides): a forced alpha, or that DXT1, are made again at its size */
H3_ALIGN static boolean bitmap_convert_decide(struct bitmap *b)
{
	boolean opaque = !b->needs_alpha && !b->tint && b->mode != 4 && b->mode != 5 && !getenv("HALO_H3_KEEP_ALPHA");

	if (b->force_alpha && !b->convert)
	{
		b->convert = TRUE;
		b->made_width = b->width;
		b->made_height = b->height;
	}
	if (opaque && !b->convert && (b->format == 15 || b->format == 16) && b->mode == 0)
	{
		b->convert = TRUE;
		b->made_width = b->width;
		b->made_height = b->height;
	}
	return opaque;
}

/* a bitmap's pixels made from what was read, p (its b->size bytes, worked
in place: uncompressed ones swizzled as this engine's Xbox textures are,
water's tinted): the bytes to write returned (p, made or a stand-in), their
count in *got_out, what to free after in *made_out. NULL: none to write - a
sky's map held for its haze, or (stats) the read's means and alpha alone
wanted: b->mean and b->stats_alpha set, as the whole make would have them,
nothing encoded. scale_mean: a lit base's (mode 3) detail's mean lightness,
NULL none. The make's (bitmap_got) and a native bitmap's read where it is
used (native_bitmap_read) are this one code, so the two are the same bytes */
H3_ALIGN static unsigned char *bitmap_made(struct bitmap *b, float const *scale_mean, boolean stats, unsigned char *p,
	unsigned long *got_out, unsigned char **made_out)
{
	unsigned long got = b->size;
	unsigned char *made = NULL;
	boolean opaque = bitmap_convert_decide(b);

	if (stats && !b->convert)
	{
		/* (as it is: no means, its format its own) */
		b->stats_known = TRUE;
		b->stats_alpha = FALSE;
		*got_out = 0;
		*made_out = NULL;
		return NULL;
	}
	if (b->convert)
	{
		unsigned char *rgba = malloc((unsigned long)b->width * b->height * 4);
		unsigned char *resized = malloc((unsigned long)b->made_width * b->made_height * 4);
		unsigned long made_size;
		unsigned short format, mipmaps;

		unsigned long long at = vita_host_time_us();
		boolean decoded = rgba && resized && (b->mode == 7 && b->format == 33 && !dxn_unsigned ? bc5_signed_decode(b->width, b->height, p, got, rgba) :
			image_decode(b->format, b->width, b->height, p, got, rgba));

		make_times.decode += vita_host_time_us() - at;
		/* (tests: HALO_H3_BITMAP_PPM=part-of-a-path - each such bitmap's
		decoded top level written as it was read, PPM, in the working
		directory, its format logged) */
		if (decoded && getenv("HALO_H3_BITMAP_PPM") && strstr(b->path, getenv("HALO_H3_BITMAP_PPM")))
		{
			char file[96];
			FILE *f;
			unsigned long i;

			snprintf(file, sizeof(file), "bitmap-%s-m%d-f%d.ppm", tag_short_name(b->path), (int)b->mode, (int)b->format);
			for (i = 0; file[i]; i++)
				if (file[i] == ' ' || file[i] == '\\')
					file[i] = '_';
			if ((f = fopen(file, "wb")) != NULL)
			{
				fprintf(f, "P6 %lu %lu 255\n", (unsigned long)b->width, (unsigned long)b->height);
				for (i = 0; i < (unsigned long)b->width * b->height; i++)
					fwrite(rgba + 4 * i, 1, 3, f);
				fclose(f);
			}
			/* (its alpha beside it, PGM) */
			file[strlen(file) - 2] = 'g';
			if ((f = fopen(file, "wb")) != NULL)
			{
				fprintf(f, "P5 %lu %lu 255\n", (unsigned long)b->width, (unsigned long)b->height);
				for (i = 0; i < (unsigned long)b->width * b->height; i++)
					fwrite(rgba + 4 * i + 3, 1, 1, f);
				fclose(f);
			}
			platform_log("h3 level: bitmap %s mode %d format %d %ux%u dumped", b->path, (int)b->mode, (int)b->format,
				(unsigned)b->width, (unsigned)b->height);
		}
		if (decoded)
		{
			unsigned long n = (unsigned long)b->made_width * b->made_height, i;
			double sum[4] = { 0, 0, 0, 0 };

			at = vita_host_time_us();
			image_resize(rgba, b->width, b->height, resized, b->made_width, b->made_height);
			make_times.resize += vita_host_time_us() - at;
			{
				unsigned char tables[3][256];

				if (b->mode != 4 && bitmap_tables(b, tables))
				{
					for (i = 0; i < n; i++)
					{
						resized[4 * i] = tables[0][resized[4 * i]];
						resized[4 * i + 1] = tables[1][resized[4 * i + 1]];
						resized[4 * i + 2] = tables[2][resized[4 * i + 2]];
					}
				}
				/* (h3/env: the environment map's share by the specular mask, the
				texel's alpha - in linear light, the drawn colour its square root) */
				if (b->add_by_alpha && b->material_add > 0.0f)
				{
					for (i = 0; i < n; i++)
					{
						float add = b->material_add * resized[4 * i + 3] / 255.0f;
						int k;

						for (k = 0; k < 3; k++)
						{
							float v = resized[4 * i + k] / 255.0f;

							v = 255.0f * sqrtf(v * v + add);
							resized[4 * i + k] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
						}
					}
				}
			}
			for (i = 0; i < n; i++)
			{
				sum[0] += resized[4 * i];
				sum[1] += resized[4 * i + 1];
				sum[2] += resized[4 * i + 2];
				sum[3] += 0.3 * resized[4 * i] + 0.59 * resized[4 * i + 1] + 0.11 * resized[4 * i + 2];
			}
			for (i = 0; i < 4; i++)
				b->mean[i] = (float)(sum[i] / n / 255.0);
			if (getenv("HALO_H3_DEBUG") && strstr(b->path, "cloud"))
			{
				unsigned long lo[4] = { 255, 255, 255, 255 }, hi[4] = { 0, 0, 0, 0 };
				int k;

				for (i = 0; i < n; i++)
				{
					for (k = 0; k < 4; k++)
					{
						if (resized[4 * i + k] < lo[k]) lo[k] = resized[4 * i + k];
						if (resized[4 * i + k] > hi[k]) hi[k] = resized[4 * i + k];
					}
				}
				fprintf(stderr, "h3 level: cloud bitmap %s format %d: r %lu-%lu g %lu-%lu b %lu-%lu a %lu-%lu\n", b->path, (int)b->format,
					lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], lo[3], hi[3]);
			}
			if (b->premultiplied)
			{
				for (i = 0; i < n; i++)
				{
					float a = sqrtf(resized[4 * i + 3] / 255.0f);

					resized[4 * i] = (unsigned char)(resized[4 * i] * a + 0.5f);
					resized[4 * i + 1] = (unsigned char)(resized[4 * i + 1] * a + 0.5f);
					resized[4 * i + 2] = (unsigned char)(resized[4 * i + 2] * a + 0.5f);
				}
			}
			if (opaque)
			{
				for (i = 0; i < n; i++)
					resized[4 * i + 3] = 255;
			}
			if (b->force_alpha)
			{
				for (i = 0; i < n; i++)
					resized[4 * i + 3] = (unsigned char)b->force_alpha;
			}
			if (b->mode == 1 && b->keep && !b->kept)
			{
				/* (a composite samples it too: as it is, a texel at a time) */
				b->kept = malloc(n * 4);
				if (b->kept)
					memcpy(b->kept, resized, n * 4);
			}
			if (b->mode == 2)
			{
				/* (kept: a composite's source; its own texture a stand-in) */
				b->kept = resized;
				resized = NULL;
			}
			else if (b->mode == 6)
			{
				/* (its mean colour alone: its texture a stand-in) */
				free(resized);
				resized = NULL;
			}
			else if (b->mode == 5 && b->cloud && b->hazed)
			{
				/* (held as it is: sky_haze_write) */
			}
			else if (b->mode == 5)
			{
				float factor = env_float("HALO_H3_CLOUD_BRIGHTNESS", 2.2f);

				for (i = 0; i < n; i++)
				{
					int k;

					for (k = 0; k < 3; k++)
					{
						float v = b->white ? 235.0f : resized[4 * i + k] * (b->additive ? resized[4 * i + 3] / 255.0f * env_float("HALO_H3_CLOUD_ADDITIVE", 0.3f) : factor);

						resized[4 * i + k] = (unsigned char)(v > 255.0f ? 255.0f : v);
					}
				}
			}
			else if (b->mode == 1 || b->mode == 3)
			{
				/* (a detail: its colours over its mean lightness, a half on
				average; a lit base: times 4.59 times its detail's mean) */
				float factor = b->mode == 1 ? (b->mean[3] > 0.01f ? 0.5f / b->mean[3] : 1.0f) :
					scale_mean ? detail_multiplier_drawn() * *scale_mean : 1.0f;

				for (i = 0; i < n; i++)
				{
					int k;

					for (k = 0; k < 3; k++)
					{
						float v = resized[4 * i + k] * factor;

						resized[4 * i + k] = (unsigned char)(v > 255.0f ? 255.0f : v);
					}
					if (b->mode == 1)
						resized[4 * i + 3] = 255;
				}
			}
			if (stats)
			{
				/* (the read's means and alpha alone: image_encode's choice of
				DXT5 - a texel's alpha under 250 - as it would be made) */
				unsigned long k;

				b->stats_alpha = FALSE;
				for (k = 0; resized && k < n && !b->stats_alpha; k++)
					b->stats_alpha = resized[4 * k + 3] < 250;
				b->stats_known = TRUE;
				free(rgba);
				free(resized);
				*got_out = 0;
				*made_out = NULL;
				return NULL;
			}
			if (resized && b->hazed)
			{
				/* (held for its haze: sky_haze_write) */
				b->held_rgba = resized;
				free(rgba);
				*got_out = 0;
				*made_out = NULL;
				return NULL;
			}
			if (resized && b->mode == 7)
			{
				made = bump_p8_make(resized, b->made_width, b->made_height, &got, &b->mipmaps);
				if (made)
				{
					b->width = b->made_width;
					b->height = b->made_height;
					b->format = 17;
					b->swizzled = TRUE;
					p = made;
				}
			}
			else if (resized && b->mode == 4)
			{
				/* (the water's ripples: its normals (x, y; z made) as this
				engine's water wants them, A8R8G8B8 B G R = z y x, 4 mips,
				swizzled - h2_level.c's water_maps) */
				unsigned long lw, at = 0, total = 0, x, y;
				short levels = 0;

				for (lw = b->made_width; lw >= 16 && levels < 4; lw /= 2, levels++)
					total += lw * lw * 4;
				made = malloc(total);
				if (made && b->made_width == b->made_height)
				{
					for (i = 0; i < n; i++)
					{
						float nx = resized[4 * i] / 127.5f - 1.0f, ny = resized[4 * i + 1] / 127.5f - 1.0f;
						float nz = 1.0f - nx * nx - ny * ny;

						nz = nz > 0.0f ? sqrtf(nz) : 0.0f;
						resized[4 * i] = (unsigned char)((nz * 0.5f + 0.5f) * 255.0f);
						resized[4 * i + 1] = (unsigned char)((ny * 0.5f + 0.5f) * 255.0f);
						resized[4 * i + 2] = (unsigned char)((nx * 0.5f + 0.5f) * 255.0f);
						resized[4 * i + 3] = 255;
					}
					for (lw = b->made_width; at < total; lw /= 2)
					{
						unsigned long m = lw;

						for (y = 0; y < lw; y++)
						{
							for (x = 0; x < lw; x++)
								memcpy(made + at + 4 * ((x / m + (y / m) * (lw / m)) * m * m + morton(x % m, y % m)),
									resized + 4 * (y * lw + x), 4);
						}
						at += lw * lw * 4;
						for (y = 0; y < lw / 2; y++)
						{
							for (x = 0; x < lw / 2; x++)
							{
								int c;

								for (c = 0; c < 4; c++)
									resized[4 * (y * (lw / 2) + x) + c] = (unsigned char)((resized[4 * (2 * y * lw + 2 * x) + c] +
										resized[4 * (2 * y * lw + 2 * x + 1) + c] + resized[4 * ((2 * y + 1) * lw + 2 * x) + c] +
										resized[4 * ((2 * y + 1) * lw + 2 * x + 1) + c] + 2) / 4);
							}
						}
					}
					b->width = b->made_width;
					b->height = b->made_height;
					b->format = 11;
					b->mipmaps = (unsigned short)(levels - 1);
					b->swizzled = TRUE;
					p = made;
					got = total;
				}
				else
				{
					free(made);
					made = NULL;
				}
			}
			else if (resized && image_encode(resized, b->made_width, b->made_height, &made, &made_size, &format, &mipmaps))
			{
				b->width = b->made_width;
				b->height = b->made_height;
				b->format = format;
				b->mipmaps = mipmaps;
				p = made;
				got = made_size;
			}
		}
		free(rgba);
		free(resized);
		if (!made)
		{
			/* (not made: a grey stand-in, DXT1 4 x 4) */
			static unsigned char grey[8] = { 0x10, 0x84, 0x10, 0x84, 0, 0, 0, 0 };

			b->width = b->height = 4;
			b->format = 14;
			b->mipmaps = 0;
			p = grey;
			got = 8;
		}
	}
	else if (b->format >= 14 && b->format <= 16 && (b->tint_key || (!b->not_colour && curve_table(b->curve))))
	{
		unsigned char tables[3][256];

		if (bitmap_tables(b, tables))
			curve_blocks(tables, p, got, b->format);
	}
	else if (!(b->format >= 14 && b->format <= 16))
	{
		unsigned long bpp = b->format == 10 || b->format == 11 ? 4 : b->format == 3 || b->format == 6 ||
			b->format == 8 || b->format == 9 ? 2 : 1;
		unsigned long w = b->width, h = b->height, x, y, m = w < h ? w : h;
		unsigned char *swizzled = got < w * h * bpp ? NULL : malloc(w * h * bpp);

		if (swizzled)
		{
			for (y = 0; y < h; y++)
			{
				for (x = 0; x < w; x++)
				{
					unsigned long index = (x / m + (y / m) * (w / m)) * m * m + morton(x % m, y % m);

					memcpy(swizzled + bpp * index, p + bpp * (y * w + x), bpp);
				}
			}
			memcpy(p, swizzled, w * h * bpp);
			free(swizzled);
		}
	}
	if (b->tint && b->format == 16)
	{
		unsigned long k;

		for (k = 0; k + 16 <= got; k += 16)
		{
			write16(p + k + 8, b->tint);
			write16(p + k + 10, b->tint);
			write32(p + k + 12, 0);
			if (b->alpha)
			{
				memset(p + k, 0, 8);
				p[k] = p[k + 1] = b->alpha;
			}
		}
	}
	/* (a detail object's sprite: its top level alone - its mips' averaged
	alpha would fail the alpha test, the thin blades gone a few units off) */
	if (b->sprite && b->mipmaps && b->format >= 14 && b->format <= 16 && !b->swizzled)
	{
		unsigned long top = mip_bytes(b->format, b->width, b->height);

		if (top && top < got)
		{
			got = top;
			b->mipmaps = 0;
		}
	}
	*got_out = got;
	*made_out = made;
	return p;
}

/* a bitmap's pixels read at the make: made (bitmap_made) into the file */
/* (an Xbox 360 map's texture: its top level untiled in place, h3_x360.h) */
H3_ALIGN static void bitmap_untile(struct bitmap const *b, unsigned char *p)
{
	unsigned long side, block, linear;
	unsigned char *tiled;

	if (!b->x360_tiled || !p)
		return;
	side = mip_bytes(b->format, 4, 4) == mip_bytes(b->format, 1, 1) ? 4 : 1;
	block = mip_bytes(b->format, side, side);
	linear = mip_bytes(b->format, b->width, b->height);
	tiled = malloc(b->size);
	if (!tiled)
		return;
	memcpy(tiled, p, b->size);
	/* (tests: HALO_H3_BITMAP_RAW=part-of-a-path - the tiled bytes as read,
	in the working directory) */
	if (getenv("HALO_H3_BITMAP_RAW") && strstr(b->path, getenv("HALO_H3_BITMAP_RAW")))
	{
		char file[96];
		unsigned long i;
		FILE *f;

		snprintf(file, sizeof(file), "raw-%s-f%d-%ux%u-%s.bin", tag_short_name(b->path), (int)b->format, (unsigned)b->width,
			(unsigned)b->height, b->x360_linear ? "lin" : "til");
		for (i = 0; file[i]; i++)
			if (file[i] == ' ' || file[i] == '\\')
				file[i] = '_';
		if ((f = fopen(file, "wb")) != NULL)
		{
			fwrite(tiled, 1, b->size, f);
			fclose(f);
		}
	}
	if (!(b->x360_linear ? h3x_unlinear : h3x_untile)(tiled, b->size, p, (b->width + side - 1) / side, (b->height + side - 1) / side,
		block, block == 4 && side == 1 ? 4 : 2))
	{
		platform_log("h3 level: %s: its 360 tiles could not be untiled (%ux%u format %u, %lu bytes): black", b->path, b->width,
			b->height, b->format, b->size);
		memset(p, 0, linear);
	}
	free(tiled);
}

H3_ALIGN static void bitmap_got(struct build *build, struct bitmap *b, unsigned char *p)
{
	struct stream *stream = build->stream;
	float scale_mean = bitmap_scale_mean(build, b);
	unsigned char *made = NULL, *bytes;
	unsigned long got = 0;

	bitmap_untile(b, p);

	bytes = bitmap_made(b, b->scale_source != NONE ? &scale_mean : NULL, FALSE, p, &got, &made);
	if (!bytes)
		return;
	stream_pad(stream, 0x80);
	b->file_offset = stream_offset(stream);
	b->file_size = got;
	stream_put(stream, bytes, got);
	free(made);
	b->written = TRUE;
	build->result->bitmap_bytes += got;
	if (getenv("HALO_H3_DEBUG"))
		fprintf(stderr, "h3 level: bitmap written %lu %ux%u %s (format %d mode %d convert %d)\n", got, b->width, b->height, b->path, (int)b->format, (int)b->mode, (int)b->convert);
}

/* ---------- private code: Halo 3's bitmaps read where they are used

(on; HALO_H3_NATIVE_BITMAPS=0: made as before) A level's bitmap is not read, made or kept by
the make: its tag says the pixels bitmap_made will make of it, the virtual
file holds a range of that size that names it (_direct_range_native_bitmap),
and when the texture cache reads that range (the cache file thread,
h3_level_direct_read) its pixels are read from the map's own page there -
h3_cache_page_range_read, the map kept open for it - and made by the same
bitmap_made, so its bytes are the make's. Not these: the made ones (a
terrain's composite, an albedo product, the sky's hazed maps, the water's
cube and slope sheet), and the sources and means those are made of (modes
2 and 6, a detail kept for a terrain). A bitmap whose made format hangs on
its texels' alpha (DXT1 or DXT5) or whose mean the make uses (a lit base's
detail, a shader's base map: the level's albedo and so its exposure) is read
at the make for those alone (native_stats): decoded and measured, not
encoded, nothing kept */

H3_ALIGN static boolean native_bitmaps_wanted(void)
{
	char const *setting = getenv("HALO_H3_NATIVE_BITMAPS");

	/* (an Xbox 360 map's are untiled whole as they arrive: read at the make) */
	if (h3_x360)
		return FALSE;
	return !setting || atoi(setting) != 0;
}

H3_ALIGN static boolean bitmap_native_eligible(struct bitmap const *b)
{
	/* (HALO_H3_NATIVE_MODES: a mask of the modes read so - a test knob) */
	char const *modes = getenv("HALO_H3_NATIVE_MODES");

	if (modes && !((strtoul(modes, NULL, 0) >> b->mode) & 1))
		return FALSE;
	return !b->generated && !b->composite && !b->product && b->mode != 2 && b->mode != 6 && !b->hazed && !b->keep && !b->kept &&
		!b->held_rgba && b->h3_tag != NONE && b->page != NONE && b->size > 0;
}

/* the pixels bitmap_made will make of b, set in b as its tag says them -
its sides, format, levels and bytes (file_size) -, from what is known
before they are read (stats_alpha once a stats read found it); FALSE: its
format hangs on its texels, not read yet */
H3_ALIGN static boolean bitmap_shape(struct bitmap *b)
{
	boolean opaque = bitmap_convert_decide(b);
	unsigned long size;

	if (b->convert)
	{
		unsigned long lw, lh, total = 0;
		short levels = 0;

		if (b->mode == 7)
		{
			/* (bump_p8_make: P8, every level down to 1 x 1, swizzled) */
			for (lw = b->made_width, lh = b->made_height; ; lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1)
			{
				total += lw * lh;
				levels++;
				if (lw == 1 && lh == 1)
					break;
			}
			b->width = b->made_width;
			b->height = b->made_height;
			b->format = 17;
			b->mipmaps = (unsigned short)(levels - 1);
			b->swizzled = TRUE;
			size = total;
		}
		else if (b->mode == 4)
		{
			/* (the water's ripples: A8R8G8B8, 4 levels at most, 16 the least) */
			if (b->made_width == b->made_height)
			{
				for (lw = b->made_width; lw >= 16 && levels < 4; lw /= 2, levels++)
					total += lw * lw * 4;
				b->width = b->made_width;
				b->height = b->made_height;
				b->format = 11;
				b->mipmaps = (unsigned short)(levels - 1);
				b->swizzled = TRUE;
				size = total;
			}
			else
			{
				/* (not made: the grey stand-in) */
				b->width = b->height = 4;
				b->format = 14;
				b->mipmaps = 0;
				size = 8;
			}
		}
		else
		{
			unsigned long mw, mh;
			boolean dxt5;

			/* (image_encode's DXT5 when a texel's alpha is under 250: a
			detail's alpha is made 255; else a forced alpha; else an opaque
			one's 255; else its texels') */
			if (b->mode == 1)
				dxt5 = FALSE;
			else if (b->force_alpha)
				dxt5 = b->force_alpha < 250;
			else if (opaque)
				dxt5 = FALSE;
			else if (b->stats_known)
				dxt5 = b->stats_alpha;
			else
				return FALSE;
			for (mw = b->made_width, mh = b->made_height; ; mw /= 2, mh /= 2)
			{
				total += ((mw + 3) / 4) * ((mh + 3) / 4) * (dxt5 ? 16 : 8);
				if (mw <= 4 || mh <= 4)
					break;
				levels++;
			}
			b->width = b->made_width;
			b->height = b->made_height;
			b->format = dxt5 ? 16 : 14;
			b->mipmaps = (unsigned short)levels;
			size = total;
		}
	}
	else
		size = b->size;
	/* (a detail object's sprite: its top level alone) */
	if (b->sprite && b->mipmaps && b->format >= 14 && b->format <= 16 && !b->swizzled)
	{
		unsigned long top = mip_bytes(b->format, b->width, b->height);

		if (top && top < size)
		{
			size = top;
			b->mipmaps = 0;
		}
	}
	b->file_size = size;
	return TRUE;
}

/* whether a native bitmap is read at the make for its means and alpha: its
made format hangs on its texels', or the make uses its mean - a lit base's
detail (mode 3's scale), a terrain's material (its composite), a shader's
base map (the level's albedo, level_albedo). Only one made again has means (an as-it-is DXT has none) */
H3_ALIGN static boolean bitmap_needs_stats(struct build *build, long index)
{
	struct bitmap copy = build->bitmaps[index];
	long i;

	bitmap_convert_decide(&copy);
	if (!copy.convert)
		return FALSE;
	copy.stats_known = FALSE;
	if (!bitmap_shape(&copy))
		return TRUE;
	for (i = 0; i < build->bitmap_count; i++)
	{
		struct bitmap const *o = &build->bitmaps[i];
		int k;

		if (o->scale_source == index || o->scale_source2_plus_one == index + 1)
			return TRUE;
		/* (a terrain's material: its composite takes its mean) */
		for (k = 0; o->composite && k < 6; k++)
		{
			if (o->sources[k] == index || (k < 4 && o->detail_sources[k] == index))
				return TRUE;
		}
	}
	for (i = 0; i < build->shader_count; i++)
	{
		if (build->shaders[i].bitmap == index)
			return TRUE;
	}
	return FALSE;
}

/* (a native_stats bitmap read at the make) its means and alpha */
H3_ALIGN static void bitmap_stats_got(struct build *build, struct bitmap *b, unsigned char *p)
{
	float scale_mean = bitmap_scale_mean(build, b);
	unsigned char *made = NULL;
	unsigned long got = 0;

	bitmap_untile(b, p);
	bitmap_made(b, b->scale_source != NONE ? &scale_mean : NULL, TRUE, p, &got, &made);
	free(made);
}

H3_ALIGN static void stream_put_native(struct stream *s, long record, unsigned long size);

/* the level's native bitmaps put in the virtual file: each one's tag fields
as bitmap_made will make it, its range naming its record (the bitmap as it
was planned, before those fields were set). FALSE: out of memory, or one's
pixels not known (a stats read missing) */
H3_ALIGN static boolean native_bitmaps_place(struct build *build)
{
	long i, placed = 0, stats = 0;
	unsigned long bytes = 0;

	for (i = 0; i < build->bitmap_count; i++)
	{
		struct bitmap *b = &build->bitmaps[i];
		struct bitmap source;
		struct native_bitmap *n;

		if (!b->native)
			continue;
		source = *b;
		if (!bitmap_shape(b))
		{
			platform_log("h3 level: native bitmap %s: its format not known (no stats read)", b->path);
			return FALSE;
		}
		/* (a part being made: its own records, put after the level's as it
		is published - part_publish) */
		if (make_part.active)
		{
			if (make_part.record_count >= make_part.record_capacity)
			{
				long capacity = make_part.record_capacity ? 2 * make_part.record_capacity : 256;
				struct native_bitmap *grown = realloc(make_part.records, (size_t)capacity * sizeof(*grown));

				if (!grown)
					return FALSE;
				make_part.records = grown;
				make_part.record_capacity = capacity;
			}
			n = &make_part.records[make_part.record_count];
			memset(n, 0, sizeof(*n));
			n->source = source;
			n->scaled = source.scale_source != NONE;
			n->scale_mean = n->scaled ? bitmap_scale_mean(build, &source) : 0.0f;
			n->size = b->file_size;
			n->width = b->width;
			n->height = b->height;
			n->format = b->format;
			n->mipmaps = b->mipmaps;
			stream_pad(build->stream, 0x80);
			b->file_offset = stream_offset(build->stream);
			stream_put_native(build->stream, make_part.record_count, b->file_size);
			b->native_record = make_part.record_count;
			make_part.record_count++;
			b->written = TRUE;
			placed++;
			stats += b->native_stats;
			bytes += b->file_size;
			continue;
		}
		if (native.count >= native.capacity)
		{
			long capacity = native.capacity ? 2 * native.capacity : 256;
			struct native_bitmap *grown = realloc(native.records, (size_t)capacity * sizeof(*grown));

			if (!grown)
				return FALSE;
			native.records = grown;
			native.capacity = capacity;
		}
		n = &native.records[native.count];
		memset(n, 0, sizeof(*n));
		n->source = source;
		n->scaled = source.scale_source != NONE;
		n->scale_mean = n->scaled ? bitmap_scale_mean(build, &source) : 0.0f;
		n->size = b->file_size;
		n->width = b->width;
		n->height = b->height;
		n->format = b->format;
		n->mipmaps = b->mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		stream_put_native(build->stream, native.count, b->file_size);
		b->native_record = native.count;
		native.count++;
		b->written = TRUE;
		placed++;
		stats += b->native_stats;
		bytes += b->file_size;
	}
	build->result->native_bitmaps = placed;
	build->result->native_bitmap_bytes = (long)bytes;
	platform_log("h3 level: native bitmaps: %ld of %ld read from the map where they are used (%lu KB, none of it kept); %ld of them "
		"read at the make for their means and alpha alone", placed, build->bitmap_count, bytes / 1024, stats);
	return TRUE;
}

H3_ALIGN static unsigned long native_kept_budget(void)
{
	if (!native_kept.budget_known)
	{
		char const *setting = getenv("HALO_H3_NATIVE_KEEP_MB");
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
		long mb = setting ? atol(setting) : 0;
#else
		long mb = setting ? atol(setting) : 192;
#endif

		native_kept.budget = mb > 0 ? (unsigned long)mb << 20 : 0;
		native_kept.budget_known = TRUE;
	}
	return native_kept.budget;
}

/* (under native_workers.lock) whether a record's made bytes are kept */
H3_ALIGN static boolean native_kept_has(long record)
{
	return native_kept.entries && record >= 0 && record < native_kept.count && native_kept.entries[record].bytes;
}

/* (under native_workers.lock) a record's made bytes from start into out,
if kept: TRUE so */
H3_ALIGN static boolean native_kept_copy(long record, unsigned long start, unsigned long size, unsigned char *out)
{
	struct native_kept_entry *e;
	unsigned long k;

	if (!native_kept_has(record))
		return FALSE;
	e = &native_kept.entries[record];
	for (k = 0; k < size; k++)
		out[k] = start + k < e->size ? e->bytes[start + k] : 0;
	e->used = ++native_kept.serial;
	native_kept.hits++;
	return TRUE;
}

/* (under native_workers.lock) a record's made bytes kept (a copy), the
least recently read let go until they fit the budget */
H3_ALIGN static void native_kept_add(long record, unsigned char const *bytes, unsigned long size)
{
	unsigned long budget = native_kept_budget();
	unsigned char *copy;

	if (!budget || size > budget / 4 || record < 0 || record >= native.count || native_kept_has(record))
		return;
	if (!native_kept.entries)
	{
		native_kept.entries = calloc((size_t)native.count, sizeof(*native_kept.entries));
		if (!native_kept.entries)
			return;
		native_kept.count = native.count;
	}
	/* (records published since - a mission's parts, h3_level_parts.inc) */
	if (record >= native_kept.count)
	{
		struct native_kept_entry *grown = realloc(native_kept.entries, (size_t)native.count * sizeof(*grown));

		if (!grown)
			return;
		memset(grown + native_kept.count, 0, (size_t)(native.count - native_kept.count) * sizeof(*grown));
		native_kept.entries = grown;
		native_kept.count = native.count;
	}
	while (native_kept.bytes + size > budget)
	{
		long i, oldest = NONE;

		for (i = 0; i < native_kept.count; i++)
		{
			if (native_kept.entries[i].bytes && (oldest == NONE || native_kept.entries[i].used < native_kept.entries[oldest].used))
				oldest = i;
		}
		if (oldest == NONE)
			return;
		free(native_kept.entries[oldest].bytes);
		native_kept.bytes -= native_kept.entries[oldest].size;
		native_kept.entries[oldest].bytes = NULL;
		native_kept.entries[oldest].size = 0;
		native_kept.kept_count--;
		native_kept.let_go++;
	}
	copy = malloc(size);
	if (!copy)
		return;
	memcpy(copy, bytes, size);
	native_kept.entries[record].bytes = copy;
	native_kept.entries[record].size = size;
	native_kept.entries[record].used = ++native_kept.serial;
	native_kept.bytes += size;
	native_kept.kept_count++;
}

/* (with the virtual file) every kept byte let go */
H3_ALIGN static void native_kept_free(void)
{
	long i;

	if (native_kept.hits || native_kept.kept_count)
		platform_log("h3 level: native bitmaps: %ld reads served from %ld kept (%lu KB, %ld let go for the budget's %lu MB)",
			native_kept.hits, native_kept.kept_count, native_kept.bytes / 1024, native_kept.let_go, native_kept.budget >> 20);
	for (i = 0; native_kept.entries && i < native_kept.count; i++)
		free(native_kept.entries[i].bytes);
	free(native_kept.entries);
	memset(&native_kept, 0, sizeof(native_kept));
}

/* (the cache file thread) size bytes from start of a native bitmap's
pixels into out: read from the map's page, made by bitmap_made */
H3_ALIGN static boolean native_bitmap_read(long record, unsigned long start, unsigned long size, unsigned char *out)
{
	struct native_bitmap const *n;
	struct bitmap b;
	unsigned char *source, *made = NULL, *bytes = NULL;
	unsigned long got = 0, k;
	unsigned long long began = vita_host_time_us(), took;
	boolean ok;

	if (record < 0 || record >= native.count || !native.cache)
	{
		memset(out, 0, size);
		return FALSE;
	}
	n = &native.records[record];
	b = n->source;
	/* (its bytes kept from an earlier read: copied, nothing made) */
	pthread_mutex_lock(&native_workers.lock);
	if (native_kept_copy(record, start, size, out))
	{
		pthread_mutex_unlock(&native_workers.lock);
		return TRUE;
	}
	pthread_mutex_unlock(&native_workers.lock);
	source = malloc(b.size + 1);
	/* (the map's reads one at a time - the cache and its access points are
	one reader's -, the making beside the other workers') */
	pthread_mutex_lock(&native_workers.read_lock);
	ok = source && h3_cache_page_range_read(native.cache, b.page, b.offset, b.size, source);
	pthread_mutex_unlock(&native_workers.read_lock);
	if (ok)
		bytes = bitmap_made(&b, n->scaled ? &n->scale_mean : NULL, FALSE, source, &got, &made);
	if (!ok || !bytes)
	{
		pthread_mutex_lock(&native_workers.lock);
		native.failures++;
		pthread_mutex_unlock(&native_workers.lock);
		if (native.failures <= 8)
			platform_log("h3 level: native bitmap %s: its pixels could not be read from the map", b.path);
		memset(out, 0, size);
		free(source);
		free(made);
		return FALSE;
	}
	if (got != n->size || b.format != n->format || b.width != n->width || b.height != n->height || b.mipmaps != n->mipmaps)
	{
		pthread_mutex_lock(&native_workers.lock);
		native.mismatches++;
		pthread_mutex_unlock(&native_workers.lock);
		if (native.mismatches <= 8)
			platform_log("h3 level: native bitmap %s: made %lu bytes %ux%u format %d, %d levels; its tag says %lu bytes %ux%u format %d, %d levels",
				b.path, got, b.width, b.height, (int)b.format, (int)b.mipmaps, n->size, n->width, n->height, (int)n->format, (int)n->mipmaps);
	}
	for (k = 0; k < size; k++)
		out[k] = start + k < got ? bytes[start + k] : 0;
	pthread_mutex_lock(&native_workers.lock);
	native_kept_add(record, bytes, got);
	pthread_mutex_unlock(&native_workers.lock);
	free(source);
	free(made);
	took = vita_host_time_us() - began;
	pthread_mutex_lock(&native_workers.lock);
	native.reads++;
	native.read_us += took;
	if (took > native.most_us)
		native.most_us = took;
	native.read_bytes += got;
	if (native.reads == 16 || native.reads == 64 || native.reads == 256 || !(native.reads & 1023))
	{
		platform_log("h3 level: native bitmaps: %ld reads where they were used in %.0f ms (the longest %.1f ms), %llu KB made; the map's "
			"pages %llu KB inflated, %lu KB of access points; %ld failed, %ld not as their tags said", native.reads, native.read_us / 1e3,
			native.most_us / 1e3, native.read_bytes / 1024, h3_cache_access_inflated(native.cache) / 1024,
			h3_cache_access_bytes(native.cache) / 1024, native.failures, native.mismatches);
	}
	pthread_mutex_unlock(&native_workers.lock);
	if (getenv("HALO_H3_NATIVE_LOG"))
		platform_log("h3 level: native bitmap read: %s, %lu bytes in %.1f ms", b.path, got, took / 1e3);
	return TRUE;
}

void cache_file_request_finish(void *completion_flag, int ok);

H3_ALIGN static void *native_worker(void *unused)
{
	(void)unused;
	for (;;)
	{
		struct native_job *job;
		boolean ok;

		pthread_mutex_lock(&native_workers.lock);
		while (!native_workers.head)
			pthread_cond_wait(&native_workers.wake, &native_workers.lock);
		job = native_workers.head;
		native_workers.head = job->next;
		if (!native_workers.head)
			native_workers.tail = NULL;
		native_workers.queued--;
		native_workers.running++;
		pthread_mutex_unlock(&native_workers.lock);
		if (getenv("HALO_H3_NATIVE_LOG"))
			platform_log("h3 level: native worker: record %ld, %lu bytes from %lu", job->record, job->size, job->start);
		ok = native_bitmap_read(job->record, job->start, job->size, job->out);
		if (job->zeros)
			memset(job->out + job->size, 0, job->zeros);
		cache_file_request_finish(job->completion, ok);
		free(job);
		pthread_mutex_lock(&native_workers.lock);
		native_workers.running--;
		if (!native_workers.running && !native_workers.head)
			pthread_cond_broadcast(&native_workers.idle);
		pthread_mutex_unlock(&native_workers.lock);
	}
	return NULL;
}

H3_ALIGN static int native_workers_wanted(void)
{
	char const *setting = getenv("HALO_H3_NATIVE_WORKERS");
	int count = setting ? atoi(setting) : 6;

	return count < 0 ? 0 : count > NATIVE_WORKERS_MAXIMUM ? NATIVE_WORKERS_MAXIMUM : count;
}

/* the workers started (once); FALSE: none */
H3_ALIGN static boolean native_workers_start(void)
{
	int i, wanted;

	if (native_workers.started)
		return native_workers.count > 0;
	native_workers.started = TRUE;
	wanted = native_workers_wanted();
	/* (the curve tables made before there are several makers; the bump
maker's lookup, made by its first maker, is the same whoever makes it) */
	curve_table(3);
	curve_table(5);
	for (i = 0; i < wanted; i++)
	{
		pthread_t thread;
		pthread_attr_t attributes;

		pthread_attr_init(&attributes);
		pthread_attr_setstacksize(&attributes, 1 << 20);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		if (pthread_create(&thread, &attributes, native_worker, NULL) == 0)
			native_workers.count++;
		pthread_attr_destroy(&attributes);
	}
	platform_log("h3 level: native bitmaps: %d workers make their reads", native_workers.count);
	return native_workers.count > 0;
}

/* (direct_ranges_free, the virtual file let go) the reads not begun failed,
those begun waited for */
H3_ALIGN static void native_workers_drain(void)
{
	struct native_job *job, *next;

	pthread_mutex_lock(&native_workers.lock);
	job = native_workers.head;
	native_workers.head = native_workers.tail = NULL;
	native_workers.queued = 0;
	for (; job; job = next)
	{
		next = job->next;
		cache_file_request_finish(job->completion, FALSE);
		free(job);
	}
	while (native_workers.running)
		pthread_cond_wait(&native_workers.idle, &native_workers.lock);
	pthread_mutex_unlock(&native_workers.lock);
}

/* the sky as Halo 3's atmosphere draws it at an elevation (radians): the
inscatter of its whole thickness, averaged around the compass, at the
level's exposure, as drawn (0..1) */
H3_ALIGN static void sky_atmosphere_color(struct build *build, float elevation, float c[3])
{
	double sum[3] = { 0.0, 0.0, 0.0 };
	int a, k;

	for (a = 0; a < 16; a++)
	{
		float azimuth = a * 3.1415926535f / 8.0f, scene[3], extinction[3], inscatter[3];
		float distance = build->atmosphere_sky.maximum_thickness > 0.0f ? build->atmosphere_sky.maximum_thickness : 65536.0f;

		scene[0] = build->view_point[0] + distance * cosf(elevation) * cosf(azimuth);
		scene[1] = build->view_point[1] + distance * cosf(elevation) * sinf(azimuth);
		scene[2] = build->view_point[2] + distance * sinf(elevation);
		atmosphere_scatter(&build->atmosphere_sky, build->view_point, scene, extinction, inscatter);
		for (k = 0; k < 3; k++)
			sum[k] += inscatter[k] + extinction[k] * build->sky_dome_albedo[k];
	}
	for (k = 0; k < 3; k++)
	{
		float v = sqrtf((float)(sum[k] / 16.0) * sky_exposure_of(build));

		c[k] = v > 1.0f ? 1.0f : v;
	}
}

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
/* (h3/pc-acc, the desktop) the level's atmosphere (its first setting, the
one Halo 3 draws the level's surfaces through - atmosphere.fx's
compute_scattering, atmosphere_scatter) as this engine's sky's outdoor fog,
the one a CE sky gives every cluster that shows it: a linear ramp of
density from start to opaque distance up to a most, toward one colour
(render_sky.c / the rasterizer's per-vertex fog). Halo 3's
scene * extinction + inscatter seen level from the level's middle, around
the compass: the fog's share 1 - extinction (its rgb's mean), the colour
the inscatter over that share - Halo 3's sun-lit haze - at the level's
exposure, as drawn (sky_atmosphere_color's rule); the most the share at the
setting's maximum thickness (at most 1), the ramp through the share's half
way point (twice its distance: the ramp's half there too). Under Halo 3's
height falloff the fog of a level view is its view height's: the view
point's. fog: colour, most, start, opaque distance. FALSE: no atmosphere,
or HALO_H3_FOG=0 (the level unfogged, as before h3/pc-acc) */
H3_ALIGN static boolean atmosphere_fog(struct build *build, float fog[6])
{
	struct atmosphere const *a = &build->atmosphere_level;
	float far_distance = a->maximum_thickness > 1.0f ? a->maximum_thickness : 2048.0f;
	float most = 0.0f, half = 0.0f, colour[3] = { 0.0f, 0.0f, 0.0f };
	double inscatter_sum[3] = { 0.0, 0.0, 0.0 }, share_sum = 0.0;
	char const *env = getenv("HALO_H3_FOG");
	int step, k;

	if (!a->on || (env && atoi(env) == 0))
		return FALSE;
	/* (the share at a distance, around the compass; the colour from the
	far distance's light) */
	for (step = 0; step <= 64; step++)
	{
		float distance = far_distance * (float)step / 64.0f;
		double share = 0.0;
		int azimuth;

		for (azimuth = 0; azimuth < 16; azimuth++)
		{
			float angle = azimuth * 3.1415926535f / 8.0f, scene[3], extinction[3], inscatter[3];

			scene[0] = build->view_point[0] + distance * cosf(angle);
			scene[1] = build->view_point[1] + distance * sinf(angle);
			scene[2] = build->view_point[2];
			atmosphere_scatter(a, build->view_point, scene, extinction, inscatter);
			share += (3.0 - extinction[0] - extinction[1] - extinction[2]) / 3.0 / 16.0;
			if (step == 64)
			{
				for (k = 0; k < 3; k++)
					inscatter_sum[k] += inscatter[k] / 16.0;
				share_sum += (3.0 - extinction[0] - extinction[1] - extinction[2]) / 3.0 / 16.0;
			}
		}
		if (step == 64)
			most = (float)share;
	}
	if (most <= 0.001f || share_sum <= 0.0)
		return FALSE;
	if (most > 1.0f)
		most = 1.0f;
	/* (the half way point: the distance whose share is half the most,
	halved down to a hundredth of a unit - the share grows with distance) */
	{
		float low = 0.0f, high = far_distance;
		int round;

		for (round = 0; round < 40 && high - low > 0.01f; round++)
		{
			float distance = 0.5f * (low + high), scene[3], extinction[3], inscatter[3];

			scene[0] = build->view_point[0] + distance;
			scene[1] = build->view_point[1];
			scene[2] = build->view_point[2];
			atmosphere_scatter(a, build->view_point, scene, extinction, inscatter);
			if ((3.0f - extinction[0] - extinction[1] - extinction[2]) / 3.0f >= 0.5f * most)
				high = distance;
			else
				low = distance;
		}
		half = high;
	}
	if (half <= 0.0f)
		half = far_distance * 0.5f;
	for (k = 0; k < 3; k++)
	{
		float v = sqrtf((float)(inscatter_sum[k] / share_sum) * (build->exposure > 0.0f ? build->exposure : 1.0f));

		colour[k] = v > 1.0f ? 1.0f : v;
	}
	fog[0] = colour[0];
	fog[1] = colour[1];
	fog[2] = colour[2];
	fog[3] = most * env_float("HALO_H3_FOG_DENSITY", 1.0f);
	if (fog[3] > 1.0f)
		fog[3] = 1.0f;
	/* (Halo 3's distance bias: a negative one leaves the first units clear -
	the ramp starts there) */
	fog[4] = a->distance_bias < 0.0f ? -a->distance_bias : 0.0f;
	if (fog[4] > half)
		fog[4] = 0.0f;
	fog[5] = fog[4] + 2.0f * (half - fog[4]) * env_float("HALO_H3_FOG_DISTANCE", 1.0f);
	platform_log("h3 level: fog from the atmosphere %s: colour %.3f %.3f %.3f, most %.2f, %.1f to %.1f (share half at %.1f; sea level %.1f, bias %.1f, thickness %.1f, the view at %.1f %.1f %.1f)",
		a->name, fog[0], fog[1], fog[2], fog[3], fog[4], fog[5], half, a->sea_level, a->distance_bias, a->maximum_thickness, build->view_point[0], build->view_point[1], build->view_point[2]);
	return TRUE;
}

/* (h3/pc-acc, the desktop) whether Halo 3 draws the level's sky as its
atmosphere's inscatter alone: the sky setting's extinction to the sky
model's vertices (sky_add: Halo 3 scatters to each sky vertex, as the
haze of the sky's maps does here), their mean, under HALO_H3_FOG_SKY_LEFT
(0.3) - Guardian's forest haze - its sky model's colours hardly show; this
engine's sky then draws no model, and the frame's clear colour, the fog's
(rasterizer_xbox.c), stands in for the inscatter. HALO_H3_FOG_SKY=0: the
model drawn as before */
H3_ALIGN static boolean atmosphere_sky_hidden(struct build *build)
{
	char const *env = getenv("HALO_H3_FOG_SKY");
	float mean;

	if (!build->atmosphere_sky.on || build->sky_extinction_count <= 0 || (env && atoi(env) == 0))
		return FALSE;
	mean = (float)(build->sky_extinction_sum / build->sky_extinction_count);
	platform_log("h3 level: the sky model's vertices keep %.3f of their colour through the sky's atmosphere (%ld vertices)", mean,
		build->sky_extinction_count);
	return mean < env_float("HALO_H3_FOG_SKY_LEFT", 0.3f);
}
#endif

/* the sky's maps held for their haze (bitmap_got) written: each texel's
light (its drawn colour squared) times its sky vertices' mean extinction
plus their mean inscatter at the level's exposure - Halo 3's
(colour * extinction + inscatter) * exposure, the sky drawn as bright as its
maps (its light times the exposure 1) - then the made sky's maps (their
colours the atmosphere's: sky_atmosphere_color) */
/* a sky map's value (0..1, drawn) as a byte, dithered by a triangular half
step (a hash of the texel): the sky's smooth gradients - its dome, haze and
clouds - held 8 bits, and the frame moves them from the sky's exposure to
its own; their steps showed as bands. HALO_H3_SKY_DITHER=0: rounded */
H3_ALIGN static unsigned char sky_byte(float v, unsigned long texel, int channel)
{
	static int dither = -1;
	float noise = 0.0f;

	if (dither < 0)
		dither = env_float("HALO_H3_SKY_DITHER", 1.0f) != 0.0f;
	if (dither)
	{
		unsigned long h = (unsigned long)(texel * 2654435761UL) ^ ((unsigned long)channel * 40503UL);

		h ^= h >> 15;
		h *= 2246822519UL;
		h ^= h >> 13;
		noise = ((h & 0xFFFF) + ((h >> 16) & 0xFFFF)) / 65535.0f - 1.0f;
	}
	v = v * 255.0f + 0.5f + 0.5f * noise;
	return (unsigned char)(v > 255.0f ? 255.0f : v < 0.0f ? 0.0f : v);
}

H3_ALIGN static void sky_haze_write(struct build *build)
{
	long i;

	for (i = 0; i < build->bitmap_count; i++)
	{
		struct bitmap *b = &build->bitmaps[i];
		unsigned char *made = NULL;
		unsigned long made_size, n, j;
		unsigned short format, mipmaps;
		float extinction[3] = { 1.0f, 1.0f, 1.0f }, inscatter[3] = { 0.0f, 0.0f, 0.0f }, lit[3];
		int k;

		if (b->generated)
		{
			bitmap_generated_write(build, b);
			continue;
		}
		if (!b->hazed || !b->held_rgba)
			continue;
		if (b->haze_sum[6] > 0.0)
		{
			for (k = 0; k < 3; k++)
			{
				extinction[k] = (float)(b->haze_sum[k] / b->haze_sum[6]);
				inscatter[k] = (float)(b->haze_sum[3 + k] / b->haze_sum[6]) * sky_exposure_of(build);
			}
		}
		/* (an opaque layer of a level with a fake lightmap - the main menu's
		desert mountains, no vertex colours -: lit by that lightmap's one
		light, as an object is by its lightprobe, rather than by 1 (a
		STAND-IN: what lights Halo 3's uncoloured sky layers is not read).
		HALO_H3_SKY_FAKE_LIGHT=0: as before) */
		for (k = 0; k < 3; k++)
			lit[k] = build->fake_light_count > 0 && env_float("HALO_H3_SKY_FAKE_LIGHT", 1.0f) != 0.0f ?
				(float)(build->fake_light_sum[k] / build->fake_light_count) * menu_sun_of(build) / menu_self_illum_of(build) : 1.0f;
		/* (the main menu's plain - desert_mountains, the sky model's ground out to the horizon: through
		the atmosphere's extinction with next to no inscatter it came out half as bright as the sky
		over it (12 18 35 under the menu's filter against a sky of 23 31 56), a dark sea; the 360's
		captures show the plain as bright as the sky or brighter (27 41 73 under 19 30 58). Its
		light times HALO_H3_MENU_PLAIN_LIGHT (3; 1: as before) - a STAND-IN for the haze's light
		over that distance) */
		if (build->menu_level && !b->tint_key && !b->cloud && !b->sky_illum && !b->sky_lit)
			for (k = 0; k < 3; k++)
				lit[k] *= env_float("HALO_H3_MENU_PLAIN_LIGHT", 1.0f);
		platform_log("h3 level: sky haze %s: extinction %.2f %.2f %.2f, inscatter %.2f %.2f %.2f (%.0f vertices%s)", b->path, extinction[0],
			extinction[1], extinction[2], inscatter[0], inscatter[1], inscatter[2], b->haze_sum[6],
			b->cloud ? b->haze_coloured ? ", a cloud by its vertices' colours" : ", a cloud brightened" : "");
		n = (unsigned long)b->made_width * b->made_height;
		if (b->flash > 0 && b->flash <= h3_menu_flash_count)
		{
			/* (the main menu's flashing explosion: the make's map stays black - an added layer takes
			no inscatter -, its light through the atmosphere kept for when it is made again) */
			for (k = 0; k < 3; k++)
				h3_menu_flashes[b->flash - 1].extinction[k] = extinction[k];
		}
		else if (b->sky_illum)
		{
			/* (ODST: a self-illuminated sky layer - its light through the sky's
			atmosphere at the sky's exposure; an added layer takes no inscatter) */
			float exposure = sky_exposure_of(build);

			for (j = 0; j < n; j++)
			{
				for (k = 0; k < 3; k++)
				{
					float light = b->held_rgba[4 * j + k] / 255.0f;
					float v = light * light * b->illum_gain * extinction[k] * exposure;

					if (!b->sky_illum_added)
						v += inscatter[k];
					v = sqrtf(v);
					b->held_rgba[4 * j + k] = sky_byte(v, j, k);
				}
			}
		}
		else if (b->sky_lit)
		{
			float exposure = sky_exposure_of(build);

			for (j = 0; j < n; j++)
			{
				for (k = 0; k < 3; k++)
				{
					float light = b->held_rgba[4 * j + k] / 255.0f;
					float sun = build->atmosphere_sky.on ? build->atmosphere_sky.sun_intensity[k] : 1.0f;
					/* (what lights the sky's layers when the sun is out is not in any
					tag read: a floor, HALO_ODST_SKY_AMBIENT - a STAND-IN fitted to
					Mombasa Streets' cloud deck in ODST's own game) */
					float floor = env_float("HALO_ODST_SKY_AMBIENT", 0.03f);
					float v = light * light * (sun < floor ? floor : sun > 1.0f ? 1.0f : sun) * extinction[k] * exposure + inscatter[k];

					v = sqrtf(v);
					b->held_rgba[4 * j + k] = sky_byte(v, j, k);
				}
			}
		}
		else if (b->cloud && !(b->haze_coloured && b->haze_sum[6] > 0.0))
		{
			/* (a cloud whose vertices have no colours: brightened, as before) */
			float factor = env_float("HALO_H3_CLOUD_BRIGHTNESS", 2.2f);

			for (j = 0; j < n; j++)
			{
				for (k = 0; k < 3; k++)
				{
					float v = b->white ? 235.0f : b->held_rgba[4 * j + k] * (b->additive ? b->held_rgba[4 * j + 3] / 255.0f *
						env_float("HALO_H3_CLOUD_ADDITIVE", 0.3f) : factor);

					/* (ODST: a cloud is lit by its sky's sun - none at night: Mombasa
					Streets' cloud deck was drawn as a bright grey storm. The
					brightening times the sky atmosphere's sun color, at most 1.
					HALO_ODST_CLOUD_SUN=0: as before) */
					if (h3_odst && build->atmosphere_sky.on && env_float("HALO_ODST_CLOUD_SUN", 1.0f) != 0.0f)
					{
						float sun = build->atmosphere_sky.sun_intensity[k];

						v *= sqrtf(sun < 0.0f ? 0.0f : sun > 1.0f ? 1.0f : sun);
					}

					b->held_rgba[4 * j + k] = (unsigned char)(v > 255.0f ? 255.0f : v);
				}
			}
		}
		else if (b->cloud)
		{
			/* (Halo 3's: (its albedo times its vertices' colour times the
			extinction, plus the inscatter) times the exposure; an added cloud
			takes no inscatter, its colour by its alpha; a mask's albedo white) */
			float exposure = sky_exposure_of(build);
			long filled = 0, cells = 0;

			/* (its light cell by cell, haze_grid: the cells no triangle covers took
			their neighbours' (passes), the rest the layer's mean; each texel its
			cells' bilinear mix) */
			if (b->haze_grid)
			{
				float *grid = b->haze_grid, *next = malloc(sizeof(float) * HAZE_GRID * HAZE_GRID * 7);
				long pass, c, x, y;

				for (c = 0; c < HAZE_GRID * HAZE_GRID; c++)
				{
					if (grid[7 * c + 6] > 0.0f)
					{
						for (k = 0; k < 6; k++)
							grid[7 * c + k] /= grid[7 * c + 6];
						grid[7 * c + 6] = 1.0f;
						cells++;
					}
				}
				for (pass = 0; next && pass < 8; pass++)
				{
					memcpy(next, grid, sizeof(float) * HAZE_GRID * HAZE_GRID * 7);
					for (y = 0; y < HAZE_GRID; y++)
						for (x = 0; x < HAZE_GRID; x++)
						{
							float sum[6] = { 0, 0, 0, 0, 0, 0 }, w = 0.0f;
							long dx, dy;

							if (grid[7 * (y * HAZE_GRID + x) + 6] > 0.0f)
								continue;
							for (dy = -1; dy <= 1; dy++)
								for (dx = -1; dx <= 1; dx++)
								{
									float const *o = grid + 7 * (((y + dy + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (x + dx + HAZE_GRID) % HAZE_GRID);

									if (o[6] > 0.0f)
									{
										for (k = 0; k < 6; k++)
											sum[k] += o[k];
										w += 1.0f;
									}
								}
							if (w > 0.0f)
							{
								for (k = 0; k < 6; k++)
									next[7 * (y * HAZE_GRID + x) + k] = sum[k] / w;
								next[7 * (y * HAZE_GRID + x) + 6] = 1.0f;
							}
						}
					memcpy(grid, next, sizeof(float) * HAZE_GRID * HAZE_GRID * 7);
				}
				free(next);
				for (c = 0; c < HAZE_GRID * HAZE_GRID; c++)
				{
					if (grid[7 * c + 6] <= 0.0f)
					{
						for (k = 0; k < 3; k++)
						{
							grid[7 * c + k] = extinction[k];
							grid[7 * c + 3 + k] = inscatter[k] / (exposure > 0.0f ? exposure : 1.0f);
						}
					}
					else
						filled++;
				}
				platform_log("h3 level: %s: its light by its map's cells (%ld of %d covered, %ld filled)", b->path, cells,
					HAZE_GRID * HAZE_GRID, filled);
			}
			for (j = 0; j < n; j++)
			{
				float cell_extinction[3], cell_inscatter[3];

				if (b->haze_grid)
				{
					float gx = ((float)(j % b->made_width) + 0.5f) * HAZE_GRID / b->made_width - 0.5f;
					float gy = ((float)(j / b->made_width) + 0.5f) * HAZE_GRID / b->made_height - 0.5f;
					long ix = (long)floorf(gx), iy = (long)floorf(gy);
					float fx = gx - ix, fy = gy - iy;
					float const *c00 = b->haze_grid + 7 * (((iy + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (ix + HAZE_GRID) % HAZE_GRID);
					float const *c10 = b->haze_grid + 7 * (((iy + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (ix + 1 + HAZE_GRID) % HAZE_GRID);
					float const *c01 = b->haze_grid + 7 * (((iy + 1 + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (ix + HAZE_GRID) % HAZE_GRID);
					float const *c11 = b->haze_grid + 7 * (((iy + 1 + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (ix + 1 + HAZE_GRID) % HAZE_GRID);

					for (k = 0; k < 3; k++)
					{
						cell_extinction[k] = (c00[k] * (1 - fx) + c10[k] * fx) * (1 - fy) + (c01[k] * (1 - fx) + c11[k] * fx) * fy;
						cell_inscatter[k] = ((c00[3 + k] * (1 - fx) + c10[3 + k] * fx) * (1 - fy) + (c01[3 + k] * (1 - fx) + c11[3 + k] * fx) * fy) *
							exposure;
					}
				}
				else
				{
					memcpy(cell_extinction, extinction, sizeof(cell_extinction));
					memcpy(cell_inscatter, inscatter, sizeof(cell_inscatter));
				}
				for (k = 0; k < 3; k++)
				{
					float light = b->white ? 1.0f : b->held_rgba[4 * j + k] / 255.0f;
					float v = light * light * cell_extinction[k] * exposure;

					/* (tests: the main menu's smoke over the tether's wreck, smoke_a, times
					HALO_H3_MENU_SMOKE_LIGHT - 1, as it is: the pale bank the camera passes is the
					horizon's cloud wrap, and the captures' own clouds are that bright over their sky) */
					if (build->menu_level && strstr(b->path, "smoke_a"))
						v *= env_float("HALO_H3_MENU_SMOKE_LIGHT", 1.0f);

					if (b->additive)
						v *= b->held_rgba[4 * j + 3] / 255.0f;
					else
						v += cell_inscatter[k];
					v = sqrtf(v);
					b->held_rgba[4 * j + k] = sky_byte(v, j, k);
				}
			}
		}
		else if (b->haze_cells)
		{
			/* (round 12: its haze cell by cell, haze_cells: the cells no triangle covers take their
			neighbours', the rest the map's mean; each texel its cells' bilinear mix) */
			float *grid = b->haze_cells, *next = malloc(sizeof(float) * TEXEL_GRID * TEXEL_GRID * 7);
			/* (the haze and the ground's light are not self-illumination: at the exposure the frame is told the sky's
			maps are made at, without the menu's self-illumination scale - sky_exposure_told. The one-mean rule
			below drew the terrain at its light over that scale with no exposure at all: 6.7 times the level's
			ground of the same albedo, a white bank under the cliff once the plane of haze was off it) */
			float exposure = sky_exposure_of(build), told = sky_exposure_told(build), ground[3];
			long pass, c, x, y, cells = 0;

			for (k = 0; k < 3; k++)
				ground[k] = (build->fake_light_count > 0 ? (float)(build->fake_light_sum[k] / build->fake_light_count) : 1.0f) *
					env_float("HALO_H3_MENU_TERRAIN_LIGHT", 1.0f);

			for (c = 0; c < TEXEL_GRID * TEXEL_GRID; c++)
			{
				if (grid[7 * c + 6] > 0.0f)
				{
					for (k = 0; k < 6; k++)
						grid[7 * c + k] /= grid[7 * c + 6];
					grid[7 * c + 6] = 1.0f;
					cells++;
				}
			}
			for (pass = 0; next && pass < 8; pass++)
			{
				memcpy(next, grid, sizeof(float) * TEXEL_GRID * TEXEL_GRID * 7);
				for (y = 0; y < TEXEL_GRID; y++)
					for (x = 0; x < TEXEL_GRID; x++)
					{
						float sum[6] = { 0, 0, 0, 0, 0, 0 }, w = 0.0f;
						long dx, dy;

						if (grid[7 * (y * TEXEL_GRID + x) + 6] > 0.0f)
							continue;
						for (dy = -1; dy <= 1; dy++)
							for (dx = -1; dx <= 1; dx++)
							{
								float const *o;

								if (y + dy < 0 || y + dy >= TEXEL_GRID || x + dx < 0 || x + dx >= TEXEL_GRID)
									continue;
								o = grid + 7 * ((y + dy) * TEXEL_GRID + x + dx);
								if (o[6] > 0.0f)
								{
									for (k = 0; k < 6; k++)
										sum[k] += o[k];
									w += 1.0f;
								}
							}
						if (w > 0.0f)
						{
							for (k = 0; k < 6; k++)
								next[7 * (y * TEXEL_GRID + x) + k] = sum[k] / w;
							next[7 * (y * TEXEL_GRID + x) + 6] = 1.0f;
						}
					}
				memcpy(grid, next, sizeof(float) * TEXEL_GRID * TEXEL_GRID * 7);
			}
			free(next);
			for (c = 0; c < TEXEL_GRID * TEXEL_GRID; c++)
			{
				if (grid[7 * c + 6] <= 0.0f)
				{
					for (k = 0; k < 3; k++)
					{
						grid[7 * c + k] = extinction[k];
						grid[7 * c + 3 + k] = inscatter[k] / (exposure > 0.0f ? exposure : 1.0f);
					}
				}
			}
			platform_log("h3 level: %s: its haze by its map's cells (%ld of %d covered)", b->path, cells, TEXEL_GRID * TEXEL_GRID);
			for (j = 0; j < n; j++)
			{
				float gx = ((float)(j % b->made_width) + 0.5f) * TEXEL_GRID / b->made_width - 0.5f;
				float gy = ((float)(j / b->made_width) + 0.5f) * TEXEL_GRID / b->made_height - 0.5f;
				long ix = (long)floorf(gx), iy = (long)floorf(gy);
				float fx = gx - ix, fy = gy - iy;
				long x0 = ix < 0 ? 0 : ix, x1 = ix + 1 >= TEXEL_GRID ? TEXEL_GRID - 1 : ix + 1;
				long y0 = iy < 0 ? 0 : iy, y1 = iy + 1 >= TEXEL_GRID ? TEXEL_GRID - 1 : iy + 1;
				float const *c00 = grid + 7 * (y0 * TEXEL_GRID + x0), *c10 = grid + 7 * (y0 * TEXEL_GRID + x1);
				float const *c01 = grid + 7 * (y1 * TEXEL_GRID + x0), *c11 = grid + 7 * (y1 * TEXEL_GRID + x1);

				for (k = 0; k < 3; k++)
				{
					float cell_extinction = (c00[k] * (1 - fx) + c10[k] * fx) * (1 - fy) + (c01[k] * (1 - fx) + c11[k] * fx) * fy;
					float cell_inscatter = ((c00[3 + k] * (1 - fx) + c10[3 + k] * fx) * (1 - fy) + (c01[3 + k] * (1 - fx) + c11[3 + k] * fx) * fy) *
						told;
					float light = b->held_rgba[4 * j + k] / 255.0f;
					float v = light * light * cell_extinction;

					/* (an added layer - the lava round the Ark - takes no inscatter; a map made in the menu's light
					already (the skyline's, its tint) is at the sky's exposure; the terrain's is lit as the level's
					ground is, the fake lightmap's light, at the exposure the frame is told) */
					/* (the skyline's haze is the terrain's it stands on. HALO_H3_MENU_SKYLINE_SKY_HAZE=1: at the
					sky's exposure with the menu's self-illumination scale, as the dome behind it is made - a
					dark bar under the city against the terrain's haze) */
					if (!b->haze_added)
						v = v * (b->tint_key ? 1.0f : ground[k] * told) +
							cell_inscatter * (b->tint_key ? 1.0f + (exposure / told - 1.0f) * env_float("HALO_H3_MENU_SKYLINE_SKY_HAZE", 0.0f) : 1.0f);
					v = sqrtf(v);

					b->held_rgba[4 * j + k] = sky_byte(v, j, k);
				}
			}
		}
		else for (j = 0; j < n; j++)
		{
			for (k = 0; k < 3; k++)
			{
				float light = b->held_rgba[4 * j + k] / 255.0f;
				float v = sqrtf(light * light * extinction[k] * lit[k] + inscatter[k]);

				b->held_rgba[4 * j + k] = sky_byte(v, j, k);
			}
		}
		/* (round 5) a broad sky layer's mean light - not a cloud, not added,
		on 1000 of the sky's vertices or more -, the brightest kept: the
		frame pass shows the sky's pixels no brighter than its ceiling
		(h3_frame.c) */
		if (!b->cloud && !b->additive && !b->sky_illum_added && b->haze_sum[6] >= 1000.0 && n > 0)
		{
			double sum = 0.0;
			float exposure = sky_exposure_of(build);

			for (j = 0; j < n; j++)
			{
				float r = b->held_rgba[4 * j] / 255.0f, g = b->held_rgba[4 * j + 1] / 255.0f, bl = b->held_rgba[4 * j + 2] / 255.0f;

				sum += 0.2126f * r * r + 0.7152f * g * g + 0.0722f * bl * bl;
			}
			sum /= (double)n * (exposure > 0.0f ? exposure : 1.0f);
			platform_log("h3 level: sky layer %s: mean light %.4f (%.0f vertices)", b->path, sum, b->haze_sum[6]);
			if ((float)sum > build->sky_light)
				build->sky_light = (float)sum;
		}
		if (image_encode_sky(build, b->held_rgba, b->made_width, b->made_height, &made, &made_size, &format, &mipmaps))
		{
			if (b->flash > 0 && b->flash <= h3_menu_flash_count)
				h3_menu_flashes[b->flash - 1].argb = format == 11;
			b->width = b->made_width;
			b->height = b->made_height;
			b->format = format;
			b->mipmaps = mipmaps;
			stream_pad(build->stream, 0x80);
			b->file_offset = stream_offset(build->stream);
			b->file_size = made_size;
			stream_put(build->stream, made, made_size);
			b->written = TRUE;
			build->result->bitmap_bytes += made_size;
		}
		free(made);
		free(b->held_rgba);
		b->held_rgba = NULL;
		free(b->haze_grid);
		b->haze_grid = NULL;
		free(b->haze_cells);
		b->haze_cells = NULL;
	}
}

/* a made bitmap (the sky's gradient: Halo 3's atmosphere's bright haze at
the horizon to a clear blue at the zenith - HALO_H3_SKY_ZENITH and
HALO_H3_SKY_HORIZON, "r g b" 0..1) encoded and written */
/* the made sky's colour at an elevation (radians; under the horizon its
haze), 0..1 */
H3_ALIGN static void sky_color(float elevation, float c[3])
{
	float zenith[3] = { 0.36f, 0.56f, 0.86f }, horizon[3] = { 0.84f, 0.88f, 0.92f }, below[3] = { 0.62f, 0.70f, 0.76f };
	float t = 0.8f - 0.8f * elevation / 1.5707963f;
	int k;

	if (getenv("HALO_H3_SKY_ZENITH"))
		sscanf(getenv("HALO_H3_SKY_ZENITH"), "%f %f %f", &zenith[0], &zenith[1], &zenith[2]);
	if (getenv("HALO_H3_SKY_HORIZON"))
		sscanf(getenv("HALO_H3_SKY_HORIZON"), "%f %f %f", &horizon[0], &horizon[1], &horizon[2]);
	if (t < 0.0f)
		t = 0.0f;
	if (t > 1.0f)
		t = 1.0f;
	for (k = 0; k < 3; k++)
	{
		if (t < 0.8f)
		{
			float a = t / 0.8f;

			c[k] = zenith[k] + (horizon[k] - zenith[k]) * a * a;
		}
		else
			c[k] = horizon[k] + (below[k] - horizon[k]) * (t - 0.8f) / 0.2f;
	}
}

/* the water's reflection: a cube of the made sky (6 faces of 64, D3D's
order +x -x +y -y +z -z, A8R8G8B8 swizzled - as h2_level.c's), the sky
seen in Zanzibar's water (its water_color_pure, 0.035 0.133 0.129, the
tint's direction) */
H3_ALIGN static void bitmap_cube_write(struct build *build, struct bitmap *b)
{
	enum { FACE = 64 };
	unsigned char *faces = malloc(6UL * FACE * FACE * 4), *linear = malloc((unsigned long)FACE * FACE * 4);
	int face;

	if (!faces || !linear)
	{
		free(faces);
		free(linear);
		return;
	}
	for (face = 0; face < 6; face++)
	{
		unsigned long x, y, m = FACE;

		for (y = 0; y < FACE; y++)
		{
			for (x = 0; x < FACE; x++)
			{
				float s = 2.0f * (x + 0.5f) / FACE - 1.0f, t = 2.0f * (y + 0.5f) / FACE - 1.0f;
				float d[3], length, c[3];
				static float const tint[3] = { 0.62f, 0.86f, 0.84f };
				int k;

				switch (face)
				{
				case 0: d[0] = 1.0f; d[1] = -t; d[2] = -s; break;
				case 1: d[0] = -1.0f; d[1] = -t; d[2] = s; break;
				case 2: d[0] = s; d[1] = 1.0f; d[2] = t; break;
				case 3: d[0] = s; d[1] = -1.0f; d[2] = -t; break;
				case 4: d[0] = s; d[1] = -t; d[2] = 1.0f; break;
				default: d[0] = -s; d[1] = -t; d[2] = -1.0f; break;
				}
				length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
				sky_color(asinf(d[2] / length), c);
				/* (B G R A: the sky's colour a third, the rest the sea's own -
				water_color_pure brought up to the sea's look in daylight) */
				{
					static float const sea[3] = { 0.06f, 0.24f, 0.30f };
					float share = env_float("HALO_H3_WATER_SKY_SHARE", 0.35f);

					for (k = 0; k < 3; k++)
						linear[4 * (y * FACE + x) + 2 - k] = (unsigned char)((sea[k] + (c[k] * tint[k] - sea[k]) * share) * 255.0f);
				}
				linear[4 * (y * FACE + x) + 3] = 255;
			}
		}
		for (y = 0; y < FACE; y++)
		{
			for (x = 0; x < FACE; x++)
				memcpy(faces + 4UL * FACE * FACE * face + 4 * ((x / m + (y / m) * (FACE / m)) * m * m + morton(x % m, y % m)),
					linear + 4 * (y * FACE + x), 4);
		}
	}
	b->format = 11;
	b->mipmaps = 0;
	b->width = b->height = FACE;
	stream_pad(build->stream, 0x80);
	b->file_offset = stream_offset(build->stream);
	b->file_size = 6UL * FACE * FACE * 4;
	stream_put(build->stream, faces, b->file_size);
	b->written = TRUE;
	build->result->bitmap_bytes += b->file_size;
	free(faces);
	free(linear);
}

/* a main menu lobby's light on its characters' armour, as this engine's model shader can draw
it: a reflection cube (kind 7 the custom games lobby's, 8 the campaign lobby's and the
appearance screen's). Halo 3 lights the armour by its material model - a diffuse term, an
analytical highlight of the lobby's light and the environment's light at grazing angles
(cook_torrance.fx's fresnel) -; this engine's opaque model shader has the diffuse term and a
reflection cube with a fresnel between its "perpendicular" and "parallel" brightness. So the
cube holds, towards where the lobby's light comes from (the scenario's light placement: read,
menu_lights_read), a highlight's lobe - the light's reflection in a rough surface -, and all
round the storm sky's dim light, brighter overhead: the armour's edges take it at grazing
angles (the rim). Values (STAND-INS for the material's own specular coefficients, which are not
read): the lobe HALO_H3_MENU_SPECULAR (1.7) wide HALO_H3_MENU_SPECULAR_POWER (12), the sky's
HALO_H3_MENU_RIM_SKY (0.2). */
struct menu_light
{
	float position[3], travel[3], intensity;
	short set; /* 1 custom games, 2 campaign, 3 appearance, 4 another's */
};

H3_ALIGN static long menu_lights_read(struct build *build, struct menu_light *lights, long maximum)
{
	struct h3_cache *cache = build->cache;
	long count = 0, palette_count = 0, i, made = 0;
	unsigned long placements = 0, palette = 0;

	if (!h3_cache_block(cache, build->scenario + H3_SCNR(0x1C8), 0x8C, &count, &placements) ||
		!h3_cache_block(cache, build->scenario + H3_SCNR(0x1D4), 0x10, &palette_count, &palette))
		return 0;
	for (i = 0; i < count && made < maximum; i++)
	{
		unsigned char const *e = h3_cache_at(cache, placements + 0x8C * (unsigned long)i, 0x8C);
		short index = e ? read16(e) : NONE;
		char const *name;
		float yaw, pitch;

		if (!e || index < 0 || index >= palette_count)
			continue;
		/* (the palette: a reference each, 0x10) */
		name = h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * (unsigned long)index));
		name = name ? tag_short_name(name) : "";
		yaw = readf(e + 0x14);
		pitch = readf(e + 0x18);
		lights[made].position[0] = readf(e + 8);
		lights[made].position[1] = readf(e + 12);
		lights[made].position[2] = readf(e + 16);
		/* (a light shines along the back of its placement's forward: the custom games' and the
		editor's point at their lobbies' objects so, within 30 degrees) */
		lights[made].travel[0] = -cosf(yaw) * cosf(pitch);
		lights[made].travel[1] = -sinf(yaw) * cosf(pitch);
		lights[made].travel[2] = -sinf(pitch);
		/* (round 8: where the lights aim. A light shines along its placement's UP axis, and the
		placement's three angles turn it roll outermost - about x by the third angle, about y by
		minus the second (the first, about z, turns the up axis not at all): up = (-sin pitch,
		-cos pitch sin roll, cos pitch cos roll). Found by fitting every convention to the five
		lights that have a character to light - custom games, campaign, editor, the two appearance
		lights: this one alone points each at its character, within 16 degrees (its cone is 60).
		Before, the light was taken to go against its forward axis: right for the custom games'
		light by chance (its up is its forward turned over, 8 degrees apart), 70 degrees off the
		campaign lobby's Chief - round 6's and 7's "cause not found". HALO_H3_MENU_LIGHT_AXIS=0: as before) */
		if (env_float("HALO_H3_MENU_LIGHT_AXIS", 1.0f) != 0.0f)
		{
			float roll = readf(e + 0x1C);

			lights[made].travel[0] = -sinf(pitch);
			lights[made].travel[1] = -cosf(pitch) * sinf(roll);
			lights[made].travel[2] = cosf(pitch) * cosf(roll);
		}
		lights[made].intensity = 1.0f;
		if (getenv("HALO_H3_MENU_LOG"))
			platform_log("h3 level: light placement %ld: %s at %.2f %.2f %.2f yaw %.2f pitch %.2f", i, name, readf(e + 8), readf(e + 12), readf(e + 16), yaw, pitch);
		lights[made].set = !strcmp(name, "custom_games") ? 1 : !strcmp(name, "campaign") ? 2 : !strcmp(name, "appearance") ? 3 : 4;
		made++;
	}
	return made;
}

H3_ALIGN static void bitmap_light_cube_write(struct build *build, struct bitmap *b)
{
	enum { FACE = 64 };
	unsigned char *faces = malloc(6UL * FACE * FACE * 4), *linear = malloc((unsigned long)FACE * FACE * 4);
	struct menu_light lights[16];
	long light_count = menu_lights_read(build, lights, 16), i;
	short set = (short)(b->generated_kind == 7 ? 1 : 2);
	float lobe = env_float("HALO_H3_MENU_SPECULAR", 1.7f), power = env_float("HALO_H3_MENU_SPECULAR_POWER", 12.0f);
	float sky = env_float("HALO_H3_MENU_RIM_SKY", 0.2f);
	float from[3] = { 0.0f, 0.0f, 1.0f };
	boolean found = FALSE;
	int face;

	if (!faces || !linear)
	{
		free(faces);
		free(linear);
		return;
	}
	for (i = 0; i < light_count; i++)
	{
		if (lights[i].set == set)
		{
			from[0] = -lights[i].travel[0], from[1] = -lights[i].travel[1], from[2] = -lights[i].travel[2];
			found = TRUE;
			break;
		}
	}
	platform_log("h3 level: the %s lobby's light cube: its light %s, from %.2f %.2f %.2f", set == 1 ? "custom games" : "campaign",
		found ? "read" : "NOT FOUND (overhead)", from[0], from[1], from[2]);
	for (face = 0; face < 6; face++)
	{
		unsigned long x, y, m = FACE;

		for (y = 0; y < FACE; y++)
		{
			for (x = 0; x < FACE; x++)
			{
				float s = 2.0f * (x + 0.5f) / FACE - 1.0f, t = 2.0f * (y + 0.5f) / FACE - 1.0f;
				float d[3], length, along, v;
				unsigned char byte;

				switch (face)
				{
				case 0: d[0] = 1.0f; d[1] = -t; d[2] = -s; break;
				case 1: d[0] = -1.0f; d[1] = -t; d[2] = s; break;
				case 2: d[0] = s; d[1] = 1.0f; d[2] = t; break;
				case 3: d[0] = s; d[1] = -1.0f; d[2] = -t; break;
				case 4: d[0] = s; d[1] = -t; d[2] = 1.0f; break;
				default: d[0] = -s; d[1] = -t; d[2] = -1.0f; break;
				}
				length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
				d[0] /= length, d[1] /= length, d[2] /= length;
				along = d[0] * from[0] + d[1] * from[1] + d[2] * from[2];
				/* (the sky's light: all of it overhead, a third at the horizon, little from the ground) */
				v = sky * (d[2] > 0.0f ? 0.35f + 0.65f * d[2] : 0.35f + 0.25f * d[2]);
				if (along > 0.0f)
					v += lobe * powf(along, power);
				/* (this engine's frame holds the square root of the light) */
				v = sqrtf(v < 0.0f ? 0.0f : v);
				byte = (unsigned char)(v > 1.0f ? 255.0f : v * 255.0f + 0.5f);
				linear[4 * (y * FACE + x)] = linear[4 * (y * FACE + x) + 1] = linear[4 * (y * FACE + x) + 2] = byte;
				linear[4 * (y * FACE + x) + 3] = 255;
			}
		}
		for (y = 0; y < FACE; y++)
		{
			for (x = 0; x < FACE; x++)
				memcpy(faces + 4UL * FACE * FACE * face + 4 * ((x / m + (y / m) * (FACE / m)) * m * m + morton(x % m, y % m)),
					linear + 4 * (y * FACE + x), 4);
		}
	}
	b->format = 11;
	b->mipmaps = 0;
	b->width = b->height = FACE;
	stream_pad(build->stream, 0x80);
	b->file_offset = stream_offset(build->stream);
	b->file_size = 6UL * FACE * FACE * 4;
	stream_put(build->stream, faces, b->file_size);
	b->written = TRUE;
	build->result->bitmap_bytes += b->file_size;
	free(faces);
	free(linear);
}

/* Halo 3's water's wave slopes (wave_slope_array: 16 slices of 128, two
signed bytes a texel holding 0 to 1 - restore_slope scales them to the
shader's slope range) as a sheet of its slices, 4 across: A8R8G8B8, R the
x slope and G the y, 0 to 254; its mips each cell's own (the cells are
powers of two) */
H3_ALIGN static void bitmap_slope_sheet_write(struct build *build, struct bitmap *b)
{
	enum { CELL = 128, ACROSS = 4, SIDE = CELL * ACROSS, LEVELS = 8 };
	unsigned char image[0x30];
	unsigned long size = 0, chain = 0, lw, at = 0, total = 0, x, y;
	unsigned char *bytes = bitmap_bytes_now(build, b->h3_tag, image, &size);
	unsigned char *sheet = malloc((unsigned long)SIDE * SIDE * 4), *made = NULL;
	long slices = bytes ? image[8] : 0, levels = bytes ? 1 + image[0x14] : 0, k;
	double sum = 0.0;
	long least = 127, most = -128;

	for (k = 0; k < levels; k++)
		chain += (unsigned long)((CELL >> k) ? (CELL >> k) : 1) * ((CELL >> k) ? (CELL >> k) : 1) * 2;
	for (lw = SIDE, k = 0; k < LEVELS; lw /= 2, k++)
		total += lw * lw * 4;
	made = malloc(total);
	/* (an Xbox 360 map's array: each slice's top level a tiled texture of
	its own, the slices one after another, h3_x360.h - made the layout read
	below: each slice at its chain's place) */
	if (h3_x360 && bytes && slices == ACROSS * ACROSS && read16(image + 4) == CELL && read16(image + 6) == CELL)
	{
		unsigned long tiled = h3x_tiled_size(CELL, CELL, 2);
		unsigned char *linear = calloc((unsigned long)slices, chain);

		for (k = 0; linear && k < slices; k++)
		{
			if ((unsigned long)(k + 1) * tiled > size ||
				!h3x_untile(bytes + (unsigned long)k * tiled, tiled, linear + (unsigned long)k * chain, CELL, CELL, 2, 2))
			{
				break;
			}
		}
		if (linear && k == slices)
		{
			free(bytes);
			bytes = linear;
			size = (unsigned long)slices * chain;
		}
		else
			free(linear);
	}
	if (!bytes || !sheet || !made || read16(image + 4) != CELL || read16(image + 6) != CELL || slices != ACROSS * ACROSS ||
		read16(image + 0xC) != 22 || size < (unsigned long)slices * chain)
	{
		platform_log("h3 level: water: the wave slope array %s is not 16 slices of 128 (V8U8): none made (%dx%d, %ld slices, format %d, %lu bytes)",
			b->path, bytes ? (int)read16(image + 4) : 0, bytes ? (int)read16(image + 6) : 0, slices, bytes ? (int)read16(image + 0xC) : -1, size);
		free(bytes);
		free(sheet);
		free(made);
		return;
	}
	for (k = 0; k < slices; k++)
	{
		unsigned char const *slice = bytes + (unsigned long)k * chain;

		for (y = 0; y < CELL; y++)
		{
			for (x = 0; x < CELL; x++)
			{
				signed char u = (signed char)slice[2 * (y * CELL + x)], v = (signed char)slice[2 * (y * CELL + x) + 1];
				unsigned char *o = sheet + 4 * (((k / ACROSS) * CELL + y) * SIDE + (k % ACROSS) * CELL + x);

				sum += u;
				least = u < least ? u : least;
				most = u > most ? u : most;
				o[0] = 255;
				o[1] = (unsigned char)((v < 0 ? 0 : v) * 2);
				o[2] = (unsigned char)((u < 0 ? 0 : u) * 2);
				o[3] = 255;
			}
		}
	}
	platform_log("h3 level: water: wave slopes %s: %ld slices, x slope bytes %ld..%ld mean %.1f", b->path, slices, least, most,
		sum / ((double)slices * CELL * CELL));
	for (lw = SIDE; at < total; lw /= 2)
	{
		for (y = 0; y < lw; y++)
		{
			for (x = 0; x < lw; x++)
				memcpy(made + at + 4 * morton(x, y), sheet + 4 * (y * lw + x), 4);
		}
		at += lw * lw * 4;
		for (y = 0; y < lw / 2; y++)
		{
			for (x = 0; x < lw / 2; x++)
			{
				int c;

				for (c = 0; c < 4; c++)
					sheet[4 * (y * (lw / 2) + x) + c] = (unsigned char)((sheet[4 * (2 * y * lw + 2 * x) + c] +
						sheet[4 * (2 * y * lw + 2 * x + 1) + c] + sheet[4 * ((2 * y + 1) * lw + 2 * x) + c] +
						sheet[4 * ((2 * y + 1) * lw + 2 * x + 1) + c] + 2) / 4);
			}
		}
	}
	b->format = 11;
	b->mipmaps = LEVELS - 1;
	b->width = b->height = SIDE;
	b->swizzled = TRUE;
	stream_pad(build->stream, 0x80);
	b->file_offset = stream_offset(build->stream);
	b->file_size = total;
	stream_put(build->stream, made, total);
	b->written = TRUE;
	build->result->bitmap_bytes += total;
	free(bytes);
	free(sheet);
	free(made);
}

/* whether a bitmap's first image is a cube this reads: a format decoded
here (image_decode), a power of two a side, 16 to 256 */
H3_ALIGN static boolean water_cube_readable(unsigned char const *image)
{
	unsigned long side = (unsigned short)read16(image + 4);

	return read16(image + 0xA) == 2 && mip_bytes((unsigned short)read16(image + 0xC), 4, 4) != 0 &&
		side == (unsigned short)read16(image + 6) && side >= 16 && side <= 256 && is_power_of_two(side);
}

/* a bitmap tag's first image (0x30 bytes); FALSE if there is none */
H3_ALIGN static boolean bitmap_image_header(struct build *build, long tag, unsigned char image[0x30])
{
	struct h3_cache_tag t;
	long count;
	unsigned long images;

	return tag != NONE && h3_cache_tag_get(build->cache, tag, &t) && t.group_tag == 'bitm' &&
		h3_cache_block(build->cache, t.address + 0x60, 0x30, &count, &images) && count > 0 &&
		h3_cache_read(build->cache, images, 0x30, image);
}

/* Halo 3's water's environment map (a cube, A8R8G8B8: its alpha the
sun's spot, water_shading.fx's sunspot_cut) as this engine's cube: the six
faces in D3D's order, as Halo 3 looks them up, each swizzled */
H3_ALIGN static void bitmap_water_cube_write(struct build *build, struct bitmap *b)
{
	unsigned char image[0x30];
	unsigned long size = 0, chain = 0, x, y;
	unsigned char *bytes = bitmap_bytes_now(build, b->h3_tag, image, &size);
	unsigned long FACE = bytes ? (unsigned short)read16(image + 4) : 0;
	unsigned char *faces = FACE ? malloc(6UL * FACE * FACE * 4) : NULL;
	long levels = bytes ? 1 + image[0x14] : 0, k;
	int face;

	unsigned short format = bytes ? (unsigned short)read16(image + 0xC) : 0;
	unsigned char *rgba = FACE ? malloc(FACE * FACE * 4) : NULL;
	unsigned char *faces_rgba = FACE ? malloc(6UL * FACE * FACE * 4) : NULL;
	boolean x360_faces = FALSE;
	unsigned long need;

	for (k = 0; k < levels; k++)
		chain += mip_bytes(format, FACE >> k, FACE >> k);
	/* (integration build: two 360 cube readers met here - the water branch's (below: the faces untiled into one
	level each, only where the page is too small for MCC's layout) and the main menu's round 12 reader (after this
	check: every 360 cube, each face untiled and decoded at once). The menu's is used; HALO_H3_X360_CUBE=0 runs the
	water branch's instead. The check lets a 360 cube's page through by its six tiles' size, not MCC's chain) */
	/* (an Xbox 360 map's cube: the six faces' top levels alone, in the
	optional page, each a tiled texture of its own - Valhalla's
	z_cubemap_temp, 64 a side, 6 x 16384 bytes. Untiled into six faces of
	one level each: the cube is made with no levels under the first) */
	if (h3_x360 && bytes && FACE && env_float("HALO_H3_X360_CUBE", 1.0f) == 0.0f && water_cube_readable(image) && size < 6 * chain)
	{
		unsigned long side = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1;
		unsigned long block = mip_bytes(format, side, side);
		unsigned long wide = (FACE + side - 1) / side, tiled = h3x_tiled_size(wide, wide, block);
		unsigned long level = mip_bytes(format, FACE, FACE);
		unsigned char *linear = tiled && size >= 6 * tiled ? malloc(6 * level) : NULL;

		for (face = 0; linear && face < 6; face++)
		{
			if (!h3x_untile(bytes + (unsigned long)face * tiled, tiled, linear + (unsigned long)face * level, wide, wide, block,
				block == 4 && side == 1 ? 4 : 2))
			{
				break;
			}
		}
		if (linear && face == 6)
		{
			free(bytes);
			bytes = linear;
			size = 6 * level;
			chain = level;
			if (getenv("HALO_H3_WATER_DEBUG"))
				platform_log("h3 level: water: the environment map %s untiled (360: six faces of %lu bytes, format %u)", b->path, tiled,
					(unsigned)format);
		}
		else
			free(linear);
	}
	need = 6 * chain;
	if (bytes && h3_x360 && FACE && env_float("HALO_H3_X360_CUBE", 1.0f) != 0.0f)
	{
		unsigned long side = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1, block = mip_bytes(format, side, side);
		unsigned long across = (FACE + side - 1) / side, tile = h3x_tiled_size(across, across, block);

		if (tile && size >= 5 * tile + h3x_tiled_extent(across, across, block) && size < need)
			need = 5 * tile + h3x_tiled_extent(across, across, block);
	}
	if (!bytes || !faces || !rgba || !faces_rgba || !water_cube_readable(image) || size < need)
	{
		/* (checked when the water was gathered, water_cube_readable: a page
		that cannot be read. A grey cube stands in) */
		platform_log("h3 level: water: the environment map %s could not be read (%lu bytes of %lu)", b->path, size, 6 * chain);
		free(bytes);
		free(faces);
		FACE = 4;
		faces = malloc(6UL * FACE * FACE * 4);
		if (!faces)
			return;
		memset(faces, 0x40, 6UL * FACE * FACE * 4);
		bytes = NULL;
	}
	/* (round 12, an Xbox 360 map's cube. Its page - the optional one where there is one, bitmap_bytes_now - holds the six
	faces' TOP levels only, each tiled as a texture of its own and padded to whole 32 x 32 block tiles, one after
	another in D3D's order; the smaller levels are elsewhere (the required page) and are not read. Read from the
	owner's disc: shaders\default_bitmaps\bitmaps\default_dynamic_cube_map (64 x 64 DXT5, six levels) has 96256 bytes
	there - five tiles of 16384 and the sixth as far as its last block -, and its faces come out as one landscape
	(work/h3-menu/fx12/cube-faces.png). The reader before took the six faces to lie as MCC's do, each with its
	levels behind it and not tiled: coloured blocks on black. That a 32-bit cube without smaller levels lies the
	same way is INFERRED from this one. HALO_H3_X360_CUBE=0: the reader as it was) */
	if (bytes && h3_x360 && env_float("HALO_H3_X360_CUBE", 1.0f) != 0.0f)
	{
		unsigned long side = mip_bytes(format, 4, 4) == mip_bytes(format, 1, 1) ? 4 : 1, block = mip_bytes(format, side, side);
		unsigned long across = (FACE + side - 1) / side, tile = h3x_tiled_size(across, across, block);
		unsigned long last = h3x_tiled_extent(across, across, block), top = mip_bytes(format, FACE, FACE);
		unsigned char *linear = top ? malloc(top) : NULL;

		x360_faces = linear != NULL && size >= 5 * tile + last;
		for (face = 0; x360_faces && face < 6; face++)
		{
			unsigned long have = size - (unsigned long)face * tile;

			if (!h3x_untile(bytes + (unsigned long)face * tile, have < tile ? have : tile, linear, across, across, block, block == 4 && side == 1 ? 4 : 2) ||
				!image_decode(format, FACE, FACE, linear, top, faces_rgba + 4UL * FACE * FACE * face))
			{
				x360_faces = FALSE;
			}
		}
		free(linear);
		if (!x360_faces)
			platform_log("h3 level: %s: its 360 cube faces could not be untiled (%lu bytes, six tiles of %lu): read as before", b->path, size, tile);
	}
	for (face = 0; bytes && face < 6; face++)
	{
		if (x360_faces)
			memcpy(rgba, faces_rgba + 4UL * FACE * FACE * face, 4UL * FACE * FACE);
		else if (size < 6 * chain || !image_decode(format, FACE, FACE, bytes + (unsigned long)face * chain, chain, rgba))
			memset(rgba, 0x40, FACE * FACE * 4);
		/* (tests, HALO_H3_CUBE_DUMP=1: each face as decoded, face-N.ppm and its alpha face-N-a.ppm, in the working directory) */
		if (getenv("HALO_H3_CUBE_DUMP"))
		{
			char file[64];
			unsigned long n;
			int alpha;
			FILE *f;

			for (alpha = 0; alpha < 2; alpha++)
			{
				snprintf(file, sizeof(file), alpha ? "face-%d-a.ppm" : "face-%d.ppm", face);
				if ((f = fopen(file, "wb")) != NULL)
				{
					fprintf(f, "P6 %lu %lu 255\n", FACE, FACE);
					for (n = 0; n < FACE * FACE; n++)
					{
						if (alpha)
							fputc(rgba[4 * n + 3], f), fputc(rgba[4 * n + 3], f), fputc(rgba[4 * n + 3], f);
						else
							fwrite(rgba + 4 * n, 1, 3, f);
					}
					fclose(f);
				}
			}
		}
		if (getenv("HALO_H3_WATER_DEBUG"))
		{
			unsigned long n, bins[6] = { 0, 0, 0, 0, 0, 0 }, sum[4] = { 0, 0, 0, 0 }, top[4] = { 0, 0, 0, 0 }, top_n = 0;

			for (n = 0; n < FACE * FACE; n++)
			{
				unsigned char a = rgba[4 * n + 3];

				bins[a < 2 ? 0 : a < 4 ? 1 : a < 8 ? 2 : a < 32 ? 3 : a < 128 ? 4 : 5]++;
				sum[0] += rgba[4 * n], sum[1] += rgba[4 * n + 1], sum[2] += rgba[4 * n + 2], sum[3] += a;
				if (n < FACE * 8)
					top[0] += rgba[4 * n], top[1] += rgba[4 * n + 1], top[2] += rgba[4 * n + 2], top[3] += a, top_n++;
			}
			platform_log("h3 level: water: cube face %d: mean rgb %lu %lu %lu alpha %lu; first rows %lu %lu %lu alpha %lu; alpha <2 %lu, <4 %lu, <8 %lu, <32 %lu, <128 %lu, more %lu",
				face, sum[0] / n, sum[1] / n, sum[2] / n, sum[3] / n, top[0] / top_n, top[1] / top_n, top[2] / top_n, top[3] / top_n,
				bins[0], bins[1], bins[2], bins[3], bins[4], bins[5]);
		}
		for (y = 0; y < FACE; y++)
		{
			for (x = 0; x < FACE; x++)
			{
				unsigned char const *c = rgba + 4 * (y * FACE + x);
				unsigned char *o = faces + 4UL * FACE * FACE * face + 4 * morton(x, y);

				/* (B G R A) */
				o[0] = c[2], o[1] = c[1], o[2] = c[0], o[3] = c[3];
			}
		}
	}
	free(rgba);
	free(faces_rgba);
	b->format = 11;
	b->mipmaps = 0;
	b->width = b->height = (unsigned short)FACE;
	stream_pad(build->stream, 0x80);
	b->file_offset = stream_offset(build->stream);
	b->file_size = 6UL * FACE * FACE * 4;
	stream_put(build->stream, faces, b->file_size);
	b->written = TRUE;
	build->result->bitmap_bytes += b->file_size;
	free(bytes);
	free(faces);
}

/* the sky dome's map (sky_dome_draw's) written: the texels no triangle drew
taken from their drawn neighbours, each at the level's exposure, as drawn */
H3_ALIGN static boolean sky_dome_write(struct build *build, struct bitmap *b)
{
	unsigned long n = (unsigned long)SKY_DOME_SIDE * SKY_DOME_SIDE, i, made_size;
	unsigned char *rgba = malloc(n * 4), *made = NULL;
	float *image = build->sky_dome_image, *next = malloc(n * 4 * sizeof(float));
	unsigned short format, mipmaps;
	float scale = sky_exposure_of(build) * env_float("HALO_H3_SKY_DOME_SCALE", 1.0f);
	long pass, x, y, drawn = 0;

	boolean ok = FALSE;

	for (i = 0; i < n && image; i++)
		drawn += image[4 * i + 3] > 0.0f;
	if (!rgba || !next || !image || !drawn)
	{
		free(rgba);
		free(next);
		return FALSE;
	}
	for (pass = 0; pass < 2 * SKY_DOME_SIDE; pass++)
	{
		long filled = 0;

		memcpy(next, image, n * 4 * sizeof(float));
		for (y = 0; y < SKY_DOME_SIDE; y++)
		{
			for (x = 0; x < SKY_DOME_SIDE; x++)
			{
				float const *o = image + 4 * (y * SKY_DOME_SIDE + x);
				float sum[3] = { 0.0f, 0.0f, 0.0f };
				int count = 0, dx, dy, k;

				if (o[3] > 0.0f)
					continue;
				for (dy = -1; dy <= 1; dy++)
				{
					for (dx = -1; dx <= 1; dx++)
					{
						long nx = x + dx, ny = y + dy;
						float const *q;

						if (nx < 0 || ny < 0 || nx >= SKY_DOME_SIDE || ny >= SKY_DOME_SIDE)
							continue;
						q = image + 4 * (ny * SKY_DOME_SIDE + nx);
						if (q[3] <= 0.0f)
							continue;
						for (k = 0; k < 3; k++)
							sum[k] += q[k];
						count++;
					}
				}
				if (count)
				{
					float *w = next + 4 * (y * SKY_DOME_SIDE + x);

					for (k = 0; k < 3; k++)
						w[k] = sum[k] / count;
					w[3] = 0.25f;
					filled++;
				}
			}
		}
		memcpy(image, next, n * 4 * sizeof(float));
		if (!filled)
			break;
	}
	for (i = 0; i < n; i++)
	{
		int k;

		for (k = 0; k < 3; k++)
		{
			float v = sqrtf(image[4 * i + k] * scale > 0.0f ? image[4 * i + k] * scale : 0.0f);

			rgba[4 * i + k] = sky_byte(v, i, k);
		}
		rgba[4 * i + 3] = 255;
	}
	/* (tests: HALO_H3_SKY_DOME_PPM=1 - the made map written, sky-dome.ppm in the working directory) */
	if (getenv("HALO_H3_SKY_DOME_PPM"))
	{
		FILE *f = fopen("sky-dome.ppm", "wb");

		if (f)
		{
			fprintf(f, "P6 %d %d 255\n", (int)SKY_DOME_SIDE, (int)SKY_DOME_SIDE);
			for (i = 0; i < n; i++)
				fwrite(rgba + 4 * i, 1, 3, f);
			fclose(f);
		}
	}
	if (image_encode_sky(build, rgba, SKY_DOME_SIDE, SKY_DOME_SIDE, &made, &made_size, &format, &mipmaps))
	{
		b->width = b->made_width = SKY_DOME_SIDE;
		b->height = b->made_height = SKY_DOME_SIDE;
		b->format = format;
		b->mipmaps = mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		b->file_size = made_size;
		stream_put(build->stream, made, made_size);
		b->written = TRUE;
		build->result->bitmap_bytes += made_size;
		ok = TRUE;
		platform_log("h3 level: the sky dome drawn by its vertices' colours through the sky's atmosphere (%ld of %lu texels drawn, exposure %.2f)",
			drawn, n, scale);
	}
	free(made);
	free(rgba);
	free(next);
	return ok;
}

/* the player's emblem as a map (a main menu lobby character's decals): the emblem sheet's
(ui\halox\common\common_bitmaps\emblems: each image an emblem's masks - red its primary
colour's, green its secondary's, blue its third's) first image, the Seventh Column, in the
roster's emblem's colours (h3_menu.c: HALO_H3_EMBLEM_COLORS "RRGGBB,RRGGBB,RRGGBB";
HALO_H3_EMBLEM=n: the sheet's image n) - a STAND-IN for the profile's emblem, which this
engine has not; drawn unlit by this engine's transparent shader, so made at
HALO_H3_MENU_EMBLEM_LIGHT of its colours (0.6: the lobby's dusk). HALO_H3_EMBLEM_BACKGROUND=n: an
image under it (none) */
void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);
void h3_bitmap_free(unsigned char *pixels);

/* (round 7) the emblem sheet kept whole - 80 images of 128, three masks each, all opaque - so
the front end can make the armour's emblem again as the settings' emblem screen chooses
(h3_level_menu_emblem_bytes). An emblem: a foreground image, its red mask in the emblem's
primary colour and its green in the secondary (not drawn with the toggle on), over a background
image, all its masks in the background colour; where no mask is, see-through (the sheet's own
alpha is 255 all over: the mesh was a solid patch before). That the masks mean this is an
INFERENCE from the sheet's images (one mask alone in the simple emblems, rings of all three in
others), not read from the emblem's shader. */
static struct
{
	unsigned char *masks;        /* (count x side x side x 3) */
	long count;
	unsigned long side;
	float light;
} h3_menu_emblems;

H3_ALIGN static unsigned char *emblem_compose(long foreground, long background, boolean toggle, unsigned long const colours[3])
{
	unsigned long side = h3_menu_emblems.side, n = side * side, i;
	unsigned char *rgba = h3_menu_emblems.masks && n ? malloc(n * 4) : NULL;
	unsigned char const *fg = foreground >= 0 && foreground < h3_menu_emblems.count ? h3_menu_emblems.masks + (unsigned long)foreground * n * 3 : NULL;
	unsigned char const *bg = background >= 0 && background < h3_menu_emblems.count ? h3_menu_emblems.masks + (unsigned long)background * n * 3 : NULL;

	if (!rgba)
		return NULL;
	for (i = 0; i < n; i++)
	{
		float a1 = fg ? fg[3 * i] / 255.0f : 0.0f, a2 = fg && !toggle ? fg[3 * i + 1] / 255.0f : 0.0f, a0 = 0.0f, alpha, o[3];
		int c;

		if (bg)
		{
			a0 = bg[3 * i] > bg[3 * i + 1] ? bg[3 * i] : bg[3 * i + 1];
			a0 = (a0 > bg[3 * i + 2] ? a0 : bg[3 * i + 2]) / 255.0f;
		}
		/* (the background, the secondary over it, the primary over both) */
		for (c = 0; c < 3; c++)
		{
			float v = (float)((colours[2] >> (16 - 8 * c)) & 0xFF) * a0;

			v = v * (1.0f - a2) + (float)((colours[1] >> (16 - 8 * c)) & 0xFF) * a2;
			v = v * (1.0f - a1) + (float)((colours[0] >> (16 - 8 * c)) & 0xFF) * a1;
			o[c] = v;
		}
		alpha = 1.0f - (1.0f - a0) * (1.0f - a1) * (1.0f - a2);
		for (c = 0; c < 3; c++)
		{
			float v = alpha > 0.001f ? o[c] / alpha * h3_menu_emblems.light : 0.0f;

			rgba[4 * i + c] = (unsigned char)(v > 255.0f ? 255.0f : v);
		}
		rgba[4 * i + 3] = (unsigned char)(alpha * 255.0f + 0.5f);
	}
	return rgba;
}

H3_ALIGN static void bitmap_emblem_write(struct build *build, struct bitmap *b)
{
	long tag = h3_cache_find_tag(build->cache, 'bitm', "ui\\halox\\common\\common_bitmaps\\emblems");
	unsigned char *rgba, *made = NULL;
	unsigned long made_size, side = 0, n;
	unsigned long colours[3] = { 0xE8E8E8, 0x5A7590, 0x2C3A4C };
	unsigned short format, mipmaps;
	long image;

	free(h3_menu_emblems.masks);
	memset(&h3_menu_emblems, 0, sizeof(h3_menu_emblems));
	h3_menu_emblems.light = env_float("HALO_H3_MENU_EMBLEM_LIGHT", 0.6f);
	for (image = 0; tag != NONE && image < 256; image++)
	{
		unsigned char *pixels = NULL, *grown;
		unsigned long w = 0, h = 0, i;

		h3_bitmap_image_read_rgba(build->cache, tag, image, &pixels, &w, &h);
		if (!pixels || !w || w != h || (w & (w - 1)) || (side && w != side))
		{
			h3_bitmap_free(pixels);
			break;
		}
		side = w;
		n = side * side;
		grown = realloc(h3_menu_emblems.masks, (unsigned long)(image + 1) * n * 3);
		if (!grown)
		{
			h3_bitmap_free(pixels);
			break;
		}
		h3_menu_emblems.masks = grown;
		for (i = 0; i < n; i++)
			memcpy(grown + (unsigned long)image * n * 3 + 3 * i, pixels + 4 * i, 3);
		h3_bitmap_free(pixels);
		h3_menu_emblems.count = image + 1;
		h3_menu_emblems.side = side;
	}
	if (!h3_menu_emblems.count)
	{
		platform_log("h3 level: the emblem sheet was not read (tag %ld): no emblem on the armour", tag);
		return;
	}
	if (getenv("HALO_H3_EMBLEM_COLORS"))
		sscanf(getenv("HALO_H3_EMBLEM_COLORS"), "%lx,%lx,%lx", &colours[0], &colours[1], &colours[2]);
	rgba = emblem_compose((long)env_float("HALO_H3_EMBLEM", 0.0f), (long)env_float("HALO_H3_EMBLEM_BACKGROUND", -1.0f), FALSE, colours);
	if (rgba && image_encode_argb(rgba, side, side, &made, &made_size, &format, &mipmaps))
	{
		b->width = b->made_width = (unsigned short)side;
		b->height = b->made_height = (unsigned short)side;
		b->format = format;
		b->mipmaps = mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		b->file_size = made_size;
		stream_put(build->stream, made, made_size);
		b->written = TRUE;
		build->result->bitmap_bytes += made_size;
		platform_log("h3 level: the emblem on the lobby characters' armour: %lux%lu, %ld emblems kept", side, side, h3_menu_emblems.count);
	}
	free(made);
	free(rgba);
}

H3_ALIGN static void bitmap_generated_write(struct build *build, struct bitmap *b)
{
	if (b->generated_kind == 1)
	{
		bitmap_cube_write(build, b);
		return;
	}
	if (b->generated_kind == 3)
	{
		bitmap_slope_sheet_write(build, b);
		return;
	}
	if (b->generated_kind == 4)
	{
		bitmap_water_cube_write(build, b);
		return;
	}
	if (b->generated_kind == 6)
	{
		bitmap_emblem_write(build, b);
		return;
	}
	if (b->generated_kind == 7 || b->generated_kind == 8)
	{
		/* (round 11, the appearance card's surroundings: where the characters are lit per pixel, the lobby's light
		cube - the old model shader's stand-in for the lobby's light - is not looked up at all, and the pass
		mirrored the sky's two colours. Halo 3 mirrors the level's cube map; the main menu's scenario has none of
		its own (no cube map bitmap in the map but the Ark's props'), which leaves the engine's default,
		shaders\default_bitmaps\bitmaps\default_dynamic_cube_map (64 x 64, A8R8G8B8, in every map): written in
		the light cube's place, read by the same reader as the water's environment map, and looked up by
		h3_menu_characters.c's program - the card's only. That the 360 uses the default here is INFERRED from
		the scenario having no other. Round 11 left it off (the reader took this cube
		(DXT5, six levels of mip maps, on the 360) for mostly black with coloured 4 x 4 blocks - its faces' place in
		the 360's layout was not worked out); round 12: read right (bitmap_water_cube_write) and ON. HALO_H3_MENU_LEVEL_CUBE=0: the sky's two colours) */
		if (build->menu_level && menu_pixel_light() && env_float("HALO_H3_MENU_LEVEL_CUBE", 1.0f) != 0.0f)
		{
			long cube = h3_cache_find_tag(build->cache, 'bitm', "shaders\\default_bitmaps\\bitmaps\\default_dynamic_cube_map");
			unsigned char image[0x30];

			bitmap_pages_dump(build, cube, "level_cube");
			if (cube != NONE && bitmap_image_header(build, cube, image) && water_cube_readable(image))
			{
				b->h3_tag = cube;
				bitmap_water_cube_write(build, b);
				platform_log("h3 level: %s: the level's cube map (the default dynamic cube map, %d x %d)", b->path, (int)read16(image + 4), (int)read16(image + 6));
				return;
			}
			platform_log("h3 level: %s: no default dynamic cube map read: the lobby's light cube", b->path);
		}
		bitmap_light_cube_write(build, b);
		return;
	}

	unsigned char *rgba = malloc((unsigned long)b->width * b->height * 4);
	unsigned char *made = NULL;
	unsigned long made_size, x, y;
	unsigned short format, mipmaps;
	float zenith[3] = { 0.36f, 0.56f, 0.86f }, horizon[3] = { 0.84f, 0.88f, 0.92f }, below[3] = { 0.62f, 0.70f, 0.76f };

	if (getenv("HALO_H3_SKY_ZENITH"))
		sscanf(getenv("HALO_H3_SKY_ZENITH"), "%f %f %f", &zenith[0], &zenith[1], &zenith[2]);
	if (getenv("HALO_H3_SKY_HORIZON"))
		sscanf(getenv("HALO_H3_SKY_HORIZON"), "%f %f %f", &horizon[0], &horizon[1], &horizon[2]);
	if (!rgba)
		return;
	/* (Halo 3's dome, where its vertices have colours: sky_dome_draw) */
	if (b->generated_kind == 0 && build->sky_dome_image && sky_dome_write(build, b))
	{
		free(rgba);
		return;
	}
	for (y = 0; y < b->height; y++)
	{
		/* (the top 0.8 the sky, zenith to horizon - faster near the horizon -
		then the haze under it) */
		float t = (float)y / (float)(b->height - 1), c[3];
		int k;

		if (b->generated_kind == 0 && build->atmosphere_sky.on && getenv("HALO_H3_SKY_ATMOSPHERE"))
		{
			/* (a test, HALO_H3_SKY_ATMOSPHERE: Halo 3's atmosphere seen to its
			thickness - the sky's inscatter, at the elevation of the row,
			around the compass - over the dome's albedo colour: Valhalla's
			zenith came out a dark violet where MCC's is blue; its dome's
			self-illumination map and the scattering's sky constants are not
			read right yet, so the made gradient stays the default) */
			sky_atmosphere_color(build, t < 0.8f ? (1.0f - t / 0.8f) * 1.5707963f : 0.0f, c);
			if (t > 0.8f)
				for (k = 0; k < 3; k++)
					c[k] *= 1.0f - 0.25f * (t - 0.8f) / 0.2f;
		}
		else for (k = 0; k < 3; k++)
		{
			if (b->generated_kind == 2)
				c[k] = 0.14f + 0.03f * k;
			/* (5: a halogram's glow, its colour: shader_index) */
			else if (b->generated_kind == 5)
				c[k] = b->product_tint[k];
			else if (t < 0.8f)
			{
				float a = t / 0.8f;

				a = a * a;
				c[k] = zenith[k] + (horizon[k] - zenith[k]) * a;
			}
			else
				c[k] = horizon[k] + (below[k] - horizon[k]) * (t - 0.8f) / 0.2f;
		}
		for (x = 0; x < b->width; x++)
		{
			for (k = 0; k < 3; k++)
				rgba[4 * (y * b->width + x) + k] = (unsigned char)(c[k] * 255.0f + 0.5f);
			rgba[4 * (y * b->width + x) + 3] = 255;
		}
	}
	if (image_encode(rgba, b->width, b->height, &made, &made_size, &format, &mipmaps))
	{
		b->format = format;
		b->mipmaps = mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		b->file_size = made_size;
		stream_put(build->stream, made, made_size);
		b->written = TRUE;
		build->result->bitmap_bytes += made_size;
	}
	free(made);
	free(rgba);
}

/* a kept map's texel (wrapped) at u, v (0..1 a repeat), RGBA 0..1, its
colours as light (the drawn colour squared) */
H3_ALIGN static void kept_sample(struct bitmap const *b, float u, float v, float out[4])
{
	long w = b->made_width, h = b->made_height, x, y;
	unsigned char const *t;

	u -= floorf(u);
	v -= floorf(v);
	x = (long)(u * w) % w;
	y = (long)(v * h) % h;
	t = b->kept + 4 * (y * w + x);
	out[0] = t[0] / 255.0f * (t[0] / 255.0f);
	out[1] = t[1] / 255.0f * (t[1] / 255.0f);
	out[2] = t[2] / 255.0f * (t[2] / 255.0f);
	out[3] = t[3] / 255.0f;
}

/* a render method's albedo made one map (bitmap_product): at the base's
side, or more for its details' repeats (1024 at most), each texel the
albedo's rule of its maps' texels there, drawn (its square root) */
H3_ALIGN static float sky_exposure_of(struct build *build);

/* the light behind what is drawn over the main menu's sky: the made sky
dome's mean (its drawn texels, at the sky's exposure), else 0.08 (what the
matchmaking view's sky measured). HALO_H3_ADD_BACKGROUND=x: x */
H3_ALIGN static float sky_background_light(struct build *build)
{
	static float known = -1.0f;
	static struct build const *of;

	if (getenv("HALO_H3_ADD_BACKGROUND"))
		return env_float("HALO_H3_ADD_BACKGROUND", 0.08f);
	if (of == build && known >= 0.0f)
		return known;
	if (!build->sky_dome_image)
		return 0.08f;
	of = build;
	known = 0.08f;
	if (build->sky_dome_image)
	{
		double sum = 0.0;
		unsigned long i, n = (unsigned long)SKY_DOME_SIDE * SKY_DOME_SIDE, drawn = 0;

		for (i = 0; i < n; i++)
		{
			float const *t = build->sky_dome_image + 4 * i;

			if (t[3] > 0.0f)
			{
				sum += 0.3 * t[0] + 0.59 * t[1] + 0.11 * t[2];
				drawn++;
			}
		}
		if (drawn)
			known = (float)(sum / drawn) * sky_exposure_of(build);
	}
	platform_log("h3 level: the light behind what is added over the sky: %.3f%s", known, build->sky_dome_image ? " (the sky dome's mean)" : "");
	return known;
}

/* an added layer's drawn value (0..1, this engine's square-root frame) for
its light. The frame holds the square root of the light, and blending adds
there: over a background of light a, drawn value x makes (sqrt a + x)^2 -
a light of 2 x sqrt a + x^2 added, not x^2. Halo 3 adds in linear light,
so a dim added layer (the matchmaking Earth's oceans, 0.03) came out many
times too bright: a white disc. The value whose sum is right over the
sky's light b (sky_background_light): sqrt(b + light) - sqrt(b) */
H3_ALIGN static float additive_drawn(struct build *build, float light)
{
	float b = sky_background_light(build), v;

	if (light <= 0.0f)
		return 0.0f;
	v = sqrtf(b + light) - sqrtf(b);
	/* (returned as light: bitmap_product_write draws its square root) */
	return v * v;
}

H3_ALIGN static void bitmap_product_write(struct build *build, struct bitmap *b)
{
	boolean additive_rule = menu_rule(build, "HALO_H3_ADDITIVE_FRAME");
	struct bitmap const *base = &build->bitmaps[b->sources[0]], *detail = b->sources[1] != NONE ? &build->bitmaps[b->sources[1]] : NULL;
	struct bitmap const *detail2 = b->sources[2] != NONE ? &build->bitmaps[b->sources[2]] : NULL;
	unsigned long w = base->made_width, h = base->made_height, x, y;
	unsigned char *rgba, *made = NULL;
	unsigned long made_size;
	unsigned short format, mipmaps;
	float m = detail_multiplier_drawn() * detail_multiplier_drawn();

	if (!base->kept || (detail && !detail->kept) || (detail2 && !detail2->kept) || !w || !h)
	{
		platform_log("h3 level: %s: its maps were not kept: not made", b->path);
		return;
	}
	while (detail && w < 1024 && w < detail->made_width * b->source_scales[0])
		w *= 2;
	while (detail && h < 1024 && h < detail->made_height * b->source_scales[1])
		h *= 2;
	rgba = malloc(w * h * 4);
	if (!rgba)
		return;
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			float u = (x + 0.5f) / w, v = (y + 0.5f) / h, c[4], d[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, d2[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, o[4];
			int k;

			kept_sample(base, u, v, c);
			if (detail)
				kept_sample(detail, u * b->source_scales[0], v * b->source_scales[1], d);
			if (detail2)
				kept_sample(detail2, u * b->source_scales[2], v * b->source_scales[3], d2);
			switch (b->product_option)
			{
			case 105:
				/* (the main menu's storm's wall: its albedo lit through its bump map by the level's sun -
				the sky atmosphere's own direction. The wall is a still, flat-mapped dome (its mesh's u
				runs along 0.99 -0.13 0 of the world, its v along 0.13 0.99 0: read from its vertices),
				so the map's normals are the world's: the light a texel takes is
				HALO_H3_MENU_STORM_WALL_AMBIENT (0.45) + HALO_H3_MENU_STORM_WALL_SUN (1.6) x max(0, n . sun),
				times the menu's light (product_light) - the two strengths STAND-INs for Halo 3's light on
				the object; _WALL_BUMP (1) the relief's strength, _WALL_GREEN (1; -1 the green turned
				over), _WALL_FACE (1: the normals up, -1 down)) */
				{
					float nx = (2.0f * sqrtf(d[0]) - 1.0f) * env_float("HALO_H3_MENU_STORM_WALL_BUMP", 1.0f);
					float ny = (2.0f * sqrtf(d[1]) - 1.0f) * env_float("HALO_H3_MENU_STORM_WALL_BUMP", 1.0f) * env_float("HALO_H3_MENU_STORM_WALL_GREEN", 1.0f);
					float nz = 1.0f - nx * nx - ny * ny, world[3], length, lit;
					float const *sun = build->atmosphere_sky.on ? build->atmosphere_sky.sun : build->atmosphere_level.sun;

					nz = (nz > 0.0f ? sqrtf(nz) : 0.0f) * env_float("HALO_H3_MENU_STORM_WALL_FACE", 1.0f);
					world[0] = 0.9916f * nx + 0.1293f * ny;
					world[1] = -0.1293f * nx + 0.9916f * ny;
					world[2] = nz;
					length = sqrtf(world[0] * world[0] + world[1] * world[1] + world[2] * world[2]);
					lit = length > 0.0f ? (world[0] * sun[0] + world[1] * sun[1] + world[2] * sun[2]) / length : 0.0f;
					lit = env_float("HALO_H3_MENU_STORM_WALL_AMBIENT", 0.45f) + env_float("HALO_H3_MENU_STORM_WALL_SUN", 1.6f) * (lit > 0.0f ? lit : 0.0f);
					for (k = 0; k < 3; k++)
						o[k] = c[k] * lit * b->product_light[k];
					o[3] = c[3];
				}
				break;
			case 104:
				/* (the main menu's storm's wall's channels: the source texels kept, the make's map black) */
				if (b->flash > 0 && b->flash <= h3_menu_flash_count)
				{
					struct h3_menu_flash *flash = &h3_menu_flashes[b->flash - 1];

					if (!flash->source && !x && !y)
					{
						flash->source = malloc(w * h * 3);
						flash->w = w;
						flash->h = h;
						flash->exposure = sky_exposure_of(build);
						/* (added over the wall's own albedo in the square-root frame: that light taken as
						HALO_H3_MENU_STORM_FLASH_UNDER, 0.05 - not each texel's) */
						flash->background = env_float("HALO_H3_MENU_STORM_FLASH_UNDER", 0.05f);
					}
					if (flash->source)
						for (k = 0; k < 3; k++)
							flash->source[3 * (y * w + x) + k] = (unsigned char)(c[k] < 0.0f ? 0.0f : c[k] > 1.0f ? 255.0f : sqrtf(c[k]) * 255.0f + 0.5f);
				}
				o[0] = o[1] = o[2] = 0.0f;
				o[3] = 1.0f;
				break;
			case 103:
				/* (the main menu's flashing one: its source texels kept, the make's map black) */
				if (b->flash > 0 && b->flash <= h3_menu_flash_count)
				{
					struct h3_menu_flash *flash = &h3_menu_flashes[b->flash - 1];

					if (!flash->source && !x && !y)
					{
						flash->source = malloc(w * h * 3);
						flash->w = w;
						flash->h = h;
						flash->exposure = sky_exposure_of(build);
						flash->background = additive_rule ? sky_background_light(build) : -1.0f;
					}
					if (flash->source)
					{
						for (k = 0; k < 3; k++)
							flash->source[3 * (y * w + x) + k] = (unsigned char)(c[k] < 0.0f ? 0.0f : c[k] > 1.0f ? 255.0f : c[k] * 255.0f + 0.5f);
						o[0] = o[1] = o[2] = 0.0f;
						o[3] = 1.0f;
						break;
					}
				}
				/* (3-channel self-illumination: the map's red times channel a,
				green times b, blue times c - each colour times its alpha -,
				times the intensity; added) */
				for (k = 0; k < 3; k++)
					o[k] = (c[0] * b->product_tint[k] + c[1] * b->channel_tints[0][k] + c[2] * b->channel_tints[1][k]) * sky_exposure_of(build);
				if (additive_rule)
					for (k = 0; k < 3; k++)
						o[k] = additive_drawn(build, o[k]);
				o[3] = 1.0f;
				break;
			case 102:
				/* (multilayer_additive: Halo 3 adds its illumination map's layers
				at depths through the surface, each the map to its layer contrast,
				darker the deeper - one layer here, the map to the contrast
				(source_scales[2]) times the colour and intensity. Drawn over
				the sky (no depth written): at the sky's exposure, and added in
				this engine's square-root frame - additive_drawn) */
				for (k = 0; k < 3; k++)
					o[k] = powf(c[k] > 0.0f ? c[k] : 0.0f, b->source_scales[2]) * b->product_tint[k];
				if (additive_rule)
					for (k = 0; k < 3; k++)
						o[k] = additive_drawn(build, o[k] * sky_exposure_of(build));
				o[3] = 1.0f;
				break;
			case 110:
				/* (a lobby character's armour, bitmap_change_color: d the change colour map - a
				mask, its values as stored: the kept sample's square undone -, d2 the detail) */
				for (k = 0; k < 3; k++)
				{
					float primary = sqrtf(d[0]), secondary = sqrtf(d[1]);

					o[k] = c[k] * (detail2 ? d2[k] * m : 1.0f) * b->product_tint[k] * (1.0f - primary + primary * b->channel_tints[0][k]) *
						(1.0f - secondary + secondary * b->channel_tints[1][k]);
				}
				o[3] = 1.0f;
				if (b->armor > 0 && b->armor <= h3_menu_armor_count)
				{
					struct h3_menu_armor *armor = &h3_menu_armors[b->armor - 1];

					if (!armor->source && !x && !y)
					{
						armor->source = malloc(w * h * 5);
						armor->w = w;
						armor->h = h;
					}
					if (armor->source)
					{
						unsigned char *t5 = armor->source + 5 * (y * w + x);
						float primary = sqrtf(d[0]), secondary = sqrtf(d[1]);

						for (k = 0; k < 3; k++)
						{
							float undyed = sqrtf(c[k] * (detail2 ? d2[k] * m : 1.0f) * b->product_tint[k]) * 0.5f;

							t5[k] = (unsigned char)(undyed < 0.0f ? 0.0f : undyed > 1.0f ? 255.0f : undyed * 255.0f + 0.5f);
						}
						t5[3] = (unsigned char)(primary > 1.0f ? 255.0f : primary * 255.0f + 0.5f);
						t5[4] = (unsigned char)(secondary > 1.0f ? 255.0f : secondary * 255.0f + 0.5f);
					}
				}
				break;
			case 100:
			case 101:
				/* (self_illumination.fx: the illumination map times its detail
				times the detail multiplier, times its colour and intensity; added) */
				for (k = 0; k < 3; k++)
					o[k] = c[k] * d[k] * (b->product_option == 100 ? m : 1.0f) * b->product_tint[k];
				o[3] = 1.0f;
				break;
			case 1:
				for (k = 0; k < 4; k++)
					o[k] = (1.0f - c[3]) * d[k] + c[3] * d2[k];
				for (k = 0; k < 3; k++)
					o[k] *= c[k] * detail_multiplier_drawn() * detail_multiplier_drawn();
				break;
			case 7:
			case 9:
				for (k = 0; k < 3; k++)
					o[k] = c[k] * d[k] * d2[k] * m * m;
				if (b->product_option == 7)
					o[3] = c[3] * d[3] * d2[3];
				else
				{
					/* (apply_black_point: the base's alpha the black point) */
					float black = c[3], alpha = d[3] * d2[3], middle = (black + 1.0f) / 2.0f, t;

					t = middle - black > 1e-4f ? (alpha - black) / (middle - black) : 1.0f;
					t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
					o[3] = middle * t + (alpha - middle > 0.0f ? (alpha - middle < 1.0f ? alpha - middle : 1.0f) : 0.0f);
				}
				break;
			default:
				for (k = 0; k < 3; k++)
					o[k] = c[k] * d[k] * m;
				o[3] = c[3] * d[3];
				if (b->product_light[0] > 0.0f)
					for (k = 0; k < 3; k++)
						o[k] *= b->product_light[k];
				break;
			}
			for (k = 0; k < 3; k++)
			{
				float drawn = sqrtf(o[k] > 0.0f ? o[k] : 0.0f);

				rgba[4 * (y * w + x) + k] = (unsigned char)(drawn > 1.0f ? 255.0f : drawn * 255.0f + 0.5f);
			}
			rgba[4 * (y * w + x) + 3] = (unsigned char)(o[3] < 0.0f ? 0.0f : o[3] > 1.0f ? 255.0f : o[3] * 255.0f + 0.5f);
		}
	}
	if (getenv("HALO_H3_DEBUG") && b->product_option >= 100)
	{
		double sum[4] = { 0, 0, 0, 0 };
		unsigned long i, n = w * h;

		for (i = 0; i < n; i++)
			for (int k = 0; k < 4; k++)
				sum[k] += rgba[4 * i + k];
		platform_log("h3 level: product %s option %d: %lux%lu, drawn mean %.3f %.3f %.3f a %.3f (tint %.2f, contrast %.2f)", b->path,
			(int)b->product_option, w, h, sum[0] / n / 255.0, sum[1] / n / 255.0, sum[2] / n / 255.0, sum[3] / n / 255.0, b->product_tint[0],
			b->source_scales[2]);
	}
	if (b->hazed)
	{
		/* (held for its haze: sky_haze_write) */
		b->made_width = (unsigned short)w;
		b->made_height = (unsigned short)h;
		b->held_rgba = rgba;
		return;
	}
	if ((b->product_option < 100 || b->product_option == 105 || b->flash ? image_encode_sky(build, rgba, w, h, &made, &made_size, &format, &mipmaps) : image_encode(rgba, w, h, &made, &made_size, &format, &mipmaps)))
	{
		if (b->flash > 0 && b->flash <= h3_menu_flash_count)
			h3_menu_flashes[b->flash - 1].argb = format == 11;
		if (b->armor > 0 && b->armor <= h3_menu_armor_count)
			h3_menu_armors[b->armor - 1].argb = format == 11;
		b->width = b->made_width = (unsigned short)w;
		b->height = b->made_height = (unsigned short)h;
		b->format = format;
		b->mipmaps = mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		b->file_size = made_size;
		stream_put(build->stream, made, made_size);
		b->written = TRUE;
		build->result->bitmap_bytes += made_size;
	}
	free(made);
	free(rgba);
}

/* a terrain's base map made: each texel its materials' mean colours
weighed by its blend map (times its overlay over the overlay's mean, when
the materials share one), its alpha the second most used material's share
of the two most used (this engine's blended environment shader: alpha 1
the primary detail, 0 the secondary - rasterizer_xbox_environment.c's
blended combiner, primary x base alpha + secondary x (1 - base alpha). It
was the other way round: Guardian's trees, 84% bark, were drawn as their
16% of leaves - bright green trunks. HALO_H3_TERRAIN_SWAP=1: as before) */
H3_ALIGN static void bitmap_composite_write(struct build *build, long index)
{
	struct bitmap *b = &build->bitmaps[index];
	/* (a blend map that could not be named has no record: the record before
	the first was read as it - Sandbox's rubble -, whatever lay there) */
	static struct bitmap const no_blend;
	struct bitmap const *blend = b->sources[1] != NONE ? &build->bitmaps[b->sources[1]] : &no_blend;
	struct bitmap *overlay = b->sources[0] != NONE ? &build->bitmaps[b->sources[0]] : NULL;
	unsigned long w = blend->made_width, h = blend->made_height, x, y;
	unsigned char *rgba;
	unsigned char *made = NULL;
	unsigned long made_size;
	unsigned short format, mipmaps;
	double use[4] = { 0, 0, 0, 0 };
	long first = NONE, second = NONE, i;
	float means[4][3];
	struct shader *shader = &build->shaders[b->shader];
	boolean swap = getenv("HALO_H3_TERRAIN_SWAP") != NULL;
	float detail_multiplier = detail_multiplier_drawn();
	float sampled_tiling = env_float("HALO_H3_TERRAIN_SAMPLED", 8.0f);

	unsigned char *stand_in = NULL;
	unsigned char const *kept = blend->kept;

	if (!kept || !w || !h)
	{
		/* (a blend map not read - Sandbox's rubble's, R5G6B5, is never
		asked for: its first material alone, 4 x 4, a stand-in) */
		platform_log("h3 level: %s: its blend map (format %d) was not read: its first material alone (STAND-IN)", b->path,
			(int)blend->format);
		w = h = 4;
		stand_in = calloc(w * h, 4);
		for (i = 0; stand_in && i < (long)(w * h); i++)
			stand_in[4 * i] = 255;
		kept = stand_in;
	}
	if (!kept || !(rgba = malloc(w * h * 4)))
	{
		free(stand_in);
		platform_log("h3 level: %s: no memory for its blend map", b->path);
		return;
	}
	/* (its size the blend map's as it was made, not as it was when the
	composite was named - Sandbox's rubble's blend map was made later: the
	composite's 0 x 31925 was cut by the map checker) */
	b->width = b->made_width = (unsigned short)w;
	b->height = b->made_height = (unsigned short)h;
	for (i = 0; i < 4; i++)
	{
		long source = b->sources[2 + i];
		int k;

		for (k = 0; k < 3; k++)
		{
			long detail = b->detail_sources[i];

			means[i][k] = source != NONE ? build->bitmaps[source].mean[3] : 0.5f;
			/* (Halo 3's albedo the base times the detail times 4.59: the base's
			lightness - this engine's detail its colours over it - times its
			detail's mean colour times 4.59) */
			if (detail != NONE && build->bitmaps[detail].written)
				means[i][k] *= build->bitmaps[detail].mean[k] * detail_multiplier;
		}
		if (getenv("HALO_H3_DEBUG"))
			platform_log("h3 level: terrain %s: material %ld source %ld scale %.2f kept %d mean %.2f %.2f %.2f", b->path, i, source,
				b->source_scales[i], source != NONE && build->bitmaps[source].kept ? 1 : 0, means[i][0], means[i][1], means[i][2]);
	}
	for (i = 0; i < (long)(w * h); i++)
	{
		int k;

		for (k = 0; k < 4; k++)
			use[k] += b->sources[2 + k] != NONE ? kept[4 * i + k] : 0;
	}
	for (i = 0; i < 4; i++)
	{
		if (b->sources[2 + i] == NONE)
			continue;
		if (first == NONE || use[i] > use[first])
			second = first, first = i;
		else if (second == NONE || use[i] > use[second])
			second = i;
	}
	if (first == NONE)
	{
		platform_log("h3 level: %s: no material of its blend%s", b->path, h3_odst ? " (a flat grey STAND-IN)" : "");
		if (!h3_odst)
		{
			free(rgba);
			free(stand_in);
			return;
		}
		/* (ODST: a terrain shader none of whose materials' maps is read does
		not stop the level - a flat mid grey, no detail) */
		for (i = 0; i < (long)(w * h); i++)
		{
			rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = 128;
			rgba[4 * i + 3] = 0;
		}
		goto encode;
	}
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			unsigned char const *weights = kept + 4 * (y * w + x);
			float total = 0.0f, c[3] = { 0, 0, 0 }, o[3] = { 1.0f, 1.0f, 1.0f }, a;
			int k;

			for (i = 0; i < 4; i++)
			{
				struct bitmap const *material;
				float scale;

				if (b->sources[2 + i] == NONE)
					continue;
				total += weights[i];
				material = &build->bitmaps[b->sources[2 + i]];
				scale = b->source_scales[i];
				/* (a material's map that tiles little, its own texels here - the
				distant mountains' whole look; one that tiles a lot, its mean, its
				look left to the detail pass) */
				if (material->kept && scale <= sampled_tiling)
				{
					unsigned long mx = (unsigned long)((float)x / (float)w * scale * material->made_width) % material->made_width;
					unsigned long my = (unsigned long)((float)y / (float)h * scale * material->made_height) % material->made_height;
					unsigned char const *t = material->kept + 4 * (my * material->made_width + mx);

					for (k = 0; k < 3; k++)
						c[k] += weights[i] * means[i][k] / (material->mean[3] > 0.01f ? material->mean[3] : 1.0f) * (t[k] / 255.0f);
				}
				else
				{
					for (k = 0; k < 3; k++)
						c[k] += weights[i] * means[i][k];
				}
			}
			if (total < 1.0f)
			{
				total = 1.0f;
				for (k = 0; k < 3; k++)
					c[k] = means[first][k];
			}
			if (overlay && overlay->kept && overlay->mean[3] > 0.01f)
			{
				unsigned long ox = x * overlay->made_width / w, oy = y * overlay->made_height / h;
				unsigned char const *t = overlay->kept + 4 * (oy * overlay->made_width + ox);

				/* (its overlay is the materials' base map - Halo 3's albedo the
				base times the detail times 4.59, the detail drawn as this
				engine's detail, its mean lightness here: the overlay's own
				colour, times 4.59) */
				for (k = 0; k < 3; k++)
					o[k] = t[k] / 255.0f * detail_multiplier;
			}
			for (k = 0; k < 3; k++)
			{
				float v = c[k] / total * o[k] * 255.0f;

				rgba[4 * (y * w + x) + k] = (unsigned char)(v > 255.0f ? 255.0f : v);
			}
			a = second == NONE || weights[first] + weights[second] == 0 ? 1.0f :
				(float)weights[first] / (float)(weights[first] + weights[second]);
			if (swap)
				a = second == NONE ? 0.0f : 1.0f - a;
			rgba[4 * (y * w + x) + 3] = (unsigned char)(a * 255.0f + 0.5f);
		}
	}
encode:
	/* (DXT5 always: its alpha the blend) */
	rgba[3] = rgba[3] == 255 ? 254 : rgba[3];
	if (image_encode(rgba, w, h, &made, &made_size, &format, &mipmaps))
	{
		b->width = (unsigned short)w;
		b->height = (unsigned short)h;
		b->format = format;
		b->mipmaps = mipmaps;
		stream_pad(build->stream, 0x80);
		b->file_offset = stream_offset(build->stream);
		b->file_size = made_size;
		stream_put(build->stream, made, made_size);
		b->written = TRUE;
		build->result->bitmap_bytes += made_size;
		if (first == NONE)
			goto encoded;
		shader->detail = b->sources[2 + first];
		if (shader->terrain_bumps[first] != NONE)
		{
			shader->bump = shader->terrain_bumps[first];
			shader->bump_scale[0] = shader->terrain_bump_scales[first][0];
			shader->bump_scale[1] = shader->terrain_bump_scales[first][1];
		}
		shader->detail_scale = b->source_scales[first];
		shader->detail2 = second != NONE ? b->sources[2 + second] : NONE;
		shader->detail2_scale = second != NONE ? b->source_scales[second] : 1.0f;
		if (getenv("HALO_H3_DEBUG"))
			fprintf(stderr, "h3 level: terrain %s: materials %ld (%.0f%%) and %ld, details %.1f and %.1f\n", b->path, first,
				100.0 * use[first] / (use[0] + use[1] + use[2] + use[3] + 1), second, shader->detail_scale, shader->detail2_scale);
	}
encoded:
	free(made);
	free(rgba);
	free(stand_in);
}

/* a fake lightmap's slices (h3_lightprobe_small_side a side, each slice a
tiled DXT5 texture padded to its tile) untiled and spread over standard
slices: each standard block the small one's block over it (the rest of the
make reads the standard side). NULL if out of memory or short */
H3_ALIGN static unsigned char *lightprobe_small_spread(unsigned char const *in, unsigned long size, int slices)
{
	unsigned long small_blocks = (unsigned long)h3_lightprobe_small_side / 4, blocks = (unsigned long)H3_LIGHTPROBE_SIZE / 4;
	unsigned long stride = h3x_tiled_size(small_blocks, small_blocks, 16), small_slice = small_blocks * small_blocks * 16;
	unsigned long slice = blocks * blocks * 16, bx, by;
	unsigned char *out = malloc(slice * (unsigned long)slices), *small = malloc(small_slice);
	int k;

	if (!out || !small || size < stride * (unsigned long)slices)
	{
		free(out);
		free(small);
		return NULL;
	}
	for (k = 0; k < slices; k++)
	{
		if (!h3x_untile(in + stride * (unsigned long)k, stride, small, small_blocks, small_blocks, 16, 2))
			memset(small, 0, small_slice);
		for (by = 0; by < blocks; by++)
			for (bx = 0; bx < blocks; bx++)
				memcpy(out + slice * (unsigned long)k + 16 * (by * blocks + bx),
					small + 16 * ((by * small_blocks / blocks) * small_blocks + bx * small_blocks / blocks), 16);
	}
	free(small);
	return out;
}

/* the context of a page request: what it is for */
enum
{
	REQUEST_GEOMETRY = 1,
	REQUEST_SKY_GEOMETRY,
	REQUEST_COLLISION,
	REQUEST_DEFINITION_COLLISION,
	REQUEST_BITMAP,
	REQUEST_LIGHTPROBE,
	REQUEST_INTENSITY,
	REQUEST_VERTEX_LIGHT,
	REQUEST_GEAR_GEOMETRY,
	REQUEST_GEAR_ANIMATION,
	REQUEST_PROP_GEOMETRY,
	REQUEST_DECORATOR_GEOMETRY,
	REQUEST_DECORATOR_BUFFER,
	REQUEST_NEIGHBOUR_GEOMETRY,     /* (round 6: h3_level_neighbours.inc) */
	REQUEST_NEIGHBOUR_LIGHTPROBE,
	REQUEST_NEIGHBOUR_INTENSITY,
};

H3_ALIGN static void neighbour_got(struct build *build, long kind, long index, struct h3_page_request *r);
H3_ALIGN static void neighbours_read(struct build *build, struct h3_page_request **requests, long *request_count, long *request_capacity);
H3_ALIGN static void neighbours_add(struct build *build, long budget, long surface_budget, short sky_cluster);
H3_ALIGN static void neighbours_close(void);
H3_ALIGN static long neighbour_index_of(void const *geometry);

struct request_context
{
	struct build *build;
	long kind;
	long index;
};

H3_ALIGN static void request_done(void *context, struct h3_page_request *r)
{
	struct request_context const *c = context;
	struct build *build = c->build;

	HEAP_SAMPLE();
	switch (c->kind)
	{
		case REQUEST_GEOMETRY:
			geometry_got(&build->bsp_geometry, r);
			break;
		case REQUEST_SKY_GEOMETRY:
			geometry_got(&build->sky_geometry, r);
			break;
		case REQUEST_GEAR_GEOMETRY:
			geometry_got(&build->gear.geometry, r);
			break;
		case REQUEST_PROP_GEOMETRY:
			geometry_got(&build->props[c->index].geometry, r);
			break;
		case REQUEST_DECORATOR_GEOMETRY:
			geometry_got(&build->decorators[c->index].geometry, r);
			break;
		case REQUEST_DECORATOR_BUFFER:
			geometry_got(&build->decorator_buffers, r);
			break;
		case REQUEST_NEIGHBOUR_GEOMETRY:
		case REQUEST_NEIGHBOUR_LIGHTPROBE:
		case REQUEST_NEIGHBOUR_INTENSITY:
			neighbour_got(build, c->kind, c->index, r);
			break;
		case REQUEST_GEAR_ANIMATION:
			free(build->gear.animation);
			build->gear.animation = r->out;
			build->gear.animation_size = r->size;
			r->out = NULL;
			break;
		case REQUEST_COLLISION:
		case REQUEST_DEFINITION_COLLISION:
		{
			struct collision_bsp *bsp = c->kind == REQUEST_COLLISION ? &build->collision : &build->definition_collision[c->index];

			if (r->tag >= 1000 && r->tag < 1008)
			{
				bsp->arrays[r->tag - 1000] = r->out;
				/* (an Xbox 360 map's: big-endian, h3_x360.h; ODST's large BSP is never a 360's here) */
				if (h3_cache_is_x360(build->cache) && !bsp->large)
					h3x_swap_collision((int)(r->tag - 1000), r->out, (long)(r->size / h3_collision_sizes[r->tag - 1000]));
			}
			else
				free(r->out);
			r->out = NULL;
			break;
		}
		case REQUEST_BITMAP:
		{
			unsigned long long at = vita_host_time_us();

			if (build->bitmaps[c->index].native)
				bitmap_stats_got(build, &build->bitmaps[c->index], r->out);
			else
				bitmap_got(build, &build->bitmaps[c->index], r->out);
			make_times.bitmaps += vita_host_time_us() - at;
			make_times.bitmap_reads++;
			make_times.bitmap_read_bytes += r->size;
			free(r->out);
			r->out = NULL;
			break;
		}
		case REQUEST_LIGHTPROBE:
		case REQUEST_INTENSITY:
		{
			unsigned char **target = c->kind == REQUEST_LIGHTPROBE ? &build->lightprobe_slices : &build->intensity_slices;

			/* (a fake lightmap's small slices: spread over a standard texture) */
			if (h3_x360 && h3_lightprobe_small_side)
			{
				unsigned char *spread = lightprobe_small_spread(r->out, r->size, c->kind == REQUEST_LIGHTPROBE ? H3_LIGHTPROBE_SLICES : H3_INTENSITY_SLICES);

				free(r->out);
				r->out = spread;
				*target = r->out;
				r->out = NULL;
				break;
			}
			/* (an Xbox 360 map's: each slice a tiled DXT5 texture of its own, h3_x360.h) */
			if (h3_x360)
			{
				unsigned long slice = (unsigned long)H3_LIGHTPROBE_SIZE * H3_LIGHTPROBE_SIZE, k;
				unsigned char *tiled = malloc(slice);

				for (k = 0; tiled && (k + 1) * slice <= r->size; k++)
				{
					memcpy(tiled, r->out + k * slice, slice);
					if (!h3x_untile(tiled, slice, r->out + k * slice, H3_LIGHTPROBE_SIZE / 4, H3_LIGHTPROBE_SIZE / 4, 16, 2))
						break;
				}
				free(tiled);
			}
			*target = r->out;
			r->out = NULL;
			break;
		}
		case REQUEST_VERTEX_LIGHT:
		{
			/* (five words a vertex, each R G B E - the sun's warm colour
			came out blue read as B G R - : the dominant light's
			intensity, then the four coefficients - Halo 3's static_per_vertex
			vertex shader: each byte made signed, x 2 - 1, the colour times
			2 to the 31.75 E) */
			struct vertex_buffer *v = &build->bsp_geometry.vertex_buffers[c->index];
			double sum[3] = { 0.0, 0.0, 0.0 };
			long n, count = (long)(r->size / 20);

			/* (an Xbox 360 map's are in this order already - four bytes a
			word, the exponent last, not a big-endian word -, but their
			three colour bytes are signed, -127..127 (MCC's 0..255 for -1..1:
			read as MCC's, the 360's first coefficient came out negative and
			the instances drawn as objects black, High Ground's bunkers),
			and in the other order (R G B where MCC's are B G R: read as
			MCC's, High Ground's olive paint, hb_metal_painted_olive, came out
			teal): made MCC's */
			/* (round 10: not so. Each word is one big-endian 32-bit value -
			MCC's four bytes reversed, the exponent first -, and all four
			bytes are signed, the exponent too: the first byte is the one
			that hardly changes along a buffer (-3..-9, MCC's 0x77..0x7D),
			a buffer of no light reads E -127 and colours 0, and every
			vertex's dominant light comes out positive in all three channels
			(the old reading gave it mixed signs: saturated yellow and purple
			per-vertex light, Narrows' outlines and Isolation's pillar
			stripe). HALO_H3_VERTEX_LIGHT_OLD=1: the old reading) */
			if (h3_x360 && !getenv("HALO_H3_VERTEX_LIGHT_OLD"))
			{
				unsigned long b;

				for (b = 0; b + 3 < r->size; b += 4)
				{
					unsigned char f0 = r->out[b], f1 = r->out[b + 1];

					r->out[b] = (unsigned char)(r->out[b + 3] ^ 0x80);
					r->out[b + 1] = (unsigned char)(r->out[b + 2] ^ 0x80);
					r->out[b + 2] = (unsigned char)(f1 ^ 0x80);
					r->out[b + 3] = (unsigned char)(f0 ^ 0x80);
				}
			}
			else if (h3_x360)
			{
				unsigned long b;

				for (b = 0; b + 3 < r->size; b += 4)
				{
					unsigned char first = r->out[b];

					r->out[b] = r->out[b + 2];
					r->out[b + 2] = first;
					r->out[b] ^= 0x80;
					r->out[b + 1] ^= 0x80;
					r->out[b + 2] ^= 0x80;
				}
			}
			free(v->sh);
			v->sh = malloc((unsigned long)count * 15 * sizeof(float));
			for (n = 0; n < count; n++)
			{
				double magnitude = r->out[20 * n + 3] / 255.0;
				int w;

				sum[0] += r->out[20 * n + 2] * magnitude;
				sum[1] += r->out[20 * n + 1] * magnitude;
				sum[2] += r->out[20 * n] * magnitude;
				for (w = 0; v->sh && w < 5; w++)
				{
					unsigned char const *word = r->out + 20 * n + 4 * w;
					float scale = exp2f((word[3] / 255.0f * 2.0f - 1.0f) * 31.75f);

					v->sh[15 * n + 3 * w] = (word[0] / 255.0f * 2.0f - 1.0f) * scale;
					v->sh[15 * n + 3 * w + 1] = (word[1] / 255.0f * 2.0f - 1.0f) * scale;
					v->sh[15 * n + 3 * w + 2] = (word[2] / 255.0f * 2.0f - 1.0f) * scale;
				}
			}
			if (count)
			{
				int k;

				for (k = 0; k < 3; k++)
					v->light[k] = (float)(sum[k] / count / 255.0);
				v->light_done = TRUE;
			}
			free(r->out);
			r->out = NULL;
			break;
		}
		default:
			free(r->out);
			r->out = NULL;
			break;
	}
}

/* ---------- private code: gathering */

/* a request added (grown as need be); NULL if out of memory */
H3_ALIGN static struct h3_page_request *request_add(struct h3_page_request **requests, long *count, long *capacity)
{
	struct h3_page_request *r;

	if (*count >= *capacity)
	{
		long grown_capacity = *capacity ? *capacity * 2 : 256;
		struct h3_page_request *grown = realloc(*requests, grown_capacity * sizeof(**requests));

		if (!grown)
			return NULL;
		*requests = grown;
		*capacity = grown_capacity;
	}
	r = &(*requests)[(*count)++];
	memset(r, 0, sizeof(*r));
	return r;
}

H3_ALIGN static boolean model_make(struct build *build, struct section const *s, float scale, struct model_made *model,
	float uv_scale);
H3_ALIGN static void model_free(struct model_made *model);

/* a key's collision BSP: its prop's, or its definition's; NULL if it has
none (no nodes or no surfaces) */
H3_ALIGN static struct collision_bsp const *key_collision(struct build const *build, struct object_key const *key)
{
	struct collision_bsp const *bsp = NULL;

	if (key->prop != NONE)
		bsp = &build->props[key->prop].collision;
	else if (key->definition >= 0 && key->definition < build->definition_count)
		bsp = &build->definition_collision[key->definition];
	return bsp && bsp->counts[0] > 0 && bsp->counts[5] > 0 ? bsp : NULL;
}

/* a scenario object kept as a prop: not a game type's marker (a spawn
point, a goal, a hill, a zone: Halo 3 draws them in Forge only), nor a
Forge stand-in of a triangle or two */
H3_ALIGN static boolean prop_wanted(struct build *build, long object_tag, long model)
{
	static char const *const markers[] = { "spawn", "_zone", "_area", "_static", "destination" };
	char const *name = tag_short_name(h3_cache_tag_name(build->cache, object_tag));
	struct h3_cache_tag t;
	long mesh_count, m, indices = 0;
	unsigned long meshes;
	unsigned k;

	for (k = 0; k < sizeof(markers) / sizeof(markers[0]); k++)
	{
		/* (but CTF's flag spawn point: it is the flag's stand, drawn and
		solid - Valhalla's stands are holes in the level without it, and the
		flags fell through them out of the world. HALO_H3_FLAG_STAND=0: left
		out, as before; HALO_H3_PROP_KEEP=name: another marker kept, tests) */
		if (strstr(name, markers[k]) && !(getenv("HALO_H3_PROP_KEEP") && strstr(name, getenv("HALO_H3_PROP_KEEP"))) &&
			!(!strcmp(name, "ctf_flag_spawn_point") && !(getenv("HALO_H3_FLAG_STAND") && !atoi(getenv("HALO_H3_FLAG_STAND")))))
			return FALSE;
	}
	if (!h3_cache_tag_get(build->cache, model, &t) ||
		!h3_cache_block(build->cache, t.address + H3_MODE_MESHES, H3_MESH_SIZE, &mesh_count, &meshes))
	{
		return FALSE;
	}
	for (m = 0; m < mesh_count; m++)
	{
		long part_count, n;
		unsigned long parts;

		if (!h3_cache_block(build->cache, meshes + H3_MESH_SIZE * m, H3_PART_SIZE, &part_count, &parts))
			continue;
		for (n = 0; n < part_count; n++)
			indices += (unsigned short)h3_cache_read16(build->cache, parts + H3_PART_SIZE * n + 6);
	}
	return indices >= 12;
}

/* a prop's collision: of each region's first permutation's BSPs, the one
with the most surfaces whose node (the render model's, at its default pose)
is not turned, moved by that node's place into the model's space - its
planes' and its 2D nodes' distances (each 2D tree projected as its
reference's plane projects it: collision_bsp.c, global_projection3d_mappings)
and its vertices; the others left out */
/* (round 5) a turned node's collision BSP turned into the model's space:
each plane and vertex by the node's default turn (its inverse matrix's
rows: model = T local + offset), each 2D tree's lines - lines in the
plane's projection, each a plane through the projection's axis - turned
as planes and laid again on the turned plane's own projection (its new
dominant axis's: the line where the turned plane meets the turned one,
the dropped axis solved from the plane's equation, made unit). A 2D node
two references share is laid on the first's (counted). FALSE: not turned
(a mirror) */
H3_ALIGN static boolean collision_turn(struct collision_bsp *bsp, float const T[3][3], float const offset[3], long *shared)
{
	static short const mappings[3][2][2] = { { { 2, 1 }, { 1, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 } } };
	float det = T[0][0] * (T[1][1] * T[2][2] - T[1][2] * T[2][1]) - T[0][1] * (T[1][0] * T[2][2] - T[1][2] * T[2][0]) +
		T[0][2] * (T[1][0] * T[2][1] - T[1][1] * T[2][0]);
	float *old_planes;
	unsigned char *done;
	long i;
	int k, j;

	if (det < 0.5f || det > 1.5f)
		return FALSE;
	old_planes = malloc(sizeof(float) * 4 * (bsp->counts[1] + 1));
	done = calloc(bsp->counts[4] + 1, 1);
	if (!old_planes || !done)
	{
		free(old_planes);
		free(done);
		return FALSE;
	}
	for (i = 0; i < bsp->counts[1]; i++)
	{
		unsigned char *plane = bsp->arrays[1] + 16 * i;
		float n[3], m[3], d = readf(plane + 12);

		for (k = 0; k < 3; k++)
			n[k] = old_planes[4 * i + k] = readf(plane + 4 * k);
		old_planes[4 * i + 3] = d;
		for (j = 0; j < 3; j++)
			m[j] = T[j][0] * n[0] + T[j][1] * n[1] + T[j][2] * n[2];
		for (k = 0; k < 3; k++)
			writef(plane + 4 * k, m[k]);
		writef(plane + 12, d + m[0] * offset[0] + m[1] * offset[1] + m[2] * offset[2]);
	}
	for (i = 0; i < bsp->counts[7]; i++)
	{
		unsigned char *vertex = bsp->arrays[7] + 16 * i;
		float x[3], v[3];

		for (k = 0; k < 3; k++)
			x[k] = readf(vertex + 4 * k);
		for (j = 0; j < 3; j++)
			v[j] = T[j][0] * x[0] + T[j][1] * x[1] + T[j][2] * x[2] + offset[j];
		for (k = 0; k < 3; k++)
			writef(vertex + 4 * k, v[k]);
	}
	for (i = 0; i < bsp->counts[3]; i++)
	{
		unsigned char const *reference = bsp->arrays[3] + 4 * i;
		unsigned short designator = (unsigned short)read16(reference);
		unsigned short root = (unsigned short)read16(reference + 2);
		long plane_index = designator & 0x7FFF;
		float const *n0;
		float n1[3], d1;
		int axis0, sign0, axis1, sign1;
		unsigned short stack[256];
		int depth = 0;

		if (plane_index >= bsp->counts[1] || (root & 0x8000))
			continue;
		n0 = old_planes + 4 * plane_index;
		for (k = 0; k < 3; k++)
			n1[k] = readf(bsp->arrays[1] + 16 * plane_index + 4 * k);
		d1 = readf(bsp->arrays[1] + 16 * plane_index + 12);
		axis0 = fabsf(n0[2]) >= fabsf(n0[1]) && fabsf(n0[2]) >= fabsf(n0[0]) ? 2 : fabsf(n0[1]) >= fabsf(n0[0]) ? 1 : 0;
		sign0 = (n0[axis0] > 0.0f) != ((designator & 0x8000) != 0);
		axis1 = fabsf(n1[2]) >= fabsf(n1[1]) && fabsf(n1[2]) >= fabsf(n1[0]) ? 2 : fabsf(n1[1]) >= fabsf(n1[0]) ? 1 : 0;
		sign1 = (n1[axis1] > 0.0f) != ((designator & 0x8000) != 0);
		if (fabsf(n1[axis1]) < 1e-6f)
			continue;
		stack[depth++] = root;
		while (depth > 0)
		{
			unsigned short node = stack[--depth];
			unsigned char *n2;
			unsigned short children[2];
			float q[3] = { 0.0f, 0.0f, 0.0f }, r[3], e, a, b, c, length;
			int c2;

			if ((node & 0x8000) || node >= bsp->counts[4])
				continue;
			if (done[node])
			{
				if (done[node] != (unsigned char)(1 + (i & 0x7F)))
					(*shared)++;
				continue;
			}
			done[node] = (unsigned char)(1 + (i & 0x7F));
			n2 = bsp->arrays[4] + 16 * node;
			/* (the line a u + b v = c: the plane q.x = c, q a at u's axis and b at v's) */
			q[mappings[axis0][sign0][0]] = readf(n2);
			q[mappings[axis0][sign0][1]] = readf(n2 + 4);
			for (j = 0; j < 3; j++)
				r[j] = T[j][0] * q[0] + T[j][1] * q[1] + T[j][2] * q[2];
			e = readf(n2 + 8) + r[0] * offset[0] + r[1] * offset[1] + r[2] * offset[2];
			/* (on the turned plane n1.v = d1: v[axis1] solved and put in) */
			a = r[mappings[axis1][sign1][0]] - r[axis1] * n1[mappings[axis1][sign1][0]] / n1[axis1];
			b = r[mappings[axis1][sign1][1]] - r[axis1] * n1[mappings[axis1][sign1][1]] / n1[axis1];
			c = e - r[axis1] * d1 / n1[axis1];
			length = sqrtf(a * a + b * b);
			if (length > 1e-6f)
			{
				a /= length;
				b /= length;
				c /= length;
			}
			writef(n2, a);
			writef(n2 + 4, b);
			writef(n2 + 8, c);
			children[0] = (unsigned short)read16(n2 + 12);
			children[1] = (unsigned short)read16(n2 + 14);
			for (c2 = 0; c2 < 2; c2++)
			{
				if (!(children[c2] & 0x8000) && depth < 256)
					stack[depth++] = children[c2];
			}
		}
	}
	free(old_planes);
	free(done);
	return TRUE;
}

static boolean prop_collision_turned_wanted;

H3_ALIGN static boolean prop_collision_read(struct build *build, struct prop *prop, unsigned long base, boolean turned,
	float const turn[3][3], float const offset[3], long surfaces, struct collision_bsp *out);

/* (round 6) a render model node's default place: its turn (rows forward,
left, up) and the offset that takes the node's space to the model's */
H3_ALIGN static boolean node_place(struct h3_cache *cache, unsigned long nodes, short node, float turn[3][3], float offset[3], boolean *turned)
{
	unsigned char const *n = h3_cache_at(cache, nodes + 0x60 * node, 0x60);
	float f[3], l[3], u[3], q[3];
	int k;

	if (!n)
		return FALSE;
	for (k = 0; k < 3; k++)
	{
		f[k] = readf(n + 0x2C + 4 * k);
		l[k] = readf(n + 0x38 + 4 * k);
		u[k] = readf(n + 0x44 + 4 * k);
		q[k] = -readf(n + 0x50 + 4 * k);
	}
	*turned = fabsf(f[0] - 1.0f) > 0.001f || fabsf(l[1] - 1.0f) > 0.001f || fabsf(u[2] - 1.0f) > 0.001f;
	offset[0] = f[0] * q[0] + f[1] * q[1] + f[2] * q[2];
	offset[1] = l[0] * q[0] + l[1] * q[1] + l[2] * q[2];
	offset[2] = u[0] * q[0] + u[1] * q[1] + u[2] * q[2];
	for (k = 0; k < 3; k++)
	{
		turn[0][k] = f[k];
		turn[1][k] = l[k];
		turn[2][k] = u[k];
	}
	return TRUE;
}

H3_ALIGN static void prop_collision(struct build *build, struct prop *prop, long collision_tag, long model)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag c, m;
	long region_count, r, node_count = 0, best_surfaces = 0, considered = 0;
	unsigned long regions, nodes = 0, best = 0;
	float best_offset[3] = { 0.0f, 0.0f, 0.0f }, best_turn[3][3];
	boolean best_turned = FALSE;
	int k;

	if (!h3_cache_tag_get(cache, collision_tag, &c) || !h3_cache_block(cache, c.address + 0x20, 0x10, &region_count, &regions))
		return;
	if (h3_cache_tag_get(cache, model, &m))
		h3_cache_block(cache, m.address + H3_MODE_NODES, 0x60, &node_count, &nodes);
	for (r = 0; r < region_count; r++)
	{
		long permutation_count, bsp_count, b;
		unsigned long permutations, bsps;

		if (!h3_cache_block(cache, regions + 0x10 * r + 4, 0x28, &permutation_count, &permutations) || permutation_count < 1 ||
			!h3_cache_block(cache, permutations + 4, 0x64, &bsp_count, &bsps))
		{
			continue;
		}
		for (b = 0; b < bsp_count; b++)
		{
			unsigned long base = bsps + 0x64 * b;
			short node = h3_cache_read16(cache, base);
			long surfaces = (long)h3_cache_read32(cache, base + 4 + 12 * 5);
			float offset[3] = { 0.0f, 0.0f, 0.0f }, turn[3][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
			boolean turned = FALSE;

			considered++;
			if (node >= 0 && node < node_count && !node_place(cache, nodes, node, turn, offset, &turned))
				continue;
			if (prop_collision_turned_wanted && getenv("HALO_H3_GIANT_LOG"))
				platform_log("h3 level: %s: collision region %ld BSP %ld: node %d, %ld surfaces, turned %d (f %.2f %.2f %.2f l %.2f %.2f %.2f u %.2f %.2f %.2f)",
					prop->name, r, b, (int)node, surfaces, (int)turned, turn[0][0], turn[0][1], turn[0][2], turn[1][0], turn[1][1], turn[1][2],
					turn[2][0], turn[2][1], turn[2][2]);
			if ((turned && !prop_collision_turned_wanted) || surfaces <= best_surfaces)
				continue;
			best_surfaces = surfaces;
			best = base;
			best_turned = turned;
			memcpy(best_offset, offset, sizeof(best_offset));
			memcpy(best_turn, turn, sizeof(best_turn));
		}
	}
	prop->collision_bsps_left_out = considered - (best ? 1 : 0);
	if (!best || !prop_collision_read(build, prop, best, best_turned, (float const (*)[3])best_turn, best_offset, best_surfaces, &prop->collision))
		return;
	/* (round 6: a giant's - prop_collision_turned_wanted - other BSPs too,
	each its own node's: the Scarab's legs and turret. HALO_H3_GIANT_LEGS=0:
	its hull alone, as round 5) */
	if (prop_collision_turned_wanted && !(getenv("HALO_H3_GIANT_LEGS") && !atoi(getenv("HALO_H3_GIANT_LEGS"))))
	{
		for (r = 0; r < region_count; r++)
		{
			long permutation_count, bsp_count, b;
			unsigned long permutations, bsps;

			if (!h3_cache_block(cache, regions + 0x10 * r + 4, 0x28, &permutation_count, &permutations) || permutation_count < 1 ||
				!h3_cache_block(cache, permutations + 4, 0x64, &bsp_count, &bsps))
			{
				continue;
			}
			for (b = 0; b < bsp_count; b++)
			{
				unsigned long base = bsps + 0x64 * b;
				short node = h3_cache_read16(cache, base);
				long surfaces = (long)h3_cache_read32(cache, base + 4 + 12 * 5);
				float offset[3] = { 0.0f, 0.0f, 0.0f }, turn[3][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
				boolean turned = FALSE;
				struct collision_bsp *grown;

				if (base == best || surfaces < 4 || node < 0 || node >= node_count)
					continue;
				node_place(cache, nodes, node, turn, offset, &turned);
				grown = realloc(prop->more_collision, (size_t)(prop->more_collision_count + 1) * sizeof(*grown));
				if (!grown)
					break;
				prop->more_collision = grown;
				if (prop_collision_read(build, prop, base, turned, (float const (*)[3])turn, offset, surfaces, &grown[prop->more_collision_count]))
				{
					prop->more_collision_count++;
					prop->collision_bsps_left_out--;
				}
			}
		}
		platform_log("h3 level: %s: %ld more collision BSPs (legs, turret) at their nodes' default places", prop->name, prop->more_collision_count);
	}
}

/* (round 6) one collision BSP of a prop's model read into out, put in the
model's space by its node's default place (turn and offset); FALSE none */
H3_ALIGN static boolean prop_collision_read(struct build *build, struct prop *prop, unsigned long base, boolean turned,
	float const turn[3][3], float const offset[3], long surfaces, struct collision_bsp *out)
{
	static short const mappings[3][2][2] = { { { 2, 1 }, { 1, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 } } };
	struct h3_cache *cache = build->cache;
	int k;

	memset(out, 0, sizeof(*out));
	for (k = 0; k < 8; k++)
	{
		long count;
		unsigned long elements;
		void const *data;

		if (!h3_cache_block(cache, base + 4 + 12 * k, h3_collision_sizes[k], &count, &elements))
			count = 0;
		/* (round 5: read straight into its array - h3_cache_at gives 64 KB
		at most, and the Scarab's hull's arrays are more) */
		data = NULL;
		out->counts[k] = count;
		out->arrays[k] = count ? malloc((unsigned long)count * h3_collision_sizes[k]) : NULL;
		if (count && (!out->arrays[k] ||
			!h3_cache_read(cache, elements, (unsigned long)count * h3_collision_sizes[k], out->arrays[k])))
		{
			if (prop_collision_turned_wanted)
				platform_log("h3 level: %s: its collision BSP's array %d (%ld of %lu bytes) cannot be read", prop->name, k, count,
					h3_collision_sizes[k]);
			collision_free(out);
			return FALSE;
		}
		(void)data;
	}
	if (turned)
	{
		long shared = 0;

		if (!collision_turn(out, (float const (*)[3])turn, offset, &shared))
		{
			platform_log("h3 level: %s: a collision BSP's node is a mirror: none", prop->name);
			collision_free(out);
			return FALSE;
		}
		platform_log("h3 level: %s: a collision BSP (%ld surfaces) is on a turned node: turned into the model's space (%ld 2D nodes shared)",
			prop->name, surfaces, shared);
	}
	else if (offset[0] != 0.0f || offset[1] != 0.0f || offset[2] != 0.0f)
	{
		struct collision_bsp *bsp = out;
		unsigned char *done = calloc(bsp->counts[4] + 1, 1);
		long i;

		for (i = 0; i < bsp->counts[1]; i++)
		{
			unsigned char *plane = bsp->arrays[1] + 16 * i;

			writef(plane + 12, readf(plane + 12) + readf(plane) * offset[0] + readf(plane + 4) * offset[1] +
				readf(plane + 8) * offset[2]);
		}
		for (i = 0; i < bsp->counts[7]; i++)
		{
			unsigned char *vertex = bsp->arrays[7] + 16 * i;

			for (k = 0; k < 3; k++)
				writef(vertex + 4 * k, readf(vertex + 4 * k) + offset[k]);
		}
		/* (each 2D reference's tree, its nodes once: a stack of them) */
		for (i = 0; i < bsp->counts[3] && done; i++)
		{
			unsigned char const *reference = bsp->arrays[3] + 4 * i;
			unsigned short plane_designator = (unsigned short)read16(reference);
			unsigned short root = (unsigned short)read16(reference + 2);
			unsigned char const *plane;
			float n[3], shift[2];
			int axis, sign;
			unsigned short stack[256];
			int depth = 0;

			if ((plane_designator & 0x7FFF) >= bsp->counts[1] || (root & 0x8000))
				continue;
			plane = bsp->arrays[1] + 16 * (plane_designator & 0x7FFF);
			for (k = 0; k < 3; k++)
				n[k] = readf(plane + 4 * k);
			axis = fabsf(n[2]) >= fabsf(n[1]) && fabsf(n[2]) >= fabsf(n[0]) ? 2 : fabsf(n[1]) >= fabsf(n[0]) ? 1 : 0;
			sign = (n[axis] > 0.0f) != ((plane_designator & 0x8000) != 0);
			shift[0] = offset[mappings[axis][sign][0]];
			shift[1] = offset[mappings[axis][sign][1]];
			stack[depth++] = root;
			while (depth > 0)
			{
				unsigned short node = stack[--depth];
				unsigned char *n2;
				unsigned short children[2];
				int c2;

				if ((node & 0x8000) || node >= bsp->counts[4] || done[node])
					continue;
				done[node] = 1;
				n2 = bsp->arrays[4] + 16 * node;
				writef(n2 + 8, readf(n2 + 8) + readf(n2) * shift[0] + readf(n2 + 4) * shift[1]);
				children[0] = (unsigned short)read16(n2 + 12);
				children[1] = (unsigned short)read16(n2 + 14);
				for (c2 = 0; c2 < 2; c2++)
				{
					if (!(children[c2] & 0x8000) && depth < 256)
						stack[depth++] = children[c2];
				}
			}
		}
		free(done);
	}
	return TRUE;
}

/* a prop's render model's shaders asked for */
/* (a main menu lobby character's prop: which lobby's - 1 the custom games', 2 the campaign's; 0 not one) */
H3_ALIGN static short prop_character_variant(struct build *build, struct prop const *prop)
{
	struct h3_cache_tag t;

	if (!build->menu_level)
		return 0;
	if (!strcmp(prop->name, "spartan_cheap") || !strcmp(prop->name, "elite_cheap"))
		return 1;
	if (!strcmp(prop->name, "mp_masterchief") || !strcmp(prop->name, "dervish") || !strcmp(prop->name, "mp_elite"))
		return 2;
	/* (lit per pixel: the assault rifle the Spartans hold too, drawn by the same pass. Not the
	plasma rifles: their plasma's illumination map, asked as a character's, was left unwritten
	and the level not made - they stay this engine's model shader's) */
	if (menu_pixel_light() && !strcmp(prop->name, "assault_rifle") && h3_cache_tag_get(build->cache, prop->object_tag, &t) && t.group_tag == 'weap')
		return 1;
	return 0;
}

H3_ALIGN static void prop_shaders_ask(struct build *build, long model)
{
	long material_count, k;
	unsigned long materials;
	struct h3_cache_tag r;

	if (h3_cache_tag_get(build->cache, model, &r) &&
		h3_cache_block(build->cache, r.address + H3_MODE_MATERIALS, 0x24, &material_count, &materials))
	{
		shader_asked_by_prop = TRUE;
		for (k = 0; k < material_count; k++)
			shader_index(build, h3_cache_reference(build->cache, materials + 0x24 * k));
		/* (the main menu's flag: its cloth's shader with them - prop_model makes the banner) */
		if (build->menu_level && h3_cache_tag_name(build->cache, model) && !strcmp(h3_cache_tag_name(build->cache, model), "objects\\weapons\\multiplayer\\flag\\flag"))
		{
			long cloth = h3_cache_find_tag(build->cache, 'clwd', "objects\\weapons\\multiplayer\\flag\\flag");

			if (cloth != NONE && h3_cache_tag_get(build->cache, cloth, &r))
				shader_index(build, h3_cache_reference(build->cache, r.address + 0xC));
		}
		shader_asked_by_prop = FALSE;
	}
}

/* the scenario's static objects found (scenery at 0xB4, palette 0xC0, 0xB4
each; crates at 0x5BC, palette 0x5C8, 0xB0 each; machines and controls as
gear_find reads them, 0x88 and 0x78 each, but the gear): a placement's
palette at 0, flags at 4 (never placed: 3; not automatically: 0), position
at 8, yaw, pitch and roll at 0x14, scale at 0x20; the objects' render
models' shaders asked for and their collision read */
/* (h3 campaign) an object slot's tag name when it holds a dropship's kind
(props_find): "h3\\dropships\\<its vehicle palette index>", which
h3_campaign.c finds it by in the level and each part made */
H3_ALIGN static boolean slot_dropship_name(struct build const *build, long slot, unsigned long *group, char *text, size_t size)
{
	long key;

	if (slot < 0 || slot >= build->slot_count || (key = build->slot_key[slot]) < 0 || key >= build->key_count ||
		build->keys[key].prop == NONE || !build->props[build->keys[key].prop].dropship_palette)
	{
		return FALSE;
	}
	*group = slot_group(slot);
	snprintf(text, size, "h3\\dropships\\%d", (int)(build->props[build->keys[key].prop].dropship_palette - 1));
	return TRUE;
}

/* (multiplayer round 12, Halo 3 Forge) whether the Map Variant palettes'
kinds no placement makes are made too: a multiplayer map's (scnr type 1)
with Forge on (game.forge); HALO_H3_FORGE_KINDS=0 never */
int config_boolean(char const *name);
H3_ALIGN static boolean h3_forge_kinds_wanted(struct build *build)
{
	if (getenv("HALO_H3_FORGE_KINDS") && !atoi(getenv("HALO_H3_FORGE_KINDS")))
		return FALSE;
	return h3_cache_read16(build->cache, build->scenario) == 1 && config_boolean("game.forge") != 0;
}

/* the main menu's characters posed. Its script makes them when their lobby opens and holds each in
an idle of its graph (custom_animation_loop: the Chief's objects\characters\masterchief\masterchief
"ui:rifle:idle:var2" and the Arbiter's objects\characters\elite\elite "ui:pistol:idle:var1" in the
campaign lobby, the Spartan's "ui:rifle:idle:var3" and the Elite's "ui:dual:idle:var1" in the custom
games lobby), their weapons at their hands' markers (objects_attach). A prop here is one model
drawn where it is placed: its meshes are made in the animation's first frame (the idle's
breathing is not played), each vertex moved by its nodes' ways from the model's default places
to the frame's. HALO_H3_MENU_POSE=0: the models as they are stored, arms out */
static struct { char const *prop, *graph, *animation; } const menu_poses[] =
{
	{ "spartan_cheap", "objects\\characters\\masterchief\\masterchief", "ui:rifle:idle:var3" },
	{ "elite_cheap", "objects\\characters\\elite\\elite", "ui:dual:idle:var1" },
	{ "mp_masterchief", "objects\\characters\\masterchief\\masterchief", "ui:rifle:idle:var2" },
	{ "dervish", "objects\\characters\\elite\\elite", "ui:pistol:idle:var1" },
	{ "mp_elite", "objects\\characters\\elite\\elite", "combat:pistol:idle:var0" },
	/* (the script's "appearance characters": custom_animation_loop chief ... ui:rifle:idle:var1, elite ...
	combat:pistol:idle:var0 - the armour card's bipeds' idles; here the custom games lobby's Spartan's
	and Elite's second pose, shown on the card: h3_menu_characters.c) */
	{ "spartan_cheap card", "objects\\characters\\masterchief\\masterchief", "ui:rifle:idle:var1" },
	{ "elite_cheap card", "objects\\characters\\elite\\elite", "combat:pistol:idle:var0" },
};
/* (a weapon the script puts in a hand: the placement's name, its holder's, the holder's marker) */
static struct { char const *weapon, *holder, *marker; } const menu_held[] =
{
	{ "campaign_ar", "campaign_chief", "right_hand" },
	{ "campaign_pr", "campaign_aribter", "right_hand_elite" },
	{ "custom_ar_01", "custom_chief_01", "right_hand" },
	{ "custom_pr_01", "custom_elite_01", "right_hand_elite" },
	{ "custom_pr_02", "custom_elite_01", "left_hand_elite" },
};

H3_ALIGN static void pose_key(char const *name, char *out, unsigned long size)
{
	unsigned long k;

	for (k = 0; name && name[k] && k + 1 < size; k++)
		out[k] = name[k] == '_' ? ' ' : (char)(name[k] >= 'A' && name[k] <= 'Z' ? name[k] + 32 : name[k]);
	out[k] = 0;
}

H3_ALIGN static void prop_pose(struct build *build, struct prop *prop, long model)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	struct h2_graph_source source;
	struct h3_animation_source *opened = NULL;
	long node_count = 0, graph_node_count = 0, animation_count = 0, jmad, i, n, entry = NONE;
	unsigned long nodes = 0, graph_nodes = 0, animations = 0, group_tag, address;
	struct h2_animation_pose *poses = NULL, *rest = NULL, *posed = NULL;
	unsigned char *sets = NULL;
	char (*keys)[40] = NULL, why[160];
	boolean conjugate = env_float("HALO_H3_MENU_POSE_CONJ", 0.0f) != 0.0f;
	short frames = 0, *model_of_kept = NULL, frame;
	struct h2_animation_pose *rest_local = NULL;
	unsigned w;

	if (!build->menu_level || env_float("HALO_H3_MENU_POSE", 1.0f) == 0.0f)
		return;
	for (w = 0; w < sizeof(menu_poses) / sizeof(menu_poses[0]) && strcmp(prop->name, menu_poses[w].prop); w++)
		;
	if (w == sizeof(menu_poses) / sizeof(menu_poses[0]))
		return;
	jmad = h3_cache_find_tag(cache, 'jmad', menu_poses[w].graph);
	why[0] = 0;
	if (jmad == NONE || !h3_cache_tag_get(cache, model, &t) ||
		!h3_cache_block(cache, t.address + H3_MODE_NODES, 0x60, &node_count, &nodes) || node_count < 1 || node_count > 255 ||
		!(opened = h3_animation_source_open(cache, jmad, &source, why, sizeof(why))))
	{
		platform_log("h3 level: %s: not posed (graph %ld, %ld nodes): %s", prop->name, jmad, node_count, why);
		return;
	}
	if (!source.tag_get(source.context, jmad, &group_tag, &address) ||
		!source.block(source.context, address + source.layout->nodes, source.layout->node_size, &graph_node_count, &graph_nodes) ||
		!source.block(source.context, address + source.layout->animations, source.layout->animation_size, &animation_count, &animations) ||
		graph_node_count < 1 || graph_node_count > 255)
	{
		goto done;
	}
	for (i = 0; i < animation_count && entry == NONE; i++)
	{
		unsigned char const *e = source.at(source.context, animations + source.layout->animation_size * (unsigned long)i, source.layout->animation_size);
		char text[64] = "";
		unsigned long id = 0;

		if (!e)
			continue;
		memcpy(&id, e, 4);
		memcpy(&frames, e + source.layout->a_frames, 2);
		source.string(source.context, id, text, sizeof(text));
		if (!strcmp(text, menu_poses[w].animation))
			entry = i;
	}
	rest = calloc((size_t)node_count, sizeof(*rest));
	posed = calloc((size_t)node_count, sizeof(*posed));
	keys = calloc((size_t)node_count, sizeof(*keys));
	sets = calloc((size_t)graph_node_count + 1, 1);
	if (entry == NONE || frames < 1 || frames > 4096 || !rest || !posed || !keys || !sets ||
		!(poses = calloc((size_t)frames * (size_t)graph_node_count, sizeof(*poses))))
	{
		platform_log("h3 level: %s: not posed: %s not in %s (%ld animations)", prop->name, menu_poses[w].animation, menu_poses[w].graph, animation_count);
		goto done;
	}
	/* the model's nodes' default places (their own, by their parents) */
	for (n = 0; n < node_count; n++)
	{
		unsigned char const *node = h3_cache_at(cache, nodes + 0x60 * (unsigned long)n, 0x60);
		int c;

		rest[n].rotation[3] = 1.0f;
		rest[n].scale = 1.0f;
		if (!node)
			continue;
		pose_key(h3_cache_string(cache, read32(node)), keys[n], sizeof(keys[n]));
		for (c = 0; c < 3; c++)
			rest[n].translation[c] = readf(node + 0xC + 4 * c);
		for (c = 0; c < 4; c++)
			rest[n].rotation[c] = readf(node + 0x18 + 4 * c);
		posed[n] = rest[n];
	}
	/* the graph's nodes at rest as the model's of their names, then the animation over them */
	{
		short *model_of = calloc((size_t)graph_node_count, sizeof(short));
		long f;
		struct h2_animation_data d;

		if (!model_of)
			goto done;
		for (i = 0; i < graph_node_count; i++)
		{
			unsigned char const *c = source.at(source.context, graph_nodes + source.layout->node_size * (unsigned long)i, source.layout->node_size);
			char text[64] = "", key[40];
			unsigned long id = 0;

			model_of[i] = NONE;
			poses[i].rotation[3] = 1.0f;
			poses[i].scale = 1.0f;
			if (c)
				memcpy(&id, c, 4);
			source.string(source.context, id, text, sizeof(text));
			pose_key(text, key, sizeof(key));
			for (n = 0; n < node_count; n++)
			{
				if (!strcmp(key, keys[n]))
				{
					model_of[i] = (short)n;
					poses[i] = rest[n];
				}
			}
			for (f = 1; f < frames; f++)
				poses[f * graph_node_count + i] = poses[i];
		}
		if (!source.animation_data(source.context, animations + source.layout->animation_size * (unsigned long)entry, &d) || !d.bytes ||
			!h2_animation_blocks_decode(poses, sets, (short)graph_node_count, frames, d.bytes, d.static_size, d.animated_size, d.static_flags,
				d.animated_flags))
		{
			platform_log("h3 level: %s: not posed: %s not decoded", prop->name, menu_poses[w].animation);
			free(model_of);
			goto done;
		}
		for (i = 0, f = 0; i < graph_node_count; i++)
		{
			if (model_of[i] != NONE)
				posed[model_of[i]] = poses[i], f++;
		}
		platform_log("h3 level: %s posed in %s (%d frames; %ld of its %ld nodes are the graph's)", prop->name, menu_poses[w].animation, (int)frames,
			f, node_count);
		model_of_kept = model_of;
	}
	prop->skin = calloc((size_t)node_count, sizeof(*prop->skin));
	prop->posed = calloc((size_t)node_count, sizeof(*prop->posed));
	prop->skin_frames = calloc((size_t)node_count * (size_t)frames, sizeof(*prop->skin_frames));
	prop->posed_frames = calloc((size_t)node_count * (size_t)frames, sizeof(*prop->posed_frames));
	rest_local = calloc((size_t)node_count, sizeof(*rest_local));
	if (!prop->skin || !prop->posed || !prop->skin_frames || !prop->posed_frames || !rest_local || !model_of_kept)
	{
		free(prop->skin);
		free(prop->posed);
		free(prop->skin_frames);
		free(prop->posed_frames);
		prop->skin = prop->posed = prop->skin_frames = prop->posed_frames = NULL;
		goto done;
	}
	memcpy(rest_local, rest, (size_t)node_count * sizeof(*rest));
	/* each node's place in the model's space, at rest and in each frame of the idle (a parent
	comes before its children), and the way from one to the other; the first frame's the made
	model's (the others' played on it: h3_menu_characters.c) */
	for (frame = -1; frame < frames; frame++)
	{
		struct h2_animation_pose *all = frame < 0 ? rest : posed;

		if (frame >= 0)
		{
			memcpy(posed, rest_local, (size_t)node_count * sizeof(*posed));
			for (i = 0; i < graph_node_count; i++)
				if (model_of_kept[i] != NONE)
					posed[model_of_kept[i]] = poses[(long)frame * graph_node_count + i];
		}
		for (n = 0; n < node_count; n++)
		{
			unsigned char const *node = h3_cache_at(cache, nodes + 0x60 * (unsigned long)n, 0x60);
			short parent = node ? read16(node + 4) : NONE;
			struct h2_animation_pose world = all[n];
			int c;

			/* (the stored rotations turn a node's own axes as they are - with their inverses the
			figure came out knotted; tests: HALO_H3_MENU_POSE_CONJ=1) */
			for (c = 0; c < 3 && conjugate; c++)
				world.rotation[c] = -world.rotation[c];
			if (parent >= 0 && parent < n)
			{
				float own[4], turned[3];

				memcpy(own, world.rotation, sizeof(own));
				pose_product(all[parent].rotation, own, world.rotation);
				pose_turn(all[parent].rotation, all[n].translation, turned);
				for (c = 0; c < 3; c++)
					world.translation[c] = all[parent].translation[c] + turned[c];
			}
			all[n] = world;
			if (frame >= 0)
			{
				float inverse[4] = { -rest[n].rotation[0], -rest[n].rotation[1], -rest[n].rotation[2], rest[n].rotation[3] }, turned[3];
				float *skin = prop->skin_frames[(long)frame * node_count + n], *place = prop->posed_frames[(long)frame * node_count + n];

				pose_product(posed[n].rotation, inverse, skin + 3);
				pose_turn(skin + 3, rest[n].translation, turned);
				for (c = 0; c < 3; c++)
					skin[c] = posed[n].translation[c] - turned[c];
				memcpy(place, posed[n].translation, 12);
				memcpy(place + 3, posed[n].rotation, 16);
			}
		}
	}
	memcpy(prop->skin, prop->skin_frames, (size_t)node_count * sizeof(*prop->skin));
	memcpy(prop->posed, prop->posed_frames, (size_t)node_count * sizeof(*prop->posed));
	prop->frame_count = frames;
	prop->skin_count = node_count;
done:
	free(poses);
	free(rest);
	free(posed);
	free(keys);
	free(sets);
	free(model_of_kept);
	free(rest_local);
	h3_animation_source_close(opened);
}

/* a posed prop's marker's place in its model's space (its node's in the pose, then the marker's
own): FALSE if it has none of the name */
/* (the marker prop_marker found last: its node and its own place on it - a held weapon follows
it through the idle, h3_menu_characters.c) */
static int prop_marker_node;
static float prop_marker_own[7];

H3_ALIGN static long sky_model(struct build *build);

/* a marker of the level's sky model by its name (its string id): its place and turn (i j k w) in the
sky's own space - the sky stands at the world's origin, its one node still. The main menu's far
objects are held at such markers (below) */
H3_ALIGN static boolean sky_marker(struct build *build, unsigned long name, float *place)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long group_count, marker_count, i;
	unsigned long groups, markers;
	unsigned char const *c;
	int k;

	if (!name || !h3_cache_tag_get(cache, sky_model(build), &t) || !h3_cache_block(cache, t.address + 0x3C, 0x10, &group_count, &groups))
		return FALSE;
	for (i = 0; i < group_count; i++)
	{
		if (h3_cache_read32(cache, groups + 0x10 * (unsigned long)i) != name ||
			!h3_cache_block(cache, groups + 0x10 * (unsigned long)i + 4, 0x24, &marker_count, &markers) || marker_count < 1 ||
			!(c = h3_cache_at(cache, markers, 0x24)))
		{
			continue;
		}
		for (k = 0; k < 3; k++)
			place[k] = readf(c + 4 + 4 * k);
		for (k = 0; k < 4; k++)
			place[3 + k] = readf(c + 0x10 + 4 * k);
		return TRUE;
	}
	return FALSE;
}

H3_ALIGN static boolean prop_marker(struct build *build, struct prop const *prop, char const *marker, float *place)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t, h;
	long group_count, i;
	unsigned long groups;
	char wanted[40];

	if (!prop->posed || !h3_cache_tag_get(cache, prop->object_tag, &t) || !h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &h) ||
		!h3_cache_tag_get(cache, h3_cache_reference(cache, h.address), &t) ||
		!h3_cache_block(cache, t.address + 0x3C, 0x10, &group_count, &groups))
	{
		return FALSE;
	}
	pose_key(marker, wanted, sizeof(wanted));
	for (i = 0; i < group_count; i++)
	{
		char key[40];
		long marker_count;
		unsigned long markers;
		unsigned char const *c;
		float own[7], turned[3];
		int k, node;

		pose_key(h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)i)), key, sizeof(key));
		if (strcmp(key, wanted) || !h3_cache_block(cache, groups + 0x10 * (unsigned long)i + 4, 0x24, &marker_count, &markers) || marker_count < 1 ||
			!(c = h3_cache_at(cache, markers, 0x24)))
		{
			continue;
		}
		node = c[2];
		if (node >= prop->skin_count)
			continue;
		for (k = 0; k < 3; k++)
			own[k] = readf(c + 4 + 4 * k);
		for (k = 0; k < 4; k++)
			own[3 + k] = readf(c + 0x10 + 4 * k);
		for (k = 0; k < 3 && env_float("HALO_H3_MENU_POSE_CONJ", 0.0f) != 0.0f; k++)
			own[3 + k] = -own[3 + k];
		prop_marker_node = node;
		memcpy(prop_marker_own, own, sizeof(prop_marker_own));
		pose_turn(prop->posed[node] + 3, own, turned);
		for (k = 0; k < 3; k++)
			place[k] = prop->posed[node][k] + turned[k];
		pose_product(prop->posed[node] + 3, own + 3, place + 3);
		return TRUE;
	}
	return FALSE;
}

H3_ALIGN static void props_find(struct build *build)
{
	static struct { unsigned long placements, palette, size; } const blocks[] = {
		{ H3_SCNR_SCENERY, H3_SCNR_SCENERY_PALETTE, 0xB4 },
		{ 0x5BC, 0x5C8, 0xB0 },
		{ H3_SCNR_MACHINES, H3_SCNR_MACHINE_PALETTE, 0x88 },
		{ 0x168, 0x174, 0x78 },
		/* (Halo 3's equipment - the bubble shield, regenerator, power drainer,
		trip mine, grav lift, radar jammer, flare, deployable cover: objects of
		objects\equipment\ -: drawn where the map places it, Halo 3's own model,
		nothing to bump into. This engine has no equipment to carry and deploy:
		it is a thing to see, not yet to use. Before, the placement was left
		out. HALO_H3_EQUIPMENT=0: as before) */
		{ H3_SCNR_EQUIPMENT, H3_SCNR_EQUIPMENT_PALETTE, 0x8C },
		/* (the main menu's alone: its lobbies' characters - bipeds - and what they hold - weapons -,
		made by its script: prop_pose) */
		{ 0xCC, 0xD8, 0x74 },
		{ H3_SCNR_WEAPONS, H3_SCNR_WEAPON_PALETTE, 0xA8 },
	};
	struct h3_cache *cache = build->cache;
	unsigned b;
	long i, total = 0, equipment = 0;

	h3_menu_characters_reset();
	h3_menu_scene_storm_part(NONE, 0, 0.0f, 0, NULL, NULL);
	/* (the lobbies' lights for their characters: h3_object_light.c asks h3_menu_characters.c) */
	{
		struct menu_light lights[16];
		long light_count = build->menu_level ? menu_lights_read(build, lights, 16) : 0, l;

		h3_menu_character_lights_reset();
		for (l = 0; l < light_count; l++)
			h3_menu_character_light_add(lights[l].set, lights[l].position, lights[l].travel);
	}

	boolean menu_level = build->menu_level;

	build->props = NULL;
	build->prop_count = 0;
	h3_equipment_clear();
	if (getenv("HALO_H3_NO_PROPS"))
		return;
	for (b = 0; b < sizeof(blocks) / sizeof(blocks[0]); b++)
	{
		long count, palette_count;
		unsigned long placements, palette;

		if (!h3_cache_block(cache, build->scenario + H3_SCNR(blocks[b].placements), blocks[b].size, &count, &placements) ||
			!h3_cache_block(cache, build->scenario + H3_SCNR(blocks[b].palette), 0x10, &palette_count, &palette))
		{
			continue;
		}
		for (i = 0; i < count; i++)
		{
			unsigned char e[0x24];
			short index;
			long object, model, p;
			struct h3_cache_tag t, h;
			struct prop *prop = NULL;
			struct prop_placement *placement;
			short equipment_kind = NONE;
			long equipment_deployed = NONE;
			char object_name[32] = "";
			boolean character = blocks[b].placements == 0xCC || blocks[b].placements == H3_SCNR_WEAPONS;

			if (character && (!menu_level || env_float("HALO_H3_MENU_CHARACTERS", 1.0f) == 0.0f))
				break;
			if (!h3_cache_read(cache, placements + blocks[b].size * i, 0x24, e))
				continue;
			index = read16(e);
			/* (the object's name: the scenario's object names, 0xA8, 0x24 each) */
			if (menu_level)
			{
				long name_count;
				unsigned long names;
				short name_index = read16(e + 2);

				if (h3_cache_block(cache, build->scenario + H3_SCNR(0xA8), 0x24, &name_count, &names) && name_index >= 0 && name_index < name_count)
				{
					h3_cache_read(cache, names + 0x24 * (unsigned long)name_index, sizeof(object_name) - 1, object_name);
					object_name[sizeof(object_name) - 1] = 0;
				}
			}
			if (character && strncmp(object_name, "campaign_", 9) && strncmp(object_name, "custom_", 7))
				continue;
			/* (ODST: a machine the mission's script creates at the start - Coastal
			Highway's start is on the lift that rises from Data Hive, created by
			its script, not placed automatically: with none the player fell.
			Such a machine right under the first starting location is placed.
			HALO_ODST_START_MACHINE=0: as before) */
			boolean under_start = h3_odst && blocks[b].placements == H3_SCNR_MACHINES && build->start_known &&
				(read32(e + 4) & 0x9) == 1 && env_float("HALO_ODST_START_MACHINE", 1.0f) != 0.0f &&
				fabsf(readf(e + 8) - build->start_point[0]) < 1.5f && fabsf(readf(e + 12) - build->start_point[1]) < 1.5f &&
				readf(e + 16) <= build->start_point[2] + 0.2f && readf(e + 16) > build->start_point[2] - 2.0f;

			/* (the main menu's Forge scene - its warthog and monitor beside the
			editor camera - is made by the menu's script, not placed: with
			none the Forge item showed bare ground. Its "cheap" scenery placed
			(not the second cruiser, the script's swap for the digging one).
			HALO_H3_MENU_PROPS=0: as before) */
			if (character)
				under_start = TRUE;
			if (!under_start && menu_level && blocks[b].placements == H3_SCNR_SCENERY && (read32(e + 4) & 0x9) == 1 &&
				index >= 0 && index < palette_count && env_float("HALO_H3_MENU_PROPS", 1.0f) != 0.0f)
			{
				char const *what = h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * index));

				if (what && strstr(what, "levels\\ui\\mainmenu\\objects\\") && !strstr(what, "cruiser"))
				{
					under_start = TRUE;
					platform_log("h3 level: the main menu's %s (script-created) placed", what);
				}
			}
			if (under_start && !menu_level)
				platform_log("h3 level: the machine under the player's start (script-created) placed: %s",
					h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * index)));
			if (getenv("HALO_H3_PROP_LOG") && index >= 0 && index < palette_count)
				platform_log("h3 level: prop placement %lx[%ld] %s flags %lx at %.1f %.1f %.1f", blocks[b].placements, i,
					h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * index)), (unsigned long)read32(e + 4),
					readf(e + 8), readf(e + 12), readf(e + 16));
			if (index < 0 || index >= palette_count || ((read32(e + 4) & 0x9) && !under_start))
				continue;
			object = h3_cache_reference(cache, palette + 0x10 * index);
			if (!h3_cache_tag_get(cache, object, &t) || !h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &h))
			{
				if (getenv("HALO_H3_PROP_LOG"))
					platform_log("h3 level: prop placement %lx[%ld]: no object or model of it", blocks[b].placements, i);
				continue;
			}
			if (blocks[b].placements == H3_SCNR_EQUIPMENT)
			{
				char const *path = h3_cache_tag_name(cache, object);

				/* (not the grenades and powerups: the netgame items') */
				if (!path || !strstr(path, "objects\\equipment\\") || (getenv("HALO_H3_EQUIPMENT") && !atoi(getenv("HALO_H3_EQUIPMENT"))))
					continue;
				equipment++;
				equipment_kind = h3_equipment_gather(cache, object, &equipment_deployed);
			}
			/* (the gear: gear_find's) */
			if (blocks[b].placements == H3_SCNR_MACHINES && build->gear.found && h3_cache_read16(cache, t.address + 0x190) == 2)
				continue;
			model = h3_cache_reference(cache, h.address);
			for (p = 0; p < build->prop_count; p++)
			{
				if (build->props[p].object_tag == object)
					prop = &build->props[p];
			}
			if (!prop)
			{
				struct prop *grown;

				if (!prop_wanted(build, object, model))
				{
					if (getenv("HALO_H3_PROP_LOG"))
						platform_log("h3 level: prop placement %lx[%ld]: not wanted (model %s)", blocks[b].placements, i, h3_cache_tag_name(cache, model));
					continue;
				}
				grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown));
				if (!grown)
					continue;
				build->props = grown;
				prop = &build->props[build->prop_count++];
				memset(prop, 0, sizeof(*prop));
				prop->object_tag = object;
				snprintf(prop->name, sizeof(prop->name), "%s", tag_short_name(h3_cache_tag_name(cache, object)));
				if (blocks[b].placements != H3_SCNR_EQUIPMENT)
					prop_collision(build, prop, h3_cache_reference(cache, h.address + 0x10), model);
				prop->equipment_kind = (short)(equipment_kind + 1);
				if (blocks[b].placements != 0xCC)
					prop_shaders_ask(build, model);
				/* (round 12: a prop the per-pixel pass draws with the characters - the Spartans' assault rifle,
				prop_character_variant - has its materials made again as a character's when its model is made, after
				the bitmaps are read; those found the plain materials' maps until a character's maps stopped taking the
				environment's share (shader_for). Asked as a character's here too, so that its maps are read) */
				if (blocks[b].placements != 0xCC && prop_character_variant(build, prop) != 0)
				{
					shader_asked_by_character = TRUE;
					character_light_set = prop_character_variant(build, prop);
					prop_shaders_ask(build, model);
					character_light_set = 0;
					shader_asked_by_character = FALSE;
				}
				if (blocks[b].placements == 0xCC)
				{
					/* (asked again as a character's: its maps made in the armour's colour) */
					shader_asked_by_character = TRUE;
					/* (round 6 made the campaign lobby's Chief's maps at 0.27 of the others' - he stood in
					this engine's own object light, five times the custom games lobby's. He is lit by his
					lobby's light now (h3_object_light.c), as the others: 1. HALO_H3_MENU_CAMPAIGN_ARMOR) */
					character_armor_gain = !strcmp(prop->name, "mp_masterchief") ? env_float("HALO_H3_MENU_CAMPAIGN_ARMOR", 1.0f) : 1.0f;
					character_light_set = prop_character_variant(build, prop);
					/* (the campaign lobby's Chief is the Chief, not the player's Spartan: his armour in his
					object's own change colours - the object's change colours block, 0xD4, 0x18 each; its
					initial permutations, 0x20 each: a weight, a colour's lower bound at 4 -: the first of
					the primary's and of the secondary's, olive 0.23 0.25 0.14 and 0.17 0.18 0.12. Before:
					the player's steel. HALO_H3_MENU_CHIEF_COLORS=0: as before) */
					character_colours_set = FALSE;
					if (character_light_set == 2 && env_float("HALO_H3_MENU_CHIEF_COLORS", 1.0f) != 0.0f)
					{
						long colour_count = 0, c2;
						unsigned long colours_at = 0;

						if (h3_cache_block(cache, t.address + 0xD4, 0x18, &colour_count, &colours_at) && colour_count >= 2)
						{
							character_colours_set = TRUE;
							for (c2 = 0; c2 < 2; c2++)
							{
								long permutation_count = 0;
								unsigned long permutations_at = 0;
								unsigned char const *first;

								if (!h3_cache_block(cache, colours_at + 0x18 * (unsigned long)c2, 0x20, &permutation_count, &permutations_at) ||
									permutation_count < 1 || !(first = h3_cache_at(cache, permutations_at, 0x20)))
								{
									character_colours_set = FALSE;
									break;
								}
								character_colours[c2][0] = readf(first + 4);
								character_colours[c2][1] = readf(first + 8);
								character_colours[c2][2] = readf(first + 12);
							}
							if (character_colours_set)
								platform_log("h3 level: %s: its own change colours %.2f %.2f %.2f and %.2f %.2f %.2f", prop->name, character_colours[0][0],
									character_colours[0][1], character_colours[0][2], character_colours[1][0], character_colours[1][1], character_colours[1][2]);
						}
					}
					prop_shaders_ask(build, model);
					character_colours_set = FALSE;
					character_light_set = 0;
					character_armor_gain = 1.0f;
					shader_asked_by_character = FALSE;
					prop_pose(build, prop, model);
					/* (the player's characters: the card's pose too. HALO_H3_MENU_CARD_POSE=0: the lobby's on the card, round 8's) */
					if (prop->skin_frames && (!strcmp(prop->name, "spartan_cheap") || !strcmp(prop->name, "elite_cheap")) &&
						env_float("HALO_H3_MENU_CARD_POSE", 1.0f) != 0.0f)
					{
						struct prop card;

						memset(&card, 0, sizeof(card));
						card.object_tag = prop->object_tag;
						snprintf(card.name, sizeof(card.name), "%s card", prop->name);
						prop_pose(build, &card, model);
						if (card.skin_frames && card.posed_frames && card.skin_count == prop->skin_count && card.frame_count > 1)
						{
							prop->card_skin_frames = card.skin_frames;
							prop->card_posed_frames = card.posed_frames;
							prop->card_frame_count = card.frame_count;
						}
						else
						{
							free(card.skin_frames);
							free(card.posed_frames);
						}
						free(card.skin);
						free(card.posed);
					}
				}
				/* (what the equipment deploys - the map's own deployed
				object, placed nowhere: a prop of no placements, made a
				scenery kind h3_equipment.c makes objects of; its collision
				the object's own where the equipment wants it - the cover's)
				HALO_H3_EQUIPMENT_USE=0: as before, the pickups only seen */
				if (equipment_kind != NONE && equipment_deployed != NONE)
				{
					struct h3_cache_tag dt, dh;
					long dm, q;
					boolean known = FALSE;

					for (q = 0; q < build->prop_count; q++)
					{
						struct prop *placed = &build->props[q];

						if (placed->object_tag != equipment_deployed)
							continue;
						known = TRUE;
						/* (the deployed object placed in the level by itself as
						well - Crow's Nest's cover -: that kind is the one
						deployed. HALO_H3_EQUIPMENT_PLACED_DEPLOYED=0: as before,
						such an equipment cannot be used) */
						if (!placed->equipment_kind && !(getenv("HALO_H3_EQUIPMENT_PLACED_DEPLOYED") &&
							!atoi(getenv("HALO_H3_EQUIPMENT_PLACED_DEPLOYED"))) &&
							h3_cache_tag_get(cache, equipment_deployed, &dt) &&
							h3_cache_tag_get(cache, h3_cache_reference(cache, dt.address + 0x34), &dh))
						{
							dm = h3_cache_reference(cache, dh.address);
							placed->equipment_kind = (short)(equipment_kind + 1);
							placed->equipment_role = 1;
							if (h3_equipment_deployed_collides(equipment_kind) && !placed->collision.counts[0])
								prop_collision(build, placed, h3_cache_reference(cache, dh.address + 0x10), dm);
						}
					}
					if (!known && h3_cache_tag_get(cache, equipment_deployed, &dt) &&
						h3_cache_tag_get(cache, h3_cache_reference(cache, dt.address + 0x34), &dh) &&
						prop_wanted(build, equipment_deployed, dm = h3_cache_reference(cache, dh.address)) &&
						(grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown))) != NULL)
					{
						struct prop *deployed;

						build->props = grown;
						prop = &build->props[build->prop_count - 1];
						deployed = &build->props[build->prop_count++];
						memset(deployed, 0, sizeof(*deployed));
						deployed->object_tag = equipment_deployed;
						snprintf(deployed->name, sizeof(deployed->name), "%s", tag_short_name(h3_cache_tag_name(cache, equipment_deployed)));
						deployed->equipment_kind = (short)(equipment_kind + 1);
						deployed->equipment_role = 1;
						if (h3_equipment_deployed_collides(equipment_kind))
							prop_collision(build, deployed, h3_cache_reference(cache, dh.address + 0x10), dm);
						prop_shaders_ask(build, dm);
					}
				}
			}
			placement = realloc(prop->placements, (prop->placement_count + 1) * sizeof(*placement));
			if (!placement)
				continue;
			prop->placements = placement;
			placement = &prop->placements[prop->placement_count++];
			memcpy(placement->position, e + 8, 12);
			memcpy(placement->angles, e + 0x14, 12);
			placement->scale = readf(e + 0x20);
			if (!(placement->scale > 0.01f && placement->scale < 100.0f))
				placement->scale = 1.0f;
			snprintf(placement->name, sizeof(placement->name), "%s", object_name);
			placement->basis_set = FALSE;
			/* (the main menu's far objects are children of its sky: a placement names its parent object
			(0x46, an object name's index) and the parent's marker (0x48, a string id) - the storm, the
			Ark, its clouds, the Forerunner ship and the cruisers each name "sky" and a marker of the sky's
			model (storm 2470.7 -182.4 521.5, ark 2451.8 -174.8 -308.5, clouds_ark, forerunner_ship,
			ship_1). Halo 3 holds a child at its parent's marker, whatever its own placement says (the
			storm's, 500 -49.7 -122.2, put the camera inside its eye; at the marker it stands 2500 units
			off and 520 up, as the 360's captures show it: the inner ring's hole 14 degrees up and 9 wide
			from the tracks' start). The scenery and machine placements only; the sky at the origin.
			HALO_H3_MENU_SKY_MARKERS=0: where placed, rounds 1-9) */
			if (menu_level && (blocks[b].placements == H3_SCNR_SCENERY || blocks[b].placements == H3_SCNR_MACHINES) &&
				env_float("HALO_H3_MENU_SKY_MARKERS", 1.0f) != 0.0f)
			{
				unsigned char parent[8];
				long sky_count;
				unsigned long skies;
				float place[7];

				if (h3_cache_read(cache, placements + blocks[b].size * i + 0x44, 8, parent) && read16(parent + 2) >= 0 &&
					h3_cache_block(cache, build->scenario + H3_SCNR(H3_SCNR_SKIES), 0x14, &sky_count, &skies) && sky_count >= 1 &&
					h3_cache_read16(cache, skies + 0x10) == read16(parent + 2) && sky_marker(build, read32(parent + 4), place))
				{
					static float const axes[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
					int a;

					platform_log("h3 level: %s is held at the sky's marker %s: %.1f %.1f %.1f (placed at %.1f %.1f %.1f), turn %.3f %.3f %.3f %.3f", object_name,
						h3_cache_string(cache, read32(parent + 4)), place[0], place[1], place[2], placement->position[0], placement->position[1],
						placement->position[2], place[3], place[4], place[5], place[6]);
					memcpy(placement->position, place, 12);
					for (a = 0; a < 3; a++)
						pose_turn(place + 3, axes[a], placement->basis + 3 * a);
					placement->basis_set = TRUE;
					h3_menu_scene_held(object_name, placement->position, placement->basis);
				}
			}
			/* (a weapon the menu's script puts in a hand: at its holder's marker in the holder's pose) */
			if (character && blocks[b].placements == H3_SCNR_WEAPONS)
			{
				unsigned w;
				long q, j;

				for (w = 0; w < sizeof(menu_held) / sizeof(menu_held[0]) && strcmp(object_name, menu_held[w].weapon); w++)
					;
				for (q = 0; w < sizeof(menu_held) / sizeof(menu_held[0]) && q < build->prop_count; q++)
				{
					for (j = 0; j < build->props[q].placement_count; j++)
					{
						struct prop_placement const *holder = &build->props[q].placements[j];
						float place[7], cy, sy, cp, sp, cr, sr, m[9];
						static float const axes[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
						int a, c;

						if (strcmp(holder->name, menu_held[w].holder) || !prop_marker(build, &build->props[q], menu_held[w].marker, place))
							continue;
						cy = cosf(holder->angles[0]), sy = sinf(holder->angles[0]);
						cp = cosf(holder->angles[1]), sp = sinf(holder->angles[1]);
						cr = cosf(holder->angles[2]), sr = sinf(holder->angles[2]);
						/* (the holder's axes - forward, left, up -, as the placements' matrix below) */
						m[0] = cy * cp; m[1] = sy * cr - cy * sp * sr; m[2] = cy * sp * cr + sy * sr;
						m[3] = -(sy * cp); m[4] = sy * sp * sr + cy * cr; m[5] = cy * sr - sy * sp * cr;
						m[6] = -sp; m[7] = -(cp * sr); m[8] = cp * cr;
						if (env_float("HALO_H3_MENU_HOLDER_YAW", 1.0f) != 0.0f)
						{
							/* (a yaw alone, the engine's: forward cos sin, left -sin cos) */
							m[0] = cy; m[1] = sy; m[2] = 0.0f; m[3] = -sy; m[4] = cy; m[5] = 0.0f; m[6] = 0.0f; m[7] = 0.0f; m[8] = 1.0f;
						}
						for (c = 0; c < 3; c++)
							placement->position[c] = holder->position[c] + holder->scale * (place[0] * m[c] + place[1] * m[3 + c] + place[2] * m[6 + c]);
						for (a = 0; a < 3; a++)
						{
							float turned[3];

							pose_turn(place + 3, axes[a], turned);
							for (c = 0; c < 3; c++)
								placement->basis[3 * a + c] = turned[0] * m[c] + turned[1] * m[3 + c] + turned[2] * m[6 + c];
						}
						placement->basis_set = TRUE;
						placement->scale = holder->scale;
						h3_menu_character_held(build->props[q].name, prop_marker_node, prop_marker_own, holder->position, m, holder->scale,
							placement->position);
						platform_log("h3 level: %s held by %s at its %s: %.2f %.2f %.2f", object_name, menu_held[w].holder, menu_held[w].marker,
							placement->position[0], placement->position[1], placement->position[2]);
					}
				}
			}
			total++;
		}
	}
	/* (h3 campaign: the scenario's dropships - the vehicle palette's Phantom
	and Pelican, which h3_vehicles.c does not make -: props of no placements,
	made scenery kinds h3_campaign.c places as the scripts place their
	squads. HALO_H3_DROPSHIPS=0: none, as before) */
	if (!(getenv("HALO_H3_DROPSHIPS") && !atoi(getenv("HALO_H3_DROPSHIPS"))))
	{
		long count;
		unsigned long palette;

		if (h3_cache_block(cache, build->scenario + H3_SCNR(0xF0), 0x10, &count, &palette))
		{
			for (i = 0; i < count && i < 64; i++)
			{
				long object = h3_cache_reference(cache, palette + 0x10 * (unsigned long)i), model;
				char const *path = object != NONE ? h3_cache_tag_name(cache, object) : NULL;
				struct h3_cache_tag t, h;
				struct prop *grown, *prop;

				if (!path || (strcmp(path, "objects\\vehicles\\phantom\\phantom") && strcmp(path, "objects\\vehicles\\pelican\\pelican")) ||
					!h3_cache_tag_get(cache, object, &t) || !h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &h))
				{
					continue;
				}
				model = h3_cache_reference(cache, h.address);
				if (!prop_wanted(build, object, model) || !(grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown))))
					continue;
				build->props = grown;
				prop = &build->props[build->prop_count++];
				memset(prop, 0, sizeof(*prop));
				prop->object_tag = object;
				snprintf(prop->name, sizeof(prop->name), "%s", tag_short_name(path));
				prop->dropship_palette = (short)(i + 1);
				prop_shaders_ask(build, model);
			}
		}
	}
	/* (multiplayer round 12, Halo 3 Forge: the Map Variant scenery,
	teleporter and equipment palettes' kinds no placement makes - Halo 3
	Forge's boxes, walls, barricades, fusion coils, bubble shields... -: props
	of no placements, made kinds Forge spawns (h3_forge.h). Only on a
	multiplayer map (scnr type 1) with Forge on (game.forge);
	HALO_H3_FORGE_KINDS=0: none) */
	if (h3_forge_kinds_wanted(build))
	{
		static unsigned long const forge_palettes[] = { 0x204, 0x210, 0x1F8 };
		unsigned f;
		long added = 0;

		for (f = 0; f < sizeof(forge_palettes) / sizeof(forge_palettes[0]); f++)
		{
			long count;
			unsigned long palette;

			if (!h3_cache_block(cache, build->scenario + H3_SCNR(forge_palettes[f]), 0x1C, &count, &palette))
				continue;
			for (i = 0; i < count && i < 128; i++)
			{
				long object = h3_cache_reference(cache, palette + 0x1C * (unsigned long)i), model, p, deployed = NONE;
				char const *path = object != NONE ? h3_cache_tag_name(cache, object) : NULL;
				struct h3_cache_tag t, h;
				struct prop *grown, *prop;
				short kind = NONE;
				boolean known = FALSE;

				for (p = 0; p < build->prop_count; p++)
					known = known || build->props[p].object_tag == object;
				if (known || !path || !h3_cache_tag_get(cache, object, &t) ||
					!h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &h))
				{
					continue;
				}
				if (forge_palettes[f] == 0x1F8)
				{
					/* (equipment: Halo 3's to carry and deploy only - not the
					grenades and powerups, the netgame items') */
					if (!strstr(path, "objects\\equipment\\") || (getenv("HALO_H3_EQUIPMENT") && !atoi(getenv("HALO_H3_EQUIPMENT"))))
						continue;
					kind = h3_equipment_gather(cache, object, &deployed);
				}
				model = h3_cache_reference(cache, h.address);
				if (!prop_wanted(build, object, model) || !(grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown))))
					continue;
				build->props = grown;
				prop = &build->props[build->prop_count++];
				memset(prop, 0, sizeof(*prop));
				prop->object_tag = object;
				snprintf(prop->name, sizeof(prop->name), "%s", tag_short_name(path));
				prop->forge_kind = TRUE;
				prop->equipment_kind = (short)(kind + 1);
				if (forge_palettes[f] != 0x1F8)
					prop_collision(build, prop, h3_cache_reference(cache, h.address + 0x10), model);
				prop_shaders_ask(build, model);
				added++;
				/* (what the equipment deploys, as the placed equipment's) */
				if (kind != NONE && deployed != NONE)
				{
					struct h3_cache_tag dt, dh;
					long dm;

					known = FALSE;
					for (p = 0; p < build->prop_count; p++)
						known = known || build->props[p].object_tag == deployed;
					if (!known && h3_cache_tag_get(cache, deployed, &dt) &&
						h3_cache_tag_get(cache, h3_cache_reference(cache, dt.address + 0x34), &dh) &&
						prop_wanted(build, deployed, dm = h3_cache_reference(cache, dh.address)) &&
						(grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown))) != NULL)
					{
						struct prop *d;

						build->props = grown;
						d = &build->props[build->prop_count++];
						memset(d, 0, sizeof(*d));
						d->object_tag = deployed;
						snprintf(d->name, sizeof(d->name), "%s", tag_short_name(h3_cache_tag_name(cache, deployed)));
						d->equipment_kind = (short)(kind + 1);
						d->equipment_role = 1;
						if (h3_equipment_deployed_collides(kind))
							prop_collision(build, d, h3_cache_reference(cache, dh.address + 0x10), dm);
						prop_shaders_ask(build, dm);
					}
				}
			}
		}
		platform_log("h3 level: forge: %ld kinds of the Map Variant palettes made for Forge (no placement of theirs)", added);
	}
	/* (h3 campaign: the giants - a character whose unit is a gint, 040's
	Scarab -: as the dropships, a prop of no placements named by its
	character palette index + 1000, h3_campaign.c places and walks it.
	HALO_H3_GIANTS=0: none) */
	if (!(getenv("HALO_H3_GIANTS") && !atoi(getenv("HALO_H3_GIANTS"))) && !h3_odst)
	{
		long count;
		unsigned long palette;

		if (h3_cache_block(cache, build->scenario + 0x3A8, 0x10, &count, &palette))
		{
			for (i = 0; i < count && i < 256; i++)
			{
				long character = h3_cache_reference(cache, palette + 0x10 * (unsigned long)i), unit, model;
				struct h3_cache_tag c, t, h;
				struct prop *grown, *prop;

				if (character == NONE || !h3_cache_tag_get(cache, character, &c) ||
					(unit = h3_cache_reference(cache, c.address + 0x14)) == NONE || !h3_cache_tag_get(cache, unit, &t) || t.group_tag != 'gint' ||
					!h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &h))
				{
					continue;
				}
				model = h3_cache_reference(cache, h.address);
				if (!prop_wanted(build, unit, model) || !(grown = realloc(build->props, (build->prop_count + 1) * sizeof(*grown))))
					continue;
				build->props = grown;
				prop = &build->props[build->prop_count++];
				memset(prop, 0, sizeof(*prop));
				prop->object_tag = unit;
				snprintf(prop->name, sizeof(prop->name), "%s", tag_short_name(h3_cache_tag_name(cache, unit)));
				prop->dropship_palette = (short)(1000 + i + 1);
				/* (round 4: its collision - the Scarab's hull, its model's
				biggest unturned BSP: a deck the player can stand on, shots stop
				at it. HALO_H3_GIANT_COLLISION=0: none, as before) */
				if (!(getenv("HALO_H3_GIANT_COLLISION") && !atoi(getenv("HALO_H3_GIANT_COLLISION"))))
				{
					/* (round 5: a turned node's BSP too, turned - the Scarab's are
					all on turned nodes. HALO_H3_GIANT_TURNED=0: unturned ones only) */
					prop_collision_turned_wanted = !(getenv("HALO_H3_GIANT_TURNED") && !atoi(getenv("HALO_H3_GIANT_TURNED")));
					prop_collision(build, prop, h3_cache_reference(cache, h.address + 0x10), model);
					prop_collision_turned_wanted = FALSE;
				}
				prop_shaders_ask(build, model);
				platform_log("h3 level: giant %s (character %ld) made a scenery kind for the scripts (collision: %ld surfaces)", prop->name, i,
					prop->collision.counts[5]);
			}
		}
	}
	/* (h3pc5: the scenario's kill triggers, h3_campaign.c) */
	h3_kill_volumes_gather(cache, build->scenario);
	platform_log("h3 level: props: %ld placements of %ld scenario objects (%ld of them Halo 3 equipment, drawn where placed)", total,
		build->prop_count, equipment);
	for (i = 0; i < build->prop_count && getenv("HALO_H3_DEBUG"); i++)
	{
		fprintf(stderr, "h3 level: prop %s: %ld placed, collision %ld surfaces (%ld BSPs left out)\n", build->props[i].name,
			build->props[i].placement_count, build->props[i].collision.counts[5], build->props[i].collision_bsps_left_out);
	}
}

/* a prop's model at a scale (its meshes', its materials' shaders), its
key's bounding centre and radius about it */
H3_ALIGN static boolean prop_model(struct build *build, struct prop *prop, float scale, struct model_made *model,
	struct object_key *key)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long material_count = 0, i, mo = NONE;
	unsigned long materials = 0;
	short *shaders, *saved_shaders;
	long saved_count;
	float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f };
	float uv_scale = 0.0f;
	int k;
	unsigned char *mesh_left_out = NULL;
	signed char *mesh_region = NULL;
	short *mesh_permutation = NULL;
	long character = NONE;
	boolean storm = FALSE;

	memset(model, 0, sizeof(*model));
	if (!prop->geometry_open)
		return FALSE;
	if (h3_cache_tag_get(cache, prop->object_tag, &t) && h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &t))
		mo = h3_cache_reference(cache, t.address);
	if (!h3_cache_tag_get(cache, mo, &t) ||
		!h3_cache_block(cache, t.address + H3_MODE_MATERIALS, 0x24, &material_count, &materials))
	{
		return FALSE;
	}
	shaders = malloc((material_count + 1) * sizeof(short));
	if (!shaders)
		return FALSE;
	for (i = 0; i < material_count; i++)
	{
		/* (a lobby character's: its lobby's own made materials, shader_for) */
		short variant = prop_character_variant(build, prop);

		shader_asked_by_character = variant != 0;
		character_light_set = variant;
		shaders[i] = shader_for(build, h3_cache_reference(cache, materials + 0x24 * i));
		shader_asked_by_character = FALSE;
		character_light_set = 0;
		/* (tests: HALO_H3_SKIP=name also leaves out a prop's material) */
		if (shaders[i] != NONE && getenv("HALO_H3_SKIP") && strstr(getenv("HALO_H3_SKIP"), tag_short_name(build->shaders[shaders[i]].path)))
			shaders[i] = NONE;
		/* (the main menu's earth_core: an alpha-blended white disc inside the
		matchmaking Earth's hologram, lit in Halo 3 by the light out there;
		this engine lights an object outside the level white and draws the
		disc over the hologram - it hid the whole globe, even dimmed. Left
		out: a STAND-IN. HALO_H3_EARTH_CORE=1: drawn) */
		if (shaders[i] != NONE && build->menu_level && !strcmp(tag_short_name(build->shaders[shaders[i]].path), "earth_core") &&
			env_float("HALO_H3_EARTH_CORE", 2.0f) == 0.0f)
			shaders[i] = NONE;
		/* (the main menu's storm's wall, storm_thickness: alpha-blended with a 3-channel
		self-illumination of black channels - as this engine's transparent shader draws it, one
		flat pale lid over the whole sky that hides the storm's rings. Left out - a STAND-IN: its
		own look is not made. HALO_H3_MENU_STORM_WALL=1: drawn) */
		if (shaders[i] != NONE && build->menu_level && !strcmp(tag_short_name(build->shaders[shaders[i]].path), "storm_thickness") &&
			env_float("HALO_H3_MENU_STORM_WALL", 1.0f) == 0.0f)
			shaders[i] = NONE;
		/* (tests: HALO_H3_SKIP=names - a prop's materials of those names left out, as the sky's) */
		if (shaders[i] != NONE && getenv("HALO_H3_SKIP") && strstr(getenv("HALO_H3_SKIP"), tag_short_name(build->shaders[shaders[i]].path)))
			shaders[i] = NONE;
		if (shaders[i] == NONE && getenv("HALO_H3_PROP_LOG"))
			platform_log("h3 level: prop %s: material %ld %s: no shader", prop->name, i,
				h3_cache_tag_name(cache, h3_cache_reference(cache, materials + 0x24 * i)));
		if (prop->equipment_kind && getenv("HALO_H3_PROP_LOG"))
			platform_log("h3 level: equipment prop %s: material %ld %s -> shader %d", prop->name, i,
				h3_cache_tag_name(cache, h3_cache_reference(cache, materials + 0x24 * i)), (int)shaders[i]);
	}
	/* (a main menu lobby character: its model holds every armour of its kind - the campaign
	lobby's Chief, mp_masterchief, each region's base, cobra, intruder, ninja... permutations -
	and all were drawn at once, one over another. Halo 3 draws a region's one permutation: here
	its "base" (HALO_H3_MENU_PERMUTATION=name: that one where a region has it); a region
	without one - the chest, whose base is the body's own: its permutations are the armours
	worn over it, the katana among them - not drawn. HALO_H3_MENU_PERMUTATIONS=0: every mesh,
	as before) */
	/* (round 7: the player's characters - the custom games lobby's Spartan and Elite - keep every
	armour of their helmet, shoulders and chest: each made part is handed to h3_menu_characters.c
	with its region and permutation, and that draws the chosen one's alone - the others' vertices
	gathered at a point -, so the settings' armour screen changes it at once. The lists it offers
	are the model's own, the helmet's "realtime" and "ui" left out (not armours).
	HALO_H3_MENU_PERMUTATIONS_LIVE=0: the base alone made, as before) */
	if (build->menu_level && prop->skin && prop->geometry.mesh_count > 0 && env_float("HALO_H3_MENU_PERMUTATIONS", 1.0f) != 0.0f)
	{
		long region_count = 0, r;
		unsigned long regions = 0;
		char const *asked = getenv("HALO_H3_MENU_PERMUTATION");
		boolean live = prop_character_variant(build, prop) == 1 && prop->skin_frames && prop->frame_count > 1 &&
			env_float("HALO_H3_MENU_IDLE", 1.0f) != 0.0f && env_float("HALO_H3_MENU_PERMUTATIONS_LIVE", 1.0f) != 0.0f;
		long species = !strcmp(prop->name, "spartan_cheap") ? 0 : 1;

		mesh_left_out = calloc((size_t)prop->geometry.mesh_count, 1);
		if (live)
		{
			mesh_region = malloc((size_t)prop->geometry.mesh_count);
			mesh_permutation = malloc((size_t)prop->geometry.mesh_count * sizeof(short));
			if (mesh_region && mesh_permutation)
				memset(mesh_region, 0xFF, (size_t)prop->geometry.mesh_count);
			else
				live = FALSE;
		}
		if (mesh_left_out && h3_cache_block(cache, t.address + 0xC, 0x10, &region_count, &regions))
		{
			for (r = 0; r < region_count; r++)
			{
				long permutation_count = 0, j, chosen = NONE;
				unsigned long permutations = 0;

				if (!h3_cache_block(cache, regions + 0x10 * (unsigned long)r + 4, 0x18, &permutation_count, &permutations))
					continue;
				for (j = 0; j < permutation_count; j++)
				{
					char const *text = h3_cache_string(cache, h3_cache_read32(cache, permutations + 0x18 * (unsigned long)j));

					if (getenv("HALO_H3_MENU_LOG"))
					{
						unsigned char const *p2 = h3_cache_at(cache, permutations + 0x18 * (unsigned long)j, 0x18);

						platform_log("h3 level: character %s: region %s permutation %s: meshes %d + %d", prop->name,
							h3_cache_string(cache, h3_cache_read32(cache, regions + 0x10 * (unsigned long)r)), text ? text : "?",
							p2 ? (int)read16(p2 + 4) : -1, p2 ? (int)read16(p2 + 6) : 0);
					}
					if (text && asked && !strcmp(text, asked))
					{
						chosen = j;
						break;
					}
					if (text && !strcmp(text, "base"))
						chosen = j;
				}
				/* (the player's: a region that is an armour's choice - its permutations' meshes all made) */
				if (live)
				{
					char const *region_name = h3_cache_string(cache, h3_cache_read32(cache, regions + 0x10 * (unsigned long)r));
					int slot = !region_name ? -1 : !strcmp(region_name, "helmet") || !strcmp(region_name, "head") ? 0 :
						!strcmp(region_name, "leftshoulder") ? 1 : !strcmp(region_name, "rightshoulder") ? 2 : !strcmp(region_name, "chest") ? 3 : -1;

					if (slot >= 0 && !asked)
					{
						/* (the list: the region's base first - a region with none, the chest: nothing worn) */
						h3_menu_character_permutation(species, slot, (short)chosen, "base");
						for (j = 0; j < permutation_count; j++)
						{
							unsigned char const *p = h3_cache_at(cache, permutations + 0x18 * (unsigned long)j, 0x18);
							char const *text = h3_cache_string(cache, h3_cache_read32(cache, permutations + 0x18 * (unsigned long)j));
							short first = p ? read16(p + 4) : NONE, n = p ? read16(p + 6) : 0, k2;
							boolean offered = text && strcmp(text, "realtime") && strcmp(text, "ui");

							if (offered && j != chosen)
								h3_menu_character_permutation(species, slot, (short)j, text);
							for (k2 = 0; first >= 0 && k2 < n; k2++)
							{
								if (first + k2 >= prop->geometry.mesh_count)
									continue;
								if (!offered)
									mesh_left_out[first + k2] = 1;
								else if (mesh_region[first + k2] == (signed char)-1)
								{
									mesh_region[first + k2] = (signed char)slot;
									mesh_permutation[first + k2] = (short)j;
								}
							}
						}
						continue;
					}
				}
				for (j = 0; j < permutation_count; j++)
				{
					unsigned char const *p = h3_cache_at(cache, permutations + 0x18 * (unsigned long)j, 0x18);
					short first = p ? read16(p + 4) : NONE, n = p ? read16(p + 6) : 0, k2;

					for (k2 = 0; j != chosen && first >= 0 && k2 < n; k2++)
						if (first + k2 < prop->geometry.mesh_count)
							mesh_left_out[first + k2] = 1;
				}
				/* (a mesh the chosen one shares with another stays) */
				if (chosen != NONE)
				{
					unsigned char const *p = h3_cache_at(cache, permutations + 0x18 * (unsigned long)chosen, 0x18);
					short first = p ? read16(p + 4) : NONE, n = p ? read16(p + 6) : 0, k2;

					for (k2 = 0; first >= 0 && k2 < n; k2++)
						if (first + k2 < prop->geometry.mesh_count)
							mesh_left_out[first + k2] = 0;
				}
			}
		}
	}
	saved_shaders = build->material_shader;
	saved_count = build->material_count;
	build->material_shader = shaders;
	build->material_count = material_count;
	section_skin = prop->skin;
	section_skin_count = prop->skin ? prop->skin_count : 0;
	/* (the main menu's storm: its meshes' vertices kept with their nodes - each ring a rigid mesh
	of its own node - for h3_menu_scene.c, which turns each ring at its own rate and draws them) */
	if (build->menu_level && !prop->skin && !strcmp(prop->name, "storm_main_menu") && env_float("HALO_H3_MENU_STORM_RINGS", 1.0f) != 0.0f)
	{
		static float identity[8][7];
		int n;

		for (n = 0; n < 8; n++)
			identity[n][6] = 1.0f;
		section_skin = identity;
		section_skin_count = 8;
		storm = TRUE;
	}
	/* (a main menu character's idle: its frames and, below, its made vertices handed to
	h3_menu_characters.c, which plays it on the model - this one will be the level's
	build->model_count'th. HALO_H3_MENU_IDLE=0: the first frame held, as before) */
	if (build->menu_level && prop->skin_frames && prop->frame_count > 1 && env_float("HALO_H3_MENU_IDLE", 1.0f) != 0.0f)
	{
		character = h3_menu_character_new(prop->name, build->model_count, scale, prop->skin_count, prop->frame_count, &prop->skin_frames[0][0],
			&prop->posed_frames[0][0]);
		if (character != NONE && prop->card_skin_frames)
			h3_menu_character_card_pose(character, prop->card_frame_count, &prop->card_skin_frames[0][0], &prop->card_posed_frames[0][0]);
	}
	/* (the meshes' texture coordinate scale the model's one: the largest of
theirs, found by a first pass) */
	for (i = 0; i < prop->geometry.mesh_count; i++)
	{
		struct section s;
		struct model_made mesh;
		long before = build->result->model_vertices;

		if (mesh_left_out && mesh_left_out[i])
			continue;
		if (!section_read(build, &prop->geometry, i, &s))
		{
			if (getenv("HALO_H3_PROP_LOG"))
				platform_log("h3 level: prop %s: mesh %ld not read", prop->name, i);
			continue;
		}
		if (model_make(build, &s, scale, &mesh, 0.0f))
		{
			uv_scale = mesh.scale > uv_scale ? mesh.scale : uv_scale;
			model_free(&mesh);
		}
		else if (getenv("HALO_H3_PROP_LOG"))
		{
			long p2;

			platform_log("h3 level: prop %s: mesh %ld refused: %ld vertices, %ld parts", prop->name, i, s.vertex_count, (long)s.part_count);
			for (p2 = 0; p2 < s.part_count && p2 < 8; p2++)
				platform_log("h3 level:   part %ld material %d shader %d", p2, (int)s.parts[p2].material,
					s.parts[p2].material >= 0 && s.parts[p2].material < build->material_count ? (int)build->material_shader[s.parts[p2].material] : -9);
		}
		build->result->model_vertices = before;
		section_free(&s);
	}
	for (i = 0; i < prop->geometry.mesh_count && uv_scale > 0.0f; i++)
	{
		struct section s;
		struct model_made mesh;
		long v;

		if ((mesh_left_out && mesh_left_out[i]) || !section_read(build, &prop->geometry, i, &s))
			continue;
		model_sources_wanted = (character != NONE || storm) && s.rest && s.skin_nodes && s.skin_weights;
		if (storm && getenv("HALO_H3_MENU_STORM_LOG") && s.rest && s.skin_nodes)
		{
			float lo[5] = { 1e9f, 1e9f, 1e9f, 1e9f, 1e9f }, hi[5] = { -1e9f, -1e9f, -1e9f, -1e9f, -1e9f };

			for (v = 0; v < s.vertex_count; v++)
				for (k = 0; k < 5; k++)
				{
					float x = k < 3 ? s.rest[3 * v + k] : s.coordinates[2 * v + k - 3];

					lo[k] = x < lo[k] ? x : lo[k], hi[k] = x > hi[k] ? x : hi[k];
				}
			platform_log("h3 level: storm mesh %ld: %ld vertices, node %d, x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f, u %.3f..%.3f v %.3f..%.3f, material %d (scale %.3f)", i,
				s.vertex_count, (int)s.skin_nodes[0], lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], lo[3], hi[3], lo[4], hi[4], s.part_count ? (int)s.parts[0].material : -1, scale);
			for (v = 0; v < s.vertex_count && atoi(getenv("HALO_H3_MENU_STORM_LOG")) > 1; v++)
				platform_log("h3 level:   vertex %ld: %.1f %.1f %.1f uv %.4f %.4f", v, s.rest[3 * v], s.rest[3 * v + 1], s.rest[3 * v + 2], s.coordinates[2 * v], s.coordinates[2 * v + 1]);
		}
		if (getenv("HALO_H3_MENU_DECAL_LOG") && s.vertex_count < 400 && s.rest && s.skin_nodes)
			for (v = 0; v < s.vertex_count; v++)
				platform_log("h3 level: %s mesh %ld vertex %ld: %.3f %.3f %.3f uv %.3f %.3f node %d", prop->name, i, v, s.rest[3 * v], s.rest[3 * v + 1],
					s.rest[3 * v + 2], s.coordinates[2 * v], s.coordinates[2 * v + 1], (int)s.skin_nodes[4 * v]);
		for (v = 0; v < s.vertex_count; v++)
		{
			for (k = 0; k < 3; k++)
			{
				float x = s.positions[3 * v + k] * scale;

				low[k] = x < low[k] ? x : low[k];
				high[k] = x > high[k] ? x : high[k];
			}
		}
		if (model_make(build, &s, scale, &mesh, uv_scale))
		{
			struct model_part_made *grown = realloc(model->parts, (model->part_count + mesh.part_count) * sizeof(*grown));
			long made;

			/* (a character's: each made part's vertices before the pose, with their nodes) */
			for (made = 0; made < mesh.part_count; made++)
			{
				struct model_part_made *part = &mesh.parts[made];

				if (character != NONE && grown)
				{
					float *rest = part->sources ? malloc((size_t)(part->vertex_count + 1) * 12) : NULL;
					unsigned char *nodes = part->sources ? malloc((size_t)(part->vertex_count + 1) * 4) : NULL;
					unsigned char *weights = part->sources ? malloc((size_t)(part->vertex_count + 1) * 4) : NULL;

					for (v = 0; rest && nodes && weights && v < part->vertex_count; v++)
					{
						long from = part->sources[v];

						memcpy(rest + 3 * v, s.rest + 3 * from, 12);
						memcpy(nodes + 4 * v, s.skin_nodes + 4 * from, 4);
						memcpy(weights + 4 * v, s.skin_weights + 4 * from, 4);
					}
					/* (a part without them - not posed -: counted, left as it is) */
					h3_menu_character_part(character, part->vertex_count, rest && nodes && weights ? rest : NULL, nodes, weights,
						mesh_region ? (int)mesh_region[i] : -1, mesh_region ? (int)mesh_permutation[i] : -1);
					free(rest);
					free(nodes);
					free(weights);
				}
				/* (the storm's: each made part's vertices at rest with their node, for its rings' turns) */
				if (storm && grown && part->sources)
				{
					float *rest = malloc((size_t)(part->vertex_count + 1) * 12);
					unsigned char *nodes = malloc((size_t)(part->vertex_count + 1));

					for (v = 0; rest && nodes && v < part->vertex_count; v++)
					{
						long from = part->sources[v];

						memcpy(rest + 3 * v, s.rest + 3 * from, 12);
						nodes[v] = s.skin_nodes[4 * from];
					}
					if (rest && nodes)
						h3_menu_scene_storm_part(build->model_count, model->part_count + made, scale, part->vertex_count, rest, nodes);
					free(rest);
					free(nodes);
				}
				free(part->sources);
				part->sources = NULL;
			}
			model_sources_wanted = FALSE;

			if (grown)
			{
				memcpy(grown + model->part_count, mesh.parts, mesh.part_count * sizeof(*grown));
				model->parts = grown;
				model->part_count += mesh.part_count;
				model->scale = mesh.scale > model->scale ? mesh.scale : model->scale;
				model->radius = mesh.radius > model->radius ? mesh.radius : model->radius;
				free(mesh.parts);
			}
			else
				model_free(&mesh);
		}
		section_free(&s);
	}
	/* (the main menu's flag - the custom games lobby's, objects\weapons\multiplayer\flag: its
	render model is the pole alone; the banner is its cloth (clwd: an 8 x 8 grid of vertices 0.035
	x 0.065 apart - x along the banner from the pole, z down it -, their texture coordinates, a
	list of 98 triangles, the links of its simulation; hung between the model's two markers its
	attachment names give, drawn by its own shader, flag_cloth_new). Halo 3 simulates it in
	the wind. Here the grid is made a mesh of the flag's model under the crossbar, both faces, in
	a still fold (a wave that grows down from the crossbar: a STAND-IN for the simulation - it
	does not move). HALO_H3_MENU_FLAG_CLOTH=0: the pole alone, as before) */
	if (build->menu_level && !strcmp(prop->name, "flag") && uv_scale > 0.0f && env_float("HALO_H3_MENU_FLAG_CLOTH", 1.0f) != 0.0f)
	{
		long cloth = h3_cache_find_tag(cache, 'clwd', "objects\\weapons\\multiplayer\\flag\\flag");
		struct h3_cache_tag c;
		long vertex_count = 0, index_count = 0, group_count = 0, node_count = 0, g, v;
		unsigned long vertices = 0, indices = 0, groups = 0, nodes = 0;
		float place[7] = { 0, 0, 0, 0, 0, 0, 1 };
		boolean placed = FALSE;

		if (cloth != NONE && h3_cache_tag_get(cache, cloth, &c) && h3_cache_block(cache, c.address + 0x64, 0x14, &vertex_count, &vertices) &&
			h3_cache_block(cache, c.address + 0x70, 2, &index_count, &indices) && vertex_count >= 4 && vertex_count <= 1024 && index_count >= 3 &&
			index_count <= 8192)
		{
			/* (its two markers on the flag's model: flag_attach, low on the pole, and flag_attach01 -
			the "secondary axis attachment" -, the end of the crossbar at the pole's top. The grid
			(0.245 along x, 0.455 down z) fits between them from the crossbar's end, unturned: its
			top row along the crossbar to the pole, its far corner at flag_attach) */
			char const *wanted = h3_cache_string(cache, h3_cache_read32(cache, c.address + 8));
			long cloth_shader = shader_for(build, h3_cache_reference(cache, c.address + 0xC));

			h3_cache_block(cache, t.address + 0x3C, 0x10, &group_count, &groups);
			h3_cache_block(cache, t.address + H3_MODE_NODES, 0x60, &node_count, &nodes);
			for (g = 0; g < group_count; g++)
			{
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)g));
				long marker_count = 0;
				unsigned long markers = 0;
				unsigned char const *m;

				if (!h3_cache_block(cache, groups + 0x10 * (unsigned long)g + 4, 0x24, &marker_count, &markers) || marker_count < 1 ||
					!(m = h3_cache_at(cache, markers, 0x24)))
				{
					continue;
				}
				platform_log("h3 level: flag marker %s: node %d at %.3f %.3f %.3f turn %.3f %.3f %.3f %.3f%s", name ? name : "?", (int)m[2], readf(m + 4),
					readf(m + 8), readf(m + 12), readf(m + 0x10), readf(m + 0x14), readf(m + 0x18), readf(m + 0x1C),
					name && wanted && !strcmp(name, wanted) ? " (the cloth's)" : "");
				if (name && wanted && !strcmp(name, wanted))
				{
					unsigned char const *n = m[2] < node_count ? h3_cache_at(cache, nodes + 0x60 * (unsigned long)m[2], 0x60) : NULL;

					for (k = 0; k < 3; k++)
						place[k] = readf(m + 4 + 4 * k);
					/* (its node's place: the node's inverse, as prop_collision reads it - an
					unturned node's alone) */
					if (n)
					{
						float f[3], l[3], u[3], q[3];

						for (k = 0; k < 3; k++)
						{
							f[k] = readf(n + 0x2C + 4 * k);
							l[k] = readf(n + 0x38 + 4 * k);
							u[k] = readf(n + 0x44 + 4 * k);
							q[k] = -readf(n + 0x50 + 4 * k);
						}
						place[0] += f[0] * q[0] + f[1] * q[1] + f[2] * q[2];
						place[1] += l[0] * q[0] + l[1] * q[1] + l[2] * q[2];
						place[2] += u[0] * q[0] + u[1] * q[1] + u[2] * q[2];
					}
					placed = TRUE;
				}
			}
			if (!placed)
				platform_log("h3 level: the flag's cloth: its marker %s not found (the model's origin)", wanted ? wanted : "?");
			if (getenv("HALO_H3_PROP_LOG"))
				platform_log("h3 level: the flag's pole: %.3f %.3f %.3f .. %.3f %.3f %.3f (scale %.2f), second marker %s", low[0], low[1], low[2],
					high[0], high[1], high[2], scale, h3_cache_string(cache, h3_cache_read32(cache, c.address + 8)));
			if (cloth_shader != NONE)
			{
				struct section s;
				struct model_made mesh;
				long triangles = index_count / 3, n = 0;

				memset(&s, 0, sizeof(s));
				/* (each vertex twice: the other face's own, its triangles the other way round) */
				s.vertex_count = 2 * vertex_count;
				s.positions = calloc((size_t)s.vertex_count * 3, sizeof(float));
				s.coordinates = calloc((size_t)s.vertex_count * 2, sizeof(float));
				s.indices = calloc((size_t)triangles * 6, sizeof(unsigned short));
				s.packed = calloc((size_t)s.vertex_count * 3, sizeof(unsigned long));
				s.parts = calloc(1, sizeof(*s.parts));
				if (s.positions && s.coordinates && s.indices && s.parts && s.packed)
				{
					float fold = env_float("HALO_H3_MENU_FLAG_FOLD", 0.03f);

					for (v = 0; v < vertex_count; v++)
					{
						unsigned char const *e = h3_cache_at(cache, vertices + 0x14 * (unsigned long)v, 0x14);
						float own[3] = { 0, 0, 0 }, turned[3], along, down;

						if (!e)
							continue;
						for (k = 0; k < 3; k++)
							own[k] = readf(e + 4 * k);
						along = own[0];
						down = -own[2];
						/* (the fold: across the banner, growing down from the crossbar) */
						own[1] += fold * sinf(along * 22.0f + down * 9.0f) * (down / 0.455f);
						pose_turn(place + 3, own, turned);
						for (k = 0; k < 3; k++)
							s.positions[3 * v + k] = s.positions[3 * (vertex_count + v) + k] = place[k] + turned[k];
						s.coordinates[2 * v] = s.coordinates[2 * (vertex_count + v)] = readf(e + 12);
						s.coordinates[2 * v + 1] = s.coordinates[2 * (vertex_count + v) + 1] = 1.0f - readf(e + 16);
					}
					for (v = 0; v < triangles; v++)
					{
						unsigned short a = (unsigned short)h3_cache_read16(cache, indices + 2 * (unsigned long)(3 * v));
						unsigned short b = (unsigned short)h3_cache_read16(cache, indices + 2 * (unsigned long)(3 * v + 1));
						unsigned short d = (unsigned short)h3_cache_read16(cache, indices + 2 * (unsigned long)(3 * v + 2));

						if (a >= vertex_count || b >= vertex_count || d >= vertex_count)
							continue;
						s.indices[n++] = a, s.indices[n++] = b, s.indices[n++] = d;
						s.indices[n++] = (unsigned short)(vertex_count + a), s.indices[n++] = (unsigned short)(vertex_count + d),
							s.indices[n++] = (unsigned short)(vertex_count + b);
					}
					s.index_count = n;
					s.part_count = 1;
					s.parts[0].type = 0;
					s.parts[0].material = (short)material_count;
					s.parts[0].first = 0;
					s.parts[0].count = n;
					shaders[material_count] = (short)cloth_shader;
					build->material_count = material_count + 1;
					section_frame(&s);
					for (v = 0; v < s.vertex_count; v++)
					{
						for (k = 0; k < 3; k++)
						{
							float x = s.positions[3 * v + k] * scale;

							low[k] = x < low[k] ? x : low[k];
							high[k] = x > high[k] ? x : high[k];
						}
					}
					if (s.packed && model_make(build, &s, scale, &mesh, uv_scale))
					{
						struct model_part_made *grown = realloc(model->parts, (model->part_count + mesh.part_count) * sizeof(*grown));

						if (grown)
						{
							memcpy(grown + model->part_count, mesh.parts, mesh.part_count * sizeof(*grown));
							model->parts = grown;
							model->part_count += mesh.part_count;
							model->radius = mesh.radius > model->radius ? mesh.radius : model->radius;
							free(mesh.parts);
							platform_log("h3 level: the flag's cloth made: %ld vertices, %ld triangles, at its marker %s %.3f %.3f %.3f (shader %s)",
								s.vertex_count, n / 3, wanted ? wanted : "?", place[0], place[1], place[2], build->shaders[cloth_shader].path);
						}
						else
							model_free(&mesh);
					}
					else
						platform_log("h3 level: the flag's cloth: not made");
				}
				section_free(&s);
			}
			else
				platform_log("h3 level: the flag's cloth: no shader");
		}
		else
			platform_log("h3 level: the flag's cloth: its tag not read (%ld, %ld vertices, %ld indices)", cloth, vertex_count, index_count);
	}
	build->material_shader = saved_shaders;
	build->material_count = saved_count;
	section_skin = NULL;
	section_skin_count = 0;
	free(shaders);
	free(mesh_left_out);
	free(mesh_region);
	free(mesh_permutation);
	model_sources_wanted = FALSE;
	if (!model->part_count)
	{
		h3_menu_character_drop(character);
		return FALSE;
	}
	for (k = 0; k < 3; k++)
		key->centre[k] = 0.5f * (low[k] + high[k]);
	key->radius = 0.5f * sqrtf((high[0] - low[0]) * (high[0] - low[0]) + (high[1] - low[1]) * (high[1] - low[1]) +
		(high[2] - low[2]) * (high[2] - low[2]));
	return TRUE;
}

/* ---------- private code: decorators */

/* The structure BSP's decorators (its clusters' decorator groups at 0xE8,
0x3C each: placement count at 0, set at 2, placement buffer at 3, its first
placement's byte at 4, position minimum at 8, a placement's step at 0x18; the sets
at 0x1CC, a decorator set each: its model at 0, texture at 0x20; the
placements in the decorator resource at 0x254: a vertex buffer a set, 16
bytes a placement - its position three 16-bit steps from the group's
minimum, its variant at 7, its orientation a quaternion of four bytes at 8
(x, y, z, w: (b - 128) / 127.5, normalized), its colour at 12, its scale at
15 (128 one)). The ferns and vines (the owner's choice: Halo 3's own models,
thinned) are kept as the level's geometry: each set's model (one mesh of
vertex type 15, unindexed strips, a variant a subpart) at each kept
placement, lit flat (a patch). Their triangles are HALO_H3_DECORATOR_TRIANGLES
(6000 by default: the tag cache - 22 MB for the tags and the BSP - had about 580 KB left) at most, shared by the sets; the placements thinned
evenly (one a cell of a grid whose side grows until they fit the share). */

static struct { char const *name; float share; } const decorator_wanted[] = {
	{ "broad_leaf_low", 0.40f },
	{ "salal", 0.25f },
	{ "creeper_vine", 0.25f },
	{ "vine_small_leaves", 0.10f },
};

H3_ALIGN static void decorators_find(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long set_count, i;
	unsigned long sets;
	long total = getenv("HALO_H3_DECORATOR_TRIANGLES") ? atol(getenv("HALO_H3_DECORATOR_TRIANGLES")) : 6000;

	build->decorators = NULL;
	build->decorator_count = 0;
	if (total <= 0 || !h3_cache_block(cache, build->sbsp + H3_SBSP_DECORATOR_SETS, 0x10, &set_count, &sets))
		return;
	for (i = 0; i < set_count; i++)
	{
		long set = h3_cache_reference(cache, sets + 0x10 * i), model, texture;
		char const *name;
		struct h3_cache_tag t, mt;
		struct decorator_set *d, *grown;
		unsigned w;
		float share = 0.0f;

		if (!h3_cache_tag_get(cache, set, &t))
			continue;
		name = tag_short_name(h3_cache_tag_name(cache, set));
		for (w = 0; w < sizeof(decorator_wanted) / sizeof(decorator_wanted[0]); w++)
		{
			if (!strcmp(name, decorator_wanted[w].name))
				share = decorator_wanted[w].share;
		}
		/* (the main menu's level - its lobbies' ground: Halo 3's own grass models and stones kept,
		each set's share of the menu's own budget, HALO_H3_MENU_DECORATOR_TRIANGLES (the level is
		small: its tag room is nearly all free). HALO_H3_MENU_GRASS=0: none, as before) */
		if (build->menu_level && env_float("HALO_H3_MENU_GRASS", 1.0f) != 0.0f)
		{
			static struct { char const *name; float share; } const menu_wanted[] = {
				{ "tall_grass", 0.45f }, { "outskirts_thick_grass_cheap", 0.45f }, { "rocks_sm_grey_base", 0.05f }, { "zanzibar_pebbles", 0.05f },
			};

			for (w = 0; w < sizeof(menu_wanted) / sizeof(menu_wanted[0]); w++)
			{
				if (!strcmp(name, menu_wanted[w].name))
					share = menu_wanted[w].share * env_float("HALO_H3_MENU_DECORATOR_TRIANGLES", 200000.0f) / (float)total;
			}
		}
		/* (the grass: detail objects, grass_gather) */
		if (share <= 0.0f && (!strcmp(name, "thick_grass_green") || !strcmp(name, "tall_grass")) && build->grass_set_count < 4 &&
			getenv("HALO_H3_GRASS") && atol(getenv("HALO_H3_GRASS")) > 0)
		{
			long texture_tag = h3_cache_reference(cache, t.address + 0x20);
			long bitmap = texture_tag != NONE ? bitmap_for(build, texture_tag) : NONE;

			if (bitmap != NONE)
			{
				struct grass_set *grass = &build->grass_sets[build->grass_set_count++];

				grass->set_index = i;
				grass->bitmap = bitmap;
				snprintf(grass->name, sizeof(grass->name), "%s", name);
				build->bitmaps[bitmap].needs_alpha = TRUE;
				build->bitmaps[bitmap].sprite = TRUE;
			}
			continue;
		}
		if (share <= 0.0f)
			continue;
		model = h3_cache_reference(cache, t.address);
		texture = h3_cache_reference(cache, t.address + 0x20);
		if (!h3_cache_tag_get(cache, model, &mt) || texture == NONE || build->shader_count >= MAXIMUM_SHADERS)
			continue;
		grown = realloc(build->decorators, (build->decorator_count + 1) * sizeof(*grown));
		if (!grown)
			continue;
		build->decorators = grown;
		d = &build->decorators[build->decorator_count];
		memset(d, 0, sizeof(*d));
		d->set_index = i;
		d->budget = (long)(total * share);
		snprintf(d->name, sizeof(d->name), "%s", name);
		if (!geometry_open(build, &d->geometry, h3_cache_read32(cache, mt.address + H3_MODE_RESOURCE),
			mt.address + H3_MODE_MESHES, mt.address + H3_MODE_COMPRESSION))
		{
			geometry_close(&d->geometry);
			continue;
		}
		d->geometry_open = TRUE;
		/* its shader: its texture, alpha tested */
		{
			struct shader *sh = &build->shaders[build->shader_count];

			memset(sh, 0, sizeof(*sh));
			sh->h3_tag = NONE;
			if (build->menu_level && share > 0.0f)
			{
				/* (drawn unlit, its map cut out by its alpha - below -: made in the menu's light, the
				fake lightmap's one warm light (0.83 0.70 0.55), times HALO_H3_MENU_GRASS_LIGHT - a
				STAND-IN fitted by eye to the ground it stands on. HALO_H3_MENU_GRASS_TINT "r g b": the tint itself) */
				float k = env_float("HALO_H3_MENU_GRASS_LIGHT", 1.0f), tint[3] = { 0.83f * k, 0.70f * k, 0.55f * k };

				/* (round 12: the light of the ground they stand on - the fake lightmap's on a level surface,
				menu_light_up 0.39 0.35 0.32. 0.83 0.70 0.55 is that light on a surface FACING it, which the
				ground took too until round 11; since then the grass and the pebbles stood at 2.1 times their
				ground's light: glowing pale. HALO_H3_MENU_GRASS_GROUND=0: as before) */
				if (env_float("HALO_H3_MENU_GRASS_GROUND", 1.0f) != 0.0f)
				{
					int c;

					for (c = 0; c < 3; c++)
						tint[c] = menu_light_up[c] * k;
				}

				if (getenv("HALO_H3_MENU_GRASS_TINT"))
					sscanf(getenv("HALO_H3_MENU_GRASS_TINT"), "%f %f %f", &tint[0], &tint[1], &tint[2]);
				bitmap_tint_set(tint, 0.0f);
			}
			sh->bitmap = bitmap_for(build, texture);
			bitmap_tint_set(NULL, 0.0f);
			if (build->menu_level && share > 0.0f && sh->bitmap != NONE && !build->bitmaps[sh->bitmap].convert)
			{
				build->bitmaps[sh->bitmap].convert = TRUE;
				build->bitmaps[sh->bitmap].made_width = build->bitmaps[sh->bitmap].width;
				build->bitmaps[sh->bitmap].made_height = build->bitmaps[sh->bitmap].height;
			}
			sh->detail = sh->detail2 = sh->ripple = sh->reflection = NONE;
			sh->base_scale[0] = sh->base_scale[1] = 1.0f;
			sh->detail_scale = sh->detail2_scale = 1.0f;
			sh->group = 'senv';
			sh->alpha_tested = !getenv("HALO_H3_DECORATOR_OPAQUE");
			/* (the main menu's: this engine's environment shader cuts out by its bump map's alpha,
			and these have none - the grass was solid slabs. A transparent shader of the one map,
			alpha tested and two-sided; unlit, so its map is made in the menu's light above) */
			if (build->menu_level && share > 0.0f && env_float("HALO_H3_MENU_GRASS_SHADER", 1.0f) != 0.0f)
			{
				sh->group = 'schi';
				sh->blend = 0x100;
			}
			sh->rendered = sh->bitmap != NONE;
			snprintf(sh->path, sizeof(sh->path), "h3\\shaders\\decorator %s", name);
			if (!sh->rendered)
			{
				geometry_close(&d->geometry);
				continue;
			}
			build->bitmaps[sh->bitmap].needs_alpha = TRUE;
			d->shader = (short)build->shader_count++;
		}
		build->decorator_count++;
	}
	if (!build->decorator_count && !build->grass_set_count)
		return;
	/* the placements' buffers */
	build->decorator_buffers_open = geometry_open(build, &build->decorator_buffers, h3_cache_read32(cache, build->sbsp + H3_SBSP_DECORATOR_RESOURCE),
		build->sbsp + H3_SBSP_DECORATOR_MESHES, build->sbsp + H3_SBSP_DECORATOR_COMPRESSION);
}

/* the requests: each set's model (its meshes' buffers) and the placement
buffers its groups name */
H3_ALIGN static void decorators_request(struct build *build, struct h3_page_request **requests, long *count, long *capacity)
{
	struct h3_cache *cache = build->cache;
	struct geometry *g = &build->decorator_buffers;
	long i, j, cluster_count;
	unsigned long clusters;

	for (i = 0; i < build->decorator_count; i++)
		geometry_request(build, &build->decorators[i].geometry, requests, count, capacity);
	if (!build->decorator_buffers_open || !g->vertex_buffer_count)
		return;
	build->decorator_wanted_buffers = calloc(g->vertex_buffer_count + 1, 1);
	if (!build->decorator_wanted_buffers ||
		!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return;
	}
	for (i = 0; i < cluster_count; i++)
	{
		long group_count;
		unsigned long groups;

		if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * i + 0xE8, 0x3C, &group_count, &groups))
			continue;
		for (j = 0; j < group_count; j++)
		{
			unsigned char const *e = h3_cache_at(cache, groups + 0x3C * j, 8);
			long k;

			if (!e)
				continue;
			for (k = 0; k < build->decorator_count; k++)
			{
				if ((signed char)e[2] == build->decorators[k].set_index && e[3] < g->vertex_buffer_count)
					build->decorator_wanted_buffers[e[3]] = 1;
			}
			for (k = 0; k < build->grass_set_count; k++)
			{
				if ((signed char)e[2] == build->grass_sets[k].set_index && e[3] < g->vertex_buffer_count)
					build->decorator_wanted_buffers[e[3]] = 1;
			}
		}
	}
	for (i = 0; i < g->vertex_buffer_count; i++)
	{
		struct h3_page_request *r;

		if (!build->decorator_wanted_buffers[i] || g->vertex_buffers[i].declaration < 0)
			continue;
		r = request_add(requests, count, capacity);
		if (!r)
			return;
		r->page = g->resource.page[0];
		r->offset = g->resource.offset[0] + g->vertex_buffers[i].offset;
		r->size = g->vertex_buffers[i].size;
		r->tag = i;
		r->context = g;
	}
}

/* the scenario's first gear machine (H3's machine type 2: the windmill):
its placement (machines at 0x138, 0x88 each: palette at 0, position at 8,
rotation at 0x14), its definition (mach: its model at 0x34, type at
0x190; its position's speed a second at 0x104, 0.04 Zanzibar's: a turn in
25 seconds), its model's render model (hlmt: at 0) and animation graph (at
0x20: animations at 0x50, 0x88 each, frame count at 0x10; its resource
group at 0xF8, the resource's datum at 4) - its materials' shaders made
now */
H3_ALIGN static void gear_find(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long count, palette_count, i;
	unsigned long machines, palette;

	memset(&build->gear, 0, sizeof(build->gear));
	build->gear.model_index = NONE;
	/* (the main menu's storm - the machine objects\skies\storm\storm_main_menu over the Ark's portal,
	type 2 as a gear is: taken for the level's gear it was left out of the props, and a level made
	in parts (the menu's two BSPs) makes no gear object - so the storm was never there. On the
	menu's level no gear: the storm is a prop, placed as the scenario places it; h3_menu_scene.c
	turns it. HALO_H3_MENU_STORM=0: as before, none) */
	if (build->menu_level && env_float("HALO_H3_MENU_STORM", 1.0f) != 0.0f)
		return;
	if (getenv("HALO_H3_NO_GEARS") ||
		!h3_cache_block(cache, build->scenario + H3_SCNR(H3_SCNR_MACHINES), 0x88, &count, &machines) ||
		!h3_cache_block(cache, build->scenario + H3_SCNR(H3_SCNR_MACHINE_PALETTE), 0x10, &palette_count, &palette))
	{
		return;
	}
	for (i = 0; i < count && !build->gear.found; i++)
	{
		unsigned char m[0x20];
		short index;
		long definition, model, render_model, graph;
		struct h3_cache_tag t, h;

		if (!h3_cache_read(cache, machines + 0x88 * i, 0x20, m))
			continue;
		index = read16(m);
		if (index < 0 || index >= palette_count)
			continue;
		definition = h3_cache_reference(cache, palette + 0x10 * index);
		if (!h3_cache_tag_get(cache, definition, &t) || h3_cache_read16(cache, t.address + 0x190) != 2)
			continue;
		model = h3_cache_reference(cache, t.address + 0x34);
		if (!h3_cache_tag_get(cache, model, &h))
			continue;
		render_model = h3_cache_reference(cache, h.address);
		graph = h3_cache_reference(cache, h.address + 0x20);
		if (render_model == NONE)
			continue;
		build->gear.found = TRUE;
		build->gear.mode_tag = render_model;
		memcpy(build->gear.position, m + 8, 12);
		memcpy(build->gear.rotation, m + 0x14, 12);
		build->gear.velocity = h3_cache_readf(cache, t.address + 0x104);
		if (!(build->gear.velocity > 0.0001f && build->gear.velocity < 10.0f))
			build->gear.velocity = 0.04f;
		snprintf(build->gear.name, sizeof(build->gear.name), "%s", tag_short_name(h3_cache_tag_name(cache, definition)));
		/* (its animation's frame count and resource: the frame count in the
		low 16 bits, the resource in the high, until it is asked for) */
		{
			struct h3_cache_tag g;
			long animation_count, group_count;
			unsigned long animations, groups;

			if (h3_cache_tag_get(cache, graph, &g) &&
				h3_cache_block(cache, g.address + 0x50, 0x88, &animation_count, &animations) && animation_count > 0 &&
				h3_cache_block(cache, g.address + 0xF8, 0x40, &group_count, &groups) && group_count > 0)
			{
				unsigned long datum = h3_cache_read32(cache, groups + 4);

				build->gear.frame_count = (h3_cache_read16(cache, animations + 0x10) & 0xFFFF) | (long)((datum & 0xFFFF) << 16);
				build->gear.animation_size = 0x400;
			}
		}
		/* its materials' shaders */
		{
			long material_count, k;
			unsigned long materials;
			struct h3_cache_tag r;

			if (h3_cache_tag_get(cache, render_model, &r) &&
				h3_cache_block(cache, r.address + H3_MODE_MATERIALS, 0x24, &material_count, &materials))
			{
				for (k = 0; k < material_count; k++)
					shader_index(build, h3_cache_reference(cache, materials + 0x24 * k));
			}
		}
	}
}

/* the gear's turn: its axis from its animation's keys (the first run of
its frame count of 16-bit unit quaternions, 8 bytes apart: the second
key's axis, turned to the way it turns), else its model's thinnest side;
its model made (the render model's meshes, its materials' shaders) */
H3_ALIGN static void gear_make(struct build *build)
{
	struct h3_cache *cache = build->cache;
	struct gear *g = &build->gear;
	struct h3_cache_tag t;
	long material_count, i;
	unsigned long materials;
	short *shaders, *saved_shaders;
	long saved_count;

	if (!g->found || !h3_cache_tag_get(cache, g->mode_tag, &t) ||
		!h3_cache_block(cache, t.address + H3_MODE_MATERIALS, 0x24, &material_count, &materials))
	{
		g->found = FALSE;
		return;
	}
	g->axis[0] = 0.0f, g->axis[1] = 1.0f, g->axis[2] = 0.0f;
	if (g->animation && g->frame_count >= 2)
	{
		unsigned long at;

		for (at = 0x10; at + 8 * (unsigned long)g->frame_count <= g->animation_size && at < 0x200; at += 2)
		{
			long k;
			boolean unit = TRUE;

			for (k = 0; k < g->frame_count && unit; k++)
			{
				float q[4], length = 0.0f;
				int c;

				for (c = 0; c < 4; c++)
				{
					q[c] = read16(g->animation + at + 8 * k + 2 * c) / 32767.0f;
					length += q[c] * q[c];
				}
				unit = length > 0.97f * 0.97f && length < 1.03f * 1.03f;
			}
			if (unit)
			{
				float q[4], v;
				int c;

				for (c = 0; c < 4; c++)
					q[c] = read16(g->animation + at + 8 + 2 * c) / 32767.0f;
				/* (the vector part, signed as w is: the axis it turns about by
				the key's step) */
				v = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
				if (v > 0.1f)
				{
					float sign = q[3] < 0.0f ? -1.0f : 1.0f;

					for (c = 0; c < 3; c++)
						g->axis[c] = sign * q[c] / v;
				}
				break;
			}
		}
	}
	if (getenv("HALO_H3_DEBUG"))
		fprintf(stderr, "h3 level: gear %s at %.2f %.2f %.2f: axis %.2f %.2f %.2f, %.3f turns a second, %ld frames\n", g->name,
			g->position[0], g->position[1], g->position[2], g->axis[0], g->axis[1], g->axis[2], g->velocity, g->frame_count);
	shaders = malloc((material_count + 1) * sizeof(short));
	if (!shaders)
		return;
	for (i = 0; i < material_count; i++)
		shaders[i] = shader_for(build, h3_cache_reference(cache, materials + 0x24 * i));
	saved_shaders = build->material_shader;
	saved_count = build->material_count;
	build->material_shader = shaders;
	build->material_count = material_count;
	for (i = 0; i < g->geometry.mesh_count; i++)
	{
		struct section s;
		struct model_made mesh;

		if (!section_read(build, &g->geometry, i, &s))
			continue;
		if (model_make(build, &s, 1.0f, &mesh, 0.0f))
		{
			struct model_part_made *grown = realloc(g->model.parts, (g->model.part_count + mesh.part_count) * sizeof(*grown));

			if (grown)
			{
				memcpy(grown + g->model.part_count, mesh.parts, mesh.part_count * sizeof(*grown));
				g->model.parts = grown;
				g->model.part_count += mesh.part_count;
				g->model.scale = mesh.scale > g->model.scale ? mesh.scale : g->model.scale;
				if (mesh.radius > g->model.radius)
					g->model.radius = mesh.radius;
				free(mesh.parts);
			}
			else
				model_free(&mesh);
		}
		section_free(&s);
	}
	build->material_shader = saved_shaders;
	build->material_count = saved_count;
	free(shaders);
	if (!g->model.part_count)
		g->found = FALSE;
}

/* the scenario's sky (its first: a scenery), its model's geometry */
H3_ALIGN static long sky_model(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long count, scenery, model, render_model;
	unsigned long skies;
	struct h3_cache_tag t;

	if (!h3_cache_block(cache, build->scenario + H3_SCNR(H3_SCNR_SKIES), 0x14, &count, &skies) || count < 1)
		return NONE;
	scenery = h3_cache_reference(cache, skies);
	if (!h3_cache_tag_get(cache, scenery, &t))
		return NONE;
	model = h3_cache_reference(cache, t.address + 0x34);
	if (!h3_cache_tag_get(cache, model, &t))
		return NONE;
	render_model = h3_cache_reference(cache, t.address);
	return render_model;
}

/* everything read: shaders and bitmaps planned, then every page each
wants read in one pass (the bitmaps into the file as they come) */
H3_ALIGN static boolean level_read(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long count, i;
	unsigned long elements;
	struct h3_page_request *requests = NULL;
	struct request_context *contexts = NULL;
	long request_count = 0, request_capacity = 0;
	long sky_tag = sky_model(build);
	char why[H3_CACHE_WHY_SIZE];
	boolean ok = FALSE;
	long first_bsp_request, first_sky_request = 0, sky_request_end = 0, first_gear_request = 0, gear_request_end = 0;
	long first_prop_request = 0, prop_request_end = 0, first_decorator_request = 0, decorator_request_end = 0;
	long first_neighbour_request = 0, neighbour_request_end = 0;

	/* the atmosphere (the sky's maps are hazed by it) */
	atmosphere_read(build);
	{
		unsigned char const *bounds = h3_cache_at(cache, build->sbsp + H3_SBSP_WORLD_BOUNDS, 24);

		if (bounds)
		{
			/* (x0 x1 y0 y1 z0 z1: the middle) */
			build->view_point[0] = 0.5f * (readf(bounds) + readf(bounds + 4));
			build->view_point[1] = 0.5f * (readf(bounds + 8) + readf(bounds + 12));
			build->view_point[2] = 0.5f * (readf(bounds + 16) + readf(bounds + 20));
		}
		/* (ODST: the haze between the eye and the sky was worked out from the
		middle of the structure BSP's bounds - on Uplift Reserve hundreds of
		units above the ground, over most of the haze, so the sky dome came out
		at its plain albedo: white. From the player's first starting location
		now. HALO_ODST_VIEW_MIDDLE=1: as before) */
		if (h3_odst && build->start_known && !(getenv("HALO_ODST_VIEW_MIDDLE") && atoi(getenv("HALO_ODST_VIEW_MIDDLE"))))
		{
			platform_log("h3 level: the atmosphere's view point the player's start %.1f %.1f %.1f (the bounds' middle %.1f %.1f %.1f)",
				build->start_point[0], build->start_point[1], build->start_point[2] + 0.6f, build->view_point[0], build->view_point[1], build->view_point[2]);
			build->view_point[0] = build->start_point[0];
			build->view_point[1] = build->start_point[1];
			build->view_point[2] = build->start_point[2] + 0.6f;
		}
	}
	/* the BSP's materials' shaders and the collision materials' */
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_MATERIALS, H3_MATERIAL_SIZE, &count, &elements))
		return build_fail(build, "its materials are damaged"), FALSE;
	build->material_count = count;
	build->material_shader = malloc((count + 1) * sizeof(short));
	if (!build->material_shader)
		return build_fail(build, "out of memory"), FALSE;
	for (i = 0; i < count; i++)
		build->material_shader[i] = shader_for(build, h3_cache_reference(cache, elements + H3_MATERIAL_SIZE * i));
	if (h3_cache_block(cache, build->sbsp + H3_SBSP_COLLISION_MATERIALS, H3_COLLISION_MATERIAL_SIZE, &count, &elements))
	{
		for (i = 0; i < count; i++)
			shader_index(build, h3_cache_reference(cache, elements + H3_COLLISION_MATERIAL_SIZE * i));
	}
	/* the sky's materials' */
	if (sky_tag != NONE)
	{
		struct h3_cache_tag t;

		if (h3_cache_tag_get(cache, sky_tag, &t) && h3_cache_block(cache, t.address + H3_MODE_MATERIALS, 0x24, &count, &elements))
		{
			for (i = 0; i < count; i++)
			{
				short index = shader_index(build, h3_cache_reference(cache, elements + 0x24 * i));
				struct shader *sh = index != NONE ? &build->shaders[index] : NULL;

				/* (an opaque sky material's map, the sky's own: hazed by the
				atmosphere once its geometry and the exposure are known -
				Valhalla's far mountains, Last Resort's far islands, Guardian's
				far trees. Blended ones are not (HALO_H3_HAZE_BLENDED a test):
				Guardian's canopy came out a flat bright mint - its maps are a
				flat grey, its colour Halo 3's lighting of the sky object, which
				is not read yet) */
				if (sh && sh->bitmap != NONE && (sh->group == 'senv' || (build->bitmaps[sh->bitmap].product && getenv("HALO_H3_HAZE_BLENDED"))) &&
					!sh->dome && !sh->water &&
					build->atmosphere_sky.on && (!build->bitmaps[sh->bitmap].composite || build->bitmaps[sh->bitmap].product) &&
					strstr(h3_cache_tag_name(cache, sh->h3_tag), "\\sky\\") &&
					!strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "cloud") &&
					!strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "sun") && !getenv("HALO_H3_NO_SKY_HAZE"))
				{
					struct bitmap *hb = &build->bitmaps[sh->bitmap];
					long other;

					/* (a map a level surface draws too - Last Resort's ocean, its
					water's - is not the sky's alone: left as it is) */
					for (other = 0; other < build->shader_count; other++)
					{
						if (other != index && build->shaders[other].bitmap == sh->bitmap &&
							(build->shaders[other].h3_tag == NONE || !strstr(h3_cache_tag_name(cache, build->shaders[other].h3_tag), "\\sky\\")))
						{
							break;
						}
					}
					if (other >= build->shader_count)
					{
						hb->hazed = TRUE;
						if (!hb->convert && !hb->product)
						{
							hb->convert = TRUE;
							hb->made_width = hb->width;
							hb->made_height = hb->height;
						}
					}
				}

				if (sh && sh->bitmap != NONE && (build->bitmaps[sh->bitmap].sky_illum || build->bitmaps[sh->bitmap].sky_lit))
					build->bitmaps[sh->bitmap].hazed = TRUE;
				/* (round 12: the main menu's far terrain - desert_mountains, the plain round the Ark out to the
				mountains, its map drawn once over it - and its skyline (three cards 5000..5800 units off, alpha
				blended: left out of the haze above): hazed vertex by vertex over their maps, haze_texel. The
				skyline was a band of bright blocks; through 5000 units of the menu's air it keeps 0.3 0.2 0.06
				of its light. HALO_H3_MENU_TEXEL_HAZE=0: as before) */
				if (sh && sh->bitmap != NONE && build->menu_level && build->atmosphere_sky.on && !getenv("HALO_H3_NO_SKY_HAZE") &&
					env_float("HALO_H3_MENU_TEXEL_HAZE", 1.0f) != 0.0f &&
					(!strcmp(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "desert_mountains") ||
					!strcmp(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "skyline") ||
					!strcmp(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "lava")))
				{
					struct bitmap *hb = &build->bitmaps[sh->bitmap];

					hb->haze_texel = TRUE;
					/* (the lava round the Ark, z -289..-165: self-illuminated and added, mostly under the haze) */
					hb->haze_added = !strcmp(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "lava");
					if (!hb->hazed)
					{
						hb->hazed = TRUE;
						if (!hb->convert && !hb->product)
						{
							hb->convert = TRUE;
							hb->made_width = hb->width;
							hb->made_height = hb->height;
						}
					}
					platform_log("h3 level: %s: hazed over its map (%s, %dx%d)", sh->path, hb->path, (int)hb->made_width, (int)hb->made_height);
				}

				/* (the sky's clouds and sun are blended, sky_add: their alpha kept;
				and every other blended sky material's - Guardian's canopy and fog
				plane, Valhalla's matte: drawn without it they were flat grey
				shapes) */
				if (sh && sh->bitmap != NONE && (strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "cloud") ||
					strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "sundisk") || sh->group == 'schi'))
				{
					build->bitmaps[sh->bitmap].needs_alpha = TRUE;
				}
				/* (a blended cloud layer whose albedo is made one map of its base and
				detail - the main menu's clouds_horizon_wrap, its storm's panorama:
				Halo 3 lights it as the dome, by its vertices' colours through the
				sky's atmosphere. Drawn as its albedo alone it was a white wall over
				the whole menu scene; its smoke and the tether's dust the same.
				The main menu's rule, menu_rule: HALO_H3_SKY_PRODUCT_CLOUDS) */
				if (sh && sh->bitmap != NONE && build->bitmaps[sh->bitmap].product && build->bitmaps[sh->bitmap].product_option < 100 &&
					(strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "cloud") ||
					strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "smoke") ||
					strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "dust")) && build->atmosphere_sky.on &&
					menu_rule(build, "HALO_H3_SKY_PRODUCT_CLOUDS") && !getenv("HALO_H3_NO_SKY_HAZE"))
				{
					build->bitmaps[sh->bitmap].cloud = TRUE;
					build->bitmaps[sh->bitmap].hazed = TRUE;
				}
				/* (clouds: Halo 3 lights them as its sky's sun does - their maps
				brightened, HALO_H3_CLOUD_BRIGHTNESS times) */
				if (sh && sh->bitmap != NONE && strstr(tag_short_name(h3_cache_tag_name(cache, sh->h3_tag)), "cloud") &&
					build->bitmaps[sh->bitmap].h3_tag != NONE && !build->bitmaps[sh->bitmap].product)
				{
					/* (a base that is only a mask: its alpha the cloud's shape, its
					colour a cloud's white - the detail's look left out; an additive
					cloud's colour goes by its alpha, dimmed: its dark detail isn't
					multiplied in) */
					long source = build->bitmaps[sh->bitmap].h3_tag;
					boolean masked = strstr(tag_short_name(h3_cache_tag_name(cache, source)), "_mask") != NULL;
					long bright = bitmap_for_mode(build, source, 5);

					if (bright != NONE)
					{
						sh = &build->shaders[index];
						build->bitmaps[bright].white = masked;
						if (sh->group == 'schi' && (sh->blend & 0xFF) == 3)
							build->bitmaps[bright].additive = TRUE;
						sh->bitmap = bright;
						/* (held until the sky's geometry is read: a cloud whose
						vertices have colours is drawn by them through the sky's
						atmosphere, Halo 3's static_per_vertex_color - sky_haze_write.
						HALO_H3_SKY_CLOUDS=0: brightened as before) */
						if (build->atmosphere_sky.on && env_float("HALO_H3_SKY_CLOUDS", 1.0f) != 0.0f && !getenv("HALO_H3_NO_SKY_HAZE"))
						{
							build->bitmaps[bright].cloud = TRUE;
							build->bitmaps[bright].hazed = TRUE;
						}
					}
				}
			}
		}
	}
	if (!build->shader_count)
		return build_fail(build, "it has no shaders"), FALSE;

	/* the geometry */
	if (!geometry_open(build, &build->bsp_geometry, h3_cache_read32(cache, build->lbsp + H3_LBSP_GEOMETRY_RESOURCE),
		build->lbsp + H3_LBSP_MESHES, build->lbsp + H3_LBSP_COMPRESSION))
	{
		return build_fail(build, "its render geometry is damaged"), FALSE;
	}
	geometry_request(build, &build->bsp_geometry, &requests, &request_count, &request_capacity);
	/* (the instances that share the lightprobe atlas: their coordinates, a
	vertex buffer an instance, in the Lbsp's list) */
	if (h3_cache_block(cache, build->lbsp + H3_LBSP_INSTANCE_TEXCOORDS, 0x10, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			long vb = h3_cache_read16(cache, elements + 0x10 * i + 0xC);
			struct vertex_buffer *v;
			struct h3_page_request *r;

			if (vb < 0 || vb >= build->bsp_geometry.vertex_buffer_count)
				continue;
			v = &build->bsp_geometry.vertex_buffers[vb];
			if (v->declaration < 0 || !v->size || !(r = request_add(&requests, &request_count, &request_capacity)))
				continue;
			r->page = build->bsp_geometry.resource.page[0];
			r->offset = build->bsp_geometry.resource.offset[0] + v->offset;
			r->size = v->size;
			r->tag = vb;
			r->context = &build->bsp_geometry;
		}
	}
	first_bsp_request = 0;
	first_sky_request = request_count;
	if (sky_tag != NONE)
	{
		struct h3_cache_tag t;

		if (h3_cache_tag_get(cache, sky_tag, &t) &&
			geometry_open(build, &build->sky_geometry, h3_cache_read32(cache, t.address + H3_MODE_RESOURCE),
				t.address + H3_MODE_MESHES, t.address + H3_MODE_COMPRESSION))
		{
			geometry_request(build, &build->sky_geometry, &requests, &request_count, &request_capacity);
		}
	}
	sky_request_end = request_count;
	gear_find(build);
	first_gear_request = request_count;
	if (build->gear.found)
	{
		struct h3_cache_tag t;

		if (h3_cache_tag_get(cache, build->gear.mode_tag, &t) &&
			geometry_open(build, &build->gear.geometry, h3_cache_read32(cache, t.address + H3_MODE_RESOURCE),
				t.address + H3_MODE_MESHES, t.address + H3_MODE_COMPRESSION))
		{
			geometry_request(build, &build->gear.geometry, &requests, &request_count, &request_capacity);
		}
		else
			build->gear.found = FALSE;
	}
	gear_request_end = request_count;
	props_find(build);
	first_prop_request = request_count;
	for (i = 0; i < build->prop_count; i++)
	{
		struct prop *prop = &build->props[i];
		struct h3_cache_tag t;
		long model = NONE;

		if (h3_cache_tag_get(cache, prop->object_tag, &t) && h3_cache_tag_get(cache, h3_cache_reference(cache, t.address + 0x34), &t))
			model = h3_cache_reference(cache, t.address);
		if (h3_cache_tag_get(cache, model, &t) &&
			geometry_open(build, &prop->geometry, h3_cache_read32(cache, t.address + H3_MODE_RESOURCE),
				t.address + H3_MODE_MESHES, t.address + H3_MODE_COMPRESSION))
		{
			prop->geometry_open = TRUE;
			geometry_request(build, &prop->geometry, &requests, &request_count, &request_capacity);
		}
	}
	prop_request_end = request_count;
	decorators_find(build);
	first_decorator_request = request_count;
	decorators_request(build, &requests, &request_count, &request_capacity);
	decorator_request_end = request_count;
	/* (round 6) the neighbouring structure BSPs' clusters and light (h3_level_neighbours.inc) */
	first_neighbour_request = request_count;
	neighbours_read(build, &requests, &request_count, &request_capacity);
	neighbour_request_end = request_count;
	if (build->gear.found && build->gear.animation_size)
	{
		struct h3_page_request *q = request_add(&requests, &request_count, &request_capacity);
		struct h3_resource r;

		if (q && h3_cache_resource_get(cache, (long)build->gear.frame_count >> 16, &r) && r.page[0] != NONE)
		{
			q->page = r.page[0];
			q->offset = r.offset[0];
			q->size = r.size[0] < build->gear.animation_size ? r.size[0] : build->gear.animation_size;
			q->tag = REQUEST_GEAR_ANIMATION;
			h3_resource_free(&r);
		}
		else if (q)
			request_count--;
		build->gear.frame_count &= 0xFFFF;
		build->gear.animation_size = 0;
	}

	/* the per-vertex lighting: each instance's buffer averaged */
	if (h3_cache_block(cache, build->lbsp + H3_LBSP_PER_VERTEX, 0x10, &count, &elements))
	{
		for (i = 0; i < count; i++)
		{
			long vb = (long)h3_cache_read32(cache, elements + 0x10 * i + 0xC);
			struct vertex_buffer *v;
			struct h3_page_request *r;

			if (vb < 0 || vb >= build->bsp_geometry.vertex_buffer_count)
				continue;
			v = &build->bsp_geometry.vertex_buffers[vb];
			if (v->declaration != 6 || v->stride != 20 || v->light_done || !(r = request_add(&requests, &request_count, &request_capacity)))
				continue;
			r->page = build->bsp_geometry.resource.page[0];
			r->offset = build->bsp_geometry.resource.offset[0] + v->offset;
			r->size = (unsigned long)v->count * 20;
			r->tag = REQUEST_VERTEX_LIGHT;
			r->context = (void *)(long)vb;
			v->light_done = TRUE;   /* (asked for once) */
		}
		for (i = 0; i < build->bsp_geometry.vertex_buffer_count; i++)
			build->bsp_geometry.vertex_buffers[i].light_done = FALSE;
	}

	/* the lightprobe textures, every slice */
	for (i = 0; i < 2; i++)
	{
		long tag = h3_cache_reference(cache, build->lbsp + (i ? H3_LBSP_INTENSITY_TEXTURE : H3_LBSP_LIGHTPROBE_TEXTURE));
		struct h3_cache_tag t;
		long resource_count;
		unsigned long resources;
		struct h3_resource r;
		struct h3_page_request *q;

		if (!h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x8C, 8, &resource_count, &resources) ||
			resource_count < 1 || !h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resources) & 0xFFFF), &r))
		{
			continue;
		}
		if (!i)
		{
			long image_count = 0;
			unsigned long images = 0;
			long side = H3_LIGHTPROBE_SIZE_STANDARD;

			if (h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images) && image_count >= 1)
			{
				long w = (long)(short)h3_cache_read16(cache, images + 4), h = (long)(short)h3_cache_read16(cache, images + 6);

				if (w == h && w >= 64 && w <= 2048 && !(w & 3) && !(getenv("HALO_H3_LIGHTPROBE_SIZE_FIXED") && atoi(getenv("HALO_H3_LIGHTPROBE_SIZE_FIXED"))))
					side = w;
			}
			/* (the main menu's fake_lightmap: 16 x 16 a slice. Read as a standard
			one, 8 MB of whatever lay after its 128 KB in the page - other
			bitmaps - were taken for light: the menu's ground a dark noise.
			HALO_H3_FAKE_LIGHTMAP=0: as before) */
			h3_lightprobe_small_side = 0;
			if (h3_x360 && image_count >= 1 && env_float("HALO_H3_FAKE_LIGHTMAP", 1.0f) != 0.0f)
			{
				long w = (long)(short)h3_cache_read16(cache, images + 4), h = (long)(short)h3_cache_read16(cache, images + 6);

				if (w == h && w >= 4 && w < 64 && !(w & (w - 1)))
				{
					h3_lightprobe_small_side = w;
					platform_log("h3 level: the lightprobe texture is %ld x %ld (a fake lightmap): spread over %ld x %ld", w, w,
						(long)H3_LIGHTPROBE_SIZE_STANDARD, (long)H3_LIGHTPROBE_SIZE_STANDARD);
				}
			}
			if (side != H3_LIGHTPROBE_SIZE_STANDARD)
				platform_log("h3 level: the lightprobe texture is %ld x %ld", side, side);
			h3_lightprobe_size = side;
		}
		if (h3_lightprobe_small_side)
		{
			unsigned long stride = h3x_tiled_size((unsigned long)h3_lightprobe_small_side / 4, (unsigned long)h3_lightprobe_small_side / 4, 16);
			unsigned long need = stride * (i ? H3_INTENSITY_SLICES : H3_LIGHTPROBE_SLICES);

			if (r.page[0] != NONE && r.size[0] >= need && (q = request_add(&requests, &request_count, &request_capacity)) != NULL)
			{
				q->page = r.page[0];
				q->offset = r.offset[0];
				q->size = need;
				q->tag = i ? REQUEST_INTENSITY : REQUEST_LIGHTPROBE;
			}
			h3_resource_free(&r);
			continue;
		}
		if (r.page[0] != NONE && r.size[0] >= (unsigned long)H3_LIGHTPROBE_SIZE * H3_LIGHTPROBE_SIZE * (i ? H3_INTENSITY_SLICES : H3_LIGHTPROBE_SLICES) &&
			(q = request_add(&requests, &request_count, &request_capacity)) != NULL)
		{
			q->page = r.page[0];
			q->offset = r.offset[0];
			q->size = (unsigned long)H3_LIGHTPROBE_SIZE * H3_LIGHTPROBE_SIZE * (i ? H3_INTENSITY_SLICES : H3_LIGHTPROBE_SLICES);
			q->tag = i ? REQUEST_INTENSITY : REQUEST_LIGHTPROBE;
		}
		h3_resource_free(&r);
	}

	/* the collision: the level's BSP and the instanced geometry's */
	{
		unsigned long datum = h3_cache_read32(cache, build->sbsp + H3_SBSP_COLLISION_RESOURCE);
		struct h3_resource *r = &build->collision_resource;
		long first;
		unsigned long kind, at, definitions;

		boolean large = FALSE;

		if (datum == 0xFFFFFFFFUL || !h3_cache_resource_get(cache, (long)(datum & 0xFFFF), r) || r->page[0] == NONE)
		{
			build_fail(build, "its collision is damaged");
			goto done;
		}
		/* (ODST: the level's collision the large collision BSP, the root's
		second block, when the first is empty) */
		if (h3_odst && h3_resource_read32(r, r->root) < 1 && h3_resource_read32(r, r->root + 0xC) >= 1)
			large = TRUE;
		if (h3_resource_read32(r, r->root + (large ? 0xC : 0)) < 1 ||
			!h3_resource_pointer(r, r->root + (large ? 0x10 : 4), &kind, &at) || kind != 2)
		{
			build_fail(build, "its collision is damaged");
			goto done;
		}
		first = request_count;
		if (!collision_request(build, at, &build->collision, &requests, &request_count, &request_capacity, large))
		{
			build_fail(build, "its collision BSP is damaged");
			goto done;
		}
		for (i = first; i < request_count; i++)
			requests[i].tag = 1000 + (requests[i].tag - 1000), requests[i].context = (void *)-1L;
		build->definition_count = (long)h3_resource_read32(r, r->root + H3_DEFINITIONS_FIELD);
		if (build->definition_count < 0 || build->definition_count > 0x4000 ||
			(build->definition_count && (!h3_resource_pointer(r, r->root + H3_DEFINITIONS_FIELD + 4, &kind, &definitions) || kind != 2 ||
				definitions > r->control_size || (unsigned long)build->definition_count * H3_DEFINITION_SIZE > r->control_size - definitions)))
		{
			build->definition_count = 0;
		}
		if (getenv("HALO_H3_COLLISION_DEBUG"))
		{
			unsigned long o;

			fprintf(stderr, "h3 collision: control %lu bytes, root %lu, large %d, definitions %ld at %lu\n", r->control_size, r->root,
				(int)large, build->definition_count, build->definition_count ? definitions : 0);
			for (o = 0; o < 0x30; o += 4)
				fprintf(stderr, " root+%02lX %08lX\n", o, h3_resource_read32(r, r->root + o));
			for (o = 0; build->definition_count && o < 0x1A0 && definitions + o + 4 <= r->control_size; o += 4)
				fprintf(stderr, " def+%03lX %08lX %g\n", o, read32(r->control + definitions + o), readf(r->control + definitions + o));
		}
		build->definition_collision = calloc(build->definition_count + 1, sizeof(*build->definition_collision));
		build->definition_radius = calloc(build->definition_count + 1, sizeof(float));
		build->definition_centre = calloc(3 * (build->definition_count + 1), sizeof(float));
		if (!build->definition_collision || !build->definition_radius || !build->definition_centre)
		{
			build_fail(build, "out of memory");
			goto done;
		}
		for (i = 0; i < build->definition_count; i++)
		{
			long k;

			first = request_count;
			build->definition_radius[i] = readf(r->control + definitions + H3_DEFINITION_SIZE * i + 0x10);
			for (k = 0; k < 3; k++)
				build->definition_centre[3 * i + k] = readf(r->control + definitions + H3_DEFINITION_SIZE * i + 4 + 4 * k);
			if (!collision_request(build, definitions + H3_DEFINITION_SIZE * i + 0x14, &build->definition_collision[i],
				&requests, &request_count, &request_capacity, FALSE))
			{
				request_count = first;
				memset(&build->definition_collision[i], 0, sizeof(build->definition_collision[i]));
				continue;
			}
			for (k = first; k < request_count; k++)
				requests[k].context = (void *)(-2L - i);
		}
	}

	/* the bitmaps */
	for (i = 0; i < build->bitmap_count; i++)
	{
		struct h3_page_request *q;

		if (build->bitmaps[i].generated || build->bitmaps[i].composite || build->bitmaps[i].mode == 3)
			continue;
		/* (a native bitmap: not read here, but for its means and alpha) */
		if (native_bitmaps_wanted() && bitmap_native_eligible(&build->bitmaps[i]))
		{
			build->bitmaps[i].native = TRUE;
			build->bitmaps[i].native_stats = bitmap_needs_stats(build, i);
			if (!build->bitmaps[i].native_stats)
				continue;
		}
		q = request_add(&requests, &request_count, &request_capacity);
		if (!q)
			break;
		q->page = build->bitmaps[i].page;
		q->offset = build->bitmaps[i].offset;
		q->size = build->bitmaps[i].size;
		q->tag = REQUEST_BITMAP;
		q->context = (void *)i;
	}

	/* every request's context, then the pages read */
	contexts = calloc(request_count + 1, sizeof(*contexts));
	if (!contexts)
	{
		build_fail(build, "out of memory");
		goto done;
	}
	for (i = 0; i < request_count; i++)
	{
		struct h3_page_request *q = &requests[i];
		struct request_context *c = &contexts[i];

		c->build = build;
		if (i < first_sky_request)
			c->kind = REQUEST_GEOMETRY, (void)first_bsp_request;
		else if (i < sky_request_end)
			c->kind = REQUEST_SKY_GEOMETRY;
		else if (i >= first_gear_request && i < gear_request_end)
			c->kind = REQUEST_GEAR_GEOMETRY;
		else if (i >= first_neighbour_request && i < neighbour_request_end && neighbour_index_of(q->context) != NONE)
		{
			c->kind = REQUEST_NEIGHBOUR_GEOMETRY;
			c->index = neighbour_index_of(q->context);
		}
		else if (i >= first_decorator_request && i < decorator_request_end)
		{
			long p;

			c->kind = REQUEST_DECORATOR_BUFFER;
			c->index = 0;
			for (p = 0; p < build->decorator_count; p++)
			{
				if (q->context == &build->decorators[p].geometry)
					c->kind = REQUEST_DECORATOR_GEOMETRY, c->index = p;
			}
		}
		else if (i >= first_prop_request && i < prop_request_end)
		{
			long p;

			c->kind = REQUEST_PROP_GEOMETRY;
			c->index = 0;
			for (p = 0; p < build->prop_count; p++)
			{
				if (q->context == &build->props[p].geometry)
					c->index = p;
			}
		}
		else if (q->tag >= 1000 && q->tag < 1008)
		{
			long which = (long)q->context;

			c->kind = which == -1 ? REQUEST_COLLISION : REQUEST_DEFINITION_COLLISION;
			c->index = which == -1 ? 0 : -2 - which;
			q->context = c;
			q->done = request_done;
			continue;
		}
		else
		{
			c->kind = q->tag;
			c->index = (long)q->context;
		}
		if (c->kind == REQUEST_GEOMETRY || c->kind == REQUEST_SKY_GEOMETRY)
		{
			/* (geometry_got reads the buffer's number from the request's tag) */
		}
		q->context = c;
		q->done = request_done;
	}
	HEAP_SAMPLE();
	{
		unsigned long long at = vita_host_time_us();
		boolean read = h3_cache_pages_read(cache, requests, request_count, why, sizeof(why), NULL);

		make_times.pages += vita_host_time_us() - at;
		if (!read)
		{
			build_fail(build, why);
			goto done;
		}
	}
	/* (the second pass: the lit bases, their details' means known) */
	{
		struct h3_page_request *second = calloc(build->bitmap_count + 1, sizeof(*second));
		struct request_context *second_contexts = calloc(build->bitmap_count + 1, sizeof(*second_contexts));
		long n = 0;
		boolean read_second;

		if (!second || !second_contexts)
		{
			free(second);
			free(second_contexts);
			build_fail(build, "out of memory");
			goto done;
		}
		for (i = 0; i < build->bitmap_count; i++)
		{
			if (build->bitmaps[i].mode != 3)
				continue;
			if (native_bitmaps_wanted() && bitmap_native_eligible(&build->bitmaps[i]))
			{
				build->bitmaps[i].native = TRUE;
				build->bitmaps[i].native_stats = bitmap_needs_stats(build, i);
				if (!build->bitmaps[i].native_stats)
					continue;
			}
			second[n].page = build->bitmaps[i].page;
			second[n].offset = build->bitmaps[i].offset;
			second[n].size = build->bitmaps[i].size;
			second_contexts[n].build = build;
			second_contexts[n].kind = REQUEST_BITMAP;
			second_contexts[n].index = i;
			second[n].context = &second_contexts[n];
			second[n].done = request_done;
			n++;
		}
		{
			unsigned long long at = vita_host_time_us();

			read_second = !n || h3_cache_pages_read(cache, second, n, why, sizeof(why), NULL);
			make_times.pages += vita_host_time_us() - at;
		}
		if (!read_second)
		{
			for (i = 0; i < n; i++)
			{
				if (!second[i].got)
					free(second[i].out);
			}
			free(second);
			free(second_contexts);
			build_fail(build, why);
			goto done;
		}
		free(second);
		free(second_contexts);
	}
	if (!native_bitmaps_place(build))
	{
		build_fail(build, "out of memory for the native bitmaps");
		goto done;
	}
	/* (the made sky's maps once the exposure is known: sky_haze_write) */
	{
		unsigned long long at = vita_host_time_us();

		for (i = 0; i < build->bitmap_count; i++)
		{
			if (build->bitmaps[i].product)
				bitmap_product_write(build, &build->bitmaps[i]);
			else if (build->bitmaps[i].composite)
				bitmap_composite_write(build, i);
		}
		make_times.products += vita_host_time_us() - at;
	}
	HEAP_SAMPLE();
	ok = TRUE;

done:
	for (i = 0; i < request_count; i++)
	{
		if (!requests[i].got)
			free(requests[i].out);
	}
	free(requests);
	free(contexts);

	return ok;
}

/* ---------- private code: the instanced geometry's objects */

/* a strip's next triangle (a, b, c counter-clockwise, Halo 3's): joined to
what is there by repeated indices, turned as its place turns it, given
clockwise (this engine's) - scene_pack_blocks.c's strip_triangle */
H3_ALIGN static void strip_triangle(unsigned short *strip, long *count, unsigned short a, unsigned short b, unsigned short c)
{
	unsigned short swap = b;

	b = c;
	c = swap;
	if (*count)
	{
		unsigned short last = strip[*count - 1];

		strip[(*count)++] = last;
		strip[(*count)++] = a;
		if ((*count) & 1)
			strip[(*count)++] = a;
	}
	strip[(*count)++] = a;
	strip[(*count)++] = b;
	strip[(*count)++] = c;
}

/* (rasterizer_geometry.c's compress_real_vector3d_to_int32_clamp) */
H3_ALIGN static unsigned long compress_model_vector(float const *vector)
{
	float i = vector[0] < -1.f ? -1.f : vector[0] > 1.f ? 1.f : vector[0];
	float j = vector[1] < -1.f ? -1.f : vector[1] > 1.f ? 1.f : vector[1];
	float k = vector[2] < -1.f ? -1.f : vector[2] > 1.f ? 1.f : vector[2];
	long ci = (long)floor((double)i * 1023.5f) & 0x7FF;
	long cj = (long)floor((double)j * 1023.5f) & 0x7FF;
	long ck = (long)floor((double)k * 511.5f) & 0x3FF;

	return (unsigned long)((((ck << 11) | cj) << 11) | ci);
}

H3_ALIGN static short compress_model_real(float value)
{
	float clamped = value < -1.f ? -1.f : value > 1.f ? 1.f : value;

	return (short)(long)floor((double)clamped * 32767.5f);
}

/* a definition's mesh made a model (at scale): its parts, one a shader,
compressed vertices and a strip each; FALSE if it has none drawn */
/* (a made model part's most triangles: its strip at most six indices a
triangle (strip_triangle), under 65535) */
enum { MODEL_PART_TRIANGLES = 10000 };

H3_ALIGN static boolean model_make(struct build *build, struct section const *s, float scale, struct model_made *model,
	float uv_scale)
{
	long p, n;
	float largest = 0.0f;
	long *remap = malloc((s->vertex_count + 1) * sizeof(long));

	long chunk_parts = 0;

	memset(model, 0, sizeof(*model));
	/* (a part of more triangles than a strip of this engine's holds - 65535
	indices, MAXIMUM_TRIANGLES_PER_MODEL_GEOMETRY_PART - made several:
	Guardian's and Longshore's biggest, 74509 and 67099 triangles, were
	refused whole by the map checker) */
	for (p = 0; p < s->part_count; p++)
		chunk_parts += s->parts[p].count / 3 / MODEL_PART_TRIANGLES + 1;
	model->parts = calloc(chunk_parts + 1, sizeof(*model->parts));
	if (!remap || !model->parts)
	{
		free(remap);
		free(model->parts);
		model->parts = NULL;
		return FALSE;
	}
	for (n = 0; n < s->vertex_count; n++)
	{
		float const *v = s->positions + 3 * n;
		float d = scale * sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

		if (d > model->radius)
			model->radius = d;
	}
	/* (the texture coordinates' largest, each shader's base scale on them:
	the model's base map scale a power of two over it) */
	for (p = 0; p < s->part_count; p++)
	{
		short shader = s->parts[p].material >= 0 && s->parts[p].material < build->material_count ?
			build->material_shader[s->parts[p].material] : NONE;
		long t;

		if (shader == NONE)
			continue;
		for (t = 0; t < s->parts[p].count; t++)
		{
			long v = s->indices[s->parts[p].first + t];
			float u = fabsf(s->coordinates[2 * v] * build->shaders[shader].base_scale[0]);
			float w = fabsf(s->coordinates[2 * v + 1] * build->shaders[shader].base_scale[1]);

			largest = u > largest ? u : largest;
			largest = w > largest ? w : largest;
		}
	}
	for (model->scale = 1.0f; model->scale < largest && model->scale < 65536.0f; model->scale *= 2.0f)
		;
	if (uv_scale > 0.0f)
		model->scale = uv_scale;
	for (p = 0; p < s->part_count; p++)
	{
	long part_first = s->parts[p].first, part_count = s->parts[p].count - s->parts[p].count % 3, chunk_first;

	for (chunk_first = 0; chunk_first < part_count || (chunk_first == 0 && part_count == 0); chunk_first += 3 * MODEL_PART_TRIANGLES)
	{
		short shader = s->parts[p].material >= 0 && s->parts[p].material < build->material_count ?
			build->material_shader[s->parts[p].material] : NONE;
		struct model_part_made *part;
		long first = part_first + chunk_first, t, used = 0;
		long count = part_count - chunk_first < 3 * MODEL_PART_TRIANGLES ? part_count - chunk_first : 3 * MODEL_PART_TRIANGLES;
		unsigned short *strip;
		unsigned char *out;
		double centroid[3] = { 0.0, 0.0, 0.0 };

		if (shader == NONE || count < 3)
		{
			if (getenv("HALO_H3_DEBUG") && count >= 3)
				fprintf(stderr, "h3 level: dropped model part: material %d has no shader, %ld triangles\n", s->parts[p].material, count / 3);
			continue;
		}
		for (n = 0; n < s->vertex_count; n++)
			remap[n] = -1;
		for (t = 0; t < count; t++)
		{
			long v = s->indices[first + t];

			if (remap[v] < 0)
				remap[v] = used++;
		}
		part = &model->parts[model->part_count];
		part->shader = shader;
		part->vertices = malloc((unsigned long)used * 32);
		strip = malloc((unsigned long)count * 2 * sizeof(unsigned short) + 8);
		if (!part->vertices || !strip)
		{
			free(part->vertices);
			free(strip);
			part->vertices = NULL;
			continue;
		}
		for (n = 0; n < s->vertex_count; n++)
		{
			float normal[3], binormal[3], tangent[3];
			int k;

			if (remap[n] < 0)
				continue;
			out = part->vertices + 32 * remap[n];
			for (k = 0; k < 3; k++)
			{
				writef(out + 4 * k, s->positions[3 * n + k] * scale);
				centroid[k] += s->positions[3 * n + k] * scale;
			}
			unpack_vector(s->packed[3 * n], normal);
			unpack_vector(s->packed[3 * n + 1], binormal);
			unpack_vector(s->packed[3 * n + 2], tangent);
			write32(out + 12, compress_model_vector(normal));
			write32(out + 16, compress_model_vector(binormal));
			write32(out + 20, compress_model_vector(tangent));
			write16(out + 24, compress_model_real(s->coordinates[2 * n] * build->shaders[shader].base_scale[0] / model->scale));
			write16(out + 26, compress_model_real(s->coordinates[2 * n + 1] * build->shaders[shader].base_scale[1] / model->scale));
			out[28] = 0;
			out[29] = 0;
			write16(out + 30, compress_model_real(1.0f));
		}
		{
			long indices = 0;

			for (t = 0; t + 2 < count; t += 3)
			{
				strip_triangle(strip, &indices, (unsigned short)remap[s->indices[first + t]],
					(unsigned short)remap[s->indices[first + t + 1]], (unsigned short)remap[s->indices[first + t + 2]]);
			}
			part->strip = (unsigned char *)strip;
			part->strip_bytes = (unsigned long)indices * 2;
			part->triangle_count = indices - 2;
			for (t = 0; t < indices; t++)
			{
				unsigned short value = strip[t];

				write16(part->strip + 2 * t, value);
			}
		}
		if (model_sources_wanted && (part->sources = malloc((unsigned long)(used + 1) * sizeof(long))) != NULL)
		{
			for (n = 0; n < s->vertex_count; n++)
				if (remap[n] >= 0)
					part->sources[remap[n]] = n;
		}
		part->vertex_count = used;
		part->vertex_bytes = (unsigned long)used * 32;
		for (n = 0; n < 3; n++)
			part->centroid[n] = used ? (float)(centroid[n] / used) : 0.0f;
		/* (the matchmaking Earth's core under its shell: blended parts are drawn by their
		centroids' distance and the two share theirs - the core's is moved 60 down its model's z
		(HALO_H3_EARTH_CORE_BEHIND), which draws it first from the menu's camera: checked by eye,
		+60 and 2000 drew it over the shell) */
		if (build->menu_level && !strcmp(tag_short_name(build->shaders[shader].path), "earth_core") &&
			env_float("HALO_H3_EARTH_CORE", 2.0f) == 2.0f)
			part->centroid[2] += env_float("HALO_H3_EARTH_CORE_BEHIND", -60.0f);
		model->part_count++;
		build->result->model_vertices += used;
	}
	}
	free(remap);

	return model->part_count > 0;
}

H3_ALIGN static void model_free(struct model_made *model)
{
	long p;

	for (p = 0; p < model->part_count; p++)
	{
		free(model->parts[p].vertices);
		free(model->parts[p].strip);
		free(model->parts[p].sources);
	}
	free(model->parts);
	memset(model, 0, sizeof(*model));
}

/* an instance's scale as a key's (hundredths) */
H3_ALIGN static long scale_key(float scale)
{
	long key = (long)floorf(scale * 100.0f + 0.5f);

	return key < 1 ? 100 : key;
}

/* the object (key) of a definition at a scale: found or added (NONE: none) */
H3_ALIGN static long object_key(struct build *build, short definition, long scale)
{
	long i;
	struct object_key *grown;

	for (i = 0; i < build->key_count; i++)
	{
		if (build->keys[i].definition == definition && build->keys[i].scale == scale)
			return i;
	}
	grown = realloc(build->keys, (build->key_count + 1) * sizeof(*grown));
	if (!grown)
		return NONE;
	build->keys = grown;
	memset(&build->keys[build->key_count], 0, sizeof(*grown));
	build->keys[build->key_count].definition = definition;
	build->keys[build->key_count].scale = scale;
	build->keys[build->key_count].slot = NONE;
	build->keys[build->key_count].model = NONE;
	build->keys[build->key_count].prop = NONE;
	return build->key_count++;
}

/* the cluster that holds a point (the smallest whose bounds hold it, else
the nearest) */
enum { CLUSTER_SURFACE_ROOM = 32000 };

/* the cluster that holds a point (the smallest whose bounds hold it, else
the nearest) with room for surfaces more (CLUSTER_SURFACE_ROOM; else the
nearest that has) */
H3_ALIGN static short cluster_of_room(struct build *build, float const centre[3], long surfaces)
{
	float best = 1e30f;
	short cluster = 0;
	long j;
	int k;

	for (j = 0; j < build->cluster_count; j++)
	{
		unsigned char const *b = h3_cache_at(build->cache, build->clusters + H3_CLUSTER_SIZE * j, 24);
		float bounds[6], d = 0.0f;

		if (!b || (surfaces > 0 && j < 512 && build->cluster_surfaces[j] + surfaces > CLUSTER_SURFACE_ROOM))
			continue;
		memcpy(bounds, b, sizeof(bounds));
		for (k = 0; k < 3; k++)
		{
			float lo = bounds[2 * k], hi = bounds[2 * k + 1];

			if (centre[k] < lo)
				d += (lo - centre[k]) * (lo - centre[k]);
			else if (centre[k] > hi)
				d += (centre[k] - hi) * (centre[k] - hi);
		}
		if (d == 0.0f)
			d = -1.0f / (1.0f + (bounds[1] - bounds[0]) * (bounds[3] - bounds[2]) * (bounds[5] - bounds[4]));
		if (d < best)
		{
			best = d;
			cluster = (short)j;
		}
	}
	return cluster;
}

#include "h3_level_neighbours.inc"

struct instance_order { long index; float size; };

H3_ALIGN static int instance_order_compare(void const *a, void const *b)
{
	float x = ((struct instance_order const *)a)->size, y = ((struct instance_order const *)b)->size;

	return x > y ? -1 : x < y ? 1 : 0;
}

/* where a direction of the sky dome is on its map: the zenith the middle, the
horizon a circle, 15 degrees under it the rim */
H3_ALIGN static void sky_dome_coordinates(float const *q, float *uv)
{
	float flat = sqrtf(q[0] * q[0] + q[1] * q[1]), elevation = atan2f(q[2], flat + 1.0f);
	float r = (1.5707963f - elevation) / (1.5707963f + 0.2617994f);

	r = r < 0.0f ? 0.0f : r > 1.0f ? 1.0f : r;
	uv[0] = 0.5f + 0.48f * r * (flat > 1e-3f ? q[0] / flat : 0.0f);
	uv[1] = 0.5f + 0.48f * r * (flat > 1e-3f ? q[1] / flat : 0.0f);
}

/* a dome texel's light from its triangle's corners (weights w): their lit
colours mixed (texel_atmosphere off), or their albedo and positions mixed
and that point put through the sky's atmosphere (sky_dome_draw) */
H3_ALIGN static void sky_dome_texel(struct build *build, struct section const *s, long const corner[3], float const w[3],
	float const *lit, float const *albedo, boolean texel_atmosphere, float *o)
{
	int k;

	if (!texel_atmosphere)
	{
		for (k = 0; k < 3; k++)
			o[k] = w[0] * lit[3 * corner[0] + k] + w[1] * lit[3 * corner[1] + k] + w[2] * lit[3 * corner[2] + k];
		return;
	}
	{
		float point[3], extinction[3], inscatter[3];

		for (k = 0; k < 3; k++)
			point[k] = w[0] * s->positions[3 * corner[0] + k] + w[1] * s->positions[3 * corner[1] + k] + w[2] * s->positions[3 * corner[2] + k];
		atmosphere_scatter(&build->atmosphere_sky, build->view_point, point, extinction, inscatter);
		for (k = 0; k < 3; k++)
			o[k] = (w[0] * albedo[3 * corner[0] + k] + w[1] * albedo[3 * corner[1] + k] + w[2] * albedo[3 * corner[2] + k]) * extinction[k] +
				inscatter[k];
	}
}

/* the sky dome's triangles (count indices from first of the section's) drawn
into the dome's map as Halo 3 draws them (static_per_vertex_color: the
vertex's colour times the albedo, times the atmosphere's extinction, plus its
inscatter, between a triangle's corners), and the vertices given the map's
coordinates. FALSE: it has no vertex colours or the sky no atmosphere (the
made gradient, as before), or HALO_H3_SKY_DOME=0 */
H3_ALIGN static boolean sky_dome_draw(struct build *build, struct section *s, long first, long count)
{
	float *lit, *albedo;
	long t, v;
	/* (the atmosphere at each texel: Halo 3 draws the dome's own triangles
	on the screen, this engine a map of it; with the atmosphere worked at
	the 526 vertices and drawn straight between them, the sun's Mie glow -
	sharp around the sun (g 0.6) - came out as flat facets and streaks
	between the dome's long triangles, the "bands" of the matchmaking sky.
	Now each texel's point on its triangle (its corners' positions mixed as
	its colour is) is put through the atmosphere, the colour times albedo
	alone mixed between corners. HALO_H3_SKY_DOME_TEXEL_ATMOSPHERE=0: as
	before) */
	boolean texel_atmosphere = env_float("HALO_H3_SKY_DOME_TEXEL_ATMOSPHERE", 1.0f) != 0.0f;

	if (!s->colours || !build->atmosphere_sky.on || env_float("HALO_H3_SKY_DOME", 1.0f) == 0.0f || count < 3)
		return FALSE;
	if (!build->sky_dome_image)
		build->sky_dome_image = calloc((size_t)SKY_DOME_SIDE * SKY_DOME_SIDE, 4 * sizeof(float));
	lit = malloc((size_t)s->vertex_count * 3 * sizeof(float));
	albedo = malloc((size_t)s->vertex_count * 3 * sizeof(float));
	if (!build->sky_dome_image || !lit || !albedo)
	{
		free(lit);
		free(albedo);
		return FALSE;
	}
	for (v = 0; v < s->vertex_count; v++)
	{
		float extinction[3], inscatter[3];
		int k;

		atmosphere_scatter(&build->atmosphere_sky, build->view_point, s->positions + 3 * v, extinction, inscatter);
		for (k = 0; k < 3; k++)
		{
			albedo[3 * v + k] = s->colours[3 * v + k] * build->sky_dome_albedo[k];
			lit[3 * v + k] = albedo[3 * v + k] * extinction[k] + inscatter[k];
		}
		if (getenv("HALO_H3_SKY_DEBUG") && v % 61 == 0)
		{
			float const *q = s->positions + 3 * v;

			platform_log("h3 sky dome: azimuth %.0f elevation %.1f colour %.3f %.3f %.3f extinction %.3f %.3f %.3f inscatter %.4f %.4f %.4f",
				atan2f(q[1], q[0]) * 57.29578f, atan2f(q[2], sqrtf(q[0] * q[0] + q[1] * q[1]) + 1.0f) * 57.29578f, s->colours[3 * v],
				s->colours[3 * v + 1], s->colours[3 * v + 2], extinction[0], extinction[1], extinction[2], inscatter[0], inscatter[1], inscatter[2]);
		}
	}
	for (t = 0; t + 2 < count; t += 3)
	{
		long corner[3] = { s->indices[first + t], s->indices[first + t + 1], s->indices[first + t + 2] };
		float uv[3][2], area;
		long x0, x1, y0, y1, x, y;
		int k;

		for (k = 0; k < 3; k++)
		{
			sky_dome_coordinates(s->positions + 3 * corner[k], uv[k]);
			uv[k][0] *= SKY_DOME_SIDE;
			uv[k][1] *= SKY_DOME_SIDE;
		}
		area = (uv[1][0] - uv[0][0]) * (uv[2][1] - uv[0][1]) - (uv[2][0] - uv[0][0]) * (uv[1][1] - uv[0][1]);
		if (fabsf(area) < 1e-6f)
			continue;
		x0 = (long)floorf(fminf(uv[0][0], fminf(uv[1][0], uv[2][0])));
		x1 = (long)ceilf(fmaxf(uv[0][0], fmaxf(uv[1][0], uv[2][0])));
		y0 = (long)floorf(fminf(uv[0][1], fminf(uv[1][1], uv[2][1])));
		y1 = (long)ceilf(fmaxf(uv[0][1], fmaxf(uv[1][1], uv[2][1])));
		x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
		x1 = x1 > SKY_DOME_SIDE - 1 ? SKY_DOME_SIDE - 1 : x1, y1 = y1 > SKY_DOME_SIDE - 1 ? SKY_DOME_SIDE - 1 : y1;
		for (y = y0; y <= y1; y++)
		{
			for (x = x0; x <= x1; x++)
			{
				float px = x + 0.5f, py = y + 0.5f, w[3];
				float *o = build->sky_dome_image + 4 * (y * SKY_DOME_SIDE + x);

				w[0] = ((uv[1][0] - px) * (uv[2][1] - py) - (uv[2][0] - px) * (uv[1][1] - py)) / area;
				w[1] = ((uv[2][0] - px) * (uv[0][1] - py) - (uv[0][0] - px) * (uv[2][1] - py)) / area;
				w[2] = 1.0f - w[0] - w[1];
				/* (a texel whose middle the triangle misses by under a texel
				still takes it, if nothing has drawn it: no seams of nothing) */
				if (w[0] < -0.02f || w[1] < -0.02f || w[2] < -0.02f)
				{
					if (o[3] > 0.0f || w[0] < -0.75f || w[1] < -0.75f || w[2] < -0.75f)
						continue;
					for (k = 0; k < 3; k++)
						w[k] = w[k] < 0.0f ? 0.0f : w[k];
					{
						float sum = w[0] + w[1] + w[2];

						for (k = 0; k < 3; k++)
							w[k] /= sum > 0.0f ? sum : 1.0f;
					}
					sky_dome_texel(build, s, corner, w, lit, albedo, texel_atmosphere, o);
					o[3] = 0.5f;
					continue;
				}
				sky_dome_texel(build, s, corner, w, lit, albedo, texel_atmosphere, o);
				o[3] = 1.0f;
			}
		}
	}
	for (t = 0; t < count; t++)
		sky_dome_coordinates(s->positions + 3 * s->indices[first + t], s->coordinates + 2 * s->indices[first + t]);
	free(lit);
	free(albedo);
	return TRUE;
}

/* a rule of the main menu's sky on: by default on the main menu's level
alone (the multiplayer skies are tuned without it, not checked with it); the
setting 1 every level's, 0 none */
H3_ALIGN static boolean menu_rule(struct build const *build, char const *setting)
{
	char const *env = getenv(setting);

	if (env && *env)
		return atoi(env) != 0;
	return build->menu_level;
}

/* the sky: its model's meshes as level geometry, in cluster, scaled about
the level's middle to inside the far clip (HALO_H3_SKY_SCALE) */
/* a cloud's triangle's vertices' light (extinction x colour, inscatter: 6 values a vertex)
spread into its map's grid of cells by where the triangle lies on the map (its texture
coordinates, wrapped) - each cell the values at its middle, weighted */
H3_ALIGN static void haze_grid_triangle(float *grid, float const *uv0, float const *uv1, float const *uv2, float const *l0, float const *l1,
	float const *l2)
{
	float u[3] = { uv0[0] * HAZE_GRID, uv1[0] * HAZE_GRID, uv2[0] * HAZE_GRID };
	float v[3] = { uv0[1] * HAZE_GRID, uv1[1] * HAZE_GRID, uv2[1] * HAZE_GRID };
	float area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
	long x0, x1, y0, y1, x, y;

	if (fabsf(area) < 1e-6f)
		return;
	x0 = (long)floorf(fminf(u[0], fminf(u[1], u[2])));
	x1 = (long)ceilf(fmaxf(u[0], fmaxf(u[1], u[2])));
	y0 = (long)floorf(fminf(v[0], fminf(v[1], v[2])));
	y1 = (long)ceilf(fmaxf(v[0], fmaxf(v[1], v[2])));
	if (x1 - x0 > 4 * HAZE_GRID || y1 - y0 > 4 * HAZE_GRID)
		return;
	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float a = ((u[1] - px) * (v[2] - py) - (u[2] - px) * (v[1] - py)) / area;
			float b = ((u[2] - px) * (v[0] - py) - (u[0] - px) * (v[2] - py)) / area;
			float c = 1.0f - a - b;
			float *cell;
			int k;

			if (a < -0.01f || b < -0.01f || c < -0.01f)
				continue;
			cell = grid + 7 * (((y % HAZE_GRID + HAZE_GRID) % HAZE_GRID) * HAZE_GRID + (x % HAZE_GRID + HAZE_GRID) % HAZE_GRID);
			for (k = 0; k < 6; k++)
				cell[k] += a * l0[k] + b * l1[k] + c * l2[k];
			cell[6] += 1.0f;
		}
	}
}

/* (round 12) as haze_grid_triangle over haze_cells: no wrap - a map drawn once, 0..1 */
H3_ALIGN static void haze_cells_triangle(float *grid, float const *uv0, float const *uv1, float const *uv2, float const *l0, float const *l1,
	float const *l2)
{
	float u[3] = { uv0[0] * TEXEL_GRID, uv1[0] * TEXEL_GRID, uv2[0] * TEXEL_GRID };
	float v[3] = { uv0[1] * TEXEL_GRID, uv1[1] * TEXEL_GRID, uv2[1] * TEXEL_GRID };
	float area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
	long x0, x1, y0, y1, x, y;

	if (fabsf(area) < 1e-6f)
		return;
	x0 = (long)floorf(fminf(u[0], fminf(u[1], u[2]))) - 1;
	x1 = (long)ceilf(fmaxf(u[0], fmaxf(u[1], u[2]))) + 1;
	y0 = (long)floorf(fminf(v[0], fminf(v[1], v[2]))) - 1;
	y1 = (long)ceilf(fmaxf(v[0], fmaxf(v[1], v[2]))) + 1;
	for (y = y0 < 0 ? 0 : y0; y <= y1 && y < TEXEL_GRID; y++)
	{
		for (x = x0 < 0 ? 0 : x0; x <= x1 && x < TEXEL_GRID; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float a = ((u[1] - px) * (v[2] - py) - (u[2] - px) * (v[1] - py)) / area;
			float b = ((u[2] - px) * (v[0] - py) - (u[0] - px) * (v[2] - py)) / area;
			float c = 1.0f - a - b;
			float *cell = grid + 7 * (y * TEXEL_GRID + x);
			int k;

			if (a < -0.01f || b < -0.01f || c < -0.01f)
				continue;
			for (k = 0; k < 6; k++)
				cell[k] += a * l0[k] + b * l1[k] + c * l2[k];
			cell[6] += 1.0f;
		}
	}
}

/* (round 12) where the main menu's far terrain and skyline are seen from, for their haze: the camera tracks'
start, at the cliff (the level's bounds' middle, the make's view point, is 300 units out over the plain and 24 up).
HALO_H3_MENU_HAZE_VIEW="x y z" */
H3_ALIGN static void menu_haze_view(struct build const *build, float view[3])
{
	char const *setting = getenv("HALO_H3_MENU_HAZE_VIEW");

	view[0] = -9.6f, view[1] = 6.7f, view[2] = -0.1f;
	if (setting && sscanf(setting, "%f %f %f", &view[0], &view[1], &view[2]) == 3)
		return;
	(void)build;
}

H3_ALIGN static void sky_add(struct build *build, short cluster, float const *bounds)
{
	struct h3_cache *cache = build->cache;
	long sky_tag = sky_model(build);
	struct h3_cache_tag t;
	long material_count, i;
	unsigned long materials;
	short *shaders, *saved_shaders;
	long saved_count;
	float matrix[13];

	if (sky_tag == NONE || !build->sky_geometry.mesh_count || !h3_cache_tag_get(cache, sky_tag, &t) ||
		!h3_cache_block(cache, t.address + H3_MODE_MATERIALS, 0x24, &material_count, &materials))
	{
		return;
	}
	shaders = malloc((material_count + 1) * sizeof(short));
	if (!shaders)
		return;
	for (i = 0; i < material_count; i++)
	{
		shaders[i] = shader_for(build, h3_cache_reference(cache, materials + 0x24 * i));
		if (shaders[i] != NONE && getenv("HALO_H3_SKIP") &&
			strstr(getenv("HALO_H3_SKIP"), tag_short_name(h3_cache_tag_name(cache, build->shaders[shaders[i]].h3_tag))))
		{
			shaders[i] = NONE;
		}
		/* (the sky's: two-sided, blended, drawn far off) */
		if (shaders[i] != NONE && build->shaders[shaders[i]].group == 'senv' && !getenv("HALO_H3_SKY_OPAQUE"))
		{
			char const *name = tag_short_name(h3_cache_tag_name(cache, build->shaders[shaders[i]].h3_tag));
			struct shader *s = &build->shaders[shaders[i]];

			if (strstr(name, "cloud") || strstr(name, "sundisk"))
				s->group = 'schi', s->blend = 3 | 0x100;
		}
		if (shaders[i] != NONE && getenv("HALO_H3_SKY_DEBUG"))
			platform_log("h3 sky: material %ld %s: group %08lx blend %x bitmap %d", i, build->shaders[shaders[i]].path,
				(unsigned long)build->shaders[shaders[i]].group, (unsigned)build->shaders[shaders[i]].blend, (int)build->shaders[shaders[i]].bitmap);
	}
	memset(matrix, 0, sizeof(matrix));
	matrix[0] = matrix[4] = matrix[8] = 1.0f;
	matrix[9] = 0.5f * (bounds[0] + bounds[1]);
	matrix[10] = 0.5f * (bounds[2] + bounds[3]);
	matrix[11] = env_float("HALO_H3_SKY_Z", 0.0f);
	/* (the main menu's: at its own size and place - its plain, the Ark's portal and the storm are
	where the scene's cameras and objects expect them; h3_menu.c sets the far clip for it.
	Elsewhere scaled to inside the far clip, as before) */
	matrix[12] = env_float("HALO_H3_SKY_SCALE", build->menu_level ? 1.0f : 0.06f);
	if (build->menu_level && matrix[12] == 1.0f)
		matrix[9] = matrix[10] = 0.0f;
	saved_shaders = build->material_shader;
	saved_count = build->material_count;
	build->material_shader = shaders;
	build->material_count = material_count;
	for (i = 0; i < build->sky_geometry.mesh_count; i++)
	{
		struct section s;

		if (!section_read(build, &build->sky_geometry, i, &s))
			continue;
		/* (h3/pc-acc: how much of the sky model Halo 3's sky atmosphere
		lets through, its vertices' mean - atmosphere_sky_hidden) */
		{
			long v;

			for (v = 0; v < s.vertex_count && build->atmosphere_sky.on; v++)
			{
				float extinction[3], inscatter[3];

				atmosphere_scatter(&build->atmosphere_sky, build->view_point, s.positions + 3 * v, extinction, inscatter);
				build->sky_extinction_sum += (extinction[0] + extinction[1] + extinction[2]) / 3.0;
				build->sky_extinction_count++;
			}
		}
		if (getenv("HALO_H3_DEBUG"))
			fprintf(stderr, "h3 level: sky mesh %ld: %ld vertices, %ld indices, %ld parts, material %d\n", i, s.vertex_count,
				s.index_count, s.part_count, s.part_count ? s.parts[0].material : -1);
		/* (the dome's texture coordinates its elevation's: the gradient's) */
		{
			long p, t;

			for (p = 0; p < s.part_count; p++)
			{
				short shader = s.parts[p].material >= 0 && s.parts[p].material < material_count ? shaders[s.parts[p].material] : NONE;

				if (shader == NONE || !build->shaders[shader].dome)
					continue;
				if (sky_dome_draw(build, &s, s.parts[p].first, s.parts[p].count))
					continue;
				for (t = 0; t < s.parts[p].count; t++)
				{
					long v = s.indices[s.parts[p].first + t];
					float const *q = s.positions + 3 * v;
					float elevation = atan2f(q[2], sqrtf(q[0] * q[0] + q[1] * q[1]) + 1.0f);

					s.coordinates[2 * v] = 0.5f;
					s.coordinates[2 * v + 1] = 0.8f - 0.8f * elevation / 1.5707963f;
					if (s.coordinates[2 * v + 1] < 0.01f)
						s.coordinates[2 * v + 1] = 0.01f;
					if (s.coordinates[2 * v + 1] > 0.99f)
						s.coordinates[2 * v + 1] = 0.99f;
				}
			}
		}
		if (getenv("HALO_H3_SKY_UV_DEBUG"))
		{
			long p, t;

			for (p = 0; p < s.part_count; p++)
			{
				short shader = s.parts[p].material >= 0 && s.parts[p].material < material_count ? shaders[s.parts[p].material] : NONE;
				float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
				float plo[4] = { 1e9f, 1e9f, 1e9f, 1e9f }, phi[4] = { -1e9f, -1e9f, -1e9f, -1e9f };

				for (t = 0; t < s.parts[p].count; t++)
				{
					long v = s.indices[s.parts[p].first + t];
					float const *q = s.positions + 3 * v;
					float place[4] = { q[0], q[1], q[2], sqrtf(q[0] * q[0] + q[1] * q[1]) };
					int k;

					for (k = 0; k < 2; k++)
					{
						lo[k] = fminf(lo[k], s.coordinates[2 * v + k]);
						hi[k] = fmaxf(hi[k], s.coordinates[2 * v + k]);
					}
					for (k = 0; k < 4; k++)
					{
						plo[k] = fminf(plo[k], place[k]);
						phi[k] = fmaxf(phi[k], place[k]);
					}
				}
				platform_log("h3 sky uv: mesh %ld part %ld %s: u %.3f..%.3f v %.3f..%.3f, x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f, from the axis %.0f..%.0f (%ld indices)", i, p,
					shader != NONE ? build->shaders[shader].path : "-", lo[0], hi[0], lo[1], hi[1], plo[0], phi[0], plo[1], phi[1], plo[2], phi[2],
					plo[3], phi[3], (long)s.parts[p].count);
			}
		}
		/* (each hazed map's sky vertices: their scattering from the level's
		middle, summed - the sky model's own coordinates, Halo 3's sky object
		at the origin) */
		{
			long p, t;

			for (p = 0; p < s.part_count; p++)
			{
				short shader = s.parts[p].material >= 0 && s.parts[p].material < material_count ? shaders[s.parts[p].material] : NONE;
				struct bitmap *hb = shader != NONE && build->shaders[shader].bitmap != NONE ? &build->bitmaps[build->shaders[shader].bitmap] : NULL;

				if (!hb || !hb->hazed)
					continue;
				for (t = 0; t < s.parts[p].count; t++)
				{
					long v = s.indices[s.parts[p].first + t];
					float extinction[3], inscatter[3];
					int k;

					atmosphere_scatter(&build->atmosphere_sky, build->view_point, s.positions + 3 * v, extinction, inscatter);
					/* (a cloud's vertices' colours: what lights it) */
					if (hb->cloud && s.colours)
						hb->haze_coloured = TRUE;
					for (k = 0; k < 3; k++)
					{
						hb->haze_sum[k] += extinction[k] * (hb->cloud && s.colours ? s.colours[3 * v + k] : 1.0f);
						hb->haze_sum[3 + k] += inscatter[k];
					}
					hb->haze_sum[6] += 1.0;
				}
				/* (a coloured cloud's light over its map, cell by cell: its vertices'
				colours are its light - one mean for a whole layer drew the storm and
				the cloud wrap one colour. The main menu's rule, menu_rule:
				HALO_H3_CLOUD_TEXEL_LIGHT) */
				/* (round 12: the main menu's far terrain and its skyline - their haze vertex by vertex, as Halo 3
				scatters to each sky vertex, spread over their maps: one mean a map drew the plain one tone to
				the horizon and left the skyline out) */
				if (hb->haze_texel && s.coordinates && (hb->haze_cells || (hb->haze_cells = calloc(TEXEL_GRID * TEXEL_GRID * 7, sizeof(float))) != NULL))
				{
					long first = s.parts[p].first;
					float view[3];

					menu_haze_view(build, view);
					for (t = 0; t + 2 < s.parts[p].count; t += 3)
					{
						long tri[3], q;
						float light[3][6];

						tri[0] = s.indices[first + t];
						tri[1] = s.indices[first + t + 1];
						tri[2] = s.indices[first + t + 2];
						if (tri[0] == tri[1] || tri[1] == tri[2] || tri[0] == tri[2])
							continue;
						for (q = 0; q < 3; q++)
							atmosphere_scatter(&build->atmosphere_sky, view, s.positions + 3 * tri[q], light[q], light[q] + 3);
						haze_cells_triangle(hb->haze_cells, s.coordinates + 2 * tri[0], s.coordinates + 2 * tri[1], s.coordinates + 2 * tri[2],
							light[0], light[1], light[2]);
					}
				}
				if (hb->cloud && s.colours && s.coordinates && menu_rule(build, "HALO_H3_CLOUD_TEXEL_LIGHT") &&
					(hb->haze_grid || (hb->haze_grid = calloc(HAZE_GRID * HAZE_GRID * 7, sizeof(float))) != NULL))
				{
					long first = s.parts[p].first, count = s.parts[p].count;

					for (t = 0; t + 2 < count; t += s.parts[p].type == 5 ? 1 : 3)
					{
						long tri[3], q;
						float light[3][6];

						tri[0] = s.indices[first + t];
						tri[1] = s.indices[first + t + 1];
						tri[2] = s.indices[first + t + 2];
						if (tri[0] == tri[1] || tri[1] == tri[2] || tri[0] == tri[2])
							continue;
						for (q = 0; q < 3; q++)
						{
							float extinction[3], inscatter[3];
							int k;

							atmosphere_scatter(&build->atmosphere_sky, build->view_point, s.positions + 3 * tri[q], extinction, inscatter);
							for (k = 0; k < 3; k++)
							{
								light[q][k] = extinction[k] * s.colours[3 * tri[q] + k];
								light[q][3 + k] = inscatter[k];
							}
						}
						haze_grid_triangle(hb->haze_grid, s.coordinates + 2 * tri[0], s.coordinates + 2 * tri[1], s.coordinates + 2 * tri[2],
							light[0], light[1], light[2]);
					}
				}
			}
		}
		if (getenv("HALO_H3_SKY_GEOMETRY"))
			geometry_add(build, &s, cluster, matrix, page_bright(build));
		else
		{
			/* (this engine's sky: a sky tag's model, drawn about the camera at
			a 1024th - render_sky.c - behind every cluster that has it) */
			struct model_made mesh;

			if (model_make(build, &s, env_float("HALO_H3_SKY_MODEL_SCALE", 1.0f), &mesh, 128.0f))
			{
				struct model_part_made *grown;

				/* (a blended part is drawn in the order of its centroid's distance
				from the eye, which is the sky's middle: a layer wrapped round it -
				the main menu's clouds_horizon_wrap, its centroid the middle - came
				last, over the nearer tether and cards. Its centroid put at its
				vertices' mean distance, in its own direction. The main menu's
				rule, menu_rule: HALO_H3_SKY_SORT) */
				if (menu_rule(build, "HALO_H3_SKY_SORT"))
				{
					long j, p, t;

					for (j = 0; j < mesh.part_count; j++)
					{
						double sum = 0.0;
						long used = 0;
						float length, *c = mesh.parts[j].centroid;

						for (p = 0; p < s.part_count; p++)
						{
							if (s.parts[p].material < 0 || s.parts[p].material >= material_count || shaders[s.parts[p].material] != mesh.parts[j].shader)
								continue;
							for (t = 0; t < s.parts[p].count; t++)
							{
								float const *q = s.positions + 3 * s.indices[s.parts[p].first + t];

								sum += sqrt((double)q[0] * q[0] + (double)q[1] * q[1] + (double)q[2] * q[2]);
								used++;
							}
						}
						if (!used)
							continue;
						length = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
						if (length < 1e-4f)
						{
							c[0] = c[1] = 0.0f;
							c[2] = (float)(sum / used) * env_float("HALO_H3_SKY_MODEL_SCALE", 1.0f);
						}
						else
						{
							float r = (float)(sum / used) * env_float("HALO_H3_SKY_MODEL_SCALE", 1.0f) / length;

							c[0] *= r, c[1] *= r, c[2] *= r;
						}
						if (getenv("HALO_H3_SKY_DEBUG"))
							platform_log("h3 sky: part %ld shader %d: centroid %.1f %.1f %.1f (mean distance %.1f)", j, (int)mesh.parts[j].shader,
								c[0], c[1], c[2], (float)(sum / used) * env_float("HALO_H3_SKY_MODEL_SCALE", 1.0f));
					}
				}
				grown = realloc(build->sky_model.parts,
					(build->sky_model.part_count + mesh.part_count) * sizeof(*grown));

				if (grown)
				{
					memcpy(grown + build->sky_model.part_count, mesh.parts, mesh.part_count * sizeof(*grown));
					build->sky_model.parts = grown;
					build->sky_model.part_count += mesh.part_count;
					if (mesh.scale > build->sky_model.scale)
						build->sky_model.scale = mesh.scale;
					free(mesh.parts);
				}
				else
					model_free(&mesh);
			}
		}
		section_free(&s);
	}
	/* (and the parts in that order, the farthest first: the sky's blended
	parts are drawn as they come, render_sky) */
	if (menu_rule(build, "HALO_H3_SKY_SORT") && build->sky_model.part_count > 1)
	{
		long a, b;

		for (a = 1; a < build->sky_model.part_count; a++)
		{
			struct model_part_made kept = build->sky_model.parts[a];
			float d = kept.centroid[0] * kept.centroid[0] + kept.centroid[1] * kept.centroid[1] + kept.centroid[2] * kept.centroid[2];

			for (b = a; b > 0; b--)
			{
				float const *c = build->sky_model.parts[b - 1].centroid;

				if (c[0] * c[0] + c[1] * c[1] + c[2] * c[2] >= d)
					break;
				build->sky_model.parts[b] = build->sky_model.parts[b - 1];
			}
			build->sky_model.parts[b] = kept;
		}
	}
	build->material_shader = saved_shaders;
	build->material_count = saved_count;
	free(shaders);
}

/* whether a point is in one of the level's leaves (not solid nor outside):
the walk of this engine's bsp3d_test_point over the Halo 3 collision BSP's
3D nodes (h3_collision_sizes: plane at 0, back and front children of 24
bits at 2 and 5, the top bit a leaf, all ones none) */
H3_ALIGN static unsigned long slot_group(long slot);

H3_ALIGN static boolean point_in_level(struct build const *build, float const p[3])
{
	struct collision_bsp const *bsp = &build->collision;
	unsigned long node = 0;
	int depth = 0;

	if (!bsp->counts[0] || !bsp->arrays[0] || !bsp->arrays[1])
		return TRUE;
	for (;;)
	{
		unsigned char const *n;
		unsigned char const *plane;
		unsigned short plane_index;
		float d;

		if (node >= (unsigned long)bsp->counts[0] || depth++ > 256)
			return FALSE;
		if (bsp->large)
		{
			unsigned long large_plane;

			/* (ODST's large collision BSP: longs, the top bit a leaf) */
			n = bsp->arrays[0] + 12 * node;
			large_plane = read32(n) & 0x7FFFFFFFUL;
			if (large_plane >= (unsigned long)bsp->counts[1])
				return FALSE;
			plane = bsp->arrays[1] + 16 * large_plane;
			d = readf(plane) * p[0] + readf(plane + 4) * p[1] + readf(plane + 8) * p[2] - readf(plane + 12);
			node = read32(n + (d >= 0.0f ? 8 : 4));
			if (node == 0xFFFFFFFFUL)
				return FALSE;
			if (node & 0x80000000UL)
				return TRUE;
			continue;
		}
		n = bsp->arrays[0] + 8 * node;
		plane_index = (unsigned short)read16(n);
		if (plane_index >= bsp->counts[1])
			return FALSE;
		plane = bsp->arrays[1] + 16 * plane_index;
		d = readf(plane) * p[0] + readf(plane + 4) * p[1] + readf(plane + 8) * p[2] - readf(plane + 12);
		node = d >= 0.0f ? (n[5] | (n[6] << 8) | ((unsigned long)n[7] << 16)) : (n[2] | (n[3] << 8) | ((unsigned long)n[4] << 16));
		if (node == 0xFFFFFF)
			return FALSE;
		if (node & 0x800000)
			return TRUE;
	}
}

/* an instance's placement's yaw, pitch and roll: those of which this
engine's matrix4x3_rotation_from_angles (vectors3d_from_euler_angles3d,
which places an object) makes the instance's forward, left and up again -
its forward (cy cp, sy cr - cy sp sr, cy sp cr + sy sr), left (-sy cp,
sy sp sr + cy cr, cy sr - sy sp cr), up (-sp, -cp sr, cp cr); at a pitch
of a quarter turn (up along x) no roll, the yaw from forward's y and left's */
H3_ALIGN static void instance_angles(struct instance const *instance, float angles[3])
{
	float const *f = instance->matrix, *l = instance->matrix + 3, *u = instance->matrix + 6;

	angles[1] = asinf(-u[0] > 1.0f ? 1.0f : -u[0] < -1.0f ? -1.0f : -u[0]);
	if (sqrtf(u[1] * u[1] + u[2] * u[2]) < 0.01f)
	{
		angles[0] = atan2f(f[1], l[1]);
		angles[2] = 0.0f;
	}
	else
	{
		angles[0] = atan2f(-l[0], f[0]);
		angles[2] = atan2f(-u[1], u[2]);
	}
}

/* whether an instance placed as an object would be placed by this engine:
its origin, or its key's centre where object_types_place_objects puts it
(matrix4x3_rotation_from_angles of the placement's angles, as it is), in a
leaf */
H3_ALIGN static boolean instance_placeable(struct build const *build, struct instance const *instance,
	struct object_key const *key)
{
	float a[3], n[3][3], centre[3];
	float cr, sr, cp, sp, cy, sy;
	int k;

	if (point_in_level(build, instance->matrix + 9))
		return TRUE;
	instance_angles(instance, a);
	cy = cosf(a[0]); sy = sinf(a[0]); cp = cosf(a[1]); sp = sinf(a[1]); cr = cosf(a[2]); sr = sinf(a[2]);
	n[0][0] = cy * cp; n[0][1] = sy * cr - cy * sp * sr; n[0][2] = cy * sp * cr + sy * sr;
	n[1][0] = -(sy * cp); n[1][1] = sy * sp * sr + cy * cr; n[1][2] = cy * sr - sy * sp * cr;
	n[2][0] = -sp; n[2][1] = -(cp * sr); n[2][2] = cp * cr;
	for (k = 0; k < 3; k++)
		centre[k] = instance->matrix[9 + k] + n[0][k] * key->centre[0] + n[1][k] * key->centre[1] + n[2][k] * key->centre[2];
	return point_in_level(build, centre);
}

/* the decorators kept: each set's variants made sections (in the model's
space), its placements in a grid of cells (the side grown until one a cell
fits the set's triangles), the first of each cell placed */
H3_ALIGN static void decorators_add(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long cluster_count, d;
	unsigned long clusters;
	float light[3];
	struct placed_page page;

	if (!build->decorator_count || !build->decorator_buffers_open ||
		!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return;
	}
	light[0] = light[1] = light[2] = env_float("HALO_H3_DECORATOR_LIGHT", 0.6f);
	page = patch_place(build, light);
	if (page.atlas == NONE)
		return;
	for (d = 0; d < build->decorator_count; d++)
	{
		struct decorator_set *set = &build->decorators[d];
		struct geometry *g = &set->geometry;
		unsigned char mesh[H3_MESH_SIZE];
		struct vertex_buffer *vb;
		float bounds[10];
		long subpart_count, pass, i, j;
		unsigned long subparts;
		struct section variants[16];
		long variant_count = 0, variant_triangles = 0;
		float cell = 0.1f;
		short *saved_shaders = build->material_shader;
		long saved_count = build->material_count;
		short shader = set->shader;
		boolean x360_layout = h3_cache_is_x360(cache) && (getenv("HALO_H3_DECORATOR_X360") ? atoi(getenv("HALO_H3_DECORATOR_X360")) != 0 : build->menu_level);

		memset(variants, 0, sizeof(variants));
		if (!g->mesh_count || !h3_cache_read(cache, g->meshes, H3_MESH_SIZE, mesh) ||
			read16(mesh + 0x18) < 0 || read16(mesh + 0x18) >= g->vertex_buffer_count || !g->compression_count)
		{
			continue;
		}
		vb = &g->vertex_buffers[read16(mesh + 0x18)];
		if (!vb->data || vb->stride < 12)
			continue;
		for (i = 0; i < 10; i++)
			bounds[i] = h3_cache_readf(cache, g->compression + 4 + 4 * i);
		if (!h3_cache_block(cache, g->meshes + 0xC, 8, &subpart_count, &subparts))
			subpart_count = 0;
		if (getenv("HALO_H3_DECORATOR_LOG"))
		{
			char hex[200] = "";
			long k;

			for (k = 0; k < 0x30; k++)
				snprintf(hex + 3 * k, 4, "%02x ", mesh[k]);
			platform_log("h3 level: decorator %s model: %ld meshes, mesh %s; vertex buffer %d: stride %d count %ld declaration %d; %ld index buffers; %ld subparts",
				set->name, (long)g->mesh_count, hex, (int)read16(mesh + 0x18), (int)vb->stride, (long)vb->count, (int)vb->declaration, (long)g->index_buffer_count, subpart_count);
			for (k = 0; k < 6 && k < vb->count; k++)
			{
				unsigned char const *x = vb->data + (unsigned long)vb->stride * k;
				char v[100] = "";
				long j;

				for (j = 0; j < vb->stride && j < 32; j++)
					snprintf(v + 3 * j, 4, "%02x ", x[j]);
				platform_log("h3 level: decorator %s vertex %ld: %s", set->name, k, v);
			}
			for (k = 0; k < subpart_count && k < 6; k++)
			{
				unsigned char const *sp = h3_cache_at(cache, subparts + 8 * k, 8);

				if (sp)
					platform_log("h3 level: decorator %s subpart %ld: %02x %02x %02x %02x %02x %02x %02x %02x", set->name, k, sp[0], sp[1], sp[2], sp[3], sp[4], sp[5], sp[6], sp[7]);
			}
		}
		/* the variants: a subpart's strip each */
		for (i = 0; i < subpart_count && variant_count < 16; i++)
		{
			unsigned char const *sp = h3_cache_at(cache, subparts + 8 * i, 8);
			long first = sp ? (unsigned short)read16(sp) : 0, count = sp ? (unsigned short)read16(sp + 2) : 0, k, used = 0;
			struct section *s = &variants[variant_count];

			if (count < 3 || first + count > vb->count)
				continue;
			s->vertex_count = count;
			s->positions = malloc(count * 12);
			s->coordinates = malloc(count * 8);
			s->packed = calloc(count, 12);
			s->indices = malloc(count * 3 * sizeof(unsigned short));
			s->parts = calloc(1, sizeof(*s->parts));
			if (!s->positions || !s->coordinates || !s->packed || !s->indices || !s->parts)
			{
				section_free(s);
				continue;
			}
			for (k = 0; k < count; k++)
			{
				unsigned char const *x = vb->data + (unsigned long)vb->stride * (first + k);
				int c;

				/* (the 360's: four 16-bit position words and two of texture coordinates, big-endian,
				their 32-bit words turned by h3_x360.c - x at 2, y at 0, z at 6; u at 10, v at 8.
				Read as MCC's every model lay flat (z its fourth word, 0) with u 0) */
				static unsigned char const mcc_at[5] = { 0, 2, 4, 8, 10 }, x360_at[5] = { 2, 0, 6, 10, 8 };
				unsigned char const *at = x360_layout ? x360_at : mcc_at;

				for (c = 0; c < 3; c++)
					s->positions[3 * k + c] = bounds[2 * c] + (unsigned short)read16(x + at[c]) / 65535.0f * (bounds[2 * c + 1] - bounds[2 * c]);
				for (c = 0; c < 2; c++)
					s->coordinates[2 * k + c] = bounds[6 + 2 * c] + (unsigned short)read16(x + at[3 + c]) / 65535.0f * (bounds[7 + 2 * c] - bounds[6 + 2 * c]);
			}
			for (k = 0; k + 2 < count; k++)
			{
				float const *a = s->positions + 3 * k, *b = a + 3, *c = a + 6;

				if (!memcmp(a, b, 12) || !memcmp(b, c, 12) || !memcmp(a, c, 12))
					continue;
				s->indices[used++] = (unsigned short)k;
				s->indices[used++] = (unsigned short)((k & 1) ? k + 2 : k + 1);
				s->indices[used++] = (unsigned short)((k & 1) ? k + 1 : k + 2);
			}
			if (getenv("HALO_H3_DECORATOR_LOG"))
				platform_log("h3 level: decorator %s variant %ld: %ld vertices, uv bounds %.3f..%.3f %.3f..%.3f; uv %.3f %.3f, %.3f %.3f, %.3f %.3f, %.3f %.3f; z %.2f %.2f %.2f %.2f", set->name, i, count,
					bounds[6], bounds[7], bounds[8], bounds[9], s->coordinates[0], s->coordinates[1], s->coordinates[6], s->coordinates[7], s->coordinates[8], s->coordinates[9],
					s->coordinates[10], s->coordinates[11], s->positions[2], s->positions[11], s->positions[14], s->positions[17]);
			s->index_count = used;
			s->part_count = 1;
			s->parts[0].material = 0;
			s->parts[0].first = 0;
			s->parts[0].count = used;
			section_frame(s);
			variant_triangles += used / 3;
			variant_count++;
		}
		if (!variant_count)
			continue;
		variant_triangles /= variant_count;
		if (variant_triangles < 1)
			variant_triangles = 1;
		/* two passes: the cells' side, then the placing */
		build->material_shader = &shader;
		build->material_count = 1;
		for (pass = 0; pass < 2; pass++)
		{
			for (;;)
			{
				long kept = 0, taken_capacity = 4096, taken_count = 0;
				long *taken = malloc(taken_capacity * sizeof(long));

				set->total = 0;
				for (i = 0; i < cluster_count && taken; i++)
				{
					long group_count;
					unsigned long groups;

					if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * i + 0xE8, 0x3C, &group_count, &groups))
						continue;
					for (j = 0; j < group_count; j++)
					{
						unsigned char e[0x24];
						struct vertex_buffer *pb;
						long n, count, offset;

						if (!h3_cache_read(cache, groups + 0x3C * j, 0x24, e) || (signed char)e[2] != set->set_index ||
							e[3] >= build->decorator_buffers.vertex_buffer_count)
						{
							continue;
						}
						pb = &build->decorator_buffers.vertex_buffers[e[3]];
						count = (unsigned short)read16(e);
						offset = (long)read32(e + 4) / 16;   /* (in bytes) */
						for (n = 0; n < count && pb->data && (unsigned long)(offset + n + 1) * 16 <= pb->size; n++)
						{
							unsigned char const *x = pb->data + 16 * (offset + n);
							float position[3], q[4], length = 0.0f, scale;
							long key, t;
							boolean seen = FALSE;
							int c;

							set->total++;
							for (c = 0; c < 3; c++)
								position[c] = readf(e + 8 + 4 * c) + (unsigned short)read16(x + 2 * c) * readf(e + 0x18 + 4 * c);
							/* (the 360's placements: the buffer is big-endian x, y, z (16 bits), variant, a byte;
							a quaternion of four signed bytes; a colour - and h3_x360.c turns its 32-bit words,
							so x is at 2, y at 0, z at 6, the variant at 5, the quaternion's bytes signed. Read
							as MCC's, x and y changed places and z was the group's floor. The main menu's level
							alone by default; HALO_H3_DECORATOR_X360=1 every level, 0 none) */
							if (x360_layout)
							{
								position[0] = readf(e + 8) + (unsigned short)read16(x + 2) * readf(e + 0x18);
								position[1] = readf(e + 12) + (unsigned short)read16(x) * readf(e + 0x1C);
								position[2] = readf(e + 16) + (unsigned short)read16(x + 6) * readf(e + 0x20);
							}
							if (pass == 1 && getenv("HALO_H3_DECORATOR_LOG"))
							{
								static float box[6]; static long near_count; static struct decorator_set *of;
								if (of != set) { of = set; box[0] = box[2] = box[4] = 1e9f; box[1] = box[3] = box[5] = -1e9f; near_count = 0; }
								for (c = 0; c < 3; c++) { if (position[c] < box[2 * c]) box[2 * c] = position[c]; if (position[c] > box[2 * c + 1]) box[2 * c + 1] = position[c]; }
								if (fabsf(position[0] + 7.4f) < 5.0f && fabsf(position[1] + 1.1f) < 5.0f) near_count++;
								if (fabsf(position[0] + 7.4f) < 1.5f && fabsf(position[1] + 1.1f) < 1.5f)
									platform_log("h3 level: decorator %s near the Spartan: %.2f %.2f %.2f (group floor %.2f step %.6f, bytes %02x %02x %02x %02x %02x %02x %02x %02x q %d %d %d %d)", set->name, position[0], position[1], position[2],
										readf(e + 16), readf(e + 0x20), x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], (int)(signed char)x[8], (int)(signed char)x[9], (int)(signed char)x[10], (int)(signed char)x[11]);
								if (!(set->total % 200) || set->total < 3)
									platform_log("h3 level: decorator %s: %ld so far, box %.1f..%.1f %.1f..%.1f %.1f..%.1f, %ld near the custom lobby", set->name, set->total, box[0], box[1], box[2], box[3], box[4], box[5], near_count);
							}
							if (pass == 1 && set->total <= 4 && getenv("HALO_H3_DECORATOR_LOG"))
								platform_log("h3 level: decorator %s placement at %.2f %.2f %.2f: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x (model x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f, %ld variants)",
									set->name, position[0], position[1], position[2], x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], x[8], x[9], x[10],
									x[11], x[12], x[13], x[14], x[15], bounds[0], bounds[1], bounds[2], bounds[3], bounds[4], bounds[5], variant_count);
							key = ((long)floorf(position[0] / cell) * 73856093L) ^ ((long)floorf(position[1] / cell) * 19349663L) ^
								((long)floorf(position[2] / cell) * 83492791L);
							for (t = 0; t < taken_count && !seen; t++)
								seen = taken[t] == key;
							if (seen)
								continue;
							if (taken_count >= taken_capacity)
							{
								long *more = realloc(taken, 2 * taken_capacity * sizeof(long));

								if (!more)
									continue;
								taken = more;
								taken_capacity *= 2;
							}
							taken[taken_count++] = key;
							kept++;
							if (pass == 0)
								continue;
							/* placed: its quaternion's frame, its scale */
							for (c = 0; c < 4; c++)
							{
								q[c] = x360_layout ? (float)(signed char)x[8 + c] / 127.0f : (x[8 + c] - 128.0f) / 127.5f;
								length += q[c] * q[c];
							}
							length = sqrtf(length);
							if (length < 0.01f)
								q[0] = q[1] = q[2] = 0.0f, q[3] = 1.0f, length = 1.0f;
							for (c = 0; c < 4; c++)
								q[c] /= length;
							scale = getenv("HALO_H3_DECORATOR_NO_SCALE") ? 1.0f : x[15] / 128.0f;
							if (!(scale > 0.2f && scale < 4.0f))
								scale = 1.0f;
							{
								float matrix[13];
								struct section const *s = &variants[x[x360_layout ? 5 : 7] % variant_count];
								float qx = q[0], qy = q[1], qz = q[2], qw = q[3];

								/* forward, left, up: the rotation's columns */
								matrix[0] = 1 - 2 * (qy * qy + qz * qz); matrix[1] = 2 * (qx * qy + qz * qw); matrix[2] = 2 * (qx * qz - qy * qw);
								matrix[3] = 2 * (qx * qy - qz * qw); matrix[4] = 1 - 2 * (qx * qx + qz * qz); matrix[5] = 2 * (qy * qz + qx * qw);
								matrix[6] = 2 * (qx * qz + qy * qw); matrix[7] = 2 * (qy * qz - qx * qw); matrix[8] = 1 - 2 * (qx * qx + qy * qy);
								memcpy(matrix + 9, position, 12);
								matrix[12] = scale;
								geometry_add(build, s, cluster_of_room(build, position, s->index_count / 3), matrix, &page);
								set->placed++;
								build->decorator_triangles += s->index_count / 3;
							}
						}
					}
				}
				free(taken);
				if (pass == 1 || kept * variant_triangles <= set->budget || cell > 64.0f)
					break;
				cell *= 1.25f;
			}
		}
		build->material_shader = saved_shaders;
		build->material_count = saved_count;
		for (i = 0; i < variant_count; i++)
			section_free(&variants[i]);
		platform_log("h3 level: decorators: %s: %ld of %ld placed (one a %.2f-unit cell), %ld triangles a placement",
			set->name, set->placed, set->total, cell, variant_triangles);
	}
}

/* the decorators' grass (thick_grass_green, tall_grass) as this engine's
detail objects (the owner's choice: its camera-facing sprites stand in for
Halo 3's grass models): each set a detail object collection of one type,
its decorator's texture the sprite; each kept placement a detail object in
its 8-unit cell (position a byte of the cell each way: this engine's
default z reference vector, z its byte over 255 plus the cell's), its colour
the placement's (bytes 12-14, R5G6B5); thinned to HALO_H3_GRASS placements
- set it: off by default, not ready: here a sprite under HALO_H3_GRASS_SIZE 2
is not drawn and one of 2 or more stands over a unit tall, a wall of grass
where Halo 3 has ankle-high tufts, and a quad of sky shows above the
windmill's cliff - the detail objects' drawing, nv2a_vsh.c's emulation of
the detail object vertex shader, is to be looked into) as the decorators
are, one a cell of a grid. Sorted by cell (x, y, z) as structure_detail_objects.c finds them,
each cell's layers' objects in its layers' order, a count a layer */
struct grass_item
{
	short cell[3];
	unsigned char position[3];
	unsigned char layer;
	unsigned short color;
};

H3_ALIGN static int grass_item_compare(void const *a, void const *b)
{
	struct grass_item const *x = a, *y = b;
	int k;

	for (k = 0; k < 3; k++)
	{
		if (x->cell[k] != y->cell[k])
			return x->cell[k] < y->cell[k] ? -1 : 1;
	}
	return (int)x->layer - (int)y->layer;
}

H3_ALIGN static void grass_gather(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long cluster_count, i, j, g, kept_total = 0, total = 0;
	unsigned long clusters;
	long budget = getenv("HALO_H3_GRASS") ? atol(getenv("HALO_H3_GRASS")) : 0;
	struct grass_item *items = NULL;
	long item_count = 0, item_capacity = 0;
	float cell_side = 0.15f;

	if (!build->grass_set_count || budget <= 0 || !build->decorator_buffers_open ||
		!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return;
	}
	/* the grid's side: grown until the kept fit the budget */
	for (;;)
	{
		/* (the cells taken: an open-addressed set of their keys) */
		enum { TAKEN_SIZE = 1 << 16 };
		long *taken = calloc(TAKEN_SIZE, sizeof(long));
		unsigned char *used = calloc(TAKEN_SIZE, 1);

		item_count = 0;
		total = 0;
		for (g = 0; g < build->grass_set_count && taken && used; g++)
		{
			memset(used, 0, TAKEN_SIZE);
			for (i = 0; i < cluster_count; i++)
			{
				long group_count;
				unsigned long groups;

				if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * i + 0xE8, 0x3C, &group_count, &groups))
					continue;
				for (j = 0; j < group_count; j++)
				{
					unsigned char e[0x24];
					struct vertex_buffer *pb;
					long n, count, offset;

					if (!h3_cache_read(cache, groups + 0x3C * j, 0x24, e) ||
						(signed char)e[2] != build->grass_sets[g].set_index ||
						e[3] >= build->decorator_buffers.vertex_buffer_count)
					{
						continue;
					}
					pb = &build->decorator_buffers.vertex_buffers[e[3]];
					count = (unsigned short)read16(e);
					offset = (long)read32(e + 4) / 16;
					for (n = 0; n < count && pb->data && (unsigned long)(offset + n + 1) * 16 <= pb->size; n++)
					{
						unsigned char const *x = pb->data + 16 * (offset + n);
						float position[3];
						long key;
						unsigned long slot;
						boolean seen = FALSE;
						int c;

						total++;
						for (c = 0; c < 3; c++)
							position[c] = readf(e + 8 + 4 * c) + (unsigned short)read16(x + 2 * c) * readf(e + 0x18 + 4 * c);
						key = ((long)floorf(position[0] / cell_side) * 73856093L) ^ ((long)floorf(position[1] / cell_side) * 19349663L) ^
							((long)floorf(position[2] / cell_side) * 83492791L);
						for (slot = (unsigned long)key * 2654435761UL % TAKEN_SIZE; used[slot]; slot = (slot + 1) % TAKEN_SIZE)
						{
							if (taken[slot] == key)
							{
								seen = TRUE;
								break;
							}
						}
						if (seen)
							continue;
						used[slot] = 1;
						taken[slot] = key;
						if (item_count >= item_capacity)
						{
							long capacity = item_capacity ? 2 * item_capacity : 4096;
							struct grass_item *more = realloc(items, capacity * sizeof(*more));

							if (!more)
								continue;
							items = more;
							item_capacity = capacity;
						}
						{
							struct grass_item *item = &items[item_count++];

							for (c = 0; c < 3; c++)
							{
								float in = position[c] / 8.0f;
								float whole = floorf(in);
								long byte = (long)((in - whole) * 255.0f + 0.5f);

								if (byte > 255)
									byte = 255;
								item->cell[c] = (short)whole;
								item->position[c] = (unsigned char)byte;
							}
							item->layer = (unsigned char)g;
							item->color = (unsigned short)(((x[12] >> 3) << 11) | ((x[13] >> 2) << 5) | (x[14] >> 3));
						}
					}
				}
			}
		}
		free(taken);
		free(used);
		if (item_count <= budget || cell_side > 64.0f)
			break;
		cell_side *= 1.2f;
	}
	if (!item_count)
	{
		free(items);
		return;
	}
	qsort(items, (size_t)item_count, sizeof(*items), grass_item_compare);
	build->grass_cells = calloc(item_count + 1, sizeof(*build->grass_cells));
	build->grass_objects = malloc(6 * (unsigned long)item_count);
	build->grass_counts = calloc(item_count + 1, sizeof(unsigned short));
	if (!build->grass_cells || !build->grass_objects || !build->grass_counts)
	{
		free(items);
		return;
	}
	for (i = 0; i < item_count; i++)
	{
		struct grass_item const *item = &items[i];
		struct grass_cell *cell = build->grass_cell_count ? &build->grass_cells[build->grass_cell_count - 1] : NULL;
		unsigned char *o = build->grass_objects + 6 * i;

		if (!cell || cell->x != item->cell[0] || cell->y != item->cell[1] || cell->z != item->cell[2])
		{
			cell = &build->grass_cells[build->grass_cell_count++];
			cell->x = item->cell[0];
			cell->y = item->cell[1];
			cell->z = item->cell[2];
			cell->layers = 0;
			cell->start = i;
			cell->count_index = build->grass_count_count;
		}
		if (!(cell->layers & (1UL << item->layer)))
		{
			cell->layers |= 1UL << item->layer;
			build->grass_counts[build->grass_count_count++] = 0;
		}
		build->grass_counts[build->grass_count_count - 1]++;
		o[0] = item->position[0];
		o[1] = item->position[1];
		o[2] = item->position[2];
		o[3] = 0;   /* (type 0, sprite 0) */
		write16(o + 4, item->color);
		kept_total++;
	}
	build->grass_object_count = item_count;
	free(items);
	platform_log("h3 level: grass: %ld of %ld placements as detail objects (one a %.2f-unit cell) in %ld cells, %ld sets",
		kept_total, total, cell_side, build->grass_cell_count, build->grass_set_count);
}

/* (level_make_fitted: the budgets of a make again, its BSP too big for the
tag cache's room after its tags; 0 the defaults - and first the per-vertex
light averaged an instance, its vertices shared) */
static long fit_vertex_budget, fit_surface_budget;
/* (a level made again because its tags alone overran the room: the object
slots it may hand out; 0 no budget) */
static long fit_slot_budget;
static boolean fit_shared_vertex_light;
/* (level_make_fitted) the last make was a level made in parts */
static boolean parts_made_last;

H3_ALIGN static boolean level_gather(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long count, i, instance_count;
	unsigned long elements, instances, lbsp_instances = 0, per_vertex = 0;
	long lbsp_instance_count = 0, per_vertex_count = 0;
	struct section *definition_sections;
	boolean *definition_read;
	struct instance_order *order;
	long budget = fit_vertex_budget ? fit_vertex_budget :
		getenv("HALO_H3_VERTEX_BUDGET") ? atol(getenv("HALO_H3_VERTEX_BUDGET")) : DEFAULT_VERTEX_BUDGET;
	long surface_budget = fit_surface_budget ? fit_surface_budget :
		getenv("HALO_H3_SURFACE_BUDGET") ? atol(getenv("HALO_H3_SURFACE_BUDGET")) : DEFAULT_SURFACE_BUDGET;
	long sky_cluster = 0, sky_cluster_size = -1;
	boolean *modelled = NULL;

	/* leaves' clusters */
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_LEAF_CLUSTERS, 1, &build->leaf_count, &elements))
		return build_fail(build, "its leaves are damaged"), FALSE;
	build->leaf_cluster = malloc((build->leaf_count + 1) * sizeof(short));
	if (!build->leaf_cluster)
		return build_fail(build, "out of memory"), FALSE;
	for (i = 0; i < build->leaf_count; i++)
	{
		unsigned char const *b = h3_cache_at(cache, elements + i, 1);

		build->leaf_cluster[i] = b ? (short)(signed char)b[0] : 0;
	}

	/* the lighting */
	build->lightmap_scale = env_float("HALO_H3_LIGHTMAP_SCALE", 1.0f);
	build->exposure_set = getenv("HALO_H3_LIGHTMAP_SCALE") != NULL;
	/* (the level's camera fx: its exposure's stops and target - the one
	that is not globals\default, else that) */
	{
		long n, chosen = NONE;
		struct h3_cache_tag cfxs;

		for (n = 0; n < h3_cache_tag_count(cache); n++)
		{
			if (h3_cache_tag_get(cache, n, &cfxs) && cfxs.group_tag == 'cfxs' &&
				(chosen == NONE || strcmp(h3_cache_tag_name(cache, n), "globals\\default")))
			{
				chosen = n;
			}
		}
		/* (ODST: a level has a second camera fx for its VISR mode - Kikowani
		Station's sc150_vision_mode, Data Hive's l200_vision_mode - and the
		rule above took it. The level's own is the one the scenario names
		(ODST 0x6A0, Halo 3 0x660); HALO_ODST_CAMERA_FX_LAST=1: as before) */
		if (h3_odst && !(getenv("HALO_ODST_CAMERA_FX_LAST") && atoi(getenv("HALO_ODST_CAMERA_FX_LAST"))))
		{
			long named = h3_cache_reference(cache, build->scenario + H3_SCNR(0x660));

			if (named != NONE && h3_cache_tag_get(cache, named, &cfxs) && cfxs.group_tag == 'cfxs')
				chosen = named;
		}
		if (chosen != NONE && h3_cache_tag_get(cache, chosen, &cfxs))
		{
			build->exposure_range[0] = h3_cache_readf(cache, cfxs.address + 0x10);
			build->exposure_range[1] = h3_cache_readf(cache, cfxs.address + 0x14);
			build->exposure_range[2] = h3_cache_readf(cache, cfxs.address + 0x18);
			build->exposure_known = build->exposure_range[0] <= build->exposure_range[1] &&
				build->exposure_range[1] - build->exposure_range[0] < 32.0f && fabsf(build->exposure_range[2]) < 32.0f;
			platform_log("h3 level: camera fx %s: exposure stops %.2f..%.2f, target %.3f", h3_cache_tag_name(cache, chosen),
				build->exposure_range[0], build->exposure_range[1], build->exposure_range[2]);
		}
		/* (h3/light-1) the whole camera fx for the frame pass (h3_frame.c). The
		tag's layout from the kit's own tag (its field names): exposure 0x00
		(flags, stops, maximum change, blend speed, minimum, maximum, the
		auto-exposure screen brightness - log2 in the map -, delay),
		sensitivity 0x20, anti-bloom 0x28, bloom point 0x30, inherent bloom
		0x40, bloom intensity 0x50 (flags, value, maximum change, blend
		speed each), the large / medium / small bloom colors 0x60 0x70 0x80
		(flags, r g b). A value whose flags' bit 0 is set is globals\default's */
		{
			struct h3_frame_level *f = make_frame;
			struct h3_cache_tag own, standard;
			boolean have_own = chosen != NONE && h3_cache_tag_get(cache, chosen, &own);
			boolean have_standard = FALSE;
			int c, k;

			memset(f, 0, sizeof(*f));
			for (n = 0; n < h3_cache_tag_count(cache); n++)
			{
				if (h3_cache_tag_get(cache, n, &standard) && standard.group_tag == 'cfxs' &&
					!strcmp(h3_cache_tag_name(cache, n), "globals\\default"))
				{
					have_standard = TRUE;
					break;
				}
			}
			if (have_own && build->exposure_known)
			{
#define CFXS_AT(offset) ((h3_cache_read32(cache, own.address + (offset)) & 1) && have_standard ? standard.address + (offset) : own.address + (offset))
				f->exposure_flags = (int)h3_cache_read32(cache, own.address);
				build->self_illum_scale = h3_cache_readf(cache, own.address + 0xD8);
				f->exposure_stops = h3_cache_readf(cache, CFXS_AT(0x00) + 0x04);
				f->exposure_maximum_change = h3_cache_readf(cache, CFXS_AT(0x00) + 0x08);
				f->exposure_blend_speed = h3_cache_readf(cache, CFXS_AT(0x00) + 0x0C);
				f->exposure_minimum = h3_cache_readf(cache, CFXS_AT(0x00) + 0x10);
				f->exposure_maximum = h3_cache_readf(cache, CFXS_AT(0x00) + 0x14);
				f->exposure_target = h3_cache_readf(cache, CFXS_AT(0x00) + 0x18);
				f->exposure_delay = h3_cache_readf(cache, CFXS_AT(0x00) + 0x1C);
				f->sensitivity = h3_cache_readf(cache, CFXS_AT(0x20) + 4);
				f->anti_bloom = h3_cache_readf(cache, CFXS_AT(0x28) + 4);
				f->bloom_point = h3_cache_readf(cache, CFXS_AT(0x30) + 4);
				f->bloom_inherent = h3_cache_readf(cache, CFXS_AT(0x40) + 4);
				f->bloom_intensity = h3_cache_readf(cache, CFXS_AT(0x50) + 4);
				for (c = 0; c < 3; c++)
					for (k = 0; k < 3; k++)
						f->bloom_colors[c][k] = h3_cache_readf(cache, CFXS_AT(0x80 - 0x10 * c) + 4 + 4 * k);
#undef CFXS_AT
				f->valid = TRUE;
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
				/* (ODST: its VISR, from the map's vision mode tag - vmdx, the ODST
				kit's layout: on-foot radius 0x04, five classes 0x38 apart from
				0x50, each a default color function - its constant color B G R A
				at the function data's 4 -, a ping color, alpha, intensity 0x2C;
				class 3 the environment's yellow - and the level's vision mode
				camera fx's exposure range, if it has one (Kikowani Station,
				Data Hive). HALO_ODST_VISR=0: none) */
				if (h3_odst)
				{
					long vmdx = h3_cache_find_tag(cache, 'vmdx', NULL);
					struct h3_cache_tag v;

					f->visr_valid = FALSE;
					if (vmdx != NONE && h3_cache_tag_get(cache, vmdx, &v))
					{
						unsigned long at = v.address + 0x50 + 0x38 * 3;
						unsigned long size = 0, bytes = 0;
						unsigned char const *d = h3_cache_data(cache, at, &size, &bytes) && size >= 8 ? h3_cache_at(cache, bytes, 8) : NULL;
						float intensity = h3_cache_readf(cache, at + 0x2C);
						int c;

						if (d)
						{
							for (c = 0; c < 3; c++)
								f->visr_color[c] = d[4 + 2 - c] / 255.0f * intensity;
							f->visr_radius = h3_cache_readf(cache, v.address + 4);
							f->visr_valid = TRUE;
							platform_log("h3 level: VISR (%s): the environment's outline %.2f %.2f %.2f, radius %.1f",
								h3_cache_tag_name(cache, vmdx), f->visr_color[0], f->visr_color[1], f->visr_color[2], f->visr_radius);
						}
					}
					f->visr_exposure_valid = FALSE;
					for (n = 0; n < h3_cache_tag_count(cache); n++)
					{
						struct h3_cache_tag x;
						char const *xn = h3_cache_tag_name(cache, n);

						if (strstr(xn, "vision_mode") && h3_cache_tag_get(cache, n, &x) && x.group_tag == 'cfxs')
						{
							f->visr_minimum = h3_cache_readf(cache, x.address + 0x10);
							f->visr_maximum = h3_cache_readf(cache, x.address + 0x14);
							f->visr_exposure_valid = f->visr_minimum <= f->visr_maximum;
							platform_log("h3 level: VISR camera fx %s: exposure %.2f..%.2f", xn, f->visr_minimum, f->visr_maximum);
							break;
						}
					}
				}
#endif
				if (h3_frame_enabled())
					build->sky_exposure = exp2f(f->exposure_minimum) * env_float("HALO_H3_SKY_BAKE", h3_odst ? 0.5f : 0.25f);
				platform_log("h3 level: camera fx: exposure flags %x, %.2f stops (%.2f..%.2f, change %.3f, blend %.3f, delay %.3f), sensitivity %.2f, anti-bloom %.2f; bloom point %.2f, inherent %.2f, intensity %.2f, small %.2f %.2f %.2f, medium %.2f %.2f %.2f, large %.2f %.2f %.2f",
					f->exposure_flags, f->exposure_stops, f->exposure_minimum, f->exposure_maximum, f->exposure_maximum_change, f->exposure_blend_speed,
					f->exposure_delay, f->sensitivity, f->anti_bloom, f->bloom_point, f->bloom_inherent, f->bloom_intensity,
					f->bloom_colors[0][0], f->bloom_colors[0][1], f->bloom_colors[0][2], f->bloom_colors[1][0], f->bloom_colors[1][1], f->bloom_colors[1][2],
					f->bloom_colors[2][0], f->bloom_colors[2][1], f->bloom_colors[2][2]);
			}
		}
	}
	for (i = 0; i < 5; i++)
		build->lightprobe_ranges[i] = h3_cache_readf(cache, build->lbsp + 8 + 24 * i);
	light_gamma = env_float("HALO_H3_LIGHTMAP_GAMMA", 1.0f);
	light_texel_begin();
	build->vertex_light_scale = env_float("HALO_H3_VERTEX_LIGHT_SCALE", 6.0f);
	lightprobe_place(build);
	page_neutral(build);
	if (getenv("HALO_H3_DEBUG"))
		fprintf(stderr, "h3 level: lightprobe %s, atlas %d at %ld %ld size %ld, atlases %d\n", build->lightprobe_slices ? "read" : "NOT READ",
			(int)build->lightprobe.atlas, build->lightprobe.x, build->lightprobe.y, build->lightprobe.w, (int)build->atlas_count);
	h3_cache_block(cache, build->lbsp + H3_LBSP_INSTANCES, 8, &lbsp_instance_count, &lbsp_instances);
	h3_cache_block(cache, build->lbsp + H3_LBSP_PER_VERTEX, 0x10, &per_vertex_count, &per_vertex);

	/* clusters */
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &build->cluster_count, &build->clusters) ||
		build->cluster_count > 512 || build->cluster_count < 1)
	{
		return build_fail(build, "its clusters are damaged or too many"), FALSE;
	}
	for (i = 0; i < build->cluster_count && !build->result->why[0]; i++)
	{
		struct section s;
		short mesh = h3_cache_read16(cache, build->clusters + H3_CLUSTER_SIZE * i + 0xD8);
		struct placed_page const *page = build->lightprobe.atlas != NONE && build->lightprobe.w ? &build->lightprobe :
			page_neutral(build);

		if (section_read(build, &build->bsp_geometry, mesh, &s))
		{
			if (s.vertex_count > sky_cluster_size)
			{
				sky_cluster_size = s.vertex_count;
				sky_cluster = i;
			}
			if (getenv("HALO_H3_DEBUG"))
				fprintf(stderr, "h3 level: cluster %ld: mesh %d, %ld vertices, %ld indices, %ld parts%s\n", i, mesh,
					s.vertex_count, s.index_count, s.part_count, s.lightmap_coordinates ? ", lightmapped" : "");
			geometry_add(build, &s, (short)i, NULL, s.lightmap_coordinates ? page : page_neutral(build));
			section_free(&s);
		}
	}

	/* the sky, in the largest cluster */
	if (!getenv("HALO_H3_NO_SKY"))
	{
		unsigned char const *b = h3_cache_at(cache, build->sbsp + H3_SBSP_WORLD_BOUNDS, 24);
		float bounds[6];

		if (b)
		{
			memcpy(bounds, b, sizeof(bounds));
			sky_add(build, (short)sky_cluster, bounds);
		}
	}

	/* instanced geometry: the largest first, while the budget lasts */
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_INSTANCES, H3_INSTANCE_SIZE, &instance_count, &instances))
		instance_count = 0;
	build->instances = calloc(instance_count + 1, sizeof(*build->instances));
	order = calloc(instance_count + 1, sizeof(*order));
	definition_sections = calloc(build->bsp_geometry.mesh_count + 1, sizeof(*definition_sections));
	definition_read = calloc(build->bsp_geometry.mesh_count + 1, sizeof(*definition_read));
	if (!build->instances || !order || !definition_sections || !definition_read)
	{
		free(order);
		free(definition_sections);
		free(definition_read);
		return build_fail(build, "out of memory"), FALSE;
	}
	for (i = 0; i < instance_count; i++)
	{
		unsigned char instance[H3_INSTANCE_SIZE];

		order[i].index = i;
		order[i].size = 0.0f;
		if (h3_cache_read(cache, instances + H3_INSTANCE_SIZE * i, H3_INSTANCE_SIZE, instance))
		{
			int k;

			order[i].size = readf(instance + 0x4C);
			build->instances[i].definition = read16(instance + 0x34);
			for (k = 0; k < 12; k++)
				build->instances[i].matrix[k] = readf(instance + 4 + 4 * k);
			build->instances[i].matrix[12] = readf(instance);
			if (getenv("HALO_H3_INSTANCE_LOG"))
				platform_log("h3 level: instance %ld: definition %d at %.1f %.1f %.1f scale %.2f size %.1f", i, (int)build->instances[i].definition,
					build->instances[i].matrix[9], build->instances[i].matrix[10], build->instances[i].matrix[11], build->instances[i].matrix[12],
					order[i].size);
		}
		else
			build->instances[i].definition = NONE;
	}
	build->instance_count = instance_count;
	/* each definition's uses: one placed twice or more is made a model (its
	geometry once, an object at each place: HALO_H3_MODEL_MINIMUM, 2 by
	default; 0 none), once in the BSP */
	{
		long *uses = calloc(build->bsp_geometry.mesh_count + 1, sizeof(long));
		long minimum = getenv("HALO_H3_MODEL_MINIMUM") ? atol(getenv("HALO_H3_MODEL_MINIMUM")) : 2;

		modelled = calloc(build->bsp_geometry.mesh_count + 1, sizeof(boolean));
		if (!uses || !modelled)
		{
			free(uses);
			free(order);
			free(definition_sections);
			free(definition_read);
			return build_fail(build, "out of memory"), FALSE;
		}
		for (i = 0; i < instance_count; i++)
		{
			short d = build->instances[i].definition;

			if (d >= 0 && d < build->bsp_geometry.mesh_count)
				uses[d]++;
		}
		for (i = 0; i < build->bsp_geometry.mesh_count; i++)
			modelled[i] = minimum > 0 && uses[i] >= minimum;
		free(uses);
	}
	for (i = 0; i < instance_count; i++)
	{
		struct instance *instance = &build->instances[i];

		instance->key = instance->definition >= 0 && instance->definition < build->bsp_geometry.mesh_count ?
			object_key(build, instance->definition, scale_key(instance->matrix[12])) : NONE;
		if (instance->key != NONE)
			build->keys[instance->key].uses++;
	}
	qsort(order, instance_count, sizeof(*order), instance_order_compare);
	for (i = 0; i < instance_count && !build->result->why[0]; i++)
	{
		long index = order[i].index;
		struct instance *instance = &build->instances[index];
		short definition = instance->definition;
		struct section *s;
		struct placed_page patch;
		struct placed_page const *page = page_neutral(build);
		float centre[3] = { 0.0f, 0.0f, 0.0f };
		float const *per_vertex_sh = NULL;
		long v;
		int k;

		if (definition < 0 || definition >= build->bsp_geometry.mesh_count)
			continue;
		s = &definition_sections[definition];
		if (!definition_read[definition])
		{
			definition_read[definition] = TRUE;
			section_read(build, &build->bsp_geometry, definition, s);
		}
		/* (a model's: placed as an object) */
		instance->placed = TRUE;
		if (modelled[definition])
		{
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
			/* (the object's light, h3_object_light.c: Halo 3 lights the
			instance by its own per-vertex lighting - the mean of its
			vertices' intensity and coefficients kept, the light field they
			average to) */
			if (index < lbsp_instance_count && s->vertex_count)
			{
				unsigned char const *l = h3_cache_at(cache, lbsp_instances + 8 * index, 8);
				short block = l ? read16(l + 2) : NONE;
				long vb = block >= 0 && block < per_vertex_count ? (long)h3_cache_read32(cache, per_vertex + 0x10 * block + 0xC) : NONE;

				if (vb >= 0 && vb < build->bsp_geometry.vertex_buffer_count && build->bsp_geometry.vertex_buffers[vb].light_done &&
					build->bsp_geometry.vertex_buffers[vb].sh && build->bsp_geometry.vertex_buffers[vb].count >= s->vertex_count)
				{
					float *grown = realloc(build->instance_probes, (size_t)(build->instance_probe_count + 1) * 18 * sizeof(float));

					if (grown)
					{
						float *o = grown + 18 * build->instance_probe_count++;
						float const *sh = build->bsp_geometry.vertex_buffers[vb].sh;
						long n;

						build->instance_probes = grown;
						memcpy(o, instance->matrix + 9, 12);
						for (k = 0; k < 15; k++)
							o[3 + k] = 0.0f;
						for (n = 0; n < s->vertex_count; n++)
							for (k = 0; k < 15; k++)
								o[3 + k] += sh[15 * n + k] / (float)s->vertex_count;
						/* (one light an object where Halo 3 has one a vertex: a
						tree's lit crown would brighten its shaded trunk. The mean
						is scaled so that it draws as bright as the vertices do on
						average - the screen shows the light's square root: the
						square of the vertices' mean root over their mean.
						HALO_H3_OBJECT_LIGHT_MEAN=1: the plain mean) */
						if (!getenv("HALO_H3_OBJECT_LIGHT_MEAN"))
						{
							double mean = 0.0, mean_root = 0.0;

							for (n = 0; n < s->vertex_count; n++)
							{
								float normal[3], turned[3], one[3], luminance;

								unpack_vector(s->packed[3 * n], normal);
								for (k = 0; k < 3; k++)
									turned[k] = normal[0] * instance->matrix[k] + normal[1] * instance->matrix[3 + k] + normal[2] * instance->matrix[6 + k];
								vertex_light(sh + 15 * n, turned, one);
								luminance = 0.2126f * one[0] + 0.7152f * one[1] + 0.0722f * one[2];
								if (luminance < 0.0f)
									luminance = 0.0f;
								mean += luminance;
								mean_root += sqrtf(luminance);
							}
							if (mean > 0.0)
							{
								float scale = (float)(mean_root * mean_root / (mean * (double)s->vertex_count));

								for (k = 0; k < 15; k++)
									o[3 + k] *= scale;
							}
						}
					}
				}
			}
#endif
			continue;
		}
		if (!s->vertex_count)
			continue;
		if (build->result->vertices + s->vertex_count > budget ||
			build->result->surfaces + s->index_count / 3 > surface_budget)
		{
			build->result->instances_left_out++;
			instance->placed = FALSE;
			continue;
		}
		for (v = 0; v < s->vertex_count; v++)
		{
			for (k = 0; k < 3; k++)
			{
				centre[k] += instance->matrix[9 + k] + instance->matrix[12] * (s->positions[3 * v] * instance->matrix[k] +
					s->positions[3 * v + 1] * instance->matrix[3 + k] + s->positions[3 * v + 2] * instance->matrix[6 + k]);
			}
		}
		for (k = 0; k < 3; k++)
			centre[k] /= (float)s->vertex_count;
		/* its light: its per-vertex lighting's average (a patch), else neutral */
		if (index < lbsp_instance_count)
		{
			unsigned char const *l = h3_cache_at(cache, lbsp_instances + 8 * index, 8);
			short block = l ? read16(l + 2) : NONE;

			if (block >= 0 && block < per_vertex_count)
			{
				long vb = (long)h3_cache_read32(cache, per_vertex + 0x10 * block + 0xC);

				if (vb >= 0 && vb < build->bsp_geometry.vertex_buffer_count && build->bsp_geometry.vertex_buffers[vb].light_done &&
					build->bsp_geometry.vertex_buffers[vb].sh && build->bsp_geometry.vertex_buffers[vb].count >= s->vertex_count &&
					!(getenv("HALO_H3_VERTEX_LIGHTING") && !atoi(getenv("HALO_H3_VERTEX_LIGHTING"))))
				{
					per_vertex_sh = build->bsp_geometry.vertex_buffers[vb].sh;
					/* (a level made again to fit the tag cache - Edge, Waterfall:
					a texel block a triangle triples their vertices - takes the
					instance's per-vertex light averaged, a patch, so its instances
					all fit; flagged) */
					if (fit_shared_vertex_light)
					{
						float light[3] = { 0.0f, 0.0f, 0.0f }, one[3], normal[3];
						long px, py, count = 0;
						short atlas;

						for (v = 0; v < s->vertex_count; v++, count++)
						{
							float turned[3];

							unpack_vector(s->packed[3 * v], normal);
							for (k = 0; k < 3; k++)
								turned[k] = normal[0] * instance->matrix[k] + normal[1] * instance->matrix[3 + k] + normal[2] * instance->matrix[6 + k];
							vertex_light(per_vertex_sh + 15 * v, turned, one);
							for (k = 0; k < 3; k++)
								light[k] += one[k] > 0.0f ? one[k] : 0.0f;
						}
						per_vertex_sh = NULL;
						atlas = count ? atlas_place(build, 4, 4, &px, &py) : NONE;
						if (atlas != NONE)
						{
							for (k = 0; k < 3; k++)
								light[k] /= (float)count;
							for (k = 0; k < 16; k++)
								light_pending(build, atlas, px + (k & 3), py + (k >> 2), light);
							patch.atlas = atlas;
							patch.x = px;
							patch.y = py;
							patch.w = patch.h = 4;
							patch.whole = FALSE;
							page = &patch;
							build->result->instances_vertex_averaged++;
						}
					}
				}
				if (vb >= 0 && vb < build->bsp_geometry.vertex_buffer_count && build->bsp_geometry.vertex_buffers[vb].light_done &&
					!per_vertex_sh && page != &patch)
				{
					float light[3];

					for (k = 0; k < 3; k++)
						light[k] = build->bsp_geometry.vertex_buffers[vb].light[k] * build->vertex_light_scale;
					patch = patch_place(build, light);
					if (patch.atlas != NONE)
						page = &patch;
				}
			}
		}
		/* (the main menu's instances - the space tether's wreck by the road, tether_cheap: they have
		no lighting of their own in the fake lightmap and took the neutral patch, as bright as the
		lit plain behind - a pale shape lost against the sky under the menu's blue filter, where a
		360 shows the wreck dark against the plain with its edges glinting. Their patch times
		HALO_H3_MENU_WRECK_LIGHT (0.4; 1: as before) - a STAND-IN: Halo 3 lights them by the fake
		lightmap's light field and a single lobe phong highlight, neither made here) */
		if (build->menu_level && page == page_neutral(build) && env_float("HALO_H3_MENU_WRECK_LIGHT", 0.4f) != 1.0f)
		{
			float light[3];

			light[0] = light[1] = light[2] = env_float("HALO_H3_NEUTRAL_LIGHT", 0.7f) * env_float("HALO_H3_MENU_WRECK_LIGHT", 0.4f);
			patch = patch_place(build, light);
			if (patch.atlas != NONE)
				page = &patch;
		}
		/* (per-pixel, sharing the atlas: its own coordinates, the Lbsp's list's) */
		{
			float *own = NULL, *shared = s->lightmap_coordinates;
			long list_count = 0;
			unsigned long list = 0;
			short block = index < instance_count ? h3_cache_read16(cache, instances + H3_INSTANCE_SIZE * index + 0x38) : NONE;

			if (block >= 0 && build->lightprobe.whole && build->lightprobe.atlas != NONE &&
				h3_cache_block(cache, build->lbsp + H3_LBSP_INSTANCE_TEXCOORDS, 0x10, &list_count, &list) && block < list_count)
			{
				long vb = h3_cache_read16(cache, list + 0x10 * block + 0xC);

				if (vb >= 0 && vb < build->bsp_geometry.vertex_buffer_count)
				{
					struct vertex_buffer const *b = &build->bsp_geometry.vertex_buffers[vb];

					if (b->data && b->stride == 4 && b->count >= s->vertex_count && (own = malloc(s->vertex_count * 8)) != NULL)
					{
						for (v = 0; v < s->vertex_count; v++)
						{
							own[2 * v] = (float)(unsigned short)read16(b->data + 4 * v) / 65535.0f;
							own[2 * v + 1] = (float)(unsigned short)read16(b->data + 4 * v + 2) / 65535.0f;
						}
						s->lightmap_coordinates = own;
						page = &build->lightprobe;
						build->result->instances_lightmapped++;
					}
				}
			}
			if (!(page != &build->lightprobe && per_vertex_sh &&
				geometry_add_per_vertex(build, s, cluster_of_room(build, centre, s->index_count / 3), instance->matrix, per_vertex_sh)))
			{
				geometry_add(build, s, cluster_of_room(build, centre, s->index_count / 3), instance->matrix, page);
			}
			else
				build->result->instances_vertex_lit++;
			s->lightmap_coordinates = shared;
			free(own);
		}
		build->result->instances++;
	}

	platform_log("h3 level: %ld instances of %ld baked on the lightprobe atlas's own coordinates, %ld lit by their per-vertex light, %ld by it averaged",
		build->result->instances_lightmapped, build->result->instances, build->result->instances_vertex_lit,
		build->result->instances_vertex_averaged);

	/* the decorators kept (geometry: decorators_add) */
	decorators_add(build);
	/* (round 6) the neighbouring structure BSPs' clusters, with what the
	budgets have left (h3_level_neighbours.inc) */
	neighbours_add(build, budget, surface_budget, (short)sky_cluster);
	/* (h3vita: the decorators' buffers as read are theirs alone: let go
	here, not after the whole gather - 10 MB of Guardian's gather peak) */
	for (i = 0; i < build->decorator_count; i++)
		geometry_close(&build->decorators[i].geometry);
	if (build->decorator_buffers_open)
		geometry_close(&build->decorator_buffers);
	build->decorator_buffers_open = FALSE;
	grass_gather(build);

	/* the props' placements, instances of their own keys (a prop at a
scale each): turned as the engine turns them (matrix4x3_rotation_from_angles
of Halo 3's angles, which instance_angles gives back) */
	{
		long total = 0, p, n = build->instance_count;
		struct instance *grown;

		for (p = 0; p < build->prop_count; p++)
			total += build->props[p].placement_count;
		grown = total ? realloc(build->instances, (build->instance_count + total + 1) * sizeof(*grown)) : NULL;
		if (grown)
		{
			build->instances = grown;
			for (p = 0; p < build->prop_count; p++)
			{
				struct prop const *prop = &build->props[p];
				long j;

				for (j = 0; j < prop->placement_count; j++)
				{
					struct prop_placement const *placement = &prop->placements[j];
					struct instance *instance = &build->instances[n++];
					float cy = cosf(placement->angles[0]), sy = sinf(placement->angles[0]);
					float cp = cosf(placement->angles[1]), sp = sinf(placement->angles[1]);
					float cr = cosf(placement->angles[2]), sr = sinf(placement->angles[2]);
					long scale = scale_key(placement->scale), key = NONE, q;

					memset(instance, 0, sizeof(*instance));
					instance->definition = NONE;
					instance->matrix[0] = cy * cp; instance->matrix[1] = sy * cr - cy * sp * sr; instance->matrix[2] = cy * sp * cr + sy * sr;
					instance->matrix[3] = -(sy * cp); instance->matrix[4] = sy * sp * sr + cy * cr; instance->matrix[5] = cy * sr - sy * sp * cr;
					instance->matrix[6] = -sp; instance->matrix[7] = -(cp * sr); instance->matrix[8] = cp * cr;
					if (placement->basis_set)
						memcpy(instance->matrix, placement->basis, sizeof(placement->basis));
					memcpy(instance->matrix + 9, placement->position, 12);
					instance->matrix[12] = placement->scale;
					for (q = 0; q < build->key_count; q++)
					{
						if (build->keys[q].prop == p && build->keys[q].scale == scale)
							key = q;
					}
					if (key == NONE)
					{
						struct object_key *keys = realloc(build->keys, (build->key_count + 1) * sizeof(*keys));

						if (keys)
						{
							build->keys = keys;
							memset(&keys[build->key_count], 0, sizeof(*keys));
							keys[build->key_count].definition = NONE;
							keys[build->key_count].scale = scale;
							keys[build->key_count].slot = NONE;
							keys[build->key_count].model = NONE;
							keys[build->key_count].prop = p;
							keys[build->key_count].equipment = prop->equipment_kind != 0;
							key = build->key_count++;
						}
					}
					instance->key = key;
					instance->placed = key != NONE;
					if (key != NONE)
						build->keys[key].uses++;
				}
			}
			build->instance_count = n;
		}
		/* (what Halo 3's equipment deploys - and the campaign's dropships -:
		placed nowhere, a kind all the same) */
		for (p = 0; p < build->prop_count; p++)
		{
			struct object_key *keys;

			if ((!build->props[p].equipment_kind && !build->props[p].dropship_palette && !build->props[p].forge_kind) ||
				build->props[p].placement_count ||
				!(keys = realloc(build->keys, (build->key_count + 1) * sizeof(*keys))))
			{
				continue;
			}
			build->keys = keys;
			memset(&keys[build->key_count], 0, sizeof(*keys));
			keys[build->key_count].definition = NONE;
			keys[build->key_count].scale = scale_key(1.0f);
			keys[build->key_count].slot = NONE;
			keys[build->key_count].model = NONE;
			keys[build->key_count].prop = p;
			/* (a Forge kind: a slot as the level's own kinds get one, after them) */
			keys[build->key_count].equipment = !build->props[p].forge_kind || build->props[p].equipment_kind;
			build->key_count++;
		}
	}

	/* the models (a key each of a modelled definition), then the objects'
	slots: the models' first (the most placed first), then the collision's
	of the BSP's own (the largest first), as many as the palettes hold */
	build->models = calloc(build->key_count + 1, sizeof(*build->models));
	if (!build->models)
		return build_fail(build, "out of memory"), FALSE;
	for (i = 0; i < build->key_count; i++)
	{
		struct object_key *key = &build->keys[i];
		struct section const *s;
		float scale = key->scale / 100.0f;
		int k;

		if (key->prop != NONE)
		{
			if (prop_model(build, &build->props[key->prop], scale, &build->models[build->model_count], key))
				key->model = build->model_count++;
			else
				platform_log("h3 level: prop %s: no model made (its geometry %s, %ld meshes)", build->props[key->prop].name,
					build->props[key->prop].geometry_open ? "read" : "not read",
					build->props[key->prop].geometry_open ? (long)build->props[key->prop].geometry.mesh_count : -1L);
			if (build->props[key->prop].equipment_kind && getenv("HALO_H3_PROP_LOG"))
				platform_log("h3 level: equipment prop %s (role %d): %s, %ld meshes, %ld parts, radius %.2f", build->props[key->prop].name,
					(int)build->props[key->prop].equipment_role, key->model != NONE ? "model made" : "NO MODEL",
					build->props[key->prop].geometry_open ? (long)build->props[key->prop].geometry.mesh_count : -1L,
					key->model != NONE ? (long)build->models[key->model].part_count : 0L, key->radius);
			/* (h3vita: the keys come in prop order - the placements' loop
			above -: a prop's buffers as read are let go after its last key's
			model, not after every prop's: the gather's peak, Guardian 11 MB) */
			if (build->props[key->prop].geometry_open)
			{
				long q;

				for (q = i + 1; q < build->key_count && build->keys[q].prop != key->prop; q++)
					;
				if (q == build->key_count)
				{
					geometry_close(&build->props[key->prop].geometry);
					build->props[key->prop].geometry_open = FALSE;
				}
			}
			continue;
		}
		s = &definition_sections[key->definition];
		key->radius = (key->definition < build->definition_count ? build->definition_radius[key->definition] : 0.0f) * scale;
		/* (its bounding sphere about Halo 3's centre: this engine places a
		scenery whose origin is in solid when that centre is in the level) */
		for (k = 0; k < 3; k++)
			key->centre[k] = key->definition < build->definition_count ? build->definition_centre[3 * key->definition + k] * scale : 0.0f;
		if (!modelled[key->definition])
			continue;
		/* (a placed-twice definition that gets no model is drawn nowhere -
		its collision alone stands: logged with why) */
		if (!s->vertex_count)
		{
			platform_log("h3 level: instance definition %d (%ld uses) NOT DRAWN: no vertices read (%ld parts)", key->definition, key->uses,
				(long)s->part_count);
			continue;
		}
		if (!model_make(build, s, scale, &build->models[build->model_count], 0.0f))
		{
			long p, no_shader = 0;

			for (p = 0; p < s->part_count; p++)
			{
				if (!(s->parts[p].material >= 0 && s->parts[p].material < build->material_count &&
					build->material_shader[s->parts[p].material] != NONE))
					no_shader++;
			}
			platform_log("h3 level: instance definition %d (%ld uses) NOT DRAWN: model refused (%ld vertices, %ld parts, %ld of them no shader, first material %d)",
				key->definition, key->uses, s->vertex_count, (long)s->part_count, no_shader, s->part_count ? s->parts[0].material : -1);
		}
		else
		{
			long v;
			float most = 0.0f;

			for (v = 0; v < s->vertex_count; v++)
			{
				float d[3];

				for (k = 0; k < 3; k++)
					d[k] = s->positions[3 * v + k] * scale - key->centre[k];
				if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > most)
					most = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
			}
			if (sqrtf(most) > key->radius)
				key->radius = sqrtf(most);
			key->model = build->model_count++;
		}
	}
	for (i = 0; i < build->bsp_geometry.mesh_count; i++)
		section_free(&definition_sections[i]);
	free(definition_sections);
	free(definition_read);
	free(order);
	while (build->slot_count < 3 * MAXIMUM_OBJECT_PALETTE - (build->gear.found ? 1 : 0) &&
		(!fit_slot_budget || build->slot_count < fit_slot_budget))
	{
		long best = NONE;

		for (i = 0; i < build->key_count; i++)
		{
			struct object_key const *key = &build->keys[i];
			boolean collides = key_collision(build, key) != NULL;

			if (key->slot != NONE || (key->model == NONE && !collides))
				continue;
			/* (Halo 3 equipment's first: scenery kinds whatever the level holds) */
			if (best != NONE && key->equipment != build->keys[best].equipment)
			{
				if (key->equipment)
					best = i;
				continue;
			}
			if (best == NONE || (key->model != NONE) > (build->keys[best].model != NONE) ||
				((key->model != NONE) == (build->keys[best].model != NONE) &&
					(key->model != NONE ? key->uses > build->keys[best].uses : key->radius > build->keys[best].radius)))
			{
				best = i;
			}
		}
		if (best == NONE)
			break;
		build->keys[best].slot = build->slot_count;
		build->slot_key[build->slot_count++] = best;
	}
	/* the keys a placement of which this engine would not place as scenery
	or a light fixture (object_types_place_objects: its origin and centre
	outside the level's leaves - a palm tree's foot in the ground, a brace's
	in a wall) made machines, which are placed wherever they are: the slots'
	order kept but for those, last (the machines' palette) */
	{
		long *order_keys = malloc((build->slot_count + 1) * sizeof(long));
		long outside_keys = 0, outside_placements = 0, lost = 0, n = 0, pass;

		for (i = 0; i < build->instance_count; i++)
		{
			struct instance const *instance = &build->instances[i];

			if (instance->key != NONE && instance->placed && !build->keys[instance->key].outside &&
				!instance_placeable(build, instance, &build->keys[instance->key]))
			{
				build->keys[instance->key].outside = TRUE;
			}
		}
		for (i = 0; i < build->instance_count; i++)
		{
			struct instance const *instance = &build->instances[i];

			if (instance->key != NONE && instance->placed && build->keys[instance->key].slot != NONE &&
				build->keys[instance->key].outside && !instance_placeable(build, instance, &build->keys[instance->key]))
			{
				outside_placements++;
			}
		}
		/* (now only with HALO_H3_OUTSIDE_MACHINES=1: the engine places Halo
		3's instances as scenery wherever they are, object_types.c - Orbital's
		outside kinds took 450 of the machines' 400 placements) */
		if (order_keys && getenv("HALO_H3_OUTSIDE_MACHINES"))
		{
			/* (the inside keys in order, then the outside ones; those of
			the latter that land before the machines' slots stay lost) */
			for (pass = 0; pass < 2; pass++)
			{
				for (i = 0; i < build->slot_count; i++)
				{
					if ((build->keys[build->slot_key[i]].outside != FALSE) == (pass == 1))
						order_keys[n++] = build->slot_key[i];
				}
			}
			for (i = 0; i < build->slot_count; i++)
			{
				build->slot_key[i] = order_keys[i];
				build->keys[order_keys[i]].slot = i;
				if (build->keys[order_keys[i]].outside)
				{
					outside_keys++;
					if (slot_group(i) != 'mach')
						lost++;
				}
			}
		}
		free(order_keys);
		platform_log("h3 level: objects: %ld placements outside the level's leaves; %ld kinds of them made machines (%ld kinds left scenery)",
			outside_placements, outside_keys, lost);
	}
	/* the palettes' placements within the scenario's most (scenery 2000,
	light fixtures 500, machines 400: Orbital's 580 machines were cut to
	400 by the map checker, 180 of its pieces missing): a light fixture's or
	machine's kind of the most placements (not one outside the leaves)
	traded for a scenery kind of fewer while its palette is over */
	{
		static long const most[3] = { 2000, 500, 400 };
		long *placed = calloc(build->key_count + 1, sizeof(long));
		long total[3] = { 0, 0, 0 }, swaps = 0;
		int g;

		if (placed)
		{
			for (i = 0; i < build->instance_count; i++)
			{
				if (build->instances[i].key != NONE && build->instances[i].placed)
					placed[build->instances[i].key]++;
			}
			for (i = 0; i < build->slot_count; i++)
				total[i / MAXIMUM_OBJECT_PALETTE < 3 ? i / MAXIMUM_OBJECT_PALETTE : 2] += placed[build->slot_key[i]];
			for (g = 1; g < 3; g++)
			{
				while (total[g] > most[g] && swaps < 1000)
				{
					long heavy = NONE, light = NONE, j;

					for (j = g * MAXIMUM_OBJECT_PALETTE; j < (g + 1) * MAXIMUM_OBJECT_PALETTE && j < build->slot_count; j++)
					{
						if ((!build->keys[build->slot_key[j]].outside || !getenv("HALO_H3_OUTSIDE_MACHINES")) &&
							(heavy == NONE || placed[build->slot_key[j]] > placed[build->slot_key[heavy]]))
							heavy = j;
					}
					for (j = 0; j < MAXIMUM_OBJECT_PALETTE && j < build->slot_count; j++)
					{
						if (build->keys[build->slot_key[j]].equipment)
							continue;
						if (light == NONE || placed[build->slot_key[j]] < placed[build->slot_key[light]])
							light = j;
					}
					if (getenv("HALO_H3_DEBUG"))
						fprintf(stderr, "h3 trade: group %d total %ld heavy %ld (%ld) light %ld (%ld) scenery %ld\n", g, total[g], heavy,
							heavy != NONE ? placed[build->slot_key[heavy]] : -1, light, light != NONE ? placed[build->slot_key[light]] : -1, total[0]);
					if (heavy == NONE || light == NONE || placed[build->slot_key[light]] >= placed[build->slot_key[heavy]] ||
						total[0] - placed[build->slot_key[light]] + placed[build->slot_key[heavy]] > most[0])
					{
						break;
					}
					total[0] += placed[build->slot_key[heavy]] - placed[build->slot_key[light]];
					total[g] += placed[build->slot_key[light]] - placed[build->slot_key[heavy]];
					j = build->slot_key[heavy];
					build->slot_key[heavy] = build->slot_key[light];
					build->slot_key[light] = j;
					build->keys[build->slot_key[heavy]].slot = heavy;
					build->keys[build->slot_key[light]].slot = light;
					swaps++;
				}
			}
			if (swaps || total[1] > most[1] || total[2] > most[2])
				platform_log("h3 level: objects: %ld kinds traded into the scenery palette: placements scenery %ld, light fixtures %ld, machines %ld",
					swaps, total[0], total[1], total[2]);
			free(placed);
		}
	}
	/* the kinds with collision out of the light fixtures' palette: this
	engine's bipeds pass through light fixtures (collisions.h's
	_collision_test_for_bipeds_living_flags: scenery and machines, no light
	fixtures), so an instanced floor placed as one does not hold the player -
	Guardian's first spawn stands on instance 11's slab, a light fixture's
	kind, and fell through it. Each light fixture's kind with collision is
	traded for a scenery or machine kind without (not an equipment's, nor an
	outside kind into the scenery palette); HALO_H3_LIGHT_FIXTURE_COLLISION=0
	as before */
	if (!(getenv("HALO_H3_LIGHT_FIXTURE_COLLISION") && !atoi(getenv("HALO_H3_LIGHT_FIXTURE_COLLISION"))))
	{
		long traded = 0, stuck = 0, j;

		/* (the largest first: those left are merged into the level's BSP,
		collision_merge, and a small one there costs little) */
		long order[MAXIMUM_OBJECT_PALETTE], n = 0, q;

		for (i = MAXIMUM_OBJECT_PALETTE; i < 2 * MAXIMUM_OBJECT_PALETTE && i < build->slot_count; i++)
		{
			if (key_collision(build, &build->keys[build->slot_key[i]]))
				order[n++] = i;
		}
		for (q = 1; q < n; q++)
		{
			long v = order[q], w = q;

			while (w > 0 && build->keys[build->slot_key[order[w - 1]]].radius < build->keys[build->slot_key[v]].radius)
			{
				order[w] = order[w - 1];
				w--;
			}
			order[w] = v;
		}
		for (q = 0; q < n; q++)
		{
			long key, other = NONE;

			i = order[q];
			key = build->slot_key[i];
			for (j = 0; j < build->slot_count && other == NONE; j++)
			{
				struct object_key const *k2 = &build->keys[build->slot_key[j]];

				if (j >= MAXIMUM_OBJECT_PALETTE && j < 2 * MAXIMUM_OBJECT_PALETTE)
					continue;
				if (key_collision(build, k2) || k2->equipment || (j < MAXIMUM_OBJECT_PALETTE && build->keys[key].outside))
					continue;
				other = j;
			}
			/* (none to trade: a new machine's slot, while the machines'
			palette has room, a kind of nothing - no model, no collision, never
			placed - holding its light fixture's slot) */
			if (other == NONE && build->slot_count < 3 * MAXIMUM_OBJECT_PALETTE)
			{
				struct object_key *grown = realloc(build->keys, (build->key_count + 1) * sizeof(*grown));

				if (grown)
				{
					long empty = build->key_count++;

					build->keys = grown;
					memset(&build->keys[empty], 0, sizeof(*grown));
					build->keys[empty].definition = NONE;
					build->keys[empty].scale = scale_key(1.0f);
					build->keys[empty].model = NONE;
					build->keys[empty].prop = NONE;
					build->keys[empty].slot = i;
					build->slot_key[i] = empty;
					build->slot_key[build->slot_count] = key;
					build->keys[key].slot = build->slot_count++;
					traded++;
					continue;
				}
			}
			if (other == NONE)
			{
				stuck++;
				continue;
			}
			j = build->slot_key[other];
			build->slot_key[other] = key;
			build->slot_key[i] = j;
			build->keys[key].slot = other;
			build->keys[j].slot = i;
			traded++;
		}
		platform_log("h3 level: objects: %ld kinds with collision moved out of the light fixtures' palette (%ld left there: no room)",
			traded, stuck);
	}
	{
		long collision_only = 0, collision_placements = 0;

		for (i = 0; i < build->key_count; i++)
		{
			if (build->keys[i].model == NONE && build->keys[i].slot == NONE && key_collision(build, &build->keys[i]))
				collision_only++, collision_placements += build->keys[i].uses;
		}
		platform_log("h3 level: objects: %ld slots of %d; %ld collision-only kinds (%ld placements) without one",
			build->slot_count, 3 * MAXIMUM_OBJECT_PALETTE, collision_only, collision_placements);
	}
	/* (HALO_H3_KEY_LOG=1: each instanced geometry definition's object - its
	slot, model, collision and whether it lies outside the leaves) */
	if (getenv("HALO_H3_KEY_LOG"))
	{
		for (i = 0; i < build->key_count; i++)
		{
			struct collision_bsp const *c = key_collision(build, &build->keys[i]);

			if (build->keys[i].definition < 0 && getenv("HALO_H3_KEY_LOG")[0] != '2')
				continue;
			platform_log("h3 key %ld: definition %d scale %ld uses %ld slot %ld model %ld outside %d collision %ld nodes %ld surfaces centre %.1f %.1f %.1f radius %.1f",
				i, build->keys[i].definition, build->keys[i].scale, build->keys[i].uses, build->keys[i].slot, build->keys[i].model,
				build->keys[i].outside, c ? c->counts[0] : 0L, c ? c->counts[5] : 0L,
				build->keys[i].centre[0], build->keys[i].centre[1], build->keys[i].centre[2], build->keys[i].radius);
			{
				long j, shown = 0;

				for (j = 0; j < build->instance_count && shown < 4; j++)
				{
					if (build->instances[j].key == i)
					{
						platform_log("h3 key %ld: placement %ld at %.2f %.2f %.2f%s", i, j, build->instances[j].matrix[9],
							build->instances[j].matrix[10], build->instances[j].matrix[11], build->instances[j].placed ? "" : " (not placed)");
						shown++;
					}
				}
			}
		}
	}
	for (i = 0; i < build->key_count; i++)
	{
		if (build->keys[i].model != NONE && build->keys[i].slot == NONE)
			build->result->instances_left_out += build->keys[i].uses;
		else if (build->keys[i].model != NONE)
			build->result->object_instances += build->keys[i].uses;
	}
	/* (the sky's model last) */
	build->sky_model_index = NONE;
	if (build->sky_model.part_count)
	{
		struct model_made *grown = realloc(build->models, (build->model_count + 1) * sizeof(*grown));

		if (grown)
		{
			build->models = grown;
			build->models[build->model_count] = build->sky_model;
			memset(&build->sky_model, 0, sizeof(build->sky_model));
			build->sky_model_index = build->model_count++;
		}
	}
	/* (the gear's model, after) */
	gear_make(build);
	geometry_close(&build->gear.geometry);
	if (build->gear.found)
	{
		struct model_made *grown = realloc(build->models, (build->model_count + 1) * sizeof(*grown));

		if (grown)
		{
			build->models = grown;
			build->models[build->model_count] = build->gear.model;
			memset(&build->gear.model, 0, sizeof(build->gear.model));
			build->gear.model_index = build->model_count++;
		}
		else
			build->gear.found = FALSE;
	}
	build->result->models = build->model_count;
	build->result->sceneries = build->slot_count;
	free(modelled);

	return !build->result->why[0];
}

/* ---------- private code: the player's things (h2_level.c's kit) */

struct relink
{
	unsigned char *base;
	unsigned long size;
	unsigned long link;
	unsigned char *done;
};

H3_ALIGN static void relink_word(struct relink *r, unsigned char *word)
{
	unsigned long offset = (unsigned long)(word - r->base);
	unsigned long value;

	if (offset + 4 > r->size || (offset & 3))
		return;
	if (r->done[offset / 32] & (1 << ((offset / 4) & 7)))
		return;
	value = read32(word);
	if (value >= (unsigned long)r->base && value - (unsigned long)r->base < r->size)
	{
		write32(word, value - (unsigned long)r->base + r->link);
		r->done[offset / 32] |= (unsigned char)(1 << ((offset / 4) & 7));
	}
}

H3_ALIGN static unsigned char *relink_target(struct relink *r, unsigned char const *word, unsigned long size)
{
	unsigned long value = read32(word);

	if (value < (unsigned long)r->base || value - (unsigned long)r->base >= r->size ||
		size > r->size - (value - (unsigned long)r->base))
	{
		return NULL;
	}

	return (unsigned char *)value;
}

H3_ALIGN static void relink_walk(struct relink *r, unsigned short layout, unsigned char *at, int depth)
{
	long count = halo_tag_layout_field_count(layout);
	long i;

	if (layout == HALO_TAG_LAYOUT_NONE || layout == HALO_TAG_LAYOUT_UNKNOWN || depth > 32)
		return;
	for (i = 0; i < count; i++)
	{
		struct halo_tag_layout_field field;
		unsigned char *f;

		if (!halo_tag_layout_field(layout, i, &field))
			continue;
		f = at + field.offset;
		if ((unsigned long)(f - r->base) + 4 > r->size)
			continue;
		switch (field.kind)
		{
			case HALO_TAG_LAYOUT_FIELD_BLOCK:
			{
				long n = (long)read32(f);
				unsigned char *elements = n > 0 && field.child_size ? relink_target(r, f + 4, (unsigned long)n * field.child_size) : NULL;
				long e;

				if (elements && field.child != HALO_TAG_LAYOUT_NONE)
				{
					for (e = 0; e < n; e++)
						relink_walk(r, field.child, elements + field.child_size * e, depth + 1);
				}
				relink_word(r, f + 4);
				break;
			}
			case HALO_TAG_LAYOUT_FIELD_DATA:
				relink_word(r, f + 12);
				break;
			case HALO_TAG_LAYOUT_FIELD_REFERENCE:
				relink_word(r, f + 4);
				break;
			case HALO_TAG_LAYOUT_FIELD_POINTER:
				relink_word(r, f);
				break;
			case HALO_TAG_LAYOUT_FIELD_STRUCT:
				relink_walk(r, field.child, f, depth + 1);
				break;
		}
	}
}

H3_ALIGN static boolean kit_relink(unsigned char *tags, unsigned long size, unsigned long link)
{
	struct relink r;
	long count, i;
	unsigned char *instances;

	r.base = tags;
	r.size = size;
	r.link = link;
	r.done = calloc(size / 32 + 1, 1);
	if (!r.done)
		return FALSE;
	instances = relink_target(&r, tags, 0);
	count = (long)read32(tags + 12);
	if (!instances || count < 0 || (unsigned long)count * XBOX_TAG_INSTANCE_SIZE > size)
	{
		free(r.done);
		return FALSE;
	}
	for (i = 0; i < count; i++)
	{
		unsigned char *instance = instances + XBOX_TAG_INSTANCE_SIZE * i;
		unsigned char *root = relink_target(&r, instance + 20, 4);

		if (root)
			relink_walk(&r, halo_tag_layout_root(read32(instance)), root, 0);
		relink_word(&r, instance + 16);
		relink_word(&r, instance + 20);
	}
	{
		long vertex_count = (long)read32(tags + 16), index_count = (long)read32(tags + 24);
		unsigned char *vertex_buffers = vertex_count > 0 ? relink_target(&r, tags + 20, (unsigned long)vertex_count * 12) : NULL;
		unsigned char *index_buffers = index_count > 0 ? relink_target(&r, tags + 28, (unsigned long)index_count * 12) : NULL;

		for (i = 0; vertex_buffers && i < vertex_count; i++)
			relink_word(&r, vertex_buffers + 12 * i + 4);
		for (i = 0; index_buffers && i < index_count; i++)
			relink_word(&r, index_buffers + 12 * i + 4);
		relink_word(&r, tags + 20);
		relink_word(&r, tags + 28);
	}
	relink_word(&r, tags);
	free(r.done);

	return TRUE;
}

/* the kit - the game's globals, the player's weapons -: Halo 2's levels'
(h2kit.pack, made once per card from the player's Halo CE map, h2_level.c),
its tags read whole (all the pack's: the globals' multiplayer block, every
weapon, grenade, powerup and vehicle it holds), the pack left open for its
data's reads */
H3_ALIGN static unsigned char *kit_load(struct build *build, struct scene_pack_info *info, FILE **file)
{
	char why[SCENE_PACK_WHY_SIZE];
	unsigned char *tags = NULL;

	*file = NULL;
	if (!h2_level_kit_pack_open(info, file))
	{
		build_fail(build, "the kit (h2kit.pack: the game's globals and the player's weapons, from the player's Halo map) "
			"could not be made");
		return NULL;
	}
	tags = malloc(info->tags_size);
	tag_validate_pack_allow_globals(TRUE);
	if (!tags || !scene_pack_load_file(*file, info, tags, why, sizeof(why)))
	{
		tag_validate_pack_allow_globals(FALSE);
		if (!tags)
			snprintf(why, sizeof(why), "out of memory");
		free(tags);
		build_fail(build, why);
		return NULL;
	}
	tag_validate_pack_allow_globals(FALSE);
	platform_log("h3 level: the kit from h2kit.pack: %ld tags, %lu KB of tags, %lu KB of data", info->tag_count,
		info->tags_size / 1024, info->data_size / 1024);

	return tags;
}

/* (h3vita) the kit's tags read again from the open pack (kit_load's file),
as they were when first read */
H3_ALIGN static unsigned char *kit_reload(struct build *build, struct scene_pack_info *info, FILE *file)
{
	char why[SCENE_PACK_WHY_SIZE];
	unsigned char *tags = malloc(info->tags_size);

	tag_validate_pack_allow_globals(TRUE);
	if (!tags || !file || !scene_pack_load_file(file, info, tags, why, sizeof(why)))
	{
		tag_validate_pack_allow_globals(FALSE);
		if (!tags)
			snprintf(why, sizeof(why), "out of memory");
		free(tags);
		build_fail(build, why);
		return NULL;
	}
	tag_validate_pack_allow_globals(FALSE);
	return tags;
}

H3_ALIGN static unsigned long tag_id(long index)
{
	return ((unsigned long)(0xE174 + index) << 16) | (unsigned long)index;
}

/* the made static devices' scenario device groups (objects_write) */
enum
{
	H3_STATIC_POWER_GROUP = 0,
	H3_STATIC_POSITION_GROUP = 1
};

/* the kind of object a slot is: scenery (100), machines (100), light
fixtures (100): each palette's most */
H3_ALIGN static unsigned long slot_group(long slot)
{
	return slot < MAXIMUM_OBJECT_PALETTE ? 'scen' : slot < 2 * MAXIMUM_OBJECT_PALETTE ? 'lifi' : 'mach';
}

/* the instanced geometry's objects written: each slot's collision model
(its definition's BSP at its scale), each model, each slot's object, the
scenario's palettes and placements; the models' vertices and strips in the
tag data, their buffers added to the vertex and index buffer tables */
H3_ALIGN static void objects_write(struct build *build, struct region *ti, struct region *tags, unsigned long instances,
	unsigned long header, unsigned long scenario_root, struct tag_layout const *layout, int mode, struct part_placements *placed)
{
	long i, k;
	long kind_count[3] = { 0, 0, 0 };
	long kind_placed[3] = { 0, 0, 0 }, kind_done[3] = { 0, 0, 0 };
	unsigned long placements[3], palettes[3];
	static unsigned long const palette_fields[3] = { 0x21C, 0x2D0, 0x2A0 };
	static unsigned long const placement_fields[3] = { 0x210, 0x2C4, 0x294 };
	static unsigned long const placement_sizes[3] = { 72, 0x58, 64 };
	static unsigned long const palette_groups[3] = { 'scen', 'lifi', 'mach' };

	/* collision models */
	for (i = 0; mode != OBJECTS_TABLES && i < build->slot_count && !tags->b.failed; i++)
	{
		struct object_key const *key = &build->keys[build->slot_key[i]];
		unsigned long root, field, nodes;
		static unsigned long const collision_nulls[] = { 0x70, 0x84, 0x98, 0xA8, 0xBC, 0x188, 0x198, 0x1A8 };

		if (layout->slot_collision[i] == NONE)
			continue;
		root = region_alloc(tags, 664);
		write32(region_at(ti, instances + XBOX_TAG_INSTANCE_SIZE * layout->slot_collision[i] + 20), tags->link + root);
		for (k = 0; k < (long)(sizeof(collision_nulls) / sizeof(collision_nulls[0])); k++)
			region_reference(tags, root + collision_nulls[k], 0, 0xFFFFFFFFUL);
		writef(region_at(tags, root + 0x08), 1.0f);
		field = region_block(tags, root + 0x234, 1, 72);
		if (tags->b.failed)
			return;
		memcpy(region_at(tags, field), "default", 8);
		write16(region_at(tags, field + 0x24), 7);
		writef(region_at(tags, field + 0x2C), 1.0f);
		writef(region_at(tags, field + 0x3C), 1.0f);
		field = region_block(tags, root + 0x240, 1, 84);
		if (tags->b.failed)
			return;
		memcpy(region_at(tags, field), "default", 8);
		region_reference(tags, field + 0x38, 0, 0xFFFFFFFFUL);
		{
			unsigned long permutation = region_block(tags, field + 0x48, 1, 32);

			if (!tags->b.failed)
				memcpy(region_at(tags, permutation), "__base", 7);
		}
		nodes = region_block(tags, root + 0x28C, 1, 64);
		if (tags->b.failed)
			return;
		memcpy(region_at(tags, nodes), "frame", 6);
		write16(region_at(tags, nodes + 0x20), 0);
		write16(region_at(tags, nodes + 0x22), -1);
		write16(region_at(tags, nodes + 0x24), -1);
		write16(region_at(tags, nodes + 0x26), -1);
		/* (round 6: a giant's other BSPs after its first, the node's too) */
		{
			struct prop const *kp = key->prop != NONE ? &build->props[key->prop] : NULL;
			long more = kp ? kp->more_collision_count : 0, j;

			field = region_block(tags, nodes + 0x34, 1 + more, 0x60);
			if (tags->b.failed || !collision_convert(tags, field, key_collision(build, key), 0, 1,
				key->scale / 100.0f))
			{
				build_fail(build, "an instance's collision BSP is damaged");
				return;
			}
			for (j = 0; j < more; j++)
			{
				if (tags->b.failed || !collision_convert(tags, field + 0x60 * (unsigned long)(j + 1), &kp->more_collision[j], 0, 1,
					key->scale / 100.0f))
				{
					build_fail(build, "a giant's collision BSP is damaged");
					return;
				}
			}
		}
	}

	/* models: their vertices and strips in the tag data, a buffer each */
	{
		long total = 0, kit_vertex_count, kit_index_count;
		unsigned long kit_vertex_table, kit_index_table;
		unsigned long vertex_table, index_table;
		long next = 0;

		/* (a part's: its buffers in the room the level's tables keep for
		the parts' models, after the kit's and the sandbox's - parts) */
		if (mode == OBJECTS_PART)
		{
			for (i = 0; i < build->model_count; i++)
				total += build->models[i].part_count;
			if (total > parts.table_room)
			{
				char text[H3_LEVEL_WHY_SIZE];

				snprintf(text, sizeof(text), "its models' %ld parts are more than the tables' room for a part's (%ld)", total, parts.table_room);
				build_fail(build, text);
				return;
			}
			vertex_table = parts.vertex_table;
			index_table = parts.index_table;
			kit_vertex_count = kit_index_count = parts.table_base;
			kit_vertex_table = kit_index_table = 0;
			goto models;
		}
		kit_vertex_count = (long)read32(region_at(ti, header + 16));
		kit_index_count = (long)read32(region_at(ti, header + 24));
		kit_vertex_table = read32(region_at(ti, header + 20));
		kit_index_table = read32(region_at(ti, header + 28));
		for (i = 0; mode == OBJECTS_ALL && i < build->model_count; i++)
			total += build->models[i].part_count;
		/* (the sandbox's models' entries after the level's: h3_sandbox_write;
		the tables alone: the sandbox's, then the parts' room) */
		total += build->sandbox_buffer_count;
		if (mode == OBJECTS_TABLES)
			total += parts.table_room;
		vertex_table = region_alloc(ti, 12UL * (kit_vertex_count + total));
		index_table = region_alloc(ti, 12UL * (kit_index_count + total));
		if (ti->b.failed)
			return;
		build->vertex_table = vertex_table;
		build->index_table = index_table;
		build->buffer_next = kit_vertex_count;
		/* (the kit's entries first, its parts' pointers to them moved) */
		if (kit_vertex_count && kit_vertex_table)
			memcpy(region_at(ti, vertex_table), region_at(ti, kit_vertex_table - ti->link), 12UL * kit_vertex_count);
		if (kit_index_count && kit_index_table)
			memcpy(region_at(ti, index_table), region_at(ti, kit_index_table - ti->link), 12UL * kit_index_count);
		{
			unsigned long at, end = layout->kit_offset + layout->kit_size;

			for (at = layout->kit_offset; at + 4 <= end; at += 4)
			{
				unsigned long v = read32(region_at(ti, at));

				if (kit_vertex_count && v >= kit_vertex_table && v < kit_vertex_table + 12UL * kit_vertex_count &&
					(v - kit_vertex_table) % 12 == 0)
				{
					write32(region_at(ti, at), ti->link + vertex_table + (v - kit_vertex_table));
				}
				else if (kit_index_count && v >= kit_index_table && v < kit_index_table + 12UL * kit_index_count &&
					(v - kit_index_table) % 12 == 0)
				{
					write32(region_at(ti, at), ti->link + index_table + (v - kit_index_table));
				}
			}
		}
		write32(region_at(ti, header + 16), kit_vertex_count + total);
		write32(region_at(ti, header + 20), ti->link + vertex_table);
		write32(region_at(ti, header + 24), kit_index_count + total);
		write32(region_at(ti, header + 28), ti->link + index_table);
		/* (the tables alone: the parts' room is after the sandbox's) */
		if (mode == OBJECTS_TABLES)
		{
			long n;

			parts.vertex_table = vertex_table;
			parts.index_table = index_table;
			parts.table_base = kit_vertex_count + build->sandbox_buffer_count;
			/* (the room's entries until a part's are put in: no buffer, their
			data a placeholder in the tags - the tag check wants it there) */
			for (n = parts.table_base; n < parts.table_base + parts.table_room; n++)
			{
				memset(region_at(ti, vertex_table + 12 * n), 0, 12);
				memset(region_at(ti, index_table + 12 * n), 0, 12);
				write32(region_at(ti, vertex_table + 12 * n + 4), ti->link + parts.empty_name);
				write32(region_at(ti, index_table + 12 * n + 4), ti->link + parts.empty_name);
			}
			return;
		}
models:
		for (i = 0; i < build->model_count && !tags->b.failed; i++)
		{
			struct model_made *model = &build->models[i];
			unsigned long root = region_alloc(tags, 0xE8), node, region, permutation, geometry, parts, shaders;

			write32(region_at(ti, instances + XBOX_TAG_INSTANCE_SIZE * (layout->model_first + i) + 20), tags->link + root);
			writef(region_at(tags, root + 0x30), model->scale);
			writef(region_at(tags, root + 0x34), model->scale);
			node = region_block(tags, root + 0xB8, 1, 0x9C);
			if (tags->b.failed)
				return;
			memcpy(region_at(tags, node), "frame", 6);
			write16(region_at(tags, node + 0x20), -1);
			write16(region_at(tags, node + 0x22), -1);
			write16(region_at(tags, node + 0x24), -1);
			writef(region_at(tags, node + 0x34 + 12), 1.0f);
			writef(region_at(tags, node + 0x68), 1.0f);
			writef(region_at(tags, node + 0x68 + 4), 1.0f);
			writef(region_at(tags, node + 0x68 + 20), 1.0f);
			writef(region_at(tags, node + 0x68 + 36), 1.0f);
			/* (a model of more parts than a geometry's 32 - Assembly's,
			Icebox's, Waterfall's biggest, 48 to 85 - a geometry of 32 a
			region, each region's one permutation drawing its own; its
			shaders each once, at most the model's 32) */
			{
				long geometry_count = (model->part_count + MAXIMUM_PARTS_PER_GEOMETRY - 1) / MAXIMUM_PARTS_PER_GEOMETRY;
				long *unique = malloc((model->part_count + 1) * sizeof(long)), unique_count = 0, g;

				if (!unique)
				{
					tags->b.failed = TRUE;
					return;
				}
				if (geometry_count < 1)
					geometry_count = 1;
				if (geometry_count > MAXIMUM_PARTS_PER_GEOMETRY)
					geometry_count = MAXIMUM_PARTS_PER_GEOMETRY;
				for (k = 0; k < model->part_count; k++)
				{
					long u;

					for (u = 0; u < unique_count && unique[u] != model->parts[k].shader; u++)
						;
					if (u == unique_count)
						unique[unique_count++] = model->parts[k].shader;
				}
				if (unique_count > MAXIMUM_PARTS_PER_GEOMETRY)
					platform_log("h3 level: model %ld: %ld shaders, the model's most 32: the rest drawn with its 32nd", i, unique_count);
				region = region_block(tags, root + 0xC4, geometry_count, 0x4C);
				geometry = region_block(tags, root + 0xD0, geometry_count, 0x30);
				shaders = region_block(tags, root + 0xDC, unique_count < MAXIMUM_PARTS_PER_GEOMETRY ? unique_count : MAXIMUM_PARTS_PER_GEOMETRY, 0x20);
				if (tags->b.failed)
				{
					free(unique);
					return;
				}
				for (k = 0; k < unique_count && k < MAXIMUM_PARTS_PER_GEOMETRY; k++)
				{
					struct shader const *s = &build->shaders[unique[k]];

					if (s->group == 'senv' && layout->shader_soso[unique[k]] != NONE)
						region_reference(tags, shaders + 0x20 * k, 'soso', tag_id(layout->soso_first + layout->shader_soso[unique[k]]));
					else
						region_reference(tags, shaders + 0x20 * k, s->group, tag_id(layout->shader_first + unique[k]));
				}
				for (g = 0; g < geometry_count && !tags->b.failed; g++)
				{
					long first_part = g * MAXIMUM_PARTS_PER_GEOMETRY;
					long part_count = model->part_count - first_part < MAXIMUM_PARTS_PER_GEOMETRY ? model->part_count - first_part :
						MAXIMUM_PARTS_PER_GEOMETRY;
					unsigned long region_at_g = region + 0x4C * g;

					if (g)
						snprintf((char *)region_at(tags, region_at_g), 32, "base%ld", g);
					else
						memcpy(region_at(tags, region_at_g), "base", 5);
					permutation = region_block(tags, region_at_g + 0x40, 1, 0x58);
					if (tags->b.failed)
						break;
					memcpy(region_at(tags, permutation), "base", 5);
					for (k = 0; k < 5; k++)
						write16(region_at(tags, permutation + 0x40 + 2 * k), (unsigned short)g);
					parts = region_block(tags, geometry + 0x30 * g + 0x24, part_count, 0x68);
					for (k = 0; k < part_count && !tags->b.failed; k++)
					{
						struct model_part_made *part = &model->parts[first_part + k];
						unsigned long vertices = region_alloc(tags, part->vertex_bytes);
						unsigned long strip = region_alloc(tags, part->strip_bytes);
						unsigned char *o;
						long vb = kit_vertex_count + next, ib = kit_index_count + next, u;

						if (tags->b.failed)
							break;
						for (u = 0; u < unique_count && unique[u] != part->shader; u++)
							;
						if (u >= MAXIMUM_PARTS_PER_GEOMETRY)
							u = MAXIMUM_PARTS_PER_GEOMETRY - 1;
						next++;
						if (mode != OBJECTS_PART)
							build->buffer_next = kit_vertex_count + next;
						memcpy(region_at(tags, vertices), part->vertices, part->vertex_bytes);
						memcpy(region_at(tags, strip), part->strip, part->strip_bytes);
						write32(region_at(ti, vertex_table + 12 * vb + 4), tags->link + vertices);
						write32(region_at(ti, index_table + 12 * ib + 4), tags->link + strip);
						o = region_at(tags, parts + 0x68 * k);
						write16(o + 0x04, (unsigned short)u);
						o[6] = 0xFF;
						o[7] = 0xFF;
						writef(o + 0x0C, 1.0f);
						for (vb = 0; vb < 3; vb++)
							writef(o + 0x14 + 4 * vb, part->centroid[vb]);
						write16(o + 0x44, 1);   /* a strip */
						write32(o + 0x48, (unsigned long)part->triangle_count);
						write32(o + 0x4C, tags->link + strip);
						write32(o + 0x50, ti->link + index_table + 12 * ib);
						write16(o + 0x54, 5);   /* compressed model vertices */
						write32(o + 0x58, (unsigned long)part->vertex_count);
						write32(o + 0x60, tags->link + vertices);
						write32(o + 0x64, ti->link + vertex_table + 12 * (kit_vertex_count + next - 1));
					}
				}
				free(unique);
			}
		}
	}

	/* the objects */
	for (i = 0; i < build->slot_count && !tags->b.failed; i++)
	{
		struct object_key const *key = &build->keys[build->slot_key[i]];
		unsigned long group = slot_group(i);
		unsigned long size = group == 'scen' ? 0x1FC : group == 'mach' ? 0x324 : 0x290;
		unsigned long root = region_alloc(tags, size);
		float radius = key->radius > 0.0f ? key->radius : 1.0f;
		static unsigned long const object_nulls[] = { 0x28, 0x38, 0x70, 0x80, 0x90, 0xA0 };

		write32(region_at(ti, instances + XBOX_TAG_INSTANCE_SIZE * (layout->object_first + i) + 20), tags->link + root);
		for (k = 0; k < (long)(sizeof(object_nulls) / sizeof(object_nulls[0])); k++)
			region_reference(tags, root + object_nulls[k], 0, 0xFFFFFFFFUL);
		if (key->model != NONE)
			region_reference(tags, root + 0x28, 'mode', tag_id(layout->model_first + key->model));
		if (layout->slot_collision[i] != NONE)
			region_reference(tags, root + 0x70, 'coll', tag_id(layout->slot_collision[i]));
		write16(region_at(tags, root), group == 'scen' ? 6 : group == 'mach' ? 7 : 9);
		/* (no shadow: it is the level's) */
		write16(region_at(tags, root + 2), 1);
		if (group != 'scen')
		{
			static unsigned long const device_nulls[] = { 0x1A0, 0x1B0, 0x1C0, 0x1D0, 0x1E0, 0x1F0, 0x20C };
			static unsigned long const ones[] = { 0x180, 0x184, 0x188, 0x18C, 0x190, 0x194, 0x274, 0x278, 0x27C, 0x280, 0x284, 0x288 };

			for (k = 0; k < (long)(sizeof(device_nulls) / sizeof(device_nulls[0])); k++)
				region_reference(tags, root + device_nulls[k], 0, 0xFFFFFFFFUL);
			for (k = 0; k < (long)(sizeof(ones) / sizeof(ones[0])); k++)
				writef(region_at(tags, root + ones[k]), 1.0f);
			if (group == 'mach')
				write16(region_at(tags, root + 0x2EA), -1);
		}
		writef(region_at(tags, root + 4), radius + 0.1f);
		/* (its bounding offset: Halo 3's centre) */
		for (k = 0; k < 3; k++)
			writef(region_at(tags, root + 8 + 4 * k), key->centre[k]);
		writef(region_at(tags, root + 0x20), 1.0f);
		writef(region_at(tags, root + 0x104), radius + 0.1f);
		write16(region_at(tags, root + 0x13C), -1);
		write16(region_at(tags, root + 0x13E), -1);
		kind_count[group == 'scen' ? 0 : group == 'lifi' ? 1 : 2]++;
		if (key->prop != NONE && build->props[key->prop].equipment_kind)
		{
			char name[64];

			snprintf(name, sizeof(name), "h3\\instances\\object %ld", i);
			h3_equipment_made((short)(build->props[key->prop].equipment_kind - 1), build->props[key->prop].equipment_role, group, name,
				key->radius);
		}
	}

	/* (a part's placements: kept for part_objects_create, made as its
	part is put in - not the scenario's) */
	if (mode == OBJECTS_PART)
	{
		for (i = 0; placed && i < build->instance_count; i++)
		{
			struct instance const *instance = &build->instances[i];
			struct part_placement *o;
			long slot;

			if (instance->key == NONE || build->keys[instance->key].slot == NONE || !instance->placed)
				continue;
			if (placed->count >= placed->capacity)
			{
				long capacity = placed->capacity ? 2 * placed->capacity : 512;
				struct part_placement *grown = realloc(placed->items, (size_t)capacity * sizeof(*grown));

				if (!grown)
				{
					build_fail(build, "out of memory");
					return;
				}
				placed->items = grown;
				placed->capacity = capacity;
			}
			slot = build->keys[instance->key].slot;
			o = &placed->items[placed->count++];
			o->tag_index = layout->object_first + slot;
			o->group = slot_group(slot);
			memcpy(o->position, instance->matrix + 9, 12);
			instance_angles(instance, o->angles);
		}
		return;
	}
	/* palettes and placements */
	for (k = 0; k < 3; k++)
	{
		long extra = k == 2 && layout->gear_object != NONE ? 1 : 0;

		palettes[k] = region_block(ti, scenario_root + palette_fields[k], kind_count[k] + extra, 48);
		for (i = 0; i < kind_count[k] && !ti->b.failed; i++)
			region_reference(ti, palettes[k] + 48 * i, palette_groups[k], tag_id(layout->object_first + MAXIMUM_OBJECT_PALETTE * k + i));
		if (extra && !ti->b.failed)
			region_reference(ti, palettes[k] + 48 * kind_count[k], 'mach', tag_id(layout->gear_object));
	}
	for (i = 0; i < build->instance_count; i++)
	{
		long key = build->instances[i].key;

		if (key != NONE && build->keys[key].slot != NONE && build->instances[i].placed)
			kind_placed[build->keys[key].slot / MAXIMUM_OBJECT_PALETTE]++;
	}
	if (getenv("HALO_H3_DEBUG"))
		fprintf(stderr, "h3 level: objects: scenery %ld types %ld placed, light fixtures %ld types %ld placed, machines %ld types %ld placed\n",
			kind_count[0], kind_placed[0], kind_count[1], kind_placed[1], kind_count[2], kind_placed[2]);
	/* the scenario's device groups: Halo 3's instanced geometry placed as
	light fixtures and machines is static, so every such placement shares
	one power group (on) and one position group (shut). A device with no
	group gets two of its own (device_add_scenario_information), and the
	game state holds 1024: Turf and Orbital place 500+ of them
	("no more free device groups", then a crash on the NONE group) */
	if (kind_placed[1] || kind_placed[2])
	{
		unsigned long groups = region_block(ti, scenario_root + 0x288, 2, 0x34);

		if (!ti->b.failed)
		{
			memcpy(region_at(ti, groups + 0x34 * H3_STATIC_POWER_GROUP), "h3 static power", 16);
			writef(region_at(ti, groups + 0x34 * H3_STATIC_POWER_GROUP + 0x20), 1.0f);
			memcpy(region_at(ti, groups + 0x34 * H3_STATIC_POSITION_GROUP), "h3 static position", 19);
			writef(region_at(ti, groups + 0x34 * H3_STATIC_POSITION_GROUP + 0x20), 0.0f);
		}
	}
	for (k = 0; k < 3; k++)
		placements[k] = region_block(ti, scenario_root + placement_fields[k],
			kind_placed[k] + (k == 2 && layout->gear_object != NONE ? 1 : 0), placement_sizes[k]);
	/* (the gear: its machine, where Halo 3 has it - last) */
	if (layout->gear_object != NONE && !ti->b.failed)
	{
		unsigned char *o = region_at(ti, placements[2] + 64 * kind_placed[2]);

		write16(o, kind_count[2]);
		write16(o + 2, -1);
		write16(o + 6, -1);
		memcpy(o + 8, build->gear.position, 12);
		memcpy(o + 0x14, build->gear.rotation, 12);
		o[0x24] = 0xFF;
		write16(o + 0x28, -1);
		write16(o + 0x2A, -1);
	}
	for (i = 0; i < build->instance_count && !ti->b.failed; i++)
	{
		struct instance const *instance = &build->instances[i];
		unsigned char *o;
		float angles[3];
		long slot, kind;

		if (instance->key == NONE || build->keys[instance->key].slot == NONE || !instance->placed)
			continue;
		slot = build->keys[instance->key].slot;
		kind = slot / MAXIMUM_OBJECT_PALETTE;
		o = region_at(ti, placements[kind] + placement_sizes[kind] * kind_done[kind]++);
		write16(o, slot - MAXIMUM_OBJECT_PALETTE * kind);
		write16(o + 2, -1);
		write16(o + 6, -1);
		writef(o + 8, instance->matrix[9]);
		writef(o + 12, instance->matrix[10]);
		writef(o + 16, instance->matrix[11]);
		instance_angles(instance, angles);
		writef(o + 0x14, angles[0]);
		writef(o + 0x18, angles[1]);
		writef(o + 0x1C, angles[2]);
		if (kind == 0)
		{
			write16(o + 0x20, 1);
			o[0x24] = 0xFF;
		}
		else
		{
			/* (a device: the made static geometry's shared power and
			position groups - one each, not two a placement) */
			o[0x24] = 0xFF;
			write16(o + 0x28, H3_STATIC_POWER_GROUP);
			write16(o + 0x2A, H3_STATIC_POSITION_GROUP);
		}
	}
}

/* ---------- public code */

/* ---------- private code: which structure BSP holds a point

(h3_characters.c: a mission's squads and firing positions in the level
made) A point is this level's when, of every structure BSP of the map, the
smallest cluster whose bounds hold it is one of the made BSP's - the rule
the player's start chooses the BSP by. The clusters' bounds of every BSP
are read once a build. */

struct bsp_clusters
{
	unsigned long sbsp;
	long order;         /* the map's nth structure BSP (HALO_H3_BSP's count) */
	long count;
	float *bounds;      /* 6 each */
};

/* (kept after the make: the game asks which BSP holds the player,
h3_level_point_bsp) */
static struct
{
	long count;
	long made;          /* bsps' (NONE: none) */
	/* (the BSPs a point of this level may be in: the made one and those a
	zone set of the mission loads with it - not its cutscenes' BSPs, which
	lie over the others) */
	unsigned long mask;
	struct bsp_clusters bsps[32];
} level_clusters = { 0, NONE, 0xFFFFFFFFUL, { { 0, 0, 0, NULL } } };

/* (a mission played a structure BSP at a time: the next BSP asked for and
where the player stands in it - h3_level_segment_request; pending until the
game ticks in the level made for it) */
static struct
{
	boolean pending;
	long bsp;
	float position[3];
	float facing;
	char name[64];
} level_segment;

H3_ALIGN static void level_clusters_free(void)
{
	long i;

	for (i = 0; i < level_clusters.count; i++)
		free(level_clusters.bsps[i].bounds);
	memset(&level_clusters, 0, sizeof(level_clusters));
	level_clusters.made = NONE;
	level_clusters.mask = 0xFFFFFFFFUL;
}

/* every structure BSP's clusters' bounds read; the made one build->sbsp */
H3_ALIGN static void level_clusters_read(struct build *build)
{
	long i, order = 0;

	level_clusters_free();
	for (i = 0; i < h3_cache_tag_count(build->cache) && level_clusters.count < 32; i++)
	{
		struct h3_cache_tag s;
		struct bsp_clusters *b = &level_clusters.bsps[level_clusters.count];
		long cluster_count = 0, c;
		unsigned long clusters = 0;

		if (!h3_cache_tag_get(build->cache, i, &s) || s.group_tag != 'sbsp')
			continue;
		order++;
		if (!s.address || !h3_cache_block(build->cache, s.address + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters) ||
			cluster_count < 1)
		{
			continue;
		}
		b->bounds = malloc(sizeof(float) * 6 * (size_t)cluster_count);
		if (!b->bounds)
			continue;
		b->sbsp = s.address;
		b->order = order - 1;
		b->count = 0;
		for (c = 0; c < cluster_count; c++)
		{
			if (h3_cache_read(build->cache, clusters + H3_CLUSTER_SIZE * c, 24, b->bounds + 6 * b->count))
				b->count++;
		}
		if (s.address == build->sbsp)
			level_clusters.made = level_clusters.count;
		level_clusters.count++;
	}
	/* (the mission's zone sets, scenario 0x58, 0x28 each: the BSPs each loads
	a mask at 0xC - those of every set that loads the made one) */
	if (level_clusters.made != NONE && level_clusters.bsps[level_clusters.made].order < 32)
	{
		unsigned long made_bit = 1UL << level_clusters.bsps[level_clusters.made].order, mask = 0;
		long set_count = 0;
		unsigned long sets = 0;

		if (h3_cache_block(build->cache, build->scenario + 0x58, 0x28, &set_count, &sets))
		{
			level_zone_mask_count = 0;
			for (i = 0; i < set_count; i++)
			{
				unsigned long loaded = h3_cache_read32(build->cache, sets + 0x28 * (unsigned long)i + 0xC);

				if (loaded & made_bit)
					mask |= loaded;
				if (level_zone_mask_count < (long)(sizeof(level_zone_masks) / sizeof(level_zone_masks[0])))
					level_zone_masks[level_zone_mask_count++] = loaded;
			}
		}
		level_clusters.mask = mask ? mask : 0xFFFFFFFFUL;
	}
}

/* of every BSP's clusters, the BSP of the smallest whose bounds hold the point (NONE) */
H3_ALIGN static long level_clusters_of(float const *p, unsigned long mask)
{
	long i, c, best = NONE;
	float best_volume = 3.0e38f;

	for (i = 0; i < level_clusters.count; i++)
	{
		struct bsp_clusters const *b = &level_clusters.bsps[i];

		/* (mask: the BSPs looked at, a bit each by its order) */
		if (b->order < 32 && !(mask & (1UL << b->order)))
			continue;

		for (c = 0; c < b->count; c++)
		{
			float const *q = b->bounds + 6 * c;

			if (p[0] >= q[0] && p[0] <= q[1] && p[1] >= q[2] && p[1] <= q[3] && p[2] >= q[4] && p[2] <= q[5])
			{
				float v = (q[1] - q[0]) * (q[3] - q[2]) * (q[5] - q[4]);

				if (v < best_volume)
				{
					best_volume = v;
					best = i;
				}
			}
		}
	}
	return best;
}

H3_ALIGN static boolean level_holds_point(void *context, float const *p)
{
	long best;

	(void)context;
	best = level_clusters_of(p, level_clusters.mask);
	return best != NONE && best == level_clusters.made;
}

/* (h3_campaign.c) the structure BSP (the map's nth) a point is in, and the
one made; NONE: none */
long h3_level_point_bsp(float const *point, unsigned long mask)
{
	long best = level_clusters_of(point, mask);

	return best != NONE ? level_clusters.bsps[best].order : NONE;
}

long h3_level_made_bsp(void)
{
	return level_clusters.made != NONE ? level_clusters.bsps[level_clusters.made].order : NONE;
}

/* (h3_campaign.c) the level `name` made next on its nth structure BSP, the
player standing at position, facing (a yaw): asked before the map is loaded
again; arrived: the game ticks in it */
void h3_level_segment_request(char const *name, long bsp, float const *position, float facing)
{
	level_segment.pending = TRUE;
	level_segment.bsp = bsp;
	memcpy(level_segment.position, position, sizeof(level_segment.position));
	level_segment.facing = facing;
	snprintf(level_segment.name, sizeof(level_segment.name), "%s", name ? name : "");
}

void h3_level_segment_arrived(void)
{
	level_segment.pending = FALSE;
}

H3_ALIGN static boolean level_segment_for(char const *name)
{
	return level_segment.pending && name && !strcmp(level_segment.name, name);
}

/* (h3_characters.c) this engine's collision BSP (0x60 bytes at field of
region - the level's tag data being laid out) from a Halo 3 one in the
map's tag data (a collision model's: its eight blocks at address), its
surfaces keeping their materials (below material_count); FALSE if it
cannot be read or made */
boolean h3_level_collision_bsp_write(void *region, unsigned long field, struct h3_cache *cache, unsigned long address,
	long material_count)
{
	struct collision_bsp bsp;
	boolean made = TRUE;
	int k;

	memset(&bsp, 0, sizeof(bsp));
	for (k = 0; k < 8 && made; k++)
	{
		long count;
		unsigned long elements;

		if (!h3_cache_block(cache, address + 12 * (unsigned long)k, h3_collision_sizes[k], &count, &elements))
			count = 0;
		bsp.counts[k] = count;
		if (!count)
			continue;
		bsp.arrays[k] = malloc((unsigned long)count * h3_collision_sizes[k]);
		made = bsp.arrays[k] && h3_cache_read(cache, elements, (unsigned long)count * h3_collision_sizes[k], bsp.arrays[k]);
	}
	made = made && bsp.counts[0] > 0 && bsp.counts[5] > 0 &&
		collision_convert(region, field, &bsp, NONE, material_count > 0 ? material_count : 1, 1.0f);
	collision_free(&bsp);
	return made;
}

/* ---------- private code: the multiplayer level's netgame items

Halo 3's multiplayer scenario places its players' spawns as scenery (the
objects\multi\spawning\respawn_point markers - every game type - and each
game type's initial spawn points), its weapons (0x114, 0xA8 each), its
equipment, grenades and powerups (0xFC, 0x8C each) and its vehicles (0xE4,
0xA8 each) as placements: palette at 0, flags at 4 (never placed: 1, 8),
position at 8, yaw pitch roll at 0x14. Here they become this engine's: the
spawns its player starting locations (the game types this engine has: a
game type of Halo 3's it lacks - VIP, Territories, Assault, Infection - left
out), the items netgame equipment of an item collection each, the vehicles
vehicle placements - every item and vehicle the kit's STAND-IN for Halo 3's
(h3_stand_ins: each logged; M-B2/B3/B4/B5 replace them with Halo 3's own) */

static struct
{
	char const *h3;         /* in the palette object's path */
	unsigned long group;    /* the kit's tag's */
	char const *ce;
} const h3_stand_ins[] =
{
	{ "\\assault_rifle\\", 'weap', "weapons\\assault rifle\\assault rifle" },
	{ "\\smg\\", 'weap', "weapons\\assault rifle\\assault rifle" },
	{ "\\spike_rifle\\", 'weap', "weapons\\assault rifle\\assault rifle" },
	{ "\\battle_rifle\\", 'weap', "weapons\\pistol\\pistol" },
	{ "\\magnum\\", 'weap', "weapons\\pistol\\pistol" },
	{ "\\covenant_carbine\\", 'weap', "weapons\\pistol\\pistol" },
	{ "\\plasma_pistol\\", 'weap', "weapons\\plasma pistol\\plasma pistol" },
	{ "\\plasma_rifle\\", 'weap', "weapons\\plasma rifle\\plasma rifle" },
	{ "\\needler\\", 'weap', "weapons\\needler\\needler" },
	{ "\\shotgun\\", 'weap', "weapons\\shotgun\\shotgun" },
	{ "\\excavator\\", 'weap', "weapons\\shotgun\\shotgun" },
	{ "\\sniper_rifle\\", 'weap', "weapons\\sniper rifle\\sniper rifle" },
	{ "\\beam_rifle\\", 'weap', "weapons\\sniper rifle\\sniper rifle" },
	{ "\\rocket_launcher\\", 'weap', "weapons\\rocket launcher\\rocket launcher" },
	{ "\\spartan_laser\\", 'weap', "weapons\\rocket launcher\\rocket launcher" },
	{ "\\brute_shot\\", 'weap', "weapons\\rocket launcher\\rocket launcher" },
	{ "\\flak_cannon\\", 'weap', "weapons\\rocket launcher\\rocket launcher" },
	{ "\\frag_grenade\\", 'eqip', "weapons\\frag grenade\\frag grenade" },
	{ "\\plasma_grenade\\", 'eqip', "weapons\\plasma grenade\\plasma grenade" },
	{ "\\powerup_blue\\", 'eqip', "powerups\\active camouflage" },
	{ "\\powerup_red\\", 'eqip', "powerups\\over shield" },
	{ "\\warthog\\", 'vehi', "vehicles\\warthog\\warthog" },
	{ "\\ghost\\", 'vehi', "vehicles\\ghost\\ghost_mp" },
	{ "\\mongoose\\", 'vehi', "vehicles\\ghost\\ghost_mp" },
};

enum
{
	H3_STAND_IN_COUNT = sizeof(h3_stand_ins) / sizeof(h3_stand_ins[0]),
	NETGAME_MAXIMUM_STARTS = 128,
	NETGAME_MAXIMUM_ITEMS = 256,
};

struct netgame_placement
{
	float position[3];
	float yaw;
	short stand_in;         /* h3_stand_ins' (a start: its game type); NONE none */
	short path;             /* its palette's path (ng->paths) */
	short key;              /* (resolved) the collection it places, ng->keys'; NONE left out */
};

enum
{
	NETGAME_MAXIMUM_PATHS = 192,
	NETGAME_MAXIMUM_KEYS = 96,
	NETGAME_PATH_SIZE = 128,
};

/* a collection the level places: the sandbox's Halo 3 weapon or vehicle
(sandbox: its tag from the sandbox's first) or the kit's stand-in (kit: the
kit's tag index) */
struct netgame_key
{
	long sandbox;
	long kit;
	unsigned long group;
	boolean vehicle;
	short path;
};

struct netgame
{
	boolean multiplayer;
	long start_count, item_count, vehicle_count, left_out;
	struct netgame_placement starts[NETGAME_MAXIMUM_STARTS];
	/* the game types' flags (this engine's netgame flags: type, team -
	a teleporter's channel), from Halo 3's multiplayer objects */
	struct netgame_flag { float position[3]; float yaw; short type; short team; } flags[NETGAME_MAXIMUM_STARTS];
	long flag_count;
	short hill_count;
	short start_team[NETGAME_MAXIMUM_STARTS];
	struct netgame_placement items[NETGAME_MAXIMUM_ITEMS];
	struct netgame_placement vehicles[NETGAME_MAXIMUM_ITEMS];
	long kit[H3_STAND_IN_COUNT];     /* the kit's tag index of each stand-in (NONE: not in the kit) */
	/* the palettes' tag paths: the weapons' and equipment's first, the
	vehicles' after (what the sandbox makes: h3_sandbox_palettes) */
	char paths[NETGAME_MAXIMUM_PATHS][NETGAME_PATH_SIZE];
	char const *path_pointers[NETGAME_MAXIMUM_PATHS];
	long path_count, weapon_path_count;
	/* the collections placed (netgame_resolve) */
	struct netgame_key keys[NETGAME_MAXIMUM_KEYS];
	long key_count;
	short start_key[2];                 /* the players' start: Halo 3's assault rifle and magnum (their keys; NONE none) */
	/* (h3 campaign: a mission's first player starting profile's weapons -
	scnr 0x240, 0x58 each: primary 0x28, secondary 0x3C -; empty none) */
	char start_profile[2][NETGAME_PATH_SIZE];
	long itmc[NETGAME_MAXIMUM_KEYS];    /* each key's item collection (NONE: a vehicle's), from 0 */
	long vehicle_slot[NETGAME_MAXIMUM_KEYS];
	long itmc_count, vehicle_kinds;
};

H3_ALIGN static long h3_stand_in(char const *path)
{
	long i;

	for (i = 0; path && i < H3_STAND_IN_COUNT; i++)
	{
		if (strstr(path, h3_stand_ins[i].h3))
			return i;
	}
	return NONE;
}

/* this engine's game type of a spawn marker (NONE: not one, or a game type
it lacks): every game (12), CTF 1, Slayer 2, Oddball 3, King 4 */
H3_ALIGN static short h3_spawn_game_type(char const *path)
{
	if (!path || !strstr(path, "\\multi\\"))
		return NONE;
	if (strstr(path, "\\spawning\\respawn_point"))
		return 12;
	if (strstr(path, "slayer_initial_spawn_point"))
		return 2;
	if (strstr(path, "ctf_initial_spawn_point"))
		return 1;
	if (strstr(path, "oddball_initial_spawn_point"))
		return 3;
	if (strstr(path, "koth_initial_spawn_point"))
		return 4;
	return NONE;
}

/* a palette's path kept (once), its index; NONE if there is no room */
H3_ALIGN static short netgame_path(struct netgame *ng, char const *path)
{
	long i;

	if (!path || !path[0])
		return NONE;
	for (i = 0; i < ng->path_count; i++)
	{
		if (!strcmp(ng->paths[i], path))
			return (short)i;
	}
	if (ng->path_count >= NETGAME_MAXIMUM_PATHS)
		return NONE;
	snprintf(ng->paths[ng->path_count], NETGAME_PATH_SIZE, "%s", path);
	ng->path_pointers[ng->path_count] = ng->paths[ng->path_count];
	return (short)ng->path_count++;
}

/* Halo 3's game types by the multiplayer objects a map places (scenery and
crates under objects\multi\<game type>\): counted for the log's summary of
what the map supports and what this engine plays of it (multiplayer round 12) */
static struct { char const *key; char const *word; long count; } h3_game_type_objects[] =
{
	{ "\\multi\\slayer\\", "slayer", 0 },
	{ "\\multi\\ctf\\ctf_flag_spawn_point", "ctf flags", 0 },
	{ "\\multi\\koth\\koth_hill", "koth hills", 0 },
	{ "\\multi\\oddball\\oddball_ball_spawn_point", "oddball balls", 0 },
	{ "\\multi\\assault\\assault_bomb_goal_area", "assault goals", 0 },
	{ "\\multi\\assault\\assault_bomb_spawn_point", "assault bombs", 0 },
	{ "\\multi\\territories\\territory_static", "territories", 0 },
	{ "\\multi\\vip\\vip_destination", "vip destinations", 0 },
	{ "\\multi\\vip\\", "vip objects", 0 },
	{ "\\multi\\juggernaut\\", "juggernaut objects", 0 },
	{ "\\multi\\infection\\", "infection objects", 0 },
};

H3_ALIGN static void netgame_gather(struct build *build, unsigned char *kit, struct netgame *ng)
{
	static struct { unsigned long placements, palette, size; int kind; } const blocks[] = {
		{ H3_SCNR_SCENERY, H3_SCNR_SCENERY_PALETTE, 0xB4, 0 },
		{ H3_SCNR_WEAPONS, H3_SCNR_WEAPON_PALETTE, 0xA8, 1 },
		{ H3_SCNR_EQUIPMENT, H3_SCNR_EQUIPMENT_PALETTE, 0x8C, 1 },
		{ H3_SCNR_VEHICLES, H3_SCNR_VEHICLE_PALETTE, 0xA8, 2 },
		/* (the crates: Halo 3's game types' objects - CTF's flag spawn points,
		teleporters - lie here as well as in the scenery) */
		{ 0x5BC, 0x5C8, 0xB0, 0 },
	};
	struct h3_cache *cache = build->cache;
	unsigned b;
	long i;

	memset(ng, 0, sizeof(*ng));
	for (i = 0; i < H3_STAND_IN_COUNT; i++)
		ng->kit[i] = scene_pack_find(kit, h3_stand_ins[i].group, h3_stand_ins[i].ce);
	if (getenv("HALO_H3_NO_NETGAME"))
		return;
	/* the palettes' paths (the weapons' and equipment's, then the vehicles') */
	for (b = 1; b < sizeof(blocks) / sizeof(blocks[0]); b++)
	{
		long palette_count;
		unsigned long palette;

		/* (h3 campaign: the first player starting profile's weapons, a
		mission's start - The Ark's sniper rifle and battle rifle -, made with
		the palette's. HALO_H3_START_PROFILE=0: the multiplayer start, as before) */
		if (b == 3 && !(getenv("HALO_H3_START_PROFILE") && !atoi(getenv("HALO_H3_START_PROFILE"))))
		{
			long profile_count;
			unsigned long profiles;

			if (h3_cache_block(cache, build->scenario + H3_SCNR(0x240), 0x58, &profile_count, &profiles) && profile_count > 0)
			{
				int k;

				for (k = 0; k < 2; k++)
				{
					char const *path = h3_cache_tag_name(cache, h3_cache_reference(cache, profiles + (k ? 0x3C : 0x28)));

					if (path && path[0] && netgame_path(ng, path) != NONE)
						snprintf(ng->start_profile[k], sizeof(ng->start_profile[k]), "%s", path);
				}
			}
		}
		/* (multiplayer round 12, Halo 3 Forge: the Map Variant weapon and
		equipment palettes' kinds made too, before the vehicles', and the
		vehicle palette's after them - for Forge to spawn) */
		if (b == 3 && h3_forge_kinds_wanted(build))
		{
			long mv_count;
			unsigned long mv;

			if (h3_cache_block(cache, build->scenario + H3_SCNR(0x1EC), 0x1C, &mv_count, &mv))
			{
				for (i = 0; i < mv_count && i < 128; i++)
					netgame_path(ng, h3_cache_tag_name(cache, h3_cache_reference(cache, mv + 0x1C * (unsigned long)i)));
			}
		}
		if (b == 3)
			ng->weapon_path_count = ng->path_count;
		if (b == 4 && h3_forge_kinds_wanted(build))
		{
			long mv_count;
			unsigned long mv;

			if (h3_cache_block(cache, build->scenario + H3_SCNR(0x1E0), 0x1C, &mv_count, &mv))
			{
				for (i = 0; i < mv_count && i < 128; i++)
					netgame_path(ng, h3_cache_tag_name(cache, h3_cache_reference(cache, mv + 0x1C * (unsigned long)i)));
			}
		}
		if (blocks[b].kind == 0)
			continue;
		if (!h3_cache_block(cache, build->scenario + H3_SCNR(blocks[b].palette), 0x10, &palette_count, &palette))
			continue;
		for (i = 0; i < palette_count; i++)
			netgame_path(ng, h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * i)));
	}
	for (b = 0; b < sizeof(blocks) / sizeof(blocks[0]); b++)
	{
		long count, palette_count;
		unsigned long placements, palette;

		if (!h3_cache_block(cache, build->scenario + H3_SCNR(blocks[b].placements), blocks[b].size, &count, &placements) ||
			!h3_cache_block(cache, build->scenario + H3_SCNR(blocks[b].palette), 0x10, &palette_count, &palette))
		{
			continue;
		}
		for (i = 0; i < count; i++)
		{
			unsigned char e[0x20];
			short index;
			char const *path;
			struct netgame_placement p;

			if (!h3_cache_read(cache, placements + blocks[b].size * i, sizeof(e), e))
				continue;
			index = read16(e);
			if (index < 0 || index >= palette_count || (read32(e + 4) & 0x9))
				continue;
			path = h3_cache_tag_name(cache, h3_cache_reference(cache, palette + 0x10 * index));
			memcpy(p.position, e + 8, 12);
			p.yaw = readf(e + 0x14);
			p.key = NONE;
			p.path = NONE;
			if (blocks[b].kind == 0)
			{
				/* (a scenery placement's multiplayer properties: its team at
				0x86, a teleporter's channel at 0x92 - Assembly's Halo 3 scnr) */
				unsigned char mp[0x2C];
				short team = 0, flag_type = NONE;

				memset(mp, 0, sizeof(mp));
				if (blocks[b].size >= 0x94 && h3_cache_read(cache, placements + blocks[b].size * i + blocks[b].size - 0x30, sizeof(mp), mp))
					team = read16(mp + 2);
				if (path && strstr(path, "\\multi\\"))
				{
					unsigned k;

					for (k = 0; k < sizeof(h3_game_type_objects) / sizeof(h3_game_type_objects[0]); k++)
					{
						if (strstr(path, h3_game_type_objects[k].key))
							h3_game_type_objects[k].count++;
					}
					/* (the objectives' places, for the round 12 sweep's scripted runs) */
					if (strstr(path, "oddball_ball_spawn_point") || strstr(path, "assault_bomb") ||
						strstr(path, "territory_static") || strstr(path, "vip_destination") || strstr(path, "juggernaut_destination"))
					{
						platform_log("h3 level: netgame: objective %s (team %d) at %.1f %.1f %.1f", strrchr(path, '\\') + 1,
							(int)team, p.position[0], p.position[1], p.position[2]);
					}
				}
				/* (King of the Hill's hills: koth_hill_static, its boundary - its
				shape at +0xD: sphere 1, cylinder 2, box 3; width or radius +0x1C,
				box length +0x20, heights above and below +0x24, +0x28, Assembly's
				Halo 3 scnr - as this engine's hill: flags of type 8 (hill), their
				team the hill's number, around its edge at its bottom and top, the
				polygon king's game makes of them. HALO_H3_KOTH=0: none, as before) */
				if (path && strstr(path, "\\multi\\koth\\koth_hill") && !(getenv("HALO_H3_KOTH") && !atoi(getenv("HALO_H3_KOTH"))))
				{
					float width = readf(mp + 0x1C), length = readf(mp + 0x20), above = readf(mp + 0x24), below = readf(mp + 0x28);
					unsigned char shape = mp[0xD];
					float c = cosf(p.yaw), sn = sinf(p.yaw);
					int corners = shape == 3 ? 4 : 8, k;

					if (!(width > 0.1f && width < 100.0f))
						width = 2.5f;
					if (!(length > 0.1f && length < 100.0f))
						length = width;
					if (!(above >= 0.0f && above < 100.0f))
						above = 0.0f;
					if (!(below >= 0.0f && below < 100.0f))
						below = 0.0f;
					for (k = 0; k < corners && ng->flag_count < NETGAME_MAXIMUM_STARTS; k++)
					{
						struct netgame_flag *f = &ng->flags[ng->flag_count++];
						float dx, dy;

						if (shape == 3)
						{
							dx = (k == 0 || k == 3 ? 0.5f : -0.5f) * length;
							dy = (k < 2 ? 0.5f : -0.5f) * width;
						}
						else
						{
							dx = width * cosf(6.2831853f * (float)k / (float)corners);
							dy = width * sinf(6.2831853f * (float)k / (float)corners);
						}
						f->position[0] = p.position[0] + dx * c - dy * sn;
						f->position[1] = p.position[1] + dx * sn + dy * c;
						f->position[2] = p.position[2] + (k & 1 ? above : -below);
						f->yaw = 0.0f;
						f->type = 8;
						f->team = ng->hill_count;
					}
					platform_log("h3 level: netgame: hill %d at %.1f %.1f %.1f: shape %d, %.1f x %.1f, %.1f up, %.1f down",
						(int)ng->hill_count, p.position[0], p.position[1], p.position[2], (int)shape, width, length, above, below);
					ng->hill_count++;
					continue;
				}
				p.stand_in = h3_spawn_game_type(path);
				if (p.stand_in != NONE && ng->start_count < NETGAME_MAXIMUM_STARTS)
				{
					ng->start_team[ng->start_count] = (short)(team >= 0 && team < 8 ? team & 1 : 0);
					ng->starts[ng->start_count++] = p;
					continue;
				}
				/* CTF's flags 0, oddball's balls 2, teleporters' senders 6 and
				receivers 7 (by channel) */
				if (path && strstr(path, "\\multi\\ctf\\ctf_flag_spawn_point"))
					flag_type = 0;
				else if (path && strstr(path, "\\multi\\oddball\\oddball_ball_spawn_point"))
					flag_type = 2;
				else if (path && strstr(path, "\\multi\\teleporter") && strstr(path, "sender"))
					flag_type = 6, team = mp[0xE];
				else if (path && strstr(path, "\\multi\\teleporter") && (strstr(path, "reciever") || strstr(path, "receiver")))
					flag_type = 7, team = mp[0xE];
				if (flag_type != NONE && ng->flag_count < NETGAME_MAXIMUM_STARTS)
				{
					struct netgame_flag *f = &ng->flags[ng->flag_count++];

					memcpy(f->position, p.position, sizeof(f->position));
					/* (multiplayer round 12: a CTF flag or an oddball made a little
					over its marker - the marker is the stand's origin, just under its
					top (Narrows: 0.06), and a flag made inside the stand fell through
					it, 9.3 units to the floor under the base. HALO_H3_FLAG_LIFT=wu,
					0 as before) */
					if (flag_type == 0 || flag_type == 2)
						f->position[2] += env_float("HALO_H3_FLAG_LIFT", 0.25f);
					f->yaw = p.yaw;
					f->type = flag_type;
					f->team = flag_type == 0 ? (short)(team >= 0 && team < 8 ? team & 1 : 0) : team;
					if (flag_type == 0)
						platform_log("h3 level: netgame: CTF flag of team %d (the placement's %d) at %.1f %.1f %.1f",
							(int)f->team, (int)team, p.position[0], p.position[1], p.position[2]);
				}
				continue;
			}
			p.stand_in = (short)h3_stand_in(path);
			p.path = netgame_path(ng, path);
			/* (a stand-in of the other kind - an item's for a vehicle - is none) */
			if (p.stand_in != NONE && (blocks[b].kind == 2) != (h3_stand_ins[p.stand_in].group == 'vehi'))
				p.stand_in = NONE;
			if (blocks[b].kind == 2)
			{
				if (ng->vehicle_count < NETGAME_MAXIMUM_ITEMS)
					ng->vehicles[ng->vehicle_count++] = p;
			}
			else if (ng->item_count < NETGAME_MAXIMUM_ITEMS)
				ng->items[ng->item_count++] = p;
		}
	}
	ng->multiplayer = ng->start_count > 0;
	if (ng->multiplayer)
	{
		char line[512];
		int at = 0;
		unsigned k;

		for (k = 0; k < sizeof(h3_game_type_objects) / sizeof(h3_game_type_objects[0]); k++)
		{
			at += snprintf(line + at, sizeof(line) - (size_t)at, "%s%s %ld", k ? ", " : "", h3_game_type_objects[k].word,
				h3_game_type_objects[k].count);
			h3_game_type_objects[k].count = 0;
			if (at >= (int)sizeof(line))
				break;
		}
		platform_log("h3 level: netgame: Halo 3's game type objects: %s", line);
	}
}

/* the collection a placement places: its key (made if new), NONE if the
level has nothing for it (no Halo 3 one made, no stand-in in the kit) */
H3_ALIGN static short netgame_key(struct netgame *ng, struct h3_sandbox const *sandbox, struct netgame_placement const *p, boolean vehicle)
{
	char const *path = p->path != NONE ? ng->paths[p->path] : NULL;
	long sandbox_tag = vehicle ? h3_sandbox_vehicle(sandbox, path) : h3_sandbox_weapon(sandbox, path);
	long kit = p->stand_in != NONE ? ng->kit[p->stand_in] : NONE;
	long i;
	/* (a spike or firebomb grenade: the sandbox's grenade equipment of its own) */
	boolean grenade = !vehicle && sandbox_tag == NONE && (sandbox_tag = h3_sandbox_grenade(sandbox, path)) != NONE;

	if (sandbox_tag == NONE && kit == NONE)
		return NONE;
	for (i = 0; i < ng->key_count; i++)
	{
		if (ng->keys[i].vehicle == vehicle && ng->keys[i].sandbox == sandbox_tag && (sandbox_tag != NONE || ng->keys[i].kit == kit))
			return (short)i;
	}
	if (ng->key_count >= NETGAME_MAXIMUM_KEYS)
		return NONE;
	ng->keys[ng->key_count].sandbox = sandbox_tag;
	ng->keys[ng->key_count].kit = sandbox_tag != NONE ? NONE : kit;
	ng->keys[ng->key_count].group = sandbox_tag != NONE ? (vehicle ? 'vehi' : grenade ? 'eqip' : 'weap') : h3_stand_ins[p->stand_in].group;
	ng->keys[ng->key_count].vehicle = vehicle;
	ng->keys[ng->key_count].path = p->path;
	if (vehicle)
	{
		ng->itmc[ng->key_count] = NONE;
		ng->vehicle_slot[ng->key_count] = ng->vehicle_kinds++;
	}
	else
	{
		ng->itmc[ng->key_count] = ng->itmc_count++;
		ng->vehicle_slot[ng->key_count] = NONE;
	}
	return (short)ng->key_count++;
}

/* every placement given its collection: the sandbox's Halo 3 weapon or
vehicle where one is made (h3_sandbox.c), else the kit's STAND-IN (logged),
else left out (logged) */
H3_ALIGN static void netgame_resolve(struct netgame *ng, struct h3_sandbox const *sandbox)
{
	/* (the players' start: Halo 3's default, the assault rifle in hand and
	the magnum - the game engine's starting equipment, the first held) */
	static char const *const start[2] =
	{
		"objects\\weapons\\rifle\\assault_rifle\\assault_rifle", "objects\\weapons\\pistol\\magnum\\magnum"
	};
	long i, kept, kind;

	for (i = 0; i < 2; i++)
	{
		struct netgame_placement p;
		/* (a mission's: its starting profile's, where it is made) */
		char const *wanted = !ng->multiplayer && ng->start_profile[i][0] && h3_sandbox_weapon(sandbox, ng->start_profile[i]) != NONE ?
			ng->start_profile[i] : start[i];

		memset(&p, 0, sizeof(p));
		p.stand_in = (short)h3_stand_in(wanted);
		p.path = netgame_path(ng, wanted);
		ng->start_key[i] = netgame_key(ng, sandbox, &p, FALSE);
		if (wanted != start[i])
			platform_log("h3 level: netgame: the mission's starting profile: %s %s", i ? "then" : "in hand", wanted);
		platform_log("h3 level: netgame: the players start with %s: %s", i ? "the magnum" : "the assault rifle in hand",
			ng->start_key[i] == NONE ? "none (not made, no stand-in)" : ng->keys[ng->start_key[i]].sandbox != NONE ? "Halo 3's" :
			"the kit's STAND-IN");
	}
	for (kind = 0; kind < 2; kind++)
	{
		struct netgame_placement *list = kind ? ng->vehicles : ng->items;
		long *count = kind ? &ng->vehicle_count : &ng->item_count;

		for (i = kept = 0; i < *count; i++)
		{
			struct netgame_placement *p = &list[i];
			char const *path = p->path != NONE ? ng->paths[p->path] : "?";

			p->key = netgame_key(ng, sandbox, p, kind != 0);
			if (p->key == NONE)
			{
				ng->left_out++;
				platform_log("h3 level: netgame: %s at %.1f %.1f %.1f left out (%s)", path, p->position[0], p->position[1], p->position[2],
					p->stand_in == NONE ? "no Halo 3 one made, no stand-in" : "its stand-in not in the kit");
				continue;
			}
			if (ng->keys[p->key].sandbox != NONE)
				platform_log("h3 level: netgame: Halo 3's %s at %.1f %.1f %.1f", path, p->position[0], p->position[1], p->position[2]);
			else
				platform_log("h3 level: netgame: STAND-IN %s -> %s at %.1f %.1f %.1f", path, h3_stand_ins[p->stand_in].ce, p->position[0],
					p->position[1], p->position[2]);
			list[kept++] = *p;
		}
		*count = kept;
	}
	platform_log("h3 level: netgame: %ld spawns, %ld items (%ld collections), %ld vehicles (%ld kinds), %ld placements left out",
		ng->start_count, ng->item_count, ng->itmc_count, ng->vehicle_count, ng->vehicle_kinds, ng->left_out);
}

/* a key's tag id: the sandbox's tag's (from sandbox_first) or the kit's
instance's */
H3_ALIGN static unsigned long netgame_key_id(struct region *tags, struct netgame const *ng, long key, unsigned long instances, long sandbox_first)
{
	if (ng->keys[key].sandbox != NONE)
		return tag_id(sandbox_first + ng->keys[key].sandbox);
	return read32(region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * ng->keys[key].kit + 12));
}

/* the scenario's multiplayer parts written (scenario_root: this engine's
scenario; instances the tag table; itmc_first the item collections' first
tag; sandbox_first the sandbox's): the starting locations, netgame
equipment, vehicle palette and placements, the item collections' tags, the
scenario multiplayer */
H3_ALIGN static void netgame_write(struct region *tags, struct netgame const *ng, unsigned long scenario_root,
	unsigned long instances, long itmc_first, long sandbox_first)
{
	unsigned long starts, equipment, palette, vehicles;
	long i;

	if (!ng->multiplayer)
	{
		/* a campaign level's weapons and equipment: scenario placements of
		their own kind (0x270, 0x5C each, palette 0x27C; 0x258, 0x28 each,
		palette 0x264), there when the level starts */
		int kind;

		for (kind = 0; kind < 2 && !tags->b.failed; kind++)
		{
			unsigned long group = kind ? 'eqip' : 'weap', size = kind ? 0x28 : 0x5C;
			long slot[NETGAME_MAXIMUM_KEYS], slots = 0, placed = 0, done = 0;
			unsigned long out;

			for (i = 0; i < ng->key_count; i++)
				slot[i] = NONE;
			for (i = 0; i < ng->item_count; i++)
			{
				long key = ng->items[i].key;

				if (ng->keys[key].group != group)
					continue;
				if (slot[key] == NONE)
					slot[key] = slots++;
				placed++;
			}
			if (!placed)
				continue;
			palette = region_block(tags, scenario_root + (kind ? 0x264 : 0x27C), slots, 48);
			for (i = 0; i < ng->key_count && !tags->b.failed; i++)
			{
				if (slot[i] != NONE)
					region_reference(tags, palette + 48 * slot[i], group, netgame_key_id(tags, ng, i, instances, sandbox_first));
			}
			out = region_block(tags, scenario_root + (kind ? 0x258 : 0x270), placed, size);
			for (i = 0; i < ng->item_count && !tags->b.failed; i++)
			{
				unsigned char *o;

				if (ng->keys[ng->items[i].key].group != group)
					continue;
				o = region_at(tags, out + size * done++);
				write16(o, (short)slot[ng->items[i].key]);
				write16(o + 2, -1);
				write16(o + 6, -1);
				memcpy(o + 8, ng->items[i].position, 12);
				writef(o + 0x14, ng->items[i].yaw);
				o[0x24] = 0xFF;
			}
		}
	}
	else
	{
	write16(region_at(tags, scenario_root + 0x3C), 1);
	starts = region_block(tags, scenario_root + 0x354, ng->start_count, 52);
	for (i = 0; i < ng->start_count && !tags->b.failed; i++)
	{
		unsigned char *o = region_at(tags, starts + 52 * i);

		memcpy(o, ng->starts[i].position, 12);
		writef(o + 12, ng->starts[i].yaw);
		write16(o + 0x10, ng->start_team[i]);
		write16(o + 0x14, ng->starts[i].stand_in);
	}
	/* the netgame flags (148 bytes: position, facing, type, team) */
	{
		unsigned long flags = region_block(tags, scenario_root + 0x378, ng->flag_count, 148);

		for (i = 0; i < ng->flag_count && !tags->b.failed; i++)
		{
			unsigned char *o = region_at(tags, flags + 148 * i);

			memcpy(o, ng->flags[i].position, 12);
			writef(o + 12, ng->flags[i].yaw);
			write16(o + 0x10, ng->flags[i].type);
			write16(o + 0x12, ng->flags[i].team);
		}
	}
	equipment = region_block(tags, scenario_root + 0x384, ng->item_count, 144);
	for (i = 0; i < ng->item_count && !tags->b.failed; i++)
	{
		unsigned char *o = region_at(tags, equipment + 144 * i);

		write16(o + 4, 12);   /* every game */
		write16(o + 0xC, -1);
		write32(o + 0x10, 0xFFFFFFFFUL);
		memcpy(o + 0x40, ng->items[i].position, 12);
		writef(o + 0x4C, ng->items[i].yaw);
		region_reference(tags, equipment + 144 * i + 0x50, 'itmc', tag_id(itmc_first + ng->itmc[ng->items[i].key]));
	}
	/* the starting equipment (every game type): the start's collections */
	if (ng->start_key[0] != NONE || ng->start_key[1] != NONE)
	{
		unsigned long starting = region_block(tags, scenario_root + 0x390, 1, 204);
		long k, n = 0;

		if (!tags->b.failed)
		{
			write16(region_at(tags, starting + 4), 12);   /* every game */
			for (k = 0; k < 2; k++)
			{
				if (ng->start_key[k] != NONE)
					region_reference(tags, starting + 0x3C + 16 * n++, 'itmc', tag_id(itmc_first + ng->itmc[ng->start_key[k]]));
			}
		}
	}
	}
	palette = region_block(tags, scenario_root + 0x24C, ng->vehicle_kinds, 48);
	for (i = 0; i < ng->key_count && !tags->b.failed; i++)
	{
		if (ng->vehicle_slot[i] != NONE)
			region_reference(tags, palette + 48 * ng->vehicle_slot[i], 'vehi', netgame_key_id(tags, ng, i, instances, sandbox_first));
	}
	vehicles = region_block(tags, scenario_root + 0x240, ng->vehicle_count, 120);
	for (i = 0; i < ng->vehicle_count && !tags->b.failed; i++)
	{
		unsigned char *o = region_at(tags, vehicles + 120 * i);

		write16(o, (short)ng->vehicle_slot[ng->vehicles[i].key]);
		write16(o + 2, -1);
		write16(o + 6, -1);
		memcpy(o + 8, ng->vehicles[i].position, 12);
		writef(o + 0x14, ng->vehicles[i].yaw);
		o[0x24] = 0xFF;
		writef(o + 0x48, 1.0f);
		/* (its multiplayer spawn flags: every game type, placed by default) */
		write16(o + 0x5A, 0x3F3F);
	}
	/* the item collections: one item each, Halo 3's or the stand-in */
	for (i = 0; i < ng->key_count && !tags->b.failed; i++)
	{
		unsigned long root, permutations;

		if (ng->itmc[i] == NONE)
			continue;
		root = region_alloc(tags, 92);
		write32(region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * (itmc_first + ng->itmc[i]) + 20), tags->link + root);
		permutations = region_block(tags, root, 1, 84);
		if (tags->b.failed)
			break;
		writef(region_at(tags, permutations + 0x20), 1.0f);
		region_reference(tags, permutations + 0x24, ng->keys[i].group, netgame_key_id(tags, ng, i, instances, sandbox_first));
	}
}

/* ---------- private code: the Spartan's Halo 3 animation graph

The level's player is the kit's multiplayer cyborg (characters\cyborg_mp:
Halo CE's biped, whose bones Halo 3's Spartan has - h3_spartan.h - and whose
look the player's Halo 3 Spartan is drawn over, player_looks.c). Its graph
is made Halo 3's own (h3_animation.c: the map's masterchief jmad on the
cyborg's skeleton - names matched loosely, "bip01 l thigh" = "l_thigh" -)
and written as an antr tag of the level the biped points at.
HALO_H3_LEVEL_CE_ANIMATION=1 keeps Halo CE's graph. */

enum { SPARTAN_GRAPH_MAXIMUM_NODES = 64 };

/* the graph made from the kit's cyborg model (the pack as read, not yet
relinked) and the level's own map; NULL (why logged) if not */
H3_ALIGN static struct h2_graph *spartan_graph_make(struct build *build, unsigned char *kit)
{
	long count = 0, model, node_count, n;
	unsigned char *kit_instances = scene_pack_instances(kit, &count);
	unsigned long pack_link, nodes;
	unsigned char const *root;
	char names[SPARTAN_GRAPH_MAXIMUM_NODES][32];
	struct h2_animation_pose defaults[SPARTAN_GRAPH_MAXIMUM_NODES];
	short parents[SPARTAN_GRAPH_MAXIMUM_NODES];
	struct h2_graph *graph;
	char why[160];

	if (getenv("HALO_H3_LEVEL_CE_ANIMATION") || !kit_instances)
		return NULL;
	model = scene_pack_find(kit, 'mode', "characters\\cyborg\\cyborg");
	if (model == NONE)
	{
		platform_log("h3 level: the Spartan's graph: the kit has no cyborg model: Halo CE's graph stays");
		return NULL;
	}
	/* (the pack's addresses: its table's address, read from its header, is
	where its table lies) */
	pack_link = read32(kit) - (unsigned long)(kit_instances - kit);
	root = kit + (read32(kit_instances + XBOX_TAG_INSTANCE_SIZE * model + 20) - pack_link);
	node_count = (long)read32(root + 0xB8);
	nodes = read32(root + 0xBC) - pack_link;
	if (node_count < 1 || node_count > SPARTAN_GRAPH_MAXIMUM_NODES)
	{
		platform_log("h3 level: the Spartan's graph: the cyborg model has %ld nodes: Halo CE's graph stays", node_count);
		return NULL;
	}
	for (n = 0; n < node_count; n++)
	{
		unsigned char const *node = kit + nodes + 0x9C * n;
		int c;

		memcpy(names[n], node, 32);
		names[n][31] = 0;
		parents[n] = (short)read16(node + 0x24);
		for (c = 0; c < 3; c++)
			defaults[n].translation[c] = readf(node + 0x28 + 4 * c);
		for (c = 0; c < 4; c++)
			defaults[n].rotation[c] = readf(node + 0x34 + 4 * c);
		defaults[n].scale = 1.0f;
	}
	why[0] = 0;
	graph = h3_animation_graph_make_from(build->cache, "spartan", (char const (*)[32])names, defaults, parents, (short)node_count, why,
		sizeof(why));
	if (!graph)
		platform_log("h3 level: the Spartan's graph not made (%s): Halo CE's graph stays", why[0] ? why : "?");
	return graph;
}

/* (h2_graph_write) the level's tag data as the graph writer's host */
H3_ALIGN static unsigned long graph_host_alloc(void *context, unsigned long size)
{
	return region_alloc(context, size);
}

H3_ALIGN static unsigned char *graph_host_at(void *context, unsigned long offset)
{
	return region_at(context, offset);
}

H3_ALIGN static unsigned long graph_host_block(void *context, unsigned long field, long count, unsigned long element_size)
{
	return region_block(context, field, count, element_size);
}

H3_ALIGN static void graph_host_data(void *context, unsigned long field, void const *bytes, unsigned long size)
{
	region_data(context, field, bytes, size);
}

H3_ALIGN static boolean graph_host_failed(void *context)
{
	return ((struct region *)context)->b.failed;
}

/* the graph written as the level's antr tag index, the kit biped (its
tag index) given it; FALSE if it could not be */
H3_ALIGN static boolean spartan_graph_write(struct region *tags, unsigned long instances, struct h2_graph *graph, long index, long biped)
{
	struct h2_biped_host host;
	unsigned long root;

	memset(&host, 0, sizeof(host));
	host.context = tags;
	host.alloc = graph_host_alloc;
	host.at = graph_host_at;
	host.block = graph_host_block;
	host.data = graph_host_data;
	host.failed = graph_host_failed;
	host.link = tags->link;
	root = h2_graph_write(graph, &host);
	if (!root || tags->b.failed)
		return FALSE;
	write32(region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * index + 20), tags->link + root);
	if (biped != NONE)
	{
		unsigned long biped_root = read32(region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * biped + 20)) - tags->link;

		/* (object_definition.animation_graph) */
		region_reference(tags, biped_root + 0x38, 'antr', tag_id(index));
	}
	return !tags->b.failed;
}

/* (h3vita, HALO_H3_HEAP_LOG) the tag data's bytes by tag group - each tag's
the gap to the next tag's address, the last's to the data's end -, the
largest groups first: what fills the tag cache (the Vita's fixed one holds
22 MB; a level over it takes a large one, a block of user RAM of its own
there) */
struct tags_census_entry { unsigned long address, group; };
struct tags_census_group { unsigned long group, bytes; long count; };

H3_ALIGN static int tags_census_address_compare(void const *a, void const *b)
{
	unsigned long x = ((struct tags_census_entry const *)a)->address, y = ((struct tags_census_entry const *)b)->address;

	return x < y ? -1 : x > y ? 1 : 0;
}

H3_ALIGN static int tags_census_bytes_compare(void const *a, void const *b)
{
	unsigned long x = ((struct tags_census_group const *)a)->bytes, y = ((struct tags_census_group const *)b)->bytes;

	return x > y ? -1 : x < y ? 1 : 0;
}

H3_ALIGN static void tags_census_log(struct region *tags, unsigned long instances, long tag_count)
{
	enum { GROUPS = 96 };
	struct tags_census_entry *list = malloc((size_t)(tag_count + 1) * sizeof(*list));
	struct tags_census_group groups[GROUPS];
	char text[640];
	long n = 0, i, k, group_count = 0, at = 0;
	unsigned long total = 0;

	if (!list)
		return;
	for (i = 0; i < tag_count; i++)
	{
		unsigned char const *e = region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * i);
		unsigned long address = read32(e + 20);

		if (address < tags->link || address >= tags->link + tags->b.size)
			continue;
		list[n].address = address;
		list[n].group = read32(e);
		n++;
	}
	qsort(list, (size_t)n, sizeof(*list), tags_census_address_compare);
	for (i = 0; i < n; i++)
	{
		unsigned long next = i + 1 < n ? list[i + 1].address : tags->link + tags->b.size;
		unsigned long bytes = next - list[i].address;

		for (k = 0; k < group_count && groups[k].group != list[i].group; k++)
			;
		if (k == group_count)
		{
			if (group_count >= GROUPS)
				k = GROUPS - 1;
			else
			{
				groups[group_count].group = list[i].group;
				groups[group_count].bytes = 0;
				groups[group_count].count = 0;
				group_count++;
			}
		}
		groups[k].bytes += bytes;
		groups[k].count++;
		total += bytes;
	}
	free(list);
	qsort(groups, (size_t)group_count, sizeof(*groups), tags_census_bytes_compare);
	text[0] = 0;
	for (k = 0; k < group_count && k < 16 && at < (long)sizeof(text) - 40; k++)
	{
		unsigned long g = groups[k].group;

		at += snprintf(text + at, sizeof(text) - (size_t)at, " %c%c%c%c %lu KB (%ld)", (int)((g >> 24) & 255), (int)((g >> 16) & 255),
			(int)((g >> 8) & 255), (int)(g & 255), groups[k].bytes / 1024, groups[k].count);
	}
	platform_log("h3 level: tags by group (%lu KB in %ld tags):%s", total / 1024, n, text);
}

/* (h3_sandbox_write) the sandbox's bitmaps' pixels at the level's file's
end: their offset */
H3_ALIGN static unsigned long sandbox_pixels_put(void *context, void const *pixels, unsigned long size)
{
	struct stream *s = context;
	unsigned long at;

	stream_pad(s, 0x80);
	at = stream_offset(s);
	stream_put(s, pixels, size);
	return at;
}

#include "h3_level_parts.inc"

/* (level_make) the part's sky, grass, gear and the instanced geometry's
objects: its tags' data in w->pt, their instances in w->ti's table (both
the level's tags unless the level is made in parts: part_make) */
H3_ALIGN static boolean part_tags_write_a(struct part_writer const *wr)
{
	struct build *build = wr->build;
	struct tag_layout *L = wr->layout;
	unsigned long instances = wr->instances, header = wr->header, scenario_root = wr->scenario_root;
	long sky_index = wr->sky_index, dobc_first = wr->dobc_first, bitmap_first = wr->bitmap_first;
	long i;

	(void)header;
	(void)scenario_root;
	(void)sky_index;
	(void)dobc_first;

	/* the sky: its model, in the scenario's skies */
	if (sky_index != NONE)
	{
		unsigned long root = region_alloc(wr->pt, 0xD0);
		unsigned long skies = wr->parts ? 0 : region_block(wr->ti, scenario_root + 0x30, 1, 16);

		boolean sky_model = TRUE;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * sky_index + 20), wr->pt->link + root);
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
		/* (h3/pc-acc: the level's atmosphere as its outdoor fog,
		atmosphere_fog - HALO_H3_FOG=0 none, as before -; a sky Halo 3
		draws as the haze alone, no model: atmosphere_sky_hidden) */
		{
			float fog[6];

			if (!wr->pt->b.failed && atmosphere_fog(build, fog))
			{
				unsigned char *o = region_at(wr->pt, root);
				int c;

				/* (h3/light-1: the frame pass draws Halo 3's atmosphere a pixel,
				h3_frame.c - then no fog of this engine's on the level, and a
				sky with no model is the pass's inscatter) */
				if (!h3_frame_atmosphere_enabled())
				{
					for (c = 0; c < 3; c++)
						writef(o + 0x58 + 4 * c, fog[c]);
					writef(o + 0x6C, fog[3]);
					writef(o + 0x70, fog[4]);
					writef(o + 0x74, fog[5]);
				}
				if (fog[3] >= 0.99f && atmosphere_sky_hidden(build))
				{
					sky_model = FALSE;
					make_frame->sky_inscatter = TRUE;
					platform_log("h3 level: the sky drawn as its atmosphere's haze alone (its model's colours under it): no sky model");
				}
			}
		}
#endif
		region_reference(wr->pt, root, 'mode', sky_model ? tag_id(L->model_first + build->sky_model_index) : 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0x10, 'antr', 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0x98, 'fog ', 0xFFFFFFFFUL);
		if (!wr->pt->b.failed && !wr->parts)
			region_reference(wr->ti, skies, 'sky ', tag_id(sky_index));
	}

	/* the grass's detail object collections (screen facing, a type each:
	its sprite, HALO_H3_GRASS_SIZE over the texture's width its size_min and
	size_max (3: about knee high as drawn; under 2 the sprites are not drawn here), fading out from 6 to 10 units)
	and the scenario's palette of
	them, a layer each */
	if (build->grass_object_count && !wr->pt->b.failed)
	{
		unsigned long palette = wr->parts ? 0 : region_block(wr->ti, scenario_root + 0x3C0, build->grass_set_count, 0x30);
		float size = env_float("HALO_H3_GRASS_SIZE", 3.0f);

		for (i = 0; i < build->grass_set_count && !wr->pt->b.failed; i++)
		{
			unsigned long root = region_alloc(wr->pt, 0x80);
			unsigned long types;
			struct bitmap const *b = &build->bitmaps[build->grass_sets[i].bitmap];
			unsigned char *o;

			if (!wr->parts)
				region_reference(wr->ti, palette + 0x30 * i, 'dobc', tag_id(dobc_first + i));
			write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * (dobc_first + i) + 20), wr->pt->link + root);
			region_reference(wr->pt, root + 0x34, 'bitm', tag_id(bitmap_first + build->grass_sets[i].bitmap));
			/* (lifted HALO_H3_GRASS_LIFT - none by default - should a sprite be drawn about
			its point, a decorator's is at its foot) */
			writef(region_at(wr->pt, root + 0x04), env_float("HALO_H3_GRASS_LIFT", 0.0f));
			types = region_block(wr->pt, root + 0x44, 1, 0x60);
			if (wr->pt->b.failed)
				break;
			o = region_at(wr->pt, types);
			snprintf((char *)o, 32, "%s", build->grass_sets[i].name);
			o[0x20] = 0;
			o[0x23] = 1;
			writef(o + 0x24, 1.0f);
			writef(o + 0x30, env_float("HALO_H3_GRASS_NEAR", 6.0f));
			writef(o + 0x34, env_float("HALO_H3_GRASS_FAR", 10.0f));
			writef(o + 0x38, size / (b->width ? b->width : 256));
			writef(o + 0x3C, size / (b->width ? b->width : 256));
		}
	}

	/* the gear: its machine (this engine's gear - machine type 2 - turns
	its device position on, a turn its animation's loop) and animation
	graph (one node, one overlay animation of 64 frames turning a whole
	turn about its axis: its device position animation) */
	if (L->gear_object != NONE)
	{
		enum { GEAR_FRAMES = 64 };
		unsigned long root = region_alloc(wr->pt, 0x324);
		unsigned long graph = region_alloc(wr->pt, 0x80);
		unsigned long devices, nodes, animations, indices;
		unsigned char frames[8 * GEAR_FRAMES], defaults[16];
		float radius = build->models[build->gear.model_index].radius;
		static unsigned long const device_nulls[] = { 0x28, 0x38, 0x70, 0x80, 0x90, 0xA0, 0x1A0, 0x1B0, 0x1C0, 0x1D0,
			0x1E0, 0x1F0, 0x20C };
		static unsigned long const ones[] = { 0x180, 0x184, 0x188, 0x18C, 0x190, 0x194, 0x274, 0x278, 0x27C, 0x284 };
		float tick_velocity = build->gear.velocity / 30.0f;
		int k;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * L->gear_object + 20), wr->pt->link + root);
		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * L->gear_graph + 20), wr->pt->link + graph);
		for (k = 0; k < (int)(sizeof(device_nulls) / sizeof(device_nulls[0])); k++)
			region_reference(wr->pt, root + device_nulls[k], 0, 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0x28, 'mode', tag_id(L->model_first + build->gear.model_index));
		region_reference(wr->pt, root + 0x38, 'antr', tag_id(L->gear_graph));
		write16(region_at(wr->pt, root), 7);
		writef(region_at(wr->pt, root + 4), radius + 0.5f);
		writef(region_at(wr->pt, root + 0x20), 1.0f);
		writef(region_at(wr->pt, root + 0x104), radius + 0.5f);
		write16(region_at(wr->pt, root + 0x13C), -1);
		write16(region_at(wr->pt, root + 0x13E), -1);
		for (k = 0; k < (int)(sizeof(ones) / sizeof(ones[0])); k++)
			writef(region_at(wr->pt, root + ones[k]), 1.0f);
		write32(region_at(wr->pt, root + 0x17C), 1);   /* its position loops */
		writef(region_at(wr->pt, root + 0x280), tick_velocity);
		writef(region_at(wr->pt, root + 0x288), tick_velocity);
		write16(region_at(wr->pt, root + 0x290), 2);   /* gear */
		write16(region_at(wr->pt, root + 0x2EA), -1);

		/* the graph */
		devices = region_block(wr->pt, graph + 0x30, 1, 0x60);
		nodes = region_block(wr->pt, graph + 0x68, 1, 0x40);
		animations = region_block(wr->pt, graph + 0x74, 1, 0xB4);
		if (wr->pt->b.failed)
		{
			build_fail(build, "out of memory");
			return FALSE;
		}
		indices = region_block(wr->pt, devices + 0x54, 2, 2);
		write16(region_at(wr->pt, indices), 0);
		write16(region_at(wr->pt, indices + 2), -1);
		memcpy(region_at(wr->pt, nodes), "frame", 6);
		write16(region_at(wr->pt, nodes + 0x20), -1);
		write16(region_at(wr->pt, nodes + 0x22), -1);
		write16(region_at(wr->pt, nodes + 0x24), -1);
		for (k = 0; k < GEAR_FRAMES; k++)
		{
			float half = 3.14159265f * (float)k / (float)GEAR_FRAMES;
			float q[4];
			int c;

			for (c = 0; c < 3; c++)
				q[c] = build->gear.axis[c] * sinf(half);
			q[3] = cosf(half);
			for (c = 0; c < 4; c++)
				write16(frames + 8 * k + 2 * c, (long)floorf(q[c] * 32767.0f + 0.5f));
		}
		memset(defaults, 0, sizeof(defaults));
		writef(defaults + 12, 1.0f);
		{
			unsigned char *o = region_at(wr->pt, animations);

			memcpy(o, "device position", 16);
			write16(o + 0x20, 1);              /* overlay */
			write16(o + 0x22, GEAR_FRAMES);
			write16(o + 0x24, 8);
			write16(o + 0x2C, 1);
			writef(o + 0x30, 1.0f);
			write16(o + 0x38, -1);
			write16(o + 0x3C, -1);
			o[0x40] = o[0x41] = 0xFF;
			writef(o + 0x44, 1.0f);
			write32(o + 0x6C, 1);              /* its node's rotation */
		}
		region_data(wr->pt, animations + 0x8C, defaults, sizeof(defaults));
		region_data(wr->pt, animations + 0xA0, frames, sizeof(frames));
	}

	/* the instanced geometry's objects */
	objects_write(build, wr->ti, wr->pt, instances, header, scenario_root, L, wr->parts ? OBJECTS_PART : OBJECTS_ALL, wr->placed);
	if (build->result->why[0])
		return FALSE;
	return !wr->pt->b.failed && !build->result->why[0];
}

/* (level_make) the part's models' shaders, shaders, bitmaps and its
lightmap's bitmap tag (as part_tags_write_a) */
H3_ALIGN static boolean part_tags_write_b(struct part_writer const *wr)
{
	struct build *build = wr->build;
	struct tag_layout *L = wr->layout;
	unsigned long instances = wr->instances;
	long soso_count = wr->soso_count, shader_first = wr->shader_first, bitmap_first = wr->bitmap_first;
	long lightmap_index = wr->lightmap_index;
	unsigned long lightmap_file_offset = wr->lightmap_file_offset;
	short const *soso_shader = wr->soso_shader;
	long i;


	/* the models' shaders (shader_model: the environment shader's base and
	detail maps; alpha tested as it was) */
	for (i = 0; i < soso_count && !wr->pt->b.failed; i++)
	{
		struct shader const *sh = &build->shaders[soso_shader[i]];
		unsigned long root = region_alloc(wr->pt, 0x1B8);
		unsigned char *o;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * (L->soso_first + i) + 20), wr->pt->link + root);
		region_reference(wr->pt, root + 0xA4, 'bitm', sh->bitmap != NONE ? tag_id(bitmap_first + sh->bitmap) : 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0xBC, 'bitm', 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0xDC, 'bitm', sh->detail != NONE ? tag_id(bitmap_first + sh->detail) : 0xFFFFFFFFUL);
		region_reference(wr->pt, root + 0x164, 'bitm', 0xFFFFFFFFUL);
		o = region_at(wr->pt, root);
		write16(o + 0x22, 7);
		write16(o + 0x24, 4);
		write16(o + 0x28, sh->alpha_tested ? 0 : 1 << 2);
		writef(o + 0x74, 1.0f);
		writef(o + 0x9C, 1.0f);
		writef(o + 0xA0, 1.0f);
		write16(o + 0xD4, 0);
		writef(o + 0xD8, sh->detail != NONE && sh->detail_scale > 0.0f ? sh->detail_scale : 1.0f);
		writef(o + 0xEC, 1.0f);
		/* (a main menu lobby character's armour: its lobby's light as a reflection - shader_model's
		perpendicular and parallel brightness, tint and cube, 0x144..0x164 -: seen face on
		HALO_H3_MENU_SPECULAR_FACE of the cube (0.15), edge on HALO_H3_MENU_SPECULAR_EDGE (1) -
		STAND-INS for the material's fresnel) */
		if (sh->character_light && sh->reflection != NONE)
		{
			float face_on = env_float("HALO_H3_MENU_SPECULAR_FACE", 0.15f), edge_on = env_float("HALO_H3_MENU_SPECULAR_EDGE", 1.0f);
			int k;

			region_reference(wr->pt, root + 0x164, 'bitm', tag_id(bitmap_first + sh->reflection));
			o = region_at(wr->pt, root);
			writef(o + 0x144, face_on);
			writef(o + 0x154, edge_on);
			for (k = 0; k < 3; k++)
			{
				writef(o + 0x148 + 4 * k, 1.0f);
				writef(o + 0x158 + 4 * k, 1.0f);
			}
			/* (lit per pixel, h3_menu_characters.c's pass: the bump map in the detail map's slot
			at its own scale, the change colour map in the multipurpose map's, the material's
			values the reflection's tint and brightness, the same seen face on and edge on - the
			vertex program hands them to the pass as they are) */
			if (sh->pixel_lit)
			{
				if (sh->bump != NONE)
				{
					region_reference(wr->pt, root + 0xDC, 'bitm', tag_id(bitmap_first + sh->bump));
					o = region_at(wr->pt, root);
					writef(o + 0xD8, sh->bump_scale[0] > 0.0f ? sh->bump_scale[0] : 1.0f);
					writef(o + 0xEC, sh->bump_scale[0] > 0.0f && sh->bump_scale[1] > 0.0f ? sh->bump_scale[1] / sh->bump_scale[0] : 1.0f);
				}
				else
					region_reference(wr->pt, root + 0xDC, 'bitm', 0xFFFFFFFFUL);
				if (sh->change_map != NONE)
					region_reference(wr->pt, root + 0xBC, 'bitm', tag_id(bitmap_first + sh->change_map));
				o = region_at(wr->pt, root);
				/* (three values a channel: the first in 64 steps, the second in 64 steps of the step, the third
				in that step's fraction - specular coefficient (of 2) | fresnel red | specular tint red,
				roughness | fresnel green | tint green, flags | fresnel blue | tint blue, environment share
				(of 2) | albedo blend | diffuse coefficient (of 2)) */
				{
					float packed[4];
					int c;

#define THREE(first, second, third) (((first) + (floorf(PIN((second), 0.0f, 1.0f) * 63.0f + 0.5f) + 0.1f + 0.8f * PIN((third), 0.0f, 1.0f)) / 64.0f) / 64.0f)
					packed[0] = THREE(floorf(PIN(sh->pixel_values[0] * 0.5f, 0.0f, 1.0f) * 62.0f + 0.5f), sh->pixel_values[4], sh->pixel_values[8]);
					packed[1] = THREE(floorf(PIN(sh->pixel_values[1], 0.0f, 1.0f) * 62.0f + 0.5f), sh->pixel_values[5], sh->pixel_values[9]);
					packed[2] = THREE(sh->pixel_values[2], sh->pixel_values[6], sh->pixel_values[10]);
					packed[3] = THREE(floorf(PIN(sh->pixel_values[3] * 0.5f, 0.0f, 1.0f) * 62.0f + 0.5f), sh->pixel_values[7], sh->pixel_values[11] * 0.5f);
#undef THREE
					writef(o + 0x144, packed[3]);
					writef(o + 0x154, packed[3]);
					for (c = 0; c < 3; c++)
					{
						writef(o + 0x148 + 4 * c, packed[c]);
						writef(o + 0x158 + 4 * c, packed[c]);
					}
				}
				if (sh->pixel_decal)
					write16(o + 0x28, (1 << 2) | (1 << 3));
			}
		}
	}

	/* shaders and bitmaps */
	for (i = 0; i < build->shader_count && !wr->pt->b.failed; i++)
	{
		struct shader const *s = &build->shaders[i];
		unsigned long root = region_alloc(wr->pt, s->group == 'schi' ? 108 : s->group == 'swat' ? 0x140 : 836);
		unsigned long bitmap = s->bitmap != NONE && !getenv("HALO_H3_NO_BASE_MAPS") ? tag_id(bitmap_first + s->bitmap) : 0xFFFFFFFFUL;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * (shader_first + i) + 20), wr->pt->link + root);
		if (s->group == 'swat')
		{
			water_shader_write(wr->pt, root, tag_id(bitmap_first + s->ripple), tag_id(bitmap_first + s->reflection),
				s->h3_water && s->bitmap != NONE ? tag_id(bitmap_first + s->bitmap) : 0xFFFFFFFFUL);
			/* (Halo 3's water: its tags' places, the level's exposure and
			its maps' coordinates' fit - least squares of the water
			vertices' own, used when it holds to a hundredth of the map) */
			if (s->h3_water)
			{
				struct h3_level_water *w = &h3_waters[s->h3_water - 1];
				double const *f = h3_water_fit;
				double det = f[0] * (f[3] * f[5] - f[4] * f[4]) - f[1] * (f[1] * f[5] - f[4] * f[2]) + f[2] * (f[1] * f[4] - f[3] * f[2]);
				int k;

				w->shader_tag = shader_first + i;
				w->foam_tag = w->foam_tag != NONE ? (long)tag_id(bitmap_first + w->foam_tag) : NONE;
				w->shape_tag = w->shape_tag != NONE ? (long)tag_id(bitmap_first + w->shape_tag) : NONE;
				/* (this engine's water's flags: Halo 3's pass, bit 9; which water, bits 12 to 14) */
				write16(region_at(wr->pt, root + 0x28), (1 << 2) | (1 << 9) | ((s->h3_water - 1) << 12));
				w->exposure = build->exposure > 0.0f ? build->exposure : 1.0f;
				/* (the lightmap's light on the water: water_shading.fx reads
				the lightprobe's first coefficient at each pixel, saturated;
				here its mean over the water's vertices) */
				{
					double sum[3] = { 0.0, 0.0, 0.0 };
					long n, got = 0;

					for (n = 0; n < h3_water_light_count; n++)
					{
						float sh[4][3], intensity[3];

						if (lightprobe_sample(build, h3_water_light_at[n][0], h3_water_light_at[n][1], sh, intensity))
						{
							for (k = 0; k < 3; k++)
								sum[k] += sh[0][k] < 0.0f ? 0.0f : sh[0][k] > 1.0f ? 1.0f : sh[0][k];
							got++;
						}
					}
					for (k = 0; k < 3; k++)
						w->light[k] = got ? (float)(sum[k] / got) : 1.0f;
					platform_log("h3 level: water: the lightmap's light on it %.3f %.3f %.3f (%ld vertices); shadow mark %.2f", w->light[0],
						w->light[1], w->light[2], got, w->shadow_intensity_mark);
				}
				w->base_map_fitted = FALSE;
				if (f[5] >= 9.0 && fabs(det) > 1e-9)
				{
					double error = 0.0;

					for (k = 0; k < 2; k++)
					{
						double const *r = f + 6 + 3 * k;
						double a = (r[0] * (f[3] * f[5] - f[4] * f[4]) - f[1] * (r[1] * f[5] - f[4] * r[2]) + f[2] * (r[1] * f[4] - f[3] * r[2])) / det;
						double b = (f[0] * (r[1] * f[5] - r[2] * f[4]) - r[0] * (f[1] * f[5] - f[4] * f[2]) + f[2] * (f[1] * r[2] - r[1] * f[2])) / det;
						double c = (f[0] * (f[3] * r[2] - f[4] * r[1]) - f[1] * (f[1] * r[2] - f[2] * r[1]) + r[0] * (f[1] * f[4] - f[3] * f[2])) / det;

						w->base_map[3 * k] = (float)a;
						w->base_map[3 * k + 1] = (float)b;
						w->base_map[3 * k + 2] = (float)c;
						/* (the squared error summed: uu - a ux - b uy - c u) */
						error += f[12 + k] - a * r[0] - b * r[1] - c * r[2];
					}
					error = sqrt(fabs(error) / (2.0 * f[5]));
					w->base_map_fitted = error < 0.01;
					platform_log("h3 level: water: its maps' coordinates u = %.5f x + %.5f y + %.4f, v = %.5f x + %.5f y + %.4f (%.0f water corners, error %.4f: %s)",
						w->base_map[0], w->base_map[1], w->base_map[2], w->base_map[3], w->base_map[4], w->base_map[5], f[5], error,
						w->base_map_fitted ? "used" : "not used - the colour texture's and the shape map's middle read");
				}
				else
					platform_log("h3 level: water: no water corners to fit its maps' coordinates (%.0f)", f[5]);
			}
			continue;
		}
		if (s->group == 'schi')
		{
			transparent_shader_write(wr->pt, root, bitmap, s->blend, s->water, s->water ? s->base_scale[0] : 1.0f, s->slide_period,
				s->detail != NONE && (s->detail_added || s->detail_slide[0] != 0.0f || s->detail_slide[1] != 0.0f) ? tag_id(bitmap_first + s->detail) : 0xFFFFFFFFUL,
				s->detail_scale, s->detail_slide, s->detail_added);
			/* (alpha tested, shader_transparent_chicago's flag 0: the main menu's decorators) */
			if (s->alpha_tested && !wr->pt->b.failed)
				write16(region_at(wr->pt, root + 0x28), (s->blend & 0x100 ? 1 << 2 : 0) | 1);
			continue;
		}
		shader_write(wr->pt, root, bitmap, s->detail != NONE ? tag_id(bitmap_first + s->detail) : 0xFFFFFFFFUL, s->detail_scale,
			s->detail2 != NONE ? tag_id(bitmap_first + s->detail2) : 0xFFFFFFFFUL, s->detail2_scale);
		/* (round 14: two_detail's second detail as the micro detail - senv 0xF4 its function, 0
		biased multiply; 0xF8 its scale; 0xFC the map) */
		if (s->micro_plus_one > 0 && !wr->pt->b.failed)
		{
			write16(region_at(wr->pt, root + 0xF4), (short)env_float("HALO_H3_TWO_DETAIL_FUNCTION", 0.0f));
			writef(region_at(wr->pt, root + 0xF8), s->micro_scale > 0.0f ? s->micro_scale : 1.0f);
			region_reference(wr->pt, root + 0xFC, 'bitm', tag_id(bitmap_first + s->micro_plus_one - 1));
		}
		/* (h3/glow: its self-illumination - shader_environment's at 0x180:
		primary on/off colours 0x19C/0x1A8, secondary 0x1D8/0x1E4, the map's
		scale 0x250 and the map 0x254; the animations' functions 0, one) */
		if (s->has_illum && !wr->pt->b.failed)
		{
			unsigned char *o = region_at(wr->pt, root);
			int c;

			for (c = 0; c < 3; c++)
			{
				writef(o + 0x19C + 4 * c, s->illum_colours[0][c]);
				writef(o + 0x1A8 + 4 * c, s->illum_colours[0][c]);
				writef(o + 0x1D8 + 4 * c, s->illum_colours[1][c]);
				writef(o + 0x1E4 + 4 * c, s->illum_colours[1][c]);
			}
			writef(o + 0x250, s->illum_scale > 0.0f ? s->illum_scale : 1.0f);
			region_reference(wr->pt, root + 0x254, 'bitm', tag_id(bitmap_first + s->illum));
		}
		/* (Halo 3's material on it: its bump map, and the Halo 2 extension -
		the lightmap's relief by Halo 3's dominant light, the detail's own
		v scale, its cook-torrance highlight: h2_materials.h) */
		if (!wr->pt->b.failed && (s->bump != NONE || s->detail_aspect != 1.0f || s->specular_color) && !s->water && !s->dome &&
			!getenv("HALO_H3_NO_EXTENSION"))
		{
			struct h2_material material;

			memset(&material, 0, sizeof(material));
			material.known = TRUE;
			material.blended = s->blended;
			material.bump_scale[0] = s->bump_scale[0];
			material.bump_scale[1] = s->bump_scale[1];
			material.detail_scale[0] = material.secondary_scale[0] = 1.0f;
			material.detail_scale[1] = s->blended ? 1.0f : s->detail_aspect;
			material.secondary_scale[1] = s->blended ? s->detail_aspect : 1.0f;
			material.specular_color = s->specular_color;
			material.specular_glancing_color = s->specular_color;
			material.lightmap_type = s->specular_color ? s->lightmap_type : _h2_lightmap_type_none;
			material.shader_lightmap_type = -1;
			/* (1.2.0's own lightmap specular brightness: not read - Halo 3's
			highlight as before the merge) */
			material.lightmap_specular_brightness = -1.0f;
			material.shader_specular_type = -1;
			if (s->bump != NONE)
				region_reference(wr->pt, root + 0x128, 'bitm', tag_id(bitmap_first + s->bump));
			if (!wr->pt->b.failed)
			{
				unsigned char *extension = region_at(wr->pt, root) + H2_MATERIAL_EXTENSION_OFFSET;

				h2_material_shader_write(region_at(wr->pt, root), &material, s->bump != NONE);
				/* (no bump map: no relief - the pass would read none) */
				if (s->bump == NONE)
					extension[6] &= (unsigned char)~_h2_material_relative_bump_bit;
				extension[7] |= (unsigned char)(_h2_material_relief_once_bit >> 8);
			}
		}
		if (s->scrolled)
		{
			write16(region_at(wr->pt, root + 0x150), 6);
			writef(region_at(wr->pt, root + 0x154), env_float("HALO_H3_WATER_U_PERIOD", 40.0f));
			write16(region_at(wr->pt, root + 0x15C), 6);
			writef(region_at(wr->pt, root + 0x160), env_float("HALO_H3_WATER_V_PERIOD", 55.0f));
		}
		if (s->alpha_tested)
			write16(region_at(wr->pt, root + 0x28), 1);
		if (s->blended)
			write16(region_at(wr->pt, root + 0x2A), 1);
	}
	for (i = 0; i < build->bitmap_count && !wr->pt->b.failed; i++)
	{
		struct bitmap *b = &build->bitmaps[i];
		unsigned long root = region_alloc(wr->pt, 108);
		unsigned short flags = b->format >= 14 && b->format <= 16 ? 0x83 : b->format == 17 ? 0x8D : 0x89;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * (bitmap_first + i) + 20), wr->pt->link + root);
		if (b->native && make_part.active && b->native_record >= 0 && b->native_record < make_part.record_count)
			make_part.records[b->native_record].tag_datum = tag_id(bitmap_first + i);
		else if (b->native && b->native_record >= 0 && b->native_record < native.count)
			native.records[b->native_record].tag_datum = tag_id(bitmap_first + i);
		/* (a bump map: a vector map, P8 bump palettized) */
		bitmap_write(wr->pt, root, tag_id(bitmap_first + i), b->width, b->height, b->format, flags,
			b->mipmaps, b->file_offset, b->file_size, b->format == 17 ? 5 : 0, b->type);
		/* (a detail object collection's: its sequence one sprite, all of
		it, its registration point its bottom's middle) */
		if (b->sprite && !wr->pt->b.failed)
		{
			unsigned long sequence = read32(region_at(wr->pt, root + 0x54 + 4)) - wr->pt->link;
			unsigned long sprites = region_block(wr->pt, sequence + 0x34, 1, 0x20);

			if (!wr->pt->b.failed)
			{
				unsigned char *o = region_at(wr->pt, sprites);

				write16(o, 0);
				writef(o + 0x08, 0.0f);
				writef(o + 0x0C, 1.0f);
				writef(o + 0x10, 0.0f);
				writef(o + 0x14, 1.0f);
				writef(o + 0x18, 0.5f);
				writef(o + 0x1C, 1.0f);
			}
		}
	}
	{
		unsigned long root = region_alloc(wr->pt, 108);
		unsigned long sequences, data;
		short a;

		write32(region_at(wr->ti, instances + XBOX_TAG_INSTANCE_SIZE * lightmap_index + 20), wr->pt->link + root);
		write16(region_at(wr->pt, root + 0x04), 4);
		sequences = region_block(wr->pt, root + 0x54, build->atlas_count, 64);
		data = region_block(wr->pt, root + 0x60, build->atlas_count, 48);
		for (a = 0; a < build->atlas_count && !wr->pt->b.failed; a++)
		{
			unsigned char *o;

			write16(region_at(wr->pt, sequences + 64 * a + 0x20), a);
			write16(region_at(wr->pt, sequences + 64 * a + 0x22), 1);
			o = region_at(wr->pt, data + 48 * a);
			write32(o, 'bitm');
			write16(o + 4, LIGHTMAP_ATLAS);
			write16(o + 6, LIGHTMAP_ATLAS);
			write16(o + 8, 1);
			write16(o + 0xC, 6);
			write16(o + 0xE, 0x89);
			write16(o + 0x10, LIGHTMAP_ATLAS / 2);
			write16(o + 0x12, LIGHTMAP_ATLAS / 2);
			write32(o + 0x18, lightmap_file_offset + (unsigned long)a * LIGHTMAP_ATLAS * LIGHTMAP_ATLAS * 2);
			write32(o + 0x1C, LIGHTMAP_ATLAS * LIGHTMAP_ATLAS * 2);
			write32(o + 0x20, tag_id(lightmap_index));
			write32(o + 0x24, 0xFFFFFFFFUL);
		}
	}
	return !wr->pt->b.failed;
}

/* the level maps_directory/name.map made: its tags into the tag cache at
tags_base (room bytes, linked where they lie), the virtual file's ranges
(the direct state's: nothing reads them until it is made), the header's
fields into header */
/* (multiplayer round 12, Halo 3 Forge) the map's Map Variant palettes
(h3_forge.h: scnr 0x1E0.. MCC, 0x1C each) and Sandbox Budget (0x14) kept
with the made tag each entry became: a weapon or vehicle the sandbox's, a
scenery, teleporter or equipment kind its object slot's
("h3\\instances\\object <slot>"). Not a multiplayer map's: none */
H3_ALIGN static void forge_palette_made(struct build *build, struct h3_sandbox const *sandbox)
{
	static unsigned long const palettes[NUMBER_OF_H3_FORGE_PALETTES] = { 0x1E0, 0x1EC, 0x1F8, 0x204, 0x210 };
	struct h3_cache *cache = build->cache;
	short f;

	if (h3_cache_read16(cache, build->scenario) != 1)
	{
		h3_forge_clear();
		return;
	}
	h3_forge_begin(h3_cache_name(cache), h3_cache_readf(cache, build->scenario + H3_SCNR(0x14)));
	for (f = 0; f < NUMBER_OF_H3_FORGE_PALETTES; f++)
	{
		long count, i;
		unsigned long palette;

		if (!h3_cache_block(cache, build->scenario + H3_SCNR(palettes[f]), 0x1C, &count, &palette))
			continue;
		for (i = 0; i < count && i < 128; i++)
		{
			unsigned long e = palette + 0x1C * (unsigned long)i;
			long object = h3_cache_reference(cache, e);
			char const *path = object != NONE ? h3_cache_tag_name(cache, object) : NULL;
			char const *display = h3_cache_string(cache, h3_cache_read32(cache, e + 0x10));
			struct h3_forge_entry entry;
			int k;
			boolean upper = TRUE;

			if (!path || !path[0])
				continue;
			memset(&entry, 0, sizeof(entry));
			entry.palette = f;
			snprintf(entry.path, sizeof(entry.path), "%s", path);
			snprintf(entry.display, sizeof(entry.display), "%s", display && display[0] ? display : tag_short_name(path));
			for (k = 0; entry.display[k]; k++)
			{
				if (entry.display[k] == '_')
					entry.display[k] = ' ';
				if (upper && entry.display[k] >= 'a' && entry.display[k] <= 'z')
					entry.display[k] = (char)(entry.display[k] - 'a' + 'A');
				upper = entry.display[k] == ' ';
			}
			entry.display_id = h3_cache_read32(cache, e + 0x10);
			entry.maximum = (long)h3_cache_read32(cache, e + 0x14);
			entry.price = h3_cache_readf(cache, e + 0x18);
			/* (the grenades: a spike or firebomb grenade the sandbox's own
			equipment, a frag or plasma grenade the kit's, which carries
			Halo 3's) */
			if (f == H3_FORGE_EQUIPMENT && (sandbox && h3_sandbox_grenade(sandbox, path) != NONE))
				h3_sandbox_tag_name(sandbox, h3_sandbox_grenade(sandbox, path), &entry.made_group, entry.made_name, sizeof(entry.made_name));
			else if (f == H3_FORGE_EQUIPMENT && h3_stand_in(path) != NONE && (strstr(path, "\\grenade\\") || strstr(path, "\\powerups\\")))
			{
				/* (round 14: the red and blue powerups too - the kit's overshield and
				camouflage, as the netgame's placements make them; the yellow, a game type's
				own, has no stand-in) */
				entry.made_group = 'eqip';
				snprintf(entry.made_name, sizeof(entry.made_name), "%s", h3_stand_ins[h3_stand_in(path)].ce);
			}
			else if (sandbox && (f == H3_FORGE_WEAPONS || f == H3_FORGE_VEHICLES))
			{
				long made = f == H3_FORGE_WEAPONS ? h3_sandbox_weapon(sandbox, path) : h3_sandbox_vehicle(sandbox, path);

				/* (round 14: the weapons palette's Machinegun Turret - the turret Halo 3's Forge
				places - is the mounted turret the vehicles made of the same object) */
				if (made == NONE && f == H3_FORGE_WEAPONS)
					made = h3_sandbox_vehicle(sandbox, path);
				if (made != NONE)
					h3_sandbox_tag_name(sandbox, made, &entry.made_group, entry.made_name, sizeof(entry.made_name));
			}
			else
			{
				long p, k2, slot = NONE;

				for (p = 0; p < build->prop_count && slot == NONE; p++)
				{
					if (build->props[p].object_tag != object || build->props[p].equipment_role)
						continue;
					for (k2 = 0; k2 < build->key_count; k2++)
					{
						if (build->keys[k2].prop == p && build->keys[k2].slot != NONE &&
							(slot == NONE || build->keys[k2].scale == scale_key(1.0f)))
						{
							slot = build->keys[k2].slot;
						}
					}
				}
				if (slot != NONE)
				{
					entry.made_group = slot_group(slot);
					snprintf(entry.made_name, sizeof(entry.made_name), "h3\\instances\\object %ld", slot);
				}
			}
			h3_forge_add(&entry);
		}
	}
	h3_forge_end();
}

H3_ALIGN static boolean level_make(
	char const *maps_directory,
	char const *name,
	unsigned char *tags_base,
	unsigned long room,
	unsigned char *header,
	struct h3_level_build_result *result)
{
	struct build *build = calloc(1, sizeof(*build));
	unsigned long long started = vita_host_time_us();
	struct scene_pack_info kit_info;
	FILE *kit_file = NULL;
	unsigned char *kit = NULL;
	long kit_count = 0;
	struct stream *stream = NULL;
	struct region tags = { { 0 }, 0 };
	struct region bsp = { { 0 }, 0 };
	/* (a level made in parts: the part's own tags, after its BSP) */
	struct region ptags = { { 0 }, 0 };
	boolean parts_mode = FALSE;
	long part_end = 0, part_made_count = 0;
	struct part_writer writer;
	struct part_placements part_placed = { NULL, 0, 0 };
	/* (another structure BSP's part made for a level made in parts, in play: make_part) */
	boolean part_only = FALSE;
	unsigned char *scratch = NULL;
	struct netgame *ng = NULL;
	struct h3_sandbox *sandbox = NULL;
	struct h2_graph *spartan_graph = NULL;
	long itmc_first = NONE, sandbox_first = NONE, spartan_graph_index = NONE, cyborg_mp = NONE;
	unsigned long kit_data_offset, bsp_file_offset, instances_offset = 0;
	long h3_first, scenario_index, sbsp_index, lightmap_index, shader_first, bitmap_first, tag_count;
	long collision_first, collision_count = 0;
	struct tag_layout layout;
	long sky_index = NONE, dobc_first = NONE;
	short *soso_shader = NULL;
	long soso_count = 0;
	unsigned long lightmap_file_offset;
	unsigned long scenario_root, sbsp_instance;
	boolean ok = FALSE;
	long i;
	char why[H3_CACHE_WHY_SIZE];

	unsigned long long phase = started;

	memset(result, 0, sizeof(*result));
	memset(&layout, 0, sizeof(layout));
	memset(&writer, 0, sizeof(writer));
	memset(&make_times, 0, sizeof(make_times));
	part_only = make_part.active;
	make_frame = part_only ? &make_part.part->frame : h3_frame_level();
	if (!part_only)
		parts_clear();
	heap_base = heap_peak = heap_in_use();
	if (!build)
		return FALSE;
	/* (the tags made where they lie: the tag cache, linked at its address) */
	tags.b.data = tags_base;
	tags.b.capacity = room;
	tags.b.fixed = TRUE;
	tags.link = (unsigned long)tags_base;
	if (make_part.active)
	{
		/* (its table's instances and buffers written to a copy of the level's
		tag region - zeros but where they lie - at the level's link) */
		scratch = calloc(1, parts.global_size ? parts.global_size : 1);
		if (!scratch)
			return FALSE;
		tags.b.data = scratch;
		tags.b.capacity = tags.b.size = parts.global_size;
		tags.link = parts.tags_link;
		memcpy(scratch + parts.instances + (size_t)parts.tag_base * XBOX_TAG_INSTANCE_SIZE, parts.placeholders,
			(size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
		{
			long n;

			for (n = parts.table_base; n < parts.table_base + parts.table_room; n++)
			{
				write32(scratch + parts.vertex_table + 12 * n + 4, parts.tags_link + parts.empty_name);
				write32(scratch + parts.index_table + 12 * n + 4, parts.tags_link + parts.empty_name);
			}
		}
	}
	build->result = result;
	build->lightprobe.atlas = NONE;
	h3_water_count = 0;
	memset(h3_water_fit, 0, sizeof(h3_water_fit));
	h3_water_light_count = 0;
	build->cache = h3_cache_open(maps_directory, name, why, sizeof(why));
	if (!build->cache)
	{
		build_fail(build, why);
		goto done;
	}
	h3_lightprobe_size = H3_LIGHTPROBE_SIZE_STANDARD;
	h3_lightprobe_small_side = 0;
	h3_odst = FALSE;
	h3_x360 = h3_cache_is_x360(build->cache);
	build->menu_level = h3_cache_find_tag(build->cache, 'scnr', "levels\\ui\\mainmenu\\mainmenu") != NONE;
	/* (round 8: the Xbox 360's DXN bump maps are UNSIGNED - flat is 128 128; read signed, as MCC's
	are, the main menu's armour's bump map came out noise (its flat texels -1 -1). Decoded unsigned
	on the 360's main menu, where it was seen; HALO_H3_DXN_UNSIGNED=1 on every 360 level, =0 never -
	the 360's other levels' bump maps are very likely wrong the same way, not looked at here) */
	dxn_unsigned = h3_x360 && (getenv("HALO_H3_DXN_UNSIGNED") ? atoi(getenv("HALO_H3_DXN_UNSIGNED")) != 0 : build->menu_level);
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	h3_odst = (h3_cache_find_tag(build->cache, 'achi', NULL) != NONE || h3_cache_find_tag(build->cache, 'aigl', NULL) != NONE) &&
		!(getenv("HALO_H3_ODST") && !atoi(getenv("HALO_H3_ODST")));
	if (h3_odst)
		platform_log("h3 level: %s is a Halo 3: ODST map: read by ODST's layouts", name);
#endif
	{
		long sbsp = h3_cache_find_tag(build->cache, 'sbsp', NULL);
		long lbsp = h3_cache_find_tag(build->cache, 'Lbsp', NULL);
		long scenario = h3_cache_find_tag(build->cache, 'scnr', NULL);
		struct h3_cache_tag t;

		if (sbsp == NONE || lbsp == NONE || scenario == NONE)
		{
			build_fail(build, "it has no structure BSP, lightmap or scenario");
			goto done;
		}
		h3_cache_tag_get(build->cache, scenario, &t);
		build->scenario = t.address;
		/* (its water volumes: made the level's with it, below) */
		if (!part_only)
		{
			water_volumes_read(build->cache, build->scenario);
			water_splashes_read(build);
		}
		/* a campaign level's structure BSP: the one the Chief's first
		starting location is in (a cluster of its holds it; the smallest
		such cluster's), with the lightmap BSP of its place in the map's order - the
		map's first when none holds it, as a multiplayer level's one is.
		HALO_H3_BSP=n: the map's nth */
		{
			long start_count = 0, i, n = 0, best = NONE, wanted = make_part.active ? make_part.bsp : level_segment_for(name) ? level_segment.bsp :
				getenv("HALO_H3_BSP") ? atol(getenv("HALO_H3_BSP")) : NONE;
			unsigned long starts = 0;
			float p[3], best_volume = 0.0f;
			boolean have = FALSE;

			if (h3_cache_block(build->cache, build->scenario + H3_SCNR(H3_SCNR_PLAYER_STARTS), H3_PLAYER_START_SIZE, &start_count, &starts))
			{
				for (i = 0; i < start_count && !have; i++)
				{
					unsigned char e[0x18];

					/* (ODST: the first insertion point's first start) */
					if (h3_cache_read(build->cache, starts + H3_PLAYER_START_SIZE * i, sizeof(e), e) && read16(e + (h3_odst ? 0x14 : 0x16)) == 0)
					{
						memcpy(p, e, 12);
						have = TRUE;
					}
				}
			}
			if (have)
			{
				memcpy(build->start_point, p, sizeof(build->start_point));
				build->start_known = TRUE;
			}
			for (i = 0; (have || wanted != NONE) && i < h3_cache_tag_count(build->cache); i++)
			{
				struct h3_cache_tag s;
				unsigned char const *b;

				if (!h3_cache_tag_get(build->cache, i, &s) || s.group_tag != 'sbsp')
					continue;
				b = h3_cache_at(build->cache, s.address + H3_SBSP_WORLD_BOUNDS, 24);
				if (n == wanted)
				{
					best = n;
					sbsp = i;
					break;
				}
				if (b && wanted == NONE && p[0] >= readf(b) && p[0] <= readf(b + 4) && p[1] >= readf(b + 8) && p[1] <= readf(b + 12) &&
					p[2] >= readf(b + 16) && p[2] <= readf(b + 20))
				{
					/* (its clusters' bounds: the smallest cluster that holds the
					start, of any BSP - a BSP's world bounds hold much that is
					another's: The Covenant's and Floodgate's first, whose
					clusters do not reach it, the first whose bounds hold it
					when no cluster does) */
					long cluster_count = 0, c;
					unsigned long clusters = 0;
					float volume = 3.0e38f;

					if (h3_cache_block(build->cache, s.address + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
					{
						for (c = 0; c < cluster_count; c++)
						{
							unsigned char const *q = h3_cache_at(build->cache, clusters + H3_CLUSTER_SIZE * c, 24);

							if (q && p[0] >= readf(q) && p[0] <= readf(q + 4) && p[1] >= readf(q + 8) && p[1] <= readf(q + 12) &&
								p[2] >= readf(q + 16) && p[2] <= readf(q + 20))
							{
								float v = (readf(q + 4) - readf(q)) * (readf(q + 12) - readf(q + 8)) * (readf(q + 20) - readf(q + 16));

								if (v < volume)
									volume = v;
							}
						}
					}
					if (best == NONE || volume < best_volume)
					{
						best = n;
						best_volume = volume;
						sbsp = i;
					}
				}
				n++;
			}
			if (best > 0)
			{
				for (i = n = 0; i < h3_cache_tag_count(build->cache); i++)
				{
					struct h3_cache_tag s;

					if (!h3_cache_tag_get(build->cache, i, &s) || s.group_tag != 'Lbsp')
						continue;
					if (n++ == best)
					{
						lbsp = i;
						break;
					}
				}
				platform_log("h3 level: structure BSP %ld (%s; lightmap %s): the player's start %.1f %.1f %.1f is in it", best,
					h3_cache_tag_name(build->cache, sbsp), h3_cache_tag_name(build->cache, lbsp), p[0], p[1], p[2]);
			}
		}
		h3_cache_tag_get(build->cache, sbsp, &t);
		build->sbsp = t.address;
		h3_cache_tag_get(build->cache, lbsp, &t);
		build->lbsp = t.address;
		/* (every BSP's clusters' bounds: which BSP a point is in - read once:
		a part made in play has them) */
		if (!make_part.active)
			level_clusters_read(build);
	}

	/* (HALO_H3_REF_DEBUG=text: the tags whose names hold it, and the tags that refer to each) */
	if (getenv("HALO_H3_REF_DEBUG"))
	{
		struct h3_cache *cache = build->cache;
		long n = h3_cache_tag_count(cache), i, j, k;

		for (i = 0; i < n; i++)
		{
			struct h3_cache_tag ti;

			if (!h3_cache_tag_get(cache, i, &ti) || !strstr(h3_cache_tag_name(cache, i), getenv("HALO_H3_REF_DEBUG")))
				continue;
			platform_log("h3 refs: %c%c%c%c %s (tag %ld)", (char)(ti.group_tag >> 24), (char)(ti.group_tag >> 16), (char)(ti.group_tag >> 8),
				(char)ti.group_tag, h3_cache_tag_name(cache, i), i);
			for (j = 0; j < n; j++)
			{
				struct h3_cache_tag tj, tk;
				unsigned long end = 0xFFFFFFFFUL, at;

				if (j == i || !h3_cache_tag_get(cache, j, &tj) || !tj.address)
					continue;
				for (k = 0; k < n; k++)
				{
					if (h3_cache_tag_get(cache, k, &tk) && tk.address > tj.address && tk.address < end)
						end = tk.address;
				}
				if (end == 0xFFFFFFFFUL || end - tj.address > 0x40000)
					end = tj.address + 0x40000;
				for (at = tj.address; at + 16 <= end; at += 4)
				{
					unsigned char const *e = h3_cache_at(cache, at, 16);

					if (!e)
						break;
					if (read32(e) == ti.group_tag && !read32(e + 4) && !read32(e + 8) && (read32(e + 12) & 0xFFFF) == (unsigned long)i &&
						read32(e + 12) != 0xFFFFFFFFUL)
					{
						platform_log("h3 refs:   from %c%c%c%c %s +0x%lX", (char)(tj.group_tag >> 24), (char)(tj.group_tag >> 16),
							(char)(tj.group_tag >> 8), (char)tj.group_tag, h3_cache_tag_name(cache, j), at - tj.address);
						break;
					}
				}
			}
		}
	}
	/* the player's things (a part's: the level's own, made) */
	if (part_only)
	{
		kit_count = parts.kit_count;
		memset(&kit_info, 0, sizeof(kit_info));
		ng = calloc(1, sizeof(*ng));
		if (!ng)
		{
			build_fail(build, "out of memory");
			goto done;
		}
		goto part_things_done;
	}
	kit = kit_load(build, &kit_info, &kit_file);
	if (!kit)
		goto done;
	scene_pack_instances(kit, &kit_count);
	result->kit_tag_count = kit_count;
	/* (a multiplayer level's spawns, items and vehicles) */
	ng = malloc(sizeof(*ng));
	if (!ng)
	{
		build_fail(build, "out of memory");
		goto done;
	}
	netgame_gather(build, kit, ng);
	/* (a mission made in parts: h3_level_parts_state.inc) */
	parts_mode = parts_wanted(ng->multiplayer, level_clusters.count) && level_clusters.made != NONE;
	parts_made_last = parts_mode;
	if (parts_mode)
	{
		long k, c = 1;

		parts.on = TRUE;
		parts.installed = NONE;
		parts.bsp_count = level_clusters.count;
		for (k = 0; k < PARTS_MAXIMUM; k++)
			parts.ce_of_bsp[k] = parts.bsp_of_ce[k] = NONE;
		/* (the scenario's first structure BSP the made one: the engine loads its first) */
		for (k = 0; k < level_clusters.count; k++)
		{
			long order = level_clusters.bsps[k].order;

			if (order < 0 || order >= PARTS_MAXIMUM)
				continue;
			if (k == level_clusters.made)
				parts.ce_of_bsp[order] = 0, parts.bsp_of_ce[0] = order;
			else
				parts.ce_of_bsp[order] = c, parts.bsp_of_ce[c++] = order;
		}
		parts.bsp_count = c;
		parts.table_room = 4096;
		platform_log("h3 parts: %s made in parts: %ld structure BSPs, the first BSP %ld", name, parts.bsp_count,
			level_clusters.bsps[level_clusters.made].order);
	}
	/* (the sandbox - the Halo 3 weapons, grenades and vehicles the scenario
	can place - is made after the lighting, below: h3vita) */
	/* the Spartan's Halo 3 animation graph on the kit's cyborg */
	spartan_graph = spartan_graph_make(build, kit);
	cyborg_mp = scene_pack_find(kit, 'bipd', "characters\\cyborg_mp\\cyborg_mp");
	parts.kit_count = kit_count;
	/* (h3vita: the kit's 6 MB of tags are the writes' - and the sandbox's -:
	let go through the level's read, gather and lighting, read again from the
	pack before the sandbox; HALO_H3_KIT_RELOAD=0 keeps them) */
	if (!getenv("HALO_H3_KIT_RELOAD") || atoi(getenv("HALO_H3_KIT_RELOAD")))
	{
		free(kit);
		kit = NULL;
	}

part_things_done:
	if (part_only)
		parts_mode = TRUE;
	/* the virtual file: its header, then as they are made the kit's pixels
	and samples (h2kit.pack's data, read from it when asked), the bitmaps'
	(as they are read), the lightmaps', the BSP */
	stream = calloc(1, sizeof(*stream));
	if (!stream)
	{
		build_fail(build, "out of memory");
		goto done;
	}
	build->stream = stream;
	/* (a part's: its window of the virtual file, past the level's) */
	if (part_only)
		stream->base = parts.window_first + parts.window_size * (unsigned long)make_part.bsp;
	kit_data_offset = stream_offset(stream);
	if (!part_only)
		stream_put_pack(stream, kit_info.data_offset, kit_info.data_size);
	phase = vita_host_time_us();
	if (!level_read(build))
		goto done;
	make_times.read = vita_host_time_us() - phase;
	PARTS_CHECK("read");
	HEAP_SAMPLE();
	for (i = 0; i < build->bitmap_count; i++)
	{
		/* (the made and hazed sky's maps come after the lighting: sky_haze_write) */
		if (!build->bitmaps[i].written && !build->bitmaps[i].generated && !(build->bitmaps[i].hazed && build->bitmaps[i].held_rgba))
		{
			platform_log("h3 level: bitmap %ld of %ld not written: %s, format %d, %dx%d, mode %d, page %ld, composite %d, generated %d",
				i, build->bitmap_count, build->bitmaps[i].path, (int)build->bitmaps[i].format, (int)build->bitmaps[i].width,
				(int)build->bitmaps[i].height, (int)build->bitmaps[i].mode, build->bitmaps[i].page,
				(int)build->bitmaps[i].composite, (int)build->bitmaps[i].generated);
			build_fail(build, "a bitmap's pixels cannot be read");
			goto done;
		}
	}
	phase = vita_host_time_us();
	if (!level_gather(build))
		goto done;
	make_times.gather = vita_host_time_us() - phase;
	PARTS_CHECK("gather");
	HEAP_SAMPLE();
	geometry_close(&build->bsp_geometry);
	neighbours_close();
	geometry_close(&build->sky_geometry);
	/* (h3vita: the props' and the decorators' buffers as read are the
	gather's alone - the models made of them are the writes' -: let go here,
	before the lighting, not at the end) */
	for (i = 0; i < build->prop_count; i++)
	{
		if (build->props[i].geometry_open)
			geometry_close(&build->props[i].geometry);
		build->props[i].geometry_open = FALSE;
	}
	for (i = 0; i < build->decorator_count; i++)
		geometry_close(&build->decorators[i].geometry);
	if (build->decorator_buffers_open)
		geometry_close(&build->decorator_buffers);
	build->decorator_buffers_open = FALSE;
	HEAP_SAMPLE();
	phase = vita_host_time_us();
	lightprobe_bake(build);
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	/* (the objects' light: the level's first part's - a part made in play
	keeps it, h3_object_light.c is the game's) */
	if (!part_only)
		object_light_gather(build);
#endif
	make_times.light = vita_host_time_us() - phase;
	PARTS_CHECK("light");
	phase = vita_host_time_us();
	sky_haze_write(build);
	make_times.sky = vita_host_time_us() - phase;
	PARTS_CHECK("sky");
	/* (h3/light-1) the frame pass's: the atmospheres and the exposure the
	light was made at */
	{
		struct h3_frame_level *f = make_frame;

		frame_atmospheres_write(build, f);
		f->bake_exposure = build->exposure > 0.0f ? build->exposure : 1.0f;
		f->sky_bake_exposure = sky_exposure_told(build);
		/* (integration build: the main menu keeps no sky ceiling - its look was matched to the 360's captures
		without one, at the camera fx's 3 stops; the campaign's round 5 ceiling is for levels) */
		f->sky_light = build->menu_level ? 0.0f : build->sky_light;
	}
	free(build->sky_dome_image);
	build->sky_dome_image = NULL;
	for (i = 0; i < build->bitmap_count; i++)
	{
		if (!build->bitmaps[i].written)
		{
			platform_log("h3 level: sky bitmap %ld not written: %s", i, build->bitmaps[i].path);
			build_fail(build, "a sky bitmap could not be made");
			goto done;
		}
	}
	stream_pad(stream, 0x80);
	lightmap_file_offset = stream_offset(stream);
	{
		unsigned char *p = malloc((unsigned long)LIGHTMAP_ATLAS * LIGHTMAP_ATLAS * 2);

		for (i = 0; p && i < build->atlas_count; i++)
		{
			long x, y;

			for (y = 0; y < LIGHTMAP_ATLAS; y++)
			{
				for (x = 0; x < LIGHTMAP_ATLAS; x++)
				{
					unsigned char const *c = build->atlases[i].rgb + 3 * (y * LIGHTMAP_ATLAS + x);
					/* (ordered dither, 4 x 4: the light's steps - 32 a channel,
					its half the albedo's overbright - spread, not banded) */
					static unsigned char const bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
					unsigned long d = bayer[(y & 3) * 4 + (x & 3)];
					unsigned long r = c[0] + (d >> 1), g = c[1] + (d >> 2), b = c[2] + (d >> 1);
					unsigned long v = ((unsigned long)((r > 255 ? 255 : r) >> 3) << 11) | ((unsigned long)((g > 255 ? 255 : g) >> 2) << 5) |
						((b > 255 ? 255 : b) >> 3);

					write16(p + 2 * morton(x, y), (long)v);
				}
			}
			stream_put(stream, p, (unsigned long)LIGHTMAP_ATLAS * LIGHTMAP_ATLAS * 2);
			free(build->atlases[i].rgb);
			build->atlases[i].rgb = NULL;
			result->lightmap_bytes += LIGHTMAP_ATLAS * LIGHTMAP_ATLAS * 2;
		}
		if (!p)
			stream->failed = TRUE;
		free(p);
	}
	if (stream->failed)
	{
		build_fail(build, "out of memory for the level's pixels and lightmaps");
		goto done;
	}

	/* the tag data: header, table, names, the kit, the level's tags */
	h3_first = kit_count;
	scenario_index = h3_first;
	sbsp_index = h3_first + 1;
	lightmap_index = h3_first + 2;
	shader_first = h3_first + 3;
	/* (the models' environment shaders as model shaders: one each) */
	layout.shader_soso = malloc((build->shader_count + 1) * sizeof(short));
	soso_shader = malloc((build->shader_count + 1) * sizeof(short));
	layout.slot_collision = malloc((build->slot_count + 1) * sizeof(long));
	if (!layout.shader_soso || !soso_shader || !layout.slot_collision)
	{
		build_fail(build, "out of memory");
		goto done;
	}
	for (i = 0; i < build->shader_count; i++)
		layout.shader_soso[i] = NONE;
	for (i = 0; i < build->model_count; i++)
	{
		long k;

		for (k = 0; k < build->models[i].part_count; k++)
		{
			short shader = build->models[i].parts[k].shader;

			if (build->shaders[shader].group == 'senv' && layout.shader_soso[shader] == NONE)
			{
				layout.shader_soso[shader] = (short)soso_count;
				soso_shader[soso_count++] = shader;
			}
		}
	}
	layout.shader_first = shader_first;
	layout.soso_first = shader_first + build->shader_count;
	bitmap_first = layout.soso_first + soso_count;
	collision_first = bitmap_first + build->bitmap_count;
	/* (the water splashes' sprites: their made bitmaps' tag datums - the
	level's own make's alone: a part made on the worker has none of them) */
	if (!make_part.active)
		h3_water_splash_bitmaps_map(tag_id, bitmap_first);
	collision_count = 0;
	for (i = 0; i < build->slot_count; i++)
	{
		struct object_key const *key = &build->keys[build->slot_key[i]];
		boolean collides = key_collision(build, key) != NULL;

		layout.slot_collision[i] = collides ? collision_first + collision_count++ : NONE;
	}
	layout.model_first = collision_first + collision_count;
	layout.object_first = layout.model_first + build->model_count;
	tag_count = layout.object_first + build->slot_count;
	sky_index = build->sky_model_index != NONE ? tag_count++ : NONE;
	/* (the grass's detail object collections) */
	dobc_first = tag_count;
	if (build->grass_object_count)
		tag_count += build->grass_set_count;
	layout.gear_object = layout.gear_graph = NONE;
	if (build->gear.found && build->gear.model_index != NONE && !parts_mode)
	{
		layout.gear_object = tag_count++;
		layout.gear_graph = tag_count++;
	}
	/* the Halo 3 weapons, grenades and vehicles the scenario can place, made
	from this map (h3_sandbox.c); then each placement's collection. (h3vita)
	Made here, after the level's read, gather and lighting, not before them:
	its working set - the models, their maps, the weapons' animations, some
	20 MB on Guardian - no longer lies under the lighting's buffers at the
	make's peak; its made maps' pixels go to the virtual file at once, so
	they are not held by the heap until the writes */
	phase = vita_host_time_us();
	if (part_only)
		goto part_sandbox_done;
	if (!kit && !(kit = kit_reload(build, &kit_info, kit_file)))
		goto done;
	{
		struct h3_sandbox_palettes palettes;

		palettes.weapons = ng->path_pointers;
		palettes.weapon_count = ng->weapon_path_count;
		palettes.vehicles = ng->path_pointers + ng->weapon_path_count;
		palettes.vehicle_count = ng->path_count - ng->weapon_path_count;
		/* (a mission's squads and characters: h3_characters.c) */
		palettes.scenario = ng->multiplayer ? 0 : build->scenario;
		palettes.in_level = parts_mode ? NULL : level_holds_point;
		palettes.context = build;
		sandbox = h3_sandbox_gather(maps_directory, name, build->cache, &palettes, kit);
		if (sandbox)
			h3_sandbox_pixels_flush(sandbox, sandbox_pixels_put, stream);
	}
	make_times.sandbox = vita_host_time_us() - phase;
	phase = vita_host_time_us();
	netgame_resolve(ng, sandbox);
	HEAP_SAMPLE();
part_sandbox_done:
	/* (the netgame items' collections) */
	part_end = tag_count;
	itmc_first = tag_count;
	tag_count += ng->itmc_count;
	/* (the sandbox's: h2_weapons.c's tags, shaders, bitmaps, models) */
	sandbox_first = tag_count;
	tag_count += h3_sandbox_tag_count(sandbox);
	build->sandbox_buffer_count = h3_sandbox_buffer_count(sandbox);
	/* (the Spartan's Halo 3 graph) */
	spartan_graph_index = spartan_graph ? tag_count++ : NONE;
	/* (in parts: the level's own tags first - the scenario, the items'
	collections, the sandbox's, the Spartan's graph -, then the part's, in
	the room the table keeps for a part) */
	if (part_only)
	{
		/* (a part made in play: its tags in the room the level keeps) */
		long first_part = h3_first + 1, part_count = part_end - first_part, delta = parts.tag_base - first_part;

		if (part_count > parts.tag_room)
		{
			char text[H3_LEVEL_WHY_SIZE];

			snprintf(text, sizeof(text), "its %ld tags are more than the room the level keeps for a part's (%ld)", part_count, parts.tag_room);
			build_fail(build, text);
			goto done;
		}
		sbsp_index += delta;
		lightmap_index += delta;
		shader_first += delta;
		layout.shader_first = shader_first;
		layout.soso_first += delta;
		bitmap_first += delta;
		collision_first += delta;
		layout.model_first += delta;
		layout.object_first += delta;
		if (sky_index != NONE)
			sky_index += delta;
		dobc_first += delta;
		for (i = 0; i < build->slot_count; i++)
			if (layout.slot_collision[i] != NONE)
				layout.slot_collision[i] += delta;
		part_made_count = part_count;
		make_part.part->tag_count = part_count;
		tag_count = parts.tag_base + parts.tag_room;
		parts_mode = TRUE;
	}
	else if (parts_mode)
	{
		long first_part = h3_first + 1, part_count = part_end - first_part, delta;

		itmc_first -= part_count;
		sandbox_first -= part_count;
		if (spartan_graph_index != NONE)
			spartan_graph_index -= part_count;
		parts.tag_base = first_part + (tag_count - part_end);
		delta = parts.tag_base - first_part;
		sbsp_index += delta;
		lightmap_index += delta;
		shader_first += delta;
		layout.shader_first = shader_first;
		layout.soso_first += delta;
		bitmap_first += delta;
		collision_first += delta;
		layout.model_first += delta;
		layout.object_first += delta;
		if (sky_index != NONE)
			sky_index += delta;
		dobc_first += delta;
		for (i = 0; i < build->slot_count; i++)
			if (layout.slot_collision[i] != NONE)
				layout.slot_collision[i] += delta;
		part_made_count = part_count;
		parts.tag_room = part_count * 2 > 4096 ? part_count * 2 : 4096;
		tag_count = parts.tag_base + parts.tag_room;
		parts.part[parts.bsp_of_ce[0]].tag_count = part_count;
		platform_log("h3 parts: the level's own tags 0..%ld, the part's from %ld (%ld of room %ld)", parts.tag_base - 1, parts.tag_base,
			part_count, parts.tag_room);
	}
	result->tag_count = tag_count;
	if (part_only)
	{
		/* (a part's: the level's table - its own entries written after its BSP, below) */
		instances_offset = parts.instances;
		sbsp_instance = parts.instances + XBOX_TAG_INSTANCE_SIZE * sbsp_index;
		layout.kit_offset = 0;
		layout.kit_size = 0;
	}
	else
	{
		unsigned long header = region_alloc(&tags, XBOX_TAG_HEADER_SIZE);
		unsigned long instances = region_alloc(&tags, XBOX_TAG_INSTANCE_SIZE * (unsigned long)tag_count);

		instances_offset = instances;
		unsigned long kit_offset;
		unsigned char *kit_instances;
		long count, ar, pistol;

		ar = scene_pack_find(kit, 'weap', "weapons\\assault rifle\\assault rifle");
		pistol = scene_pack_find(kit, 'weap', "weapons\\pistol\\pistol");
		scene_pack_rebase(kit, 0, 0xE174, (long)(kit_data_offset - SCENE_PACK_FILE_BASE));
		kit_offset = region_alloc(&tags, kit_info.tags_size);
		if (tags.b.failed || !kit_relink(kit, kit_info.tags_size, tags.link + kit_offset))
		{
			build_fail(build, "the globals' pack cannot be placed");
			goto done;
		}
		memcpy(region_at(&tags, kit_offset), kit, kit_info.tags_size);
		kit_instances = region_at(&tags, read32(kit) - tags.link);
		count = (long)read32(kit + 12);
		memcpy(region_at(&tags, instances), kit_instances, XBOX_TAG_INSTANCE_SIZE * (unsigned long)count);
		write32(region_at(&tags, header), tags.link + instances);
		write32(region_at(&tags, header + 4), tag_id(scenario_index));
		write32(region_at(&tags, header + 8), 0);
		write32(region_at(&tags, header + 12), tag_count);
		memcpy(region_at(&tags, header + 16), kit + 16, 16);
		write32(region_at(&tags, header + 32), 'tags');

		free(reference_names);
		reference_names = calloc(tag_count + 1, sizeof(unsigned long));
		reference_name_count = reference_names ? tag_count : 0;
		for (i = 0; i < count && reference_names; i++)
			reference_names[i] = read32(region_at(&tags, instances + XBOX_TAG_INSTANCE_SIZE * i + 16));

		if (parts_mode)
		{
			parts.empty_name = region_alloc(&tags, 4);
			if (!tags.b.failed)
				write32(region_at(&tags, parts.empty_name), 0);
		}
		for (i = h3_first; i < tag_count; i++)
		{
			char text[300];
			unsigned long group = 0, name_offset;
			long size;

			/* (a part's: a placeholder - an empty string list, its own 12 bytes
			of data: the tag check wants a tag there - until its pass, below) */
			if (parts_mode && i >= parts.tag_base)
			{
				unsigned char *instance;
				unsigned long data = region_alloc(&tags, 12);

				if (tags.b.failed)
					break;
				memset(region_at(&tags, data), 0, 12);
				instance = region_at(&tags, instances + XBOX_TAG_INSTANCE_SIZE * i);
				memset(instance, 0, XBOX_TAG_INSTANCE_SIZE);
				write32(instance, 'str#');
				write32(instance + 4, 0xFFFFFFFFUL);
				write32(instance + 8, 0xFFFFFFFFUL);
				write32(instance + 12, tag_id(i));
				write32(instance + 16, tags.link + parts.empty_name);
				write32(instance + 20, tags.link + data);
				if (reference_names)
					reference_names[i] = tags.link + parts.empty_name;
				continue;
			}
			if (i == scenario_index)
				group = 'scnr', snprintf(text, sizeof(text), "h3\\%s", h3_cache_name(build->cache));
			else if (i == sbsp_index)
				group = 'sbsp', snprintf(text, sizeof(text), "h3\\%s_bsp", h3_cache_name(build->cache));
			else if (i == lightmap_index)
				group = 'bitm', snprintf(text, sizeof(text), "h3\\%s_lightmaps", h3_cache_name(build->cache));
			else if (i >= shader_first && i < layout.soso_first)
				group = build->shaders[i - shader_first].group, snprintf(text, sizeof(text), "%s", build->shaders[i - shader_first].path);
			else if (i >= layout.soso_first && i < bitmap_first)
				group = 'soso', snprintf(text, sizeof(text), "%s model", build->shaders[soso_shader[i - layout.soso_first]].path);
			else if (i >= bitmap_first && i < collision_first)
				group = 'bitm', snprintf(text, sizeof(text), "%s", build->bitmaps[i - bitmap_first].path);
			else if (i >= collision_first && i < layout.model_first)
				group = 'coll', snprintf(text, sizeof(text), "h3\\instances\\collision %ld", i - collision_first);
			else if (i >= layout.model_first && i < layout.object_first)
				group = 'mode', snprintf(text, sizeof(text), "h3\\instances\\model %ld", i - layout.model_first);
			else if (i == sky_index)
				group = 'sky ', snprintf(text, sizeof(text), "h3\\%s_sky", h3_cache_name(build->cache));
			else if (build->grass_object_count && i >= dobc_first && i < dobc_first + build->grass_set_count)
				group = 'dobc', snprintf(text, sizeof(text), "h3\\decorators\\%s", build->grass_sets[i - dobc_first].name);
			else if (i == layout.gear_object)
				group = 'mach', snprintf(text, sizeof(text), "h3\\machines\\%s", build->gear.name);
			else if (i == layout.gear_graph)
				group = 'antr', snprintf(text, sizeof(text), "h3\\machines\\%s", build->gear.name);
			else if (i >= itmc_first && i < itmc_first + ng->itmc_count)
			{
				long n;
				char const *path = "item", *slash;

				for (n = 0; n < ng->key_count && ng->itmc[n] != i - itmc_first; n++)
					;
				if (n < ng->key_count && ng->keys[n].path != NONE)
					path = ng->paths[ng->keys[n].path];
				slash = strrchr(path, '\\');
				group = 'itmc', snprintf(text, sizeof(text), "h3\\items\\%s", slash ? slash + 1 : path);
			}
			else if (sandbox && i >= sandbox_first && i < sandbox_first + h3_sandbox_tag_count(sandbox))
				h3_sandbox_tag_name(sandbox, i - sandbox_first, &group, text, sizeof(text));
			else if (i == spartan_graph_index)
				group = 'antr', snprintf(text, sizeof(text), "h3\\characters\\spartan");
			else if (!slot_dropship_name(build, i - layout.object_first, &group, text, sizeof(text)))
				group = slot_group(i - layout.object_first), snprintf(text, sizeof(text), "h3\\instances\\object %ld",
					i - layout.object_first);
			size = (long)strlen(text) + 1;
			name_offset = region_alloc(&tags, (unsigned long)size);
			if (tags.b.failed)
				break;
			memcpy(region_at(&tags, name_offset), text, size);
			{
				unsigned char *instance = region_at(&tags, instances + XBOX_TAG_INSTANCE_SIZE * i);

				unsigned long parent, grandparent;

				h3_sandbox_tag_parents(group, &parent, &grandparent);
				write32(instance, group);
				write32(instance + 4, parent);
				write32(instance + 8, grandparent);
				write32(instance + 12, tag_id(i));
				write32(instance + 16, tags.link + name_offset);
				if (reference_names)
					reference_names[i] = tags.link + name_offset;
			}
		}

		/* (Halo 3 Forge's palette, with the made tags' names: h3_forge.h) */
		forge_palette_made(build, sandbox);
		/* the scenario: its BSP (patched below), the player's starts and weapons */
		scenario_root = region_alloc(&tags, 1456);
		write32(region_at(&tags, instances + XBOX_TAG_INSTANCE_SIZE * scenario_index + 20), tags.link + scenario_root);
		{
			unsigned long starts, profiles;
			long start_count = 0;
			unsigned long h3_starts = 0;
			static unsigned long const null_references[] = { 0x0, 0x10, 0x20, 0x574, 0x584, 0x594 };
			int r;

			for (r = 0; r < (int)(sizeof(null_references) / sizeof(null_references[0])); r++)
				region_reference(&tags, scenario_root + null_references[r], 0, 0xFFFFFFFFUL);
			{
				unsigned long nodes = 19001, size = 0x38 + nodes * 20;
				unsigned char *syntax = calloc(size, 1);
				unsigned char *strings = calloc(0x400, 1);

				if (syntax && strings)
				{
					memcpy(syntax, "script node", 12);
					write16(syntax + 0x20, (long)nodes);
					write16(syntax + 0x22, 20);
					syntax[0x24] = 1;
					write32(syntax + 0x28, 0x64407440UL);
					write16(syntax + 0x32, 0xE373);
					region_data(&tags, scenario_root + 0x474, syntax, size);
					region_data(&tags, scenario_root + 0x488, strings, 0x400);
				}
				free(syntax);
				free(strings);
			}
			{
				long count = parts_mode ? parts.bsp_count : 1, t;
				unsigned long bsps = region_block(&tags, scenario_root + 0x5A4, count, 32);

				for (t = 0; t < count; t++)
					region_reference(&tags, bsps + 32 * t + 0x10, 'sbsp', tag_id(sbsp_index));
				/* (in parts: the scenario's sky and grass palette, set as a part is
				put in - h3_level_structure_bsp_entered) */
				if (parts_mode)
				{
					parts.bsps = bsps;
					parts.scenario_root = scenario_root;
					parts.skies = region_alloc(&tags, 16);
					parts.dobc_palette = region_alloc(&tags, 4 * 0x30);
					if (!tags.b.failed)
					{
						memset(region_at(&tags, parts.skies), 0xFF, 16);
						memset(region_at(&tags, parts.dobc_palette), 0, 4 * 0x30);
					}
				}
			}
			/* Halo 3's player starting locations (0x24C; 0x18 each: position,
			facing, pitch, and at 0x16 the campaign player it is for - 0 the
			Chief, the rest the cooperative players'): a campaign level's are
			the Chief's (all of them if none says so); a multiplayer level's
			are its spawn markers (netgame_write) */
			h3_cache_block(build->cache, build->scenario + H3_SCNR(H3_SCNR_PLAYER_STARTS), H3_PLAYER_START_SIZE, &start_count, &h3_starts);
			if (start_count > 64)
				start_count = 64;
			{
				unsigned char h[64][0x18];
				long kept = 0, chiefs = 0;

				for (count = 0; count < start_count; count++)
				{
					if (h3_cache_read(build->cache, h3_starts + H3_PLAYER_START_SIZE * count, 0x18, h[kept]))
					{
						/* (ODST: the starts of the first insertion point the level's) */
						if (h3_odst)
							write16(h[kept] + 0x16, read16(h[kept] + 0x14));
						if (read16(h[kept] + 0x16) == 0)
							chiefs++;
						kept++;
					}
				}
				if (chiefs && !getenv("HALO_H3_ALL_STARTS"))
				{
					long n = 0;

					for (count = 0; count < kept; count++)
					{
						if (read16(h[count] + 0x16) == 0)
							memmove(h[n++], h[count], 0x18);
					}
					kept = n;
				}
				/* (a mission's next structure BSP: the player where he stood;
				a BSP none of the starts is in - HALO_H3_BSP's -: beside the
				first of its squads that is the player's side, h3_characters.c) */
				if (!ng->multiplayer)
				{
					float fallback[4];
					boolean inside = FALSE;
					long k;

					for (k = 0; k < kept && !inside; k++)
					{
						float p[3];

						memcpy(p, h[k], 12);
						inside = level_holds_point(build, p);
					}
					if (level_segment_for(name))
					{
						memcpy(h[0], level_segment.position, 12);
						memcpy(h[0] + 12, &level_segment.facing, 4);
						kept = 1;
						platform_log("h3 level: the player's start: where he stood as the BSP changed");
					}
					else if (!inside && h3_sandbox_friendly_start(sandbox, fallback))
					{
						memset(h[0], 0, 0x18);
						memcpy(h[0], fallback, 16);
						kept = 1;
						platform_log("h3 level: no player start in this BSP: beside its first friendly squad");
					}
				}
				start_count = kept;
				starts = region_block(&tags, scenario_root + 0x354, start_count ? start_count : 1, 52);
				for (count = 0; count < (start_count ? start_count : 1) && !tags.b.failed; count++)
				{
					unsigned char *o = region_at(&tags, starts + 52 * count);

					if (start_count)
					{
						memcpy(o, h[count], 16);
						if (!ng->multiplayer)
							platform_log("h3 level: player start %ld at %.2f %.2f %.2f facing %.1f", count, readf(o), readf(o + 4),
								readf(o + 8), readf(o + 12) * 57.29578f);
					}
					else
						writef(o + 8, 1.0f);
				}
			}
			/* a campaign level's starting profiles: Halo 3's (0x240, 0x58
			each, this engine's own layout through the grenades: name,
			starting health and shield damage at 0x20, primary weapon at 0x28
			and its rounds loaded and total at 0x38, the secondary's at 0x3C
			and 0x4C, frag and plasma grenades at 0x50), in its order - the
			player spawns with the first. Their weapons are the sandbox's
			Halo 3 ones (the kit's stand-in where one is not made) */
			{
				long profile_count = 0, done = 0;
				unsigned long h3_profiles = 0;

				if (!ng->multiplayer && !getenv("HALO_H3_NO_PROFILES"))
					h3_cache_block(build->cache, build->scenario + H3_SCNR(0x240), 0x58, &profile_count, &h3_profiles);
				if (profile_count > 32)
					profile_count = 32;
				profiles = region_block(&tags, scenario_root + 0x348, profile_count > 0 ? profile_count : 1, 104);
				for (count = 0; count < profile_count && !tags.b.failed; count++)
				{
					unsigned char h[0x58];
					unsigned long weapon[2];
					int k;

					if (!h3_cache_read(build->cache, h3_profiles + 0x58 * count, sizeof(h), h))
						break;
					for (k = 0; k < 2; k++)
					{
						char const *path = h3_cache_tag_name(build->cache, h3_cache_reference(build->cache,
							h3_profiles + 0x58 * count + (k ? 0x3C : 0x28)));
						long made = path ? h3_sandbox_weapon(sandbox, path) : NONE;
						long stand_in = path ? h3_stand_in(path) : NONE;
						unsigned long field = profiles + 104 * count + (k ? 0x3C : 0x28);
						short loaded = (short)read16(h + (k ? 0x4C : 0x38)), total = (short)read16(h + (k ? 0x4E : 0x3A));

						weapon[k] = 0xFFFFFFFFUL;
						if (made != NONE)
							weapon[k] = tag_id(sandbox_first + made);
						else if (stand_in != NONE && h3_stand_ins[stand_in].group == 'weap' && ng->kit[stand_in] != NONE)
							weapon[k] = read32(region_at(&tags, instances + XBOX_TAG_INSTANCE_SIZE * ng->kit[stand_in] + 12));
						region_reference(&tags, field, 'weap', weapon[k]);
						/* (Halo 3's rounds total counts the loaded ones too, as
						Halo 2's does; this engine's profile's is the rest) */
						write16(region_at(&tags, field + 0x10), weapon[k] != 0xFFFFFFFFUL ? loaded : 0);
						write16(region_at(&tags, field + 0x12), weapon[k] != 0xFFFFFFFFUL && total > loaded ? total - loaded : 0);
						if (count == 0)
							platform_log("h3 level: starting profile '%.31s' weapon %d: %s (%s), %d loaded of %d", (char const *)h, k,
								path ? path : "none", made != NONE ? "Halo 3's" : weapon[k] != 0xFFFFFFFFUL ? "the kit's STAND-IN" : "none",
								loaded, total);
					}
					{
						unsigned char *o = region_at(&tags, profiles + 104 * count);

						memcpy(o, h, 31);
						o[31] = 0;
						/* (this engine's modifiers are added to a unit's emptied
						vitality: full less Halo 3's damage) */
						writef(o + 0x20, 1.0f - readf(h + 0x20));
						writef(o + 0x24, 1.0f - readf(h + 0x24));
						o[0x50] = h[0x50];
						o[0x51] = h[0x51];
					}
					done++;
				}
				if (!tags.b.failed && !done)
				{
					unsigned char *o = region_at(&tags, profiles);

					memcpy(o, "h3_start", 9);
					writef(o + 0x20, 1.0f);
					writef(o + 0x24, 1.0f);
					region_reference(&tags, profiles + 0x28, 'weap', ar != NONE ? read32(region_at(&tags, instances + 32 * ar + 12)) : 0xFFFFFFFFUL);
					o = region_at(&tags, profiles);
					write16(o + 0x38, 60);
					write16(o + 0x3A, 240);
					region_reference(&tags, profiles + 0x3C, 'weap', pistol != NONE ? read32(region_at(&tags, instances + 32 * pistol + 12)) : 0xFFFFFFFFUL);
					o = region_at(&tags, profiles);
					write16(o + 0x4C, 12);
					write16(o + 0x4E, 48);
					o[0x50] = 2;
				}
			}
		}

		/* the multiplayer level's spawns, items and vehicles */
		netgame_write(&tags, ng, scenario_root, instances, itmc_first, sandbox_first);

		/* the part's sky, grass, gear and objects (a level made in parts: after its BSP, below) */
		layout.kit_offset = kit_offset;
		layout.kit_size = kit_info.tags_size;
		writer.instances = instances;
		writer.header = header;
		writer.scenario_root = scenario_root;
		writer.build = build;
		writer.layout = &layout;
		writer.ti = &tags;
		writer.pt = &tags;
		writer.parts = parts_mode;
		writer.sky_index = sky_index;
		writer.dobc_first = dobc_first;
		writer.soso_count = soso_count;
		writer.soso_shader = soso_shader;
		writer.shader_first = shader_first;
		writer.bitmap_first = bitmap_first;
		writer.lightmap_index = lightmap_index;
		writer.lightmap_file_offset = lightmap_file_offset;
		writer.placed = &part_placed;
		if (parts_mode)
			objects_write(build, &tags, &tags, instances, header, scenario_root, &layout, OBJECTS_TABLES, NULL);
		else if (!part_tags_write_a(&writer))
			goto done;
		if (result->why[0])
			goto done;
		/* the sandbox's tags: the Halo 3 weapons, grenades and vehicles on
		their kit stand-ins, their models, shaders and bitmaps (h3_sandbox.c) */
		if (sandbox && !h3_sandbox_write(sandbox, &tags, instances, tag_count, sandbox_first, scenario_root, build->vertex_table,
			build->index_table, build->buffer_next, sandbox_pixels_put, stream))
		{
			build_fail(build, "the Halo 3 weapons and vehicles could not be written");
			/* (the tags ran past the room on their own: too big, made again
			with fewer object kinds; HALO_H3_FIT_SLOTS=0 as before) */
			if (tags.b.failed && tags.b.fixed && !(getenv("HALO_H3_FIT_SLOTS") && !atoi(getenv("HALO_H3_FIT_SLOTS"))))
			{
				result->too_big = TRUE;
				result->tags_overflowed = TRUE;
				result->sceneries = build->slot_count;
			}
			goto done;
		}
		/* the Spartan's Halo 3 graph: the kit's multiplayer cyborg plays it */
		if (spartan_graph)
		{
			if (!spartan_graph_write(&tags, instances, spartan_graph, spartan_graph_index, cyborg_mp))
			{
				build_fail(build, "the Spartan's Halo 3 animation graph could not be written");
				goto done;
			}
			platform_log("h3 level: the Spartan's Halo 3 graph written: tag %ld, the kit's %s plays it", spartan_graph_index,
				cyborg_mp != NONE ? "cyborg_mp" : "(no cyborg_mp biped: nothing)");
		}

		/* the part's shaders, bitmaps and lightmap tag (as above) */
		if (!parts_mode && !part_tags_write_b(&writer))
			goto done;
		sbsp_instance = instances + XBOX_TAG_INSTANCE_SIZE * sbsp_index;
	}
	if (tags.b.failed || result->why[0])
	{
		build_fail(build, "out of memory");
		goto done;
	}

	if ((getenv("HALO_H3_HEAP_LOG") || getenv("HALO_H3_DEBUG")) && !part_only)
		tags_census_log(&tags, instances_offset, tag_count);
	/* the structure BSP, linked after the tag data (where it loads) */
	{
		struct tag_ids ids;

		while (tags.b.size & 0xFFF)
			bytes_grow(&tags.b, 1), tags.b.data[tags.b.size - 1] = 0;
		bsp.link = tags.link + tags.b.size;
		ids.lightmap_bitmap = tag_id(lightmap_index);
		ids.first_shader = tag_id(shader_first);
		HEAP_SAMPLE();
		if (!bsp_write(build, &bsp, &ids))
			goto done;
		HEAP_SAMPLE();
		while (bsp.b.size & 0xFFF)
			bytes_grow(&bsp.b, 1), bsp.b.data[bsp.b.size - 1] = 0;
		/* (in parts: the part's tags after its BSP, linked there - one image
		the engine's BSP load reads to the BSP's base address) */
		PARTS_CHECK("bsp");
		/* (debug: a vertex buffer's data outside the BSP) */
		if (getenv("HALO_H3_PARTS_DEBUG") && !bsp.b.failed)
		{
			unsigned long count = read32(bsp.b.data + 4), table = read32(bsp.b.data + 8) - bsp.link, n, bad = 0;

			for (n = 0; n < count && table + 12 * n + 8 <= bsp.b.size; n++)
			{
				unsigned long data = read32(bsp.b.data + table + 12 * n + 4);

				if (data < bsp.link || data >= bsp.link + bsp.b.size)
				{
					if (bad++ < 4)
						platform_log("h3 parts: debug: BSP %ld's vertex buffer %lu of %lu: data %08lx outside %08lx..%08lx (materials %ld)",
							make_part.active ? make_part.bsp : -1L, n, count, data, bsp.link, bsp.link + bsp.b.size, build->ce_material_count);
				}
			}
			platform_log("h3 parts: debug: BSP's vertex buffers: %lu, %lu outside", count, bad);
		}
		if (parts_mode && !bsp.b.failed)
		{
			if (!part_only)
			{
				parts.global_size = tags.b.size;
				free(parts.placeholders);
				parts.placeholders = malloc((size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
				if (!parts.placeholders)
				{
					build_fail(build, "out of memory for the part's tags");
					goto done;
				}
				memcpy(parts.placeholders, region_at(&tags, instances_offset + (unsigned long)parts.tag_base * XBOX_TAG_INSTANCE_SIZE),
					(size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
			}
			ptags.link = bsp.link + bsp.b.size;
			if (!part_names_write(&tags, &ptags, instances_offset, &layout, build, sbsp_index, lightmap_index, shader_first, soso_shader,
				soso_count, bitmap_first, collision_first, sky_index, dobc_first, parts.tag_base + part_made_count))
			{
				build_fail(build, "out of memory for the part's tags");
				goto done;
			}
			writer.pt = &ptags;
			if (part_only)
			{
				writer.instances = parts.instances;
				writer.build = build;
				writer.layout = &layout;
				writer.ti = &tags;
				writer.parts = TRUE;
				writer.sky_index = sky_index;
				writer.dobc_first = dobc_first;
				writer.soso_count = soso_count;
				writer.soso_shader = soso_shader;
				writer.shader_first = shader_first;
				writer.bitmap_first = bitmap_first;
				writer.lightmap_index = lightmap_index;
				writer.lightmap_file_offset = lightmap_file_offset;
				writer.placed = &part_placed;
			}
			if (!part_tags_write_a(&writer) || !part_tags_write_b(&writer))
			{
				if (!result->why[0])
					build_fail(build, "out of memory for the part's tags");
				goto done;
			}
			while (ptags.b.size & 0xFFF)
				bytes_grow(&ptags.b, 1), ptags.b.data[ptags.b.size - 1] = 0;
			if (ptags.b.failed || !bytes_put(&bsp.b, ptags.b.data, ptags.b.size))
			{
				build_fail(build, "out of memory for the part's tags");
				goto done;
			}
			platform_log("h3 parts: structure BSP %ld's image: its BSP %lu KB, its tags %lu KB at %08lx", part_only ? make_part.bsp : parts.bsp_of_ce[0],
				(bsp.b.size - ptags.b.size) / 1024, ptags.b.size / 1024, ptags.link);
			bytes_free(&ptags.b);
		}
		result->bsp_bytes = (long)bsp.b.size;
		result->tag_bytes = (long)tags.b.size;
		if (part_only ? bsp.b.size > parts.room : tags.b.size + bsp.b.size > room)
		{
			char text[H3_LEVEL_WHY_SIZE];

			snprintf(text, sizeof(text), "the level is too big for the tag cache (%lu KB of tags and %lu KB of BSP, %lu KB room)",
				tags.b.size / 1024, bsp.b.size / 1024, room / 1024);
			build_fail(build, text);
			result->too_big = TRUE;
			goto done;
		}
		write32(region_at(&tags, sbsp_instance + 20), 0);
	}
	/* the BSP: (h3vita) its bytes copied to where the loader reads it to -
	the tag cache, right after the tags (bsp.link: the room was checked above)
	- and that range of the virtual file served from there: nothing of it
	kept in memory twice, nothing of it in the builder's heap past here */
	stream_pad(stream, 0x800);
	HEAP_SAMPLE();
	bsp_file_offset = stream_offset(stream);
	if (stream->failed)
	{
		build_fail(build, "out of memory for the level's BSP");
		goto done;
	}
	if (part_only)
	{
		unsigned long size = bsp.b.size;

		if (!direct_range_add(bsp_file_offset, size, _direct_range_memory, bsp.b.data, 0))
		{
			build_fail(build, "out of memory for the level's BSP");
			goto done;
		}
		memset(&bsp.b, 0, sizeof(bsp.b));
	}
	else if (parts_mode)
	{
		unsigned char *home = tags_base + (bsp.link - tags.link);
		unsigned char *kept = malloc(bsp.b.size);

		/* (in place for the tag check as the map loads, and kept for every
		load of it after: the next part loads where it lies) */
		memcpy(home, bsp.b.data, bsp.b.size);
		if (!kept)
		{
			build_fail(build, "out of memory for the level's BSP");
			goto done;
		}
		memcpy(kept, bsp.b.data, bsp.b.size);
		bytes_free(&bsp.b);
		if (!direct_range_add(bsp_file_offset, (unsigned long)result->bsp_bytes, _direct_range_memory, kept, 0))
		{
			free(kept);
			build_fail(build, "out of memory for the level's BSP");
			goto done;
		}
	}
	/* (an Xbox 360 map's BSP is kept and read from memory: read in place its
	header fails the loader's check - open, h3_x360.h) */
	else if (!h3_x360 && (!getenv("HALO_H3_BSP_IN_PLACE") || atoi(getenv("HALO_H3_BSP_IN_PLACE"))))
	{
		unsigned char *home = tags_base + (bsp.link - tags.link);

		memcpy(home, bsp.b.data, bsp.b.size);
		if (getenv("HALO_H3_HEAP_LOG") || getenv("HALO_H3_DEBUG"))
			platform_log("h3 level: the BSP in place at %p (%lu bytes, file offset %lu): first word %08lx", (void *)home, bsp.b.size,
				bsp_file_offset, read32(home));
		bytes_free(&bsp.b);
		if (!direct_range_add(bsp_file_offset, (unsigned long)result->bsp_bytes, _direct_range_in_place, home, 0))
		{
			build_fail(build, "out of memory for the level's BSP");
			goto done;
		}
	}
	else if (!direct_range_keep(bsp_file_offset, bsp.b.data, bsp.b.size))
	{
		/* (HALO_H3_BSP_IN_PLACE=0: kept in memory, read from there) */
		build_fail(build, "out of memory for the level's BSP");
		goto done;
	}
	stream->total += (unsigned long)result->bsp_bytes;
	memset(&bsp.b, 0, sizeof(bsp.b));
	/* (a part made in play: kept - its table's entries, placements, water and
	atmospheres, ranges and records - for part_publish on the game thread) */
	PARTS_CHECK("image");
	if (part_only && stream_offset(stream) > stream->base + parts.window_size)
	{
		char text[H3_LEVEL_WHY_SIZE];

		snprintf(text, sizeof(text), "its %lu MB of the virtual file are more than its window (%lu MB)",
			(stream_offset(stream) - stream->base) >> 20, parts.window_size >> 20);
		build_fail(build, text);
		goto done;
	}
	if (part_only)
	{
		struct h3_part *made = make_part.part;

		made->bsp = make_part.bsp;
		made->file_offset = bsp_file_offset;
		made->size = (unsigned long)result->bsp_bytes;
		made->sky_index = sky_index;
		made->dobc_first = dobc_first;
		made->dobc_count = build->grass_object_count ? build->grass_set_count : 0;
		made->placed = part_placed;
		memset(&part_placed, 0, sizeof(part_placed));
		if (!part_keep_entries(made, scratch + parts.instances, scratch + parts.vertex_table, scratch + parts.index_table))
		{
			build_fail(build, "out of memory for the part");
			goto done;
		}
		part_keep_state(made, make_frame);
		made->made_us = vita_host_time_us() - started;
		if (getenv("HALO_H3_PARTS_DEBUG"))
		{
			long d;

			for (d = 0; d < 8 && d < build->shader_count; d++)
			{
				unsigned char const *e = made->instances + (size_t)(shader_first + d - parts.tag_base) * XBOX_TAG_INSTANCE_SIZE;

				platform_log("h3 parts: debug: part %ld shader %ld (tag %ld): built %08lx, entry %08lx '%s' at %08lx", make_part.bsp, d,
					shader_first + d, (unsigned long)build->shaders[d].group, read32(e), "", read32(e + 20));
			}
		}
		ok = TRUE;
		goto done;
	}
	{
		unsigned long bsps = read32(region_at(&tags, scenario_root + 0x5A4 + 4)) - tags.link;

		long count = parts_mode ? parts.bsp_count : 1, t;

		for (t = 0; t < count; t++)
		{
			write32(region_at(&tags, bsps + 32 * t), bsp_file_offset);
			write32(region_at(&tags, bsps + 32 * t + 4), (unsigned long)result->bsp_bytes);
			write32(region_at(&tags, bsps + 32 * t + 8), bsp.link);
		}
		/* (in parts: the first part kept - its tags' entries as written, its
		placements, its water and atmospheres - for its loads) */
		if (parts_mode)
		{
			struct h3_part *first = &parts.part[parts.bsp_of_ce[0]];

			parts.tags_link = tags.link;
			parts.instances = instances_offset;
			parts.image_link = bsp.link;
			parts.room = room - tags.b.size;
			first->bsp = parts.bsp_of_ce[0];
			first->file_offset = bsp_file_offset;
			first->size = (unsigned long)result->bsp_bytes;
			first->sky_index = sky_index;
			first->dobc_first = dobc_first;
			first->dobc_count = build->grass_object_count ? build->grass_set_count : 0;
			first->placed = part_placed;
			memset(&part_placed, 0, sizeof(part_placed));
			if (!part_keep_entries(first, tags.b.data + instances_offset, tags.b.data + parts.vertex_table, tags.b.data + parts.index_table))
			{
				build_fail(build, "out of memory for the first part");
				goto done;
			}
			part_keep_state(first, make_frame);
			parts_records_reserve();
			first->state = PART_READY;
			first->made_us = vita_host_time_us() - started;
		}
	}
	HEAP_SAMPLE();
	/* the header (no file: what the loader reads of one) */
	memset(header, 0, CACHE_HEADER_SIZE);
	write32(header, 'head');
	write32(header + 4, 5);
	/* (the parts' windows: the virtual file's offsets past the level's own
	ranges, up to 2 GB less 16 MB, shared out - each of 256 MB at most) */
	if (parts_mode)
	{
		parts.window_first = (stream_offset(stream) + 0xFFFFFFUL) & ~0xFFFFFFUL;
		parts.window_size = parts.window_first < 0x7F000000UL ? ((0x7F000000UL - parts.window_first) / (unsigned long)parts.bsp_count) & ~0xFFFFFFUL : 0;
		if (parts.window_size > 0x10000000UL)
			parts.window_size = 0x10000000UL;
		platform_log("h3 parts: the parts' windows of the virtual file: %lu MB each from %lu MB", parts.window_size >> 20, parts.window_first >> 20);
	}
	write32(header + 8, parts_mode ? parts.window_first + parts.window_size * (unsigned long)parts.bsp_count : stream_offset(stream));
	write32(header + 0x10, CACHE_HEADER_SIZE);
	write32(header + 0x14, tags.b.size);
	strncpy((char *)header + 0x20, name, 31);
	strncpy((char *)header + 0x40, "01.10.12.2276", 31);
	write16(header + 0x60, ng->multiplayer ? 1 : 0);
	write32(header + 0x64, 0xFFFFFFFFUL);
	write32(header + 0x700, 'h3lv');
	write32(header + 0x704, H3_LEVEL_MAKE_VERSION);
	write32(header + 0x7FC, 'foot');
	ok = TRUE;

done:
	result->microseconds = vita_host_time_us() - started;
	make_times.writes = vita_host_time_us() - phase;
	/* (the kit's pack kept open for its data's reads) */
	if (ok && !part_only)
		direct.pack = kit_file;
	else if (kit_file)
		fclose(kit_file);
	free(kit);
	free(ng);
	h3_sandbox_free(sandbox);
	h2_graph_free(spartan_graph);
	free(stream);
	bytes_free(&tags.b);
	bytes_free(&bsp.b);
	bytes_free(&ptags.b);
	free(part_placed.items);
	free(scratch);
	if (!ok && !part_only)
		parts_clear();
	/* (a level made on one BSP - multiplayer, a mission with switching off,
	the remake fallback -: its water the game's at once; in parts, as each
	part is put in) */
	if (ok && !part_only && !parts_mode)
	{
		memcpy(h3_waters_live, h3_waters, sizeof(h3_waters_live));
		h3_water_count_live = h3_water_count;
	}
	/* (and its water volumes: every BSP's, in parts too) */
	if (ok && !part_only)
		h3_water_commit();
	geometry_close(&build->bsp_geometry);
	neighbours_close();
	geometry_close(&build->sky_geometry);
	free(build->sky_dome_image);
	build->sky_dome_image = NULL;
	collision_free(&build->collision);
	for (i = 0; i < build->definition_count && build->definition_collision; i++)
		collision_free(&build->definition_collision[i]);
	free(build->definition_collision);
	free(build->definition_radius);
	free(build->definition_centre);
	for (i = 0; i < build->prop_count; i++)
	{
		if (build->props[i].geometry_open)
			geometry_close(&build->props[i].geometry);
		collision_free(&build->props[i].collision);
		{
			long e;

			for (e = 0; e < build->props[i].more_collision_count; e++)
				collision_free(&build->props[i].more_collision[e]);
			free(build->props[i].more_collision);
			build->props[i].more_collision = NULL;
			build->props[i].more_collision_count = 0;
		}
		free(build->props[i].placements);
		free(build->props[i].skin);
		free(build->props[i].skin_frames);
		free(build->props[i].card_skin_frames);
		free(build->props[i].card_posed_frames);
		free(build->props[i].posed_frames);
		free(build->props[i].posed);
	}
	free(build->props);
	for (i = 0; i < build->decorator_count; i++)
	{
		if (build->decorators[i].geometry_open)
			geometry_close(&build->decorators[i].geometry);
	}
	free(build->decorators);
	if (build->decorator_buffers_open)
		geometry_close(&build->decorator_buffers);
	free(build->decorator_wanted_buffers);
	free(build->grass_cells);
	free(build->grass_objects);
	free(build->grass_counts);
	h3_resource_free(&build->collision_resource);
	/* (native bitmaps: the map kept open for their reads, its tag blocks let
	go; with the virtual file - direct_ranges_free) */
	if (build->cache && ok && native.count && !native.cache)
	{
		long *pages = malloc((size_t)native.count * sizeof(long));

		/* (the access points the make kept of its pages: those of the native
		bitmaps' pages alone kept for their reads) */
		for (i = 0; pages && i < native.count; i++)
			pages[i] = native.records[i].source.page;
		h3_cache_access_keep(build->cache, pages, pages ? native.count : 0);
		free(pages);
		h3_cache_trim(build->cache);
		native.cache = build->cache;
	}
	else if (build->cache)
		h3_cache_close(build->cache);
	for (i = 0; i < build->ce_material_count; i++)
	{
		bytes_free(&build->materials[i].vertices);
		bytes_free(&build->materials[i].lightmap_vertices);
		bytes_free(&build->materials[i].triangles);
		bytes_free(&build->materials[i].clusters);
		bytes_free(&build->materials[i].bounds);
	}
	free(build->materials);
	for (i = 0; i < build->atlas_count; i++)
	{
		free(build->atlases[i].rgb);
		free(build->atlases[i].pending);
	}
	free(build->lightprobe_slices);
	free(build->intensity_slices);
	free(build->instance_probes);
	free(build->lightprobe_normals);
	for (i = 0; i < build->bitmap_count; i++)
	{
		free(build->bitmaps[i].kept);
		free(build->bitmaps[i].held_rgba);
	}
	free(build->bitmaps);
	free(build->material_shader);
	free(build->leaf_cluster);
	free(build->instances);
	for (i = 0; i < build->model_count; i++)
		model_free(&build->models[i]);
	free(build->models);
	model_free(&build->sky_model);
	model_free(&build->gear.model);
	geometry_close(&build->gear.geometry);
	free(build->gear.animation);
	free(build->keys);
	free(layout.shader_soso);
	free(layout.slot_collision);
	free(soso_shader);
	free(build);
	result->heap_peak = heap_peak - heap_base;
	platform_log("h3 level: memory: the build's heap peak about %lu KB (the samples' most less the %lu KB before)",
		(heap_peak - heap_base) / 1024, heap_base / 1024);
	platform_log("h3 level: %s: the make's ms: read %.0f (the pages' reads %.0f, of them the bitmaps' pixels made %.0f; the made albedos "
		"and terrains %.0f; %ld bitmap reads, %llu KB; decoding %.0f, resizing %.0f), gather %.0f, light %.0f, sky %.0f, sandbox %.0f, writes %.0f", name,
		make_times.read / 1e3, make_times.pages / 1e3, make_times.bitmaps / 1e3, make_times.products / 1e3, make_times.bitmap_reads,
		make_times.bitmap_read_bytes / 1024, make_times.decode / 1e3, make_times.resize / 1e3, make_times.gather / 1e3, make_times.light / 1e3, make_times.sky / 1e3,
		make_times.sandbox / 1e3, make_times.writes / 1e3);
	platform_log("h3 level: %s %s in %.1f s: %ld tags (%ld the globals' pack's), BSP %ld KB, tags %ld KB, "
		"bitmaps %ld KB, lightmaps %ld KB, %ld surfaces, %ld vertices, %ld materials, %ld clusters, %ld instances "
		"(%ld left out), %ld placed as objects of %ld models (%ld vertices), %ld object definitions%s%s",
		name, ok ? "made" : "not made", result->microseconds / 1e6, result->tag_count, result->kit_tag_count,
		result->bsp_bytes / 1024, result->tag_bytes / 1024, result->bitmap_bytes / 1024, result->lightmap_bytes / 1024,
		result->surfaces, result->vertices, result->materials, result->clusters, result->instances,
		result->instances_left_out, result->object_instances, result->models, result->model_vertices, result->sceneries,
		ok ? "" : ": ", ok ? "" : result->why);

	return ok;
}

/* ---------- public code: a level with no file (h2_level.c's direct level) */

boolean h3_level_direct_enabled(void)
{
	char const *setting = getenv("HALO_H3_LEVELS");
	boolean halo3_mode_active(void);

	/* (the fork: on in Halo 3 mode, halo2_mode.c) */
	return halo3_mode_active() || (setting && setting[0] && strcmp(setting, "0"));
}

enum { H3_DIRECT_ROOMS = 32 };
static struct { char name[32]; unsigned long room; } h3_direct_rooms[H3_DIRECT_ROOMS];
static int h3_direct_room_next;

static unsigned long h3_direct_room_hint(char const *name)
{
	int k;

	for (k = 0; k < H3_DIRECT_ROOMS; k++)
		if (h3_direct_rooms[k].name[0] && !strncasecmp(h3_direct_rooms[k].name, name, sizeof(h3_direct_rooms[k].name) - 1))
			return h3_direct_rooms[k].room;
	return 0;
}

void h3_level_direct_room_remember(char const *name, unsigned long room)
{
	int k;

	if (!name || !name[0] || !room)
		return;
	for (k = 0; k < H3_DIRECT_ROOMS; k++)
	{
		if (h3_direct_rooms[k].name[0] && !strncasecmp(h3_direct_rooms[k].name, name, sizeof(h3_direct_rooms[k].name) - 1))
		{
			h3_direct_rooms[k].room = room;
			return;
		}
	}
	k = h3_direct_room_next;
	h3_direct_room_next = (h3_direct_room_next + 1) % H3_DIRECT_ROOMS;
	snprintf(h3_direct_rooms[k].name, sizeof(h3_direct_rooms[k].name), "%s", name);
	h3_direct_rooms[k].room = room;
}

char const *h3_maps_directory_of(char const *name)
{
	char const *cache_files_map_directory(void);
	char path[512];
	FILE *file;

	if (name && name[0] && snprintf(path, sizeof(path), "%s%s.map", H3_MAPS_FOLDER, name) < (int)sizeof(path) &&
		(file = fopen(path, "rb")) != NULL)
	{
		fclose(file);
		return H3_MAPS_FOLDER;
	}
	return cache_files_map_directory();
}

H3_ALIGN static boolean direct_file_exists(char const *path)
{
	FILE *file = fopen(path, "rb");

	if (file)
		fclose(file);
	return file != NULL;
}

H3_ALIGN boolean h3_level_direct_prepare(char const *maps_directory, char const *name, char *path, long path_size, char *why,
	long why_size)
{
	char source[512], shared[512];
	unsigned char *h = direct.header;

	/* (Halo 3's ground is seen at a slant - the main menu's desert was a
	blur a few metres off: anisotropic filtering 16 unless the player chose
	display.anisotropic_filtering, d3d8_gl.c. HALO_H3_ANISOTROPY=n: n) */
	{
		extern int halo_anisotropy_default;

		halo_anisotropy_default = (int)env_float("HALO_H3_ANISOTROPY", 16.0f);
	}
	if (!h2_level_name_plain(name) || strlen(name) >= sizeof(direct.name))
	{
		snprintf(why, (size_t)why_size, "its name is not a plain file name");
		return FALSE;
	}
	snprintf(source, sizeof(source), "%s%s.map", maps_directory, name);
	snprintf(shared, sizeof(shared), "%sshared.map", maps_directory);
	if (!direct_file_exists(source))
	{
		snprintf(why, (size_t)why_size, "there is no %s", source);
		return FALSE;
	}
	if (!direct_file_exists(shared))
	{
		snprintf(why, (size_t)why_size, "Halo 3's shared.map is not beside %s.map", name);
		return FALSE;
	}
	pthread_mutex_lock(&direct.lock);
	direct_ranges_free();
	direct.made = FALSE;
	memset(h, 0, CACHE_HEADER_SIZE);
	write32(h, 'head');
	write32(h + 4, 5);
	write32(h + 8, CACHE_HEADER_SIZE + XBOX_TAG_HEADER_SIZE);
	write32(h + 0x10, CACHE_HEADER_SIZE);
	write32(h + 0x14, XBOX_TAG_HEADER_SIZE);
	strncpy((char *)h + 0x20, name, 31);
	strncpy((char *)h + 0x40, "01.10.12.2276", 31);
	write16(h + 0x60, 0);
	write32(h + 0x64, 0xFFFFFFFFUL);
	write32(h + 0x700, 'h3lv');
	write32(h + 0x704, H3_LEVEL_MAKE_VERSION);
	/* (the room this level's last make came to, if made before in this run:
	cache_files.c makes it in that tag cache at once - h3_level_direct_room_remember;
	else the large one first, as Halo 2's missions: a Halo 3 level's made tags,
	the kit's 6.3 MB with them, came to 22.3-27.6 MB on Valhalla, Guardian and
	Last Resort, over the fixed 22 MB - made in the fixed one first, each was
	made twice, the first failing late after a 168 MB build peak) */
	{
		unsigned long hint = h3_direct_room_hint(name);

		write32(h + 0x730, hint ? hint : (unsigned long)TAG_CACHE_SIZE);
	}
	write32(h + 0x7FC, 'foot');
	snprintf(direct.name, sizeof(direct.name), "%s", name);
	snprintf(direct.maps_directory, sizeof(direct.maps_directory), "%s", maps_directory);
	direct.prepared = TRUE;
	pthread_mutex_unlock(&direct.lock);
	snprintf(path, (size_t)path_size, "%s", source);
	platform_log("h3 level: %s: a direct level - no level file: made as it loads from %s", name, source);
	return TRUE;
}

H3_ALIGN boolean h3_level_direct_header(char const *name, void *header)
{
	boolean got = FALSE;

	pthread_mutex_lock(&direct.lock);
	if (direct.prepared && name && !strcasecmp(direct.name, name))
	{
		memcpy(header, direct.header, CACHE_HEADER_SIZE);
		got = TRUE;
	}
	pthread_mutex_unlock(&direct.lock);
	return got;
}

H3_ALIGN static int direct_range_compare(void const *a, void const *b)
{
	struct direct_range const *x = a, *y = b;

	return x->offset < y->offset ? -1 : x->offset > y->offset ? 1 : 0;
}

/* the make on a thread of its own while the caller - the game thread -
keeps the loading screen drawn (h2_level.c's direct_make_run: made on the
game thread the screen stood still for the whole make, 3.6-6.5 s on PC);
HALO_H3_DIRECT_THREAD=0, or no thread to be had: on the caller */
enum
{
	DIRECT_MAKE_STACK_BYTES = 8 * 1024 * 1024
};

struct direct_make_job
{
	char const *maps_directory, *name;
	unsigned char *tags;
	unsigned long room;
	unsigned char *header;
	struct h3_level_build_result *result;
	boolean ok;
	int done;
};

void game_loading_screen_frame(float progress);
void Sleep(unsigned long milliseconds);

/* a level made, and made again with its BSP's instances cut to fit when
the tags and BSP are more than the tag cache holds (Edge: 32 MB of tags and
39 MB of BSP with all of its instanced geometry, 64 MB room): its surface
and vertex budgets scaled down by the room over the BSP's bytes, at most
three times. The instances left out are logged ("left out") */
H3_ALIGN static boolean level_make_fitted(char const *maps_directory, char const *name, unsigned char *tags, unsigned long room,
	unsigned char *header, struct h3_level_build_result *result)
{
	boolean ok;
	int attempt;

	fit_vertex_budget = fit_surface_budget = 0;
	fit_shared_vertex_light = FALSE;
	ok = level_make(maps_directory, name, tags, room, header, result);
	if (!ok && result->too_big && !result->tags_overflowed && !(result->tag_bytes > (long)(room / 5 * 4) && result->sceneries >= 30) &&
		!getenv("HALO_H3_FIT_SCALE_FIRST"))
	{
		platform_log("h3 level: %s: %ld KB of tags and %ld KB of BSP over %lu KB room: made again, its instances' per-vertex light averaged (STAND-IN)",
			name, result->tag_bytes / 1024, result->bsp_bytes / 1024, room / 1024);
		fit_shared_vertex_light = TRUE;
		pthread_mutex_lock(&direct.lock);
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		ok = level_make(maps_directory, name, tags, room, header, result);
	}
	/* (the tags alone over the room - the props' models: Tsavo Highway's
	BSP 2, 300 object kinds - made again with 2/3 of the object kinds, the
	most placed kept, at most three times) */
	for (attempt = 0; !ok && result->too_big && result->tags_overflowed && attempt < 3; attempt++)
	{
		long slots = result->sceneries;

		if (slots < 30)
			break;
		fit_slot_budget = slots * 2 / 3;
		platform_log("h3 level: %s: its tags over %lu KB room on their own: made again with %ld object kinds of %ld",
			name, room / 1024, fit_slot_budget, slots);
		pthread_mutex_lock(&direct.lock);
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		ok = level_make(maps_directory, name, tags, room, header, result);
	}
	/* (tags over 4/5 of the room - Tsavo Highway's fourth BSP: 58 MB of 64 -
	leave the BSP no room whatever its budgets: fewer object kinds first,
	as above; HALO_H3_FIT_SLOTS=0 as before) */
	for (attempt = 0; !ok && result->too_big && !result->tags_overflowed && result->tag_bytes > (long)(room / 5 * 4) &&
		result->sceneries >= 30 && attempt < 3 && !(getenv("HALO_H3_FIT_SLOTS") && !atoi(getenv("HALO_H3_FIT_SLOTS"))); attempt++)
	{
		fit_slot_budget = result->sceneries * 2 / 3;
		platform_log("h3 level: %s: %ld KB of tags of %lu KB room: made again with %ld object kinds of %ld",
			name, result->tag_bytes / 1024, room / 1024, fit_slot_budget, result->sceneries);
		pthread_mutex_lock(&direct.lock);
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		ok = level_make(maps_directory, name, tags, room, header, result);
	}
	/* (a level made in parts: its first part's image - its BSP and its own
	tags - over the room, mostly its instanced geometry's models: fewer
	object kinds first, twice) */
	for (attempt = 0; !ok && result->too_big && !result->tags_overflowed && parts_made_last && attempt < 2; attempt++)
	{
		fit_slot_budget = (fit_slot_budget ? fit_slot_budget : 300) * 2 / 3;
		platform_log("h3 level: %s: its first part %ld KB over %lu KB room: made again with %ld object kinds",
			name, result->bsp_bytes / 1024, (room - (unsigned long)result->tag_bytes) / 1024, fit_slot_budget);
		pthread_mutex_lock(&direct.lock);
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		ok = level_make(maps_directory, name, tags, room, header, result);
	}
	for (attempt = 0; !ok && result->too_big && !result->tags_overflowed && attempt < 3; attempt++)
	{
		long margin = 256 * 1024;
		double scale = (double)((long)room - result->tag_bytes - margin) / (double)(result->bsp_bytes > 0 ? result->bsp_bytes : 1);

		if (scale <= 0.05 || result->surfaces <= 0 || result->vertices <= 0)
			break;
		scale *= 0.97;
		fit_vertex_budget = (long)(result->vertices * scale);
		fit_surface_budget = (long)(result->surfaces * scale);
		platform_log("h3 level: %s: %ld KB of tags and %ld KB of BSP over %lu KB room: made again, the BSP's budgets %ld surfaces, %ld vertices",
			name, result->tag_bytes / 1024, result->bsp_bytes / 1024, room / 1024, fit_surface_budget, fit_vertex_budget);
		/* (the failed make's ranges of the virtual file let go) */
		pthread_mutex_lock(&direct.lock);
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		ok = level_make(maps_directory, name, tags, room, header, result);
	}
	fit_vertex_budget = fit_surface_budget = 0;
	fit_slot_budget = 0;
	fit_shared_vertex_light = FALSE;
	return ok;
}

H3_ALIGN static void *direct_make_thread(void *argument)
{
	struct direct_make_job *job = argument;

	job->ok = level_make_fitted(job->maps_directory, job->name, job->tags, job->room, job->header, job->result);
	__atomic_store_n(&job->done, 1, __ATOMIC_RELEASE);
	return NULL;
}

H3_ALIGN static boolean direct_make_run(char const *maps_directory, char const *name, unsigned char *tags, unsigned long room,
	unsigned char *header, struct h3_level_build_result *result)
{
	struct direct_make_job job;
	pthread_attr_t attributes;
	pthread_t thread;
	unsigned long long started = vita_host_time_us(), last, longest = 0;
	char const *setting = getenv("HALO_H3_DIRECT_THREAD");
	int made;

	if (setting && !strcmp(setting, "0"))
		return level_make_fitted(maps_directory, name, tags, room, header, result);
	memset(&job, 0, sizeof(job));
	job.maps_directory = maps_directory;
	job.name = name;
	job.tags = tags;
	job.room = room;
	job.header = header;
	job.result = result;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, DIRECT_MAKE_STACK_BYTES);
	made = pthread_create(&thread, &attributes, direct_make_thread, &job);
	pthread_attr_destroy(&attributes);
	if (made != 0)
	{
		platform_log("h3 level: %s: no thread for the make: made on the game thread", name);
		return level_make_fitted(maps_directory, name, tags, room, header, result);
	}
	last = started;
	while (!__atomic_load_n(&job.done, __ATOMIC_ACQUIRE))
	{
		unsigned long long now;
		/* (the progress a curve toward 90% - the make has no count to go by) */
		float progress = 0.9f - 0.8f * expf(-(float)((vita_host_time_us() - started) / 1000) / 4000.0f);

		game_loading_screen_frame(progress);
		now = vita_host_time_us();
		if (now - last > longest)
			longest = now - last;
		last = now;
		Sleep(2);
	}
	pthread_join(thread, NULL);
	platform_log("h3 level: %s: made on its own thread in %.0f ms, the game thread's longest wait %.0f ms", name,
		(vita_host_time_us() - started) / 1000.0, longest / 1000.0);
	return job.ok;
}

H3_ALIGN boolean h3_level_direct_make(char const *name, unsigned char *tags, unsigned long room, void *header, char *why,
	long why_size)
{
	struct h3_level_build_result result;
	unsigned char made_header[CACHE_HEADER_SIZE];
	boolean ok;

	if (!direct.prepared || !name || strcasecmp(direct.name, name))
	{
		snprintf(why, (size_t)why_size, "no direct Halo 3 level was prepared for %s", name ? name : "?");
		return FALSE;
	}
	pthread_mutex_lock(&direct.lock);
	direct_ranges_free();
	direct.made = FALSE;
	pthread_mutex_unlock(&direct.lock);
	memset(&result, 0, sizeof(result));
	/* (h3vita: the make may take video memory once user RAM is at its floor
	- its peak is past the Vita's user RAM beside the game -; the Halo 2
	makes as before) */
	h2_build_heap_video_memory(1);
	h2_build_heap_begin();
	h2_build_heap_unit("the Halo 3 level");
	{
		char when[96];

		snprintf(when, sizeof(when), "%s: before its make", name);
		h3_memory_report(when);
	}
	ok = direct_make_run(direct.maps_directory, name, tags, room, made_header, &result);
	h2_build_heap_end();
	h2_build_heap_video_memory(0);
	{
		char when[96];

		snprintf(when, sizeof(when), "%s: %s", name, ok ? "made" : "not made");
		h3_memory_report(when);
	}
	pthread_mutex_lock(&direct.lock);
	if (!ok)
	{
		direct_ranges_free();
		pthread_mutex_unlock(&direct.lock);
		snprintf(why, (size_t)why_size, "%s", result.why[0] ? result.why : "the level could not be made");
		return FALSE;
	}
	qsort(direct.ranges, (size_t)direct.range_count, sizeof(*direct.ranges), direct_range_compare);
	memcpy(direct.header, made_header, CACHE_HEADER_SIZE);
	memcpy(header, made_header, CACHE_HEADER_SIZE);
	direct.made = TRUE;
	pthread_mutex_unlock(&direct.lock);
	platform_log("h3 level: %s: made directly in %.1f s: %ld tags (%ld the kit's), tags %ld KB, BSP %ld KB, bitmaps %ld KB, "
		"lightmaps %ld KB; the virtual file %lu KB in %ld ranges, %lu KB of it kept in memory (%lu KB in %ld blocks of its own), %lu KB in the spill", name,
		result.microseconds / 1e6, result.tag_count, result.kit_tag_count, result.tag_bytes / 1024, result.bsp_bytes / 1024,
		result.bitmap_bytes / 1024, result.lightmap_bytes / 1024, direct.end / 1024, direct.range_count, direct.kept_bytes / 1024,
		kept.bytes / 1024, kept.count, direct.spilled_bytes / 1024);
	return TRUE;
}

struct bitmap_data;
void *_texture_cache_bitmap_get_hardware_format(struct bitmap_data *bitmap, boolean block, boolean load);

/* (scenario.c, the game thread: a structure BSP of a direct Halo 3 level
loaded) the level's native bitmaps asked of the texture cache, as Halo
CE's predicted resources are: their reads parked for the workers, made
beside one another, and waited for while the level still loads - else the
first frames' own reads block on each texture they draw (on the cache file
thread, one after another: 2.3 s of waits on Guardian's first frames) and
the frame pass's exposure is set by frames that lack them.
HALO_H3_NATIVE_WARM=0: not asked */
H3_ALIGN void h3_level_native_bitmaps_warm(void)
{
	char const *setting = getenv("HALO_H3_NATIVE_WARM");
	long i, asked = 0;

	if ((setting && !atoi(setting)) || !h3_level_direct_loaded() || !native.count || !native_workers_start())
		return;
	/* (a structure BSP switched to in play - a mission made in parts -: not
	asked - the records of the parts before name tag indices the part in
	has now -, its textures read as they are drawn) */
	if (parts.on && parts.objects_made > 0)
		return;
	for (i = 0; i < native.count; i++)
	{
		unsigned char const *group;
		struct bitmap_data *data;

		if (!native.records[i].tag_datum)
			continue;
		group = tag_get('bitm', (long)native.records[i].tag_datum);
		/* (its bitmaps block: count at 0x60, its first element's address at 0x64 - bitmap_write's) */
		if (!group || read32(group + 0x60) < 1)
			continue;
		data = (struct bitmap_data *)(unsigned long)read32(group + 0x64);
		if (data)
		{
			_texture_cache_bitmap_get_hardware_format(data, FALSE, TRUE);
			asked++;
		}
	}
	/* (and waited for, the level still loading: its first frames as they
	were with the bitmaps made at the make - every texture there, the frame
	pass's automatic exposure not set by frames that lack them. At most 10 s:
	a texture the cache did not read again is not waited for past it) */
	{
		unsigned long long began = vita_host_time_us();
		long done = 0, target;

		pthread_mutex_lock(&native_workers.lock);
		target = native.reads + native.failures + asked;
		pthread_mutex_unlock(&native_workers.lock);
		while (vita_host_time_us() - began < 10000000ULL)
		{
			pthread_mutex_lock(&native_workers.lock);
			done = native.reads + native.failures;
			pthread_mutex_unlock(&native_workers.lock);
			if (done >= target)
				break;
			Sleep(1);
		}
		platform_log("h3 level: native bitmaps: %ld asked of the texture cache as the level starts, %ld made in %.0f ms", asked,
			asked - (target - done), (vita_host_time_us() - began) / 1e3);
	}
}

H3_ALIGN boolean h3_level_direct_park(unsigned long offset, unsigned long size, void *buffer, void *completion)
{
	long lo, hi;
	boolean parked = FALSE;

	if (!buffer || !completion || !size)
		return FALSE;
	pthread_mutex_lock(&direct.lock);
	if (direct.made && native.count && native_workers_start())
	{
		lo = 0;
		hi = direct.range_count;
		while (lo < hi)
		{
			long mid = (lo + hi) / 2;

			if (direct.ranges[mid].offset + direct.ranges[mid].size <= offset)
				lo = mid + 1;
			else
				hi = mid;
		}
		/* (a read that begins in a native bitmap's range and ends there, or
		in the zeros after it, or less than 512 bytes past it - the texture
		cache's reads are its pixels rounded up to 512 bytes: what lies past
		them, the next range's first bytes, is no texel of this texture's;
		zeros there) */
		if (lo < direct.range_count && direct.ranges[lo].kind == _direct_range_native_bitmap && direct.ranges[lo].offset <= offset &&
			(lo + 1 >= direct.range_count || offset + size <= direct.ranges[lo + 1].offset ||
			offset + size - (direct.ranges[lo].offset + direct.ranges[lo].size) < 512))
		{
			struct direct_range const *r = &direct.ranges[lo];
			struct native_job *job;
			boolean kept_already;

			/* (its bytes kept: copied on the cache file thread at once, not
			parked - native_kept) */
			pthread_mutex_lock(&native_workers.lock);
			kept_already = native_kept_has((long)r->pack_offset);
			pthread_mutex_unlock(&native_workers.lock);
			job = kept_already ? NULL : malloc(sizeof(*job));
			if (job)
			{
				unsigned long end = r->offset + r->size;

				job->record = (long)r->pack_offset;
				job->start = offset - r->offset;
				job->size = offset + size <= end ? size : end - offset;
				job->zeros = size - job->size;
				job->out = buffer;
				job->completion = completion;
				job->next = NULL;
				pthread_mutex_lock(&native_workers.lock);
				if (native_workers.tail)
					native_workers.tail->next = job;
				else
					native_workers.head = job;
				native_workers.tail = job;
				native_workers.queued++;
				pthread_cond_signal(&native_workers.wake);
				pthread_mutex_unlock(&native_workers.lock);
				parked = TRUE;
				if (getenv("HALO_H3_NATIVE_LOG"))
					platform_log("h3 level: native read parked: record %ld", job->record);
			}
		}
	}
	pthread_mutex_unlock(&direct.lock);
	return parked;
}

H3_ALIGN boolean h3_level_direct_read(unsigned long offset, unsigned long size, void *buffer)
{
	unsigned char *out = buffer;
	long lo, hi, k;
	boolean ok = TRUE;
	unsigned long zeroed = offset;      /* (the gaps between ranges are zeros: zeroed up to here) */

	pthread_mutex_lock(&direct.lock);
	if (!direct.made)
	{
		memset(out, 0, size);
		pthread_mutex_unlock(&direct.lock);
		return FALSE;
	}
	/* (the first range that ends past offset: sorted, none overlap) */
	lo = 0;
	hi = direct.range_count;
	while (lo < hi)
	{
		long mid = (lo + hi) / 2;

		if (direct.ranges[mid].offset + direct.ranges[mid].size <= offset)
			lo = mid + 1;
		else
			hi = mid;
	}
	for (k = lo; k < direct.range_count && direct.ranges[k].offset < offset + size && ok; k++)
	{
		struct direct_range const *r = &direct.ranges[k];
		unsigned long start = r->offset > offset ? r->offset : offset;
		unsigned long end = r->offset + r->size < offset + size ? r->offset + r->size : offset + size;

		if (end <= start)
			continue;
		if (start > zeroed)
			memset(out + (zeroed - offset), 0, start - zeroed);
		zeroed = end;
		if (r->kind == _direct_range_in_place && r->memory + (start - r->offset) == out + (start - offset))
		{
			/* (h3vita: the BSP made where it loads - the bytes are there) */
			if (getenv("HALO_H3_HEAP_LOG") || getenv("HALO_H3_DEBUG"))
				platform_log("h3 level: in-place read of %lu at %lu (range %lu+%lu at %p): first word %08lx", end - start, start, r->offset,
					r->size, (void *)r->memory, read32(r->memory));
		}
		else if (r->kind == _direct_range_in_place && (getenv("HALO_H3_HEAP_LOG") || getenv("HALO_H3_DEBUG")))
		{
			platform_log("h3 level: in-place range read ELSEWHERE: %lu at %lu to %p (the range at %p): first word %08lx", end - start, start,
				(void *)(out + (start - offset)), (void *)r->memory, read32(r->memory));
			memcpy(out + (start - offset), r->memory + (start - r->offset), end - start);
		}
		else if (r->kind == _direct_range_memory || r->kind == _direct_range_kept || r->kind == _direct_range_in_place)
			memcpy(out + (start - offset), r->memory + (start - r->offset), end - start);
		else if (r->kind == _direct_range_spilled)
		{
			ok = spill_read(r->pack_offset, start - r->offset, end - start, out + (start - offset));
			if (!ok)
				platform_log("h3 level: the spill's read of %lu bytes at %lu failed", end - start, start);
		}
		else if (r->kind == _direct_range_native_bitmap)
		{
			unsigned long long began = vita_host_time_us();

			ok = native_bitmap_read((long)r->pack_offset, start - r->offset, end - start, out + (start - offset));
			if (getenv("HALO_H3_NATIVE_LOG"))
				platform_log("h3 level: native bitmap read on the cache file thread (blocking): record %lu, %.1f ms", r->pack_offset,
					(vita_host_time_us() - began) / 1e3);
		}
		else
		{
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
			/* (the desktop: the bytes read through a buffer of this function's
			own and copied. The destination may be pages the memory watch has
			write-protected - a texture cache block: a write there faults and is
			let through, but read() into them fails with EFAULT, the file's
			stream then in error; the kit's pixels - the stand-in weapons' -
			were left as they lay, noise. HALO_H3_KIT_READ_DIRECT=1: as before) */
			if (!getenv("HALO_H3_KIT_READ_DIRECT"))
			{
				static unsigned char bounce[0x10000];
				unsigned long done = 0;

				ok = direct.pack && fseek(direct.pack, (long)(r->pack_offset + (start - r->offset)), SEEK_SET) == 0;
				while (ok && done < end - start)
				{
					unsigned long n = end - start - done < sizeof(bounce) ? end - start - done : sizeof(bounce);

					ok = fread(bounce, 1, n, direct.pack) == n;
					if (ok)
						memcpy(out + (start - offset) + done, bounce, n);
					done += n;
				}
			}
			else
#endif
			{
				ok = direct.pack && fseek(direct.pack, (long)(r->pack_offset + (start - r->offset)), SEEK_SET) == 0 &&
					fread(out + (start - offset), 1, end - start, direct.pack) == end - start;
			}
			if (!ok)
			{
				if (direct.pack)
					clearerr(direct.pack);
				platform_log("h3 level: the direct level's read of %lu bytes at %lu from the kit pack failed", end - start, start);
			}
		}
	}
	if (offset + size > zeroed)
		memset(out + (zeroed - offset), 0, offset + size - zeroed);
	pthread_mutex_unlock(&direct.lock);
	return ok;
}

H3_ALIGN void h3_level_direct_unload_named(char const *name)
{
	pthread_mutex_lock(&direct.lock);
	if ((direct.made || direct.prepared) && (!name || !name[0] || !strcasecmp(direct.name, name)))
	{
		platform_log("h3 level: %s: the direct level let go (%lu KB of memory)", direct.name, direct.kept_bytes / 1024);
		direct_ranges_free();
		direct.made = FALSE;
		direct.prepared = FALSE;
		parts_clear();
	}
	pthread_mutex_unlock(&direct.lock);
}

boolean h3_level_direct_loaded(void)
{
	return direct.made;
}

/* whether the direct level loaded is a Halo 3: ODST map's (its view is
wider than Halo 3's: field_of_view.c) */
boolean h3_level_direct_odst(void)
{
	return h3_odst && direct.made;
}

/* whether the map being made (or made last) is a Halo 3: ODST one: the
sandbox's readers (h3_spartan.c) read its render methods by ODST's layout */
boolean h3_level_odst(void)
{
	return h3_odst;
}

boolean h3_level_direct_in_place_range(unsigned char **first, unsigned char **end)
{
	long i;
	boolean found = FALSE;

	*first = *end = NULL;
	/* (a mission made in parts: the first part's image, in place for the
	tag check - h3_level_parts_check_size) */
	if (parts.on && parts.bsp_of_ce[0] != NONE && parts.part[parts.bsp_of_ce[0]].size)
	{
		*first = (unsigned char *)parts.image_link;
		*end = *first + parts.part[parts.bsp_of_ce[0]].size;
		return TRUE;
	}
	pthread_mutex_lock(&direct.lock);
	for (i = 0; direct.made && i < direct.range_count && !found; i++)
	{
		if (direct.ranges[i].kind == _direct_range_in_place)
		{
			*first = direct.ranges[i].memory;
			*end = direct.ranges[i].memory + direct.ranges[i].size;
			found = TRUE;
		}
	}
	pthread_mutex_unlock(&direct.lock);
	return found;
}

/* the armour's emblem made again (emblem_compose's rule), encoded as the level's own map */
long h3_level_menu_emblem_count(void)
{
	return h3_menu_emblems.count;
}

H3_ALIGN boolean h3_level_menu_emblem_bytes(struct h3_menu_appearance const *look, unsigned char **bytes, unsigned long *size, unsigned long *width,
	unsigned long *height, unsigned short *format)
{
	unsigned long colours[3] = { look->emblem_primary, look->emblem_secondary, look->emblem_background_colour };
	unsigned char *rgba = emblem_compose(look->emblem_foreground, look->emblem_background, look->emblem_toggle != 0, colours);
	unsigned short mipmaps;
	boolean encoded;

	if (!rgba)
		return FALSE;
	encoded = image_encode_argb(rgba, h3_menu_emblems.side, h3_menu_emblems.side, bytes, size, format, &mipmaps);
	free(rgba);
	*width = *height = h3_menu_emblems.side;
	return encoded;
}

long h3_level_menu_armor_count(void)
{
	return h3_menu_armor_count;
}

char const *h3_level_menu_armor_path(long index)
{
	return index >= 0 && index < h3_menu_armor_count ? h3_menu_armors[index].path : NULL;
}

/* the player's armour map made again in the colours given (0xRRGGBB, as the tags' and the
profile's: squared for their light, bitmap_change_color's rule), encoded as the level's own */
H3_ALIGN boolean h3_level_menu_armor_bytes(long index, unsigned long primary, unsigned long secondary, unsigned char **bytes,
	unsigned long *size, unsigned long *width, unsigned long *height, unsigned short *format)
{
	struct h3_menu_armor *armor;
	unsigned char *rgba;
	unsigned long i, n;
	unsigned short mipmaps;
	float tints[2][3];
	boolean encoded;
	int c;

	if (index < 0 || index >= h3_menu_armor_count || !h3_menu_armors[index].source)
		return FALSE;
	armor = &h3_menu_armors[index];
	for (c = 0; c < 3; c++)
	{
		float p1 = (float)((primary >> (16 - 8 * c)) & 0xFF) / 255.0f, p2 = (float)((secondary >> (16 - 8 * c)) & 0xFF) / 255.0f;

		tints[0][c] = p1 * p1;
		tints[1][c] = p2 * p2;
	}
	n = armor->w * armor->h;
	rgba = malloc(n * 4);
	if (!rgba)
		return FALSE;
	for (i = 0; i < n; i++)
	{
		unsigned char const *t = armor->source + 5 * i;
		float a = t[3] * (1.0f / 255.0f), b2 = t[4] * (1.0f / 255.0f);

		for (c = 0; c < 3; c++)
		{
			float undyed = t[c] * (2.0f / 255.0f);
			float drawn = undyed * sqrtf((1.0f - a + a * tints[0][c]) * (1.0f - b2 + b2 * tints[1][c]));

			rgba[4 * i + c] = (unsigned char)(drawn > 1.0f ? 255.0f : drawn * 255.0f + 0.5f);
		}
		rgba[4 * i + 3] = 255;
	}
	encoded = armor->argb ? image_encode_argb(rgba, armor->w, armor->h, bytes, size, format, &mipmaps) :
		image_encode(rgba, armor->w, armor->h, bytes, size, format, &mipmaps);
	free(rgba);
	if (!encoded)
		return FALSE;
	*width = armor->w;
	*height = armor->h;
	return TRUE;
}

long h3_level_menu_flash_count(void)
{
	return h3_menu_flash_count;
}

char const *h3_level_menu_flash_path(long index)
{
	return index >= 0 && index < h3_menu_flash_count ? h3_menu_flashes[index].path : NULL;
}

/* a flashing map's texels at a time (its format's bytes with their mips, the caller frees; its
sides and format): FALSE when it has not changed since it was last made (force: made anyway) */
H3_ALIGN boolean h3_level_menu_flash_bytes(long index, float seconds, boolean force, unsigned char **bytes, unsigned long *size,
	unsigned long *width, unsigned long *height, unsigned short *format, float *brightest)
{
	struct h3_menu_flash *flash;
	float tints[3][3], intensity, most = 0.0f, change = 0.0f;
	unsigned char *rgba;
	unsigned long i, n;
	unsigned short mipmaps;
	int j, c;
	boolean encoded;

	if (brightest)
		*brightest = index >= 0 && index < h3_menu_flash_count && !h3_menu_flashes[index].source ? -1.0f : 0.0f;
	if (index < 0 || index >= h3_menu_flash_count || !h3_menu_flashes[index].source)
		return FALSE;
	flash = &h3_menu_flashes[index];
	intensity = h3_menu_curve_at(&flash->intensity_curve, seconds, flash->intensity);
	/* (the storm's wall: its intensity a wave in its range, its channels' colours waves; times
	HALO_H3_MENU_STORM_FLASH (1) - the functions' time HALO_H3_MENU_STORM_FLASH_TIME, tests) */
	if (flash->waves)
	{
		if (getenv("HALO_H3_MENU_STORM_FLASH_TIME"))
			seconds = (float)atof(getenv("HALO_H3_MENU_STORM_FLASH_TIME"));
		if (flash->wave[3].present)
			intensity = flash->wave[3].range[0] + h3_menu_wave_at(&flash->wave[3], seconds) * (flash->wave[3].range[1] - flash->wave[3].range[0]);
		intensity *= env_float("HALO_H3_MENU_STORM_FLASH", 1.0f);
		for (j = 0; j < 3; j++)
		{
			flash->alpha[j] = 1.0f;
			flash->colour[j][0] = flash->colour[j][1] = flash->colour[j][2] = 0.0f;
			if (flash->wave[j].present)
				h3_menu_wave_colour(&flash->wave[j], seconds, flash->colour[j]);
		}
	}
	for (j = 0; j < 3; j++)
	{
		float alpha = h3_menu_curve_at(&flash->alpha_curve[j], seconds, flash->alpha[j]);

		for (c = 0; c < 3; c++)
		{
			tints[j][c] = flash->colour[j][c] * alpha * intensity * flash->exposure * flash->extinction[c];
			if (tints[j][c] > most)
				most = tints[j][c];
			change += fabsf(tints[j][c] - flash->made[j][c]);
		}
	}
	if (brightest)
		*brightest = most;
	if (flash->made_once && !force && change <= 0.002f * (most > 0.05f ? most : 0.05f))
		return FALSE;
	n = flash->w * flash->h;
	rgba = malloc(n * 4);
	if (!rgba)
		return FALSE;
	for (i = 0; i < n; i++)
	{
		unsigned char const *t = flash->source + 3 * i;

		for (c = 0; c < 3; c++)
		{
			float light = (t[0] * tints[0][c] + t[1] * tints[1][c] + t[2] * tints[2][c]) * (1.0f / 255.0f), drawn;

			/* (the wall's source texels are kept drawn - their square the light) */
			if (flash->waves)
				light = ((float)t[0] * t[0] * tints[0][c] + (float)t[1] * t[1] * tints[1][c] + (float)t[2] * t[2] * tints[2][c]) * (1.0f / 65025.0f);

			/* (bitmap_product_write's: added in the square-root frame over the sky's light) */
			drawn = light <= 0.0f ? 0.0f : flash->background >= 0.0f ? sqrtf(flash->background + light) - sqrtf(flash->background) : sqrtf(light);
			rgba[4 * i + c] = (unsigned char)(drawn > 1.0f ? 255.0f : drawn * 255.0f + 0.5f);
		}
		rgba[4 * i + 3] = 255;
	}
	encoded = flash->argb ? image_encode_argb(rgba, flash->w, flash->h, bytes, size, format, &mipmaps) :
		image_encode(rgba, flash->w, flash->h, bytes, size, format, &mipmaps);
	free(rgba);
	if (!encoded)
		return FALSE;
	memcpy(flash->made, tints, sizeof(tints));
	flash->made_once = TRUE;
	*width = flash->w;
	*height = flash->h;
	return TRUE;
}

boolean h3_level_image_encode(unsigned char *rgba, unsigned long w, unsigned long h, unsigned char **out,
	unsigned long *out_size, unsigned short *format, unsigned short *mipmaps)
{
	return image_encode(rgba, w, h, out, out_size, format, mipmaps);
}

unsigned char *h3_level_bump_p8_make(unsigned char const *rgba, unsigned long w, unsigned long h, unsigned long *size,
	unsigned short *mipmaps)
{
	return bump_p8_make(rgba, w, h, size, mipmaps);
}


