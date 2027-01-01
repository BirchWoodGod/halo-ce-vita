/*
H3_LEVEL.H

A Halo 3 level played by this engine (h3_level.c) straight from the
player's own MCC Halo 3 map (guardian.map, riverworld.map, zanzibar.map ...
with shared.map beside it), as a Halo 2 level is (h2_level.h, "a level with
no file"): nothing is written anywhere. As the level loads, its tags are
made in memory, into the tag cache - its structure BSP's render geometry
(the clusters' and the instanced geometry's) and collision, its lighting as
this engine's lightmaps, its bitmaps, its render methods as environment and
transparent shaders, its sky and ocean - with the player, his weapons and
the game's globals from the kit Halo 2's levels use (h2kit.pack, made once
per card from the player's Halo CE map). What the engine reads of the level
as a file (the BSP, the pixels, the kit's data) is served from memory and
the kit's pack by h3_level_direct_read. PC only for now (HALO_H3_LEVELS=1);
on the Vita the calls below are stubs that say no.
*/

#ifndef __H3_LEVEL_H
#define __H3_LEVEL_H

#include "cseries.h"

/* ---------- constants */

enum
{
	H3_LEVEL_WHY_SIZE = 192,
	/* the make's version (the header's 0x704: what made the level's tags and tables - everything of a made level
	but the modules below, which have versions of their own) */
	H3_LEVEL_MAKE_VERSION = 37,  /* (29: a product's detail read over its footprint, h3_footprint.inc;
	30: a round's impact effects by Halo 3's material chain, the water's its crossing's; 31-33: the PS Vita's
	make - its pixel pack, tag image and bind -, which lives in warthog-vita. Numbers never go back, so main kept 33 with
	the make of 30; 34: the sky dome's bake - its self-illumination, its light probe's light, the triangles under its
	rim -, the Vita's make with it; 35: a halogram's still plasma, Hugetowers' shield dome; 36: a single-cluster
	level's surfaces past a frame's budget ordered broad ones first, Koi Swamp; 37: the bots' navigation takes a short
	steep face only under a floor, h3_level_nav.inc) */
	/* A made level's modules (h3_level.c's "the made level's modules"): each one's key is the source map's, the
	settings', its own version's and the keys of the modules it is made from, so a change to one maker is a new
	version of that module alone and of the modules made from it - a level made before is taken but for those.
	Raise the version of the module whose maker changed what it makes: */
	H3_LEVEL_BSP_VERSION = 1,       /* the BSP's bytes (bsp_write: collision, navigation, surfaces, clusters). Kept at 1
	through the make's 36 and 37 (the surfaces' order, the bots' navigation): a raise makes the Vita's picker ask for every
	level sent before it to be sent again (port/vita/setup/setup_games.c) */
	H3_LEVEL_BITMAPS_VERSION = 1,   /* the bitmaps' maker: the pixel pack's plain bitmaps, the read's made ones */
	H3_LEVEL_LIGHT_VERSION = 1,     /* the light: the bake, the exposure, the lit blends, the lightmaps */
	/* (a shield shader's padding, 0x40: Halo 3's colours of it follow, a hit's then the overshield's) */
	H3_SHIELD_LOOK_MARK = 0x68337368,
};

/* ---------- structures */

struct h3_level_build_result
{
	long tag_count;
	long kit_tag_count;
	long bsp_bytes;
	boolean too_big;            /* the tags and BSP more than the room */
	boolean tags_overflowed;    /* (too big: the tags alone ran past the room) */
	long tag_bytes;
	long bitmap_bytes;
	long native_bitmaps;         /* (HALO_H3_NATIVE_BITMAPS) bitmaps read from the map where they are used */
	long native_bitmap_bytes;    /* their pixels' bytes as made there (none kept) */
	long lightmap_bytes;
	long surfaces;
	long vertices;
	long materials;
	long clusters;
	long instances;
	long instances_left_out;
	long instances_lightmapped;
	long instances_vertex_lit;    /* (instances lit by their per-vertex light, a texel block a triangle) */
	long instances_vertex_averaged; /* (a level made again to fit: instances lit by their per-vertex light averaged, a patch) */
	long object_instances;
	long model_vertices;
	long sceneries;
	long models;
	unsigned long heap_peak;
	unsigned long long microseconds;
	char why[H3_LEVEL_WHY_SIZE];
};

/* ---------- prototypes/H3_LEVEL.C: a level with no file */

/* whether Halo 3 maps are played (HALO_H3_LEVELS=1; PC only) */
boolean h3_level_direct_enabled(void);

/* (h3up) Halo 3's own folder, as Halo 2's (h2_level.h's H2_MAPS_FOLDER): the
player's MCC Halo 3 maps with their shared.map and info\ - Halo 2's MCC maps
have a shared.map of their own, so the two games' maps cannot share the maps
folder. The maps folder is looked at when a map is not here (a desktop set up
before). Looked at only with HALO_H3_LEVELS on */
#define H3_MAPS_FOLDER "d:\\maps_halo3\\" /* (the fork: Halo 3 mode's folder, halo2_mode.h) */
/* the folder Halo 3's map `name` is in: H3_MAPS_FOLDER if it is there, else
the maps folder */
char const *h3_maps_directory_of(char const *name);
/* the level's map `name` opened again (h3_cache.h), by the name its scenario
or file's stem gives (h3\<name>): an MCC Workshop level's own map, in its
item's folder, when name is the level made from it; else
h3_cache_open(h3_maps_directory_of(name), name). NULL and why if not */
struct h3_cache;
struct h3_cache *h3_level_map_open(char const *name, char *why, long why_size);

/* (cache_files.c, a direct Halo 3 level made) the tag cache room it came to,
kept in memory (no file): the next prepare of that level writes it at the
header's 0x730 so the level is made at once in the tag cache it needs, not
first in the fixed one and again in the large (Guardian: 25.7 MB of tags) */
void h3_level_direct_room_remember(char const *name, unsigned long room);
/* (map_loaders.c's resolve) the level maps_directory/name.map named, to be
made as it loads: its header made for the loader's slot, path (path_size)
the MCC map's own; FALSE and why if it cannot be */
boolean h3_level_direct_prepare(char const *maps_directory, char const *name, char *path, long path_size, char *why,
	long why_size);
/* (cache_files_windows.c) the header (0x800 bytes) of the direct level
prepared for name, if one was */
boolean h3_level_direct_header(char const *name, void *header);
/* (cache_files.c, where the tag data would be read) the level's tags made
into the tag cache at tags (room bytes, linked where they lie), its header
made whole into header; FALSE and why if not */
boolean h3_level_direct_make(char const *name, unsigned char *tags, unsigned long room, void *header, char *why,
	long why_size);
/* (the cache file thread) size bytes at offset of the level's virtual file
into buffer (zeros where it holds nothing) */
boolean h3_level_direct_read(unsigned long offset, unsigned long size, void *buffer);
/* (the cache file thread, a read not blocking) a read of a native bitmap's
pixels (HALO_H3_NATIVE_BITMAPS) given to the native workers, which make it
into buffer and set completion as the thread would
(cache_file_request_finish): TRUE if parked so */
boolean h3_level_direct_park(unsigned long offset, unsigned long size, void *buffer, void *completion);
/* the load's progress on Halo 3's loading screen (h2_loading.c; h3_level.c
says how): the make's steps' ends as shares of the make's part of the bar
(H3LP_SETUP..), that part's end - an MCC map's, its native bitmaps' wait after
it, or one without -, and the bar before the first frame. h3_load_step: a
step begun (any thread) toward its end over about ms, from the bar or from
`from` if past it (what: its name for the log, NULL: the same step);
h3_load_make_step: the same in the make's shares; h3_load_step_part: a
step's work counted, the bar on by it; h3_load_progress: the bar
(0..1, -1: no load counted); begun as the screen goes up, ended - the steps'
times logged - as it goes */
#define H3LP_SETUP 0.20f
#define H3LP_READ 0.30f
#define H3LP_GATHER 0.31f
#define H3LP_LIGHT 0.32f
#define H3LP_SKY 0.33f
#define H3LP_WEAPONS 0.48f
#define H3LP_VEHICLES 0.49f
#define H3LP_CHARACTERS 0.50f
#define H3LP_PLAYERS 0.56f
#define H3LP_EFFECTS 0.62f
#define H3LP_GATHERED_AGAIN 0.90f
#define H3LP_SANDBOX 0.97f
#define H3LP_MAKE_WITH_BITMAPS 0.72f
#define H3LP_MAKE_ALONE 0.80f
#define H3LP_FIRST_FRAME 0.90f
void h3_load_progress_begin(void);
void h3_load_step(char const *what, float from, float to, float ms);
void h3_load_make_step(char const *what, float to, float ms);
/* (the step's work counted) the bar at least `done` (0..1) of the step's way, the rest over about ms */
void h3_load_step_part(float done, float ms);
float h3_load_make_done(void);
float h3_load_progress(void);
void h3_load_progress_end(char const *name);
/* (h2_loading.c) the first frame next: the bar at H3LP_FIRST_FRAME, a frame of the screen shown now */
void h3_loading_first_frame_shown(void);
/* (scenario.c, the game thread) a structure BSP of a direct Halo 3 level
loaded: its native bitmaps asked of the texture cache, not waited for */
void h3_level_native_bitmaps_warm(void);
/* the direct level let go if it is the one named (NULL or "": whichever) */
void h3_level_direct_unload_named(char const *name);
/* whether the level loaded now is a direct Halo 3 one */
boolean h3_level_direct_loaded(void);
/* Halo 3's team colours, the multiplayer globals' (0..1 each; count 0: not read) */
extern float h3_level_team_colours[8][3];
extern int h3_level_team_colour_count;
/* whether that level is a Halo 3: ODST map's */
boolean h3_level_direct_odst(void);
/* whether the map being made (or made last) is a Halo 3: ODST one */
boolean h3_level_odst(void);

/* a made level's Halo 3 water (shader_water, the map's own values): its
options (the water template's categories), parameters and animation periods,
and the maps this engine's water shader has no slot for. The shader's own
slots hold the wave slope sheet (ripple map: the slope array's slices, 4
across), the water colour texture (base map) and the environment cube
(reflection map) */
struct h3_level_water
{
	long shader_tag;                 /* its shader's tag index in the made level */
	long foam_tag, shape_tag;        /* bitmap tag indices, NONE */
	int waveshape, watercolor, reflection, refraction, bankalpha, global_shape, foam;
	float slices;
	float wave_xform[4], slope_xform[4], foam_xform[4], foam_detail_xform[4];   /* scale x y, offset x y */
	float time_warp_period, time_warp_aux_period;                              /* seconds a cycle; 0 still */
	float slope_scroll[2], foam_scroll[2], foam_detail_scroll[2];              /* repeats a second */
	float slope_range[2], detail_slope_scale[3], detail_slope_steepness;
	float wave_height, wave_height_aux, wave_visual_damping_distance, minimal_wave_disturbance;
	float water_color_pure[3], watercolor_coefficient, water_diffuse[3], water_murkiness;
	float fresnel_coefficient, reflection_coefficient, sunspot_cut, shadow_intensity_mark;
	float refraction_texcoord_shift, refraction_extinct_distance, refraction_depth_dominant_ratio;
	float bankalpha_infuence_depth, globalshape_infuence_depth, foam_height, foam_pow;
	float base_map[6];               /* the colour and shape maps' coordinates of a world x y: u = [0] x + [1] y + [2], v = [3] x + [4] y + [5] */
	boolean base_map_fitted;
	boolean base_map_vertices;       /* its vertices hold their own coordinates in the colour and shape maps (the pass reads them from each vertex) */
	float exposure;
	float light[3];                  /* the lightmap's light on it (the lightprobe's first coefficient, its water vertices' mean) */
	float cube_mips;                 /* its environment map's mip levels under the first (the reflection's most blur) */
	int cube_curve;                  /* its environment map's gamma curve (the bitmap's 0x15: 3 linear, else gamma), -1 none */
};

/* the water of a made level's shader tag, NULL if it is not one */
const struct h3_level_water *h3_level_water(long shader_tag_index);
/* (scene_packs.c's clear of the tag cache's free room before the BSP is
read) the range of the tag cache a made level's BSP already lies in - served
from there when the loader reads it -: FALSE if none */
boolean h3_level_direct_in_place_range(unsigned char **first, unsigned char **end);

/* (tests, HALO_H3_COLLISION_LOG=1) the collision surfaces the map gave the
level made last: a point on each, its normal, the placement of instanced
geometry it belongs to (NONE: the level's own), the map's surface flags,
its corners and material, how far its farthest corner is from the point,
and whether the point just in front of it is in the solid of the map's own
collision BSP; the count */
struct h3_level_collision_sample
{
	float point[3], normal[3], across;
	long piece;
	unsigned char flags, corners, front_solid;
	short material;
};
long h3_level_collision_samples(struct h3_level_collision_sample const **samples);

/* the main menu's sky explosions (fx_explosion_*: their channels flash by functions of time the
make cannot play): how many maps flash, each one's bitmap tag path, and its texels at a time - its
format's bytes with their mips (the caller frees) -, FALSE when unchanged since last made */
/* (h3_menu_scene.c) the main menu's storm's model as made: a part's vertices at rest (the model's
space, before its scale) and each one's node - its rings turn each at its own rate. The model is
the level's model'th, the part its part'th */
void h3_menu_scene_storm_part(long model, long part, float scale, long vertex_count, float const *rest, unsigned char const *nodes);
/* (an object of the main menu's scene held at a marker of its sky: its name, its place, its axes - forward, left, up) */
void h3_menu_scene_held(char const *name, float const *position, float const *basis);
/* (h3_menu.c) the same, for the lobbies' actors: an actor held at a marker is shown or hidden where it stands */
void h3_menu_actor_held(char const *name, float const *position);
long h3_level_menu_flash_count(void);
char const *h3_level_menu_flash_path(long index);
boolean h3_level_menu_flash_bytes(long index, float seconds, boolean force, unsigned char **bytes, unsigned long *size,
	unsigned long *width, unsigned long *height, unsigned short *format, float *brightest);

/* (h3vita) the level's image codecs, for the maps h3_spartan.c makes of a
Halo 3 model's (the sandbox's weapons, vehicles and arms): an RGBA image
with power-of-two sides encoded with its mips - DXT5 if any texel is not
opaque, else DXT1 - the bytes in *out (the caller frees), its format (14 or
16) and mip count; rgba is worked in place */
boolean h3_level_image_encode(unsigned char *rgba, unsigned long w, unsigned long h, unsigned char **out,
	unsigned long *out_size, unsigned short *format, unsigned short *mipmaps);
/* a normal map (RGBA: x, y about 128) as this engine's P8 bump with its mips,
swizzled (format 17; the caller frees); NULL if the sides are not powers of two */
unsigned char *h3_level_bump_p8_make(unsigned char const *rgba, unsigned long w, unsigned long h, unsigned long *size,
	unsigned short *mipmaps);

/* the sandbox's made maps in the level's pixel pack (h3_level.c: "a level's
pixels built ahead"). A made map's key is its maker's (h3_spartan.c);
mode: 0 no pack, 1 a pack is read (h3_level_pixel_memo_take: TRUE and the
made map's record and place in the pack when it has the key - nothing is
read, made or held for it), 2 a pack is written (h3_level_pixel_memo_note:
a made map's bytes kept under its key, their sum set in memo;
h3_level_pixel_memo_check: the same map as it goes to the level's file -
changed since, its note is taken back). h3_level_pixel_memo_put: a taken
map's bytes made a range of the level's virtual file at the stream's end, as
the made pixels would have been put: their offset */
enum { H3_PIXEL_MEMO_KEY_SIZE = 16, H3_PIXEL_MEMO_AUX_SIZE = 240 };
struct h3_pixel_memo
{
	char name[64];              /* the made map's own (H3_SPARTAN_NAME_SIZE) */
	unsigned short width, height, format, mipmaps;
	unsigned long size, pack_offset, sum;
	/* (what else its maker found on the way and the make needs: an effect
	sheet's sizes and palette rows, h3_effects.inc) */
	unsigned long aux_size;
	unsigned char aux[H3_PIXEL_MEMO_AUX_SIZE];
};
int h3_level_pixel_memo_mode(void);
/* whether a level is made as the Vita makes it: on the Vita always; elsewhere
with HALO_H3_VITA_MAKE=1 (a PC making the Vita's level files from the
player's maps: the Vita's texture tier, its caps, the passes and parts it
does without - h3_level.c's list, "the Vita's make on a PC") */
boolean h3_level_vita_make(void);
/* the check a compiled level's manifest gives of its source map (its size and a sum of parts of it: the first 64 KB,
4 KB at each megabyte, the last 4 KB); FALSE if the map cannot be read */
boolean h3_level_vita_map_check(char const *path, unsigned long *size, unsigned long *check);
unsigned long h3_level_pixel_memo_sum(void const *bytes, unsigned long size);
boolean h3_level_pixel_memo_take(unsigned char const *key, struct h3_pixel_memo *memo);
void h3_level_pixel_memo_note(unsigned char const *key, struct h3_pixel_memo *memo, unsigned char const *pixels);
void h3_level_pixel_memo_check(unsigned char const *key, struct h3_pixel_memo const *now, unsigned char const *pixels);
unsigned long h3_level_pixel_memo_put(void *stream, unsigned long pack_offset, unsigned long size);
/* a taken map's bytes read from the pack (a check that sums a made map's
pixels - nothing keeps them); FALSE if they cannot be */
boolean h3_level_pixel_memo_read(unsigned long pack_offset, unsigned long size, void *out);
/* (h3_weapons.c) the sandbox's models' pieces in the same pack, the same
way: a piece's key its maker's, its bytes what it made (h3_weapons.c says
what they hold), mode as above (0 also with HALO_H3_PIXEL_PACK_MODELS=0);
h3_level_piece_memo_withdraw: a noted piece taken back (the build changed
what was made after it was noted) */
int h3_level_piece_memo_mode(void);
boolean h3_level_piece_memo_take(unsigned char const *key, struct h3_pixel_memo *memo);
void h3_level_piece_memo_note(unsigned char const *key, struct h3_pixel_memo *memo, void const *bytes);
void h3_level_piece_memo_withdraw(unsigned char const *key, char const *why);

/* (h3_memory.c) the process's address space logged: its mapped total, the
Xbox window's part, the C heap's, the largest free range ("h3 memory: when:");
HALO_H3_MEMORY_LOG=0 off, =2 with the largest mappings */
void h3_memory_report(char const *when);
void h3_memory_figures(unsigned long *mapped_kb, unsigned long *largest_free_kb, unsigned long *heap_in_use_kb);
/* the main menu's lobby characters' idles (h3_menu_characters.c): h3_level.c hands over each
posed character's model (the level's h3\instances\model N), its idle's frames - each node's
way from rest (frame_count x node_count x 7: a move, then a turn i j k w) and its place in the
model's space -, each made part's vertices before the pose with their four nodes and weights
(NULL: a part not posed), and what is held at a marker of it; the front end plays the idle
on the model's vertices while the character's lobby is open (scene: the main menu's row) */
void h3_menu_characters_reset(void);
long h3_menu_character_new(char const *name, long model, float scale, long node_count, long frame_count, float const *skins, float const *posed);
/* (a character's second idle - the appearance panes' card's -, its frames as the first's) */
void h3_menu_character_card_pose(long character, long frame_count, float const *skins, float const *posed);
void h3_menu_character_part(long character, long vertex_count, float const *rest, unsigned char const *nodes, unsigned char const *weights,
	int region, int permutation);
/* (a player's character's armour choices, as its model stores them: species 0 the Spartan, 1 the
Elite; region 0 helmet, 1 left shoulder, 2 right shoulder, 3 chest; the first told is the default) */
void h3_menu_character_permutation(long species, int region, short stored, char const *name);
void h3_menu_character_drop(long character);
void h3_menu_character_held(char const *holder, int node, float const *own, float const *holder_position, float const *holder_axes,
	float holder_scale, float const *first_position);
void h3_menu_characters_update(unsigned long milliseconds, short scene);
/* the lobbies' lights (the scenario's light placements; set: 1 the custom games lobby's, 2 the
campaign's, 3 the appearance screen's, 4 another's): h3_level.c hands them over, h3_object_light.c
asks for the one an object stands in - the nearest of sets 1 to 3 within reach; travel: the
way its light goes */
/* the player's armour maps (the custom games lobby's Spartan's and Elite's), made again in other
colours: their tags' paths in the level, and one's bytes as the level's own map's */
long h3_level_menu_armor_count(void);
char const *h3_level_menu_armor_path(long index);
boolean h3_level_menu_armor_bytes(long index, unsigned long primary, unsigned long secondary, unsigned char **bytes, unsigned long *size,
	unsigned long *width, unsigned long *height, unsigned short *format);
struct h3_menu_appearance;
/* (the armour's emblem likewise; the emblems the sheet holds - a foreground's or a background's index) */
long h3_level_menu_emblem_count(void);
boolean h3_level_menu_emblem_bytes(struct h3_menu_appearance const *look, unsigned char **bytes, unsigned long *size, unsigned long *width,
	unsigned long *height, unsigned short *format);
void h3_menu_character_lights_reset(void);
void h3_menu_character_light_add(short set, float const position[3], float const travel[3]);
short h3_menu_character_light_at(float x, float y, float z, float travel[3]);

/* the player's look as the settings' appearance screens choose it (h3_menu.c keeps it, with the
profile) and the lobby characters wear it (h3_menu_characters.c / h3_level.c): the front end
calls h3_menu_appearance_set when it is read or changed - the custom games lobby's Spartan and
Elite (and what the appearance screen shows) take it at once. Colours 0xRRGGBB; an emblem image
is an index into the emblem sheets; a permutation is an index into the region's list (0: base).
Regions: 0 helmet, 1 left shoulder, 2 right shoulder, 3 chest/body. */
struct h3_menu_appearance
{
	long species; /* 0 Spartan, 1 Elite */
	unsigned long primary, secondary, detail;
	long emblem_foreground, emblem_background;
	long emblem_toggle; /* nonzero: the foreground's second layer off */
	unsigned long emblem_primary, emblem_secondary, emblem_background_colour;
	long permutations[2][4]; /* [species][region] */
};
void h3_menu_appearance_set(struct h3_menu_appearance const *appearance);
long h3_menu_appearance_permutation_count(long species, long region);
char const *h3_menu_appearance_permutation_name(long species, long region, long index);

/* the appearance panes' card's 3D character (h3_menu_characters.c). The front end calls it ONCE a
frame while it draws an appearance pane (the appearance pane and its ARMOR / COLORS / EMBLEM
sub-screens), after the card's field and frame are drawn and before the card's 2D emblem, with
the card's picture rectangle - inside its frame, above its lower band - in the pixels the
interface's quads are drawn in (x right, y down, from the 3D view's viewport's corner), and the
species shown (0 Spartan, 1 Elite). It draws the rectangle's backdrop and the player's character
of that species in the look last set (h3_menu_appearance_set), in true colours (after the frame's
screen effect), and leaves the render state as the interface's next quad sets it. It draws
nothing when the characters are not lit per pixel (HALO_H3_MENU_PIXEL_LIGHT=0, the Vita) or
HALO_H3_MENU_CARD=0: the card stays as the interface drew it. */
void h3_menu_appearance_card_draw(float x0, float y0, float x1, float y1, long species);
/* (the card's backdrop picture - the appearance scene's matte, made a texture by h3_menu.c -, how much of the
texture is the picture across and down, and the picture's width over its height; NULL: a gradient) */
struct bitmap_data;
void h3_menu_appearance_card_matte(struct bitmap_data *bitmap, float across, float down, float aspect);
/* (h3_frame.c, before Halo 3's frame pass) the open lobby's characters drawn into the frame's light */
void h3_menu_characters_draw(void);

/* the campaign tells the front end a mission is under way (its name as in levels\solo: "030_outskirts";
the difficulty 0..3): kept with Halo 3's profile, the main menu then shows RESUME SOLO GAME, which
starts that mission at that difficulty. The menus call it when they start a mission, h3_campaign.c as each
mission begins. */
void h3_menu_campaign_saved(char const *mission, short difficulty);
/* the front end's settings as the game takes them (h3_menu.c; the profile's file is read when first
asked): whether subtitles are shown (SUBTITLES: automatic and enabled yes - this mode showed them
always -, disabled no), and whether the crouch button toggles (CROUCH BEHAVIOR: toggle) */
boolean h3_menu_subtitles_shown(void);
boolean h3_menu_crouch_toggles(void);

#endif
