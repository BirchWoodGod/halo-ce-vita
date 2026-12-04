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
  1.4938 of the exposed light, the shoulder under it);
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
the display's encode and how far the exposure follows the meter - see
display_power and exposure_follow below.

HALO_H3_FRAME=0            the frame as before (this engine's fog, one exposure, no bloom, no tone curve)
HALO_H3_FRAME_ATMOSPHERE=0 this engine's fog instead of the pass's atmosphere
HALO_H3_FRAME_BLOOM=0      no bloom
HALO_H3_FRAME_TONE=0       no tone curve (the light clamped at white)
HALO_H3_FRAME_AUTO=0       the exposure stays the level's (the bake's)
HALO_H3_EXPOSURE_STOPS=n   the exposure fixed at n stops (a test: the tag test's frozen exposure)
HALO_H3_EXPOSURE_INSTANT=1 the exposure follows its meter at once (tests' still frames)
HALO_H3_FRAME_DEBUG=n      1 the atmosphere's share, 2 the bloom alone, 3 the frame's light before the pass, 4 depth
HALO_H3_FRAME_LOG=1        the exposure and the meter, once a second
HALO_H3_SKY_WHITE=x        (round 5) the sky's ceiling: its brightest broad layer shown at no more than x (0.65; 0 off)
*/

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "tag_files/tag_groups.h"
#include "scenario/scenario.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "rasterizer/rasterizer_active_camouflage.h"
#include "main/main_runtime.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "h3_frame.h"

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

void (*halo_h3_frame_pass)(struct halo_h3_frame_parameters const *parameters, float measured[2]);
void (*halo_h3_frame_float)(int on);
void (*halo_h3_frame_effects_mark)(void);

static struct h3_frame_level frame_level;

static struct
{
	boolean read;
	boolean on, atmosphere, bloom, tone, automatic, instant, log;
	boolean stops_set;
	float stops_fixed;
	float display_power, exposure_follow, meter_center, bloom_scale, sky_white;
	int debug;
	/* the atmosphere drawn now (the eye's cluster's setting, moved to) */
	int atmosphere_setting;
	boolean atmosphere_valid;
	struct halo_h3_frame_atmosphere atmosphere_now;
	double atmosphere_time;
	/* the running exposure */
	unsigned long generation;
	boolean started;
	float stops;
	double last_time;
	double log_time;
} frame_state;

static float setting_float(char const *name, float fallback)
{
	char const *text = getenv(name);

	return text && *text ? (float)atof(text) : fallback;
}

static boolean setting_on(char const *name, boolean fallback)
{
	char const *text = getenv(name);

	return text && *text ? atoi(text) != 0 : fallback;
}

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
	frame_state.log = setting_on("HALO_H3_FRAME_LOG", FALSE);
	frame_state.stops_set = getenv("HALO_H3_EXPOSURE_STOPS") != NULL;
	frame_state.stops_fixed = setting_float("HALO_H3_EXPOSURE_STOPS", 0.0f);
	/* (the display's encode, measured: the tag test's frame one stop apart is
	1.51 x at 0.05..0.15 of white, 1.43 at 0.15..0.3, 1.39 at 0.3..0.5, 1.37
	at 0.5..0.7 - the sRGB curve's 1.56 1.44 1.39 1.37, not a power's one
	ratio. 0: sRGB; a power otherwise - 0.5 the square root this engine's
	frame holds) */
	frame_state.display_power = setting_float("HALO_H3_DISPLAY_POWER", 0.0f);
	frame_state.exposure_follow = setting_float("HALO_H3_EXPOSURE_FOLLOW", 1.0f);
	frame_state.meter_center = setting_float("HALO_H3_METER_CENTER", 0.0f);
	frame_state.bloom_scale = setting_float("HALO_H3_BLOOM_SCALE", 1.0f);
	frame_state.sky_white = setting_float("HALO_H3_SKY_WHITE", 0.65f);
	frame_state.debug = (int)setting_float("HALO_H3_FRAME_DEBUG", 0.0f);
}

struct h3_frame_level *h3_frame_level(void)
{
	return &frame_level;
}

int h3_frame_enabled(void)
{
	frame_settings_read();
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return FALSE;
#else
	return frame_state.on;
#endif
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

void h3_frame_effects_begin(void)
{
	static int effects = -1;

	if (effects < 0)
		effects = setting_on("HALO_H3_FRAME_EFFECTS", TRUE);
	if (effects && halo_h3_frame_effects_mark && h3_frame_enabled())
		halo_h3_frame_effects_mark();
}

void h3_frame_visr_set(int on)
{
	frame_visr = on;
}

void h3_frame_render(void)
{
	static long scenario_index = NONE;
	static boolean level;
	struct halo_h3_frame_parameters parameters;
	struct h3_frame_level const *f = &frame_level;
	float measured[2] = { 0.0f, 0.0f }, bake_stops, least, most, visr_on[4], visr_color[4];
	boolean on;
	int i, k;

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

		memset(visr_on, 0, sizeof(visr_on));
		memset(visr_color, 0, sizeof(visr_color));
		if (visr)
		{
			visr_on[0] = 1.0f;
			visr_on[1] = f->visr_radius > 1.0f ? f->visr_radius : 30.0f;
			for (k = 0; k < 3; k++)
				visr_color[k] = f->visr_color[k] * setting_float("HALO_ODST_VISR_SCALE", 0.0125f);
			if (f->visr_exposure_valid)
			{
				least = f->visr_minimum;
				most = f->visr_maximum;
			}
		}
	}
	if (frame_state.generation != halo_map_generation || !frame_state.started)
	{
		frame_state.generation = halo_map_generation;
		frame_state.started = TRUE;
		/* (the first frame's: the bake's, within the camera fx's range) */
		frame_state.stops = bake_stops < least ? least : bake_stops > most ? most : bake_stops;
		frame_state.last_time = frame_seconds();
		frame_state.atmosphere_setting = -1;
		frame_state.atmosphere_valid = FALSE;
		platform_log("h3 frame: on: the light made at %.2f stops, exposure %.2f..%.2f toward %.2f, sky light %.3f (ceiling %.2f stops), atmosphere %s%s, bloom %s, tone curve %s, exposure %s",
			bake_stops, least, most, f->exposure_target, f->sky_light,
			f->sky_light > 0.0f && frame_state.sky_white > 0.0f ? log2f(frame_state.sky_white / f->sky_light) : 99.0f, frame_state.atmosphere && f->level.on ? "on" : "off",
			f->sky_inscatter ? " (the sky its inscatter)" : "", frame_state.bloom ? "on" : "off", frame_state.tone ? "on" : "off",
			frame_state.stops_set ? "fixed" : frame_state.automatic ? "automatic" : "the level's");
	}
	if (frame_state.stops_set)
		frame_state.stops = frame_state.stops_fixed;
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
	parameters.sky_inscatter = frame_state.atmosphere && f->sky_inscatter && f->sky.on;
	parameters.bake_exposure = f->bake_exposure > 0.0f ? f->bake_exposure : 1.0f;
	parameters.sky_bake_exposure = f->sky_bake_exposure > 0.0f ? f->sky_bake_exposure : parameters.bake_exposure;
	parameters.exposure = exp2f(frame_state.stops);
	/* (round 5) the sky's ceiling: its pixels shown at no more than the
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
	if (frame_state.sky_white > 0.0f && f->sky_light > 0.0f && !parameters.sky_inscatter)
	{
		float ceiling = frame_state.sky_white / f->sky_light;

		if (parameters.exposure > ceiling)
			parameters.sky_bake_exposure *= parameters.exposure / ceiling;
	}
	parameters.bloom_point = f->bloom_point;
	parameters.bloom_inherent = f->bloom_inherent;
	parameters.bloom_intensity = frame_state.bloom ? f->bloom_intensity * frame_state.bloom_scale : 0.0f;
	memcpy(parameters.bloom_colors, f->bloom_colors, sizeof(parameters.bloom_colors));
	/* (final_composite's defaults: white, linear, quadratic, cubic) */
	parameters.tone[0] = frame_state.tone ? 1.4938015821857215f : 1.0f;
	parameters.tone[1] = frame_state.tone ? 1.0041494251232542f : 1.0f;
	parameters.tone[2] = 0.0f;
	parameters.tone[3] = frame_state.tone ? -0.15f : 0.0f;
	parameters.display_power = frame_state.display_power;
	parameters.meter_center = frame_state.meter_center;
	parameters.debug = frame_state.debug;
	memcpy(parameters.visr, visr_on, sizeof(parameters.visr));
	memcpy(parameters.visr_color, visr_color, sizeof(parameters.visr_color));
	halo_h3_frame_pass(&parameters, measured);

	/* the exposure for the next frame: the meter's reading (anti-bloom:
	the log of the mean instead of the mean log) as the scene's own - less
	this frame's stops -, the stops that bring it to the target, followed
	as far as exposure_follow says, within the camera fx's range; moved
	there by the camera fx's blend speed an update (its delay apart), no
	more than its maximum change */
	{
		double now = frame_seconds();
		float reading = measured[0] + (measured[1] - measured[0]) * (f->anti_bloom < 0.0f ? 0.0f : f->anti_bloom > 1.0f ? 1.0f : f->anti_bloom);
		float scene = reading - frame_state.stops;
		float wanted = frame_state.stops + frame_state.exposure_follow * (f->exposure_target - scene - frame_state.stops);
		float elapsed = (float)(now - frame_state.last_time);

		frame_state.last_time = now;
		if (wanted < least)
			wanted = least;
		if (wanted > most)
			wanted = most;
		if (frame_state.automatic && !frame_state.stops_set && measured[1] > -15.0f)
		{
			if (frame_state.instant)
				frame_state.stops = wanted;
			else
			{
				float interval = f->exposure_delay > 0.001f ? f->exposure_delay : 1.0f / 30.0f;
				float updates = elapsed / interval, share, change;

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
			platform_log("h3 frame: exposure %.3f stops (wanted %.3f), meter mean log %.3f, log mean %.3f, scene %.3f", frame_state.stops, wanted,
				measured[0], measured[1], scene);
		}
	}
}
