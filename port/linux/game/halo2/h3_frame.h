/*
H3_FRAME.H

A Halo 3 level's frame (h3_frame.c): what Halo 3 does to every frame after
its surfaces are lit - its atmosphere between the eye and each surface, its
exposure, its bloom and its tone curve -, the one pass between the game's
frame and the PC's renderer (OpenGL: d3d8_gl.c; bgfx: h3_frame_bgfx.inl).
NULL on the Vita and the null build: no pass there, the level drawn as
before.
*/
#ifndef H3_FRAME_H
#define H3_FRAME_H

/* Halo 3's atmosphere setting as its compute_scattering reads it
(atmosphere.fx; h3_level.c's struct atmosphere) */
struct halo_h3_frame_atmosphere
{
	int on;
	float sun[3], sun_intensity[3];
	float rayleigh[3], mie[3], rayleigh_theta[3], mie_theta[3];
	float sea_level, rayleigh_height, mie_height, g, distance_bias, maximum_thickness;
};

/* the sky model's distance by elevation, for a sky pixel's atmosphere: bins of 5 degrees from -30 to 90 */
#define H3_SKY_RADIUS_BINS 24

struct halo_h3_frame_parameters
{
	int viewport[4];                /* (x, y, width, height in the frame) */
	float camera[3];                /* the eye, world */
	float corner[4][3];             /* the world vector a unit of view depth: the view's left bottom, right bottom, left top, right top */
	float z_near, z_far;
	struct halo_h3_frame_atmosphere level, sky;
	int sky_inscatter;              /* the sky's pixels drawn as the sky setting's inscatter alone (no sky model: Guardian); 2: the
	                                   sky's pixels through the sky setting's atmosphere to sky_radius (the model's maps made without it).
	                                   3: drawn in their layers' own air, only the level's edge pixels treated */
	float sky_radius[H3_SKY_RADIUS_BINS];
	float bake_exposure;            /* the exposure the frame's light was made at (the lightmap's) */
	float sky_bake_exposure;        /* the exposure the sky's pixels were made at */
	float exposure;                 /* the exposure this frame is shown at */
	float bloom_point, bloom_inherent, bloom_intensity;
	float bloom_colors[3][3];       /* small, medium, large */
	float effects_bloom;            /* the light the effects add, times this more, into the bloom's source (0: as before) */
	float tone[4];                  /* the tone curve: its white (the clamp), linear, quadratic, cubic */
	float display_power;            /* the display's encode: the frame's light to this power */
	/* (display_power -3, the Xbox 360's output: its display ramp's exponent, 1 / (the brightness setting's scale x 1.95)
	- h3_frame_display_ramp; [1] > 0: that ramp re-encoded as the 360 sends it to a BT.709 television) */
	float ramp[2];
	float meter_center;             /* the exposure meter's weight toward the view's middle (0 even) */
	int debug;
	/* (Halo 3: ODST's VISR, hud_camera_nightvision: on, the radius its
	outlines fade by (on foot), their color and intensity (the
	environment's) */
	float visr[4];                  /* on, radius */
	float visr_color[4];
	/* (an area screen effect, sefc, applied to the finished frame - the
	main menu's "ui" effect over its lobbies: on, desaturation, gamma
	reduce, gamma enhance; its color filter (multiplied) and floor
	(subtracted)) */
	float screen_effect[4];
	float screen_filter[4];
	float screen_floor[4];
	/* (the main menu: its sky's pixels under the horizon are a plain far below the camera that this
	engine draws as sky, without depth - the level's atmosphere is drawn over them as far as a level plane:
	on, the plane's height, the inscatter's scale) */
	float sky_ground[4];
	/* (the most exposed light a sky pixel is shown at - the frame's one range, what a level surface
	can be shown at; 0 none) */
	float sky_most;
	/* (a sky with cards of their own light - a sun's disc: what a sky pixel holds past this is a card's light, and
	is shown as it is, over sky_most; 0 none) */
	float sky_card_floor;
	/* (Halo 3's own meter - its exposure_downsample's grid. Not NULL: the pass also writes here the frame's
	intensity (as the meter's, before the bloom) averaged over each of H3_FRAME_CELLS_X x H3_FRAME_CELLS_Y equal
	cells, rows from the top; h3_frame.c weighs and logs them) */
	float *meter_cells;
	/* (> 0 the composite takes frame x bloom.a + bloom with the main menu's one-blur bloom - d3d8_gl.c) */
	float bloom_alpha;
	/* (HALO_H3_EFFECTS_BLOOM_ALL=1: everything drawn after the effects' mark blooms past white, as before; 0: only
	where a Halo 3 level's particles were drawn - the alpha they add to the frame's, rasterizer_xbox_transparent_geometry.c) */
	int effects_bloom_all;
	int particles_linear;        /* (HALO_H3_FX_LINEAR: a Halo 3 level's added particles draw their light, the pass adds it to the level's - h3_frame_particles_linear) */
};
#define H3_FRAME_CELLS_X 18
#define H3_FRAME_CELLS_Y 10

/* the pass; measured: the frame's weighted mean log2 intensity and log2 of
its mean intensity, as shown (at parameters->exposure), before its bloom */
extern void (*halo_h3_frame_pass)(struct halo_h3_frame_parameters const *parameters, float measured[2]);
/* the frame's target holds more than white (a float target) while a Halo 3
level's frame pass is on: its sun-lit surfaces past 1 are the bloom's */
extern void (*halo_h3_frame_float)(int on);
/* (the frame's colour copied as it stands; the pass's sky_ground[3] says to read it) */
extern void (*halo_h3_frame_keep)(void);
/* whether the device that set the pass can run it now (OpenGL's: its context is there; bgfx's: its programs are made
and it has a float back buffer). NULL: as halo_h3_frame_pass says */
extern int (*halo_h3_frame_device)(void);

/* (render.c, after the frame's 3D and before its interface) */
void h3_frame_render(void);
/* (render.c, before the effects) the frame so far kept: what is drawn after
it - the effects, made for a frame of display light - is added in the pass
as it was drawn, not times the frame's exposure (a muzzle flash's sprites
summed past white and exposed up in a dark place drew a white-yellow blot).
HALO_H3_FRAME_EFFECTS=0: the effects exposed as the level */
void h3_frame_effects_begin(void);
/* the factor an added Halo 3 particle's colour is drawn times (h2_particle_styles.c): the root of the frame's exposure
over the bake's while the pass adds the effects as drawn (its light made at the bake's: h3_effects.inc), else 1.
HALO_H3_FX_PARTICLE_EXPOSURE=0: 1 */
float h3_frame_particle_scale(void);
/* a Halo 3 level's added surface (shader_transparent_chicago extra flag 13) drawn as its light at the frame's exposure,
for the pass to add to the level's light: its combiners changed, TRUE when it is - the caller then writes the frame's alpha */
struct pixel_shader_definition;
boolean h3_frame_added_light(struct pixel_shader_definition *pixel);
extern void (*halo_h3_frame_effects_mark)(void);
/* whether the pass draws the level's atmosphere (h3_level.c: then the made
level has no fog of this engine's) */
int h3_frame_atmosphere_enabled(void);
/* whether the pass is on at all (HALO_H3_FRAME=0: off, the frame as before) */
int h3_frame_enabled(void);
/* whether a Halo 3 level's added particles draw their light itself, for the pass to add to the level's (HALO_H3_FX_LINEAR) */
int h3_frame_particles_linear(void);
/* (the main menu's picture from the data rather than the older tuned one - h3_frame.c) */
int h3_frame_menu_from_data(void);
/* the Xbox 360's output transfer for a toned value c (0..1): the value x 32 in its 10-bit float target, those 10
bits read as 0..1023, then the game's display ramp at the player's brightness setting - the screen's value, 0..1.
The frame pass's composite does the same (d3d8_gl.c, h3_frame_bgfx.inl); the HUD encodes its colours by it */
float h3_frame_display_ramp(float c);
/* (the ramp's exponent at the brightness setting now, and whether it is re-encoded for a BT.709 television; the
ramp's values change only when these do) */
float h3_frame_ramp_exponent(void);
int h3_frame_ramp_bt709(void);

/* (h3_level.c) the made level's values for the pass */
enum { H3_FRAME_SETTINGS = 16, H3_FRAME_CLUSTERS = 512, H3_SKY_LAYER_LIGHTS = 32 };

struct h3_frame_level
{
	int valid;
	struct halo_h3_frame_atmosphere level, sky;
	/* every atmosphere setting of the level and the one each cluster is drawn through (-1 the level's) */
	int setting_count;
	struct halo_h3_frame_atmosphere settings[H3_FRAME_SETTINGS];
	char setting_names[H3_FRAME_SETTINGS][32];
	signed char cluster_setting[H3_FRAME_CLUSTERS];
	int sky_inscatter;              /* (as the parameters'; 3: the sky model's draws take their layers' own atmosphere, h3_sky_layer_shader) */
	/* (3) the sky dome's own atmosphere (H3_SKY_LAYER_*) and its mean light as drawn */
	int sky_dome_layer;
	float sky_dome_light;
	/* (3) what lights each lit layer whose map holds no light (a shader's word's high byte; 0: 1 1 1) */
	float sky_layer_lights[H3_SKY_LAYER_LIGHTS][3];
	/* (3) a layer is a card of its own light (h3_sky_cards.h): its light is not held to the frame's range */
	int sky_cards;
	float sky_radius[H3_SKY_RADIUS_BINS];
	float bake_exposure, sky_bake_exposure;
	/* the brightest broad sky layer's mean light at exposure 1 (0: not known) */
	float sky_light;
	/* the level's camera fx (cfxs) */
	float exposure_stops, exposure_minimum, exposure_maximum;   /* stops */
	float exposure_maximum_change, exposure_blend_speed;
	float exposure_target;          /* the "auto-exposure screen brightness", log2 */
	float exposure_delay;
	int exposure_flags;
	int menu;                       /* the main menu's level: its fixed exposure keeps its own rule (h3_frame.c) */
	float sensitivity, anti_bloom;
	/* Halo 3's auto exposure weight map (shaders\default_bitmaps\bitmaps\auto_exposure_weight, 18 x 10,
	rows from the top, 0..1); meter_weights_read FALSE: not read (every cell 1) */
	int meter_weights_read;
	float meter_weights[H3_FRAME_CELLS_Y][H3_FRAME_CELLS_X];
	float bloom_point, bloom_inherent, bloom_intensity;
	float bloom_colors[3][3];       /* small, medium, large */
	/* its self-illumination exposure: the preferred stops (0xC8) and how much of the exposure's
	change from them self-illumination follows (0xD8: 0 none, 1 all); self_illum_read FALSE: not read */
	int self_illum_read;
	float self_illum_preferred, self_illum_change;
	/* (ODST: the map's vision mode, vmdx - the environment's outline color
	times its intensity, the on-foot radius - and the level's vision mode
	camera fx's exposure range, if it has one) */
	int visr_valid;
	float visr_color[3], visr_radius;
	int visr_exposure_valid;
	float visr_minimum, visr_maximum, visr_target;
	float visr_classes[5][3];
};
/* (ODST) VISR on or off - the HUD sets it from the player's flashlight */
void h3_frame_visr_set(int on);
/* (ODST) VISR on now, and a class's color (the vision mode's: 0..4) */
int h3_frame_visr_on(void);
int h3_frame_visr_class(int class_index, float rgb[3]);
/* (h3_menu.c: the atmosphere over the sky's pixels under the horizon, to a plane at that height - see sky_ground) */
void h3_frame_sky_ground_set(int on, float height, float scale);
/* (h3_menu_effects.inc: what that atmosphere leaves of a sky pixel's light along a ray from the eye, as the last frame's pass drew it) */
void h3_frame_sky_ground_extinction(float const *eye, float const *ray, float *extinction);
boolean h3_frame_sky_ground_on(void);
/* (h3_menu_scene.c: the frame kept before the menu's effects are added; this frame's pass keeps what is added
after it out of that haze. FALSE: not kept - no renderer for it, or no haze) */
boolean h3_frame_keep_before_effects(void);
float h3_frame_shown_exposure(void);
/* a screen effect on the frame (h3_menu.c: the main menu's lobbies), NULL
none: desaturation, gamma reduce, gamma enhance, then the filter's and the
floor's red green blue */
void h3_frame_screen_effect_set(float const *values);
/* (the display settings' SCREEN BRIGHTNESS, h3_menu.c: 0 lowest .. 4 highest, 2 normal - the finished
frame's encoded picture to a power) */
void h3_frame_brightness_set(int level);
/* (whether this level's scene has been in the frame yet - the pass's meter has read light) */
boolean h3_frame_scene_lit(void);

/* a level's screen effects (sefc: a layer each): read at the level's making (h3_effects.inc), started by an
effect's event (effects.c), laid over the frame by h3_frame_render */
enum { H3_SCREEN_EFFECTS = 64, H3_SCREEN_EFFECT_SAMPLES = 33 };

struct h3_screen_effect
{
	long tag, layer;
	float distance, lifetime;       /* world units, seconds */
	/* (its strength by the eye's distance over the greatest, by its age over its life, and by the angle between the way
	its place faces and the way to the eye, over a half turn) */
	float by_distance[H3_SCREEN_EFFECT_SAMPLES], by_age[H3_SCREEN_EFFECT_SAMPLES], by_angle[H3_SCREEN_EFFECT_SAMPLES];
	float exposure;                 /* stops */
	float desaturation, gamma_enhance, gamma_reduce;
	float filter[3], floor[3];
};

void h3_screen_effects_clear(void);
/* its index, -1 when the table is full */
int h3_screen_effect_add(struct h3_screen_effect const *effect);
/* count of them from first, at a point facing a way (NULL: none, the angle left out); on an object (NONE none) they
go with it */
void h3_screen_effect_start(long first, long count, long object_index, float const *point, float const *forward);

struct h3_frame_level *h3_frame_level(void);

/* a Halo 3 render method's atmosphere (its fog flags and setting), kept in a made shader's spare word (0x26 of every
shader): 0 the frame's setting, 1 none, 2 + n the level's setting n; its high byte the layer's light (sky_layer_lights) */
enum { H3_SKY_LAYER_SHADER_WORD = 0x26, H3_SKY_LAYER_FRAME = 0, H3_SKY_LAYER_NONE = 1, H3_SKY_LAYER_SETTING = 2 };
/* (the renderer can draw a sky's layer through its own atmosphere: h3_level.c makes the sky's maps for it) */
int h3_sky_layers_enabled(void);
/* the player's view being drawn (0 to 3; -1 between views, and outside a level's) and the frame's views: the bgfx
renderer shares a split screen frame's transient vertices among the views (d3d8_bgfx.inl) */
int h3_frame_view_index(void);
int h3_frame_view_count(void);

#endif
