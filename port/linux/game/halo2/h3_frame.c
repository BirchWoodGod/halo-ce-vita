/*
H3_FRAME.C

A Halo 3 level's frame as Halo 3 finishes it (the PC; the Vita and the null
build have no halo_h3_frame_pass and draw the level as before).

Halo 3 lights its surfaces in linear light, draws each through its
atmosphere (atmosphere.fx compute_scattering: the surface's light times the
extinction plus the inscatter), times the frame's exposure, into a target
that holds more than white; then, every frame (the kit's own shader text,
read for its rules: downsample_4x4_block_bloom, blur_11_horizontal /
vertical, add_downsampled, exposure_downsample, final_composite):

- the bloom: the frame a quarter its size, each texel's color times
  max(intensity x inherent bloom, intensity - bloom point) / intensity - so
  a share of everything glows and what is past the bloom point glows whole
  -, blurred (the 11-tap kernel 1 10 45 120 210 252 ... / 1024) at three
  sizes, each times its camera fx color (small, medium, large), times the
  bloom intensity, added to the frame;
- the tone curve: min(color, 1.4938) -> 1.0041 c - 0.15 c^3 (white at
  1.4938 of the exposed light, the shoulder under it). (Checked on
  the 360 itself through Xenia: its shaders' exposure constant g_exposure.x
  (pixel c0, y = 128 the HDR target's scale) is 2^stops / 1.4938 and its
  final_composite clamps at 1 and takes 1.5 c - 0.5 c^3 (c3 = 1 1.5 0 -0.5):
  the same picture for the same stops, in units 1.4938 x smaller; its bloom
  point is sent as bloom point / 1.4938 for the same reason);
- the exposure: the frame's mean log intensity (and the log of its mean:
  the camera fx's anti-bloom mixes them) moved toward the camera fx's
  "auto-exposure screen brightness", within its least and most stops.

This engine's frame on a Halo 3 level holds the square root of that light
(h3_level.c: its lightmap texel sqrt(light x exposure) / 2 through the
doubling texture pass), made at ONE exposure, the level's (exposure_auto),
with this engine's linear fog standing in for the atmosphere, clamped at
white, no bloom, no tone curve. Here the frame is drawn into a float target
(sun-lit surfaces keep their light past white: up to 4 x), and one pass
(d3d8_gl.c's h3_frame_pass) squares it back to light, draws the level's
atmosphere at each pixel from its depth, moves it from the bake's exposure
to the frame's, adds the bloom, applies the tone curve and encodes it for
the screen; the interface is drawn after it, as Halo 3's is.

The camera fx's values are each map's own (cfxs; h3_level.c reads them).
What is not in any tag or shader text and was measured on halo3_tag_test
(its exposure readout, frames with its bloom / tone curve / atmosphere off):
how far the exposure follows the meter - see exposure_follow below. The
display's encode is the game's own ramp, h3_frame_display_ramp.

HALO_H3_FRAME=0            the frame as before (this engine's fog, one exposure, no bloom, no tone curve)
HALO_H3_FRAME_ATMOSPHERE=0 this engine's fog instead of the pass's atmosphere
HALO_H3_FRAME_BLOOM=0      no bloom
HALO_H3_FRAME_TONE=0       no tone curve (the light clamped at white)
HALO_H3_FRAME_AUTO=0       the exposure stays the level's (the bake's)
HALO_H3_EXPOSURE_STOPS=n   the exposure fixed at n stops (a test: the tag test's frozen exposure)
HALO_H3_EXPOSURE_INSTANT=1 the exposure follows its meter at once (tests' still frames)
HALO_H3_FRAME_DEBUG=n      1 the atmosphere's share, 2 the bloom alone, 3 the frame's light before the pass, 4 depth, 5 the world position, 6 a strip of known toned values through the encode
HALO_H3_FRAME_LOG=1        the exposure and the meter, every 20th pass (2: for the whole run)
HALO_H3_SKY_WHITE=x        the sky's ceiling: its brightest broad layer shown at no more than x (0.65; 0 off)
HALO_H3_SKY_RANGE=x        a sky pixel shown at no more than x times white at the bake's exposure (4, a level surface's most; 0 off)
*/

#include "cseries/cseries.h"
#include "made_bind.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "tag_files/tag_groups.h"
#include "scenario/scenario.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_active_camouflage.h"
#include "main/main_runtime.h"
#include "game/game.h"
#include "objects/objects.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "h3_frame.h"
#include "halo2_mode.h"
#include "h2_make_state.h"

/* (h3_level.c) whether levels are made as the Vita makes them */
boolean h3_level_vita_make(void);

/* (h3_level.c) whether levels are made as the Vita makes them */
boolean h3_level_vita_make(void);

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

void (*halo_h3_frame_pass)(struct halo_h3_frame_parameters const *parameters, float measured[2]);
void (*halo_h3_frame_float)(int on);
int (*halo_h3_frame_device)(void);
void (*halo_h3_frame_effects_mark)(void);
/* (d3d8_gl.c sets it: the frame after the particles and contrails, kept - h3_frame_particles_end) */
void (*halo_h3_frame_particles_mark)(void);
/* (d3d8_gl.c sets it: the frame's colour as it stands, copied for the next pass) */
void (*halo_h3_frame_keep)(void);
/* (the renderer's anisotropy when the player chose none: d3d8_gl.c; h3_level.c sets it) */
int halo_anisotropy_default;
/* (d3d8_gl.c reads it: the depth the main menu's effect quads are drawn and tested at -
h3_menu_effects.inc sets it around them; under 0: none) */
float halo_h3_screen_quad_depth = -1.0f;

static struct h3_frame_level frame_level;
/* (the level's make writes it, h3_level.c: a kept level brings it back, h2_make_state.h) */
H2_MAKE_STATE(frame_level);

/* a camera fx that does not auto-adjust (the main menu's, its range 0..3) is shown this far under its
range's top - measured against Xenia's frames of the menu: h3_frame_render */
#define H3_MENU_EXPOSURE_UNDER_TOP 1.1f

/* the most wanted stops kept for the history the exposure follows (h3_frame_render) */
#define H3_FRAME_HISTORY 512

static struct
{
	boolean read;
	boolean on, atmosphere, bloom, tone, automatic, instant, log, at_least, round5, snapped, meter_units;
	float snap_values[5];
	int snap_count;
	boolean stops_set;
	float stops_fixed;
	float display_power, exposure_follow, meter_center, bloom_scale, sky_white;
	boolean meter_360;
	int debug;
	/* the atmosphere drawn now (the eye's cluster's setting, moved to) */
	int atmosphere_setting;
	boolean atmosphere_valid;
	struct halo_h3_frame_atmosphere atmosphere_now;
	double atmosphere_time;
	/* the wanted stops of the last updates, their times (a ring), and how long it holds */
	float history[H3_FRAME_HISTORY];
	double history_time[H3_FRAME_HISTORY];
	int history_count, history_next;
	float history_updates;
	/* the running exposure */
	unsigned long generation;
	boolean started;
	float stops;
	double last_time;
	double log_time;
} frame_state;

/* Halo 3's own meter, read from the retail maps' compiled shaders (rasterizer\\shaders\\*.pixl, their Xenos
microcode) and the constants Xenia shows the game setting for them:
- downsample_4x4_block_bloom: the frame a quarter its size, each texel's intensity dot(color, 0.299 0.587 0.114) of
  the exposed light (pixel c3, the "intensity_vector") in its alpha - this engine's bloom source does the same;
- downsample_4x4_block twice: plain 4 x 4 means (four bilinear fetches x 0.25) down to 18 x 10 - the light is
  averaged LINEARLY over each cell (1/18 x 1/10 of the frame) before any log (d3d8_gl.c's cells);
- exposure_downsample: 32 bilinear fetches at texel corners, 2 texels apart (x +-1, 3, 5, 7; y +-1, 3), of the 18 x
  10 grid and of the weight map (weight_sampler) at the same places: so the inner 16 x 8 cells in 2 x 2 blocks
  (the outer ring unread); each block's log2(1e-5 + mean) times its mean weight, and the log2 of the weighted mean;
  out: mean log + (log mean - mean log) x its "scale" constant - c2.x, the camera fx's auto exposure SENSITIVITY
  ("how sensitive auto exposure is to small bright patches"; Guardian's 0.2 is what Xenia shows set there, not its
  anti-bloom, 0, which this engine's meter mixed by before).
This engine's meter before (still measured[]) took the log of each of 64 x 64 points: a contrasty view - a dark
interior with bright openings - read 1..1.5 stops darker than Halo 3's, and the exposure went that much higher.
HALO_H3_METER_360=0: the old meter */
static void meter_360(struct h3_frame_level const *f, float const *cells, float sensitivity, float out[3])
{
	double sum_log = 0.0, sum = 0.0, weight = 0.0;
	int bx, by;

	for (by = 0; by < (H3_FRAME_CELLS_Y - 2) / 2; by++)
	{
		for (bx = 0; bx < (H3_FRAME_CELLS_X - 2) / 2; bx++)
		{
			int x = 1 + 2 * bx, y = 1 + 2 * by;
			float i = 0.25f * (cells[y * H3_FRAME_CELLS_X + x] + cells[y * H3_FRAME_CELLS_X + x + 1] +
				cells[(y + 1) * H3_FRAME_CELLS_X + x] + cells[(y + 1) * H3_FRAME_CELLS_X + x + 1]);
			float w = 0.25f * (f->meter_weights[y][x] + f->meter_weights[y][x + 1] + f->meter_weights[y + 1][x] + f->meter_weights[y + 1][x + 1]);

			sum_log += w * log2f(0.00001f + (i > 0.0f ? i : 0.0f));
			sum += w * (i > 0.0f ? i : 0.0f);
			weight += w;
		}
	}
	if (weight <= 0.0)
		weight = 1.0;
	out[0] = (float)(sum_log / weight);
	out[1] = log2f(0.00001f + (float)(sum / weight));
	if (sensitivity < 0.0f)
		sensitivity = 0.0f;
	if (sensitivity > 1.0f)
		sensitivity = 1.0f;
	out[2] = out[0] + (out[1] - out[0]) * sensitivity;
}

static float setting_float_of(char const *text, float fallback)
{
	return text && *text ? (float)atof(text) : fallback;
}

static boolean setting_on_of(char const *text, boolean fallback)
{
	return text && *text ? atoi(text) != 0 : fallback;
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define setting_float(name, fallback) setting_float_of(HALO_ENV_TICK("" name), (fallback))
#define setting_on(name, fallback) setting_on_of(HALO_ENV_TICK("" name), (fallback))

static void frame_settings_read(void)
{
	if (frame_state.read)
		return;
	frame_state.read = TRUE;
	frame_state.on = setting_on("HALO_H3_FRAME", TRUE);
	frame_state.atmosphere = setting_on("HALO_H3_FRAME_ATMOSPHERE", TRUE);
	frame_state.bloom = setting_on("HALO_H3_FRAME_BLOOM", TRUE);
	frame_state.tone = setting_on("HALO_H3_FRAME_TONE", TRUE);
	frame_state.automatic = setting_on("HALO_H3_FRAME_AUTO", TRUE);
	frame_state.instant = setting_on("HALO_H3_EXPOSURE_INSTANT", FALSE);
	/* (Halo 3's frame lighting: HALO_H3_LIGHT_ROUND5=0 the earlier frame) */
	frame_state.round5 = setting_on("HALO_H3_LIGHT_ROUND5", TRUE);
	/* (the exposure is live - the meter's, within the map's range, every view; the earlier settling at the range's
	least was fitted to golden frames whose meter result never reached the CPU. On with that lighting off) */
	frame_state.at_least = setting_on("HALO_H3_EXPOSURE_AT_LEAST", !frame_state.round5);
	frame_state.log = setting_on("HALO_H3_FRAME_LOG", FALSE);
	frame_state.stops_set = getenv("HALO_H3_EXPOSURE_STOPS") != NULL;
	frame_state.stops_fixed = setting_float("HALO_H3_EXPOSURE_STOPS", 0.0f);
	/* (HALO_H3_DISPLAY_POWER=p, a test: the encode a power p - 0.5 the square root this engine's frame holds - in
	place of the 360's output (h3_frame_display_ramp); 0, the default: the 360's output, or sRGB without it) */
	frame_state.display_power = setting_float("HALO_H3_DISPLAY_POWER", 0.0f);
	frame_state.exposure_follow = setting_float("HALO_H3_EXPOSURE_FOLLOW", 1.0f);
	frame_state.meter_center = setting_float("HALO_H3_METER_CENTER", 0.0f);
	frame_state.meter_360 = setting_on("HALO_H3_METER_360", TRUE);
	frame_state.meter_units = setting_on("HALO_H3_METER_UNITS", TRUE);
	frame_state.history_updates = setting_float("HALO_H3_EXPOSURE_HISTORY", 64.0f);
	frame_state.bloom_scale = setting_float("HALO_H3_BLOOM_SCALE", 1.0f);
	frame_state.sky_white = setting_float("HALO_H3_SKY_WHITE", 0.65f);
	frame_state.debug = (int)setting_float("HALO_H3_FRAME_DEBUG", 0.0f);
}

struct h3_frame_level *h3_frame_level(void)
{
	return &frame_level;
}

/* the main menu's picture: from the data (HALO_H3_MENU_FROM_DATA=1 - its camera fx's own 0 stops, the
360's gamma 0.9 and Rec. 709 weights, the sky's self-illumination share; the bloom's alpha 1 now, as
the 360's chain has it) or the fitted one (default: 1.9 stops over the tag's, the fitted gamma, the self-illumination
0.3). Both leave through the display ramp, as a level's frame does (h3_frame_display_ramp); the stops against Xenia
below were measured with the earlier encodes. With the bloom fixed the data's menu is -0.93..+0.75 stops against Xenia, the fitted one's
-0.6..+0.75 with a closer shape (the cells' spread 0.43..0.90 against 0.69..1.12): the fitted one stays the default until
the menu's own scene light (its sky and plain, h3_level.c) is right. Each fitted-menu knob below still overrides */
int h3_frame_menu_from_data(void)
{
	return setting_on("HALO_H3_MENU_FROM_DATA", FALSE);
}

int h3_frame_enabled(void)
{
	frame_settings_read();
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return FALSE;
#else
	/* (the Vita's make on a PC: a level made for the Vita, which has no pass) */
	if (h3_level_vita_make())
		return FALSE;
	/* (a renderer that cannot run the pass - bgfx where its programs were not made or it has no float back buffer -
	draws the level as a build without the pass does: its atmosphere made into the level's fog and the sky's maps, the
	sky's own setting on the sky. HALO_H3_FRAME_DEVICE=0: the level made for the pass whatever the device says) */
	if (frame_state.on && halo_h3_frame_device && !halo_h3_frame_device())
	{
		static int by_device = -1;

		if (by_device < 0)
			by_device = setting_on("HALO_H3_FRAME_DEVICE", TRUE);
		if (by_device)
			return FALSE;
	}
	return frame_state.on;
#endif
}

/* whether this frame goes through the frame pass - on, one window (no split screen): the doubled
texture pass (halo2_mode_environment_overbright) is for a frame the pass takes back to light, as h3_frame_render
draws it */
int h3_frame_pass_drawing(void)
{
	return h3_frame_enabled() && main_get_window_count() <= 1;
}

int h3_frame_view_index(void)
{
	return global_window_parameters.window_index;
}

int h3_frame_view_count(void)
{
	return main_get_window_count();
}

int h3_frame_atmosphere_enabled(void)
{
	return h3_frame_enabled() && frame_state.atmosphere;
}

static double frame_seconds(void)
{
	return (double)system_milliseconds() * 0.001;
}

static int frame_visr;
static int frame_screen_effect_on;
static float frame_screen_effect[9];

boolean h3_menu_scene(void);

/* (h3_frame_effects_begin: this frame's effects are added in the pass as drawn, unexposed; h3_frame_render: the root of
the frame's exposure over the bake's, for the next frame's added particles - h3_frame_particle_scale) */
static boolean frame_effects_unexposed;
static float frame_particle_scale = 1.0f;
/* (h3_frame_render: the frame's exposure, for the next frame's added level surfaces - h3_frame_added_light; 0 none) */
static float frame_added_exposure;

void h3_frame_effects_begin(void)
{
	static int effects = -1;

	if (effects < 0)
		effects = setting_on("HALO_H3_FRAME_EFFECTS", TRUE);
	/* (integration build: not on the main menu. Its lightning, digging beams and lobby characters are drawn in
	h3_frame_render, after this mark: they were taken for the engine's effects and added after the exposure -
	the bolts dim, the storm's lid and eye gone - where the menu's own pass (its kept frame) exposes them
	with the scene) */
	frame_effects_unexposed = effects && halo_h3_frame_effects_mark && h3_frame_enabled() && !h3_menu_scene();
	if (frame_effects_unexposed)
		halo_h3_frame_effects_mark();
}

/* whether a Halo 3 level's added particles draw their light itself (not its root) for the pass to add to the level's
light (HALO_H3_FX_LINEAR) */
int h3_frame_particles_linear(void)
{
	static int linear = -1;

	if (linear < 0)
		linear = setting_on("HALO_H3_FX_LINEAR", TRUE);
	return linear && h3_frame_enabled();
}

float h3_frame_particle_scale(void)
{
	return h3_level_direct_loaded() ? frame_particle_scale : 1.0f;
}

/* a Halo 3 level's added surface of one map (shader_transparent_chicago's extra flag 13, h3_level.c), its map the root
of its light: its combiners take the map's square - its light - times the frame's exposure, so its light adds to the
level's as Halo 3 adds it (rasterizer_xbox_transparent_geometry.c then writes the frame's alpha, which the pass reads,
as for an added particle, as where light was added). FALSE, the shader as it was: the pass not adding the effects
linearly this frame, or no room for two more combiners. HALO_H3_ADDED_LINEAR=0: always FALSE */
boolean h3_frame_added_light(struct pixel_shader_definition *pixel)
{
	static int on = -1;
	unsigned long count, scale = 0, grey;
	float exposure = frame_added_exposure;

	if (on < 0)
		on = setting_on("HALO_H3_ADDED_LINEAR", TRUE);
	if (!on || !pixel || !frame_effects_unexposed || !h3_frame_particles_linear() || !h3_level_direct_loaded() || exposure <= 0.0f)
		return FALSE;
	count = pixel->combiner_count & 0xF;
	if (count < 1 || count + 2 > 5)
		return FALSE;
	/* (r0 = r0 x t0: the map's root times itself, the combiners before it the map and its fade) */
	pixel->rgb_inputs[count] = 0x0C080000UL;
	pixel->rgb_outputs[count] = 0xC00UL;
	pixel->alpha_inputs[count] = 0;
	pixel->alpha_outputs[count] = 0;
	/* (r0 = r0 x c0, the exposure: past 1 as a half or quarter, the output doubled or made four times) */
	if (exposure > 1.0f)
	{
		exposure *= 0.5f;
		scale = 0x10000UL;
	}
	if (exposure > 1.0f)
	{
		exposure *= 0.5f;
		scale = 0x20000UL;
	}
	grey = (unsigned long)((exposure > 1.0f ? 1.0f : exposure) * 255.0f + 0.5f);
	pixel->rgb_inputs[count + 1] = 0x0C010000UL;
	pixel->rgb_outputs[count + 1] = 0xC00UL | scale;
	pixel->alpha_inputs[count + 1] = 0;
	pixel->alpha_outputs[count + 1] = 0;
	pixel->constant_0[count + 1] = 0xFF000000UL | grey << 16 | grey << 8 | grey;
	pixel->combiner_count = (pixel->combiner_count & ~0xFUL) | (count + 2) | (1UL << 12);
	return TRUE;
}

/* after the particles and contrails, before the sorted transparents (render.c): the frame kept again, so the
pass blooms what the particles added - muzzle flashes, explosion fire - and not the transparents after them (a
waterfall's sheet, glass) */
void h3_frame_particles_end(void)
{
	static int particles = -1;

	if (particles < 0)
		particles = setting_on("HALO_H3_EFFECTS_BLOOM_PARTICLES", FALSE);
	if (particles && halo_h3_frame_particles_mark && h3_frame_enabled() && !h3_menu_scene())
		halo_h3_frame_particles_mark();
}

void h3_frame_visr_set(int on)
{
	frame_visr = on;
}

int h3_frame_visr_on(void)
{
	return frame_level.visr_valid && h3_level_direct_loaded() && setting_on("HALO_ODST_VISR", TRUE) &&
		(frame_visr || setting_on("HALO_ODST_VISR_ON", FALSE));
}

int h3_frame_visr_class(int class_index, float rgb[3])
{
	int k;

	if (class_index < 0 || class_index >= 5 || !frame_level.visr_valid)
		return 0;
	for (k = 0; k < 3; k++)
		rgb[k] = frame_level.visr_classes[class_index][k];
	return rgb[0] + rgb[1] + rgb[2] > 0.0f;
}

static float frame_sky_ground[4];

/* the last frame's pass: its level's atmosphere and its sky_ground, as they were handed over */
static struct
{
	boolean valid;
	struct halo_h3_frame_atmosphere level;
	float sky_ground[4];
	int sky_inscatter;
	float exposure;
} frame_last;

/* what the pass's atmosphere over the sky's pixels under the horizon (its sky_ground branch) leaves of
the frame's light along a ray from the eye: the sum the pass's scatter() makes, on the last frame's
parameters; 1 1 1 where the pass draws none (over the horizon, the branch off). The main menu's
lightning and digging beams (h3_menu_effects.inc) are drawn into the frame before the pass and stand
BEFORE that haze - the plain it lies on is behind them, and their render methods' fog is off -: they
scale their light by 1 over this. Whoever changes the pass's sky_ground branch (d3d8_gl.c) changes
this with it */
void h3_frame_sky_ground_extinction(float const *eye, float const *ray, float *extinction)
{
	struct halo_h3_frame_atmosphere const *a = &frame_last.level;
	float length = sqrtf(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]), down, reach, distance, view_height, scene_height, difference, dp, dm;
	float rayleigh_height = a->rayleigh_height > 0.0f ? a->rayleigh_height : 1.0f, mie_height = a->mie_height > 0.0f ? a->mie_height : 1.0f;
	float most = a->maximum_thickness > 0.0f ? a->maximum_thickness : 100000.0f;
	int c;

	extinction[0] = extinction[1] = extinction[2] = 1.0f;
	if (!frame_last.valid || frame_last.sky_ground[0] <= 0.0f || frame_last.sky_inscatter || length < 0.0001f || ray[2] >= 0.0f)
		return;
	down = ray[2] / length;
	reach = (eye[2] - frame_last.sky_ground[1]) / (-down > 0.0001f ? -down : 0.0001f);
	reach = reach < most ? reach : most;
	distance = reach + a->distance_bias;
	distance = distance < 0.0f ? 0.0f : distance > most ? most : distance;
	view_height = eye[2] - a->sea_level;
	view_height = view_height > 0.0f ? view_height : 0.0f;
	scene_height = eye[2] + down * reach - a->sea_level;
	scene_height = scene_height > 0.0f ? scene_height : 0.0f;
	difference = view_height - scene_height;
	if (difference * difference > 0.001f)
	{
		dp = -(expf(-view_height / mie_height) - expf(-scene_height / mie_height)) * distance * mie_height / difference;
		dm = -(expf(-view_height / rayleigh_height) - expf(-scene_height / rayleigh_height)) * distance * rayleigh_height / difference;
	}
	else
	{
		dp = expf(-view_height / mie_height) * distance;
		dm = expf(-view_height / rayleigh_height) * distance;
	}
	for (c = 0; c < 3; c++)
		extinction[c] = expf(-(a->rayleigh[c] * dm + a->mie[c] * dp));
}

/* (whether the last frame's pass drew that atmosphere, and the exposure it showed the frame at) */
boolean h3_frame_sky_ground_on(void)
{
	return frame_last.valid && frame_last.sky_ground[0] > 0.0f && !frame_last.sky_inscatter;
}

float h3_frame_shown_exposure(void)
{
	return frame_last.valid ? frame_last.exposure : 1.0f;
}

/* the frame kept as it stands, before the main menu's lightning and digging beams are added to
it (h3_menu_scene.c): this frame's pass then takes what was added since out of its haze over the plain - the
effects stand before that haze - and adds it after, still before the exposure, the bloom, the tone curve
and the screen effect. TRUE: kept, the pass will do so (the renderer has the copy and the haze is on) */
static boolean frame_kept;

boolean h3_frame_keep_before_effects(void)
{
	frame_kept = FALSE;
	if (!halo_h3_frame_keep || !h3_frame_sky_ground_on())
		return FALSE;
	halo_h3_frame_keep();
	frame_kept = TRUE;
	return TRUE;
}

void h3_frame_sky_ground_set(int on, float height, float scale)
{
	frame_sky_ground[0] = on ? 1.0f : 0.0f;
	frame_sky_ground[1] = height;
	frame_sky_ground[2] = scale;
}

static int frame_brightness = 2;

static unsigned long frame_scene_generation = 0xFFFFFFFFUL;
static boolean frame_scene_lit;

boolean h3_frame_scene_lit(void)
{
	return frame_scene_lit && frame_scene_generation == halo_map_generation;
}

void h3_frame_brightness_set(int level)
{
	frame_brightness = level < 0 ? 0 : level > 4 ? 4 : level;
}

/* ---------- the display ramp

The Xbox 360 shows Halo 3's picture through one gamma ramp, the levels', the
menus' and the HUD's alike: the toned value is written x 32 into a 10-bit
float target (3-bit exponent, 7-bit mantissa), those 10 bits are read as a
plain number 0..1023, and the ramp the game builds for that target takes
every 8th of them, decoded back to the toned value v, to v^(1 / (s x 1.95)),
linear between (128 steps; the last one up to 1). s is the player's
brightness setting's scale, 0.76 0.88 1 1.12 1.24 for its five steps (the
middle one the default), so the setting bends the curve rather than raising
the picture after it. No black offset, white at 1.

At the default that is about the toned value to the power 0.513: 1% of white
shows at 24 of 255. The 32-step table the pass took before was the same ramp
re-encoded for a BT.709 television (BT.709's encode of the ramp's value read
as sRGB - within 0.34 of a byte at all 128 steps), as the referee's runtime,
which reports such a display, sends it: on a PC screen it showed shade 2..4
times darker (1% of white at 10). HALO_H3_DISPLAY_BT709=1: that picture (to
compare with captures of a 360 on a television); HALO_H3_BRIGHTNESS=n: step
n whatever the profile says */

/* the brightness setting's five scales of the ramp's gamma, and that gamma */
static float const display_ramp_scales[5] = { 0.76f, 0.88f, 1.0f, 1.12f, 1.24f };
#define H3_DISPLAY_RAMP_GAMMA 1.95f

static int display_brightness_level(void)
{
	char const *forced = HALO_ENV_TICK("HALO_H3_BRIGHTNESS");
	int level = forced && *forced ? atoi(forced) : frame_brightness;

	return level < 0 ? 0 : level > 4 ? 4 : level;
}

float h3_frame_ramp_exponent(void)
{
	return 1.0f / (display_ramp_scales[display_brightness_level()] * H3_DISPLAY_RAMP_GAMMA);
}

int h3_frame_ramp_bt709(void)
{
	return setting_on("HALO_H3_DISPLAY_BT709", FALSE);
}

/* whether the frame leaves through the 360's output, the display ramp (HALO_H3_OUTPUT_360=0: the earlier encodes) */
static boolean frame_output_360(void)
{
	return frame_state.round5 && frame_state.display_power == 0.0f && setting_on("HALO_H3_OUTPUT_360", TRUE);
}

/* the ramp's step k (0..128): the 10-bit code 8 k decoded to the toned value, to the exponent; 1 past the last */
static double display_ramp_step(int k, double exponent)
{
	int code = 8 * k, e = code >> 7, m = code & 127;
	double v;

	if (k >= 128)
		return 1.0;
	v = ldexp((e > 0 ? 1.0 : 0.0) + m / 128.0, (e > 1 ? e : 1) - 8);
	return v > 0.0 ? pow(v, exponent) : 0.0;
}

float h3_frame_display_ramp(float c)
{
	static float table[129];
	static float made_exponent = -1.0f;
	float exponent = h3_frame_ramp_exponent(), y, v, t, f, out;
	int i;

	if (exponent != made_exponent)
	{
		for (i = 0; i <= 128; i++)
			table[i] = (float)display_ramp_step(i, exponent);
		made_exponent = exponent;
	}
	/* (the 10-bit code of 32 c: under 0.25 without the hidden bit) */
	y = (c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c) * 32.0f;
	if (y < 0.25f)
		v = y * 512.0f;
	else
	{
		int e = (int)floorf(log2f(y));

		e = e > 4 ? 4 : e;
		v = 128.0f * (float)(e + 3) + fminf((y / exp2f((float)e) - 1.0f) * 128.0f, 127.0f);
	}
	t = (v > 1023.0f ? 1023.0f : v) / 8.0f;
	i = (int)t > 127 ? 127 : (int)t;
	f = t - (float)i;
	out = table[i] + (table[i + 1] - table[i]) * f;
	/* (re-encoded for a BT.709 television: the value read as sRGB, encoded by BT.709) */
	if (h3_frame_ramp_bt709())
	{
		float linear = out <= 0.04045f ? out / 12.92f : powf((out + 0.055f) / 1.055f, 2.4f);

		out = linear < 0.018f ? 4.5f * linear : 1.099f * powf(linear, 0.45f) - 0.099f;
	}
	return out;
}

/* ---------- a level's screen effects */

enum { H3_SCREEN_EFFECTS_PLAYING = 32 };

static struct
{
	struct h3_screen_effect effects[H3_SCREEN_EFFECTS];
	int count;
	struct
	{
		int effect;                 /* (its index + 1; 0 none) */
		long start, object_index;
		real_point3d point;
		real_vector3d offset;       /* (from its object's place) */
		real_vector3d forward;      /* (the way its place faced when it started; zero: none) */
	} playing[H3_SCREEN_EFFECTS_PLAYING];
} screen_effects;
/* (the level's: read at its make, h3_effects.inc - a kept level brings them back, h2_make_state.h) */
H2_MAKE_STATE_FIELDS(screen_effects, effects, count);

void h3_screen_effects_clear(void)
{
	memset(&screen_effects, 0, sizeof(screen_effects));
}

int h3_screen_effect_add(struct h3_screen_effect const *effect)
{
	int i;

	for (i = 0; i < screen_effects.count; i++)
	{
		if (screen_effects.effects[i].tag == effect->tag && screen_effects.effects[i].layer == effect->layer)
			return i;
	}
	if (screen_effects.count >= H3_SCREEN_EFFECTS)
		return -1;
	screen_effects.effects[screen_effects.count] = *effect;
	return screen_effects.count++;
}

static float screen_effect_age(int slot)
{
	return (float)(game_time_get() - screen_effects.playing[slot].start) / (float)TICKS_PER_SECOND;
}

void h3_screen_effect_start(long first, long count, long object_index, float const *point, float const *forward)
{
	long k;

	for (k = first; k < first + count && k >= 0 && k < screen_effects.count; k++)
	{
		struct object_datum *object = object_index != NONE ? object_try_and_get(object_index) : NULL;
		int i, slot = -1;
		float oldest = -1.0f;

		/* (an effect that loops starts its event again and again: the one playing on its object goes on) */
		for (i = 0; i < H3_SCREEN_EFFECTS_PLAYING && object; i++)
		{
			if (screen_effects.playing[i].effect == k + 1 && screen_effects.playing[i].object_index == object_index &&
				screen_effect_age(i) >= 0.0f && screen_effect_age(i) < screen_effects.effects[k].lifetime)
				break;
		}
		if (object && i < H3_SCREEN_EFFECTS_PLAYING)
			continue;
		for (i = 0; i < H3_SCREEN_EFFECTS_PLAYING; i++)
		{
			float age = screen_effects.playing[i].effect ? screen_effect_age(i) : 1e9f;

			if (age < 0.0f)
				age = 1e9f;
			if (age > oldest)
				oldest = age, slot = i;
		}
		screen_effects.playing[slot].effect = (int)k + 1;
		screen_effects.playing[slot].start = game_time_get();
		screen_effects.playing[slot].object_index = object ? object_index : NONE;
		memcpy(screen_effects.playing[slot].point.n, point, sizeof(screen_effects.playing[slot].point.n));
		memset(&screen_effects.playing[slot].forward, 0, sizeof(screen_effects.playing[slot].forward));
		if (forward)
			memcpy(screen_effects.playing[slot].forward.n, forward, sizeof(screen_effects.playing[slot].forward.n));
		if (object)
			vector_from_points3d(&object->object.position, &screen_effects.playing[slot].point, &screen_effects.playing[slot].offset);
		if (frame_state.log)
			platform_log("h3 frame: screen effect %ld starts at %.2f %.2f %.2f facing %.3f %.3f %.3f", k, point[0], point[1], point[2],
				screen_effects.playing[slot].forward.i, screen_effects.playing[slot].forward.j, screen_effects.playing[slot].forward.k);
	}
}

static float screen_effect_sample(float const *samples, float x)
{
	float at = (x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x) * (float)(H3_SCREEN_EFFECT_SAMPLES - 1);
	int i = at >= (float)(H3_SCREEN_EFFECT_SAMPLES - 1) ? H3_SCREEN_EFFECT_SAMPLES - 2 : (int)at;

	return samples[i] + (samples[i + 1] - samples[i]) * (at - (float)i);
}

/* a playing one's strength by the angle between the way its place faced and the way from it to the eye: the layer's
third function (0x38) of that angle over a half turn. Measured on the original's (Xbox 360) Sandtrap: a rocket on rising
sand 2.35 wu ahead (large_explosion at the blast's "normal": +3 stops, gamma +2, filter 0.81 0.33 0.08) holds 0.41 of
its distance and age strength in every frame's exposure, filter and gamma constants alike (frames 6 to 16 updates
after the blast; 0.54 the first one at 4); the layer's third function falls from 1 ahead to 0 at 0.51 of a half turn,
0.41 at 78 degrees. Layer 1 of each blast holds a constant 1 there. HALO_H3_SCREEN_EFFECT_ANGLE=0: left out, as before;
2: the input (1 - cosine) / 2; 3: the angle in radians (tests) */
static float screen_effect_by_angle(struct h3_screen_effect const *e, int slot, real_point3d const *eye)
{
	static int how = -1;
	real_vector3d to_eye, const *way = &screen_effects.playing[slot].forward;
	float length, cosine_of, x;

	if (how < 0)
	{
		char const *v = getenv("HALO_H3_SCREEN_EFFECT_ANGLE");

		how = v && *v ? atoi(v) : 1;
	}
	if (how <= 0 || (way->i == 0.0f && way->j == 0.0f && way->k == 0.0f))
		return 1.0f;
	vector_from_points3d(&screen_effects.playing[slot].point, eye, &to_eye);
	length = magnitude3d(&to_eye) * magnitude3d(way);
	if (!(length > 1e-6f))
		return screen_effect_sample(e->by_angle, 0.0f);
	cosine_of = dot_product3d(&to_eye, way) / length;
	cosine_of = cosine_of < -1.0f ? -1.0f : cosine_of > 1.0f ? 1.0f : cosine_of;
	x = how == 2 ? 0.5f * (1.0f - cosine_of) : how == 3 ? acosf(cosine_of) : acosf(cosine_of) / _pi;
	return screen_effect_sample(e->by_angle, x);
}

/* what the playing ones make of the picture from an eye, as h3_frame_screen_effect_set's values and the stops the
exposure is raised; FALSE: nothing. An Xbox 360 frame inside a bubble shield holds the tag's desaturation (0.3) by
Rec. 709's weights, its filter whole (0.855 0.78 0.612) and 1 - its gamma reduce (0.7) as the power; a laser's shot,
its strength by age and distance, the filter from white by that strength, the exposure 2 to the (stops x strength) and
1 + gamma enhance x strength. Two at once: their stops and gammas added, their filters multiplied - INFERRED.
HALO_H3_SCREEN_EFFECTS=0: none */
static boolean screen_effects_now(real_point3d const *eye, float values[9], float *stops)
{
	boolean any = FALSE;
	int i, c;

	memset(values, 0, 9 * sizeof(float));
	values[3] = values[4] = values[5] = 1.0f;
	*stops = 0.0f;
	if (!setting_on("HALO_H3_SCREEN_EFFECTS", TRUE))
		return FALSE;
	for (i = 0; i < H3_SCREEN_EFFECTS_PLAYING; i++)
	{
		struct h3_screen_effect const *e;
		float age, reach, strength;

		if (!screen_effects.playing[i].effect)
			continue;
		e = &screen_effects.effects[screen_effects.playing[i].effect - 1];
		age = screen_effect_age(i);
		if (age < 0.0f || age >= e->lifetime)
		{
			screen_effects.playing[i].effect = 0;
			continue;
		}
		if (screen_effects.playing[i].object_index != NONE)
		{
			struct object_datum *object = object_try_and_get(screen_effects.playing[i].object_index);

			if (object)
				point_from_line3d(&object->object.position, &screen_effects.playing[i].offset, 1.0f, &screen_effects.playing[i].point);
			else if (e->lifetime > 2.0f)
			{
				/* (an equipment's field, gone with it; a blast's outlives what blew) */
				screen_effects.playing[i].effect = 0;
				continue;
			}
		}
		reach = distance3d(eye, &screen_effects.playing[i].point);
		if (e->distance <= 0.0f || reach >= e->distance)
			continue;
		strength = screen_effect_sample(e->by_age, age / e->lifetime) * screen_effect_sample(e->by_distance, reach / e->distance) *
			screen_effect_by_angle(e, i, eye);
		if (frame_state.log && setting_on("HALO_H3_SCREEN_EFFECT_LOG", FALSE))
			platform_log("h3 frame: screen effect %d at %.3f s, %.2f wu: by age %.3f, distance %.3f, angle %.3f: strength %.3f", screen_effects.playing[i].effect - 1,
				age, reach, screen_effect_sample(e->by_age, age / e->lifetime), screen_effect_sample(e->by_distance, reach / e->distance),
				screen_effect_by_angle(e, i, eye), strength);
		if (strength <= 0.002f)
			continue;
		any = TRUE;
		*stops += e->exposure * strength;
		values[0] = 1.0f - (1.0f - values[0]) * (1.0f - e->desaturation * strength);
		values[1] += e->gamma_reduce * strength;
		values[2] += e->gamma_enhance * strength;
		for (c = 0; c < 3; c++)
		{
			values[3 + c] *= 1.0f + (e->filter[c] - 1.0f) * strength;
			values[6 + c] += e->floor[c] * strength;
		}
	}
	return any;
}

void h3_frame_screen_effect_set(float const *values)
{
	frame_screen_effect_on = values != NULL;
	if (values)
		memcpy(frame_screen_effect, values, sizeof(frame_screen_effect));
}

/* ---------- the sky's layers' own atmospheres */

/* Halo 3's render methods carry two fog flags and a setting's index: "no fog" (a sun's card, the moon, an added glow),
"own setting" (the index into the level's atmosphere settings), neither - the setting the rest of the frame is drawn
through. Valhalla's dome, clouds and mountains name setting 1 and one matte setting 3, as measured on the original's
draws. Each layer of the sky model is put through its own as it is drawn (port/linux/src/h3_sky_layer.h), from the eye
to the layer's own place, before it is blended; the frame pass then leaves the sky's pixels alone.
HALO_H3_SKY_LAYER_HAZE=0: one setting for every sky pixel, in the pass, as before */
int halo_h3_sky_layer;
float halo_h3_sky_values[18][4];

static struct
{
	boolean active;
	/* the exposure the last frame's pass took the sky's pixels as made at (0: none yet on this map) */
	float made;
	unsigned long generation;
} sky_layers;

int h3_sky_layers_enabled(void)
{
	return h3_frame_atmosphere_enabled() && setting_on("HALO_H3_SKY_LAYER_HAZE", TRUE);
}

static void sky_layer_values(int code, int at);
int h3_sky_maps_begin(void const *shader, float time, float const (*air)[4]);
void h3_sky_maps_end(void);
static boolean sky_model_now;

/* (a model's draws begin, h3_object_light.c h3_model_scale_begin: the sky's or not) */
void h3_sky_layer_begin(int sky)
{
	struct h3_frame_level const *f = &frame_level;
	float corner[3][3], sky_z_near;
	int i, k;

	halo_h3_sky_layer = 0;
	/* (a layer's maps drawn by their own program, h3_sky_maps.inc: until the next shader's draws, or the model's end) */
	h3_sky_maps_end();
	sky_model_now = sky != 0;
	sky_layers.active = sky && f->valid && f->sky_inscatter == 3 && h3_frame_atmosphere_enabled() && render.frustum.projection_valid;
	if (!sky_layers.active)
		return;
	for (i = 0; i < 3; i++)
	{
		real_point2d screen;
		real_point3d origin;
		real_vector3d vector;

		/* (the viewport's first corner, the one across from it, the one down from it) */
		screen.n[0] = i == 1 ? 1.0f : -1.0f;
		screen.n[1] = i == 2 ? 1.0f : -1.0f;
		render_camera_screen_to_world(&render.camera, &render.frustum, &screen, &origin, &vector);
		for (k = 0; k < 3; k++)
			corner[i][k] = vector.n[k];
	}
	memset(halo_h3_sky_values, 0, sizeof(halo_h3_sky_values));
	for (k = 0; k < 3; k++)
	{
		halo_h3_sky_values[1][k] = render.camera.position.n[k];
		halo_h3_sky_values[2][k] = corner[0][k];
		halo_h3_sky_values[3][k] = corner[1][k] - corner[0][k];
		halo_h3_sky_values[4][k] = corner[2][k] - corner[0][k];
	}
	sky_z_near = halo3_mode_sky_z_near();
	halo_h3_sky_values[1][3] = sky_z_near > 0.0f ? sky_z_near : render.camera.z_near;
	halo_h3_sky_values[2][3] = render.camera.z_far;
	/* (the pass shows a sky pixel at the frame's exposure over the one it takes it as made at: the haze is given that
	one, so it is shown at the frame's) */
	halo_h3_sky_values[11][0] = sky_layers.generation == halo_map_generation && sky_layers.made > 0.0f ? sky_layers.made :
		f->sky_bake_exposure > 0.0f ? f->sky_bake_exposure : f->bake_exposure > 0.0f ? f->bake_exposure : 1.0f;
	/* (render_sky.c draws the sky's model at 1 / 1024 of its size) */
	halo_h3_sky_values[11][1] = 1024.0f;
	/* (the dome: what the added layers have behind them) */
	halo_h3_sky_values[11][2] = f->sky_dome_light;
	sky_layer_values(f->sky_dome_layer, 12);
}

/* a layer's atmosphere by its code (H3_SKY_LAYER_*), at values[at..at + 5]; none: air that does nothing */
static void sky_layer_values(int code, int at)
{
	struct h3_frame_level const *f = &frame_level;
	struct halo_h3_frame_atmosphere const *a = code >= H3_SKY_LAYER_SETTING && code - H3_SKY_LAYER_SETTING < f->setting_count ?
		&f->settings[code - H3_SKY_LAYER_SETTING] :
		frame_state.atmosphere_valid && frame_state.generation == halo_map_generation ? &frame_state.atmosphere_now : &f->level;
	float (*v)[4] = &halo_h3_sky_values[at];
	int k;

	memset(v, 0, 6 * sizeof(*v));
	v[2][3] = v[3][3] = 1.0f;
	if (code == H3_SKY_LAYER_NONE || !a->on)
		return;
	for (k = 0; k < 3; k++)
	{
		v[0][k] = a->sun[k];
		v[1][k] = a->sun_intensity[k];
		v[2][k] = a->rayleigh[k];
		v[3][k] = a->mie[k];
		v[4][k] = a->rayleigh_theta[k];
		v[5][k] = a->mie_theta[k];
	}
	v[0][3] = a->g;
	v[1][3] = a->sea_level;
	v[2][3] = a->rayleigh_height > 0.0f ? a->rayleigh_height : 1.0f;
	v[3][3] = a->mie_height > 0.0f ? a->mie_height : 1.0f;
	v[4][3] = a->distance_bias;
	v[5][3] = a->maximum_thickness > 0.0f ? a->maximum_thickness : 100000.0f;
}

/* (a sky's draws of one shader begin) */
void h3_sky_layer_shader(void const *shader)
{
	int word = shader ? *(unsigned short const *)((char const *)shader + H3_SKY_LAYER_SHADER_WORD) : H3_SKY_LAYER_NONE;
	int light = word >> 8, k;

	h3_sky_maps_end();
	if (!sky_layers.active)
	{
		/* (a sky whose layers take no atmosphere of their own - ODST's: its maps still drawn each with its own
		transform and animation) */
		if (sky_model_now && shader)
			h3_sky_maps_begin(shader, (float)global_frame_parameters.game_time_sec, NULL);
		return;
	}
	sky_layer_values(word & 0xFF, 5);
	/* (the layer's light: the fourth of 3, 4 and 11) */
	for (k = 0; k < 3; k++)
		halo_h3_sky_values[k == 2 ? 11 : 3 + k][3] = light > 0 && light < H3_SKY_LAYER_LIGHTS ? frame_level.sky_layer_lights[light][k] : 1.0f;
	halo_h3_sky_layer = 1;
	if (shader)
		h3_sky_maps_begin(shader, (float)global_frame_parameters.game_time_sec, (float const (*)[4])halo_h3_sky_values);
}

int h3_draw_log_wanted(void);
void h3_frame_render(void)
{
	static long scenario_index = NONE;
	static boolean level;
	struct halo_h3_frame_parameters parameters;
	struct h3_frame_level const *f = &frame_level;
	float measured[2] = { 0.0f, 0.0f }, bake_stops, least, most, visr_on[4], visr_color[4], visr_target = 0.0f;
	static float cells[H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y];
	float measured_360[3] = { 0.0f, 0.0f, 0.0f }, level_effect[9], level_stops = 0.0f;
	boolean cells_valid = FALSE;
	boolean fixed_by_tag;
	boolean on;
	int i, k;

	/* (the main menu's lobby characters, lit per pixel: h3_menu_characters.c - into the frame as the
	scene's models are drawn, before the pass; with or without the pass) */
	{
		void h3_menu_characters_draw(void);

		h3_menu_characters_draw();
	}
	/* (the main menu's lightning and digging beams, from their effect tags: h3_menu_scene.c - their
	light into the frame's, before the pass exposes, blooms and tone-maps it) */
	{
		void h3_menu_scene_effects_draw(void);

		h3_menu_scene_effects_draw();
	}
	if (!halo_h3_frame_pass || !halo_h3_frame_float)
		return;
	if (scenario_index != global_scenario_index)
	{
		char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

		scenario_index = global_scenario_index;
		level = name && !strncmp(name, "h3\\", 3);
	}
	on = level && h3_frame_enabled() && f->valid && h3_level_direct_loaded();
	halo_h3_frame_float(on);
	/* (HALO_H3_FRAME_LOG=1: why a frame is or is not passed, when that changes) */
	if (HALO_ENV_TICK("HALO_H3_FRAME_LOG"))
	{
		static int was = -1;
		int now = (on ? 1 : 0) | (rasterizer_distortion_available() ? 2 : 0) | (main_get_window_count() > 1 ? 4 : 0) | (render.frustum.projection_valid ? 8 : 0) |
			(level ? 16 : 0) | (f->valid ? 32 : 0) | (h3_level_direct_loaded() ? 64 : 0);

		if (now != was)
			platform_log("h3 frame: state %d (1 on, 2 the frame's copy there, 4 more windows, 8 a projection, 16 a Halo 3 level, 32 its values, 64 loaded) at %.2f s", now, frame_seconds());
		was = now;
	}
	if (!on)
		return;
	/* (one window into the frame: not a mirror, nor split screens yet) */
	if (!rasterizer_distortion_available() || main_get_window_count() > 1 || !render.frustum.projection_valid)
		return;
	bake_stops = log2f(f->bake_exposure > 0.0f ? f->bake_exposure : 1.0f);
	least = f->exposure_minimum;
	most = f->exposure_maximum;
	/* (the outline is the kit's hud_camera_nightvision rule - a seven-tap
	depth Laplacian across and down, over the depth, saturated, times the
	class's color, faded by exp2(-(distance / radius)^8) - drawn here into the
	frame's light before the bloom and tone curve, where the kit draws it
	over the finished frame; HALO_ODST_VISR_SCALE is that difference, a
	STAND-IN fitted by eye (0.0125: the tag's 40 to 0.5). Every edge takes the
	environment's color: the classes - allies green, enemies red, items blue -
	need the kit's stencil marks, which this engine does not write) */
	/* (ODST's VISR: its outlines, and the level's vision mode camera fx's
	exposure range while it is on. HALO_ODST_VISR=0: none; HALO_ODST_VISR_ON=1
	on from the start, for tests) */
	{
		boolean visr = f->visr_valid && setting_on("HALO_ODST_VISR", TRUE) && (frame_visr || setting_on("HALO_ODST_VISR_ON", FALSE));

		visr_target = f->exposure_target;
		/* (Halo 3: ODST's files: the meter's target no brighter than HALO_ODST_TARGET_MOST (-2.5) - Uplift Reserve's
		-1.51 metered its sunny day to 1.95 stops, washed out in this engine's light, where its range's least, 1.0, reads
		as the 360's; the other missions' targets are under it but Kizingo's (-2.32). A STAND-IN fitted by eye.
		HALO_ODST_TARGET_MOST=0: the level's, as before) */
		if (h3_level_direct_loaded() && h3_level_odst())
		{
			float most_target = setting_float("HALO_ODST_TARGET_MOST", -2.5f);

			if (most_target != 0.0f && visr_target > most_target)
				visr_target = most_target;
		}

		memset(visr_on, 0, sizeof(visr_on));
		memset(visr_color, 0, sizeof(visr_color));
		if (visr)
		{
			visr_on[0] = 1.0f;
			visr_on[1] = f->visr_radius > 1.0f ? f->visr_radius : 30.0f;
			for (k = 0; k < 3; k++)
				visr_color[k] = f->visr_color[k] * setting_float("HALO_ODST_VISR_SCALE", 0.0125f);
			/* (and its target, 0x18: Kikowani's -4.06 where the level's is -6.97 - the night vision's view 2.9 stops
			brighter, as ODST's. Before, the level's target stayed, the outlines' light raised the meter and the view
			went darker with VISR on. HALO_ODST_VISR_TARGET=0: the level's, as before) */
			if (f->visr_exposure_valid)
			{
				least = f->visr_minimum;
				most = f->visr_maximum;
				if (setting_on("HALO_ODST_VISR_TARGET", TRUE) && f->visr_target > -20.0f && f->visr_target < 20.0f)
					visr_target = f->visr_target;
			}
			/* (a level with no vision mode camera fx of its own - Mombasa Streets: the night vision brightens the
			view all the same; the top of the frame's range raised HALO_ODST_VISR_STOPS (2) and its target
			HALO_ODST_VISR_TARGET_STOPS (0.75) - STAND-INS fitted by eye: a dark street comes up 2 stops, held at the
			range's top before, and a daylit one less than one - with the target raised by 2 too, Tayari Plaza's day
			went white) */
			else
			{
				float lift = setting_float("HALO_ODST_VISR_STOPS", 2.0f);

				most += lift;
				visr_target += setting_float("HALO_ODST_VISR_TARGET_STOPS", 0.75f);
			}
		}
	}
	if (frame_state.generation != halo_map_generation || !frame_state.started)
	{
		frame_state.generation = halo_map_generation;
		frame_state.started = TRUE;
		/* (the first frame's: the bake's, within the camera fx's range; before: the range's least, where it settles) */
		frame_state.stops = frame_state.at_least ? least : bake_stops < least ? least : bake_stops > most ? most : bake_stops;
		frame_state.last_time = frame_seconds();
		frame_state.history_count = frame_state.history_next = 0;
		frame_state.snapped = FALSE;
		frame_state.snap_count = 0;
		frame_state.atmosphere_setting = -1;
		frame_state.atmosphere_valid = FALSE;
		platform_log("h3 frame: on: the light made at %.2f stops, exposure %.2f..%.2f toward %.2f, sky light %.3f (ceiling %.2f stops), atmosphere %s%s, bloom %s, tone curve %s, exposure %s",
			bake_stops, least, most, f->exposure_target, f->sky_light,
			f->sky_light > 0.0f && frame_state.sky_white > 0.0f ? log2f(frame_state.sky_white / f->sky_light) : 99.0f, frame_state.atmosphere && f->level.on ? "on" : "off",
			f->sky_inscatter == 3 ? " (the sky's layers their own)" : f->sky_inscatter ? " (the sky its inscatter)" : "", frame_state.bloom ? "on" : "off", frame_state.tone ? "on" : "off",
			frame_state.stops_set ? "fixed" : frame_state.automatic ? "automatic" : "the level's");
	}
	/* (a camera fx whose exposure flags lack "auto-adjust target" (bit 2) is shown at its own stops:
	every level's has it (0x14), the main menu's does not (0x10, 0 stops) - its exposure was metered
	here like a level's. HALO_H3_FRAME_AUTO_ALWAYS=1: as before) */
	fixed_by_tag = f->exposure_flags != 0 && !(f->exposure_flags & 4) && !setting_on("HALO_H3_FRAME_AUTO_ALWAYS", FALSE);
	if (frame_state.stops_set)
		frame_state.stops = frame_state.stops_fixed;
	else if (fixed_by_tag)
	{
		/* (HALO_H3_FIXED_EXPOSURE_LIFT, 1.2 stops: a STAND-IN for this build's menu scene's light - its
		sky and plain as made here are about 2.3 times under the 360's direct captures once the effect
		and the encode are the 360's: the lobby's sky 14 22 48 against the capture's 27 40 73, the main
		menu's 9 14 37 against 22 33 62. With it: 31 44 82 and 23 36 78) */
		/* (the lift was one of five stand-ins for the menu's light - see h3_level.c's menu_sun_of. The
		menu's scene as it is made (its dim lightmap, its sky layers, its haze: 0.03..0.05 of white at 0 stops)
		comes out the captures' at 3 stops over the tag's 0 - the TOP of this camera fx's own range, 0..3 - with
		no other factor. So a camera fx that does not auto-adjust is shown at its range's most where that is a
		lobby's kind of range (the menu's 3; not globals\default's -6..6, lifted 1.2 as before). How the 360 gets
		there is not read from the tag: this build's own meter would stop at 0.24 stops on the same frame
		(HALO_H3_FRAME_AUTO_ALWAYS=1). HALO_H3_FIXED_EXPOSURE_LIFT=stops over the tag's: tests) */
		/* (against Xenia running the retail game - six of its main menu frames, the camera read out of its
		memory and this port's held there (HALO_H3_MENU_TRACK_AT) - the scene at the range's top (3 stops) was 1.30 stops over
		the 360's, its three channels alike, and at 1.5 stops 0.45 under: 1.9 over the tag's 0 meets it (+0.03; the
		lobbies' +1.1..+1.4 were the same excess). The direct captures matched earlier hold the same sky as Xenia's
		within a quarter stop (MobyGames' 24 34 64, Xenia's 20 29 57). H3_MENU_EXPOSURE_UNDER_TOP below the top) */
		/* (read from the 360 through Xenia - the menu's g_exposure.x is 0.669 = 2^0 / 1.4938, its camera fx's
		own 0 stops (exposure flags 0x10: no auto-adjust): the 360 shows the menu at the tag's stops. The 1.9 stops of
		the fitted menu (H3_MENU_EXPOSURE_UNDER_TOP under the range's top) and the screen's power of 1.3 were stand-ins that
		stood in for the menu's own composite, now read: its bloom alpha (frame x bloom.a), its effect's matrix and
		gamma, its encode, its sky's self-illumination share and the atmosphere's sun - see below and h3_level.c.
		HALO_H3_FIXED_EXPOSURE_LIFT=stops over the tag's: tests; HALO_H3_MENU_STOPS_R20=1: the earlier) */
		/* (a level whose camera fx does not auto-adjust - Sandbox's, flags 0x10, 0 stops in 0..0.75 - is shown at its
		own stops held within its range, as Halo 3 holds an exposure that is not metered: the earlier rule above is the
		main menu's alone. Read as the menu's, Sandbox came out 0.35 stops under its tag. HALO_H3_LEVEL_STOPS_R20=1: as
		before) */
		if (!f->menu && !HALO_ENV_TICK("HALO_H3_FIXED_EXPOSURE_LIFT") && !setting_on("HALO_H3_LEVEL_STOPS_R20", FALSE))
			frame_state.stops = f->exposure_stops < least ? least : f->exposure_stops > most ? most : f->exposure_stops;
		else
		frame_state.stops = f->exposure_stops + (HALO_ENV_TICK("HALO_H3_FIXED_EXPOSURE_LIFT") ? setting_float("HALO_H3_FIXED_EXPOSURE_LIFT", 1.2f) :
			setting_on("HALO_H3_MENU_STOPS_R20", !h3_frame_menu_from_data()) && f->exposure_maximum > f->exposure_stops && f->exposure_maximum <= 4.0f ?
				f->exposure_maximum - f->exposure_stops - H3_MENU_EXPOSURE_UNDER_TOP : 0.0f);
	}
	else if (!frame_state.automatic)
		frame_state.stops = bake_stops;

	memset(&parameters, 0, sizeof(parameters));
	parameters.viewport[0] = render.camera.viewport_bounds.x0;
	parameters.viewport[1] = render.camera.viewport_bounds.y0;
	parameters.viewport[2] = render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0;
	parameters.viewport[3] = render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0;
	for (k = 0; k < 3; k++)
		parameters.camera[k] = render.camera.position.n[k];
	for (i = 0; i < 4; i++)
	{
		real_point2d screen;
		real_point3d origin;
		real_vector3d vector;

		/* (the screen's y runs down: render_camera_screen_to_view) */
		screen.n[0] = (i & 1) ? 1.0f : -1.0f;
		screen.n[1] = (i & 2) ? -1.0f : 1.0f;
		render_camera_screen_to_world(&render.camera, &render.frustum, &screen, &origin, &vector);
		for (k = 0; k < 3; k++)
			parameters.corner[i][k] = vector.n[k];
	}
	parameters.z_near = render.camera.z_near;
	parameters.z_far = render.camera.z_far;
	if (!h3_menu_scene() && !frame_screen_effect_on && screen_effects_now(&render.camera.position, level_effect, &level_stops))
	{
		parameters.screen_effect[0] = 1.0f;
		parameters.screen_effect[1] = level_effect[0];
		parameters.screen_effect[3] = 1.0f;
		for (k = 0; k < 3; k++)
		{
			parameters.screen_filter[k] = level_effect[3 + k];
			parameters.screen_floor[k] = level_effect[6 + k];
		}
		parameters.screen_filter[3] = MAX(0.05f, 1.0f + level_effect[2] - level_effect[1]);
	}
	else if (frame_screen_effect_on && setting_on("HALO_H3_SCREEN_EFFECT", TRUE))
	{
		parameters.screen_effect[0] = 1.0f;
		for (k = 0; k < 3; k++)
		{
			parameters.screen_effect[1 + k] = frame_screen_effect[k];
			/* (the filter as the tag has it. HALO_H3_SCREEN_EFFECT_GAIN, 1: an earlier pass worked the
			effect after the tone curve and fitted a gain of 1.3 to captures; the pass now works it
			where the 360's final_composite does - d3d8_gl.c's composite - and takes none) */
			parameters.screen_filter[k] = frame_screen_effect[3 + k] * setting_float("HALO_H3_SCREEN_EFFECT_GAIN", 1.0f);
			parameters.screen_floor[k] = frame_screen_effect[6 + k];
		}
	}
	if (parameters.screen_effect[0] > 0.0f && frame_screen_effect_on)
	{
		/* (the effect's gamma, the power final_composite raises the filtered color's mean to: the tag's
		"gamma reduce" over its "gamma enhance" - which of the two darkens is a STAND-IN, the game's
		code makes the constant; the menu's 0.1 reduce -> 1.1, the dark parts darker) */
		/* (the fitted menu: "gamma reduce" LOWERS the power - (1 + enhance) / (1 + reduce), the menu's 1 / 1.1: the dim
		filtered picture lifted, not sunk. With the screen's power below, the direct captures' levels come out at
		the menu's own exposure with no gain: the main menu's sky 22 33 63 against MobyGames' 24 34 64, the
		lobby's 32 45 84 against Halopedia's 31 44 79 (a simulation on the captures' stills). The other way
		round - 1.1 - they are 13 20 42 and 21 31 60. HALO_H3_SCREEN_EFFECT_GAMMA=power: tests) */
		/* (from the data: the 360's own constant, read through Xenia from the main menu's final_composite pass: c232.x = 0.9
		for the menu's sefc (gamma reduce 0.1, enhance 0) - 1 + enhance - reduce, not the fitted (1 + enhance) / (1 + reduce),
		1/1.1. HALO_H3_SCREEN_EFFECT_GAMMA_R20=1: the fitted one) */
		parameters.screen_filter[3] = HALO_ENV_TICK("HALO_H3_SCREEN_EFFECT_GAMMA") ? setting_float("HALO_H3_SCREEN_EFFECT_GAMMA", 1.0f) :
			setting_on("HALO_H3_SCREEN_EFFECT_GAMMA_R20", !h3_frame_menu_from_data()) ? (1.0f + frame_screen_effect[2]) / (1.0f + frame_screen_effect[1]) :
			1.0f + frame_screen_effect[2] - frame_screen_effect[1];
		/* (the screen's power under the front end's screen effect: the filtered colour to this power before an sRGB
		encode. Fitted to two direct 360 captures, whose colours decoded by sRGB hold the filter's ratio to the power
		1.3 at every brightness: that is the 360's display ramp as it is sent to a BT.709 television (BT.709's
		encode of the ramp's value read as sRGB, about the power 1.28 over sRGB's), so with the 360's output - the
		ramp itself, a PC screen's - there is no power. HALO_H3_SCREEN_POWER=p: that power (with HALO_H3_OUTPUT_360=0,
		the fitted menu's 1.3)) */
		parameters.screen_effect[2] = setting_float("HALO_H3_SCREEN_POWER", h3_frame_menu_from_data() || frame_output_360() ? 0.0f : 1.3f);
		/* (from the data: the desaturation's weights: 1 Rec. 709's, as the 360's matrix; 0 the fitted 0.299 0.587 0.114) */
		parameters.screen_effect[3] = setting_on("HALO_H3_SCREEN_709", h3_frame_menu_from_data()) ? 1.0f : 0.0f;
	}
	/* (the player's SCREEN BRIGHTNESS: with the 360's output it bends the display ramp (h3_frame_display_ramp), set
	below; with another encode - a test's - the encoded picture to a power, 1.3 1.15 none 0.87 0.77 for the five steps,
	a STAND-IN) */
	{
		static float const powers[5] = { 1.3f, 1.15f, 0.0f, 0.87f, 0.77f };

		parameters.screen_floor[3] = powers[display_brightness_level()];
	}
	parameters.level = f->level;
	parameters.sky = f->sky;
	/* (the atmosphere of the cluster the eye is in, as Halo 3's frame is
	drawn through its camera's cluster's; moved to over a second when the
	eye changes cluster) */
	{
		int setting = render.cluster_index >= 0 && render.cluster_index < H3_FRAME_CLUSTERS ? f->cluster_setting[render.cluster_index] : -1;
		double now = frame_seconds();
		float share;

		if (setting >= 0 && setting < f->setting_count)
		{
			if (frame_state.atmosphere_setting != setting)
			{
				if (frame_state.log)
					platform_log("h3 frame: cluster %ld: atmosphere setting %d %s", (long)render.cluster_index, setting, f->setting_names[setting]);
				frame_state.atmosphere_setting = setting;
				if (!frame_state.atmosphere_valid)
					frame_state.atmosphere_now = f->settings[setting];
				frame_state.atmosphere_valid = TRUE;
			}
			share = (float)(now - frame_state.atmosphere_time) * 2.0f;
			frame_state.atmosphere_time = now;
			if (share > 1.0f || share < 0.0f || frame_state.instant)
				share = 1.0f;
			{
				float *from = (float *)&frame_state.atmosphere_now.sun[0];
				float const *to = (float const *)&f->settings[setting].sun[0];
				int n, count = (int)((sizeof(struct halo_h3_frame_atmosphere) - offsetof(struct halo_h3_frame_atmosphere, sun)) / sizeof(float));

				for (n = 0; n < count; n++)
					from[n] += (to[n] - from[n]) * share;
				frame_state.atmosphere_now.on = f->settings[setting].on;
			}
			parameters.level = frame_state.atmosphere_now;
		}
	}
	if (!frame_state.atmosphere)
		parameters.level.on = FALSE;
	parameters.sky_inscatter = frame_state.atmosphere && f->sky.on ? f->sky_inscatter : 0;
	memcpy(parameters.sky_radius, f->sky_radius, sizeof(parameters.sky_radius));
	memcpy(parameters.sky_ground, frame_sky_ground, sizeof(parameters.sky_ground));
	if (!frame_state.atmosphere || !parameters.level.on)
		parameters.sky_ground[0] = 0.0f;
	/* (3 leaves the sky's pixels alone but for the level's edge: the ground's haze goes before it) */
	if (parameters.sky_inscatter == 3 && parameters.sky_ground[0] > 0.0f)
		parameters.sky_inscatter = 0;
	/* (the frame was kept before the menu's effects - see h3_frame_keep_before_effects) */
	parameters.sky_ground[3] = frame_kept ? 1.0f : 0.0f;
	frame_kept = FALSE;
	parameters.bake_exposure = f->bake_exposure > 0.0f ? f->bake_exposure : 1.0f;
	parameters.sky_bake_exposure = f->sky_bake_exposure > 0.0f ? f->sky_bake_exposure : parameters.bake_exposure;
	parameters.exposure = exp2f(frame_state.stops);
	/* the sky's ceiling: its pixels shown at no more than the
	exposure that brings its brightest broad layer's mean light to
	sky_white of white - the pass shows a sky pixel at exposure / its
	bake's, so the bake's is raised by what the frame's is over the
	ceiling. The Covenant's camera fx holds 3..4.5 stops, at which its sky
	dome (atmosphere inscatter at full thickness) was white; Halo 3's own
	frames of the beach show a pale blue sky at the same ground brightness.
	A STAND-IN fitted to those frames (0.65: their sky's light before the
	tone curve); what Halo 3's sky shaders do that this engine's bake does
	not is not known. A sky made as its inscatter alone (no sky model) is
	not held. HALO_H3_SKY_WHITE=0: off, as before */
	/* the sky's pixels at the camera fx's SELF-ILLUMINATION exposure: Halo 3's camera fx keeps one
	for self-illuminated surfaces - its preferred stops (0xC8) and how much of the exposure's change from them
	it follows (0xD8: "0 means no change at all, 1 means it will equal the normal exposure", the kit's field
	notes) - and a Halo 3 sky is self-illuminated (its layers' light is their own). Before, the sky was shown
	at the frame's exposure: where a dark interior holds it at the camera fx's top - Construct's monitor
	start, 1 stop, against its self-illumination's 0 preferred and 0.30 of the change, 0.3 stops - the sky
	through the gap under the platform was shown 0.7 stop over its own and bloomed white. Not on the main
	menu (its self-illumination scale is worked in its bake, menu_self_illum_of). HALO_H3_SKY_SELF_ILLUM=0:
	the frame's exposure, as before */
	if (f->self_illum_read && !h3_menu_scene() && setting_on("HALO_H3_SKY_SELF_ILLUM", TRUE))
	{
		float own = f->self_illum_preferred + f->self_illum_change * (frame_state.stops - f->self_illum_preferred);

		parameters.sky_bake_exposure *= exp2f(frame_state.stops - own);
	}
	if (frame_state.sky_white > 0.0f && f->sky_light > 0.0f && parameters.sky_inscatter != 1)
	{
		float ceiling = frame_state.sky_white / f->sky_light;

		if (parameters.exposure > ceiling)
			parameters.sky_bake_exposure *= parameters.exposure / ceiling;
	}
	sky_layers.made = parameters.sky_bake_exposure;
	sky_layers.generation = halo_map_generation;
	/* the sky's pixels held to the frame's one range. Halo 3 draws its sky and its level into
	the same target at the frame's exposure, a target of one range, and blooms and meters from it; here a
	level surface holds up to 4 x white at the bake's exposure (its texel sqrt(light x exposure) / 2 through
	the doubling texture pass), shown at exposure / bake's, while a sky pixel is shown at exposure / the
	sky's bake's, with no such bound: Construct's sun-side clouds and the sun's additive layers seen
	through the gap under the monitor's start (the exposure at the camera fx's top for the dark interior:
	the sky at 2 / 0.18 of its bake) were 40 x white and bloomed into a white blob across the view. Now a
	sky pixel is shown at no more than a level surface can be - 4 x the frame's exposure over the bake's -
	which also bounds the bloom it gives (its source the frame). Not on the main menu (its sky is made to
	the captures). HALO_H3_SKY_RANGE: the 4 (0 off) */
	{
		float range = setting_float("HALO_H3_SKY_RANGE", 4.0f);

		parameters.sky_most = range > 0.0f && !h3_menu_scene() ? range * parameters.exposure / parameters.bake_exposure : 0.0f;
		/* (a sky's cards of their own light - a sun's disc, tens of times white by its tag (h3_sky_cards.h) - are not the
		sky that bound was set for: Halo 3's soft glow round its sun is the bloom of that light, and held to the bound
		the glow was next to nothing. The sky's other layers are 8-bit maps, none past white at the sky's own exposure;
		what a sky pixel holds past that is a card's light, and is shown as it is, over the bound.
		HALO_H3_SKY_CARDS_BOUND=1: bound as the rest, as before) */
		parameters.sky_card_floor = parameters.sky_most > 0.0f && f->sky_cards && !setting_on("HALO_H3_SKY_CARDS_BOUND", FALSE) ?
			parameters.exposure / parameters.sky_bake_exposure : 0.0f;
	}
	parameters.bloom_point = f->bloom_point;
	parameters.bloom_inherent = f->bloom_inherent;
	/* (Halo 3: ODST's files: their bloom at 0.3 - HALO_ODST_BLOOM_SCALE, a STAND-IN fitted by eye. At the camera fx's
	own, Uplift Reserve's daylight went to a milky haze and NMPD's white walls glowed, its bloom point 0 and inherent
	bloom 1 blooming the whole frame. Halo 3's own levels as before) */
	{
		boolean h3_level_odst(void);
		float odst = h3_level_direct_loaded() && h3_level_odst() ? setting_float("HALO_ODST_BLOOM_SCALE", 0.3f) : 1.0f;

		parameters.bloom_intensity = frame_state.bloom ? f->bloom_intensity * frame_state.bloom_scale * odst : 0.0f;
	}
	memcpy(parameters.bloom_colors, f->bloom_colors, sizeof(parameters.bloom_colors));
	/* the effects' light in the bloom. Halo 3 draws its effects into the frame's high-range light before the
	bloom chain and its muzzle flashes and explosion fire are sums of light on top
	of the scene (additive x alpha) - past white where they stack, so they glow: the
	original's soft glow round a burst's flash and a frag's fire. Here they are drawn after the mark (effects_mark)
	into the root frame, added after the exposure and held at white (d3d8_gl.c's light pass): under the bloom point
	(1.2 on Sandtrap), they gave no glow. Now the light each effect adds, times HALO_H3_EFFECTS_BLOOM more (4: a
	STAND-IN - the effects' own high-range intensity is not read; fitted by eye to the factory's assault rifle and frag
	frames), is put into the bloom's source - the picture's own light as before, the exposure meter's intensity as
	before (its alpha). 0: as before. Not on the main menu (its effects are drawn in its own pass).
	(Later: no gain - the effects' UNCLIPPED colour into the
	bloom's source through the same threshold (d3d8_gl.c); HALO_H3_EFFECTS_BLOOM 1, the x4 gone; the particles' own
	mark (its full-frame copy) only with HALO_H3_EFFECTS_BLOOM_PARTICLES=1, a test) */
	parameters.effects_bloom = h3_menu_scene() ? 0.0f : setting_float("HALO_H3_EFFECTS_BLOOM", 1.0f);
	/* (ODST's files: a muzzle flash's light into the bloom at a quarter - HALO_ODST_EFFECTS_BLOOM, a STAND-IN fitted by
	eye: the silenced SMG's flash blew out a third of the view) */
	{
		boolean h3_level_odst(void);

		if (h3_level_direct_loaded() && h3_level_odst())
			parameters.effects_bloom *= setting_float("HALO_ODST_EFFECTS_BLOOM", 0.25f);
	}
	{
		static int bloom_all = -1;

		if (bloom_all < 0)
			bloom_all = setting_on("HALO_H3_EFFECTS_BLOOM_ALL", FALSE);
		parameters.effects_bloom_all = bloom_all;
	}
	parameters.particles_linear = h3_frame_particles_linear() && frame_effects_unexposed;
	/* (final_composite's defaults: white, linear, quadratic, cubic) */
	parameters.tone[0] = frame_state.tone ? 1.4938015821857215f : 1.0f;
	parameters.tone[1] = frame_state.tone ? 1.0041494251232542f : 1.0f;
	parameters.tone[2] = 0.0f;
	parameters.tone[3] = frame_state.tone ? -0.15f : 0.0f;
	/* (the encode: the Xbox 360's output - tone curve, x 32 into its 10-bit float target read as 0..1023, the game's
	display ramp (h3_frame_display_ramp) -, for a level's frame and the front end's alike: the 360 sends both down one
	path, final_composite into a 2_10_10_10_FLOAT target, the interface or HUD drawn over it there, the same memory
	taken as 2_10_10_10 and resolved to the front buffer. The front end kept an encode of its own before - sRGB after
	the filtered colour to the power 1.3, fitted to captures; that power was the ramp as the 360 sends it to a BT.709
	television (BT.709's encode of the ramp's value read as sRGB comes to about the power 1.28 over sRGB's), which is
	what the captures held. HALO_H3_OUTPUT_360=0: the earlier encodes below; HALO_H3_DISPLAY_POWER=p: a power) */
	parameters.display_power = frame_state.display_power;
	if (frame_output_360())
		parameters.display_power = -3.0f;
	/* (without it: under a screen effect - the front end - the 360's four lines (custom_gamma_correct's literals),
	darker than sRGB under 1/16 of white; a level's own screen effects leave the level's encode alone.
	HALO_H3_DISPLAY_360: 0 never, 1 under the front end's screen effect (default), 2 always) */
	{
		int piecewise = (int)setting_float("HALO_H3_DISPLAY_360", 1.0f);

		if (frame_state.display_power == 0.0f && parameters.display_power == 0.0f && (piecewise == 2 || (piecewise == 1 && frame_screen_effect_on && parameters.screen_effect[0] > 0.0f && parameters.screen_effect[2] <= 0.0f)))
			parameters.display_power = -1.0f;
	}
	/* (first reading: the main menu's picture as the 360 composes it, read from Xenia's command buffers on the menu: its bloom
	chain there is the quarter-size source (downsample_4x4_block_bloom, then the pass that takes the larger of it and the
	8-bit frame's: its colour the bloom curve's, its ALPHA the intensity) blurred once by kernel_5 at scale 1, and
	final_composite takes frame x bloom.a + bloom. On a level the chain ends in "add", whose alpha is the small sizes'
	(bloom_add_alpha1 writes 1): frame x 1 + bloom, as this pass did. HALO_H3_MENU_BLOOM_ALPHA=0: the level's way) */
	/* (corrected: NOT so. Every whole frame of the main menu in Xenia's command buffers (the post-process loads in order,
	walked by script) runs the level's chain: downsample_4x4_block_bloom, the max pass, kernel_5,
	bloom_add_alpha1, kernel_5, add, kernel_5, final_composite - so the menu's bloom.a is 1 as a level's. The first reading took a
	ring fragment where a frame's chain was cut short. With frame x I the picture was the blurred bloom alone where the
	frame is dark (the menu 0.4..2 stops under Xenia, soft where Xenia's is sharp). HALO_H3_MENU_BLOOM_ALPHA=1: the first reading's) */
	parameters.bloom_alpha = h3_menu_scene() && frame_state.bloom && setting_on("HALO_H3_MENU_BLOOM_ALPHA", FALSE) ? 1.0f : 0.0f;
	/* (HALO_H3_MENU_BT709=1, a test: the front end's picture by BT.709's encode of the light itself, an earlier reading of
	the captures) */
	if (h3_menu_scene() && parameters.screen_effect[0] > 0.0f && parameters.screen_effect[2] <= 0.0f && frame_state.display_power == 0.0f &&
		setting_on("HALO_H3_MENU_BT709", FALSE))
		parameters.display_power = -2.0f;
	/* (the ramp's exponent by the player's brightness setting, which then bends the ramp and raises nothing after it) */
	parameters.ramp[0] = h3_frame_ramp_exponent();
	parameters.ramp[1] = h3_frame_ramp_bt709() ? 1.0f : 0.0f;
	if (parameters.display_power < -2.5f)
		parameters.screen_floor[3] = 0.0f;
	parameters.meter_center = frame_state.meter_center;
	parameters.debug = frame_state.debug;
	memcpy(parameters.visr, visr_on, sizeof(parameters.visr));
	memcpy(parameters.visr_color, visr_color, sizeof(parameters.visr_color));
	frame_last.valid = TRUE;
	frame_last.level = parameters.level;
	frame_last.sky_inscatter = parameters.sky_inscatter == 3 ? 0 : parameters.sky_inscatter;
	frame_last.exposure = parameters.exposure;
	memcpy(frame_last.sky_ground, parameters.sky_ground, sizeof(frame_last.sky_ground));
	cells_valid = FALSE;
	if (frame_state.meter_360)
	{
		for (i = 0; i < H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y; i++)
			cells[i] = -1.0f;
		parameters.meter_cells = cells;
	}
	/* (a level's screen effects' stops: over what the camera's own exposure comes to) */
	if (level_stops != 0.0f)
	{
		parameters.exposure *= exp2f(level_stops);
		parameters.sky_most *= exp2f(level_stops);
		parameters.sky_card_floor *= exp2f(level_stops);
	}
	/* (an added Halo 3 particle's light is made at the bake's exposure: the next frame's shown at this one's -
	the pass adds the effects as drawn) */
	{
		static int scaled = -1;

		if (scaled < 0)
			scaled = setting_on("HALO_H3_FX_PARTICLE_EXPOSURE", TRUE);
		frame_particle_scale = scaled && frame_effects_unexposed && parameters.bake_exposure > 0.0f && parameters.exposure > 0.0f ?
			(h3_frame_particles_linear() ? parameters.exposure / parameters.bake_exposure :
			sqrtf(parameters.exposure / parameters.bake_exposure)) : 1.0f;
		frame_added_exposure = frame_effects_unexposed && parameters.exposure > 0.0f ? parameters.exposure : 0.0f;
	}
	halo_h3_frame_pass(&parameters, measured);
	if (level_stops != 0.0f)
	{
		measured[0] -= level_stops;
		measured[1] -= level_stops;
	}
	/* (the per-draw log's record of the frame's own passes - exposure, tone, bloom - as the reference's final
	composite constants) */
	if (h3_draw_log_wanted())
	{
		void xgpu_draw_log_note(char const *pass, char const *members);
		char note[700];

		snprintf(note, sizeof(note), "\"consts\":{\"exposure\":%.4f,\"exposure_stops\":%.3f,\"bake_exposure\":%.4f,"
			"\"sky_bake_exposure\":%.4f,\"tone\":[%.4f,%.4f,%.4f,%.4f],\"display_power\":%.4f,\"bloom\":[%.4f,%.4f,%.4f],"
			"\"screen_effect\":[%.3f,%.3f,%.3f,%.3f],\"screen_filter\":[%.3f,%.3f,%.3f,%.3f],\"measured\":[%.4f,%.4f],"
			"\"viewport\":[%d,%d,%d,%d]}", parameters.exposure, frame_state.stops, parameters.bake_exposure,
			parameters.sky_bake_exposure, parameters.tone[0], parameters.tone[1], parameters.tone[2], parameters.tone[3],
			parameters.display_power, parameters.bloom_point, parameters.bloom_inherent, parameters.bloom_intensity,
			parameters.screen_effect[0], parameters.screen_effect[1], parameters.screen_effect[2], parameters.screen_effect[3],
			parameters.screen_filter[0], parameters.screen_filter[1], parameters.screen_filter[2], parameters.screen_filter[3],
			measured[0], measured[1], parameters.viewport[0], parameters.viewport[1], parameters.viewport[2], parameters.viewport[3]);
		xgpu_draw_log_note("h3_frame_composite", note);
	}
	if (parameters.meter_cells)
	{
		cells_valid = cells[0] >= 0.0f;
		if (cells_valid)
			meter_360(f, cells, f->sensitivity, measured_360);
	}
	/* (whether the level's scene has been in the frame - the meter read light: a level's first
	frames are drawn before its scene is, black; the front end waits for it with its interface) */
	if (frame_scene_generation != halo_map_generation)
	{
		frame_scene_generation = halo_map_generation;
		frame_scene_lit = FALSE;
	}
	if (measured[0] > -12.0f)
		frame_scene_lit = TRUE;
	if (HALO_ENV_TICK("HALO_H3_FRAME_LOG"))
	{
		static int count, every = -1;

		/* (HALO_H3_FRAME_LOG=2: every 20th pass for the whole run, not the first 400 alone) */
		if (every < 0)
			every = atoi(getenv("HALO_H3_FRAME_LOG")) >= 2;
		if ((count < 400 || every) && count++ % 20 == 0)
			platform_log("h3 frame: pass %d at %.2f s: metered %.2f %.2f, stops %.2f, effect %.0f, camera %.1f %.1f %.1f, cluster %ld", count, frame_seconds(), measured[0], measured[1],
				frame_state.stops, parameters.screen_effect[0], render.camera.position.x, render.camera.position.y, render.camera.position.z, (long)render.cluster_index);
	}

	/* the exposure for the next frame: the meter's reading (anti-bloom:
	the log of the mean instead of the mean log) as the scene's own - less
	this frame's stops -, the stops that bring it to the target, followed
	as far as exposure_follow says, within the camera fx's range; moved
	there by the camera fx's blend speed an update (its delay apart), no
	more than its maximum change */
	{
		double now = frame_seconds();
		float reading = cells_valid ? measured_360[2] :
			measured[0] + (measured[1] - measured[0]) * (f->anti_bloom < 0.0f ? 0.0f : f->anti_bloom > 1.0f ? 1.0f : f->anti_bloom);
		/* (the meter in the 360's units. The 360 meters the frame it drew, and that frame holds the light x its exposure
		constant, 2^stops / the tone curve's white (1.4938); this pass's frame holds the light x 2^stops, so its meter
		read 0.58 stops over the 360's and the exposure settled that far under: Guardian's views in the 360's own order
		were shown at 1.26..1.62 stops where the 360 goes from 1.73 to 2.14. HALO_H3_METER_UNITS=0: as before) */
		float units = frame_state.meter_units && parameters.tone[0] > 1.0f ? log2f(parameters.tone[0]) : 0.0f;
		float scene = reading - units - frame_state.stops;
		float wanted = frame_state.stops + frame_state.exposure_follow * (visr_target - scene - frame_state.stops);
		float elapsed = (float)(now - frame_state.last_time);

		frame_state.last_time = now;
		if (wanted < least)
			wanted = least;
		if (wanted > most)
			wanted = most;
		/* the exposure Halo 3 settles at is its camera fx's LEAST stops: in all 27 views the graphics
		factory captured on 9 levels (Valhalla, Sandtrap, Guardian, The Pit, Construct, Sierra 117, Crow's Nest, The
		Storm, The Ark; the original's frame and the draw diff's g_exposure.x), dark interiors and bright
		sand alike, the original's exposure was near the range's bottom - within 0.16 stops; below the least in 15 views
		(Sierra, Guardian, Pit, Storm, Ark) and moving at one spot (Sandtrap 0.20 / 0.22 / 0.23 / 0.41; a frag's frame +0.16): a
		live meter, not a pinned value, so this is a STAND-IN; every view a still capture near a spawn (Crow's Nest 0.00 of 0.00..3.50,
		The Pit 0.44-0.47 of 0.50..2.50, Guardian 1.13-1.21 of 1.25..2.50, Construct -0.40/-0.46 of -0.50..1.00,
		Sandtrap 0.22 of 0.25..2.50) - where this meter alone drove the dark levels to the range's TOP (The Pit
		2.49: the frame +2 stops; Crow's Nest +2.97, Sierra 117 +2.78 in the factory's scores). STAND-IN as a rule:
		no view had the original above its least, so its meter wants less than that everywhere measured.
		HALO_H3_EXPOSURE_AT_LEAST=0: the meter's, as before */
		if (frame_state.at_least)
			wanted = least;
		if (frame_state.automatic && !fixed_by_tag && !frame_state.stops_set && measured[1] > -15.0f)
		{
			/* (a level's first lit frames set the exposure at once - the median of the first five lit
			frames' wanted stops (one frame may be sky alone or a part still loading) - the live exposure from the start,
			not climbing from the bake's for seconds. Inferred: the 360's first frames were not captured.
			HALO_H3_EXPOSURE_FIRST_SNAP=0: from the bake's, as before) */
			if (frame_state.round5 && !frame_state.snapped && frame_scene_lit && setting_on("HALO_H3_EXPOSURE_FIRST_SNAP", TRUE))
			{
				frame_state.snap_values[frame_state.snap_count++] = wanted;
				if (frame_state.snap_count >= 5)
				{
					float v[5], t;
					int a, b;

					memcpy(v, frame_state.snap_values, sizeof(v));
					for (a = 0; a < 5; a++)
						for (b = a + 1; b < 5; b++)
							if (v[b] < v[a])
								t = v[a], v[a] = v[b], v[b] = t;
					frame_state.snapped = TRUE;
					frame_state.stops = v[2];
					frame_state.history_count = frame_state.history_next = 0;
				}
			}
			if (frame_state.instant)
				frame_state.stops = wanted;
			else
			{
				float interval = f->exposure_delay > 0.001f ? f->exposure_delay : 1.0f / 30.0f;
				float updates = elapsed / interval, share, change;

				/* the exposure moves toward the MEAN of the last 64 updates' wanted stops, not this
				frame's: Halo 3 keeps them in a ring of 64 floats beside its camera fx's values (found in Xenia's
				memory - guest 0xa56fbc70 on Construct, its index before it - moving with the exposure, a frame's
				wanted stops each, scattered +-0.04 while the exposure held still), and its exposure after a view
				change follows that ramp (2.1 s) and then the blend: on Valhalla (blend 0.01) 0.89 0.73 0.61 0.42
				0.28 of the step left 1, 2, 3, 4.5, 6.3 s after, where the blend alone leaves 0.73 0.53 0.39 0.26
				0.15 and the mean then the blend 0.93 0.75 0.55 0.36 0.21. That the game takes the ring's mean is
				inferred from that. HALO_H3_EXPOSURE_HISTORY=n: n updates (0: this frame's alone) */
				if (frame_state.history_updates >= 1.0f)
				{
					double sum = 0.0;
					int n, k, used = 0;

					frame_state.history[frame_state.history_next] = wanted;
					frame_state.history_time[frame_state.history_next] = now;
					frame_state.history_next = (frame_state.history_next + 1) % H3_FRAME_HISTORY;
					if (frame_state.history_count < H3_FRAME_HISTORY)
						frame_state.history_count++;
					for (n = 0; n < frame_state.history_count; n++)
					{
						k = (frame_state.history_next - 1 - n + H3_FRAME_HISTORY) % H3_FRAME_HISTORY;
						if (n > 0 && now - frame_state.history_time[k] >= frame_state.history_updates * interval)
							break;
						sum += frame_state.history[k];
						used++;
					}
					wanted = (float)(sum / used);
				}

				if (updates > 30.0f)
					updates = 30.0f;
				share = 1.0f - powf(1.0f - (f->exposure_blend_speed > 0.0f && f->exposure_blend_speed < 1.0f ? f->exposure_blend_speed : 0.05f), updates);
				change = (wanted - frame_state.stops) * share;
				if (f->exposure_maximum_change > 0.0f)
				{
					float limit = f->exposure_maximum_change * updates;

					if (change > limit)
						change = limit;
					if (change < -limit)
						change = -limit;
				}
				frame_state.stops += change;
			}
		}
		if (frame_state.log && now - frame_state.log_time >= 1.0)
		{
			frame_state.log_time = now;
			platform_log("h3 frame: exposure %.3f stops (wanted %.3f), meter mean log %.3f, log mean %.3f, scene %.3f; 360 meter %s: mean log %.3f, log mean %.3f",
				frame_state.stops, wanted, measured[0], measured[1], scene, cells_valid ? "on" : "off", measured_360[0], measured_360[1]);
			if (cells_valid && HALO_ENV_TICK("HALO_H3_METER_LOG"))
			{
				int y, x;

				for (y = 0; y < H3_FRAME_CELLS_Y; y++)
				{
					char line[H3_FRAME_CELLS_X * 7 + 1];

					for (x = 0; x < H3_FRAME_CELLS_X; x++)
						snprintf(line + 7 * x, 8, "%7.2f", log2f(0.00001f + cells[y * H3_FRAME_CELLS_X + x]));
					platform_log("h3 frame:   %s", line);
				}
			}
		}
	}
}

/* Halo 3's first-person view, as the original draws it (a playtest found the weapon view off; measured on
the graphics factory's golden frames of the retail game - first-person pairs on Sandtrap, Valhalla, Guardian ...: the world was
1.32x too wide and drawn 0.22 half-heights too high, the weapon's display 54 / 51 pixels (of 640 x 360) left of and
above the original's, its digits ~0.8x the size):
1. the view spans the unit's field of view (70 degrees, x Halo CE's 0.85 on the tangent: 61.5 degrees) across the
   screen's WIDTH - this engine's Hor+ (the 4:3 view widened) drew ~77 across 16:9 and the world 1.32x small;
2. the camera looks above the aim: turned up by the angle that puts the aim 7/32 of the half height under the
   middle (4.19 degrees at 16:9) - the world is drawn lower and Halo 3's lowered reticle sits on the aim (the original's
   frames: the reticle's centre at y 219.5 of 360 in the factory's Sandtrap first-person HUD golden frame = 7/32 under the middle);
3. the first-person weapon is held along the aim (turned back down by that angle about the camera) and drawn
   1.12x larger about the middle - the 1.12 is inferred (a STAND-IN: fitted by eye to the weapon's display on the
   original's Sandtrap and Valhalla frames, within a few pixels; not confirmed yet).
Sources: the original's frames only (the factory's golden frames: world scale 1.32 by an edge fit, the reticle's place,
the weapon display's place). (A residual of +16..+20 of 720 pixels, the world too high on 10 fp views, is the
golden frames' own aim, not this rule: the Xbox 360 game's camera block (under Xenia) reads 5.1 degrees above its aim where 7/32 gives
4.19 - its player's aim was ~0.9 degrees above level.)
The across-width rule is measured at 16:9 only: a view wider than 16:9 - a stacked
2-player split-screen view (1280 x 360, 3.56:1), a 21:9 or 32:9 screen - keeps 16:9's height (its sides widen)
instead of narrowing to a slit. A PORT DECISION until the original's 2-player view is measured.
Only on foot, unzoomed, in first person, on a Halo 3 level (not the main menu);
zoomed, seated and third-person views as before. HALO_H3_FOV_ACROSS_WIDTH=0, HALO_H3_RETICLE=0 (or a fraction),
HALO_H3_FP_SCALE=1 undo each; HALO_H3_FP_VIEW_LOG=1 logs the view. */
static float h3_fp_view_pitch[4];
static float h3_fp_view_half_height_tangent[4];
static float h3_fp_view_weapon_ratio[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   /* (the unzoomed view's tangent over rfix2's) */
/* (how far under the middle the aim sits, a share of the half height: the unzoomed view's, kept for a zoom - -1 not
made yet) */
static float h3_fp_view_aim_fraction[4] = { -1.0f, -1.0f, -1.0f, -1.0f };

static float h3_fp_env_of(char const *value, float fallback)
{
	return value && *value ? (float)atof(value) : fallback;
}

#define h3_fp_env(name, fallback) h3_fp_env_of(HALO_ENV_TICK("" name), (fallback))

boolean hud1_zoom_first_person_on_foot(short local_player_index);

/* the view of local player lp (main.c's set_window_camera_values, after this engine has set it): eligible = on
foot, unzoomed, first person; aspect = the viewport's width over height */
void h3_first_person_view(short local_player_index, boolean eligible, float aspect, real *vertical_field_of_view,
	real_vector3d *forward, real_vector3d *up)
{
	boolean h3_menu_scene(void);
	float half, fraction, pitch = 0.0f;

	if (local_player_index < 0 || local_player_index >= 4)
		return;
	h3_fp_view_pitch[local_player_index] = 0.0f;
	h3_fp_view_half_height_tangent[local_player_index] = 0.0f;
	/* (a zoom's view in first person on foot - each level's own field of
	view, moved over the updates after the press, the aim kept 7/32 of the half height under the middle as unzoomed;
	hud1_zoom.c, which keeps the unzoomed view below. HALO_H3_HUD1=0: the engine's zoom as before) */
	if (!eligible && !h3_menu_scene() && aspect > 0.0f && vertical_field_of_view && forward && up &&
		hud1_zoom_first_person_on_foot(local_player_index))
	{
		boolean hud1_zoom_view(short local_player_index, float unzoomed_half, float aspect, float *half, float *pitch);
		float zoom_half, zoom_pitch;

		if (hud1_zoom_view(local_player_index, 0.0f, aspect, &zoom_half, &zoom_pitch))
		{
			float c = cosf(zoom_pitch), s = sinf(zoom_pitch);
			real_vector3d f = *forward, u = *up;

			*vertical_field_of_view = 2.0f * atanf(zoom_half);
			forward->i = f.i * c + u.i * s, forward->j = f.j * c + u.j * s, forward->k = f.k * c + u.k * s;
			up->i = u.i * c - f.i * s, up->j = u.j * c - f.j * s, up->k = u.k * c - f.k * s;
			h3_fp_view_half_height_tangent[local_player_index] = zoom_half;
			h3_fp_view_pitch[local_player_index] = zoom_pitch;
		}
		return;
	}
	if (!eligible || h3_menu_scene() || !(aspect > 0.0f) || !vertical_field_of_view || !forward || !up)
		return;
	half = tanf(0.5f * *vertical_field_of_view);
	h3_fp_view_weapon_ratio[local_player_index] = 1.0f;
	if (h3_fp_env("HALO_H3_FOV_ACROSS_WIDTH", 1.0f) != 0.0f)
	{
		/* (this engine's vertical tangent is 0.75 x 0.85 x the unit's tangent - Hor+ from a 4:3 picture. rfix2 drew the
		same 0.85 x the unit's tangent across the width: 61.5 degrees across 16:9, 37.0 high) */
		float across = half / 0.75f / (aspect > 16.0f / 9.0f ? 16.0f / 9.0f : aspect);

		if (h3_fp_env("HALO_H3_FOV_MEASURED", 1.0f) != 0.0f)
		{
			/* (mp-gaps, spec h3/hud-zoom.md HZ-2, HZ-6: the unzoomed view as measured from the frame's projection -
			43.50 degrees high, 70.69 across at 16:9 (half tangent 0.3989); a screen narrower than 16:9 the
			non-widescreen picture's, measured at 5:4: 47 degrees high (half tangent 0.4348) - the two bases
			hud1_zoom.c's levels divide. The engine's own tangent over its default (a 70 degree unit) carries the
			player's field of view setting. A view wider than 16:9 keeps 16:9's height, as before.
			The first-person weapon keeps the size on screen it had (rfix2's 1.12 on the 37 degree view: no spec rule
			for the weapon's own view yet, Q-R9-5 / Q-MPG-1): its projection scaled by the views' ratio.
			HALO_H3_FOV_MEASURED=0: rfix2's view) */
			float setting = half / (0.75f * 0.85f * 0.7002075f);
			float measured = (aspect >= 1.7f ? 0.3989f : 0.4348f) * setting;

			h3_fp_view_weapon_ratio[local_player_index] = measured / across;
			across = measured;
		}
		*vertical_field_of_view = 2.0f * atanf(across);
		half = across;
	}
	h3_fp_view_half_height_tangent[local_player_index] = half;
	/* (the unzoomed view kept for a zoom's start and end; a zoom out still moving drawn by it) */
	{
		boolean hud1_zoom_view(short local_player_index, float unzoomed_half, float aspect, float *half, float *pitch);
		float zoom_half, zoom_pitch;

		if (hud1_zoom_view(local_player_index, half, aspect, &zoom_half, &zoom_pitch))
		{
			float c = cosf(zoom_pitch), s = sinf(zoom_pitch);
			real_vector3d f = *forward, u = *up;

			*vertical_field_of_view = 2.0f * atanf(zoom_half);
			forward->i = f.i * c + u.i * s, forward->j = f.j * c + u.j * s, forward->k = f.k * c + u.k * s;
			up->i = u.i * c - f.i * s, up->j = u.j * c - f.j * s, up->k = u.k * c - f.k * s;
			h3_fp_view_half_height_tangent[local_player_index] = zoom_half;
			h3_fp_view_pitch[local_player_index] = zoom_pitch;
			return;
		}
	}
	/* (HZ-4: unzoomed the aim sits 0.112 of the height under the middle - the camera 5.10 degrees over the aim on the
	measured view; rfix2's 7/32 with its view) */
	fraction = h3_fp_env("HALO_H3_RETICLE", h3_fp_view_weapon_ratio[local_player_index] != 1.0f ? 0.224f : 7.0f / 32.0f);
	h3_fp_view_aim_fraction[local_player_index] = fraction > 0.0f && fraction < 1.0f ? fraction : 0.0f;
	if (fraction > 0.0f && fraction < 1.0f)
	{
		real_vector3d left, turned_forward, turned_up;
		float c, s;

		pitch = atanf(fraction * half);
		c = cosf(pitch), s = sinf(pitch);
		cross_product3d(up, forward, &left);
		/* (turned up about the left axis: forward toward up) */
		turned_forward.i = forward->i * c + up->i * s;
		turned_forward.j = forward->j * c + up->j * s;
		turned_forward.k = forward->k * c + up->k * s;
		turned_up.i = up->i * c - forward->i * s;
		turned_up.j = up->j * c - forward->j * s;
		turned_up.k = up->k * c - forward->k * s;
		*forward = turned_forward;
		*up = turned_up;
		h3_fp_view_pitch[local_player_index] = pitch;
		(void)left;
	}
	if (h3_fp_env("HALO_H3_FP_VIEW_LOG", 0.0f) != 0.0f)
	{
		static long logged;

		if (logged++ < 20)
			platform_log("h3 fp view: player %d aspect %.3f vertical fov %.2f deg (across the width %.2f), camera %.2f deg over the aim",
				(int)local_player_index, aspect, *vertical_field_of_view * 57.29578f, 2.0f * atanf(half * aspect) * 57.29578f,
				pitch * 57.29578f);
	}
}

/* how far the camera of local player lp is turned up over the aim this frame (radians; 0 = not) */
float h3_first_person_view_pitch(short local_player_index)
{
	return local_player_index >= 0 && local_player_index < 4 ? h3_fp_view_pitch[local_player_index] : 0.0f;
}

/* (hud1_zoom.c) how far under the middle the aim sits, a share of the half height, zoomed as unzoomed: the
unzoomed view's (0.224 on the measured view, rfix2's 7/32 without it, HALO_H3_RETICLE; 0 none). The original keeps
one share for every field of view: its camera is turned up by atan(the view's half tangent x the vertical view
offset - the globals' player control crosshair location -) and its crosshair anchor is where the aim projects,
that share of the half height under the middle, zoomed or not (observer.cpp observer_result_compute_parameters,
chud_draw.cpp's crosshair and reticle anchors, first_person_camera.cpp c_first_person_camera::update: Aaron Summers
(summers-aaron), Halo 3 decomp, commit f0728e3). Before, a zoom used 7/32 while the measured view had 0.224, so the
reticle and the HUD hung from it moved up as a zoom began and stayed there while zoomed */
float h3_first_person_aim_fraction(short local_player_index)
{
	if (local_player_index >= 0 && local_player_index < 4 && h3_fp_view_aim_fraction[local_player_index] >= 0.0f)
		return h3_fp_view_aim_fraction[local_player_index];
	{
		/* (no unzoomed frame drawn yet, a level that starts zoomed: the unzoomed rule's own) */
		float fraction = h3_fp_env("HALO_H3_RETICLE", h3_fp_env("HALO_H3_FOV_ACROSS_WIDTH", 1.0f) != 0.0f &&
			h3_fp_env("HALO_H3_FOV_MEASURED", 1.0f) != 0.0f ? 0.224f : 7.0f / 32.0f);

		return fraction > 0.0f && fraction < 1.0f ? fraction : 0.0f;
	}
}

/* the lowered reticle's drop in pixels for a view half_height pixels high (h3_hud.c) */
short h3_first_person_reticle_pixels(short local_player_index, short half_height)
{
	float pitch = h3_first_person_view_pitch(local_player_index);
	float half;

	if (pitch == 0.0f)
		return 0;
	half = h3_fp_view_half_height_tangent[local_player_index];
	return half > 0.0f ? (short)floorf(half_height * tanf(pitch) / half + 0.5f) : 0;
}

/* the first-person weapon's projection scale on a Halo 3 first-person view (1 elsewhere) */
float h3_first_person_weapon_scale(short local_player_index)
{
	if (h3_fp_env("HALO_H3_FP_VIEW_LOG", 0.0f) != 0.0f)
	{
		static long logged;

		if (logged++ < 5)
			platform_log("h3 fp view: weapon scale asked for player %d (tangent %.3f)", (int)local_player_index,
				local_player_index >= 0 && local_player_index < 4 ? h3_fp_view_half_height_tangent[local_player_index] : -1.0f);
	}
	if (local_player_index < 0 || local_player_index >= 4 || h3_fp_view_half_height_tangent[local_player_index] <= 0.0f)
		return 1.0f;
	return h3_fp_env("HALO_H3_FP_SCALE", 1.12f) * h3_fp_view_weapon_ratio[local_player_index];
}

/* ---------- the per-draw log's names (HALO_RENDER_DRAWLOG, d3d8_gl.c writes the log)

A draw is labelled by the engine's draw code (HALO2_DRAW_LABEL: the pass and the shader tag's data; render_model:
the model and its light). Here the shader's data is named: its tag (a Halo 3 level's shaders carry the Halo 3
render method's path, h3_level.c), the tag's group and - from the material audit's line, noted while the level is
made - the Halo 3 template's option string, as the Xbox 360 game's draw log (under Xenia) names its pixel shader. */
static void h3_draw_json_string(char *out, size_t size, char const *text);
struct h3_draw_material
{
	char name[192];
	char full_name[256];
	char template_name[48];
	char kind[24];
	long blend;
};
static struct h3_draw_material *h3_draw_materials;
static long h3_draw_material_count, h3_draw_material_capacity;

int h3_draw_log_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_RENDER_DRAWLOG") && *getenv("HALO_RENDER_DRAWLOG") ? 1 : 0;
	return wanted;
}

/* (h3_level.c's material audit, while a level is made) */
void h3_draw_material_note(char const *name, char const *full_name, char const *template_name, char const *kind, long blend)
{
	struct h3_draw_material *m;

	if (!h3_draw_log_wanted() || !name)
		return;
	if (h3_draw_material_count == h3_draw_material_capacity)
	{
		long capacity = h3_draw_material_capacity ? 2 * h3_draw_material_capacity : 1024;
		struct h3_draw_material *grown = realloc(h3_draw_materials, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return;
		h3_draw_materials = grown;
		h3_draw_material_capacity = capacity;
	}
	m = &h3_draw_materials[h3_draw_material_count++];
	snprintf(m->name, sizeof(m->name), "%s", name);
	h3_draw_json_string(m->full_name, sizeof(m->full_name), full_name ? full_name : "");
	snprintf(m->template_name, sizeof(m->template_name), "%s", template_name ? template_name : "-");
	snprintf(m->kind, sizeof(m->kind), "%s", kind ? kind : "");
	m->blend = blend;
}

static struct h3_draw_material const *h3_draw_material_find(char const *name)
{
	long i;

	for (i = h3_draw_material_count - 1; i >= 0; i--)
	{
		if (!strcmp(h3_draw_materials[i].name, name))
			return &h3_draw_materials[i];
	}
	return NULL;
}

#include "cache/cache_files.h"

/* the loaded tag whose data is at data (NONE): a scan, remembered for the frame's later draws */
static long h3_draw_tag_of_data(void const *data)
{
	static struct { void const *data; long tag; } known[512];
	unsigned long slot = ((unsigned long)(size_t)data >> 4) & 511;
	long i, count;

	struct tag_iterator iterator;
	long tag;

	if (!data || !global_tag_instances)
		return NONE;
	if (known[slot].data == data)
		return known[slot].tag;
	(void)count;
	tag_iterator_new(&iterator, NONE);
	while ((tag = tag_iterator_next(&iterator)) != NONE)
	{
		i = (long)(short)tag;
		if (global_tag_instances[i].base_address && xbox_pointer(global_tag_instances[i].base_address) == data)
			break;
	}
	known[slot].data = data;
	known[slot].tag = tag != NONE ? (long)(short)tag : NONE;
	return known[slot].tag;
}

static void h3_draw_json_string(char *out, size_t size, char const *text)
{
	size_t used = 0;

	for (; text && *text && used + 3 < size; text++)
	{
		if (*text == '"' || *text == '\\')
			out[used++] = '\\';
		out[used++] = (unsigned char)*text < 32 ? ' ' : *text;
	}
	out[used] = 0;
}

static void h3_draw_tag_describe(char const *key, long tag, char *out, size_t size)
{
	char name[256], group[5];
	unsigned long g;
	struct h3_draw_material const *m;

	if (tag == NONE)
	{
		snprintf(out, size, "\"%s\":null", key);
		return;
	}
	{
		char const *raw = global_tag_instances[tag].name ? xbox_pointer(global_tag_instances[tag].name) : "";

		m = h3_draw_material_find(raw);
		h3_draw_json_string(name, sizeof(name), raw);
	}
	g = (unsigned long)global_tag_instances[tag].group_tag;
	group[0] = (char)(g >> 24), group[1] = (char)(g >> 16), group[2] = (char)(g >> 8), group[3] = (char)g, group[4] = 0;
	if (m)
		snprintf(out, size, "\"%s\":\"%s\",\"%s_group\":\"%s\",\"%s_h3\":\"%s\",\"template\":\"%s\",\"audit\":\"%s\",\"audit_blend\":%ld",
			key, name, key, group, key, m->full_name, m->template_name, m->kind, m->blend);
	else
		snprintf(out, size, "\"%s\":\"%s\",\"%s_group\":\"%s\"", key, name, key, group);
}

/* the draw's shader as JSON members ("material", its group, template, audit kind) */
void h3_draw_shader_describe(void const *shader, char *out, size_t size)
{
	h3_draw_tag_describe("material", h3_draw_tag_of_data(shader), out, size);
}

/* the draw's model (tag index) and its light as JSON members */
void h3_draw_model_describe(long model_index, struct render_lighting const *lighting, unsigned long flags, int first_person,
	char *out, size_t size)
{
	char tag[400];
	int used;

	h3_draw_tag_describe("object_model", model_index != NONE ? (long)(short)model_index : NONE, tag, sizeof(tag));
	used = snprintf(out, size, "%s,\"first_person\":%d,\"model_flags\":%lu", tag, first_person, flags);
	if (lighting && used > 0 && (size_t)used < size)
	{
		used += snprintf(out + used, size - (size_t)used,
			",\"consts\":{\"ambient\":[%.4f,%.4f,%.4f],\"distant_lights\":%d", lighting->ambient_color.red,
			lighting->ambient_color.green, lighting->ambient_color.blue, (int)lighting->distant_light_count);
		if (lighting->distant_light_count > 0 && used > 0 && (size_t)used < size)
			used += snprintf(out + used, size - (size_t)used, ",\"light0_color\":[%.4f,%.4f,%.4f],\"light0_direction\":[%.4f,%.4f,%.4f]",
				lighting->distant_lights[0].color.red, lighting->distant_lights[0].color.green, lighting->distant_lights[0].color.blue,
				lighting->distant_lights[0].direction.i, lighting->distant_lights[0].direction.j, lighting->distant_lights[0].direction.k);
		if (used > 0 && (size_t)used < size)
			snprintf(out + used, size - (size_t)used, ",\"reflection_tint\":[%.4f,%.4f,%.4f,%.4f],\"point_lights\":%d}",
				lighting->reflection_tint_color.alpha, lighting->reflection_tint_color.red, lighting->reflection_tint_color.green,
				lighting->reflection_tint_color.blue, (int)lighting->point_light_count);
	}
}

/* (the bind, made_bind.h: a level loaded with no make) the level's screen effects and its frame pass's values as its
make left them - plain data; the playing effects the make's own (none) */
void h3_frame_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, screen_effects);
	MADE_BIND_PLAIN(bind, frame_level);
}
