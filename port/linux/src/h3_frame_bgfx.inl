/*
H3_FRAME_BGFX.INL (included at the end of d3d8_bgfx.inl)

A Halo 3 level's frame pass (port/linux/game/halo2/h3_frame.c, h3_frame.h)
drawn by bgfx: what d3d8_gl.c's h3_frame_pass draws with OpenGL, pass for
pass, so that a level looks the same on Metal, Vulkan and Direct3D as on
OpenGL. Without it bgfx showed the level's light as it is made - no
exposure, no tone curve, no atmosphere between the eye and a surface, no
bloom - and the level had to be made for a renderer without the pass.

While the pass is on (bg_h3_frame_float) the back buffer is RGBA16F and
holds the square root of the light, past 1 where the doubling texture pass
leaves it. The passes, each a view of its own drawn with the blit's vertex
program, finding its texels from gl_FragCoord as display.glow's do:

- light: the back buffer squared to light, the level's atmosphere at each
  pixel from the depth buffer (bgfx samples it as it is: the pass draws into
  a target of its own), the bake's exposure to the frame's, what the effects
  added after bg_h3_frame_effects_mark kept as drawn;
- the bloom's source at a quarter of the frame, through the bloom curve, its
  alpha the intensity the exposure is metered by;
- the meter (64 x 64) and Halo 3's meter grid (18 x 10), read back;
- the blurs at a quarter, an eighth and a sixteenth;
- the composite, into the back buffer: light + bloom, a screen effect, the
  tone curve, the display's encode, a dither.

Two things differ from OpenGL's:

- bgfx reads a texture back some frames after it asks (bgfx_read_texture),
  so the meter's reading is of an earlier frame. It is handed on as that
  frame's light would read at this frame's exposure.
- The pass reads the depth buffer, and a multisampled depth buffer can be
  read on Metal only (bg_depth_readable). On the other renderers the screen's
  targets are not multisampled while the pass is on (bg_screen_samples).

Not here: the frame after the particles (h3_frame_particles_end, a test's
alone), which the pass then blooms as the effects.
*/

#include "../game/halo2/h3_frame.h"

enum
{
	_bg_h3f_light,
	_bg_h3f_source,
	_bg_h3f_down,
	_bg_h3f_blur,
	_bg_h3f_meter,
	_bg_h3f_cells,
	_bg_h3f_composite,
	BG_H3F_PROGRAMS,
	BG_H3F_UNIFORMS = 36,
	BG_H3F_METER_SIDE = 64,
	/* (the views a pass takes: the light, the source, the meter and its
	grid, three levels of a copy and two blurs, the composite, and one to
	spare) */
	BG_H3F_VIEWS = 16
};

/* each program's values are in h3f, a pass's own meaning for each (the
#defines of its text) */
static const char bg_h3f_light_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"          /* the frame */
	"uniform sampler2D tex1;\n"          /* its depth */
	"uniform sampler2D tex2;\n"          /* the frame before its effects */
	"uniform sampler2D tex3;\n"          /* the frame as the main menu kept it */
	"uniform vec4 h3f[36];\n"
	"#define bounds h3f[0]\n"            /* the 3D view's x, y, width, height in pixels */
	"#define camera h3f[1]\n"
	"#define corner(i) h3f[2 + i]\n"     /* the world vector a unit of view depth: left bottom, right bottom, left top, right top */
	"#define depth_range h3f[6].xy\n"
	"#define has_before h3f[6].z\n"
	"#define effects_bloom h3f[6].w\n"
	"#define mode_level h3f[7].x\n"
	"#define mode_sky h3f[7].y\n"
	"#define mode_debug h3f[7].z\n"
	"#define sky_card_floor h3f[7].w\n" /* a sky pixel's light past this is a card's own, not held to exposures.w (0 none) */
	"#define exposures h3f[8]\n"         /* the bake's, the frame's, the sky's bake's, a sky pixel's most shown (h3_frame.c's sky_most; 0 none) */
	"#define visr h3f[9]\n"
	"#define visr_color h3f[10]\n"
	"#define sky_ground h3f[11]\n"
	"#define sky_radius(i) h3f[12 + i]\n"
	"#define a_sun(a) h3f[18 + a]\n"
	"#define a_sun_intensity(a) h3f[20 + a]\n"
	"#define a_rayleigh(a) h3f[22 + a]\n"
	"#define a_mie(a) h3f[24 + a]\n"
	"#define a_rayleigh_theta(a) h3f[26 + a]\n"
	"#define a_mie_theta(a) h3f[28 + a]\n"
	"#define a_heights(a) h3f[30 + a]\n"   /* sea level, rayleigh height, mie height, g */
	"#define a_distances(a) h3f[32 + a]\n" /* distance bias, maximum thickness */
	"#define effects_bloom_all h3f[34].x\n" /* 1: everything drawn after the effects' mark blooms past white */
	"#define particles_linear h3f[34].y\n" /* 1: a Halo 3 level's added particles drew their light, not its root */
	"layout(location = 0) out vec4 fragment_color;\n"
	"void scatter(int a, vec3 view, vec3 scene, out vec3 extinction, out vec3 inscatter)\n"
	"{\n"
	"	vec3 v = view - scene;\n"
	"	float reach = length(v);\n"
	"	v = reach > 1e-4 ? v / reach : v;\n"
	"	float c = -dot(v, a_sun(a).xyz);\n"
	"	reach = min(max(reach + a_distances(a).x, 0.0), a_distances(a).y);\n"
	"	float view_height = max(view.z - a_heights(a).x, 0.0);\n"
	"	float scene_height = max(scene.z - a_heights(a).x, 0.0);\n"
	"	float diff = view_height - scene_height;\n"
	"	float dp;\n"
	"	float dm;\n"
	"	if (diff * diff > 0.001)\n"
	"	{\n"
	"		dp = -(exp(-view_height / a_heights(a).z) - exp(-scene_height / a_heights(a).z)) * reach * a_heights(a).z / diff;\n"
	"		dm = -(exp(-view_height / a_heights(a).y) - exp(-scene_height / a_heights(a).y)) * reach * a_heights(a).y / diff;\n"
	"	}\n"
	"	else\n"
	"	{\n"
	"		dp = exp(-view_height / a_heights(a).z) * reach;\n"
	"		dm = exp(-view_height / a_heights(a).y) * reach;\n"
	"	}\n"
	"	float g = a_heights(a).w;\n"
	"	float hg = pow(max(1.0 + g - 2.0 * g * c, 1e-4), -1.5);\n"
	"	vec3 total = a_rayleigh(a).xyz + a_mie(a).xyz;\n"
	"	extinction = exp(-(a_rayleigh(a).xyz * dm + a_mie(a).xyz * dp));\n"
	"	inscatter = a_sun_intensity(a).xyz / max(total, vec3(1e-9)) * (a_rayleigh_theta(a).xyz * (1.0 + c * c) + a_mie_theta(a).xyz * (1.0 - g * g) * hg) * (1.0 - extinction);\n"
	"	inscatter *= step(vec3(1e-9), total);\n"
	"}\n"
	"float view_depth_of(float d)\n"
	"{\n"
	"	return depth_range.x * depth_range.y / (depth_range.y - d * (depth_range.y - depth_range.x));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	ivec2 pixel = ivec2(gl_FragCoord.xy);\n"
	"	vec3 whole = max(texelFetch(tex0, pixel, 0).rgb, vec3(0.0));\n"
	"	vec3 c = has_before > 0.5 ? max(texelFetch(tex2, pixel, 0).rgb, vec3(0.0)) : whole;\n"
	"	vec3 effects = whole - c;\n"
	"	c *= c;\n"
	"	float d = texelFetch(tex1, pixel, 0).r;\n"
	"	vec2 at = clamp((gl_FragCoord.xy - bounds.xy) / bounds.zw, 0.0, 1.0);\n"
	"	vec3 ray = mix(mix(corner(2).xyz, corner(3).xyz, at.x), mix(corner(0).xyz, corner(1).xyz, at.x), at.y);\n"
	"	vec3 eye = camera.xyz;\n"
	"	float view_depth = view_depth_of(d);\n"
	"	vec3 extinction = vec3(1.0);\n"
	"	vec3 inscatter = vec3(0.0);\n"
	"	vec3 added = vec3(0.0);\n"
	"	if (d < 1.0)\n"
	"	{\n"
	"		if (mode_level > 0.5)\n"
	"			scatter(0, eye, eye + ray * view_depth, extinction, inscatter);\n"
	"	}\n"
	"	else if (mode_sky > 2.5)\n"
	"	{\n"
	/* (the sky model's layers are drawn in their own air already. A multisampled pixel on the level's
	edge can count as sky and still hold a share of the level, which has no air yet: the share is read
	off the level's pixel on one side and the sky's on the other, and given the level's air) */
	"		ivec2 low = ivec2(bounds.xy);\n"
	"		ivec2 high = max(low, ivec2(bounds.xy + bounds.zw) - 1);\n"
	"		for (int k = 0; k < 4; k++)\n"
	"		{\n"
	"			ivec2 side = k == 0 ? ivec2(0, -1) : k == 1 ? ivec2(0, 1) : k == 2 ? ivec2(-1, 0) : ivec2(1, 0);\n"
	"			ivec2 near = clamp(pixel + side, low, high);\n"
	"			ivec2 far = clamp(pixel - side, low, high);\n"
	"			float near_depth = texelFetch(tex1, near, 0).r;\n"
	"			if (near_depth >= 1.0 || texelFetch(tex1, far, 0).r < 1.0) continue;\n"
	"			vec3 ground = max(has_before > 0.5 ? texelFetch(tex2, near, 0).rgb : texelFetch(tex0, near, 0).rgb, vec3(0.0));\n"
	"			vec3 open = max(has_before > 0.5 ? texelFetch(tex2, far, 0).rgb : texelFetch(tex0, far, 0).rgb, vec3(0.0));\n"
	"			vec3 apart = ground - open;\n"
	"			float share = clamp(dot(sqrt(c) - open, apart) / max(dot(apart, apart), 1e-5), 0.0, 1.0);\n"
	"			vec3 near_extinction = vec3(1.0);\n"
	"			vec3 near_inscatter = vec3(0.0);\n"
	"			if (mode_level > 0.5)\n"
	"				scatter(0, eye, eye + ray * (view_depth_of(near_depth)), near_extinction, near_inscatter);\n"
	"			vec3 aired = sqrt((ground * ground * near_extinction + near_inscatter * exposures.x) * exposures.z / exposures.x);\n"
	"			c = max(sqrt(c) + share * (aired - ground), vec3(0.0));\n"
	"			c *= c;\n"
	"			break;\n"
	"		}\n"
	"	}\n"
	"	else if (mode_sky > 1.5)\n"
	"	{\n"
	/* (the sky's pixels through the sky setting's atmosphere to the sky
	model's distance at their elevation) */
	"		vec3 toward = normalize(ray);\n"
	"		float bin = clamp((degrees(asin(clamp(toward.z, -1.0, 1.0))) + 30.0) / 5.0 - 0.5, 0.0, 22.999);\n"
	"		int i = int(bin);\n"
	"		int j = i + 1;\n"
	"		scatter(1, eye, eye + toward * mix(sky_radius(i / 4)[i % 4], sky_radius(j / 4)[j % 4], bin - float(i)), extinction, inscatter);\n"
	"	}\n"
	"	else if (mode_sky > 0.5)\n"
	"	{\n"
	"		scatter(1, eye, eye + normalize(ray) * a_distances(1).y, extinction, inscatter);\n"
	"		extinction = vec3(0.0);\n"
	"	}\n"
	"	else if (sky_ground.x > 0.0 && ray.z < 0.0)\n"
	"	{\n"
	/* (the main menu: the level's atmosphere over the sky's pixels under
	the horizon, as far as a level plane; what its effects added after the
	frame was kept is taken out of that haze and added after it) */
	"		vec3 down = normalize(ray);\n"
	"		scatter(0, eye, eye + down * min((eye.z - sky_ground.y) / max(-down.z, 1e-4), a_distances(0).y), extinction, inscatter);\n"
	"		inscatter *= sky_ground.z;\n"
	"		if (sky_ground.w > 0.0)\n"
	"		{\n"
	"			vec3 kept = max(texelFetch(tex3, pixel, 0).rgb, vec3(0.0));\n"
	"			added = max(sqrt(c) - kept, vec3(0.0));\n"
	"			added *= added;\n"
	"			c = kept * kept;\n"
	"		}\n"
	"	}\n"
	/* (HALO_H3_FRAME_DEBUG's views, shown in the light's place at the end) */
	"	vec3 scattered = 1.0 - extinction;\n"
	"	float made = d < 1.0 ? exposures.x : exposures.z;\n"
	"	c = c * extinction + inscatter * made + added;\n"
	"	c *= exposures.y / made;\n"
	/* (but for a card's own light - h3_frame.c's sky_card_floor: what the pixel holds past it) */
	"	if (d >= 1.0 && exposures.w > 0.0)\n"
	"	{\n"
	"		vec3 card = sky_card_floor > 0.0 ? max(c - vec3(sky_card_floor), vec3(0.0)) : vec3(0.0);\n"
	"		c = min(c - card, vec3(exposures.w)) + card;\n"
	"	}\n"
	"	if (visr.x > 0.0 && d < 1.0)\n"
	"	{\n"
	"		float lx = -6.0 * view_depth;\n"
	"		float ly = -6.0 * view_depth;\n"
	/* (the taps held inside the 3D view: past its edge the depth read 0, and the frame's whole rim drew as an
	outline - ODST's VISR's solid yellow line around the screen) */
	"		ivec2 v_low = ivec2(bounds.xy);\n"
	"		ivec2 v_high = max(v_low, ivec2(bounds.xy + bounds.zw) - 1);\n"
	"		for (int k = -3; k <= 3; k++)\n"
	"		{\n"
	"			if (k == 0) continue;\n"
	"			lx += view_depth_of(texelFetch(tex1, clamp(pixel + ivec2(k, 0), v_low, v_high), 0).r);\n"
	"			ly += view_depth_of(texelFetch(tex1, clamp(pixel + ivec2(0, k), v_low, v_high), 0).r);\n"
	"		}\n"
	"		float gradient = clamp(length(vec2(lx, ly)) / view_depth, 0.0, 1.0);\n"
	"		float range = view_depth * length(ray);\n"
	"		float fade = exp2(-pow(range / visr.y, 8.0)) * smoothstep(0.8, 1.5, range);\n"
	"		c += gradient * fade * visr_color.rgb;\n"
	"	}\n"
	"	float bloom_more = 1.0;\n"
	"	if (has_before > 0.5)\n"
	"	{\n"
	/* (the effects are shown as drawn, held at white, and their unclipped
	light goes into the bloom's source: this target's alpha, the bloom
	colour's multiplier) */
	"		vec3 s = sqrt(max(c, vec3(0.0)));\n"
	/* (where particles were drawn, what they added is their light: added to the level's - d3d8_gl.c) */
	"		float rise = texelFetch(tex0, pixel, 0).a - texelFetch(tex2, pixel, 0).a;\n"
	"		vec3 lit = particles_linear > 0.5 && rise > 0.002 ? max(effects, vec3(0.0)) : vec3(0.0);\n"
	"		vec3 sp = sqrt(s * s + lit);\n"
	"		effects -= lit;\n"
	"		vec3 t = clamp(sp + effects, vec3(0.0), max(s, vec3(1.0)));\n"
	"		vec3 u = max(sp + effects, vec3(0.0));\n"
	"		vec3 extra = max(u * u - t * t, vec3(0.0));\n"
	/* (only where a Halo 3 level's particles were drawn - the alpha they added -, not on a level's own added surface) */
	"		if (effects_bloom_all < 0.5)\n"
	"			extra *= clamp(rise, 0.0, 1.0);\n"
	"		c = t * t;\n"
	"		bloom_more = clamp(1.0 + effects_bloom * dot(extra, vec3(0.299, 0.587, 0.114)) / max(dot(c, vec3(0.299, 0.587, 0.114)), 0.01), 1.0, 64.0);\n"
	"	}\n"
	"	vec4 result = vec4(c, bloom_more);\n"
	"	if (mode_debug > 0.5 && mode_debug < 1.5) result = vec4(scattered, 1.0);\n"
	"	if (mode_debug > 3.5 && mode_debug < 4.5) result = vec4(vec3(d < 1.0 ? fract(view_depth) : 1.0), 1.0);\n"
	"	if (mode_debug > 4.5 && mode_debug < 5.5) result = vec4(d < 1.0 ? fract(eye + ray * view_depth) : vec3(0.0), 1.0);\n"
	"	fragment_color = result;\n"
	"}\n";

static const char bg_h3f_source_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3f[36];\n"
	"#define step_size h3f[0].xy\n"      /* a texel of the light */
	"#define curve h3f[0].zw\n"          /* bloom point, inherent bloom */
	"#define target_size h3f[1].xy\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = gl_FragCoord.xy / target_size;\n"
	"	vec3 c = vec3(0.00000001);\n"
	"	vec3 more = vec3(0.00000001);\n"
	"	vec4 t;\n"
	"	t = textureLod(tex0, uv + step_size * vec2(-1.0, -1.0), 0.0); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
	"	t = textureLod(tex0, uv + step_size * vec2(1.0, -1.0), 0.0); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
	"	t = textureLod(tex0, uv + step_size * vec2(-1.0, 1.0), 0.0); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
	"	t = textureLod(tex0, uv + step_size * vec2(1.0, 1.0), 0.0); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
	"	c *= 0.25;\n"
	"	more *= 0.25;\n"
	"	float intensity = dot(c, vec3(0.299, 0.587, 0.114));\n"
	"	float bloomed = dot(more, vec3(0.299, 0.587, 0.114));\n"
	"	float bloom = max(bloomed * curve.y, bloomed - curve.x);\n"
	"	fragment_color = vec4(more * (bloom / bloomed), intensity);\n"
	"}\n";

/* (a level of the bloom from the one above it, twice its size: each pixel
the mean of its four) */
static const char bg_h3f_down_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3f[36];\n"
	"#define target_size h3f[1].xy\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"	fragment_color = textureLod(tex0, gl_FragCoord.xy / target_size, 0.0);\n"
	"}\n";

static const char bg_h3f_blur_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3f[36];\n"
	"#define step_size h3f[0].xy\n"      /* a texel along the blur */
	"#define side_step h3f[0].zw\n"      /* half a texel across it */
	"#define target_size h3f[1].xy\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = gl_FragCoord.xy / target_size;\n"
	"	vec4 sum = 10.0 * textureLod(tex0, uv + step_size * -4.1 + side_step, 0.0);\n"
	"	sum += 120.0 * textureLod(tex0, uv + step_size * -2.3 + side_step, 0.0);\n"
	"	sum += 252.0 * textureLod(tex0, uv + step_size * -0.5 + side_step, 0.0);\n"
	"	sum += 120.0 * textureLod(tex0, uv + step_size * 1.3 + side_step, 0.0);\n"
	"	sum += 10.0 * textureLod(tex0, uv + step_size * 3.1 + side_step, 0.0);\n"
	"	fragment_color = sum / 512.0;\n"
	"}\n";

static const char bg_h3f_meter_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3f[36];\n"
	"#define center h3f[0].x\n"
	"#define target_size h3f[1].xy\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = gl_FragCoord.xy / target_size;\n"
	"	float intensity = textureLod(tex0, uv, 0.0).a;\n"
	"	vec2 from_middle = (uv - 0.5) * 2.0;\n"
	"	float weight = mix(1.0, max(1.0 - dot(from_middle, from_middle), 0.0), center);\n"
	"	fragment_color = vec4(weight * log2(0.00001 + intensity), weight * intensity, weight, 1.0);\n"
	"}\n";

/* (Halo 3's meter grid: each cell the plain mean of the bloom source's
intensity, its alpha, over its share of the frame) */
static const char bg_h3f_cells_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3f[36];\n"
	"#define source_size h3f[0].xy\n"    /* the source's texels */
	"#define cell_count h3f[0].zw\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"	vec2 cell = floor(gl_FragCoord.xy);\n"
	"	ivec2 a = ivec2(floor(cell * source_size / cell_count + 0.5));\n"
	"	ivec2 b = max(ivec2(floor((cell + 1.0) * source_size / cell_count + 0.5)), a + ivec2(1));\n"
	"	float sum = 0.0;\n"
	"	for (int y = a.y; y < b.y; y++)\n"
	"		for (int x = a.x; x < b.x; x++)\n"
	"			sum += texelFetch(tex0, ivec2(x, y), 0).a;\n"
	"	fragment_color = vec4(sum / float((b.x - a.x) * (b.y - a.y)), 0.0, 0.0, 1.0);\n"
	"}\n";

static const char bg_h3f_composite_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"          /* the light */
	"uniform sampler2D tex1;\n"          /* the blooms: small, */
	"uniform sampler2D tex2;\n"          /* medium, */
	"uniform sampler2D tex3;\n"          /* large */
	"uniform vec4 h3f[36];\n"
	"#define colors(i) h3f[i]\n"
	"#define tone h3f[3]\n"              /* the tone curve: its white, linear, quadratic, cubic */
	"#define display h3f[4].xy\n"        /* the encode's power, the bloom intensity */
	"#define mode_debug h3f[4].z\n"
	"#define bloom_alpha h3f[4].w\n"
	"#define screen_effect h3f[5]\n"
	"#define screen_filter h3f[6]\n"
	"#define screen_floor h3f[7]\n"
	"#define target_size h3f[8].xy\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"#define ramp h3f[9].xy\n"           /* the display ramp's exponent; y > 0: re-encoded for a BT.709 television */
	/* (the display ramp's steps k (0..128): the 10-bit code 8 k decoded to
	the toned value, to the exponent; 1 past the last - h3_frame.c's
	h3_frame_display_ramp) */
	"vec3 ramp_step(vec3 k)\n"
	"{\n"
	"	vec3 e = floor(k / 16.0), m = 8.0 * k - 128.0 * e;\n"
	"	vec3 v = (min(e, vec3(1.0)) + m / 128.0) * exp2(max(e, vec3(1.0)) - 8.0);\n"
	"	return mix(pow(max(v, vec3(1e-30)), ramp.xxx), vec3(1.0), step(vec3(127.5), k)) * step(vec3(0.5), k);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = gl_FragCoord.xy / target_size;\n"
	"	vec3 c = texelFetch(tex0, ivec2(gl_FragCoord.xy), 0).rgb;\n"
	"	vec3 bloom = colors(0).rgb * textureLod(tex1, uv, 0.0).rgb + colors(1).rgb * textureLod(tex2, uv, 0.0).rgb + colors(2).rgb * textureLod(tex3, uv, 0.0).rgb;\n"
	"	bloom *= display.y;\n"
	/* (bloom_alpha > 0, the main menu: frame x bloom.a + bloom, the bloom
	the quarter-size source blurred once) */
	"	float frame_share = 1.0;\n"
	"	if (bloom_alpha > 0.0) { vec4 s = textureLod(tex1, uv, 0.0); bloom = s.rgb; frame_share = s.a / tone.x; }\n"
	"	bool shown = mode_debug < 0.5 || (mode_debug > 2.5 && mode_debug < 3.5);\n"
	"	bool bloom_alone = mode_debug > 1.5 && mode_debug < 2.5;\n"
	/* (debug 6: a strip of eight known toned values, 0.002 0.005 0.01 0.02
	0.05 0.18 0.5 1 from the left, through the encode alone - a test of the
	display ramp) */
	"	bool strip = mode_debug > 5.5 && mode_debug < 6.5;\n"
	"	if (bloom_alone) c = bloom; else if (shown) c = (display.x < -2.5 ? min(c, tone.xxx) : c) * frame_share + bloom;\n"
	"	if (shown || bloom_alone || strip)\n"
	"	{\n"
	"		if (!strip)\n"
	"		{\n"
	/* (a screen effect, in the order of the Xbox 360's final composite:
	the frame and its bloom, the effect's saturation, filter and floor, the
	colour times pow(l, gamma) / l of its mean, then the clamp at white and
	the tone curve's cubic) */
	"		if (screen_effect.x > 0.0)\n"
	"		{\n"
	"			vec3 weights = screen_effect.w > 0.0 ? vec3(0.2126, 0.7152, 0.0722) : vec3(0.299, 0.587, 0.114);\n"
	"			c = mix(c, vec3(dot(c, weights)), screen_effect.y);\n"
	"			c = c * screen_filter.rgb - screen_floor.rgb * (screen_effect.w > 0.0 ? tone.x : 1.0);\n"
	"			float l = dot(c, vec3(0.333));\n"
	"			float u = screen_effect.w > 0.0 ? tone.x : 1.0;\n"
	"			if (screen_filter.a > 0.0 && l > 0.000001) c *= pow(l / u, screen_filter.a) / (l / u);\n"
	"		}\n"
	"		c = min(max(c, vec3(0.0)), tone.xxx);\n"
	"		c = ((c * tone.w + tone.z) * c + tone.y) * c;\n"
	"		c = max(c, vec3(0.0));\n"
	"		if (screen_effect.x > 0.0 && screen_effect.z > 0.0) c = pow(c, vec3(screen_effect.z));\n"
	"		}\n"
	"		else\n"
	"		{\n"
	"			float b = floor(clamp(uv.x, 0.0, 0.9999) * 8.0);\n"
	"			c = vec3(b < 0.5 ? 0.002 : b < 1.5 ? 0.005 : b < 2.5 ? 0.01 : b < 3.5 ? 0.02 : b < 4.5 ? 0.05 : b < 5.5 ? 0.18 : b < 6.5 ? 0.5 : 1.0);\n"
	"		}\n"
	/* (the display's encode. display.x < -2.5: the Xbox 360's output
	transfer - the toned value times 32 in its 10-bit float target, those
	10 bits read as 0..1023, then the game's display ramp; < -1.5: BT.709's;
	< 0: the 360's piecewise encode; > 0: a power; 0: sRGB) */
	"		if (display.x < -2.5)\n"
	"		{\n"
	"			vec3 y = clamp(c, 0.0, 1.0) * 32.0;\n"
	"			vec3 e = min(floor(log2(max(y, vec3(0.25)))), vec3(4.0));\n"
	"			vec3 v = mix(128.0 * (e + 3.0) + min((y / exp2(e) - 1.0) * 128.0, vec3(127.0)), y * 512.0, step(y, vec3(0.25)));\n"
	"			vec3 t = min(v, vec3(1023.0)) / 8.0;\n"
	"			vec3 i = min(floor(t), vec3(127.0));\n"
	"			c = mix(ramp_step(i), ramp_step(i + 1.0), t - i);\n"
	"			if (ramp.y > 0.0)\n"
	"			{\n"
	"				vec3 l = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));\n"
	"				c = mix(4.5 * l, 1.099 * pow(l, vec3(0.45)) - 0.099, step(vec3(0.018), l));\n"
	"			}\n"
	"		}\n"
	"		else if (display.x < -1.5) c = mix(4.5 * c, 1.099 * pow(c, vec3(0.45)) - 0.099, step(vec3(0.018), c));\n"
	"		else if (display.x < 0.0) c = min(min(c * 4.01176, c * 2.00588 + 0.12451), min(c * 1.00294 + 0.24951, c * 0.501471 + 0.500245));\n"
	"		else if (display.x > 0.0) c = pow(c, vec3(display.x));\n"
	"		else c = mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));\n"
	/* (screen_floor.a: the player's brightness setting as a power of the
	encoded picture, with an encode other than the 360's (whose ramp takes
	it); 0 none) */
	"		if (screen_floor.a > 0.0) c = pow(max(c, vec3(0.0)), vec3(screen_floor.a));\n"
	/* (dithered by a triangular half step of the 8-bit screen) */
	"		vec2 p = gl_FragCoord.xy;\n"
	"		float n1 = fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);\n"
	"		float n2 = fract(sin(dot(p + 17.0, vec2(39.3468, 11.135))) * 24634.6345);\n"
	"		c += (n1 + n2 - 1.0) / 255.0;\n"
	"	}\n"
	"	fragment_color = vec4(c, 1.0);\n"
	"}\n";

static const char *const bg_h3f_sources[BG_H3F_PROGRAMS] =
{
	bg_h3f_light_source, bg_h3f_source_source, bg_h3f_down_source, bg_h3f_blur_source, bg_h3f_meter_source,
	bg_h3f_cells_source, bg_h3f_composite_source
};
static const char *const bg_h3f_names[BG_H3F_PROGRAMS] =
{
	"Halo 3 frame light pixel", "Halo 3 frame bloom source pixel", "Halo 3 frame bloom level pixel",
	"Halo 3 frame blur pixel", "Halo 3 frame meter pixel", "Halo 3 frame meter grid pixel",
	"Halo 3 frame composite pixel"
};

static struct
{
	bgfx_uniform_handle_t values;
	bgfx_program_handle_t programs[BG_H3F_PROGRAMS];
	BOOL programs_made, failed;
	/* the pass's targets, of the back buffer's size */
	unsigned long width, height;
	bgfx_texture_handle_t light, blooms[3][2], meter, cells, before, kept, meter_read, cells_read;
	bgfx_frame_buffer_handle_t light_framebuffer, bloom_framebuffers[3][2], meter_framebuffer, cells_framebuffer;
	/* (the frames the copies were made in) */
	unsigned long before_frame, kept_frame;
	BOOL before_valid, kept_valid;
	/* the meter's and its grid's read-backs: asked for, the frame they are
	there in, the exposure of the frame they are of */
	uint16_t meter_pixels[BG_H3F_METER_SIDE * BG_H3F_METER_SIDE * 4];
	uint16_t cells_pixels[H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y * 4];
	BOOL read_pending, read_cells;
	uint32_t read_ready, frame_number;
	float read_exposure;
	/* the last reading, and the exposure it was read at */
	BOOL measured_valid, cells_valid;
	float measured[2], measured_exposure;
	float cell_values[H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y];
} bg_h3f;

/* the pass's programs, made as the renderer starts (bg_initialize): a level
is made for the pass or without it, so whether it can draw is known before */
static void bg_h3f_programs_make(void)
{
	struct bg_shader *vertex = bg_shader_get(bg_blit_vertex_source, FALSE, 0, "blit vertex", TRUE);
	int index;

	bg_h3f.values = bgfx_create_uniform("h3f", BGFX_UNIFORM_TYPE_VEC4, BG_H3F_UNIFORMS);
	bg_h3f.light = bg_h3f.meter = bg_h3f.cells = bg_h3f.before = bg_h3f.kept = bg_h3f.meter_read = bg_h3f.cells_read =
		(bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg_h3f.light_framebuffer = bg_h3f.meter_framebuffer = bg_h3f.cells_framebuffer =
		(bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	for (index = 0; index < 6; index++)
	{
		bg_h3f.blooms[index / 2][index % 2] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		bg_h3f.bloom_framebuffers[index / 2][index % 2] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	}
	for (index = 0; index < BG_H3F_PROGRAMS; index++)
		bg_h3f.programs[index] = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	for (index = 0; index < BG_H3F_PROGRAMS; index++)
	{
		struct bg_shader *fragment = bg_shader_get(bg_h3f_sources[index], TRUE, 0, bg_h3f_names[index], TRUE);

		if (!vertex->failed && !fragment->failed)
			bg_h3f.programs[index] = bgfx_create_program(vertex->shader, fragment->shader, false);
		if (!BGFX_HANDLE_IS_VALID(bg_h3f.programs[index]))
		{
			bg_h3f.failed = TRUE;
			platform_log("bgfx: the %s program was not made: Halo 3 levels are drawn without their frame pass",
				bg_h3f_names[index]);
			return;
		}
	}
	bg_h3f.programs_made = TRUE;
}

/* whether bgfx can draw the pass here (h3_frame.c's h3_frame_enabled asks
as a level is made): its programs, and a back buffer of half floats */
static int bg_h3_frame_capable(void)
{
	return bg.ready && bg_h3f.programs_made && !bg_h3f.failed && bg.wide_targets && BGFX_HANDLE_IS_VALID(bg.full_quad);
}

static void bg_h3f_targets_free(void)
{
	int level, side;

	if (BGFX_HANDLE_IS_VALID(bg_h3f.light_framebuffer))
		bgfx_destroy_frame_buffer(bg_h3f.light_framebuffer);
	if (BGFX_HANDLE_IS_VALID(bg_h3f.light))
		bgfx_destroy_texture(bg_h3f.light);
	if (BGFX_HANDLE_IS_VALID(bg_h3f.before))
		bgfx_destroy_texture(bg_h3f.before);
	if (BGFX_HANDLE_IS_VALID(bg_h3f.kept))
		bgfx_destroy_texture(bg_h3f.kept);
	bg_h3f.light_framebuffer = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg_h3f.light = bg_h3f.before = bg_h3f.kept = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	for (level = 0; level < 3; level++)
	{
		for (side = 0; side < 2; side++)
		{
			if (BGFX_HANDLE_IS_VALID(bg_h3f.bloom_framebuffers[level][side]))
				bgfx_destroy_frame_buffer(bg_h3f.bloom_framebuffers[level][side]);
			if (BGFX_HANDLE_IS_VALID(bg_h3f.blooms[level][side]))
				bgfx_destroy_texture(bg_h3f.blooms[level][side]);
			bg_h3f.bloom_framebuffers[level][side] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
			bg_h3f.blooms[level][side] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		}
	}
	bg_h3f.before_valid = bg_h3f.kept_valid = FALSE;
}

static bgfx_texture_handle_t bg_h3f_target_new(unsigned long width, unsigned long height,
	bgfx_frame_buffer_handle_t *framebuffer)
{
	bgfx_texture_handle_t texture = bgfx_create_texture_2d((uint16_t)(width > 0 ? width : 1),
		(uint16_t)(height > 0 ? height : 1), false, 1, BGFX_TEXTURE_FORMAT_RGBA16F,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);

	*framebuffer = BGFX_HANDLE_IS_VALID(texture) ? bgfx_create_frame_buffer_from_handles(1, &texture, false) :
		(bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	return texture;
}

/* the pass's targets for a back buffer of this size; FALSE if one cannot be
made (tried again only at another size) */
static BOOL bg_h3f_ready(unsigned long width, unsigned long height)
{
	uint64_t copy = BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	int level, side;
	BOOL made;

	if (!bg_h3_frame_capable())
		return FALSE;
	if (!BGFX_HANDLE_IS_VALID(bg_h3f.meter))
	{
		bg_h3f.meter = bg_h3f_target_new(BG_H3F_METER_SIDE, BG_H3F_METER_SIDE, &bg_h3f.meter_framebuffer);
		bg_h3f.cells = bg_h3f_target_new(H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y, &bg_h3f.cells_framebuffer);
		bg_h3f.meter_read = bgfx_create_texture_2d(BG_H3F_METER_SIDE, BG_H3F_METER_SIDE, false, 1,
			BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
		bg_h3f.cells_read = bgfx_create_texture_2d(H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y, false, 1,
			BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
		if (!BGFX_HANDLE_IS_VALID(bg_h3f.meter_framebuffer) || !BGFX_HANDLE_IS_VALID(bg_h3f.cells_framebuffer) ||
			!BGFX_HANDLE_IS_VALID(bg_h3f.meter_read) || !BGFX_HANDLE_IS_VALID(bg_h3f.cells_read))
		{
			bg_h3f.failed = TRUE;
			platform_log("bgfx: the Halo 3 frame pass's meter could not be made: no frame pass");
			return FALSE;
		}
	}
	if (bg_h3f.width == width && bg_h3f.height == height)
		return BGFX_HANDLE_IS_VALID(bg_h3f.light_framebuffer);
	bg_h3f_targets_free();
	bg_h3f.width = width;
	bg_h3f.height = height;
	bg_h3f.light = bg_h3f_target_new(width, height, &bg_h3f.light_framebuffer);
	bg_h3f.before = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1, BGFX_TEXTURE_FORMAT_RGBA16F, copy,
		NULL, 0);
	bg_h3f.kept = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1, BGFX_TEXTURE_FORMAT_RGBA16F, copy,
		NULL, 0);
	made = BGFX_HANDLE_IS_VALID(bg_h3f.light_framebuffer) && BGFX_HANDLE_IS_VALID(bg_h3f.before) &&
		BGFX_HANDLE_IS_VALID(bg_h3f.kept);
	for (level = 0; made && level < 3; level++)
	{
		for (side = 0; made && side < 2; side++)
		{
			bg_h3f.blooms[level][side] = bg_h3f_target_new(width >> (2 + level), height >> (2 + level),
				&bg_h3f.bloom_framebuffers[level][side]);
			made = BGFX_HANDLE_IS_VALID(bg_h3f.bloom_framebuffers[level][side]);
		}
	}
	if (!made)
	{
		bg_h3f_targets_free();
		bg_log_once("the Halo 3 frame pass's targets could not be made at this size: the frame is not passed");
		return FALSE;
	}
	return TRUE;
}

/* the back buffer a float one while the pass is on (h3_frame.c, each frame):
bg_target_get makes it so, and bg_screen_samples leaves its samples out
where the depth buffer's cannot be read */
static void bg_h3_frame_float(int on)
{
	on = on && bg_h3_frame_capable();
	if (on && !bg_h3_frame_float_on && !bg_vulkan && !bg_d3d11 && !bg_gl && !bg_depth_readable)
	{
		bg_depth_readable = TRUE;
		platform_log("bgfx: the multisampled depth buffer is made readable for the Halo 3 frame pass");
	}
	if (!on && bg_h3_frame_float_on)
	{
		bg_h3f.measured_valid = bg_h3f.cells_valid = FALSE;
		bg_h3f.before_valid = bg_h3f.kept_valid = FALSE;
	}
	bg_h3_frame_float_on = on != 0;
}

/* the float back buffer the pass and its copies read, when the frame is
drawn into it now; NULL otherwise */
static struct bg_target *bg_h3f_back_buffer(void)
{
	struct bg_target *back_buffer;

	if (!bg.ready || !bg_h3_frame_float_on || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return NULL;
	back_buffer = bg_target_get(&device.back_buffer);
	if (!back_buffer || !back_buffer->wide || back_buffer->pixel_width < 16 || back_buffer->pixel_height < 16 ||
		!bg_h3f_ready(back_buffer->pixel_width, back_buffer->pixel_height))
		return NULL;
	return back_buffer;
}

/* the back buffer as it stands copied, in a view before the next draw's
(bgfx blits as a view starts) */
static BOOL bg_h3f_copy(bgfx_texture_handle_t copy)
{
	struct bg_target *back_buffer = bg_h3f_back_buffer();

	if (!back_buffer)
		return FALSE;
	if (bg.view_used)
	{
		if (bg.view + 2 >= BG_MAXIMUM_VIEWS)
		{
			bg_log_once("more views than a frame has");
			return FALSE;
		}
		bg.view++;
		bg.view_used = FALSE;
		bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	}
	bg_blit_2d(bg.view, copy, 0, back_buffer->texture, (uint16_t)bg_h3f.width, (uint16_t)bg_h3f.height);
	return TRUE;
}

/* (h3_frame_effects_begin, before the effects) the frame as it stands
copied: the pass exposes it and adds what was drawn after as it is */
static void bg_h3_frame_effects_mark(void)
{
	bg_h3f.before_valid = bg_h3f_copy(bg_h3f.before);
	bg_h3f.before_frame = device.frame;
}

/* (the main menu, before its lightning and digging beams are drawn) */
static void bg_h3_frame_keep(void)
{
	bg_h3f.kept_valid = bg_h3f_copy(bg_h3f.kept);
	bg_h3f.kept_frame = device.frame;
}

/* a view of its own for one of the pass's draws, into framebuffer */
static void bg_h3f_view(bgfx_frame_buffer_handle_t framebuffer, unsigned long width, unsigned long height)
{
	bg.view++;
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	bgfx_set_view_rect(bg.view, 0, 0, (uint16_t)(width > 0 ? width : 1), (uint16_t)(height > 0 ? height : 1), 0.0f, 1.0f);
	bg.view_framebuffer = framebuffer;
	bg.view_rect[0] = bg.view_rect[1] = 0;
	bg.view_rect[2] = (unsigned short)(width > 0 ? width : 1);
	bg.view_rect[3] = (unsigned short)(height > 0 ? height : 1);
}

static void bg_h3f_submit(int program, const float values[BG_H3F_UNIFORMS][4], BOOL alpha)
{
	bgfx_set_uniform(bg_h3f.values, values, BG_H3F_UNIFORMS);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | (alpha ? BGFX_STATE_WRITE_A : 0) | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg_h3f.programs[program], 0, BGFX_DISCARD_ALL);
}

/* the read-backs that have come (bg_present says which frame it is): the
meter's weighted sums, as OpenGL reads the last level of its mipmaps, and
the grid's cells, rows from the top as they are read (every pass here finds
its texels from gl_FragCoord, so the grid is the frame's way up; OpenGL's
passes turn it over once, and its read turns it back) */
static void bg_h3f_read(void)
{
	double sums[3] = { 0.0, 0.0, 0.0 };
	int index, x, y;

	bg_h3f.read_pending = FALSE;
	for (index = 0; index < BG_H3F_METER_SIDE * BG_H3F_METER_SIDE; index++)
	{
		float values[3] = { bg_half(bg_h3f.meter_pixels[index * 4]), bg_half(bg_h3f.meter_pixels[index * 4 + 1]),
			bg_half(bg_h3f.meter_pixels[index * 4 + 2]) };

		if (isfinite(values[0]) && isfinite(values[1]) && isfinite(values[2]))
		{
			sums[0] += values[0];
			sums[1] += values[1];
			sums[2] += values[2];
		}
	}
	if (sums[2] <= 1e-6)
		return;
	bg_h3f.measured[0] = (float)(sums[0] / sums[2]);
	bg_h3f.measured[1] = log2f(0.00001f + (float)(sums[1] / sums[2]));
	bg_h3f.measured_exposure = bg_h3f.read_exposure;
	bg_h3f.measured_valid = TRUE;
	bg_h3f.cells_valid = bg_h3f.read_cells;
	for (y = 0; bg_h3f.read_cells && y < H3_FRAME_CELLS_Y; y++)
	{
		for (x = 0; x < H3_FRAME_CELLS_X; x++)
		{
			float value = bg_half(bg_h3f.cells_pixels[(y * H3_FRAME_CELLS_X + x) * 4]);

			bg_h3f.cell_values[y * H3_FRAME_CELLS_X + x] = isfinite(value) && value > 0.0f ? value : 0.0f;
		}
	}
}

/* (bg_present: the frame bgfx is at, which a read-back is there in) */
static void bg_h3_frame_number(uint32_t frame_number)
{
	bg_h3f.frame_number = frame_number;
}

static void bg_h3_frame_pass(const struct halo_h3_frame_parameters *parameters, float measured[2])
{
	static float values[BG_H3F_UNIFORMS][4];
	struct bg_target *back_buffer = bg_h3f_back_buffer(), *depth;
	bgfx_frame_buffer_handle_t framebuffer;
	uint64_t nearest = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	unsigned long width, height, quarter_width, quarter_height;
	BOOL has_before, has_kept;
	int index, level;

	measured[0] = measured[1] = -20.0f;
	has_before = bg_h3f.before_valid && bg_h3f.before_frame == device.frame;
	has_kept = bg_h3f.kept_valid && bg_h3f.kept_frame == device.frame;
	bg_h3f.before_valid = FALSE;
	if (!back_buffer || !device.depth_stencil)
		return;
	depth = bg_target_get(device.depth_stencil);
	width = back_buffer->pixel_width;
	height = back_buffer->pixel_height;
	if (!depth || !depth->depth || depth->pixel_width != width || depth->pixel_height != height ||
		(depth->samples > 1 && !depth->readable))
	{
		bg_log_once("the Halo 3 frame pass cannot read this depth buffer: the frame is not passed");
		return;
	}
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer))
		return;
	if (bg.view + BG_H3F_VIEWS >= BG_MAXIMUM_VIEWS)
	{
		bg_log_once("more views than a frame has");
		return;
	}
	quarter_width = (width >> 2) > 0 ? width >> 2 : 1;
	quarter_height = (height >> 2) > 0 ? height >> 2 : 1;
	if (bg_h3f.read_pending && bg_h3f.frame_number >= bg_h3f.read_ready)
		bg_h3f_read();

	/* the frame's light */
	memset(values, 0, sizeof(values));
	values[0][0] = (float)parameters->viewport[0] * back_buffer->scale[0];
	values[0][1] = (float)parameters->viewport[1] * back_buffer->scale[1];
	values[0][2] = (float)parameters->viewport[2] * back_buffer->scale[0];
	values[0][3] = (float)parameters->viewport[3] * back_buffer->scale[1];
	memcpy(values[1], parameters->camera, 3 * sizeof(float));
	for (index = 0; index < 4; index++)
		memcpy(values[2 + index], parameters->corner[index], 3 * sizeof(float));
	values[6][0] = parameters->z_near;
	values[6][1] = parameters->z_far;
	values[6][2] = has_before ? 1.0f : 0.0f;
	values[6][3] = parameters->effects_bloom;
	values[7][0] = (float)parameters->level.on;
	values[7][1] = (float)parameters->sky_inscatter;
	values[7][2] = (float)parameters->debug;
	values[7][3] = parameters->sky_card_floor;
	values[8][0] = parameters->bake_exposure;
	values[8][1] = parameters->exposure;
	values[8][2] = parameters->sky_bake_exposure;
	values[8][3] = parameters->sky_most;
	memcpy(values[9], parameters->visr, sizeof(values[9]));
	memcpy(values[10], parameters->visr_color, sizeof(values[10]));
	memcpy(values[11], parameters->sky_ground, sizeof(values[11]));
	if (!has_kept)
		values[11][3] = 0.0f;
	memcpy(values[12], parameters->sky_radius, H3_SKY_RADIUS_BINS * sizeof(float));
	for (index = 0; index < 2; index++)
	{
		const struct halo_h3_frame_atmosphere *atmosphere = index ? &parameters->sky : &parameters->level;

		memcpy(values[18 + index], atmosphere->sun, 3 * sizeof(float));
		memcpy(values[20 + index], atmosphere->sun_intensity, 3 * sizeof(float));
		memcpy(values[22 + index], atmosphere->rayleigh, 3 * sizeof(float));
		memcpy(values[24 + index], atmosphere->mie, 3 * sizeof(float));
		memcpy(values[26 + index], atmosphere->rayleigh_theta, 3 * sizeof(float));
		memcpy(values[28 + index], atmosphere->mie_theta, 3 * sizeof(float));
		values[30 + index][0] = atmosphere->sea_level;
		values[30 + index][1] = atmosphere->rayleigh_height > 0.0f ? atmosphere->rayleigh_height : 1.0f;
		values[30 + index][2] = atmosphere->mie_height > 0.0f ? atmosphere->mie_height : 1.0f;
		values[30 + index][3] = atmosphere->g;
		values[32 + index][0] = atmosphere->distance_bias;
		values[32 + index][1] = atmosphere->maximum_thickness > 0.0f ? atmosphere->maximum_thickness : 100000.0f;
	}
	values[34][0] = parameters->effects_bloom_all ? 1.0f : 0.0f;
	values[34][1] = parameters->particles_linear ? 1.0f : 0.0f;
	bg_h3f_view(bg_h3f.light_framebuffer, width, height);
	bgfx_set_texture(0, bg.samplers[0], back_buffer->texture, nearest);
	bgfx_set_texture(1, bg.samplers[1], depth->texture, nearest);
	bgfx_set_texture(2, bg.samplers[2], has_before ? bg_h3f.before : bg.blank, nearest);
	bgfx_set_texture(3, bg.samplers[3], has_kept ? bg_h3f.kept : bg.blank, nearest);
	bg_h3f_submit(_bg_h3f_light, values, TRUE);

	/* the bloom's source, a quarter the frame */
	memset(values, 0, sizeof(values));
	values[0][0] = 1.0f / (float)width;
	values[0][1] = 1.0f / (float)height;
	values[0][2] = parameters->bloom_point;
	values[0][3] = parameters->bloom_inherent;
	values[1][0] = (float)quarter_width;
	values[1][1] = (float)quarter_height;
	bg_h3f_view(bg_h3f.bloom_framebuffers[0][0], quarter_width, quarter_height);
	bgfx_set_texture(0, bg.samplers[0], bg_h3f.light, linear);
	bg_h3f_submit(_bg_h3f_source, values, TRUE);

	/* Halo 3's meter grid, and the meter: the source's intensity */
	if (parameters->meter_cells)
	{
		memset(values, 0, sizeof(values));
		values[0][0] = (float)quarter_width;
		values[0][1] = (float)quarter_height;
		values[0][2] = (float)H3_FRAME_CELLS_X;
		values[0][3] = (float)H3_FRAME_CELLS_Y;
		bg_h3f_view(bg_h3f.cells_framebuffer, H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y);
		bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[0][0], nearest);
		bg_h3f_submit(_bg_h3f_cells, values, TRUE);
	}
	memset(values, 0, sizeof(values));
	values[0][0] = parameters->meter_center;
	values[1][0] = values[1][1] = (float)BG_H3F_METER_SIDE;
	bg_h3f_view(bg_h3f.meter_framebuffer, BG_H3F_METER_SIDE, BG_H3F_METER_SIDE);
	bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[0][0], linear);
	bg_h3f_submit(_bg_h3f_meter, values, TRUE);

	/* the blurs: a quarter, an eighth, a sixteenth */
	for (level = 0; level < 3; level++)
	{
		unsigned long level_width = (width >> (2 + level)) > 0 ? width >> (2 + level) : 1;
		unsigned long level_height = (height >> (2 + level)) > 0 ? height >> (2 + level) : 1;

		memset(values, 0, sizeof(values));
		values[1][0] = (float)level_width;
		values[1][1] = (float)level_height;
		if (level > 0)
		{
			bg_h3f_view(bg_h3f.bloom_framebuffers[level][0], level_width, level_height);
			bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[level - 1][0], linear);
			bg_h3f_submit(_bg_h3f_down, values, TRUE);
		}
		values[0][0] = 1.0f / (float)level_width;
		values[0][3] = 0.5f / (float)level_height;
		bg_h3f_view(bg_h3f.bloom_framebuffers[level][1], level_width, level_height);
		/* (the meter's read-backs, copied as this view starts: after the
		meter's own views) */
		if (level == 0 && !bg_h3f.read_pending)
		{
			uint32_t ready;

			bg_blit_2d(bg.view, bg_h3f.meter_read, 0, bg_h3f.meter, BG_H3F_METER_SIDE, BG_H3F_METER_SIDE);
			bg_h3f.read_ready = bg_read_texture(bg_h3f.meter_read, bg_h3f.meter_pixels);
			bg_h3f.read_cells = parameters->meter_cells != NULL;
			if (bg_h3f.read_cells)
			{
				bg_blit_2d(bg.view, bg_h3f.cells_read, 0, bg_h3f.cells, H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y);
				ready = bg_read_texture(bg_h3f.cells_read, bg_h3f.cells_pixels);
				if (ready > bg_h3f.read_ready)
					bg_h3f.read_ready = ready;
			}
			bg_h3f.read_exposure = parameters->exposure;
			bg_h3f.read_pending = TRUE;
		}
		bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[level][0], linear);
		bg_h3f_submit(_bg_h3f_blur, values, TRUE);
		values[0][0] = 0.0f;
		values[0][1] = -1.0f / (float)level_height;
		values[0][2] = -0.5f / (float)level_width;
		values[0][3] = 0.0f;
		bg_h3f_view(bg_h3f.bloom_framebuffers[level][0], level_width, level_height);
		bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[level][1], linear);
		bg_h3f_submit(_bg_h3f_blur, values, TRUE);
	}

	/* the composite, into the frame; alpha kept, the game's own */
	memset(values, 0, sizeof(values));
	for (index = 0; index < 3; index++)
		memcpy(values[index], parameters->bloom_colors[index], 3 * sizeof(float));
	memcpy(values[3], parameters->tone, sizeof(values[3]));
	values[4][0] = parameters->display_power;
	values[4][1] = parameters->bloom_intensity;
	values[4][2] = (float)parameters->debug;
	values[4][3] = parameters->bloom_alpha;
	memcpy(values[5], parameters->screen_effect, sizeof(values[5]));
	memcpy(values[6], parameters->screen_filter, sizeof(values[6]));
	memcpy(values[7], parameters->screen_floor, sizeof(values[7]));
	values[8][0] = (float)width;
	values[8][1] = (float)height;
	values[9][0] = parameters->ramp[0];
	values[9][1] = parameters->ramp[1];
	bg_h3f_view(framebuffer, width, height);
	bgfx_set_texture(0, bg.samplers[0], bg_h3f.light, nearest);
	for (level = 0; level < 3; level++)
		bgfx_set_texture((uint8_t)(1 + level), bg.samplers[1 + level], bg_h3f.blooms[level][0], linear);
	bg_h3f_submit(_bg_h3f_composite, values, FALSE);
	/* (the game's next draw starts a view of its own: bg_view_set) */
	bg.view_used = TRUE;

	/* the last reading, as its frame's light reads at this frame's exposure */
	if (bg_h3f.measured_valid && bg_h3f.measured_exposure > 0.0f && parameters->exposure > 0.0f)
	{
		float ratio = parameters->exposure / bg_h3f.measured_exposure;

		measured[0] = bg_h3f.measured[0] + log2f(ratio);
		measured[1] = bg_h3f.measured[1] + log2f(ratio);
		if (parameters->meter_cells && bg_h3f.cells_valid)
		{
			for (index = 0; index < H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y; index++)
				parameters->meter_cells[index] = bg_h3f.cell_values[index] * ratio;
		}
	}
}

/* (d3d8_gl.c's screen_blur_pass on bgfx: Halo 3's widgets flagged "render as
screen blur" - its menus' glass, the pause menu's and its question's backdrop)
the frame's rectangle (x0 y0 x1 y1, fractions of the frame from its top left)
blurred: the frame as it stands copied, a quarter of it made, blurred there
passes times along and across with the bloom's blur (each pass's step a
quarter longer, as OpenGL's), stretched back over the rectangle alone. Nothing where the
frame pass's targets are not there (a frame drawn without the pass) */
static void bg_screen_blur_pass(float x0, float y0, float x1, float y1, int passes)
{
	static float values[BG_H3F_UNIFORMS][4];
	struct bg_target *back_buffer = bg_h3f_back_buffer();
	bgfx_frame_buffer_handle_t framebuffer;
	uint64_t linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	unsigned long width, height, quarter_width, quarter_height;
	uint16_t rect[4];
	float step = 1.0f;
	int pass;

	if (!back_buffer || passes <= 0 || x1 <= x0 || y1 <= y0)
		return;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer) || bg.view + 4 + 2 * passes >= BG_MAXIMUM_VIEWS)
		return;
	width = back_buffer->pixel_width;
	height = back_buffer->pixel_height;
	quarter_width = (width >> 2) > 0 ? width >> 2 : 1;
	quarter_height = (height >> 2) > 0 ? height >> 2 : 1;
	x0 = x0 < 0.0f ? 0.0f : x0, y0 = y0 < 0.0f ? 0.0f : y0;
	x1 = x1 > 1.0f ? 1.0f : x1, y1 = y1 > 1.0f ? 1.0f : y1;
	rect[0] = (uint16_t)(x0 * (float)width);
	rect[1] = (uint16_t)(y0 * (float)height);
	rect[2] = (uint16_t)(x1 * (float)width + 0.5f) - rect[0];
	rect[3] = (uint16_t)(y1 * (float)height + 0.5f) - rect[1];
	if (!rect[2] || !rect[3] || !bg_h3f_copy(bg_h3f.before))
		return;
	/* (the copy is not the frame pass's: that one is made again before its effects) */
	bg_h3f.before_valid = FALSE;
	memset(values, 0, sizeof(values));
	values[1][0] = (float)quarter_width;
	values[1][1] = (float)quarter_height;
	bg_h3f_view(bg_h3f.bloom_framebuffers[0][0], quarter_width, quarter_height);
	bgfx_set_texture(0, bg.samplers[0], bg_h3f.before, linear);
	bg_h3f_submit(_bg_h3f_down, values, TRUE);
	/* (the blur's taps lean half a texel along and across: every other pass the other way, so the picture is not
	moved) */
	for (pass = 0; pass < passes; pass++, step *= -1.25f)
	{
		values[0][0] = step / (float)quarter_width;
		values[0][1] = 0.0f;
		values[0][2] = 0.0f;
		values[0][3] = (step < 0.0f ? -0.5f : 0.5f) / (float)quarter_height;
		bg_h3f_view(bg_h3f.bloom_framebuffers[0][1], quarter_width, quarter_height);
		bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[0][0], linear);
		bg_h3f_submit(_bg_h3f_blur, values, TRUE);
		values[0][0] = 0.0f;
		values[0][1] = -step / (float)quarter_height;
		values[0][2] = (step < 0.0f ? 0.5f : -0.5f) / (float)quarter_width;
		values[0][3] = 0.0f;
		bg_h3f_view(bg_h3f.bloom_framebuffers[0][0], quarter_width, quarter_height);
		bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[0][1], linear);
		bg_h3f_submit(_bg_h3f_blur, values, TRUE);
	}
	/* back over the rectangle, the frame's alpha kept */
	memset(values, 0, sizeof(values));
	values[1][0] = (float)width;
	values[1][1] = (float)height;
	bg_h3f_view(framebuffer, width, height);
	bgfx_set_scissor(rect[0], rect[1], rect[2], rect[3]);
	bgfx_set_texture(0, bg.samplers[0], bg_h3f.blooms[0][0], linear);
	bg_h3f_submit(_bg_h3f_down, values, FALSE);
	/* (the game's next draw starts a view of its own: bg_view_set) */
	bg.view_used = TRUE;
}
