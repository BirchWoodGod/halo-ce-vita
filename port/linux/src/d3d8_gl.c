/*
D3D8_GL.C

The Xbox Direct3D 8 device, implemented with OpenGL 4.5.

The game drives the device through the XDK's inline functions, which keep
the "simple" render states in D3D__RenderState and call into this file for
everything else. At each draw the full state is read back from there and
translated: the vertex program into GLSL once per shader (nv2a_vsh.c), the
pixel shader - texture stages and register combiners, 57 render states -
into GLSL once per combination (nv2a_psh.c), and the rest into GL state.

Conventions carried over from the Xbox:
- Clip space is D3D's (depth 0..1, y down in window space). glClipControl
  (GL_UPPER_LEFT, GL_ZERO_TO_ONE) makes GL agree, so viewports, scissors and
  texture rows line up with D3D's top-left origin; the window blit at
  Present flips the image back for display.
- Render targets and textures are identified by the physical address in
  their Data field. A texture whose data is a render target samples the GL
  render target directly (render-to-texture).
- Vertex data is read from guest memory at draw time.
*/

/* (the call trace's alone: tools/test_render_device_calltrace.py links its
own stand-in in place of this file. A game build that defined it would log
through functions only that stand-in has) */
#ifdef D3D8_CALLTRACE
#error "D3D8_CALLTRACE is for the renderer interface's call trace only, never a game build"
#endif

#include "plasma_model_shader.h" /* the Light effects (port/linux/src/plasma_model_shader.c) */
#include "plasma_occlusion.h"
#include "xgpu.h"
#include "xgpu_shader_keys.h"
#include "mcc_environment_shader.h"
#include "sdl_platform.h"
#include "halo_ui_pointer.h"
#include "ui_point.h"
#include "port_config.h"
#include "title_overrides.h"
#include "thread_stop.h"
#include "xgpu_tone_map.h"
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
#include "h3_sky_layer.h"
/* (h3_frame.c: the draws now are a Halo 3 sky's layer's with an atmosphere of its own, and its values) */
extern int halo_h3_sky_layer;
extern float halo_h3_sky_values[H3_SKY_LAYER_VALUES][4];
#endif
#include "modern_lighting.h"
#include "opensauce_shader_extensions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef HALO_GAME_BROWSER
#include "browser.h"
#include "ui_overlay.h"
#include "capture.h"
#endif

#ifdef HALO_SHADER_PREP
/* a map's shaders made while its loading screen is up (d3d8_shader_prep.inl,
at the end of this file): the game's vertex programs, each draw's key the
first time the map draws with its program (prep_note: noted is the
program's, set to shader_prep_serial), and each frame's part */
static unsigned long shader_prep_serial = 1;
struct vertex_shader_object;
struct nv2a_pixel_shader_key;
static void prep_vertex_program_made(struct vertex_shader_object *object);
static void prep_note(unsigned long *noted, struct vertex_shader_object *object, BOOL immediate, BOOL lit,
	BOOL plasma, BOOL depth_bias, unsigned long packed_mask, const struct nv2a_pixel_shader_key *pixel);
static void prep_present(void);
static void prep_note_pipeline(struct vertex_shader_object *object, BOOL immediate, BOOL lit, BOOL plasma,
	BOOL depth_bias, unsigned long packed_mask, const struct nv2a_pixel_shader_key *pixel,
	unsigned long long state, unsigned long long stencil, unsigned long target);
#endif

#ifdef HALO_BGFX
/* the bgfx test backend in place of OpenGL (display.renderer = "bgfx";
d3d8_bgfx.inl, at the end of this file, which shares the device's state) */
static BOOL bg_initialize(void);
/* (HALO_BGFX_SHADER_CHECK: d3d8_bgfx_check.inl) */
static void bg_shader_check_if_asked(void);
static BOOL bg_active(void);
static const char *bg_backend_folder(void);
static BOOL bg_anti_alias_prepare(BOOL smaa);
static void bg_anti_alias(BOOL smaa, short x0, short y0, short x1, short y1);
static void bg_draw_vertices(D3DPRIMITIVETYPE type, unsigned long start, unsigned long count);
static void bg_draw_indexed(D3DPRIMITIVETYPE type, unsigned long count, const WORD *indices);
static void bg_draw_immediate(D3DPRIMITIVETYPE type, unsigned long count);
static void bg_clear(DWORD count, const D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
static void bg_present(void);
static void bg_draw_picture(const unsigned char *rgba, long width, long height);
static void bg_frame_account(char *text, size_t size);
static void bg_mcc_texture_forget(const DWORD *resource);
static void bg_visibility_begin(void);
static BOOL bg_visibility_end(DWORD index, unsigned long number);
static UINT bg_visibility_result(DWORD index, unsigned long *number);
static BOOL bg_back_buffer_size(int *width, int *height, int *pixel_width, int *pixel_height);
static const char *bg_renderer_name(void);
/* display.hdr's (xgpu_tone_map.h): whether the renderer draws into half
floats, the tone mapping of a window's 3D view, and whether the swap chain
is HDR10 */
static BOOL bg_hdr_targets(void);
static void bg_tone_map(short x0, short y0, short x1, short y1);
static BOOL bg_hdr10(void);
/* display.glow's bloom over a window's 3D view (modern_lighting.c's
halo_ml_bloom, drawn by bgfx) */
static void bg_glow(short x0, short y0, short x1, short y1);
/* Halo 2's bloom over a Halo 2 level's frame (h2_bloom.c's halo_bloom_pass,
drawn by bgfx) */
static void bg_h2_bloom(float threshold, float brightness);
/* Halo 2's menus' blur of the frame so far (h2_menu.c's halo_menu_blur_pass,
drawn by bgfx) */
static void bg_h2_menu_blur(float passes);
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* a Halo 3 level's frame pass drawn by bgfx (h3_frame_bgfx.inl) */
struct halo_h3_frame_parameters;
static int bg_h3_frame_capable(void);
static void bg_h3_frame_float(int on);
static void bg_h3_frame_effects_mark(void);
static void bg_h3_frame_keep(void);
static void bg_h3_frame_pass(const struct halo_h3_frame_parameters *parameters, float measured[2]);
/* its decorators (h3_foliage_bgfx.inl) */
struct halo_h3_foliage_frame;
static int bg_h3_foliage_capable(void);
static void bg_h3_foliage_release(void);
static void bg_h3_foliage_draw(const struct halo_h3_foliage_frame *frame);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
/* the draw list's frame (the tracing section): 0 its start, 1 its end, 2
the next frame's end */
static void bg_draw_list_frame(int phase);
static struct bg_target *bg_target_find(DWORD data);
#endif
#endif
#ifdef HALO_VULKAN
/* the Android app's Vulkan backend in place of OpenGL ES (display.renderer =
"vulkan"; d3d8_vk.inl, at the end of this file, which shares the device's
state) */
static BOOL vk_initialize(void);
static BOOL vk_active(void);
static void vk_draw_vertices(D3DPRIMITIVETYPE type, unsigned long start, unsigned long count);
static void vk_draw_indexed(D3DPRIMITIVETYPE type, unsigned long count, const WORD *indices);
static void vk_draw_immediate(D3DPRIMITIVETYPE type, unsigned long count);
static void vk_clear(DWORD count, const D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
static void vk_present(void);
static void vk_mcc_texture_forget(const DWORD *resource);
static void vk_visibility_begin(void);
static BOOL vk_visibility_end(DWORD index, unsigned long number);
static UINT vk_visibility_result(DWORD index, unsigned long *number);
static BOOL vk_back_buffer_size(int *width, int *height, int *pixel_width, int *pixel_height);
static const char *vk_renderer_name(void);
#endif

#ifdef HALO_CONSOLE_NATIVE_RENDERER
/* a console's native renderer in place of OpenGL (display.renderer =
"native"; d3d8_console.inl, at the end of this file, which shares the
device's state) */
static BOOL cr_initialize(void);
static BOOL cr_active(void);
static void cr_draw_vertices(D3DPRIMITIVETYPE type, unsigned long start, unsigned long count);
static void cr_draw_indexed(D3DPRIMITIVETYPE type, unsigned long count, const WORD *indices);
static void cr_draw_immediate(D3DPRIMITIVETYPE type, unsigned long count);
static void cr_clear(DWORD count, const D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
static void cr_present(void);
static void cr_visibility_begin(void);
static BOOL cr_visibility_end(DWORD index, unsigned long number);
static UINT cr_visibility_result(DWORD index, unsigned long *number);
static BOOL cr_back_buffer_size(int *width, int *height, int *pixel_width, int *pixel_height);
/* display.renderer is "native" */
static BOOL console_native_renderer_chosen(void)
{
	return !strcmp(config_string("display.renderer"), "native");
}
#endif

#ifndef HALO_CONSOLE_NO_DRAW_HASH
/* debug.draw_hash: every draw, clear and frame hashed as the game hands it
over (d3d8_draw_hash.inl, at the end of this file; draw_hash.h) */
#include "draw_hash.h"
struct render_target_entry;
static int draw_hash_enabled(void);
static void draw_hash_draw(int kind, D3DPRIMITIVETYPE primitive_type, unsigned long first, unsigned long count,
	const WORD *indices);
static void draw_hash_clear(DWORD count, CONST D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z,
	DWORD stencil);
static uint64_t draw_hash_picture(const struct render_target_entry *back_buffer);
static void draw_hash_present(const uint64_t *picture);
#endif

void d3d8_surface_initialize(D3DSurface *surface, D3DFORMAT format, unsigned long width, unsigned long height);
void d3d8_surface_resize(D3DSurface *surface, D3DFORMAT format, unsigned long width, unsigned long height);

/* port/linux/game/stats_log.c: display.stats_log's line names the renderer the
driver reports, once the context exists (gl_initialize below) */
void stats_log_set_renderer(const char *vendor, const char *renderer);
/* and its shown=, a frame that went to the window (bgfx's and the Android
Vulkan renderer's presents; OpenGL's swap is sdl_platform.c's) */
void stats_log_frame_shown(void);

#ifdef HALO_GL_ES
/* OpenGL ES 3 (port/android/README.md): the desktop formats, enumerants
and entry points used below that ES lacks */
#define GL_BGRA GL_RGBA
#define glDepthRange glDepthRangef
#define glClearDepth glClearDepthf
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84fe
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84ff
#endif
#define GL_MAX_TEXTURE_MAX_ANISOTROPY GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#ifndef GL_TEXTURE_BORDER_COLOR
#define GL_TEXTURE_BORDER_COLOR 0x1004
#endif
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER 0x812d
#endif

/* what the context supports (gl_initialize) */
struct xgpu_capabilities xgpu_capabilities;
#endif

/* ---------- the renderer's time (HALO_CONSOLE_RENDER_TIMING)

A console that logs where a frame's time goes is told when the game enters
and leaves the device's draws, clears and present (console_render_time,
defined by the port); nested calls count once. */
#ifdef HALO_CONSOLE_RENDER_TIMING
void console_render_time(int entering);
#define RENDER_TIME_BEGIN() console_render_time(1)
#define RENDER_TIME_END() console_render_time(0)
#else
#define RENDER_TIME_BEGIN() ((void)0)
#define RENDER_TIME_END() ((void)0)
#endif

/* ---------- the screen's width

The Xbox screen is 640x480. The native ports can draw a wider one: 480
lines, and as many columns as the display's shape gives. On Android that is
display.screen_width (port_config.c; 640 keeps 4:3); on the desktop, the
shape of the window (of the display while the game is fullscreen, or of
display.resolution), and 640 where display.resolution_scaling is "original".
The game's camera derives its horizontal field of view from the viewport, so
the 3D view simply widens. The menus and full-screen overlays are laid out
for 640 columns; while they draw (halo_screen_ui_offset), everything shifts
right to center them.

The desktop also draws at that resolution (platform_screen_mode): render
targets the size of the screen get that many pixels (screen_scale), and
viewports, clears and visibility counts are scaled to match, so the game
still works in its 480 lines; "original" draws 640x480, scaled up at
presentation. The width and the scale change only between frames, after one
is presented (halo_screen_commit). */

#define SCREEN_HEIGHT 480
#define SCREEN_MAXIMUM_WIDTH 1920

/* the width the game draws, 0 until first asked, and how many pixels a
render target the size of the screen has per unit of it */
static long screen_width;
static float screen_scale[2] = { 1.0f, 1.0f };
static long ui_offset;
#define UI_OFFSET ((GLint)ui_offset)

/* ---------- anti-aliasing

display.anti_aliasing, off unless it is set: the Xbox drew without any.
"fxaa" and "smaa" are passes over each window's 3D view before the HUD and
menus are drawn over it (halo_screen_anti_alias, xgpu_post.c); "ssaa2x"
draws the screen's targets at twice the resolution each way
(screen_mode_choose), which the display blit scales down; "msaa2x" to
"msaa8x" draw the back buffer and its depth buffer with that many samples a
pixel (render_target_multisample). The setting is read again between frames
(halo_screen_commit), so that a change applies from the next one. */

enum
{
	_anti_aliasing_off,
	_anti_aliasing_fxaa,
	_anti_aliasing_smaa,
	_anti_aliasing_ssaa,
	_anti_aliasing_msaa,
};

static const struct
{
	const char *name;
	int mode;
	int samples;
} anti_aliasing_values[] =
{
	{ "off", _anti_aliasing_off, 0 },
	{ "fxaa", _anti_aliasing_fxaa, 0 },
#ifdef HALO_GL_ES
	/* (SMAA's three passes and supersampling's four times the pixels are
	more than a phone's GPU has to spare: FXAA in SMAA's place, and none) */
	{ "smaa", _anti_aliasing_fxaa, 0 },
	{ "ssaa2x", _anti_aliasing_off, 0 },
#else
	{ "smaa", _anti_aliasing_smaa, 0 },
	{ "ssaa2x", _anti_aliasing_ssaa, 0 },
#endif
	{ "msaa2x", _anti_aliasing_msaa, 2 },
	{ "msaa4x", _anti_aliasing_msaa, 4 },
	{ "msaa8x", _anti_aliasing_msaa, 8 },
};

#define NUMBER_OF_ANTI_ALIASING_VALUES ((int)(sizeof(anti_aliasing_values) / sizeof(anti_aliasing_values[0])))

/* the value in effect, -1 until the setting is first read; multisampling's
samples a pixel, at most the GPU's (anti_aliasing_prepare); and the GPU's
most samples and largest target (texture and renderbuffer), 0 until the GL
context exists */
static int anti_aliasing_value = -1;
static int anti_aliasing_samples;
static GLint anti_aliasing_maximum_samples, maximum_target_size;

static void anti_aliasing_prepare(void);

/* display.anti_aliasing's value (none of them: the first, off) */
static void anti_aliasing_read(void)
{
	const char *setting = config_string("display.anti_aliasing");
	int value;

	for (value = NUMBER_OF_ANTI_ALIASING_VALUES - 1;
		value > 0 && strcmp(setting, anti_aliasing_values[value].name);
		value--)
	{
	}
	if (value == anti_aliasing_value)
		return;
	anti_aliasing_value = value;
	if (strcmp(setting, anti_aliasing_values[value].name))
		platform_log("anti-aliasing: \"%s\" is unknown, so off", setting);
	else
		platform_log("anti-aliasing: %s", setting);
	anti_aliasing_prepare();
}

static int anti_aliasing(void)
{
	if (anti_aliasing_value < 0)
		anti_aliasing_read();
	return anti_aliasing_values[anti_aliasing_value].mode;
}

/* ---------- HDR

display.hdr (xgpu_post.c, xgpu_tone_map.h): the back buffer in GL_RGBA16F,
which keeps what the game's additive blending adds past white, tone mapped
over each window's 3D view before the HUD is drawn (halo_screen_tone_map)
and put in the window by a shader (D3DDevice_Present). Taken up between
frames (halo_screen_commit) and as the GL context is made (hdr_read). The
bgfx renderer has its own targets, pass and HDR10 swap chain
(d3d8_bgfx.inl), from the same settings. Not on Android nor the consoles,
whose settings leave it out. hkmodd wrote the OpenGL path (OpenCE pull
request 280, before its license changed). */
static struct
{
	/* config_changes() when the settings were read, if they have been;
	display.hdr as it was then */
	unsigned long read_at;
	BOOL read, wanted;
	/* display.hdr, where the GPU draws into half floats and the programs
	build: the back buffer is GL_RGBA16F */
	BOOL active;
	struct xgpu_tone_mapping tone_mapping;
	/* the window's pixels are floating point (display.hdr_output): its
	pixels are linear, in scRGB's units (1.0 the output's white) */
	BOOL float_window;
	/* display.hdr_output: the display shows HDR, and the output is HDR
	(the floating-point window, or bgfx's HDR10 swap chain) */
	BOOL output;
	/* the paper white in nits (display.hdr_paper_white, or the display's
	SDR white), the output's white in nits (scRGB's 80), and the display's
	SDR white in the output's units (SDL's; 1 without HDR) */
	float paper_white, output_white, sdr_white;
	/* what the code drawing says of the draw (halo_hdr_draw_kind) */
	int kind;
} hdr;

static void hdr_read(void);

static BOOL hdr_active(void)
{
	return hdr.active;
}

/* what the game's code knows of the draws that follow (HALO_HDR_KIND_*):
the first-person weapon's own transparent parts, the HUD's glows, the light
of the world (erin.cena's and g0atbutt's hooks in OpenH1, with the team's
permission) */
/* (a console build that has the hook as a no-op macro, halo_linux_source_fixups.h, defines
nothing here) */
#ifndef halo_hdr_draw_kind
void halo_hdr_draw_kind(int kind)
{
	hdr.kind = kind;
}
#endif

/* the tag of a draw into the HDR back buffer (nv2a_pixel_shader_key.hdr):
a glow brightened past white, where the draw is one the code named and its
blend adds light (xgpu_tone_map.h's _xgpu_hdr_tag_*); 0 for every other
draw, and every draw without display.hdr */
static unsigned char hdr_draw_tag(void)
{
	BOOL additive;

	if (!hdr.active || !hdr.kind || !D3D__RenderState[D3DRS_ALPHABLENDENABLE])
		return _xgpu_hdr_tag_none;
	/* (an add of the source, by its own color or alpha, onto the destination
	kept whole: what can leave [0, 1]) */
	additive = D3D__RenderState[D3DRS_BLENDOP] == D3DBLENDOP_ADD &&
		D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_ONE &&
		(D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_ONE || D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA ||
			D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_SRCCOLOR);
	if (hdr.kind & HALO_HDR_KIND_HUD_GLOW)
		return additive ? _xgpu_hdr_tag_hud_glow : _xgpu_hdr_tag_none;
	if ((hdr.kind & HALO_HDR_KIND_FIRST_PERSON) &&
		((hdr.kind & (HALO_HDR_KIND_NUMERIC | HALO_HDR_KIND_METER)) || additive))
		return _xgpu_hdr_tag_weapon_glow;
	if ((hdr.kind & HALO_HDR_KIND_LIGHT) && additive)
		return _xgpu_hdr_tag_light;
	return _xgpu_hdr_tag_none;
}

/* the display and the settings it is shown by: the paper white in nits
(display.hdr_paper_white, or the display's SDR white, which SDL says in
scRGB's units of 80 nits on Windows and as 1.0 for macOS's EDR, taken as
100 nits; BT.2408's 203 where it says nothing), the peak over it
(display.hdr_peak, or the display's headroom; 1 without an HDR output) and
the UI's white over it (display.hdr_ui_nits). hdr.output says whether the
output is HDR: with display.hdr_output, a display showing HDR, and a
floating-point window or bgfx's HDR10 swap chain (hdr10). */
static void hdr_display_read(BOOL hdr10)
{
	float sdr_white = 1.0f, headroom = 1.0f;
	BOOL display_hdr = FALSE;
	long paper = config_integer("display.hdr_paper_white");
	long peak = config_integer("display.hdr_peak");
	long ui = config_integer("display.hdr_ui_nits");
	float white_nits, peak_nits;

#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_CONSOLE_GLES2)
	display_hdr = platform_video_hdr(&sdr_white, &headroom);
#endif
#ifdef __APPLE__
	hdr.output_white = 100.0f;
#else
	hdr.output_white = XGPU_HDR_SCRGB_WHITE_NITS;
#endif
	hdr.sdr_white = display_hdr && sdr_white > 0.0f ? sdr_white : 1.0f;
	white_nits = display_hdr && sdr_white > 0.0f ? sdr_white * hdr.output_white : XGPU_HDR_REFERENCE_WHITE_NITS;
	if (paper > 0)
	{
		paper = paper < XGPU_HDR_PAPER_WHITE_MINIMUM ? XGPU_HDR_PAPER_WHITE_MINIMUM :
			paper > XGPU_HDR_PAPER_WHITE_MAXIMUM ? XGPU_HDR_PAPER_WHITE_MAXIMUM : paper;
		hdr.paper_white = (float)paper;
	}
	else
		hdr.paper_white = white_nits;
	hdr.output = hdr.active && config_boolean("display.hdr_output") && display_hdr && (hdr.float_window || hdr10);
	if (!hdr.output)
	{
		hdr.tone_mapping.peak = 1.0f;
		hdr.tone_mapping.ui = 1.0f;
		return;
	}
	if (peak > 0)
	{
		peak = peak < XGPU_HDR_PEAK_MINIMUM ? XGPU_HDR_PEAK_MINIMUM :
			peak > XGPU_HDR_PEAK_MAXIMUM ? XGPU_HDR_PEAK_MAXIMUM : peak;
		peak_nits = (float)peak;
	}
	else
		peak_nits = white_nits * (headroom >= 1.0f ? headroom : 1.0f);
	if (peak_nits < hdr.paper_white)
		peak_nits = hdr.paper_white;
	hdr.tone_mapping.peak = peak_nits / hdr.paper_white;
	if (ui > 0)
	{
		ui = ui < XGPU_HDR_PAPER_WHITE_MINIMUM ? XGPU_HDR_PAPER_WHITE_MINIMUM :
			ui > XGPU_HDR_PAPER_WHITE_MAXIMUM ? XGPU_HDR_PAPER_WHITE_MAXIMUM : ui;
		hdr.tone_mapping.ui = ((float)ui > peak_nits ? peak_nits : (float)ui) / hdr.paper_white;
	}
	else
		hdr.tone_mapping.ui = 1.0f;
}

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
/* the port's (halo_console_features.h) */
long console_performance_lines(void);
#endif

static GLuint framebuffer_get(GLuint color, GLuint depth);

#ifdef HALO_CONSOLE_CACHE_SCREEN
/* (steamlink_cache_screen.c) */
const unsigned char *console_ring_frame(float fraction, int with_sound);
int console_ring_due(void);

/* the ring while the shaders of earlier runs are made ready at start-up
(xgpu_shader_cache_warm), before the game has a back buffer to draw into: each
few steps, as they are the slow part and this must not make them slower */
void console_warm_screen(unsigned long done, unsigned long total)
{
	static GLuint picture;
	float fraction = total ? (float)done / (float)total : 1.0f;
	const unsigned char *frame;
	int window_width = 0, window_height = 0, width, height, x, y;
	char percent[16];

	if (!console_ring_due())
		return;
	frame = console_ring_frame(fraction, 1);
	if (!frame)
		return;
	platform_video_drawable_size(&window_width, &window_height);
	if (!picture)
	{
		glGenTextures(1, &picture);
		glBindTexture(GL_TEXTURE_2D, picture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 640, 480, 0, GL_RGBA, GL_UNSIGNED_BYTE, frame);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}
	else
	{
		glBindTexture(GL_TEXTURE_2D, picture);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, frame);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	height = window_height;
	width = window_height * 640 / 480;
	x = (window_width - width) / 2;
	y = 0;
	{
		GLuint source = framebuffer_get(picture, 0);

		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
		/* (row 0 of a texture is the top of the picture) */
		glBlitFramebuffer(0, 0, 640, 480, x, y + height, x + width, y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	}
	xgpu_gl_state_invalidate();
#ifdef HALO_GAME_BROWSER
	snprintf(percent, sizeof(percent), "%d%%", (int)(fraction * 100.0f));
	ui_overlay_text_glow(UI_FONT_TITLE, 21.0f, 320.0f, 338.0f, UI_ALIGN_CENTER, 0xa8ccffffu, 0x3c78ff80u, "CHUPATHINGY");
	ui_overlay_text(UI_FONT_MENU, 24.0f, 320.0f, 376.0f, UI_ALIGN_CENTER, 0xffffffffu, percent);
	ui_overlay_text(UI_FONT_MENU_SMALL, 15.0f, 320.0f, 420.0f, UI_ALIGN_CENTER, 0x8ca8d0ffu, "GETTING THE SHADERS READY.");
	ui_overlay_present(x, y, width, height, window_width, window_height);
	xgpu_gl_state_invalidate();
#endif
	platform_video_swap();
}
#endif

#if defined(HALO_ANDROID) && defined(HALO_64BIT)
/* (the lines to draw at while the device is hot, from those it would draw
at; 0 while it isn't: port/android/native64/android64_handheld.c) */
long android64_heat_lines(long lines);
#endif

static void screen_mode_choose(long *width, float scale[2])
{
#ifdef HALO_GL_ES
	/* display.screen_width, or 0 for the display's shape, which the app
	passes (port/android/host/host_main.c) */
	const char *display = getenv("HALO_DISPLAY_WIDTH");
	const char *limit = config_string("display.resolution_limit");
	int display_width = 0, display_height = 0;
	long lines;

	*width = config_integer("display.screen_width");
#ifdef HALO_IOS
	/* on iOS, the window's shape once it is open: it changes as iPhone Duo
	folds and unfolds, and with an iPad's or a Vision Pro's window; or the
	part of it the picture is shown in (iPhone Duo part open like a laptop:
	the half above the fold) */
	if (*width <= 0)
	{
		int area_x, area_y, window_width = 0, window_height = 0;

		platform_video_present_area(&area_x, &area_y, &window_width, &window_height);
		if (window_width > 0 && window_height > 0)
			*width = (SCREEN_HEIGHT * window_width + window_height / 2) / window_height;
	}
#endif
	if (*width <= 0)
		*width = display ? atol(display) : 640;
	if (*width < 640)
		*width = 640;
	if (*width > 1600)
		*width = 1600;
	*width &= ~1L;
	scale[0] = scale[1] = 1.0f;
	/* display.resolution_limit: the screen's targets drawn at that many
	lines (as the desktop draws them at the window's), no more than the
	display has nor than the GPU's largest target takes; the display blit
	scales the picture to the display */
	platform_video_drawable_size(&display_width, &display_height);
	lines = !strcmp(limit, "native") ? display_height : atol(limit);
	if (display_height > 0 && lines > display_height)
		lines = display_height;
#if defined(HALO_ANDROID) && defined(HALO_64BIT)
	/* (fewer while the device is hot, for the session: tuning.heat_resolution,
	port/android/native64/android64_handheld.c) */
	{
		long hot = android64_heat_lines(lines);

		if (hot > 0 && hot < lines)
			lines = hot;
	}
#endif
	if (lines > SCREEN_HEIGHT)
	{
		float factor = (float)lines / (float)SCREEN_HEIGHT;

		if (maximum_target_size > 0 && *width * factor > (float)maximum_target_size)
			factor = (float)maximum_target_size / (float)*width;
		if (maximum_target_size > 0 && SCREEN_HEIGHT * factor > (float)maximum_target_size)
			factor = (float)maximum_target_size / (float)SCREEN_HEIGHT;
		if (factor > 1.0f)
			scale[0] = scale[1] = factor;
	}
#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	/* performance mode's fewer lines: the screen's targets drawn smaller,
	and the present's blit scales the back buffer up to the window */
	{
		long lines = console_performance_lines();

		if (lines > 0 && lines < SCREEN_HEIGHT)
			scale[0] = scale[1] = (float)lines / (float)SCREEN_HEIGHT;
	}
#endif
#else
	long display_width, display_height;

	*width = 640;
	scale[0] = scale[1] = 1.0f;
	if (platform_screen_mode(&display_width, &display_height) && display_width > 0 && display_height > 0)
	{
		long wanted = (SCREEN_HEIGHT * display_width + display_height / 2) / display_height;

		*width = wanted < 640 ? 640 : wanted > SCREEN_MAXIMUM_WIDTH ? SCREEN_MAXIMUM_WIDTH : wanted & ~1L;
		scale[0] = (float)display_width / (float)*width;
		scale[1] = (float)display_height / (float)SCREEN_HEIGHT;
		/* a display narrower or wider than the game can be: the picture
		keeps its shape and the display blit letterboxes it */
		if (*width != wanted && *width != (wanted & ~1L))
			scale[0] = scale[1] = scale[0] < scale[1] ? scale[0] : scale[1];
		/* supersampling: twice the pixels each way, or as many as the GPU's
		largest target has (once it is known), which the display blit
		scales down; not with "original" resolution scaling, which draws
		the Xbox's 640x480 */
		if (anti_aliasing() == _anti_aliasing_ssaa && maximum_target_size > 0)
		{
			float factor = 2.0f;

			if (*width * scale[0] * factor > (float)maximum_target_size)
				factor = (float)maximum_target_size / (*width * scale[0]);
			if (SCREEN_HEIGHT * scale[1] * factor > (float)maximum_target_size)
				factor = (float)maximum_target_size / (SCREEN_HEIGHT * scale[1]);
			if (factor > 1.0f)
			{
				scale[0] *= factor;
				scale[1] *= factor;
			}
		}
	}
#endif
}

long halo_screen_width(void)
{
	if (!screen_width)
	{
		screen_mode_choose(&screen_width, screen_scale);
		platform_log("screen: %ldx%d drawn at %.0fx%.0f", screen_width, SCREEN_HEIGHT,
			screen_width * screen_scale[0], SCREEN_HEIGHT * screen_scale[1]);
	}
	return screen_width;
}

/* the display's pixels for each of the 480 lines (text_hires.c) */
float halo_screen_pixel_scale(void)
{
	halo_screen_width();
	return screen_scale[1];
}

#if defined(HALO_CONSOLE_MAP_LOAD_HOOKS) && !defined(HALO_SHADER_PREP)
/* a map has finished loading (scenario_load): a console's renderer gives
its shaders priority (the first, the Switch's deko3d renderer:
port/switch/guest/d3d8_dk.c); nothing to do here */
void d3d8_gl_map_loaded(const char *name)
{
	(void)name;
}
#endif

/* how many pixels the screen's targets draw to the Xbox's one, the larger
of the two ways (the screen effects' convolutions: rasterizer_xbox_screen_effect.c) */
float halo_screen_scale(void)
{
	halo_screen_width();
	return screen_scale[0] > screen_scale[1] ? screen_scale[0] : screen_scale[1];
}

/* display.shadow_resolution: the size the shadow maps are drawn at.

Each object's shadow is drawn from above into a 128x128 map, blurred into
another and projected onto the level under it (rasterizer_xbox_shadows.c).
On a large screen, a shadow's 128 texels show as steps along its edge, which
crawl as the object moves. The two maps, the game's only R5G6B5 render
targets (rasterizer_xbox.c), can be drawn larger as the screen's targets are
(render_target_get): the game's viewports, clears and quads, in its 128 units,
scale up with them. The scale is a power of two up to 8 (1024x1024), which
the blur needs to cover the same part of the map as the Xbox's
(rasterizer_shadow_convolve); 1, the default, draws them as the Xbox did. It
changes only between frames (halo_screen_commit). */
#define SHADOW_MAP_SIZE 128
#define SHADOW_MAP_MAXIMUM_SCALE 8

/* 0 until first asked */
static long shadow_scale;
static unsigned long shadow_scale_read_at;

static long shadow_scale_choose(void)
{
	long resolution = config_integer("display.shadow_resolution");
	long scale = 1;

	while (scale < SHADOW_MAP_MAXIMUM_SCALE && SHADOW_MAP_SIZE * scale * 2 <= resolution)
		scale *= 2;
#ifdef HALO_CONSOLE_SHADOW_MAP_MAXIMUM
	/* (the Xbox 360's EDRAM: the screen, the 3D view and its depth leave
	room for the two 512x512 maps, not for 1024x1024 ones, which then got
	no target at all and drew over the view) */
	while (scale > 1 && SHADOW_MAP_SIZE * scale > HALO_CONSOLE_SHADOW_MAP_MAXIMUM)
	{
		scale /= 2;
		if (SHADOW_MAP_SIZE * scale <= HALO_CONSOLE_SHADOW_MAP_MAXIMUM)
		{
			platform_log("shadow maps: display.shadow_resolution %ld is more than the console's EDRAM holds beside "
				"the screen; drawing them at %ld", resolution, (long)(SHADOW_MAP_SIZE * scale));
		}
	}
#endif
	return scale;
}

/* the shadow maps' pixels for each of their 128 texels each way */
long halo_shadow_map_scale(void)
{
	if (!shadow_scale)
	{
		shadow_scale_read_at = config_changes();
		shadow_scale = shadow_scale_choose();
		platform_log("shadow maps: %ldx%ld", SHADOW_MAP_SIZE * shadow_scale, SHADOW_MAP_SIZE * shadow_scale);
	}
	return shadow_scale;
}

void halo_screen_ui_offset(unsigned char centered)
{
	ui_offset = centered ? (halo_screen_width() - 640) / 2 : 0;
}

long halo_screen_ui_view_offset(long view_width)
{
	long width = halo_screen_width();

	if (width <= 640)
		return 0;
	if (view_width <= 0 || view_width >= width)
		return (width - 640) / 2;
	return (width - 640) * view_width / width / 2;
}

void halo_screen_ui_offset_view(long view_width)
{
	ui_offset = halo_screen_ui_view_offset(view_width);
}

/* ---------- state the XDK header's inline functions read and write */

DWORD D3D__RenderState[D3DRS_MAX];
DWORD D3D__TextureState[D3DTSS_MAXSTAGES][D3DTSS_MAX];
WORD *D3D__IndexData;
BYTE D3D__StateBlockDirty[1024];

/* ---------- vertex shaders */

#define VERTEX_SHADER_SIGNATURE 0x76736864UL /* 'vshd' */
#define VERTEX_PROGRAM_SLOTS 136

struct vertex_element
{
	unsigned char reg;
	unsigned char stream;
	unsigned char type;
	unsigned char bytes;
	unsigned short offset;
};

struct vertex_shader_object
{
	unsigned long signature;
	unsigned long id;
	DWORD *instructions;
	unsigned long instruction_count;
	struct vertex_element elements[XGPU_VERTEX_ATTRIBUTE_COUNT];
	unsigned long element_count;
	unsigned long packed_mask;
	/* [0] streams per the declaration, [1] immediate mode (all floats) */
	GLuint shader[2];
	/* one of the game's model lighting programs (halo_vertex_shader_lighting),
	whose draws can be lit for each pixel (display.per_pixel_lighting): where
	its lighting's normal and position are (lighting.lights is 0 for the
	others), and its shaders that hand them on, as shader[] */
	struct nv2a_vertex_lighting lighting;
	GLuint lit_shader[2];
	/* a shader lit for each pixel failed to compile or link: lit as the
	vertex shader lights it from then on */
	BOOL lighting_failed;
	/* shader[] and lit_shader[] tried already (bits 0 and 1, and 2 and 3 lit):
	one that failed (0) is not compiled again at each draw */
	unsigned char shaders_tried;
#ifdef HALO_SHADER_PREP
	/* xgpu_vertex_code_hash of its instructions (its shader keys': d3d8_shader_prep.inl),
	and the packed mask each of shader[], lit_shader[] and their Light effects forms
	was made for (vertex_shader_make) */
	unsigned long long code_hash;
	unsigned long packed_mask_made[8];
#endif
	/* a model lighting program with two point lights, which the Light
	effects can light (plasma_model_shader.c): its shaders that do, as
	shader[] and lit_shader[], tried as shaders_tried (plasma_tried) */
	BOOL plasma_model;
	BOOL plasma_lighting_failed;
	GLuint plasma_shader[2], plasma_lit_shader[2];
	unsigned char plasma_tried;
	/* as shader[], handing on attribute 3's length (nv2a_vertex_extra_output) for Halo 3 mode's object
	program (h3_obj8.inc: the per-vertex occlusion); the packed mask each was made for, plus one (0 not made) */
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	GLuint extra_shader[2];
	unsigned long extra_mask_plus_one[2];
#endif
#ifdef HALO_BGFX
	/* as shader[], lit_shader[] and their Light effects forms, the bgfx
	backend's (d3d8_bgfx.inl): [immediate + lit * 2 + plasma * 4 + world * 8],
	world the lit form that hands on the world position for OpenSauce's
	shader extensions too */
	void *bg_shader[16];
	unsigned short bg_vertex_inputs;
#endif
#ifdef HALO_VULKAN
	/* the Vulkan backend's name for its program: a hash of its instructions
	(d3d8_vk.inl), 0 until first drawn */
	uint64_t vk_program_hash;
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	/* as shader[], the console's native renderer's (d3d8_console.inl;
	shaders_tried's bits 4 and 5) */
	struct console_shader *console_shader[2];
#endif
#if XGPU_GL_BINDINGS
	/* the vertex array its draws last used, and the streams they had
	(setup_streams: the layout follows from the two) */
	struct vertex_array_entry *vertex_array;
	unsigned long vertex_array_streams;
#endif
};

/* ---------- programs */

struct fragment_entry
{
	struct fragment_entry *next;
	unsigned long hash;
	struct nv2a_pixel_shader_key key;
	GLuint shader;
};

/* the uniforms a draw sets besides the vertex constants */
struct draw_uniforms
{
	float viewport_scale[4];
	float viewport_offset[4];
	float point_size;
	float ps_c0[8][4];
	float ps_c1[8][4];
	float ps_final_c0[4];
	float ps_final_c1[4];
	float fog_color[4];
	float fog_parameters[4];
	float alpha_reference;
	float bump_matrix[4][4];
	float bump_luminance[4][4];
	float texture_scale[4][4];
	float screen_offset;
	float texture_lod_bias[4];
};

struct program_entry
{
	struct program_entry *next;
	GLuint vertex_shader;
	GLuint fragment_shader;
	GLuint program;
	GLint constants;
	GLint viewport_scale;
	GLint viewport_offset;
	GLint point_size;
	GLint ps_c0, ps_c1, ps_final_c0, ps_final_c1;
	GLint fog_color, fog_parameters, alpha_reference;
	GLint bump_matrix, bump_luminance, texture_scale;
	GLint texture_lod_bias;
	GLint screen_offset;
	/* the lights of a draw lit for each pixel (XGPU_MODEL_LIGHT_COUNT), and
	constants_serial at their last upload */
	GLint model_lights;
	unsigned long long model_lights_serial;
	/* the Light effects' uniforms, in a program that has them (-1: none) */
	GLint plasma_model_slots;
	struct plasma_occlusion_uniforms plasma_occlusion;

	/* the vertex constants c[0..constant_count) the program uses; with
	consecutive locations, a changed range is uploaded by itself */
	unsigned long constant_count;
	BOOL constants_consecutive;
	/* constants_serial at the program's last constant upload (constants_store) */
	unsigned long long constants_serial;
	/* draw_uniforms_serial when the uniforms below were brought up to date */
	unsigned long uniforms_serial;
	/* what the program's other uniforms hold (all ones: unknown) */
	struct draw_uniforms uniforms;
#ifdef HALO_SHADER_PREP
	/* the map whose shader key list has it (d3d8_shader_prep.inl's prep.serial) */
	unsigned long noted;
#endif
};

#define FRAGMENT_BUCKETS 1024
#define PROGRAM_BUCKETS 1024

static struct fragment_entry *fragment_buckets[FRAGMENT_BUCKETS];
static struct program_entry *program_buckets[PROGRAM_BUCKETS];

/* ---------- render targets */

/* what a render target's scale follows (render_target_scale): an entry
whose scale no longer fits is freed (render_targets_evict) */
enum render_target_kind
{
	_render_target_plain,
	/* the screen's targets: screen_scale's */
	_render_target_screen,
	/* the secondary target: the 3D view's pixels (render_target_scale) */
	_render_target_secondary,
	/* a shadow map: halo_shadow_map_scale's */
	_render_target_shadow_map,
};

struct render_target_entry
{
	struct render_target_entry *next;
	/* the next with the same address bucket (render_target_bucket) */
	struct render_target_entry *next_in_bucket;
	struct xgpu_render_target target;
	unsigned long last_rendered;
	/* the back buffer or its depth buffer, which the 3D view is drawn into:
	multisampled with multisampling (render_target_multisample) */
	BOOL screen_buffer;
	enum render_target_kind kind;
};

/* every draw looks up its targets and whether its textures are render
targets, of which there are dozens */
#define RENDER_TARGET_BUCKET_COUNT 256

static struct render_target_entry *render_target_buckets[RENDER_TARGET_BUCKET_COUNT];

static struct render_target_entry **render_target_bucket(unsigned long data)
{
	return &render_target_buckets[((data >> 12) ^ (data >> 20)) % RENDER_TARGET_BUCKET_COUNT];
}

struct framebuffer_entry
{
	struct framebuffer_entry *next;
	GLuint color;
	GLuint depth;
	/* color and depth are multisampled renderbuffers, not textures */
	BOOL renderbuffers;
	GLuint framebuffer;
};

static struct render_target_entry *render_targets;
static struct framebuffer_entry *framebuffers;

static void render_targets_evict(void);

/* ---------- the device */

#if defined(HALO_CONSOLE_GLES2)
/* A console whose ES 2 layer keeps buffers in the process's memory and
draws from them as client arrays (the Steam Link's 256 MB): the driver
copies what each draw reads as it draws, so a buffer is free to be written
again at once, and one small one serves (written over when full) */
#define STREAM_BUFFER_SIZE (4 * 1024 * 1024)
#define INDEX_BUFFER_SIZE (1 * 1024 * 1024)
#define STREAM_BUFFER_RING 1
#elif defined(HALO_GL_ES)
/* Mobile drivers (Mali) keep every orphaned copy of a buffer until the GPU
is done with it, so a large buffer orphaned each frame costs its size per
frame in flight and more. Instead each frame streams into the next of a few
smaller buffers, reusing one only once the GPU has finished the frame that
last used it (host_gl_wait_frame). A busy frame streams about 5 MB of
vertices. */
#define STREAM_BUFFER_SIZE (16 * 1024 * 1024)
#define INDEX_BUFFER_SIZE (2 * 1024 * 1024)
#define STREAM_BUFFER_RING 3
#elif defined(HALO_CONSOLE_GL_LAYER)
/* A console's GL layer (the Xbox 360's, of its 512 MB 256 MB the Xbox's
window): an orphaned buffer is new physical memory until the GPU is done
with the old one two frames later, so these stay small. */
#define STREAM_BUFFER_SIZE (8 * 1024 * 1024)
#define INDEX_BUFFER_SIZE (2 * 1024 * 1024)
#else
#define STREAM_BUFFER_SIZE (32 * 1024 * 1024)
#define INDEX_BUFFER_SIZE (8 * 1024 * 1024)
#endif
#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_CONSOLE) && \
	!defined(HALO_SWITCH_CONSOLE) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_SERVER)
/* display.gl_buffer_ring (the desktop builds): the stream and index buffers
as a ring of this many, each reused once a fence says the GPU is done with
it */
#define DESKTOP_BUFFER_RING 3
static BOOL buffer_ring_sync_look_up(void);
#endif
#define VISIBILITY_TEST_SLOTS 4096
/* the copies of visibility counts the GPU may still be making (more are
dropped, oldest first: their slots keep the numbers they had) */
#define VISIBILITY_COPIES 4
#ifdef HALO_GL_ES
#define VISIBILITY_QUERY GL_ANY_SAMPLES_PASSED
#define VISIBILITY_ALL_SAMPLES 1000000
#else
#define VISIBILITY_QUERY GL_SAMPLES_PASSED
#endif

struct gl_device
{
	D3DPRESENT_PARAMETERS presentation;
	D3DSurface back_buffer;
	D3DSurface depth_buffer;
	D3DSurface *render_target;
	D3DSurface *depth_stencil;
	D3DVIEWPORT8 viewport;
	D3DMATRIX transforms[D3DTS_MAX];
	D3DBaseTexture *textures[D3DTSS_MAXSTAGES];
	D3DPalette *palettes[D3DTSS_MAXSTAGES];
	D3DSHADERCONSTANTMODE shader_constant_mode;

	struct vertex_shader_object *vertex_shader;
	struct vertex_shader_object *program_slots[VERTEX_PROGRAM_SLOTS];
	unsigned long program_address;
	float constants[XGPU_VERTEX_CONSTANT_COUNT][4];
	float viewport_scale[4];
	float viewport_offset[4];

	struct
	{
		DWORD data;
		UINT stride;
	} streams[16];
	/* SetIndices' base vertex: added to every index of an indexed draw (the
	dynamic vertex buffers keep each buffer's vertices at an offset into one
	vertex buffer, and their triangles count from 0: contrails, lightning) */
	UINT base_vertex_index;

	/* the current value of each input register (SetVertexData) */
	float attributes[XGPU_VERTEX_ATTRIBUTE_COUNT][4];
	BOOL immediate_active;
	D3DPRIMITIVETYPE immediate_type;
	float *immediate_vertices;
	unsigned long immediate_count;
	unsigned long immediate_capacity;

	GLuint vertex_array;
	GLuint stream_buffer;
#ifdef HALO_GL_ES
	GLuint stream_buffers[STREAM_BUFFER_RING];
	GLuint index_buffers[STREAM_BUFFER_RING];
	unsigned long buffer_ring;
#elif defined(DESKTOP_BUFFER_RING)
	/* (display.gl_buffer_ring) */
	BOOL buffer_ring_on;
	GLuint stream_rings[DESKTOP_BUFFER_RING];
	GLuint index_rings[DESKTOP_BUFFER_RING];
	GLsync stream_fences[DESKTOP_BUFFER_RING];
	GLsync index_fences[DESKTOP_BUFFER_RING];
	unsigned long stream_ring, index_ring;
#endif
	unsigned long stream_offset;
	GLuint index_buffer;
	unsigned long index_offset;
	GLuint samplers[D3DTSS_MAXSTAGES];

	/* One extra query is scratch space; result slot zero belongs to the game. */
	GLuint queries[VISIBILITY_TEST_SLOTS + 1];
	BOOL query_pending[VISIBILITY_TEST_SLOTS];
	/* the pixels each of the game's pixels covered in the test's target
	(render_target_get), which its count is divided by */
	float query_area[VISIBILITY_TEST_SLOTS];
	GLuint active_query;
	BOOL visibility_test_active;
	/* (queries read on the CPU) each slot's latest count known, and whether
	its query has yet to be read: the game spins on a result it is told is
	incomplete, so a query is read only once it says it is available, and
	until then the slot's earlier count stands. A frame of The Library's
	lights makes hundreds of tests. */
	GLuint visibility_known[VISIBILITY_TEST_SLOTS];
	BOOL visibility_unread[VISIBILITY_TEST_SLOTS];
	/* the tests' numbers (D3DDevice_EndVisibilityTest: never 0, one more
	each test, modulo 2^32): the last one ended, each slot's latest test
	still to be read, and the test each slot's known count is of (0: none
	yet). A lens flare keeps a slot of its own and takes a count only once it
	is of its own test (rasterizer_lights.c) */
	unsigned long visibility_test_number;
	unsigned long visibility_pending_number[VISIBILITY_TEST_SLOTS];
	unsigned long visibility_known_number[VISIBILITY_TEST_SLOTS];
#ifdef HALO_GL_ES
	/* with atomic counters: one counter per test, used as a ring */
	GLuint visibility_counters;
	unsigned long counter_next;
	unsigned long counter_active;
	/* Reading the counters waits for the draws that counted, which stops
	the CPU until the GPU has caught up (the game asks at the start of the
	next frame), halving the frame rate on drivers that queue frames (Zink,
	Turnip). Instead, at the end of each frame the GPU copies them into the
	frame's snapshot buffer of the stream ring, and the frame's tests (each
	a result slot and its counter) are listed with it. Once its fence has
	passed (two frames on, D3DDevice_Present) the CPU reads the snapshot
	into counter_values and gives each listed slot its count: a result is
	the latest count known, as the desktop's query buffer gives. */
	GLuint counter_snapshots[STREAM_BUFFER_RING];
	unsigned short ring_tests[STREAM_BUFFER_RING][VISIBILITY_TEST_SLOTS][2];
	unsigned long ring_test_numbers[STREAM_BUFFER_RING][VISIBILITY_TEST_SLOTS];
	unsigned long ring_test_count[STREAM_BUFFER_RING];
	GLuint counter_values[VISIBILITY_TEST_SLOTS];
	GLuint visibility_latest[VISIBILITY_TEST_SLOTS];
#else
	/* each test's latest result, which the GPU writes (as a query buffer)
	a frame after the test (visibility_copy_batch): the game waits for
	results at the start of the next frame, and a query would stop the CPU
	there until the GPU had caught up */
	GLuint visibility_results_buffer;
	volatile GLuint *visibility_results;
	/* the tests of this frame and of the one before, whose counts the GPU
	is yet to copy into their slots; each batch keeps its own query objects,
	which are not reused until their counts are copied */
	struct
	{
		GLuint queries[VISIBILITY_TEST_SLOTS];
		unsigned short slots[VISIBILITY_TEST_SLOTS];
		unsigned long numbers[VISIBILITY_TEST_SLOTS];
		unsigned long count;
	} visibility_batches[2];
	unsigned long visibility_batch;
	/* the copies made of the batches' counts, oldest first, each with a
	fence: their tests' numbers become the slots' known numbers once the GPU
	is through it (visibility_copies_retire), the counts being in the
	buffer by then (coherent memory is no promise that the GPU has written
	them). Without fences, three frames on */
	struct
	{
		GLsync fence;
		unsigned long frame;
		unsigned long count;
		unsigned short slots[VISIBILITY_TEST_SLOTS];
		unsigned long numbers[VISIBILITY_TEST_SLOTS];
	} visibility_copies[VISIBILITY_COPIES];
	unsigned long visibility_copy_first, visibility_copy_count;
	/* a pipeline flush every flush_every draws (draw_flush), 0 never */
	unsigned long flush_every;
	unsigned long flush_draws;
#endif

	unsigned long frame;
	unsigned long next_vertex_shader_id;
	BOOL gl_ready;
	BOOL created;
};

static struct gl_device device;

#ifdef HALO_CONSOLE_GL_LAYER
/* A console's visibility test runs (console.visibility_test_runs). The lens
flares' occlusion tests come one after another, with nothing between them
but each test's quad (rasterizer_lens_flares_submit_occlusion_tests, which
brackets them with d3d8_gl_visibility_tests_begin and _end), so every test
has the first one's program, state and targets. The first test is drawn as
any draw is; each one after it puts its vertices in the stream buffer right
after the one before, and the console's GL layer draws them with the state
it already has (console_gl_draw_again: its program, state and vertex
streams as the previous draw left them, the vertices from `first`). That
leaves each later test a query and a draw call, where a full draw costs the
360 about 25 us. A layer without the entry point draws every test in full. */
static struct
{
	void (*draw_again)(GLenum mode, GLint first, GLsizei count);
	/* the setting, and the layer has the entry point */
	BOOL enabled;
	/* between d3d8_gl_visibility_tests_begin and _end */
	BOOL bracketed;
	/* a test was drawn in full in this bracket: what the later ones keep */
	BOOL open;
	unsigned long base_offset;
	unsigned long next_offset;
	struct vertex_shader_object *vertex_shader;
	D3DSurface *render_target;
	D3DSurface *depth_stencil;
	unsigned long long constants_serial;
	D3DPRIMITIVETYPE type;
} visibility_run;
#endif

/* debug.gpu_stats prints these once a second */
static struct
{
	unsigned long draws, immediate_draws, clears, presents;
	unsigned long skipped_no_program, skipped_no_target, skipped_link;
	unsigned long target_changes;
	/* vertex and index bytes drawn from the mirror, and streamed */
	unsigned long mirrored_bytes, streamed_bytes;
#ifdef HALO_GL_ES
	/* (indexed draws, those whose indices are the mirror's, and those drawn
	from them without a base vertex: DrawIndexedVertices) */
	unsigned long indexed, indexed_mirrored, indexed_direct;
#endif
} stats;
#ifdef HALO_BGFX
/* debug.gpu_stats's frame work timing (D3DDevice_Present) */
static double stats_frame_start, stats_busy_total, stats_busy_worst;
/* debug.gpu_stats's account of a slow frame (D3DDevice_Present): the
renderer's shader compiles and texture uploads in it */
static struct
{
	unsigned long compiles;
	double compile_seconds, texture_seconds;
} stats_frame;
/* a frame slower than this is logged with its account */
#define STATS_SLOW_FRAME_SECONDS 0.020

static double stats_seconds(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}
#endif

static D3DDevice *device_pointer(void)
{
	return (D3DDevice *)&device;
}

static float dword_to_float(DWORD value)
{
	union { DWORD d; float f; } u;

	u.d = value;
	return u.f;
}

static void color_to_vec4(D3DCOLOR color, float *out)
{
	out[0] = ((color >> 16) & 0xff) / 255.0f;
	out[1] = ((color >> 8) & 0xff) / 255.0f;
	out[2] = (color & 0xff) / 255.0f;
	out[3] = ((color >> 24) & 0xff) / 255.0f;
}

/* ---------- debugging settings, read once (gl_initialize) */

static struct
{
	/* debug.gpu_skip_vertex_shaders "<id>,<id>..." drops draws by vertex
	shader, for finding which pass produces something (port_config.c) */
	const char *skip_vertex_shaders;
	const char *dump_shaders;
	BOOL statistics;
} debug_settings;

/* (read as the renderer starts: gl_initialize, bg_initialize) */
static void debug_settings_read(void)
{
	debug_settings.skip_vertex_shaders = config_string("debug.gpu_skip_vertex_shaders");
	debug_settings.dump_shaders = *config_string("debug.gpu_dump_shaders") ?
		config_string("debug.gpu_dump_shaders") : NULL;
	debug_settings.statistics = config_boolean("debug.gpu_stats");
}

/* whether debug.gpu_skip_vertex_shaders names the vertex shader */
static BOOL debug_skip_vertex_shader(unsigned long id)
{
	const char *skip = debug_settings.skip_vertex_shaders;

	while (skip && *skip)
	{
		if ((unsigned long)atol(skip) == id)
			return TRUE;
		skip = strchr(skip, ',');
		if (skip)
			skip++;
	}
	return FALSE;
}

/* ---------- GL state cache

Consecutive draws share most of their state, but each sets all of it: the
setters here skip the call when GL already holds the value. Code that
changes GL state behind the cache's back (clears, presentation, texture
uploads, render target and framebuffer creation) calls
xgpu_gl_state_invalidate, after which every value is set again. Unknown
values are all ones, which no real value matches (floats become NaN, which
compares unequal to everything). */

/* (each attribute pointed at on its own, glVertexAttribPointer: OpenGL ES,
and macOS, whose OpenGL 4.1 has no vertex attribute binding of 4.3, and an
older driver's: xgpu.h) */
#if XGPU_GL_POINTERS
struct attribute_pointer
{
	GLuint buffer;
	GLint size;
	GLenum type;
	GLboolean normalized;
	GLboolean integer;
	GLsizei stride;
	unsigned long offset;
};
#endif
#if XGPU_GL_BINDINGS
/* desktop GL (4.3) separates an attribute's format from the buffer it
reads: the attributes of a stream share one binding, so a draw that moves
the stream rebinds it once instead of pointing each attribute again */
struct attribute_format
{
	GLint size;
	GLenum type;
	GLboolean normalized;
	GLboolean integer;
	GLuint relative_offset;
	GLuint binding;
};

struct vertex_binding
{
	GLuint buffer;
	unsigned long offset;
	GLsizei stride;
};

/* a binding per stream (setup_streams); GL has at least 16 */
#define VERTEX_BINDING_COUNT 16

/* a vertex array object for each vertex layout (the attributes a draw
enables, and each one's format and binding), made once: a draw binds its
layout's and points the bindings at its streams, rather than enabling,
formatting and binding each attribute again (setup_streams) */
struct vertex_layout
{
	unsigned long enabled;
	struct attribute_format formats[XGPU_VERTEX_ATTRIBUTE_COUNT];
};

struct vertex_array_entry
{
	struct vertex_array_entry *next;
	unsigned long hash;
	struct vertex_layout layout;
	GLuint vertex_array;
	/* its bindings, as last pointed (nothing else changes them) */
	struct vertex_binding bindings[VERTEX_BINDING_COUNT];
};

#define VERTEX_ARRAY_BUCKET_COUNT 64
static struct vertex_array_entry *vertex_array_buckets[VERTEX_ARRAY_BUCKET_COUNT];
static struct vertex_array_entry *current_vertex_array;
#endif

static struct
{
	GLuint program;
	GLuint framebuffer;
	GLint viewport[4];
	GLint scissor[4];
	float depth_range[2];
	unsigned char depth_test, stencil_test, blend, cull_face, offset_fill, offset_line;
	unsigned char scissor_test;
	GLenum depth_function;
	unsigned char depth_mask;
	GLenum stencil_function;
	GLint stencil_reference;
	GLuint stencil_value_mask;
	GLenum stencil_operations[3];
	GLuint stencil_write_mask;
	GLenum blend_source, blend_destination, blend_equation;
	float blend_color[4];
	unsigned char color_mask;
	GLenum front_face, cull_mode, polygon_mode;
	float polygon_offset[2];
	GLenum active_texture;
	/* per unit: the GL_TEXTURE_2D, GL_TEXTURE_CUBE_MAP and GL_TEXTURE_3D
	bindings */
	GLuint textures[D3DTSS_MAXSTAGES][3];
	GLuint samplers[D3DTSS_MAXSTAGES];
	GLuint array_buffer;
	GLuint element_array_buffer;
	unsigned char attribute_enabled[XGPU_VERTEX_ATTRIBUTE_COUNT];
#if XGPU_GL_POINTERS
	struct attribute_pointer attribute_pointers[XGPU_VERTEX_ATTRIBUTE_COUNT];
#endif
#if XGPU_GL_BINDINGS
	GLuint vertex_array;
#endif
	/* a disabled attribute's value; kind 1 is the integer zero */
	unsigned char attribute_value_kind[XGPU_VERTEX_ATTRIBUTE_COUNT];
	float attribute_values[XGPU_VERTEX_ATTRIBUTE_COUNT][4];
} gl_state;

void xgpu_gl_state_invalidate(void)
{
	memset(&gl_state, 0xff, sizeof(gl_state));
}

static void state_enable(unsigned char *shadow, GLenum capability, BOOL enabled)
{
	unsigned char value = enabled ? 1 : 0;

	if (*shadow == value)
		return;
	*shadow = value;
	if (value)
		glEnable(capability);
	else
		glDisable(capability);
}

static void state_program(GLuint program)
{
	if (gl_state.program != program)
	{
		gl_state.program = program;
		glUseProgram(program);
	}
}

static void state_framebuffer(GLuint framebuffer)
{
	if (gl_state.framebuffer != framebuffer)
	{
		gl_state.framebuffer = framebuffer;
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	}
}

/* gl_state.textures' slot of a target */
static int texture_slot(GLenum target)
{
	return target == GL_TEXTURE_CUBE_MAP ? 1 : target == GL_TEXTURE_3D ? 2 : 0;
}

#if XGPU_GL_POINTERS
static void state_texture(int unit, GLenum target, GLuint texture)
{
	int slot = texture_slot(target);

	if (gl_state.textures[unit][slot] == texture)
		return;
	if (gl_state.active_texture != GL_TEXTURE0 + (GLenum)unit)
	{
		gl_state.active_texture = GL_TEXTURE0 + (GLenum)unit;
		glActiveTexture(gl_state.active_texture);
	}
	gl_state.textures[unit][slot] = texture;
	glBindTexture(target, texture);
}
#endif

static void state_sampler(int unit, GLuint sampler)
{
	if (gl_state.samplers[unit] != sampler)
	{
		gl_state.samplers[unit] = sampler;
		glBindSampler((GLuint)unit, sampler);
	}
}

static void state_array_buffer(GLuint buffer)
{
	if (gl_state.array_buffer != buffer)
	{
		gl_state.array_buffer = buffer;
		glBindBuffer(GL_ARRAY_BUFFER, buffer);
	}
}

static void state_element_array_buffer(GLuint buffer)
{
	if (gl_state.element_array_buffer != buffer)
	{
		gl_state.element_array_buffer = buffer;
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer);
	}
}

#if XGPU_GL_POINTERS
/* enables the attribute, reading size elements of type from buffer: each
vertex is stride bytes on from the one before it, starting at
buffer_offset, with the attribute relative_offset bytes into it */
static void state_attribute_stream(GLuint index, GLuint binding, GLuint buffer, GLint size, GLenum type,
	GLboolean normalized, BOOL integer, GLsizei stride, unsigned long buffer_offset, unsigned long relative_offset)
{
	struct attribute_pointer *pointer = &gl_state.attribute_pointers[index];
	unsigned long offset = buffer_offset + relative_offset;

	(void)binding;
	if (gl_state.attribute_enabled[index] != 1)
	{
		gl_state.attribute_enabled[index] = 1;
		glEnableVertexAttribArray(index);
	}
	if (pointer->buffer == buffer && pointer->size == size && pointer->type == type &&
		pointer->normalized == normalized && pointer->integer == (integer ? GL_TRUE : GL_FALSE) &&
		pointer->stride == stride && pointer->offset == offset)
	{
		return;
	}
	state_array_buffer(buffer);
	if (integer)
		glVertexAttribIPointer(index, size, type, stride, (const void *)(uintptr_t)offset);
	else
		glVertexAttribPointer(index, size, type, normalized, stride, (const void *)(uintptr_t)offset);
	pointer->buffer = buffer;
	pointer->size = size;
	pointer->type = type;
	pointer->normalized = normalized;
	pointer->integer = integer ? GL_TRUE : GL_FALSE;
	pointer->stride = stride;
	pointer->offset = offset;
}
#endif
#if XGPU_GL_BINDINGS
/* the vertex array of a layout, made the first time (its attributes enabled,
formatted and bound to their bindings) */
static struct vertex_array_entry *vertex_array_get(const struct vertex_layout *layout)
{
	const unsigned char *bytes = (const unsigned char *)layout;
	unsigned long hash = 2166136261UL, index;
	struct vertex_array_entry **bucket, *entry;

	for (index = 0; index < sizeof(*layout); index++)
		hash = (hash ^ bytes[index]) * 16777619UL;
	bucket = &vertex_array_buckets[hash % VERTEX_ARRAY_BUCKET_COUNT];
	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->hash == hash && !memcmp(&entry->layout, layout, sizeof(*layout)))
			return entry;
	}
	entry = calloc(1, sizeof(*entry));
	entry->hash = hash;
	entry->layout = *layout;
	memset(entry->bindings, 0xff, sizeof(entry->bindings));
	glGenVertexArrays(1, &entry->vertex_array);
	glBindVertexArray(entry->vertex_array);
	gl_state.vertex_array = entry->vertex_array;
	/* (the index buffer's binding is the vertex array's) */
	gl_state.element_array_buffer = (GLuint)-1;
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		const struct attribute_format *format = &layout->formats[index];

		if (!(layout->enabled & (1UL << index)))
			continue;
		glEnableVertexAttribArray((GLuint)index);
		if (format->integer)
			glVertexAttribIFormat((GLuint)index, format->size, format->type, format->relative_offset);
		else
			glVertexAttribFormat((GLuint)index, format->size, format->type, format->normalized, format->relative_offset);
		glVertexAttribBinding((GLuint)index, format->binding);
	}
	entry->next = *bucket;
	*bucket = entry;
	return entry;
}

static void state_vertex_array(struct vertex_array_entry *entry)
{
	if (gl_state.vertex_array != entry->vertex_array)
	{
		gl_state.vertex_array = entry->vertex_array;
		glBindVertexArray(entry->vertex_array);
		/* (the index buffer's binding is the vertex array's) */
		gl_state.element_array_buffer = (GLuint)-1;
	}
	current_vertex_array = entry;
}

/* points the bound vertex array's binding at buffer: each vertex is stride
bytes on from the one before it, starting at offset */
static void state_vertex_buffer(GLuint binding, GLuint buffer, unsigned long offset, GLsizei stride)
{
	struct vertex_binding *vertex_binding = &current_vertex_array->bindings[binding];

	if (vertex_binding->buffer != buffer || vertex_binding->offset != offset || vertex_binding->stride != stride)
	{
		glBindVertexBuffer(binding, buffer, (GLintptr)offset, stride);
		vertex_binding->buffer = buffer;
		vertex_binding->offset = offset;
		vertex_binding->stride = stride;
	}
}

/* an attribute of a layout */
static void layout_attribute(struct vertex_layout *layout, unsigned long index, GLuint binding, GLint size,
	GLenum type, GLboolean normalized, BOOL integer, unsigned long relative_offset)
{
	struct attribute_format *format = &layout->formats[index];

	format->size = size;
	format->type = type;
	format->normalized = normalized;
	format->integer = integer ? GL_TRUE : GL_FALSE;
	format->relative_offset = (GLuint)relative_offset;
	format->binding = binding;
	layout->enabled |= 1UL << index;
}
#endif

/* disables the attribute, which then reads value, or the integer zero */
static void state_attribute_value(GLuint index, const float *value)
{
	unsigned char kind = value ? 0 : 1;

#if XGPU_GL_POINTERS
	/* (the 4.5 path's attributes are enabled by their vertex arrays) */
	if (XGPU_GL_LEGACY && gl_state.attribute_enabled[index] != 0)
	{
		gl_state.attribute_enabled[index] = 0;
		glDisableVertexAttribArray(index);
	}
#endif
	if (gl_state.attribute_value_kind[index] == kind &&
		(!value || !memcmp(gl_state.attribute_values[index], value, sizeof(gl_state.attribute_values[index]))))
	{
		return;
	}
	gl_state.attribute_value_kind[index] = kind;
	if (value)
	{
		memcpy(gl_state.attribute_values[index], value, sizeof(gl_state.attribute_values[index]));
		glVertexAttrib4fv(index, value);
	}
	else
	{
		glVertexAttribI4ui(index, 0, 0, 0, 0);
	}
}

/* ---------- vertical blank emulation */

#define VERTICAL_BLANK_NANOSECONDS (1000000000L / 60)

static pthread_mutex_t vertical_blank_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t vertical_blank_condition = PTHREAD_COND_INITIALIZER;
static D3DCALLBACK vertical_blank_callback;
static unsigned long vertical_blank_count;
static volatile unsigned int flip_count;
static unsigned long pending_flips;
static BOOL vertical_blank_thread_started = FALSE;

static void *vertical_blank_thread(void *unused)
{
	struct timespec next;

	(void)unused;
	clock_gettime(CLOCK_MONOTONIC, &next);
	/* (until the game's end asks the platform layer's threads to stop,
	thread_stop.h) */
	while (!thread_stop_requested())
	{
		D3DCALLBACK callback;

		next.tv_nsec += VERTICAL_BLANK_NANOSECONDS;
		if (next.tv_nsec >= 1000000000L)
		{
			next.tv_nsec -= 1000000000L;
			next.tv_sec++;
		}
		platform_sleep_until(&next);

		pthread_mutex_lock(&vertical_blank_lock);
		vertical_blank_count++;
		/* a presented frame becomes visible at the next vertical blank */
		if (pending_flips)
		{
			pending_flips--;
			flip_count++;
		}
		callback = vertical_blank_callback;
		pthread_cond_broadcast(&vertical_blank_condition);
		pthread_mutex_unlock(&vertical_blank_lock);

		if (callback)
			callback(0);
	}
	/* (a wait for a vertical blank that will not come returns: below) */
	pthread_mutex_lock(&vertical_blank_lock);
	pthread_cond_broadcast(&vertical_blank_condition);
	pthread_mutex_unlock(&vertical_blank_lock);
	return NULL;
}

static void vertical_blank_start(void)
{
	pthread_mutex_lock(&vertical_blank_lock);
	if (!vertical_blank_thread_started)
	{
		if (thread_stop_create("vertical blank", vertical_blank_thread, NULL) == 0)
		{
			vertical_blank_thread_started = TRUE;
		}
		else
		{
			platform_log("cannot start the vertical blank thread");
		}
	}
	pthread_mutex_unlock(&vertical_blank_lock);
}

/* replaces main/d3d_intimacy.cpp, which reads the counter out of the Xbox
Direct3D runtime's private device structure */
volatile unsigned int *d3d_find_flipcount(void)
{
	return &flip_count;
}

void WINAPI D3DDevice_SetVerticalBlankCallback(D3DCALLBACK callback)
{
	pthread_mutex_lock(&vertical_blank_lock);
	vertical_blank_callback = callback;
	pthread_mutex_unlock(&vertical_blank_lock);
	vertical_blank_start();
}

void WINAPI D3DDevice_BlockUntilVerticalBlank(void)
{
	unsigned long count;

	vertical_blank_start();
	pthread_mutex_lock(&vertical_blank_lock);
	count = vertical_blank_count;
	while (vertical_blank_count == count && !thread_stop_requested())
		pthread_cond_wait(&vertical_blank_condition, &vertical_blank_lock);
	pthread_mutex_unlock(&vertical_blank_lock);
}

/* ---------- GL helpers */

/* a shader's text handed to the driver, as it compiles here: Halo 2 mode's
own texts with this context's #version line. The shader cache's warming
and the loading screen's compiles hand theirs over this way too
(xgpu_shader_cache.c), so that a text kept from an earlier run compiles as
it did then */
void xgpu_shader_source(GLuint shader, GLenum type, const char *source)
{
#ifdef HALO_HALO2
	/* (Halo 2 mode's own shaders are written with 4.5's #version line: on a
	context that takes an older one (macOS's 4.1, an older driver) they take
	its line instead - they use nothing past 4.1) */
	if (!strncmp(source, "#version 450 core\n", 18) && strcmp(XGPU_GL_VERSION_LINE, "#version 450 core\n"))
	{
		const char *parts[4];
		int count = 0;
		/* (a pass's vertex program that makes the screen position from the
		Xbox's viewport as the translated programs do: on a context without
		glClipControl it takes their rows from the bottom and depth -1..1
		too, nv2a_vsh.c, or it draws upside down and apart from the base pass) */
		boolean screen = type == GL_VERTEX_SHADER && XGPU_GL_LEGACY && strstr(source, "viewport_offset") &&
			strstr(source, "void main()");

		parts[count++] = XGPU_GL_VERSION_LINE;
		if (screen)
			parts[count++] = "#define main halo2_pass_main\n";
		parts[count++] = source + 18;
		if (screen)
		{
			parts[count++] = "\n#undef main\nvoid main()\n{\n\thalo2_pass_main();\n"
				"\tgl_Position.y = -gl_Position.y;\n\tgl_Position.z = 2.0 * gl_Position.z - gl_Position.w;\n}\n";
		}
		glShaderSource(shader, count, parts, NULL);
		return;
	}
#else
	(void)type;
#endif
	glShaderSource(shader, 1, &source, NULL);
}

GLuint xgpu_compile_shader(GLenum type, const char *source, const char *what)
{
	GLuint shader = glCreateShader(type);
	GLint status = 0;
#ifdef HALO_BGFX
	double start = stats_seconds();
#endif

	xgpu_shader_source(shader, type, source);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
#ifdef HALO_BGFX
	stats_frame.compiles++;
	stats_frame.compile_seconds += stats_seconds() - start;
#endif
	if (!status)
	{
		char log[4096];
#ifdef HALO_CONSOLE_GL_LAYER
		static int reports;

		glGetShaderInfoLog(shader, sizeof(log), NULL, log);
		/* (the whole text for the first few: it is long, and a console's
		log is slow) */
		if (reports++ < 3)
			platform_log("cannot compile the %s shader:\n%s\n%s", what, log, source);
		else
			platform_log("cannot compile the %s shader: %s", what, log);
#else

		glGetShaderInfoLog(shader, sizeof(log), NULL, log);
		platform_log("cannot compile the %s shader:\n%s\n%s", what, log, source);
#endif
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

GLuint xgpu_link_program(GLuint vertex_shader, GLuint fragment_shader, const char *what)
{
	GLuint program = glCreateProgram();
	GLint status = 0;
#ifdef HALO_BGFX
	double start = stats_seconds();
#endif

	glAttachShader(program, vertex_shader);
	glAttachShader(program, fragment_shader);
	glLinkProgram(program);
	glGetProgramiv(program, GL_LINK_STATUS, &status);
#ifdef HALO_BGFX
	stats_frame.compile_seconds += stats_seconds() - start;
#endif
	if (!status)
	{
		char log[4096];

		glGetProgramInfoLog(program, sizeof(log), NULL, log);
		platform_log("cannot link the %s program: %s", what, log);
		return 0;
	}
	return program;
}

#ifndef HALO_GL_ES
static void GLAPIENTRY gl_debug_callback(GLenum source, GLenum type, GLuint id, GLenum severity,
	GLsizei length, const GLchar *message, const void *user)
{
	(void)source; (void)id; (void)length; (void)user;
	if (severity != GL_DEBUG_SEVERITY_NOTIFICATION)
		platform_log("GL %s: %s", type == GL_DEBUG_TYPE_ERROR ? "error" : "debug", message);
}
#endif

/* ---------- render targets */

static void surface_dimensions(const D3DSurface *surface, unsigned long *width, unsigned long *height, BOOL *depth)
{
	struct xgpu_texture_description description;
	DWORD format;

	xgpu_texture_describe(surface->Format, surface->Size, &description);
	*width = description.width;
	*height = description.height;
	format = description.format;
	*depth = format == D3DFMT_D24S8 || format == D3DFMT_F24S8 || format == D3DFMT_D16 || format == D3DFMT_F16 ||
		format == D3DFMT_LIN_D24S8 || format == D3DFMT_LIN_F24S8 || format == D3DFMT_LIN_D16 || format == D3DFMT_LIN_F16;
}

/* the shadow maps: the game's only R5G6B5 render targets, 128x128
(rasterizer_xbox.c) */
static BOOL surface_is_shadow_map(const D3DSurface *surface)
{
	struct xgpu_texture_description description;

	xgpu_texture_describe(surface->Format, surface->Size, &description);
	return description.format == D3DFMT_R5G6B5 && description.width == SHADOW_MAP_SIZE &&
		description.height == SHADOW_MAP_SIZE;
}

/* the secondary target, the size of the Xbox's (rasterizer_xbox.c): the
mirrors' view is drawn into it, and active camouflage reads it */
#define SECONDARY_TARGET_WIDTH 320
#define SECONDARY_TARGET_HEIGHT 240

/* the pixels a unit of a target of this kind has now. The secondary target
gets the 3D view's pixels: it keeps the game's 320x240 units, which its
shaders' constants are in, and is drawn with the back buffer's depth buffer
(rasterizer_set_target), so it is that buffer's size in pixels. The Xbox drew
it at half the screen's pixels, so mirrors looked soft. A console's keeps the
Xbox's size: the Xbox 360's GL layer has no room left in EDRAM for a third
screen-sized target, and the camouflage copy went into the 3D view instead,
upside down. */
static void render_target_scale(enum render_target_kind kind, float scale[2])
{
	switch (kind)
	{
	case _render_target_screen:
		scale[0] = screen_scale[0];
		scale[1] = screen_scale[1];
		break;
	case _render_target_secondary:
#if defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_CONSOLE_GLES2)
		scale[0] = scale[1] = 1.0f;
#else
		scale[0] = (float)(unsigned long)(halo_screen_width() * screen_scale[0] + 0.5f) / SECONDARY_TARGET_WIDTH;
		scale[1] = (float)(unsigned long)(SCREEN_HEIGHT * screen_scale[1] + 0.5f) / SECONDARY_TARGET_HEIGHT;
#endif
		break;
	case _render_target_shadow_map:
		scale[0] = (float)halo_shadow_map_scale();
		scale[1] = scale[0];
		break;
	default:
		scale[0] = scale[1] = 1.0f;
		break;
	}
}

/* the targets render_target_get found last, by what it found them from:
each draw asks again for the same two (bind_targets) */
#define RECENT_RENDER_TARGET_COUNT 4

static struct
{
	DWORD data, format, size;
	long screen_width;
	float scale[2];
	struct render_target_entry *entry;
} recent_render_targets[RECENT_RENDER_TARGET_COUNT];
static unsigned long recent_render_target_next;

static struct render_target_entry *render_target_remember(const D3DSurface *surface, long screen,
	struct render_target_entry *entry)
{
	unsigned long slot = recent_render_target_next++ % RECENT_RENDER_TARGET_COUNT;

	recent_render_targets[slot].data = surface->Data;
	recent_render_targets[slot].format = surface->Format;
	recent_render_targets[slot].size = surface->Size;
	recent_render_targets[slot].screen_width = screen;
	recent_render_targets[slot].scale[0] = screen_scale[0];
	recent_render_targets[slot].scale[1] = screen_scale[1];
	recent_render_targets[slot].entry = entry;
	return entry;
}

/* the bound texture's storage, of the target's size and format */
static void render_target_storage(const struct xgpu_render_target *target)
{
	if (target->format == GL_DEPTH24_STENCIL8)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, (GLsizei)target->gl_width, (GLsizei)target->gl_height, 0,
			GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
	else if (target->format == GL_RGBA16F)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)target->gl_width, (GLsizei)target->gl_height, 0,
			GL_RGBA, GL_HALF_FLOAT, NULL);
	else
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)target->gl_width, (GLsizei)target->gl_height, 0,
			GL_BGRA, GL_UNSIGNED_BYTE, NULL);
}

static struct render_target_entry *render_target_get(const D3DSurface *surface)
{
	struct render_target_entry *entry;
	unsigned long width, height, slot;
	long screen;
	BOOL depth;
	GLint previous_texture = -1;
	enum render_target_kind kind = _render_target_plain;

	if (!surface || !surface->Data)
		return NULL;
	float scale[2] = { 1.0f, 1.0f };

	/* (an entry lives until its scale no longer fits: render_targets_evict) */
	screen = halo_screen_width();
	for (slot = 0; slot < RECENT_RENDER_TARGET_COUNT; slot++)
	{
		if (recent_render_targets[slot].entry && recent_render_targets[slot].data == surface->Data &&
			recent_render_targets[slot].format == surface->Format && recent_render_targets[slot].size == surface->Size &&
			recent_render_targets[slot].screen_width == screen && recent_render_targets[slot].scale[0] == screen_scale[0] &&
			recent_render_targets[slot].scale[1] == screen_scale[1])
		{
			return recent_render_targets[slot].entry;
		}
	}
	surface_dimensions(surface, &width, &height, &depth);
	/* the screen's targets are drawn at the screen's scale, the secondary
	target at the 3D view's pixels, and the shadow maps at
	display.shadow_resolution's (halo_shadow_map_scale) */
	if (width == (unsigned long)halo_screen_width() && height == SCREEN_HEIGHT)
		kind = _render_target_screen;
	else if (!depth && width == SECONDARY_TARGET_WIDTH && height == SECONDARY_TARGET_HEIGHT)
		kind = _render_target_secondary;
	else if (!depth && surface_is_shadow_map(surface))
		kind = _render_target_shadow_map;
	render_target_scale(kind, scale);
	for (entry = *render_target_bucket(surface->Data); entry; entry = entry->next_in_bucket)
	{
		if (entry->target.data == surface->Data && entry->target.width == width &&
			entry->target.height == height && entry->target.depth == depth &&
			entry->target.scale[0] == scale[0] && entry->target.scale[1] == scale[1])
		{
			return render_target_remember(surface, screen, entry);
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->target.data = surface->Data;
	entry->target.width = width;
	entry->target.height = height;
	entry->target.depth = depth;
	entry->target.scale[0] = scale[0];
	entry->target.scale[1] = scale[1];
	entry->kind = kind;
	entry->target.gl_width = (unsigned long)(width * scale[0] + 0.5f);
	entry->target.gl_height = (unsigned long)(height * scale[1] + 0.5f);
	/* the draw's textures are bound before its targets (prepare_draw): making
	the target must not leave it bound as the active unit's input */
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
	entry->screen_buffer = surface->Data == (depth ? device.depth_buffer.Data : device.back_buffer.Data);
	/* (display.hdr: the back buffer with room above white) */
	entry->target.format = depth ? GL_DEPTH24_STENCIL8 :
		entry->screen_buffer && hdr.active ? GL_RGBA16F : GL_RGBA8;
	glGenTextures(1, &entry->target.texture);
	glBindTexture(GL_TEXTURE_2D, entry->target.texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	render_target_storage(&entry->target);
	/* (-1: a GL layer that does not answer the query) */
	if (previous_texture >= 0)
		glBindTexture(GL_TEXTURE_2D, (GLuint)previous_texture);
#ifdef HALO_CONSOLE_GLES2
	/* (black until it is drawn: its memory holds whatever was last there, the
	Steam Link's own screen, and the first present shows it) */
	if (!depth)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(entry->target.texture, 0));
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
	}
#endif
	xgpu_gl_state_invalidate();
	entry->next = render_targets;
	render_targets = entry;
	entry->next_in_bucket = *render_target_bucket(entry->target.data);
	*render_target_bucket(entry->target.data) = entry;
	return entry;
}

struct xgpu_render_target *xgpu_render_target_find(unsigned long data)
{
	struct render_target_entry *entry, *best = NULL;

	for (entry = *render_target_bucket(data); entry; entry = entry->next_in_bucket)
	{
		if (entry->target.data == data && !entry->target.depth && (!best || entry->last_rendered > best->last_rendered))
			best = entry;
	}
	return best ? &best->target : NULL;
}

/* the framebuffer of these textures, or with renderbuffers, of these
multisampled renderbuffers (render_target_multisample) */
static GLuint framebuffer_find(GLuint color, GLuint depth, BOOL renderbuffers)
{
	struct framebuffer_entry *entry, **link;
	GLenum draw_buffer = color ? GL_COLOR_ATTACHMENT0 : GL_NONE;

	/* (found, it moves to the front: each draw asks again for the one
	the draw before it did) */
	for (link = &framebuffers; (entry = *link) != NULL; link = &entry->next)
	{
		if (entry->color == color && entry->depth == depth && entry->renderbuffers == renderbuffers)
		{
			*link = entry->next;
			entry->next = framebuffers;
			framebuffers = entry;
			return entry->framebuffer;
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->color = color;
	entry->depth = depth;
	entry->renderbuffers = renderbuffers;
	glGenFramebuffers(1, &entry->framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, entry->framebuffer);
	if (renderbuffers)
	{
		if (color)
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
		if (depth)
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	}
	else
	{
		if (color)
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
		if (depth)
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
	}
	glDrawBuffers(1, &draw_buffer);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		platform_log("framebuffer %u/%u%s is incomplete", color, depth, renderbuffers ? " (multisampled)" : "");
	xgpu_gl_state_invalidate();
	entry->next = framebuffers;
	framebuffers = entry;
	return entry->framebuffer;
}

static GLuint framebuffer_get(GLuint color, GLuint depth)
{
	return framebuffer_find(color, depth, FALSE);
}

/* ---------- multisampling

With display.anti_aliasing's multisampling, the back buffer and its depth
buffer are drawn into multisampled renderbuffers, and so is any target drawn
together with one of them (the mirror's view goes to the secondary target
with the back buffer's depth buffer): a framebuffer's attachments are all
multisampled or none is, so that of a target's texture and its renderbuffer
only one has pixels drawn since the other had them. The renderbuffer's
pixels are resolved into the texture before anything reads the texture (a
draw's textures, the display blit), and the texture's are put into the
renderbuffer when it is made, or made again for other samples. Nothing
samples a depth buffer as a texture (the game's copy of the depth buffer's
memory is a target of its own), so a depth buffer is resolved only when it
stops being multisampled. */

/* the samples a pixel of the bound targets: their renderbuffers' (or 1) */
static int target_samples = 1;

/* the multisampled pixels of a target drawn into since into its texture */
static void render_target_resolve(struct xgpu_render_target *target)
{
	GLuint read, draw;

	if (!target->unresolved)
		return;
	target->unresolved = FALSE;
	/* (both found first: making a framebuffer binds it) */
	read = target->depth ? framebuffer_find(0, target->multisample, TRUE) :
		framebuffer_find(target->multisample, 0, TRUE);
	draw = target->depth ? framebuffer_get(0, target->texture) : framebuffer_get(target->texture, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
	glDisable(GL_SCISSOR_TEST);
	glBlitFramebuffer(0, 0, (GLint)target->gl_width, (GLint)target->gl_height,
		0, 0, (GLint)target->gl_width, (GLint)target->gl_height,
		target->depth ? GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT : GL_COLOR_BUFFER_BIT, GL_NEAREST);
	xgpu_gl_state_invalidate();
}

/* a target's renderbuffer with these samples a pixel (0: none, its storage
a pixel, the renderbuffer kept for the framebuffers made of it): its pixels
resolved into its texture first, and the texture's put into the new
storage */
static void render_target_multisample(struct xgpu_render_target *target, int samples)
{
	GLuint draw;

	if (target->samples == samples)
		return;
	render_target_resolve(target);
	if (!target->multisample)
		glGenRenderbuffers(1, &target->multisample);
	glBindRenderbuffer(GL_RENDERBUFFER, target->multisample);
	glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, target->format,
		samples ? (GLsizei)target->gl_width : 1, samples ? (GLsizei)target->gl_height : 1);
	glBindRenderbuffer(GL_RENDERBUFFER, 0);
	target->samples = samples;
	target->gl_samples = samples;
	if (!samples)
		return;
	draw = target->depth ? framebuffer_find(0, target->multisample, TRUE) :
		framebuffer_find(target->multisample, 0, TRUE);
	/* (the samples the GPU gave, which can be more than were asked for:
	llvmpipe gives 4 for 2. The alpha test's coverage is of these, or
	alpha-tested surfaces are left with samples they never cover) */
	{
		GLint given = 0;

		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
		glGetIntegerv(GL_SAMPLES, &given);
		if (given > samples)
			target->gl_samples = (int)given;
	}
#ifdef HALO_GL_ES
	/* (ES blits into no multisampled framebuffer: it is cleared instead. A
	change of the setting is taken up between frames, and the frame clears
	the screen's targets before it draws) */
	glBindFramebuffer(GL_FRAMEBUFFER, draw);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDepthMask(GL_TRUE);
	glStencilMask(0xff);
	glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	glClearDepth(1.0f);
	glClearStencil(0);
	glClear(target->depth ? GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT : GL_COLOR_BUFFER_BIT);
#else
	{
		GLuint read = target->depth ? framebuffer_get(0, target->texture) : framebuffer_get(target->texture, 0);

		glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
		glDisable(GL_SCISSOR_TEST);
		glBlitFramebuffer(0, 0, (GLint)target->gl_width, (GLint)target->gl_height,
			0, 0, (GLint)target->gl_width, (GLint)target->gl_height,
			target->depth ? GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT : GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
#endif
	xgpu_gl_state_invalidate();
}

/* counts draws and clears into render targets (xgpu_render_target.written) */
static unsigned long render_target_write_serial;

/* the pixels per unit of the bound targets (render_target_get) */
static float target_scale[2] = { 1.0f, 1.0f };

/* the pixel edge of a coordinate in a target's units, at its scale:
floorf's, without its call (on 32-bit x86 it saves and restores the FPU's
rounding, several times a draw) */
static GLint scaled_pixel(float coordinate, float scale)
{
	float value = coordinate * scale + 0.5f;
	GLint pixel = (GLint)value;

	/* (the conversion is toward zero: a negative value with a fraction
	rounds down one more) */
	if ((float)pixel > value)
		pixel--;
	return pixel;
}

/* the pixels a unit of the bound targets has, along the axis that has more:
what a polygon offset's slope factor is scaled by (apply_raster_state) */
static float target_bias_scale(void)
{
	return target_scale[0] > target_scale[1] ? target_scale[0] : target_scale[1];
}

/* ... in the bound targets' units */
static GLint target_pixel(float coordinate, int axis)
{
	return scaled_pixel(coordinate, target_scale[axis]);
}

/* binds the framebuffer for the current targets; returns FALSE if there is
nothing to draw into */
static BOOL bind_targets(BOOL *has_depth)
{
	struct render_target_entry *color = render_target_get(device.render_target);
	struct render_target_entry *depth = render_target_get(device.depth_stencil);
	int samples;

	if (depth && !depth->target.depth)
		depth = NULL;
	if (!color && !depth)
		return FALSE;
	if (color)
	{
		color->last_rendered = device.frame + 1;
		color->target.written = ++render_target_write_serial;
	}
	/* viewports and clears are in the targets' units (render_target_get) */
	target_scale[0] = color ? color->target.scale[0] : depth->target.scale[0];
	target_scale[1] = color ? color->target.scale[1] : depth->target.scale[1];
	/* with multisampling, multisampled where either is a screen buffer or
	is multisampled already */
	samples = anti_aliasing() == _anti_aliasing_msaa ? anti_aliasing_samples : 0;
	if (samples && !((color && (color->screen_buffer || color->target.samples)) ||
		(depth && (depth->screen_buffer || depth->target.samples))))
	{
		samples = 0;
	}
	if (color)
		render_target_multisample(&color->target, samples);
	if (depth)
		render_target_multisample(&depth->target, samples);
	if (samples)
	{
		state_framebuffer(framebuffer_find(color ? color->target.multisample : 0,
			depth ? depth->target.multisample : 0, TRUE));
		if (color)
			color->target.unresolved = TRUE;
		if (depth)
			depth->target.unresolved = TRUE;
		target_samples = color ? color->target.gl_samples : depth->target.gl_samples;
	}
	else
	{
		state_framebuffer(framebuffer_get(color ? color->target.texture : 0, depth ? depth->target.texture : 0));
		target_samples = 1;
	}
	*has_depth = depth != NULL;
	return TRUE;
}

/* ---------- device creation */

static void program_adopt(GLuint vertex_shader, GLuint fragment_shader, GLuint program);

/* The visibility tests' query objects (lens flares, light glows: the game's
rasterizer_lights.c). Desktop OpenGL 4.5 creates them typed and at once
(glCreateQueries): AMD's driver was seen handing out zero and repeated names
from glGenQueries. Any name zero falls back to glGenQueries. Following
chester's findings in GulchCE. */
static void visibility_queries_create(void)
{
#if !defined(HALO_GL_ES) && !defined(__APPLE__) && !defined(HALO_CONSOLE_GL_LAYER)
	/* (OpenGL 4.5's: not on an older driver's path, xgpu.h) */
	PFNGLCREATEQUERIESPROC create_queries = XGPU_GL_LEGACY ? NULL :
		(PFNGLCREATEQUERIESPROC)gl_function_extra("glCreateQueries");

	if (create_queries)
	{
		unsigned long i;

		memset(device.queries, 0, sizeof(device.queries));
		create_queries(VISIBILITY_QUERY, VISIBILITY_TEST_SLOTS + 1, device.queries);
		for (i = 0; i < VISIBILITY_TEST_SLOTS + 1 && device.queries[i]; i++)
			;
		if (i == VISIBILITY_TEST_SLOTS + 1 && glGetError() == GL_NO_ERROR)
			return;
		platform_log("GPU: glCreateQueries gave no names; using glGenQueries");
		while (glGetError() != GL_NO_ERROR)
			;
	}
#endif
	glGenQueries(VISIBILITY_TEST_SLOTS + 1, device.queries);
}

#ifndef HALO_GL_ES
/* Whether visibility test results come through a mapped query buffer
(visibility_copy_batch) rather than being read on the CPU. AMD's driver
loses results delivered through the mapped buffer: no sun lens flares,
flashlight or light object glows. Only NVIDIA's driver takes the buffer, for
its throughput in scenes with hundreds of tests (The Library); every other
desktop driver reads each available query. debug.gpu_visibility_readback
("cpu", "buffer") overrides. A console's GL layer keeps the buffer. Following
chester's findings in GulchCE. */
static BOOL visibility_results_buffered(void)
{
#ifdef HALO_CONSOLE_GL_LAYER
	return TRUE;
#else
	const char *mode = config_string("debug.gpu_visibility_readback");
	const char *vendor = (const char *)glGetString(GL_VENDOR);

	if (!strcmp(mode, "cpu"))
		return FALSE;
	if (!strcmp(mode, "buffer"))
		return TRUE;
	return vendor && !strcmp(vendor, "NVIDIA Corporation");
#endif
}
#endif

#ifndef HALO_GL_ES
/* whether Mesa's renderer string names Intel graphics older than Gen12
(Tiger Lake): "Mesa Intel(R) UHD Graphics 630 (CFL GT2)", Mesa's own short
names for the chips, Gen7 (Ivy Bridge) to Gen11 (Ice Lake). Anything else
(Gen12 and newer, or a name this list does not know) counts as Gen12 */
static BOOL intel_before_gen12(const char *renderer)
{
	static const char *const older[] =
	{
		"IVB", "BYT", "HSW", "BDW", "CHV", "SKL", "BXT", "APL", "KBL", "AML", "GLK", "CFL", "WHL", "CML", "ICL",
		"EHL", "JSL"
	};
	const char *name = renderer ? strrchr(renderer, '(') : NULL;
	size_t length, index;

	if (!name)
		return FALSE;
	name++;
	length = strcspn(name, " -)");
	for (index = 0; index < sizeof(older) / sizeof(older[0]); index++)
	{
		if (strlen(older[index]) == length && !strncmp(name, older[index], length))
			return TRUE;
	}
	return FALSE;
}
#endif

static void gl_initialize(void)
{
	GLint major = 0, minor = 0;
	int index;

	glGetIntegerv(GL_MAJOR_VERSION, &major);
	glGetIntegerv(GL_MINOR_VERSION, &minor);
#ifdef HALO_GL_ES
	{
		BOOL es32 = major > 3 || (major == 3 && minor >= 2);
		const char *base_vertex_source = es32 ? "core" : "none";

		/* clip control is emulated in the vertex shader (nv2a_vsh.c) */
		xgpu_capabilities.copy_image = es32 || host_gl_has_extension("GL_EXT_copy_image") ||
			host_gl_has_extension("GL_OES_copy_image");
		xgpu_capabilities.border_clamp = es32 || host_gl_has_extension("GL_EXT_texture_border_clamp") ||
			host_gl_has_extension("GL_OES_texture_border_clamp");
		xgpu_capabilities.anisotropy = host_gl_has_extension("GL_EXT_texture_filter_anisotropic");
		/* ANGLE and many Android drivers report ES 3.0 or 3.1 and offer
		glDrawElementsBaseVertex as an extension under another name; the renderer
		calls the pointer it has, so it takes the extension's when the core one is
		not there. One that cannot be loaded leaves the draws without a base vertex */
		xgpu_capabilities.base_vertex = es32 && halo_glDrawElementsBaseVertex != NULL;
		if (!xgpu_capabilities.base_vertex)
		{
			if (host_gl_has_extension("GL_EXT_draw_elements_base_vertex") && halo_glDrawElementsBaseVertexEXT)
			{
				halo_glDrawElementsBaseVertex = halo_glDrawElementsBaseVertexEXT;
				xgpu_capabilities.base_vertex = TRUE;
				base_vertex_source = "GL_EXT_draw_elements_base_vertex";
			}
			else if (host_gl_has_extension("GL_OES_draw_elements_base_vertex") && halo_glDrawElementsBaseVertexOES)
			{
				halo_glDrawElementsBaseVertex = halo_glDrawElementsBaseVertexOES;
				xgpu_capabilities.base_vertex = TRUE;
				base_vertex_source = "GL_OES_draw_elements_base_vertex";
			}
		}
		xgpu_capabilities.shading_language = major > 3 || (major == 3 && minor >= 1) ? "310 es" : "300 es";
		if (major > 3 || (major == 3 && minor >= 1))
		{
			GLint counters = 0;

			glGetIntegerv(GL_MAX_FRAGMENT_ATOMIC_COUNTERS, &counters);
			xgpu_capabilities.atomic_counters = counters > 0;
		}
		xgpu_capabilities.s3tc = host_gl_has_extension("GL_EXT_texture_compression_s3tc") ||
			(host_gl_has_extension("GL_EXT_texture_compression_dxt1") &&
			host_gl_has_extension("GL_ANGLE_texture_compression_dxt3") &&
			host_gl_has_extension("GL_ANGLE_texture_compression_dxt5"));
		{
			/* Adreno's driver takes DXT textures but drew the maps' speckled
			(dark dots a block apart, on the ground and the walls), where
			the game's own unpacking (xbox_textures.c, as on Mali) does not */
			const char *decode = config_string("display.texture_decode");
			const char *renderer = (const char *)glGetString(GL_RENDERER);

			if (!strcmp(decode, "cpu") ||
				(strcmp(decode, "gpu") && renderer && strstr(renderer, "Adreno")))
				xgpu_capabilities.s3tc = FALSE;
		}
		platform_log("OpenGL ES %d.%d: copy image %d, border clamp %d, anisotropy %d, S3TC %d, sample counting %d, "
			"base vertex %d (%s)",
			(int)major, (int)minor, xgpu_capabilities.copy_image, xgpu_capabilities.border_clamp,
			xgpu_capabilities.anisotropy, xgpu_capabilities.s3tc, xgpu_capabilities.atomic_counters,
			xgpu_capabilities.base_vertex, base_vertex_source);
	}
#else
	/* (OpenGL 4.3: macOS's 4.1 has no debug output, and enabling it is an
	error there; gl_check_errors polls instead) */
	if (config_boolean("debug.gl_debug") && glDebugMessageCallback)
	{
		glEnable(GL_DEBUG_OUTPUT);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glDebugMessageCallback(gl_debug_callback, NULL);
	}
#ifndef HALO_GL_NO_CLIP_CONTROL
	/* (an older driver's path converts the clip space in its shaders
	instead, as macOS's does: nv2a_vsh.c) */
	if (!XGPU_GL_LEGACY)
		glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
#endif
	glEnable(GL_PROGRAM_POINT_SIZE);
#endif
	glGenVertexArrays(1, &device.vertex_array);
	glBindVertexArray(device.vertex_array);
#ifdef HALO_GL_ES
	{
		int ring;

		glGenBuffers(STREAM_BUFFER_RING, device.stream_buffers);
		glGenBuffers(STREAM_BUFFER_RING, device.index_buffers);
		for (ring = 0; ring < STREAM_BUFFER_RING; ring++)
		{
			glBindBuffer(GL_ARRAY_BUFFER, device.stream_buffers[ring]);
			glBufferData(GL_ARRAY_BUFFER, STREAM_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, device.index_buffers[ring]);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, INDEX_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
		}
		device.stream_buffer = device.stream_buffers[0];
		device.index_buffer = device.index_buffers[0];
	}
#endif
#ifndef HALO_GL_ES
#ifdef DESKTOP_BUFFER_RING
	device.buffer_ring_on = config_boolean("display.gl_buffer_ring") && buffer_ring_sync_look_up();
	if (device.buffer_ring_on)
	{
		int ring;

		glGenBuffers(DESKTOP_BUFFER_RING, device.stream_rings);
		glGenBuffers(DESKTOP_BUFFER_RING, device.index_rings);
		for (ring = 0; ring < DESKTOP_BUFFER_RING; ring++)
		{
			glBindBuffer(GL_ARRAY_BUFFER, device.stream_rings[ring]);
			glBufferData(GL_ARRAY_BUFFER, STREAM_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, device.index_rings[ring]);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, INDEX_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
		}
		device.stream_buffer = device.stream_rings[0];
		device.index_buffer = device.index_rings[0];
		platform_log("renderer: stream buffers in a ring of %d (display.gl_buffer_ring)", DESKTOP_BUFFER_RING);
	}
	else
#endif
	{
	glGenBuffers(1, &device.stream_buffer);
	glBindBuffer(GL_ARRAY_BUFFER, device.stream_buffer);
	glBufferData(GL_ARRAY_BUFFER, STREAM_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
	glGenBuffers(1, &device.index_buffer);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, device.index_buffer);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, INDEX_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
	}
#endif
	glGenSamplers(D3DTSS_MAXSTAGES, device.samplers);
	visibility_queries_create();
#ifndef HALO_GL_ES
	/* (OpenGL 4.4: without it, as on macOS, visibility tests read their
	queries, D3DDevice_GetVisibilityTestResult; and off NVIDIA's driver,
	visibility_results_buffered) */
	if (glBufferStorage && visibility_results_buffered())
	{
	glGenBuffers(1, &device.visibility_results_buffer);
	glBindBuffer(GL_QUERY_BUFFER, device.visibility_results_buffer);
	glBufferStorage(GL_QUERY_BUFFER, VISIBILITY_TEST_SLOTS * sizeof(GLuint), NULL,
		GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT);
	device.visibility_results = glMapBufferRange(GL_QUERY_BUFFER, 0, VISIBILITY_TEST_SLOTS * sizeof(GLuint),
		GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT);
	/* (D3DDevice_EndVisibilityTest binds it for each test: left bound, a
	query read with glGetQueryObjectuiv would write into the buffer rather
	than to its pointer argument, and without the buffer mapped the game
	would wait forever for a test's result) */
	glBindBuffer(GL_QUERY_BUFFER, 0);
	/* (the two batches' queries: visibility_copy_batch) */
	if (device.visibility_results)
	{
		glGenQueries(VISIBILITY_TEST_SLOTS, device.visibility_batches[0].queries);
		glGenQueries(VISIBILITY_TEST_SLOTS, device.visibility_batches[1].queries);
	}
	}
	if (!device.visibility_results)
		platform_log("GPU: visibility tests read their queries on the CPU");
	else
		platform_log("GPU: visibility tests copy into a mapped buffer");
	{
		long every = config_integer("debug.gpu_flush_draws");
		const char *renderer = (const char *)glGetString(GL_RENDERER);

		if (every < 0)
			every = renderer && strstr(renderer, "Mesa Intel") && !intel_before_gen12(renderer) ? 3 : 0;
		if (every > 0 && glMemoryBarrier)
		{
			device.flush_every = (unsigned long)every;
			platform_log("GPU: a pipeline flush every %ld draws", every);
		}
		else if (!every && renderer && strstr(renderer, "Mesa Intel") && config_integer("debug.gpu_flush_draws") < 0)
			platform_log("GPU: no pipeline flush: %s is older than the Intel graphics that hung (draw_flush)", renderer);
#ifdef XGPU_GL_LEGACY_AT_RUN_TIME
		else if (every > 0)
			platform_log("GPU: no glMemoryBarrier (OpenGL 4.2) in this context: the pipeline flush every %ld draws is unavailable", every);
#endif
	}
#endif
#ifdef HALO_GL_ES
	if (xgpu_capabilities.atomic_counters)
	{
		int ring;

		glGenBuffers(1, &device.visibility_counters);
		glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, device.visibility_counters);
		glBufferData(GL_ATOMIC_COUNTER_BUFFER, VISIBILITY_TEST_SLOTS * sizeof(GLuint), NULL, GL_DYNAMIC_DRAW);
		glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, 0);
		glGenBuffers(STREAM_BUFFER_RING, device.counter_snapshots);
		for (ring = 0; ring < STREAM_BUFFER_RING; ring++)
		{
			glBindBuffer(GL_COPY_WRITE_BUFFER, device.counter_snapshots[ring]);
			glBufferData(GL_COPY_WRITE_BUFFER, VISIBILITY_TEST_SLOTS * sizeof(GLuint), NULL, GL_STREAM_READ);
		}
		glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
	}
#endif
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		device.attributes[index][3] = 1.0f;
		glVertexAttrib4fv(index, device.attributes[index]);
	}
	memory_watch_initialize();
	debug_settings_read();
#ifdef HALO_CONSOLE_GL_LAYER
	visibility_run.draw_again = (void (*)(GLenum, GLint, GLsizei))gl_function_extra("console_gl_draw_again");
	visibility_run.enabled = visibility_run.draw_again && config_boolean("console.visibility_test_runs");
	platform_log("GPU: visibility test runs %s", visibility_run.enabled ? "on" :
		visibility_run.draw_again ? "off (console.visibility_test_runs)" : "off (the GL layer has none)");
#endif
	{
		GLint renderbuffer_size = 0;

		glGetIntegerv(GL_MAX_SAMPLES, &anti_aliasing_maximum_samples);
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_target_size);
		glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &renderbuffer_size);
		if (renderbuffer_size < maximum_target_size)
			maximum_target_size = renderbuffer_size;
	}
#ifdef HALO_CONSOLE_GLES2
	/* the window's buffers black before anything is shown: they hold what was
	last in that memory, the Steam Link's own screen, in another layout, which
	the television would show in garbled blocks until the first frame */
	{
		int buffer;

		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		for (buffer = 0; buffer < 3; buffer++)
		{
			glClear(GL_COLOR_BUFFER_BIT);
			platform_video_swap();
		}
	}
#endif
	/* the shaders and programs of earlier runs, made now rather than in the
	middle of the frames that first draw with them (xgpu_shader_cache.c) */
#if defined(HALO_SHADER_PREP) && !defined(HALO_GL_ES)
	{
		int gl_parallel_compile_start(void);

		/* (before the warming, which asks for every compile before any result) */
		xgpu_parallel_compile = gl_parallel_compile_start();
		platform_log("GPU: shaders compiled %s", xgpu_parallel_compile ? "in parallel (parallel_shader_compile)" :
			"in turn (no parallel_shader_compile)");
	}
#endif
	xgpu_shader_cache_warm(program_adopt);
	xgpu_gl_state_invalidate();
	device.gl_ready = TRUE;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	{
		void halo2_custom_fragment_install(void);

		halo2_custom_fragment_install();
	}
#endif
	/* display.stats_log's line: the driver's own text for the renderer */
	stats_log_set_renderer((const char *)glGetString(GL_VENDOR), (const char *)glGetString(GL_RENDERER));
#ifndef HALO_CONSOLE_NO_LIGHT_EFFECTS
	{
		/* a renderer in software, or the older drivers' OpenGL 3.3 path: the
		Light effects' "auto" is off there, and low on an older Intel HD
		(port/linux/game/lighting_config.c) */
		extern int xgpu_software_renderer, xgpu_weak_renderer;
		const char *renderer = (const char *)glGetString(GL_RENDERER);

		xgpu_software_renderer = renderer && (strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe") ||
			strstr(renderer, "SwiftShader") || strstr(renderer, "Software") || strstr(renderer, "GDI Generic"));
#ifdef XGPU_GL_LEGACY_AT_RUN_TIME
		if (xgpu_gl_legacy)
			xgpu_software_renderer = 1;
#endif
		xgpu_weak_renderer = renderer && strstr(renderer, "Intel") && strstr(renderer, "HD Graphics") &&
			!strstr(renderer, "Iris");
	}
#endif
	if (anti_aliasing_value < 0)
		anti_aliasing_read();
	else
		anti_aliasing_prepare();
	hdr_read();
}

/* what display.anti_aliasing's value needs of the GL context, once there is
one: multisampling's samples, at most the GPU's, and the passes' programs,
built as the value is chosen rather than in the middle of a frame (SMAA's
are large) */
static void anti_aliasing_prepare(void)
{
	int mode;

#ifdef HALO_BGFX
	/* (bgfx's passes, d3d8_bgfx.inl; its multisampling is its targets',
	bg_screen_samples) */
	if (bg_active())
	{
		mode = anti_aliasing_value < 0 ? _anti_aliasing_off : anti_aliasing_values[anti_aliasing_value].mode;
		if ((mode == _anti_aliasing_fxaa || mode == _anti_aliasing_smaa) &&
			!bg_anti_alias_prepare(mode == _anti_aliasing_smaa))
			platform_log("anti-aliasing: its programs do not build, so the 3D view is not antialiased");
		return;
	}
#endif
	if (!device.gl_ready || anti_aliasing_value < 0)
		return;
	mode = anti_aliasing_values[anti_aliasing_value].mode;
	anti_aliasing_samples = anti_aliasing_values[anti_aliasing_value].samples;
	if (anti_aliasing_samples > anti_aliasing_maximum_samples)
	{
		platform_log("anti-aliasing: the GPU has at most %d samples a pixel", (int)anti_aliasing_maximum_samples);
		anti_aliasing_samples = anti_aliasing_maximum_samples < 2 ? 0 : anti_aliasing_maximum_samples;
	}
	if ((mode == _anti_aliasing_fxaa || mode == _anti_aliasing_smaa) && !xgpu_post_prepare(mode == _anti_aliasing_smaa))
		platform_log("anti-aliasing: its programs do not build, so the 3D view is not antialiased");
	xgpu_gl_state_invalidate();
}

Direct3D *WINAPI Direct3DCreate8(UINT sdk_version)
{
	(void)sdk_version;
	return (Direct3D *)1;
}

void WINAPI Direct3D_SetPushBufferSize(DWORD push_buffer_size, DWORD segment_count)
{
	(void)push_buffer_size;
	(void)segment_count;
}

/* each vertex constant register's serial is the value constants_serial took
when the register last changed; a program's registers are current up to
the serial it recorded when it last uploaded them. The serials are 64-bit:
the count rises with every register a draw changes (a skinned model changes
up to 132), and 32 bits wrapped within minutes at a high frame rate, after
which every program's next draw found none of its registers changed and
drew with what it last uploaded (another object's node matrices: vertices
flung across the screen for a frame). */
static unsigned long long constant_serials[XGPU_VERTEX_CONSTANT_COUNT];
static unsigned long long constants_serial;
/* the register each of the latest serials changed, so a program that is
only a little behind finds its changed registers without a full scan */
#define CONSTANT_LOG_SIZE 1024
static unsigned char constant_log[CONSTANT_LOG_SIZE];
/* the registers changed since the last upload (to any program): the
smallest and largest, and the serial that upload was current to. A program
current to that serial needs them, and nothing in the log. The serial is
64-bit as the others are (cut to 32, it matched a program left at an old
serial, which then took only the checkpoint's registers). */
static unsigned long long constants_checkpoint_serial;
static unsigned long constants_checkpoint_first = XGPU_VERTEX_CONSTANT_COUNT, constants_checkpoint_last;

/* A constant's component that is not a number is drawn as 0: a GPU draws
one as anything it likes (black, white, blocks), and the NV2A made none from
what the game sends. An infinite one is kept: the shaders' clamps take it to
the end of the range, as the NV2A did. Said in the log once in a thousand,
with the register (c[-96] is c[0] here). By its bits, as valid_real does */
#define CONSTANT_EXPONENT 0x7f800000u
#define CONSTANT_NOT_A_NUMBER(word) (((word) & 0x7fffffffu) > CONSTANT_EXPONENT)

static void constant_finite(float value[4], const unsigned int words[4], unsigned long reg)
{
	static unsigned long made;
	int component;

	for (component = 0; component < 4; component++)
	{
		if (!CONSTANT_NOT_A_NUMBER(words[component]))
			continue;
		if (made++ % 1000 == 0)
			platform_log("GPU: vertex constant %ld.%c was not a number (%08lx), drawn as 0 (%lu so far)",
				(long)reg - XGPU_VERTEX_CONSTANT_BIAS, "xyzw"[component], (unsigned long)words[component], made);
		value[component] = 0.0f;
	}
}

static void constants_store(unsigned long first, const void *data, unsigned long count)
{
	const float (*values)[4] = data;
	unsigned long index;

	for (index = 0; index < count; index++)
	{
		const float *value = values[index];
		float fixed[4];
		unsigned int words[4];

		/* (the source's words tested as they are, with one check of all
		four exponents: a copy only for a constant with a bad value, so a
		console's in-order CPU doesn't store floats and load them back) */
		memcpy(words, values[index], sizeof(words));
		if (((words[0] & CONSTANT_EXPONENT) == CONSTANT_EXPONENT) | ((words[1] & CONSTANT_EXPONENT) == CONSTANT_EXPONENT) |
			((words[2] & CONSTANT_EXPONENT) == CONSTANT_EXPONENT) | ((words[3] & CONSTANT_EXPONENT) == CONSTANT_EXPONENT))
		{
			memcpy(fixed, values[index], sizeof(fixed));
			constant_finite(fixed, words, first + index);
			value = fixed;
		}
		if (memcmp(device.constants[first + index], value, sizeof(device.constants[0])))
		{
			memcpy(device.constants[first + index], value, sizeof(device.constants[0]));
			constant_serials[first + index] = ++constants_serial;
			constant_log[constants_serial % CONSTANT_LOG_SIZE] = (unsigned char)(first + index);
			if (constants_checkpoint_first > first + index)
				constants_checkpoint_first = first + index;
			if (constants_checkpoint_last < first + index)
				constants_checkpoint_last = first + index;
		}
	}
}

static void viewport_update_constants(void)
{
	/* Direct3D's reserved constants c[-38] and c[-37] map clip space to
	the screen; zscale is the depth buffer's range */
	float zscale = 16777215.0f;
	unsigned long width, height;
	BOOL depth;

	if (device.depth_stencil)
	{
		struct xgpu_texture_description description;

		xgpu_texture_describe(device.depth_stencil->Format, device.depth_stencil->Size, &description);
		if (description.format == D3DFMT_D16 || description.format == D3DFMT_LIN_D16 ||
			description.format == D3DFMT_F16 || description.format == D3DFMT_LIN_F16)
		{
			zscale = 65535.0f;
		}
	}
	(void)width; (void)height; (void)depth;
	device.viewport_scale[0] = device.viewport.Width * 0.5f;
	device.viewport_scale[1] = -(float)device.viewport.Height * 0.5f;
	device.viewport_scale[2] = zscale * (device.viewport.MaxZ - device.viewport.MinZ);
	device.viewport_scale[3] = 0.0f;
	device.viewport_offset[0] = device.viewport.X + device.viewport.Width * 0.5f;
	device.viewport_offset[1] = device.viewport.Y + device.viewport.Height * 0.5f;
	device.viewport_offset[2] = zscale * device.viewport.MinZ;
	device.viewport_offset[3] = 0.0f;
	if (!(device.shader_constant_mode & D3DSCM_NORESERVEDCONSTANTS))
	{
		constants_store(XGPU_VERTEX_CONSTANT_BIAS - 38, device.viewport_scale, 1);
		constants_store(XGPU_VERTEX_CONSTANT_BIAS - 37, device.viewport_offset, 1);
	}
}

HRESULT WINAPI Direct3D_CreateDevice(UINT adapter, D3DDEVTYPE device_type, void *unused, DWORD behavior_flags,
	D3DPRESENT_PARAMETERS *presentation_parameters, D3DDevice **returned_device)
{
	unsigned long width, height;
	int index;

	(void)adapter;
	(void)device_type;
	(void)unused;
	(void)behavior_flags;
	if (!device.created)
	{
		memset(&device, 0, sizeof(device));
		if (presentation_parameters)
			device.presentation = *presentation_parameters;
		width = device.presentation.BackBufferWidth ? device.presentation.BackBufferWidth : 640;
		height = device.presentation.BackBufferHeight ? device.presentation.BackBufferHeight : 480;
#if defined(HALO_GL_ES) && !defined(HALO_IOS)
		d3d8_surface_initialize(&device.back_buffer, D3DFMT_LIN_A8R8G8B8, width, height);
		d3d8_surface_initialize(&device.depth_buffer, D3DFMT_LIN_D24S8, width, height);
#else
		/* room for the widest screen, which F11 can switch to (the screen's
		width, above), or iOS's window can take */
		d3d8_surface_initialize(&device.back_buffer, D3DFMT_LIN_A8R8G8B8, SCREEN_MAXIMUM_WIDTH, height);
		d3d8_surface_initialize(&device.depth_buffer, D3DFMT_LIN_D24S8, SCREEN_MAXIMUM_WIDTH, height);
		d3d8_surface_resize(&device.back_buffer, D3DFMT_LIN_A8R8G8B8, width, height);
		d3d8_surface_resize(&device.depth_buffer, D3DFMT_LIN_D24S8, width, height);
#endif
		device.render_target = &device.back_buffer;
		device.depth_stencil = &device.depth_buffer;
		for (index = 0; index < D3DTS_MAX; index++)
		{
			device.transforms[index]._11 = 1.0f;
			device.transforms[index]._22 = 1.0f;
			device.transforms[index]._33 = 1.0f;
			device.transforms[index]._44 = 1.0f;
		}
		device.viewport.Width = width;
		device.viewport.Height = height;
		device.viewport.MaxZ = 1.0f;
		device.next_vertex_shader_id = 1;
		D3D__RenderState[D3DRS_ZENABLE] = TRUE;
		D3D__RenderState[D3DRS_ZWRITEENABLE] = TRUE;
		D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
		D3D__RenderState[D3DRS_COLORWRITEENABLE] = D3DCOLORWRITEENABLE_ALL;
		D3D__RenderState[D3DRS_SRCBLEND] = D3DBLEND_ONE;
		D3D__RenderState[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
		D3D__RenderState[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
		D3D__RenderState[D3DRS_CULLMODE] = D3DCULL_CCW;
		D3D__RenderState[D3DRS_FRONTFACE] = D3DFRONT_CW;
		D3D__RenderState[D3DRS_FILLMODE] = D3DFILL_SOLID;
		D3D__RenderState[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
		D3D__RenderState[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
		D3D__RenderState[D3DRS_STENCILMASK] = 0xff;
		D3D__RenderState[D3DRS_STENCILWRITEMASK] = 0xff;
		D3D__RenderState[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
		D3D__RenderState[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
		D3D__RenderState[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
		for (index = 0; index < D3DTSS_MAXSTAGES; index++)
		{
			D3D__TextureState[index][D3DTSS_ADDRESSU] = D3DTADDRESS_WRAP;
			D3D__TextureState[index][D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
			D3D__TextureState[index][D3DTSS_ADDRESSW] = D3DTADDRESS_WRAP;
			D3D__TextureState[index][D3DTSS_MAGFILTER] = D3DTEXF_POINT;
			D3D__TextureState[index][D3DTSS_MINFILTER] = D3DTEXF_POINT;
			D3D__TextureState[index][D3DTSS_MAXANISOTROPY] = 1;
		}
		viewport_update_constants();

#ifdef HALO_BGFX
		/* (HALO_BGFX_SHADER_CHECK: bgfx's shaders compiled for each of its
		backends, and the game stops, before any window: CI's check) */
		bg_shader_check_if_asked();
#endif
		/* (the dedicated server and a probe draw nothing: port/linux/host) */
		if (!config_boolean("debug.null_renderer") &&
#ifdef HALO_GAME_BROWSER
			!browser_headless() &&
#endif
			platform_video_initialize(width, height))
#if defined(HALO_BGFX) || defined(HALO_VULKAN)
		{
			/* (OpenGL, or OpenGL ES, when bgfx or Android's Vulkan renderer
			does not start: a window of its own. Android has both, chosen
			apart, game issue #1800) */
#ifdef HALO_BGFX
			if (xgpu_bgfx)
			{
				if (!bg_initialize() && platform_video_reopen_for_gl())
					gl_initialize();
			}
			else
#endif
#ifdef HALO_VULKAN
			if (xgpu_vulkan)
			{
				if (!vk_initialize() && platform_video_reopen_for_gl())
					gl_initialize();
			}
			else
#endif
				gl_initialize();
		}
#elif defined(HALO_CONSOLE_NATIVE_RENDERER)
		{
			/* (the OpenGL path when the console's renderer is not chosen or
			does not start) */
			if (!console_native_renderer_chosen() || !cr_initialize())
				gl_initialize();
		}
#else
			gl_initialize();
#endif
		else
			platform_log("Direct3D: running without a window (nothing is displayed)");
		/* the renderer that draws, in a line of its own for crash reports
		and people reading debug.txt (crash_report.c): gl, bgfx-metal,
		bgfx-vulkan, native or none */
		{
			const char *renderer = device.gl_ready ? "gl" : "none";

#ifdef HALO_BGFX
			if (xgpu_bgfx)
				renderer = bg_renderer_name();
#endif
#ifdef HALO_VULKAN
			if (vk_active())
				renderer = vk_renderer_name();
#endif
#if defined(HALO_CONSOLE_NATIVE_RENDERER) && !defined(HALO_BGFX) && !defined(HALO_VULKAN)
			if (cr_active())
				renderer = "native";
#endif
			platform_log("renderer=%s", renderer);
		}
		device.created = TRUE;
	}
	*returned_device = device_pointer();
	return S_OK;
}

/* ---------- the menus' pointer */

/* the view the menus' points are mapped through (ui_point.c); FALSE if
there is no back buffer or window yet */
static BOOL ui_point_view_get(struct ui_point_view *view)
{
	struct render_target_entry *back_buffer;

	/* (the present area only iOS has: 0 elsewhere, the whole window; left
	unset, a click landed wherever the stack's leftovers put it) */
	memset(view, 0, sizeof(*view));
#ifdef HALO_BGFX
	/* (bgfx's back buffer is its own: OpenGL has none while it draws) */
	if (bg_active())
	{
		if (!bg_back_buffer_size(&view->target_width, &view->target_height, &view->gl_width, &view->gl_height))
			return FALSE;
		platform_video_window_size(&view->window_width, &view->window_height);
		platform_video_drawable_size(&view->pixel_width, &view->pixel_height);
		view->screen_width = halo_screen_width();
		return TRUE;
	}
#endif
#ifdef HALO_VULKAN
	/* (the Vulkan backend's back buffer is its own: OpenGL ES has none while it draws) */
	if (vk_active())
	{
		if (!vk_back_buffer_size(&view->target_width, &view->target_height, &view->gl_width, &view->gl_height))
			return FALSE;
		platform_video_window_size(&view->window_width, &view->window_height);
		platform_video_drawable_size(&view->pixel_width, &view->pixel_height);
		view->screen_width = halo_screen_width();
		return TRUE;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		if (!cr_back_buffer_size(&view->target_width, &view->target_height, &view->gl_width, &view->gl_height))
			return FALSE;
		platform_video_window_size(&view->window_width, &view->window_height);
		platform_video_drawable_size(&view->pixel_width, &view->pixel_height);
		view->screen_width = halo_screen_width();
		return TRUE;
	}
#endif
	if (!(back_buffer = render_target_get(&device.back_buffer)))
		return FALSE;
	platform_video_window_size(&view->window_width, &view->window_height);
	platform_video_drawable_size(&view->pixel_width, &view->pixel_height);
#ifdef HALO_IOS
	platform_video_present_area(&view->area_left, &view->area_top, &view->area_width, &view->area_height);
#endif
	view->target_width = (int)back_buffer->target.width;
	view->target_height = (int)back_buffer->target.height;
	view->gl_width = (int)back_buffer->target.gl_width;
	view->gl_height = (int)back_buffer->target.gl_height;
	view->screen_width = halo_screen_width();
	return TRUE;
}

/* a point in the window, as SDL reports it, in the menus' coordinates; x
and y are -1 if there is no back buffer or window yet */
static void ui_point_from_window_now(float window_x, float window_y, short *x, short *y)
{
	struct ui_point_view view;

	*x = *y = -1;
	if (ui_point_view_get(&view))
		ui_point_from_window(&view, window_x, window_y, x, y);
}

/* where in the window a point of the menus is, for debug.test_input's
clicks; FALSE if there is no back buffer or window yet */
BOOL halo_ui_point_to_window(short x, short y, float *window_x, float *window_y)
{
	struct ui_point_view view;

	return ui_point_view_get(&view) && ui_point_to_window(&view, x, y, window_x, window_y);
}

int halo_ui_pointer_update(int menus_active, struct halo_ui_pointer *pointer)
{
	struct platform_ui_pointer state;

	/* (a platform's read that predates a field leaves it 0) */
	memset(&state, 0, sizeof(state));
	platform_menus_set_active(menus_active != 0);
#ifdef HALO_STEAM_DECK
	/* (the menus' frame cap, tuning.menu_fps: sdl_platform.c) */
	platform_menus_drawn(menus_active != 0);
#endif
	platform_ui_pointer_set_active(menus_active != 0);
#if defined(HALO_BGFX) && defined(HALO_VULKAN)
	if (!menus_active || !(device.gl_ready || bg_active() || vk_active()) || !platform_ui_pointer_read(&state))
#elif defined(HALO_BGFX)
	if (!menus_active || !(device.gl_ready || bg_active()) || !platform_ui_pointer_read(&state))
#elif defined(HALO_VULKAN)
	if (!menus_active || !(device.gl_ready || vk_active()) || !platform_ui_pointer_read(&state))
#elif defined(HALO_CONSOLE_NATIVE_RENDERER)
	if (!menus_active || !(device.gl_ready || cr_active()) || !platform_ui_pointer_read(&state))
#else
	if (!menus_active || !device.gl_ready || !platform_ui_pointer_read(&state))
#endif
		return 0;
	memset(pointer, 0, sizeof(*pointer));
	ui_point_from_window_now(state.x, state.y, &pointer->x, &pointer->y);
	ui_point_from_window_now(state.click_x, state.click_y, &pointer->click_x, &pointer->click_y);
	pointer->moved = state.moved != FALSE;
	pointer->left_clicks = (unsigned char)(state.left_clicks < 255 ? state.left_clicks : 255);
	pointer->right_clicks = (unsigned char)(state.right_clicks < 255 ? state.right_clicks : 255);
	pointer->wheel_steps = (signed char)(state.wheel_steps < -8 ? -8 : state.wheel_steps > 8 ? 8 : state.wheel_steps);
	pointer->touch = state.touch != FALSE;
	pointer->left_down = state.left_down != FALSE;
	pointer->downs = (unsigned char)(state.downs < 255 ? state.downs : 255);
	ui_point_from_window_now(state.down_x, state.down_y, &pointer->down_x, &pointer->down_y);
	return 1;
}

const char *xgpu_renderer_word(void)
{
#ifdef HALO_BGFX
	if (bg_active())
	{
		const char *backend = bg_backend_folder();

		return !strcmp(backend, "gl") ? "bgfx-gl" : backend;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
		return "native-vulkan";
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
		return "native";
#endif
	return "opengl";
}

/* takes up the display's shape and resolution, or the window's, if they
have changed; between frames, since the game's layout and the targets must
agree for a whole frame. Returns the width the game draws. */
long halo_screen_commit(void)
{
	long width;
	float scale[2];

	/* (the settings a title needs different on this renderer, for the
	session: title_overrides.c's table, read below as the player's are) */
	title_overrides_update(xgpu_renderer_word());
	/* (display.anti_aliasing, as Settings or config.toml has it now:
	supersampling changes the scale below) */
	anti_aliasing_read();
	/* display.hdr, and how bright the display goes (an HDR display's
	headroom, with display.hdr_output) */
	hdr_read();
	/* display.shadow_resolution, if it has changed: the maps' entries at
	the old scale are freed (render_targets_evict), new ones made at the new */
	if (shadow_scale && shadow_scale_read_at != config_changes())
	{
		long shadow = shadow_scale_choose();

		shadow_scale_read_at = config_changes();
		if (shadow != shadow_scale)
		{
			platform_log("shadow maps: %ldx%ld", SHADOW_MAP_SIZE * shadow, SHADOW_MAP_SIZE * shadow);
			shadow_scale = shadow;
			memset(recent_render_targets, 0, sizeof(recent_render_targets));
			render_targets_evict();
		}
	}
	if (!screen_width)
		return halo_screen_width();
	screen_mode_choose(&width, scale);
	if (width != screen_width || scale[0] != screen_scale[0] || scale[1] != screen_scale[1])
	{
		platform_log("screen: %ldx%d drawn at %.0fx%.0f", width, SCREEN_HEIGHT,
			width * scale[0], SCREEN_HEIGHT * scale[1]);
		screen_width = width;
		screen_scale[0] = scale[0];
		screen_scale[1] = scale[1];
#if !defined(HALO_GL_ES) || defined(HALO_IOS)
		if (device.created)
		{
			device.presentation.BackBufferWidth = (UINT)width;
			d3d8_surface_resize(&device.back_buffer, D3DFMT_LIN_A8R8G8B8, (unsigned long)width, SCREEN_HEIGHT);
			d3d8_surface_resize(&device.depth_buffer, D3DFMT_LIN_D24S8, (unsigned long)width, SCREEN_HEIGHT);
		}
#endif
		/* (the entries of the old size and scale, which nothing finds now) */
		render_targets_evict();
	}
	return screen_width;
}

ULONG WINAPI D3DDevice_Release(void)
{
	return 1;
}

void WINAPI D3DDevice_GetDeviceCaps(D3DCAPS8 *caps)
{
	memset(caps, 0, sizeof(*caps));
	caps->DeviceType = D3DDEVTYPE_HAL;
	caps->MaxTextureWidth = 4096;
	caps->MaxTextureHeight = 4096;
	caps->MaxVolumeExtent = 512;
	caps->MaxTextureRepeat = 8192;
	caps->MaxTextureAspectRatio = 4096;
	caps->MaxAnisotropy = 4;
	caps->MaxTextureBlendStages = 4;
	caps->MaxSimultaneousTextures = 4;
	caps->MaxActiveLights = 8;
	caps->MaxVertexBlendMatrices = 4;
	caps->MaxPointSize = 64.0f;
	caps->MaxPrimitiveCount = 0xfffff;
	caps->MaxVertexIndex = 0xffff;
	caps->MaxStreams = 16;
	caps->MaxStreamStride = 255;
	caps->VertexShaderVersion = D3DVS_VERSION(1, 1);
	caps->MaxVertexShaderConst = 192;
	caps->PixelShaderVersion = D3DPS_VERSION(1, 1);
	caps->MaxPixelShaderValue = 1.0f;
}

void WINAPI D3DDevice_GetBackBuffer(INT back_buffer, D3DBACKBUFFER_TYPE type, D3DSurface **result)
{
	(void)back_buffer;
	(void)type;
	/* like Direct3D, the caller gets a reference it must release */
	device.back_buffer.Common++;
	*result = &device.back_buffer;
}

HRESULT WINAPI D3DDevice_GetDepthStencilSurface(D3DSurface **result)
{
	*result = device.depth_stencil;
	if (!*result)
		return D3DERR_NOTFOUND;
	(*result)->Common++;
	return S_OK;
}

#ifdef HALO_CONSOLE_NO_GPU_TRACE
/* (the trace of a frame's draws, debug.gpu_trace_frame: a developer's tool,
left out of a console's build without them) */
#define trace_frame() FALSE
#define trace_draw(kind, type, count, first_vertex) ((void)0)
#define draw_list_skip(reason) ((void)0)
#else
static BOOL trace_frame(void);
/* why the renderer left out the draw in hand, for the draw list (the
tracing section below; NULL: drawn): each renderer notes it where it drops
a draw */
static const char *draw_list_skipped;
#define draw_list_skip(reason) ((void)(draw_list_skipped = (reason)))
#endif

void WINAPI D3DDevice_SetRenderTarget(D3DSurface *render_target, D3DSurface *depth_stencil)
{
	if (trace_frame())
		platform_log("set render target %08lx depth %08lx", render_target ? (unsigned long)render_target->Data : 0,
			depth_stencil ? (unsigned long)depth_stencil->Data : 0);
	stats.target_changes++;
	if (render_target)
		device.render_target = render_target;
	device.depth_stencil = depth_stencil;
	/* like Direct3D, reset the viewport to the whole new target */
	if (device.render_target)
	{
		unsigned long width, height;
		BOOL depth;

		surface_dimensions(device.render_target, &width, &height, &depth);
		device.viewport.X = 0;
		device.viewport.Y = 0;
		device.viewport.Width = width;
		device.viewport.Height = height;
		device.viewport.MinZ = 0.0f;
		device.viewport.MaxZ = 1.0f;
	}
	viewport_update_constants();
}

void WINAPI D3DDevice_SetViewport(CONST D3DVIEWPORT8 *viewport)
{
	device.viewport = *viewport;
	viewport_update_constants();
}

void WINAPI D3DDevice_SetTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX *matrix)
{
	if ((unsigned long)state < D3DTS_MAX)
		device.transforms[state] = *matrix;
}

void WINAPI D3DDevice_GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX *matrix)
{
	if ((unsigned long)state < D3DTS_MAX)
		*matrix = device.transforms[state];
}

void WINAPI D3DDevice_SetFlickerFilter(DWORD filter) { (void)filter; }
void WINAPI D3DDevice_SetSoftDisplayFilter(BOOL enable) { (void)enable; }

void WINAPI D3DDevice_SetShaderConstantMode(D3DSHADERCONSTANTMODE mode)
{
	device.shader_constant_mode = mode;
	viewport_update_constants();
}

/* ---------- GPU synchronisation: GL keeps its own ordering */

BOOL WINAPI D3DDevice_IsBusy(void)
{
	return FALSE;
}

void WINAPI D3DDevice_KickPushBuffer(void)
{
	if (device.gl_ready)
		glFlush();
}

void WINAPI D3DDevice_InsertCallback(D3DCALLBACKTYPE type, D3DCALLBACK callback, DWORD context)
{
	(void)type;
	/* the "GPU" reaches the callback immediately */
	if (callback)
		callback(context);
}

/* ---------- visibility (occlusion) tests */

void WINAPI D3DDevice_BeginVisibilityTest(void)
{
#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_visibility_begin();
		return;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		vk_visibility_begin();
		return;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		cr_visibility_begin();
		return;
	}
#endif
	if (!device.gl_ready || device.visibility_test_active)
		return;
	/* the query object is chosen when the test ends; use a scratch one */
	device.visibility_test_active = TRUE;
#ifdef HALO_GL_ES
	if (xgpu_capabilities.atomic_counters)
	{
		const GLuint zero = 0;

		device.counter_next = (device.counter_next + 1) % VISIBILITY_TEST_SLOTS;
		device.counter_active = device.counter_next;
		/* (zeroed in the command stream, before this test's draws and after
		the slot's last ones: not through host_gl_buffer_write's
		unsynchronized mapping, whose write the CPU makes at once, which
		some drivers (#2472) lose under the counts their GPU still holds) */
		glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, device.visibility_counters);
		glBufferSubData(GL_ATOMIC_COUNTER_BUFFER, (GLintptr)(device.counter_active * sizeof(GLuint)), sizeof(zero),
			&zero);
		glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, 0);
		return;
	}
#else
	if (device.visibility_results)
	{
		unsigned long count = device.visibility_batches[device.visibility_batch].count;

		/* the batch's next query, or (with the batch full) a scratch one
		whose count is dropped */
		device.active_query = count < VISIBILITY_TEST_SLOTS ?
			device.visibility_batches[device.visibility_batch].queries[count] : device.queries[VISIBILITY_TEST_SLOTS];
		glBeginQuery(VISIBILITY_QUERY, device.active_query);
		return;
	}
#endif
	glBeginQuery(VISIBILITY_QUERY, device.queries[VISIBILITY_TEST_SLOTS]);
}

/* the next test's number: never 0, one more each test (modulo 2^32). The
count comes back frames later, and the slot may have been tested for
something else since: the number says which test a count is of
(D3DDevice_GetVisibilityTestResult's time stamp) */
static unsigned long visibility_next_number(void)
{
	unsigned long number = (device.visibility_test_number + 1) & 0xffffffffUL;

	return number ? number : 1;
}

unsigned long d3d8_visibility_test_number(void)
{
	return device.visibility_test_number;
}

HRESULT WINAPI D3DDevice_EndVisibilityTest(DWORD index)
{
	GLuint scratch;
	unsigned long number = visibility_next_number();

#ifdef HALO_BGFX
	if (bg_active())
	{
		if (bg_visibility_end(index, number))
			device.visibility_test_number = number;
		return S_OK;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		if (vk_visibility_end(index, number))
			device.visibility_test_number = number;
		return S_OK;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		if (cr_visibility_end(index, number))
			device.visibility_test_number = number;
		return S_OK;
	}
#endif
	if (!device.gl_ready || !device.visibility_test_active)
		return S_OK;
	device.visibility_test_active = FALSE;
	index %= VISIBILITY_TEST_SLOTS;
	device.visibility_test_number = number;
#ifdef HALO_GL_ES
	if (xgpu_capabilities.atomic_counters)
	{
		unsigned long *count = &device.ring_test_count[device.buffer_ring];

		/* (a slot tested twice in a frame is listed twice: the later
		counter, resolved after, wins). The counter counts the target's
		pixels, once each however many samples it has: in the game's pixels
		when it is resolved (visibility_unscaled), as display.resolution_limit
		draws more of them */
		device.query_area[index] = target_scale[0] * target_scale[1];
		if (*count < VISIBILITY_TEST_SLOTS)
		{
			device.ring_tests[device.buffer_ring][*count][0] = (unsigned short)index;
			device.ring_tests[device.buffer_ring][*count][1] = (unsigned short)device.counter_active;
			device.ring_test_numbers[device.buffer_ring][*count] = number;
			(*count)++;
		}
		device.query_pending[index] = TRUE;
		return S_OK;
	}
#endif
	glEndQuery(VISIBILITY_QUERY);
	/* the target's samples to a game pixel (its pixels, by its samples a
	pixel with multisampling): the result is a count of the game's pixels
	(visibility_unscaled), which the game divides by its own test's area
	(lens flares, rasterizer_lights.c), a split-screen window's or the
	screen's alike */
	device.query_area[index] = target_scale[0] * target_scale[1] * (float)target_samples;
#ifndef HALO_GL_ES
	if (device.visibility_results)
	{
		/* the GPU copies the count into the slot at the next frame's end
		(visibility_copy_batch) */
		unsigned long *count = &device.visibility_batches[device.visibility_batch].count;

		if (*count < VISIBILITY_TEST_SLOTS)
		{
			device.visibility_batches[device.visibility_batch].numbers[*count] = number;
			device.visibility_batches[device.visibility_batch].slots[(*count)++] = (unsigned short)index;
			device.query_pending[index] = TRUE;
		}
		return S_OK;
	}
#endif
	/* swap the scratch query into the requested slot */
	scratch = device.queries[VISIBILITY_TEST_SLOTS];
	device.queries[VISIBILITY_TEST_SLOTS] = device.queries[index];
	device.queries[index] = scratch;
	device.query_pending[index] = TRUE;
	device.visibility_unread[index] = TRUE;
	device.visibility_pending_number[index] = number;
	return S_OK;
}

/* a count of pixels in the game's pixels */
static GLuint visibility_unscaled(GLuint samples, DWORD index)
{
	float area = device.query_area[index];

	return area > 1.0f ? (GLuint)(samples / area + 0.5f) : samples;
}

HRESULT WINAPI D3DDevice_GetVisibilityTestResult(DWORD index, UINT *result, ULONGLONG *time_stamp)
{
	GLuint available = 0, samples = 0;

	if (time_stamp)
		*time_stamp = 0;
#ifdef HALO_BGFX
	if (bg_active())
	{
		unsigned long number = 0;
		UINT count = bg_visibility_result(index, &number);

		if (result)
			*result = count;
		if (time_stamp)
			*time_stamp = number;
		return S_OK;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		unsigned long number = 0;
		UINT count = vk_visibility_result(index, &number);

		if (result)
			*result = count;
		if (time_stamp)
			*time_stamp = number;
		return S_OK;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		unsigned long number = 0;
		UINT count = cr_visibility_result(index, &number);

		if (result)
			*result = count;
		if (time_stamp)
			*time_stamp = number;
		return S_OK;
	}
#endif
	index %= VISIBILITY_TEST_SLOTS;
	if (!device.gl_ready || !device.query_pending[index])
	{
		if (result)
			*result = 0;
		return S_OK;
	}
#ifdef HALO_GL_ES
	if (xgpu_capabilities.atomic_counters)
	{
		/* the latest count the GPU has finished (counter_snapshots) */
		if (result)
			*result = device.visibility_latest[index];
		if (time_stamp)
			*time_stamp = device.visibility_known_number[index];
		return S_OK;
	}
#endif
#ifndef HALO_GL_ES
	if (device.visibility_results)
	{
		/* the latest count the GPU has written: from this test, or while
		the GPU is still behind, from the slot's earlier ones. The number is
		of the latest copy known to be done (visibility_copies_retire), so
		the count is of that test or a later one */
		if (result)
			*result = visibility_unscaled(device.visibility_results[index], index);
		if (time_stamp)
			*time_stamp = device.visibility_known_number[index];
		return S_OK;
	}
#endif
	/* the latest count known: from this test, or while the GPU is still
	behind, from the slot's earlier ones */
	if (device.visibility_unread[index])
	{
		glGetQueryObjectuiv(device.queries[index], GL_QUERY_RESULT_AVAILABLE, &available);
		if (available)
		{
			glGetQueryObjectuiv(device.queries[index], GL_QUERY_RESULT, &samples);
#ifdef HALO_GL_ES
			/* ES only says whether any sample passed. The game divides the
			count by the test's area (lens flare brightness,
			rasterizer_lights.c): report more than any test covers, well
			below what would overflow there. */
			if (samples)
				samples = VISIBILITY_ALL_SAMPLES;
#else
			samples = visibility_unscaled(samples, index);
#endif
			device.visibility_known[index] = samples;
			device.visibility_known_number[index] = device.visibility_pending_number[index];
			device.visibility_unread[index] = FALSE;
		}
	}
	if (result)
		*result = device.visibility_known[index];
	if (time_stamp)
		*time_stamp = device.visibility_known_number[index];
	return S_OK;
}

/* ---------- render and texture stage state */

void D3DFASTCALL D3DDevice_SetRenderState_Simple(DWORD method, DWORD value)
{
	/* callers also store the value in D3D__RenderState themselves */
	(void)method;
	(void)value;
}

void D3DFASTCALL D3DDevice_SetRenderState_Deferred(D3DRENDERSTATETYPE state, DWORD value)
{
	if ((unsigned long)state < D3DRS_MAX)
		D3D__RenderState[state] = value;
}

void WINAPI D3DDevice_SetRenderState_ZBias(DWORD value);

void WINAPI D3DDevice_SetRenderStateNotInline(D3DRENDERSTATETYPE state, DWORD value)
{
	if (state == D3DRS_ZBIAS)
		D3DDevice_SetRenderState_ZBias(value);
	else if ((unsigned long)state < D3DRS_MAX)
		D3D__RenderState[state] = value;
}

/* As the Xbox's D3D8 does it: a z bias is a polygon offset of -bias depth
units plus -bias/4 times the polygon's depth slope, enabled for every fill
mode. Without the slope term, decals (biased by 8) fight with the surface
under them wherever it is seen at an angle. */
void WINAPI D3DDevice_SetRenderState_ZBias(DWORD value)
{
	float offset = -(float)value;
	float slope = offset * 0.25f;
	DWORD enable = value != 0;

	memcpy(&D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE], &slope, sizeof(slope));
	memcpy(&D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET], &offset, sizeof(offset));
	D3D__RenderState[D3DRS_POINTOFFSETENABLE] = enable;
	D3D__RenderState[D3DRS_WIREFRAMEOFFSETENABLE] = enable;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = enable;
	D3D__RenderState[D3DRS_ZBIAS] = value;
}

#define COMPLEX_RENDER_STATE(name, state) \
	void WINAPI D3DDevice_SetRenderState_##name(DWORD value) { D3D__RenderState[state] = value; }

COMPLEX_RENDER_STATE(PSTextureModes, D3DRS_PSTEXTUREMODES)
COMPLEX_RENDER_STATE(VertexBlend, D3DRS_VERTEXBLEND)
COMPLEX_RENDER_STATE(FogColor, D3DRS_FOGCOLOR)
COMPLEX_RENDER_STATE(FillMode, D3DRS_FILLMODE)
COMPLEX_RENDER_STATE(BackFillMode, D3DRS_BACKFILLMODE)
COMPLEX_RENDER_STATE(TwoSidedLighting, D3DRS_TWOSIDEDLIGHTING)
COMPLEX_RENDER_STATE(NormalizeNormals, D3DRS_NORMALIZENORMALS)
COMPLEX_RENDER_STATE(ZEnable, D3DRS_ZENABLE)
COMPLEX_RENDER_STATE(StencilEnable, D3DRS_STENCILENABLE)
COMPLEX_RENDER_STATE(StencilFail, D3DRS_STENCILFAIL)
COMPLEX_RENDER_STATE(FrontFace, D3DRS_FRONTFACE)
COMPLEX_RENDER_STATE(CullMode, D3DRS_CULLMODE)
COMPLEX_RENDER_STATE(TextureFactor, D3DRS_TEXTUREFACTOR)
COMPLEX_RENDER_STATE(LogicOp, D3DRS_LOGICOP)
COMPLEX_RENDER_STATE(EdgeAntiAlias, D3DRS_EDGEANTIALIAS)
COMPLEX_RENDER_STATE(MultiSampleAntiAlias, D3DRS_MULTISAMPLEANTIALIAS)
COMPLEX_RENDER_STATE(MultiSampleMask, D3DRS_MULTISAMPLEMASK)
COMPLEX_RENDER_STATE(MultiSampleType, D3DRS_MULTISAMPLETYPE)
COMPLEX_RENDER_STATE(ShadowFunc, D3DRS_SHADOWFUNC)
COMPLEX_RENDER_STATE(LineWidth, D3DRS_LINEWIDTH)
COMPLEX_RENDER_STATE(Dxt1NoiseEnable, D3DRS_DXT1NOISEENABLE)
COMPLEX_RENDER_STATE(YuvEnable, D3DRS_YUVENABLE)
COMPLEX_RENDER_STATE(OcclusionCullEnable, D3DRS_OCCLUSIONCULLENABLE)
COMPLEX_RENDER_STATE(StencilCullEnable, D3DRS_STENCILCULLENABLE)
COMPLEX_RENDER_STATE(RopZCmpAlwaysRead, D3DRS_ROPZCMPALWAYSREAD)
COMPLEX_RENDER_STATE(RopZRead, D3DRS_ROPZREAD)
COMPLEX_RENDER_STATE(DoNotCullUncompressed, D3DRS_DONOTCULLUNCOMPRESSED)

void D3DFASTCALL D3DDevice_SetTextureState_Deferred(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
	if (stage < D3DTSS_MAXSTAGES && (unsigned long)type < D3DTSS_MAX)
		D3D__TextureState[stage][type] = value;
}

void WINAPI D3DDevice_SetTextureState_TexCoordIndex(DWORD stage, DWORD value)
{
	if (stage < D3DTSS_MAXSTAGES)
		D3D__TextureState[stage][D3DTSS_TEXCOORDINDEX] = value;
}

void WINAPI D3DDevice_SetTextureState_BorderColor(DWORD stage, DWORD value)
{
	if (stage < D3DTSS_MAXSTAGES)
		D3D__TextureState[stage][D3DTSS_BORDERCOLOR] = value;
}

void WINAPI D3DDevice_SetTextureState_ColorKeyColor(DWORD stage, DWORD value)
{
	if (stage < D3DTSS_MAXSTAGES)
		D3D__TextureState[stage][D3DTSS_COLORKEYCOLOR] = value;
}

void WINAPI D3DDevice_SetTextureState_BumpEnv(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
	if (stage < D3DTSS_MAXSTAGES && (unsigned long)type < D3DTSS_MAX)
		D3D__TextureState[stage][type] = value;
}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* Halo 3 mode's substitutes (port/linux/game/halo2/h3_tex4.inc): a stage's texture header drawn from a texture
of the store instead (h3t4_stage_set), until another is set there (D3DDevice_SetTexture) */
static struct
{
	D3DBaseTexture *texture;
	GLuint name;
} h3t4_stages[D3DTSS_MAXSTAGES];
#endif

void WINAPI D3DDevice_SetTexture(DWORD stage, D3DBaseTexture *texture)
{
	if (stage < D3DTSS_MAXSTAGES)
		device.textures[stage] = texture;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	if (stage < D3DTSS_MAXSTAGES && h3t4_stages[stage].texture != texture)
		h3t4_stages[stage].texture = NULL;
#endif
}

/* Unload can happen before a later draw replaces every texture stage. */
void xgpu_mcc_texture_unbind(DWORD const *resource)
{
	unsigned long stage;
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		if ((DWORD const *)device.textures[stage] == resource)
			device.textures[stage] = NULL;
#ifdef HALO_BGFX
	bg_mcc_texture_forget(resource);
#endif
#ifdef HALO_VULKAN
	vk_mcc_texture_forget(resource);
#endif
}

void WINAPI D3DDevice_SetPalette(DWORD stage, D3DPalette *palette)
{
	if (stage < D3DTSS_MAXSTAGES)
		device.palettes[stage] = palette;
}

void WINAPI D3DDevice_SetPixelShaderProgram(D3DPIXELSHADERDEF *definition)
{
	/* the definition's members are the pixel shader render states */
	if (!definition)
		return;
	memcpy(&D3D__RenderState[D3DRS_PSALPHAINPUTS0], definition->PSAlphaInputs, sizeof(definition->PSAlphaInputs));
	D3D__RenderState[D3DRS_PSFINALCOMBINERINPUTSABCD] = definition->PSFinalCombinerInputsABCD;
	D3D__RenderState[D3DRS_PSFINALCOMBINERINPUTSEFG] = definition->PSFinalCombinerInputsEFG;
	memcpy(&D3D__RenderState[D3DRS_PSCONSTANT0_0], definition->PSConstant0, sizeof(definition->PSConstant0));
	memcpy(&D3D__RenderState[D3DRS_PSCONSTANT1_0], definition->PSConstant1, sizeof(definition->PSConstant1));
	memcpy(&D3D__RenderState[D3DRS_PSALPHAOUTPUTS0], definition->PSAlphaOutputs, sizeof(definition->PSAlphaOutputs));
	memcpy(&D3D__RenderState[D3DRS_PSRGBINPUTS0], definition->PSRGBInputs, sizeof(definition->PSRGBInputs));
	D3D__RenderState[D3DRS_PSCOMPAREMODE] = definition->PSCompareMode;
	D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT0] = definition->PSFinalCombinerConstant0;
	D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT1] = definition->PSFinalCombinerConstant1;
	memcpy(&D3D__RenderState[D3DRS_PSRGBOUTPUTS0], definition->PSRGBOutputs, sizeof(definition->PSRGBOutputs));
	D3D__RenderState[D3DRS_PSCOMBINERCOUNT] = definition->PSCombinerCount;
	D3D__RenderState[D3DRS_PSTEXTUREMODES] = definition->PSTextureModes;
	D3D__RenderState[D3DRS_PSDOTMAPPING] = definition->PSDotMapping;
	D3D__RenderState[D3DRS_PSINPUTTEXTURE] = definition->PSInputTexture;
}

/* ---------- vertex shaders */

static unsigned long vertex_type_bytes(unsigned long type)
{
	switch (type)
	{
	case D3DVSDT_FLOAT1: return 4;
	case D3DVSDT_FLOAT2: return 8;
	case D3DVSDT_FLOAT3: return 12;
	case D3DVSDT_FLOAT4: return 16;
	case D3DVSDT_D3DCOLOR: return 4;
	case D3DVSDT_SHORT1: return 2;
	case D3DVSDT_SHORT2: return 4;
	case D3DVSDT_SHORT3: return 6;
	case D3DVSDT_SHORT4: return 8;
	case D3DVSDT_NORMSHORT1: return 2;
	case D3DVSDT_NORMSHORT2: return 4;
	case D3DVSDT_NORMSHORT3: return 6;
	case D3DVSDT_NORMSHORT4: return 8;
	case D3DVSDT_NORMPACKED3: return 4;
	case D3DVSDT_PBYTE1: return 1;
	case D3DVSDT_PBYTE2: return 2;
	case D3DVSDT_PBYTE3: return 3;
	case D3DVSDT_PBYTE4: return 4;
	case D3DVSDT_FLOAT2H: return 12;
	default: return 0;
	}
}

static void parse_declaration(struct vertex_shader_object *object, const DWORD *declaration)
{
	unsigned long stream = 0;
	unsigned long offsets[16] = { 0 };

	for (; declaration && *declaration != D3DVSD_END(); declaration++)
	{
		DWORD token = *declaration;
		unsigned long token_type = (token & D3DVSD_TOKENTYPEMASK) >> D3DVSD_TOKENTYPESHIFT;

		switch (token_type)
		{
		case D3DVSD_TOKEN_STREAM:
			stream = token & D3DVSD_STREAMNUMBERMASK;
			break;
		case D3DVSD_TOKEN_STREAMDATA:
			if (token & D3DVSD_DATALOADTYPEMASK)
			{
				/* skip: the count is in dwords, or in bytes with bit 27 */
				unsigned long count = (token & D3DVSD_SKIPCOUNTMASK) >> D3DVSD_SKIPCOUNTSHIFT;

				offsets[stream] += (token & 0x08000000) ? count : count * 4;
			}
			else if (object->element_count < XGPU_VERTEX_ATTRIBUTE_COUNT)
			{
				struct vertex_element *element = &object->elements[object->element_count++];

				element->reg = (unsigned char)(token & D3DVSD_VERTEXREGMASK);
				element->stream = (unsigned char)stream;
				element->type = (unsigned char)((token & D3DVSD_DATATYPEMASK) >> D3DVSD_DATATYPESHIFT);
				element->bytes = (unsigned char)vertex_type_bytes(element->type);
				element->offset = (unsigned short)offsets[stream];
				offsets[stream] += element->bytes;
				if (element->type == D3DVSDT_NORMPACKED3)
					object->packed_mask |= 1UL << element->reg;
			}
			break;
		case D3DVSD_TOKEN_CONSTMEM:
			declaration += ((token & D3DVSD_CONSTCOUNTMASK) >> D3DVSD_CONSTCOUNTSHIFT) * 4;
			break;
		case D3DVSD_TOKEN_EXT:
			declaration += (token & D3DVSD_EXTCOUNTMASK) >> D3DVSD_EXTCOUNTSHIFT;
			break;
		default:
			break;
		}
	}
}

/* A vertex shader handle is a DWORD; a programmable shader's is even. On the
Xbox it is the object's address. A 64-bit build keeps the objects in a table
and hands out twice (1 + the object's index) instead. */
#ifdef HALO_64BIT
static struct vertex_shader_object **vertex_shader_handles;
static unsigned int vertex_shader_handle_count;

static DWORD vertex_shader_handle_new(struct vertex_shader_object *object)
{
	struct vertex_shader_object **handles = realloc(vertex_shader_handles,
		(vertex_shader_handle_count + 1) * sizeof(*handles));

	if (!handles)
		return 0;
	vertex_shader_handles = handles;
	vertex_shader_handles[vertex_shader_handle_count++] = object;
	return vertex_shader_handle_count * 2;
}

static struct vertex_shader_object *vertex_shader_handle_object(DWORD handle)
{
	if (!handle || (handle & 1) || handle / 2 > vertex_shader_handle_count)
		return NULL;
	return vertex_shader_handles[handle / 2 - 1];
}
#else
#define vertex_shader_handle_new(object) ((DWORD)(object))
#define vertex_shader_handle_object(handle) ((struct vertex_shader_object *)(handle))
#endif

HRESULT WINAPI D3DDevice_CreateVertexShader(CONST DWORD *declaration, CONST DWORD *function, DWORD *handle, DWORD usage)
{
	struct vertex_shader_object *object = calloc(1, sizeof(*object));

	(void)usage;
	if (!object)
		return E_OUTOFMEMORY;
	object->signature = VERTEX_SHADER_SIGNATURE;
	object->id = device.next_vertex_shader_id++;
	if (function)
	{
		/* header: program type in the low word, instruction count in the high */
		object->instruction_count = function[0] >> 16;
		object->instructions = malloc(object->instruction_count * 4 * sizeof(DWORD));
		memcpy(object->instructions, function + 1, object->instruction_count * 4 * sizeof(DWORD));
#ifdef HALO_BGFX
		/* All input operands of an NV2A instruction share one selector
		(nv2a_vsh.c, _mux_input). Include even unused selectors so this
		is a conservative mask for every lighting variant. */
		for (unsigned long i = 0; i < object->instruction_count; i++)
			object->bg_vertex_inputs |= 1U << ((object->instructions[4 * i + 1] >> 9) & 15);
#endif
#ifdef HALO_SHADER_PREP
		object->code_hash = xgpu_vertex_code_hash(object->instructions, object->instruction_count * 4);
		prep_vertex_program_made(object);
#endif
	}
	parse_declaration(object, declaration);
	/* odd values are FVF codes; programmable shader handles are even */
	*handle = vertex_shader_handle_new(object);
#ifdef HALO_64BIT
	if (!*handle)
		return E_OUTOFMEMORY;
#endif
	return S_OK;
}

static struct vertex_shader_object *vertex_shader_from_handle(DWORD handle)
{
	struct vertex_shader_object *object = vertex_shader_handle_object(handle);

	if (!handle || (handle & 1) || !object || object->signature != VERTEX_SHADER_SIGNATURE)
		return NULL;
	return object;
}

/* the game names its model lighting programs as it creates them
(rasterizer_xbox_vertex_shaders_initialize.c), so that their draws can be lit
for each pixel (display.per_pixel_lighting); one whose lighting is not as
the pixel shader computes it stays lit for each vertex */
void halo_vertex_shader_lighting(unsigned long handle)
{
	struct vertex_shader_object *object = vertex_shader_from_handle((DWORD)handle);

	if (!object || !object->instructions)
		return;
	if (!nv2a_vertex_shader_lighting(object->instructions, object->instruction_count, &object->lighting))
	{
		memset(&object->lighting, 0, sizeof(object->lighting));
		platform_log("GPU: vertex shader %lu is not lit as the pixel shader would light it: lit for each vertex",
			object->id);
	}
	object->plasma_model = object->lighting.lights == 2;
}

void WINAPI D3DDevice_DeleteVertexShader(DWORD handle)
{
	/* programs stay cached; the object is small */
	(void)handle;
}

void WINAPI D3DDevice_SetVertexShader(DWORD handle)
{
	struct vertex_shader_object *object = vertex_shader_from_handle(handle);

	if (object)
	{
		device.vertex_shader = object;
		device.program_address = 0;
		device.program_slots[0] = object;
	}
}

void WINAPI D3DDevice_LoadVertexShader(DWORD handle, DWORD address)
{
	if (address < VERTEX_PROGRAM_SLOTS)
		device.program_slots[address] = vertex_shader_from_handle(handle);
}

void WINAPI D3DDevice_SelectVertexShader(DWORD handle, DWORD address)
{
	struct vertex_shader_object *object = vertex_shader_from_handle(handle);

	if (object)
		device.vertex_shader = object;
	if (address < VERTEX_PROGRAM_SLOTS)
		device.program_address = address;
}

void WINAPI D3DDevice_GetVertexShaderSize(DWORD handle, UINT *size)
{
	struct vertex_shader_object *object = vertex_shader_from_handle(handle);

	*size = object ? object->instruction_count : 0;
}

void WINAPI D3DDevice_SetVertexShaderConstant(INT reg, CONST void *constant_data, DWORD constant_count)
{
	long first = reg + XGPU_VERTEX_CONSTANT_BIAS;

	if (first < 0 || first >= XGPU_VERTEX_CONSTANT_COUNT)
		return;
	if (first + (long)constant_count > XGPU_VERTEX_CONSTANT_COUNT)
		constant_count = XGPU_VERTEX_CONSTANT_COUNT - first;
	constants_store((unsigned long)first, constant_data, constant_count);
}

/* the program that runs: the one loaded at the selected address, else the
current shader's own */
static struct vertex_shader_object *current_program(void)
{
	struct vertex_shader_object *program = device.program_slots[device.program_address];

	return program ? program : device.vertex_shader;
}

/* ---------- program cache */

/* size is a multiple of 4 */
static unsigned long hash_words(const void *data, unsigned long size)
{
	const DWORD *words = data;
	unsigned long hash = 2166136261UL;

	for (size /= 4; size; size--)
		hash = (hash ^ *words++) * 16777619UL;
	return hash;
}

/* size is a multiple of 4. Every draw compares its pixel shader key and its
uniforms' inputs (about 300 bytes each) with recent ones: the loop has no
early exit, so that the compiler compares several words at once, where the
C library's memcmp (the Windows build's) compares them one at a time */
static BOOL words_equal(const void *a, const void *b, unsigned long size)
{
	const DWORD *words_a = a;
	const DWORD *words_b = b;
	DWORD difference = 0;
	unsigned long index;

	for (index = 0; index < size / 4; index++)
		difference |= words_a[index] ^ words_b[index];
	return difference == 0;
}

/* lit: the shader that hands the lighting's normal and position on
(vertex_shader_object lit_shader) */
static GLuint vertex_shader_make(struct vertex_shader_object *program, BOOL immediate, BOOL lit, BOOL plasma,
	unsigned long packed_mask, BOOL prepare);

static GLuint vertex_shader_get(struct vertex_shader_object *program, BOOL immediate, BOOL lit, BOOL plasma)
{
	return vertex_shader_make(program, immediate, lit, plasma, device.vertex_shader->packed_mask, FALSE);
}

/* (prepare: its compile asked for and not waited on, a map's loading
screen's: d3d8_shader_prep.inl) */
static GLuint vertex_shader_make(struct vertex_shader_object *program, BOOL immediate, BOOL lit, BOOL plasma,
	unsigned long packed_mask, BOOL prepare)
{
	int variant = immediate ? 1 : 0;
	GLuint *shader = plasma ? (lit ? &program->plasma_lit_shader[variant] : &program->plasma_shader[variant]) :
		lit ? &program->lit_shader[variant] : &program->shader[variant];
	unsigned char *tried_bits = plasma ? &program->plasma_tried : &program->shaders_tried;
	unsigned char tried = (unsigned char)(1 << (variant + (lit ? 2 : 0)));

	if (!*shader && !(*tried_bits & tried))
	{
		*tried_bits |= tried;
		char *source = nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count,
			immediate ? 0 : packed_mask, lit ? &program->lighting : NULL, plasma);

#ifdef HALO_SHADER_PREP
		program->packed_mask_made[variant + (lit ? 2 : 0) + (plasma ? 4 : 0)] = immediate ? 0 : packed_mask;
		*shader = prepare ? xgpu_shader_cache_submit(GL_VERTEX_SHADER, source) :
			xgpu_shader_cache_compile(GL_VERTEX_SHADER, source, "vertex");
#else
		(void)prepare;
		*shader = xgpu_shader_cache_compile(GL_VERTEX_SHADER, source, "vertex");
#endif
		if (debug_settings.dump_shaders)
		{
			char path[512];
			FILE *file;

			snprintf(path, sizeof(path), "%s/vs%03lu_%d%s%s.glsl", debug_settings.dump_shaders, program->id, variant,
				lit ? "_lit" : "", plasma ? "_light_effects" : "");
			if ((file = fopen(path, "w")) != NULL)
			{
				fputs(source, file);
				fclose(file);
			}
		}
		free(source);
	}
	return *shader;
}

typedef char pixel_shader_key_size_assert[sizeof(struct nv2a_pixel_shader_key) % 4 == 0 ? 1 : -1];

static GLuint fragment_shader_make(const struct nv2a_pixel_shader_key *key, BOOL prepare);

static GLuint fragment_shader_get(const struct nv2a_pixel_shader_key *key)
{
	return fragment_shader_make(key, FALSE);
}

/* (prepare: as vertex_shader_make's) */
static GLuint fragment_shader_make(const struct nv2a_pixel_shader_key *key, BOOL prepare)
{
	/* consecutive draws mostly use one of a few pixel shaders (an object's
	parts take turns) */
#define RECENT_FRAGMENT_COUNT 4
	static struct fragment_entry *recent[RECENT_FRAGMENT_COUNT];
	static unsigned long recent_next;
	unsigned long hash, index;
	struct fragment_entry **bucket;
	struct fragment_entry *entry;
	char *source;

	for (index = 0; index < RECENT_FRAGMENT_COUNT; index++)
	{
		if (recent[index] && words_equal(&recent[index]->key, key, sizeof(*key)))
			return recent[index]->shader;
	}
	hash = hash_words(key, sizeof(*key));
	bucket = &fragment_buckets[hash % FRAGMENT_BUCKETS];
	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->hash == hash && words_equal(&entry->key, key, sizeof(*key)))
		{
			recent[recent_next++ % RECENT_FRAGMENT_COUNT] = entry;
			return entry->shader;
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->hash = hash;
	entry->key = *key;
	source = nv2a_pixel_shader_to_glsl(key);
#ifdef HALO_SHADER_PREP
	entry->shader = prepare ? xgpu_shader_cache_submit(GL_FRAGMENT_SHADER, source) :
		xgpu_shader_cache_compile(GL_FRAGMENT_SHADER, source, "pixel");
#else
	(void)prepare;
	entry->shader = xgpu_shader_cache_compile(GL_FRAGMENT_SHADER, source, "pixel");
#endif
	if (debug_settings.dump_shaders)
	{
		char path[512];
		FILE *file;

		snprintf(path, sizeof(path), "%s/ps_%08lx.glsl", debug_settings.dump_shaders, hash);
		if ((file = fopen(path, "w")) != NULL)
		{
			fputs(source, file);
			fclose(file);
		}
	}
	free(source);
	entry->next = *bucket;
	*bucket = entry;
	recent[recent_next++ % RECENT_FRAGMENT_COUNT] = entry;
	return entry->shader;
}

static struct program_entry *program_entry_add(GLuint vertex_shader, GLuint fragment_shader, GLuint program);

static struct program_entry *program_get(GLuint vertex_shader, GLuint fragment_shader)
{
	static struct program_entry *last;
	unsigned long hash = (vertex_shader * 2654435761UL) ^ fragment_shader;
	struct program_entry **bucket = &program_buckets[hash % PROGRAM_BUCKETS];
	struct program_entry *entry;

	if (last && last->vertex_shader == vertex_shader && last->fragment_shader == fragment_shader)
		return last;
	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->vertex_shader == vertex_shader && entry->fragment_shader == fragment_shader)
		{
			if (!entry->program)
				return NULL;
			last = entry;
			return entry;
		}
	}
	entry = program_entry_add(vertex_shader, fragment_shader,
		vertex_shader && fragment_shader ? xgpu_link_program(vertex_shader, fragment_shader, "shader") : 0);
	if (!entry || !entry->program)
		return NULL;
	xgpu_shader_cache_linked(vertex_shader, fragment_shader);
	last = entry;
	return entry;
}

/* a program made already, ready for program_get to find (the shader
cache's warming at start-up) */
static void program_adopt(GLuint vertex_shader, GLuint fragment_shader, GLuint program)
{
	unsigned long hash = (vertex_shader * 2654435761UL) ^ fragment_shader;
	struct program_entry *entry;

	for (entry = program_buckets[hash % PROGRAM_BUCKETS]; entry; entry = entry->next)
	{
		if (entry->vertex_shader == vertex_shader && entry->fragment_shader == fragment_shader)
			return;
	}
	program_entry_add(vertex_shader, fragment_shader, program);
}

/* a pair's cache entry with its program (0: it did not link), the
program's uniforms found */
static struct program_entry *program_entry_add(GLuint vertex_shader, GLuint fragment_shader, GLuint program)
{
	unsigned long hash = (vertex_shader * 2654435761UL) ^ fragment_shader;
	struct program_entry **bucket = &program_buckets[hash % PROGRAM_BUCKETS];
	struct program_entry *entry = calloc(1, sizeof(*entry));
	int stage;

	if (!entry)
		return NULL;
	entry->vertex_shader = vertex_shader;
	entry->fragment_shader = fragment_shader;
	memset(&entry->uniforms, 0xff, sizeof(entry->uniforms));
	entry->next = *bucket;
	*bucket = entry;
	entry->program = program;
	if (!entry->program)
		return entry;
	state_program(entry->program);
	entry->constants = glGetUniformLocation(entry->program, "c");
	entry->constant_count = XGPU_VERTEX_CONSTANT_COUNT;
	if (entry->constants >= 0)
	{
		unsigned long index;

		/* c[i] is usually at c's location plus i, and the compiler may
		drop registers past the last one the program reads */
		entry->constants_consecutive = TRUE;
		for (index = 1; index < XGPU_VERTEX_CONSTANT_COUNT; index++)
		{
			char name[16];
			GLint location;

			snprintf(name, sizeof(name), "c[%lu]", index);
			location = glGetUniformLocation(entry->program, name);
			if (location < 0)
			{
				entry->constant_count = index;
				break;
			}
			if (location != entry->constants + (GLint)index)
			{
				entry->constants_consecutive = FALSE;
				entry->constant_count = XGPU_VERTEX_CONSTANT_COUNT;
				break;
			}
		}
	}
	entry->viewport_scale = glGetUniformLocation(entry->program, "viewport_scale");
	entry->viewport_offset = glGetUniformLocation(entry->program, "viewport_offset");
	entry->point_size = glGetUniformLocation(entry->program, "point_size");
	entry->ps_c0 = glGetUniformLocation(entry->program, "ps_c0");
	entry->ps_c1 = glGetUniformLocation(entry->program, "ps_c1");
	entry->ps_final_c0 = glGetUniformLocation(entry->program, "ps_final_c0");
	entry->ps_final_c1 = glGetUniformLocation(entry->program, "ps_final_c1");
	entry->fog_color = glGetUniformLocation(entry->program, "fog_color");
	entry->fog_parameters = glGetUniformLocation(entry->program, "fog_parameters");
	entry->alpha_reference = glGetUniformLocation(entry->program, "alpha_reference");
	entry->bump_matrix = glGetUniformLocation(entry->program, "bump_matrix");
	entry->bump_luminance = glGetUniformLocation(entry->program, "bump_luminance");
	entry->texture_scale = glGetUniformLocation(entry->program, "texture_scale");
	entry->texture_lod_bias = glGetUniformLocation(entry->program, "texture_lod_bias");
	entry->screen_offset = glGetUniformLocation(entry->program, "screen_offset");
	entry->model_lights = glGetUniformLocation(entry->program, "model_lights");
	entry->plasma_model_slots = glGetUniformLocation(entry->program, "plasma_model_slots");
	if (entry->plasma_model_slots >= 0)
		plasma_occlusion_model_initialize(entry->program, &entry->plasma_occlusion);
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		char name[8];

		snprintf(name, sizeof(name), "tex%d", stage);
		glUniform1i(glGetUniformLocation(entry->program, name), stage);
	}
	return entry;
}

/* ---------- per-draw state */

static unsigned long stage_texture_mode(int stage)
{
	return (D3D__RenderState[D3DRS_PSTEXTUREMODES] >> (5 * stage)) & 0x1f;
}

static GLenum address_mode(DWORD mode)
{
	switch (mode)
	{
	case D3DTADDRESS_MIRROR: return GL_MIRRORED_REPEAT;
	case D3DTADDRESS_CLAMP: return GL_CLAMP_TO_EDGE;
#ifdef HALO_GL_ES
	case D3DTADDRESS_BORDER: return xgpu_capabilities.border_clamp ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE;
#else
	case D3DTADDRESS_BORDER: return GL_CLAMP_TO_BORDER;
#endif
	case D3DTADDRESS_CLAMPTOEDGE: return GL_CLAMP_TO_EDGE;
	default: return GL_REPEAT;
	}
}

/* ---------- sampler objects

A sampler object for each sampler state the game uses, made once: a draw
binds the one its state needs, rather than changing a sampler's parameters,
which costs a GL call each, and on Zink a new Vulkan sampler. The game uses
a few dozen states. */

#define SAMPLER_STATE_WORDS 11
#define SAMPLER_CACHE_SIZE 512

static struct
{
	DWORD inputs[SAMPLER_STATE_WORDS];
	GLuint sampler;
} sampler_cache[SAMPLER_CACHE_SIZE];
static unsigned long sampler_cache_count;

/* a sampler's parameters from its state (configure_sampler's inputs) */
static void sampler_parameters(GLuint sampler, const DWORD *inputs)
{
	DWORD min_filter = inputs[0], mip_filter = inputs[1], mag_filter = inputs[2];
	DWORD lod_bias = inputs[6], maximum_mip_level = inputs[7], anisotropy = inputs[8];
	GLenum minification;
	float border[4];

	if (min_filter == D3DTEXF_POINT)
		minification = mip_filter == D3DTEXF_NONE ? GL_NEAREST :
			mip_filter == D3DTEXF_POINT ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_LINEAR;
	else
		minification = mip_filter == D3DTEXF_NONE ? GL_LINEAR :
			mip_filter == D3DTEXF_POINT ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR;
	glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, (GLint)minification);
	glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, mag_filter == D3DTEXF_POINT ? GL_NEAREST : GL_LINEAR);
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, (GLint)address_mode(inputs[3]));
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, (GLint)address_mode(inputs[4]));
	glSamplerParameteri(sampler, GL_TEXTURE_WRAP_R, (GLint)address_mode(inputs[5]));
#ifdef HALO_GL_ES
	/* ES has no sampler LOD bias; the pixel shader applies it
	(texture_lod_bias) */
	(void)lod_bias;
	glSamplerParameterf(sampler, GL_TEXTURE_MIN_LOD, (float)maximum_mip_level);
	if (xgpu_capabilities.anisotropy)
		glSamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT,
			(min_filter == D3DTEXF_ANISOTROPIC && anisotropy > 1) ? (float)anisotropy : 1.0f);
	if (xgpu_capabilities.border_clamp)
	{
		color_to_vec4(inputs[9], border);
		glSamplerParameterfv(sampler, GL_TEXTURE_BORDER_COLOR, border);
	}
#else
	glSamplerParameterf(sampler, GL_TEXTURE_LOD_BIAS, dword_to_float(lod_bias));
	glSamplerParameterf(sampler, GL_TEXTURE_MIN_LOD, (float)maximum_mip_level);
	glSamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY,
		(min_filter == D3DTEXF_ANISOTROPIC && anisotropy > 1) ? (float)anisotropy : 1.0f);
	color_to_vec4(inputs[9], border);
	glSamplerParameterfv(sampler, GL_TEXTURE_BORDER_COLOR, border);
#endif
}

/* the sampler object of a sampler state, made the first time; with the
cache full (never seen), the stage's own sampler set to it */
static GLuint sampler_get(int stage, const DWORD *inputs)
{
	unsigned long hash = 2166136261UL, index, probe;
	GLuint sampler;

	for (index = 0; index < SAMPLER_STATE_WORDS; index++)
		hash = (hash ^ inputs[index]) * 16777619UL;
	for (probe = 0; probe < SAMPLER_CACHE_SIZE; probe++)
	{
		index = (hash + probe) % SAMPLER_CACHE_SIZE;
		if (!sampler_cache[index].sampler)
			break;
		if (!memcmp(sampler_cache[index].inputs, inputs, sizeof(sampler_cache[index].inputs)))
			return sampler_cache[index].sampler;
	}
	if (probe == SAMPLER_CACHE_SIZE || sampler_cache_count >= SAMPLER_CACHE_SIZE * 3 / 4)
	{
		sampler_parameters(device.samplers[stage], inputs);
		return device.samplers[stage];
	}
	glGenSamplers(1, &sampler);
	sampler_parameters(sampler, inputs);
	memcpy(sampler_cache[index].inputs, inputs, sizeof(sampler_cache[index].inputs));
	sampler_cache[index].sampler = sampler;
	sampler_cache_count++;
	return sampler;
}

/* display.anisotropic_filtering: the anisotropy forced on the 2D textures
that have mip levels and are filtered (0: none, as the game asks), at most
what the host can do. The game asks for it on none of its textures; the
menus' and HUD's are drawn facing the screen, where it changes nothing. Cube
and 3D textures never get it: the game looks things up in them by direction
(the vector normalization cube map of the lightmap pass), where it sharpens
nothing, and Mesa's llvmpipe drew such lookups black with it (walls seen at
a slant on the Custom Edition and HaloMD maps, whose normalization cube map
has mip levels). */
/* (a mode's own default when display.anisotropic_filtering is not chosen:
Halo 3 mode sets 16 - its terrain is seen at a slant - h3_level.c; the
variable is h3_frame.c's, as halo_h3_frame_pass is) */
#ifdef HALO_HALO2
extern int halo_anisotropy_default;
#else
static const int halo_anisotropy_default = 0;
#endif

static DWORD forced_anisotropy(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static int read_default = -1;
	static DWORD level;

	if (read_at != config_changes() || read_default != halo_anisotropy_default)
	{
		long value = config_integer("display.anisotropic_filtering");
		/* (as an integer: the loaded GL functions have no glGetFloatv) */
		GLint maximum = 0;

		read_default = halo_anisotropy_default;
		if (!value && halo_anisotropy_default && !config_chosen("display.anisotropic_filtering"))
			value = halo_anisotropy_default;

		read_at = config_changes();
		level = value >= 16 ? 16 : value >= 8 ? 8 : value >= 4 ? 4 : value >= 2 ? 2 : 0;
#ifdef HALO_GL_ES
		if (!xgpu_capabilities.anisotropy)
			level = 0;
		else
#endif
		if (level)
			glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maximum);
		while (level > 1 && (GLint)level > maximum)
			level /= 2;
		if (level < 2)
			level = 0;
	}
	return level;
}

/* hires: a high-res HUD texture (hud_hires.h), drawn smaller than it is, so
filtered and from its mip levels whatever the game asks: the HUD's meters are
point sampled for one player, to keep the Xbox bitmaps' texels sharp; flat: a
2D texture (not a cube or 3D one), the only kind given forced anisotropy */
static void configure_sampler(int stage, BOOL mipmapped, BOOL hires, BOOL flat)
{
	/* the texture stage state each stage's sampler was last chosen by */
	static DWORD configured[D3DTSS_MAXSTAGES][SAMPLER_STATE_WORDS];
	static GLuint configured_sampler[D3DTSS_MAXSTAGES];
	DWORD *state = D3D__TextureState[stage];
	DWORD inputs[SAMPLER_STATE_WORDS];

	inputs[0] = hires ? D3DTEXF_LINEAR : state[D3DTSS_MINFILTER];
	inputs[1] = hires ? D3DTEXF_LINEAR : mipmapped ? state[D3DTSS_MIPFILTER] : D3DTEXF_NONE;
	inputs[2] = hires ? D3DTEXF_LINEAR : state[D3DTSS_MAGFILTER];
	inputs[3] = state[D3DTSS_ADDRESSU];
	inputs[4] = state[D3DTSS_ADDRESSV];
	inputs[5] = state[D3DTSS_ADDRESSW];
	inputs[6] = hires ? 0 : state[D3DTSS_MIPMAPLODBIAS];
	inputs[7] = hires ? 0 : state[D3DTSS_MAXMIPLEVEL];
	inputs[8] = state[D3DTSS_MAXANISOTROPY];
	inputs[9] = state[D3DTSS_BORDERCOLOR];
	inputs[10] = hires;
	if (mipmapped && flat && !hires && inputs[0] != D3DTEXF_POINT && inputs[1] != D3DTEXF_NONE)
	{
		DWORD anisotropy = HALO2_ANISOTROPY_FLOOR(forced_anisotropy());

		if (anisotropy)
		{
			inputs[0] = D3DTEXF_ANISOTROPIC;
			if (inputs[8] < anisotropy)
				inputs[8] = anisotropy;
		}
	}
	if (!configured_sampler[stage] || memcmp(configured[stage], inputs, sizeof(inputs)))
	{
		memcpy(configured[stage], inputs, sizeof(inputs));
		configured_sampler[stage] = sampler_get(stage, inputs);
	}
	state_sampler(stage, configured_sampler[stage]);
}


/* ---------- render targets sampled with their mip chain

The game renders some textures one mip level at a time, each level being a
surface of its own (the water's ripple map). Sampling such a texture needs
every level in one GL texture, so the levels' render targets are copied into
a mipmapped composite. Each draw of the water binds it, some maps (a30) more
than once a frame, so the copy (and the mipmaps of the levels the game did not
render) is redone only once a level's target has been drawn into since the
last one. */

#define MIP_COMPOSITE_LEVELS 16

struct mip_composite
{
	struct mip_composite *next;
	unsigned long data, width, height, levels;
	GLuint texture;
	/* the levels last copied, and each one's target's texture and written
	serial then */
	unsigned long rendered_levels;
	GLuint level_sources[MIP_COMPOSITE_LEVELS];
	unsigned long level_written[MIP_COMPOSITE_LEVELS];
};

static struct mip_composite *mip_composites;

/* an entry render_target_get no longer finds: the screen's targets or the
secondary target at another scale, or screen sized for another width than
now, the shadow maps at another display.shadow_resolution */
static BOOL render_target_stale(const struct render_target_entry *entry)
{
	float scale[2];

	if (entry->kind == _render_target_plain)
		return FALSE;
	render_target_scale(entry->kind, scale);
	return entry->target.scale[0] != scale[0] || entry->target.scale[1] != scale[1] ||
		(entry->kind == _render_target_screen && entry->target.width != (unsigned long)halo_screen_width());
}

/* frees the framebuffers made of a texture, or with renderbuffers, of a
multisampled renderbuffer, which is going */
static void framebuffers_forget(GLuint attachment, BOOL renderbuffers)
{
	struct framebuffer_entry *entry, **link = &framebuffers;

	while ((entry = *link) != NULL)
	{
		if (entry->renderbuffers == renderbuffers && (entry->color == attachment || entry->depth == attachment))
		{
			*link = entry->next;
			glDeleteFramebuffers(1, &entry->framebuffer);
			free(entry);
		}
		else
		{
			link = &entry->next;
		}
	}
}

/* frees an entry taken out of render_targets: its GL objects, the
framebuffers made of them, and what remembered them */
static void render_target_delete(struct render_target_entry *entry)
{
	struct render_target_entry **link;
	struct mip_composite *composite;

	for (link = render_target_bucket(entry->target.data); *link != entry; link = &(*link)->next_in_bucket)
		;
	*link = entry->next_in_bucket;
	framebuffers_forget(entry->target.texture, FALSE);
	if (entry->target.multisample)
	{
		framebuffers_forget(entry->target.multisample, TRUE);
		glDeleteRenderbuffers(1, &entry->target.multisample);
	}
	/* (a composite that copied from the texture copies again, rather than
	take a new texture with the same name for it) */
	for (composite = mip_composites; composite; composite = composite->next)
	{
		unsigned long level;

		for (level = 0; level < composite->rendered_levels && level < MIP_COMPOSITE_LEVELS; level++)
		{
			if (composite->level_sources[level] == entry->target.texture)
			{
				composite->rendered_levels = 0;
				break;
			}
		}
	}
	glDeleteTextures(1, &entry->target.texture);
	free(entry);
}

/* (between frames, once the screen's or the shadow maps' scale has
changed: halo_screen_commit) frees the entries render_target_get no longer
finds, which frames at the old scale left; they were never freed before */
static void render_targets_evict(void)
{
	struct render_target_entry *entry, **link = &render_targets;
	BOOL any = FALSE;

	while ((entry = *link) != NULL)
	{
		if (render_target_stale(entry))
		{
			*link = entry->next;
			render_target_delete(entry);
			any = TRUE;
		}
		else
		{
			link = &entry->next;
		}
	}
	if (any)
	{
		memset(recent_render_targets, 0, sizeof(recent_render_targets));
		xgpu_gl_state_invalidate();
	}
}

#if defined(HALO_GL_ES) || defined(__APPLE__) || defined(HALO_CONSOLE_GL_LAYER) || defined(XGPU_GL_LEGACY_AT_RUN_TIME)
#ifdef HALO_GL_ES
#define HOST_GL_COPY_IMAGE xgpu_capabilities.copy_image
#else
#define HOST_GL_COPY_IMAGE (glCopyImageSubData != NULL)
#endif
static GLuint framebuffer_get(GLuint color, GLuint depth);

/* glCopyImageSubData for ES 3.0/3.1 contexts without the extension,
macOS's OpenGL 4.1 and a console's GL layer (HALO_CONSOLE_GL_LAYER) */
static void copy_level_by_blit(GLuint source, GLuint destination, GLint level, GLsizei width, GLsizei height)
{
	static GLuint draw_framebuffer;
	/* this runs while a draw is set up (bind_textures, after bind_targets and
	apply_raster_state): the draw's framebuffers and scissor are put back, or
	it would go to the default framebuffer, unseen (water's ripples, b30) */
	GLint previous_draw = 0, previous_read = 0;
	GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous_draw);
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read);
	if (!draw_framebuffer)
		glGenFramebuffers(1, &draw_framebuffer);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(source, 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw_framebuffer);
	glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, destination, level);
	glDisable(GL_SCISSOR_TEST);
	glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous_read);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)previous_draw);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	/* the blit bypasses the cached state, so the next draw must re-apply it */
	xgpu_gl_state_invalidate();
}
#endif

static GLuint mip_composite_get(const struct xgpu_texture_description *description, unsigned long data)
{
	struct mip_composite *composite;
	struct xgpu_render_target *targets[MIP_COMPOSITE_LEVELS];
	unsigned long level, rendered_levels = 0;
	BOOL changed;

	for (composite = mip_composites; composite; composite = composite->next)
	{
		if (composite->data == data && composite->width == description->width &&
			composite->height == description->height && composite->levels == description->levels)
		{
			break;
		}
	}
	if (!composite)
	{
		composite = calloc(1, sizeof(*composite));
		composite->data = data;
		composite->width = description->width;
		composite->height = description->height;
		composite->levels = description->levels;
		glGenTextures(1, &composite->texture);
		glBindTexture(GL_TEXTURE_2D, composite->texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)description->levels - 1);
		for (level = 0; level < description->levels; level++)
		{
			GLsizei width = (GLsizei)(description->width >> level ? description->width >> level : 1);
			GLsizei height = (GLsizei)(description->height >> level ? description->height >> level : 1);

			glTexImage2D(GL_TEXTURE_2D, (GLint)level, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
		}
		composite->rendered_levels = ~0UL;
		composite->next = mip_composites;
		mip_composites = composite;
	}
	for (level = 0; level < description->levels && level < MIP_COMPOSITE_LEVELS; level++)
	{
		unsigned long width = description->width >> level ? description->width >> level : 1;
		unsigned long height = description->height >> level ? description->height >> level : 1;
		struct xgpu_render_target *target =
			xgpu_render_target_find(data + xgpu_texture_level_offset(description, level));

		if (!target || target->width != width || target->height != height ||
			target->gl_width != width || target->gl_height != height)
			break;
		targets[level] = target;
		rendered_levels++;
	}
	changed = rendered_levels != composite->rendered_levels;
	for (level = 0; level < rendered_levels && !changed; level++)
	{
		changed = targets[level]->texture != composite->level_sources[level] ||
			targets[level]->written != composite->level_written[level];
	}
	if (!changed)
		return composite->texture;
	composite->rendered_levels = rendered_levels;
	for (level = 0; level < rendered_levels; level++)
	{
		struct xgpu_render_target *target = targets[level];
		GLsizei width = (GLsizei)target->width, height = (GLsizei)target->height;

		composite->level_sources[level] = target->texture;
		composite->level_written[level] = target->written;
		render_target_resolve(target);
#if defined(HALO_GL_ES) || defined(__APPLE__) || defined(HALO_CONSOLE_GL_LAYER) || defined(XGPU_GL_LEGACY_AT_RUN_TIME)
		/* (OpenGL 4.3: macOS's 4.1, and an older driver's path, copy levels
		with a blit instead) */
		if (!HOST_GL_COPY_IMAGE)
		{
			copy_level_by_blit(target->texture, composite->texture, (GLint)level, width, height);
		}
		else
#endif
		glCopyImageSubData(target->texture, GL_TEXTURE_2D, 0, 0, 0, 0,
			composite->texture, GL_TEXTURE_2D, (GLint)level, 0, 0, 0, width, height, 1);
	}
	glBindTexture(GL_TEXTURE_2D, composite->texture);
	/* levels the game did not render come from the ones it did */
	if (rendered_levels < description->levels)
	{
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, rendered_levels ? (GLint)rendered_levels - 1 : 0);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	}
	xgpu_gl_state_invalidate();
	return composite->texture;
}

static void bind_textures(struct nv2a_pixel_shader_key *key, float texture_scale[4][4])
{
	/* Bind only after resolving every stage, since texture uploads can
	overwrite the active unit's binding. */
	GLenum gl_targets[D3DTSS_MAXSTAGES];
	GLuint gl_textures[D3DTSS_MAXSTAGES];
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		D3DBaseTexture *texture = device.textures[stage];
		unsigned long mode = stage_texture_mode(stage);

		texture_scale[stage][0] = texture_scale[stage][1] = 1.0f;
		texture_scale[stage][2] = texture_scale[stage][3] = 1.0f;
		if (!texture || !texture->Data || mode == 0 || mode == 0x04 || mode == 0x05 || mode == 0x11)
		{
			gl_targets[stage] = GL_TEXTURE_2D;
			gl_textures[stage] = 0;
			key->sampler_type[stage] = mode == 0x11 ? _xgpu_sampler_2d : _xgpu_sampler_none;
			continue;
		}
		{
			struct xgpu_render_target *target = xgpu_render_target_find(texture->Data);
			struct xgpu_texture_description description;
			GLenum gl_target;
			GLuint gl_texture;

			if (target)
			{
				/* (multisampled: its pixels drawn since, resolved) */
				render_target_resolve(target);
				xgpu_texture_describe(texture->Format, texture->Size, &description);
				gl_texture = target->texture;
				gl_target = GL_TEXTURE_2D;
				if (description.linear)
				{
					texture_scale[stage][0] = 1.0f / (float)target->width;
					texture_scale[stage][1] = 1.0f / (float)target->height;
				}
				if (!description.linear && !description.cube_map && description.levels > 1 &&
					target->width == description.width && target->height == description.height)
					gl_texture = mip_composite_get(&description, texture->Data);
				else
					description.levels = 1;
			}
			else
			{
				const D3DCOLOR *palette = device.palettes[stage] && device.palettes[stage]->Data ?
					(const D3DCOLOR *)PLATFORM_PHYSICAL_TO_VIRTUAL(device.palettes[stage]->Data) : NULL;

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
				if (h3t4_stages[stage].texture == texture && h3t4_stages[stage].name)
				{
					memset(&description, 0, sizeof(description));
					description.levels = 2;
					description.width = description.height = 1;
					gl_target = GL_TEXTURE_2D;
					gl_texture = h3t4_stages[stage].name;
				}
				else
#endif
				gl_texture = xgpu_texture_get((const DWORD *)texture, palette, &gl_target, &description);
				/* port: a Halo PC map's linear bitmap is sampled as Halo PC samples every
				texture, its coordinates 0 to 1 (the game's draws of its bitmaps give
				them so: xbox_texture_cache.c's D3DCOMMON_PORT_PC_LAYOUT); the Xbox's own
				linear textures by texel */
				if (description.linear && !(texture->Common & D3DCOMMON_PORT_PC_LAYOUT))
				{
					texture_scale[stage][0] = 1.0f / (float)description.width;
					texture_scale[stage][1] = 1.0f / (float)description.height;
				}
			}
			gl_targets[stage] = gl_target;
			gl_textures[stage] = gl_texture;
			configure_sampler(stage, description.levels > 1, description.hires, gl_target == GL_TEXTURE_2D);
			if (stage == 0)
			{
				key->coverage_alpha = description.hires_coverage != FALSE;
				key->point_threshold = description.hires_point_threshold != FALSE;
				key->text_fields = description.hires_fields != FALSE;
			}
			key->sampler_type[stage] = gl_target == GL_TEXTURE_CUBE_MAP ? _xgpu_sampler_cube :
				gl_target == GL_TEXTURE_3D ? _xgpu_sampler_3d : _xgpu_sampler_2d;
		}
	}
#if XGPU_GL_POINTERS
	/* (each unit on its own: macOS's OpenGL 4.1, and an older driver's, has
	no multi-bind of 4.4) */
	if (XGPU_GL_LEGACY)
	{
		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
			state_texture(stage, gl_targets[stage], gl_textures[stage]);
	}
#endif
#if XGPU_GL_BINDINGS
	if (!XGPU_GL_LEGACY)
	{
		/* the units whose texture changes, bound in one call (GL 4.4's
		multi-bind) rather than selecting and binding each unit; binding no
		texture unbinds all of the unit's targets */
		int first = -1, last = -1;

		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		{
			if (gl_state.textures[stage][texture_slot(gl_targets[stage])] != gl_textures[stage])
			{
				if (first < 0)
					first = stage;
				last = stage;
			}
		}
		if (first >= 0)
		{
			glBindTextures((GLuint)first, (GLsizei)(last - first + 1), &gl_textures[first]);
			for (stage = first; stage <= last; stage++)
			{
				if (gl_textures[stage])
					gl_state.textures[stage][texture_slot(gl_targets[stage])] = gl_textures[stage];
				else
					memset(gl_state.textures[stage], 0, sizeof(gl_state.textures[stage]));
			}
		}
	}
#endif
}

static GLenum stencil_operation(DWORD operation)
{
	/* Xbox stencil operations are the GL enumerants, plus 0 for ZERO */
	return operation ? (GLenum)operation : GL_ZERO;
}

static GLenum blend_equation(DWORD operation)
{
	switch (operation)
	{
	case D3DBLENDOP_SUBTRACT: return GL_FUNC_SUBTRACT;
	case D3DBLENDOP_REVSUBTRACT:
	case D3DBLENDOP_REVSUBTRACTSIGNED: return GL_FUNC_REVERSE_SUBTRACT;
	case D3DBLENDOP_MIN: return GL_MIN;
	case D3DBLENDOP_MAX: return GL_MAX;
	default: return GL_FUNC_ADD;
	}
}

#ifdef HALO_CONSOLE_FILL_SAVERS
/* the sky drawn after the opaque scene (render_window, render.c), on the
pixels nothing in that scene coloured, the ones the sky's own draws,
drawn first without depth, would have been seen on. A pixel's depth can't
tell those apart: far terrain at the far plane's edge writes the cleared
depth (1, the depth buffer's last step) as well, and a sky tested at that
depth drew over it (d40's distant ridge). So a stencil bit the game never
uses marks them: while the scene is drawn (HALO_SKY_LATE_COVER), every
draw that writes colour sets it on each pixel it passes on, along with the
game's own stencil writes; the sky (HALO_SKY_LATE_SKY) is then drawn where
it is still clear. The window's clear (rasterizer_set_target) clears the
stencil with the depth, to 0. Applied after the draw's own states. From
Lord BirchWood's Vita port (its GXM device has its own) */
enum
{
	HALO_SKY_LATE_OFF,
	HALO_SKY_LATE_COVER,
	HALO_SKY_LATE_SKY
};

/* (the game's stencil masks are 1 and 3: rasterizer_set_stencil_mode) */
#define SKY_COVERED_STENCIL_BIT 0x80u

static int device_sky_late;
/* the depth and stencil surface the scene is drawn into (others: the
draws as they are) */
static const D3DSurface *device_sky_surface;

/* the first-person weapon's box (render_window): the sky drawn first
inside it, scissored, the rectangle normalized (-1 to 1, y down) within the
viewport */
static BOOL device_sky_box_on;
static float device_sky_box[4];

void halo_d3d_sky_box(const float *rectangle)
{
	device_sky_box_on = rectangle != NULL;
	if (rectangle)
		memcpy(device_sky_box, rectangle, sizeof(device_sky_box));
}

void halo_d3d_sky_late(int phase)
{
	device_sky_late = phase;
	if (phase == HALO_SKY_LATE_COVER)
		device_sky_surface = device.depth_stencil;
}

/* (this OpenGL renderer's draws only: the bgfx and native renderers draw
the sky first) */
int halo_d3d_sky_late_supported(void)
{
#ifdef HALO_BGFX
	if (bg_active())
		return 0;
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
		return 0;
#endif
	return 1;
}

/* whether a stencil test passes on a stencil of 0, the cleared one the sky
drawn first met: (reference & mask) compared with 0 */
static BOOL stencil_passes_on_clear(GLenum function, GLuint reference, GLuint mask)
{
	GLuint value = reference & mask;

	switch (function)
	{
	case GL_EQUAL:
	case GL_LEQUAL: return value == 0;
	case GL_NOTEQUAL:
	case GL_GREATER: return value != 0;
	case GL_GEQUAL:
	case GL_ALWAYS: return TRUE;
	default: return FALSE;
	}
}

/* the game's scissor for the draws that follow (the dynamic lights' and the
object shadows' passes over the structure: rasterizer_xbox_environment.c,
rasterizer_xbox_shadows.c): the rectangle, normalized (-1 to 1, y down)
within the viewport, or none. From Lord BirchWood's Vita port */
static BOOL device_scissor_on;
static float device_scissor[4];

void halo_d3d_scissor(const float *rectangle)
{
	device_scissor_on = rectangle != NULL;
	if (rectangle)
		memcpy(device_scissor, rectangle, sizeof(device_scissor));
}
#endif

/* (Halo 3 mode's main menu: h3_menu_effects.inc; the variable is h3_frame.c's,
as halo_anisotropy_default is) 0 to 1: what is drawn - that menu's lightning
and digging beams, screen quads, which have no depth of their own - is drawn
at that depth and tested against the target's (less or equal, not written),
whatever the render states say. Under 0, as always but around those quads:
nothing changes */
#ifdef HALO_HALO2
extern float halo_h3_screen_quad_depth;
#else
static const float halo_h3_screen_quad_depth = -1.0f;
#endif

static void apply_raster_state(BOOL has_depth)
{
	DWORD *rs = D3D__RenderState;
	DWORD write = rs[D3DRS_COLORWRITEENABLE];
	GLint viewport[4];
	GLint scissor[4];
	float depth_range[2];
	unsigned char color_mask;
	BOOL quad_depth = has_depth && halo_h3_screen_quad_depth >= 0.0f;
	BOOL depth_test = has_depth && (rs[D3DRS_ZENABLE] || quad_depth);

	viewport[0] = target_pixel((float)device.viewport.X, 0);
	viewport[1] = target_pixel((float)device.viewport.Y, 1);
	viewport[2] = target_pixel((float)(device.viewport.X + device.viewport.Width), 0) - viewport[0];
	viewport[3] = target_pixel((float)(device.viewport.Y + device.viewport.Height), 1) - viewport[1];
	if (memcmp(gl_state.viewport, viewport, sizeof(viewport)))
	{
		memcpy(gl_state.viewport, viewport, sizeof(viewport));
		glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	}
	/* the game never issues a scissor rectangle, and the NV2A scissor register
	defaults to the viewport, so fragment clipping follows the viewport: this is
	what keeps a split-screen window's geometry from bleeding across the divider */
	/* (glScissor takes the corner and the size, as glViewport does) */
	memcpy(scissor, viewport, sizeof(scissor));
#ifdef HALO_CONSOLE_FILL_SAVERS
	if (device_sky_box_on)
	{
		/* (rounded outward two whole pixels, then within the viewport) */
		float width = (float)device.viewport.Width, height = (float)device.viewport.Height;
		GLint x0 = target_pixel((float)floor(device.viewport.X + (device_sky_box[0] + 1.0f) * 0.5f * width) - 2.0f, 0);
		GLint y0 = target_pixel((float)floor(device.viewport.Y + (device_sky_box[1] + 1.0f) * 0.5f * height) - 2.0f, 1);
		GLint x1 = target_pixel((float)ceil(device.viewport.X + (device_sky_box[2] + 1.0f) * 0.5f * width) + 2.0f, 0);
		GLint y1 = target_pixel((float)ceil(device.viewport.Y + (device_sky_box[3] + 1.0f) * 0.5f * height) + 2.0f, 1);
		GLint low_y = y0 < y1 ? y0 : y1, high_y = y0 < y1 ? y1 : y0;

		if (x0 < viewport[0])
			x0 = viewport[0];
		if (low_y < viewport[1])
			low_y = viewport[1];
		if (x1 > viewport[0] + viewport[2])
			x1 = viewport[0] + viewport[2];
		if (high_y > viewport[1] + viewport[3])
			high_y = viewport[1] + viewport[3];
		scissor[0] = x0;
		scissor[1] = low_y;
		scissor[2] = x1 > x0 ? x1 - x0 : 0;
		scissor[3] = high_y > low_y ? high_y - low_y : 0;
	}
	/* (never with the sky's box: that one is set only around the sky's
	draws, this one only around the lights' and shadows' passes) */
	if (device_scissor_on)
	{
		/* (the rectangle in the viewport's units, rounded outward a whole
		pixel, then within the viewport: an empty one draws nothing) */
		float width = (float)device.viewport.Width, height = (float)device.viewport.Height;
		GLint x0 = target_pixel((float)floor(device.viewport.X + (device_scissor[0] + 1.0f) * 0.5f * width) - 1.0f, 0);
		GLint y0 = target_pixel((float)floor(device.viewport.Y + (device_scissor[1] + 1.0f) * 0.5f * height) - 1.0f, 1);
		GLint x1 = target_pixel((float)ceil(device.viewport.X + (device_scissor[2] + 1.0f) * 0.5f * width) + 1.0f, 0);
		GLint y1 = target_pixel((float)ceil(device.viewport.Y + (device_scissor[3] + 1.0f) * 0.5f * height) + 1.0f, 1);

		if (x0 < viewport[0])
			x0 = viewport[0];
		if (y0 < viewport[1])
			y0 = viewport[1];
		if (x1 > viewport[0] + viewport[2])
			x1 = viewport[0] + viewport[2];
		if (y1 > viewport[1] + viewport[3])
			y1 = viewport[1] + viewport[3];
		scissor[0] = x0;
		scissor[1] = y0;
		scissor[2] = x1 > x0 ? x1 - x0 : 0;
		scissor[3] = y1 > y0 ? y1 - y0 : 0;
	}
#endif
	if (memcmp(gl_state.scissor, scissor, sizeof(scissor)))
	{
		memcpy(gl_state.scissor, scissor, sizeof(scissor));
		glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
	}
#ifdef HALO_CONSOLE_FILL_SAVERS
	state_enable(&gl_state.scissor_test, GL_SCISSOR_TEST, (scissor[2] > 0 && scissor[3] > 0) || device_sky_box_on || device_scissor_on);
#else
	state_enable(&gl_state.scissor_test, GL_SCISSOR_TEST, scissor[2] > 0 && scissor[3] > 0);
#endif
	depth_range[0] = quad_depth ? (halo_h3_screen_quad_depth > 1.0f ? 1.0f : halo_h3_screen_quad_depth) : device.viewport.MinZ;
	depth_range[1] = quad_depth ? depth_range[0] : device.viewport.MaxZ;
	if (memcmp(gl_state.depth_range, depth_range, sizeof(depth_range)))
	{
		memcpy(gl_state.depth_range, depth_range, sizeof(depth_range));
		glDepthRange(depth_range[0], depth_range[1]);
	}

	state_enable(&gl_state.depth_test, GL_DEPTH_TEST, depth_test);
	if (depth_test)
	{
		GLenum function = quad_depth ? GL_LEQUAL : rs[D3DRS_ZFUNC] ? (GLenum)rs[D3DRS_ZFUNC] : GL_NEVER;

		if (gl_state.depth_function != function)
		{
			gl_state.depth_function = function;
			glDepthFunc(function);
		}
	}
	{
		unsigned char mask = depth_test && !quad_depth && rs[D3DRS_ZWRITEENABLE] ? 1 : 0;

		if (gl_state.depth_mask != mask)
		{
			gl_state.depth_mask = mask;
			glDepthMask(mask ? GL_TRUE : GL_FALSE);
		}
	}

#ifdef HALO_CONSOLE_FILL_SAVERS
	{
		BOOL stencil = has_depth && rs[D3DRS_STENCILENABLE];
		GLenum function = GL_ALWAYS;
		GLuint reference = 0, value_mask = 0, write_mask = 0;
		GLenum operations[3] = {GL_KEEP, GL_KEEP, GL_KEEP};

		if (stencil)
		{
			function = rs[D3DRS_STENCILFUNC] ? (GLenum)rs[D3DRS_STENCILFUNC] : GL_NEVER;
			reference = rs[D3DRS_STENCILREF];
			value_mask = rs[D3DRS_STENCILMASK];
			operations[0] = stencil_operation(rs[D3DRS_STENCILFAIL]);
			operations[1] = stencil_operation(rs[D3DRS_STENCILZFAIL]);
			operations[2] = stencil_operation(rs[D3DRS_STENCILPASS]);
			write_mask = rs[D3DRS_STENCILWRITEMASK];
		}
		if (device_sky_late != HALO_SKY_LATE_OFF && has_depth && device.depth_stencil == device_sky_surface)
		{
			if (device_sky_late == HALO_SKY_LATE_SKY)
			{
				/* the sky: on the pixels not covered, if its own test
				passed on the cleared stencil it was drawn first on */
				function = !stencil || stencil_passes_on_clear(function, reference, value_mask) ? GL_EQUAL : GL_NEVER;
				reference = 0;
				value_mask = SKY_COVERED_STENCIL_BIT;
				operations[0] = operations[1] = operations[2] = GL_KEEP;
				write_mask = 0;
				stencil = TRUE;
			}
			else if (write && operations[0] == GL_KEEP && operations[1] == GL_KEEP &&
				(operations[2] == GL_KEEP || operations[2] == GL_REPLACE))
			{
				/* the scene: the bit set where the draw passes, with the
				game's own stencil written as it says (its modes keep the
				stencil on a failed test, and keep or replace it on a
				passing one) */
				if (operations[2] == GL_KEEP)
					write_mask = 0;
				value_mask &= ~SKY_COVERED_STENCIL_BIT;
				reference = (reference & ~SKY_COVERED_STENCIL_BIT) | SKY_COVERED_STENCIL_BIT;
				write_mask = (write_mask & ~SKY_COVERED_STENCIL_BIT) | SKY_COVERED_STENCIL_BIT;
				operations[2] = GL_REPLACE;
				stencil = TRUE;
			}
		}
		state_enable(&gl_state.stencil_test, GL_STENCIL_TEST, stencil);
		if (stencil)
		{
			if (gl_state.stencil_function != function || gl_state.stencil_reference != (GLint)reference ||
				gl_state.stencil_value_mask != value_mask)
			{
				gl_state.stencil_function = function;
				gl_state.stencil_reference = (GLint)reference;
				gl_state.stencil_value_mask = value_mask;
				glStencilFunc(function, (GLint)reference, value_mask);
			}
			if (memcmp(gl_state.stencil_operations, operations, sizeof(operations)))
			{
				memcpy(gl_state.stencil_operations, operations, sizeof(operations));
				glStencilOp(operations[0], operations[1], operations[2]);
			}
			if (gl_state.stencil_write_mask != write_mask)
			{
				gl_state.stencil_write_mask = write_mask;
				glStencilMask(write_mask);
			}
		}
	}
#else
	state_enable(&gl_state.stencil_test, GL_STENCIL_TEST, has_depth && rs[D3DRS_STENCILENABLE]);
	if (has_depth && rs[D3DRS_STENCILENABLE])
	{
		GLenum function = rs[D3DRS_STENCILFUNC] ? (GLenum)rs[D3DRS_STENCILFUNC] : GL_NEVER;
		GLenum operations[3];

		if (gl_state.stencil_function != function || gl_state.stencil_reference != (GLint)rs[D3DRS_STENCILREF] ||
			gl_state.stencil_value_mask != rs[D3DRS_STENCILMASK])
		{
			gl_state.stencil_function = function;
			gl_state.stencil_reference = (GLint)rs[D3DRS_STENCILREF];
			gl_state.stencil_value_mask = rs[D3DRS_STENCILMASK];
			glStencilFunc(function, (GLint)rs[D3DRS_STENCILREF], rs[D3DRS_STENCILMASK]);
		}
		operations[0] = stencil_operation(rs[D3DRS_STENCILFAIL]);
		operations[1] = stencil_operation(rs[D3DRS_STENCILZFAIL]);
		operations[2] = stencil_operation(rs[D3DRS_STENCILPASS]);
		if (memcmp(gl_state.stencil_operations, operations, sizeof(operations)))
		{
			memcpy(gl_state.stencil_operations, operations, sizeof(operations));
			glStencilOp(operations[0], operations[1], operations[2]);
		}
		if (gl_state.stencil_write_mask != rs[D3DRS_STENCILWRITEMASK])
		{
			gl_state.stencil_write_mask = rs[D3DRS_STENCILWRITEMASK];
			glStencilMask(rs[D3DRS_STENCILWRITEMASK]);
		}
	}
#endif

	state_enable(&gl_state.blend, GL_BLEND, rs[D3DRS_ALPHABLENDENABLE] != 0);
	if (rs[D3DRS_ALPHABLENDENABLE])
	{
		GLenum equation = blend_equation(rs[D3DRS_BLENDOP]);
		float blend_color[4];

		if (gl_state.blend_source != (GLenum)rs[D3DRS_SRCBLEND] ||
			gl_state.blend_destination != (GLenum)rs[D3DRS_DESTBLEND])
		{
			gl_state.blend_source = (GLenum)rs[D3DRS_SRCBLEND];
			gl_state.blend_destination = (GLenum)rs[D3DRS_DESTBLEND];
			glBlendFunc(gl_state.blend_source, gl_state.blend_destination);
		}
		if (gl_state.blend_equation != equation)
		{
			gl_state.blend_equation = equation;
			glBlendEquation(equation);
		}
		color_to_vec4(rs[D3DRS_BLENDCOLOR], blend_color);
		if (memcmp(gl_state.blend_color, blend_color, sizeof(blend_color)))
		{
			memcpy(gl_state.blend_color, blend_color, sizeof(blend_color));
			glBlendColor(blend_color[0], blend_color[1], blend_color[2], blend_color[3]);
		}
	}
	color_mask = (unsigned char)(((write & D3DCOLORWRITEENABLE_RED) ? 1 : 0) | ((write & D3DCOLORWRITEENABLE_GREEN) ? 2 : 0) |
		((write & D3DCOLORWRITEENABLE_BLUE) ? 4 : 0) | ((write & D3DCOLORWRITEENABLE_ALPHA) ? 8 : 0));
	if (gl_state.color_mask != color_mask)
	{
		gl_state.color_mask = color_mask;
		glColorMask((color_mask & 1) != 0, (color_mask & 2) != 0, (color_mask & 4) != 0, (color_mask & 8) != 0);
	}

	/* the cull mode names the winding to discard; FRONTFACE names the
	front winding */
	state_enable(&gl_state.cull_face, GL_CULL_FACE, rs[D3DRS_CULLMODE] != D3DCULL_NONE);
	if (rs[D3DRS_CULLMODE] != D3DCULL_NONE)
	{
		/* (where the vertex shader flips y in clip space, as without
		glClipControl, xgpu.h, which unlike desktop GL's upper-left clip
		origin also flips the winding, the front is the other winding) */
		GLenum front_face = (rs[D3DRS_FRONTFACE] == D3DFRONT_CCW) != (XGPU_GL_LEGACY != 0) ? GL_CCW : GL_CW;
		GLenum cull_mode = rs[D3DRS_CULLMODE] == rs[D3DRS_FRONTFACE] ? GL_FRONT : GL_BACK;

		if (gl_state.front_face != front_face)
		{
			gl_state.front_face = front_face;
			glFrontFace(front_face);
		}
		if (gl_state.cull_mode != cull_mode)
		{
			gl_state.cull_mode = cull_mode;
			glCullFace(cull_mode);
		}
	}
#ifndef HALO_GL_ES
	/* ES draws filled polygons only (wireframe is a debug mode) */
	{
		GLenum polygon_mode = rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? GL_LINE :
			rs[D3DRS_FILLMODE] == D3DFILL_POINT ? GL_POINT : GL_FILL;

		if (gl_state.polygon_mode != polygon_mode)
		{
			gl_state.polygon_mode = polygon_mode;
			glPolygonMode(GL_FRONT_AND_BACK, polygon_mode);
		}
	}
#endif

	/* D3DRS_ZBIAS is expressed in these states (D3DDevice_SetRenderState_ZBias) */
	state_enable(&gl_state.offset_fill, GL_POLYGON_OFFSET_FILL, rs[D3DRS_SOLIDOFFSETENABLE] != 0);
#ifndef HALO_GL_ES
	state_enable(&gl_state.offset_line, GL_POLYGON_OFFSET_LINE, rs[D3DRS_SOLIDOFFSETENABLE] != 0);
#endif
	if (rs[D3DRS_SOLIDOFFSETENABLE])
	{
		float offset[2];

		/* (the slope term is the depth's change across a pixel: a target
		drawn at several pixels to the game's unit has that many times less
		depth across each, so the factor is scaled by as much to keep the
		Xbox's bias; without it decals fight with the surface under them at
		high resolutions) */
		offset[0] = dword_to_float(rs[D3DRS_POLYGONOFFSETZSLOPESCALE]) * target_bias_scale();
		offset[1] = dword_to_float(rs[D3DRS_POLYGONOFFSETZOFFSET]);
		if (memcmp(gl_state.polygon_offset, offset, sizeof(offset)))
		{
			memcpy(gl_state.polygon_offset, offset, sizeof(offset));
			glPolygonOffset(offset[0], offset[1]);
		}
	}
}

#if defined(HALO_GL_ES) || defined(__APPLE__)
/* ES 3.0 and macOS's OpenGL 4.1 have no debug callback; debug.gl_debug
polls glGetError around each draw instead, reporting each distinct error a
few times */
static void gl_check_errors(const char *where)
{
	static int enabled = -1;
	static unsigned long reports;
	GLenum error;

	if (enabled < 0)
		enabled = config_boolean("debug.gl_debug");
	if (!enabled)
		return;
	while ((error = glGetError()) != GL_NO_ERROR)
	{
		if (reports++ < 200)
			platform_log("GL error %04x at %s (frame %lu)", (unsigned)error, where, device.frame);
	}
}
#else
#define gl_check_errors(where) ((void)0)
#endif

/* the uniforms of the latest draws, converted from these inputs; the serial
counts the conversions */
#ifdef HALO_HALO2
/* (three more - a Halo 3 model draw's fog quartered, the fog's enable and its table mode: h3_obj8.inc reads
fog_parameters.w) */
#define DRAW_UNIFORM_INPUT_COUNT (4 + 4 + 16 + 1 + 16 + 2 + 4 + 1 + 1 + 7 * D3DTSS_MAXSTAGES + 3)
#else
#define DRAW_UNIFORM_INPUT_COUNT (4 + 4 + 16 + 1 + 16 + 2 + 4 + 1 + 1 + 7 * D3DTSS_MAXSTAGES)
#endif

static DWORD draw_uniform_inputs[DRAW_UNIFORM_INPUT_COUNT];
static struct draw_uniforms draw_uniforms;
static unsigned long draw_uniforms_serial;

/* sets a program's uniform unless it already holds value */
static void uniform_vec4(GLint location, float *shadow, const float *value, int count)
{
	if (location < 0 || !memcmp(shadow, value, (size_t)count * 4 * sizeof(float)))
		return;
	memcpy(shadow, value, (size_t)count * 4 * sizeof(float));
	glUniform4fv(location, count, value);
}

static void uniform_float(GLint location, float *shadow, float value)
{
	if (location < 0 || !memcmp(shadow, &value, sizeof(value)))
		return;
	*shadow = value;
	glUniform1f(location, value);
}

/* Intel's graphics with Mesa's driver can hang the GPU in a long run of
draws with no pipeline flush between them, which the game's effects make
(hundreds of small draws in a row): the command streamer stops at a draw,
and the reset that follows takes the desktop's other programs with it.
Intel's workaround for a hang of this kind on their DG2 graphics
(Wa_16014538804) is a flush at least every 3 draws, which Mesa does not
apply to the others. A memory barrier is one (and only that: nothing
here writes images). (OpenGL 4.2's: macOS's 4.1 has none, and needs none.)
The hang that added it was most likely on Raptor Lake's graphics, Gen12
as DG2 is (the frame cap's note in sdl_platform.c, frame_interval_ns, was
written the same night for a hang of the same kind there); none was seen
on older graphics. By default the flush is for Gen12 and newer, and for
any Intel graphics intel_before_gen12 does not know, not for the older
ones it names. */
static void draw_flush(void)
{
#ifndef HALO_GL_ES
	if (device.flush_every && glMemoryBarrier && ++device.flush_draws >= device.flush_every)
	{
		device.flush_draws = 0;
		glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
	}
#endif
}

/* display.per_pixel_lighting: the model lighting programs' draws are lit for
each pixel (nv2a_psh.c model_lighting), from shaders of their own; read
again when a setting changes */
static BOOL per_pixel_lighting(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static BOOL enabled;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.per_pixel_lighting") != 0;
	}
	return enabled;
}

/* an OpenSauce map's model shader extensions for the model draws until the
next call (opensauce_shader_extensions.h): drawn by bgfx alone
(d3d8_bgfx.inl's bg_opensauce_model), never by OpenGL */
static struct
{
	BOOL active;
	struct opensauce_model_draw draw;
} xgpu_opensauce_model;

void xgpu_opensauce_model_draw(struct opensauce_model_draw const *draw)
{
	xgpu_opensauce_model.active = draw != NULL;
	if (draw)
		xgpu_opensauce_model.draw = *draw;
}

/* the same for an environment shader's lightmap draws: a BSP's directional
lightmaps (d3d8_bgfx.inl's bg_opensauce_lightmap) */
static struct
{
	BOOL active;
	struct opensauce_model_draw draw;
} xgpu_opensauce_lightmap;

void xgpu_opensauce_lightmap_draw(struct opensauce_model_draw const *draw)
{
	xgpu_opensauce_lightmap.active = draw != NULL;
	if (draw)
		xgpu_opensauce_lightmap.draw = *draw;
}

int xgpu_opensauce_model_supported(void)
{
#ifdef HALO_BGFX
	return xgpu_bgfx ? 1 : 0;
#else
	return 0;
#endif
}

/* the vertex constant register of each of the per-pixel lighting's
(XGPU_MODEL_LIGHT_COUNT) */
static unsigned long model_light_register(int light)
{
	return (unsigned long)(XGPU_VERTEX_CONSTANT_BIAS + (light ? -80 + light : -82));
}

static struct program_entry *prepare_draw(BOOL immediate)
{
	struct vertex_shader_object *program = current_program();
	struct nv2a_pixel_shader_key key;
	struct program_entry *entry;
	struct draw_uniforms uniforms;
	BOOL has_depth = FALSE;
	unsigned int plasma_mask;
	int stage;
#ifdef HALO_HALO2
	BOOL h3_quarter_fog = FALSE;
#endif

#ifdef HALO_CONSOLE_GL_LAYER
	/* (any draw in full ends a visibility test run: its state is what the
	run's draws keep; D3DDevice_End starts one again after a test's) */
	visibility_run.open = FALSE;
#endif
	if (!device.gl_ready || !program || !device.vertex_shader || !program->instructions)
	{
		stats.skipped_no_program++;
		draw_list_skip("no program");
		return NULL;
	}
	if (debug_skip_vertex_shader(program->id))
	{
		draw_list_skip("skip list");
		return NULL;
	}
	memset(&key, 0, sizeof(key));
	memcpy(key.combiner_state, D3D__RenderState, sizeof(key.combiner_state));
	/* constants are uniforms, not part of the program */
	memset(&key.combiner_state[D3DRS_PSCONSTANT0_0], 0, 16 * sizeof(DWORD));
	key.combiner_state[D3DRS_PSFINALCOMBINERCONSTANT0] = 0;
	key.combiner_state[D3DRS_PSFINALCOMBINERCONSTANT1] = 0;
	key.texture_modes = D3D__RenderState[D3DRS_PSTEXTUREMODES];
	key.mcc_bump_attenuation = mcc_environment_shader_active();
	key.hdr = hdr_draw_tag();
#ifdef HALO_HALO2
	/* a Halo 3 level's model draw with its light at a quarter: its colour times 4 (nv2a_psh.c; h3_object_light.c)
	- opaque, or blended over by its alpha; an additive draw is left as it is */
	extern int halo_h3_model_scale_draw;
	if (halo_h3_model_scale_draw && key.hdr == _xgpu_hdr_tag_none && (!D3D__RenderState[D3DRS_ALPHABLENDENABLE] ||
		(D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA && D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA)))
	{
		key.hdr = NUMBER_OF_XGPU_HDR_TAGS;
	}
#ifndef HALO_GL_ES
	if (halo_h3_sky_layer && key.hdr == _xgpu_hdr_tag_none)
		key.hdr = (unsigned char)H3_SKY_LAYER_DRAW_TAG();
#endif
#endif
	/* the textures before the targets: a render target the draw samples
	has its multisampled pixels resolved by a blit (render_target_resolve),
	which binds framebuffers of its own, and the back buffer can be both
	sampled and drawn into */
	bind_textures(&key, uniforms.texture_scale);
	if (!bind_targets(&has_depth))
	{
		stats.skipped_no_target++;
		draw_list_skip("no target");
		return NULL;
	}
	apply_raster_state(has_depth);
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		key.alpha_kill[stage] = D3D__TextureState[stage][D3DTSS_ALPHAKILL] == D3DTALPHAKILL_ENABLE;
		key.color_sign[stage] = (unsigned char)((D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28) & 0xf);
	}
	/* (only with the meter's blend: hud_hires.h, nv2a_pixel_shader_key) */
	key.coverage_alpha = key.coverage_alpha && D3D__RenderState[D3DRS_ALPHABLENDENABLE] &&
		D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_CONSTANTCOLOR &&
		D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_SRCALPHA;
	key.point_threshold = key.point_threshold && key.coverage_alpha;
	key.alpha_test_function = D3D__RenderState[D3DRS_ALPHATESTENABLE] ? D3D__RenderState[D3DRS_ALPHAFUNC] : 0;
#ifndef HALO_GL_ES
	/* (gl_SampleMask: ES has it only from 3.2) */
	if (target_samples > 1 && key.alpha_test_function && !D3D__RenderState[D3DRS_ALPHABLENDENABLE] &&
		XGPU_GL_SAMPLE_MASK)
		key.alpha_test_samples = (unsigned char)target_samples;
#endif
	key.fog_enable = D3D__RenderState[D3DRS_FOGENABLE] != 0;
	key.fog_table_mode = (unsigned char)D3D__RenderState[D3DRS_FOGTABLEMODE];
#ifdef HALO_GL_ES
	key.count_samples = device.visibility_test_active && xgpu_capabilities.atomic_counters;
#endif

	entry = HALO2_CUSTOM_PROGRAM(program, immediate);
#ifdef HALO_HALO2
	/* (the model final combiner blends the fog colour in before nv2a_psh.c's x4, so a
	tagged draw's fog colour is given at a quarter as its lights are - the translated program only: a custom one (h3_obj8.inc)
	is not scaled) */
	h3_quarter_fog = key.hdr == NUMBER_OF_XGPU_HDR_TAGS && !entry;
#endif
	/* the Light effects' lights of the draw (plasma_model_shader.c): drawn
	by shaders of their own while one lights it, the game's otherwise */
	plasma_mask = HALO2_ELSE(!entry, 1) && program->plasma_model && !program->plasma_lighting_failed ? plasma_model_lighting_mask() : 0;
	if (plasma_mask)
	{
		BOOL lit = program->lighting.lights && !program->lighting_failed && per_pixel_lighting();

		key.per_pixel_lighting = lit ? (unsigned char)program->lighting.lights : 0;
		key.plasma_model = (unsigned char)lit;
		entry = program_get(vertex_shader_get(program, immediate, lit, TRUE), fragment_shader_get(&key));
		if (!entry || entry->plasma_model_slots < 0)
		{
			platform_log("GPU: vertex shader %lu cannot be drawn with the Light effects here (refer to the shader "
				"log above): drawn without them", program->id);
			program->plasma_lighting_failed = TRUE;
			key.per_pixel_lighting = 0;
			key.plasma_model = 0;
			plasma_mask = 0;
			entry = NULL;
		}
	}
	if (!entry && program->lighting.lights && !program->lighting_failed && per_pixel_lighting())
	{
		key.per_pixel_lighting = (unsigned char)program->lighting.lights;
		entry = program_get(vertex_shader_get(program, immediate, TRUE, FALSE), fragment_shader_get(&key));
		if (!entry)
		{
			/* drawn as the vertex shader lights it instead (not at all,
			were it to fail too) */
			platform_log("GPU: vertex shader %lu cannot be lit for each pixel here (refer to the shader log above): "
				"lit for each vertex", program->id);
			program->lighting_failed = TRUE;
			key.per_pixel_lighting = 0;
		}
	}
	if (!entry)
		entry = program_get(vertex_shader_get(program, immediate, FALSE, FALSE), fragment_shader_get(&key));
	if (!entry)
	{
		stats.skipped_link++;
		draw_list_skip("shader failed");
		gl_check_errors("program");
		return NULL;
	}
#ifdef HALO_SHADER_PREP
	if (entry->noted != shader_prep_serial)
	{
		BOOL lit = key.per_pixel_lighting != 0;

		prep_note(&entry->noted, program, immediate, lit, plasma_mask != 0,
			has_depth && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE],
			immediate ? 0 : program->packed_mask_made[(immediate ? 1 : 0) + (lit ? 2 : 0) + (plasma_mask ? 4 : 0)], &key);
	}
#endif
	gl_check_errors("state");
	if (immediate)
		stats.immediate_draws++;
	else
		stats.draws++;
	draw_flush();
	state_program(entry->program);
	if (plasma_mask && entry->plasma_model_slots >= 0)
	{
		plasma_occlusion_bind_model(&entry->plasma_occlusion);
		glUniform2f(entry->plasma_model_slots, (plasma_mask & 1) ? 1.0f : 0.0f, (plasma_mask & 2) ? 1.0f : 0.0f);
	}
#ifdef HALO_GL_ES
	if (key.count_samples)
		glBindBufferRange(GL_ATOMIC_COUNTER_BUFFER, 0, device.visibility_counters,
			(GLintptr)(device.counter_active * sizeof(GLuint)), sizeof(GLuint));
#endif

	if (entry->constants >= 0 && entry->constants_serial != constants_serial)
	{
		unsigned long first = entry->constant_count, last = 0, index;

		if (entry->constants_serial == constants_checkpoint_serial &&
			constants_checkpoint_last < entry->constant_count)
		{
			if (constants_checkpoint_first <= constants_checkpoint_last)
			{
				first = constants_checkpoint_first;
				last = constants_checkpoint_last;
			}
		}
		else if (constants_serial - entry->constants_serial <= XGPU_VERTEX_CONSTANT_COUNT)
		{
			unsigned long long serial;

			for (serial = entry->constants_serial + 1; serial <= constants_serial; serial++)
			{
				index = constant_log[serial % CONSTANT_LOG_SIZE];
				if (index >= entry->constant_count)
					continue;
				if (first > index)
					first = index;
				if (last < index)
					last = index;
			}
		}
		else
		{
			for (index = 0; index < entry->constant_count; index++)
			{
				if (constant_serials[index] > entry->constants_serial)
				{
					if (first > index)
						first = index;
					last = index;
				}
			}
		}
		if (first < entry->constant_count)
		{
			if (entry->constants_consecutive)
				glUniform4fv(entry->constants + (GLint)first, (GLsizei)(last - first + 1), device.constants[first]);
			else
				glUniform4fv(entry->constants, XGPU_VERTEX_CONSTANT_COUNT, &device.constants[0][0]);
		}
		entry->constants_serial = constants_serial;
		constants_checkpoint_serial = constants_serial;
		constants_checkpoint_first = XGPU_VERTEX_CONSTANT_COUNT;
		constants_checkpoint_last = 0;
	}
	/* the lights of a draw lit for each pixel, from the same registers, when
	any of them changed since the program last had them */
	if (entry->model_lights >= 0 && entry->model_lights_serial != constants_serial)
	{
		int light;

		for (light = 0; light < XGPU_MODEL_LIGHT_COUNT; light++)
		{
			if (constant_serials[model_light_register(light)] > entry->model_lights_serial)
				break;
		}
		if (light < XGPU_MODEL_LIGHT_COUNT)
		{
			float lights[XGPU_MODEL_LIGHT_COUNT][4];

			for (light = 0; light < XGPU_MODEL_LIGHT_COUNT; light++)
				memcpy(lights[light], device.constants[model_light_register(light)], sizeof(lights[0]));
			glUniform4fv(entry->model_lights, XGPU_MODEL_LIGHT_COUNT, lights[0]);
		}
		entry->model_lights_serial = constants_serial;
	}

	/* the state the other uniforms come from: most draws share it with the
	draw before them, and so share its uniforms */
	{
		DWORD inputs[DRAW_UNIFORM_INPUT_COUNT];
		unsigned long count = 0;

		memcpy(&inputs[count], device.viewport_scale, sizeof(device.viewport_scale));
		count += 4;
		memcpy(&inputs[count], device.viewport_offset, sizeof(device.viewport_offset));
		count += 4;
		memcpy(&inputs[count], uniforms.texture_scale, sizeof(uniforms.texture_scale));
		count += 16;
		inputs[count++] = D3D__RenderState[D3DRS_POINTSIZE];
		for (stage = 0; stage < 8; stage++)
		{
			inputs[count++] = D3D__RenderState[D3DRS_PSCONSTANT0_0 + stage];
			inputs[count++] = D3D__RenderState[D3DRS_PSCONSTANT1_0 + stage];
		}
		inputs[count++] = D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT0];
		inputs[count++] = D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT1];
		inputs[count++] = D3D__RenderState[D3DRS_FOGCOLOR];
		inputs[count++] = D3D__RenderState[D3DRS_FOGSTART];
		inputs[count++] = D3D__RenderState[D3DRS_FOGEND];
		inputs[count++] = D3D__RenderState[D3DRS_FOGDENSITY];
		inputs[count++] = D3D__RenderState[D3DRS_ALPHAREF];
		inputs[count++] = (DWORD)UI_OFFSET;
#ifdef HALO_HALO2
		inputs[count++] = (DWORD)h3_quarter_fog;
		inputs[count++] = D3D__RenderState[D3DRS_FOGENABLE];
		inputs[count++] = D3D__RenderState[D3DRS_FOGTABLEMODE];
#endif
		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		{
			DWORD *state = D3D__TextureState[stage];

			inputs[count++] = state[D3DTSS_BUMPENVMAT00];
			inputs[count++] = state[D3DTSS_BUMPENVMAT01];
			inputs[count++] = state[D3DTSS_BUMPENVMAT10];
			inputs[count++] = state[D3DTSS_BUMPENVMAT11];
			inputs[count++] = state[D3DTSS_BUMPENVLSCALE];
			inputs[count++] = state[D3DTSS_BUMPENVLOFFSET];
			inputs[count++] = state[D3DTSS_MIPMAPLODBIAS];
		}
		if (!draw_uniforms_serial || !words_equal(inputs, draw_uniform_inputs, sizeof(inputs)))
		{
			struct draw_uniforms *converted = &draw_uniforms;

			memcpy(draw_uniform_inputs, inputs, sizeof(inputs));
			draw_uniforms_serial++;
			memcpy(converted->viewport_scale, device.viewport_scale, sizeof(converted->viewport_scale));
			memcpy(converted->viewport_offset, device.viewport_offset, sizeof(converted->viewport_offset));
			memcpy(converted->texture_scale, uniforms.texture_scale, sizeof(converted->texture_scale));
			converted->point_size = D3D__RenderState[D3DRS_POINTSIZE] ?
				dword_to_float(D3D__RenderState[D3DRS_POINTSIZE]) : 1.0f;
			for (stage = 0; stage < 8; stage++)
			{
				color_to_vec4(D3D__RenderState[D3DRS_PSCONSTANT0_0 + stage], converted->ps_c0[stage]);
				color_to_vec4(D3D__RenderState[D3DRS_PSCONSTANT1_0 + stage], converted->ps_c1[stage]);
			}
			color_to_vec4(D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT0], converted->ps_final_c0);
			color_to_vec4(D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT1], converted->ps_final_c1);
			color_to_vec4(D3D__RenderState[D3DRS_FOGCOLOR], converted->fog_color);
			converted->fog_parameters[0] = dword_to_float(D3D__RenderState[D3DRS_FOGSTART]);
			converted->fog_parameters[1] = dword_to_float(D3D__RenderState[D3DRS_FOGEND]);
			converted->fog_parameters[2] = dword_to_float(D3D__RenderState[D3DRS_FOGDENSITY]);
			converted->fog_parameters[3] = 0.0f;
#ifdef HALO_HALO2
			/* (fog_parameters.w, which the translated programs do not read - 0 no fog, else 1 + the table mode, for
			h3_obj8.inc's program, which fogs as the final combiner does) */
			if (D3D__RenderState[D3DRS_FOGENABLE])
				converted->fog_parameters[3] = 1.0f + (float)D3D__RenderState[D3DRS_FOGTABLEMODE];
			if (h3_quarter_fog)
			{
				converted->fog_color[0] *= 0.25f;
				converted->fog_color[1] *= 0.25f;
				converted->fog_color[2] *= 0.25f;
			}
#endif
			converted->alpha_reference = (float)(D3D__RenderState[D3DRS_ALPHAREF] & 0xff);
			for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
			{
				DWORD *state = D3D__TextureState[stage];

				converted->bump_matrix[stage][0] = dword_to_float(state[D3DTSS_BUMPENVMAT00]);
				converted->bump_matrix[stage][1] = dword_to_float(state[D3DTSS_BUMPENVMAT01]);
				converted->bump_matrix[stage][2] = dword_to_float(state[D3DTSS_BUMPENVMAT10]);
				converted->bump_matrix[stage][3] = dword_to_float(state[D3DTSS_BUMPENVMAT11]);
				converted->bump_luminance[stage][0] = dword_to_float(state[D3DTSS_BUMPENVLSCALE]);
				converted->bump_luminance[stage][1] = dword_to_float(state[D3DTSS_BUMPENVLOFFSET]);
				converted->bump_luminance[stage][2] = converted->bump_luminance[stage][3] = 0.0f;
				converted->texture_lod_bias[stage] = dword_to_float(state[D3DTSS_MIPMAPLODBIAS]);
			}
			converted->screen_offset = (float)UI_OFFSET;
		}
	}
	/* and a program that has had them since needs none of them */
	if (entry->uniforms_serial == draw_uniforms_serial)
		return HALO2_ELSE(halo2_custom_uniforms_then(entry), entry);
	entry->uniforms_serial = draw_uniforms_serial;
	uniform_vec4(entry->viewport_scale, entry->uniforms.viewport_scale, draw_uniforms.viewport_scale, 1);
	uniform_vec4(entry->viewport_offset, entry->uniforms.viewport_offset, draw_uniforms.viewport_offset, 1);
	uniform_float(entry->point_size, &entry->uniforms.point_size, draw_uniforms.point_size);
	uniform_vec4(entry->ps_c0, entry->uniforms.ps_c0[0], draw_uniforms.ps_c0[0], 8);
	uniform_vec4(entry->ps_c1, entry->uniforms.ps_c1[0], draw_uniforms.ps_c1[0], 8);
	uniform_vec4(entry->ps_final_c0, entry->uniforms.ps_final_c0, draw_uniforms.ps_final_c0, 1);
	uniform_vec4(entry->ps_final_c1, entry->uniforms.ps_final_c1, draw_uniforms.ps_final_c1, 1);
	uniform_vec4(entry->fog_color, entry->uniforms.fog_color, draw_uniforms.fog_color, 1);
	uniform_vec4(entry->fog_parameters, entry->uniforms.fog_parameters, draw_uniforms.fog_parameters, 1);
	uniform_float(entry->alpha_reference, &entry->uniforms.alpha_reference, draw_uniforms.alpha_reference);
	uniform_vec4(entry->bump_matrix, entry->uniforms.bump_matrix[0], draw_uniforms.bump_matrix[0], 4);
	uniform_vec4(entry->bump_luminance, entry->uniforms.bump_luminance[0], draw_uniforms.bump_luminance[0], 4);
	uniform_vec4(entry->texture_scale, entry->uniforms.texture_scale[0], draw_uniforms.texture_scale[0], 4);
	uniform_float(entry->screen_offset, &entry->uniforms.screen_offset, draw_uniforms.screen_offset);
	uniform_vec4(entry->texture_lod_bias, entry->uniforms.texture_lod_bias, draw_uniforms.texture_lod_bias, 1);
	HALO2_CUSTOM_UNIFORMS(entry) return entry;
}

/* ---------- tracing (debug.gpu_trace_frame) */

#ifndef HALO_CONSOLE_NO_GPU_TRACE
static BOOL trace_frame(void)
{
	static long frame = -2;

	if (frame == -2)
		frame = config_integer("debug.gpu_trace_frame");
	return frame >= 0 && device.frame == (unsigned long)frame;
}

static void trace_draw(const char *kind, D3DPRIMITIVETYPE type, unsigned long count, const float *first_vertex)
{
	struct vertex_shader_object *program;
	DWORD *rs = D3D__RenderState;

	if (!trace_frame())
		return;
	program = current_program();
	platform_log("%s type %d count %lu vs %lu (decl %lu) vp %lu,%lu %lux%lu z%.2f-%.2f zen %lu zw %lu zf %lx blend %lu %lx/%lx cull %lx cw %08lx tm %05lx cc %lx fin %08lx/%08lx at %lu/%lx",
		kind, type, count, program ? program->id : 0, device.vertex_shader ? device.vertex_shader->id : 0,
		device.viewport.X, device.viewport.Y, device.viewport.Width, device.viewport.Height,
		device.viewport.MinZ, device.viewport.MaxZ, rs[D3DRS_ZENABLE], rs[D3DRS_ZWRITEENABLE], rs[D3DRS_ZFUNC],
		rs[D3DRS_ALPHABLENDENABLE], rs[D3DRS_SRCBLEND], rs[D3DRS_DESTBLEND], rs[D3DRS_CULLMODE],
		rs[D3DRS_COLORWRITEENABLE], rs[D3DRS_PSTEXTUREMODES], rs[D3DRS_PSCOMBINERCOUNT],
		rs[D3DRS_PSFINALCOMBINERINPUTSABCD], rs[D3DRS_PSFINALCOMBINERINPUTSEFG],
		rs[D3DRS_ALPHATESTENABLE], rs[D3DRS_ALPHAFUNC]);
	{
		int stage;

		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		{
			D3DBaseTexture *texture = device.textures[stage];
			struct xgpu_texture_description description;

			if (!texture || !((D3D__RenderState[D3DRS_PSTEXTUREMODES] >> (5 * stage)) & 0x1f))
				continue;
			xgpu_texture_describe(texture->Format, texture->Size, &description);
			platform_log("    t%d: data %08lx format %08lx size %08lx -> fmt %02lx %lux%lux%lu levels %lu linear %d cube %d rt %d min %lu mip %lu bias %g maxmip %lu",
				stage, texture->Data, texture->Format, texture->Size, description.format, description.width,
				description.height, description.depth, description.levels, description.linear, description.cube_map,
				xgpu_render_target_find(texture->Data) != NULL, D3D__TextureState[stage][D3DTSS_MINFILTER],
				D3D__TextureState[stage][D3DTSS_MIPFILTER], dword_to_float(D3D__TextureState[stage][D3DTSS_MIPMAPLODBIAS]),
				D3D__TextureState[stage][D3DTSS_MAXMIPLEVEL]);
		}
	}
	platform_log("    offset enable %lu slope %g offset %g zbias %ld stencil %lu func %lx ref %lx mask %lx write %lx ops %lx/%lx/%lx",
		rs[D3DRS_SOLIDOFFSETENABLE], dword_to_float(rs[D3DRS_POLYGONOFFSETZSLOPESCALE]),
		dword_to_float(rs[D3DRS_POLYGONOFFSETZOFFSET]), (long)rs[D3DRS_ZBIAS], rs[D3DRS_STENCILENABLE],
		rs[D3DRS_STENCILFUNC], rs[D3DRS_STENCILREF], rs[D3DRS_STENCILMASK], rs[D3DRS_STENCILWRITEMASK],
		rs[D3DRS_STENCILFAIL], rs[D3DRS_STENCILZFAIL], rs[D3DRS_STENCILPASS]);
	if (config_boolean("debug.gpu_trace_constants"))
	{
		int constant;

		for (constant = 0; constant < XGPU_VERTEX_CONSTANT_COUNT; constant++)
		{
			const float *value = device.constants[constant];

			if (value[0] || value[1] || value[2] || value[3])
				platform_log("    c[%d] = %g %g %g %g", constant, value[0], value[1], value[2], value[3]);
		}
	}
	if (device.vertex_shader)
	{
		unsigned long index;

		for (index = 0; index < device.vertex_shader->element_count; index++)
		{
			const struct vertex_element *element = &device.vertex_shader->elements[index];

			platform_log("    decl v%lu: stream %lu offset %lu type %02lx", (unsigned long)element->reg,
				(unsigned long)element->stream, (unsigned long)element->offset, (unsigned long)element->type);
		}
		for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		{
			const float *value = device.attributes[index];

			if (value[0] || value[1] || value[2] || value[3] != 1.0f)
				platform_log("    current v%lu = %g %g %g %g", index, value[0], value[1], value[2], value[3]);
		}
	}
	if (first_vertex)
	{
		int reg;

		for (reg = 0; reg < XGPU_VERTEX_ATTRIBUTE_COUNT; reg++)
		{
			const float *v = first_vertex + reg * 4;

			if (v[0] || v[1] || v[2] || v[3] != 1.0f)
				platform_log("    v%d = %g %g %g %g", reg, v[0], v[1], v[2], v[3]);
		}
	}
}
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
/* ---------- the draw list (debug.gpu_draw_list's draw_list command, and
debug.gpu_trace_frame)

One frame's draws and clears, a line each, in the order the game handed
them over, with what the renderer did with each: drawn, or left out and
why. OpenGL and bgfx write it in the same form from the same Direct3D
state, so two lists of the same camera spot (debug_camera_load) differ only
where the renderers did, or where the game drew something else:

    python3 tools/draw_hash.py lists draw-list-opengl.txt draw-list-bgfx.txt

names the first draw that differs. A line:

    <op> <kind> <primitive> prims <n> vs <id> <code> ps <combiners> t<stage> <format> <w>x<h> <pixels> ...
    rt <format> <w>x<h> ds <w>x<h> vp <x>,<y> <w>x<h> z ... blend ... at ... cull ... fill ... -> drawn

(one line). code, combiners and pixels are hashes of the vertex shader's
instructions, the pixel shader's combiner stages without their constants
(draw_hash.h's) and the texture's pixels (debug.draw_hash's), so two runs
agree on them wherever their memory is laid out differently. Lines that
start with # are a renderer's own notes (bgfx's views and their times) and
are not compared. The list goes to the logs folder, draw-list-<name>.txt;
nothing is done for it unless asked. */

#ifndef HALO_CONSOLE_NO_DRAW_HASH
static uint64_t draw_hash_texture_pixels(const D3DBaseTexture *texture);
#endif
/* (the game's: the list's tick) */
unsigned char game_time_initialized(void);
long game_time_get(void);

static struct
{
	/* asked for (xgpu_draw_list_request): the next frame is written */
	BOOL wanted;
	/* its frame's draws are being written; the file stays open a frame more
	for bgfx's times of it */
	BOOL listing;
	FILE *file;
	char name[64];
	char path[1024];
	unsigned long frame, operations, skipped;
	/* the draw in hand, described before the renderer has it */
	char line[1536];
	/* bgfx's view last noted (bg_view_set) */
	long view;
#ifdef HALO_HALO2
	/* HALO_RENDER_DRAWLOG: the frame is described into memory (text
	and JSON lines) and kept only if it is one asked for */
	BOOL logging;
	FILE *json;
	char *text_buffer, *json_buffer;
	size_t text_size, json_size;
	char json_line[3072];
#endif
} draw_list;
#ifdef HALO_HALO2
static void draw_log_json_describe(const char *kind, D3DPRIMITIVETYPE type, unsigned long count);
static BOOL draw_log_arm(void);
static void draw_log_frame_start(void);
static void draw_log_frame_end(void);
/* the per-draw log's labels: set by the engine's draw code
(HALO2_DRAW_LABEL) and kept until the next */
static struct
{
	char pass[40];
	const void *shader;
	char shader_json[900];
	char model_json[1600];
	unsigned long pass_set_at;
	char shot[72];
	long armed_tick;
} draw_log;
#endif



static const char *draw_list_renderer(void)
{
#ifdef HALO_BGFX
	if (bg_active())
		return "bgfx";
#endif
#ifdef HALO_VULKAN
	if (vk_active())
		return "vulkan";
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
		return "native";
#endif
	return "opengl";
}

/* the draw_list command (hs.c): the next frame's list, to
draw-list-<name>.txt in the logs folder (draw-list-<renderer>-<frame>.txt
without a name); what to answer */
const char *xgpu_draw_list_request(const char *name)
{
	static char answer[1200];
	unsigned long length = 0;

	if (!config_boolean("debug.gpu_draw_list"))
		return "draw_list needs debug.gpu_draw_list = true in config.toml (or HALO_GPU_DRAW_LIST=1)";
	for (; name && *name && length + 1 < sizeof(draw_list.name); name++)
	{
		char c = *name;

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')
			draw_list.name[length++] = c;
	}
	draw_list.name[length] = 0;
	draw_list.wanted = TRUE;
	snprintf(answer, sizeof(answer), "the next frame's draws go to %s/draw-list-%s.txt",
		platform_folder(_port_folder_logs), length ? draw_list.name : "<renderer>-<frame>");
	return answer;
}

/* at a frame's start (D3DDevice_Present, after the last): the list opened
if it is asked for, or debug.gpu_trace_frame names this frame */
static void draw_list_frame_start(void)
{
	static long trace = -2;

#ifdef HALO_HALO2
	if (!draw_list.file && draw_log_arm())
	{
		draw_log_frame_start();
		return;
	}
#endif

	if (trace == -2)
		trace = config_integer("debug.gpu_trace_frame");
	if (draw_list.file || (!draw_list.wanted && !(trace >= 0 && device.frame == (unsigned long)trace)))
		return;
	draw_list.wanted = FALSE;
	if (!*draw_list.name)
		snprintf(draw_list.name, sizeof(draw_list.name), "%s-%lu", draw_list_renderer(), device.frame);
	snprintf(draw_list.path, sizeof(draw_list.path), "%s/draw-list-%s.txt", platform_folder(_port_folder_logs),
		draw_list.name);
	*draw_list.name = 0;
	draw_list.file = fopen(draw_list.path, "w");
	if (!draw_list.file)
	{
		platform_log("draw list: cannot write %s", draw_list.path);
		return;
	}
	draw_list.listing = TRUE;
	draw_list.frame = device.frame;
	draw_list.operations = draw_list.skipped = 0;
	draw_list.view = -1;
	fprintf(draw_list.file, "# draw list: frame %lu, tick %ld, renderer %s\n", device.frame,
		(long)(game_time_initialized() ? game_time_get() : -1), draw_list_renderer());
#ifdef HALO_BGFX
	if (bg_active())
		bg_draw_list_frame(0);
#endif
}

/* at its end (D3DDevice_Present, once the renderer has the frame), and
bgfx's a frame later (its times of a frame come with the next) */
static void draw_list_frame_end(void)
{
	if (!draw_list.file)
		return;
#ifdef HALO_HALO2
	if (draw_list.logging)
	{
		draw_log_frame_end();
		return;
	}
#endif
	if (draw_list.listing)
	{
		draw_list.listing = FALSE;
		fprintf(draw_list.file, "# %lu operations, %lu left out\n", draw_list.operations, draw_list.skipped);
#ifdef HALO_BGFX
		if (bg_active())
		{
			bg_draw_list_frame(1);
			return;
		}
#endif
	}
#ifdef HALO_BGFX
	else if (bg_active())
		bg_draw_list_frame(2);
#endif
	fclose(draw_list.file);
	draw_list.file = NULL;
	platform_log("draw list: frame %lu, %lu operations (%lu left out), in %s", draw_list.frame,
		draw_list.operations, draw_list.skipped, draw_list.path);
}

static unsigned long draw_list_primitives(D3DPRIMITIVETYPE type, unsigned long count)
{
	switch (type)
	{
	case D3DPT_POINTLIST: return count;
	case D3DPT_LINELIST: return count / 2;
	case D3DPT_LINELOOP: return count;
	case D3DPT_LINESTRIP: return count > 1 ? count - 1 : 0;
	case D3DPT_TRIANGLELIST: return count / 3;
	case D3DPT_TRIANGLESTRIP:
	case D3DPT_TRIANGLEFAN:
	case D3DPT_POLYGON: return count > 2 ? count - 2 : 0;
	case D3DPT_QUADLIST: return count / 4;
	case D3DPT_QUADSTRIP: return count > 3 ? (count - 2) / 2 : 0;
	default: return 0;
	}
}

static const char *draw_list_compare(DWORD function)
{
	static const char *const names[] = { "never", "less", "equal", "lessequal", "greater", "notequal",
		"greaterequal", "always" };

	return function >= D3DCMP_NEVER && function <= D3DCMP_ALWAYS ? names[function - D3DCMP_NEVER] : "?";
}

static int draw_list_print(int used, const char *format, ...)
{
	va_list arguments;
	int written;

	if (used < 0 || used >= (int)sizeof(draw_list.line))
		return used;
	va_start(arguments, format);
	written = vsnprintf(draw_list.line + used, sizeof(draw_list.line) - (size_t)used, format, arguments);
	va_end(arguments);
	return written < 0 ? used : used + written;
}

/* the target, viewport and states, as the draw and clear lines end */
static int draw_list_targets(int used)
{
	unsigned long width = 0, height = 0;
	BOOL depth;

	if (device.render_target)
	{
		surface_dimensions(device.render_target, &width, &height, &depth);
		used = draw_list_print(used, " rt %02lx %lux%lu", (unsigned long)((device.render_target->Format >>
			D3DFORMAT_FORMAT_SHIFT) & 0xff), width, height);
	}
	else
		used = draw_list_print(used, " rt -");
	if (device.depth_stencil)
	{
		surface_dimensions(device.depth_stencil, &width, &height, &depth);
		used = draw_list_print(used, " ds %lux%lu", width, height);
	}
	else
		used = draw_list_print(used, " ds -");
	return draw_list_print(used, " vp %lu,%lu %lux%lu z %g-%g", (unsigned long)device.viewport.X,
		(unsigned long)device.viewport.Y, (unsigned long)device.viewport.Width, (unsigned long)device.viewport.Height,
		device.viewport.MinZ, device.viewport.MaxZ);
}

/* a draw, before the renderer has it: kind "draw", "indexed" or "immediate" */
static void draw_list_describe(const char *kind, D3DPRIMITIVETYPE type, unsigned long count)
{
	static const char *const primitives[] = { "?", "points", "lines", "lineloop", "linestrip", "triangles",
		"tristrip", "trifan", "quads", "quadstrip", "polygon" };
	const struct vertex_shader_object *program = current_program();
	DWORD *rs = D3D__RenderState;
	uint32_t combiners[DRAW_HASH_PS_STATES];
	uint64_t hash;
	int used, stage;

	draw_list_skipped = NULL;
#ifdef HALO_HALO2
	if (draw_list.logging)
		draw_log_json_describe(kind, type, count);
#endif
	used = draw_list_print(0, "%04lu %s %s prims %lu", draw_list.operations, kind,
		type > 0 && type < D3DPT_MAX ? primitives[type] : "?", draw_list_primitives(type, count));
	if (program && program->instructions)
		used = draw_list_print(used, " vs %lu %08lx", program->id, (unsigned long)(draw_hash_bytes(DRAW_HASH_SEED,
			program->instructions, program->instruction_count * 4 * sizeof(DWORD)) & 0xffffffffUL));
	else
		used = draw_list_print(used, " vs -");
	/* (the pixel shader: its combiner stages, the constants left out, which
	are its inputs, as the renderers' keys leave them out) */
	draw_hash_canonical_combiners((const uint32_t *)rs, combiners);
	memset(&combiners[DRAW_HASH_PS_CONSTANT0], 0, 8 * sizeof(uint32_t));
	memset(&combiners[DRAW_HASH_PS_CONSTANT1], 0, 8 * sizeof(uint32_t));
	combiners[DRAW_HASH_PS_FINAL_CONSTANT0] = combiners[DRAW_HASH_PS_FINAL_CONSTANT1] = 0;
	hash = draw_hash_word(draw_hash_bytes(DRAW_HASH_SEED, combiners, sizeof(combiners)), rs[D3DRS_PSTEXTUREMODES]);
	used = draw_list_print(used, " ps %08lx", (unsigned long)(hash & 0xffffffffUL));
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		const D3DBaseTexture *texture = device.textures[stage];
		struct xgpu_texture_description description;
		unsigned long mode = stage_texture_mode(stage);

		if (!mode || !texture || !texture->Data)
			continue;
		xgpu_texture_describe(texture->Format, texture->Size, &description);
		used = draw_list_print(used, " t%d %02lx %lux%lu", stage, (unsigned long)description.format,
			description.width, description.height);
		/* (a render target: each renderer keeps its own) */
		if (xgpu_render_target_find(texture->Data)
#ifdef HALO_BGFX
			|| (bg_active() && bg_target_find(texture->Data))
#endif
			)
		{
			used = draw_list_print(used, " target");
		}
		else if (texture->Data == 0xffffffffUL)
			used = draw_list_print(used, " mcc");
#ifdef HALO_HALO2
		/* (the per-draw log describes every frame: no pixel hash) */
		else if (draw_list.logging)
			used = draw_list_print(used, " @%08lx", (unsigned long)texture->Data);
#endif
		else
#ifndef HALO_CONSOLE_NO_DRAW_HASH
			used = draw_list_print(used, " %08lx", (unsigned long)(draw_hash_texture_pixels(texture) & 0xffffffffUL));
#else
			used = draw_list_print(used, " @%08lx", (unsigned long)texture->Data);
#endif
	}
	used = draw_list_targets(used);
	if (rs[D3DRS_ZENABLE])
		used = draw_list_print(used, " depth %s%s", draw_list_compare(rs[D3DRS_ZFUNC]),
			rs[D3DRS_ZWRITEENABLE] ? "+write" : "");
	else
		used = draw_list_print(used, " depth off");
	if (rs[D3DRS_ALPHABLENDENABLE])
		used = draw_list_print(used, " blend %lx/%lx/%lx", (unsigned long)rs[D3DRS_SRCBLEND],
			(unsigned long)rs[D3DRS_DESTBLEND], (unsigned long)rs[D3DRS_BLENDOP]);
	else
		used = draw_list_print(used, " blend off");
	if (rs[D3DRS_ALPHATESTENABLE])
		used = draw_list_print(used, " at %s %lu", draw_list_compare(rs[D3DRS_ALPHAFUNC]),
			(unsigned long)rs[D3DRS_ALPHAREF]);
	else
		used = draw_list_print(used, " at off");
	if (rs[D3DRS_STENCILENABLE])
		used = draw_list_print(used, " stencil %s %lu", draw_list_compare(rs[D3DRS_STENCILFUNC]),
			(unsigned long)rs[D3DRS_STENCILREF]);
	used = draw_list_print(used, " write %lx cull %s fill %s%s%s", (unsigned long)rs[D3DRS_COLORWRITEENABLE],
		rs[D3DRS_CULLMODE] == D3DCULL_CW ? "cw" : rs[D3DRS_CULLMODE] == D3DCULL_CCW ? "ccw" : "none",
		rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? "wire" : rs[D3DRS_FILLMODE] == D3DFILL_POINT ? "point" : "solid",
		rs[D3DRS_SOLIDOFFSETENABLE] ? " offset" : "", rs[D3DRS_FOGENABLE] ? " fog" : "");
	(void)used;
}

/* a clear, before the renderer has it */
static void draw_list_describe_clear(DWORD count, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	int used;

	draw_list_skipped = NULL;
	used = draw_list_print(0, "%04lu clear flags %lx color %08lx z %g stencil %lu rects %lu", draw_list.operations,
		(unsigned long)flags, (unsigned long)color, z, (unsigned long)stencil, (unsigned long)count);
	(void)draw_list_targets(used);
}

/* the line, with what the renderer did (empty: nothing to draw) */
static void draw_list_finish(BOOL empty)
{
#ifdef HALO_HALO2
	if (draw_list.logging)
	{
		fprintf(draw_list.json, "%s,\"result\":\"%s%s%s\"}\n", draw_list.json_line, empty ? "empty" : draw_list_skipped ? "skipped (" :
			"drawn", !empty && draw_list_skipped ? draw_list_skipped : "", !empty && draw_list_skipped ? ")" : "");
		fprintf(draw_list.file, "%s | %s %s\n", draw_list.line, draw_log.pass, draw_log.shader_json);
		if (!empty && draw_list_skipped)
			draw_list.skipped++;
		draw_list.operations++;
		return;
	}
#endif
	fprintf(draw_list.file, "%s -> %s%s%s\n", draw_list.line, empty ? "empty" : draw_list_skipped ? "skipped (" :
		"drawn", !empty && draw_list_skipped ? draw_list_skipped : "", !empty && draw_list_skipped ? ")" : "");
	if (!empty && draw_list_skipped)
		draw_list.skipped++;
	draw_list.operations++;
}

#ifdef HALO_HALO2

void h3_draw_shader_describe(void const *shader, char *out, size_t size);
struct render_lighting;
void h3_draw_model_describe(long model_index, struct render_lighting const *lighting, unsigned long flags, int first_person,
	char *out, size_t size);

void xgpu_draw_label(char const *pass, void const *shader)
{
	if (!draw_list.logging)
		return;
	snprintf(draw_log.pass, sizeof(draw_log.pass), "%s", pass ? pass : "");
	draw_log.pass_set_at = draw_list.operations;
	if (shader != draw_log.shader || !shader)
	{
		draw_log.shader = shader;
		if (shader)
			h3_draw_shader_describe(shader, draw_log.shader_json, sizeof(draw_log.shader_json));
		else
			snprintf(draw_log.shader_json, sizeof(draw_log.shader_json), "\"material\":null");
	}
	/* (an object's model stays named through its own draws: model, model_environment, transparent) */
	if (pass && strcmp(pass, "model") && strcmp(pass, "model_environment") && strcmp(pass, "transparent"))
		draw_log.model_json[0] = 0;
}

void xgpu_draw_label_model(long model_index, void const *lighting, unsigned long flags, int first_person)
{
	if (!draw_list.logging)
		return;
	h3_draw_model_describe(model_index, (struct render_lighting const *)lighting, flags, first_person, draw_log.model_json,
		sizeof(draw_log.model_json));
}

/* a record that is not a draw: a pass the engine draws itself (h3_frame.c's composite), with its constants */
void xgpu_draw_log_note(char const *pass, char const *members)
{
	if (!draw_list.logging)
		return;
	fprintf(draw_list.json, "{\"i\":%lu,\"kind\":\"note\",\"pass\":\"%s\",%s}\n", draw_list.operations, pass ? pass : "",
		members ? members : "\"consts\":{}");
	fprintf(draw_list.file, "%04lu note %s %s\n", draw_list.operations, pass ? pass : "", members ? members : "");
}

/* (d3d8_gl.c's Present, as a named test shot is written) */
static void draw_log_shot(const char *name)
{
	if (draw_list.logging)
		snprintf(draw_log.shot, sizeof(draw_log.shot), "%s", name ? name : "");
}

static const char *draw_log_format_name(unsigned long format)
{
	switch (format)
	{
	case 0: return "L8";
	case 2: return "1555";
	case 4: return "4444";
	case 5: return "565";
	case 6: return "8888";
	case 7: return "x888";
	case 11: return "P8";
	case 12: return "DXT1";
	case 14: return "DXT3";
	case 15: return "DXT5";
	case 18: return "LIN_8888";
	case 25: return "A8";
	case 26: return "A8L8";
	case 30: return "LIN_x888";
	case 40: return "V8U8";
	default: return NULL;
	}
}

static const char *draw_log_blend_factor(DWORD factor)
{
	switch (factor)
	{
	case D3DBLEND_ZERO: return "zero";
	case D3DBLEND_ONE: return "one";
	case D3DBLEND_SRCCOLOR: return "src";
	case D3DBLEND_INVSRCCOLOR: return "1-src";
	case D3DBLEND_SRCALPHA: return "srcA";
	case D3DBLEND_INVSRCALPHA: return "1-srcA";
	case D3DBLEND_DESTALPHA: return "dstA";
	case D3DBLEND_INVDESTALPHA: return "1-dstA";
	case D3DBLEND_DESTCOLOR: return "dst";
	case D3DBLEND_INVDESTCOLOR: return "1-dst";
	default: return "?";
	}
}

/* HALO_RENDER_DRAWLOG: "shots" (every frame that writes a named test shot, @shot NAME) or ticks "T[,T...]" (the
first frame drawn once the game's update count reaches each); at a frame's start: whether this frame is described */
static BOOL draw_log_arm(void)
{
	static int mode = -1;
	static long ticks[64];
	static int tick_count, next;
	const char *value;
	long now;

	if (mode < 0)
	{
		value = getenv("HALO_RENDER_DRAWLOG");
		mode = 0;
		if (value && !strcmp(value, "shots"))
			mode = 1;
		else if (value && *value)
		{
			const char *p = value;

			mode = 2;
			while (*p && tick_count < 64)
			{
				char *end;
				long t = strtol(p, &end, 10);

				if (end == p)
					break;
				ticks[tick_count++] = t;
				p = *end ? end + 1 : end;
			}
		}
	}
	if (mode == 1)
	{
		draw_log.armed_tick = -1;
		return TRUE;
	}
	if (mode != 2 || next >= tick_count || !game_time_initialized())
		return FALSE;
	now = (long)game_time_get();
	if (now < ticks[next])
		return FALSE;
	draw_log.armed_tick = ticks[next];
	while (next < tick_count && ticks[next] <= now)
		next++;
	return TRUE;
}

#ifdef _WIN32
/* (Windows has no open_memstream: a temporary file, read back into the
buffer when it closes) */
static FILE *draw_log_stream_open(char **buffer, size_t *size)
{
	(void)buffer;
	(void)size;
	return tmpfile();
}

static void draw_log_stream_close(FILE *file, char **buffer, size_t *size)
{
	long length;

	*buffer = NULL;
	*size = 0;
	if (!file)
		return;
	fflush(file);
	length = ftell(file);
	if (length > 0 && (*buffer = malloc((size_t)length)) != NULL)
	{
		rewind(file);
		*size = fread(*buffer, 1, (size_t)length, file);
	}
	fclose(file);
}
#else
#define draw_log_stream_open open_memstream

static void draw_log_stream_close(FILE *file, char **buffer, size_t *size)
{
	(void)buffer;
	(void)size;
	if (file)
		fclose(file);
}
#endif

static void draw_log_frame_start(void)
{
	draw_list.text_buffer = draw_list.json_buffer = NULL;
	draw_list.text_size = draw_list.json_size = 0;
	draw_list.file = draw_log_stream_open(&draw_list.text_buffer, &draw_list.text_size);
	draw_list.json = draw_log_stream_open(&draw_list.json_buffer, &draw_list.json_size);
	if (!draw_list.file || !draw_list.json)
	{
		draw_log_stream_close(draw_list.file, &draw_list.text_buffer, &draw_list.text_size);
		draw_log_stream_close(draw_list.json, &draw_list.json_buffer, &draw_list.json_size);
		free(draw_list.text_buffer);
		free(draw_list.json_buffer);
		draw_list.file = draw_list.json = NULL;
		return;
	}
	draw_list.logging = TRUE;
	draw_list.listing = TRUE;
	draw_list.frame = device.frame;
	draw_list.operations = draw_list.skipped = 0;
	draw_list.view = -1;
	draw_log.pass[0] = draw_log.shot[0] = draw_log.model_json[0] = 0;
	draw_log.shader = NULL;
	snprintf(draw_log.shader_json, sizeof(draw_log.shader_json), "\"material\":null");
	fprintf(draw_list.file, "# draw log: frame %lu, tick %ld, renderer %s\n", device.frame,
		(long)(game_time_initialized() ? game_time_get() : -1), draw_list_renderer());
	fprintf(draw_list.json, "{\"format\":\"chupa-drawlog 1\",\"frame\":%lu,\"tick\":%ld,\"renderer\":\"%s\"}\n", device.frame,
		(long)(game_time_initialized() ? game_time_get() : -1), draw_list_renderer());
}

static void draw_log_frame_end(void)
{
	char name[128];
	BOOL keep;

	draw_list.listing = FALSE;
	draw_list.logging = FALSE;
	fprintf(draw_list.file, "# %lu operations, %lu left out\n", draw_list.operations, draw_list.skipped);
	draw_log_stream_close(draw_list.file, &draw_list.text_buffer, &draw_list.text_size);
	draw_log_stream_close(draw_list.json, &draw_list.json_buffer, &draw_list.json_size);
	draw_list.file = draw_list.json = NULL;
	keep = draw_log.shot[0] || draw_log.armed_tick >= 0;
	if (draw_log.shot[0])
		snprintf(name, sizeof(name), "%s", draw_log.shot);
	else
		snprintf(name, sizeof(name), "tick%ld", draw_log.armed_tick);
	if (keep)
	{
		const char *folder = getenv("HALO_RENDER_DRAWLOG_DIR");
		char path[1100];
		FILE *out;
		int k;

		if (!folder || !*folder)
			folder = platform_folder(_port_folder_logs);
		for (k = 0; k < 2; k++)
		{
			snprintf(path, sizeof(path), "%s/drawlog-%s.%s", folder, name, k ? "jsonl" : "txt");
			out = fopen(path, "w");
			if (out)
			{
				fwrite(k ? draw_list.json_buffer : draw_list.text_buffer, 1, k ? draw_list.json_size : draw_list.text_size, out);
				fclose(out);
			}
		}
		platform_log("draw log: frame %lu, %lu operations, in %s/drawlog-%s.{txt,jsonl}", draw_list.frame, draw_list.operations,
			folder, name);
	}
	free(draw_list.text_buffer);
	free(draw_list.json_buffer);
	draw_list.text_buffer = draw_list.json_buffer = NULL;
	draw_log.armed_tick = -1;
}

/* the draw's JSON line (draw_list_describe's state), the Xbox 360 game's draw log's keys (under Xenia) where they exist */
static void draw_log_json_describe(const char *kind, D3DPRIMITIVETYPE type, unsigned long count)
{
	static const char *const primitives[] = { "?", "points", "lines", "lineloop", "linestrip", "triangles",
		"tristrip", "trifan", "quads", "quadstrip", "polygon" };
	static const char *const compare[] = { "never", "<", "=", "<=", ">", "!=", ">=", "always" };
	DWORD *rs = D3D__RenderState;
	char *line = draw_list.json_line;
	size_t size = sizeof(draw_list.json_line);
	int used, stage, first = 1;
	char blend[64], depth[48], alpha_test[40];
	unsigned long width = 0, height = 0;
	BOOL target_depth;

	if (!rs[D3DRS_COLORWRITEENABLE])
		snprintf(blend, sizeof(blend), "no colour write");
	else if (!rs[D3DRS_ALPHABLENDENABLE] || (rs[D3DRS_SRCBLEND] == D3DBLEND_ONE && rs[D3DRS_DESTBLEND] == D3DBLEND_ZERO))
		snprintf(blend, sizeof(blend), "opaque");
	else if (rs[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA && rs[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA)
		snprintf(blend, sizeof(blend), "alpha blend");
	else if (rs[D3DRS_SRCBLEND] == D3DBLEND_ONE && rs[D3DRS_DESTBLEND] == D3DBLEND_ONE)
		snprintf(blend, sizeof(blend), "additive");
	else if (rs[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA && rs[D3DRS_DESTBLEND] == D3DBLEND_ONE)
		snprintf(blend, sizeof(blend), "additive (x alpha)");
	else if ((rs[D3DRS_SRCBLEND] == D3DBLEND_DESTCOLOR && rs[D3DRS_DESTBLEND] == D3DBLEND_ZERO) ||
		(rs[D3DRS_SRCBLEND] == D3DBLEND_ZERO && rs[D3DRS_DESTBLEND] == D3DBLEND_SRCCOLOR))
		snprintf(blend, sizeof(blend), "multiply");
	else
		snprintf(blend, sizeof(blend), "%s*src %s %s*dst", draw_log_blend_factor(rs[D3DRS_SRCBLEND]),
			rs[D3DRS_BLENDOP] == 0x8006 ? "+" : rs[D3DRS_BLENDOP] == 0x800a ? "-" : rs[D3DRS_BLENDOP] == 0x800b ? "rev-" :
			rs[D3DRS_BLENDOP] == 0x8007 ? "min" : rs[D3DRS_BLENDOP] == 0x8008 ? "max" : "?",
			draw_log_blend_factor(rs[D3DRS_DESTBLEND]));
	if (rs[D3DRS_ZENABLE])
		snprintf(depth, sizeof(depth), "depth test %s%s",
			rs[D3DRS_ZFUNC] >= D3DCMP_NEVER && rs[D3DRS_ZFUNC] <= D3DCMP_ALWAYS ? compare[rs[D3DRS_ZFUNC] - D3DCMP_NEVER] : "?",
			rs[D3DRS_ZWRITEENABLE] ? ", write" : "");
	else
		snprintf(depth, sizeof(depth), "depth off");
	if (rs[D3DRS_STENCILENABLE])
		snprintf(depth + strlen(depth), sizeof(depth) - strlen(depth), ", stencil");
	if (rs[D3DRS_ALPHATESTENABLE])
		snprintf(alpha_test, sizeof(alpha_test), "alpha test %s %.2f",
			rs[D3DRS_ALPHAFUNC] >= D3DCMP_NEVER && rs[D3DRS_ALPHAFUNC] <= D3DCMP_ALWAYS ? compare[rs[D3DRS_ALPHAFUNC] - D3DCMP_NEVER] : "?",
			(double)rs[D3DRS_ALPHAREF] / 255.0);
	else
		alpha_test[0] = 0;
	used = snprintf(line, size, "{\"i\":%lu,\"kind\":\"%s\",\"prim\":\"%s\",\"n\":%lu,\"prims\":%lu,\"pass\":\"%s\",\"labelled_at\":%lu,%s%s%s",
		draw_list.operations, kind, type > 0 && type < D3DPT_MAX ? primitives[type] : "?", count, draw_list_primitives(type, count),
		draw_log.pass, draw_log.pass_set_at, draw_log.shader_json, draw_log.model_json[0] ? "," : "", draw_log.model_json);
	if (used < 0 || (size_t)used >= size)
		return;
	used += snprintf(line + used, size - (size_t)used, ",\"textures\":[");
	for (stage = 0; stage < D3DTSS_MAXSTAGES && used > 0 && (size_t)used < size; stage++)
	{
		const D3DBaseTexture *texture = device.textures[stage];
		struct xgpu_texture_description description;
		const char *name;

		if (!stage_texture_mode(stage) || !texture || !texture->Data)
			continue;
		xgpu_texture_describe(texture->Format, texture->Size, &description);
		{
			char format[16];

			name = draw_log_format_name((unsigned long)description.format);
			if (name)
				snprintf(format, sizeof(format), "%s", name);
			else
				snprintf(format, sizeof(format), "fmt%02lx", (unsigned long)description.format);
			used += snprintf(line + used, size - (size_t)used, "%s\"%lux%lu %s %s%s\"", first ? "" : ",", description.width,
				description.height, format, description.cube_map ? "cube" : description.depth > 1 ? "3d" : "2d",
				xgpu_render_target_find(texture->Data) ? " target" : "");
		}
		first = 0;
	}
	if (used < 0 || (size_t)used >= size)
		return;
	if (device.render_target)
		surface_dimensions(device.render_target, &width, &height, &target_depth);
	snprintf(line + used, size - (size_t)used,
		"],\"blend\":\"%s\",\"depth\":\"%s\",\"alpha_test\":\"%s\",\"cull\":\"%s\",\"colour_write\":\"%08lx\",\"target\":\"%lux%lu\",\"viewport\":[%lu,%lu,%lu,%lu],\"fog\":%d",
		blend, depth, alpha_test, rs[D3DRS_CULLMODE] == D3DCULL_CW ? "cw" : rs[D3DRS_CULLMODE] == D3DCULL_CCW ? "ccw" : "none",
		(unsigned long)rs[D3DRS_COLORWRITEENABLE], width, height, (unsigned long)device.viewport.X, (unsigned long)device.viewport.Y,
		(unsigned long)device.viewport.Width, (unsigned long)device.viewport.Height, rs[D3DRS_FOGENABLE] ? 1 : 0);
}
#endif
#endif


/* Mesa's GL thread queues a glBufferSubData of up to 8 KB; a larger one
first waits for everything queued before it to have run. The same bytes in
pieces are queued (all but the largest, as a map loads, which would be
thousands; Android's GL has no such thread, and neither has a console's
GL layer, where every piece is a flush of its own). */
#define BUFFER_UPLOAD_PIECE 4096
#define BUFFER_UPLOAD_PIECES_MAXIMUM 16

static void buffer_upload(GLenum target, unsigned long offset, unsigned long size, const void *data)
{
#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_CONSOLE_GLES2)
	if (size <= BUFFER_UPLOAD_PIECE * BUFFER_UPLOAD_PIECES_MAXIMUM)
	{
		const unsigned char *bytes = data;

		while (size)
		{
			unsigned long piece = size < BUFFER_UPLOAD_PIECE ? size : BUFFER_UPLOAD_PIECE;

			glBufferSubData(target, (GLintptr)offset, (GLsizeiptr)piece, bytes);
			offset += piece;
			bytes += piece;
			size -= piece;
		}
		return;
	}
#endif
	glBufferSubData(target, (GLintptr)offset, (GLsizeiptr)size, data);
}

/* ---------- the contiguous window in GL buffers

Vertex and index buffers live in the Xbox's contiguous memory, where most
never change once loaded. The mirror keeps a copy of that memory in GL
buffers (one per segment, created when first needed) and uploads a page
only when it is first drawn from or after the game has written it: pages
are write-protected once uploaded, as cached textures are (memory_watch.c).
Pages the game rewrites frame after frame (dynamic vertices) would fault on
every write; after a few such rewrites a page counts as volatile for a
while, and draws that use it stream their data as before. */

#define MIRROR_SEGMENT_SIZE 0x400000UL
#if defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_CONSOLE_GLES2)
void console_gl_buffer_alias(GLenum target, void *memory, unsigned long size);
#endif
#define MIRROR_SEGMENT_COUNT (PLATFORM_CONTIGUOUS_MAXIMUM / MIRROR_SEGMENT_SIZE)
#define MIRROR_PAGE_SIZE 0x1000UL
#define MIRROR_PAGE_COUNT (PLATFORM_CONTIGUOUS_MAXIMUM / MIRROR_PAGE_SIZE)
/* rewrites no more than this many frames apart ... */
#define MIRROR_REWRITE_FRAMES 2
/* ... this many times in a row make a page volatile ... */
#define MIRROR_VOLATILE_REWRITES 4
/* ... for this many frames */
#define MIRROR_VOLATILE_FRAMES 600

enum
{
	_mirror_page_absent,
	_mirror_page_present,
	_mirror_page_volatile
};

static struct
{
	GLuint buffers[MIRROR_SEGMENT_COUNT];
	unsigned char state[MIRROR_PAGE_COUNT];
	unsigned char rewrites[MIRROR_PAGE_COUNT];
	/* the page's memory_watch generation when it was uploaded */
	unsigned long generation[MIRROR_PAGE_COUNT];
	unsigned long rewritten_frame[MIRROR_PAGE_COUNT];
#ifdef HALO_GL_ES
	/* device.frame at the segment's latest glBufferSubData */
	unsigned long subdata_frame[MIRROR_SEGMENT_COUNT];
#endif
} mirror;

/* uploads the pages of [first, last) that are absent or stale; FALSE if one
of them turns out to be volatile */
static BOOL mirror_refresh(unsigned long first, unsigned long last)
{
	unsigned long page, run;
	BOOL volatile_page = FALSE;
	unsigned char stale[256];
	unsigned long count = last - first;

	if (count > sizeof(stale))
	{
		/* a range this long is refreshed in pieces */
		for (page = first; page < last; page += sizeof(stale))
		{
			if (!mirror_refresh(page, page + sizeof(stale) < last ? page + sizeof(stale) : last))
				return FALSE;
		}
		return TRUE;
	}
	for (page = first; page < last; page++)
	{
		BOOL written = mirror.state[page] == _mirror_page_present &&
			memory_watch_generation(PLATFORM_CONTIGUOUS_BASE + page * MIRROR_PAGE_SIZE, MIRROR_PAGE_SIZE) >
			mirror.generation[page];

		stale[page - first] = mirror.state[page] != _mirror_page_present || written;
		if (written)
		{
			if (device.frame - mirror.rewritten_frame[page] <= MIRROR_REWRITE_FRAMES)
				mirror.rewrites[page]++;
			else
				mirror.rewrites[page] = 1;
			mirror.rewritten_frame[page] = device.frame;
			if (mirror.rewrites[page] >= MIRROR_VOLATILE_REWRITES)
			{
				mirror.state[page] = _mirror_page_volatile;
				volatile_page = TRUE;
			}
		}
	}
	if (volatile_page)
		return FALSE;
	for (page = first; page < last; page = run)
	{
		unsigned long segment = page * MIRROR_PAGE_SIZE / MIRROR_SEGMENT_SIZE;
		unsigned long address, size;
		/* no queued draw can read pages uploaded for the first time */
		BOOL unused = TRUE;

		if (!stale[page - first])
		{
			run = page + 1;
			continue;
		}
		for (run = page; run < last && stale[run - first]; run++)
		{
			if (mirror.state[run] != _mirror_page_present)
			{
				mirror.rewrites[run] = 0;
				mirror.rewritten_frame[run] = device.frame;
			}
			else
			{
				unused = FALSE;
			}
		}
		address = PLATFORM_CONTIGUOUS_BASE + page * MIRROR_PAGE_SIZE;
		size = (run - page) * MIRROR_PAGE_SIZE;
		/* protect first, so a write racing with the upload is noticed */
		memory_watch_protect(address, size);
		for (; page < run; page++)
		{
			mirror.generation[page] = memory_watch_generation(PLATFORM_CONTIGUOUS_BASE + page * MIRROR_PAGE_SIZE,
				MIRROR_PAGE_SIZE);
			mirror.state[page] = _mirror_page_present;
		}
		if (!mirror.buffers[segment])
		{
			glGenBuffers(1, &mirror.buffers[segment]);
			glBindBuffer(GL_COPY_WRITE_BUFFER, mirror.buffers[segment]);
#if defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_CONSOLE_GLES2)
			/* (the console's GPU reads the window where it is: the segment's
			buffer is the window's memory, and an upload only makes the CPU's
			writes visible to it; an ES 2 layer's client arrays read it as
			they draw) */
			console_gl_buffer_alias(GL_COPY_WRITE_BUFFER,
				xbox_pointer(PLATFORM_CONTIGUOUS_BASE + segment * MIRROR_SEGMENT_SIZE), MIRROR_SEGMENT_SIZE);
#else
			glBufferData(GL_COPY_WRITE_BUFFER, MIRROR_SEGMENT_SIZE, NULL, GL_DYNAMIC_DRAW);
#ifdef HALO_GL_ES
			/* (no glBufferSubData yet: as if long enough ago) */
			mirror.subdata_frame[segment] = device.frame - STREAM_BUFFER_RING;
#endif
#endif
		}
		glBindBuffer(GL_COPY_WRITE_BUFFER, mirror.buffers[segment]);
#ifdef HALO_GL_ES
		/* Mali copies the whole buffer for a glBufferSubData that queued
		draws might read (see STREAM_BUFFER_RING); unused pages can be
		written without waiting for them. Not while such a copy may be
		pending: it gives the buffer new storage at once but fills it on
		the GPU's timeline, over what was written into it meanwhile (a level
		loaded after another drew some of the earlier level's vertices).
		The GPU is done with a frame's work STREAM_BUFFER_RING frames on */
		if (unused && device.frame - mirror.subdata_frame[segment] >= STREAM_BUFFER_RING)
		{
			host_gl_buffer_write(GL_COPY_WRITE_BUFFER,
				(unsigned int)(address - PLATFORM_CONTIGUOUS_BASE - segment * MIRROR_SEGMENT_SIZE),
				(unsigned int)size, xbox_pointer(address));
			continue;
		}
		mirror.subdata_frame[segment] = device.frame;
#else
		(void)unused;
#endif
		buffer_upload(GL_COPY_WRITE_BUFFER, address - PLATFORM_CONTIGUOUS_BASE - segment * MIRROR_SEGMENT_SIZE, size,
			xbox_pointer(address));
	}
	return TRUE;
}

/* makes [address, address + size) current in the mirror, giving the buffer
that holds it, the range's offset in that buffer and the newest upload
generation of its pages (which changes whenever its contents do); FALSE if
the range is outside the window, spans two segments or is volatile */
static BOOL mirror_range(unsigned long address, unsigned long size, GLuint *buffer, unsigned long *offset,
	unsigned long *generation)
{
	unsigned long start = address - PLATFORM_CONTIGUOUS_BASE;
	unsigned long segment, first, last, page, oldest = ~0UL, newest = 0;
	BOOL present = TRUE;

	if (!size || address < PLATFORM_CONTIGUOUS_BASE || start + size > PLATFORM_CONTIGUOUS_SIZE)
		return FALSE;
	segment = start / MIRROR_SEGMENT_SIZE;
	if ((start + size - 1) / MIRROR_SEGMENT_SIZE != segment)
		return FALSE;
	first = start / MIRROR_PAGE_SIZE;
	last = (start + size - 1) / MIRROR_PAGE_SIZE + 1;
	for (page = first; page < last; page++)
	{
		if (mirror.state[page] == _mirror_page_volatile)
		{
			if (device.frame - mirror.rewritten_frame[page] < MIRROR_VOLATILE_FRAMES)
				return FALSE;
			mirror.state[page] = _mirror_page_absent;
		}
		if (mirror.state[page] != _mirror_page_present)
		{
			present = FALSE;
		}
		else
		{
			if (mirror.generation[page] < oldest)
				oldest = mirror.generation[page];
			if (mirror.generation[page] > newest)
				newest = mirror.generation[page];
		}
	}
	if (!present || memory_watch_generation(address, size) > oldest)
	{
		if (!mirror_refresh(first, last))
			return FALSE;
		for (newest = 0, page = first; page < last; page++)
		{
			if (mirror.generation[page] > newest)
				newest = mirror.generation[page];
		}
	}
	*buffer = mirror.buffers[segment];
	*offset = start - segment * MIRROR_SEGMENT_SIZE;
	if (generation)
		*generation = newest;
	stats.mirrored_bytes += size;
	return TRUE;
}

/* the smallest and largest index of an index range the mirror holds: the
same ranges are drawn frame after frame */
#define INDEX_RANGE_SLOTS 4096

static struct
{
	unsigned long address;
	unsigned long count;
	unsigned long generation;
	WORD minimum;
	WORD maximum;
} index_ranges[INDEX_RANGE_SLOTS];

static void index_extent(const WORD *indices, unsigned long count, unsigned long generation, BOOL cached,
	unsigned long *minimum, unsigned long *maximum)
{
	unsigned long slot = (((unsigned long)XBOX_ADDRESS(indices) >> 1) ^ (count * 2654435761UL)) % INDEX_RANGE_SLOTS;
	unsigned long index, low = 0xffff, high = 0;

	if (cached && index_ranges[slot].address == (unsigned long)XBOX_ADDRESS(indices) && index_ranges[slot].count == count &&
		index_ranges[slot].generation == generation)
	{
		*minimum = index_ranges[slot].minimum;
		*maximum = index_ranges[slot].maximum;
		return;
	}
	for (index = 0; index < count; index++)
	{
		if (indices[index] < low)
			low = indices[index];
		if (indices[index] > high)
			high = indices[index];
	}
	if (cached)
	{
		index_ranges[slot].address = (unsigned long)XBOX_ADDRESS(indices);
		index_ranges[slot].count = count;
		index_ranges[slot].generation = generation;
		index_ranges[slot].minimum = (WORD)low;
		index_ranges[slot].maximum = (WORD)high;
	}
	*minimum = low;
	*maximum = high;
}

/* ---------- vertex data */

/* makes room for size bytes of uploads, orphaning the stream buffer if it
is full. A draw reserves room for all of its streams at once: orphaning
between two of them would leave the attributes already pointed at the
buffer reading its new, empty storage. */
#ifdef __APPLE__
/* Apple's OpenGL (on Metal) stalls a glBufferSubData into a buffer that queued
draws read, starting a command buffer of its own for each. The stream and
index buffers are only ever appended to until they are orphaned, so the new
range is written without waiting for anything. */
static void buffer_append(GLenum target, unsigned long offset, unsigned long size, const void *data)
{
	void *mapped = glMapBufferRange(target, (GLintptr)offset, (GLsizeiptr)size,
		GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);

	if (mapped)
	{
		memcpy(mapped, data, size);
		glUnmapBuffer(target);
	}
	else
	{
		glBufferSubData(target, (GLintptr)offset, (GLsizeiptr)size, data);
	}
}
#endif

#ifdef DESKTOP_BUFFER_RING
/* display.gl_buffer_ring: the next of a ring of stream (or index) buffers,
once the GPU is done with it. Orphaning a full buffer, as each frame does,
asks the driver for new storage every time (40 MB a frame here), the old
kept until the GPU lets it go; with the GPU's memory full, Mesa crashed in
that glBufferData. The ring allocates nothing after the device is made.
The fences are OpenGL 3.2's, looked up here alone (gl.h's list is every
build's, the consoles' layers too) */
typedef GLsync (GLAPIENTRY *buffer_ring_fence_sync_proc)(GLenum condition, GLbitfield flags);
typedef GLenum (GLAPIENTRY *buffer_ring_client_wait_sync_proc)(GLsync sync, GLbitfield flags, GLuint64 timeout);
typedef void (GLAPIENTRY *buffer_ring_delete_sync_proc)(GLsync sync);

static struct
{
	buffer_ring_fence_sync_proc fence_sync;
	buffer_ring_client_wait_sync_proc client_wait_sync;
	buffer_ring_delete_sync_proc delete_sync;
} buffer_ring_sync;

static BOOL buffer_ring_sync_look_up(void)
{
	buffer_ring_sync.fence_sync = (buffer_ring_fence_sync_proc)gl_function_extra("glFenceSync");
	buffer_ring_sync.client_wait_sync = (buffer_ring_client_wait_sync_proc)gl_function_extra("glClientWaitSync");
	buffer_ring_sync.delete_sync = (buffer_ring_delete_sync_proc)gl_function_extra("glDeleteSync");
	if (buffer_ring_sync.fence_sync && buffer_ring_sync.client_wait_sync && buffer_ring_sync.delete_sync)
		return TRUE;
	platform_log("renderer: no fences, so no buffer ring (display.gl_buffer_ring): the buffers are orphaned");
	return FALSE;
}

static void buffer_ring_next(GLuint const *buffers, GLsync *fences, unsigned long *ring, GLuint *active)
{
	fences[*ring] = buffer_ring_sync.fence_sync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	*ring = (*ring + 1) % DESKTOP_BUFFER_RING;
	if (fences[*ring])
	{
		/* (a second at most: a lost context must not hang the game) */
		buffer_ring_sync.client_wait_sync(fences[*ring], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ULL);
		buffer_ring_sync.delete_sync(fences[*ring]);
		fences[*ring] = 0;
	}
	*active = buffers[*ring];
}
#endif

static void stream_reserve(unsigned long size)
{
	if (device.stream_offset + size > STREAM_BUFFER_SIZE)
	{
#ifdef DESKTOP_BUFFER_RING
		if (device.buffer_ring_on)
			buffer_ring_next(device.stream_rings, device.stream_fences, &device.stream_ring, &device.stream_buffer);
		else
#endif
		{
		/* orphan the buffer and start again */
		state_array_buffer(device.stream_buffer);
		glBufferData(GL_ARRAY_BUFFER, STREAM_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
		}
		device.stream_offset = 0;
	}
}

static unsigned long stream_upload(const void *data, unsigned long size)
{
	unsigned long offset;
	/* (as index_upload: the vertices' own bytes, in room rounded up to 16) */
	unsigned long length = size;

	size = (size + 15) & ~15UL;
	stream_reserve(size);
	offset = device.stream_offset;
	state_array_buffer(device.stream_buffer);
#ifdef HALO_GL_ES
	host_gl_buffer_write(GL_ARRAY_BUFFER, (unsigned int)offset, (unsigned int)length, data);
#elif defined(__APPLE__)
	buffer_append(GL_ARRAY_BUFFER, offset, length, data);
#else
	buffer_upload(GL_ARRAY_BUFFER, offset, length, data);
#endif
	device.stream_offset += size;
	return offset;
}

#ifdef HALO_GL_ES
/* stream_upload, with the D3DCOLOR elements of the stream turned from BGRA
into the RGBA byte order ES reads */
static unsigned long stream_upload_swizzled(const struct vertex_shader_object *declaration, unsigned long stream,
	const unsigned char *data, unsigned long size, unsigned long stride)
{
	static unsigned char *scratch;
	static unsigned long scratch_size;
	unsigned long offsets[XGPU_VERTEX_ATTRIBUTE_COUNT];
	unsigned long count = 0, index, vertex;

	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];

		if (element->stream == stream && element->type == D3DVSDT_D3DCOLOR)
			offsets[count++] = element->offset;
	}
	if (!count || !stride)
		return stream_upload(data, size);
	if (scratch_size < size)
	{
		free(scratch);
		scratch_size = size + 65536;
		scratch = malloc(scratch_size);
	}
	memcpy(scratch, data, size);
	for (vertex = 0; vertex + stride <= size; vertex += stride)
	{
		for (index = 0; index < count; index++)
		{
			unsigned char *color = scratch + vertex + offsets[index];
			unsigned char blue = color[0];

			color[0] = color[2];
			color[2] = blue;
		}
	}
	return stream_upload(scratch, size);
}
#endif

static unsigned long index_upload(const void *data, unsigned long size)
{
	unsigned long offset;
	/* (the indices' own bytes are written; the room they take is rounded up
	to 16, for the next ones' alignment: rounding what was read too read
	past the caller's indices) */
	unsigned long length = size;

	size = (size + 15) & ~15UL;
#ifdef DESKTOP_BUFFER_RING
	if (device.buffer_ring_on && device.index_offset + size > INDEX_BUFFER_SIZE)
	{
		buffer_ring_next(device.index_rings, device.index_fences, &device.index_ring, &device.index_buffer);
		device.index_offset = 0;
	}
#endif
	state_element_array_buffer(device.index_buffer);
	if (device.index_offset + size > INDEX_BUFFER_SIZE)
	{
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, INDEX_BUFFER_SIZE, NULL, GL_STREAM_DRAW);
		device.index_offset = 0;
	}
	offset = device.index_offset;
#ifdef HALO_GL_ES
	host_gl_buffer_write(GL_ELEMENT_ARRAY_BUFFER, (unsigned int)offset, (unsigned int)length, data);
#elif defined(__APPLE__)
	buffer_append(GL_ELEMENT_ARRAY_BUFFER, offset, length, data);
#else
	buffer_upload(GL_ELEMENT_ARRAY_BUFFER, offset, length, data);
#endif
	device.index_offset += size;
	return offset;
}

static void attribute_format(const struct vertex_element *element, GLint *size, GLenum *type, GLboolean *normalized)
{
	*normalized = GL_FALSE;
	switch (element->type)
	{
	case D3DVSDT_FLOAT1: *size = 1; *type = GL_FLOAT; break;
	case D3DVSDT_FLOAT2: *size = 2; *type = GL_FLOAT; break;
	case D3DVSDT_FLOAT3: case D3DVSDT_FLOAT2H: *size = 3; *type = GL_FLOAT; break;
	case D3DVSDT_FLOAT4: *size = 4; *type = GL_FLOAT; break;
#ifdef HALO_GL_ES
	/* ES has no BGRA attributes: stream_upload_swizzled swaps the bytes */
	case D3DVSDT_D3DCOLOR: *size = 4; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
#else
	case D3DVSDT_D3DCOLOR: *size = GL_BGRA; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
#endif
	case D3DVSDT_SHORT1: *size = 1; *type = GL_SHORT; break;
	case D3DVSDT_SHORT2: *size = 2; *type = GL_SHORT; break;
	case D3DVSDT_SHORT3: *size = 3; *type = GL_SHORT; break;
	case D3DVSDT_SHORT4: *size = 4; *type = GL_SHORT; break;
	case D3DVSDT_NORMSHORT1: *size = 1; *type = GL_SHORT; *normalized = GL_TRUE; break;
	case D3DVSDT_NORMSHORT2: *size = 2; *type = GL_SHORT; *normalized = GL_TRUE; break;
	case D3DVSDT_NORMSHORT3: *size = 3; *type = GL_SHORT; *normalized = GL_TRUE; break;
	case D3DVSDT_NORMSHORT4: *size = 4; *type = GL_SHORT; *normalized = GL_TRUE; break;
	case D3DVSDT_PBYTE1: *size = 1; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
	case D3DVSDT_PBYTE2: *size = 2; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
	case D3DVSDT_PBYTE3: *size = 3; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
	case D3DVSDT_PBYTE4: *size = 4; *type = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; break;
	default: *size = 4; *type = GL_FLOAT; break;
	}
}

/* upload vertices [first, first + count) of every stream the declaration
uses and point the attributes at them; attribute data then starts at
vertex 0 of the uploaded range */
#ifdef HALO_GL_ES
/* ES has no BGRA attributes, so a stream with colours is swizzled as it is
uploaded (stream_upload_swizzled) and cannot come from the mirror */
static BOOL stream_has_colors(const struct vertex_shader_object *declaration, unsigned long stream)
{
	unsigned long index;

	for (index = 0; index < declaration->element_count; index++)
	{
		if (declaration->elements[index].stream == stream && declaration->elements[index].type == D3DVSDT_D3DCOLOR)
			return TRUE;
	}
	return FALSE;
}
#endif

#ifdef HALO_GL_ES
/* whether every stream a draw of count vertices from first reads is in the
mirror (setup_streams would stream none of them) */
static BOOL streams_mirrored(unsigned long first, unsigned long count)
{
	struct vertex_shader_object *declaration = device.vertex_shader;
	BOOL checked[16] = { FALSE };
	unsigned long index;

	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];
		unsigned long stream = element->stream;
		unsigned long stride = device.streams[stream].stride;
		unsigned long offset;
		GLuint buffer;

		if (!device.streams[stream].data || element->type == D3DVSDT_NONE || checked[stream])
			continue;
		checked[stream] = TRUE;
		if (stream_has_colors(declaration, stream) ||
			!mirror_range(PLATFORM_WINDOW_ADDRESS(PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[stream].data)) +
				first * stride, stride ? stride * count : 64, &buffer, &offset, NULL))
		{
			return FALSE;
		}
	}
	return TRUE;
}
#endif

static void setup_streams(unsigned long first, unsigned long count)
{
	struct vertex_shader_object *declaration = device.vertex_shader;
	GLuint stream_buffers[16];
	unsigned long stream_offsets[16];
	BOOL placed[16] = { FALSE };
	BOOL enabled[XGPU_VERTEX_ATTRIBUTE_COUNT] = { FALSE };
	unsigned long index, total = 0;
#if XGPU_GL_BINDINGS
	struct vertex_layout layout;
	unsigned long streams_used = 0;

	/* (zeroed: layouts are compared and hashed whole) */
	memset(&layout, 0, sizeof(layout));
#endif

	/* the mirror first; then one reservation for everything streamed */
	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];
		unsigned long stream = element->stream;
		unsigned long stride = device.streams[stream].stride;
		unsigned long bytes = stride ? stride * count : 64;
		unsigned long base;

		if (!device.streams[stream].data || element->type == D3DVSDT_NONE || placed[stream])
			continue;
		placed[stream] = TRUE;
		stream_buffers[stream] = 0;
		base = PLATFORM_WINDOW_ADDRESS(PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[stream].data)) + first * stride;
#ifdef HALO_GL_ES
		if (!stream_has_colors(declaration, stream))
#endif
		if (mirror_range(base, bytes, &stream_buffers[stream], &stream_offsets[stream], NULL))
			continue;
		stream_buffers[stream] = 0;
		total += (bytes + 15) & ~15UL;
	}
	stream_reserve(total);
	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];
		unsigned long stream = element->stream;
		unsigned long stride = device.streams[stream].stride;
		GLint size;
		GLenum type;
		GLboolean normalized;

		if (!device.streams[stream].data || element->type == D3DVSDT_NONE)
			continue;
		if (!stream_buffers[stream])
		{
			const unsigned char *base = PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[stream].data);
			unsigned long bytes = stride ? stride * count : 64;

#ifdef HALO_GL_ES
			stream_offsets[stream] = stream_upload_swizzled(declaration, stream, base + first * stride, bytes, stride);
#else
			stream_offsets[stream] = stream_upload(base + first * stride, bytes);
#endif
			stream_buffers[stream] = device.stream_buffer;
			stats.streamed_bytes += bytes;
		}
#if XGPU_GL_POINTERS
		if (XGPU_GL_LEGACY && element->type == D3DVSDT_NORMPACKED3)
		{
			state_attribute_stream(element->reg, (GLuint)stream, stream_buffers[stream], 1, GL_UNSIGNED_INT, GL_FALSE,
				TRUE, (GLsizei)stride, stream_offsets[stream], element->offset);
		}
		else if (XGPU_GL_LEGACY)
		{
			attribute_format(element, &size, &type, &normalized);
			state_attribute_stream(element->reg, (GLuint)stream, stream_buffers[stream], size, type, normalized,
				FALSE, (GLsizei)stride, stream_offsets[stream], element->offset);
		}
#endif
#if XGPU_GL_BINDINGS
		if (!XGPU_GL_LEGACY && element->type == D3DVSDT_NORMPACKED3)
		{
			layout_attribute(&layout, element->reg, (GLuint)stream, 1, GL_UNSIGNED_INT, GL_FALSE, TRUE, element->offset);
		}
		else if (!XGPU_GL_LEGACY)
		{
			attribute_format(element, &size, &type, &normalized);
			layout_attribute(&layout, element->reg, (GLuint)stream, size, type, normalized, FALSE, element->offset);
		}
		streams_used |= 1UL << stream;
#endif
		enabled[element->reg] = TRUE;
	}
#if XGPU_GL_BINDINGS
	/* (the layout follows from the declaration and the streams it has, so
	the same two have the same vertex array: no need to look it up) */
	if (!XGPU_GL_LEGACY)
	{
		if (!declaration->vertex_array || declaration->vertex_array_streams != streams_used)
		{
			declaration->vertex_array = vertex_array_get(&layout);
			declaration->vertex_array_streams = streams_used;
		}
		state_vertex_array(declaration->vertex_array);
		for (index = 0; index < 16; index++)
		{
			if (streams_used & (1UL << index))
				state_vertex_buffer((GLuint)index, stream_buffers[index], stream_offsets[index],
					(GLsizei)device.streams[index].stride);
		}
	}
#endif
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		if (!enabled[index])
			state_attribute_value(index, declaration->packed_mask & (1UL << index) ? NULL : device.attributes[index]);
	}
}

static GLenum primitive_mode(D3DPRIMITIVETYPE type)
{
	switch (type)
	{
	case D3DPT_POINTLIST: return GL_POINTS;
	case D3DPT_LINELIST: return GL_LINES;
	case D3DPT_LINELOOP: return GL_LINE_LOOP;
	case D3DPT_LINESTRIP: return GL_LINE_STRIP;
	case D3DPT_TRIANGLESTRIP:
	case D3DPT_QUADSTRIP: return GL_TRIANGLE_STRIP;
	case D3DPT_TRIANGLEFAN:
	case D3DPT_POLYGON: return GL_TRIANGLE_FAN;
	default: return GL_TRIANGLES;
	}
}

/* quads become two triangles each */
static WORD *quad_indices(const WORD *indices, unsigned long count, unsigned long *out_count)
{
	unsigned long quads = count / 4;
	WORD *result = malloc(quads * 6 * sizeof(WORD) + 2);
	unsigned long quad;

	for (quad = 0; quad < quads; quad++)
	{
		WORD v0 = indices ? indices[quad * 4] : (WORD)(quad * 4);
		WORD v1 = indices ? indices[quad * 4 + 1] : (WORD)(quad * 4 + 1);
		WORD v2 = indices ? indices[quad * 4 + 2] : (WORD)(quad * 4 + 2);
		WORD v3 = indices ? indices[quad * 4 + 3] : (WORD)(quad * 4 + 3);

		result[quad * 6 + 0] = v0;
		result[quad * 6 + 1] = v1;
		result[quad * 6 + 2] = v2;
		result[quad * 6 + 3] = v0;
		result[quad * 6 + 4] = v2;
		result[quad * 6 + 5] = v3;
	}
	*out_count = quads * 6;
	return result;
}

void WINAPI D3DDevice_SetStreamSource(UINT stream_number, D3DVertexBuffer *stream_data, UINT stride)
{
	if (stream_number >= 16)
		return;
	device.streams[stream_number].data = stream_data ? stream_data->Data : 0;
	device.streams[stream_number].stride = stride;
}

void WINAPI D3DDevice_SetIndices(D3DIndexBuffer *index_data, UINT base_vertex_index)
{
	device.base_vertex_index = base_vertex_index;
	D3D__IndexData = index_data ? (WORD *)xbox_pointer(index_data->Data) : NULL;
}

static void draw_vertices_untimed(D3DPRIMITIVETYPE primitive_type, UINT start_vertex, UINT vertex_count)
{
#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_draw_vertices(primitive_type, start_vertex, vertex_count);
		return;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		vk_draw_vertices(primitive_type, start_vertex, vertex_count);
		return;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		cr_draw_vertices(primitive_type, start_vertex, vertex_count);
		return;
	}
#endif
	if (!vertex_count || !prepare_draw(FALSE))
		return;
	trace_draw("draw", primitive_type, vertex_count, NULL);
	setup_streams(start_vertex, vertex_count);
	if (primitive_type == D3DPT_QUADLIST)
	{
		unsigned long count;
		WORD *indices = quad_indices(NULL, vertex_count, &count);

		glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT,
			(const void *)(uintptr_t)index_upload(indices, count * sizeof(WORD)));
		free(indices);
	}
	else
	{
		glDrawArrays(primitive_mode(primitive_type), 0, (GLsizei)vertex_count);
	}
	gl_check_errors("draw");
}

void WINAPI D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive_type, UINT start_vertex, UINT vertex_count)
{
	RENDER_TIME_BEGIN();
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (draw_hash_enabled())
		draw_hash_draw(0, primitive_type, start_vertex, vertex_count, NULL);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_describe("draw", primitive_type, vertex_count);
#endif
	draw_vertices_untimed(primitive_type, start_vertex, vertex_count);
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_finish(!vertex_count);
#endif
	RENDER_TIME_END();
}

static void draw_indexed_vertices_untimed(D3DPRIMITIVETYPE primitive_type, UINT vertex_count, CONST WORD *index_data)
{
	unsigned long minimum, maximum, index, count, generation = 0, index_offset = 0;
	WORD *indices = NULL;
	const WORD *source = index_data;
	GLuint index_buffer = 0;
	BOOL mirrored;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_draw_indexed(primitive_type, vertex_count, index_data);
		return;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		vk_draw_indexed(primitive_type, vertex_count, index_data);
		return;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		cr_draw_indexed(primitive_type, vertex_count, index_data);
		return;
	}
#endif
	if (!vertex_count || !index_data || !prepare_draw(FALSE))
		return;
	/* quads are drawn as triangles, from indices made for the draw */
	mirrored = primitive_type != D3DPT_QUADLIST &&
		mirror_range(PLATFORM_WINDOW_ADDRESS(index_data), vertex_count * sizeof(WORD), &index_buffer, &index_offset, &generation);
	index_extent(index_data, vertex_count, generation, mirrored, &minimum, &maximum);
	trace_draw("indexed", primitive_type, vertex_count, NULL);
#ifdef HALO_GL_ES
	stats.indexed++;
	stats.indexed_mirrored += mirrored;
	/* no base vertex: the mirror's indices drawn as they are, the streams
	from the base vertex itself, when they are all in the mirror too (the
	driver then copies nothing, and a model's draws point at the same
	vertices one after another) */
	if (mirrored && !xgpu_capabilities.base_vertex)
	{
		if (streams_mirrored(device.base_vertex_index, maximum + 1))
		{
			setup_streams(device.base_vertex_index, maximum + 1);
			state_element_array_buffer(index_buffer);
			glDrawElements(primitive_mode(primitive_type), (GLsizei)vertex_count, GL_UNSIGNED_SHORT,
				(const void *)(uintptr_t)index_offset);
			stats.indexed_direct++;
			return;
		}
		mirrored = FALSE;
	}
#endif
	/* (the streams from the base vertex on: index i is vertex base + i) */
	setup_streams(device.base_vertex_index + minimum, maximum - minimum + 1);
	if (mirrored)
	{
		/* the attributes start at vertex minimum */
		state_element_array_buffer(index_buffer);
		glDrawElementsBaseVertex(primitive_mode(primitive_type), (GLsizei)vertex_count, GL_UNSIGNED_SHORT,
			(const void *)(uintptr_t)index_offset, -(GLint)minimum);
		return;
	}
	stats.streamed_bytes += vertex_count * sizeof(WORD);
	count = vertex_count;
	if (primitive_type == D3DPT_QUADLIST)
	{
		indices = quad_indices(index_data, vertex_count, &count);
		source = indices;
	}
#ifdef HALO_GL_ES
	if (!xgpu_capabilities.base_vertex)
	{
		/* the indices are copied anyway: rebase them */
		WORD *rebased = malloc(count * sizeof(WORD) + 2);

		for (index = 0; index < count; index++)
			rebased[index] = (WORD)(source[index] - minimum);
		glDrawElements(primitive_mode(primitive_type), (GLsizei)count, GL_UNSIGNED_SHORT,
			(const void *)(uintptr_t)index_upload(rebased, count * sizeof(WORD)));
		free(rebased);
		free(indices);
		return;
	}
#endif
	(void)index;
	glDrawElementsBaseVertex(primitive_mode(primitive_type), (GLsizei)count, GL_UNSIGNED_SHORT,
		(const void *)(uintptr_t)index_upload(source, count * sizeof(WORD)), -(GLint)minimum);
	free(indices);
}

void WINAPI D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive_type, UINT vertex_count, CONST WORD *index_data)
{
	RENDER_TIME_BEGIN();
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (draw_hash_enabled())
		draw_hash_draw(1, primitive_type, 0, vertex_count, index_data);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_describe("indexed", primitive_type, vertex_count);
#endif
	draw_indexed_vertices_untimed(primitive_type, vertex_count, index_data);
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_finish(!vertex_count || !index_data);
#endif
	RENDER_TIME_END();
}

/* ---------- immediate mode */

void WINAPI D3DDevice_Begin(D3DPRIMITIVETYPE primitive_type)
{
	device.immediate_active = TRUE;
	device.immediate_type = primitive_type;
	device.immediate_count = 0;
}

static void immediate_emit(void)
{
	unsigned long floats = XGPU_VERTEX_ATTRIBUTE_COUNT * 4;

	if (device.immediate_count == device.immediate_capacity)
	{
		device.immediate_capacity = device.immediate_capacity ? device.immediate_capacity * 2 : 256;
		device.immediate_vertices = realloc(device.immediate_vertices,
			device.immediate_capacity * floats * sizeof(float));
	}
	memcpy(device.immediate_vertices + device.immediate_count * floats, device.attributes, floats * sizeof(float));
	device.immediate_count++;
}

#ifdef HALO_CONSOLE_GL_LAYER
/* the lens flares' occlusion tests begin and end (rasterizer_lights.c):
nothing but the tests comes between, so a run of them can keep the first
one's state (visibility_run) */
void d3d8_gl_visibility_tests_begin(void)
{
	visibility_run.bracketed = visibility_run.enabled;
	visibility_run.open = FALSE;
}

void d3d8_gl_visibility_tests_end(void)
{
	visibility_run.bracketed = FALSE;
	visibility_run.open = FALSE;
}

/* a test after the run's first: its vertices after the last test's in the
stream buffer, drawn by the GL layer with the state it has; FALSE to draw
it in full (and end the run) */
static BOOL visibility_run_draw(D3DPRIMITIVETYPE type, unsigned long count, unsigned long stride)
{
	unsigned long size = count * stride, offset;

	if (!visibility_run.open)
		return FALSE;
	/* (the same kind of test, under the same shader, constants and
	targets; its vertices where the last test's ended, in the same buffer:
	stream_reserve would orphan it at its end) */
	if (!visibility_run.bracketed || !device.visibility_test_active || type != visibility_run.type ||
		device.vertex_shader != visibility_run.vertex_shader || device.render_target != visibility_run.render_target ||
		device.depth_stencil != visibility_run.depth_stencil || constants_serial != visibility_run.constants_serial ||
		device.stream_offset != visibility_run.next_offset || ((size + 15) & ~15UL) != size ||
		device.stream_offset + size > STREAM_BUFFER_SIZE)
	{
		visibility_run.open = FALSE;
		return FALSE;
	}
	trace_draw("immediate", type, count, device.immediate_vertices);
	offset = stream_upload(device.immediate_vertices, size);
	if (offset < visibility_run.base_offset || (offset - visibility_run.base_offset) % stride)
	{
		/* (not expected: drawn from where it is, in full) */
		visibility_run.open = FALSE;
		return FALSE;
	}
	visibility_run.next_offset = device.stream_offset;
	stats.immediate_draws++;
	visibility_run.draw_again(primitive_mode(type), (GLint)((offset - visibility_run.base_offset) / stride),
		(GLsizei)count);
	return TRUE;
}
#endif

static void end_untimed(void)
{
	unsigned long stride = XGPU_VERTEX_ATTRIBUTE_COUNT * 4 * sizeof(float);
	unsigned long offset, index, count = device.immediate_count;
	D3DPRIMITIVETYPE type = device.immediate_type;

	device.immediate_active = FALSE;
#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_draw_immediate(type, count);
		return;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		vk_draw_immediate(type, count);
		return;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		cr_draw_immediate(type, count);
		return;
	}
#endif
#ifdef HALO_CONSOLE_GL_LAYER
	if (count && visibility_run_draw(type, count, stride))
		return;
#endif
	if (!count || !prepare_draw(TRUE))
		return;
	trace_draw("immediate", type, count, device.immediate_vertices);
	offset = stream_upload(device.immediate_vertices, count * stride);
#ifdef HALO_CONSOLE_GL_LAYER
	if (visibility_run.bracketed && device.visibility_test_active && type != D3DPT_QUADLIST)
	{
		/* this test's state, vertex array and binding stay for the run's
		later tests */
		visibility_run.open = TRUE;
		visibility_run.base_offset = offset;
		visibility_run.next_offset = device.stream_offset;
		visibility_run.vertex_shader = device.vertex_shader;
		visibility_run.render_target = device.render_target;
		visibility_run.depth_stencil = device.depth_stencil;
		visibility_run.constants_serial = constants_serial;
		visibility_run.type = type;
	}
#endif
#if XGPU_GL_POINTERS
	if (XGPU_GL_LEGACY)
	{
		for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		{
			state_attribute_stream(index, 0, device.stream_buffer, 4, GL_FLOAT, GL_FALSE, FALSE, (GLsizei)stride,
				offset, index * 4 * sizeof(float));
		}
	}
#endif
#if XGPU_GL_BINDINGS
	if (!XGPU_GL_LEGACY)
	{
		/* every attribute four floats, one after another */
		static struct vertex_array_entry *immediate_array;

		if (!immediate_array)
		{
			struct vertex_layout layout;

			memset(&layout, 0, sizeof(layout));
			for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
				layout_attribute(&layout, index, 0, 4, GL_FLOAT, GL_FALSE, FALSE, index * 4 * sizeof(float));
			immediate_array = vertex_array_get(&layout);
		}
		state_vertex_array(immediate_array);
		state_vertex_buffer(0, device.stream_buffer, offset, (GLsizei)stride);
	}
#endif
	if (type == D3DPT_QUADLIST)
	{
		unsigned long index_count;
		WORD *indices = quad_indices(NULL, count, &index_count);

		glDrawElements(GL_TRIANGLES, (GLsizei)index_count, GL_UNSIGNED_SHORT,
			(const void *)(uintptr_t)index_upload(indices, index_count * sizeof(WORD)));
		free(indices);
	}
	else
	{
		glDrawArrays(primitive_mode(type), 0, (GLsizei)count);
	}
	gl_check_errors("immediate draw");
}

void WINAPI D3DDevice_End(void)
{
	RENDER_TIME_BEGIN();
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (draw_hash_enabled())
		draw_hash_draw(2, device.immediate_type, 0, device.immediate_count, NULL);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	/* (the count before end_untimed takes it) */
	BOOL draw_list_empty = !device.immediate_count;

	if (draw_list.listing)
		draw_list_describe("immediate", device.immediate_type, device.immediate_count);
#endif
	end_untimed();
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_finish(draw_list_empty);
#endif
	RENDER_TIME_END();
}

static void set_attribute(INT reg, float a, float b, float c, float d)
{
	BOOL emit = FALSE;

	if (reg == D3DVSDE_VERTEX)
	{
		reg = 0;
		emit = TRUE;
	}
	if (reg < 0 || reg >= XGPU_VERTEX_ATTRIBUTE_COUNT)
		return;
	device.attributes[reg][0] = a;
	device.attributes[reg][1] = b;
	device.attributes[reg][2] = c;
	device.attributes[reg][3] = d;
	/* like the hardware, writing register 0 completes a vertex */
	if (device.immediate_active && (emit || reg == 0))
		immediate_emit();
}

void WINAPI D3DDevice_SetVertexData2f(INT reg, FLOAT a, FLOAT b)
{
	set_attribute(reg, a, b, 0.0f, 1.0f);
}

void WINAPI D3DDevice_SetVertexData4f(INT reg, FLOAT a, FLOAT b, FLOAT c, FLOAT d)
{
	set_attribute(reg, a, b, c, d);
}

void WINAPI D3DDevice_SetVertexData2s(INT reg, SHORT a, SHORT b)
{
	set_attribute(reg, (float)a, (float)b, 0.0f, 1.0f);
}

void WINAPI D3DDevice_SetVertexData4ub(INT reg, BYTE a, BYTE b, BYTE c, BYTE d)
{
	set_attribute(reg, a / 255.0f, b / 255.0f, c / 255.0f, d / 255.0f);
}

void WINAPI D3DDevice_SetVertexDataColor(INT reg, D3DCOLOR color)
{
	float value[4];

	color_to_vec4(color, value);
	set_attribute(reg, value[0], value[1], value[2], value[3]);
}

/* ---------- clearing */

static void clear_untimed(DWORD count, CONST D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	float rgba[4];
	GLbitfield mask = 0;
	BOOL has_depth = FALSE;
	DWORD index;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_clear(count, rectangles, flags, color, z, stencil);
		return;
	}
#endif
#ifdef HALO_VULKAN
	if (vk_active())
	{
		vk_clear(count, rectangles, flags, color, z, stencil);
		return;
	}
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
	{
		cr_clear(count, rectangles, flags, color, z, stencil);
		return;
	}
#endif
	if (!device.gl_ready || !bind_targets(&has_depth))
	{
		draw_list_skip("no target");
		return;
	}
	if (trace_frame())
		platform_log("clear flags %lx color %08lx z %g count %lu target %08lx depth %08lx", (unsigned long)flags,
			(unsigned long)color, z, (unsigned long)count,
			device.render_target ? (unsigned long)device.render_target->Data : 0,
			device.depth_stencil ? (unsigned long)device.depth_stencil->Data : 0);
	stats.clears++;
	color_to_vec4(color, rgba);
	if (flags & D3DCLEAR_TARGET)
	{
		/* the Xbox clears the channels named (D3DCLEAR_TARGET_R, _G, _B, _A):
		the fog screen clears only alpha, leaving the picture under the fog */
		glColorMask((flags & D3DCLEAR_TARGET_R) != 0, (flags & D3DCLEAR_TARGET_G) != 0,
			(flags & D3DCLEAR_TARGET_B) != 0, (flags & D3DCLEAR_TARGET_A) != 0);
		glClearColor(rgba[0], rgba[1], rgba[2], rgba[3]);
		mask |= GL_COLOR_BUFFER_BIT;
	}
	if (has_depth && (flags & D3DCLEAR_ZBUFFER))
	{
		glDepthMask(GL_TRUE);
		glClearDepth(z);
		mask |= GL_DEPTH_BUFFER_BIT;
	}
	if (has_depth && (flags & D3DCLEAR_STENCIL))
	{
		glStencilMask(0xff);
		glClearStencil((GLint)stencil);
		mask |= GL_STENCIL_BUFFER_BIT;
	}
	if (!mask)
		return;
	if (!count || !rectangles)
	{
		/* the NV2A clips a viewport-less clear to the viewport, which is what
		keeps a split-screen window's clear from wiping the other window */
		GLint x0 = target_pixel((float)device.viewport.X, 0);
		GLint y0 = target_pixel((float)device.viewport.Y, 1);

		glEnable(GL_SCISSOR_TEST);
		glScissor(x0, y0, target_pixel((float)(device.viewport.X + device.viewport.Width), 0) - x0,
			target_pixel((float)(device.viewport.Y + device.viewport.Height), 1) - y0);
		glClear(mask);
		glDisable(GL_SCISSOR_TEST);
		xgpu_gl_state_invalidate();
		return;
	}
	glEnable(GL_SCISSOR_TEST);
	for (index = 0; index < count; index++)
	{
		INT left = rectangles[index].x1 > device.viewport.X ? rectangles[index].x1 : device.viewport.X;
		INT top = rectangles[index].y1 > device.viewport.Y ? rectangles[index].y1 : device.viewport.Y;
		INT right = rectangles[index].x2 < device.viewport.X + device.viewport.Width ?
			rectangles[index].x2 : device.viewport.X + device.viewport.Width;
		INT bottom = rectangles[index].y2 < device.viewport.Y + device.viewport.Height ?
			rectangles[index].y2 : device.viewport.Y + device.viewport.Height;
		GLint x0, y0;

		if (left >= right || top >= bottom)
			continue;
		x0 = target_pixel((float)(left + UI_OFFSET), 0);
		y0 = target_pixel((float)top, 1);
		glScissor(x0, y0, target_pixel((float)(right + UI_OFFSET), 0) - x0,
			target_pixel((float)bottom, 1) - y0);
		glClear(mask);
	}
	glDisable(GL_SCISSOR_TEST);
	xgpu_gl_state_invalidate();
}

void WINAPI D3DDevice_Clear(DWORD count, CONST D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	RENDER_TIME_BEGIN();
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (draw_hash_enabled())
		draw_hash_clear(count, rectangles, flags, color, z, stencil);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_describe_clear(count, flags, color, z, stencil);
#endif
	clear_untimed(count, rectangles, flags, color, z, stencil);
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	if (draw_list.listing)
		draw_list_finish(FALSE);
#endif
	RENDER_TIME_END();
}

/* ---------- the anti-aliasing passes */

/* display.anti_aliasing's pass over a window's 3D view, before the HUD and
menus are drawn over it (source/render/render.c); the window's bounds in the
game's units of the screen */
void halo_screen_anti_alias(short x0, short y0, short x1, short y1)
{
	struct render_target_entry *target;
	GLint corners[4];
	int mode = anti_aliasing();

#ifdef HALO_BGFX
	/* (bgfx's: passes of its own, d3d8_bgfx.inl) */
	if (bg_active())
	{
		if (mode == _anti_aliasing_fxaa || mode == _anti_aliasing_smaa)
			bg_anti_alias(mode == _anti_aliasing_smaa, x0, y0, x1, y1);
		return;
	}
#endif
	if (!device.gl_ready || (mode != _anti_aliasing_fxaa && mode != _anti_aliasing_smaa))
		return;
	/* (the primary target's view: the back buffer's) */
	target = render_target_get(&device.back_buffer);
	if (!target)
		return;
	/* (no longer multisampled, if it was before the setting changed) */
	render_target_multisample(&target->target, 0);
	corners[0] = scaled_pixel(x0, target->target.scale[0]);
	corners[1] = scaled_pixel(y0, target->target.scale[1]);
	corners[2] = scaled_pixel(x1, target->target.scale[0]);
	corners[3] = scaled_pixel(y1, target->target.scale[1]);
	xgpu_post_anti_alias(mode == _anti_aliasing_smaa, framebuffer_get(target->target.texture, 0),
		target->target.format, target->target.gl_width, target->target.gl_height, corners);
	glBindVertexArray(device.vertex_array);
	xgpu_gl_state_invalidate();
}

/* display.hdr's tone mapping of a window's 3D view, before the HUD and
menus are drawn over it, and before display.anti_aliasing's pass (which
then finds the edges the display shows); in place, into the multisampled
renderbuffer with multisampling */
#ifndef halo_screen_tone_map
void halo_screen_tone_map(short x0, short y0, short x1, short y1)
{
	struct render_target_entry *target;
	GLuint source, destination;
	GLint corners[4];

#ifdef HALO_BGFX
	/* (bgfx's: passes of its own, d3d8_bgfx.inl; display.glow's bloom first,
	over the light past white, or over the 8-bit view without display.hdr) */
	if (bg_active())
	{
		if (halo_ml_glow_on())
			bg_glow(x0, y0, x1, y1);
		if (hdr.active)
			bg_tone_map(x0, y0, x1, y1);
		return;
	}
#endif
	/* Display.glow's bloom over an 8-bit
	view */
	if (device.gl_ready && !hdr.active)
		halo_ml_glow_sdr(x0, y0, x1, y1);
	if (!device.gl_ready || !hdr.active)
		return;
	target = render_target_get(&device.back_buffer);
	if (!target || target->target.format != GL_RGBA16F)
		return;
	corners[0] = scaled_pixel(x0, target->target.scale[0]);
	corners[1] = scaled_pixel(y0, target->target.scale[1]);
	corners[2] = scaled_pixel(x1, target->target.scale[0]);
	corners[3] = scaled_pixel(y1, target->target.scale[1]);
	render_target_resolve(&target->target);
	/* (both found first: making a framebuffer binds it) */
	source = framebuffer_get(target->target.texture, 0);
	destination = target->target.samples ? framebuffer_find(target->target.multisample, 0, TRUE) : source;
	/* display.glow's bloom (modern_lighting.c) over the light past white,
	into the resolved texture the tone mapping reads */
	{
		int ml_corners[4] = { corners[0], corners[1], corners[2], corners[3] };

		halo_ml_bloom(target->target.texture, source, (int)target->target.gl_width, (int)target->target.gl_height,
			ml_corners);
	}
	if (xgpu_post_tone_map(source, destination, target->target.gl_width, target->target.gl_height, corners,
		&hdr.tone_mapping) && target->target.samples)
	{
		target->target.unresolved = TRUE;
	}
	glBindVertexArray(device.vertex_array);
	xgpu_gl_state_invalidate();
}
#endif

/* ---------- the back buffer's GL objects
for modern_lighting.c's passes over a window's 3D view, in the middle of the
frame (source/render/render.c): the depth buffer resolved into its texture,
the color too if asked, the framebuffer to draw over the view in (color
and depth-stencil, multisampled with multisampling, so that a stencil test
can leave out the first-person weapon), and the view's rectangle in the
target's pixels */
/* (modern_lighting.c: ray tracing is OpenGL's alone) whether OpenGL draws,
and whether bgfx does */
int halo_ml_renderer_ready(void)
{
#ifdef HALO_BGFX
	if (bg_active())
		return FALSE;
#endif
	return device.gl_ready ? TRUE : FALSE;
}

int halo_ml_renderer_bgfx(void)
{
#ifdef HALO_BGFX
	return bg_active() ? TRUE : FALSE;
#else
	return FALSE;
#endif
}

int halo_ml_targets_get(short x0, short y0, short x1, short y1, int resolve_color, struct halo_ml_targets *out)
{
	struct render_target_entry *color, *depth;

	memset(out, 0, sizeof(*out));
#ifdef HALO_BGFX
	if (bg_active())
		return FALSE;
#endif
	if (!device.gl_ready || !device.depth_stencil)
		return FALSE;
	color = render_target_get(&device.back_buffer);
	depth = render_target_get(device.depth_stencil);
	if (!color || !depth || color->target.gl_width != depth->target.gl_width ||
		color->target.gl_height != depth->target.gl_height)
	{
		return FALSE;
	}
	out->corners[0] = scaled_pixel(x0, color->target.scale[0]);
	out->corners[1] = scaled_pixel(y0, color->target.scale[1]);
	out->corners[2] = scaled_pixel(x1, color->target.scale[0]);
	out->corners[3] = scaled_pixel(y1, color->target.scale[1]);
	render_target_resolve(&depth->target);
	if (resolve_color)
		render_target_resolve(&color->target);
	out->color_texture = color->target.texture;
	out->depth_texture = depth->target.texture;
	out->width = (int)color->target.gl_width;
	out->height = (int)color->target.gl_height;
	out->samples = color->target.samples;
	out->hdr = color->target.format == GL_RGBA16F;
	/* (both found first: making a framebuffer binds it) */
	out->read_framebuffer = framebuffer_get(color->target.texture, 0);
	out->draw_framebuffer = color->target.samples ?
		framebuffer_find(color->target.multisample, depth->target.multisample, TRUE) :
		framebuffer_get(color->target.texture, depth->target.texture);
	return TRUE;
}

/* after a pass drew into draw_framebuffer: its texture's pixels are old
again with multisampling, and the game's state is the cache's no longer */
void halo_ml_targets_drawn(int drew)
{
	struct render_target_entry *color = render_target_get(&device.back_buffer);

	if (drew && color && color->target.samples)
		color->target.unresolved = TRUE;
	glBindVertexArray(device.vertex_array);
	xgpu_gl_state_invalidate();
}

/* ---------- display.hdr's settings, and its present */

static const char *const tone_mapping_names[NUMBER_OF_XGPU_TONE_MAPPINGS] = { "neutral", "aces", "reinhard" };

/* display.hdr's settings, if they have changed: the back buffer's entries
are made again in the format it takes (what they held is lost, and a frame
clears them before it draws); and the display's numbers, each frame */
static void hdr_read(void)
{
	const char *curve;
	double exposure;
	BOOL wanted, active;
	struct render_target_entry *entry;
	int value;
	BOOL hdr10 = FALSE;

#ifdef HALO_BGFX
	if (bg_active())
		hdr10 = bg_hdr10();
	else
#endif
	if (!device.gl_ready)
		return;
	if (hdr.read && hdr.read_at == config_changes() + halo_ml_lab_generation())
	{
		/* (the display's numbers matter only while the picture is HDR, or
		the window is: not every frame of an SDR game) */
		if (hdr.active || hdr.float_window)
			hdr_display_read(hdr10);
		return;
	}
	if (!hdr.read)
	{
#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER)
		hdr.float_window = platform_video_float_window();
#endif
		hdr.tone_mapping.peak = 1.0f;
		hdr.tone_mapping.ui = 1.0f;
	}
	hdr.read = TRUE;
	hdr.read_at = config_changes() + halo_ml_lab_generation();
	curve = config_string("display.hdr_tone_mapping");
	exposure = config_real("display.hdr_exposure");
	wanted = FALSE;
#if !defined(HALO_GL_ES) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_CONSOLE_GLES2)
	wanted = halo_ml_lab_hdr(config_boolean("display.hdr"));
#endif
	for (value = NUMBER_OF_XGPU_TONE_MAPPINGS - 1; value > 0 && strcmp(curve, tone_mapping_names[value]); value--)
	{
	}
	exposure = !(exposure >= XGPU_HDR_EXPOSURE_MINIMUM) ? XGPU_HDR_EXPOSURE_MINIMUM :
		exposure > XGPU_HDR_EXPOSURE_MAXIMUM ? XGPU_HDR_EXPOSURE_MAXIMUM : exposure;
	active = wanted;
#ifdef HALO_BGFX
	if (active && bg_active())
		active = bg_hdr_targets();
	else
#endif
	if (active && !xgpu_post_prepare_hdr())
		active = FALSE;
	/* (logged as it changes) */
	if (active != hdr.active || wanted != hdr.wanted ||
		(active && (value != hdr.tone_mapping.curve || (float)exposure != hdr.tone_mapping.exposure)))
	{
		if (active)
			platform_log("HDR: on, %s tone mapping%s, exposure %.2f", tone_mapping_names[value],
				strcmp(curve, tone_mapping_names[value]) ? " (the setting's is unknown)" : "", exposure);
		else if (wanted)
			platform_log("HDR: the renderer cannot draw it here, so off");
		else
			platform_log("HDR: off");
	}
	hdr.wanted = wanted;
	hdr.tone_mapping.curve = value;
	hdr.tone_mapping.exposure = (float)exposure;
	if (active != hdr.active)
	{
		hdr.active = active;
		for (entry = render_targets; entry; entry = entry->next)
		{
			if (!entry->screen_buffer || entry->target.depth)
				continue;
			/* (the multisampled renderbuffer takes the format when it is next
			made: render_target_multisample) */
			render_target_multisample(&entry->target, 0);
			entry->target.format = active ? GL_RGBA16F : GL_RGBA8;
			glBindTexture(GL_TEXTURE_2D, entry->target.texture);
			render_target_storage(&entry->target);
		}
		memset(recent_render_targets, 0, sizeof(recent_render_targets));
		xgpu_gl_state_invalidate();
	}
	hdr_display_read(hdr10);
}

/* the window's encoding (xgpu_tone_map_encoding's): linear for a
floating-point window, always (it shows what it is given as linear light:
the picture at paper white while the output is HDR, else at the desktop's
own SDR white, with no room above it); the picture as it is for an 8-bit
one. The overlay drawn into the window takes the same (ui_overlay.c). */
static void hdr_window_encoding(float encoding[4])
{
	if (!hdr.float_window)
		xgpu_tone_map_encoding(encoding, _xgpu_hdr_output_sdr, 0.0f, &hdr.tone_mapping);
	else if (hdr.output)
		xgpu_tone_map_encoding(encoding, _xgpu_hdr_output_linear, hdr.paper_white / hdr.output_white,
			&hdr.tone_mapping);
	else
	{
		struct xgpu_tone_mapping sdr = { 0 };

		sdr.peak = 1.0f;
		sdr.ui = 1.0f;
		xgpu_tone_map_encoding(encoding, _xgpu_hdr_output_linear, hdr.sdr_white, &sdr);
	}
}

/* display.gamma (BRIGHTNESS): the power the picture is raised to on its way
to the window, 1 / gamma for gamma 0.5 to 2; 1, the default, as drawn */
static float present_gamma_power(void)
{
#if defined(HALO_GL_ES) || defined(HALO_CONSOLE_GL_LAYER)
	return 1.0f;
#else
	double gamma = config_real("display.gamma");

	if (!(gamma == gamma) || gamma == 1.0)
		return 1.0f;
	return (float)(1.0 / (gamma < 0.5 ? 0.5 : gamma > 2.0 ? 2.0 : gamma));
#endif
}

/* the back buffer into the window's x, y, width, height by display.hdr's
shader, where a blit would not do (the back buffer is half floats, the
window is floating point, or display.gamma lifts or deepens the picture);
FALSE for the blit */
static BOOL shader_present(const struct render_target_entry *back_buffer, int x, int y, int width, int height)
{
	float encoding[4];
	float power = present_gamma_power();

	if (back_buffer->target.format != GL_RGBA16F && !hdr.float_window && power == 1.0f)
		return FALSE;
	hdr_window_encoding(encoding);
	if (!xgpu_post_present(back_buffer->target.texture, x, y, width, height, encoding, power))
		return FALSE;
	glBindVertexArray(device.vertex_array);
	return TRUE;
}

/* ---------- presentation */

/* a frame saved to debug.screenshot_directory as name<frame>.bmp: the
read framebuffer's width by height, its rows from the top if top_down
(a render target's) or else from the bottom (the window's) */
static void write_screenshot_from(const char *name, unsigned long width, unsigned long height, int top_down)
{
	const char *directory = *config_string("debug.screenshot_directory") ?
		config_string("debug.screenshot_directory") : NULL;
	unsigned char *pixels;
	char path[512];
	FILE *file;
	unsigned long row;
	unsigned char header[54] = { 'B', 'M' };
	unsigned long image_size = width * height * 4;

	if (!directory || !width || !height)
		return;
	pixels = malloc(image_size);
	if (!pixels)
		return;
	glReadPixels(0, 0, (GLsizei)width, (GLsizei)height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
	/* the display ignores destination alpha, which the game uses as scratch;
	image viewers would show it as transparency */
	for (row = 0; row < width * height; row++)
	{
#ifdef HALO_GL_ES
		unsigned char red = pixels[row * 4];

		pixels[row * 4] = pixels[row * 4 + 2];
		pixels[row * 4 + 2] = red;
#endif
		pixels[row * 4 + 3] = 0xff;
	}
	snprintf(path, sizeof(path), "%s/%s%05lu.bmp", directory, name, device.frame);
	file = fopen(path, "wb");
	if (file)
	{
		/* (the file's words are little-endian on every machine, so each is
		stored a byte at a time) */
		unsigned int words[][2] = {
			{ 2, (unsigned int)(54 + image_size) }, { 10, 54 }, { 14, 40 }, { 18, (unsigned int)width },
			/* (rows in the order read: negative from the top) */
			{ 22, top_down ? 0u - (unsigned int)height : (unsigned int)height },
			{ 26, 1 | 32u << 16 }, { 34, (unsigned int)image_size } };
		size_t word;

		for (word = 0; word < sizeof(words) / sizeof(words[0]); word++)
		{
			header[words[word][0]] = (unsigned char)words[word][1];
			header[words[word][0] + 1] = (unsigned char)(words[word][1] >> 8);
			header[words[word][0] + 2] = (unsigned char)(words[word][1] >> 16);
			header[words[word][0] + 3] = (unsigned char)(words[word][1] >> 24);
		}
		fwrite(header, 1, sizeof(header), file);
		for (row = 0; row < height; row++)
			fwrite(pixels + row * width * 4, 1, width * 4, file);
		fclose(file);
	}
	free(pixels);
}

/* the game's frame, as drawn (without the overlay) */
static void write_screenshot(struct render_target_entry *target)
{
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(target->target.texture, 0));
	write_screenshot_from("frame", target->target.gl_width, target->target.gl_height, TRUE);
}

/* the window as shown, the overlay's screens on the frame
(debug.screenshot_window) */
static void write_window_screenshot(int window_width, int window_height)
{
	glBindFramebuffer(GL_READ_FRAMEBUFFER, platform_window_framebuffer());
	write_screenshot_from("window", (unsigned long)window_width, (unsigned long)window_height, FALSE);
}

#ifndef HALO_GL_ES
/* the GPU copies the counts of the previous frame's tests into their slots
(given by name: Mesa's GL thread waits for everything before a
glGetQueryObjectuiv, even one into a bound buffer). A copy right after each
test stopped the GPU until that test's draws were through, hundreds of times
a frame in The Library; a frame later the draws are long done, so the copies
do not wait. */
typedef GLsync (GLAPIENTRY *visibility_fence_sync_proc)(GLenum condition, GLbitfield flags);
typedef GLenum (GLAPIENTRY *visibility_client_wait_sync_proc)(GLsync sync, GLbitfield flags, GLuint64 timeout);
typedef void (GLAPIENTRY *visibility_delete_sync_proc)(GLsync sync);

/* the fences' entry points (OpenGL 3.2's, loaded here alone: gl.h's list is
every build's, the consoles' layers too); none without all three */
static struct
{
	BOOL looked_up;
	visibility_fence_sync_proc fence_sync;
	visibility_client_wait_sync_proc client_wait_sync;
	visibility_delete_sync_proc delete_sync;
} visibility_sync;

static void visibility_sync_look_up(void)
{
	if (visibility_sync.looked_up)
		return;
	visibility_sync.looked_up = TRUE;
	visibility_sync.fence_sync = (visibility_fence_sync_proc)gl_function_extra("glFenceSync");
	visibility_sync.client_wait_sync = (visibility_client_wait_sync_proc)gl_function_extra("glClientWaitSync");
	visibility_sync.delete_sync = (visibility_delete_sync_proc)gl_function_extra("glDeleteSync");
	if (!visibility_sync.fence_sync || !visibility_sync.client_wait_sync || !visibility_sync.delete_sync)
		visibility_sync.fence_sync = NULL;
}

/* the copies the GPU is through, oldest first: their tests' numbers become
their slots' known numbers. Never waits (a fence polled with no timeout);
without fences a copy is taken as done three frames on */
static void visibility_copies_retire(void)
{
	while (device.visibility_copy_count)
	{
		unsigned long first = device.visibility_copy_first;
		unsigned long i;
		BOOL done;

		if (device.visibility_copies[first].fence)
		{
			GLenum state = visibility_sync.client_wait_sync(device.visibility_copies[first].fence, 0, 0);

			done = state == GL_ALREADY_SIGNALED || state == GL_CONDITION_SATISFIED || state == GL_WAIT_FAILED;
		}
		else
		{
			done = device.frame >= device.visibility_copies[first].frame + 3;
		}
		if (!done)
			break;
		for (i = 0; i < device.visibility_copies[first].count; i++)
		{
			device.visibility_known_number[device.visibility_copies[first].slots[i]] =
				device.visibility_copies[first].numbers[i];
		}
		if (device.visibility_copies[first].fence)
			visibility_sync.delete_sync(device.visibility_copies[first].fence);
		device.visibility_copies[first].fence = NULL;
		device.visibility_copy_first = (first + 1) % VISIBILITY_COPIES;
		device.visibility_copy_count--;
	}
}

static void visibility_copy_batch(void)
{
	unsigned long i, copy;

	if (!device.visibility_results)
		return;
	visibility_sync_look_up();
	visibility_copies_retire();
	/* this frame's tests wait for the next present */
	device.visibility_batch ^= 1;
	for (i = 0; i < device.visibility_batches[device.visibility_batch].count; i++)
	{
		glGetQueryBufferObjectuiv(device.visibility_batches[device.visibility_batch].queries[i],
			device.visibility_results_buffer, GL_QUERY_RESULT,
			(GLintptr)(device.visibility_batches[device.visibility_batch].slots[i] * sizeof(GLuint)));
	}
	if (device.visibility_batches[device.visibility_batch].count)
	{
		/* (all the copies the GPU may still be making: the oldest one's
		numbers are dropped, its slots keeping the numbers they had) */
		if (device.visibility_copy_count == VISIBILITY_COPIES)
		{
			unsigned long first = device.visibility_copy_first;

			if (device.visibility_copies[first].fence)
				visibility_sync.delete_sync(device.visibility_copies[first].fence);
			device.visibility_copies[first].fence = NULL;
			device.visibility_copy_first = (first + 1) % VISIBILITY_COPIES;
			device.visibility_copy_count--;
		}
		copy = (device.visibility_copy_first + device.visibility_copy_count++) % VISIBILITY_COPIES;
		device.visibility_copies[copy].count = device.visibility_batches[device.visibility_batch].count;
		device.visibility_copies[copy].frame = device.frame;
		memcpy(device.visibility_copies[copy].slots, device.visibility_batches[device.visibility_batch].slots,
			device.visibility_copies[copy].count * sizeof(device.visibility_copies[copy].slots[0]));
		memcpy(device.visibility_copies[copy].numbers, device.visibility_batches[device.visibility_batch].numbers,
			device.visibility_copies[copy].count * sizeof(device.visibility_copies[copy].numbers[0]));
		device.visibility_copies[copy].fence = visibility_sync.fence_sync ?
			visibility_sync.fence_sync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : NULL;
	}
	device.visibility_batches[device.visibility_batch].count = 0;
}

#endif
/* the loading screen's picture (progress_bar.c, made by the CPU in
port/linux/game/loading_screen.c): `rgba` bytes, its top row first, over the
whole back buffer */
void halo_draw_picture(const unsigned char *rgba, long width, long height)
{
	static GLuint texture;
	static long texture_width, texture_height;
	struct render_target_entry *back_buffer;

#ifdef HALO_BGFX
	/* (bgfx's back buffer is its own: d3d8_bgfx.inl, game issue #2614) */
	if (bg_active())
	{
		if (rgba && width > 0 && height > 0)
			bg_draw_picture(rgba, width, height);
		return;
	}
#endif
	if (!device.gl_ready || !rgba || width <= 0 || height <= 0)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	/* (what the back buffer's multisampled pixels hold first, so that the
	display's resolve leaves the picture) */
	render_target_resolve(&back_buffer->target);
	if (!texture)
		glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	if (texture_width != width || texture_height != height)
	{
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		texture_width = width;
		texture_height = height;
	}
	else
	{
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)width, (GLsizei)height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	}
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(texture, 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	{
		/* port: the picture keeps its shape (the Xbox drew its 640x480 on a
		4:3 screen): as large as the back buffer holds, centered, black
		around it, instead of stretched to a wide window */
		GLint target_width = (GLint)back_buffer->target.gl_width;
		GLint target_height = (GLint)back_buffer->target.gl_height;
		GLint fit_width = target_width;
		GLint fit_height = (GLint)((long long)target_width * height / width);
		GLint x0, y0;

		if (fit_height > target_height)
		{
			fit_height = target_height;
			fit_width = (GLint)((long long)target_height * width / height);
		}
		x0 = (target_width - fit_width) / 2;
		y0 = (target_height - fit_height) / 2;
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		/* (row 0 of the render target is the top of the picture, as of this
		texture) */
		glBlitFramebuffer(0, 0, (GLint)width, (GLint)height, x0, y0, x0 + fit_width, y0 + fit_height,
			GL_COLOR_BUFFER_BIT, GL_LINEAR);
	}
	xgpu_gl_state_invalidate();
	gl_check_errors("picture");
}

#ifdef HALO_CAPTURE
/* ---------- screenshots (capture.c): the window's picture, the overlay
over it, copied into a pixel buffer by the GPU just before the swap, and
read once its fence says the copy is done, a frame or two later; the frame
never waits for it. Nothing is made until the first one. */

typedef GLsync (GLAPIENTRY *gl_fence_sync_proc)(GLenum condition, GLbitfield flags);
typedef GLenum (GLAPIENTRY *gl_client_wait_sync_proc)(GLsync sync, GLbitfield flags, GLuint64 timeout);
typedef void (GLAPIENTRY *gl_delete_sync_proc)(GLsync sync);

static struct
{
	GLuint buffer;
	unsigned long buffer_size;
	GLsync fence;
	unsigned long width, height;
	unsigned long frames;
	BOOL pending;
	/* lent to the writer (capture_screenshot_lend) until released */
	BOOL mapped;
	volatile int released;
	BOOL looked_up;
	gl_fence_sync_proc fence_sync;
	gl_client_wait_sync_proc client_wait_sync;
	gl_delete_sync_proc delete_sync;
	/* the shot is the back buffer's (a floating-point window): its
	framebuffer, its rows from the top */
	BOOL from_frame;
	GLuint frame_framebuffer;
} gl_capture;

/* the fences' entry points (OpenGL 3.2's, loaded here alone: gl.h's list is
every build's, the consoles' layers too) */
static void gl_capture_look_up(void)
{
	if (gl_capture.looked_up)
		return;
	gl_capture.looked_up = TRUE;
	gl_capture.fence_sync = (gl_fence_sync_proc)gl_function_extra("glFenceSync");
	gl_capture.client_wait_sync = (gl_client_wait_sync_proc)gl_function_extra("glClientWaitSync");
	gl_capture.delete_sync = (gl_delete_sync_proc)gl_function_extra("glDeleteSync");
	if (!gl_capture.fence_sync || !gl_capture.client_wait_sync || !gl_capture.delete_sync)
		gl_capture.fence_sync = NULL;
}

/* whether the GPU is through a read-back's fence (or, without fences,
three frames on) */
static BOOL gl_capture_fence_done(GLsync fence, unsigned long frames)
{
	GLenum state;

	if (!fence)
		return frames >= 3;
	state = gl_capture.client_wait_sync(fence, 0, 0);
	return state == GL_ALREADY_SIGNALED || state == GL_CONDITION_SATISFIED || state == GL_WAIT_FAILED;
}

/* (x, y, width by height: the picture's part of the window, y from its
bottom as OpenGL counts, the black bars left out) */
static void gl_capture_frame(int x, int y, int width, int height)
{
	if (gl_capture.mapped)
	{
		/* (lent to the writer, mapped, until it has copied it) */
		if (!__atomic_load_n(&gl_capture.released, __ATOMIC_ACQUIRE))
			return;
		glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_capture.buffer);
		glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		gl_capture.mapped = FALSE;
		return;
	}
	if (gl_capture.pending)
	{
		BOOL done;

		gl_capture.frames++;
		if (gl_capture.fence)
		{
			GLenum state = gl_capture.client_wait_sync(gl_capture.fence, 0, 0);

			done = state == GL_ALREADY_SIGNALED || state == GL_CONDITION_SATISFIED || state == GL_WAIT_FAILED;
		}
		else
			/* (no fences: three frames is as far as the driver queues) */
			done = gl_capture.frames >= 3;
		if (!done)
			return;
		if (gl_capture.fence)
			gl_capture.delete_sync(gl_capture.fence);
		gl_capture.fence = NULL;
		gl_capture.pending = FALSE;
		{
			void *mapped;

			glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_capture.buffer);
			mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)gl_capture.buffer_size, GL_MAP_READ_BIT);
			/* (the writer copies it on its own thread; it stays mapped, and
			unused, until then) */
			if (mapped && capture_screenshot_lend(mapped, (long)gl_capture.width, (long)gl_capture.height,
				(long)gl_capture.width * 4, TRUE, !gl_capture.from_frame, &gl_capture.released))
			{
				gl_capture.mapped = TRUE;
			}
			else if (mapped)
				glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		}
		return;
	}
	/* (a window with no picture, minimized: the ask waits for one that has
	one) */
	if (width <= 0 || height <= 0 || !capture_screenshot_take())
		return;
	gl_capture_look_up();
	/* (a floating-point window holds linear light, which 8 bits of it are
	not a picture: the shot is the game's frame, read from the back buffer,
	its rows from the top, without the overlay) */
	gl_capture.from_frame = FALSE;
	if (hdr.float_window)
	{
		struct render_target_entry *back_buffer = render_target_get(&device.back_buffer);

		if (back_buffer)
		{
			gl_capture.from_frame = TRUE;
			x = y = 0;
			width = (int)back_buffer->target.gl_width;
			height = (int)back_buffer->target.gl_height;
			gl_capture.frame_framebuffer = framebuffer_get(back_buffer->target.texture, 0);
		}
	}
	gl_capture.width = (unsigned long)width;
	gl_capture.height = (unsigned long)height;
	if (!gl_capture.buffer)
		glGenBuffers(1, &gl_capture.buffer);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_capture.buffer);
	if (gl_capture.buffer_size != gl_capture.width * gl_capture.height * 4)
	{
		gl_capture.buffer_size = gl_capture.width * gl_capture.height * 4;
		glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)gl_capture.buffer_size, NULL, GL_STREAM_READ);
	}
	glBindFramebuffer(GL_READ_FRAMEBUFFER, gl_capture.from_frame ? gl_capture.frame_framebuffer :
		platform_window_framebuffer());
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	/* (the window's row 0 is the picture's bottom: the rows come bottom
	first, capture.c turns them over) */
	glReadPixels(x, y, (GLsizei)gl_capture.width, (GLsizei)gl_capture.height, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	gl_capture.fence = gl_capture.fence_sync ? gl_capture.fence_sync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : NULL;
	gl_capture.frames = 0;
	gl_capture.pending = TRUE;
}


/* ---------- clips (capture_clips.c): while they are on, the back buffer
scaled on the GPU to the clip's size and read into one of a few pixel
buffers behind a fence, each lent to the encoder once the GPU is through
it and unmapped once the encoder has converted it. A frame with every
buffer busy is skipped, never waited for. */

#define GL_CLIP_SLOTS 4

enum
{
	_gl_clip_free,
	_gl_clip_reading,
	_gl_clip_lent,
};

static struct
{
	GLuint texture;
	long texture_width, texture_height;
	struct
	{
		GLuint buffer;
		unsigned long size;
		GLsync fence;
		int state;
		volatile int released;
		unsigned long frames;
		double time;
		long width, height;
	} slots[GL_CLIP_SLOTS];
} gl_clip;

static void gl_clip_frame(struct render_target_entry *target)
{
	long width, height;
	double time;
	int index, slot = -1;

	/* what the encoder is through with, and what the GPU is through with,
	oldest first (the encoder wants them in order) */
	for (index = 0; index < GL_CLIP_SLOTS; index++)
	{
		if (gl_clip.slots[index].state == _gl_clip_lent &&
			__atomic_load_n(&gl_clip.slots[index].released, __ATOMIC_ACQUIRE))
		{
			glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_clip.slots[index].buffer);
			glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
			gl_clip.slots[index].state = _gl_clip_free;
		}
		if (gl_clip.slots[index].state == _gl_clip_reading)
			gl_clip.slots[index].frames++;
	}
	for (;;)
	{
		int oldest = -1;
		void *mapped;

		for (index = 0; index < GL_CLIP_SLOTS; index++)
		{
			if (gl_clip.slots[index].state == _gl_clip_reading &&
				(oldest < 0 || gl_clip.slots[index].time < gl_clip.slots[oldest].time))
			{
				oldest = index;
			}
		}
		if (oldest < 0 || !gl_capture_fence_done(gl_clip.slots[oldest].fence, gl_clip.slots[oldest].frames))
			break;
		if (gl_clip.slots[oldest].fence)
			gl_capture.delete_sync(gl_clip.slots[oldest].fence);
		gl_clip.slots[oldest].fence = NULL;
		glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_clip.slots[oldest].buffer);
		mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
			(GLsizeiptr)(gl_clip.slots[oldest].width * gl_clip.slots[oldest].height * 4), GL_MAP_READ_BIT);
		if (mapped && capture_clip_frame_lend(mapped, gl_clip.slots[oldest].width, gl_clip.slots[oldest].height,
			gl_clip.slots[oldest].width * 4, TRUE, gl_clip.slots[oldest].time, &gl_clip.slots[oldest].released))
		{
			gl_clip.slots[oldest].state = _gl_clip_lent;
		}
		else
		{
			if (mapped)
				glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
			gl_clip.slots[oldest].state = _gl_clip_free;
		}
	}
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

	if (!capture_clip_frame_due((long)target->target.gl_width, (long)target->target.gl_height, &width, &height,
		&time))
	{
		return;
	}
	for (index = 0; index < GL_CLIP_SLOTS && slot < 0; index++)
	{
		if (gl_clip.slots[index].state == _gl_clip_free)
			slot = index;
	}
	if (slot < 0)
		return;
	gl_capture_look_up();
	if (!gl_clip.texture || gl_clip.texture_width != width || gl_clip.texture_height != height)
	{
		GLint bound = 0;

		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
		if (!gl_clip.texture)
			glGenTextures(1, &gl_clip.texture);
		glBindTexture(GL_TEXTURE_2D, gl_clip.texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
		gl_clip.texture_width = width;
		gl_clip.texture_height = height;
	}
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	{
		/* (the lookups can make framebuffers and bind them: both first) */
		GLuint source = framebuffer_get(target->target.texture, 0);
		GLuint scaled = framebuffer_get(gl_clip.texture, 0);

		glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scaled);
		glBlitFramebuffer(0, 0, (GLint)target->target.gl_width, (GLint)target->target.gl_height, 0, 0, (GLint)width,
			(GLint)height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, scaled);
	}
	if (!gl_clip.slots[slot].buffer)
		glGenBuffers(1, &gl_clip.slots[slot].buffer);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, gl_clip.slots[slot].buffer);
	if (gl_clip.slots[slot].size != (unsigned long)(width * height * 4))
	{
		gl_clip.slots[slot].size = (unsigned long)(width * height * 4);
		glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)gl_clip.slots[slot].size, NULL, GL_STREAM_READ);
	}
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	glReadPixels(0, 0, (GLsizei)width, (GLsizei)height, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	gl_clip.slots[slot].fence = gl_capture.fence_sync ? gl_capture.fence_sync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : NULL;
	gl_clip.slots[slot].frames = 0;
	gl_clip.slots[slot].time = time;
	gl_clip.slots[slot].width = width;
	gl_clip.slots[slot].height = height;
	gl_clip.slots[slot].state = _gl_clip_reading;
}

#endif
/* debug.test_input's shot: the window as shown at the next present */
static BOOL test_screenshot_requested;

void halo_test_screenshot(void)
{
	test_screenshot_requested = TRUE;
}

void WINAPI D3DDevice_Present(CONST RECT *source_rectangle, CONST RECT *destination_rectangle,
	void *unused, void *unused2)
{
	static long screenshot_every = -1;
	static int screenshot_window = -1;
	struct render_target_entry *back_buffer;
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	uint64_t draw_hash_pixels = 0;
	BOOL draw_hash_read = FALSE;
#endif

	RENDER_TIME_BEGIN();

	(void)source_rectangle;
	(void)destination_rectangle;
	(void)unused;
	(void)unused2;
	if (screenshot_every < 0)
		screenshot_every = config_integer("debug.screenshot_every");
	if (screenshot_window < 0)
		screenshot_window = config_boolean("debug.screenshot_window") ? 1 : 0;

	/* (no back buffer without its memory: render_target_get finds nothing
	for a surface without Data, which d3d8_surface_initialize leaves when
	contiguous memory runs out, and logs; #1298) */
	back_buffer = device.gl_ready ? render_target_get(&device.back_buffer) : NULL;
	if (device.gl_ready && !back_buffer)
	{
		/* (said once: the frame is skipped, the window left black, and
		debug.txt says why) */
		static BOOL said;

		if (!said)
		{
			unsigned long width = 0, height = 0;
			BOOL depth = FALSE;
			int window_width = 0, window_height = 0;

			said = TRUE;
			surface_dimensions(&device.back_buffer, &width, &height, &depth);
			platform_video_drawable_size(&window_width, &window_height);
			platform_log("Direct3D: no back buffer to present (data %08lx, %lux%lu, format %08lx, window %dx%d): "
				"frames are skipped", (unsigned long)device.back_buffer.Data, width, height,
				(unsigned long)device.back_buffer.Format, window_width, window_height);
		}
	}
	if (back_buffer)
	{
		int window_width, window_height, width, height, x, y;
		GLuint read_framebuffer;
#ifdef HALO_IOS
		int area_x, area_y, area_width, area_height;
#endif
#if defined(HALO_GAME_BROWSER) && defined(HALO_CONSOLE_GLES2)
		/* (the picture's size: the back buffer's, or the screens' below) */
		GLint picture_width = (GLint)back_buffer->target.gl_width;
		GLint picture_height = (GLint)back_buffer->target.gl_height;
#else
#define picture_width ((GLint)back_buffer->target.gl_width)
#define picture_height ((GLint)back_buffer->target.gl_height)
#endif

		if (trace_frame())
			platform_log("present back buffer %08lx texture %u", (unsigned long)device.back_buffer.Data,
				back_buffer->target.texture);
		render_target_resolve(&back_buffer->target);
#ifndef HALO_GL_ES
		visibility_copy_batch();
#endif
#ifndef HALO_CONSOLE_NO_DRAW_HASH
		if (draw_hash_enabled())
		{
			draw_hash_pixels = draw_hash_picture(back_buffer);
			draw_hash_read = TRUE;
		}
#endif
		if (screenshot_every > 0 && !screenshot_window && device.frame % (unsigned long)screenshot_every == 0)
			write_screenshot(back_buffer); HALO2({ extern char halo_screenshot_name[64]; if (halo_screenshot_name[0]) { char halo2_shot[72]; snprintf(halo2_shot, sizeof(halo2_shot), "%s_", halo_screenshot_name); draw_log_shot(halo_screenshot_name); halo_screenshot_name[0] = 0; glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0)); write_screenshot_from(halo2_shot, back_buffer->target.gl_width, back_buffer->target.gl_height, TRUE); } })
#ifdef HALO_HALO2
		/* (Halo 3's own front end, h3_front_scene.inc: its background level's frame as drawn, without the overlay, read
		back once a shot to be shown again as a still while the menus come back - asked for only there) */
		{
			int h3_front_frame_wanted(void);
			void h3_front_frame_taken(unsigned char const *pixels, long width, long height, int bgra);

			if (h3_front_frame_wanted())
			{
				unsigned long size = back_buffer->target.gl_width * back_buffer->target.gl_height * 4;
				unsigned char *pixels = size ? malloc(size) : NULL;

				if (pixels)
				{
					glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
					glReadPixels(0, 0, (GLsizei)back_buffer->target.gl_width, (GLsizei)back_buffer->target.gl_height, GL_RGBA,
						GL_UNSIGNED_BYTE, pixels);
					h3_front_frame_taken(pixels, (long)back_buffer->target.gl_width, (long)back_buffer->target.gl_height, FALSE);
					free(pixels);
				}
			}
		}
#endif
#ifdef HALO_CAPTURE
		/* (a clip's frame: the game's, the HUD in it, before the overlay goes
		over; a screenshot is the window's, below) */
		gl_clip_frame(back_buffer);
#endif

		platform_video_drawable_size(&window_width, &window_height);
#ifdef HALO_IOS
		/* letterbox to the back buffer's aspect ratio, in the part of the
		window the picture is shown in (all of it, but on iPhone Duo part
		open like a laptop: port/ios/src/ios_touch.m) */
		platform_video_present_area(&area_x, &area_y, &area_width, &area_height);
		width = area_width;
		height = (int)((long)area_width * back_buffer->target.gl_height / back_buffer->target.gl_width);
		if (height > area_height)
		{
			height = area_height;
			width = (int)((long)area_height * back_buffer->target.gl_width / back_buffer->target.gl_height);
		}
		x = area_x + (area_width - width) / 2;
		/* (GL's rows count up from the bottom, the area's down from the top:
		the area's bottom row, then the picture centered above it, rounded as
		the whole window's is) */
		y = window_height - (area_y + area_height) + (area_height - height) / 2;
#else
		/* letterbox to the back buffer's aspect ratio */
		width = window_width;
		height = (int)((long)window_width * back_buffer->target.gl_height / back_buffer->target.gl_width);
		if (height > window_height)
		{
			height = window_height;
			width = (int)((long)window_height * back_buffer->target.gl_width / back_buffer->target.gl_height);
		}
		x = (window_width - width) / 2;
		y = (window_height - height) / 2;
#endif
		/* (the lookup can create a framebuffer and bind it to both targets,
		so it comes before the window is bound as the draw target) */
		read_framebuffer = framebuffer_get(back_buffer->target.texture, 0);
#if defined(HALO_GAME_BROWSER) && defined(HALO_CONSOLE_GLES2)
		/* the overlay's screens, when there are any, at the game's own 640x480:
		soft, as the picture they are over, and with text that can still be read,
		which performance mode's 240 lines cannot draw; and with a quarter of the
		window's pixels for the GPU to fill */
		if (ui_overlay_pending())
		{
			static GLuint screens;
			static BOOL screens_cleared;
			GLuint screens_framebuffer;

			if (!screens)
			{
				GLint bound = 0;

				glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
				glGenTextures(1, &screens);
				glBindTexture(GL_TEXTURE_2D, screens);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 640, 480, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				/* (not left bound where the next draw into it would sample it) */
				glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
			}
			glDisable(GL_SCISSOR_TEST);
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			/* (asked for after the picture's: making a framebuffer binds it
			for both) */
			screens_framebuffer = framebuffer_get(screens, 0);
			if (!screens_cleared)
			{
				/* (its memory holds whatever was last there) */
				screens_cleared = TRUE;
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, screens_framebuffer);
				glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
				glClear(GL_COLOR_BUFFER_BIT);
			}
			glBindFramebuffer(GL_READ_FRAMEBUFFER, read_framebuffer);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, screens_framebuffer);
			glBlitFramebuffer(0, 0, picture_width, picture_height, 0, 0, 640, 480, GL_COLOR_BUFFER_BIT, GL_LINEAR);
			ui_overlay_present_to(screens_framebuffer, 640, 480);
			xgpu_gl_state_invalidate();
			read_framebuffer = screens_framebuffer;
			picture_width = 640;
			picture_height = 480;
		}
#endif
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, platform_window_framebuffer());
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		/* (display.hdr's back buffer, or display.hdr_output's window, by a
		shader: a blit neither makes the pixels linear nor clamps them as the
		tone mapping left them) */
		if (!shader_present(back_buffer, x, y, width, height))
		{
			glBindFramebuffer(GL_READ_FRAMEBUFFER, read_framebuffer);
			/* row 0 of the render target is the top of the picture */
			glBlitFramebuffer(0, 0, picture_width, picture_height,
				x, y + height, x + width, y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
		}
#undef picture_width
#undef picture_height
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_GLES2)
		/* the overlay's screens, over the picture at the window's resolution
		(ui_overlay.c), in the window's encoding (a floating-point window's
		linear light) */
		{
			float encoding[4];

			hdr_window_encoding(encoding);
			ui_overlay_set_output(encoding);
		}
		ui_overlay_present(x, y, width, height, window_width, window_height);
#endif
#ifndef HALO_GL_ES
		/* the picture's alpha is the render target's, which the game uses
		for its own blending, not coverage: the window is opaque whatever
		the driver gave its pixels (sdl_platform.c asks for none) */
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, platform_window_framebuffer());
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
#endif
#ifdef HALO_CAPTURE
		/* (a player's screenshot: the window as shown, the overlay's screens,
		DELTA and the toasts on the picture, before it is swapped away) */
		gl_capture_frame(x, y, width, height);
#endif
		/* (the window as shown, before it is swapped away; and the one
		debug.test_input's shot asks for) */
		if ((screenshot_every > 0 && screenshot_window && device.frame % (unsigned long)screenshot_every == 0) ||
			test_screenshot_requested)
		{
			test_screenshot_requested = FALSE;
			write_window_screenshot(window_width, window_height);
		}
		platform_video_swap();
		xgpu_gl_state_invalidate();
		xgpu_texture_cache_begin_frame();
#ifdef HALO_GL_ES
		if (xgpu_capabilities.atomic_counters)
		{
			/* this frame's counts, for when the GPU is done with it (the
			barrier makes the shaders' counter writes visible to the copy,
			which ES 3.1 does not promise without one) */
			glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
			glBindBuffer(GL_COPY_READ_BUFFER, device.visibility_counters);
			glBindBuffer(GL_COPY_WRITE_BUFFER, device.counter_snapshots[device.buffer_ring]);
			glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, 0,
				VISIBILITY_TEST_SLOTS * sizeof(GLuint));
			glBindBuffer(GL_COPY_READ_BUFFER, 0);
			glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
		}
		host_gl_fence_frame((unsigned int)device.buffer_ring);
		device.buffer_ring = (device.buffer_ring + 1) % STREAM_BUFFER_RING;
		host_gl_wait_frame((unsigned int)device.buffer_ring);
		if (xgpu_capabilities.atomic_counters && device.ring_test_count[device.buffer_ring])
		{
			unsigned long ring = device.buffer_ring;
			unsigned long test;

			/* the GPU has passed that frame's fence: its copy is complete,
			and the slot is free for this frame's tests. A driver that
			won't map the copy (#2472: the counts all 0, no lens flares or
			light glows) counts with the queries from now on, as an ES 3.0
			GPU does: whether any pixel passed */
			if (!host_gl_read_buffer(device.counter_snapshots[ring], 0, VISIBILITY_TEST_SLOTS * sizeof(GLuint),
				device.counter_values))
			{
				platform_log("GPU: the visibility counts can't be read back; lens flares use queries");
				xgpu_capabilities.atomic_counters = FALSE;
				memset(device.ring_test_count, 0, sizeof(device.ring_test_count));
			}
			for (test = 0; test < device.ring_test_count[ring]; test++)
			{
				device.visibility_latest[device.ring_tests[ring][test][0]] = visibility_unscaled(
					device.counter_values[device.ring_tests[ring][test][1]], device.ring_tests[ring][test][0]);
				device.visibility_known_number[device.ring_tests[ring][test][0]] = device.ring_test_numbers[ring][test];
			}
			device.ring_test_count[ring] = 0;
		}
		device.stream_buffer = device.stream_buffers[device.buffer_ring];
		device.index_buffer = device.index_buffers[device.buffer_ring];
		device.stream_offset = 0;
		device.index_offset = 0;
#else
		/* orphan next frame (or, with display.gl_buffer_ring, the ring's
		next) */
		device.stream_offset = STREAM_BUFFER_SIZE;
		device.index_offset = INDEX_BUFFER_SIZE;
#endif
	}
#ifdef HALO_BGFX
	if (bg_active())
		bg_present();
#endif
#ifdef HALO_VULKAN
	if (vk_active())
		vk_present();
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
	if (cr_active())
		cr_present();
#endif
#ifdef HALO_SHADER_PREP
	prep_present();
#endif
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (draw_hash_enabled())
		draw_hash_present(draw_hash_read ? &draw_hash_pixels : NULL);
#endif
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	draw_list_frame_end();
#endif
	device.frame++;
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	draw_list_frame_start();
#endif
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	platform_fixed_step_frame();
#endif
	stats.presents++;
#ifdef HALO_BGFX
	if (debug_settings.statistics)
	{
		/* a frame's work: from the end of the last frame's wait to this one
		drawn, without the 60 Hz pacing below */
		double busy = stats_seconds() - stats_frame_start;

		if (stats_frame_start > 0.0)
		{
			stats_busy_total += busy;
			if (busy > stats_busy_worst)
				stats_busy_worst = busy;
			char account[384] = "";

#ifdef HALO_BGFX
			if (bg_active())
				bg_frame_account(account, sizeof(account));
#endif
			if (busy > STATS_SLOW_FRAME_SECONDS)
			{
				platform_log("slow frame %lu: %.1f ms; %lu shaders compiled in %.1f ms, textures %.1f ms%s", device.frame,
					busy * 1000.0, stats_frame.compiles, stats_frame.compile_seconds * 1000.0,
					stats_frame.texture_seconds * 1000.0, account);
			}
		}
		memset(&stats_frame, 0, sizeof(stats_frame));
	}
#endif
	if (debug_settings.statistics && device.frame % 60 == 0)
	{
#ifdef HALO_BGFX
		platform_log("frame %lu: work %.2f ms a frame, worst %.2f ms", device.frame, stats_busy_total * 1000.0 / 60.0,
			stats_busy_worst * 1000.0);
		stats_busy_total = stats_busy_worst = 0.0;
#endif
#ifdef HALO_GL_ES
		platform_log("frame %lu: %lu draws, %lu immediate, %lu clears, %lu target changes; skipped %lu no program, %lu no target, %lu link; "
			"%lu KB mirrored, %lu KB streamed; %lu indexed, %lu from the mirror's indices, %lu drawn from them",
			device.frame, stats.draws / stats.presents, stats.immediate_draws / stats.presents, stats.clears / stats.presents,
			stats.target_changes / stats.presents, stats.skipped_no_program, stats.skipped_no_target, stats.skipped_link,
			stats.mirrored_bytes / stats.presents / 1024, stats.streamed_bytes / stats.presents / 1024,
			stats.indexed / stats.presents, stats.indexed_mirrored / stats.presents, stats.indexed_direct / stats.presents);
#else
		platform_log("frame %lu: %lu draws, %lu immediate, %lu clears, %lu target changes; skipped %lu no program, %lu no target, %lu link; "
			"%lu KB mirrored, %lu KB streamed",
			device.frame, stats.draws / stats.presents, stats.immediate_draws / stats.presents, stats.clears / stats.presents,
			stats.target_changes / stats.presents, stats.skipped_no_program, stats.skipped_no_target, stats.skipped_link,
			stats.mirrored_bytes / stats.presents / 1024, stats.streamed_bytes / stats.presents / 1024);
#endif
		memset(&stats, 0, sizeof(stats));
	}
	RENDER_TIME_END();
	platform_pump_events();

	/* (the wait below is for vertical blanks, which come from their own
	thread: it is started here too, since the game can present more than two
	frames before it sets its vertical blank callback or waits for a vertical
	blank itself. A slow machine's loading screen did, and waited forever) */
	if (!halo_interpolation_enabled())
		vertical_blank_start();
	pthread_mutex_lock(&vertical_blank_lock);
	/* the Xbox keeps at most two frames queued behind its 60 Hz display;
	with interpolation, frames come at the real display's rate instead,
	paced by vsync (platform_video_swap) */
	if (halo_interpolation_enabled())
	{
		flip_count++;
	}
	else
	{
		while (pending_flips >= 2 && !thread_stop_requested())
			pthread_cond_wait(&vertical_blank_condition, &vertical_blank_lock);
		pending_flips++;
	}
	pthread_mutex_unlock(&vertical_blank_lock);
#ifdef HALO_BGFX
	if (debug_settings.statistics)
		stats_frame_start = stats_seconds();
#endif
}

HRESULT WINAPI D3DDevice_PersistDisplay(void)
{
	return S_OK;
}

#ifdef HALO_BGFX
#include "d3d8_bgfx.inl"
#endif
#ifdef HALO_VULKAN
#include "d3d8_vk.inl"
#endif
#ifdef HALO_CONSOLE_NATIVE_RENDERER
#include "d3d8_console.inl"
#endif
#ifdef HALO_SHADER_PREP
#include "d3d8_shader_prep.inl"
#endif
/* OpenSauce maps' post-processing (port/linux/game/opensauce_postprocess.c) */
#include "opensauce_postprocess_gl.inl"
#ifndef HALO_CONSOLE_NO_DRAW_HASH
#include "d3d8_draw_hash.inl"
#endif

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* (port) Halo 2 mode: a pass's own fragment program (Project Ark's
d3d8_gl.c custom_fragment) - the draws while one is set keep their
translated vertex program, its outputs xD0..xT3 and xFog, and use the
caller's fragment program, its samplers tex0..tex3 and texture_scale as the
translated programs', and h2u: the caller's uniforms, h2u[0] filled here
with the viewport in the target's pixels (x y width height, as
gl_FragCoord counts them). NULL: the translated programs again. Each source
(a constant of the caller's) compiled once */
static struct
{
	const char *source;
	GLuint fragment;
	float uniforms[56][4];   /* (Halo 3 mode's water: 42; the per-pixel object material program: 52) */
	int uniform_count;
} halo2_custom_fragment;

#define HALO2_CUSTOM_SHADERS 32
static struct
{
	const char *source;
	GLuint shader;
} halo2_custom_shaders[HALO2_CUSTOM_SHADERS];
static int halo2_custom_shader_count;

#define HALO2_CUSTOM_PROGRAMS 64
static struct
{
	struct program_entry *entry;
	GLint uniforms;
	/* (a fragment-only program's h2u as last uploaded - not uploaded again when the same -, and
	its extra samplers' locations, looked up and set to their units once: a sampler uniform keeps its unit) */
	float last[56][4];
	int last_count;
	BOOL samplers_known;
	GLint sampler_locations[16];
} halo2_custom_programs[HALO2_CUSTOM_PROGRAMS];
static int halo2_custom_program_count;

static void halo2_custom_fragment_set(const char *source, const float *uniforms, int vec4_count)
{
	int i;

	halo2_custom_fragment.source = source;
	halo2_custom_fragment.fragment = 0;
	if (vec4_count > 55)
		vec4_count = 55;
	halo2_custom_fragment.uniform_count = source ? vec4_count + 1 : 0;
	if (source && uniforms && vec4_count > 0)
		memcpy(&halo2_custom_fragment.uniforms[1][0], uniforms, sizeof(float) * 4 * (size_t)vec4_count);
	if (!source)
		return;
	for (i = 0; i < halo2_custom_shader_count; i++)
	{
		if (halo2_custom_shaders[i].source == source)
		{
			halo2_custom_fragment.fragment = halo2_custom_shaders[i].shader;
			return;
		}
	}
	halo2_custom_fragment.fragment = xgpu_shader_cache_compile(GL_FRAGMENT_SHADER, source, "Halo 2 pass fragment");
	if (halo2_custom_shader_count < HALO2_CUSTOM_SHADERS)
	{
		halo2_custom_shaders[halo2_custom_shader_count].source = source;
		halo2_custom_shaders[halo2_custom_shader_count++].shader = halo2_custom_fragment.fragment;
	}
}

/* (port) Halo 3 mode's water pass (rasterizer_xbox_water.c, from Project
Ark's d3d8_gl.c custom_extra): a custom fragment program's textures past
the device's four stages, tex4..tex9 - each the texture bound at one of the
device's stages when it was asked for (halo_custom_fragment_extra(slot,
stage, wrap): wrap 0 repeating with its mips, 1 clamped, 3 with mips made
here once from its first level: a cube this engine holds one level of) or,
stage -1, a copy of the scene's depth as it stands (clamped, unfiltered: 0
near to 1 far). Slot -1: none again. Bound while a custom fragment program
is set (halo2_custom_uniforms); only Halo 3 mode's water asks for them */
/* (16 - Halo 3 mode's terrain draws a blend map and up to four layers' maps at once, h3_tex4.inc) */
#define HALO2_CUSTOM_EXTRA_TEXTURES 16
static struct
{
	GLenum target;
	GLuint texture;
	int wrap;
	GLuint sampler;      /* (a sampler of h3t4_sampler_get's in wrap's place; 0 none) */
} halo2_custom_extra[HALO2_CUSTOM_EXTRA_TEXTURES];
static struct
{
	GLuint texture, samplers[8];
	GLsizei width, height;
	DWORD anisotropy;
} halo2_custom_extra_state;

static void halo2_custom_extra_set(int slot, int stage, int wrap)
{
	if (slot < 0 || slot >= HALO2_CUSTOM_EXTRA_TEXTURES)
	{
		memset(halo2_custom_extra, 0, sizeof(halo2_custom_extra));
		return;
	}
	halo2_custom_extra[slot].texture = 0;
	halo2_custom_extra[slot].sampler = 0;
	if (!device.gl_ready)
		return;
	if (!halo2_custom_extra_state.samplers[0])
	{
		int i;

		glGenSamplers(8, halo2_custom_extra_state.samplers);
		for (i = 0; i < 3; i++)
		{
			GLenum address = i == 0 ? GL_REPEAT : GL_CLAMP_TO_EDGE;

			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_WRAP_S, address);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_WRAP_T, address);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_WRAP_R, address);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_MAG_FILTER, i == 2 ? GL_NEAREST : GL_LINEAR);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_MIN_FILTER,
				i == 2 ? GL_NEAREST : i == 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
		}
		/* (Halo 3's material textures - h3_tex4.inc: 3 trilinear repeating, 4 point (mips too) repeating,
		5 trilinear clamped, 6 trilinear mirrored along u, repeating along v; anisotropy set as they are used) */
		for (i = 3; i < 8; i++)
		{
			GLenum u = i == 5 ? GL_CLAMP_TO_EDGE : i == 6 ? GL_MIRRORED_REPEAT : GL_REPEAT;
			GLenum v = i == 5 ? GL_CLAMP_TO_EDGE : GL_REPEAT;

			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_WRAP_S, u);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_WRAP_T, v);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_MAG_FILTER, i == 4 ? GL_NEAREST : GL_LINEAR);
			glSamplerParameteri(halo2_custom_extra_state.samplers[i], GL_TEXTURE_MIN_FILTER,
				i == 4 ? GL_NEAREST_MIPMAP_NEAREST : i == 7 ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
		}
	}
	if (stage < 0)
	{
		struct render_target_entry *color, *depth;
		GLsizei width, height;

		if (!device.render_target || !device.depth_stencil)
			return;
		color = render_target_get(device.render_target);
		depth = render_target_get(device.depth_stencil);
		if (!color || !depth || depth->target.format != GL_DEPTH24_STENCIL8)
			return;
		width = (GLsizei)depth->target.gl_width;
		height = (GLsizei)depth->target.gl_height;
		/* (with multisampling the depth is drawn into the target's renderbuffer: its samples put into the texture
		first, as the post passes do - else the copy held the texture's stale depth, the water's bed read as at the
		camera and the water left out of the picture) */
		render_target_resolve(&depth->target);
		if (!halo2_custom_extra_state.texture)
			glGenTextures(1, &halo2_custom_extra_state.texture);
		if (halo2_custom_extra_state.width != width || halo2_custom_extra_state.height != height)
		{
			glBindTexture(GL_TEXTURE_2D, halo2_custom_extra_state.texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
			halo2_custom_extra_state.width = width;
			halo2_custom_extra_state.height = height;
		}
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(color->target.texture, depth->target.texture));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(0, halo2_custom_extra_state.texture));
		glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(color->target.texture, depth->target.texture));
		glBindTexture(GL_TEXTURE_2D, halo2_custom_extra_state.texture);
		glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
		xgpu_gl_state_invalidate();
		halo2_custom_extra[slot].target = GL_TEXTURE_2D;
		halo2_custom_extra[slot].texture = halo2_custom_extra_state.texture;
		halo2_custom_extra[slot].wrap = 2;
		return;
	}
	if (stage < D3DTSS_MAXSTAGES)
	{
		D3DBaseTexture *texture = device.textures[stage];
		struct xgpu_render_target *target = texture && texture->Data ? xgpu_render_target_find(texture->Data) : NULL;
		struct xgpu_texture_description description;

		if (!texture || !texture->Data)
			return;
		if (target)
		{
			halo2_custom_extra[slot].target = GL_TEXTURE_2D;
			halo2_custom_extra[slot].texture = target->texture;
		}
		else
			halo2_custom_extra[slot].texture = xgpu_texture_get((const DWORD *)texture, NULL, &halo2_custom_extra[slot].target, &description);
		halo2_custom_extra[slot].wrap = wrap == 1 ? 1 : 0;
		if (wrap == 3 && halo2_custom_extra[slot].texture)
		{
			static GLuint done[32];
			static int done_count;
			int i;

			for (i = 0; i < done_count && done[i] != halo2_custom_extra[slot].texture; i++)
				;
			if (i == done_count)
			{
				glBindTexture(halo2_custom_extra[slot].target, halo2_custom_extra[slot].texture);
				glTexParameteri(halo2_custom_extra[slot].target, GL_TEXTURE_MAX_LEVEL, 1000);
				glGenerateMipmap(halo2_custom_extra[slot].target);
				done[done_count < 32 ? done_count++ : 31] = halo2_custom_extra[slot].texture;
				xgpu_gl_state_invalidate();
			}
		}
	}
}

#include "../game/halo2/h3_tex4_gl.h"
/* Halo 3 mode's material textures as the game stores them (port/linux/game/halo2/h3_tex4.inc,
h3_tex4_gl.h): texture id of the level's store (its generation: a new level's ids are new textures), made from the
caller's levels in their GL format (the game's BC blocks, or 8-bit texels), bound at a custom program's extra slot or
in a stage's texture's place */
#define H3T4_GL_TEXTURES 8192
static struct
{
	GLuint names[H3T4_GL_TEXTURES];
	unsigned long generation[H3T4_GL_TEXTURES];
	unsigned long bytes_of[H3T4_GL_TEXTURES];
	unsigned long long bytes;
	long count;
} h3t4_gl;

#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83f0
#endif
#define H3T4_GL_SRGB_DXT1 0x8c4c
#define H3T4_GL_SRGB_ALPHA_DXT1 0x8c4d
#define H3T4_GL_SRGB_ALPHA_DXT3 0x8c4e
#define H3T4_GL_SRGB_ALPHA_DXT5 0x8c4f
#define H3T4_GL_RED_RGTC1 0x8dbb
#define H3T4_GL_RG_RGTC2 0x8dbd
#define H3T4_GL_SRGB8_ALPHA8 0x8c43
#define H3T4_GL_SWIZZLE_RGBA 0x8e46

static void h3t4_gl_forget(int id)
{
	if (h3t4_gl.names[id])
	{
		int stage;

		glDeleteTextures(1, &h3t4_gl.names[id]);
		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
			if (h3t4_stages[stage].name == h3t4_gl.names[id])
				h3t4_stages[stage].texture = NULL, h3t4_stages[stage].name = 0;
		h3t4_gl.names[id] = 0;
		h3t4_gl.bytes -= h3t4_gl.bytes_of[id];
		h3t4_gl.bytes_of[id] = 0;
		h3t4_gl.count--;
		xgpu_gl_state_invalidate();
	}
}

static int h3t4_texture_make(int id, unsigned long generation, struct h3t4_gl_upload const *upload)
{
	GLuint name;
	GLenum internal = 0, error;
	int base, srgb, level;
	unsigned long bytes = 0;

	if (id < 0 || id >= H3T4_GL_TEXTURES || !device.gl_ready || !upload || upload->level_count < 1)
		return 0;
	h3t4_gl_forget(id);
	base = upload->format % _h3t4_gl_srgb_offset;
	srgb = upload->format >= _h3t4_gl_srgb_offset;
	switch (base)
	{
		case _h3t4_gl_rgba8: internal = srgb ? H3T4_GL_SRGB8_ALPHA8 : GL_RGBA8; break;
		case _h3t4_gl_rg8: internal = GL_RG8; break;
		case _h3t4_gl_bc1: internal = srgb ? H3T4_GL_SRGB_DXT1 : GL_COMPRESSED_RGB_S3TC_DXT1_EXT; break;
		case _h3t4_gl_bc1a: internal = srgb ? H3T4_GL_SRGB_ALPHA_DXT1 : GL_COMPRESSED_RGBA_S3TC_DXT1_EXT; break;
		case _h3t4_gl_bc2: internal = srgb ? H3T4_GL_SRGB_ALPHA_DXT3 : GL_COMPRESSED_RGBA_S3TC_DXT3_EXT; break;
		case _h3t4_gl_bc3: internal = srgb ? H3T4_GL_SRGB_ALPHA_DXT5 : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT; break;
		case _h3t4_gl_bc4: internal = H3T4_GL_RED_RGTC1; break;
		case _h3t4_gl_bc5: internal = H3T4_GL_RG_RGTC2; break;
		default: return 0;
	}
	while (glGetError() != GL_NO_ERROR)
		;
	glGenTextures(1, &name);
	glBindTexture(GL_TEXTURE_2D, name);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, upload->level_count - 1);
	for (level = 0; level < upload->level_count; level++)
	{
		struct h3t4_gl_level const *l = &upload->levels[level];

		if (base == _h3t4_gl_rgba8)
			glTexImage2D(GL_TEXTURE_2D, level, internal, l->width, l->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, l->data);
		else if (base == _h3t4_gl_rg8)
			glTexImage2D(GL_TEXTURE_2D, level, internal, l->width, l->height, 0, GL_RG, GL_UNSIGNED_BYTE, l->data);
		else
			glCompressedTexImage2D(GL_TEXTURE_2D, level, internal, l->width, l->height, 0, (GLsizei)l->size, l->data);
		bytes += l->size;
	}
	if (upload->swizzle)
	{
		static GLint const swizzles[4][4] =
		{
			{ GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA },
			{ GL_RED, GL_RED, GL_RED, GL_GREEN },
			{ GL_RED, GL_RED, GL_RED, GL_ONE },
			{ GL_ZERO, GL_ZERO, GL_ZERO, GL_RED },
		};

		glTexParameteriv(GL_TEXTURE_2D, H3T4_GL_SWIZZLE_RGBA, swizzles[upload->swizzle & 3]);
	}
	error = glGetError();
	xgpu_gl_state_invalidate();
	if (error != GL_NO_ERROR)
	{
		static int told;

		glDeleteTextures(1, &name);
		if (told++ < 16)
			platform_log("h3 tex4: GL refused a texture (%dx%d format %d, %d levels): error 0x%x", upload->levels[0].width,
				upload->levels[0].height, upload->format, upload->level_count, (unsigned)error);
		return 0;
	}
	h3t4_gl.names[id] = name;
	h3t4_gl.generation[id] = generation;
	h3t4_gl.bytes_of[id] = bytes;
	h3t4_gl.bytes += bytes;
	h3t4_gl.count++;
	return 1;
}

/* a material texture entry's sampler: code = filter x 9 + address u x 3 + address v
(filter 0 trilinear, 1 point - mips too -, 2 bilinear - no mip blending; address 0 wrap, 1 clamp, 2 mirror), made once;
trilinear and bilinear take the player's anisotropy (a higher anisotropy than the 360's is allowed on PC) */
static GLuint h3t4_sampler_get(int code)
{
	static GLuint samplers[27];
	static DWORD anisotropy_of[27];
	DWORD anisotropy = forced_anisotropy();
	int filter, u, v;
	static GLenum const address[3] = { GL_REPEAT, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT };

	if (code < 0 || code >= 27)
		code = 0;
	filter = code / 9;
	u = code / 3 % 3;
	v = code % 3;
	if (!samplers[code])
	{
		glGenSamplers(1, &samplers[code]);
		glSamplerParameteri(samplers[code], GL_TEXTURE_WRAP_S, address[u]);
		glSamplerParameteri(samplers[code], GL_TEXTURE_WRAP_T, address[v]);
		glSamplerParameteri(samplers[code], GL_TEXTURE_MAG_FILTER, filter == 1 ? GL_NEAREST : GL_LINEAR);
		glSamplerParameteri(samplers[code], GL_TEXTURE_MIN_FILTER,
			filter == 1 ? GL_NEAREST_MIPMAP_NEAREST : filter == 2 ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
		anisotropy_of[code] = (DWORD)-1;
	}
	if (filter != 1 && anisotropy_of[code] != anisotropy)
	{
		glSamplerParameterf(samplers[code], GL_TEXTURE_MAX_ANISOTROPY, anisotropy ? (float)anisotropy : 1.0f);
		anisotropy_of[code] = anisotropy;
	}
	return samplers[code];
}

static int h3t4_texture_bind(int slot, int id, unsigned long generation, int sampler)
{
	if (slot < 0 || slot >= HALO2_CUSTOM_EXTRA_TEXTURES || id < 0 || id >= H3T4_GL_TEXTURES || !device.gl_ready)
		return 0;
	halo2_custom_extra_set(slot, D3DTSS_MAXSTAGES, 1);   /* (the samplers made; the slot cleared) */
	if (!h3t4_gl.names[id] || h3t4_gl.generation[id] != generation)
		return 0;
	{
		DWORD anisotropy = forced_anisotropy();

		if (anisotropy != halo2_custom_extra_state.anisotropy)
		{
			int i;

			for (i = 3; i < 8; i++)
				if (i != 4)
					glSamplerParameterf(halo2_custom_extra_state.samplers[i], GL_TEXTURE_MAX_ANISOTROPY, anisotropy ? (float)anisotropy : 1.0f);
			halo2_custom_extra_state.anisotropy = anisotropy;
		}
	}
	halo2_custom_extra[slot].target = GL_TEXTURE_2D;
	halo2_custom_extra[slot].texture = h3t4_gl.names[id];
	halo2_custom_extra[slot].wrap = 3;
	halo2_custom_extra[slot].sampler = h3t4_sampler_get(sampler);
	return 1;
}

static void h3t4_stage_set(int stage, void const *texture, int id, unsigned long generation)
{
	if (stage < 0 || stage >= D3DTSS_MAXSTAGES)
		return;
	h3t4_stages[stage].texture = NULL;
	h3t4_stages[stage].name = 0;
	if (!texture || id < 0 || id >= H3T4_GL_TEXTURES || !h3t4_gl.names[id] || h3t4_gl.generation[id] != generation)
		return;
	h3t4_stages[stage].texture = (D3DBaseTexture *)texture;
	h3t4_stages[stage].name = h3t4_gl.names[id];
}

/* (M4) every texture not of keep_generation let go (keep 0: all) */
static void h3t4_release(unsigned long keep_generation)
{
	int id;

	if (!device.gl_ready)
		return;
	for (id = 0; id < H3T4_GL_TEXTURES; id++)
		if (h3t4_gl.names[id] && (!keep_generation || h3t4_gl.generation[id] != keep_generation))
			h3t4_gl_forget(id);
}

static void h3t4_release_id(int id)
{
	if (id >= 0 && id < H3T4_GL_TEXTURES && device.gl_ready)
		h3t4_gl_forget(id);
}

/* set by h3_object_light.c's h3_model_scale_draw: the draws now are a Halo 3 level's model's, lit at a quarter */
int halo_h3_model_scale_draw;

/* the video memory the driver reports free, MB: GL_NVX_gpu_memory_info's current available, else
GL_ATI_meminfo's texture free memory; -1 neither */
static long h3t4_vram_mb(void)
{
	GLint v[4] = { 0, 0, 0, 0 };

	if (!device.gl_ready)
		return -1;
	while (glGetError() != GL_NO_ERROR)
		;
	glGetIntegerv(0x9049, v);   /* (GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, KB) */
	if (glGetError() == GL_NO_ERROR && v[0] > 0)
		return v[0] / 1024;
	v[0] = 0;
	glGetIntegerv(0x87fc, v);   /* (TEXTURE_FREE_MEMORY_ATI: KB free, largest block, ...) */
	if (glGetError() == GL_NO_ERROR && v[0] > 0)
		return v[0] / 1024;
	return -1;
}

/* (for tests) the store's textures made and their bytes (h3_tex4.inc logs them) */
static void h3t4_texture_stats(long *count, unsigned long long *bytes)
{
	*count = h3t4_gl.count;
	*bytes = h3t4_gl.bytes;
}

/* (the bound program's tex4..tex9 to their units, each texture there) */
static void halo2_custom_extra_bind(struct program_entry *entry, int known)
{
	int i;

	/* (a known program's sampler locations found and set once - known: its halo2_custom_programs index, -1 none) */
	if (known >= 0 && !halo2_custom_programs[known].samplers_known)
	{
		for (i = 0; i < HALO2_CUSTOM_EXTRA_TEXTURES; i++)
		{
			char name[8];

			snprintf(name, sizeof(name), "tex%d", D3DTSS_MAXSTAGES + i);
			halo2_custom_programs[known].sampler_locations[i] = glGetUniformLocation(entry->program, name);
			if (halo2_custom_programs[known].sampler_locations[i] >= 0)
				glUniform1i(halo2_custom_programs[known].sampler_locations[i], D3DTSS_MAXSTAGES + i);
		}
		halo2_custom_programs[known].samplers_known = TRUE;
	}
	for (i = 0; i < HALO2_CUSTOM_EXTRA_TEXTURES; i++)
	{
		char name[8];
		GLint location;

		if (!halo2_custom_extra[i].texture)
			continue;
		if (known >= 0)
		{
			if (halo2_custom_programs[known].sampler_locations[i] < 0)
				continue;
		}
		else
		{
			snprintf(name, sizeof(name), "tex%d", D3DTSS_MAXSTAGES + i);
			location = glGetUniformLocation(entry->program, name);
			if (location < 0)
				continue;
			glUniform1i(location, D3DTSS_MAXSTAGES + i);
		}
		glActiveTexture(GL_TEXTURE0 + D3DTSS_MAXSTAGES + (GLenum)i);
		glBindTexture(halo2_custom_extra[i].target, halo2_custom_extra[i].texture);
		glBindSampler(D3DTSS_MAXSTAGES + (GLuint)i, halo2_custom_extra[i].sampler ? halo2_custom_extra[i].sampler :
			halo2_custom_extra_state.samplers[halo2_custom_extra[i].wrap]);
		gl_state.active_texture = GL_TEXTURE0 + D3DTSS_MAXSTAGES + (GLenum)i;
	}
}


/* (port) Halo 3 mode's water: a custom fragment program's extra texture
made from the caller's RGBA bytes (the ripple buffer, h3_water.c), its
slot's texture (clamped, filtered) until replaced */
static GLuint halo2_custom_image_textures[HALO2_CUSTOM_EXTRA_TEXTURES];
static GLsizei halo2_custom_image_sizes[HALO2_CUSTOM_EXTRA_TEXTURES][2];

static void halo2_custom_extra_image(int slot, int width, int height, const unsigned char *rgba)
{
	if (slot < 0 || slot >= HALO2_CUSTOM_EXTRA_TEXTURES || !device.gl_ready || !rgba || width <= 0 || height <= 0)
		return;
	halo2_custom_extra_set(slot, D3DTSS_MAXSTAGES, 1);   /* (the samplers made; the slot cleared) */
	if (!halo2_custom_image_textures[slot])
		glGenTextures(1, &halo2_custom_image_textures[slot]);
	glBindTexture(GL_TEXTURE_2D, halo2_custom_image_textures[slot]);
	if (halo2_custom_image_sizes[slot][0] != width || halo2_custom_image_sizes[slot][1] != height)
	{
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
		halo2_custom_image_sizes[slot][0] = width, halo2_custom_image_sizes[slot][1] = height;
	}
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	xgpu_gl_state_invalidate();
	halo2_custom_extra[slot].target = GL_TEXTURE_2D;
	halo2_custom_extra[slot].texture = halo2_custom_image_textures[slot];
	halo2_custom_extra[slot].wrap = 1;
}

/* (port) Halo 3 mode's water splashes: camera-facing sprites drawn straight
into the frame - vertex_count vertices of 12 floats (x y in the viewport's
-1..1, its view depth, alpha; u v, black point, mode; r g b, grey - 1: a
y8/ay8 sprite, its alpha its grey -),
triangles - with the texture at stage's, alpha blended, added or (additive 2,
parameters[2] 2) multiplied, each
fragment behind the scene's depth (halo2_custom_extra slot 0's copy: near,
far in parameters[0..1]) left out and near it faded; the colour times its
own and the sprite's grey. Mode 1 (stage -1: no texture): the fog under the
water - its u v black point the corner's ray (forward part 1), its r g b the
fog's colour and its fourth the fog's density; parameters[4..5] the
camera's and the surface's heights, [6] the least fog */
static struct
{
	GLuint program, vertex_array, buffer;
	GLint parameters;
	BOOL failed;
} halo2_billboard_state;

static GLuint bloom_program_make(const char *vertex, const char *fragment, const char *what);

static void halo2_custom_billboards(const float *vertices, int vertex_count, int stage, int additive, const float *parameters)
{
	struct render_target_entry *color, *depth;
	D3DBaseTexture *texture;
	struct xgpu_render_target *target_texture;
	struct xgpu_texture_description description;
	GLuint gl_texture = 0;
	GLenum gl_target = GL_TEXTURE_2D;
	GLint x, y, width, height;

	if (!device.gl_ready || !vertices || vertex_count < 3 || stage < -1 || stage >= D3DTSS_MAXSTAGES || halo2_billboard_state.failed ||
		!device.render_target || !device.depth_stencil || !halo2_custom_extra[0].texture)
	{
		static int told;

		if (told++ < 4)
			platform_log("h3 water: sprites not drawn: %d vertices, failed %d, depth copy %u", vertex_count, (int)halo2_billboard_state.failed,
				halo2_custom_extra[0].texture);
		return;
	}
	if (!halo2_billboard_state.program)
	{
#define BILLBOARD_VERTEX_INPUTS \
	"layout(location = 0) in vec4 a;\nlayout(location = 1) in vec4 b;\nlayout(location = 2) in vec4 e;\n" \
	"out vec4 va;\nout vec4 vb;\nout vec4 ve;\n"
		halo2_billboard_state.program = bloom_program_make(
			/* (a context without glClipControl - macOS's 4.1, an older driver's: rows
			from the bottom and depth -1..1, as the translated programs flip them,
			nv2a_vsh.c; else the sprites draw upside down) */
			XGPU_GL_LEGACY ?
				BILLBOARD_VERTEX_INPUTS "void main() { va = a; vb = b; ve = e; gl_Position = vec4(a.x, -a.y, -1.0, 1.0); }\n" :
				BILLBOARD_VERTEX_INPUTS "void main() { va = a; vb = b; ve = e; gl_Position = vec4(a.xy, 0.0, 1.0); }\n",
			"in vec4 va;\nin vec4 vb;\nin vec4 ve;\nout vec4 c;\nuniform sampler2D sprite;\nuniform sampler2D scene_depth;\nuniform vec4 p[3];\n"
			"void main() {\n"
			"  float d = texelFetch(scene_depth, ivec2(gl_FragCoord.xy), 0).r;\n"
			"  float z = p[0].x * p[0].y / (p[0].y - d * (p[0].y - p[0].x));\n"
			"  if (vb.w > 0.5) {\n"
			"    vec3 ray = vb.xyz;\n"
			"    float t = d >= 1.0 ? 1.0e5 : z;\n"
			"    if (ray.z > 0.0001) t = min(t, (p[1].y - p[1].x) / ray.z);\n"
			"    float fog = 1.0 - exp(-ve.w * t * length(ray));\n"
			"    c = vec4(ve.rgb, clamp(p[1].z + (1.0 - p[1].z) * fog, 0.0, 1.0) * va.w);\n"
			"    return;\n"
			"  }\n"
			"  if (va.z > z + 0.02) discard;\n"
			"  vec4 t = texture(sprite, vb.xy);\n"
			"  float l = max(t.r, max(t.g, t.b));\n"
			"  float alpha = ve.w > 0.5 ? min(t.a, l) : t.a;\n"
			"  if (vb.z > 0.0) alpha = clamp((alpha - vb.z) / max(1.0 - vb.z, 0.001), 0.0, 1.0);\n"
			"  alpha *= va.w * clamp((z - va.z) / 0.12, 0.0, 1.0);\n"
			"  c = vec4(ve.rgb * (0.55 + 0.45 * l), alpha);\n"
			"  if (p[0].z > 1.5) c = vec4(mix(vec3(1.0), c.rgb, alpha), 1.0);\n"
			"  else if (p[0].z > 0.5) c = vec4(c.rgb * alpha, 1.0);\n"
			"}\n", "Halo 3 water sprites");
#undef BILLBOARD_VERTEX_INPUTS
		if (!halo2_billboard_state.program)
		{
			halo2_billboard_state.failed = TRUE;
			return;
		}
		glGenVertexArrays(1, &halo2_billboard_state.vertex_array);
		glGenBuffers(1, &halo2_billboard_state.buffer);
		glBindVertexArray(halo2_billboard_state.vertex_array);
		glBindBuffer(GL_ARRAY_BUFFER, halo2_billboard_state.buffer);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float), (const void *)0);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float), (const void *)(4 * sizeof(float)));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float), (const void *)(8 * sizeof(float)));
		glUseProgram(halo2_billboard_state.program);
		glUniform1i(glGetUniformLocation(halo2_billboard_state.program, "sprite"), 0);
		glUniform1i(glGetUniformLocation(halo2_billboard_state.program, "scene_depth"), 1);
		halo2_billboard_state.parameters = glGetUniformLocation(halo2_billboard_state.program, "p");
	}
	texture = stage >= 0 ? device.textures[stage] : NULL;
	if (stage >= 0 && (!texture || !texture->Data))
		return;
	target_texture = texture ? xgpu_render_target_find(texture->Data) : NULL;
	if (target_texture)
		gl_texture = target_texture->texture;
	else if (texture)
		gl_texture = xgpu_texture_get((const DWORD *)texture, NULL, &gl_target, &description);
	color = render_target_get(device.render_target);
	depth = render_target_get(device.depth_stencil);
	if ((stage >= 0 && (!gl_texture || gl_target != GL_TEXTURE_2D)) || !color || !depth)
	{
		static int told;

		if (told++ < 4)
			platform_log("h3 water: sprites not drawn: texture %u target %x, targets %d %d", gl_texture, gl_target, color != NULL, depth != NULL);
		return;
	}
	x = target_pixel((float)device.viewport.X, 0);
	y = target_pixel((float)device.viewport.Y, 1);
	width = target_pixel((float)(device.viewport.X + device.viewport.Width), 0) - x;
	height = target_pixel((float)(device.viewport.Y + device.viewport.Height), 1) - y;
	if (height < 0)
		y += height, height = -height;
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(color->target.texture, depth->target.texture));
	glViewport(x, y, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	if (additive == 2)
		glBlendFunc(GL_DST_COLOR, GL_ZERO);
	else
		glBlendFunc(additive ? GL_ONE : GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(halo2_billboard_state.program);
	glUniform4fv(halo2_billboard_state.parameters, 3, parameters);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, gl_texture);
	glBindSampler(0, halo2_custom_extra_state.samplers[1]);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, halo2_custom_extra[0].texture);
	glBindSampler(1, halo2_custom_extra_state.samplers[2]);
	glBindVertexArray(halo2_billboard_state.vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, halo2_billboard_state.buffer);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vertex_count * 12 * sizeof(float), vertices, GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, vertex_count);
	glBindSampler(0, 0);
	glBindSampler(1, 0);
	glActiveTexture(GL_TEXTURE0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	xgpu_gl_state_invalidate();
}

/* (h2_particle_styles.c's pointer, NULL until a device can draw them: set
as the game starts, as Ark's device_create sets it) */
extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);
extern void (*halo_custom_fragment_extra)(int slot, int stage, int wrap);
extern void (*halo_custom_vertex_extra)(int on);
static void halo2_custom_vertex_extra_set(int on);
extern void (*halo_custom_fragment_image)(int slot, int width, int height, const unsigned char *rgba);
extern void (*halo_custom_billboards)(const float *vertices, int vertex_count, int stage, int additive, const float *parameters);

/* (port) Halo 2 mode: a pass's own vertex and fragment programs (Project
Ark's d3d8_gl.c custom_program; h2_materials_render.c's per-pixel model
pass): the draws while one is set use both, the vertex program reading the
draw's attributes by their registers (v0..v15, a packed normal's as a uint)
and the vertex constants as c[192], with viewport_scale, viewport_offset and
screen_offset as the translated programs have them; the fragment program
tex0..tex3 and texture_scale as theirs, and h2u: the caller's uniforms as
they are (none filled here). NULL sources: the translated programs again */
static struct
{
	const char *vertex_source;
	const char *fragment_source;
	GLuint vertex;
	GLuint fragment;
	const float *uniforms;
	int uniform_count;
} halo2_custom_pair;

static GLuint halo2_custom_shader_get(GLenum type, const char *source, const char *what)
{
	GLuint shader;
	int i;

	for (i = 0; i < halo2_custom_shader_count; i++)
	{
		if (halo2_custom_shaders[i].source == source)
			return halo2_custom_shaders[i].shader;
	}
	shader = xgpu_shader_cache_compile(type, source, what);
	if (halo2_custom_shader_count < HALO2_CUSTOM_SHADERS)
	{
		halo2_custom_shaders[halo2_custom_shader_count].source = source;
		halo2_custom_shaders[halo2_custom_shader_count++].shader = shader;
	}
	return shader;
}

static void halo2_custom_pair_set(const char *vertex_source, const char *fragment_source, const float *uniforms,
	int vec4_count)
{
	if (!vertex_source || !fragment_source)
	{
		halo2_custom_pair.vertex_source = halo2_custom_pair.fragment_source = NULL;
		halo2_custom_pair.vertex = halo2_custom_pair.fragment = 0;
		halo2_custom_pair.uniforms = NULL;
		halo2_custom_pair.uniform_count = 0;
		return;
	}
	halo2_custom_pair.vertex_source = vertex_source;
	halo2_custom_pair.fragment_source = fragment_source;
	halo2_custom_pair.vertex = halo2_custom_shader_get(GL_VERTEX_SHADER, vertex_source, "Halo 2 pass vertex");
	halo2_custom_pair.fragment = halo2_custom_shader_get(GL_FRAGMENT_SHADER, fragment_source, "Halo 2 pass fragment");
	halo2_custom_pair.uniforms = uniforms;
	halo2_custom_pair.uniform_count = vec4_count;
}

/* (h2_materials_render.c's pointer: NULL until a device can run them) */
extern void (*h2_materials_custom_program)(const char *vertex_source, const char *fragment_source,
	const float *uniforms, int vec4_count);

#ifdef HALO_SHADER_PREP
/* (halo2_mode.c's: a level's load begins; d3d8_shader_prep.inl) */
extern void (*halo_gpu_level_loading)(const char *name);
static void prep_level_loading(const char *name);
#endif

/* (installed once OpenGL is ready, never under bgfx: their callers take a
NULL pointer as no device that can run them) */
void halo2_custom_fragment_install(void)
{
	halo_custom_fragment_program = halo2_custom_fragment_set;
	halo_custom_fragment_extra = halo2_custom_extra_set;
	halo_custom_vertex_extra = halo2_custom_vertex_extra_set;
	halo_custom_fragment_image = halo2_custom_extra_image;
	halo_custom_billboards = halo2_custom_billboards;
	h2_materials_custom_program = halo2_custom_pair_set;
	halo_h3t4_texture_make = h3t4_texture_make;
	halo_h3t4_texture_bind = h3t4_texture_bind;
	halo_h3t4_texture_stats = h3t4_texture_stats;
	halo_h3t4_stage_set = h3t4_stage_set;
	halo_h3t4_release = h3t4_release;
	halo_h3t4_release_id = h3t4_release_id;
	halo_h3t4_vram_mb = h3t4_vram_mb;
	halo_h3t4_no_swizzle = 0;
	halo_h3t4_passes = NULL;
#ifdef HALO_SHADER_PREP
	halo_gpu_level_loading = prep_level_loading;
#endif
}

/* the draw's vertex shader with xVertexExtra (attribute 3's length); 0 if it does not compile */
extern int nv2a_vertex_extra_output;
static BOOL halo2_custom_vertex_extra;

static void halo2_custom_vertex_extra_set(int on)
{
	halo2_custom_vertex_extra = on != 0;
}

static GLuint vertex_shader_extra_get(struct vertex_shader_object *program, BOOL immediate)
{
	int variant = immediate ? 1 : 0;
	unsigned long mask = immediate ? 0 : device.vertex_shader->packed_mask;

	if (program->extra_mask_plus_one[variant] != mask + 1)
	{
		char *source;

		nv2a_vertex_extra_output = 1;
		source = nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count, mask, NULL, FALSE);
		nv2a_vertex_extra_output = 0;
		program->extra_shader[variant] = source ?
			xgpu_shader_cache_compile(GL_VERTEX_SHADER, source, "Halo 3 object vertex") : 0;
		program->extra_mask_plus_one[variant] = mask + 1;
		free(source);
	}
	return program->extra_shader[variant];
}

struct program_entry *halo2_custom_program_entry(struct vertex_shader_object *program, BOOL immediate)
{
	if (halo2_custom_pair.vertex_source)
		return halo2_custom_pair.vertex && halo2_custom_pair.fragment ?
			program_get(halo2_custom_pair.vertex, halo2_custom_pair.fragment) : NULL;
	if (!halo2_custom_fragment.source || !halo2_custom_fragment.fragment)
		return NULL;
	if (halo2_custom_vertex_extra)
	{
		GLuint extra = vertex_shader_extra_get(program, immediate);

		return extra ? program_get(extra, halo2_custom_fragment.fragment) : NULL;
	}
	return program_get(vertex_shader_get(program, immediate, FALSE, FALSE), halo2_custom_fragment.fragment);
}


#ifndef HALO_GL_ES
/* (a Halo 3 sky's layer: its program's values - h3_sky_layer.h; the viewport the draw's) */
static BOOL h3_sky_layer_uniforms(struct program_entry *entry)
{
	GLint location;

	if (!halo_h3_sky_layer || !entry || halo2_custom_fragment.source || halo2_custom_pair.vertex_source ||
		(location = glGetUniformLocation(entry->program, "h2u")) < 0)
	{
		return FALSE;
	}
	halo_h3_sky_values[0][0] = (float)target_pixel((float)device.viewport.X, 0);
	halo_h3_sky_values[0][1] = (float)target_pixel((float)device.viewport.Y, 1);
	halo_h3_sky_values[0][2] = (float)target_pixel((float)(device.viewport.X + device.viewport.Width), 0) - halo_h3_sky_values[0][0];
	halo_h3_sky_values[0][3] = (float)target_pixel((float)(device.viewport.Y + device.viewport.Height), 1) - halo_h3_sky_values[0][1];
	glUniform4fv(location, H3_SKY_LAYER_VALUES, &halo_h3_sky_values[0][0]);
	return TRUE;
}
#endif

void halo2_custom_uniforms(struct program_entry *entry)
{
	GLint location = -1;
	int i;

#ifndef HALO_GL_ES
	if (h3_sky_layer_uniforms(entry))
		return;
#endif
	/* (a pair's uniforms as the caller gave them) */
	if (halo2_custom_pair.vertex_source && entry && entry->fragment_shader == halo2_custom_pair.fragment &&
		entry->vertex_shader == halo2_custom_pair.vertex)
	{
		for (i = 0; i < halo2_custom_program_count && halo2_custom_programs[i].entry != entry; i++)
			;
		if (i < halo2_custom_program_count)
			location = halo2_custom_programs[i].uniforms;
		else
		{
			location = glGetUniformLocation(entry->program, "h2u");
			if (halo2_custom_program_count < HALO2_CUSTOM_PROGRAMS)
			{
				halo2_custom_programs[halo2_custom_program_count].entry = entry;
				halo2_custom_programs[halo2_custom_program_count++].uniforms = location;
			}
		}
		if (location >= 0 && halo2_custom_pair.uniforms && halo2_custom_pair.uniform_count > 0)
			glUniform4fv(location, halo2_custom_pair.uniform_count, halo2_custom_pair.uniforms);
		return;
	}
	if (!halo2_custom_fragment.source || !entry || entry->fragment_shader != halo2_custom_fragment.fragment)
		return;
	for (i = 0; i < halo2_custom_program_count && halo2_custom_programs[i].entry != entry; i++)
		;
	if (i < halo2_custom_program_count)
		location = halo2_custom_programs[i].uniforms;
	else
	{
		location = glGetUniformLocation(entry->program, "h2u");
		if (halo2_custom_program_count < HALO2_CUSTOM_PROGRAMS)
		{
			memset(&halo2_custom_programs[halo2_custom_program_count], 0, sizeof(halo2_custom_programs[0]));
			halo2_custom_programs[halo2_custom_program_count].entry = entry;
			halo2_custom_programs[halo2_custom_program_count++].uniforms = location;
		}
	}
	if (location < 0)
		return;
	halo2_custom_fragment.uniforms[0][0] = (float)target_pixel((float)device.viewport.X, 0);
	halo2_custom_fragment.uniforms[0][1] = (float)target_pixel((float)device.viewport.Y, 1);
	halo2_custom_fragment.uniforms[0][2] = (float)target_pixel((float)(device.viewport.X + device.viewport.Width), 0) -
		halo2_custom_fragment.uniforms[0][0];
	halo2_custom_fragment.uniforms[0][3] = (float)target_pixel((float)(device.viewport.Y + device.viewport.Height), 1) -
		halo2_custom_fragment.uniforms[0][1];
	if (i < halo2_custom_program_count)
	{
		size_t bytes = sizeof(float) * 4 * (size_t)halo2_custom_fragment.uniform_count;

		if (halo2_custom_programs[i].last_count != halo2_custom_fragment.uniform_count ||
			memcmp(halo2_custom_programs[i].last, halo2_custom_fragment.uniforms, bytes))
		{
			glUniform4fv(location, halo2_custom_fragment.uniform_count, &halo2_custom_fragment.uniforms[0][0]);
			memcpy(halo2_custom_programs[i].last, halo2_custom_fragment.uniforms, bytes);
			halo2_custom_programs[i].last_count = halo2_custom_fragment.uniform_count;
		}
		halo2_custom_extra_bind(entry, (int)i);
		return;
	}
	glUniform4fv(location, halo2_custom_fragment.uniform_count, &halo2_custom_fragment.uniforms[0][0]);
	halo2_custom_extra_bind(entry, -1);
}

/* (prepare_draw: a draw whose translated uniforms are the last draw's
still takes a Halo 2 pass's own - a pass drawn twice with other h2u, the
model pass's relief and specular, between the same states) */
struct program_entry *halo2_custom_uniforms_then(struct program_entry *entry)
{
	halo2_custom_uniforms(entry);
	return entry;
}

/* (port) Halo 2 mode: Halo 2's bloom over a Halo 2 level's frame (Project
Ark's d3d8_gl.c bloom_pass; h2_bloom.c asks it with the sky's values) - the
frame's bright part, blurred at a quarter of 480 lines, laid over the frame
with Halo 2's screen blend */
enum
{
	BLOOM_HEIGHT = 480,
	BLOOM_THRESHOLD_PROGRAM = 0,
	BLOOM_BLUR_PROGRAM,
	BLOOM_COMPOSITE_PROGRAM,
	BLOOM_PROGRAMS,
	BLOOM_DOWNSAMPLED = 0,
	BLOOM_DOWNSAMPLED2,
	BLOOM_PRIMARY,
	BLOOM_SECONDARY,
	BLOOM_TARGETS
};

static struct
{
	GLuint programs[BLOOM_PROGRAMS], vertex_array, linear;
	GLuint targets[BLOOM_TARGETS];
	GLint step[BLOOM_PROGRAMS], value[BLOOM_PROGRAMS];
	GLsizei width, height;
	BOOL failed;
} bloom_pass_state;

static GLuint bloom_program_make(const char *vertex, const char *fragment, const char *what)
{
	char vertex_text[1024], fragment_text[1536];
	GLuint vertex_shader, fragment_shader, program = 0;
	GLint linked = 0;

	snprintf(vertex_text, sizeof(vertex_text), "#version 450 core\n%s", vertex);
	snprintf(fragment_text, sizeof(fragment_text), "#version 450 core\n%s", fragment);
	vertex_shader = xgpu_compile_shader(GL_VERTEX_SHADER, vertex_text, "bloom vertex");
	fragment_shader = xgpu_compile_shader(GL_FRAGMENT_SHADER, fragment_text, what);
	if (vertex_shader && fragment_shader)
	{
		program = glCreateProgram();
		glAttachShader(program, vertex_shader);
		glAttachShader(program, fragment_shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (!linked)
			program = 0;
	}
	if (vertex_shader)
		glDeleteShader(vertex_shader);
	if (fragment_shader)
		glDeleteShader(fragment_shader);
	return program;
}

static BOOL bloom_pass_ready(GLsizei width, GLsizei height)
{
	static const char *vertex =
		"out vec2 texcoord;\n"
		"void main()\n"
		"{\n"
		"	vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"	texcoord = corner;\n"
		"	gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";
	static const char *threshold =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform vec2 step_size;\n"
		"uniform float value;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec3 sum = texture(picture, texcoord + step_size).rgb;\n"
		"	sum += texture(picture, texcoord + step_size * vec2(-1.0, 1.0)).rgb;\n"
		"	sum += texture(picture, texcoord + step_size * vec2(1.0, -1.0)).rgb;\n"
		"	sum += texture(picture, texcoord - step_size).rgb;\n"
		"	color = vec4(clamp((sum * 0.25 - vec3(value)) * 4.0, 0.0, 1.0), 0.0);\n"
		"}\n";
	static const char *blur =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform vec2 step_size;\n"
		"uniform float value;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec3 sum = texture(picture, texcoord + step_size).rgb;\n"
		"	sum += texture(picture, texcoord + step_size * vec2(-1.0, 1.0)).rgb;\n"
		"	sum += texture(picture, texcoord + step_size * vec2(1.0, -1.0)).rgb;\n"
		"	sum += texture(picture, texcoord - step_size).rgb;\n"
		"	color = vec4(sum * value, 0.0);\n"
		"}\n";
	static const char *composite =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform vec2 step_size;\n"
		"uniform float value;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	color = vec4(2.0 * value * texture(picture, texcoord).rgb, 0.0);\n"
		"}\n";
	int i;

	if (bloom_pass_state.failed)
		return FALSE;
	if (!bloom_pass_state.programs[0])
	{
		bloom_pass_state.programs[BLOOM_THRESHOLD_PROGRAM] = bloom_program_make(vertex, threshold, "bloom threshold");
		bloom_pass_state.programs[BLOOM_BLUR_PROGRAM] = bloom_program_make(vertex, blur, "bloom blur");
		bloom_pass_state.programs[BLOOM_COMPOSITE_PROGRAM] = bloom_program_make(vertex, composite, "bloom composite");
		for (i = 0; i < BLOOM_PROGRAMS; i++)
		{
			if (!bloom_pass_state.programs[i])
			{
				bloom_pass_state.programs[0] = 0;
				bloom_pass_state.failed = TRUE;
				return FALSE;
			}
			bloom_pass_state.step[i] = glGetUniformLocation(bloom_pass_state.programs[i], "step_size");
			bloom_pass_state.value[i] = glGetUniformLocation(bloom_pass_state.programs[i], "value");
		}
		glGenVertexArrays(1, &bloom_pass_state.vertex_array);
		glGenSamplers(1, &bloom_pass_state.linear);
		glSamplerParameteri(bloom_pass_state.linear, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glSamplerParameteri(bloom_pass_state.linear, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glSamplerParameteri(bloom_pass_state.linear, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glSamplerParameteri(bloom_pass_state.linear, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glGenTextures(BLOOM_TARGETS, bloom_pass_state.targets);
	}
	if (bloom_pass_state.width != width || bloom_pass_state.height != height)
	{
		for (i = 0; i < BLOOM_TARGETS; i++)
		{
			int shift = i == BLOOM_DOWNSAMPLED ? 0 : i == BLOOM_DOWNSAMPLED2 ? 1 : 2;

			glBindTexture(GL_TEXTURE_2D, bloom_pass_state.targets[i]);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width >> shift, height >> shift, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
		}
		bloom_pass_state.width = width;
		bloom_pass_state.height = height;
	}
	return TRUE;
}

static void bloom_draw(int program, GLuint destination, GLsizei width, GLsizei height, GLuint source,
	float step_x, float step_y, float value)
{
	glBindFramebuffer(GL_FRAMEBUFFER, destination);
	glViewport(0, 0, width, height);
	glUseProgram(bloom_pass_state.programs[program]);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, source);
	glBindSampler(0, bloom_pass_state.linear);
	if (bloom_pass_state.step[program] >= 0)
		glUniform2f(bloom_pass_state.step[program], step_x, step_y);
	glUniform1f(bloom_pass_state.value[program], value);
	glDrawArrays(GL_TRIANGLES, 0, 3);
}


static void bloom_pass(float threshold, float brightness)
{
	static const float blur_amount = 3.992f;   /* (0x407f7cee, the screen effects' call) */
	static const float box_factor = 0.25f;
	struct render_target_entry *back_buffer;
	GLuint *targets = bloom_pass_state.targets;
	GLsizei frame_width, frame_height, width, height, small_width, small_height;
	int source, destination, pass;
	float step = 1.0f;
	GLuint composite;

#ifdef HALO_BGFX
	/* (bgfx's: d3d8_bgfx.inl, the same passes) */
	if (bg_active())
	{
		bg_h2_bloom(threshold, brightness);
		return;
	}
#endif
	if (!device.gl_ready || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	frame_width = (GLsizei)back_buffer->target.gl_width;
	frame_height = (GLsizei)back_buffer->target.gl_height;
	if (frame_width <= 0 || frame_height <= 0)
		return;
	/* (a target 480 high at the frame's aspect; widths even, the two
	stretches halve them exactly) */
	height = BLOOM_HEIGHT;
	width = ((GLsizei)((float)BLOOM_HEIGHT * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3;
	if (!bloom_pass_ready(width, height))
		return;
	/* (with multisampling the frame is in the multisampled renderbuffer:
	resolved first, so that its texture holds this frame, and the bloom laid
	over the renderbuffer, which the next resolve copies over the texture -
	drawn into the texture alone, the default MSAA 2x lost the bloom) */
	render_target_resolve(&back_buffer->target);
	composite = back_buffer->target.samples ? framebuffer_find(back_buffer->target.multisample, 0, TRUE) :
		framebuffer_get(back_buffer->target.texture, 0);
	small_width = width >> 2, small_height = height >> 2;
	glBindVertexArray(bloom_pass_state.vertex_array);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	/* (the frame at 480 lines, as the Xbox drew it: four taps' mean, a
	quarter of a target's texel out) */
	bloom_draw(BLOOM_BLUR_PROGRAM, framebuffer_get(targets[BLOOM_DOWNSAMPLED], 0), width, height,
		back_buffer->target.texture,
		0.25f / (float)width, 0.25f / (float)height, 0.25f);
	/* (its bright part at a quarter of that: render_filter_bloom's 160 x 120
	from 640 x 480 - four taps a texel of the 480 lines out, each between four
	texels, so the mean of the four by four the small texel covers, and only
	then past the threshold, times four. Past the threshold first, a sign's
	lit letters bloomed each by itself where the Xbox's block mean was under it) */
	bloom_draw(BLOOM_THRESHOLD_PROGRAM, framebuffer_get(targets[BLOOM_PRIMARY], 0), small_width, small_height,
		targets[BLOOM_DOWNSAMPLED], 1.0f / (float)width, 1.0f / (float)height, threshold);
	/* (the blur, back and forth) */
	source = BLOOM_PRIMARY, destination = BLOOM_SECONDARY;
	for (pass = 0; (float)pass < blur_amount; pass++)
	{
		int swap = source;

		bloom_draw(BLOOM_BLUR_PROGRAM, framebuffer_get(targets[destination], 0), small_width, small_height,
			targets[source], 0.5f * step / (float)small_width, 0.5f * step / (float)small_height, 0.25f);
		source = destination, destination = swap;
		step *= 1.0f + box_factor;
	}
	/* (over the frame: Halo 2's silver bullet blend) */
	/* (a negative brightness: the debug view, the bloom alone) */
	if (brightness > 0.0f)
	{
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);
	}
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	bloom_draw(BLOOM_COMPOSITE_PROGRAM, composite, frame_width, frame_height,
		targets[source], 0.0f, 0.0f, brightness > 0.0f ? brightness : -brightness);
	if (back_buffer->target.samples)
		back_buffer->target.unresolved = TRUE;
	glDisable(GL_BLEND);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDepthMask(GL_TRUE);
	glBindVertexArray(device.vertex_array);
	glBindSampler(0, 0);
	xgpu_gl_state_invalidate();
}


extern void (*halo_bloom_pass)(float threshold, float brightness);

__attribute__((constructor)) static void halo2_bloom_install(void)
{
	halo_bloom_pass = bloom_pass;
}

/* (port) Halo 2 mode: the Xbox's menus' blur - the screen a
popup or a dialog is over, blurred under it (port/linux/game/halo2/h2_menu.c
asks it once that screen is drawn). The frame so far at 480 lines (the four
corner taps' mean), halved twice, blurred `passes` times with the bloom's
widening taps, stretched back over the whole frame in its place */
static void menu_blur_pass(float passes)
{
	struct render_target_entry *back_buffer;
	GLuint *targets = bloom_pass_state.targets;
	GLsizei frame_width, frame_height, width, height, small_width, small_height, half_width, half_height;
	GLuint composite;
	int source, destination, pass;
	float step = 1.0f;

#ifdef HALO_BGFX
	/* (bgfx's: d3d8_bgfx.inl, the same passes) */
	if (bg_active())
	{
		bg_h2_menu_blur(passes);
		return;
	}
#endif
	if (!device.gl_ready || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	frame_width = (GLsizei)back_buffer->target.gl_width;
	frame_height = (GLsizei)back_buffer->target.gl_height;
	if (frame_width <= 0 || frame_height <= 0)
		return;
	height = BLOOM_HEIGHT;
	width = ((GLsizei)((float)BLOOM_HEIGHT * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3;
	if (!bloom_pass_ready(width, height))
		return;
	/* (with multisampling the frame is in the multisampled renderbuffer, as
	for the bloom: resolved first, for its texture to hold the screen just
	drawn, and the blur put over the renderbuffer. Read from the texture
	and drawn into it as they were, the default MSAA 2x blurred a frame
	that was not this one into a texture the next resolve wrote over: the
	screen under a dialog stayed sharp) */
	render_target_resolve(&back_buffer->target);
	composite = back_buffer->target.samples ? framebuffer_find(back_buffer->target.multisample, 0, TRUE) :
		framebuffer_get(back_buffer->target.texture, 0);
	half_width = width >> 1, half_height = height >> 1;
	small_width = width >> 2, small_height = height >> 2;
	glBindVertexArray(bloom_pass_state.vertex_array);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	bloom_draw(BLOOM_BLUR_PROGRAM, framebuffer_get(targets[BLOOM_DOWNSAMPLED], 0), width, height, back_buffer->target.texture,
		0.5f / (float)width, 0.5f / (float)height, 0.25f);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(targets[BLOOM_DOWNSAMPLED], 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(targets[BLOOM_DOWNSAMPLED2], 0));
	glBlitFramebuffer(0, 0, width, height, 0, 0, half_width, half_height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(targets[BLOOM_DOWNSAMPLED2], 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(targets[BLOOM_PRIMARY], 0));
	glBlitFramebuffer(0, 0, half_width, half_height, 0, 0, small_width, small_height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	source = BLOOM_PRIMARY, destination = BLOOM_SECONDARY;
	for (pass = 0; (float)pass < passes; pass++)
	{
		int swap = source;

		bloom_draw(BLOOM_BLUR_PROGRAM, framebuffer_get(targets[destination], 0), small_width, small_height,
			targets[source], 0.5f * step / (float)small_width, 0.5f * step / (float)small_height, 0.25f);
		source = destination, destination = swap;
		step *= 1.25f;
	}
	/* (in the frame's place: its colour replaced, its alpha kept) */
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	bloom_draw(BLOOM_COMPOSITE_PROGRAM, composite, frame_width, frame_height,
		targets[source], 0.0f, 0.0f, 0.5f);
	if (back_buffer->target.samples)
		back_buffer->target.unresolved = TRUE;
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDepthMask(GL_TRUE);
	glBindVertexArray(device.vertex_array);
	glBindSampler(0, 0);
	xgpu_gl_state_invalidate();
}

extern void (*halo_menu_blur_pass)(float passes);

__attribute__((constructor)) static void halo2_menu_blur_install(void)
{
	halo_menu_blur_pass = menu_blur_pass;
}

/* ---------- (port, Halo 3 mode: Project Ark's d3d8_gl.c) */
/* a Halo 3 level's frame pass (port/linux/game/h3_frame.c: the
rule and where it was read). The frame's target is a float one while the
pass is on: it holds the square root of the light, past 1 where the doubling
texture pass leaves it. The pass: the frame squared to light, the level's
atmosphere at each pixel from its depth (a copy of the depth buffer, as a
texture can't be read and attached at once), the bake's exposure to the
frame's -> a light target; a quarter-size bloom source through the bloom
curve (its alpha the intensity: the exposure meter's); the 11-tap blur at
a quarter, an eighth and a sixteenth of the frame; the meter (64 x 64, its
last mip read back: three floats); the composite - light + bloom, the tone
curve, the display's encode - into the frame. */
#include "../game/halo2/h3_frame.h"

extern void (*halo_h3_frame_pass)(struct halo_h3_frame_parameters const *parameters, float measured[2]);
extern void (*halo_h3_frame_float)(int on);
extern void (*halo_h3_frame_effects_mark)(void);
extern void (*halo_h3_frame_particles_mark)(void);
extern void (*halo_h3_frame_keep)(void);
extern int (*halo_h3_frame_device)(void);

enum
{
	H3_FRAME_LIGHT_PROGRAM = 0,
	H3_FRAME_SOURCE_PROGRAM,
	H3_FRAME_BLUR_PROGRAM,
	H3_FRAME_METER_PROGRAM,
	H3_FRAME_COMPOSITE_PROGRAM,
	H3_FRAME_CELLS_PROGRAM,
	H3_FRAME_PROGRAMS,
	H3_FRAME_METER_SIDE = 64,
	H3_FRAME_METER_LEVEL = 6
};

static struct
{
	GLuint programs[H3_FRAME_PROGRAMS], vertex_array, linear, nearest;
	GLuint light, depth_copy, blooms[3][2], meter;
	GLsizei width, height;
	GLuint float_texture;
	GLsizei float_width, float_height;
	int float_samples;
	BOOL float_on, failed;
	/* (the frame before its effects, h3_frame_effects_mark: kept this frame) */
	GLuint before;
	BOOL before_valid;
	/* (the frame after the particles and contrails, h3_frame_particles_mark: kept this frame) */
	GLuint particles;
	BOOL particles_valid;
	GLsizei particles_width, particles_height;
	/* (the main menu: the frame as h3_frame_keep copied it, before that menu's effects were drawn) */
	GLuint kept;
	GLsizei kept_width, kept_height;
} h3_frame_state;

static GLuint h3_frame_program_make(const char *vertex, const char *fragment, const char *what)
{
	static char vertex_text[2048], fragment_text[12288];
	GLuint vertex_shader, fragment_shader, program = 0;
	GLint linked = 0;

	snprintf(vertex_text, sizeof(vertex_text), "#version 450 core\n%s", vertex);
	snprintf(fragment_text, sizeof(fragment_text), "#version 450 core\n%s", fragment);
	vertex_shader = xgpu_compile_shader(GL_VERTEX_SHADER, vertex_text, "h3 frame vertex");
	fragment_shader = xgpu_compile_shader(GL_FRAGMENT_SHADER, fragment_text, what);
	if (vertex_shader && fragment_shader)
	{
		program = glCreateProgram();
		glAttachShader(program, vertex_shader);
		glAttachShader(program, fragment_shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (!linked)
			program = 0;
	}
	if (vertex_shader)
		glDeleteShader(vertex_shader);
	if (fragment_shader)
		glDeleteShader(fragment_shader);
	return program;
}

static BOOL h3_frame_ready(GLsizei width, GLsizei height);


/* (display.anti_aliasing's multisampling - the default on the 64-bit builds: the frame and its depth are drawn into
multisampled renderbuffers, and their textures hold nothing drawn since the last resolve. The pass and its copies read
the textures: resolved first; and the pass's result goes where the frame is drawn, the renderbuffer, or the display
shows the frame as it was before the pass - no exposure, no atmosphere, a sky dome lit by its inscatter alone black) */
static GLuint h3_frame_scene_framebuffer(struct render_target_entry *back_buffer, struct render_target_entry *depth)
{
	if (back_buffer->target.samples)
		return framebuffer_find(back_buffer->target.multisample, depth && depth->target.samples ? depth->target.multisample : 0, TRUE);
	return framebuffer_get(back_buffer->target.texture, depth ? depth->target.texture : 0);
}

/* (h3_frame_effects_begin, before the effects) the float frame as it stands
copied: the pass exposes it and adds what was drawn after as it is */
static void h3_frame_effects_mark(void)
{
	struct render_target_entry *back_buffer;
	GLsizei width, height;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_frame_effects_mark();
		return;
	}
#endif
	h3_frame_state.before_valid = FALSE;
	if (!device.gl_ready || !h3_frame_state.float_on || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	width = (GLsizei)back_buffer->target.gl_width;
	height = (GLsizei)back_buffer->target.gl_height;
	if (width < 16 || height < 16 || !h3_frame_ready(width, height))
		return;
	{
		GLint draw = 0, read = 0;
		GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
		render_target_resolve(&back_buffer->target);
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(h3_frame_state.before, 0));
		glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
		if (scissor)
			glEnable(GL_SCISSOR_TEST);
	}
	h3_frame_state.before_valid = TRUE;
}

/* (h3_frame_particles_end: after the particles and contrails) the float frame as it stands copied again: the
pass blooms what was added between the two marks */
static void h3_frame_particles_mark(void)
{
	struct render_target_entry *back_buffer;
	GLsizei width, height;
	GLint draw = 0, read = 0;
	GLboolean scissor;

	h3_frame_state.particles_valid = FALSE;
	if (!h3_frame_state.before_valid || !device.gl_ready || !h3_frame_state.float_on || !device.render_target ||
		device.render_target->Data != device.back_buffer.Data || !h3_frame_state.particles)
	{
		return;
	}
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	width = (GLsizei)back_buffer->target.gl_width;
	height = (GLsizei)back_buffer->target.gl_height;
	if (width != h3_frame_state.width || height != h3_frame_state.height)
		return;
	/* (made at the first use: the test's alone - h3_frame.c's HALO_H3_EFFECTS_BLOOM_PARTICLES) */
	if (h3_frame_state.particles_width != width || h3_frame_state.particles_height != height)
	{
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.particles);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
		h3_frame_state.particles_width = width;
		h3_frame_state.particles_height = height;
		xgpu_gl_state_invalidate();
	}
	scissor = glIsEnabled(GL_SCISSOR_TEST);
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
	render_target_resolve(&back_buffer->target);
	glDisable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(h3_frame_state.particles, 0));
	glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	h3_frame_state.particles_valid = TRUE;
}

/* the frame's target a float one (on) or the bytes it was */
static void h3_frame_float(int on)
{
	struct render_target_entry *back_buffer;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_frame_float(on);
		return;
	}
#endif
	if (!device.gl_ready || (!on && !h3_frame_state.float_on))
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	if ((on != 0) == (h3_frame_state.float_on != 0) && (!on || (h3_frame_state.float_texture == back_buffer->target.texture &&
		h3_frame_state.float_width == (GLsizei)back_buffer->target.gl_width && h3_frame_state.float_height == (GLsizei)back_buffer->target.gl_height &&
		h3_frame_state.float_samples == back_buffer->target.samples)))
	{
		return;
	}
	glBindTexture(GL_TEXTURE_2D, back_buffer->target.texture);
	if (on)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)back_buffer->target.gl_width, (GLsizei)back_buffer->target.gl_height,
			0, GL_RGBA, GL_HALF_FLOAT, NULL);
	else
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)back_buffer->target.gl_width, (GLsizei)back_buffer->target.gl_height,
			0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
	/* (and the multisampled renderbuffer the frame is drawn into, when there is one: the same room above white) */
	if (back_buffer->target.samples && back_buffer->target.multisample)
	{
		glBindRenderbuffer(GL_RENDERBUFFER, back_buffer->target.multisample);
		glRenderbufferStorageMultisample(GL_RENDERBUFFER, back_buffer->target.samples, on ? GL_RGBA16F : GL_RGBA8,
			(GLsizei)back_buffer->target.gl_width, (GLsizei)back_buffer->target.gl_height);
		glBindRenderbuffer(GL_RENDERBUFFER, 0);
		back_buffer->target.unresolved = FALSE;
	}
	h3_frame_state.float_samples = back_buffer->target.samples;
	h3_frame_state.float_on = on != 0;
	h3_frame_state.float_texture = back_buffer->target.texture;
	h3_frame_state.float_width = (GLsizei)back_buffer->target.gl_width;
	h3_frame_state.float_height = (GLsizei)back_buffer->target.gl_height;
	xgpu_gl_state_invalidate();
}

static BOOL h3_frame_ready(GLsizei width, GLsizei height)
{
	static const char *vertex =
		"out vec2 texcoord;\n"
		"void main()\n"
		"{\n"
		"	vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
		"	texcoord = corner;\n"
		"	gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
		"}\n";
	static const char *light =
		"in vec2 texcoord;\n"
		"uniform sampler2D frame, scene_depth, frame_kept;\n"
		"uniform vec4 viewport;\n"
		"uniform vec4 camera, corner[4];\n"
		"uniform vec2 depth_range;\n"
		"uniform vec4 a_sun[2], a_sun_intensity[2], a_rayleigh[2], a_mie[2], a_rayleigh_theta[2], a_mie_theta[2];\n"
		"uniform vec4 a_heights[2];\n"      /* sea level, rayleigh height, mie height, g */
		"uniform vec4 a_distances[2];\n"    /* distance bias, maximum thickness */
		"uniform int mode_level, mode_sky, mode_debug;\n"
		"uniform vec4 exposures;\n"         /* the bake's, the frame's, the sky's bake's, a sky pixel's most shown (h3_frame.c's sky_most; 0 none) */
		"uniform vec4 visr, visr_color;\n"   /* (ODST's VISR: on, radius; its outline color) */
		"uniform sampler2D before;\n"      /* (the frame before its effects) */
		"uniform int has_before;\n"
		"uniform float effects_bloom;\n"     /* (the effects' bloom scale) */
		"uniform sampler2D particles;\n"     /* (the frame after the particles and contrails) */
		"uniform int has_particles;\n"
		"uniform float effects_bloom_all;\n"
		"uniform float particles_linear;\n" /* (1: a Halo 3 level's particles add their light, not its root - h3_frame.h) */ /* (1: everything drawn after the effects' mark blooms past white) */
		"uniform float sky_card_floor;\n"   /* (a sky pixel's light past this is a card's own, not held to exposures.w; 0 none) */
		"uniform vec4 sky_ground;\n"         /* (the main menu: on, a level plane's height, the inscatter's scale) */
		"uniform vec4 sky_radius[6];\n"     /* (mode_sky 2: the sky model's distance by elevation, 5 degree bins from -30) */
		"out vec4 color;\n"
		"void scatter(int a, vec3 view, vec3 scene, out vec3 extinction, out vec3 inscatter)\n"
		"{\n"
		"	vec3 v = view - scene;\n"
		"	float dist = length(v);\n"
		"	v = dist > 1e-4 ? v / dist : v;\n"
		"	float c = -dot(v, a_sun[a].xyz);\n"
		"	dist = min(max(dist + a_distances[a].x, 0.0), a_distances[a].y);\n"
		"	float view_height = max(view.z - a_heights[a].x, 0.0), scene_height = max(scene.z - a_heights[a].x, 0.0);\n"
		"	float diff = view_height - scene_height, dp, dm;\n"
		"	if (diff * diff > 0.001)\n"
		"	{\n"
		"		dp = -(exp(-view_height / a_heights[a].z) - exp(-scene_height / a_heights[a].z)) * dist * a_heights[a].z / diff;\n"
		"		dm = -(exp(-view_height / a_heights[a].y) - exp(-scene_height / a_heights[a].y)) * dist * a_heights[a].y / diff;\n"
		"	}\n"
		"	else\n"
		"	{\n"
		"		dp = exp(-view_height / a_heights[a].z) * dist;\n"
		"		dm = exp(-view_height / a_heights[a].y) * dist;\n"
		"	}\n"
		"	float g = a_heights[a].w;\n"
		"	float hg = pow(max(1.0 + g - 2.0 * g * c, 1e-4), -1.5);\n"
		"	vec3 total = a_rayleigh[a].xyz + a_mie[a].xyz;\n"
		"	extinction = exp(-(a_rayleigh[a].xyz * dm + a_mie[a].xyz * dp));\n"
		"	inscatter = a_sun_intensity[a].xyz / max(total, vec3(1e-9)) * (a_rayleigh_theta[a].xyz * (1.0 + c * c) + a_mie_theta[a].xyz * (1.0 - g * g) * hg) * (1.0 - extinction);\n"
		"	inscatter *= step(vec3(1e-9), total);\n"
		"}\n"
		"void main()\n"
		"{\n"
		"	vec3 full = max(texelFetch(frame, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0));\n"
		"	vec3 c = has_before != 0 ? max(texelFetch(before, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0)) : full;\n"
		"	vec3 effects = full - c;\n"
		"	c *= c;\n"
		"	float d = texelFetch(scene_depth, ivec2(gl_FragCoord.xy), 0).r;\n"
		"	vec2 at = clamp((gl_FragCoord.xy - viewport.xy) / viewport.zw, 0.0, 1.0);\n"
		"	vec3 ray = mix(mix(corner[2].xyz, corner[3].xyz, at.x), mix(corner[0].xyz, corner[1].xyz, at.x), at.y);\n"
		"	vec3 eye = camera.xyz;\n"
		"	float view_depth = depth_range.x * depth_range.y / (depth_range.y - d * (depth_range.y - depth_range.x));\n"
		"	vec3 extinction = vec3(1.0), inscatter = vec3(0.0), added = vec3(0.0);\n"
		"	if (d < 1.0)\n"
		"	{\n"
		"		if (mode_level != 0)\n"
		"			scatter(0, eye, eye + ray * view_depth, extinction, inscatter);\n"
		"	}\n"
		"	else if (mode_sky == 3)\n"
		"	{\n"
	/* (the sky model's layers are drawn in their own air already. A multisampled pixel on the level's
	edge can count as sky and still hold a share of the level, which has no air yet: the share is read
	off the level's pixel on one side and the sky's on the other, and given the level's air) */
		"		ivec2 low = ivec2(viewport.xy);\n"
		"		ivec2 high = max(low, ivec2(viewport.xy + viewport.zw) - 1);\n"
		"		for (int k = 0; k < 4; k++)\n"
		"		{\n"
		"			ivec2 side = k == 0 ? ivec2(0, -1) : k == 1 ? ivec2(0, 1) : k == 2 ? ivec2(-1, 0) : ivec2(1, 0);\n"
		"			ivec2 near = clamp(ivec2(gl_FragCoord.xy) + side, low, high);\n"
		"			ivec2 far = clamp(ivec2(gl_FragCoord.xy) - side, low, high);\n"
		"			float near_depth = texelFetch(scene_depth, near, 0).r;\n"
		"			if (near_depth >= 1.0 || texelFetch(scene_depth, far, 0).r < 1.0) continue;\n"
		"			vec3 ground = max(has_before != 0 ? texelFetch(before, near, 0).rgb : texelFetch(frame, near, 0).rgb, vec3(0.0));\n"
		"			vec3 open = max(has_before != 0 ? texelFetch(before, far, 0).rgb : texelFetch(frame, far, 0).rgb, vec3(0.0));\n"
		"			vec3 apart = ground - open;\n"
		"			float share = clamp(dot(sqrt(c) - open, apart) / max(dot(apart, apart), 1e-5), 0.0, 1.0);\n"
		"			vec3 near_extinction = vec3(1.0);\n"
		"			vec3 near_inscatter = vec3(0.0);\n"
		"			if (mode_level != 0)\n"
		"				scatter(0, eye, eye + ray * (depth_range.x * depth_range.y / (depth_range.y - near_depth * (depth_range.y - depth_range.x))), near_extinction, near_inscatter);\n"
		"			vec3 aired = sqrt((ground * ground * near_extinction + near_inscatter * exposures.x) * exposures.z / exposures.x);\n"
		"			c = max(sqrt(c) + share * (aired - ground), vec3(0.0));\n"
		"			c *= c;\n"
		"			break;\n"
		"		}\n"
		"	}\n"
		"	else if (mode_sky == 2)\n"
		"	{\n"
		"		vec3 dir = normalize(ray);\n"
		"		float bin = clamp((degrees(asin(clamp(dir.z, -1.0, 1.0))) + 30.0) / 5.0 - 0.5, 0.0, 22.999);\n"
		"		int i = int(bin);\n"
		"		scatter(1, eye, eye + dir * mix(sky_radius[i / 4][i % 4], sky_radius[(i + 1) / 4][(i + 1) % 4], bin - float(i)), extinction, inscatter);\n"
		"	}\n"
		"	else if (mode_sky != 0)\n"
		"	{\n"
		"		scatter(1, eye, eye + normalize(ray) * a_distances[1].y, extinction, inscatter);\n"
		"		extinction = vec3(0.0);\n"
		"	}\n"
		"	else if (sky_ground.x > 0.0 && ray.z < 0.0)\n"
		"	{\n"
		"		vec3 down = normalize(ray);\n"
		"		scatter(0, eye, eye + down * min((eye.z - sky_ground.y) / max(-down.z, 1e-4), a_distances[0].y), extinction, inscatter);\n"
		"		inscatter *= sky_ground.z;\n"
		/* (sky_ground.w > 0: the frame was kept (h3_frame_keep) before the main menu's lightning and digging
		beams were added to it. They stand before this haze: the light they added - the frame holds its
		root, so the square of the roots' difference - is taken out of the haze and added after it) */
		"		if (sky_ground.w > 0.0)\n"
		"		{\n"
		"			vec3 kept = max(texelFetch(frame_kept, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0));\n"
		"			added = max(sqrt(c) - kept, vec3(0.0));\n"
		"			added *= added;\n"
		"			c = kept * kept;\n"
		"		}\n"
		"	}\n"
		"	if (mode_debug == 1) { color = vec4(1.0 - extinction, 1.0); return; }\n"
		"	if (mode_debug == 4) { color = vec4(vec3(d < 1.0 ? fract(view_depth) : 1.0), 1.0); return; }\n"
		"	if (mode_debug == 5) { color = vec4(d < 1.0 ? fract(eye + ray * view_depth) : vec3(0.0), 1.0); return; }\n"
		"	float made = d < 1.0 ? exposures.x : exposures.z;\n"
		"	c = c * extinction + inscatter * made + added;\n"
		"	c *= exposures.y / made;\n"
		/* (a sky pixel no brighter than the frame's range - h3_frame.c's sky_most) */
		/* (but for a card's own light - h3_frame.c's sky_card_floor: what the pixel holds past it) */
		"	if (d >= 1.0 && exposures.w > 0.0)\n"
		"	{\n"
		"		vec3 card = sky_card_floor > 0.0 ? max(c - vec3(sky_card_floor), vec3(0.0)) : vec3(0.0);\n"
		"		c = min(c - card, vec3(exposures.w)) + card;\n"
		"	}\n"
		"	if (visr.x > 0.0 && d < 1.0)\n"
		"	{\n"
		"		float lx = -6.0 * view_depth, ly = -6.0 * view_depth;\n"
		"		for (int i = -3; i <= 3; i++)\n"
		"		{\n"
		"			if (i == 0) continue;\n"
		"			float dx = texelFetch(scene_depth, ivec2(gl_FragCoord.xy) + ivec2(i, 0), 0).r;\n"
		"			float dy = texelFetch(scene_depth, ivec2(gl_FragCoord.xy) + ivec2(0, i), 0).r;\n"
		"			lx += depth_range.x * depth_range.y / (depth_range.y - dx * (depth_range.y - depth_range.x));\n"
		"			ly += depth_range.x * depth_range.y / (depth_range.y - dy * (depth_range.y - depth_range.x));\n"
		"		}\n"
		"		float gradient = clamp(length(vec2(lx, ly)) / view_depth, 0.0, 1.0);\n"
		"		float distance = view_depth * length(ray);\n"
		"		float fade = exp2(-pow(distance / visr.y, 8.0)) * smoothstep(0.8, 1.5, distance);\n"
		"		c += gradient * fade * visr_color.rgb;\n"
		"	}\n"
		"	float bloom_more = 1.0;\n"
		"	if (has_before != 0)\n"
		"	{\n"
		"		vec3 s = sqrt(max(c, vec3(0.0)));\n"
		/* (where a Halo 3 level's particles were drawn - the alpha they added - what was added is their light, not a
		root's: h3_effects.inc draws them so on this frame. Added to the level's light it keeps a flash's falloff -
		as roots over a lit surface a faint halo came out many times its light, the whole sprite white) */
		"		float rise = texelFetch(frame, ivec2(gl_FragCoord.xy), 0).a - texelFetch(before, ivec2(gl_FragCoord.xy), 0).a;\n"
		"		vec3 lit = particles_linear > 0.5 && rise > 0.002 ? max(effects, vec3(0.0)) : vec3(0.0);\n"
		"		vec3 sp = sqrt(s * s + lit);\n"
		"		effects -= lit;\n"
		"		vec3 t = clamp(sp + effects, vec3(0.0), max(s, vec3(1.0)));\n"
		/* (as on the 360, effects reach the bloom with no gain - their UNCLIPPED colour goes into the
		bloom source through the same threshold as everything else. The picture holds them at white (t); the bloom's
		source takes (s + effects) squared: this target's alpha, the bloom colour's multiplier, held to 1..64 with a
		floor under a dark pixel's light (without it, a flash later covered by dark smoke made an infinity).
		effects_bloom (h3_frame.c, 1) scales the unclipped excess; has_particles (HALO_H3_EFFECTS_BLOOM_PARTICLES=1,
		a test) the older rule: what the particles added, times effects_bloom more) */
		"		vec3 u = max(sp + effects, vec3(0.0));\n"
		"		vec3 extra = max(u * u - t * t, vec3(0.0));\n"
		/* (only where a Halo 3 level's particles were drawn - the alpha they added to the frame's -, not on a level's own
		added surface among the effects: Construct's lift beam bloomed three times over, a white column.
		effects_bloom_all (HALO_H3_EFFECTS_BLOOM_ALL=1): everywhere, as before) */
		"		if (effects_bloom_all < 0.5)\n"
		"			extra *= clamp(rise, 0.0, 1.0);\n"
		"		if (has_particles != 0)\n"
		"		{\n"
		"			vec3 flash = max(texelFetch(particles, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0)) -\n"
		"				max(texelFetch(before, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0));\n"
		"			vec3 lit = s + max(flash, vec3(0.0));\n"
		"			extra = max(lit * lit - s * s, vec3(0.0));\n"
		"		}\n"
		"		c = t * t;\n"
		"		bloom_more = clamp(1.0 + effects_bloom * dot(extra, vec3(0.299, 0.587, 0.114)) / max(dot(c, vec3(0.299, 0.587, 0.114)), 0.01), 1.0, 64.0);\n"
		"	}\n"
		"	color = vec4(c, bloom_more);\n"
		"}\n";
	static const char *source =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform vec2 step_size;\n"
		"uniform vec2 curve;\n"             /* bloom point, inherent bloom */
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec3 c = vec3(0.00000001), more = vec3(0.00000001);\n"
		"	vec4 t;\n"
		/* (alpha the light pass's bloom multiplier - the effects' light: the colour bloomed is the light
		times it; the meter's intensity, the alpha out, the light's own) */
		"	t = texture(picture, texcoord + step_size * vec2(-1.0, -1.0)); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
		"	t = texture(picture, texcoord + step_size * vec2(1.0, -1.0)); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
		"	t = texture(picture, texcoord + step_size * vec2(-1.0, 1.0)); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
		"	t = texture(picture, texcoord + step_size * vec2(1.0, 1.0)); c += t.rgb; more += t.rgb * max(t.a, 1.0);\n"
		"	c *= 0.25;\n"
		"	more *= 0.25;\n"
		"	float intensity = dot(c, vec3(0.299, 0.587, 0.114));\n"
		"	float bloomed = dot(more, vec3(0.299, 0.587, 0.114));\n"
		"	float bloom = max(bloomed * curve.y, bloomed - curve.x);\n"
		"	color = vec4(more * (bloom / bloomed), intensity);\n"
		"}\n";
	static const char *blur =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform vec2 step_size;\n"         /* a texel along the blur */
		"uniform vec2 side_step;\n"         /* half a texel across it */
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec4 sum = 10.0 * texture(picture, texcoord + step_size * -4.1 + side_step);\n"
		"	sum += 120.0 * texture(picture, texcoord + step_size * -2.3 + side_step);\n"
		"	sum += 252.0 * texture(picture, texcoord + step_size * -0.5 + side_step);\n"
		"	sum += 120.0 * texture(picture, texcoord + step_size * 1.3 + side_step);\n"
		"	sum += 10.0 * texture(picture, texcoord + step_size * 3.1 + side_step);\n"
		"	color = sum / 512.0;\n"
		"}\n";
	static const char *meter =
		"in vec2 texcoord;\n"
		"uniform sampler2D picture;\n"
		"uniform float center;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	float intensity = texture(picture, texcoord).a;\n"
		"	vec2 from_middle = (texcoord - 0.5) * 2.0;\n"
		"	float weight = mix(1.0, max(1.0 - dot(from_middle, from_middle), 0.0), center);\n"
		"	color = vec4(weight * log2(0.00001 + intensity), weight * intensity, weight, 1.0);\n"
		"}\n";
	/* Halo 3's meter grid: each cell the plain mean of the bloom source's intensity (its alpha) over
	its share of the frame - the 360's downsample_4x4_block passes average linearly down to 18 x 10 before its
	exposure_downsample takes the log (h3_frame.c) */
	static const char *cells =
		"uniform sampler2D picture;\n"
		"uniform vec2 source_size;\n"      /* the source's used texels */
		"uniform vec2 cell_count;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec2 cell = floor(gl_FragCoord.xy);\n"
		"	ivec2 a = ivec2(floor(cell * source_size / cell_count + 0.5));\n"
		"	ivec2 b = max(ivec2(floor((cell + 1.0) * source_size / cell_count + 0.5)), a + ivec2(1));\n"
		"	float sum = 0.0;\n"
		"	for (int y = a.y; y < b.y; y++)\n"
		"		for (int x = a.x; x < b.x; x++)\n"
		"			sum += texelFetch(picture, ivec2(x, y), 0).a;\n"
		"	color = vec4(sum / float((b.x - a.x) * (b.y - a.y)), 0.0, 0.0, 1.0);\n"
		"}\n";
	static const char *composite =
		"in vec2 texcoord;\n"
		"uniform sampler2D light, small, medium, large;\n"
		"uniform vec4 colors[3];\n"
		"uniform vec4 tone;\n"
		"uniform vec2 display;\n"           /* the encode's power, the bloom intensity */
		"uniform int debug;\n"
		"uniform vec4 screen_effect, screen_filter, screen_floor;\n"   /* (a screen effect: on, desaturation, the screen's power or 0, -; filter; floor) */
		"uniform float bloom_alpha;\n"
		"uniform vec2 ramp;\n"              /* (the display ramp's exponent; y > 0: re-encoded for a BT.709 television) */
		/* (the display ramp's steps k (0..128): the 10-bit code 8 k decoded to the toned value, to the exponent; 1 past
		the last - h3_frame.c's h3_frame_display_ramp) */
		"vec3 ramp_step(vec3 k)\n"
		"{\n"
		"	vec3 e = floor(k / 16.0), m = 8.0 * k - 128.0 * e;\n"
		"	vec3 v = (min(e, vec3(1.0)) + m / 128.0) * exp2(max(e, vec3(1.0)) - 8.0);\n"
		"	return mix(pow(max(v, vec3(1e-30)), vec3(ramp.x)), vec3(1.0), step(vec3(127.5), k)) * step(vec3(0.5), k);\n"
		"}\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	vec3 c = texelFetch(light, ivec2(gl_FragCoord.xy), 0).rgb;\n"
		"	vec3 bloom = colors[0].rgb * texture(small, texcoord).rgb + colors[1].rgb * texture(medium, texcoord).rgb + colors[2].rgb * texture(large, texcoord).rgb;\n"
		"	bloom *= display.y;\n"
		/* (bloom_alpha > 0: the 360's final_composite takes frame x bloom.a + bloom, and on the main menu its
		bloom texture is the quarter-size source blurred once (kernel_5, scale 1) - its alpha the blurred intensity of the
		frame's light in the 360's units (this pass's / tone.x), its colour the bloom curve's, no size colours, no
		intensity. h3_frame.c says where this is read from) */
		"	float frame_share = 1.0;\n"
		"	if (bloom_alpha > 0.0) { vec4 s = texture(small, texcoord); bloom = s.rgb; frame_share = s.a / tone.x; }\n"
		/* (with the 360's transfer each surface's light is clipped at white before the bloom is added,
		as the 360's visible frame shows) */
		"	if (debug == 2) c = bloom; else if (debug == 0 || debug == 3) c = (display.x < -2.5 ? min(c, tone.xxx) : c) * frame_share + bloom;\n"
		/* (debug 6: a strip of eight known toned values, 0.002 0.005 0.01 0.02 0.05 0.18 0.5 1 from the left, through the
		encode alone - a test of the display ramp) */
		"	bool strip = debug == 6;\n"
		"	if (debug == 0 || debug == 2 || debug == 3 || strip)\n"
		"	{\n"
		"		if (!strip)\n"
		"		{\n"
		/* (a screen effect, in the order of the 360's own final_composite pixel shader - its
		microcode in the game's files: the frame and its bloom, a color matrix (c229..c231: the
		effect's saturation, filter and floor as one matrix), then the color times
		pow(l, gamma) / l of its mean l = dot(color, 0.333) (c232), and only then the
		clamp at white and the tone curve's cubic. Before, the effect was worked after the
		tone curve with the gamma a power per channel, and needed a gain) */
		"		if (screen_effect.x > 0.0)\n"
		"		{\n"
		/* (screen_effect.w > 0 the 360's weights, Rec. 709's, as its c229..c231 hold them; the gamma taken
		of the mean in the 360's units - its frame is this pass's light / tone.x (1.4938), its floor in them too) */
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
		"		}\n"
		"		else\n"
		"		{\n"
		"			float b = floor(clamp(texcoord.x, 0.0, 0.9999) * 8.0);\n"
		"			c = vec3(b < 0.5 ? 0.002 : b < 1.5 ? 0.005 : b < 2.5 ? 0.01 : b < 3.5 ? 0.02 : b < 4.5 ? 0.05 : b < 5.5 ? 0.18 : b < 6.5 ? 0.5 : 1.0);\n"
		"		}\n"
		/* (display.x < 0: the Xbox 360's own piecewise encode - the four lines of the game's
		custom_gamma_correct shader's literals -, darker than sRGB under 1/16 of white) */
		/* (screen_effect.z > 0: the screen under a screen effect - the picture's light to that power, then
		encoded; h3_frame.c says where the power is from) */
		"		if (!strip && screen_effect.x > 0.0 && screen_effect.z > 0.0) c = pow(c, vec3(screen_effect.z));\n"
		/* (display.x < -1.5: BT.709's encode - h3_frame.c) */
		/* (display.x < -2.5: the 360's output transfer - the toned value times 32 in its
		10-bit float target (3-bit exponent biased 3, 7-bit mantissa, under 0.25 without the hidden bit), those 10 bits read
		as 0..1023, then the game's display ramp (128 steps, linear between) - no sRGB encode) */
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
		/* (screen_floor.a: the player's brightness setting as a power of the encoded picture, with an encode other than
		the 360's (whose ramp takes it); 0 none) */
		"		if (screen_floor.a > 0.0) c = pow(max(c, vec3(0.0)), vec3(screen_floor.a));\n"
		/* (the encoded picture dithered by a triangular half step of the 8-bit
		screen: a smooth sky - the main menu's - showed its steps as bands) */
		"		vec2 p = gl_FragCoord.xy;\n"
		"		float n1 = fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);\n"
		"		float n2 = fract(sin(dot(p + 17.0, vec2(39.3468, 11.135))) * 24634.6345);\n"
		"		c += (n1 + n2 - 1.0) / 255.0;\n"
		"	}\n"
		"	color = vec4(c, 1.0);\n"
		"}\n";
	static const char *names[H3_FRAME_PROGRAMS] = { "h3 frame light", "h3 frame bloom source", "h3 frame blur", "h3 frame meter", "h3 frame composite",
		"h3 frame meter cells" };
	const char *texts[H3_FRAME_PROGRAMS];
	int i, j;

	texts[H3_FRAME_LIGHT_PROGRAM] = light;
	texts[H3_FRAME_SOURCE_PROGRAM] = source;
	texts[H3_FRAME_BLUR_PROGRAM] = blur;
	texts[H3_FRAME_METER_PROGRAM] = meter;
	texts[H3_FRAME_COMPOSITE_PROGRAM] = composite;
	texts[H3_FRAME_CELLS_PROGRAM] = cells;
	if (h3_frame_state.failed)
		return FALSE;
	if (!h3_frame_state.programs[0])
	{
		for (i = 0; i < H3_FRAME_PROGRAMS; i++)
		{
			h3_frame_state.programs[i] = h3_frame_program_make(vertex, texts[i], names[i]);
			if (!h3_frame_state.programs[i])
			{
				h3_frame_state.programs[0] = 0;
				h3_frame_state.failed = TRUE;
				platform_log("h3 frame: the %s program did not build: no frame pass", names[i]);
				return FALSE;
			}
		}
		glUseProgram(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM]);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM], "frame"), 0);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM], "scene_depth"), 1);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM], "before"), 2);
		/* (integration build: the campaign's frame before its effects on unit 2, the main menu's kept frame on 3) */
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM], "frame_kept"), 3);
		/* (the frame after the particles on 4) */
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM], "particles"), 4);
		glUseProgram(h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM]);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM], "light"), 0);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM], "small"), 1);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM], "medium"), 2);
		glUniform1i(glGetUniformLocation(h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM], "large"), 3);
		glGenVertexArrays(1, &h3_frame_state.vertex_array);
		glGenSamplers(1, &h3_frame_state.linear);
		glSamplerParameteri(h3_frame_state.linear, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glSamplerParameteri(h3_frame_state.linear, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glSamplerParameteri(h3_frame_state.linear, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glSamplerParameteri(h3_frame_state.linear, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glGenSamplers(1, &h3_frame_state.nearest);
		glSamplerParameteri(h3_frame_state.nearest, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glSamplerParameteri(h3_frame_state.nearest, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glGenTextures(1, &h3_frame_state.light);
		glGenTextures(1, &h3_frame_state.depth_copy);
		glGenTextures(1, &h3_frame_state.meter);
		glGenTextures(1, &h3_frame_state.before);
		glGenTextures(1, &h3_frame_state.particles);
		for (i = 0; i < 3; i++)
			glGenTextures(2, h3_frame_state.blooms[i]);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.meter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, H3_FRAME_METER_LEVEL);
		for (i = 0; i <= H3_FRAME_METER_LEVEL; i++)
			glTexImage2D(GL_TEXTURE_2D, i, GL_RGBA32F, H3_FRAME_METER_SIDE >> i, H3_FRAME_METER_SIDE >> i, 0, GL_RGBA, GL_FLOAT, NULL);
	}
	if (h3_frame_state.width != width || h3_frame_state.height != height)
	{
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.light);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.depth_copy);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.before);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
		for (i = 0; i < 3; i++)
		{
			for (j = 0; j < 2; j++)
			{
				GLsizei w = width >> (2 + i), h = height >> (2 + i);

				glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[i][j]);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w > 0 ? w : 1, h > 0 ? h : 1, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
			}
		}
		h3_frame_state.width = width;
		h3_frame_state.height = height;
	}
	return TRUE;
}

/* (Halo 3 mode's main menu only: h3_frame.c calls it before that menu's lightning and digging beams
are drawn into the frame) the frame's colour as it stands, copied - the next pass's sky_ground
branch reads it (sky_ground[3]) to tell those effects' light from the scene's. Never called
outside that menu: nothing else changes */
static void h3_frame_keep(void)
{
	struct render_target_entry *back_buffer, *depth;
	GLsizei width, height;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_frame_keep();
		return;
	}
#endif
	if (!device.gl_ready || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	depth = device.depth_stencil ? render_target_get(device.depth_stencil) : NULL;
	if (!back_buffer)
		return;
	width = (GLsizei)back_buffer->target.gl_width;
	height = (GLsizei)back_buffer->target.gl_height;
	if (!h3_frame_state.kept)
		glGenTextures(1, &h3_frame_state.kept);
	if (h3_frame_state.kept_width != width || h3_frame_state.kept_height != height)
	{
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.kept);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
		h3_frame_state.kept_width = width;
		h3_frame_state.kept_height = height;
	}
	render_target_resolve(&back_buffer->target);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(h3_frame_state.kept, 0));
	glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindFramebuffer(GL_FRAMEBUFFER, h3_frame_scene_framebuffer(back_buffer, depth));
	xgpu_gl_state_invalidate();
}

/* the meter's and its grid's read-backs: copied into a ring of pixel buffers
and read a few frames on, once the GPU is through with them (a fence), rather
than read at once, which waited for the GPU to finish the frame so far. A
reading counts at the exposure of the frame it was made in, as the bgfx pass's
(h3_frame_bgfx.inl) */
#define H3_FRAME_READS 4
#define H3_FRAME_READ_BYTES ((H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y + 1) * 4 * sizeof(float))
typedef GLsync (GLAPIENTRY *h3_frame_fence_sync_proc)(GLenum condition, GLbitfield flags);
typedef GLenum (GLAPIENTRY *h3_frame_client_wait_sync_proc)(GLsync sync, GLbitfield flags, GLuint64 timeout);
typedef void (GLAPIENTRY *h3_frame_delete_sync_proc)(GLsync sync);

static struct
{
	BOOL looked_up;
	h3_frame_fence_sync_proc fence_sync;
	h3_frame_client_wait_sync_proc client_wait_sync;
	h3_frame_delete_sync_proc delete_sync;
	GLuint buffers[H3_FRAME_READS];
	GLsync fences[H3_FRAME_READS];
	/* (a slot's copy: made, its age in frames, with the grid, at which exposure) */
	BOOL pending[H3_FRAME_READS], cells[H3_FRAME_READS];
	unsigned long frames[H3_FRAME_READS], made[H3_FRAME_READS];
	float exposure[H3_FRAME_READS];
	unsigned long count;
	/* the last reading, and the exposure it was read at */
	BOOL measured_valid, cells_valid;
	float measured[2], measured_exposure;
	float cell_values[H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y];
} h3_frame_reads;

/* the readings the GPU is through with, oldest first (or, without fences,
three frames on): the newest kept */
static void h3_frame_reads_take(void)
{
	int slot;

	for (;;)
	{
		int oldest = -1;
		const float *mapped;
		GLenum state;

		for (slot = 0; slot < H3_FRAME_READS; slot++)
		{
			if (h3_frame_reads.pending[slot] && (oldest < 0 || h3_frame_reads.made[slot] < h3_frame_reads.made[oldest]))
				oldest = slot;
		}
		if (oldest < 0)
			return;
		slot = oldest;
		if (h3_frame_reads.fences[slot])
		{
			/* (the ring full: the oldest waited for, a second at most - a lost context must not hang the game) */
			state = h3_frame_reads.client_wait_sync(h3_frame_reads.fences[slot], GL_SYNC_FLUSH_COMMANDS_BIT,
				h3_frame_reads.frames[slot] >= H3_FRAME_READS - 1 ? 1000000000ULL : 0);
			if (state != GL_ALREADY_SIGNALED && state != GL_CONDITION_SATISFIED && state != GL_WAIT_FAILED)
				return;
			h3_frame_reads.delete_sync(h3_frame_reads.fences[slot]);
			h3_frame_reads.fences[slot] = NULL;
		}
		else if (h3_frame_reads.frames[slot] < 3)
			return;
		h3_frame_reads.pending[slot] = FALSE;
		glBindBuffer(GL_PIXEL_PACK_BUFFER, h3_frame_reads.buffers[slot]);
		mapped = (const float *)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)H3_FRAME_READ_BYTES, GL_MAP_READ_BIT);
		if (mapped)
		{
			const float *texel = mapped + H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y * 4;
			int x, y;

			if (texel[2] > 1e-6f)
			{
				h3_frame_reads.measured[0] = texel[0] / texel[2];
				h3_frame_reads.measured[1] = log2f(0.00001f + texel[1] / texel[2]);
				h3_frame_reads.measured_exposure = h3_frame_reads.exposure[slot];
				h3_frame_reads.measured_valid = TRUE;
				h3_frame_reads.cells_valid = h3_frame_reads.cells[slot];
				/* (rows from the top, as the 360's texture and its weight map) */
				for (y = 0; h3_frame_reads.cells[slot] && y < H3_FRAME_CELLS_Y; y++)
					for (x = 0; x < H3_FRAME_CELLS_X; x++)
						h3_frame_reads.cell_values[(H3_FRAME_CELLS_Y - 1 - y) * H3_FRAME_CELLS_X + x] =
							mapped[(y * H3_FRAME_CELLS_X + x) * 4];
			}
			glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
		}
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	}
}

/* a free slot for this frame's readings, bound as the pixel pack buffer (its
buffer made the first time), or -1 with none free */
static int h3_frame_reads_slot(void)
{
	int slot;

	if (!h3_frame_reads.looked_up)
	{
		h3_frame_reads.looked_up = TRUE;
		h3_frame_reads.fence_sync = (h3_frame_fence_sync_proc)gl_function_extra("glFenceSync");
		h3_frame_reads.client_wait_sync = (h3_frame_client_wait_sync_proc)gl_function_extra("glClientWaitSync");
		h3_frame_reads.delete_sync = (h3_frame_delete_sync_proc)gl_function_extra("glDeleteSync");
		if (!h3_frame_reads.fence_sync || !h3_frame_reads.client_wait_sync || !h3_frame_reads.delete_sync)
			h3_frame_reads.fence_sync = NULL;
	}
	for (slot = 0; slot < H3_FRAME_READS; slot++)
	{
		if (!h3_frame_reads.pending[slot])
			break;
	}
	if (slot >= H3_FRAME_READS)
		return -1;
	if (!h3_frame_reads.buffers[slot])
	{
		glGenBuffers(1, &h3_frame_reads.buffers[slot]);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, h3_frame_reads.buffers[slot]);
		glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)H3_FRAME_READ_BYTES, NULL, GL_STREAM_READ);
	}
	else
		glBindBuffer(GL_PIXEL_PACK_BUFFER, h3_frame_reads.buffers[slot]);
	return slot;
}

static void h3_frame_pass(struct halo_h3_frame_parameters const *parameters, float measured[2])
{
	struct render_target_entry *back_buffer, *depth;
	GLsizei width, height;
	GLuint program;
	float scale_x, scale_y;
	float sky_ground[4];
	int i, read_slot;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_frame_pass(parameters, measured);
		return;
	}
#endif
	measured[0] = measured[1] = -20.0f;
	if (!device.gl_ready || !device.render_target || !device.depth_stencil || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	depth = render_target_get(device.depth_stencil);
	if (!back_buffer || !depth)
		return;
	width = (GLsizei)back_buffer->target.gl_width;
	height = (GLsizei)back_buffer->target.gl_height;
	if (width < 16 || height < 16 || (GLsizei)depth->target.gl_width != width || (GLsizei)depth->target.gl_height != height ||
		!h3_frame_ready(width, height))
	{
		return;
	}
	scale_x = back_buffer->target.scale[0];
	scale_y = back_buffer->target.scale[1];
	render_target_resolve(&back_buffer->target);
	render_target_resolve(&depth->target);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	/* (the scene's depth as it stands) */
	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, depth->target.texture));
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(0, h3_frame_state.depth_copy));
	glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
	glBindVertexArray(h3_frame_state.vertex_array);

	/* the frame's light */
	program = h3_frame_state.programs[H3_FRAME_LIGHT_PROGRAM];
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.light, 0));
	glViewport(0, 0, width, height);
	glUseProgram(program);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, back_buffer->target.texture);
	glBindSampler(0, h3_frame_state.nearest);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.depth_copy);
	glBindSampler(1, h3_frame_state.nearest);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.before);
	glBindSampler(2, h3_frame_state.nearest);
	glUniform1i(glGetUniformLocation(program, "has_before"), h3_frame_state.before_valid);
	glUniform1f(glGetUniformLocation(program, "effects_bloom"), parameters->effects_bloom);
	glActiveTexture(GL_TEXTURE4);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.particles);
	glBindSampler(4, h3_frame_state.nearest);
	glUniform1i(glGetUniformLocation(program, "has_particles"), h3_frame_state.before_valid && h3_frame_state.particles_valid);
	glUniform1f(glGetUniformLocation(program, "effects_bloom_all"), parameters->effects_bloom_all ? 1.0f : 0.0f);
	glUniform1f(glGetUniformLocation(program, "particles_linear"), parameters->particles_linear ? 1.0f : 0.0f);
	h3_frame_state.particles_valid = FALSE;
	h3_frame_state.before_valid = FALSE;
	/* (the kept frame, only where h3_frame_keep made one this size: else the branch is as it was) */
	memcpy(sky_ground, parameters->sky_ground, sizeof(sky_ground));
	if (sky_ground[3] > 0.0f && h3_frame_state.kept && h3_frame_state.kept_width == width && h3_frame_state.kept_height == height)
	{
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.kept);
		glBindSampler(3, h3_frame_state.nearest);
	}
	else
		sky_ground[3] = 0.0f;
	{
		float bounds[4] = { (float)parameters->viewport[0] * scale_x, (float)parameters->viewport[1] * scale_y,
			(float)parameters->viewport[2] * scale_x, (float)parameters->viewport[3] * scale_y };
		float eye[4] = { parameters->camera[0], parameters->camera[1], parameters->camera[2], 0.0f }, corners[4][4];

		for (i = 0; i < 4; i++)
		{
			memcpy(corners[i], parameters->corner[i], 3 * sizeof(float));
			corners[i][3] = 0.0f;
		}
		glUniform4fv(glGetUniformLocation(program, "viewport"), 1, bounds);
		glUniform4fv(glGetUniformLocation(program, "camera"), 1, eye);
		glUniform4fv(glGetUniformLocation(program, "corner"), 4, &corners[0][0]);
	}
	glUniform2f(glGetUniformLocation(program, "depth_range"), parameters->z_near, parameters->z_far);
	{
		struct halo_h3_frame_atmosphere const *a[2] = { &parameters->level, &parameters->sky };
		static const char *names[6] = { "a_sun", "a_sun_intensity", "a_rayleigh", "a_mie", "a_rayleigh_theta", "a_mie_theta" };
		float vectors[6][2][4], heights[2][4], distances[2][4];
		int n;

		memset(vectors, 0, sizeof(vectors));
		memset(distances, 0, sizeof(distances));
		for (i = 0; i < 2; i++)
		{
			memcpy(vectors[0][i], a[i]->sun, 3 * sizeof(float));
			memcpy(vectors[1][i], a[i]->sun_intensity, 3 * sizeof(float));
			memcpy(vectors[2][i], a[i]->rayleigh, 3 * sizeof(float));
			memcpy(vectors[3][i], a[i]->mie, 3 * sizeof(float));
			memcpy(vectors[4][i], a[i]->rayleigh_theta, 3 * sizeof(float));
			memcpy(vectors[5][i], a[i]->mie_theta, 3 * sizeof(float));
			heights[i][0] = a[i]->sea_level;
			heights[i][1] = a[i]->rayleigh_height > 0.0f ? a[i]->rayleigh_height : 1.0f;
			heights[i][2] = a[i]->mie_height > 0.0f ? a[i]->mie_height : 1.0f;
			heights[i][3] = a[i]->g;
			distances[i][0] = a[i]->distance_bias;
			distances[i][1] = a[i]->maximum_thickness > 0.0f ? a[i]->maximum_thickness : 100000.0f;
		}
		for (n = 0; n < 6; n++)
			glUniform4fv(glGetUniformLocation(program, names[n]), 2, &vectors[n][0][0]);
		glUniform4fv(glGetUniformLocation(program, "a_heights"), 2, &heights[0][0]);
		glUniform4fv(glGetUniformLocation(program, "a_distances"), 2, &distances[0][0]);
	}
	glUniform1i(glGetUniformLocation(program, "mode_level"), parameters->level.on);
	glUniform1i(glGetUniformLocation(program, "mode_sky"), parameters->sky_inscatter);
	glUniform4fv(glGetUniformLocation(program, "sky_radius"), H3_SKY_RADIUS_BINS / 4, parameters->sky_radius);
	glUniform4fv(glGetUniformLocation(program, "sky_ground"), 1, sky_ground);
	glUniform1i(glGetUniformLocation(program, "mode_debug"), parameters->debug);
	{
		float exposures[4] = { parameters->bake_exposure, parameters->exposure, parameters->sky_bake_exposure, parameters->sky_most };

		glUniform4fv(glGetUniformLocation(program, "exposures"), 1, exposures);
		glUniform1f(glGetUniformLocation(program, "sky_card_floor"), parameters->sky_card_floor);
		glUniform4fv(glGetUniformLocation(program, "visr"), 1, parameters->visr);
		glUniform4fv(glGetUniformLocation(program, "visr_color"), 1, parameters->visr_color);
	}
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glActiveTexture(GL_TEXTURE4);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindSampler(4, 0);
	glActiveTexture(GL_TEXTURE0);

	/* the bloom's source, a quarter the frame */
	program = h3_frame_state.programs[H3_FRAME_SOURCE_PROGRAM];
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.blooms[0][0], 0));
	glViewport(0, 0, width >> 2, height >> 2);
	glUseProgram(program);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.light);
	glBindSampler(0, h3_frame_state.linear);
	glUniform2f(glGetUniformLocation(program, "step_size"), 1.0f / (float)width, 1.0f / (float)height);
	glUniform2f(glGetUniformLocation(program, "curve"), parameters->bloom_point, parameters->bloom_inherent);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	/* (the readings made a few frames ago that are in now; this frame's slot) */
	for (i = 0; i < H3_FRAME_READS; i++)
		h3_frame_reads.frames[i] += h3_frame_reads.pending[i] ? 1 : 0;
	h3_frame_reads_take();
	read_slot = h3_frame_reads_slot();
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

	/* Halo 3's meter grid: the cells drawn into the meter's texture (it is drawn over below) and read back */
	if (parameters->meter_cells && read_slot >= 0)
	{
		program = h3_frame_state.programs[H3_FRAME_CELLS_PROGRAM];
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.meter, 0));
		glViewport(0, 0, H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y);
		glUseProgram(program);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[0][0]);
		glUniform2f(glGetUniformLocation(program, "source_size"), (float)((width >> 2) > 0 ? width >> 2 : 1), (float)((height >> 2) > 0 ? height >> 2 : 1));
		glUniform2f(glGetUniformLocation(program, "cell_count"), (float)H3_FRAME_CELLS_X, (float)H3_FRAME_CELLS_Y);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		/* (into the slot's buffer, read when the GPU is through: h3_frame_reads_take) */
		glBindBuffer(GL_PIXEL_PACK_BUFFER, h3_frame_reads.buffers[read_slot]);
		glReadPixels(0, 0, H3_FRAME_CELLS_X, H3_FRAME_CELLS_Y, GL_RGBA, GL_FLOAT, NULL);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	}

	/* the meter: the source's intensity, its last mip read back */
	program = h3_frame_state.programs[H3_FRAME_METER_PROGRAM];
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.meter, 0));
	glViewport(0, 0, H3_FRAME_METER_SIDE, H3_FRAME_METER_SIDE);
	glUseProgram(program);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[0][0]);
	glUniform1f(glGetUniformLocation(program, "center"), parameters->meter_center);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindSampler(0, 0);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.meter);
	glGenerateMipmap(GL_TEXTURE_2D);
	if (read_slot >= 0)
	{
		glBindBuffer(GL_PIXEL_PACK_BUFFER, h3_frame_reads.buffers[read_slot]);
		glGetTexImage(GL_TEXTURE_2D, H3_FRAME_METER_LEVEL, GL_RGBA, GL_FLOAT,
			(void *)(H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y * 4 * sizeof(float)));
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		h3_frame_reads.fences[read_slot] = h3_frame_reads.fence_sync ?
			h3_frame_reads.fence_sync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : NULL;
		h3_frame_reads.pending[read_slot] = TRUE;
		h3_frame_reads.cells[read_slot] = parameters->meter_cells != NULL;
		h3_frame_reads.exposure[read_slot] = parameters->exposure;
		h3_frame_reads.frames[read_slot] = 0;
		h3_frame_reads.made[read_slot] = ++h3_frame_reads.count;
	}
	/* (the last reading, as its frame's light reads at this frame's exposure) */
	if (h3_frame_reads.measured_valid && h3_frame_reads.measured_exposure > 0.0f && parameters->exposure > 0.0f)
	{
		float ratio = parameters->exposure / h3_frame_reads.measured_exposure;

		measured[0] = h3_frame_reads.measured[0] + log2f(ratio);
		measured[1] = h3_frame_reads.measured[1] + log2f(ratio);
		if (parameters->meter_cells && h3_frame_reads.cells_valid)
		{
			for (i = 0; i < H3_FRAME_CELLS_X * H3_FRAME_CELLS_Y; i++)
				parameters->meter_cells[i] = h3_frame_reads.cell_values[i] * ratio;
		}
	}
	glBindSampler(0, h3_frame_state.linear);

	/* the blurs: a quarter, an eighth, a sixteenth */
	program = h3_frame_state.programs[H3_FRAME_BLUR_PROGRAM];
	for (i = 0; i < 3; i++)
	{
		GLsizei w = (width >> (2 + i)) > 0 ? width >> (2 + i) : 1, h = (height >> (2 + i)) > 0 ? height >> (2 + i) : 1;

		if (i > 0)
		{
			GLsizei pw = (width >> (1 + i)) > 0 ? width >> (1 + i) : 1, ph = (height >> (1 + i)) > 0 ? height >> (1 + i) : 1;

			glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(h3_frame_state.blooms[i - 1][0], 0));
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(h3_frame_state.blooms[i][0], 0));
			glBlitFramebuffer(0, 0, pw, ph, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
		}
		glUseProgram(program);
		glViewport(0, 0, w, h);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.blooms[i][1], 0));
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[i][0]);
		glUniform2f(glGetUniformLocation(program, "step_size"), 1.0f / (float)w, 0.0f);
		glUniform2f(glGetUniformLocation(program, "side_step"), 0.0f, 0.5f / (float)h);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(h3_frame_state.blooms[i][0], 0));
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[i][1]);
		glUniform2f(glGetUniformLocation(program, "step_size"), 0.0f, -1.0f / (float)h);
		glUniform2f(glGetUniformLocation(program, "side_step"), -0.5f / (float)w, 0.0f);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	/* the composite, into the frame */
	program = h3_frame_state.programs[H3_FRAME_COMPOSITE_PROGRAM];
	if (back_buffer->target.samples)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_find(back_buffer->target.multisample, 0, TRUE));
		back_buffer->target.unresolved = TRUE;
	}
	else
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
	glViewport(0, 0, width, height);
	glUseProgram(program);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, h3_frame_state.light);
	glBindSampler(0, h3_frame_state.nearest);
	for (i = 0; i < 3; i++)
	{
		glActiveTexture(GL_TEXTURE1 + i);
		glBindTexture(GL_TEXTURE_2D, h3_frame_state.blooms[i][0]);
		glBindSampler(1 + i, h3_frame_state.linear);
	}
	{
		float colors[3][4];

		for (i = 0; i < 3; i++)
		{
			memcpy(colors[i], parameters->bloom_colors[i], 3 * sizeof(float));
			colors[i][3] = 0.0f;
		}
		glUniform4fv(glGetUniformLocation(program, "colors"), 3, &colors[0][0]);
	}
	glUniform4fv(glGetUniformLocation(program, "tone"), 1, parameters->tone);
	glUniform2f(glGetUniformLocation(program, "display"), parameters->display_power, parameters->bloom_intensity);
	glUniform2f(glGetUniformLocation(program, "ramp"), parameters->ramp[0], parameters->ramp[1]);
	glUniform4fv(glGetUniformLocation(program, "screen_effect"), 1, parameters->screen_effect);
	glUniform4fv(glGetUniformLocation(program, "screen_filter"), 1, parameters->screen_filter);
	glUniform4fv(glGetUniformLocation(program, "screen_floor"), 1, parameters->screen_floor);
	glUniform1i(glGetUniformLocation(program, "debug"), parameters->debug);
	glUniform1f(glGetUniformLocation(program, "bloom_alpha"), parameters->bloom_alpha);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	for (i = 0; i < 4; i++)
	{
		glActiveTexture(GL_TEXTURE0 + i);
		glBindSampler(i, 0);
	}
	glActiveTexture(GL_TEXTURE0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDepthMask(GL_TRUE);
	glBindVertexArray(device.vertex_array);
	glBindFramebuffer(GL_FRAMEBUFFER, h3_frame_scene_framebuffer(back_buffer, depth));
	xgpu_gl_state_invalidate();
}


/* (h3_frame.c: whether this device can run the pass - OpenGL's with its context, bgfx's with the pass's programs) */
static int h3_frame_device(void)
{
#ifdef HALO_BGFX
	if (bg_active())
		return bg_h3_frame_capable();
#endif
	return device.gl_ready != 0;
}

__attribute__((constructor)) static void halo3_frame_install(void)
{
	halo_h3_frame_device = h3_frame_device;
	halo_h3_frame_pass = h3_frame_pass;
	halo_h3_frame_float = h3_frame_float;
	halo_h3_frame_effects_mark = h3_frame_effects_mark;
	halo_h3_frame_particles_mark = h3_frame_particles_mark;
	halo_h3_frame_keep = h3_frame_keep;
}

/* (port, Halo 3 mode's front end: h3_menu.c) a screen blur behind a panel
- Halo 3's widgets flagged "render as screen blur": the frame's rectangle
(x0 y0 x1 y1, fractions of the frame from its top left) downsampled to a
quarter of the bloom's 480 lines, blurred there passes times with the
bloom's 4-tap blur, stretched back over the rectangle (bgfx's:
h3_frame_bgfx.inl's bg_screen_blur_pass). Only Halo 3's menus ask for it
(nothing on a Halo CE or Halo 2 level) */
extern void (*halo_screen_blur_pass)(float x0, float y0, float x1, float y1, int passes);

static void screen_blur_pass(float x0, float y0, float x1, float y1, int passes)
{
	struct render_target_entry *back_buffer;
	GLuint *targets = bloom_pass_state.targets;
	GLsizei frame_width, frame_height, width, height, half_width, half_height, small_width, small_height;
	GLint r[4];
	int source = BLOOM_PRIMARY, destination = BLOOM_SECONDARY, pass;
	float step = 1.0f;
	GLuint frame, half, blurred[2];

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_screen_blur_pass(x0, y0, x1, y1, passes);
		return;
	}
#endif
	if (!device.gl_ready || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	frame_width = (GLsizei)back_buffer->target.gl_width;
	frame_height = (GLsizei)back_buffer->target.gl_height;
	if (frame_width <= 0 || frame_height <= 0 || x1 <= x0 || y1 <= y0)
		return;
	height = BLOOM_HEIGHT;
	width = ((GLsizei)((float)BLOOM_HEIGHT * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3;
	if (!bloom_pass_ready(width, height))
		return;
	half_width = width >> 1, half_height = height >> 1;
	small_width = width >> 2, small_height = height >> 2;
	/* (all found first: making a framebuffer binds it, and the first pass's copies would read another) */
	frame = framebuffer_get(back_buffer->target.texture, 0);
	half = framebuffer_get(targets[BLOOM_DOWNSAMPLED2], 0);
	blurred[0] = framebuffer_get(targets[BLOOM_PRIMARY], 0);
	blurred[1] = framebuffer_get(targets[BLOOM_SECONDARY], 0);
	/* (a multisampled frame's pixels are in its renderbuffer) */
	render_target_resolve(&back_buffer->target);
	/* (the rectangle in the frame's texels: its rows bottom up, as GL's) */
	r[0] = (GLint)(x0 * (float)frame_width);
	r[2] = (GLint)(x1 * (float)frame_width + 0.5f);
	r[1] = (GLint)((1.0f - y1) * (float)frame_height);
	r[3] = (GLint)((1.0f - y0) * (float)frame_height + 0.5f);
	glBindVertexArray(bloom_pass_state.vertex_array);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, frame);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, half);
	glBlitFramebuffer(r[0], r[1], r[2], r[3], 0, 0, half_width, half_height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, half);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, blurred[0]);
	glBlitFramebuffer(0, 0, half_width, half_height, 0, 0, small_width, small_height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	for (pass = 0; pass < passes; pass++)
	{
		int swap = source;

		bloom_draw(BLOOM_BLUR_PROGRAM, blurred[destination == BLOOM_SECONDARY], small_width, small_height,
			targets[source], 0.5f * step / (float)small_width, 0.5f * step / (float)small_height, 0.25f);
		source = destination, destination = swap;
		step *= 1.25f;
	}
	glBindFramebuffer(GL_READ_FRAMEBUFFER, blurred[source == BLOOM_SECONDARY]);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frame);
	glBlitFramebuffer(0, 0, small_width, small_height, r[0], r[1], r[2], r[3], GL_COLOR_BUFFER_BIT, GL_LINEAR);
#ifndef HALO_GL_ES
	/* (put back into the renderbuffer, which the next draws add to and which is resolved over the
	texture after them; ES blits into no multisampled framebuffer: not blurred there) */
	if (back_buffer->target.samples)
	{
		GLuint drawn = framebuffer_find(back_buffer->target.multisample, 0, TRUE);

		glBindFramebuffer(GL_READ_FRAMEBUFFER, frame);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawn);
		glBlitFramebuffer(r[0], r[1], r[2], r[3], r[0], r[1], r[2], r[3], GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
#endif
	glDepthMask(GL_TRUE);
	glBindVertexArray(device.vertex_array);
	glBindSampler(0, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, render_target_get(device.depth_stencil) ?
		render_target_get(device.depth_stencil)->target.texture : 0));
	xgpu_gl_state_invalidate();
}

/* (port, Halo 3 mode's front end: h3_menu.c) the frame held and shown again
over later ones - the cross-fade between the menu's scenes: capture keeps
the frame as it is now (before the interface is drawn), else the kept frame
is drawn over this one, alpha of it. Only h3_menu.c asks for it */
extern void (*halo_screen_hold_pass)(int capture, float alpha);

static void screen_hold_pass(int capture, float alpha)
{
	static GLuint held;
	static GLsizei held_width, held_height;
	struct render_target_entry *back_buffer;
	GLsizei frame_width, frame_height;

	if (!device.gl_ready || !device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = render_target_get(&device.back_buffer);
	if (!back_buffer)
		return;
	frame_width = (GLsizei)back_buffer->target.gl_width;
	frame_height = (GLsizei)back_buffer->target.gl_height;
	if (frame_width <= 0 || frame_height <= 0 ||
		!bloom_pass_ready(((GLsizei)((float)BLOOM_HEIGHT * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3, BLOOM_HEIGHT))
	{
		return;
	}
	if (!capture && (!held || held_width != frame_width || held_height != frame_height || alpha <= 0.0f))
		return;
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (capture)
	{
		if (!held || held_width != frame_width || held_height != frame_height)
		{
			if (!held)
				glGenTextures(1, &held);
			glBindTexture(GL_TEXTURE_2D, held);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, frame_width, frame_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
			held_width = frame_width, held_height = frame_height;
		}
		glDisable(GL_BLEND);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer_get(held, 0));
		glBlitFramebuffer(0, 0, frame_width, frame_height, 0, 0, frame_width, frame_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
	else
	{
		glBindVertexArray(bloom_pass_state.vertex_array);
		glEnable(GL_BLEND);
		glBlendEquation(GL_FUNC_ADD);
		glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
		glBlendColor(0.0f, 0.0f, 0.0f, alpha > 1.0f ? 1.0f : alpha);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
		bloom_draw(BLOOM_BLUR_PROGRAM, framebuffer_get(back_buffer->target.texture, 0), frame_width, frame_height, held, 0.0f, 0.0f, 0.25f);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glDisable(GL_BLEND);
		glBindVertexArray(device.vertex_array);
		glBindSampler(0, 0);
	}
	glDepthMask(GL_TRUE);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, render_target_get(device.depth_stencil) ?
		render_target_get(device.depth_stencil)->target.texture : 0));
	xgpu_gl_state_invalidate();
}

__attribute__((constructor)) static void halo3_screen_blur_install(void)
{
	halo_screen_blur_pass = screen_blur_pass;
	halo_screen_hold_pass = screen_hold_pass;
}
/* (h3-foliage1) a Halo 3 level's decorators */
#include "h3_foliage_gl.inc"
#elif defined(HALO_HALO2)
/* (port) OpenGL ES (Android's fallback renderer): none of Halo 2 mode's own
passes above - the bgfx renderer has them - so a draw keeps its translated
program and its uniforms, and the hooks the passes install stay unset */
int halo_h3_model_scale_draw;

struct program_entry *halo2_custom_program_entry(struct vertex_shader_object *program, BOOL immediate)
{
	(void)program;
	(void)immediate;
	return NULL;
}

void halo2_custom_uniforms(struct program_entry *entry)
{
	(void)entry;
}

struct program_entry *halo2_custom_uniforms_then(struct program_entry *entry)
{
	return entry;
}
#endif
