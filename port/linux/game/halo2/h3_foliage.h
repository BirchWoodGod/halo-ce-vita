/*
H3_FOLIAGE.H

A Halo 3 level's decorators - the grass tufts, ivy and bush clumps, ferns, leaf litter, vines, small rocks and rubbish
each structure BSP scatters over its ground - drawn as Halo 3 draws them (as the original game was seen to draw
them): every set of the BSP, each placement's own mesh variant, place, turn, size and colour, faded and cut by its
set's distances, alpha tested, instanced.

Its parts:
- h3_foliage_make.inc (in h3_level.c, the level's make): the sets, their meshes and textures (the rfix4 store's), every
  group's placements, kept for the BSP they are of;
- h3_foliage.c (the engine's side, each frame of the player's window): the camera, the sun, the bake's exposure, the
  switch; it asks h3_foliage_make.inc's h3_foliage_level_frame for the frame's draws;
- h3_foliage_gl.inc (in d3d8_gl.c): the meshes and placements in GL buffers, one program, the draws.
- h3_foliage_bgfx.inl (in d3d8_bgfx.inl): the same draws by bgfx, the meshes and placements in float textures.

HALO_H3_FOLIAGE_ROUND1=0: none of it (the earlier level: the four named sets baked as geometry, no fade). The earlier
baked sets are also kept where this draw cannot run: no GL side (Vita, GXM), a GL without 4.5,
or the frame pass off (HALO_H3_FRAME=0). Split screen draws them in every window.
*/

#ifndef H3_FOLIAGE_H
#define H3_FOLIAGE_H

enum
{
#if defined(HALO_VITA)
	/* (the Vita draws no decorators - h3_foliage.c - and plays one-BSP levels: one slot, not 32 - 490 KB less of its
	static memory; a level of more BSPs made on the Vita keeps its last BSP's sets) */
	H3_FOLIAGE_SLOTS = 1,
#else
	H3_FOLIAGE_SLOTS = 32,             /* (a slot a structure BSP of the map) */
#endif
	H3_FOLIAGE_MAXIMUM_SETS = 64,
	H3_FOLIAGE_MAXIMUM_VARIANTS = 16,
	H3_FOLIAGE_VERTEX_FLOATS = 8,      /* position xyz, texture coordinate uv; the mesh normal xyz (unit, 0 unknown) */
	H3_FOLIAGE_INSTANCE_FLOATS = 12,   /* position xyz, size; orientation quaternion xyzw (unit); 1 1 1, weight */
};

/* the set's render shader (the decorator set's own field) */
enum
{
	_h3_foliage_shader_wind = 0,       /* wind + dynamic lights */
	_h3_foliage_shader_still,          /* still + dynamic lights */
	_h3_foliage_shader_still_unlit,    /* still + no lights */
	_h3_foliage_shader_sun,            /* still + sun only */
	_h3_foliage_shader_wavy,           /* wavy + dynamic lights */
	_h3_foliage_shader_shaded,         /* shaded + dynamic lights */
};

/* one draw of the frame: a set's variant's placements first .. first + count - 1 */
struct halo_h3_foliage_draw
{
	int set;
	int variant;
	long first, count;
};

/* a set as the GL side draws it */
struct halo_h3_foliage_set
{
	int texture_id;                    /* (the texture store's texture id, its generation the frame's; -1: none) */
	int texture_linear;                /* 1: the texture read as linear light (an sRGB / linear map), 0: about gamma 2 (the 360's curve) */
	int two_sided;
	int shader;
	float fade_start, fade_end;
	float shaded_dark, shaded_bright;
	long variant_first[H3_FOLIAGE_MAXIMUM_VARIANTS], variant_count[H3_FOLIAGE_MAXIMUM_VARIANTS];   /* (vertices: triangles x 3) */
};

/* the frame's values for the GL side */
struct halo_h3_foliage_frame
{
	int slot;
	unsigned long generation;          /* (the slot's data's: a new one is uploaded again) */
	unsigned long texture_generation;  /* (the texture store's) */
	float world_to_clip[16];           /* (row r at r x 4, as modern_lighting_scene.c makes it: D3D clip = M p) */
	float camera[3];
	float fade_factor;                 /* (1.274, as Halo 3's) */
	float sun[3];                      /* (toward the sun) */
	float sun_colour[3];               /* (the sun sets' sun colour - inferred source, not yet confirmed) */
	float bake_exposure;               /* (the level's lightmap's - the frame holds the root of light x it) */
	float display_scale;               /* (1 with the frame pass, 0.5 without - split screen) */
	int debug;
	int front_clockwise;               /* (one-sided sets: which winding faces out) */
	/* the frame's wind, for the "wind" sets (h3_foliage_make.inc's foliage_wind_frame; all 0: still) */
	float wind_bend[2];                /* (world x, y: the tag's bend at the wind's speed, along the wind) */
	float wind_oscillation;            /* (the tag's oscillation at the wind's speed) */
	float wind_frequency;              /* (the tag's frequency at the wind's speed) */
	float wind_phase;                  /* (game seconds) */
	float wind_gust;                   /* (1 / the tag's gust size: the noise's repeats a world unit) */
	float wind_scroll[2];              /* (the noise's offset: carried along the wind) */
	int wind_texture_id;               /* (the gust noise - the texture store's id, the frame's generation; -1: none) */
	int wind_measured;                 /* (1: the original's program - bend plus the signed noise times the oscillation, the bent
	                                      vertex's height shortened; 0: the earlier stand-in, HALO_H3_FOLIAGE_WIND_R2=1) */
	int set_count;
	struct halo_h3_foliage_set const *sets;
	/* the slot's data (uploaded when generation is new) */
	float const *vertices;
	long vertex_count;
	float const *instances;
	long instance_count;
	/* each placement's baked light (rgb, linear, as Halo 3's), uploaded when light_serial is new */
	float const *light;
	unsigned long light_serial;
	int draw_count;
	struct halo_h3_foliage_draw const *draws;
};

/* (d3d8_gl.c, NULL elsewhere) the frame's decorators drawn into the frame's targets */
extern void (*halo_h3_foliage_draw)(struct halo_h3_foliage_frame const *frame);
/* (d3d8_gl.c) every slot's GL buffers let go */
extern void (*halo_h3_foliage_release)(void);
/* (d3d8_gl.c, NULL elsewhere) whether the GL side can draw at all: a 4.5 core context (not the legacy path) */
extern int (*halo_h3_foliage_capable)(void);

/* (h3_foliage.c) whether the instanced decorators are on: HALO_H3_FOLIAGE_ROUND1 (1) */
int h3_foliage_round1(void);
/* (h3_foliage.c) whether the instanced draw can run for a level made now: the switch on,
the GL side there and able, the frame pass on, one window. FALSE: the make keeps the earlier baked decorators */
int h3_foliage_draw_possible(void);

/* (h3_foliage_make.inc, the engine's frame) the view: draws what it sees. Called by h3_foliage.c */
struct h3_foliage_view
{
	float world_to_clip[16];
	float camera[3];
	float planes[6][4];                /* (inside: a x + b y + c z + d >= 0) */
	float sun[3];
	float sun_colour[3];
	float bake_exposure, display_scale;
	float seconds;                     /* (game time: the wind's) */
	int debug;
};
void h3_foliage_level_frame(struct h3_foliage_view const *view);

/* (render.c through halo2_hooks.h: after the level's opaque surfaces, before its transparent ones) */
void h3_foliage_render(int primary);

#endif
