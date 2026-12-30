/*
D3D8_BGFX.INL

A test renderer: the Xbox Direct3D 8 device drawn with bgfx instead of
OpenGL, so that each platform can draw with its own API: Metal on macOS,
Direct3D 12 on Windows (display.renderer = "d3d12", the default there since
0.9.3; "bgfx" is Vulkan, "d3d11" Direct3D 11) and Vulkan on Linux.
display.renderer = "bgfx" (HALO_RENDERER=bgfx)
chooses it at start-up, in every 64-bit desktop build (configure.py
--without-bgfx leaves it out); when bgfx cannot start, the game draws with
OpenGL as usual (platform_video_reopen_for_gl). It is part of
d3d8_gl.c, included at its end, and shares the device's state: what the game
sets through the XDK's inline functions and the entry points above is read at
each draw, as the OpenGL path reads it. OpenGL is never initialized while it
runs (gl_ready stays FALSE), so the OpenGL path's entry points do nothing.

The idea of drawing the Xbox's Direct3D through bgfx comes from Theseus by
Milenko (UIX Desktop), whose desktop renderer does it for the dashboard. The
game cannot use Theseus's precompiled fixed-function shaders, though: its
vertex shaders are Xbox microcode and its pixel shaders register combiner
states, translated at run time (nv2a_vsh.c, nv2a_psh.c). Their GLSL is
rewritten for Vulkan's rules (bg_vulkan_glsl) and compiled to SPIR-V with
glslang; Vulkan takes the SPIR-V, and on macOS SPIRV-Cross turns it into
Metal's shading language. Either goes to bgfx in its shader container, which
is kept on disk by the GLSL's hash, so a shader is translated once.

The frame is bgfx views, in order: each target change, clear after draws,
viewport move or copy into a texture starts the next view. Render targets
are bgfx textures found by the surface's address, as the OpenGL path's are
(render_target_get), and a texture at a target's address samples it.
Visibility tests are bgfx occlusion queries (counting samples). bgfx has no depth bias, depth range or stencil write
mask of its own: the depth range is applied in the vertex shader, a biased
draw's pixel shader writes its depth offset as polygon offset does, and the
stencil write mask rides in the back stencil's read mask, as bgfx reads it. The port's own pictures
(the high-res text and HUD, menu art, the overlay) are bgfx textures too.
*/

#include <SDL3/SDL.h>
#include <limits.h>
/* (bg_cache_touch) */
#ifdef _WIN32
#include <sys/utime.h>
#else
#include <utime.h>
#endif
#include <bgfx/c99/bgfx.h>
#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>
#if defined(__APPLE__) || defined(_WIN32)
#include "spirv_cross_c.h"
#endif
/* bgfx's OpenGL renderer: in the Windows and Linux builds, not macOS's,
FreeBSD's or Android's (tools/bgfx_build.py) */
#if defined(__APPLE__) || defined(HALO_ANDROID) || defined(__FreeBSD__)
#define BG_HAS_GL 0
#else
#define BG_HAS_GL 1
#endif

#include "hud_hires.h"
#include "menu_files.h"
#include "text_hires.h"
#include "ui_overlay_cellwall.h"
#include "bgfx_telemetry.h"
#include "rasterizer/render_device.h"
#include "rd_lower.h"
#include "build_identity.h"

/* the frame rate counter's second line (source/main/main.c): the GPU memory
bgfx reports, set as frames are drawn; empty with OpenGL */
extern char main_framerate_memory[32];
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif
#ifdef HALO_ANDROID
#include <android/native_window.h>
#endif

/* ---------- the testers' numbers (debug.bgfx_telemetry)

On in the bgfx tester builds (tools/version.py), off elsewhere unless set:
one line at the start (the build, the renderer, the GPU and its driver, the
window and how frames are shown), then each minute bgfx's handles in use
against its limits, the frame times and the shaders and pipelines made in
that minute (bgfx_telemetry.h counts them), and one loud line the first time
bgfx cannot make a handle of a kind, with the counts then (game issue #2028:
the overlay's textures not made on Metal). All of it goes to debug.txt, with
no addresses and no names but the map's and the GPU's. */
enum
{
	_bg_kind_texture,
	_bg_kind_frame_buffer,
	_bg_kind_vertex_buffer,
	_bg_kind_index_buffer,
	_bg_kind_dynamic_vertex_buffer,
	_bg_kind_dynamic_index_buffer,
	_bg_kind_program,
	_bg_kind_shader,
	_bg_kind_uniform,
	_bg_kind_occlusion_query,
	NUMBER_OF_BG_KINDS
};

static const char *const bg_kind_names[NUMBER_OF_BG_KINDS] = { "texture", "frame buffer", "vertex buffer",
	"index buffer", "dynamic vertex buffer", "dynamic index buffer", "program", "shader", "uniform",
	"occlusion query" };

#define BG_TELEMETRY_PERIOD 60.0

static struct
{
	/* debug.bgfx_telemetry, read when bgfx starts */
	BOOL on;
	BOOL started;
	double next, last_frame;
	struct bgfx_telemetry_frames frames;
	/* this minute's: shaders translated (to SPIR-V, and Metal's language on
	the Mac), Vulkan's pipelines, Metal's libraries and pipelines */
	struct bgfx_telemetry_compiles shaders, vulkan_pipelines, metal_libraries, metal_pipelines;
	/* the kinds already logged as not made (bgfx_telemetry_first_failure) */
	unsigned long failed;
	/* the map last loaded (bg_map_loaded, under bg_jobs.lock) */
	char map[64];
	/* the driver Vulkan names for the GPU it chose, and that GPU's most
	anisotropy (maxSamplerAnisotropy; 0 where it has no samplerAnisotropy,
	and bgfx then leaves it out of its samplers), where known
	(bgfx_vulkan_check.inl) */
	char driver[200];
	BOOL anisotropy_known;
	float anisotropy;
	/* the last settings line (bg_telemetry_settings) */
	char settings[200];
} bg_telemetry;

/* the GPU memory bgfx reports, by kind (bgfx_memory_type_t): what the
renderer allocated where it counts it, else bgfx's estimate (textures and
targets); a kind it does not report is left out */
static const char *const bg_memory_names[BGFX_MEMORY_TYPE_COUNT] =
	{ "textures", "targets", "buffers", "uniforms", "staging", "swap chain", "internal" };

static int64_t bg_memory_kind(const bgfx_stats_t *stats, int kind)
{
	return stats->memoryUsed[kind] > 0 ? stats->memoryUsed[kind] : 0;
}

static int64_t bg_memory_total(const bgfx_stats_t *stats)
{
	int64_t total = 0;
	int kind;

	for (kind = 0; kind < BGFX_MEMORY_TYPE_COUNT; kind++)
		total += bg_memory_kind(stats, kind);
	return total;
}

/* "412 MB: textures 300, targets 96, ...": the memory by kind, in MB */
static int bg_memory_text(char *text, size_t size, const int64_t *used)
{
	int64_t total = 0;
	int kind, length;

	for (kind = 0; kind < BGFX_MEMORY_TYPE_COUNT; kind++)
		total += used[kind] > 0 ? used[kind] : 0;
	length = snprintf(text, size, "%lld MB:", (long long)(total >> 20));
	for (kind = 0; kind < BGFX_MEMORY_TYPE_COUNT && length > 0 && (size_t)length < size; kind++)
	{
		if (used[kind] > 0)
			length += snprintf(text + length, size - (size_t)length, "%s %s %lld", kind ? "," : "",
				bg_memory_names[kind], (long long)(used[kind] >> 20));
	}
	return length;
}

/* "textures 812/4096, frame buffers ...": bgfx's handles in use (its last
frame's numbers) against its limits, and the memory it reports */
static void bg_telemetry_counts(char *text, size_t size)
{
	const bgfx_stats_t *stats = bgfx_get_stats();
	const bgfx_caps_limits_t *limits = &bgfx_get_caps()->limits;
	int used;

	used = snprintf(text, size, "textures %u/%u, frame buffers %u/%u, vertex buffers %u/%u, index buffers %u/%u, "
		"dynamic vertex buffers %u/%u, dynamic index buffers %u/%u, programs %u/%u, shaders %u/%u, uniforms %u/%u, "
		"occlusion queries %u/%u",
		(unsigned)stats->numTextures, (unsigned)limits->maxTextures, (unsigned)stats->numFrameBuffers,
		(unsigned)limits->maxFrameBuffers, (unsigned)stats->numVertexBuffers, (unsigned)limits->maxVertexBuffers,
		(unsigned)stats->numIndexBuffers, (unsigned)limits->maxIndexBuffers, (unsigned)stats->numDynamicVertexBuffers,
		(unsigned)limits->maxDynamicVertexBuffers, (unsigned)stats->numDynamicIndexBuffers,
		(unsigned)limits->maxDynamicIndexBuffers, (unsigned)stats->numPrograms, (unsigned)limits->maxPrograms,
		(unsigned)stats->numShaders, (unsigned)limits->maxShaders, (unsigned)stats->numUniforms,
		(unsigned)limits->maxUniforms, (unsigned)stats->numOcclusionQueries, (unsigned)limits->maxOcclusionQueries);
	if (used < 0 || (size_t)used >= size)
		return;
	{
		char memory[300];

		bg_memory_text(memory, sizeof(memory), stats->memoryUsed);
		used += snprintf(text + used, size - (size_t)used, "; GPU memory %s; transient textures %lld MB, "
			"%lld MB shared%s", memory, (long long)(stats->transientTextureMemoryUsed >> 20),
			(long long)(stats->transientTextureMemoryAliased >> 20),
			(bgfx_get_caps()->supported & BGFX_CAPS_TEXTURE_ALIASING) ? "" : " (estimated: no aliasing here)");
	}
	if (used > 0 && (size_t)used < size && stats->gpuMemoryMax > 0)
		snprintf(text + used, size - (size_t)used, "; the driver's count %lld/%lld MB", (long long)(stats->gpuMemoryUsed >> 20),
			(long long)(stats->gpuMemoryMax >> 20));
}

/* the vertex buffers a map had (game issue #1367: on an RX 9070 XT the
stutter followed the vertex buffers made and let go, up to bgfx's 16384,
which #2328 cut): the most alive at once, plain and dynamic, of the frames
since it loaded; the minute's most (bgfx telemetry's handles line); the
ranges made, let go and converted again; and the buffers bgfx would not
make. Logged when the next map loads (bg_vertex_map_log), so that a log
shows the churn map by map rather than only each minute's last frame */
struct bg_vertex_counts
{
	unsigned int most, dynamic_most, minute_most, minute_dynamic_most;
	unsigned long made, dropped, updated, failed, frames;
	/* the GPU memory of the frame that had the most (bgfx's memoryUsed),
	and that frame's by kind */
	int64_t memory_most, memory_kinds[BGFX_MEMORY_TYPE_COUNT];
};
static struct bg_vertex_counts bg_vertex_map;
/* the counts as the last frame left them, and their map, for the line at
the game's end (bg_vertex_map_at_exit): exit can come from another thread
while this one still draws, so that line reads this copy, under its lock,
never the counts themselves */
static struct
{
	pthread_mutex_t lock;
	struct bg_vertex_counts counts;
	char map[64];
	BOOL logged;
} bg_vertex_map_last = { PTHREAD_MUTEX_INITIALIZER };

/* a handle bgfx did not make (out of handles, most likely): the first of
its kind logged loudly, with the counts then */
static void bg_telemetry_failure(int kind)
{
	char counts[600];

	if (kind == _bg_kind_vertex_buffer || kind == _bg_kind_dynamic_vertex_buffer)
		bg_vertex_map.failed++;

	if (!bg_telemetry.on || !bgfx_telemetry_first_failure(&bg_telemetry.failed, kind))
		return;
	bg_telemetry_counts(counts, sizeof(counts));
	platform_log("bgfx telemetry: FAILED to make a %s (first time this start; later ones are not logged): %s",
		bg_kind_names[kind], counts);
}

/* the vertex and index buffers made and let go (debug.gpu_stats, game
issue #4313): in all, and in the frame being drawn. A frame's draws should
make or free none in the common case (bg_stream_ring) */
static struct
{
	unsigned long made, freed;
	/* this frame's, and over debug.gpu_stats's last 60 frames: the frames
	that made or freed any, and the most in one frame */
	unsigned long frame_made, frame_freed;
	unsigned long frames_with, peak;
} bg_churn;

#define BG_CHECKED(type, kind, counted) \
	static inline type bg_checked_##kind(type handle) \
	{ \
		if (!BGFX_HANDLE_IS_VALID(handle)) \
			bg_telemetry_failure(_bg_kind_##kind); \
		else if (counted) \
			bg_churn.frame_made++; \
		return handle; \
	}
BG_CHECKED(bgfx_texture_handle_t, texture, 0)
BG_CHECKED(bgfx_frame_buffer_handle_t, frame_buffer, 0)
BG_CHECKED(bgfx_vertex_buffer_handle_t, vertex_buffer, 1)
BG_CHECKED(bgfx_index_buffer_handle_t, index_buffer, 1)
BG_CHECKED(bgfx_dynamic_vertex_buffer_handle_t, dynamic_vertex_buffer, 1)
BG_CHECKED(bgfx_dynamic_index_buffer_handle_t, dynamic_index_buffer, 1)
BG_CHECKED(bgfx_program_handle_t, program, 0)
BG_CHECKED(bgfx_shader_handle_t, shader, 0)
BG_CHECKED(bgfx_uniform_handle_t, uniform, 0)
BG_CHECKED(bgfx_occlusion_query_handle_t, occlusion_query, 0)
#undef BG_CHECKED

/* every bgfx_create_ below (and in opensauce_postprocess_bgfx.inl, which
comes after) goes through the checks (a macro's own name is not expanded
again, so each calls bgfx's) */
#define bgfx_create_texture(...) bg_checked_texture(bgfx_create_texture(__VA_ARGS__))
#define bgfx_create_texture_2d(...) bg_checked_texture(bgfx_create_texture_2d(__VA_ARGS__))
#define bgfx_create_texture_3d(...) bg_checked_texture(bgfx_create_texture_3d(__VA_ARGS__))
#define bgfx_create_texture_cube(...) bg_checked_texture(bgfx_create_texture_cube(__VA_ARGS__))
#define bgfx_create_frame_buffer_from_handles(...) \
	bg_checked_frame_buffer(bgfx_create_frame_buffer_from_handles(__VA_ARGS__))
#define bgfx_create_frame_buffer_from_attachment(...) \
	bg_checked_frame_buffer(bgfx_create_frame_buffer_from_attachment(__VA_ARGS__))
#define bgfx_create_vertex_buffer(...) bg_checked_vertex_buffer(bgfx_create_vertex_buffer(__VA_ARGS__))
#define bgfx_create_index_buffer(...) bg_checked_index_buffer(bgfx_create_index_buffer(__VA_ARGS__))
#define bgfx_create_dynamic_vertex_buffer(...) \
	bg_checked_dynamic_vertex_buffer(bgfx_create_dynamic_vertex_buffer(__VA_ARGS__))
#define bgfx_create_dynamic_vertex_buffer_mem(...) \
	bg_checked_dynamic_vertex_buffer(bgfx_create_dynamic_vertex_buffer_mem(__VA_ARGS__))
#define bgfx_create_dynamic_index_buffer(...) \
	bg_checked_dynamic_index_buffer(bgfx_create_dynamic_index_buffer(__VA_ARGS__))
#define bgfx_create_program(...) bg_checked_program(bgfx_create_program(__VA_ARGS__))
#define bgfx_create_shader(...) bg_checked_shader(bgfx_create_shader(__VA_ARGS__))
#define bgfx_create_uniform(...) bg_checked_uniform(bgfx_create_uniform(__VA_ARGS__))
#define bgfx_create_occlusion_query(...) \
	bg_checked_occlusion_query(bgfx_create_occlusion_query(__VA_ARGS__))
/* (and the buffers let go, counted) */
#define bgfx_destroy_vertex_buffer(handle) (bg_churn.frame_freed++, bgfx_destroy_vertex_buffer(handle))
#define bgfx_destroy_index_buffer(handle) (bg_churn.frame_freed++, bgfx_destroy_index_buffer(handle))
#define bgfx_destroy_dynamic_vertex_buffer(handle) \
	(bg_churn.frame_freed++, bgfx_destroy_dynamic_vertex_buffer(handle))
#define bgfx_destroy_dynamic_index_buffer(handle) \
	(bg_churn.frame_freed++, bgfx_destroy_dynamic_index_buffer(handle))

/* display.anti_aliasing's resolves, counted for debug.gpu_stats: bgfx
resolves a multisampled frame buffer's samples into its texture when a view
after it draws into another frame buffer (and at the frame's end), however
many views in a row drew into it, and the next view that draws into it
again loads its samples back. Each view's frame buffer and whether it drew
this frame are kept as they are set, and bg_msaa_frame walks the frame's
views in their order (the sun's shadow views, drawn first, are no
multisampled ones) */
#define BG_MSAA_VIEWS 4096
#define BG_MSAA_FRAME_BUFFERS 4096
static struct
{
	uint16_t framebuffer[BG_MSAA_VIEWS];
	/* the frame (+1) a view drew in, and a frame buffer was resolved in */
	unsigned long drawn[BG_MSAA_VIEWS], resolved[BG_MSAA_FRAME_BUFFERS];
	unsigned char samples[BG_MSAA_FRAME_BUFFERS];
	unsigned long frame;
	/* since debug.gpu_stats's last line */
	unsigned long resolves, targets, most;
} bg_msaa;

static void bg_msaa_frame_buffer_samples(bgfx_frame_buffer_handle_t framebuffer, int samples)
{
	if (framebuffer.idx < BG_MSAA_FRAME_BUFFERS)
		bg_msaa.samples[framebuffer.idx] = (unsigned char)(samples > 1 ? samples : 0);
}

static void bg_msaa_view_frame_buffer(bgfx_view_id_t view, bgfx_frame_buffer_handle_t framebuffer)
{
	if (view < BG_MSAA_VIEWS)
		bg_msaa.framebuffer[view] = framebuffer.idx;
	bgfx_set_view_frame_buffer(view, framebuffer);
}

static void bg_msaa_view_drawn(bgfx_view_id_t view)
{
	if (view < BG_MSAA_VIEWS)
		bg_msaa.drawn[view] = bg_msaa.frame + 1;
}

/* (bg_present, the frame submitted) its resolves */
static void bg_msaa_frame(void)
{
	unsigned long view, resolves = 0, targets = 0, stamp = bg_msaa.frame + 1;
	uint16_t last = UINT16_MAX;

	for (view = 0; view < BG_MSAA_VIEWS; view++)
	{
		uint16_t framebuffer = bg_msaa.framebuffer[view];

		if (bg_msaa.drawn[view] != stamp || framebuffer == last)
			continue;
		last = framebuffer;
		if (framebuffer >= BG_MSAA_FRAME_BUFFERS || !bg_msaa.samples[framebuffer])
			continue;
		resolves++;
		if (bg_msaa.resolved[framebuffer] != stamp)
		{
			bg_msaa.resolved[framebuffer] = stamp;
			targets++;
		}
	}
	bg_msaa.resolves += resolves;
	bg_msaa.targets += targets;
	if (resolves > bg_msaa.most)
		bg_msaa.most = resolves;
	bg_msaa.frame++;
}

#define bgfx_set_view_frame_buffer(view, framebuffer) bg_msaa_view_frame_buffer(view, framebuffer)
#define bgfx_submit(view, ...) (bg_msaa_view_drawn(view), bgfx_submit(view, __VA_ARGS__))
#define bgfx_touch(view) (bg_msaa_view_drawn(view), bgfx_touch(view))
#define bgfx_destroy_frame_buffer(handle) \
	(bg_msaa_frame_buffer_samples(handle, 0), bgfx_destroy_frame_buffer(handle))


/* a 2D copy of width x height from the source's top left (mip level) to the
destination's (bgfx's texture regions) */
static void bg_blit_2d(bgfx_view_id_t view, bgfx_texture_handle_t destination, uint8_t level,
	bgfx_texture_handle_t source, uint16_t width, uint16_t height)
{
	bgfx_texture_region_t to = { 0 }, from = { 0 };

	if (!BGFX_HANDLE_IS_VALID(destination) || !BGFX_HANDLE_IS_VALID(source))
		return;

	to.handle = destination;
	to.mip = level;
	to.width = width;
	to.height = height;
	to.depth = 1;
	from.handle = source;
	from.width = width;
	from.height = height;
	from.depth = 1;
	bgfx_blit(view, &to, &from);
}

/* a read-back of the texture's top mip level into data, there by the frame
number it returns (bgfx reads it at the end of the next frame's submit, the
GPU through with it by then rather than waited for: tools/bgfx-patches/0012) */
static uint32_t bg_read_texture(bgfx_texture_handle_t texture, void *data)
{
	bgfx_texture_region_t region = { 0 };

	if (!BGFX_HANDLE_IS_VALID(texture))
		return 0;
	region.handle = texture;
	region.depth = 1;
	return bgfx_read_texture(&region, data);
}

SDL_Window *platform_sdl_window(void);

BOOL xgpu_bgfx;

/* the backend bgfx draws with: Vulkan (Windows, Linux) takes SPIR-V and
its uniforms' table, Metal (macOS) its own language, which it reflects */
static BOOL bg_vulkan;
/* Direct3D 11 (Windows, with display.renderer = "d3d11"): the shaders as Metal's GLSL, through SPIRV-Cross to HLSL and
d3dcompiler_47 to DXBC (bg_hlsl, bg_dxbc), in the container Vulkan's go in.
Direct3D 12 (display.renderer = "d3d12") takes the same DXBC, so bg_d3d11 is
set for it too, and bg_d3d12 tells the two apart where they differ (the
cache's folder, the log) */
static BOOL bg_d3d11;
static BOOL bg_d3d12;
#if BG_HAS_GL
/* bgfx's own OpenGL (Windows and Linux, display.renderer = "bgfx-gl"): the
shaders as GLSL 4.10, the same text with plain uniforms (bg_vulkan_glsl),
checked by glslang first (bg_gl_check) and compiled by the driver as bgfx
makes them, in the container Metal's go in (bg_container). bgfx is built to
keep Vulkan's and Metal's conventions there (tools/bgfx_build.py:
BGFX_CONFIG_GL_NORMALIZE_NDC_CONVENTIONS), so the shaders need nothing else */
static BOOL bg_gl;
#else
#define bg_gl FALSE
#endif
/* the backends a start can try (bg_initialize), and their order:
bgfx_backend_order.h */
#include "bgfx_backend_order.h"

static const char *const bg_backend_words[NUMBER_OF_BG_BACKENDS] = { "vulkan", "d3d11", "d3d12", "gl" };
static const char *const bg_backend_names[NUMBER_OF_BG_BACKENDS] =
	{ "Vulkan", "Direct3D 11", "Direct3D 12", "bgfx's OpenGL" };
/* the backend whose note this start wrote and has not taken back; -1 for
none */
static int bg_noted_backend = -1;
#define BG_START_NOTED (bg_noted_backend >= 0)

#define BG_SHADER_BUCKETS 1024
#define BG_TEXTURE_BUCKETS 4096
#define BG_TARGET_BUCKETS 256
/* views a frame may use (bgfx allows 4096); the last is the present's */
#define BG_MAXIMUM_VIEWS 1023
/* display.glow's bloom textures (bg_glow): half the back buffer's size, then
halved again for each (modern_lighting.c's BLOOM_LEVELS) */
#define BG_GLOW_LEVELS 7
/* the square in the middle of the 3D view display.hdr's check reads
(bg_hdr_probe), in pixels */
#define BG_HDR_PROBE_SIZE 32
/* each staged vertex is all sixteen input registers, four floats each */
#define BG_VERTEX_BYTES (XGPU_VERTEX_ATTRIBUTE_COUNT * 16)
/* the vertex cache: its buckets, the most it holds, how long an unused
range stays and how a range the game keeps rewriting is left to stream
(as the OpenGL path's mirror: rewrites no more than BG_VERTEX_REWRITE_FRAMES
apart, BG_VERTEX_VOLATILE_REWRITES in a row, stream for
BG_VERTEX_VOLATILE_FRAMES) */
#define BG_VERTEX_BUCKETS 4096
#define BG_VERTEX_CACHE_BUDGET (512UL << 20)
/* Limit how many buffers bgfx has to retire in a frame when new
scenery displaces old ranges. */
#define BG_VERTEX_EVICTIONS_PER_FRAME 64
#define BG_VERTEX_UNUSED_FRAMES 300
/* which ranges are kept (game issue #2322): the game writes its moving
geometry into buffers it reuses as rings, so most of those draws are of a
range never drawn again, and keeping each on the GPU made and let go of
thousands of vertex buffers a second (up to bgfx's limit). A range drawn
for the first time streams through the frame's transient vertices, as
immediate draws do; it is kept from its second draw on.
A kept range not drawn for BG_VERTEX_UNUSED_SECONDS is let go (seconds, so
that a 180 Hz display keeps what a 60 Hz one does), and one only seen once,
after BG_VERTEX_SEEN_FRAMES. No more than BG_VERTEX_KEPT_MAXIMUM are kept at
once, well under bgfx's vertex buffers (16384), which the other buffers
share. Under pressure, cold buffers make room for the next range.
HALO_BGFX_VERTEX_CACHE=every keeps every range at its first draw, as before */
#define BG_VERTEX_UNUSED_SECONDS 10.0
#define BG_VERTEX_SEEN_FRAMES 60
#define BG_VERTEX_KEPT_MAXIMUM 8192
/* a kept range the game writes again (now and then, not each frame) is
moved, at its second write, to a dynamic vertex buffer and converted into
it in place at each write, rather than let go and made again: b30 has ranges written every
few frames, each of which made a new buffer each time. At most
BG_VERTEX_DYNAMIC_MAXIMUM of them (bgfx has 4096 dynamic vertex buffers) */
#define BG_VERTEX_DYNAMIC_MAXIMUM 2048
#define BG_VERTEX_REWRITE_FRAMES 2
#define BG_VERTEX_VOLATILE_REWRITES 4
#define BG_VERTEX_VOLATILE_FRAMES 600
/* the copies of a range kept for different values of the registers its
streams leave out (one pass of a level's surfaces with one color, the next
with another): past them, the least used is converted again (game issue
#1801: SPV3's b30 swapped two of them each frame, which the rewrite count
took for a range the game keeps writing, and streamed its whole level) */
#define BG_VERTEX_VARIANTS 4
/* a texture, program or the overlay bgfx could not make (out of handles)
is made again after this many frames, rather than left out for the rest of
the session (game issue #2028: models and the HUD gone after a long session
on Metal) */
#define BG_RETRY_FRAMES 120
/* the uniform space the pass through every shader and the pipelines made at
the loading screen leave the frame that is shown, twice this (bgfx's own
grows as a frame needs it, on Metal and Vulkan: a frame's draws are no
longer held to it) */
#define BG_UNIFORM_BUDGET ((32UL << 20) - (1UL << 20))

/* the frame's transient vertices the scene leaves for the overlay
(xgpu_bgfx_overlay_draw), drawn after it at the present: 1 MB, in the
scene's vertices. A busy view that used them all up took the overlay's
screens and text with it */
#define BG_OVERLAY_RESERVE_VERTICES ((1UL << 20) / BG_VERTEX_BYTES)
/* occlusion queries, used as a ring (bgfx built with 4096) */
#define BG_QUERY_COUNT 4096
#define BG_COMPOSITE_LEVELS 16
/* frames until a visibility test's queries have their results (bgfx's
frame latency, 3, and the frame that reads them) */
#define BG_QUERY_LATENCY 5
/* a slot's tests waiting for their results (the game tests each again every
frame) */
#define BG_TESTS_PENDING 8

/* ---------- uniforms

The translators' uniforms, each a bgfx uniform of the same name. bgfx's
Metal renderer knows only vec4 (and matrix) members, so a float or a
shorter vector becomes a vec4 named <name>_v4 (bg_vulkan_glsl). */

static struct draw_uniforms bg_uniforms;
/* the viewport's depth range (x MinZ, y MaxZ - MinZ), and a biased draw's
offset (x slope factor, y constant in depth units) */
static float bg_depth_range[4], bg_depth_bias[4];
/* a draw lit for each pixel (display.per_pixel_lighting): its lights, from
the vertex constants (model_light_register); and the Light effects' (their
slots that light it, their occlusion volumes' and where those are), as
prepare_draw sets them */
static float bg_model_lights[XGPU_MODEL_LIGHT_COUNT][4];
static float bg_plasma_slots[4], bg_plasma_occlusion[4], bg_plasma_transform[2][4];
/* an OpenSauce map's model shader extensions' values for the draw
(bg_opensauce_model_update; nv2a_psh.c's os_model) */
#define BG_OPENSAUCE_MODEL_ROWS 8
static float bg_opensauce_model[BG_OPENSAUCE_MODEL_ROWS][4];

static const struct
{
	const char *name;
	const float *source;
	unsigned short count;
	unsigned short components;
} bg_uniform_sources[] =
{
	{ "c", &device.constants[0][0], XGPU_VERTEX_CONSTANT_COUNT, 4 },
	{ "viewport_scale", bg_uniforms.viewport_scale, 1, 4 },
	{ "viewport_offset", bg_uniforms.viewport_offset, 1, 4 },
	{ "point_size_v4", &bg_uniforms.point_size, 1, 1 },
	{ "screen_offset_v4", &bg_uniforms.screen_offset, 1, 1 },
	{ "ps_c0", &bg_uniforms.ps_c0[0][0], 8, 4 },
	{ "ps_c1", &bg_uniforms.ps_c1[0][0], 8, 4 },
	{ "ps_final_c0", bg_uniforms.ps_final_c0, 1, 4 },
	{ "ps_final_c1", bg_uniforms.ps_final_c1, 1, 4 },
	{ "fog_color", bg_uniforms.fog_color, 1, 4 },
	{ "fog_parameters", bg_uniforms.fog_parameters, 1, 4 },
	{ "alpha_reference_v4", &bg_uniforms.alpha_reference, 1, 1 },
	{ "bump_matrix", &bg_uniforms.bump_matrix[0][0], 4, 4 },
	{ "bump_luminance", &bg_uniforms.bump_luminance[0][0], 4, 4 },
	{ "texture_scale", &bg_uniforms.texture_scale[0][0], 4, 4 },
	{ "texture_lod_bias", bg_uniforms.texture_lod_bias, 1, 4 },
	{ "depth_range", bg_depth_range, 1, 4 },
	{ "depth_bias", bg_depth_bias, 1, 4 },
	{ "model_lights", &bg_model_lights[0][0], XGPU_MODEL_LIGHT_COUNT, 4 },
	{ "plasma_model_slots_v4", bg_plasma_slots, 1, 4 },
	{ "plasma_occ_enabled_v4", bg_plasma_occlusion, 1, 4 },
	{ "plasma_occ_transform0", bg_plasma_transform[0], 1, 4 },
	{ "plasma_occ_transform1", bg_plasma_transform[1], 1, 4 },
	{ "os_model", &bg_opensauce_model[0][0], BG_OPENSAUCE_MODEL_ROWS, 4 },
};
#define BG_UNIFORM_COUNT (sizeof(bg_uniform_sources) / sizeof(bg_uniform_sources[0]))
/* model_lights, the four Light effects' after it (bg_lighting_update) and
OpenSauce's model shader extensions' (bg_opensauce_model_update) */
#define BG_UNIFORM_MODEL_LIGHTS (BG_UNIFORM_COUNT - 6)
#define BG_UNIFORM_PLASMA_SLOTS (BG_UNIFORM_COUNT - 5)
#define BG_UNIFORM_OPENSAUCE_MODEL (BG_UNIFORM_COUNT - 1)

/* what each of a draw's uniforms (bg_uniform_sources, up to the model lights)
was last set to, for the view it was set in: a draw sets only the ones that
changed since (bg_uniforms_send), and of the vertex constants only the
registers up to the last that changed (bgfx sets an array from its first
element). bgfx keeps a uniform's value from draw to draw in the order it
draws them, which within a view is the order they are submitted
(BGFX_VIEW_MODE_SEQUENTIAL), so a view's first draw sets them all: the views
in between, which bgfx may draw in another order (the sun's shadow maps),
leave them as they set them */
#define BG_UNIFORM_SENT_FLOATS ((XGPU_VERTEX_CONSTANT_COUNT + 64) * 4)
static struct
{
	BOOL valid;
	bgfx_view_id_t view;
	float values[BG_UNIFORM_SENT_FLOATS];
} bg_uniforms_sent;

/* the varyings, at the same locations in both stages */
static const char *const bg_varyings[] =
{
	"xD0", "xD1", "xB0", "xB1", "xT0", "xT1", "xT2", "xT3", "xFog", "xWorldNormal", "xWorldPosition",
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a Halo 3 object material's: nv2a_vsh.c's nv2a_vertex_extra_output) */
	"xVertexExtra",
	/* (Halo 2 mode's model passes': the lights' and eye's directions,
	h2_materials_render.c) */
	"xL0", "xL1", "xE",
#endif
};
/* their types, as the translators declare them */
static const char *const bg_varying_types[] =
{
	"vec4", "vec4", "vec4", "vec4", "vec4", "vec4", "vec4", "vec4", "float", "vec4", "vec3",
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	"vec2",
	"vec3", "vec3", "vec3",
#endif
};

/* the input registers v0 to v15 as bgfx's attributes, which its Metal
renderer finds by these names */
static const char *const bg_attribute_names[XGPU_VERTEX_ATTRIBUTE_COUNT] =
{
	"a_position", "a_normal", "a_tangent", "a_bitangent", "a_color0", "a_color1", "a_color2", "a_color3",
	"a_indices", "a_weight", "a_texcoord0", "a_texcoord1", "a_texcoord2", "a_texcoord3", "a_texcoord4", "a_texcoord5",
};

/* the stages of the Light effects' two occlusion volumes, past the game's
four (plasma_model_shader.c's plasma_occ_texture0 and 1; OpenGL's units 6
and 7, plasma_occlusion_gl.c) */
#define BG_PLASMA_STAGE 4
/* the stages of an OpenSauce map's model shader extensions' four textures
(nv2a_psh.c's os_tex0 to os_tex3: the base normal map, the two detail normal
maps, the specular color map), past the Light effects' */
#define BG_OPENSAUCE_STAGE 6
/* the texture stages a shader has in all: bgfx's Vulkan containers give a
texture its stage plus 2 and its sampler its stage plus 18 (bg_vulkan_glsl),
and Direct3D 11 and Metal have sixteen samplers a shader */
#define BG_STAGES 16

/* bg_shader_get's variants */
enum
{
	/* a pixel shader that offsets its depth (bg_vulkan_glsl) */
	_bg_shader_depth_bias = 1,
};

struct bg_shader
{
	struct bg_shader *next;
	Uint64 hash;
	bgfx_shader_handle_t shader;
	/* its uniform block's bytes, which Metal copies at each draw */
	unsigned long uniform_size;
	BOOL fragment, failed;
	/* while a compiler thread makes it (bg_shader_ready): its job, and
	(under bg_jobs.lock) the code it made (Metal source, or Vulkan's
	shader container) and its bytes, or why it failed */
	struct bg_shader_job *job;
	BOOL done;
	char *code;
	unsigned long code_size;
	char *error;
	/* a Halo 2 or 3 pass's fragment program: its samplers' types, two bits
	a stage (tex0 the lowest), as its GLSL declares them (bg_h2_shader) */
	uint32_t sampler_types;
};

struct bg_fragment
{
	struct bg_fragment *next;
	unsigned long hash;
	struct nv2a_pixel_shader_key key;
	int flags;
	struct bg_shader *shader;
};

/* the pipelines a program remembers having put in the map's list
(bg_pipeline_note) */
#define BG_PIPELINES_SEEN 8

struct bg_program
{
	struct bg_program *next;
	struct bg_shader *vertex, *fragment;
	bgfx_program_handle_t program;
	/* the frame it is made again from, when bgfx could not make it (out of
	programs: bg_program_entry) */
	unsigned long retry_frame;
#ifdef HALO_SHADER_PREP
	/* the map whose shader key list has it (d3d8_shader_prep.inl) */
	unsigned long noted;
	/* and the pipelines it was drawn with that the list has (the last few:
	bg_pipeline_note) */
	unsigned long pipelines_noted;
	uint64_t pipelines_seen[BG_PIPELINES_SEEN];
	unsigned char pipelines_seen_count, pipelines_seen_next;
#endif
};

struct bg_texture
{
	struct bg_texture *next;
	DWORD data, format_word, size_word;
	unsigned long palette_hash;
	unsigned long address, size, generation;
	struct xgpu_texture_description description;
	bgfx_texture_handle_t texture;
	BOOL created, mipmapped, failed;
	/* made as 32-bit texels whatever its format (bg_texture_unpacked) */
	BOOL unpacked;
	/* the frame it was last bound in: a change after that is a new
	texture, so the frame's earlier draws keep what they drew with */
	unsigned long used_frame;
	/* the high-res HUD texture drawn in its place (hud_hires.h), or -1, as
	of its settings' changes */
	long override;
	unsigned long override_settings;
	/* the frame it is made again from, when bgfx could not make it (out of
	textures, game issue #2028: never given up on for the session) */
	unsigned long retry_frame;
	/* its pages' newest write generation, and the watch serial it was found
	at (memory_watch_serial; 0 never): found again only once a watched page
	has been written since */
	unsigned long watched_serial, watched_generation;
};

/* a render target: a surface's address, its size and kind, at a scale */
/* the kinds of target a pipeline is made for, as the pipelines' list
records them (bg_target_kinds): what they are, not their format or samples,
which follow the settings where the list is read (bg_warm_target) */
enum
{
	_bg_target_none,
	/* one of the game's own size, not multisampled (a shadow map, the
	water's ripples) */
	_bg_target_plain,
	/* of the screen's pixels, multisampled with display.anti_aliasing */
	_bg_target_screen,
	/* the back buffer: also RGBA16F with display.hdr, or RGBA16 with
	display.dithering */
	_bg_target_back_buffer,
};

struct bg_target
{
	struct bg_target *next;
	DWORD data;
	unsigned long width, height, pixel_width, pixel_height;
	float scale[2];
	BOOL depth, fresh;
	/* samples a pixel (0: not multisampled; bg_screen_samples) */
	int samples;
	/* RGBA16F, with room above white: the back buffer with display.hdr
	(bg_target_get, xgpu_tone_map.h) or under a Halo 3 level's frame pass
	(bg_wide_back_buffer) */
	BOOL wide;
	/* RGBA16, white at most as the Xbox's 8 bits: an SDR back buffer with
	display.dithering, finer than the window it is dithered to at the
	present (bg_deep_back_buffer) */
	BOOL deep;
	/* a multisampled depth buffer that can be read (resolved by bgfx: its
	samples' first), for OpenSauce's post-processing (bg_depth_readable) */
	BOOL readable;
	/* its kind, for the pipelines' list (bg_target_kinds) */
	unsigned char kind;
	bgfx_texture_handle_t texture;
	unsigned long last_rendered, written;
};

struct bg_framebuffer
{
	struct bg_framebuffer *next;
	uint16_t color, depth;
	bgfx_frame_buffer_handle_t handle;
};

/* a texture the game renders one level at a time (the water's ripples), its
levels' targets copied into one mipmapped texture */
struct bg_composite
{
	struct bg_composite *next;
	DWORD data;
	unsigned long width, height, levels;
	bgfx_texture_handle_t texture;
	uint16_t sources[BG_COMPOSITE_LEVELS];
	unsigned long written[BG_COMPOSITE_LEVELS];
	/* how many levels the game rendered, from the first; the levels past
	them are made of the last one it did (bg_composite_fill), each in a
	target of its own, copied into the texture's level */
	unsigned long rendered;
	bgfx_texture_handle_t scratch[BG_COMPOSITE_LEVELS];
	bgfx_frame_buffer_handle_t scratch_framebuffer[BG_COMPOSITE_LEVELS], level_framebuffer[BG_COMPOSITE_LEVELS];
	/* the frame the levels were last made for, and whether they were */
	unsigned long filled_frame;
	BOOL filled;
};

static struct
{
	BOOL ready;
	SDL_Window *window;
	/* the depth buffers' format, the first of bg_depth_formats the renderer
	draws into, and whether it has a stencil (bg_formats_choose) */
	bgfx_texture_format_t depth_format;
	BOOL depth_stencil;
	bgfx_vertex_layout_t layout;
	bgfx_uniform_handle_t uniforms[BG_UNIFORM_COUNT];
	bgfx_uniform_handle_t samplers[4];
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* tex4 to tex15: a Halo 3 material pass's textures past the device's
	four stages (h3_materials_bgfx.inl) */
	bgfx_uniform_handle_t material_samplers[BG_STAGES - 4];
#endif
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* Halo 2 mode's own passes' values (bg_h2: their h2u) */
	bgfx_uniform_handle_t h2u;
#endif
	/* the Light effects' occlusion volumes' (BG_PLASMA_STAGE) */
	bgfx_uniform_handle_t plasma_samplers[2];
	/* OpenSauce's model shader extensions' (BG_OPENSAUCE_STAGE) */
	bgfx_uniform_handle_t opensauce_samplers[NUMBER_OF_OPENSAUCE_MODEL_TEXTURES];
	unsigned long frame;

	/* the window's pixels, as bgfx's back buffer was last reset to */
	int window_width, window_height;
	unsigned long reset_flags;
#ifdef HALO_ANDROID
	/* the window's ANativeWindow bgfx draws on (bg_window_update): Android
	makes the window a new one when the app comes back from the background.
	Held (bg_native_window_take), as is the one before it for a few frames
	after it was replaced (native_window_old) */
	void *native_window;
	void *native_window_old;
	unsigned native_window_old_frames;
#endif

	/* the bound targets: their frame buffer, pixels a unit and pixels */
	struct bg_target *target_color, *target_depth;
	bgfx_frame_buffer_handle_t framebuffer;
	float target_scale[2];
	unsigned long target_width, target_height;
	int target_samples;
	unsigned long write_serial;

	/* the frame's views: the one being drawn, its frame buffer and
	rectangle, whether it has drawn or cleared yet, and the copies the next
	one starts with */
	unsigned short view;
	bgfx_frame_buffer_handle_t view_framebuffer;
	unsigned short view_rect[4];
	BOOL view_used;
	unsigned short present_view;

	bgfx_texture_handle_t blank, blank_cube, blank_volume;
	/* (1x1x1 white: a Light effects' slot without walls, plasma_occlusion_gl.c's) */
	bgfx_texture_handle_t white_volume;
	/* (1x1 white: a clear of some color channels, bg_clear_channels) */
	bgfx_texture_handle_t white;
	struct bg_shader *shaders[BG_SHADER_BUCKETS];
	struct bg_fragment *fragments[BG_SHADER_BUCKETS];
	struct bg_program *programs[BG_SHADER_BUCKETS];
	struct bg_texture *textures[BG_TEXTURE_BUCKETS];
	struct bg_target *targets[BG_TARGET_BUCKETS];
	struct bg_framebuffer *framebuffers;
	struct bg_composite *composites;
	bgfx_program_handle_t blit, crt, copy;
	bgfx_uniform_handle_t crt_parameters[3];
	/* display.hdr (xgpu_tone_map.h): whether the renderer draws into RGBA16F
	targets (bg_formats_choose); the tone mapping's program, its copy of
	the back buffer (bgfx reads no target it draws into) and its uniform
	(bg_tone_map); the present's and the overlay's encoding (bg_blit,
	xgpu_bgfx_overlay_draw) and whether the swap chain is HDR10
	(bg_window_update); and the SDR copy of a wide back buffer, drawn for a
	readback (bg_sdr_source: bgfx's blit copies between one format only) */
	BOOL wide_targets;
	/* display.dithering: whether the renderer draws into RGBA16 targets
	(bg_formats_choose), and the setting as config.toml last said it
	(bg_dithering) */
	BOOL deep_targets, dithering;
	unsigned long dithering_read_at;
	bgfx_program_handle_t tone_map;
	bgfx_texture_handle_t tone_copy;
	unsigned long tone_copy_width, tone_copy_height;
	bgfx_uniform_handle_t tone, output_encoding;
	/* display.gamma's power on the present (bg_output_gamma_set) */
	bgfx_uniform_handle_t output_gamma;
	BOOL swap_hdr10;
	/* display.hdr's check of the tone mapping (bg_hdr_probe): the middle of
	the 3D view before and after it, read back, when the reads are ready,
	the checks left; the tone mapping left out for the start where it
	turned the picture black; and, on Direct3D 11, an RGBA16F back buffer
	the device cannot multisample and resolve (bg_d3d11_formats) */
	bgfx_texture_handle_t hdr_probe[2];
	uint16_t hdr_probe_pixels[2][BG_HDR_PROBE_SIZE * BG_HDR_PROBE_SIZE * 4];
	uint32_t hdr_probe_ready;
	BOOL hdr_probe_pending;
	int hdr_probes_black;
	/* (when the next check is due, in seconds: bg_hdr_probe_due) */
	double hdr_probe_next;
	BOOL hdr_probe_done, tone_map_refused, wide_msaa_refused;
	/* the check's steps after a black 3D view (bg_hdr_probe_read): HDR's
	back buffer drawn without multisampling, then HDR off, for the start */
	int hdr_black_step;
	BOOL hdr_msaa_black, hdr_float_black;
	bgfx_texture_handle_t sdr_copy;
	bgfx_frame_buffer_handle_t sdr_copy_framebuffer;
	unsigned long sdr_copy_width, sdr_copy_height;
	/* display.glow's bloom (bg_glow): its programs (bright, down, up,
	combine) and uniform, its copy of the back buffer (of the back buffer's
	format and size) and its levels, made for that size */
	bgfx_program_handle_t glow_programs[4];
	/* Halo 2's own bloom over a Halo 2 level (bg_h2_bloom, h2_bloom.c's
	halo_bloom_pass): its programs (threshold, blur, composite) and
	uniform, its copy of the back buffer and its four targets (480 lines,
	half, and two of a quarter), made for the back buffer's size */
	bgfx_program_handle_t h2_bloom_programs[3];
	/* (LIGHTING "max"'s corners' shade, bg_h2_occlusion) */
	bgfx_program_handle_t h2_occlusion_program;
	bgfx_uniform_handle_t h2_bloom;
	bgfx_texture_handle_t h2_bloom_copy, h2_bloom_textures[4];
	bgfx_frame_buffer_handle_t h2_bloom_framebuffers[4];
	unsigned long h2_bloom_width, h2_bloom_height;
	bgfx_texture_format_t h2_bloom_format;
	BOOL h2_bloom_failed;
	bgfx_uniform_handle_t glow;
	bgfx_texture_handle_t glow_copy;
	bgfx_texture_format_t glow_format;
	bgfx_texture_handle_t glow_levels[BG_GLOW_LEVELS];
	bgfx_frame_buffer_handle_t glow_framebuffers[BG_GLOW_LEVELS];
	unsigned long glow_width, glow_height;
	/* (the handles above are this frame's transient ones, bgfx's to free:
	bg_transient_targets) */
	BOOL glow_transient;
	/* (they could not all be made at glow_width x glow_height: no bloom
	until the back buffer's size or format changes) */
	BOOL glow_failed;
	/* the swap chains the game asked bgfx for (bg_window_update's resets),
	and an HDR10 one given up for this start (bg_swap_chain_check) */
	int swap_chains_asked;
	BOOL hdr10_refused;
	/* display.anti_aliasing's FXAA and SMAA (bg_anti_alias): the passes'
	programs (FXAA, then SMAA's edge detection, blending weights and
	neighborhood blending), FXAA's and SMAA's each tried once
	(bg_anti_alias_prepare); their uniforms; the back buffer's copy and
	SMAA's edges and weights at its size; and SMAA's lookup textures */
	bgfx_program_handle_t anti_alias[4];
	BOOL anti_alias_tried[2], anti_alias_ready[2];
	bgfx_uniform_handle_t anti_alias_metrics, anti_alias_bounds;
	bgfx_texture_handle_t anti_alias_copy, anti_alias_edges, anti_alias_weights;
	bgfx_frame_buffer_handle_t anti_alias_edges_framebuffer, anti_alias_weights_framebuffer;
	unsigned long anti_alias_width, anti_alias_height;
	bgfx_texture_format_t anti_alias_format;
	bgfx_texture_handle_t anti_alias_area, anti_alias_search;
	/* a player's screenshot taken from the back buffer (bg_capture's
	readback), as the HDR10 window cannot be read as 8 bits */
	BOOL capture_for_shot;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (Halo 3's own front end's still of its background level: the same readback, handed to h3_front_scene.inc) */
	BOOL capture_for_menu;
#endif
	/* the quads that are drawn every frame, kept out of the frame's transient
	vertices: when a busy view used those up, the present drew only its
	clear, and the whole window went black (#1047). The present's is the
	picture's letterboxed corners, written again when they change; a
	channel clear's covers its view */
	bgfx_dynamic_vertex_buffer_handle_t present_quad;
	float present_quad_corner[2];
	bgfx_vertex_buffer_handle_t full_quad;
	/* the loading screen's picture (bg_draw_picture), its size */
	bgfx_texture_handle_t picture;
	long picture_width, picture_height;

	/* the visibility tests: the queries of the one running, and each slot's
	latest, its count (in the game's pixels) and its target's pixels per
	game pixel */
	bgfx_occlusion_query_handle_t queries[BG_QUERY_COUNT];
	unsigned long query_next;
	BOOL test_active;
	unsigned long test_first, test_count;
	struct
	{
		/* its tests still waiting for their queries, oldest first */
		struct
		{
			unsigned long first, count, frame;
			float area;
			/* the test's number (D3DDevice_EndVisibilityTest) */
			unsigned long number;
		} pending[BG_TESTS_PENDING];
		unsigned char pending_count;
		UINT known;
		/* the number of the test known is of (0: none yet) */
		unsigned long known_number;
	} tests[VISIBILITY_TEST_SLOTS];

	/* the overlay's (xgpu_bgfx_overlay_draw) */
	bgfx_program_handle_t overlay;
	bgfx_vertex_layout_t overlay_layout;
	bgfx_texture_handle_t overlay_atlas, overlay_icons, overlay_picture, overlay_plasma, overlay_medals;
	bgfx_uniform_handle_t overlay_uniforms[5], overlay_samplers[5];
	BOOL overlay_medals_ready;
	/* (which of ui_overlay.c's atlases it is) */
	int overlay_medals_serial;
	int overlay_picture_serial, overlay_plasma_serial;
	BOOL overlay_failed, overlay_uniforms_made;
	/* the frame it is made again from after it failed (#2028) */
	unsigned long overlay_retry_frame;
	/* the atlas's rows not yet in its texture: ui_overlay.c's dirty rows
	of every frame since the last upload, kept through a frame the overlay
	did not draw (a busy frame left too few vertices), and the whole atlas
	once its texture is new (#825) */
	int overlay_dirty_top, overlay_dirty_bottom;

	/* vertices converted once and kept on the GPU (bg_vertex_cache_get) */
	struct bg_vertex_entry *vertex_buckets[BG_VERTEX_BUCKETS];
	struct bg_vertex_entry *vertex_oldest, *vertex_newest;
	unsigned long vertex_evictions;
	unsigned long vertex_cache_bytes;
	/* the ranges kept on the GPU, the frame's time (stats_seconds) for
	their use, and HALO_BGFX_VERTEX_CACHE=every's (BG_VERTEX_UNUSED_SECONDS) */
	unsigned long vertex_kept, vertex_dynamic;
	double vertex_now;
	BOOL vertex_keep_every;
	/* the ranges made and let go since debug.gpu_stats's last line, and
	since the telemetry's last minute */
	unsigned long stat_vertex_made, stat_vertex_dropped, minute_vertex_made, minute_vertex_dropped;
	/* and the kept ranges converted again in place (BG_VERTEX_DYNAMIC_MAXIMUM) */
	unsigned long stat_vertex_updated, minute_vertex_updated;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* a Halo 3 level's: the cache's room (bg_vertex_cache_budget), the
	bytes it refused for want of room this frame, and the split screen's
	views (bg_view_transient_limit): this frame's transient bytes by view
	(4: outside the views), the view whose share is set, where its share
	starts and ends, the bytes each view's draws asked for this frame and the
	last, the frame's view count; the heaviest frame since debug.gpu_stats's
	last line, by view; draws left out by view, and the vertices drawn from a
	copy another draw streamed this frame */
	unsigned long vertex_budget, vertex_refused;
	unsigned long view_bytes[5], view_share_frame, view_share_start, view_share_end, view_peak[5], view_peak_total;
	unsigned long view_wanted[5], view_wanted_last[5];
	int view_share, view_count;
	unsigned long stat_view_left_out[5], stat_shared_vertices;
#endif
	/* a map's first frame drawn through every shader (render_enumerate.c):
	its draws, those left out for room (bg_enumerate_room), and the
	pipelines bgfx had made when it was done, to count those made in play */
	unsigned long enumerate_drawn, enumerate_skipped, enumerate_repeats;
	unsigned long pipelines_made, pipelines_at_map;
	/* the last frame that made listed pipelines, and whether their views
	are to be reset once a frame has not (bg_pipelines_warmed) */
	unsigned long warm_frame;
	BOOL warm_reset_pending;
	unsigned long stat_cached_vertices, stat_streamed_vertices;
	/* this frame's shader and vertex work (bg_frame_account) */
	struct
	{
		unsigned long translated, loaded, programs;
		double translate_seconds, load_seconds, vertex_seconds;
		uint32_t libraries, pipelines;
		double library_seconds, pipeline_seconds;
		/* Vulkan's pipelines made with the cache folder's data, and written
		to it (bg_callback_cache_read, bg_callback_cache_write) */
		uint32_t pipelines_cached, pipelines_written;
		/* the time in bgfx_frame */
		double frame_seconds;
	} account;

	/* debug.screenshot_every's copy of the back buffer, read back */
	bgfx_texture_handle_t capture;
	unsigned long capture_width, capture_height;
	unsigned char *capture_pixels;
	uint32_t capture_ready;
	BOOL capture_pending;
	char capture_path[512];
#ifdef HALO_CAPTURE
	/* a player's screenshot (capture.c): bgfx's screenshot of the window,
the overlay on the picture, asked for at a present (bg_shot_start), cut to
the picture's part of the window when bgfx hands it over (bg_shot_taken),
and passed on after the frame (bg_present) */
	BOOL shot_pending;
	int shot_frames;
	int shot_crop[4];
	unsigned char *shot_pixels;
	long shot_width, shot_height;
	int shot_bgra;
	/* the clips' frames (capture_clips.c): the back buffer read back whole
	into one of a few buffers, each lent to the encoder once bgfx has
	filled it (bgfx's blit cannot scale; the encoder scales) */
	struct
	{
		bgfx_texture_handle_t texture;
		unsigned long width, height;
		unsigned char *pixels;
		uint32_t ready;
		int state;
		volatile int released;
		double time;
	} clip[3];
#endif

	unsigned long uniform_bytes;
	/* the bytes of uniforms the frame's draws set (bg_uniforms_send) */
	unsigned long uniform_set_bytes;
	/* the transient vertex and index bytes the frame's draws have taken
	(bg_transient_cap) */
	unsigned long transient_bytes;
	unsigned long drawn, skipped, stat_tests, stat_seen, stat_waited;
	/* draws left out because the frame's transient vertices or indices ran
	out and no buffer of their own could be made (bg_draw) */
	unsigned long stat_starved;
	/* draws past the frame's transient vertices or indices, drawn from
	buffers of their own */
	unsigned long stat_overflow;
	/* time in bgfx_frame (waiting for the render thread and the GPU) */
	double stat_frame_wait;
} bg;

static struct bg_shader bg_failed_shader = { .failed = TRUE };

static BOOL bg_active(void)
{
	return bg.ready;
}

static void bg_log_once(const char *what)
{
	static const char *logged[32];
	int index;

	for (index = 0; index < 32 && logged[index]; index++)
	{
		if (logged[index] == what)
			return;
	}
	if (index < 32)
		logged[index] = what;
	platform_log("bgfx: %s (not drawn yet)", what);
}

static Uint64 bg_hash(const void *data, unsigned long size, Uint64 hash)
{
	const unsigned char *bytes = data;

	while (size--)
		hash = (hash ^ *bytes++) * 1099511628211ULL;
	return hash;
}

/* ---------- GLSL for Vulkan

The translators write GLSL for OpenGL: loose uniforms, varyings matched by
name. SPIR-V wants the uniforms in a block and the varyings at locations;
bgfx wants the vertex inputs named as its attributes and the block's members
as vec4s. Each line the translators write declares one thing, so the rewrite
goes line by line. The clip-space fix for OpenGL without glClipControl comes
out: Metal's clip space is Direct3D's, as the Xbox's is, and so is Vulkan's
as bgfx sets its viewport (upside down).

The bindings are each backend's: Metal's are given by SPIRV-Cross (bg_msl),
Vulkan's are bgfx's own (its shader compiler's): the vertex shader's
uniform block at 0, the pixel shader's at 1, and a sampler at its stage
plus 2 as a texture and its stage plus 18 as a sampler, since bgfx's
Vulkan renderer binds them apart.

Two things OpenGL does in fixed function are added: a vertex shader maps
its depth into the viewport's range (glDepthRange's), and a biased pixel
shader moves its depth as glPolygonOffset does (its slope from the depth's
derivatives). Both wrap the shader's own main. */

static void bg_replace_all(struct xgpu_text *text, const char *from, const char *to)
{
	struct xgpu_text out = { 0 };
	const char *cursor = text->buffer, *found;
	unsigned long length = (unsigned long)strlen(from);

	if (!cursor)
		return;
	while ((found = strstr(cursor, from)) != NULL)
	{
		/* (whole identifiers only) */
		char after = found[length];
		char before = found > text->buffer ? found[-1] : ' ';
		BOOL inside = (after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z') ||
			(after >= '0' && after <= '9') || after == '_' ||
			(before >= 'a' && before <= 'z') || (before >= 'A' && before <= 'Z') ||
			(before >= '0' && before <= '9') || before == '_';

		if (inside)
			xgpu_text_append(&out, "%.*s", (int)(found - cursor + length), cursor);
		else
			xgpu_text_append(&out, "%.*s%s", (int)(found - cursor), cursor, to);
		cursor = found + length;
	}
	xgpu_text_append(&out, "%s", cursor);
	free(text->buffer);
	*text = out;
}

/* the vertex constants a shader reads: all of them with relative
addressing, otherwise up to its highest */
static unsigned long bg_constants_used(const char *source)
{
	const char *cursor = source;
	unsigned long highest = 0;

	if (strstr(source, "clamp(a0") || strstr(source, "c[clamp("))
		return XGPU_VERTEX_CONSTANT_COUNT;
	while ((cursor = strstr(cursor, "c[")) != NULL)
	{
		if (cursor == source || !((cursor[-1] >= 'a' && cursor[-1] <= 'z') || cursor[-1] == '_' ||
			(cursor[-1] >= 'A' && cursor[-1] <= 'Z') || (cursor[-1] >= '0' && cursor[-1] <= '9')))
		{
			unsigned long index = (unsigned long)strtoul(cursor + 2, NULL, 10);

			if (cursor[2] >= '0' && cursor[2] <= '9' && index + 1 > highest)
				highest = index + 1;
		}
		cursor += 2;
	}
	return highest ? (highest > XGPU_VERTEX_CONSTANT_COUNT ? XGPU_VERTEX_CONSTANT_COUNT : highest) : 1;
}

/* the stage a sampler named tex<n> is read at: its number - the device's four
stages, and in a build with Halo 3 mode the twelve past them its material
passes' programs name (h3_materials_bgfx.inl). -1: not such a name */
static int bg_stage_of_name(const char *name)
{
	int stage;

	if (strncmp(name, "tex", 3) != 0 || name[3] < '0' || name[3] > '9')
		return -1;
	stage = name[3] - '0';
	if (name[4] >= '0' && name[4] <= '9' && !name[5])
		stage = stage * 10 + name[4] - '0';
	else if (name[4])
		return -1;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	return stage < BG_STAGES ? stage : -1;
#else
	return stage < D3DTSS_MAXSTAGES ? stage : -1;
#endif
}

static char *bg_vulkan_glsl(const char *source, BOOL fragment, int flags, unsigned long *uniform_size)
{
	struct xgpu_text block = { 0 }, defines = { 0 }, body = { 0 }, all = { 0 };
	const char *line = source;
	unsigned long index, size = 0;
	int sampler_next = 0;
	BOOL declared[sizeof(bg_varyings) / sizeof(bg_varyings[0])] = { FALSE };
	/* (OpenGL's uniforms are plain ones, which bgfx finds by name: the block's
	members, each a uniform of its own) */
	const char *member = bg_gl ? "uniform " : "\t";
	char *joined = NULL;

	if (bg_gl)
	{
		xgpu_text_append(&block, "#version 410 core\n");
		/* (and GLSL 4.10 has no line continuations, which SMAA's macros
		have: its lines joined, whichever line ends a checkout gave it) */
		if ((strstr(source, "\\\n") || strstr(source, "\\\r\n")) &&
			(joined = malloc(strlen(source) + 1)) != NULL)
		{
			const char *from;
			char *to = joined;

			for (from = source; *from; from++)
			{
				if (from[0] == '\\' && from[1] == '\n')
					from++;
				else if (from[0] == '\\' && from[1] == '\r' && from[2] == '\n')
					from += 2;
				else
					*to++ = *from;
			}
			*to = 0;
			line = source = joined;
		}
	}
	else
	{
		xgpu_text_append(&block, "#version 450\n");
		xgpu_text_append(&block, "layout(set = 0, binding = %d, std140) uniform Uniforms\n{\n",
			bg_vulkan ? (fragment ? 1 : 0) : 8);
	}
	while (*line)
	{
		const char *end = strchr(line, '\n');
		unsigned long length = end ? (unsigned long)(end - line) : (unsigned long)strlen(line);
		char text[512], type[64], name[64];

		if (length >= sizeof(text))
		{
			xgpu_text_append(&body, "%.*s\n", (int)length, line);
			line += length + (end ? 1 : 0);
			continue;
		}
		memcpy(text, line, length);
		text[length] = 0;
		line += length + (end ? 1 : 0);
		/* (Vulkan keeps the position invariant, as OpenGL does: the game
		draws a surface again in passes that test for the same depth, from
		vertex shaders that would otherwise round it apart) */
		if (strncmp(text, "#version", 8) == 0 || strncmp(text, "precision ", 10) == 0 ||
			(!bg_vulkan && !bg_d3d11 && !bg_gl && strcmp(text, "invariant gl_Position;") == 0) ||
			strcmp(text, "\tgl_Position.y = -gl_Position.y;") == 0 ||
			strcmp(text, "\tgl_Position.z = 2.0 * gl_Position.z - gl_Position.w;") == 0)
			continue;
		if (sscanf(text, "uniform %63s %63[A-Za-z0-9_]", type, name) == 2)
		{
			const char *bracket = strchr(text, '[');
			unsigned long count = bracket ? (unsigned long)atol(bracket + 1) : 1;

			if (strncmp(type, "sampler", 7) == 0)
			{
				/* tex0 to tex3 at their stages (and a Halo 3 material pass's
				tex4 to tex15 at theirs: bg_stage_of_name), the Light effects'
				occlusion volumes at 4 and 5 (in the vertex shader too, which
				declares them first: BG_PLASMA_STAGE), OpenSauce's effects'
				pp_s0 to pp_s15 at their registers (opensauce_postprocess_bgfx.inl);
				others in order */
				int binding = bg_stage_of_name(name) >= 0 ?
					bg_stage_of_name(name) : strncmp(name, "plasma_occ_texture", 18) == 0 && (name[18] == '0' || name[18] == '1') &&
					!name[19] ? BG_PLASMA_STAGE + name[18] - '0' :
					strncmp(name, "os_tex", 6) == 0 && name[6] >= '0' && name[6] <= '3' && !name[7] ?
					BG_OPENSAUCE_STAGE + name[6] - '0' :
					strncmp(name, "pp_s", 4) == 0 && name[4] >= '0' && name[4] <= '9' ? atoi(name + 4) : sampler_next;

				sampler_next = binding + 1;
				if (bg_vulkan)
				{
					/* (sampler2D tex0 as a texture2D and a sampler, and the
					name for the two together) */
					xgpu_text_append(&body,
						"layout(set = 0, binding = %d) uniform texture%s %s_texture;\n"
						"layout(set = 0, binding = %d) uniform sampler %s_sampler;\n"
						"#define %s %s(%s_texture, %s_sampler)\n",
						binding + 2, type + 7, name, binding + 18, name, name, type, name, name);
				}
				else if (bg_gl)
				{
					/* (GLSL 4.10 has no binding: bgfx gives each sampler its
					stage by name) */
					xgpu_text_append(&body, "%s\n", text);
				}
				else
				{
					xgpu_text_append(&body, "layout(set = 0, binding = %d) %s\n", binding, text);
				}
				continue;
			}
			if (!fragment && strcmp(name, "c") == 0)
			{
				count = bg_constants_used(source);
				xgpu_text_append(&block, "%svec4 c[%lu];\n", member, count);
			}
			else if (strcmp(type, "float") == 0 || strcmp(type, "vec2") == 0 || strcmp(type, "vec3") == 0)
			{
				xgpu_text_append(&block, "%svec4 %s_v4;\n", member, name);
				xgpu_text_append(&defines, "#define %s %s_v4.%s\n", name, name,
					type[0] == 'f' ? "x" : type[3] == '2' ? "xy" : "xyz");
			}
			else
			{
				xgpu_text_append(&block, "%s%s\n", member, text + 8);
			}
			size += 16 * count;
			continue;
		}
		if ((strncmp(text, "in ", 3) == 0 || strncmp(text, "out ", 4) == 0) &&
			sscanf(text, "%*s %63s %63[A-Za-z0-9_];", type, name) == 2)
		{
			for (index = 0; index < sizeof(bg_varyings) / sizeof(bg_varyings[0]); index++)
			{
				if (strcmp(name, bg_varyings[index]) == 0)
					break;
			}
			if (index < sizeof(bg_varyings) / sizeof(bg_varyings[0]))
			{
				xgpu_text_append(&body, "layout(location = %lu) %s\n", index, text);
				declared[index] = TRUE;
				continue;
			}
		}
		if (strcmp(text, "void main()") == 0)
		{
			xgpu_text_append(&body, "void bg_main()\n");
			continue;
		}
		xgpu_text_append(&body, "%s\n", text);
	}
	/* (Direct3D 11 joins the stages by register, not by name or location:
	both declare every varying, in order, so that a pixel shader that reads
	a few finds them where the vertex shader wrote them) */
	if (bg_d3d11)
	{
		for (index = 0; index < sizeof(bg_varyings) / sizeof(bg_varyings[0]); index++)
		{
			if (!declared[index])
				xgpu_text_append(&body, "layout(location = %lu) %s %s %s;\n", index, fragment ? "in" : "out",
					bg_varying_types[index], bg_varyings[index]);
		}
		/* (and the pixel shader reads each, so that each stays in its
		signature) */
		if (fragment)
		{
			xgpu_text_append(&body, "float bg_kept;\nfloat bg_read_varyings()\n{\n\tfloat all = 0.0;\n");
			for (index = 0; index < sizeof(bg_varyings) / sizeof(bg_varyings[0]); index++)
				xgpu_text_append(&body, "\tall += %s.x;\n", bg_varyings[index]);
			xgpu_text_append(&body, "\treturn all;\n}\n");
		}
	}
	if (!fragment)
	{
		/* (glDepthRange's: the viewport's MinZ to MaxZ) */
		xgpu_text_append(&block, "%svec4 depth_range;\n", member);
		xgpu_text_append(&body, "void main()\n{\n");
		for (index = 0; bg_d3d11 && index < sizeof(bg_varyings) / sizeof(bg_varyings[0]); index++)
		{
			if (!declared[index])
				xgpu_text_append(&body, "\t%s = %s(0.0);\n", bg_varyings[index], bg_varying_types[index]);
		}
		xgpu_text_append(&body,
			"\tbg_main();\n"
			"\tgl_Position.z = gl_Position.z * depth_range.y + depth_range.x * gl_Position.w;\n"
			"}\n");
	}
	else if (flags & _bg_shader_depth_bias)
	{
		/* (glPolygonOffset's: the slope's factor and a constant in the
		depth buffer's units) */
		xgpu_text_append(&block, "%svec4 depth_bias;\n", member);
		xgpu_text_append(&body,
			"void main()\n"
			"{\n"
			"%s"
			"\tbg_main();\n"
			"\tfloat slope = max(abs(dFdx(gl_FragCoord.z)), abs(dFdy(gl_FragCoord.z)));\n"
			"\tgl_FragDepth = clamp(gl_FragCoord.z + depth_bias.x * slope + depth_bias.y, 0.0, 1.0);\n"
			"}\n", bg_d3d11 ? "\tbg_kept = bg_read_varyings();\n" : "");
	}
	else
	{
		xgpu_text_append(&body, "void main()\n{\n%s\tbg_main();\n}\n",
			bg_d3d11 && fragment ? "\tbg_kept = bg_read_varyings();\n" : "");
	}
	size += 16;
	/* (a block may not be empty) */
	if (fragment && !(flags & _bg_shader_depth_bias) && size == 16 && !bg_gl)
		xgpu_text_append(&block, "\tvec4 unused_v4;\n");
	xgpu_text_append(&all, "%s%s%s%s", block.buffer, bg_gl ? "" : "};\n", defines.buffer ? defines.buffer : "",
		body.buffer ? body.buffer : "");
	free(block.buffer);
	free(defines.buffer);
	free(body.buffer);
	free(joined);
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		char from[16];

		snprintf(from, sizeof(from), "v%lu_in", index);
		bg_replace_all(&all, from, bg_attribute_names[index]);
	}
	if (uniform_size)
		*uniform_size = size;
	return all.buffer;
}

/* ---------- shader compilation: GLSL, SPIR-V, Metal's language, bgfx's container */

/* SPIR-V for Vulkan's GLSL (malloc'd words), or NULL with why (malloc'd):
glslang, as bgfx's shader compiler has it, with the varyings and outputs
given no location placed by it */
static unsigned int *bg_spirv(const char *source, BOOL fragment, unsigned long *count, char **error)
{
	glslang_input_t input;
	glslang_shader_t *shader;
	glslang_program_t *program = NULL;
	glslang_stage_t stage = fragment ? GLSLANG_STAGE_FRAGMENT : GLSLANG_STAGE_VERTEX;
	int messages = GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT;
	unsigned int *words = NULL;

	memset(&input, 0, sizeof(input));
	input.language = GLSLANG_SOURCE_GLSL;
	input.stage = stage;
	input.client = GLSLANG_CLIENT_VULKAN;
	input.client_version = GLSLANG_TARGET_VULKAN_1_0;
	input.target_language = GLSLANG_TARGET_SPV;
	input.target_language_version = GLSLANG_TARGET_SPV_1_0;
	input.code = source;
	input.default_version = 450;
	input.default_profile = GLSLANG_NO_PROFILE;
	input.messages = (glslang_messages_t)messages;
	input.resource = glslang_default_resource();
	if ((shader = glslang_shader_create(&input)) == NULL)
	{
		*error = strdup("glslang");
		return NULL;
	}
	glslang_shader_set_options(shader, GLSLANG_SHADER_AUTO_MAP_LOCATIONS);
	if (!glslang_shader_preprocess(shader, &input) || !glslang_shader_parse(shader, &input))
	{
		*error = strdup(glslang_shader_get_info_log(shader));
		goto done;
	}
	program = glslang_program_create();
	glslang_program_add_shader(program, shader);
	if (!glslang_program_link(program, messages) || !glslang_program_map_io(program))
	{
		*error = strdup(glslang_program_get_info_log(program));
		goto done;
	}
	glslang_program_SPIRV_generate(program, stage);
	*count = (unsigned long)glslang_program_SPIRV_get_size(program);
	if (*count && (words = malloc(*count * sizeof(*words))) != NULL)
		glslang_program_SPIRV_get(program, words);
	else
		*error = strdup("glslang made no SPIR-V");
done:
	if (program)
		glslang_program_delete(program);
	glslang_shader_delete(shader);
	return words;
}

#ifdef __APPLE__
/* Metal's shading language for the SPIR-V: the uniform block is bgfx's
_mtl_u in buffer 0, each sampler at its binding, the entry point bgfx's */
static char *bg_msl(const unsigned int *words, unsigned long word_count, BOOL fragment, char **error)
{
	spvc_context context = NULL;
	spvc_parsed_ir ir;
	spvc_compiler compiler;
	spvc_compiler_options options;
	spvc_resources resources;
	const spvc_reflected_resource *list;
	size_t count, index;
	const char *source = NULL;
	char *copy = NULL;
	SpvExecutionModel model = fragment ? SpvExecutionModelFragment : SpvExecutionModelVertex;

	*error = NULL;
	if (spvc_context_create(&context) != SPVC_SUCCESS)
		return NULL;
	if (spvc_context_parse_spirv(context, (const SpvId *)words, word_count, &ir) != SPVC_SUCCESS ||
		spvc_context_create_compiler(context, SPVC_BACKEND_MSL, ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &compiler) !=
			SPVC_SUCCESS)
		goto done;
	spvc_compiler_create_compiler_options(compiler, &options);
	/* (2.2: Halo 2's sea pass reads its mip level, textureQueryLod, which
	SPIRV-Cross writes for Metal 2.2 and up only; below it the compile
	stops the game. Every Mac the game runs on has 2.2, macOS 10.15 on) */
	spvc_compiler_options_set_uint(options, SPVC_COMPILER_OPTION_MSL_VERSION, SPVC_MAKE_MSL_VERSION(2, 2, 0));
	spvc_compiler_options_set_uint(options, SPVC_COMPILER_OPTION_MSL_PLATFORM, SPVC_MSL_PLATFORM_MACOS);
	spvc_compiler_install_compiler_options(compiler, options);
	spvc_compiler_rename_entry_point(compiler, "main", "xlatMtlMain", model);
	spvc_compiler_create_shader_resources(compiler, &resources);
	spvc_resources_get_resource_list_for_type(resources, SPVC_RESOURCE_TYPE_UNIFORM_BUFFER, &list, &count);
	for (index = 0; index < count; index++)
	{
		spvc_msl_resource_binding binding;

		spvc_compiler_set_name(compiler, list[index].id, "_mtl_u");
		spvc_msl_resource_binding_init(&binding);
		binding.stage = model;
		binding.desc_set = spvc_compiler_get_decoration(compiler, list[index].id, SpvDecorationDescriptorSet);
		binding.binding = spvc_compiler_get_decoration(compiler, list[index].id, SpvDecorationBinding);
		binding.msl_buffer = 0;
		spvc_compiler_msl_add_resource_binding(compiler, &binding);
	}
	spvc_resources_get_resource_list_for_type(resources, SPVC_RESOURCE_TYPE_SAMPLED_IMAGE, &list, &count);
	for (index = 0; index < count; index++)
	{
		spvc_msl_resource_binding binding;
		unsigned stage = spvc_compiler_get_decoration(compiler, list[index].id, SpvDecorationBinding);

		spvc_msl_resource_binding_init(&binding);
		binding.stage = model;
		binding.desc_set = 0;
		binding.binding = stage;
		binding.msl_texture = stage;
		binding.msl_sampler = stage;
		spvc_compiler_msl_add_resource_binding(compiler, &binding);
	}
	if (spvc_compiler_compile(compiler, &source) == SPVC_SUCCESS && source)
		copy = strdup(source);
done:
	/* (the context's error, copied: it goes with the context) */
	if (!copy)
	{
		const char *why = spvc_context_get_last_error_string(context);

		platform_log("bgfx: SPIRV-Cross: %s", why);
		*error = strdup(why && *why ? why : "SPIRV-Cross");
	}
	spvc_context_destroy(context);
	return copy;
}
#endif

#ifdef _WIN32
/* Direct3D 11's semantics for the inputs, by location: bgfx's input layout
names bgfx's attributes so (renderer_d3d11.cpp's s_attrib), in the order
bg_attribute_ids gives them */
static const struct
{
	const char *name;
	unsigned index;
} bg_hlsl_semantics[XGPU_VERTEX_ATTRIBUTE_COUNT] =
{
	{ "POSITION", 0 }, { "NORMAL", 0 }, { "TANGENT", 0 }, { "BITANGENT", 0 }, { "COLOR", 0 }, { "COLOR", 1 },
	{ "COLOR", 2 }, { "COLOR", 3 }, { "BLENDINDICES", 0 }, { "BLENDWEIGHT", 0 }, { "TEXCOORD", 0 },
	{ "TEXCOORD", 1 }, { "TEXCOORD", 2 }, { "TEXCOORD", 3 }, { "TEXCOORD", 4 }, { "TEXCOORD", 5 },
};

/* HLSL (shader model 5.0) for the SPIR-V of Metal's GLSL: the uniform block
is the stage's constant buffer 0, where bgfx puts its uniforms, at the
block's std140 offsets; each sampler a texture and a sampler state at its
stage (t and s); the inputs at bgfx's semantics */
static char *bg_hlsl(const unsigned int *words, unsigned long word_count, BOOL fragment, char **error)
{
	spvc_context context = NULL;
	spvc_parsed_ir ir;
	spvc_compiler compiler;
	spvc_compiler_options options;
	spvc_resources resources;
	const spvc_reflected_resource *list;
	size_t count, index;
	const char *source = NULL;
	char *copy = NULL;

	*error = NULL;
	if (spvc_context_create(&context) != SPVC_SUCCESS)
		return NULL;
	if (spvc_context_parse_spirv(context, (const SpvId *)words, word_count, &ir) != SPVC_SUCCESS ||
		spvc_context_create_compiler(context, SPVC_BACKEND_HLSL, ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &compiler) !=
			SPVC_SUCCESS)
		goto done;
	spvc_compiler_create_compiler_options(compiler, &options);
	spvc_compiler_options_set_uint(options, SPVC_COMPILER_OPTION_HLSL_SHADER_MODEL, 50);
	/* (Direct3D has no point size: the vertex shaders' gl_PointSize is
	left out, as Direct3D 11 draws points one pixel wide) */
	spvc_compiler_options_set_bool(options, SPVC_COMPILER_OPTION_HLSL_POINT_SIZE_COMPAT, SPVC_TRUE);
	spvc_compiler_options_set_bool(options, SPVC_COMPILER_OPTION_HLSL_POINT_COORD_COMPAT, SPVC_TRUE);
	spvc_compiler_install_compiler_options(compiler, options);
	spvc_compiler_create_shader_resources(compiler, &resources);
	spvc_resources_get_resource_list_for_type(resources, SPVC_RESOURCE_TYPE_UNIFORM_BUFFER, &list, &count);
	for (index = 0; index < count; index++)
	{
		spvc_compiler_set_decoration(compiler, list[index].id, SpvDecorationDescriptorSet, 0);
		spvc_compiler_set_decoration(compiler, list[index].id, SpvDecorationBinding, 0);
	}
	if (!fragment)
	{
		for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		{
			spvc_hlsl_vertex_attribute_remap remap;
			char semantic[24];

			snprintf(semantic, sizeof(semantic), "%s%u", bg_hlsl_semantics[index].name,
				bg_hlsl_semantics[index].index);
			remap.location = (unsigned)index;
			remap.semantic = semantic;
			spvc_compiler_hlsl_add_vertex_attribute_remap(compiler, &remap, 1);
		}
	}
	if (spvc_compiler_compile(compiler, &source) == SPVC_SUCCESS && source)
		copy = strdup(source);
done:
	/* (the context's error, copied: it goes with the context) */
	if (!copy)
	{
		const char *why = spvc_context_get_last_error_string(context);

		platform_log("bgfx: SPIRV-Cross (HLSL): %s", why);
		*error = strdup(why && *why ? why : "SPIRV-Cross");
	}
	spvc_context_destroy(context);
	return copy;
}

/* d3dcompiler_47.dll's D3DCompile and its blobs (ID3DBlob), declared here
so that the Xbox's Direct3D 8 headers this file has need no Windows ones */
struct bg_blob;
struct bg_blob_table
{
	long (__stdcall *query_interface)(struct bg_blob *self, const void *id, void **out);
	unsigned long (__stdcall *add_reference)(struct bg_blob *self);
	unsigned long (__stdcall *release)(struct bg_blob *self);
	void *(__stdcall *buffer)(struct bg_blob *self);
	size_t (__stdcall *buffer_size)(struct bg_blob *self);
};
struct bg_blob
{
	const struct bg_blob_table *table;
};
typedef long (__stdcall *bg_d3d_compile)(const void *source, size_t size, const char *name, const void *defines,
	void *include, const char *entry, const char *target, unsigned flags, unsigned effect_flags,
	struct bg_blob **code, struct bg_blob **errors);
/* D3DCOMPILE_OPTIMIZATION_LEVEL3 */
#define BG_D3DCOMPILE_FLAGS (1u << 15)

static bg_d3d_compile bg_d3d_compiler;
/* the compiler's file and version ("10.0.22621.1 native", or Wine's), part
of the shader cache's key with BG_D3DCOMPILE_FLAGS */
static char bg_d3d_compiler_identity[96] = "none";

/* win32_posix.c's: a DLL from System32 only; a loaded module's file version
and whether it is Wine's, as text */
void *win32_system_library(const char *name);
void win32_library_identity(void *module, char *text, unsigned long size);

/* whether Direct3D's shader compiler is there (bg_initialize, before bgfx
starts on Direct3D 11) */
static BOOL bg_dxbc_available(void)
{
	SDL_SharedObject *library;

	if (bg_d3d_compiler)
		return TRUE;
	/* (System32's only: never one in the game's folder or the working
	directory) */
	library = (SDL_SharedObject *)win32_system_library("d3dcompiler_47.dll");
	if (library)
	{
		bg_d3d_compiler = (bg_d3d_compile)SDL_LoadFunction(library, "D3DCompile");
		win32_library_identity(library, bg_d3d_compiler_identity, sizeof(bg_d3d_compiler_identity));
		platform_log("bgfx: d3dcompiler_47.dll %s", bg_d3d_compiler_identity);
	}
	if (!bg_d3d_compiler)
		platform_log("bgfx: Direct3D %s needs d3dcompiler_47.dll, which is missing", bg_d3d12 ? "12" : "11");
	return bg_d3d_compiler != NULL;
}

/* the vendor of the GPU Direct3D starts on, the first adapter DXGI lists
that is not Windows' software one (bgfx's pick when no vendor is asked
for), or 0. DXGI's factory and adapter, declared here as the blobs are: the
table's places are IDXGIFactory's EnumAdapters and IDXGIAdapter's GetDesc,
whose DXGI_ADAPTER_DESC has the vendor after 128 wide characters */
struct bg_dxgi_object;
struct bg_dxgi_table
{
	long (__stdcall *query_interface)(struct bg_dxgi_object *self, const void *id, void **out);
	unsigned long (__stdcall *add_reference)(struct bg_dxgi_object *self);
	unsigned long (__stdcall *release)(struct bg_dxgi_object *self);
	void *object_calls[4];
	/* (the factory's EnumAdapters, or the adapter's EnumOutputs) */
	long (__stdcall *enumerate)(struct bg_dxgi_object *self, unsigned index, struct bg_dxgi_object **out);
	/* (the adapter's GetDesc) */
	long (__stdcall *describe)(struct bg_dxgi_object *self, void *description);
};
struct bg_dxgi_object
{
	const struct bg_dxgi_table *table;
};

static unsigned bg_dxgi_vendor(void)
{
	static int known;
	static unsigned found;

	/* IDXGIFactory1's ID */
	static const unsigned char factory_id[16] = { 0x78, 0xae, 0x0a, 0x77, 0x6f, 0xf2, 0xba, 0x4d, 0xa8, 0x29, 0x25,
		0x3c, 0x83, 0xd1, 0xb3, 0x87 };
	long (__stdcall *create_factory)(const void *id, void **out);
	struct bg_dxgi_object *factory = NULL, *adapter;
	void *library = win32_system_library("dxgi.dll");
	unsigned index, vendor = 0;

	/* (once: the RENDERER row asks too) */
	if (known)
		return found;
	known = 1;
	if (!library)
		return 0;
	create_factory = (long (__stdcall *)(const void *, void **))SDL_LoadFunction((SDL_SharedObject *)library,
		"CreateDXGIFactory1");
	if (!create_factory || create_factory(factory_id, (void **)&factory) < 0 || !factory)
		return 0;
	for (index = 0; !vendor && factory->table->enumerate(factory, index, &adapter) >= 0; index++)
	{
		/* (DXGI_ADAPTER_DESC: its 128 characters, then the vendor) */
		unsigned char description[512];

		if (adapter->table->describe(adapter, description) >= 0)
		{
			unsigned id;

			memcpy(&id, description + 256, sizeof(id));
			if (id != 0x1414)
				vendor = id;
		}
		adapter->table->release(adapter);
	}
	factory->table->release(factory);
	found = vendor;
	return vendor;
}

/* config_renderer_nvidia's (sdl_platform.c sets it) */
int bg_windows_nvidia(void)
{
	return bg_dxgi_vendor() == 0x10de;
}

/* the DXBC for the HLSL (malloc'd, *size its bytes), or NULL with why */
static unsigned int *bg_dxbc(const char *hlsl, BOOL fragment, unsigned long *size, char **error)
{
	struct bg_blob *code = NULL, *errors = NULL;
	unsigned int *words = NULL;
	long result;

	*size = 0;
	result = bg_d3d_compiler(hlsl, strlen(hlsl), fragment ? "pixel" : "vertex", NULL, NULL, "main",
		fragment ? "ps_5_0" : "vs_5_0", BG_D3DCOMPILE_FLAGS, 0, &code, &errors);
	if (result >= 0 && code)
	{
		size_t length = code->table->buffer_size(code);

		if ((words = malloc(length + 4)) != NULL)
		{
			memcpy(words, code->table->buffer(code), length);
			*size = (unsigned long)length;
		}
	}
	else
	{
		*error = strdup(errors ? (const char *)errors->table->buffer(errors) : "D3DCompile failed");
	}
	if (code)
		code->table->release(code);
	if (errors)
		errors->table->release(errors);
	return words;
}
#endif

/* bgfx's attributes' numbers in its shader container, in its attributes'
order (bgfx's vertexlayout.cpp, which says they never change) */
/* the shader binary format bgfx reads (its shaderc's BGFX_SHADER_BIN_VERSION:
after the hashes, the raw bindings; a uniform's count in two bytes) */
#define BG_SHADER_BINARY_VERSION 14

static const Uint16 bg_attribute_ids[XGPU_VERTEX_ATTRIBUTE_COUNT] =
{
	0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0018, 0x0019,
	0x000e, 0x000f, 0x0010, 0x0011, 0x0012, 0x0013, 0x0014, 0x0015,
};

static void bg_put(unsigned char **bytes, unsigned long *size, unsigned long *capacity, const void *data,
	unsigned long length)
{
	if (*size + length > *capacity)
	{
		unsigned char *grown;

		*capacity = (*size + length) * 2 + 256;
		if ((grown = realloc(*bytes, *capacity)) == NULL)
		{
			free(*bytes);
			*bytes = NULL;
		}
		else
		{
			*bytes = grown;
		}
	}
	if (*bytes)
		memcpy(*bytes + *size, data, length);
	*size += length;
}

/* bgfx's shader container for Vulkan (malloc'd, *size its bytes): the
uniforms' table, the SPIR-V, the vertex inputs and the uniform block's
size. bgfx's Vulkan renderer does not reflect the SPIR-V, so the table is
read off the rewritten GLSL (bg_vulkan_glsl): the block's members, each a
vec4 or an array of them, at their std140 offsets, and the samplers with
their stages and kinds; the inputs are at the locations of bgfx's attributes
(bg_attribute_names), which the list follows. Both hashes are 0 so that any
vertex shader goes with any pixel shader. */
static char *bg_vulkan_container(const void *code, unsigned long code_size, const char *source,
	BOOL fragment, unsigned long *size)
{
	unsigned char *bytes = NULL;
	unsigned long capacity = 0, offset = 0, block = 0, count_at;
	const char *line, *end;
	Uint16 count = 0, highest = 0, index;
	Uint32 value;
	BOOL inside = FALSE, used[XGPU_VERTEX_ATTRIBUTE_COUNT] = { FALSE };
	unsigned char byte;

	*size = 0;
	byte = fragment ? 'F' : 'V';
	bg_put(&bytes, &offset, &capacity, &byte, 1);
	bg_put(&bytes, &offset, &capacity, "SH", 2);
	byte = BG_SHADER_BINARY_VERSION;
	bg_put(&bytes, &offset, &capacity, &byte, 1);
	value = 0;
	bg_put(&bytes, &offset, &capacity, &value, 4); /* hash in */
	bg_put(&bytes, &offset, &capacity, &value, 4); /* hash out */
	bg_put(&bytes, &offset, &capacity, &value, 4); /* raw texture bindings */
	bg_put(&bytes, &offset, &capacity, &value, 4); /* raw storage bindings */
	count_at = offset;
	bg_put(&bytes, &offset, &capacity, &count, 2);
	for (line = source; line && *line; line = end ? end + 1 : NULL)
	{
		char name[64], type[32];
		unsigned long elements = 1;
		int location, binding;

		end = strchr(line, '\n');
		if (strncmp(line, "layout(set = 0, binding = ", 26) == 0 && strstr(line, "uniform Uniforms") &&
			(!end || strstr(line, "uniform Uniforms") < end))
		{
			inside = TRUE;
			continue;
		}
		if (inside && line[0] == '{')
			continue;
		if (inside && line[0] == '}')
		{
			inside = FALSE;
			continue;
		}
		if (inside)
		{
			const char *bracket;
			unsigned char entry[9];

			if (sscanf(line, "\tvec4 %63[A-Za-z0-9_]", name) != 1)
			{
				free(bytes);
				return NULL;
			}
			bracket = strchr(line, '[');
			if (bracket && (!end || bracket < end))
				elements = strtoul(bracket + 1, NULL, 10);
			/* (the block's filler, not a uniform of bgfx's) */
			if (strcmp(name, "unused_v4") != 0)
			{
				byte = (unsigned char)strlen(name);
				bg_put(&bytes, &offset, &capacity, &byte, 1);
				bg_put(&bytes, &offset, &capacity, name, byte);
				/* vec4, the array's length, its offset, its registers, no
				texture's component, kind or format */
				entry[0] = (unsigned char)BGFX_UNIFORM_TYPE_VEC4;
				value = (Uint32)elements;
				memcpy(entry + 1, &value, 2);
				value = (Uint32)block;
				memcpy(entry + 3, &value, 2);
				value = (Uint32)elements;
				memcpy(entry + 5, &value, 2);
				entry[7] = entry[8] = 0;
				bg_put(&bytes, &offset, &capacity, entry, 9);
				value = 0;
				bg_put(&bytes, &offset, &capacity, &value, 2);
				count++;
			}
			block += 16 * elements;
			continue;
		}
		/* (Vulkan's textures, or Direct3D 11's samplers, which are Metal's
		GLSL: sampler2D NAME at its stage) */
		if (sscanf(line, bg_vulkan ? "layout(set = 0, binding = %d) uniform texture%31s %63[A-Za-z0-9_]" :
			"layout(set = 0, binding = %d) uniform sampler%31s %63[A-Za-z0-9_]", &binding, type, name) == 3)
		{
			unsigned char entry[9];
			size_t length = strlen(name);

			/* (NAME_texture: the sampler's uniform is NAME) */
			if (length > 8 && strcmp(name + length - 8, "_texture") == 0)
				name[length - 8] = 0;
			byte = (unsigned char)strlen(name);
			bg_put(&bytes, &offset, &capacity, &byte, 1);
			bg_put(&bytes, &offset, &capacity, name, byte);
			/* a sampler (kUniformSamplerBit), at its texture's binding, of
			its kind (bgfx's shader.cpp TextureDimension ids) */
			entry[0] = (unsigned char)(BGFX_UNIFORM_TYPE_SAMPLER | 0x20 | (fragment ? 0x10 : 0));
			value = 1;
			memcpy(entry + 1, &value, 2);
			value = (Uint32)binding;
			memcpy(entry + 3, &value, 2);
			entry[5] = entry[6] = 0;
			entry[7] = 0;
			entry[8] = strcmp(type, "Cube") == 0 ? 0x04 : strcmp(type, "3D") == 0 ? 0x06 :
				strcmp(type, "2DArray") == 0 ? 0x03 : 0x02;
			bg_put(&bytes, &offset, &capacity, entry, 9);
			value = 0;
			bg_put(&bytes, &offset, &capacity, &value, 2);
			count++;
			continue;
		}
		if (!fragment && sscanf(line, "layout(location = %d) in ", &location) == 1 && location >= 0 &&
			location < XGPU_VERTEX_ATTRIBUTE_COUNT)
		{
			used[location] = TRUE;
			if (location + 1 > highest)
				highest = (Uint16)(location + 1);
		}
	}
	if (bytes)
		memcpy(bytes + count_at, &count, 2);
	value = (Uint32)code_size;
	bg_put(&bytes, &offset, &capacity, &value, 4);
	bg_put(&bytes, &offset, &capacity, code, value);
	byte = 0;
	bg_put(&bytes, &offset, &capacity, &byte, 1);
	/* (the inputs by location: a location not read has no attribute, 0xfffe.
	Not 0xffff, which bgfx's Vulkan renderer reads as instance data and
	gives a fallback input at a location another attribute has, which the
	spec forbids and AMD's drivers may refuse: tools/bgfx-patches/0005) */
	byte = (unsigned char)highest;
	bg_put(&bytes, &offset, &capacity, &byte, 1);
	for (index = 0; index < highest; index++)
	{
		Uint16 id = used[index] ? bg_attribute_ids[index] : 0xfffe;

		bg_put(&bytes, &offset, &capacity, &id, 2);
	}
	value = (Uint32)block;
	bg_put(&bytes, &offset, &capacity, &value, 2);
	*size = offset;
	return (char *)bytes;
}

/* bgfx's shader container for Metal source or OpenGL's GLSL: its uniforms
are found by reflection (OpenGL's by name), so the table is empty, and both
hashes are 0 so that any vertex shader goes with any pixel shader */
static bgfx_shader_handle_t bg_container(const char *msl, BOOL fragment)
{
	unsigned long length = (unsigned long)strlen(msl);
	unsigned char *bytes = malloc(length + 40);
	unsigned long offset = 0;
	Uint32 value;
	Uint16 count = 0;
	bgfx_shader_handle_t handle;

	bytes[offset++] = fragment ? 'F' : 'V';
	bytes[offset++] = 'S';
	bytes[offset++] = 'H';
	bytes[offset++] = BG_SHADER_BINARY_VERSION;
	value = 0;
	memcpy(bytes + offset, &value, 4), offset += 4; /* hash in */
	memcpy(bytes + offset, &value, 4), offset += 4; /* hash out */
	memcpy(bytes + offset, &value, 4), offset += 4; /* raw texture bindings */
	memcpy(bytes + offset, &value, 4), offset += 4; /* raw storage bindings */
	memcpy(bytes + offset, &count, 2), offset += 2;
	value = (Uint32)length;
	memcpy(bytes + offset, &value, 4), offset += 4;
	memcpy(bytes + offset, msl, length + 1), offset += length + 1;
	handle = bgfx_create_shader(bgfx_copy(bytes, (uint32_t)offset));
	free(bytes);
	return handle;
}

/* ---------- the shader cache and the compiler threads

A draw's shaders are made from the translators' GLSL: SPIR-V (glslang),
then Metal's language (SPIRV-Cross) or Vulkan's container, a few
milliseconds each. That is done
on compiler threads, never in a frame: a draw whose shaders are not made
yet is left out until they are (a frame or two, the first time a shader is
seen). On Metal they also compile the Metal source, as bgfx would in the
frame that makes the shader (a frame of tens of milliseconds a shader, each
time a new build sees it: Metal keeps its compiles for each build), so a
shader read from the cache folder goes to them too, and bgfx's compile
then finds Metal's. What they make is kept in the cache folder (paths.cache, safe to
delete: bgfx/<backend>/<hash>.shader, by a hash of the shader's GLSL, the
backend and the compilers' versions; an entry that does not match is
ignored and made again), and each map's programs are listed there
(map-<name>.programs) so that the next time the map loads they are all made
during its loading screen (bg_warm). Vulkan's pipelines are kept there
too (<hash>.pipeline: bg_callback_cache_write). The shaders and the
pipelines each have a size of their own (BG_SHADER_CACHE_MAXIMUM,
BG_PIPELINE_CACHE_MAXIMUM): past it the least recently used are removed at
start-up (bg_cache_trim). */

/* (a new number when what is cached changes: the Metal source's or the
Vulkan container's layout, the entries' format) */
#define BG_SHADER_CACHE_FORMAT 3
#define BG_SHADER_CACHE_MAGIC "HXBS"
#define BG_SHADER_CACHE_MAXIMUM (64UL << 20)
#define BG_SHADER_CACHE_TRIMMED (48UL << 20)
/* and the pipelines', a budget of their own: a pipeline's driver data is
often bigger than its shaders, and a level has hundreds */
#define BG_PIPELINE_CACHE_MAXIMUM (256UL << 20)
#define BG_PIPELINE_CACHE_TRIMMED (192UL << 20)
#define BG_COMPILER_THREADS 2
/* on Metal, where the threads also compile each shader's Metal source (tens
of milliseconds the first time a build sees it): up to this many, half the
processor's cores */
#define BG_METAL_COMPILER_THREADS 6
/* the most of a map's programs made in one frame of its loading screen */
#define BG_WARM_PER_FRAME 48

struct bg_shader_job
{
	struct bg_shader_job *next;
	struct bg_shader *shader;
	/* the shader's Vulkan GLSL, to compile; or NULL and its code, read from
	the cache folder, for Metal to compile (bg_metal_prepares) */
	char *source;
	char *code;
	unsigned long code_size;
	char what[32];
	/* the compile's time on its thread (debug.bgfx_telemetry) */
	double seconds;
	/* (under bg_jobs.lock) still on the queue, not taken by a thread; and
	moved up for a draw (bg_shader_hurry) */
	BOOL queued, hurried;
};

struct bg_pair
{
	struct bg_pair *next;
	Uint64 vertex, fragment;
};

static struct
{
	pthread_mutex_t lock;
	pthread_cond_t wake, finished;
	struct bg_shader_job *first, *last;
	/* the last of the jobs a draw waits for, which go ahead of the rest
	(bg_shader_hurry); NULL when none are left on the queue */
	struct bg_shader_job *hurried_last;
	BOOL started;
	/* the cache's folder and the versions its entries are made with */
	char folder[1024];
	Uint64 versions;
	/* the current map's programs, as listed (bg_pair_record), and the map
	whose loading screen makes them (bg_warm) */
	char map[64];
	struct bg_pair *pairs[BG_SHADER_BUCKETS];
	FILE *pairs_file;
	char warm_map[64];
	BOOL warm_pending;
	Uint64 *warm_list;
	unsigned long warm_count, warm_next;
	/* the listed programs whose shaders are still being made, in pairs */
	struct bg_shader **warm_waiting;
	unsigned long warm_waiting_count, warm_waiting_capacity;
	/* on macOS, bgfx's Metal device: the threads compile each shader's Metal
	source on it (macos_metal_library_prepare) */
	void *metal_device;
} bg_jobs = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER };

static void bg_cache_entry_path(char *path, size_t size, Uint64 hash)
{
	snprintf(path, size, "%s/%016llx.shader", bg_jobs.folder, (unsigned long long)hash);
}

/* a cache entry: the magic, the format, the versions, the shader's hash,
its uniform block's bytes, the code's length and hash, the code (Metal
source, or Vulkan's shader container) */
struct bg_cache_header
{
	char magic[4];
	Uint32 format;
	Uint64 versions, hash;
	Uint32 uniform_size, length;
	Uint64 check;
};

/* a cache entry just read: its time made now, so the trim keeps what runs
read (bg_cache_trim: the least recently used go first) */
static void bg_cache_touch(const char *path)
{
#ifdef _WIN32
	_utime(path, NULL);
#else
	utime(path, NULL);
#endif
}

/* the cached code of a shader (malloc'd, *size its bytes, followed by a
0), or NULL */
static char *bg_cache_read(Uint64 hash, unsigned long *uniform_size, unsigned long *size)
{
	char path[1100];
	struct bg_cache_header header;
	char *msl = NULL;
	FILE *file;

	if (!*bg_jobs.folder)
		return NULL;
	bg_cache_entry_path(path, sizeof(path), hash);
	file = fopen(path, "rb");
	if (!file)
		return NULL;
	if (fread(&header, sizeof(header), 1, file) == 1 && !memcmp(header.magic, BG_SHADER_CACHE_MAGIC, 4) &&
		header.format == BG_SHADER_CACHE_FORMAT && header.versions == bg_jobs.versions && header.hash == hash &&
		header.length < (16U << 20) && (msl = malloc(header.length + 1)) != NULL)
	{
		if (fread(msl, 1, header.length, file) != header.length ||
			bg_hash(msl, header.length, 14695981039346656037ULL) != header.check)
		{
			free(msl);
			msl = NULL;
		}
		else
		{
			msl[header.length] = 0;
			*size = header.length;
			if (uniform_size)
				*uniform_size = header.uniform_size;
		}
	}
	fclose(file);
	if (msl)
		bg_cache_touch(path);
	return msl;
}

static void bg_cache_write(Uint64 hash, unsigned long uniform_size, const char *msl, unsigned long size)
{
	char path[1100], temporary[1120];
	struct bg_cache_header header;
	FILE *file;

	if (!*bg_jobs.folder)
		return;
	bg_cache_entry_path(path, sizeof(path), hash);
	snprintf(temporary, sizeof(temporary), "%s.%lu.tmp", path, (unsigned long)(uintptr_t)pthread_self() & 0xffff);
	memcpy(header.magic, BG_SHADER_CACHE_MAGIC, 4);
	header.format = BG_SHADER_CACHE_FORMAT;
	header.versions = bg_jobs.versions;
	header.hash = hash;
	header.uniform_size = (Uint32)uniform_size;
	header.length = (Uint32)size;
	header.check = bg_hash(msl, header.length, 14695981039346656037ULL);
	file = fopen(temporary, "wb");
	if (!file)
		return;
	{
		BOOL written = fwrite(&header, sizeof(header), 1, file) == 1 &&
			fwrite(msl, 1, header.length, file) == header.length;

		/* (closed first, written or not: an open file can't be removed on
		Windows. SDL_RenamePath: Windows' rename does not replace a file
		that is there, and a failed one would leave the temporary file) */
		if (!(fclose(file) == 0 && written && SDL_RenamePath(temporary, path)))
			remove(temporary);
	}
}

#if BG_HAS_GL
/* whether OpenGL's GLSL compiles, as glslang reads it, or why not
(malloc'd): bgfx's OpenGL renderer stops the game on a shader the driver
does not compile, so one glslang refuses is never handed to it */
static BOOL bg_gl_check(const char *source, BOOL fragment, char **error)
{
	glslang_input_t input;
	glslang_shader_t *shader;
	BOOL compiled;

	memset(&input, 0, sizeof(input));
	input.language = GLSLANG_SOURCE_GLSL;
	input.stage = fragment ? GLSLANG_STAGE_FRAGMENT : GLSLANG_STAGE_VERTEX;
	input.client = GLSLANG_CLIENT_NONE;
	input.target_language = GLSLANG_TARGET_NONE;
	input.code = source;
	input.default_version = 410;
	input.default_profile = GLSLANG_CORE_PROFILE;
	input.messages = GLSLANG_MSG_DEFAULT_BIT;
	input.resource = glslang_default_resource();
	if ((shader = glslang_shader_create(&input)) == NULL)
	{
		*error = strdup("glslang");
		return FALSE;
	}
	compiled = glslang_shader_preprocess(shader, &input) && glslang_shader_parse(shader, &input);
	if (!compiled)
		*error = strdup(glslang_shader_get_info_log(shader));
	glslang_shader_delete(shader);
	return compiled;
}
#endif

/* the backend's code for a shader's Vulkan GLSL (malloc'd, *size its
bytes): Metal source, OpenGL's GLSL, or the shader container with Vulkan's
SPIR-V or Direct3D 11's DXBC; or NULL with why */
static char *bg_compile(const char *source, BOOL fragment, const char *what, char **error, unsigned long *size)
{
	unsigned long count = 0;
	unsigned int *words;
	char *code = NULL;

	(void)what;
	*size = 0;
#if BG_HAS_GL
	/* (OpenGL's is the text itself, which its driver compiles) */
	if (bg_gl)
	{
		if (bg_gl_check(source, fragment, error) && (code = strdup(source)) != NULL)
			*size = (unsigned long)strlen(code);
		return code;
	}
#endif
	if ((words = bg_spirv(source, fragment, &count, error)) == NULL)
		return NULL;
	if (bg_vulkan)
	{
		if ((code = bg_vulkan_container(words, count * sizeof(*words), source, fragment, size)) == NULL)
			*error = strdup("its uniforms are not vec4s");
	}
#ifdef _WIN32
	else if (bg_d3d11)
	{
		char *why = NULL;
		char *hlsl = bg_hlsl(words, count, fragment, &why);
		unsigned long dxbc_size = 0;
		unsigned int *dxbc;

		if (!hlsl)
			*error = why ? why : strdup("SPIRV-Cross");
		else if ((dxbc = bg_dxbc(hlsl, fragment, &dxbc_size, error)) != NULL)
		{
			if ((code = bg_vulkan_container(dxbc, dxbc_size, source, fragment, size)) == NULL)
				*error = strdup("its uniforms are not vec4s");
			free(dxbc);
		}
		free(hlsl);
	}
#endif
#ifdef __APPLE__
	else
	{
		char *why = NULL;

		if ((code = bg_msl(words, count, fragment, &why)) != NULL)
			*size = (unsigned long)strlen(code);
		else
			*error = why ? why : strdup("SPIRV-Cross");
	}
#endif
	free(words);
	return code;
}

#ifdef __APPLE__
/* (port/macos/src/macos_video.c) */
int macos_metal_library_prepare(void *device, const char *source);
#endif

static void *bg_compiler_thread(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&bg_jobs.lock);
	for (;;)
	{
		struct bg_shader_job *job;
		char *msl, *error = NULL;
		unsigned long size = 0;

		while (!bg_jobs.first)
			pthread_cond_wait(&bg_jobs.wake, &bg_jobs.lock);
		job = bg_jobs.first;
		bg_jobs.first = job->next;
		if (!bg_jobs.first)
			bg_jobs.last = NULL;
		if (bg_jobs.hurried_last == job)
			bg_jobs.hurried_last = NULL;
		job->queued = FALSE;
		pthread_mutex_unlock(&bg_jobs.lock);

		if (job->code)
		{
			msl = job->code, job->code = NULL;
			size = job->code_size;
		}
		else
		{
			double start = stats_seconds();

			msl = bg_compile(job->source, job->shader->fragment, job->what, &error, &size);
			if (msl)
				bg_cache_write(job->shader->hash, job->shader->uniform_size, msl, size);
			job->seconds = stats_seconds() - start;
		}
#ifdef __APPLE__
		/* (Metal's compile of the source, kept by Metal: bgfx's of the same
		source, in the frame that makes the shader, is then quick) */
		if (msl && bg_jobs.metal_device)
			macos_metal_library_prepare(bg_jobs.metal_device, msl);
#endif

		pthread_mutex_lock(&bg_jobs.lock);
		job->shader->code = msl;
		job->shader->code_size = size;
		job->shader->error = error;
		job->shader->done = TRUE;
		pthread_cond_broadcast(&bg_jobs.finished);
	}
	return NULL;
}

/* whether the compiler threads make Metal's libraries too, so that a shader
read from the cache folder goes to them as well (bg_shader_get, bg_warm) */
static BOOL bg_metal_prepares(void)
{
	return bg_jobs.started && bg_jobs.metal_device != NULL;
}

static int bg_compiler_threads(void)
{
#ifdef __APPLE__
	if (bg_jobs.metal_device)
	{
		int cores = SDL_GetNumLogicalCPUCores() / 2;

		return cores < BG_COMPILER_THREADS ? BG_COMPILER_THREADS : cores > BG_METAL_COMPILER_THREADS ?
			BG_METAL_COMPILER_THREADS : cores;
	}
#endif
	return BG_COMPILER_THREADS;
}

/* the backend's name in the cache: its folder, and part of its versions */
static const char *bg_backend_folder(void)
{
	return bg_vulkan ? "vulkan" : bg_d3d12 ? "d3d12" : bg_d3d11 ? "d3d11" : bg_gl ? "gl" : "metal";
}

/* an entry of the cache folder (bg_cache_trim) */
struct bg_cache_file
{
	char *name;
	Uint64 time, size;
};

static int bg_cache_file_order(const void *a, const void *b)
{
	const struct bg_cache_file *first = a, *second = b;

	return first->time < second->time ? -1 : first->time > second->time ? 1 : 0;
}

/* a kind's entries, the oldest first, removed until the kind is under its
trimmed size, once it is past its most: a sort and one pass */
static void bg_cache_trim_kind(struct bg_cache_file *files, int count, Uint64 total, Uint64 maximum, Uint64 trimmed,
	const char *what)
{
	int index, removed = 0;
	Uint64 before = total;

	if (total <= maximum)
		return;
	qsort(files, (size_t)count, sizeof(*files), bg_cache_file_order);
	for (index = 0; index < count && total > trimmed; index++)
	{
		char path[1200];

		snprintf(path, sizeof(path), "%s/%s", bg_jobs.folder, files[index].name);
		if (remove(path) == 0)
		{
			total -= files[index].size;
			removed++;
		}
	}
	platform_log("bgfx: the cache folder's %s were %llu MB, past %llu MB: the %d least recently used removed, %llu MB "
		"left", what, (unsigned long long)(before >> 20), (unsigned long long)(maximum >> 20), removed,
		(unsigned long long)(total >> 20));
}

/* the cache folder at start-up: its shaders and its pipelines each kept to
a size of their own (BG_SHADER_CACHE_MAXIMUM, BG_PIPELINE_CACHE_MAXIMUM),
the least recently used removed past it - an entry's time is when it was
last written or read (bg_cache_touch), so what each run reads stays. The
maps' lists are small and kept; a write cut short leaves a temporary file,
removed */
static void bg_cache_trim(void)
{
	int count = 0, index, shader_count = 0, pipeline_count = 0;
	char **names = SDL_GlobDirectory(bg_jobs.folder, "*", 0, &count);
	struct bg_cache_file *shaders = names && count ? calloc((size_t)count, sizeof(*shaders)) : NULL;
	struct bg_cache_file *pipelines = names && count ? calloc((size_t)count, sizeof(*pipelines)) : NULL;
	Uint64 shader_total = 0, pipeline_total = 0;

	for (index = 0; shaders && pipelines && index < count; index++)
	{
		char path[1200];
		size_t length = strlen(names[index]);
		SDL_PathInfo info;
		struct bg_cache_file *file;

		snprintf(path, sizeof(path), "%s/%s", bg_jobs.folder, names[index]);
		if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE)
			continue;
		if (length > 4 && !strcmp(names[index] + length - 4, ".tmp"))
		{
			remove(path);
			continue;
		}
		if (length > 7 && !strcmp(names[index] + length - 7, ".shader"))
		{
			file = &shaders[shader_count++];
			shader_total += info.size;
		}
		else if (length > 9 && !strcmp(names[index] + length - 9, ".pipeline"))
		{
			file = &pipelines[pipeline_count++];
			pipeline_total += info.size;
		}
		else
			continue;
		file->name = names[index];
		file->time = (Uint64)info.modify_time;
		file->size = info.size;
	}
	if (shaders && pipelines)
	{
		bg_cache_trim_kind(shaders, shader_count, shader_total, BG_SHADER_CACHE_MAXIMUM, BG_SHADER_CACHE_TRIMMED,
			"shaders");
		bg_cache_trim_kind(pipelines, pipeline_count, pipeline_total, BG_PIPELINE_CACHE_MAXIMUM,
			BG_PIPELINE_CACHE_TRIMMED, "pipelines");
	}
	free(shaders);
	free(pipelines);
	SDL_free(names);
}

/* the cache's folder, its oldest entries trimmed (bg_cache_trim) */
static void bg_cache_start(void)
{
	unsigned int major = 0, minor = 0, patch = 0;
	glslang_version_t glslang;
	char versions[160];
	int index;

	glslang_get_version(&glslang);
#if defined(__APPLE__) || defined(_WIN32)
	spvc_get_version(&major, &minor, &patch);
#endif
	snprintf(versions, sizeof(versions), "%s %d glslang %d.%d.%d%s spirv-cross %u.%u.%u bgfx %d",
		bg_backend_folder(), BG_SHADER_CACHE_FORMAT, glslang.major, glslang.minor, glslang.patch,
		glslang.flavor ? glslang.flavor : "", major, minor, patch, BGFX_API_VERSION);
#ifdef _WIN32
	/* (Direct3D 11's DXBC is the compiler's: its version and flags too) */
	if (bg_d3d11)
	{
		size_t used = strlen(versions);

		snprintf(versions + used, sizeof(versions) - used, " d3dcompiler %s flags %x", bg_d3d_compiler_identity,
			BG_D3DCOMPILE_FLAGS);
	}
#endif
	bg_jobs.versions = bg_hash(versions, strlen(versions), 14695981039346656037ULL);
	snprintf(bg_jobs.folder, sizeof(bg_jobs.folder), "%s/bgfx/%s", platform_folder(_port_folder_cache),
		bg_backend_folder());
	{
		char parent[1100];

		snprintf(parent, sizeof(parent), "%s/bgfx", platform_folder(_port_folder_cache));
		SDL_CreateDirectory(parent);
		if (!SDL_CreateDirectory(bg_jobs.folder))
			*bg_jobs.folder = 0;
	}
	if (*bg_jobs.folder)
		bg_cache_trim();
#ifdef __APPLE__
	{
		const bgfx_internal_data_t *internal = bgfx_get_internal_data();

		bg_jobs.metal_device = internal ? internal->context : NULL;
	}
#endif
	for (index = 0; index < bg_compiler_threads(); index++)
	{
		pthread_t thread;

		if (pthread_create(&thread, NULL, bg_compiler_thread, NULL) == 0)
		{
			pthread_detach(thread);
			bg_jobs.started = TRUE;
		}
	}
}

/* debug.gpu_dump_shaders (as the OpenGL path's dump): a shader's text, to
bgfx_<hash>.<vert|frag><suffix> in that folder */
static void bg_shader_dump(Uint64 hash, BOOL fragment, const char *suffix, const char *text, unsigned long size)
{
	char path[1024];
	FILE *file;

	if (!debug_settings.dump_shaders || !text)
		return;
	snprintf(path, sizeof(path), "%s/bgfx_%016llx.%s%s", debug_settings.dump_shaders, (unsigned long long)hash,
		fragment ? "frag" : "vert", suffix);
	if ((file = fopen(path, "w")) != NULL)
	{
		fwrite(text, 1, size, file);
		fclose(file);
	}
}

static struct bg_shader *bg_shader_failed(struct bg_shader *shader, const char *what, const char *why)
{
	platform_log("bgfx: the %s shader %016llx fails: %s", what, (unsigned long long)shader->hash, why);
	shader->failed = TRUE;
	return shader;
}

/* a shader made from its code (on this thread: bgfx's) */
static void bg_shader_finish(struct bg_shader *shader, char *msl, unsigned long size, const char *what)
{
	/* (Metal's source; Vulkan's and Direct3D 11's are binary) */
	if (!bg_vulkan && !bg_d3d11)
		bg_shader_dump(shader->hash, shader->fragment, ".metal", msl, size);
	shader->shader = bg_vulkan || bg_d3d11 ? bgfx_create_shader(bgfx_copy(msl, (uint32_t)size)) :
		bg_container(msl, shader->fragment);
	if (!BGFX_HANDLE_IS_VALID(shader->shader))
		bg_shader_failed(shader, what, "bgfx refused it");
}

/* whether the shader is made, finishing it if its thread is done */
static BOOL bg_shader_ready(struct bg_shader *shader)
{
	char *msl, *error;
	unsigned long size;
	struct bg_shader_job *job;

	if (!shader || shader->failed)
		return FALSE;
	if (BGFX_HANDLE_IS_VALID(shader->shader))
		return TRUE;
	if (!shader->job)
		return FALSE;
	pthread_mutex_lock(&bg_jobs.lock);
	if (!shader->done)
	{
		pthread_mutex_unlock(&bg_jobs.lock);
		return FALSE;
	}
	msl = shader->code, shader->code = NULL;
	size = shader->code_size;
	error = shader->error, shader->error = NULL;
	job = shader->job, shader->job = NULL;
	pthread_mutex_unlock(&bg_jobs.lock);
	if (job->source)
	{
		bg.account.translated++;
		bgfx_telemetry_compile(&bg_telemetry.shaders, job->seconds * 1000.0);
	}
	if (msl)
		bg_shader_finish(shader, msl, size, job->what);
	else
		bg_shader_failed(shader, job->what, error ? error : "it does not compile");
	if (!msl && job->source && config_boolean("debug.gpu_stats"))
		platform_log("%s", job->source);
	free(msl);
	free(error);
	free(job->source);
	free(job);
	return !shader->failed;
}

static struct bg_shader *bg_shader_find(Uint64 hash)
{
	struct bg_shader *shader;

	for (shader = bg.shaders[hash % BG_SHADER_BUCKETS]; shader; shader = shader->next)
	{
		if (shader->hash == hash)
			return shader;
	}
	return NULL;
}

static struct bg_shader *bg_shader_add(Uint64 hash, BOOL fragment, unsigned long uniform_size)
{
	struct bg_shader *shader = calloc(1, sizeof(*shader));

	shader->hash = hash;
	shader->fragment = fragment;
	shader->uniform_size = uniform_size;
	shader->shader = (bgfx_shader_handle_t)BGFX_INVALID_HANDLE;
	shader->next = bg.shaders[hash % BG_SHADER_BUCKETS];
	bg.shaders[hash % BG_SHADER_BUCKETS] = shader;
	return shader;
}

/* a shader handed to a compiler thread: its Vulkan GLSL to compile, or its
code from the cache folder for Metal (both taken) */
static void bg_shader_queue(struct bg_shader *shader, char *source, char *code, unsigned long code_size,
	const char *what)
{
	struct bg_shader_job *job = calloc(1, sizeof(*job));

	job->shader = shader;
	job->source = source;
	job->code = code;
	job->code_size = code_size;
	snprintf(job->what, sizeof(job->what), "%s", what);
	shader->job = job;
	pthread_mutex_lock(&bg_jobs.lock);
	job->queued = TRUE;
	if (bg_jobs.last)
		bg_jobs.last->next = job;
	else
		bg_jobs.first = job;
	bg_jobs.last = job;
	pthread_cond_signal(&bg_jobs.wake);
	pthread_mutex_unlock(&bg_jobs.lock);
}

/* a shader a draw waits for, still on the queue (behind as many as a map's
loading screen asked for, d3d8_shader_prep.inl): moved ahead of those, after
the ones other draws wait for, so that the draw is not left out longer than its
own compile takes */
static void bg_shader_hurry(struct bg_shader *shader)
{
	struct bg_shader_job *job, *before = NULL, *at;

	/* (shader->job is this thread's: set by bg_shader_queue, let go by bg_shader_ready) */
	if (!shader || !shader->job)
		return;
	pthread_mutex_lock(&bg_jobs.lock);
	job = shader->job;
	if (job->queued && !job->hurried)
	{
		for (at = bg_jobs.first; at && at != job; at = at->next)
			before = at;
		if (at && before != bg_jobs.hurried_last)
		{
			if (before)
				before->next = job->next;
			else
				bg_jobs.first = job->next;
			if (bg_jobs.last == job)
				bg_jobs.last = before;
			if (bg_jobs.hurried_last)
			{
				job->next = bg_jobs.hurried_last->next;
				bg_jobs.hurried_last->next = job;
			}
			else
			{
				job->next = bg_jobs.first;
				bg_jobs.first = job;
			}
			if (!job->next)
				bg_jobs.last = job;
		}
		if (at)
			bg_jobs.hurried_last = job;
	}
	job->hurried = TRUE;
	pthread_mutex_unlock(&bg_jobs.lock);
}

/* a shader of the translators' GLSL: found, read from the cache folder, or
handed to a compiler thread (bg_shader_ready tells when it is made; wait
waits for it, for the renderer's own shaders) */
static struct bg_shader *bg_shader_get(const char *glsl, BOOL fragment, int flags, const char *what, BOOL wait)
{
	struct bg_shader *shader;
	char *source, *msl;
	unsigned long uniform_size = 0, size = 0;
	double start = stats_seconds();
	Uint64 hash;

	source = bg_vulkan_glsl(glsl, fragment, flags, &uniform_size);
	if (!source)
		return &bg_failed_shader;
	hash = bg_hash(source, strlen(source), fragment ? 14695981039346656037ULL : 1469598103934665603ULL);
	if ((shader = bg_shader_find(hash)) != NULL)
	{
		free(source);
		/* (asked for before, and still on a compiler thread: waited for) */
		if (wait && shader->job)
		{
			bg_shader_hurry(shader);
			pthread_mutex_lock(&bg_jobs.lock);
			while (!shader->done)
				pthread_cond_wait(&bg_jobs.finished, &bg_jobs.lock);
			pthread_mutex_unlock(&bg_jobs.lock);
			bg_shader_ready(shader);
		}
		return shader;
	}
	shader = bg_shader_add(hash, fragment, uniform_size);
	/* (the translators' GLSL, and as rewritten for bgfx's compiler) */
	bg_shader_dump(hash, fragment, ".glsl", glsl, (unsigned long)strlen(glsl));
	bg_shader_dump(hash, fragment, ".vulkan.glsl", source, (unsigned long)strlen(source));
	if ((msl = bg_cache_read(hash, NULL, &size)) != NULL)
	{
		if (!wait && bg_metal_prepares())
		{
			bg_shader_queue(shader, NULL, msl, size, what);
			free(source);
			bg.account.loaded++;
			bg.account.load_seconds += stats_seconds() - start;
			return shader;
		}
		bg_shader_finish(shader, msl, size, what);
		free(msl);
		free(source);
		bg.account.loaded++;
		bg.account.load_seconds += stats_seconds() - start;
		return shader;
	}
	if (wait || !bg_jobs.started)
	{
		char *error = NULL;

		msl = bg_compile(source, fragment, what, &error, &size);
		if (msl)
		{
			bg_cache_write(hash, uniform_size, msl, size);
			bg_shader_finish(shader, msl, size, what);
		}
		else
		{
			bg_shader_failed(shader, what, error ? error : "it does not compile");
		}
		free(msl);
		free(error);
		free(source);
		bg.account.translated++;
		bg.account.translate_seconds += stats_seconds() - start;
		bgfx_telemetry_compile(&bg_telemetry.shaders, (stats_seconds() - start) * 1000.0);
		return shader;
	}
	bg_shader_queue(shader, source, NULL, 0, what);
	return shader;
}

/* a vertex program's shader, made or asked for: lit for each pixel (its
lighting's normal and position handed on, display.per_pixel_lighting) and
the Light effects' form (plasma_model_shader.c), as vertex_shader_make's;
world, a lit one that hands on its world position too (OpenSauce's model
shader extensions: bg_draw_program) */
static struct bg_shader *bg_vertex_shader_world(struct vertex_shader_object *program, BOOL immediate, BOOL lit,
	BOOL plasma, BOOL world)
{
	void **slot;

	world = world && lit;
	slot = &program->bg_shader[(immediate ? 1 : 0) + (lit ? 2 : 0) + (plasma ? 4 : 0) + (world ? 8 : 0)];
	if (!*slot)
	{
		struct nv2a_vertex_lighting lighting = program->lighting;
		char *glsl;

		lighting.world_wanted = world;
		/* (packed normals are unpacked as they are staged: bg_vertex_element) */
		glsl = nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count, 0,
			lit ? &lighting : NULL, plasma);

		*slot = bg_shader_get(glsl, FALSE, 0, "vertex", FALSE);
		free(glsl);
		/* (which game shader each dumped one is: the OpenGL dump's names) */
		if (debug_settings.dump_shaders)
		{
			char path[1024];
			FILE *file;

			snprintf(path, sizeof(path), "%s/bgfx_vertex_shaders.txt", debug_settings.dump_shaders);
			if ((file = fopen(path, "a")) != NULL)
			{
				fprintf(file, "vs%03lu_%d%s%s bgfx_%016llx.vert\n", program->id, immediate ? 1 : 0, lit ? "_lit" : "",
					plasma ? "_plasma" : "", (unsigned long long)((struct bg_shader *)*slot)->hash);
				fclose(file);
			}
		}
	}
	return *slot;
}

static struct bg_shader *bg_vertex_shader_entry(struct vertex_shader_object *program, BOOL immediate, BOOL lit,
	BOOL plasma)
{
	return bg_vertex_shader_world(program, immediate, lit, plasma, FALSE);
}

static struct bg_shader *bg_vertex_shader(struct vertex_shader_object *program, BOOL immediate, BOOL lit,
	BOOL plasma)
{
	struct bg_shader *shader = bg_vertex_shader_entry(program, immediate, lit, plasma);

	return bg_shader_ready(shader) ? shader : NULL;
}

static struct bg_shader *bg_fragment_shader_entry(const struct nv2a_pixel_shader_key *key, int flags)
{
	unsigned long hash = (unsigned long)bg_hash(key, sizeof(*key), 14695981039346656037ULL) ^ (unsigned long)flags;
	struct bg_fragment **bucket = &bg.fragments[hash % BG_SHADER_BUCKETS], *entry;
	char *glsl;

	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->hash == hash && entry->flags == flags && !memcmp(&entry->key, key, sizeof(*key)))
			return entry->shader;
	}
	/* (bgfx's samplers have no LOD bias: the water's ripples' bias,
	D3DTSS_MIPMAPLODBIAS, is the lookup's, as on OpenGL ES; bg_uniforms sets
	texture_lod_bias) */
	nv2a_pixel_shader_lod_bias = TRUE;
	glsl = nv2a_pixel_shader_to_glsl(key);
	nv2a_pixel_shader_lod_bias = FALSE;
	entry = calloc(1, sizeof(*entry));
	entry->hash = hash;
	entry->key = *key;
	entry->flags = flags;
	entry->shader = bg_shader_get(glsl, TRUE, flags, "pixel", FALSE);
	free(glsl);
	entry->next = *bucket;
	*bucket = entry;
	return entry->shader;
}

static struct bg_shader *bg_fragment_shader(const struct nv2a_pixel_shader_key *key, int flags)
{
	struct bg_shader *shader = bg_fragment_shader_entry(key, flags);

	return bg_shader_ready(shader) ? shader : NULL;
}

/* ---------- each map's programs, made at its loading screen */

static FILE *bg_pairs_open(const char *map, const char *mode)
{
	char path[1200];

	if (!*bg_jobs.folder || !*map)
		return NULL;
	snprintf(path, sizeof(path), "%s/map-%s.programs", bg_jobs.folder, map);
	return fopen(path, mode);
}

static BOOL bg_pair_known(Uint64 vertex, Uint64 fragment, BOOL add)
{
	unsigned long bucket = (unsigned long)((vertex * 31 + fragment) % BG_SHADER_BUCKETS);
	struct bg_pair *pair;

	for (pair = bg_jobs.pairs[bucket]; pair; pair = pair->next)
	{
		if (pair->vertex == vertex && pair->fragment == fragment)
			return TRUE;
	}
	if (add && (pair = calloc(1, sizeof(*pair))) != NULL)
	{
		pair->vertex = vertex;
		pair->fragment = fragment;
		pair->next = bg_jobs.pairs[bucket];
		bg_jobs.pairs[bucket] = pair;
	}
	return FALSE;
}

/* a program drawn with on the current map, listed for its next load */
static void bg_pair_record(Uint64 vertex, Uint64 fragment)
{
	Uint64 record[2];

	if (bg_pair_known(vertex, fragment, TRUE))
		return;
	if (!bg_jobs.pairs_file)
		bg_jobs.pairs_file = bg_pairs_open(bg_jobs.map, "ab");
	if (!bg_jobs.pairs_file)
		return;
	record[0] = vertex;
	record[1] = fragment;
	fwrite(record, sizeof(record), 1, bg_jobs.pairs_file);
	fflush(bg_jobs.pairs_file);
}

/* a map has loaded since the texture cache was last trimmed: its textures
are the last map's (their pixels are the new map's now), let go before the
next texture is made (bg_texture_cache_trim). Kept, they used up bgfx's 4096
textures after ten or so levels in one session (game issue #2028) */
static SDL_AtomicInt bg_textures_stale;

/* the map whose tags are loaded (cache_files.c, through d3d8_gl.c: on the
game's thread, which may not be bgfx's), its programs made at the next
frames (bg_warm) */
static void bg_map_loaded(const char *map)
{
	SDL_SetAtomicInt(&bg_textures_stale, 1);
	pthread_mutex_lock(&bg_jobs.lock);
	snprintf(bg_jobs.warm_map, sizeof(bg_jobs.warm_map), "%s", map ? map : "");
	bg_jobs.warm_pending = TRUE;
	snprintf(bg_telemetry.map, sizeof(bg_telemetry.map), "%s", map ? map : "");
	pthread_mutex_unlock(&bg_jobs.lock);
}

static bgfx_program_handle_t bg_program_get(struct bg_shader *vertex, struct bg_shader *fragment);

/* bgfx's parallelFor: a few threads of ours that run a batch of its work
with the render thread (bgfx calls it there, and waits for the batch). On
Metal, Vulkan and Direct3D 12 a frame's new pipelines are made this way, and
Metal's shaders compiled, so a map's first frames and the loading screen's
pipeline warm-up (#2330) make them side by side instead of one at a time.
bgfx's cache callbacks stay on the render thread; only the driver's compile
runs on these. HALO_BGFX_THREADS sets how many (0: all on the render
thread, as before); by default one fewer than the CPU's cores, at most 7 */
#define BG_POOL_MOST 7

static struct
{
	pthread_t threads[BG_POOL_MOST];
	int count;
	pthread_mutex_t lock;
	pthread_cond_t start, done;
	/* the batch: its function and data, its size and the items a thread
	takes at a time; the next item not taken (atomic), the batch's number
	and the threads still in it */
	bgfx_job_fn_t function;
	void *data;
	uint32_t num, grain, next;
	unsigned long batch;
	int busy;
} bg_pool = { .lock = PTHREAD_MUTEX_INITIALIZER, .start = PTHREAD_COND_INITIALIZER,
	.done = PTHREAD_COND_INITIALIZER };

/* the batch's items, a grain at a time, until none are left */
static void bg_pool_work(void)
{
	uint32_t begin;

	while ((begin = __atomic_fetch_add(&bg_pool.next, bg_pool.grain, __ATOMIC_RELAXED)) < bg_pool.num)
	{
		uint32_t end = bg_pool.num - begin > bg_pool.grain ? begin + bg_pool.grain : bg_pool.num;

		bg_pool.function(begin, end, bg_pool.data);
	}
}

static void *bg_pool_thread(void *unused)
{
	unsigned long seen = 0;

	(void)unused;
	for (;;)
	{
		pthread_mutex_lock(&bg_pool.lock);
		while (bg_pool.batch == seen)
			pthread_cond_wait(&bg_pool.start, &bg_pool.lock);
		seen = bg_pool.batch;
		pthread_mutex_unlock(&bg_pool.lock);
		bg_pool_work();
		pthread_mutex_lock(&bg_pool.lock);
		if (--bg_pool.busy == 0)
			pthread_cond_signal(&bg_pool.done);
		pthread_mutex_unlock(&bg_pool.lock);
	}
	return NULL;
}

/* the threads, once, before bgfx starts (bg_initialize) */
static void bg_pool_start(void)
{
	static BOOL started;
	const char *wanted = getenv("HALO_BGFX_THREADS");
	int count = SDL_GetNumLogicalCPUCores() - 1;

	if (started)
		return;
	started = TRUE;
	if (wanted && *wanted)
		count = atoi(wanted);
	if (count > BG_POOL_MOST)
		count = BG_POOL_MOST;
	{
		/* (drivers compile pipelines on these threads and can recurse
		deeply: bgfx asks for the stack of a regular thread, which the
		default for a new thread isn't (512 KB on macOS) */
		pthread_attr_t attributes;
		BOOL have_attributes = pthread_attr_init(&attributes) == 0 &&
			pthread_attr_setstacksize(&attributes, 8u << 20) == 0;

		while (bg_pool.count < count && pthread_create(&bg_pool.threads[bg_pool.count],
			have_attributes ? &attributes : NULL, bg_pool_thread, NULL) == 0)
			bg_pool.count++;
		if (have_attributes)
			pthread_attr_destroy(&attributes);
	}
	platform_log("bgfx: %d threads of ours for its pipelines and shaders%s", bg_pool.count,
		wanted && *wanted ? " (HALO_BGFX_THREADS)" : "");
}

static void bg_callback_parallel_for(bgfx_callback_interface_t *self, uint32_t num, uint32_t grain,
	bgfx_job_fn_t function, void *data)
{
	(void)self;
	if (!grain)
		grain = 1;
	if (!bg_pool.count || num <= grain)
	{
		if (num)
			function(0, num, data);
		return;
	}
	pthread_mutex_lock(&bg_pool.lock);
	bg_pool.function = function;
	bg_pool.data = data;
	bg_pool.num = num;
	bg_pool.grain = grain;
	__atomic_store_n(&bg_pool.next, 0, __ATOMIC_RELAXED);
	bg_pool.busy = bg_pool.count;
	bg_pool.batch++;
	pthread_cond_broadcast(&bg_pool.start);
	pthread_mutex_unlock(&bg_pool.lock);
	/* (this thread works too, then waits for the others' last items) */
	bg_pool_work();
	pthread_mutex_lock(&bg_pool.lock);
	while (bg_pool.busy > 0)
		pthread_cond_wait(&bg_pool.done, &bg_pool.lock);
	pthread_mutex_unlock(&bg_pool.lock);
}

/* the pipelines bgfx made while a map was loaded, its loading screen
included. Metal's are counted by its compile stats (each one's own time,
added up, whichever thread made it); Vulkan's each are timed from bgfx asking for the cache
folder's data (bg_callback_cache_read_size, the first thing it does for a
draw state it has not made a pipeline for this run) to its handing the
driver's data back (bg_callback_cache_write), the driver's compile in
between. With both, the frames that made any and the time they spent in
bgfx_frame: what the player waited, when bgfx makes them on several
threads (bg_callback_parallel_for). Logged when the next map loads
(bg_warm), so a log says how much of a map's time went to them without
debug.gpu_stats; a frame's are in bg.account */
static struct
{
	unsigned long made, cached, written;
	double seconds, worst, started;
	/* the frames that made pipelines, and their time in bgfx_frame */
	unsigned long frames;
	double frames_seconds;
	/* the frame that spent the most on them */
	unsigned long frame_made;
	double frame_seconds, frame_worst;
	unsigned long frame_worst_made;
} bg_pipelines;

static void bg_pipelines_log(const char *map)
{
	/* (the count a second visit is to bring to none: those made from its
	first frame on - the next level's loading screen's too, for the last
	level before it) */
	if (*map)
		platform_log("bgfx: %s: %lu pipelines made since it loaded", map, bg.pipelines_made - bg.pipelines_at_map);
	bg.pipelines_at_map = bg.pipelines_made;
	if (bg_pipelines.made && *map)
		platform_log("bgfx: %s made %lu %s pipelines, %.0f ms in all (the slowest %.1f ms; %lu in one frame, "
			"%.0f ms), %lu with the cache folder's data, %lu written to it; %lu frames made them, %.0f ms in "
			"bgfx_frame, with %d threads", map, bg_pipelines.made, bgfx_get_renderer_name(bgfx_get_renderer_type()),
			bg_pipelines.seconds * 1000.0, bg_pipelines.worst * 1000.0, bg_pipelines.frame_worst_made,
			bg_pipelines.frame_worst * 1000.0, bg_pipelines.cached, bg_pipelines.written, bg_pipelines.frames,
			bg_pipelines.frames_seconds * 1000.0, bg_pool.count);
	memset(&bg_pipelines, 0, sizeof(bg_pipelines));
}

/* the counts and the map now, copied for the line at the game's end
(bg_vertex_map_last) */
static void bg_vertex_map_keep(void)
{
	pthread_mutex_lock(&bg_vertex_map_last.lock);
	bg_vertex_map_last.counts = bg_vertex_map;
	memcpy(bg_vertex_map_last.map, bg_jobs.map, sizeof(bg_vertex_map_last.map));
	bg_vertex_map_last.map[sizeof(bg_vertex_map_last.map) - 1] = 0;
	pthread_mutex_unlock(&bg_vertex_map_last.lock);
}

/* after bgfx_frame: the vertex buffers alive in the frame bgfx last drew
(its stats), for the map's and the minute's most (bg_vertex_map) */
static void bg_vertex_map_frame(void)
{
	const bgfx_stats_t *stats = bgfx_get_stats();
	unsigned int plain = (unsigned int)stats->numVertexBuffers, dynamic = (unsigned int)stats->numDynamicVertexBuffers;

	bg_vertex_map.frames++;
	if (plain > bg_vertex_map.most)
		bg_vertex_map.most = plain;
	if (dynamic > bg_vertex_map.dynamic_most)
		bg_vertex_map.dynamic_most = dynamic;
	if (plain > bg_vertex_map.minute_most)
		bg_vertex_map.minute_most = plain;
	if (dynamic > bg_vertex_map.minute_dynamic_most)
		bg_vertex_map.minute_dynamic_most = dynamic;
	{
		int64_t total = bg_memory_total(stats);

		if (total > bg_vertex_map.memory_most)
		{
			bg_vertex_map.memory_most = total;
			memcpy(bg_vertex_map.memory_kinds, stats->memoryUsed, sizeof(bg_vertex_map.memory_kinds));
		}
		/* (the frame rate counter's second line, display_framerate:
		main.c draws it, twice a second's worth of frames apart) */
		if (bg_vertex_map.frames % 30 == 1)
			snprintf(main_framerate_memory, sizeof(main_framerate_memory), "VRAM %lld MB",
				(long long)(total >> 20));
	}
	bg_vertex_map_keep();
}

/* a map's vertex buffers line (game issue #1367) */
static void bg_vertex_map_line(const char *map, const struct bg_vertex_counts *counts)
{
	const bgfx_caps_limits_t *limits = &bgfx_get_caps()->limits;

	if (*map && counts->frames)
		platform_log("bgfx: %s had at most %u of %u vertex buffers and %u of %u dynamic ones at once; %lu ranges made, "
			"%lu let go and %lu converted again in %lu frames; %lu vertex buffers bgfx would not make", map,
			counts->most, (unsigned)limits->maxVertexBuffers, counts->dynamic_most,
			(unsigned)limits->maxDynamicVertexBuffers, counts->made, counts->dropped, counts->updated, counts->frames,
			counts->failed);
	/* (its GPU memory at the most: game issues #2205, #1367) */
	if (*map && counts->frames && counts->memory_most > 0)
	{
		char memory[300];

		bg_memory_text(memory, sizeof(memory), counts->memory_kinds);
		platform_log("bgfx: %s had at most %s", map, memory);
	}
}

/* the map that was drawn until now: its vertex buffers, and its counts
started again for the next */
static void bg_vertex_map_log(const char *map)
{
	bg_vertex_map_line(map, &bg_vertex_map);
	bg_vertex_map.most = bg_vertex_map.dynamic_most = 0;
	bg_vertex_map.made = bg_vertex_map.dropped = bg_vertex_map.updated = 0;
	bg_vertex_map.failed = bg_vertex_map.frames = 0;
	bg_vertex_map.memory_most = 0;
	memset(bg_vertex_map.memory_kinds, 0, sizeof(bg_vertex_map.memory_kinds));
	/* (so that the game's end does not log this map again) */
	bg_vertex_map_keep();
}

/* the game ends: the map drawn until then, as the last frame left it
(bg_vertex_map_last), once. From the exit's handlers (bg_initialize), and
before a start that does not get going ends (bg_start_end's _Exit, which
runs no handlers) */
static void bg_vertex_map_at_exit(void)
{
	struct bg_vertex_counts counts;
	char map[sizeof(bg_vertex_map_last.map)];
	BOOL logged;

	pthread_mutex_lock(&bg_vertex_map_last.lock);
	counts = bg_vertex_map_last.counts;
	memcpy(map, bg_vertex_map_last.map, sizeof(map));
	logged = bg_vertex_map_last.logged;
	bg_vertex_map_last.logged = TRUE;
	pthread_mutex_unlock(&bg_vertex_map_last.lock);
	if (!logged)
	{
		bg_vertex_map_line(map, &counts);
		bg_pipelines_log(map);
	}
}

/* after bgfx_frame: the frame that spent the most on pipelines so far */
static void bg_pipelines_frame_end(void)
{
	if (bg_pipelines.frame_seconds > bg_pipelines.frame_worst)
	{
		bg_pipelines.frame_worst = bg_pipelines.frame_seconds;
		bg_pipelines.frame_worst_made = bg_pipelines.frame_made;
	}
	bg_pipelines.frame_made = 0;
	bg_pipelines.frame_seconds = 0.0;
	/* (the frame's batches are done: the next read starts a new one) */
	bg_pipelines.started = 0.0;
}

/* a map has loaded since bgfx started (the main menu's ui.map is the first):
the Vulkan start note's frames are counted from it (bg_frame_out) */
static BOOL bg_map_seen;

static void bg_texture_cache_trim(void);

/* a shader by its hash: made already, or read from the cache folder (on
Metal, its library then made on a compiler thread: bg_shader_ready tells
when it is done); NULL if the folder has none */
static struct bg_shader *bg_shader_cached(Uint64 hash, BOOL fragment)
{
	struct bg_shader *shader = bg_shader_find(hash);
	unsigned long uniform_size = 0, size = 0;
	char *msl;

	if (shader || (msl = bg_cache_read(hash, &uniform_size, &size)) == NULL)
		return shader;
	shader = bg_shader_add(hash, fragment, uniform_size);
	if (bg_metal_prepares())
		bg_shader_queue(shader, NULL, msl, size, fragment ? "pixel" : "vertex");
	else
	{
		bg_shader_finish(shader, msl, size, fragment ? "pixel" : "vertex");
		free(msl);
	}
	bg.account.loaded++;
	return shader;
}

#if defined(HALO_SHADER_PREP) && defined(HALO_HALO2) && !defined(HALO_GL_ES)
static void bg_h2_pipelines_frame(void);
#endif

/* the current map's listed programs, a few a frame (bg_present): their
shaders read from the cache folder (missing ones are left for the draws) */
static void bg_warm(void)
{
	unsigned long made = 0;

	if (bg_jobs.warm_pending)
	{
		char map[64];
		unsigned long bucket;
		FILE *file;

		pthread_mutex_lock(&bg_jobs.lock);
		snprintf(map, sizeof(map), "%s", bg_jobs.warm_map);
		bg_jobs.warm_pending = FALSE;
		pthread_mutex_unlock(&bg_jobs.lock);
		bg_map_seen = TRUE;
		/* (the HDR check's count starts again: one map's dark end and the
		next one's start are not added up) */
		bg.hdr_probes_black = 0;
		bg.hdr_probe_next = 0.0;
		/* (the last map's textures, if no texture was asked for since: #2028) */
		bg_texture_cache_trim();
		/* (the last map's pipelines and vertex buffers: its name is still
		bg_jobs.map) */
		bg_pipelines_log(bg_jobs.map);
		bg_vertex_map_log(bg_jobs.map);
		/* the list of the map now loaded */
		if (bg_jobs.pairs_file)
			fclose(bg_jobs.pairs_file);
		bg_jobs.pairs_file = NULL;
		for (bucket = 0; bucket < BG_SHADER_BUCKETS; bucket++)
		{
			while (bg_jobs.pairs[bucket])
			{
				struct bg_pair *next = bg_jobs.pairs[bucket]->next;

				free(bg_jobs.pairs[bucket]);
				bg_jobs.pairs[bucket] = next;
			}
		}
		snprintf(bg_jobs.map, sizeof(bg_jobs.map), "%s", map);
		free(bg_jobs.warm_list);
		bg_jobs.warm_list = NULL;
		bg_jobs.warm_count = bg_jobs.warm_next = 0;
		if ((file = bg_pairs_open(map, "rb")) != NULL)
		{
			Uint64 record[2];
			unsigned long capacity = 0;

			while (fread(record, sizeof(record), 1, file) == 1)
			{
				if (bg_pair_known(record[0], record[1], TRUE))
					continue;
				if (bg_jobs.warm_count + 2 > capacity)
				{
					Uint64 *grown;

					capacity = capacity ? capacity * 2 : 512;
					if (!(grown = realloc(bg_jobs.warm_list, capacity * sizeof(Uint64))))
						break;
					bg_jobs.warm_list = grown;
				}
				bg_jobs.warm_list[bg_jobs.warm_count++] = record[0];
				bg_jobs.warm_list[bg_jobs.warm_count++] = record[1];
			}
			fclose(file);
			if (bg_jobs.warm_count)
				platform_log("bgfx: making %lu programs of %s", bg_jobs.warm_count / 2, map);
		}
	}
	while (bg_jobs.warm_next < bg_jobs.warm_count && made < BG_WARM_PER_FRAME)
	{
		struct bg_shader *pair[2];
		int which;

		for (which = 0; which < 2; which++)
		{
			Uint64 hash = bg_jobs.warm_list[bg_jobs.warm_next + which];

			pair[which] = bg_shader_cached(hash, which == 1);
		}
		/* (the program once both are made: a frame or more later on Metal,
		whose threads compile them) */
		if (pair[0] && pair[1] && !pair[0]->failed && !pair[1]->failed)
		{
			if (bg_jobs.warm_waiting_count + 2 > bg_jobs.warm_waiting_capacity)
			{
				unsigned long capacity = bg_jobs.warm_waiting_capacity ? bg_jobs.warm_waiting_capacity * 2 : 256;
				struct bg_shader **grown = realloc(bg_jobs.warm_waiting, capacity * sizeof(*grown));

				if (grown)
				{
					bg_jobs.warm_waiting = grown;
					bg_jobs.warm_waiting_capacity = capacity;
				}
			}
			if (bg_jobs.warm_waiting_count + 2 <= bg_jobs.warm_waiting_capacity)
			{
				bg_jobs.warm_waiting[bg_jobs.warm_waiting_count++] = pair[0];
				bg_jobs.warm_waiting[bg_jobs.warm_waiting_count++] = pair[1];
			}
		}
		bg_jobs.warm_next += 2;
		made++;
	}
	{
		unsigned long index, kept = 0;

		for (index = 0; index < bg_jobs.warm_waiting_count; index += 2)
		{
			struct bg_shader *vertex = bg_jobs.warm_waiting[index], *fragment = bg_jobs.warm_waiting[index + 1];
			BOOL vertex_ready = bg_shader_ready(vertex), fragment_ready = bg_shader_ready(fragment);

			if (vertex_ready && fragment_ready)
				bg_program_get(vertex, fragment);
			else if (!vertex->failed && !fragment->failed)
			{
				bg_jobs.warm_waiting[kept++] = vertex;
				bg_jobs.warm_waiting[kept++] = fragment;
			}
		}
		bg_jobs.warm_waiting_count = kept;
	}
	if (bg_jobs.warm_next && bg_jobs.warm_next >= bg_jobs.warm_count)
	{
		free(bg_jobs.warm_list);
		bg_jobs.warm_list = NULL;
		bg_jobs.warm_count = bg_jobs.warm_next = 0;
	}
#if defined(HALO_SHADER_PREP) && defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a Halo 2 or 3 level's passes' pipelines, at its loading screen) */
	bg_h2_pipelines_frame();
#endif
}

static struct bg_program *bg_program_entry(struct bg_shader *vertex, struct bg_shader *fragment);

static bgfx_program_handle_t bg_program_get(struct bg_shader *vertex, struct bg_shader *fragment)
{
	return bg_program_entry(vertex, fragment)->program;
}

static struct bg_program *bg_program_entry(struct bg_shader *vertex, struct bg_shader *fragment)
{
	unsigned long hash = (unsigned long)(((uintptr_t)vertex >> 4) ^ ((uintptr_t)fragment >> 2) * 31);
	struct bg_program **bucket = &bg.programs[hash % BG_SHADER_BUCKETS], *entry;

	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->vertex == vertex && entry->fragment == fragment)
		{
			/* (not made: made again now and then, #2028) */
			if (!BGFX_HANDLE_IS_VALID(entry->program) && bg.frame >= entry->retry_frame)
			{
				entry->program = bgfx_create_program(vertex->shader, fragment->shader, false);
				entry->retry_frame = bg.frame + BG_RETRY_FRAMES;
			}
			return entry;
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->vertex = vertex;
	entry->fragment = fragment;
	entry->program = bgfx_create_program(vertex->shader, fragment->shader, false);
	entry->retry_frame = bg.frame + BG_RETRY_FRAMES;
	bg.account.programs++;
	entry->next = *bucket;
	*bucket = entry;
	bg_pair_record(vertex->hash, fragment->hash);
	return entry;
}

/* ---------- state (Xbox render states hold OpenGL's enumerants) */

/* GL_NEVER (0x200) to GL_ALWAYS (0x207) as bgfx's test (1 less ... 8 always) */
static unsigned bg_compare(DWORD function)
{
	static const unsigned char tests[8] = { 7, 1, 3, 2, 5, 6, 4, 8 };

	return function >= 0x200 && function <= 0x207 ? tests[function - 0x200] : 8;
}

static unsigned bg_stencil_operation(DWORD operation)
{
	switch (operation)
	{
	case 0x1e00: return 1; /* keep */
	case 0x1e01: return 2; /* replace */
	case 0x1e02: return 4; /* increment, clamped */
	case 0x1e03: return 6; /* decrement, clamped */
	case 0x150a: return 7; /* invert */
	case 0x8507: return 3; /* increment, wrapped */
	case 0x8508: return 5; /* decrement, wrapped */
	default: return 0;
	}
}

static uint64_t bg_blend_factor(DWORD factor)
{
	switch (factor)
	{
	case 0: return BGFX_STATE_BLEND_ZERO;
	case 1: return BGFX_STATE_BLEND_ONE;
	case 0x300: return BGFX_STATE_BLEND_SRC_COLOR;
	case 0x301: return BGFX_STATE_BLEND_INV_SRC_COLOR;
	case 0x302: return BGFX_STATE_BLEND_SRC_ALPHA;
	case 0x303: return BGFX_STATE_BLEND_INV_SRC_ALPHA;
	case 0x304: return BGFX_STATE_BLEND_DST_ALPHA;
	case 0x305: return BGFX_STATE_BLEND_INV_DST_ALPHA;
	case 0x306: return BGFX_STATE_BLEND_DST_COLOR;
	case 0x307: return BGFX_STATE_BLEND_INV_DST_COLOR;
	case 0x308: return BGFX_STATE_BLEND_SRC_ALPHA_SAT;
	/* (bgfx has no constant alpha: the constant color stands in) */
	case 0x8001: case 0x8003: return BGFX_STATE_BLEND_FACTOR;
	case 0x8002: case 0x8004: return BGFX_STATE_BLEND_INV_FACTOR;
	default: return BGFX_STATE_BLEND_ONE;
	}
}

static uint64_t bg_blend_operation(DWORD operation)
{
	switch (operation)
	{
	case D3DBLENDOP_SUBTRACT: return BGFX_STATE_BLEND_EQUATION_SUB;
	case D3DBLENDOP_REVSUBTRACT:
	case D3DBLENDOP_REVSUBTRACTSIGNED: return BGFX_STATE_BLEND_EQUATION_REVSUB;
	case D3DBLENDOP_MIN: return BGFX_STATE_BLEND_EQUATION_MIN;
	case D3DBLENDOP_MAX: return BGFX_STATE_BLEND_EQUATION_MAX;
	default: return BGFX_STATE_BLEND_EQUATION_ADD;
	}
}

/* whether either factor is the constant's alpha, or its color */
static BOOL bg_blend_constant_alpha(DWORD source, DWORD destination)
{
	return source == 0x8003 || source == 0x8004 || destination == 0x8003 || destination == 0x8004;
}

static BOOL bg_blend_constant_color(DWORD source, DWORD destination)
{
	return source == 0x8001 || source == 0x8002 || destination == 0x8001 || destination == 0x8002;
}

/* a blend that adds with the constant's alpha on one side and its color on
the other (a meter's: source x alpha + destination x tint): bgfx has one
constant for both, so the draw goes twice, the destination's factor first
and then the source added, each with its own constant. The first pass's
state and constant, and the second's, from the draw's state; FALSE for any
other blend */
static BOOL bg_blend_two_constants(uint64_t state, uint64_t passes[2], uint32_t constants[2])
{
	DWORD *rs = D3D__RenderState;
	DWORD source = rs[D3DRS_SRCBLEND], destination = rs[D3DRS_DESTBLEND];
	uint32_t color = (uint32_t)((rs[D3DRS_BLENDCOLOR] << 8) | (rs[D3DRS_BLENDCOLOR] >> 24));
	uint32_t alpha = (rs[D3DRS_BLENDCOLOR] >> 24) * 0x01010101u;
	uint64_t rest = state & ~(uint64_t)(BGFX_STATE_BLEND_MASK | BGFX_STATE_BLEND_EQUATION_MASK);

	if (!rs[D3DRS_ALPHABLENDENABLE] || bg_blend_operation(rs[D3DRS_BLENDOP]) != BGFX_STATE_BLEND_EQUATION_ADD ||
		!bg_blend_constant_alpha(source, destination) || !bg_blend_constant_color(source, destination) ||
		bg_blend_constant_alpha(source, source) == bg_blend_constant_alpha(destination, destination))
	{
		return FALSE;
	}
	/* (the destination scaled, its depth left for the second pass to write) */
	passes[0] = (rest & ~(uint64_t)BGFX_STATE_WRITE_Z) | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, bg_blend_factor(destination));
	constants[0] = bg_blend_constant_alpha(destination, destination) ? alpha : color;
	passes[1] = rest | BGFX_STATE_BLEND_FUNC(bg_blend_factor(source), BGFX_STATE_BLEND_ONE);
	constants[1] = bg_blend_constant_alpha(source, source) ? alpha : color;
	return TRUE;
}

/* the draw's state from the render states (apply_raster_state's), and its
stencil (the back's read mask carries the write mask, bgfx's convention); the blend
constant in *rgba */
static uint64_t bg_state(BOOL has_depth, uint32_t *stencil, uint32_t *back_stencil, uint32_t *rgba)
{
	DWORD *rs = D3D__RenderState;
	DWORD write = rs[D3DRS_COLORWRITEENABLE];
	uint64_t state = 0;

	if (write & D3DCOLORWRITEENABLE_RED)
		state |= BGFX_STATE_WRITE_R;
	if (write & D3DCOLORWRITEENABLE_GREEN)
		state |= BGFX_STATE_WRITE_G;
	if (write & D3DCOLORWRITEENABLE_BLUE)
		state |= BGFX_STATE_WRITE_B;
	if (write & D3DCOLORWRITEENABLE_ALPHA)
		state |= BGFX_STATE_WRITE_A;
	if (has_depth && rs[D3DRS_ZENABLE])
	{
		state |= (uint64_t)bg_compare(rs[D3DRS_ZFUNC]) << BGFX_STATE_DEPTH_TEST_SHIFT;
		if (rs[D3DRS_ZWRITEENABLE])
			state |= BGFX_STATE_WRITE_Z;
	}
	*stencil = *back_stencil = BGFX_STENCIL_NONE;
	if (has_depth && bg.depth_stencil && rs[D3DRS_STENCILENABLE])
	{
		DWORD mask = rs[D3DRS_STENCILWRITEMASK] & 0xff;
		unsigned fail = bg_stencil_operation(rs[D3DRS_STENCILFAIL]);
		unsigned depth_fail = bg_stencil_operation(rs[D3DRS_STENCILZFAIL]);
		unsigned pass = bg_stencil_operation(rs[D3DRS_STENCILPASS]);

		/* (writing no bits: every operation keeps) */
		if (!mask)
			fail = depth_fail = pass = 1;
		*stencil = ((uint32_t)bg_compare(rs[D3DRS_STENCILFUNC]) << BGFX_STENCIL_TEST_SHIFT) |
			BGFX_STENCIL_FUNC_REF(rs[D3DRS_STENCILREF] & 0xff) | BGFX_STENCIL_FUNC_RMASK(rs[D3DRS_STENCILMASK] & 0xff) |
			((uint32_t)fail << BGFX_STENCIL_OP_FAIL_S_SHIFT) | ((uint32_t)depth_fail << BGFX_STENCIL_OP_FAIL_Z_SHIFT) |
			((uint32_t)pass << BGFX_STENCIL_OP_PASS_Z_SHIFT);
		if (mask && mask != 0xff)
			*back_stencil = BGFX_STENCIL_FUNC_RMASK(mask);
	}
	if (rs[D3DRS_ALPHABLENDENABLE])
	{
		uint64_t source = bg_blend_factor(rs[D3DRS_SRCBLEND]);
		uint64_t destination = bg_blend_factor(rs[D3DRS_DESTBLEND]);

		state |= BGFX_STATE_BLEND_FUNC(source, destination) | BGFX_STATE_BLEND_EQUATION(bg_blend_operation(rs[D3DRS_BLENDOP]));
	}
	/* (D3DCOLOR's ARGB as bgfx's RGBA) */
	*rgba = (uint32_t)((rs[D3DRS_BLENDCOLOR] << 8) | (rs[D3DRS_BLENDCOLOR] >> 24));
	/* (bgfx's one constant is a color: where the blend asks for the constant
	alpha alone, the alpha goes in every channel of it) */
	if (rs[D3DRS_ALPHABLENDENABLE] && bg_blend_constant_alpha(rs[D3DRS_SRCBLEND], rs[D3DRS_DESTBLEND]) &&
		!bg_blend_constant_color(rs[D3DRS_SRCBLEND], rs[D3DRS_DESTBLEND]))
	{
		*rgba = (rs[D3DRS_BLENDCOLOR] >> 24) * 0x01010101u;
	}
	/* the cull mode names the winding to discard (GL_CW, GL_CCW), in the
	target's rows from the top, as Metal's are */
	if (rs[D3DRS_CULLMODE] == 0x900)
		state |= BGFX_STATE_CULL_CW;
	else if (rs[D3DRS_CULLMODE] == 0x901)
		state |= BGFX_STATE_CULL_CCW;
	/* (Metal rasterizes a multisampled target's samples anyway; Direct3D 11
	and OpenGL only with it) */
	if (bg.target_samples > 1)
		state |= BGFX_STATE_MSAA;
	return state;
}

/* ---------- views

bgfx draws a frame as views, in order: each has one frame buffer, rectangle
and clear. A view of its own starts at each change of target, at each clear
after draws, when the viewport moves (the hardware viewport must be
Direct3D's, since the vertex shaders compute their positions in it), and
after a draw of the renderer's own (bg_composite_copy). */

static void bg_view_set(bgfx_frame_buffer_handle_t framebuffer, const unsigned short rect[4], BOOL new_view)
{
	if (bg.view_used && (new_view || framebuffer.idx != bg.view_framebuffer.idx ||
		memcmp(rect, bg.view_rect, sizeof(bg.view_rect))))
	{
		if (bg.view + 2 < BG_MAXIMUM_VIEWS)
			bg.view++;
		else
			bg_log_once("more views than a frame has");
		bg.view_used = FALSE;
		bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	}
	bg.view_framebuffer = framebuffer;
	memcpy(bg.view_rect, rect, sizeof(bg.view_rect));
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	bgfx_set_view_rect(bg.view, rect[0], rect[1], rect[2], rect[3], 0.0f, 1.0f);
#ifndef HALO_CONSOLE_NO_GPU_TRACE
	/* (the draw list's note of each view the frame's draws go to) */
	if (draw_list.listing && draw_list.view != (long)bg.view)
	{
		draw_list.view = (long)bg.view;
		fprintf(draw_list.file, "# bgfx view %u: frame buffer %u, %u,%u %ux%u\n", (unsigned)bg.view,
			(unsigned)framebuffer.idx, rect[0], rect[1], rect[2], rect[3]);
	}
#endif
}

/* ---------- render targets (render_target_get's) */

/* whether the back buffer is RGBA16F, with room above white: display.hdr's,
and in a build with Halo 2 mode a Halo 3 level's while its frame pass is on
(h3_frame_bgfx.inl's bg_h3_frame_float: it then holds the square root of the
light, past 1) */
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
static BOOL bg_h3_frame_float_on;
/* (a Halo 3 level's model draw's fog colour at a quarter: bg_draw) */
static BOOL bg_h3_quarter_fog;
static void bg_h3f_programs_make(void);
static void bg_h3fo_make(void);
static void bg_h3_frame_number(uint32_t frame_number);
#define bg_wide_back_buffer() (bg.wide_targets && (hdr.active || bg_h3_frame_float_on))
#else
#define bg_wide_back_buffer() (hdr.active && bg.wide_targets)
#endif

/* display.dithering, read again when config.toml changes (said in the log
as it does) */
static BOOL bg_dithering(void)
{
	BOOL on;

	if (bg.dithering_read_at == config_changes() + 1)
		return bg.dithering;
	bg.dithering_read_at = config_changes() + 1;
	on = config_boolean("display.dithering");
	if (on && !bg.deep_targets)
	{
		if (!bg.dithering)
			platform_log("display: dithering asked for, but this renderer draws into no RGBA16 targets, so off");
		on = FALSE;
	}
	else if (on != bg.dithering)
		platform_log("display: dithering %s", on ? "on" : "off");
	bg.dithering = on;
	return on;
}

/* whether the back buffer is RGBA16: display.dithering's, where it is not
RGBA16F already (which the present dithers as it is). Its 16 bits a
channel clip at white as the Xbox's 8 do, so the picture is the same, only
finer, until the present puts it on the window's steps (bg_blit) */
#define bg_deep_back_buffer() (!bg_wide_back_buffer() && bg_dithering())

/* a color target's format: RGBA16F (wide), RGBA16 (deep) or BGRA8 */
#define bg_color_format(wide, deep) \
	((wide) ? BGFX_TEXTURE_FORMAT_RGBA16F : (deep) ? BGFX_TEXTURE_FORMAT_RGBA16 : BGFX_TEXTURE_FORMAT_BGRA8)
#define bg_target_format(target) bg_color_format((target)->wide, (target)->deep)

/* display.anti_aliasing's multisampling, as the OpenGL path's (its
render_target_multisample): the samples a pixel of the screen's targets, or
0. Such a target's bgfx texture is made with that many samples: bgfx draws
into a multisampled texture of its own and resolves it into the target's
texture at the end of each view, so what samples or copies the target reads
the resolved pixels. Every target at the screen's size is multisampled, the
back buffer, its depth buffer and what is drawn with them (a frame
buffer's attachments have the same samples). A change of the setting
between frames makes new targets (bg_target_get's key), cleared once as
any new one. Supersampling is the screen's size (screen_mode_choose);
FXAA and SMAA are passes over the 3D view (bg_anti_alias). */
static int bg_screen_samples(void)
{
	static int unsupported;
	const bgfx_caps_t *caps;
	int samples;

	if (anti_aliasing() != _anti_aliasing_msaa)
		return 0;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a Halo 3 level's frame pass reads the depth buffer, and only Metal
	resolves a multisampled one's samples: h3_frame_bgfx.inl) */
	if (bg_h3_frame_float_on && (bg_vulkan || bg_d3d11 || bg_gl))
	{
		static BOOL said;

		if (!said)
			platform_log("anti-aliasing: no multisampling on a Halo 3 level with this renderer: its frame pass reads the "
				"depth buffer, which bgfx cannot read multisampled here");
		said = TRUE;
		return 0;
	}
#endif
	/* (display.hdr's back buffer, where the device cannot resolve it:
	bg_d3d11_formats) */
	if (bg_wide_back_buffer() && bg.wide_msaa_refused)
	{
		static BOOL said;

		if (!said)
			platform_log("anti-aliasing: no multisampling while HDR is on: this GPU's Direct3D 11 cannot resolve "
				"RGBA16F's samples");
		said = TRUE;
		return 0;
	}
	/* (nor where the HDR check saw the 3D view black with it: bg_hdr_probe_read) */
	if (bg_wide_back_buffer() && bg.hdr_msaa_black)
		return 0;
	samples = anti_aliasing_values[anti_aliasing_value].samples;
	caps = bgfx_get_caps();
	/* (the most samples up to the setting's that both the color and the
	depth targets have: bgfx's bit for each count) */
	for (; samples >= 2; samples /= 2)
	{
		uint32_t bit = samples >= 16 ? BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA_X16 :
			samples >= 8 ? BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA_X8 :
			samples >= 4 ? BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA_X4 : BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA_X2;

		if ((caps->formats[bg_color_format(bg_wide_back_buffer(), bg_deep_back_buffer())] & bit) &&
			(caps->formats[bg.depth_format] & bit))
			break;
	}
	if (samples < 2)
	{
		if (!unsupported++)
			platform_log("anti-aliasing: bgfx's renderer has no multisampled targets, so none");
		return 0;
	}
	if (samples != anti_aliasing_values[anti_aliasing_value].samples && !unsupported++)
		platform_log("anti-aliasing: bgfx's renderer has %dx multisampling at most here", samples);
	return samples;
}

/* a target's texture flags; a multisampled depth buffer is write-only
(nothing samples it, and bgfx makes no frame buffer of one it would have to
resolve) */
static uint64_t bg_samples_flags(int samples, BOOL depth)
{
	uint64_t flags;

	switch (samples)
	{
	case 2: flags = BGFX_TEXTURE_RT_MSAA_X2; break;
	case 4: flags = BGFX_TEXTURE_RT_MSAA_X4; break;
	case 8: flags = BGFX_TEXTURE_RT_MSAA_X8; break;
	default: return BGFX_TEXTURE_RT;
	}
	return depth ? flags | BGFX_TEXTURE_RT_WRITE_ONLY : flags;
}

static struct bg_target **bg_target_bucket(DWORD data)
{
	return &bg.targets[((data >> 12) ^ (data >> 20)) % BG_TARGET_BUCKETS];
}

/* the screen's multisampled depth buffer made readable, not write-only
(bg_samples_flags): OpenSauce's post-processing reads it for its G-buffer
(opensauce_postprocess_bgfx.inl), which asks for it on a map that draws
some and lets it go as the map unloads. bgfx resolves its samples to one
on every renderer: bgpp_depth_readable_ask */
static BOOL bg_depth_readable;

static struct bg_target *bg_target_get(const D3DSurface *surface)
{
	struct bg_target *entry;
	unsigned long width, height;
	float scale[2] = { 1.0f, 1.0f };
	BOOL depth, wide = FALSE, deep = FALSE, readable;
	int samples = 0;

	if (!surface || !surface->Data)
		return NULL;
	surface_dimensions(surface, &width, &height, &depth);
	/* the screen's targets are drawn at the screen's scale, the secondary
	target at the 3D view's pixels with its samples (it is drawn with the
	back buffer's depth buffer, and a frame buffer is one size:
	render_target_scale), and the shadow maps at display.shadow_resolution's */
	if (width == (unsigned long)halo_screen_width() && height == SCREEN_HEIGHT)
	{
		scale[0] = screen_scale[0];
		scale[1] = screen_scale[1];
		samples = bg_screen_samples();
		/* (display.hdr: the back buffer with room above white) */
		wide = !depth && bg_wide_back_buffer() && surface->Data == device.back_buffer.Data;
		/* (display.dithering: finer than the window) */
		deep = !depth && !wide && bg_deep_back_buffer() && surface->Data == device.back_buffer.Data;
	}
	else if (!depth && width == SECONDARY_TARGET_WIDTH && height == SECONDARY_TARGET_HEIGHT)
	{
		render_target_scale(_render_target_secondary, scale);
		samples = bg_screen_samples();
	}
	else if (!depth && surface_is_shadow_map(surface))
	{
		scale[0] = (float)halo_shadow_map_scale();
		scale[1] = scale[0];
	}
	readable = depth && samples > 1 && bg_depth_readable;
	for (entry = *bg_target_bucket(surface->Data); entry; entry = entry->next)
	{
		/* (one bgfx would not make is kept, so it is asked for once, and is
		no target: what would draw into it is left out) */
		if (entry->data == surface->Data && entry->width == width && entry->height == height && entry->depth == depth &&
			entry->scale[0] == scale[0] && entry->scale[1] == scale[1] && entry->samples == samples &&
			entry->wide == wide && entry->deep == deep && entry->readable == readable)
			return BGFX_HANDLE_IS_VALID(entry->texture) ? entry : NULL;
	}
	entry = calloc(1, sizeof(*entry));
	entry->data = surface->Data;
	entry->width = width;
	entry->height = height;
	entry->depth = depth;
	entry->scale[0] = scale[0];
	entry->scale[1] = scale[1];
	entry->samples = samples;
	entry->wide = wide;
	entry->deep = deep;
	entry->readable = readable;
	entry->kind = (unsigned char)(!depth && surface->Data == device.back_buffer.Data &&
		width == (unsigned long)halo_screen_width() && height == SCREEN_HEIGHT ? _bg_target_back_buffer :
		width == (unsigned long)halo_screen_width() && height == SCREEN_HEIGHT ? _bg_target_screen :
		!depth && width == SECONDARY_TARGET_WIDTH && height == SECONDARY_TARGET_HEIGHT ? _bg_target_screen :
		_bg_target_plain);
	entry->pixel_width = (unsigned long)(width * scale[0] + 0.5f);
	entry->pixel_height = (unsigned long)(height * scale[1] + 0.5f);
	entry->texture = bgfx_create_texture_2d((uint16_t)entry->pixel_width, (uint16_t)entry->pixel_height, false, 1,
		depth ? bg.depth_format : bg_color_format(wide, deep),
		bg_samples_flags(samples, depth && !readable) | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
	/* (cleared once: what a new target holds is undefined) */
	entry->fresh = TRUE;
	entry->next = *bg_target_bucket(entry->data);
	*bg_target_bucket(entry->data) = entry;
	if (!BGFX_HANDLE_IS_VALID(entry->texture))
	{
		platform_log("bgfx: a %lux%lu %s target (%d samples) cannot be made, so it is not drawn", entry->pixel_width,
			entry->pixel_height, depth ? "depth" : "color", samples);
		return NULL;
	}
	return entry;
}

/* the back buffer's size in the game's units and in pixels, for the menus'
pointer (ui_point_view_get); FALSE before there is one */
static BOOL bg_back_buffer_size(int *width, int *height, int *pixel_width, int *pixel_height)
{
	struct bg_target *back_buffer = bg.ready ? bg_target_get(&device.back_buffer) : NULL;

	if (!back_buffer)
		return FALSE;
	*width = (int)back_buffer->width;
	*height = (int)back_buffer->height;
	*pixel_width = (int)back_buffer->pixel_width;
	*pixel_height = (int)back_buffer->pixel_height;
	return TRUE;
}

/* the color target last drawn into at this address, or NULL */
static struct bg_target *bg_target_find(DWORD data)
{
	struct bg_target *entry, *best = NULL;

	for (entry = *bg_target_bucket(data); entry; entry = entry->next)
	{
		if (entry->data == data && !entry->depth && entry->last_rendered &&
			(!best || entry->last_rendered > best->last_rendered))
			best = entry;
	}
	return best;
}

static bgfx_frame_buffer_handle_t bg_framebuffer_get(struct bg_target *color, struct bg_target *depth)
{
	uint16_t color_index = color ? color->texture.idx : UINT16_MAX, depth_index = depth ? depth->texture.idx : UINT16_MAX;
	struct bg_framebuffer *entry;
	bgfx_texture_handle_t attachments[2];
	uint8_t count = 0;

	for (entry = bg.framebuffers; entry; entry = entry->next)
	{
		if (entry->color == color_index && entry->depth == depth_index)
			return entry->handle;
	}
	/* (bg_target_get gives only targets with a texture; one without is
	left out all the same, as bgfx reads its texture by the handle) */
	if (color && BGFX_HANDLE_IS_VALID(color->texture))
		attachments[count++] = color->texture;
	if (depth && BGFX_HANDLE_IS_VALID(depth->texture))
		attachments[count++] = depth->texture;
	if (!count)
		return (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	entry = calloc(1, sizeof(*entry));
	entry->color = color_index;
	entry->depth = depth_index;
	entry->handle = bgfx_create_frame_buffer_from_handles(count, attachments, false);
	if (!BGFX_HANDLE_IS_VALID(entry->handle))
		bg_log_once("a frame buffer bgfx would not make");
	else
		bg_msaa_frame_buffer_samples(entry->handle, color ? color->samples : depth->samples);
	entry->next = bg.framebuffers;
	bg.framebuffers = entry;
	return entry->handle;
}

/* the targets' frame buffer bound (bind_targets'); FALSE if there is
nothing to draw into */
static BOOL bg_bind_targets(BOOL *has_depth)
{
	struct bg_target *color = bg_target_get(device.render_target);
	struct bg_target *depth = bg_target_get(device.depth_stencil);

	if (depth && !depth->depth)
		depth = NULL;
	if (color && depth && (color->pixel_width != depth->pixel_width || color->pixel_height != depth->pixel_height))
	{
		/* (bgfx's frame buffers are one size) */
		bg_log_once("a depth buffer of another size than its target");
		depth = NULL;
	}
	if (color && depth && color->samples != depth->samples)
	{
		/* (nor of other samples) */
		bg_log_once("a depth buffer of other samples than its target");
		depth = NULL;
	}
	if (!color && !depth)
		return FALSE;
	if (color)
	{
		color->last_rendered = device.frame + 1;
		color->written = ++bg.write_serial;
	}
	bg.target_color = color;
	bg.target_depth = depth;
	bg.target_scale[0] = color ? color->scale[0] : depth->scale[0];
	bg.target_scale[1] = color ? color->scale[1] : depth->scale[1];
	bg.target_width = color ? color->pixel_width : depth->pixel_width;
	bg.target_height = color ? color->pixel_height : depth->pixel_height;
	bg.target_samples = color ? color->samples : depth->samples;
	bg.framebuffer = bg_framebuffer_get(color, depth);
	/* (one bgfx would not make: nothing is drawn, rather than into the
	window) */
	if (!BGFX_HANDLE_IS_VALID(bg.framebuffer))
		return FALSE;
	if ((color && color->fresh) || (depth && depth->fresh))
	{
		unsigned short rect[4] = { 0, 0, (unsigned short)bg.target_width, (unsigned short)bg.target_height };
		uint16_t clear = (uint16_t)((color && color->fresh ? BGFX_CLEAR_COLOR : 0) |
			(depth && depth->fresh ? BGFX_CLEAR_DEPTH | (bg.depth_stencil ? BGFX_CLEAR_STENCIL : 0) : 0));

		bg_view_set(bg.framebuffer, rect, TRUE);
		bgfx_set_view_clear(bg.view, clear, 0x000000ff, 1.0f, 0);
		bgfx_touch(bg.view);
		bg.view_used = TRUE;
		if (color)
			color->fresh = FALSE;
		if (depth)
			depth->fresh = FALSE;
	}
	*has_depth = depth != NULL;
	return TRUE;
}

/* a rectangle of the bound targets' units in their pixels, clipped to them */
static BOOL bg_target_rect(float x, float y, float width, float height, unsigned short rect[4])
{
	long x0 = scaled_pixel(x, bg.target_scale[0]);
	long y0 = scaled_pixel(y, bg.target_scale[1]);
	long x1 = scaled_pixel(x + width, bg.target_scale[0]);
	long y1 = scaled_pixel(y + height, bg.target_scale[1]);

	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	x1 = x1 > (long)bg.target_width ? (long)bg.target_width : x1;
	y1 = y1 > (long)bg.target_height ? (long)bg.target_height : y1;
	if (x1 <= x0 || y1 <= y0)
		return FALSE;
	rect[0] = (unsigned short)x0;
	rect[1] = (unsigned short)y0;
	rect[2] = (unsigned short)(x1 - x0);
	rect[3] = (unsigned short)(y1 - y0);
	return TRUE;
}

/* the levels of a texture the game renders one at a time, in one mipmapped
texture (mip_composite_get's), a render target drawn into level by level
before the draw that samples it sets any state (bg_composite_fill). The
levels the game did not render come from the last one it did, each made in
a target of its own first; the OpenGL path has the driver make them. (A
bgfx blit into the texture is not used: on Metal, a draw in the same frame
sampled the texture as it was before the blit.) The target of the first
level alone when the texture cannot be made, or filling it failed. */
static struct bg_composite *bg_composite_find(const struct xgpu_texture_description *description, DWORD data,
	struct bg_target *first, struct bg_target *targets[BG_COMPOSITE_LEVELS], unsigned long *full,
	unsigned long *rendered)
{
	struct bg_composite *composite;
	unsigned long level, size;

	*full = 1;
	*rendered = 0;
	for (size = description->width > description->height ? description->width : description->height; size > 1; size >>= 1)
		(*full)++;
	if (*full > BG_COMPOSITE_LEVELS || description->levels < 2)
		return NULL;
	for (level = 0; level < *full; level++)
	{
		unsigned long width = description->width >> level ? description->width >> level : 1;
		unsigned long height = description->height >> level ? description->height >> level : 1;

		targets[level] = level ? bg_target_find(data + xgpu_texture_level_offset(description, level)) : first;
		if (!targets[level] || targets[level]->width != width || targets[level]->height != height ||
			targets[level]->pixel_width != width || targets[level]->pixel_height != height)
			break;
	}
	*rendered = level;
	if (!*rendered)
		return NULL;
	for (composite = bg.composites; composite; composite = composite->next)
	{
		if (composite->data == data && composite->width == description->width && composite->height == description->height)
			break;
	}
	if (!composite)
	{
		composite = calloc(1, sizeof(*composite));
		composite->data = data;
		composite->width = description->width;
		composite->height = description->height;
		composite->levels = *full;
		composite->texture = bgfx_create_texture_2d((uint16_t)description->width, (uint16_t)description->height, true, 1,
			BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		for (level = 0; level < BG_COMPOSITE_LEVELS; level++)
		{
			composite->scratch[level] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
			composite->scratch_framebuffer[level] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
			composite->level_framebuffer[level] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
		}
		composite->next = bg.composites;
		bg.composites = composite;
	}
	/* (one bgfx would not make: the top level alone, as a target without
	its levels above) */
	return BGFX_HANDLE_IS_VALID(composite->texture) ? composite : NULL;
}

/* a texture drawn over a frame buffer of width by height (linear samples at
the pixels' centers: at half the source's size, the box filter), in a view
of its own, the draw's state untouched (nothing of it is set yet); FALSE if
bgfx has no room for it */
static BOOL bg_composite_copy(bgfx_frame_buffer_handle_t framebuffer, unsigned long width, unsigned long height,
	bgfx_texture_handle_t source)
{
	if (!BGFX_HANDLE_IS_VALID(bg.copy) || !BGFX_HANDLE_IS_VALID(bg.full_quad) || !BGFX_HANDLE_IS_VALID(framebuffer) ||
		!BGFX_HANDLE_IS_VALID(source))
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
	}
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	bgfx_set_view_rect(bg.view, 0, 0, (uint16_t)width, (uint16_t)height, 0.0f, 1.0f);
	/* (the next draw's view is a new one: bg_view_set) */
	bg.view_framebuffer = framebuffer;
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], source, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.copy, 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
	return TRUE;
}

/* the frame buffer of one level of the composite, made the first time */
static bgfx_frame_buffer_handle_t bg_composite_level_framebuffer(struct bg_composite *composite, unsigned long level)
{
	if (!BGFX_HANDLE_IS_VALID(composite->level_framebuffer[level]))
	{
		bgfx_attachment_t attachment;

		bgfx_attachment_init(&attachment, composite->texture, BGFX_ACCESS_WRITE, 0, 1, (uint16_t)level, 0);
		composite->level_framebuffer[level] = bgfx_create_frame_buffer_from_attachment(1, &attachment, false);
	}
	return composite->level_framebuffer[level];
}

/* a level below the game's made of the one above it, in a target of its own
(the composite's own levels are not sampled while one of them is drawn) */
static bgfx_texture_handle_t bg_composite_scratch(struct bg_composite *composite, unsigned long level,
	bgfx_texture_handle_t above)
{
	unsigned long width = composite->width >> level ? composite->width >> level : 1;
	unsigned long height = composite->height >> level ? composite->height >> level : 1;

	if (!BGFX_HANDLE_IS_VALID(composite->scratch[level]))
	{
		composite->scratch[level] = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1,
			BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (BGFX_HANDLE_IS_VALID(composite->scratch[level]))
			composite->scratch_framebuffer[level] = bgfx_create_frame_buffer_from_handles(1, &composite->scratch[level], false);
	}
	if (!bg_composite_copy(composite->scratch_framebuffer[level], width, height, above))
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	return composite->scratch[level];
}

/* the composite of a render target texture with levels brought up to date,
before a draw that samples it sets any state: the game's levels copied, the
rest drawn (bg_composite_downsample) and copied */
static void bg_composite_fill(const struct xgpu_texture_description *description, DWORD data, struct bg_target *first)
{
	struct bg_target *targets[BG_COMPOSITE_LEVELS];
	struct bg_composite *composite;
	unsigned long level, full, rendered;
	BOOL changed = FALSE;

	composite = bg_composite_find(description, data, first, targets, &full, &rendered);
	if (!composite)
		return;
	/* (again only once a level was drawn into since) */
	for (level = 0; level < rendered; level++)
	{
		if (composite->sources[level] != targets[level]->texture.idx || composite->written[level] != targets[level]->written)
			changed = TRUE;
	}
	if (!changed && rendered == composite->rendered && composite->filled)
	{
		composite->filled_frame = bg.frame;
		return;
	}
	composite->filled_frame = bg.frame;
	composite->filled = FALSE;
	composite->rendered = rendered;
	for (level = 0; level < full; level++)
	{
		unsigned long width = composite->width >> level ? composite->width >> level : 1;
		unsigned long height = composite->height >> level ? composite->height >> level : 1;
		bgfx_texture_handle_t source;

		if (level < rendered)
		{
			composite->sources[level] = targets[level]->texture.idx;
			composite->written[level] = targets[level]->written;
			source = targets[level]->texture;
		}
		else
		{
			source = bg_composite_scratch(composite, level,
				level - 1 < rendered ? targets[level - 1]->texture : composite->scratch[level - 1]);
		}
		if (!bg_composite_copy(bg_composite_level_framebuffer(composite, level), width, height, source))
			return;
	}
	composite->filled = TRUE;
}

/* the stages' render target textures with levels, filled before the draw
(bg_bind_textures' conditions) */
static void bg_composites_prepare(void)
{
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		D3DBaseTexture *texture = device.textures[stage];
		unsigned long mode = stage_texture_mode(stage);
		struct xgpu_texture_description description;
		struct bg_target *target;

		if (!texture || !texture->Data || mode == 0 || mode == 0x04 || mode == 0x05 || mode == 0x11)
			continue;
		xgpu_texture_describe(texture->Format, texture->Size, &description);
		if (description.linear || description.cube_map || description.levels < 2)
			continue;
		target = bg_target_find(texture->Data);
		if (target && target->width == description.width && target->height == description.height)
			bg_composite_fill(&description, texture->Data, target);
	}
}

static bgfx_texture_handle_t bg_composite_get(const struct xgpu_texture_description *description, DWORD data,
	struct bg_target *first, BOOL *mipmapped)
{
	struct bg_target *targets[BG_COMPOSITE_LEVELS];
	struct bg_composite *composite;
	unsigned long full, rendered;

	*mipmapped = FALSE;
	composite = bg_composite_find(description, data, first, targets, &full, &rendered);
	if (!composite || !composite->filled || composite->filled_frame != bg.frame)
		return first->texture;
	*mipmapped = TRUE;
	return composite->texture;
}

/* ---------- textures */

static unsigned long bg_palette_hash(const D3DCOLOR *palette)
{
	return palette ? (unsigned long)bg_hash(palette, 256 * sizeof(D3DCOLOR), 14695981039346656037ULL) | 1 : 0;
}

static unsigned long bg_level_dimension(unsigned long base, unsigned long level)
{
	unsigned long value = base >> level;

	return value ? value : 1;
}

/* a level of 32-bit texels box-filtered to half its size (or the source's
smaller dimension kept at 1) */
static void bg_downsample(const unsigned char *source, unsigned long width, unsigned long height, unsigned char *out)
{
	unsigned long out_width = width > 1 ? width / 2 : 1, out_height = height > 1 ? height / 2 : 1, x, y, channel;

	for (y = 0; y < out_height; y++)
	{
		for (x = 0; x < out_width; x++)
		{
			unsigned long x0 = x * 2 < width ? x * 2 : width - 1, x1 = x * 2 + 1 < width ? x * 2 + 1 : x0;
			unsigned long y0 = y * 2 < height ? y * 2 : height - 1, y1 = y * 2 + 1 < height ? y * 2 + 1 : y0;

			for (channel = 0; channel < 4; channel++)
				out[(y * out_width + x) * 4 + channel] = (unsigned char)((source[(y0 * width + x0) * 4 + channel] +
					source[(y0 * width + x1) * 4 + channel] + source[(y1 * width + x0) * 4 + channel] +
					source[(y1 * width + x1) * 4 + channel] + 2) / 4);
		}
	}
}

/* a Halo PC texture whose channels are read from other places than they are
stored: its texels are moved here, as they are decoded, to where the OpenGL
path's texture swizzle reads them (xbox_textures.c's upload); bgfx has no
swizzle of its own. A DXT one is decoded for it */
static BOOL bg_texture_unpacked(const struct xgpu_texture_description *description)
{
	return description->pc_multipurpose;
}

/* a level's 32-bit ARGB texels (0xAARRGGBB) with their channels where the
shaders read them: a Halo PC multipurpose map's blue, green, alpha and red as
red, green, blue and alpha (D3DCOMMON_PORT_PC_MULTIPURPOSE). A Halo PC HUD
meter's are left where they are: the meter shader reads them there, and a
static element drawing the same bitmap needs them as they are */
static void bg_texture_channels(const struct xgpu_texture_description *description, unsigned int *texels,
	unsigned long count)
{
	unsigned long index;

	for (index = 0; index < count; index++)
	{
		unsigned int texel = texels[index];
		unsigned int alpha = texel >> 24, red = (texel >> 16) & 0xff, green = (texel >> 8) & 0xff, blue = texel & 0xff;

		if (description->pc_multipurpose)
			texels[index] = (red << 24) | (blue << 16) | (green << 8) | alpha;
	}
}

/* a level as 32-bit texels, a DXT one decoded (bg_texture_unpacked's); a BC7
one by the OpenGL upload's decoder, which the DXT one refuses */
static BOOL bg_texture_decode(const struct xgpu_texture_description *description, unsigned long level,
	const unsigned char *source, const D3DCOLOR *palette, unsigned long *destination)
{
	if (description->compressed && xgpu_texture_dxt(description))
		return xgpu_texture_dxt_decode_level(description, level, source, destination);
	return xgpu_texture_decode_level(description, level, source, palette, destination);
}

/* a mipmapped texture made with only the levels it has: bgfx's own makers give
every level down to 1x1, so it is made from a DDS header, whose level count
bgfx keeps (and the pixels then set as any texture's). Sampling stops at the
last level then, as the OpenGL path's GL_TEXTURE_MAX_LEVEL has it (the Xbox's
DXT textures stop at 4x4; levels below that made up of the last one's blocks
were mostly its transparent corner, and alpha-tested leaves vanished at a
distance). A BC7 one's header has Direct3D 10's part after it (DXGI's
BC7_UNORM, 98), which the four-character code DX10 says is there. The levels
follow the header, zero, as many bytes as bimg reads for them (it asserts
past the end of a header alone); the pixels are set after */
static bgfx_texture_handle_t bg_texture_levels_create(const struct xgpu_texture_description *description, int dxt,
	unsigned long levels)
{
	BOOL volume = description->depth > 1;
	unsigned long header_size = dxt == 7 ? 148 : 128, data = 0, level;
	const bgfx_memory_t *memory;
	uint32_t *header;

	for (level = 0; level < levels; level++)
	{
		unsigned long width = bg_level_dimension(description->width, level);
		unsigned long height = bg_level_dimension(description->height, level);
		unsigned long depth = volume ? bg_level_dimension(description->depth, level) : 1;

		/* (a compressed level in 4x4 blocks of 8 bytes, BC1's, or 16) */
		data += dxt ? ((width + 3) / 4) * ((height + 3) / 4) * depth * (dxt == 1 ? 8 : 16) : width * height * depth * 4;
	}
	data *= description->cube_map ? 6 : 1;
	memory = bgfx_alloc((uint32_t)(header_size + data));
	header = (uint32_t *)memory->data;
	memset(memory->data, 0, header_size + data);
	header[0] = 0x20534444; /* "DDS " */
	header[1] = 124;
	/* (caps, height, width, pixel format, level count, depth) */
	header[2] = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | (volume ? 0x800000 : 0);
	header[3] = (uint32_t)description->height;
	header[4] = (uint32_t)description->width;
	header[6] = volume ? (uint32_t)description->depth : 0;
	header[7] = (uint32_t)levels;
	header[19] = 32;
	if (dxt)
	{
		header[20] = 0x4; /* a four-character code */
		/* "DXT1", "DXT3", "DXT5", or "DX10" and its part (BC7_UNORM, a 2D or
		3D texture, a cube map's flag, one in the array) */
		header[21] = dxt == 1 ? 0x31545844 : dxt == 3 ? 0x33545844 : dxt == 7 ? 0x30315844 : 0x35545844;
		if (dxt == 7)
		{
			header[32] = 98;
			header[33] = volume ? 4 : 3;
			header[34] = description->cube_map ? 0x4 : 0;
			header[35] = 1;
		}
	}
	else
	{
		/* (A8R8G8B8: bgfx's BGRA8) */
		header[20] = 0x40 | 0x1;
		header[22] = 32;
		header[23] = 0x00ff0000;
		header[24] = 0x0000ff00;
		header[25] = 0x000000ff;
		header[26] = 0xff000000;
	}
	/* (a texture, with levels; a whole cube map, or a volume) */
	header[27] = 0x1000 | 0x400000 | 0x8;
	header[28] = description->cube_map ? 0x200 | 0xfc00 : volume ? 0x200000 : 0;
	/* (Direct3D 11: bgfx makes a texture given its pixels at the start
	D3D11_USAGE_IMMUTABLE unless it is a blit's destination, and the pixels
	set after, by bgfx_update_texture_*, never land: every mipmapped texture
	stayed the zeros here, and the world drew black but for its fog, #2205) */
	return bgfx_create_texture(memory, BGFX_TEXTURE_NONE | (bg_d3d11 && !bg_d3d12 ? BGFX_TEXTURE_BLIT_DST : 0) |
		(description->cube_map || volume ? 0 : BGFX_SAMPLER_NONE), 0, NULL);
}

static void bg_texture_upload(struct bg_texture *entry, const unsigned char *base, const D3DCOLOR *palette)
{
	struct xgpu_texture_description *description = &entry->description;
	BOOL unpacked = bg_texture_unpacked(description);
	int dxt = description->compressed ? xgpu_texture_dxt(description) : 0;
	unsigned long levels = description->levels ? description->levels : 1, level, face;
	BOOL volume = description->depth > 1;
	BOOL bc7 = description->compressed && xgpu_texture_bc7(description);

	/* a BC7 one (a Custom Edition map's bitmap in MCC's high-quality
	compression) is sent as BC7 where the backend samples it, and decoded
	by the OpenGL upload's decoder where it doesn't. A Halo PC multipurpose
	map is decoded too, so its texels are where a later move of its
	channels can reach them (bg_texture_channels, as OpenGL's swizzle moves
	them). A Halo PC HUD meter's channels stay where they are: the meter
	shader reads them there (rasterizer_xbox_dynavobgeom.c) */
	if (bc7)
	{
		uint16_t wanted = volume ? BGFX_CAPS_FORMAT_TEXTURE_3D : description->cube_map ? BGFX_CAPS_FORMAT_TEXTURE_CUBE :
			BGFX_CAPS_FORMAT_TEXTURE_2D;

		if (!description->pc_multipurpose &&
			(bgfx_get_caps()->formats[BGFX_TEXTURE_FORMAT_BC7] & wanted))
			dxt = 7;
	}
	else if (description->compressed && !dxt)
	{
		bg_log_once("compressed textures other than DXT and BC7");
		entry->failed = TRUE;
		return;
	}
	/* (a texture made the other way for the pixels here before: made again) */
	if (entry->created && entry->unpacked != unpacked)
	{
		bgfx_destroy_texture(entry->texture);
		entry->created = FALSE;
	}
	if (unpacked)
		dxt = 0;
	if (!entry->created)
	{
		bgfx_texture_format_t format = dxt == 1 ? BGFX_TEXTURE_FORMAT_BC1 : dxt == 3 ? BGFX_TEXTURE_FORMAT_BC2 :
			dxt == 5 ? BGFX_TEXTURE_FORMAT_BC3 : dxt == 7 ? BGFX_TEXTURE_FORMAT_BC7 : BGFX_TEXTURE_FORMAT_BGRA8;

		if (levels > 1)
			entry->texture = bg_texture_levels_create(description, dxt, levels);
		else if (volume)
			entry->texture = bgfx_create_texture_3d((uint16_t)description->width, (uint16_t)description->height,
				(uint16_t)description->depth, FALSE, format, BGFX_TEXTURE_NONE, NULL, 0);
		else if (description->cube_map)
			entry->texture = bgfx_create_texture_cube((uint16_t)description->width, FALSE, 1, format,
				BGFX_TEXTURE_NONE, NULL, 0);
		else
			entry->texture = bgfx_create_texture_2d((uint16_t)description->width, (uint16_t)description->height,
				FALSE, 1, format, BGFX_TEXTURE_NONE | BGFX_SAMPLER_NONE, NULL, 0);
		if (!BGFX_HANDLE_IS_VALID(entry->texture))
		{
			if (!entry->retry_frame)
				platform_log("bgfx: a %lux%lu texture cannot be made; tried again in a moment", description->width,
					description->height);
			/* (uploaded again at the retry: bg_texture_get) */
			entry->retry_frame = bg.frame + BG_RETRY_FRAMES;
			entry->generation = 0;
			return;
		}
		entry->retry_frame = 0;
		entry->created = TRUE;
		entry->unpacked = unpacked;
		entry->mipmapped = levels > 1;
	}
	for (face = 0; face < (description->cube_map ? 6UL : 1UL); face++)
	for (level = 0; level < levels; level++)
	{
		unsigned long width = bg_level_dimension(description->width, level);
		unsigned long height = bg_level_dimension(description->height, level);
		unsigned long depth = volume ? bg_level_dimension(description->depth, level) : 1;
		const unsigned char *source = base + face * xgpu_texture_face_size(description) +
			xgpu_texture_level_offset(description, level);
		const bgfx_memory_t *memory;

		/* (Halo PC's cube map: its levels one after another, each the six
		faces', the second and third swapped; xbox_textures.c's upload) */
		if (description->pc_layout && description->cube_map)
			source = base + xgpu_texture_level_offset(description, level) * 6 +
				(face == 1 ? 2 : face == 2 ? 1 : face) * xgpu_texture_level_bytes(description, level);

		if (dxt)
		{
			memory = bgfx_copy(source, (uint32_t)xgpu_texture_level_bytes(description, level));
		}
		else
		{
			memory = bgfx_alloc((uint32_t)(width * height * depth * 4));
			if (!bg_texture_decode(description, level, source, palette, (unsigned long *)memory->data))
				memset(memory->data, 0, width * height * depth * 4);
			if (unpacked)
				bg_texture_channels(description, (unsigned int *)memory->data, width * height * depth);
		}
		if (volume)
			bgfx_update_texture_3d(entry->texture, (uint8_t)level, 0, 0, 0, (uint16_t)width, (uint16_t)height,
				(uint16_t)depth, memory);
		else if (description->cube_map)
			bgfx_update_texture_cube(entry->texture, 0, (uint8_t)face, (uint8_t)level, 0, 0, (uint16_t)width,
				(uint16_t)height, memory, UINT16_MAX);
		else
			bgfx_update_texture_2d(entry->texture, 0, (uint8_t)level, 0, 0, (uint16_t)width, (uint16_t)height, memory,
				UINT16_MAX);
	}
}

/* ---------- MCC maps' textures (mcc_texture_bridge.c): their pixels are
immutable allocations outside the Xbox's memory, behind headers whose Data
names nothing, so they are found by the header itself and uploaded once (for
each palette a paletted one is drawn with) */

#if !defined(HALO_MCC) || HALO_MCC
#define BG_MCC_TEXTURE_BUCKETS 512

struct bg_mcc_texture
{
	struct bg_mcc_texture *next;
	const DWORD *resource;
	unsigned long palette_hash;
	struct bg_texture texture;
};

static struct bg_mcc_texture *bg_mcc_textures[BG_MCC_TEXTURE_BUCKETS];

static unsigned long bg_mcc_bucket(const DWORD *resource)
{
	return (unsigned long)((((uintptr_t)resource >> 4) * 2654435761UL) % BG_MCC_TEXTURE_BUCKETS);
}

/* an MCC header's texture, as bg_texture_get's (override: its high-res HUD
stand-in, or -1); -1 if resource is not an MCC texture's header */
static int bg_mcc_texture_get(const DWORD *resource, const D3DCOLOR *palette,
	struct xgpu_texture_description *description, bgfx_texture_handle_t *handle, BOOL *mipmapped, long *override)
{
	struct xgpu_texture_description source;
	const void *pixels;
	unsigned long bytes, hash;
	long hud_asset;
	struct bg_mcc_texture *entry;

	if (!xgpu_mcc_texture_source(resource, &source, &pixels, &bytes, &hud_asset))
		return -1;
	*description = source;
	*override = -1;
	if (hud_asset >= 0 && config_boolean("display.high_res_hud"))
	{
		unsigned long levels;

		if (hud_hires_override_texture(hud_asset, &levels))
		{
			*override = hud_asset;
			return TRUE;
		}
	}
	hash = source.format == 0x0b ? bg_palette_hash(palette) : 0;
	for (entry = bg_mcc_textures[bg_mcc_bucket(resource)]; entry; entry = entry->next)
	{
		if (entry->resource == resource && entry->palette_hash == hash)
			break;
	}
	if (!entry)
	{
		entry = calloc(1, sizeof(*entry));
		if (!entry)
		{
			xgpu_mcc_texture_failed(&source, "no memory for the bgfx renderer's copy");
			return FALSE;
		}
		entry->resource = resource;
		entry->palette_hash = hash;
		entry->texture.description = source;
		entry->texture.override = -1;
		entry->next = bg_mcc_textures[bg_mcc_bucket(resource)];
		bg_mcc_textures[bg_mcc_bucket(resource)] = entry;
		bg_texture_upload(&entry->texture, (const unsigned char *)pixels, palette);
		if (entry->texture.failed || !entry->texture.created)
		{
			entry->texture.failed = TRUE;
			xgpu_mcc_texture_failed(&source, "the bgfx renderer could not make it");
		}
	}
	if (entry->texture.failed)
		return FALSE;
	*handle = entry->texture.texture;
	*mipmapped = entry->texture.mipmapped;
	return TRUE;
}

/* an MCC header going with its map (xgpu_mcc_texture_unbind): its copies */
static void bg_mcc_texture_forget(const DWORD *resource)
{
	struct bg_mcc_texture **link = &bg_mcc_textures[bg_mcc_bucket(resource)];

	while (*link)
	{
		struct bg_mcc_texture *entry = *link;

		if (entry->resource != resource)
		{
			link = &entry->next;
			continue;
		}
		*link = entry->next;
		if (entry->texture.created && bg.ready)
			bgfx_destroy_texture(entry->texture.texture);
		free(entry);
	}
}
#else
#define bg_mcc_texture_get(a0, a1, a2, a3, a4, a5) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (void)sizeof(a4), (void)sizeof(a5), -1)
static void bg_mcc_texture_forget(const DWORD *resource)
{
	(void)resource;
}
#endif

/* a stage's texture (xgpu_texture_get's), uploaded again when its pages have
been written; FALSE if it cannot be drawn yet */
static BOOL bg_texture_get(const DWORD *resource, const D3DCOLOR *palette, struct xgpu_texture_description *description,
	bgfx_texture_handle_t *handle, BOOL *mipmapped, long *override)
{
	DWORD data = resource[1], format_word = resource[3], size_word = resource[4];
	BOOL palettized = ((format_word & D3DFORMAT_FORMAT_MASK) >> D3DFORMAT_FORMAT_SHIFT) == 0x0b;
	/* (only a palettized texture's pixels depend on the stage's palette: a
	stage keeps the last one set, and hashing its 1 KB for every texture the
	game binds was a third of the game thread's time on bgfx, game issue
	#1802) */
	unsigned long hash = palettized ? bg_palette_hash(palette) : 0;
	unsigned long bucket = (unsigned long)(bg_hash(&data, sizeof(data), bg_hash(&format_word, sizeof(format_word),
		bg_hash(&size_word, sizeof(size_word), 14695981039346656037ULL))) % BG_TEXTURE_BUCKETS);
	struct bg_texture *entry;
	unsigned long generation;
	/* (read before its pages are: a write after it is seen next time) */
	unsigned long watch_serial = memory_watch_serial();

	*override = -1;
	bg_texture_cache_trim();
	for (entry = bg.textures[bucket]; entry; entry = entry->next)
	{
		if (entry->data == data && entry->format_word == format_word && entry->size_word == size_word &&
			entry->palette_hash == hash)
			break;
	}
	if (!entry)
	{
		entry = calloc(1, sizeof(*entry));
		entry->data = data;
		entry->format_word = format_word;
		entry->size_word = size_word;
		entry->palette_hash = hash;
		entry->override = -1;
		xgpu_texture_describe(format_word, size_word, &entry->description);
#ifdef HALO_64BIT
		entry->address = (unsigned int)data | PLATFORM_CONTIGUOUS_BASE; /* an Xbox address */
#else
		entry->address = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(data);
#endif
		entry->size = xgpu_texture_face_size(&entry->description) * (entry->description.cube_map ? 6 : 1);
		entry->next = bg.textures[bucket];
		bg.textures[bucket] = entry;
	}
	*description = entry->description;
	if (entry->failed || !entry->size || (entry->retry_frame && bg.frame < entry->retry_frame))
		return FALSE;
	/* (its pages scanned only once a watched page has been written: a large
	texture's pages were walked for every draw that bound it. The OpenGL
	path's xbox_textures.c keeps it the same way) */
	if (entry->watched_serial && entry->watched_serial == watch_serial)
		generation = entry->watched_generation;
	else
	{
		generation = memory_watch_generation(entry->address, entry->size);
		entry->watched_serial = watch_serial;
		entry->watched_generation = generation;
	}
	if (!entry->generation || generation > entry->generation || entry->override_settings != hud_hires_settings())
	{
		entry->description.pc_layout = (resource[0] & D3DCOMMON_PORT_PC_LAYOUT) != 0;
		entry->description.pc_meter = (resource[0] & D3DCOMMON_PORT_PC_METER) != 0;
		entry->description.pc_multipurpose = (resource[0] & D3DCOMMON_PORT_PC_MULTIPURPOSE) != 0;
		memory_watch_protect(entry->address, entry->size);
		entry->generation = memory_watch_generation(entry->address, entry->size);
		if (!entry->generation)
			entry->generation = 1;
		/* (which bitmap is here may have changed with the pixels, and
		whether it has a high-res stand-in with the settings) */
		entry->override = -1;
		entry->override_settings = hud_hires_settings();
		if (!palettized && !entry->description.cube_map && entry->description.depth == 1)
		{
			unsigned long levels;

			entry->override = hud_hires_override_find(entry->address, entry->description.width,
				entry->description.height, entry->description.levels > 1 ?
				xgpu_texture_level_offset(&entry->description, 1) : xgpu_texture_face_size(&entry->description));
			if (entry->override >= 0 && !hud_hires_override_texture(entry->override, &levels))
				entry->override = -1;
		}
		if (entry->override < 0)
		{
			if (!platform_is_contiguous(xbox_pointer(entry->address)) ||
				!platform_is_contiguous(xbox_pointer(entry->address + entry->size - 1)))
				return FALSE;
			/* (drawn with already this frame: a new texture, so the draws
			before keep the old pixels, as they did on the Xbox) */
			if (entry->created && entry->used_frame == bg.frame)
			{
				bgfx_destroy_texture(entry->texture);
				entry->created = FALSE;
			}
		{
			double start = stats_seconds();

			bg_texture_upload(entry, (const unsigned char *)xbox_pointer(entry->address), palette);
			stats_frame.texture_seconds += stats_seconds() - start;
		}
		}
		*description = entry->description;
	}
	*override = entry->override;
	if (entry->override >= 0)
		return TRUE;
	if (entry->failed || !entry->created)
		return FALSE;
	entry->used_frame = bg.frame;
	*handle = entry->texture;
	*mipmapped = entry->mipmapped;
	return TRUE;
}

/* once a map has loaded (bg_textures_stale), on bgfx's thread: every texture
not drawn with this frame let go (one drawn again is made again from its
pixels) */
static void bg_texture_cache_trim(void)
{
	unsigned long bucket, freed = 0;

	if (!SDL_GetAtomicInt(&bg_textures_stale))
		return;
	SDL_SetAtomicInt(&bg_textures_stale, 0);
	for (bucket = 0; bucket < BG_TEXTURE_BUCKETS; bucket++)
	{
		struct bg_texture **link = &bg.textures[bucket];

		while (*link)
		{
			struct bg_texture *entry = *link;

			if (entry->used_frame == bg.frame)
			{
				link = &entry->next;
				continue;
			}
			*link = entry->next;
			if (entry->created)
			{
				bgfx_destroy_texture(entry->texture);
				freed++;
			}
			free(entry);
		}
	}
	if (freed && bg_telemetry.on)
		platform_log("bgfx telemetry: %lu textures of the last map let go", freed);
}

/* flat: a 2D texture (not a cube or 3D one), the only kind given the
anisotropy display.anisotropic_filtering forces, on the same terms as the
OpenGL path's configure_sampler: mipmapped and filtered, at the setting's
level (bg_reset_flags). */
static uint32_t bg_sampler_flags(int stage, BOOL mipmapped, BOOL hires, BOOL flat)
{
	DWORD *state = D3D__TextureState[stage];
	uint32_t flags = 0;
	int axis;

	if (!hires)
	{
		if (state[D3DTSS_MINFILTER] == D3DTEXF_POINT)
			flags |= BGFX_SAMPLER_MIN_POINT;
		else if (state[D3DTSS_MINFILTER] == D3DTEXF_ANISOTROPIC && state[D3DTSS_MAXANISOTROPY] > 1)
			flags |= BGFX_SAMPLER_MIN_ANISOTROPIC;
		else if (flat && mipmapped && state[D3DTSS_MIPFILTER] != D3DTEXF_NONE && (bg.reset_flags & BGFX_RESET_MAXANISOTROPY))
		{
			/* (a point magnification keeps its own flag: the two together
			name no entry of bgfx's filter table) */
			flags |= BGFX_SAMPLER_MIN_ANISOTROPIC;
			if (state[D3DTSS_MAGFILTER] != D3DTEXF_POINT)
				flags |= BGFX_SAMPLER_MAG_ANISOTROPIC;
		}
		if (state[D3DTSS_MAGFILTER] == D3DTEXF_POINT)
			flags |= BGFX_SAMPLER_MAG_POINT;
	}
	if (!mipmapped || (!hires && state[D3DTSS_MIPFILTER] != D3DTEXF_LINEAR))
		flags |= BGFX_SAMPLER_MIP_POINT;
	for (axis = 0; axis < 3; axis++)
	{
		DWORD mode = state[axis == 0 ? D3DTSS_ADDRESSU : axis == 1 ? D3DTSS_ADDRESSV : D3DTSS_ADDRESSW];
		uint32_t address = mode == D3DTADDRESS_MIRROR ? BGFX_SAMPLER_U_MIRROR :
			mode == D3DTADDRESS_WRAP ? 0 : mode == D3DTADDRESS_BORDER ? BGFX_SAMPLER_U_BORDER : BGFX_SAMPLER_U_CLAMP;

		flags |= address << (axis * 2);
	}
	/* the border color: the nearest of the three Metal has (bg_init's
	palette colors 0 to 2 for the other renderers) */
	{
		DWORD border = state[D3DTSS_BORDERCOLOR];
		unsigned long luminance = ((border >> 16) & 0xff) + ((border >> 8) & 0xff) + (border & 0xff);

		flags |= BGFX_SAMPLER_BORDER_COLOR((border >> 24) < 0x80 ? 0 : luminance >= 3 * 0x80 ? 2 : 1);
	}
	return flags;
}

static bgfx_texture_handle_t bg_texture_named(unsigned int name)
{
	bgfx_texture_handle_t handle;

	handle.idx = (uint16_t)(name - 1);
	return handle;
}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* Halo 3 mode's material passes (h3_materials_bgfx.inl): a stage's texture
drawn from the level's texture store, a pass's textures past the four stages
set on the draw, the vertex shader that hands on a model vertex's light
transfer, and whether a pass's own program may be set now */
static BOOL bg_h3m_stage_texture(int stage, const D3DBaseTexture *texture, bgfx_texture_handle_t *handle);
static void bg_h3m_apply_textures(void);
static struct bg_shader *bg_h3m_vertex_shader(struct vertex_shader_object *program, BOOL immediate);
static BOOL bg_h3m_vertex_extra;
static BOOL bg_h3m_fragment_allowed(void);
static void bg_h3m_install(void);
#endif

/* the stages' textures, and the pixel shader key's part of them
(bind_textures'). They are set on the draw by bg_apply_textures, last thing
before its submit: bgfx keeps what is set only until the next submit, and
binding the targets (a fresh one's clear) or starting a view (its blits)
touches the view, a submit of its own, which dropped them. The draw then
went out with the samplers its shader reads unbound: nothing on NVIDIA,
whose unwritten descriptors read as empty, but a fault on AMD's and Mesa's
drivers, which read whatever the descriptor memory held */
static struct
{
	bgfx_texture_handle_t handle;
	uint32_t flags;
} bg_stage_textures[D3DTSS_MAXSTAGES];

static void bg_apply_textures(void)
{
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		bgfx_set_texture((uint8_t)stage, bg.samplers[stage], bg_stage_textures[stage].handle, bg_stage_textures[stage].flags);
}

static void bg_bind_textures(struct nv2a_pixel_shader_key *key, float texture_scale[4][4])
{
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		D3DBaseTexture *texture = device.textures[stage];
		unsigned long mode = stage_texture_mode(stage);
		struct xgpu_texture_description description;
		bgfx_texture_handle_t handle = bg.blank;
		struct bg_target *target;
		BOOL mipmapped = FALSE, hires = FALSE;

		texture_scale[stage][0] = texture_scale[stage][1] = 1.0f;
		texture_scale[stage][2] = texture_scale[stage][3] = 1.0f;
		if (!texture || !texture->Data || mode == 0 || mode == 0x04 || mode == 0x05 || mode == 0x11)
		{
			key->sampler_type[stage] = mode == 0x11 ? _xgpu_sampler_2d : _xgpu_sampler_none;
			bg_stage_textures[stage].handle = bg.blank;
			bg_stage_textures[stage].flags = UINT32_MAX;
			continue;
		}
		xgpu_texture_describe(texture->Format, texture->Size, &description);
		key->sampler_type[stage] = description.cube_map ? _xgpu_sampler_cube :
			description.depth > 1 ? _xgpu_sampler_3d : _xgpu_sampler_2d;
		if ((target = bg_target_find(texture->Data)) != NULL)
		{
			/* a render target, as it was last drawn */
			key->sampler_type[stage] = _xgpu_sampler_2d;
			handle = target->texture;
			if (description.linear)
			{
				texture_scale[stage][0] = 1.0f / (float)target->width;
				texture_scale[stage][1] = 1.0f / (float)target->height;
			}
			if (!description.linear && !description.cube_map && description.levels > 1 &&
				target->width == description.width && target->height == description.height)
				handle = bg_composite_get(&description, texture->Data, target, &mipmapped);
		}
		else
		{
			unsigned int name;
			unsigned long levels = 1;

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
			/* (a Halo 3 level's texture drawn from its texture store, at
			the size the disc stores: h3_materials_bgfx.inl) */
			if (bg_h3m_stage_texture(stage, texture, &handle))
			{
				key->sampler_type[stage] = _xgpu_sampler_2d;
				description.linear = FALSE;
				mipmapped = TRUE;
			}
			else
#endif
			/* (the high-res text's atlas for its placeholder bitmap, and a
			menu's art: text_hires.h, menu_files.h) */
			if ((name = text_hires_atlas_texture(texture->Data)) != 0)
			{
				handle = bg_texture_named(name);
				/* (distance fields are read between their texels: filtered,
				and decoded by the shader) */
				hires = text_hires_atlas_fields() != 0;
				if (stage == 0)
					key->text_fields = hires;
			}
			else if ((name = menu_art_texture(texture->Data, &levels)) != 0)
			{
				handle = bg_texture_named(name);
				mipmapped = levels > 1;
				hires = TRUE;
			}
			else
			{
				const D3DCOLOR *palette = device.palettes[stage] && device.palettes[stage]->Data ?
					(const D3DCOLOR *)PLATFORM_PHYSICAL_TO_VIRTUAL(device.palettes[stage]->Data) : NULL;
				long override;
				int mcc = bg_mcc_texture_get((const DWORD *)texture, palette, &description, &handle, &mipmapped,
					&override);

				if (mcc >= 0)
				{
					/* (an MCC map's: its kind from its own description, and a
					converted meter's coverage, as d3d8_gl.c's bind_textures) */
					key->sampler_type[stage] = description.cube_map ? _xgpu_sampler_cube :
						description.depth > 1 ? _xgpu_sampler_3d : _xgpu_sampler_2d;
					hires = description.hires;
					if (stage == 0)
					{
						key->coverage_alpha = description.hires_coverage != FALSE;
						key->point_threshold = description.hires_point_threshold != FALSE;
					}
				}
				if (mcc == 0 || (mcc < 0 &&
					!bg_texture_get((const DWORD *)texture, palette, &description, &handle, &mipmapped, &override)))
					handle = description.cube_map ? bg.blank_cube : description.depth > 1 ? bg.blank_volume : bg.blank;
				else if (override >= 0)
				{
					/* (a high-res HUD texture in the bitmap's place: hud_hires.h) */
					name = hud_hires_override_texture(override, &levels);
					handle = name ? bg_texture_named(name) : bg.blank;
					mipmapped = levels > 1;
					hires = TRUE;
					if (stage == 0)
					{
						key->coverage_alpha = hud_hires_override_coverage(override) != 0;
						key->point_threshold = hud_hires_override_point_threshold(override) != 0;
					}
				}
			}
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
		bg_stage_textures[stage].handle = handle;
		bg_stage_textures[stage].flags = bg_sampler_flags(stage, mipmapped, hires,
			key->sampler_type[stage] == _xgpu_sampler_2d);
	}
}

/* ---------- textures the port's own modules make (xgpu.h) */

unsigned int xgpu_bgfx_texture_create(unsigned long width, unsigned long height, const unsigned char *rgba,
	BOOL mipmapped)
{
	bgfx_texture_handle_t handle;
	unsigned long level_width = width, level_height = height;
	unsigned char *level = NULL;
	int mip = 0;

	if (!bg.ready)
		return 0;
	handle = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, mipmapped != 0, 1, BGFX_TEXTURE_FORMAT_RGBA8,
		BGFX_TEXTURE_NONE, NULL, 0);
	if (!BGFX_HANDLE_IS_VALID(handle))
		return 0;
	if (!rgba)
		return (unsigned int)handle.idx + 1;
	bgfx_update_texture_2d(handle, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height,
		bgfx_copy(rgba, (uint32_t)(width * height * 4)), UINT16_MAX);
	while (mipmapped && (level_width > 1 || level_height > 1))
	{
		unsigned long next_width = level_width > 1 ? level_width / 2 : 1;
		unsigned long next_height = level_height > 1 ? level_height / 2 : 1;
		unsigned char *next = malloc(next_width * next_height * 4);

		if (!next)
			break;
		bg_downsample(level ? level : rgba, level_width, level_height, next);
		free(level);
		level = next;
		level_width = next_width;
		level_height = next_height;
		bgfx_update_texture_2d(handle, 0, (uint8_t)++mip, 0, 0, (uint16_t)level_width, (uint16_t)level_height,
			bgfx_copy(level, (uint32_t)(level_width * level_height * 4)), UINT16_MAX);
	}
	free(level);
	return (unsigned int)handle.idx + 1;
}

void xgpu_bgfx_texture_rows(unsigned int name, unsigned long top, unsigned long width, unsigned long rows,
	const unsigned char *rgba)
{
	if (bg.ready && name && rows)
		bgfx_update_texture_2d(bg_texture_named(name), 0, 0, 0, (uint16_t)top, (uint16_t)width, (uint16_t)rows,
			bgfx_copy(rgba, (uint32_t)(width * rows * 4)), UINT16_MAX);
}

void xgpu_bgfx_texture_delete(unsigned int name)
{
	if (bg.ready && name)
		bgfx_destroy_texture(bg_texture_named(name));
}

/* ---------- the draw's uniforms (prepare_draw's) */

static void bg_uniforms_send(BOOL all);

static void bg_uniforms_update(float texture_scale[4][4])
{
	struct draw_uniforms *converted = &bg_uniforms;
	unsigned long index;
	int stage;

	memcpy(converted->viewport_scale, device.viewport_scale, sizeof(converted->viewport_scale));
	memcpy(converted->viewport_offset, device.viewport_offset, sizeof(converted->viewport_offset));
	memcpy(converted->texture_scale, texture_scale, sizeof(converted->texture_scale));
	converted->point_size = D3D__RenderState[D3DRS_POINTSIZE] ? dword_to_float(D3D__RenderState[D3DRS_POINTSIZE]) : 1.0f;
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
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a Halo 3 level's model drawn with its light at a quarter: bg_draw) */
	if (bg_h3_quarter_fog)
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
	bg_depth_range[0] = device.viewport.MinZ;
	bg_depth_range[1] = device.viewport.MaxZ - device.viewport.MinZ;
	bg_depth_range[2] = bg_depth_range[3] = 0.0f;
	/* (glPolygonOffset's units: the depth buffer's smallest step, 2^-24) */
	/* (the slope's factor scaled by the target's pixels a unit, as the
	OpenGL path's: apply_raster_state) */
	bg_depth_bias[0] = dword_to_float(D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE]) *
		(bg.target_scale[0] > bg.target_scale[1] ? bg.target_scale[0] : bg.target_scale[1]);
	bg_depth_bias[1] = dword_to_float(D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET]) / 16777216.0f;
	bg_depth_bias[2] = bg_depth_bias[3] = 0.0f;
	bg_uniforms_send(FALSE);
}

/* the draw's uniforms set with bgfx: those that changed since the view's last
draw (bg_uniforms_sent), or all of them. The lighting's only for a draw that
has it (bg_lighting_update) */
static void bg_uniforms_send(BOOL all)
{
	unsigned long index, offset = 0;

	/* (and every draw on Direct3D 12, as before 0.9.3a: its frames there
	flashed white on NVIDIA's cards, #4712, and the changed-only sends were
	never tried on it) */
	if (!bg_uniforms_sent.valid || bg_uniforms_sent.view != bg.view || bg_d3d12)
		all = TRUE;
	for (index = 0; index < BG_UNIFORM_MODEL_LIGHTS; index++)
	{
		float value[4];
		const float *source = bg_uniform_sources[index].source;
		unsigned long rows = bg_uniform_sources[index].count, changed = rows;
		float *sent = &bg_uniforms_sent.values[offset];

		if (bg_uniform_sources[index].components == 1)
		{
			value[0] = *source;
			value[1] = value[2] = value[3] = 0.0f;
			source = value;
			rows = changed = 1;
		}
		/* (past the room: each time, all of it) */
		if (offset + rows * 4 > BG_UNIFORM_SENT_FLOATS)
		{
			bgfx_set_uniform(bg.uniforms[index], source, (uint16_t)rows);
			bg.uniform_set_bytes += rows * 16;
			continue;
		}
		offset += rows * 4;
		/* (most draws change nothing in most of them: one compare of the whole
		first, then row by row from the end for the highest that changed) */
		if (!all && !memcmp(sent, source, rows * 4 * sizeof(float)))
			continue;
		while (!all && changed > 1 && !memcmp(sent + (changed - 1) * 4, source + (changed - 1) * 4, 4 * sizeof(float)))
			changed--;
		if (!changed)
			continue;
		bgfx_set_uniform(bg.uniforms[index], source, (uint16_t)changed);
		memcpy(sent, source, changed * 4 * sizeof(float));
		bg.uniform_set_bytes += changed * 16;
	}
	bg_uniforms_sent.valid = TRUE;
	bg_uniforms_sent.view = bg.view;
}

/* ---------- vertices */

/* an element of a stream's vertex as four floats, missing components
(0, 0, 0, 1) as OpenGL's */
static void bg_vertex_element(const struct vertex_element *element, const unsigned char *source, float *out)
{
	unsigned long count = 0, index;

	out[0] = out[1] = out[2] = 0.0f;
	out[3] = 1.0f;
	switch (element->type)
	{
	case D3DVSDT_FLOAT1: count = 1; break;
	case D3DVSDT_FLOAT2: count = 2; break;
	case D3DVSDT_FLOAT3: case D3DVSDT_FLOAT2H: count = 3; break;
	case D3DVSDT_FLOAT4: count = 4; break;
	case D3DVSDT_NORMPACKED3:
	{
		/* (nv2a_vsh.c's unpack_normpacked3) */
		unsigned int packed;
		int x, y, z;

		memcpy(&packed, source, 4);
		x = (int)(packed << 21) >> 21;
		y = (int)(packed << 10) >> 21;
		z = (int)packed >> 22;
		out[0] = (float)x / 1023.0f;
		out[1] = (float)y / 1023.0f;
		out[2] = (float)z / 511.0f;
		return;
	}
	case D3DVSDT_D3DCOLOR:
		out[0] = source[2] / 255.0f;
		out[1] = source[1] / 255.0f;
		out[2] = source[0] / 255.0f;
		out[3] = source[3] / 255.0f;
		return;
	case D3DVSDT_SHORT1: case D3DVSDT_SHORT2: case D3DVSDT_SHORT3: case D3DVSDT_SHORT4:
	case D3DVSDT_NORMSHORT1: case D3DVSDT_NORMSHORT2: case D3DVSDT_NORMSHORT3: case D3DVSDT_NORMSHORT4:
	{
		BOOL normalized = element->type == D3DVSDT_NORMSHORT1 || element->type == D3DVSDT_NORMSHORT2 ||
			element->type == D3DVSDT_NORMSHORT3 || element->type == D3DVSDT_NORMSHORT4;

		count = element->bytes / 2;
		for (index = 0; index < count; index++)
		{
			short value;

			memcpy(&value, source + index * 2, 2);
			out[index] = normalized ? (value < -32767 ? -1.0f : value / 32767.0f) : (float)value;
		}
		return;
	}
	case D3DVSDT_PBYTE1: case D3DVSDT_PBYTE2: case D3DVSDT_PBYTE3: case D3DVSDT_PBYTE4:
		for (index = 0; index < element->bytes; index++)
			out[index] = source[index] / 255.0f;
		return;
	default:
		return;
	}
	memcpy(out, source, count * sizeof(float));
}

static uint64_t bg_topology(D3DPRIMITIVETYPE type)
{
	switch (type)
	{
	case D3DPT_POINTLIST: return BGFX_STATE_PT_POINTS;
	case D3DPT_LINELIST: return BGFX_STATE_PT_LINES;
	case D3DPT_LINELOOP:
	case D3DPT_LINESTRIP: return BGFX_STATE_PT_LINESTRIP;
	case D3DPT_TRIANGLESTRIP:
	case D3DPT_QUADSTRIP: return BGFX_STATE_PT_TRISTRIP;
	default: return 0;
	}
}

static unsigned long bg_index_count(D3DPRIMITIVETYPE type, unsigned long count)
{
	switch (type)
	{
	case D3DPT_QUADLIST: return count / 4 * 6;
	case D3DPT_TRIANGLEFAN:
	case D3DPT_POLYGON: return count >= 3 ? (count - 2) * 3 : 0;
	case D3DPT_LINELOOP: return count + 1;
	default: return count;
	}
}

static void bg_indices(D3DPRIMITIVETYPE type, const WORD *source, unsigned long count, unsigned long rebase, WORD *out)
{
	unsigned long index;

#define BG_INDEX(i) ((WORD)((source ? source[i] : (i)) - rebase))
	switch (type)
	{
	case D3DPT_QUADLIST:
		for (index = 0; index + 3 < count; index += 4)
		{
			*out++ = BG_INDEX(index);
			*out++ = BG_INDEX(index + 1);
			*out++ = BG_INDEX(index + 2);
			*out++ = BG_INDEX(index);
			*out++ = BG_INDEX(index + 2);
			*out++ = BG_INDEX(index + 3);
		}
		break;
	case D3DPT_TRIANGLEFAN:
	case D3DPT_POLYGON:
		for (index = 1; index + 1 < count; index++)
		{
			*out++ = BG_INDEX(0);
			*out++ = BG_INDEX(index);
			*out++ = BG_INDEX(index + 1);
		}
		break;
	default:
		for (index = 0; index < count; index++)
			*out++ = BG_INDEX(index);
		if (type == D3DPT_LINELOOP)
			*out++ = BG_INDEX(0);
		break;
	}
#undef BG_INDEX
}

/* the game's wireframe (rasterizer_wireframe: D3DRS_FILLMODE, OpenGL's
glPolygonMode): the triangles' edges as lines, two indices each. (Lines are
not culled: a culled triangle's edges still show, which OpenGL leaves out.) */
static unsigned long bg_wire_triangles(D3DPRIMITIVETYPE type, unsigned long count)
{
	switch (type)
	{
	case D3DPT_TRIANGLELIST: return count / 3;
	case D3DPT_QUADLIST: return count / 4 * 2;
	default: return count >= 3 ? count - 2 : 0;
	}
}

static void bg_wire_indices(D3DPRIMITIVETYPE type, const WORD *source, unsigned long count, unsigned long rebase,
	WORD *out)
{
	unsigned long triangle, triangles = bg_wire_triangles(type, count);

#define BG_INDEX(i) ((WORD)((source ? source[i] : (i)) - rebase))
	for (triangle = 0; triangle < triangles; triangle++)
	{
		unsigned long corners[3];
		int edge;

		switch (type)
		{
		case D3DPT_TRIANGLELIST:
			corners[0] = triangle * 3, corners[1] = triangle * 3 + 1, corners[2] = triangle * 3 + 2;
			break;
		case D3DPT_QUADLIST:
			corners[0] = triangle / 2 * 4;
			corners[1] = corners[0] + 1 + (triangle & 1);
			corners[2] = corners[0] + 2 + (triangle & 1);
			break;
		case D3DPT_TRIANGLEFAN:
		case D3DPT_POLYGON:
			corners[0] = 0, corners[1] = triangle + 1, corners[2] = triangle + 2;
			break;
		default:
			corners[0] = triangle, corners[1] = triangle + 1, corners[2] = triangle + 2;
			break;
		}
		for (edge = 0; edge < 3; edge++)
		{
			*out++ = BG_INDEX(corners[edge]);
			*out++ = BG_INDEX(corners[(edge + 1) % 3]);
		}
	}
#undef BG_INDEX
}

/* the indices a draw makes (bg_draw): its triangles' edges in wireframe */
static void bg_draw_indices(D3DPRIMITIVETYPE type, BOOL wire, const WORD *source, unsigned long count,
	unsigned long rebase, WORD *out)
{
	if (wire)
		bg_wire_indices(type, source, count, rebase, out);
	else
		bg_indices(type, source, count, rebase, out);
}

/* ---------- vertices

Every draw's vertices are converted into one layout, all sixteen input
registers as floats. Most never change once loaded (the level, models), so
a range drawn from is converted once and kept in a vertex buffer, its pages
write-protected as cached textures' are (memory_watch.c): the game writing
one converts it again, and ranges it rewrites frame after frame stream
instead, as the OpenGL path's mirror does. */

/* ---------- the vertex pool (game issue #4313)

The kept ranges, and a draw's vertices past the frame's transient ones,
used to get a vertex buffer each of their own: made at the draw and let go
when the range was, so a busy level made and freed buffers in the middle
of its frames, and a draw past the transient vertices made one and freed it
at once. On a discrete GPU each of those is an allocation of video memory
and a copy over the bus (on Apple silicon's shared memory they cost
little, which is why the M4 never showed it). Now they are slots in a few
large dynamic vertex buffers, made once as they fill (BG_POOL_PAGE_VERTICES
each, up to BG_POOL_PAGES), and a range is written into its slot
(bgfx_update_dynamic_vertex_buffer).

A slot let go is not given out again for BG_POOL_FENCE_FRAMES frames: bgfx
writes a frame's updates before any of its draws, so a slot freed and given
to another range in the same frame would change what that frame's earlier
draws read, and the frames after it give the GPU the time to finish with
the frames still in flight (bgfx keeps up to three) before the slot is
written again. Slots come in sizes a quarter of a power of two apart
(bg_pool_class), each size with its list of free slots, and a larger free
slot is split when a page has no room left; a kept range counts its slot's
size against the cache's budget, and the pages stop a little past it. A
range bigger than a page, or one the pages have no room for, gets a buffer
of its own as before. Off on Metal with an Apple GPU (bg_pool_on); HALO_BGFX_VERTEX_POOL=0
turns it off anywhere, as before, and 1 on */
#define BG_POOL_PAGE_VERTICES (128UL * 1024)
#define BG_POOL_PAGES ((unsigned long)(BG_VERTEX_CACHE_BUDGET / (BG_POOL_PAGE_VERTICES * BG_VERTEX_BYTES)) + 4)
#define BG_POOL_FENCE_FRAMES 4
/* (64 vertices, then four sizes for each power of two up to the page) */
#define BG_POOL_SMALLEST 64UL
#define BG_POOL_CLASSES 48

struct bg_pool_slot
{
	unsigned long page, start, size;
	unsigned long freed_frame;
};

struct bg_pool_list
{
	struct bg_pool_slot *slots;
	unsigned long count, room;
};

static struct
{
	int on;
	bgfx_dynamic_vertex_buffer_handle_t pages[BG_POOL_PAGES];
	/* each page's vertices given out from its start, and the pages made */
	unsigned long used[BG_POOL_PAGES], page_count;
	struct bg_pool_list free[BG_POOL_CLASSES];
	/* the slots let go, oldest first, waiting out BG_POOL_FENCE_FRAMES */
	struct bg_pool_list fenced;
	unsigned long fenced_first;
	/* since debug.gpu_stats's last line: ranges that got a buffer of their
	own (no slot) */
	unsigned long stat_own;
} bg_vpool;

static BOOL bg_pool_on(void)
{
	if (!bg_vpool.on)
	{
		const char *text = getenv("HALO_BGFX_VERTEX_POOL");
		/* (Metal on Apple's own GPUs: off. Metal tracks each buffer's use,
		so a write into a page the frame before drew from waits for that
		frame, which on the M4 halved the frame rate; and there, with the
		memory shared, a buffer of a range's own costs little) */
		BOOL apple = bgfx_get_renderer_type() == BGFX_RENDERER_TYPE_METAL &&
			bgfx_get_caps()->vendorId == BGFX_PCI_ID_APPLE;

		if (text && (!strcmp(text, "0") || !strcmp(text, "1")))
			bg_vpool.on = text[0] == '1' ? 1 : -1;
		else
			bg_vpool.on = apple ? -1 : 1;
		platform_log("bgfx: the vertex pool is %s%s", bg_vpool.on > 0 ? "on" : "off",
			text && (!strcmp(text, "0") || !strcmp(text, "1")) ? " (HALO_BGFX_VERTEX_POOL)" :
			apple ? " (Metal on an Apple GPU: kept ranges get buffers of their own)" : "");
	}
	return bg_vpool.on > 0;
}

/* a range's size class and the vertices its slot holds */
static unsigned long bg_pool_class(unsigned long count, unsigned long *size)
{
	unsigned long base = BG_POOL_SMALLEST, power = 0, quarter, steps;

	if (count <= BG_POOL_SMALLEST)
	{
		*size = BG_POOL_SMALLEST;
		return 0;
	}
	while (base * 2 < count)
	{
		base *= 2;
		power++;
	}
	quarter = base / 4;
	steps = (count - base + quarter - 1) / quarter;
	*size = base + steps * quarter;
	return power * 4 + steps;
}

/* the largest slot size no bigger than count (0 below the smallest), and its
class */
static unsigned long bg_pool_floor(unsigned long count, unsigned long *class)
{
	unsigned long size, found = bg_pool_class(count, &size);

	if (count < BG_POOL_SMALLEST)
		return 0;
	if (size > count)
	{
		/* (one size down: the classes' sizes rise in steps) */
		found--;
		if (!found)
			size = BG_POOL_SMALLEST;
		else if (found % 4 == 0)
			size = BG_POOL_SMALLEST << (found / 4);
		else
		{
			unsigned long base = BG_POOL_SMALLEST << ((found - 1) / 4);

			size = base + ((found - 1) % 4 + 1) * (base / 4);
		}
	}
	*class = found;
	return size;
}

static BOOL bg_pool_push(struct bg_pool_list *list, const struct bg_pool_slot *slot)
{
	if (list->count == list->room)
	{
		unsigned long room = list->room ? list->room * 2 : 64;
		struct bg_pool_slot *grown = realloc(list->slots, room * sizeof(*grown));

		if (!grown)
			return FALSE;
		list->slots = grown;
		list->room = room;
	}
	list->slots[list->count++] = *slot;
	return TRUE;
}

static BOOL bg_pool_split(unsigned long count, struct bg_pool_slot *slot);

/* a slot for count vertices: a free one of its size (or the next sizes up),
else the room left at a page's end, else a new page; FALSE if none */
static BOOL bg_pool_take(unsigned long count, struct bg_pool_slot *slot)
{
	unsigned long size, class, page, larger;

	if (!bg_pool_on() || !count || count > BG_POOL_PAGE_VERTICES)
		return FALSE;
	class = bg_pool_class(count, &size);
	if (class >= BG_POOL_CLASSES)
		return FALSE;
	for (larger = class; larger < BG_POOL_CLASSES && larger <= class + 4; larger++)
	{
		struct bg_pool_list *list = &bg_vpool.free[larger];

		if (list->count)
		{
			*slot = list->slots[--list->count];
			return TRUE;
		}
	}
	for (page = 0; page < bg_vpool.page_count; page++)
	{
		if (bg_vpool.used[page] + size <= BG_POOL_PAGE_VERTICES)
			break;
	}
	if (page == bg_vpool.page_count)
	{
		bgfx_dynamic_vertex_buffer_handle_t made;

		if (page >= BG_POOL_PAGES)
			return bg_pool_split(count, slot);
		made = bgfx_create_dynamic_vertex_buffer((uint32_t)BG_POOL_PAGE_VERTICES, &bg.layout, BGFX_BUFFER_NONE);
		if (!BGFX_HANDLE_IS_VALID(made))
			return bg_pool_split(count, slot);
		bg_vpool.pages[page] = made;
		bg_vpool.used[page] = 0;
		bg_vpool.page_count++;
	}
	slot->page = page;
	slot->start = bg_vpool.used[page];
	slot->size = size;
	slot->freed_frame = 0;
	bg_vpool.used[page] += size;
	return TRUE;
}

/* (no room at the pages' ends: a larger free slot split, its first part
the range's and the rest free again, as the largest size that fits) */
static BOOL bg_pool_split(unsigned long count, struct bg_pool_slot *slot)
{
	unsigned long size, class = bg_pool_class(count, &size), larger;

	for (larger = class + 1; larger < BG_POOL_CLASSES; larger++)
	{
		struct bg_pool_list *list = &bg_vpool.free[larger];

		if (list->count)
		{
			struct bg_pool_slot rest = list->slots[--list->count];
			unsigned long rest_class;

			*slot = rest;
			slot->size = size;
			rest.start += size;
			rest.size = bg_pool_floor(rest.size - size, &rest_class);
			if (rest.size)
				bg_pool_push(&bg_vpool.free[rest_class], &rest);
			return TRUE;
		}
	}
	return FALSE;
}

/* a slot let go: given out again after BG_POOL_FENCE_FRAMES (bg_pool_frame) */
static void bg_pool_give(const struct bg_pool_slot *slot)
{
	struct bg_pool_slot fenced = *slot;

	fenced.freed_frame = bg.frame;
	/* (no room for the list: the slot is lost until the pool is emptied) */
	bg_pool_push(&bg_vpool.fenced, &fenced);
}

/* at the present: the slots that have waited out the fence, free again */
static void bg_pool_frame(void)
{
	struct bg_pool_list *fenced = &bg_vpool.fenced;
	unsigned long size;

	while (bg_vpool.fenced_first < fenced->count &&
		bg.frame + 1 - fenced->slots[bg_vpool.fenced_first].freed_frame >= BG_POOL_FENCE_FRAMES)
	{
		struct bg_pool_slot *slot = &fenced->slots[bg_vpool.fenced_first++];

		bg_pool_push(&bg_vpool.free[bg_pool_class(slot->size, &size)], slot);
	}
	if (bg_vpool.fenced_first == fenced->count)
		fenced->count = bg_vpool.fenced_first = 0;
	else if (bg_vpool.fenced_first > 4096 && bg_vpool.fenced_first * 2 > fenced->count)
	{
		memmove(fenced->slots, fenced->slots + bg_vpool.fenced_first,
			(fenced->count - bg_vpool.fenced_first) * sizeof(fenced->slots[0]));
		fenced->count -= bg_vpool.fenced_first;
		bg_vpool.fenced_first = 0;
	}
}

struct bg_vertex_entry
{
	struct bg_vertex_entry *next;
	/* Only entries with a GPU buffer are linked in order of last use. */
	struct bg_vertex_entry *older, *newer;
	const struct vertex_shader_object *declaration;
	struct vertex_element elements[XGPU_VERTEX_ATTRIBUTE_COUNT];
	unsigned long element_count;
	/* each stream's first vertex (an Xbox address) and stride; 0 unused */
	unsigned long address[16], stride[16];
	unsigned long vertex_count;
	/* the current values standing for the registers the streams leave out */
	unsigned short provided;
	float attributes[XGPU_VERTEX_ATTRIBUTE_COUNT][4];
	bgfx_vertex_buffer_handle_t buffer;
	/* or, once the game has written it again, a buffer it is converted into
	in place (BG_VERTEX_DYNAMIC_MAXIMUM) */
	bgfx_dynamic_vertex_buffer_handle_t dynamic;
	/* or a slot of the pool's (dynamic is then its page, shared with other
	ranges, and the range is converted into it in place) */
	struct bg_pool_slot slot;
	BOOL pooled;
	unsigned long generation;
	/* its streams' newest write generation, and the watch serial it was
	found at (memory_watch_serial; 0 never) */
	unsigned long watched_serial, watched_generation;
	unsigned long used_frame, rewritten_frame, volatile_frame;
	/* the time of its last draw, its draws (up to 2) and the times it was
	written again (up to 2) */
	double used_seconds;
	unsigned char rewrites, draws, rewritten;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* a range streamed for want of room: the copy this frame streamed
	first (frame + 1; 0 none), its streams' newest write when it was made,
	and the registers' values made into it (bg_vertex_stream_share) */
	unsigned long streamed_frame, streamed_generation;
	bgfx_transient_vertex_buffer_t streamed;
	float streamed_attributes[XGPU_VERTEX_ATTRIBUTE_COUNT][4];
#endif
};

/* the declaration's registers that come from streams this draw */
static unsigned short bg_vertex_provided(const struct vertex_shader_object *declaration)
{
	unsigned short provided = 0;
	unsigned long index;

	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];

		if (device.streams[element->stream].data && element->type != D3DVSDT_NONE &&
			element->reg < XGPU_VERTEX_ATTRIBUTE_COUNT)
			provided |= (unsigned short)(1U << element->reg);
	}
	return provided;
}

static void bg_vertices_convert(unsigned char *data, const struct vertex_shader_object *declaration,
	unsigned long first, unsigned long vertex_count)
{
	unsigned long vertex, index;

	for (vertex = 0; vertex < vertex_count; vertex++)
	{
		float *out = (float *)(data + vertex * BG_VERTEX_BYTES);
		unsigned short provided = 0;

		for (index = 0; index < declaration->element_count; index++)
		{
			const struct vertex_element *element = &declaration->elements[index];
			const unsigned char *source;

			if (!device.streams[element->stream].data || element->type == D3DVSDT_NONE ||
				element->reg >= XGPU_VERTEX_ATTRIBUTE_COUNT || (provided & (1U << element->reg)))
				continue;
			provided |= (unsigned short)(1U << element->reg);
			source = (const unsigned char *)PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[element->stream].data) +
				(first + vertex) * device.streams[element->stream].stride + element->offset;
			bg_vertex_element(element, source, out + element->reg * 4);
		}
		for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		{
			if (!(provided & (1U << index)))
				memcpy(out + index * 4, device.attributes[index], 4 * sizeof(float));
		}
	}
}

/* whether a range is kept on the GPU */
static BOOL bg_vertex_entry_kept(const struct bg_vertex_entry *entry)
{
	return BGFX_HANDLE_IS_VALID(entry->buffer) || BGFX_HANDLE_IS_VALID(entry->dynamic);
}

static void bg_vertex_unlink(struct bg_vertex_entry *entry)
{
	if (entry->older)
		entry->older->newer = entry->newer;
	else
		bg.vertex_oldest = entry->newer;
	if (entry->newer)
		entry->newer->older = entry->older;
	else
		bg.vertex_newest = entry->older;
	entry->older = entry->newer = NULL;
}

static void bg_vertex_append(struct bg_vertex_entry *entry)
{
	entry->older = bg.vertex_newest;
	if (entry->older)
		entry->older->newer = entry;
	else
		bg.vertex_oldest = entry;
	bg.vertex_newest = entry;
}

/* the bytes a kept range counts against BG_VERTEX_CACHE_BUDGET: its slot's,
in the pool */
static unsigned long bg_vertex_entry_bytes(const struct bg_vertex_entry *entry)
{
	return (entry->pooled ? entry->slot.size : entry->vertex_count) * BG_VERTEX_BYTES;
}

/* and a range about to be kept */
static unsigned long bg_vertex_range_bytes(unsigned long vertex_count)
{
	unsigned long size;

	if (bg_pool_on() && vertex_count <= BG_POOL_PAGE_VERTICES)
	{
		bg_pool_class(vertex_count, &size);
		return size * BG_VERTEX_BYTES;
	}
	return vertex_count * BG_VERTEX_BYTES;
}

/* a kept range's buffer let go (earlier draws keep it until the frame is
done) */
static void bg_vertex_entry_release(struct bg_vertex_entry *entry)
{
	bg_vertex_unlink(entry);
	bg.vertex_cache_bytes -= bg_vertex_entry_bytes(entry);
	if (entry->pooled)
	{
		bg_pool_give(&entry->slot);
		entry->pooled = FALSE;
		entry->dynamic = (bgfx_dynamic_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	}
	else if (BGFX_HANDLE_IS_VALID(entry->dynamic))
	{
		bgfx_destroy_dynamic_vertex_buffer(entry->dynamic);
		entry->dynamic = (bgfx_dynamic_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
		bg.vertex_dynamic--;
	}
	else
	{
		bgfx_destroy_vertex_buffer(entry->buffer);
		entry->buffer = (bgfx_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	}
	bg.vertex_kept--;
	bg.stat_vertex_dropped++;
	bg.minute_vertex_dropped++;
	bg_vertex_map.dropped++;
}

/* A full cache used to stream a new range at every draw until the
ten-second expiry. Reclaim the oldest buffers first, keeping the hash
entries and their rewrite history. Never displace the current or either
of the previous two frames' working sets. If those fill the cache, stream
as before instead of cycling buffers on every pass. */
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* (the room, grown past BG_VERTEX_CACHE_BUDGET by what a frame refused:
bg_vertex_budget_grow) */
static unsigned long bg_vertex_cache_budget(void);
#define BG_VERTEX_ROOM_BUDGET bg_vertex_cache_budget()
#else
#define BG_VERTEX_ROOM_BUDGET BG_VERTEX_CACHE_BUDGET
#endif

static BOOL bg_vertex_cache_room(unsigned long bytes)
{
	/* (a sum, not a difference: a cache past its budget, a pool slot a
	little bigger than its range, must not wrap round to room) */
	while (bg.vertex_cache_bytes + bytes > BG_VERTEX_ROOM_BUDGET ||
		(!bg.vertex_keep_every && bg.vertex_kept >= BG_VERTEX_KEPT_MAXIMUM))
	{
		struct bg_vertex_entry *oldest = bg.vertex_oldest;

		if (bg.vertex_keep_every || !oldest || bg.frame - oldest->used_frame <= 2 ||
			bg.vertex_evictions >= BG_VERTEX_EVICTIONS_PER_FRAME || bytes > BG_VERTEX_ROOM_BUDGET)
			return FALSE;
		bg_vertex_entry_release(oldest);
		bg.vertex_evictions++;
	}
	return TRUE;
}

static void bg_vertex_entry_free(struct bg_vertex_entry *entry)
{
	if (bg_vertex_entry_kept(entry))
		bg_vertex_entry_release(entry);
	free(entry);
}

/* whether a range is to be let go (bg_vertex_cache_trim) */
static BOOL bg_vertex_entry_unused(const struct bg_vertex_entry *entry)
{
	if (bg.vertex_keep_every)
		return bg.frame - entry->used_frame > BG_VERTEX_UNUSED_FRAMES;
	if (bg_vertex_entry_kept(entry))
		return bg.vertex_now - entry->used_seconds > BG_VERTEX_UNUSED_SECONDS;
	/* (one that streams: kept as long as it is drawn, so that a range the
	game keeps rewriting stays known as one) */
	return bg.frame - entry->used_frame > BG_VERTEX_SEEN_FRAMES;
}

/* drops the ranges not drawn from for a while (bg_present) */
static void bg_vertex_cache_trim(void)
{
	unsigned long bucket;

	for (bucket = 0; bucket < BG_VERTEX_BUCKETS; bucket++)
	{
		struct bg_vertex_entry **link = &bg.vertex_buckets[bucket];

		while (*link)
		{
			struct bg_vertex_entry *entry = *link;

			if (bg_vertex_entry_unused(entry))
			{
				*link = entry->next;
				bg_vertex_entry_free(entry);
			}
			else
			{
				link = &entry->next;
			}
		}
	}
}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* a Halo 3 level's ranges past the cache's room. A range refused for room
streams through the frame's transient vertices each frame it is drawn, and
a frame past its transient ceiling (bg_transient_cap) leaves its last draws
out - the sorted transparents: Longshore's sea. The cache gave a range back
only once it had gone BG_VERTEX_UNUSED_SECONDS undrawn, so after a respawn
or a teleport across a large level the place left behind held the room for
ten seconds while the place arrived at streamed, and for those seconds the
water was not drawn (OpenGL streams any amount, and drew it). Now the first
range a frame would refuse for room lets go of the kept ranges not drawn
for BG_VERTEX_PRESSED_FRAMES (their buffers alone: each stays known as
drawn before and is kept again at its next draw), and a range drawn for the
first time is kept at once, not streamed, in a frame already past half its
transient ceiling: the frame a place is first seen in streamed all of it.
HALO_BGFX_VERTEX_ROOM=0: as before */
#define BG_VERTEX_PRESSED_FRAMES 2
unsigned char halo3_mode_active(void);
static unsigned long bg_transient_cap(void);

static BOOL bg_vertex_room_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		const char *setting = SDL_getenv("HALO_BGFX_VERTEX_ROOM");

		on = !(setting && *setting && !atoi(setting));
	}
	return on && !bg.vertex_keep_every && halo3_mode_active();
}

/* once a frame; whether any room was made */
static BOOL bg_vertex_cache_make_room(void)
{
	static unsigned long made_frame = (unsigned long)-1;
	unsigned long bucket, before = bg.vertex_kept;

	if (made_frame == bg.frame || !bg_vertex_room_on())
		return FALSE;
	made_frame = bg.frame;
	for (bucket = 0; bucket < BG_VERTEX_BUCKETS; bucket++)
	{
		struct bg_vertex_entry *entry;

		for (entry = bg.vertex_buckets[bucket]; entry; entry = entry->next)
		{
			if (bg_vertex_entry_kept(entry) && bg.frame - entry->used_frame > BG_VERTEX_PRESSED_FRAMES)
				bg_vertex_entry_release(entry);
		}
	}
	return bg.vertex_kept < before;
}

/* a Halo 3 level in split screen (game issue #4479). Each view draws the
level again, so a level whose geometry is past the cache's room streams it
once a view: past the frame's transient ceiling the frame's last draws are
left out, and those were the later views whole and their HUDs (Waterfall
on MCC's files in two and four views, Last Resort in four: 256 MB, a
quarter to all of the second to fourth views' draws left out; a Workshop
map with a cluster of a million surfaces in two). Three parts, each for a
Halo 3 level only, HALO_BGFX_VIEW_ROOM=0 turning all three off:
- the cache's room grows from what the frames refuse for want of it, by
  what a frame refused, while the GPU says it has the memory: up to an
  eighth of the GPU's memory budget (bgfx's gpuMemoryMax: Vulkan's device
  heaps, Direct3D 12's budget, Metal's working set), 2 GB at most, and only
  while less than half of that budget is in use. A GPU that gives no number
  keeps the 512 MB, and so does Android. HALO_BGFX_VERTEX_CACHE_MB sets the room (64 to 3072),
  and it does not grow then;
- a range refused for room that another draw of the frame streamed already
  (another view's, or another pass's) is drawn from that copy, not streamed
  again, while its streams are unwritten since (memory_watch: its pages are
  watched from its first copy) and the registers it reads from outside its
  streams have the values made into it. A range the game writes again
  within BG_VERTEX_REWRITE_FRAMES of its last copy is left to stream as one
  the game keeps writing (BG_VERTEX_VOLATILE_FRAMES), not watched;
- the transient ceiling is shared by the views: a view's draws may take all
  of it but what the views still to come asked for in the last frame (a
  quarter and 1 MB more), each of those held to its even part of the
  ceiling. A view's draws past its share are left out, not the views after
  it; the HUD's draws (drawn as immediate vertices) may still take the rest
  of the ceiling. A range drawn for the first time is kept at once, not
  streamed, past an even part of its view's share (bg_view_keep_point). */
#define BG_VERTEX_BUDGET_MAXIMUM (2048UL << 20)
#define BG_VERTEX_BUDGET_GPU_FRACTION 8
int h3_frame_view_index(void);
int h3_frame_view_count(void);
#ifdef HALO_SHADER_PREP
int render_enumerate_active(void);
#endif

static BOOL bg_view_room_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		const char *setting = SDL_getenv("HALO_BGFX_VIEW_ROOM");

		on = !(setting && *setting && !atoi(setting));
	}
	return on && !bg.vertex_keep_every && halo3_mode_active();
}

/* the room set by HALO_BGFX_VERTEX_CACHE_MB, 0 none */
static unsigned long bg_vertex_budget_set(void)
{
	static long set = -1;

	if (set < 0)
	{
		const char *text = SDL_getenv("HALO_BGFX_VERTEX_CACHE_MB");

		set = text && atoi(text) >= 64 && atoi(text) <= 3072 ? (long)atoi(text) : 0;
		if (set)
			platform_log("bgfx: the vertex cache has %ld MB (HALO_BGFX_VERTEX_CACHE_MB)", set);
	}
	return (unsigned long)set << 20;
}

static unsigned long bg_vertex_cache_budget(void)
{
	if (!bg_view_room_on())
		return BG_VERTEX_CACHE_BUDGET;
	if (bg_vertex_budget_set())
		return bg_vertex_budget_set();
	return bg.vertex_budget > BG_VERTEX_CACHE_BUDGET ? bg.vertex_budget : BG_VERTEX_CACHE_BUDGET;
}

/* (bg_present, at the frame's end) the room grown by what the frame
refused, while the GPU has the memory */
static void bg_vertex_budget_grow(void)
{
	const bgfx_stats_t *stats;
	unsigned long refused = bg.vertex_refused, budget, ceiling, step;
	int64_t memory, used;

	bg.vertex_refused = 0;
#ifdef HALO_ANDROID
	/* (a phone's GPU memory is the system's: its 512 MB, as the transient
	ceiling there is smaller too) */
	refused = 0;
#endif
	if (!refused || !bg_view_room_on() || bg_vertex_budget_set())
		return;
	stats = bgfx_get_stats();
	memory = stats->gpuMemoryMax;
	used = stats->gpuMemoryUsed;
	budget = bg_vertex_cache_budget();
	if (memory <= 0 || used < 0)
		return;
	ceiling = (unsigned long)(memory / BG_VERTEX_BUDGET_GPU_FRACTION);
	if (ceiling > BG_VERTEX_BUDGET_MAXIMUM)
		ceiling = BG_VERTEX_BUDGET_MAXIMUM;
	/* (by what was refused, in steps of 64 MB) */
	step = (refused + (64UL << 20) - 1) & ~((64UL << 20) - 1);
	if (budget >= ceiling || used + (int64_t)step > memory / 2)
		return;
	bg.vertex_budget = budget + step < ceiling ? budget + step : ceiling;
	platform_log("bgfx: the vertex cache grows to %lu MB: the level's geometry is past it (GPU memory %lld of %lld MB "
		"in use)", bg.vertex_budget >> 20, (long long)(used >> 20), (long long)(memory >> 20));
}

/* the newest write to a range's streams (memory_watch_generation), found
again only once a watched page was written (memory_watch_serial) */
static unsigned long bg_vertex_entry_newest(struct bg_vertex_entry *entry)
{
	unsigned long serial = memory_watch_serial(), newest = 0, stream;

	if (entry->watched_serial && entry->watched_serial == serial)
		return entry->watched_generation;
	for (stream = 0; stream < 16; stream++)
	{
		if (entry->address[stream])
		{
			unsigned long generation = memory_watch_generation(entry->address[stream],
				entry->stride[stream] ? entry->stride[stream] * entry->vertex_count : 64);

			if (generation > newest)
				newest = generation;
		}
	}
	entry->watched_serial = serial;
	entry->watched_generation = newest;
	return newest;
}

/* the draw's range refused for room (bg_vertex_cache_get): bg_draw draws
it from the copy another draw streamed this frame (bg_vertex_stream_reused)
or streams it and keeps the copy for the frame's later draws */
static struct bg_vertex_entry *bg_vertex_stream_entry;
static BOOL bg_vertex_stream_reused;

static void bg_vertex_stream_share(struct bg_vertex_entry *entry, unsigned short inputs)
{
	unsigned long index;

	if (!bg_view_room_on()
#ifdef HALO_SHADER_PREP
		|| render_enumerate_active()
#endif
		)
		return;
	bg_vertex_stream_entry = entry;
	if (entry->streamed_frame != bg.frame + 1 || bg_vertex_entry_newest(entry) > entry->streamed_generation)
		return;
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		if ((inputs & (1U << index)) &&
			memcmp(entry->streamed_attributes[index], device.attributes[index], 4 * sizeof(float)))
			return;
	}
	bg_vertex_stream_reused = TRUE;
}

/* (before the range streams) its pages watched from here; the newest write
to them, for the copy. FALSE: the game wrote it again since its last copy,
shortly after it: left to stream, not watched */
static BOOL bg_vertex_stream_watch(struct bg_vertex_entry *entry, unsigned long *generation)
{
	unsigned long stream;

	if (entry->streamed_frame && bg.frame + 1 - entry->streamed_frame <= BG_VERTEX_REWRITE_FRAMES &&
		bg_vertex_entry_newest(entry) > entry->streamed_generation)
	{
		entry->volatile_frame = bg.frame;
		entry->streamed_frame = 0;
		return FALSE;
	}
	for (stream = 0; stream < 16; stream++)
	{
		if (entry->address[stream])
			memory_watch_protect(entry->address[stream],
				entry->stride[stream] ? entry->stride[stream] * entry->vertex_count : 64);
	}
	entry->watched_serial = 0;
	*generation = bg_vertex_entry_newest(entry);
	return TRUE;
}

static void bg_vertex_stream_keep(struct bg_vertex_entry *entry, const bgfx_transient_vertex_buffer_t *vertices,
	unsigned long generation)
{
	entry->streamed = *vertices;
	entry->streamed_frame = bg.frame + 1;
	entry->streamed_generation = generation;
	memcpy(entry->streamed_attributes, device.attributes, sizeof(entry->streamed_attributes));
}

/* where the transient bytes the draw may take end: its view's share of
the ceiling in split screen (the HUD's immediate vertices, one view, and
outside the views: the ceiling); *start where the view's share began */
static unsigned long bg_view_share_end(BOOL immediate, unsigned long *start)
{
	unsigned long cap = bg_transient_cap();
	int view, views;

	*start = 0;
	if (!bg_view_room_on())
		return cap;
	view = h3_frame_view_index();
	views = h3_frame_view_count();
	bg.view_count = views;
	if (immediate || views <= 1 || view < 0 || view >= views || view >= 4)
		return cap;
	if (view != bg.view_share || bg.view_share_frame != bg.frame + 1)
	{
		unsigned long reserve = 0, even = cap / (unsigned long)views, wanted;
		int later;

		bg.view_share = view;
		bg.view_share_frame = bg.frame + 1;
		bg.view_share_start = bg.transient_bytes;
		for (later = view + 1; later < views && later < 4; later++)
		{
			wanted = bg.view_wanted_last[later] + bg.view_wanted_last[later] / 4 + (1UL << 20);
			reserve += wanted < even ? wanted : even;
		}
		bg.view_share_end = cap > reserve ? cap - reserve : 0;
	}
	*start = bg.view_share_start;
	return bg.view_share_end;
}

static int bg_view_slot(void)
{
	int view = h3_frame_view_index();

	return view >= 0 && view < 4 ? view : 4;
}

/* (bg_draw, each draw before its transient bytes are taken) the most the
frame may have taken with them; what the draw asks for counted for its view */
static unsigned long bg_view_transient_limit(BOOL immediate, unsigned long need)
{
	unsigned long start;

	if (bg_view_room_on())
		bg.view_wanted[bg_view_slot()] += need;
	return bg_view_share_end(immediate, &start);
}

/* (bg_vertex_cache_get) the point past which a range drawn for the first
time is kept at once: half of the ceiling with one view; in split screen
an even part of the view's share with the views after it (a quarter of
the first view's of four, then a third, a half, the last's half), so that
the frame a place is first seen in leaves the later views room */
static unsigned long bg_view_keep_point(void)
{
	unsigned long start, end = bg_view_share_end(FALSE, &start);
	int view = h3_frame_view_index(), views = h3_frame_view_count(), parts = 2;

	if (bg_view_room_on() && views > 1 && view >= 0 && view < views && view < 4)
		parts = views - view + 1;
	return end > start ? start + (end - start) / (unsigned long)parts : start;
}

/* (bg_present) the frame's transient bytes by view, for debug.gpu_stats */
static void bg_view_frame_end(void)
{
	unsigned long total = 0;
	int slot;

	for (slot = 0; slot < 5; slot++)
		total += bg.view_bytes[slot];
	if (total > bg.view_peak_total)
	{
		bg.view_peak_total = total;
		memcpy(bg.view_peak, bg.view_bytes, sizeof(bg.view_peak));
	}
	memset(bg.view_bytes, 0, sizeof(bg.view_bytes));
	memcpy(bg.view_wanted_last, bg.view_wanted, sizeof(bg.view_wanted_last));
	memset(bg.view_wanted, 0, sizeof(bg.view_wanted));
}

static void bg_view_stats_log(void)
{
	if (!bg_view_room_on())
		return;
	platform_log("bgfx frame %lu: transient vertices and indices: the most in a frame %.1f MB of %lu (views %.1f, %.1f, %.1f, "
		"%.1f, outside them %.1f; %d views); draws left out past a view's share %lu, %lu, %lu, %lu, %lu; vertices drawn "
		"from a copy streamed this frame %lu; vertex cache room %lu MB", device.frame, bg.view_peak_total / 1048576.0,
		bg_transient_cap() >> 20, bg.view_peak[0] / 1048576.0, bg.view_peak[1] / 1048576.0, bg.view_peak[2] / 1048576.0,
		bg.view_peak[3] / 1048576.0, bg.view_peak[4] / 1048576.0, bg.view_count, bg.stat_view_left_out[0] / 60,
		bg.stat_view_left_out[1] / 60, bg.stat_view_left_out[2] / 60, bg.stat_view_left_out[3] / 60,
		bg.stat_view_left_out[4] / 60, bg.stat_shared_vertices / 60, bg_vertex_cache_budget() >> 20);
	bg.view_peak_total = 0;
	memset(bg.view_peak, 0, sizeof(bg.view_peak));
	memset(bg.stat_view_left_out, 0, sizeof(bg.stat_view_left_out));
	bg.stat_shared_vertices = 0;
}
#define BG_VERTEX_BUDGET_NOW bg_vertex_cache_budget()
#define BG_TRANSIENT_LIMIT(immediate, need) bg_view_transient_limit(immediate, need)
#define BG_STREAM_REUSED bg_vertex_stream_reused
#else
#define BG_VERTEX_BUDGET_NOW BG_VERTEX_CACHE_BUDGET
#define BG_TRANSIENT_LIMIT(immediate, need) bg_transient_cap()
#define BG_STREAM_REUSED 0
#endif

/* whether a kept range was made with the current values of the registers
the current program can read from outside the streams */
static BOOL bg_vertex_attributes_match(const struct bg_vertex_entry *entry, unsigned short inputs)
{
	unsigned long index;

	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		if ((inputs & (1U << index)) && memcmp(entry->attributes[index], device.attributes[index], 4 * sizeof(float)))
			return FALSE;
	}
	return TRUE;
}

#ifdef HALO_SHADER_PREP
/* (port/linux/game/render_enumerate.c: a map's first frame is being drawn
through every shader, unseen) */
int render_enumerate_active(void);
#endif

/* the draw's vertices kept on the GPU, converted again if the game wrote
them: a vertex buffer, or a dynamic one in *dynamic_out; neither when they
are to stream (outside the contiguous window, rewritten often, or no room) */
static bgfx_vertex_buffer_handle_t bg_vertex_cache_get(const struct vertex_shader_object *declaration,
	unsigned short inputs, unsigned long first, unsigned long vertex_count,
	bgfx_dynamic_vertex_buffer_handle_t *dynamic_out, unsigned long *start_out)
{
	bgfx_vertex_buffer_handle_t none = BGFX_INVALID_HANDLE;
	unsigned long previous_use;
	BOOL to_dynamic = FALSE, replace_variant = FALSE;
	unsigned long address[16], stride[16], stream, index, hash, generation = 0, watch_serial;
	unsigned short provided = bg_vertex_provided(declaration);
	struct bg_vertex_entry *entry;
	const bgfx_memory_t *memory;

	inputs &= ~provided;
	*dynamic_out = (bgfx_dynamic_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	*start_out = 0;
	memset(address, 0, sizeof(address));
	memset(stride, 0, sizeof(stride));
	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];
		unsigned long start;

		stream = element->stream;
		if (!device.streams[stream].data || element->type == D3DVSDT_NONE || address[stream])
			continue;
		/* (a buffer the game rewrites each frame, made as dynamic: streams
		for the frame, never kept or watched; #2322) */
		if (!bg.vertex_keep_every && d3d8_dynamic_vertex_data(device.streams[stream].data))
			return none;
		stride[stream] = device.streams[stream].stride;
		address[stream] = (unsigned long)XBOX_ADDRESS(PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[stream].data)) +
			first * stride[stream];
		start = address[stream] - PLATFORM_CONTIGUOUS_BASE;
		if (address[stream] < PLATFORM_CONTIGUOUS_BASE ||
			start + (stride[stream] ? stride[stream] * vertex_count : 64) > PLATFORM_CONTIGUOUS_SIZE)
			return none;
	}
	hash = (unsigned long)(uintptr_t)declaration * 31 + vertex_count;
	for (stream = 0; stream < 16; stream++)
		hash = hash * 33 + address[stream];
	hash = (hash ^ (hash >> 13) ^ (hash >> 23)) % BG_VERTEX_BUCKETS;
	{
		struct bg_vertex_entry *least_used = NULL;
		unsigned long variants = 0;

		for (entry = bg.vertex_buckets[hash]; entry; entry = entry->next)
		{
			if (entry->declaration == declaration && entry->vertex_count == vertex_count &&
				entry->provided == provided && entry->element_count == declaration->element_count &&
				!memcmp(entry->address, address, sizeof(address)) && !memcmp(entry->stride, stride, sizeof(stride)) &&
				!memcmp(entry->elements, declaration->elements, declaration->element_count * sizeof(entry->elements[0])))
			{
				if (bg_vertex_attributes_match(entry, inputs))
					break;
				variants++;
				if (!least_used || entry->used_frame < least_used->used_frame)
					least_used = entry;
			}
		}
		/* (a range already kept with as many other values as it may have: the
		least used of them, converted again below) */
		if (!entry && variants >= BG_VERTEX_VARIANTS)
		{
			entry = least_used;
			replace_variant = TRUE;
		}
	}
	if (!entry)
	{
		entry = calloc(1, sizeof(*entry));
		if (!entry)
			return none;
		memcpy(entry->attributes, device.attributes, sizeof(entry->attributes));
		entry->declaration = declaration;
		memcpy(entry->elements, declaration->elements, sizeof(entry->elements));
		entry->element_count = declaration->element_count;
		memcpy(entry->address, address, sizeof(address));
		memcpy(entry->stride, stride, sizeof(stride));
		entry->vertex_count = vertex_count;
		entry->provided = provided;
		entry->buffer = none;
		entry->dynamic = (bgfx_dynamic_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
		entry->next = bg.vertex_buckets[hash];
		bg.vertex_buckets[hash] = entry;
	}
	previous_use = entry->used_frame;
	if (previous_use != bg.frame && bg_vertex_entry_kept(entry))
	{
		bg_vertex_unlink(entry);
		bg_vertex_append(entry);
	}
	entry->used_frame = bg.frame;
	entry->used_seconds = bg.vertex_now;
	if (entry->draws < 2)
		entry->draws++;
	if (entry->volatile_frame && bg.frame - entry->volatile_frame < BG_VERTEX_VOLATILE_FRAMES)
		return none;
	/* (a range drawn for the first time streams: #2322. Kept at its first
	draw in a map's first frame drawn through every shader in each fog,
	which would otherwise stream each range six times and run out of its
	half of the transient buffer: bg_enumerate_room) */
	if (!bg.vertex_keep_every && !bg_vertex_entry_kept(entry) && entry->draws < 2
#ifdef HALO_SHADER_PREP
		&& !render_enumerate_active()
#endif
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		&& !(bg.transient_bytes + vertex_count * BG_VERTEX_BYTES > bg_view_keep_point() && bg_vertex_room_on())
#endif
		)
	{
		return none;
	}
	/* (its streams' pages scanned only once a watched page has been written
	since the last scan: memory_watch_serial) */
	watch_serial = memory_watch_serial();
	if (entry->watched_serial && entry->watched_serial == watch_serial)
		generation = entry->watched_generation;
	else
	{
		for (stream = 0; stream < 16; stream++)
		{
			if (address[stream])
			{
				unsigned long newest = memory_watch_generation(address[stream],
					stride[stream] ? stride[stream] * vertex_count : 64);

				if (newest > generation)
					generation = newest;
			}
		}
		entry->watched_serial = watch_serial;
		entry->watched_generation = generation;
	}
	if (!replace_variant && bg_vertex_entry_kept(entry) && generation <= entry->generation)
	{
		*dynamic_out = entry->dynamic;
		*start_out = entry->pooled ? entry->slot.start : 0;
		return entry->buffer;
	}
	if (bg_vertex_entry_kept(entry))
	{
		/* rewritten: one drawn earlier this frame from what it held then,
		which a conversion in place would change under that draw, streams
		this time; the next frame's draw converts it */
		if (!bg.vertex_keep_every && previous_use == bg.frame)
			return none;
		if (bg.frame - entry->rewritten_frame <= BG_VERTEX_REWRITE_FRAMES)
			entry->rewrites++;
		else
			entry->rewrites = 1;
		entry->rewritten_frame = bg.frame;
		if (entry->rewrites >= BG_VERTEX_VOLATILE_REWRITES)
		{
			bg_vertex_entry_release(entry);
			entry->volatile_frame = bg.frame;
			entry->rewrites = 0;
			return none;
		}
		if (entry->rewritten < 2)
			entry->rewritten++;
		/* (made again in a buffer of its own the first time, moved to a
		dynamic one only from the second: a map loaded again into the same
		addresses is written once) */
		if (bg.vertex_keep_every || entry->rewritten < 2)
			bg_vertex_entry_release(entry);
		else
		{
			if (BGFX_HANDLE_IS_VALID(entry->buffer))
			{
				bg_vertex_entry_release(entry);
				/* With no dynamic slot, stream repeated writes for the
				same cooldown as other volatile ranges. Making another
				static buffer would retire it on the next rewrite. */
				if (bg.vertex_dynamic >= BG_VERTEX_DYNAMIC_MAXIMUM)
				{
					entry->volatile_frame = bg.frame;
					entry->rewrites = 0;
					return none;
				}
			}
			to_dynamic = TRUE;
		}
	}
	/* (past the room the oldest ranges make, Halo 3 mode's frame lets go of
	every range not drawn lately too: bg_vertex_cache_make_room) */
	if (!BGFX_HANDLE_IS_VALID(entry->dynamic) && !bg_vertex_cache_room(bg_vertex_range_bytes(vertex_count))
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		&& !(bg_vertex_cache_make_room() && bg_vertex_cache_room(bg_vertex_range_bytes(vertex_count)))
#endif
		)
	{
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		bg.vertex_refused += vertex_count * BG_VERTEX_BYTES;
		if (!replace_variant)
			bg_vertex_stream_share(entry, inputs);
#endif
		return none;
	}
	/* protect first, so a write racing with the conversion is noticed */
	generation = 0;
	for (stream = 0; stream < 16; stream++)
	{
		if (address[stream])
		{
			unsigned long size = stride[stream] ? stride[stream] * vertex_count : 64;
			unsigned long newest;

			memory_watch_protect(address[stream], size);
			newest = memory_watch_generation(address[stream], size);
			if (newest > generation)
				generation = newest;
		}
	}
	memory = bgfx_alloc((uint32_t)(vertex_count * BG_VERTEX_BYTES));
	{
		double start = stats_seconds();

		bg_vertices_convert(memory->data, declaration, first, vertex_count);
		bg.account.vertex_seconds += stats_seconds() - start;
	}
	/* Record every constant actually baked into this buffer. Another
	program may use different inputs. A same-frame draw that streams
	instead must leave the previous buffer's attributes untouched. */
	memcpy(entry->attributes, device.attributes, sizeof(entry->attributes));
	entry->generation = generation;
	if (BGFX_HANDLE_IS_VALID(entry->dynamic))
	{
		bgfx_update_dynamic_vertex_buffer(entry->dynamic, (uint32_t)(entry->pooled ? entry->slot.start : 0), memory);
		bg.stat_vertex_updated++;
		bg.minute_vertex_updated++;
		bg_vertex_map.updated++;
		*dynamic_out = entry->dynamic;
		*start_out = entry->pooled ? entry->slot.start : 0;
		return none;
	}
	/* (a slot of the pool's, kept or written again alike: no buffer made) */
	if (bg_pool_take(vertex_count, &entry->slot))
	{
		entry->pooled = TRUE;
		entry->dynamic = bg_vpool.pages[entry->slot.page];
		bgfx_update_dynamic_vertex_buffer(entry->dynamic, (uint32_t)entry->slot.start, memory);
		bg_vertex_append(entry);
		bg.vertex_cache_bytes += bg_vertex_entry_bytes(entry);
		bg.vertex_kept++;
		bg.stat_vertex_made++;
		bg.minute_vertex_made++;
		bg_vertex_map.made++;
		*dynamic_out = entry->dynamic;
		*start_out = entry->slot.start;
		return none;
	}
	if (bg_pool_on())
		bg_vpool.stat_own++;
	if (to_dynamic)
	{
		entry->dynamic = bgfx_create_dynamic_vertex_buffer_mem(memory, &bg.layout, BGFX_BUFFER_NONE);
		if (BGFX_HANDLE_IS_VALID(entry->dynamic))
		{
			bg.vertex_dynamic++;
			bg_vertex_append(entry);
			bg.vertex_cache_bytes += vertex_count * BG_VERTEX_BYTES;
			bg.vertex_kept++;
			bg.stat_vertex_made++;
			bg.minute_vertex_made++;
			bg_vertex_map.made++;
		}
		*dynamic_out = entry->dynamic;
		return none;
	}
	entry->buffer = bgfx_create_vertex_buffer(memory, &bg.layout, BGFX_BUFFER_NONE);
	if (BGFX_HANDLE_IS_VALID(entry->buffer))
	{
		bg_vertex_append(entry);
		bg.vertex_cache_bytes += vertex_count * BG_VERTEX_BYTES;
		bg.vertex_kept++;
		bg.stat_vertex_made++;
		bg.minute_vertex_made++;
		bg_vertex_map.made++;
	}
	return entry->buffer;
}

/* ---------- drawing */

#ifdef HALO_SHADER_PREP
/* whether a draw of the pass through every shader has the pipeline of one
it drew already: its program, state, stencil and frame buffer (the pass's
table, made again at each frame it draws in) */
#define BG_ENUMERATE_SLOTS 32768

static BOOL bg_enumerate_repeat(bgfx_program_handle_t program, uint64_t state, uint32_t stencil,
	uint32_t back_stencil)
{
	static uint64_t *slots;
	static unsigned long frame = (unsigned long)-1, used;
	uint64_t key = state;
	unsigned long index;

	key = (key ^ ((uint64_t)program.idx << 48 ^ (uint64_t)bg.framebuffer.idx << 32)) * 1099511628211ULL;
	key = (key ^ (stencil | (uint64_t)back_stencil << 32)) * 1099511628211ULL;
	key |= 1;
	if (!slots && !(slots = calloc(BG_ENUMERATE_SLOTS, sizeof(*slots))))
		return FALSE;
	if (frame != bg.frame)
	{
		frame = bg.frame;
		memset(slots, 0, BG_ENUMERATE_SLOTS * sizeof(*slots));
		used = 0;
	}
	for (index = (unsigned long)(key >> 17) % BG_ENUMERATE_SLOTS; slots[index]; index = (index + 1) % BG_ENUMERATE_SLOTS)
	{
		if (slots[index] == key)
			return TRUE;
	}
	/* (a full table draws the rest) */
	if (used < BG_ENUMERATE_SLOTS / 2)
	{
		slots[index] = key;
		used++;
	}
	return FALSE;
}

/* the most transient vertex and index bytes a frame's draws take. bgfx grows
its transient buffers on demand (a frame that needs more gets a chunk of
its own, and the buffers stay that size a while), so without a ceiling a
frame as dense as SPV3's b30 (game issue #1801) takes memory a phone or an
old GPU doesn't have. Past it the draw is left out, as it was when the
buffers were fixed. HALO_BGFX_TRANSIENT_CAP_MB sets it (2 to 4096) */
static unsigned long bg_transient_cap(void)
{
	static unsigned long cap;

	if (!cap)
	{
#ifdef HALO_ANDROID
		unsigned long mb = 128;
#else
		unsigned long mb = 256;
#endif
		const char *text = getenv("HALO_BGFX_TRANSIENT_CAP_MB");

		if (text && atoi(text) >= 2 && atoi(text) <= 4096)
			mb = (unsigned long)atoi(text);
		cap = mb << 20;
	}
	return cap;
}

/* whether a draw of the pass through every shader leaves the frame that is
shown half of the uniform space and of the transient buffers there were
when the pass started */
static BOOL bg_enumerate_room(unsigned long uniform_bytes, unsigned long vertices, unsigned long indices)
{
	static unsigned long frame = (unsigned long)-1;
	static uint32_t vertices_at_start, indices_at_start;

	if (frame != bg.frame)
	{
		frame = bg.frame;
		vertices_at_start = bgfx_get_avail_transient_vertex_buffer(0x7fffffffU, &bg.layout);
		indices_at_start = bgfx_get_avail_transient_index_buffer(0x7fffffffU, false);
	}
	if (bg.uniform_bytes + uniform_bytes > BG_UNIFORM_BUDGET / 2)
		return FALSE;
	if (vertices && bgfx_get_avail_transient_vertex_buffer(0x7fffffffU, &bg.layout) < vertices + vertices_at_start / 2)
		return FALSE;
	if (indices && bgfx_get_avail_transient_index_buffer(0x7fffffffU, false) < indices + indices_at_start / 2)
		return FALSE;
	return TRUE;
}
#endif

/* ---------- per-pixel lighting and the Light effects (prepare_draw's)

A model lighting program's draw is lit for each pixel with
display.per_pixel_lighting (nv2a_psh.c model_lighting), and the Light
effects' lights that light it get their falloff and walls (plasma_model_shader.c,
plasma_occlusion_gl.c), from shaders of their own, as on OpenGL. A form that
fails to translate is not tried again: the program is drawn as the vertex
shader lights it (without the Light effects) from then on, as OpenGL's. One
still on a compiler thread is drawn without for those frames, rather than
left out. */

/* the Light effects' occlusion volumes for the draw, at BG_PLASMA_STAGE
(plasma_occlusion_bind_model's) */
static struct
{
	bgfx_texture_handle_t handle[2];
} bg_plasma_textures;

static void bg_plasma_apply_textures(void)
{
	int slot;

	for (slot = 0; slot < 2; slot++)
		bgfx_set_texture((uint8_t)(BG_PLASMA_STAGE + slot), bg.plasma_samplers[slot], bg_plasma_textures.handle[slot],
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP | BGFX_SAMPLER_MIP_POINT);
}

/* the lights from the vertex constants, and the Light effects' slots and
volumes (plasma_mask: their slots lighting the draw) */
static void bg_lighting_update(unsigned int plasma_mask)
{
	int light, slot;

	for (light = 0; light < XGPU_MODEL_LIGHT_COUNT; light++)
		memcpy(bg_model_lights[light], device.constants[model_light_register(light)], sizeof(bg_model_lights[0]));
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_MODEL_LIGHTS], &bg_model_lights[0][0], XGPU_MODEL_LIGHT_COUNT);
	if (!plasma_mask)
		return;
	bg_plasma_slots[0] = (plasma_mask & 1) ? 1.0f : 0.0f;
	bg_plasma_slots[1] = (plasma_mask & 2) ? 1.0f : 0.0f;
	for (slot = 0; slot < 2; slot++)
	{
#ifndef HALO_CONSOLE_NO_LIGHT_EFFECTS
		float transform[4];
		const DWORD *resource = (const DWORD *)plasma_occlusion_model_texture(slot, transform);
		struct xgpu_texture_description description;
		bgfx_texture_handle_t handle = BGFX_INVALID_HANDLE;
		BOOL mipmapped = FALSE;
		long override = -1;

		if (resource && bg_texture_get(resource, NULL, &description, &handle, &mipmapped, &override) &&
			override < 0 && BGFX_HANDLE_IS_VALID(handle) && description.depth > 1)
		{
			bg_plasma_occlusion[slot] = 1.0f;
			memcpy(bg_plasma_transform[slot], transform, sizeof(transform));
			bg_plasma_textures.handle[slot] = handle;
			continue;
		}
#endif
		bg_plasma_occlusion[slot] = 0.0f;
		bg_plasma_textures.handle[slot] = bg.white_volume;
	}
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_PLASMA_SLOTS], bg_plasma_slots, 1);
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_PLASMA_SLOTS + 1], bg_plasma_occlusion, 1);
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_PLASMA_SLOTS + 2], bg_plasma_transform[0], 1);
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_PLASMA_SLOTS + 3], bg_plasma_transform[1], 1);
}

/* ---------- an OpenSauce map's model shader extensions

(opensauce_shader_extensions.h: the game hands the renderer a model shader's
parts, d3d8_gl.c's xgpu_opensauce_model, around its draw.) Their textures at
BG_OPENSAUCE_STAGE, their values in os_model (nv2a_psh.c): the parts' rows,
then the camera's position (c[-92]) and the reflection's tint across and
along the surface (c[-81], c[-80], as the model draw sets them). */

static struct
{
	bgfx_texture_handle_t handle[NUMBER_OF_OPENSAUCE_MODEL_TEXTURES];
	uint32_t flags[NUMBER_OF_OPENSAUCE_MODEL_TEXTURES];
} bg_opensauce_textures;

/* the draw's parts whose textures can be drawn (0 for none), their textures
found */
static unsigned char bg_opensauce_model_prepare(void)
{
	const struct opensauce_model_draw *draw = &xgpu_opensauce_model.draw;
	unsigned char features;
	int texture;

	if (!xgpu_opensauce_model.active || !draw->features)
		return 0;
	features = draw->features;
	for (texture = 0; texture < NUMBER_OF_OPENSAUCE_MODEL_TEXTURES; texture++)
	{
		const D3DBaseTexture *resource = draw->textures[texture];
		struct xgpu_texture_description description;
		bgfx_texture_handle_t handle = BGFX_INVALID_HANDLE;
		BOOL mipmapped = FALSE;
		long override = -1;
		const D3DCOLOR *palette;

		bg_opensauce_textures.handle[texture] = bg.blank;
		bg_opensauce_textures.flags[texture] = BGFX_SAMPLER_MIP_POINT;
		if (!resource || !resource->Data)
			continue;
		xgpu_texture_describe(resource->Format, resource->Size, &description);
		/* (a 2D texture without a palette, as every normal and specular
		color map is: anything else left out; but a base normal map may be a
		paletted bump map, a Stubbs model shader's, drawn with the palette
		the game gives every stage, its vectors' (rasterizer_xbox.c)) */
		palette = NULL;
		if (description.format == D3DFMT_P8 && texture == _opensauce_model_texture_base_normal &&
			device.palettes[0] && device.palettes[0]->Data)
		{
			palette = (const D3DCOLOR *)PLATFORM_PHYSICAL_TO_VIRTUAL(device.palettes[0]->Data);
		}
		if (description.cube_map || description.depth > 1 || (description.format == D3DFMT_P8 && !palette) ||
			!bg_texture_get((const DWORD *)resource, palette, &description, &handle, &mipmapped, &override) ||
			override >= 0 || !BGFX_HANDLE_IS_VALID(handle))
		{
			continue;
		}
		bg_opensauce_textures.handle[texture] = handle;
		bg_opensauce_textures.flags[texture] = (mipmapped ? 0 : BGFX_SAMPLER_MIP_POINT) |
			((bg.reset_flags & BGFX_RESET_MAXANISOTROPY) && mipmapped ?
				BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC : 0);
	}
	if (!BGFX_HANDLE_IS_VALID(bg_opensauce_textures.handle[_opensauce_model_texture_base_normal]) ||
		bg_opensauce_textures.handle[_opensauce_model_texture_base_normal].idx == bg.blank.idx)
	{
		features &= ~OPENSAUCE_MODEL_FLAG(_opensauce_model_normal_map_bit);
	}
	if (bg_opensauce_textures.handle[_opensauce_model_texture_detail_normal_1].idx == bg.blank.idx &&
		bg_opensauce_textures.handle[_opensauce_model_texture_detail_normal_2].idx == bg.blank.idx)
	{
		features &= ~OPENSAUCE_MODEL_FLAG(_opensauce_model_detail_normal_bit);
	}
	if (bg_opensauce_textures.handle[_opensauce_model_texture_specular_color].idx == bg.blank.idx)
		features &= ~OPENSAUCE_MODEL_FLAG(_opensauce_model_specular_map_bit);
	return features;
}

/* an environment shader's lightmap draw from a BSP's directional lightmaps
(xgpu_opensauce_lightmap: their three textures at BG_OPENSAUCE_STAGE, the
bump map's scale in os_model's first row): its key's bits, 0 for none */
static unsigned char bg_opensauce_lightmap_prepare(void)
{
	const struct opensauce_model_draw *draw = &xgpu_opensauce_lightmap.draw;
	int texture;

	if (!xgpu_opensauce_lightmap.active || xgpu_opensauce_model.active)
		return 0;
	for (texture = 0; texture < NUMBER_OF_OPENSAUCE_MODEL_TEXTURES; texture++)
	{
		const D3DBaseTexture *resource = draw->textures[texture];
		struct xgpu_texture_description description;
		bgfx_texture_handle_t handle = BGFX_INVALID_HANDLE;
		BOOL mipmapped = FALSE;
		long override = -1;

		bg_opensauce_textures.handle[texture] = bg.blank;
		bg_opensauce_textures.flags[texture] = BGFX_SAMPLER_MIP_POINT;
		if (texture == 3)
			continue;
		/* (the three, 2D, or none: the standard lightmap is drawn) */
		if (!resource || !resource->Data)
			return 0;
		xgpu_texture_describe(resource->Format, resource->Size, &description);
		if (description.cube_map || description.depth > 1 || description.format == D3DFMT_P8 ||
			!bg_texture_get((const DWORD *)resource, NULL, &description, &handle, &mipmapped, &override) ||
			override >= 0 || !BGFX_HANDLE_IS_VALID(handle))
		{
			return 0;
		}
		/* (clamped and filtered, as the game samples its lightmaps) */
		bg_opensauce_textures.handle[texture] = handle;
		bg_opensauce_textures.flags[texture] = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP |
			(mipmapped ? 0 : BGFX_SAMPLER_MIP_POINT);
	}
	return draw->features;
}

/* the draw's values, and its textures set (after bg_apply_textures) */
static void bg_opensauce_model_update(void)
{
	const struct opensauce_model_draw *draw = xgpu_opensauce_model.active ? &xgpu_opensauce_model.draw :
		&xgpu_opensauce_lightmap.draw;
	int texture;

	memset(bg_opensauce_model, 0, sizeof(bg_opensauce_model));
	memcpy(bg_opensauce_model, draw->rows, sizeof(draw->rows));
	/* (a detail normal map that could not be drawn weighs nothing) */
	if (bg_opensauce_textures.handle[_opensauce_model_texture_detail_normal_1].idx == bg.blank.idx)
		bg_opensauce_model[_opensauce_model_row_detail][0] = 0.0f;
	if (bg_opensauce_textures.handle[_opensauce_model_texture_detail_normal_2].idx == bg.blank.idx)
		bg_opensauce_model[_opensauce_model_row_detail][1] = 0.0f;
	memcpy(bg_opensauce_model[NUMBER_OF_OPENSAUCE_MODEL_ROWS], device.constants[XGPU_VERTEX_CONSTANT_BIAS - 92],
		sizeof(bg_opensauce_model[0]));
	memcpy(bg_opensauce_model[NUMBER_OF_OPENSAUCE_MODEL_ROWS + 1], device.constants[XGPU_VERTEX_CONSTANT_BIAS - 81],
		2 * sizeof(bg_opensauce_model[0]));
	bgfx_set_uniform(bg.uniforms[BG_UNIFORM_OPENSAUCE_MODEL], &bg_opensauce_model[0][0], BG_OPENSAUCE_MODEL_ROWS);
	for (texture = 0; texture < NUMBER_OF_OPENSAUCE_MODEL_TEXTURES; texture++)
		bgfx_set_texture((uint8_t)(BG_OPENSAUCE_STAGE + texture), bg.opensauce_samplers[texture],
			bg_opensauce_textures.handle[texture], bg_opensauce_textures.flags[texture]);
}

/* the program of a form: made, still being made (NULL), or failed (NULL,
*failed) */
static struct bg_program *bg_form_program(struct vertex_shader_object *program, BOOL immediate, BOOL lit,
	BOOL plasma, const struct nv2a_pixel_shader_key *key, int flags, BOOL *failed)
{
	struct bg_shader *vertex = bg_vertex_shader_world(program, immediate, lit, plasma, key->opensauce_model != 0);
	struct bg_shader *fragment = bg_fragment_shader_entry(key, flags);
	struct bg_program *entry;

	*failed = FALSE;
	if (!bg_shader_ready(vertex) || !bg_shader_ready(fragment))
	{
		*failed = vertex->failed || fragment->failed;
#ifdef HALO_SHADER_PREP
		/* (a draw seen, not a map's first frame drawn unseen through every shader) */
		if (!render_enumerate_active())
#endif
		{
			bg_shader_hurry(vertex);
			bg_shader_hurry(fragment);
		}
		return NULL;
	}
	entry = bg_program_entry(vertex, fragment);
	if (!BGFX_HANDLE_IS_VALID(entry->program))
	{
		*failed = TRUE;
		return NULL;
	}
	return entry;
}

/* the draw's program, as prepare_draw chooses it: the Light effects' form
while one lights the draw (*plasma_mask its slots), lit for each pixel with
the setting, else the program as it is. The key's lighting is the form's. */
static struct bg_program *bg_draw_program(struct vertex_shader_object *program, BOOL immediate,
	struct nv2a_pixel_shader_key *key, int flags, unsigned int *plasma_mask, BOOL *failed_out)
{
	struct bg_program *entry = NULL;
	BOOL failed = FALSE;

	*plasma_mask = program->plasma_model && !program->plasma_lighting_failed ? plasma_model_lighting_mask() : 0;
	/* an OpenSauce map's model shader extensions (key->opensauce_model, set
	by bg_draw): lit for each pixel whatever display.per_pixel_lighting
	says, as OpenSauce draws them, by a program that hands on its normal and
	world position; else as the draw would be without them */
	if (key->opensauce_model)
	{
		if (program->lighting.lights && !program->lighting_failed &&
			(program->lighting.lights == 2 || program->lighting.world_found))
		{
			key->per_pixel_lighting = (unsigned char)program->lighting.lights;
			key->plasma_model = *plasma_mask != 0;
			entry = bg_form_program(program, immediate, TRUE, *plasma_mask != 0, key, flags, &failed);
			if (failed)
				bg_log_once("an OpenSauce model shader's extensions cannot be drawn by a vertex shader here (refer to "
					"the shader log above): drawn without them");
		}
		if (entry)
			return entry;
		key->opensauce_model = 0;
		key->per_pixel_lighting = 0;
		key->plasma_model = 0;
	}
	if (*plasma_mask)
	{
		BOOL lit = program->lighting.lights && !program->lighting_failed && per_pixel_lighting();

		key->per_pixel_lighting = lit ? (unsigned char)program->lighting.lights : 0;
		key->plasma_model = (unsigned char)lit;
		entry = bg_form_program(program, immediate, lit, TRUE, key, flags, &failed);
		if (failed)
		{
			platform_log("bgfx: vertex shader %lu cannot be drawn with the Light effects here (refer to the shader "
				"log above): drawn without them", program->id);
			program->plasma_lighting_failed = TRUE;
		}
		if (!entry)
		{
			key->per_pixel_lighting = 0;
			key->plasma_model = 0;
			*plasma_mask = 0;
		}
	}
	if (!entry && program->lighting.lights && !program->lighting_failed && per_pixel_lighting())
	{
		key->per_pixel_lighting = (unsigned char)program->lighting.lights;
		entry = bg_form_program(program, immediate, TRUE, FALSE, key, flags, &failed);
		if (failed)
		{
			platform_log("bgfx: vertex shader %lu cannot be lit for each pixel here (refer to the shader log above): "
				"lit for each vertex", program->id);
			program->lighting_failed = TRUE;
		}
		if (!entry)
			key->per_pixel_lighting = 0;
	}
	if (!entry)
		entry = bg_form_program(program, immediate, FALSE, FALSE, key, flags, &failed);
	*failed_out = !entry && failed;
	return entry;
}

/* ---------- the shaders a draw was left out for (debug.gpu_stats): each
pair of a vertex shader and a pixel shader logged once, failed or not made
yet (still on a compiler thread: shown once made) */

#define BG_SKIPPED_SLOTS 4096

static struct
{
	Uint64 pairs[BG_SKIPPED_SLOTS];
	unsigned long count;
} bg_skipped;

static void bg_shader_skipped(struct vertex_shader_object *program, BOOL immediate,
	const struct nv2a_pixel_shader_key *key, int flags, BOOL failed)
{
	struct bg_shader *vertex, *fragment;
	Uint64 pair;
	unsigned long slot, probe;

	if (!debug_settings.statistics)
		return;
	/* (the plain forms, which the draw asked for last: found, not made) */
	vertex = bg_vertex_shader_entry(program, immediate, FALSE, FALSE);
	fragment = bg_fragment_shader_entry(key, flags);
	pair = (vertex->hash * 31 + fragment->hash) * 2 + (failed ? 1 : 0);
	slot = (unsigned long)(pair % BG_SKIPPED_SLOTS);
	for (probe = 0; probe < BG_SKIPPED_SLOTS; probe++, slot = (slot + 1) % BG_SKIPPED_SLOTS)
	{
		if (bg_skipped.pairs[slot] == pair)
			return;
		if (!bg_skipped.pairs[slot])
			break;
	}
	if (probe == BG_SKIPPED_SLOTS || bg_skipped.count >= BG_SKIPPED_SLOTS * 3 / 4)
	{
		if (bg_skipped.count++ == BG_SKIPPED_SLOTS * 3 / 4)
			platform_log("bgfx: skipped shaders: the list is full, no more are logged");
		return;
	}
	bg_skipped.pairs[slot] = pair;
	bg_skipped.count++;
	platform_log("bgfx: skipped shader: vertex shader %lu (%016llx) with pixel shader %016llx: %s",
		program->id, (unsigned long long)vertex->hash, (unsigned long long)fragment->hash,
		!failed ? "not made yet" : vertex->failed ? "the vertex shader failed" :
		fragment->failed ? "the pixel shader failed" : "their program failed");
}

#ifdef HALO_SHADER_PREP
/* the kinds of the targets bound (bg_bind_targets), as the pipelines' list
has them: the color target's, and the depth buffer's four bits up */
static unsigned long bg_target_kinds(void)
{
	return (bg.target_color ? bg.target_color->kind : _bg_target_none) |
		(unsigned long)(bg.target_depth ? bg.target_depth->kind : _bg_target_none) << 4;
}

/* a draw's pipeline into the map's list (d3d8_shader_prep.inl), the first
time the map draws its program with it: each program remembers the last
few it has put there, and the list's writer drops the rest it has had */
static void bg_pipeline_note(struct bg_program *entry, struct vertex_shader_object *program, BOOL immediate,
	const struct nv2a_pixel_shader_key *key, BOOL plasma, BOOL depth_bias, unsigned long packed_mask, uint64_t state,
	uint32_t stencil, uint32_t back_stencil)
{
	unsigned long target = bg_target_kinds();
	uint64_t pipeline_stencil = stencil | (uint64_t)back_stencil << 32, seen;
	unsigned char index;

	/* (multisampling follows the target where the list is read) */
	state &= ~BGFX_STATE_MSAA;
	seen = (state * 1099511628211ULL ^ pipeline_stencil) * 1099511628211ULL ^ target;
	if (entry->pipelines_noted != shader_prep_serial)
	{
		entry->pipelines_noted = shader_prep_serial;
		entry->pipelines_seen_count = entry->pipelines_seen_next = 0;
	}
	for (index = 0; index < entry->pipelines_seen_count; index++)
	{
		if (entry->pipelines_seen[index] == seen)
			return;
	}
	entry->pipelines_seen[entry->pipelines_seen_next] = seen;
	entry->pipelines_seen_next = (unsigned char)((entry->pipelines_seen_next + 1) % BG_PIPELINES_SEEN);
	if (entry->pipelines_seen_count < BG_PIPELINES_SEEN)
		entry->pipelines_seen_count++;
	prep_note_pipeline(program, immediate, key->per_pixel_lighting != 0, plasma, depth_bias, packed_mask, key,
		state, pipeline_stencil, target);
}
#endif

#ifdef HALO_SHADER_PREP
/* the views the listed pipelines are made in at a loading screen
(bg_pipeline_warm): of bgfx's 4096, 16 the frame never uses
(BG_MAXIMUM_VIEWS), drawn last, one for each kind of frame buffer of their
own (a view has one frame buffer a frame, whatever is set last) */
#define BG_WARM_VIEW 4000
#define BG_WARM_SIZE 16

/* a frame buffer of these kinds of target (bg_target_kinds) as this
machine's settings make them: their formats and samples, and the depth
buffer's readability (bg_target_get) */
static bgfx_frame_buffer_handle_t bg_warm_frame_buffer(unsigned long kinds, int *samples_out)
{
	static struct
	{
		bgfx_frame_buffer_handle_t handle;
		bgfx_texture_handle_t textures[2];
		int samples;
		BOOL wide, deep, readable, made;
	} buffers[4][4];
	unsigned long color = kinds & 0xf, depth = (kinds >> 4) & 0xf;
	int samples;
	BOOL wide, deep, readable;

	*samples_out = 0;
	if (color > _bg_target_back_buffer || depth > _bg_target_screen || (!color && !depth) ||
		(kinds >> 8) != 0)
		return (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	samples = color >= _bg_target_screen || depth == _bg_target_screen ? bg_screen_samples() : 0;
	/* (a frame buffer's attachments have the same samples: bg_bind_targets) */
	if (color && depth && (color >= _bg_target_screen) != (depth == _bg_target_screen) && samples > 1)
		return (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	wide = color == _bg_target_back_buffer && bg_wide_back_buffer();
	deep = color == _bg_target_back_buffer && !wide && bg_deep_back_buffer();
	readable = depth && samples > 1 && bg_depth_readable;
	if (buffers[color][depth].made && (buffers[color][depth].samples != samples ||
		buffers[color][depth].wide != wide || buffers[color][depth].deep != deep ||
		buffers[color][depth].readable != readable))
	{
		if (BGFX_HANDLE_IS_VALID(buffers[color][depth].handle))
			bgfx_destroy_frame_buffer(buffers[color][depth].handle);
		buffers[color][depth].made = FALSE;
	}
	if (!buffers[color][depth].made)
	{
		bgfx_texture_handle_t attachments[2];
		uint8_t count = 0;

		if (color)
			attachments[count++] = bgfx_create_texture_2d(BG_WARM_SIZE, BG_WARM_SIZE, false, 1,
				bg_color_format(wide, deep),
				bg_samples_flags(samples, FALSE) | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (depth)
			attachments[count++] = bgfx_create_texture_2d(BG_WARM_SIZE, BG_WARM_SIZE, false, 1, bg.depth_format,
				bg_samples_flags(samples, !readable) | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		buffers[color][depth].made = TRUE;
		buffers[color][depth].samples = samples;
		buffers[color][depth].wide = wide;
		buffers[color][depth].deep = deep;
		buffers[color][depth].readable = readable;
		buffers[color][depth].handle = BGFX_HANDLE_IS_VALID(attachments[0]) &&
			(count < 2 || BGFX_HANDLE_IS_VALID(attachments[1])) ?
			bgfx_create_frame_buffer_from_handles(count, attachments, true) :
			(bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg_msaa_frame_buffer_samples(buffers[color][depth].handle, samples);
	}
	*samples_out = samples;
	return buffers[color][depth].handle;
}

/* the loading screen's listed pipelines are made: their views go back to
how bgfx starts them (no frame buffer, rect or clear), after the last
frame that drew into them (bg_present). A view's settings are the frame's,
whenever they are set, so reset in the frame of the last draws they sent
those draws to the window, and made pipelines nobody uses */
static void bg_pipelines_warmed(void)
{
	bg.warm_reset_pending = TRUE;
}

/* a listed pipeline made (d3d8_shader_prep.inl, at a loading screen): one
draw of the program with the state into a small frame buffer of the
target's kinds, of a triangle with no area, which makes the pipeline and
draws nothing. 1 if drawn, 0 if there is no room left this frame, -1 if
it can't be (a kind of target this machine does not make, no program) */
static int bg_pipeline_warm_stages(struct bg_shader *vertex, struct bg_shader *fragment,
	const unsigned char *sampler_types, int stages, BOOL plasma, uint64_t state, uint64_t stencil, unsigned long kinds);

static int bg_pipeline_warm(struct bg_shader *vertex, struct bg_shader *fragment,
	const struct nv2a_pixel_shader_key *key, BOOL plasma, uint64_t state, uint64_t stencil, unsigned long kinds)
{
	unsigned char types[D3DTSS_MAXSTAGES];
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		types[stage] = (unsigned char)key->sampler_type[stage];
	return bg_pipeline_warm_stages(vertex, fragment, types, D3DTSS_MAXSTAGES, plasma, state, stencil, kinds);
}

/* (bg_pipeline_warm's, and a Halo 2 or 3 pass's, bg_h2_pipelines_frame:
the first stages' sampler types, a texture of that type at each - the
device's four at their samplers, a pass's own past them at theirs) */
static int bg_pipeline_warm_stages(struct bg_shader *vertex, struct bg_shader *fragment,
	const unsigned char *sampler_types, int stages, BOOL plasma, uint64_t state, uint64_t stencil, unsigned long kinds)
{
	bgfx_program_handle_t program = bg_program_get(vertex, fragment);
	bgfx_frame_buffer_handle_t frame_buffer;
	bgfx_transient_vertex_buffer_t vertices;
	unsigned long uniform_bytes = ((vertex->uniform_size + 255) & ~255UL) + ((fragment->uniform_size + 255) & ~255UL);
	bgfx_view_id_t view;
	int samples, stage;

	if (!BGFX_HANDLE_IS_VALID(program))
		return -1;
	frame_buffer = bg_warm_frame_buffer(kinds, &samples);
	if (!BGFX_HANDLE_IS_VALID(frame_buffer))
		return -1;
	/* (the shown frame's room first: the uniform space and transient
	vertices, as the pass through every shader leaves them) */
	if (bg.uniform_bytes + uniform_bytes > BG_UNIFORM_BUDGET / 2 ||
		bgfx_get_avail_transient_vertex_buffer(3 + BG_OVERLAY_RESERVE_VERTICES, &bg.layout) < 3 + BG_OVERLAY_RESERVE_VERTICES)
		return 0;
	bg.uniform_bytes += uniform_bytes;
	view = (bgfx_view_id_t)(BG_WARM_VIEW + (kinds & 0x3) * 4 + ((kinds >> 4) & 0x3));
	bgfx_set_view_frame_buffer(view, frame_buffer);
	bgfx_set_view_rect(view, 0, 0, BG_WARM_SIZE, BG_WARM_SIZE, 0.0f, 1.0f);
	bgfx_set_view_clear(view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_alloc_transient_vertex_buffer(&vertices, 3, &bg.layout);
	memset(vertices.data, 0, 3 * BG_VERTEX_BYTES);
	bgfx_set_transient_vertex_buffer(0, &vertices, 0, 3);
	/* (every sampler the program has, with a texture of its type) */
	for (stage = 0; stage < stages; stage++)
	{
		bgfx_texture_handle_t blank = sampler_types[stage] == _xgpu_sampler_cube ? bg.blank_cube :
			sampler_types[stage] == _xgpu_sampler_3d ? bg.blank_volume : bg.blank;
		bgfx_uniform_handle_t sampler;

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		sampler = stage < D3DTSS_MAXSTAGES ? bg.samplers[stage] : bg.material_samplers[stage - D3DTSS_MAXSTAGES];
#else
		sampler = bg.samplers[stage];
#endif
		bgfx_set_texture((uint8_t)stage, sampler, BGFX_HANDLE_IS_VALID(blank) ? blank : bg.blank, UINT32_MAX);
	}
	/* (the Light effects' volumes: 3D textures of their own, as the draw
	draws nothing. bg_plasma_textures holds the last lit draw's, which at a
	map's first loading screen is none yet, handle 0, a 2D texture, and at
	the next one the last map's, let go since. Vulkan was asked for a 3D
	view of a 2D image there (the validation layers' VUID-VkImageViewCreateInfo-
	subResourceRange-01021), where AMD's AMDVLK crashed in game issue #2611) */
	if (plasma)
	{
		int slot;

		for (slot = 0; slot < 2; slot++)
			bgfx_set_texture((uint8_t)(BG_PLASMA_STAGE + slot), bg.plasma_samplers[slot], bg.white_volume,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP | BGFX_SAMPLER_MIP_POINT);
	}
	bgfx_set_state((state & ~BGFX_STATE_MSAA) | (samples > 1 ? BGFX_STATE_MSAA : 0), 0);
	bgfx_set_stencil((uint32_t)stencil, (uint32_t)(stencil >> 32));
	bgfx_submit(view, program, 0, BGFX_DISCARD_ALL);
	bg.warm_frame = bg.frame;
	return 1;
}
#endif

/* ---------- the draw as render_device.h has it (docs/renderer/DESIGN.md)

Each draw lowered to the interface's pipeline key and the values that go
with it, and with debug.draw_hash hashed (the rd_ draw hash): a line each
frame beside the draw hash's,

	rd hash: frame <n> tick <t> draws <d> clears <c> stream <hex> set <hex>

tools/draw_hash.py compares it too. It is taken from what the backend draws,
not from what the game handed the Direct3D 8 layer: once a calling file
draws through render_device.h, its draws must give the same rd_ hash as
before it moved. The content is hashed as the game laid it out (the vertex
bytes the draw reads, the textures' bytes), never by address or handle */

/* the kind of texture a stage samples, as the game bound it */
static uint32_t bg_rd_texture_kind(int stage)
{
	const D3DBaseTexture *texture = device.textures[stage];
	struct xgpu_texture_description description;

	if (!texture || !texture->Data)
		return _rd_texture_2d;
	xgpu_texture_describe(texture->Format, texture->Size, &description);
	return description.cube_map ? _rd_texture_cube : description.depth > 1 ? _rd_texture_volume : _rd_texture_2d;
}

/* a target's format as the game made the surface (D3DFMT_*), or none */
static uint32_t bg_rd_surface_format(const D3DSurface *surface)
{
	return surface && surface->Data ? (surface->Format >> D3DFORMAT_FORMAT_SHIFT) & 0xff : RD_LOWER_NO_TARGET;
}

/* what rd_lower.h lowers: the game's state as it stands, and its content's
facts (the HDR kind, set whether or not HDR is on; OpenSauce's and MCC's
bits) */
static void bg_rd_input(struct rd_lower_input *input)
{
	int stage;

	memcpy(input->render_state, D3D__RenderState, sizeof(input->render_state));
	for (stage = 0; stage < RD_TEXTURE_STAGES; stage++)
	{
		memcpy(input->stage_state[stage], D3D__TextureState[stage], sizeof(input->stage_state[stage]));
		input->texture_kind[stage] = bg_rd_texture_kind(stage);
	}
	input->viewport[0] = device.viewport.X;
	input->viewport[1] = device.viewport.Y;
	input->viewport[2] = device.viewport.Width;
	input->viewport[3] = device.viewport.Height;
	input->minimum_z = device.viewport.MinZ;
	input->maximum_z = device.viewport.MaxZ;
	input->color_format = bg_rd_surface_format(device.render_target);
	input->depth_format = bg_rd_surface_format(device.depth_stencil);
	input->hdr_kind = (uint32_t)hdr.kind;
	input->opensauce_model = xgpu_opensauce_model.active ? xgpu_opensauce_model.draw.features : 0;
	input->opensauce_lightmap = !xgpu_opensauce_model.active && xgpu_opensauce_lightmap.active ?
		xgpu_opensauce_lightmap.draw.features : 0;
	input->mcc_bump_attenuation = mcc_environment_shader_active() != 0;
}

/* a draw's pipeline key from the game's state (the clear's targets) */
static void bg_rd_pipeline_key(D3DPRIMITIVETYPE type, const uint32_t variant[2], struct rd_pipeline_key *key)
{
	struct rd_lower_input input;

	bg_rd_input(&input);
	rd_lower_pipeline_key(&input, (uint32_t)type, variant, key);
}

/* the frame's rd_ draw hash (debug.draw_hash) */
static struct draw_hash_frame bg_rd_frame = { DRAW_HASH_SEED, 0, 0, 0 };

/* (d3d8_draw_hash.inl's) */
static uint64_t draw_hash_texture_pixels(const D3DBaseTexture *texture);
unsigned char game_time_initialized(void);
long game_time_get(void);

/* HALO_RD_HASH_FAULT (tools/test_rd_hash.py): one part of the lowering made
wrong on purpose, which the rd_ hash must show and the draw hash must not.
Each changes one field of the key, the variant or the record */
static const char *const bg_rd_faults[] =
{
	"none", "blend_source", "blend_operation", "cull", "front_face", "color_write", "depth_compare",
	"stencil_operation", "back_stencil", "line_width", "color_format", "texture_kind", "alpha_compare",
	"extensions", "fog_end", "viewport", "depth_range", "sampler_filter", "stencil_reference", "constants",
	"attribute", "program", "stage_values",
};

static int bg_rd_fault(void)
{
	static int fault = -1;

	if (fault < 0)
	{
		const char *name = getenv("HALO_RD_HASH_FAULT");
		int index;

		fault = 0;
		for (index = 1; name && index < (int)(sizeof(bg_rd_faults) / sizeof(bg_rd_faults[0])); index++)
		{
			if (!strcmp(name, bg_rd_faults[index]))
				fault = index;
		}
		if (fault)
			platform_log("rd hash: lowering %s wrong on purpose (HALO_RD_HASH_FAULT)", bg_rd_faults[fault]);
	}
	return fault;
}

/* a draw the game handed over into the frame's rd_ hash (at the top of
bg_draw, whether or not bgfx then draws it), as render_device.h has it: its
pipeline key with its pixel variant; its programs by the game's identity
(the vertex program's code, the combiners' words); the values its draw
record holds and its stages' values; the device's vertex constants; its
textures' bytes; its vertices, each in one form (four floats a register, as
the vertex program reads them, the values no stream feeds included) and its
indices. So a draw from the game's immediate mode and the same draw from its
own vertices in frame memory hash the same. Nothing in it is a look's or the
window's: no translated shader, no target pixels, no samples or room above
white */
static void bg_rd_hash_draw(D3DPRIMITIVETYPE type, const struct vertex_shader_object *program,
	const struct vertex_shader_object *declaration, BOOL immediate, unsigned long first, unsigned long vertex_count,
	const WORD *indices, unsigned long index_count)
{
	static unsigned char *canonical;
	static unsigned long canonical_count;
	struct rd_lower_input input;
	struct rd_pixel_variant variant;
	struct rd_pipeline_key key;
	struct rd_draw_record record;
	struct rd_stage_values stage_values[RD_TEXTURE_STAGES];
	uint32_t variant_hash[2];
	uint64_t hash = DRAW_HASH_SEED;
	const unsigned char *vertices;
	int stage, fault = bg_rd_fault();
	float constants_fault[4] = { 0.5f, 0.0f, 0.0f, 0.0f };

	bg_rd_input(&input);
	rd_lower_pixel_variant(&input, &variant);
	if (fault == 11)
		variant.texture_kind[0] ^= 1;
	if (fault == 12)
		variant.alpha_compare ^= 1;
	if (fault == 13)
		variant.extensions ^= RD_EXTENSION_MCC_BUMP_ATTENUATION;
	rd_pixel_variant_hash(&variant, variant_hash);
	rd_lower_pipeline_key(&input, (uint32_t)type, variant_hash, &key);
	rd_lower_draw_values(&input, (uint32_t)vertex_count, indices ? (uint32_t)index_count : 0, &record);
	rd_lower_stage_values(&input, stage_values);
	switch (fault)
	{
	case 1: key.blend_source ^= 1; break;
	case 2: key.blend_operation ^= 1; break;
	case 3: key.cull ^= 3; break;
	case 4: key.front_face ^= 3; break;
	case 5: key.color_write ^= 1; break;
	case 6: key.depth_compare ^= 1; break;
	case 7: key.stencil_operations[0] ^= 1; break;
	case 8: key.stencil_operations[4] ^= 1; break;
	case 9: key.line_width ^= 2; break;
	case 10: key.color_format[0] ^= 1; break;
	case 14: record.fog_end += 1.0f; break;
	case 15: record.viewport[0] ^= 1; break;
	case 16: record.depth_range[1] += 0.5f; break;
	case 17: record.samplers[0].minify ^= 1; break;
	case 18: record.stencil_reference ^= 1; break;
	case 22: stage_values[0].bump_scale += 1.0f; break;
	}
	hash = draw_hash_bytes(hash, &key, sizeof(key));
	hash = draw_hash_word(hash, program->code_hash ^ (fault == 21 ? 1 : 0));
	hash = draw_hash_bytes(hash, D3D__RenderState, D3DRS_PS_MAX * sizeof(DWORD));
	hash = draw_hash_bytes(hash, &record, sizeof(record));
	hash = draw_hash_bytes(hash, stage_values, sizeof(stage_values));
	hash = draw_hash_floats(hash, &device.constants[0][0], XGPU_VERTEX_CONSTANT_COUNT * 4);
	if (fault == 19)
		hash = draw_hash_floats(hash, constants_fault, 4);
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		const D3DBaseTexture *texture = device.textures[stage];

		hash = draw_hash_word(hash, texture && texture->Data ? draw_hash_texture_pixels(texture) : 0);
	}
	if (immediate)
		vertices = (const unsigned char *)device.immediate_vertices;
	else
	{
		unsigned short provided = bg_vertex_provided(declaration);
		int reg;

		if (canonical_count < vertex_count)
		{
			unsigned char *grown = realloc(canonical, vertex_count * BG_VERTEX_BYTES);

			if (!grown)
				return;
			canonical = grown;
			canonical_count = vertex_count;
		}
		bg_vertices_convert(canonical, declaration, first, vertex_count);
		/* (the fault: the first register no stream feeds, in the first
		vertex) */
		for (reg = 0; fault == 20 && reg < XGPU_VERTEX_ATTRIBUTE_COUNT; reg++)
		{
			if (!(provided & (1U << reg)))
			{
				memcpy(canonical + reg * 16, constants_fault, sizeof(constants_fault));
				break;
			}
		}
		vertices = canonical;
	}
	hash = draw_hash_word(hash, vertex_count);
	hash = draw_hash_floats(hash, (const float *)vertices, vertex_count * XGPU_VERTEX_ATTRIBUTE_COUNT * 4);
	if (indices)
		hash = draw_hash_bytes(hash, indices, index_count * sizeof(WORD));
	draw_hash_frame_add(&bg_rd_frame, draw_hash_finish(hash), 0);
}

/* the frame's line (bg_present) */
static void bg_rd_hash_present(void)
{
	long tick = game_time_initialized() ? game_time_get() : -1;

	platform_log("rd hash: frame %lu tick %ld draws %lu clears %lu stream %016llx set %016llx", device.frame, tick,
		bg_rd_frame.draws, bg_rd_frame.clears, (unsigned long long)bg_rd_frame.stream,
		(unsigned long long)bg_rd_frame.set);
	draw_hash_frame_begin(&bg_rd_frame);
}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* ---------- Halo 2 mode's own passes (d3d8_gl.c's halo2_custom_fragment and
halo2_custom_pair, for bgfx)

Halo 2's passes the engine has no combiner program for - the models' per-pixel
relief and specular (h2_materials_render.c: the first-person guns' highlights
and reflections), their plasma glows and the plasma passes (h2_bugfix1.c: the
energy sword's blade) - hand the device GLSL of their own, written for
OpenGL's translated programs: a fragment program alone (the draw's
translated vertex program kept: its varyings xD0..xT3 and xFog, the
samplers tex0..tex3, texture_scale) or a vertex and fragment pair (the
vertex program reading the registers v0..v15, a packed normal as a uint,
and the vertex constants c[192]); their values in h2u. Under bgfx they were
never set (329495655), and those draws came out as the stand-ins' parts
draw: the SMG's dark base map alone, no blade. Here the same GLSL goes
through bg_vulkan_glsl as the translators' does; the pair's packed normals
read as the floats bg_vertex_element stages them as. Halo 3 mode's material
passes go the same way, with their textures past the four stages
(h3_materials_bgfx.inl). The main menu's lobby characters'
(h3_menu_characters.c) program reads the four alone and goes without them. */

#define BG_H2_UNIFORMS 56

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);
extern void (*h2_materials_custom_program)(const char *vertex_source, const char *fragment_source,
	const float *uniforms, int vec4_count);
unsigned char halo3_mode_active(void);
unsigned char h3_menu_character_program(const char *source);

static struct
{
	/* (a fragment program alone: h2u[0] the viewport, filled at the draw) */
	const char *fragment_source;
	float fragment_uniforms[BG_H2_UNIFORMS][4];
	int fragment_count;
	/* (a pair: h2u as the caller has them) */
	const char *pair_vertex_source, *pair_fragment_source;
	const float *pair_uniforms;
	int pair_count;
	/* the shaders made of each source, by its address and flags */
	struct
	{
		const char *source;
		int flags;
		struct bg_shader *shader;
	} made[64];
	int made_count;
} bg_h2;

/* a pair's vertex program as bgfx stages the registers: four floats each,
a packed normal already unpacked */
static char *bg_h2_vertex_staged(const char *source)
{
	struct xgpu_text text = { 0 };
	int index;

	xgpu_text_append(&text, "%s", source);
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
	{
		char from[64], to[64];

		snprintf(from, sizeof(from), "layout(location = %d) in uint v%d_packed;", index, index);
		snprintf(to, sizeof(to), "layout(location = %d) in vec4 v%d_in;", index, index);
		if (strstr(text.buffer, from))
		{
			char *at = strstr(text.buffer, from);
			struct xgpu_text out = { 0 };

			xgpu_text_append(&out, "%.*s%s%s", (int)(at - text.buffer), text.buffer, to, at + strlen(from));
			free(text.buffer);
			text = out;
			snprintf(from, sizeof(from), "unpack_normpacked3(v%d_packed)", index);
			snprintf(to, sizeof(to), "v%d_in.xyz", index);
			while ((at = strstr(text.buffer, from)) != NULL)
			{
				struct xgpu_text again = { 0 };

				xgpu_text_append(&again, "%.*s%s%s", (int)(at - text.buffer), text.buffer, to, at + strlen(from));
				free(text.buffer);
				text = again;
			}
		}
	}
	/* (the unpacking function itself, no longer called) */
	{
		char *at = strstr(text.buffer, "vec3 unpack_normpacked3(uint p)");

		if (at)
		{
			char *end = strstr(at, "\n}\n");
			struct xgpu_text out = { 0 };

			if (end)
			{
				xgpu_text_append(&out, "%.*s%s", (int)(at - text.buffer), text.buffer, end + 3);
				free(text.buffer);
				text = out;
			}
		}
	}
	return text.buffer;
}

/* a pass's fragment program as bgfx makes it: H2_PASS_HELD defined, each
pass's output held in 0..1 as Halo 2's combiners hold it
(h2_materials_render.c's model pass; OpenGL's is made without it) */
static char *bg_h2_fragment_held(const char *source)
{
	static const char version[] = "#version 450 core\n";
	struct xgpu_text text = { 0 };

	if (!strncmp(source, version, sizeof(version) - 1))
		xgpu_text_append(&text, "%s#define H2_PASS_HELD 1\n%s", version, source + sizeof(version) - 1);
	else
		xgpu_text_append(&text, "%s", source);
	return text.buffer;
}

/* a pass's fragment program's samplers, as it declares them ("uniform
samplerCube tex3;"): two bits a stage, _xgpu_sampler_2d, _3d or _cube; a
stage it does not name, none */
static uint32_t bg_h2_sampler_types(const char *source)
{
	uint32_t types = 0;
	const char *at = source;

	while ((at = strstr(at, "uniform sampler")) != NULL)
	{
		const char *kind = at + 15;
		int stage, type = !strncmp(kind, "Cube", 4) ? _xgpu_sampler_cube : !strncmp(kind, "3D", 2) ? _xgpu_sampler_3d :
			!strncmp(kind, "2D", 2) ? _xgpu_sampler_2d : _xgpu_sampler_none;

		at = kind;
		while (*at && *at != ' ' && *at != ';' && *at != '\n')
			at++;
		while (*at == ' ')
			at++;
		if (type != _xgpu_sampler_none && !strncmp(at, "tex", 3) && sscanf(at + 3, "%d", &stage) == 1 && stage >= 0 &&
			stage < BG_STAGES)
		{
			types &= ~(3U << (stage * 2));
			types |= (uint32_t)type << (stage * 2);
		}
	}
	return types;
}

static struct bg_shader *bg_h2_shader(const char *source, BOOL fragment, int flags)
{
	struct bg_shader *shader;
	int index;

	for (index = 0; index < bg_h2.made_count; index++)
	{
		if (bg_h2.made[index].source == source && bg_h2.made[index].flags == flags)
			return bg_h2.made[index].shader;
	}
	if (fragment)
	{
		char *held = bg_h2_fragment_held(source);

		shader = held ? bg_shader_get(held, TRUE, flags, "Halo 2 pass fragment", FALSE) : &bg_failed_shader;
		free(held);
		if (shader != &bg_failed_shader)
			shader->sampler_types = bg_h2_sampler_types(source);
	}
	else
	{
		char *staged = bg_h2_vertex_staged(source);

		shader = staged ? bg_shader_get(staged, FALSE, 0, "Halo 2 pass vertex", FALSE) : &bg_failed_shader;
		free(staged);
	}
	if (bg_h2.made_count < (int)(sizeof(bg_h2.made) / sizeof(bg_h2.made[0])))
	{
		bg_h2.made[bg_h2.made_count].source = source;
		bg_h2.made[bg_h2.made_count].flags = flags;
		bg_h2.made[bg_h2.made_count++].shader = shader;
	}
	return shader;
}

static void bg_h2_fragment_set(const char *source, const float *uniforms, int vec4_count)
{
	/* (the lobby characters' materials are made for their program wherever this pointer is set -
	h3_level.c, menu_pixel_light -: without it their undyed maps were drawn by the parts' own
	combiners, white armour patched in the bump and change colour maps' purple and cyan) */
	if (source && halo3_mode_active() && !h3_menu_character_program(source) && !bg_h3m_fragment_allowed())
		source = NULL;
	bg_h2.fragment_source = source;
	if (vec4_count > BG_H2_UNIFORMS - 1)
		vec4_count = BG_H2_UNIFORMS - 1;
	bg_h2.fragment_count = source ? vec4_count + 1 : 0;
	if (source && uniforms && vec4_count > 0)
		memcpy(&bg_h2.fragment_uniforms[1][0], uniforms, sizeof(float) * 4 * (size_t)vec4_count);
}

static void bg_h2_pair_set(const char *vertex_source, const char *fragment_source, const float *uniforms, int vec4_count)
{
	if (!vertex_source || !fragment_source || halo3_mode_active())
	{
		bg_h2.pair_vertex_source = bg_h2.pair_fragment_source = NULL;
		bg_h2.pair_uniforms = NULL;
		bg_h2.pair_count = 0;
		return;
	}
	bg_h2.pair_vertex_source = vertex_source;
	bg_h2.pair_fragment_source = fragment_source;
	bg_h2.pair_uniforms = uniforms;
	bg_h2.pair_count = vec4_count > BG_H2_UNIFORMS ? BG_H2_UNIFORMS : vec4_count;
}

static void bg_h2_occlusion(float z_near, float z_far, float strength);
static void bg_sun_install(void);

#ifdef HALO_SHADER_PREP
extern void (*halo_gpu_level_loading)(const char *name);
static void prep_level_loading(const char *name);
#endif

static void bg_h2_install(void)
{
	extern int halo_custom_fragment_bgfx;

	extern void (*halo_occlusion_pass)(float z_near, float z_far, float strength);

	halo_custom_fragment_program = bg_h2_fragment_set;
	halo_custom_fragment_bgfx = 1;
	halo_occlusion_pass = bg_h2_occlusion;
	h2_materials_custom_program = bg_h2_pair_set;
#ifdef HALO_SHADER_PREP
	halo_gpu_level_loading = prep_level_loading;
#endif
	bg_sun_install();
}

/* the draw's program when a pass of Halo 2's is set (*taken TRUE; NULL: not
made yet, the draw left out), else NULL with *taken FALSE */
static struct bg_program *bg_h2_program(struct vertex_shader_object *program, BOOL immediate, int flags, BOOL *taken,
	BOOL *failed)
{
	struct bg_shader *vertex, *fragment;
	struct bg_program *entry;

	*taken = *failed = FALSE;
	if (bg_h2.pair_vertex_source)
	{
		vertex = bg_h2_shader(bg_h2.pair_vertex_source, FALSE, 0);
		fragment = bg_h2_shader(bg_h2.pair_fragment_source, TRUE, flags);
	}
	else if (bg_h2.fragment_source)
	{
		vertex = bg_h3m_vertex_extra ? bg_h3m_vertex_shader(program, immediate) :
			bg_vertex_shader_world(program, immediate, FALSE, FALSE, FALSE);
		fragment = bg_h2_shader(bg_h2.fragment_source, TRUE, flags);
	}
	else
		return NULL;
	*taken = TRUE;
	if (!bg_shader_ready(vertex) || !bg_shader_ready(fragment))
	{
		*failed = vertex->failed || fragment->failed;
		bg_shader_hurry(vertex);
		bg_shader_hurry(fragment);
		return NULL;
	}
	entry = bg_program_entry(vertex, fragment);
	if (!BGFX_HANDLE_IS_VALID(entry->program))
	{
		*failed = TRUE;
		return NULL;
	}
	return entry;
}

/* its values, set for the draw */
static void bg_h2_uniforms_set(void)
{
	if (bg_h2.pair_vertex_source)
	{
		if (bg_h2.pair_uniforms && bg_h2.pair_count > 0)
			bgfx_set_uniform(bg.h2u, bg_h2.pair_uniforms, (uint16_t)bg_h2.pair_count);
		return;
	}
	if (!bg_h2.fragment_source)
		return;
	bg_h2.fragment_uniforms[0][0] = (float)scaled_pixel((float)device.viewport.X, bg.target_scale[0]);
	bg_h2.fragment_uniforms[0][1] = (float)scaled_pixel((float)device.viewport.Y, bg.target_scale[1]);
	bg_h2.fragment_uniforms[0][2] = (float)scaled_pixel((float)(device.viewport.X + device.viewport.Width), bg.target_scale[0]) -
		bg_h2.fragment_uniforms[0][0];
	bg_h2.fragment_uniforms[0][3] = (float)scaled_pixel((float)(device.viewport.Y + device.viewport.Height), bg.target_scale[1]) -
		bg_h2.fragment_uniforms[0][1];
	bgfx_set_uniform(bg.h2u, &bg_h2.fragment_uniforms[0][0], (uint16_t)bg_h2.fragment_count);
}

#ifdef HALO_SHADER_PREP
/* ---------- a Halo 2 or 3 level's passes' pipelines, made at its loading screen

A pass's draws (bg_h2_program) go through GLSL of Halo 2's or 3's own, which
the shader prep's lists (by the game's vertex program and pixel key,
d3d8_shader_prep.inl) cannot name: their programs were listed by the
shaders' hashes (map-<name>.programs, bg_warm), but their pipelines were made
by the level's first frames, every launch (Construct's first frame made 113
on an M4, 286 ms). Each level's are listed in the cache folder too
(map-<name>.passes: the two shaders by the hashes the folder keeps them by,
the draw's state, its targets' kinds and the samplers' types), and from the
level's next load on they are made while its loading screen is up
(halo_gpu_level_loading, from halo2_mode.c as its load begins), each by a
draw of nothing into a small frame buffer of its own
(bg_pipeline_warm_stages), as the shader prep's are. What the screen has not
made when it goes is left to the draws, as before: none of it is done in
play, and the game's state is never touched. */

unsigned char h2_loading_active(void);
unsigned char h3_loading_active(void);

/* the most made a frame of the loading screen */
#define BG_H2_PIPELINES_A_FRAME 96

struct bg_h2_pipeline_record
{
	Uint64 vertex, fragment;
	uint64_t state, stencil;
	uint32_t target, sampler_types;
};

struct bg_h2_seen
{
	struct bg_h2_seen *next;
	Uint64 hash;
};

static struct
{
	/* the level now loaded (its name as its file's, lower case), its list's
	file, and the records it has */
	char map[64];
	FILE *file;
	struct bg_h2_seen *seen[BG_SHADER_BUCKETS];
	/* the level whose load began (the game's thread, under bg_jobs.lock) */
	char loading_map[64];
	BOOL loading_pending;
	/* its records to make at the loading screen, which are done, how many
	were made, and when it began */
	struct bg_h2_pipeline_record *records;
	unsigned char *done;
	unsigned long count, done_count, made;
	double started;
} bg_h2p;

/* a level's name as the lists have it: its file's, without a folder or an
extension, in lower case */
static void bg_h2p_name(char *out, size_t size, const char *name)
{
	const char *start = name ? name : "", *at;
	size_t length = 0;

	for (at = start; *at; at++)
	{
		if (*at == '\\' || *at == '/')
			start = at + 1;
	}
	for (at = start; *at && *at != '.' && length + 1 < size; at++)
		out[length++] = *at >= 'A' && *at <= 'Z' ? (char)(*at - 'A' + 'a') : *at;
	out[length] = 0;
}

static FILE *bg_h2p_open(const char *map, const char *mode)
{
	char path[1200];

	if (!*bg_jobs.folder || !*map)
		return NULL;
	snprintf(path, sizeof(path), "%s/map-%s.passes", bg_jobs.folder, map);
	return fopen(path, mode);
}

/* whether the level's list has the record (adding it) */
static BOOL bg_h2p_known(const struct bg_h2_pipeline_record *record)
{
	Uint64 hash = bg_hash(record, sizeof(*record), 14695981039346656037ULL);
	struct bg_h2_seen **bucket = &bg_h2p.seen[hash % BG_SHADER_BUCKETS], *entry;

	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->hash == hash)
			return TRUE;
	}
	if ((entry = calloc(1, sizeof(*entry))) != NULL)
	{
		entry->hash = hash;
		entry->next = *bucket;
		*bucket = entry;
	}
	return FALSE;
}

/* (prep_level_loading, on the game's thread) a level's load begins: its
list read at the next frame, on bgfx's */
static void bg_h2p_level_loading(const char *name)
{
	pthread_mutex_lock(&bg_jobs.lock);
	bg_h2p_name(bg_h2p.loading_map, sizeof(bg_h2p.loading_map), name);
	bg_h2p.loading_pending = TRUE;
	pthread_mutex_unlock(&bg_jobs.lock);
}

static void bg_h2p_records_free(void)
{
	free(bg_h2p.records);
	free(bg_h2p.done);
	bg_h2p.records = NULL;
	bg_h2p.done = NULL;
	bg_h2p.count = bg_h2p.done_count = bg_h2p.made = 0;
}

/* the level's list: the one its draws add to, and what its loading screen makes */
static void bg_h2p_begin(const char *map)
{
	struct bg_h2_pipeline_record record;
	unsigned long bucket, capacity = 0;
	FILE *file;

	bg_h2p_records_free();
	if (bg_h2p.file)
		fclose(bg_h2p.file);
	bg_h2p.file = NULL;
	for (bucket = 0; bucket < BG_SHADER_BUCKETS; bucket++)
	{
		while (bg_h2p.seen[bucket])
		{
			struct bg_h2_seen *next = bg_h2p.seen[bucket]->next;

			free(bg_h2p.seen[bucket]);
			bg_h2p.seen[bucket] = next;
		}
	}
	snprintf(bg_h2p.map, sizeof(bg_h2p.map), "%s", map);
	if ((file = bg_h2p_open(map, "rb")) == NULL)
		return;
	while (fread(&record, sizeof(record), 1, file) == 1)
	{
		if (bg_h2p_known(&record))
			continue;
		if (bg_h2p.count == capacity)
		{
			struct bg_h2_pipeline_record *grown;

			capacity = capacity ? capacity * 2 : 256;
			if (!(grown = realloc(bg_h2p.records, capacity * sizeof(*grown))))
				break;
			bg_h2p.records = grown;
		}
		bg_h2p.records[bg_h2p.count++] = record;
	}
	fclose(file);
	bg_h2p.done = bg_h2p.count ? calloc(bg_h2p.count, 1) : NULL;
	if (!bg_h2p.done)
		bg_h2p.count = 0;
	bg_h2p.started = stats_seconds();
	if (bg_h2p.count)
		platform_log("pipelines: %s: making %lu of its passes' at the loading screen", map, bg_h2p.count);
}

/* a draw of a pass's program (bg_draw): its pipeline into the level's list,
the first time the level draws it */
static void bg_h2_pipeline_note(const struct bg_program *entry, uint64_t state, uint32_t stencil, uint32_t back_stencil)
{
	struct bg_h2_pipeline_record record;

	if (!*bg_h2p.map || !*bg_jobs.folder)
		return;
	memset(&record, 0, sizeof(record));
	record.vertex = entry->vertex->hash;
	record.fragment = entry->fragment->hash;
	/* (multisampling follows the target where the list is read) */
	record.state = state & ~BGFX_STATE_MSAA;
	record.stencil = stencil | (uint64_t)back_stencil << 32;
	record.target = (uint32_t)bg_target_kinds();
	record.sampler_types = entry->vertex->sampler_types | entry->fragment->sampler_types;
	if (bg_h2p_known(&record))
		return;
	if (!bg_h2p.file)
		bg_h2p.file = bg_h2p_open(bg_h2p.map, "ab");
	if (bg_h2p.file && fwrite(&record, sizeof(record), 1, bg_h2p.file) == 1)
		fflush(bg_h2p.file);
}

static void bg_h2p_end(const char *why)
{
	platform_log("pipelines: %s: %lu of %lu of its passes' made at the loading screen, in %.1f s%s", bg_h2p.map,
		bg_h2p.made, bg_h2p.count, stats_seconds() - bg_h2p.started, why);
	bg_h2p_records_free();
	bg_pipelines_warmed();
}

/* each frame (bg_warm): a level whose load began, and its loading screen's
pipelines, as far as the frame's room goes */
static void bg_h2_pipelines_frame(void)
{
	unsigned long index, drawn = 0;

	if (bg_h2p.loading_pending)
	{
		char map[64];

		pthread_mutex_lock(&bg_jobs.lock);
		snprintf(map, sizeof(map), "%s", bg_h2p.loading_map);
		bg_h2p.loading_pending = FALSE;
		pthread_mutex_unlock(&bg_jobs.lock);
		bg_h2p_begin(map);
	}
	if (!bg_h2p.count)
		return;
	/* (only while the screen is up: in play the draws make their own) */
	if (!h2_loading_active() && !h3_loading_active())
	{
		bg_h2p_end("; the rest at their draws");
		return;
	}
	for (index = 0; index < bg_h2p.count && drawn < BG_H2_PIPELINES_A_FRAME; index++)
	{
		const struct bg_h2_pipeline_record *record = &bg_h2p.records[index];
		struct bg_shader *vertex, *fragment;
		unsigned char types[BG_STAGES];
		int stage, warmed;

		if (bg_h2p.done[index])
			continue;
		vertex = bg_shader_cached(record->vertex, FALSE);
		fragment = bg_shader_cached(record->fragment, TRUE);
		/* (not in the cache folder, or failed: its draws make it, as before) */
		if (!vertex || !fragment || vertex->failed || fragment->failed)
		{
			bg_h2p.done[index] = 1;
			bg_h2p.done_count++;
			continue;
		}
		/* (still on a compiler thread: a later frame's) */
		if (!bg_shader_ready(vertex) || !bg_shader_ready(fragment))
		{
			if (vertex->failed || fragment->failed)
			{
				bg_h2p.done[index] = 1;
				bg_h2p.done_count++;
			}
			continue;
		}
		for (stage = 0; stage < BG_STAGES; stage++)
			types[stage] = (unsigned char)((record->sampler_types >> (stage * 2)) & 3);
		warmed = bg_pipeline_warm_stages(vertex, fragment, types, BG_STAGES, FALSE, record->state, record->stencil,
			record->target);
		/* (no room left this frame) */
		if (!warmed)
			break;
		if (warmed > 0)
		{
			drawn++;
			bg_h2p.made++;
		}
		bg_h2p.done[index] = 1;
		bg_h2p.done_count++;
	}
	if (bg_h2p.done_count >= bg_h2p.count)
		bg_h2p_end("");
}
#endif

/* display.lighting "max": the sun's shadow map */
extern int nv2a_world_output;
#define BG_SUN_UNIFORM_DEPTH_RANGE 16
#include "h2_sun_shadows_bgfx.inl"
#endif

static void bg_draw(D3DPRIMITIVETYPE type, BOOL immediate, unsigned long first, unsigned long vertex_count,
	const WORD *indices, unsigned long index_count, unsigned long rebase)
{
	struct vertex_shader_object *program = current_program();
	struct vertex_shader_object *declaration = device.vertex_shader;
	struct nv2a_pixel_shader_key key;
	struct bg_shader *vertex_shader, *fragment_shader;
	bgfx_program_handle_t handle;
	bgfx_transient_vertex_buffer_t vertices;
	bgfx_transient_index_buffer_t generated_indices;
	bgfx_vertex_buffer_handle_t cached = BGFX_INVALID_HANDLE, own_vertices = BGFX_INVALID_HANDLE;
	bgfx_dynamic_vertex_buffer_handle_t cached_dynamic = BGFX_INVALID_HANDLE;
	/* (the first vertex in cached_dynamic, and a slot of the pool's for a
	draw past the transient vertices: bg_pool_take) */
	unsigned long cached_start = 0;
	struct bg_pool_slot own_slot;
	BOOL own_pooled = FALSE;
	struct bg_program *drawn_program = NULL;
	bgfx_index_buffer_handle_t own_indices = BGFX_INVALID_HANDLE;
	float texture_scale[4][4];
	unsigned short rect[4];
	unsigned long generated, uniform_bytes, transient_need;
	uint32_t stencil, back_stencil, rgba, constants[2];
	uint64_t state, passes[2];
	BOOL two_passes = FALSE;
	BOOL has_depth, native, starved = FALSE, past_cap = FALSE, failed = FALSE;
	/* (the game's wireframe, a filled primitive's: bg_wire_indices) */
	BOOL wire = D3D__RenderState[D3DRS_FILLMODE] == D3DFILL_WIREFRAME && type >= D3DPT_TRIANGLELIST &&
		type <= D3DPT_POLYGON;
	unsigned int plasma_mask;
	int stage, flags = 0;
	/* (a pass of Halo 2's own program: bg_h2_program - not one the shader
	prep's lists can make again) */
	BOOL h2_pass = FALSE;

	if (!vertex_count || !program || !declaration || !program->instructions)
	{
		draw_list_skip("no program");
		return;
	}
	if (vertex_count > 0xffff)
	{
		draw_list_skip("too many vertices");
		bg.skipped++;
		return;
	}
	if (debug_skip_vertex_shader(program->id))
	{
		draw_list_skip("skip list");
		return;
	}
	/* (as render_device.h has it, before anything here decides not to draw
	it: debug.draw_hash's rd_ hash) */
	if (draw_hash_enabled())
		bg_rd_hash_draw(type, program, declaration, immediate, first, vertex_count, indices, index_count);
	/* (the mipmapped copies of the render targets it samples, made before
	any of its state is set: they draw) */
	bg_composites_prepare();

	/* the pixel shader's key (prepare_draw's), the textures first: their
	sampler types are part of it (bgfx keeps what is set until the submit) */
	memset(&key, 0, sizeof(key));
	memcpy(key.combiner_state, D3D__RenderState, sizeof(key.combiner_state));
	memset(&key.combiner_state[D3DRS_PSCONSTANT0_0], 0, 16 * sizeof(DWORD));
	key.combiner_state[D3DRS_PSFINALCOMBINERCONSTANT0] = 0;
	key.combiner_state[D3DRS_PSFINALCOMBINERCONSTANT1] = 0;
	key.texture_modes = D3D__RenderState[D3DRS_PSTEXTUREMODES];
	/* (MCC's alternate bump flag on an environment shader: mcc_environment_shader_gl.c) */
	key.mcc_bump_attenuation = mcc_environment_shader_active();
	bg_bind_textures(&key, texture_scale);
	if (!bg_bind_targets(&has_depth) ||
		!bg_target_rect((float)device.viewport.X, (float)device.viewport.Y, (float)device.viewport.Width,
			(float)device.viewport.Height, rect))
	{
		draw_list_skip("no target");
		bgfx_discard(BGFX_DISCARD_ALL);
		bg.skipped++;
		return;
	}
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
	/* (multisampled: the alpha test covers samples, as the OpenGL path's) */
	if (bg.target_samples > 1 && key.alpha_test_function && !D3D__RenderState[D3DRS_ALPHABLENDENABLE])
		key.alpha_test_samples = (unsigned char)bg.target_samples;
	key.fog_enable = D3D__RenderState[D3DRS_FOGENABLE] != 0;
	key.fog_table_mode = (unsigned char)D3D__RenderState[D3DRS_FOGTABLEMODE];
	key.hdr = hdr_draw_tag();
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a Halo 3 level's model draw with its light at a quarter: its colour
	times 4, nv2a_psh.c, and its fog colour at a quarter - opaque, or
	blended over by its alpha; as the OpenGL path's prepare_draw) */
	{
		extern int halo_h3_model_scale_draw;

		bg_h3_quarter_fog = FALSE;
		if (halo_h3_model_scale_draw && key.hdr == _xgpu_hdr_tag_none && (!D3D__RenderState[D3DRS_ALPHABLENDENABLE] ||
			(D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA && D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA)))
		{
			key.hdr = NUMBER_OF_XGPU_HDR_TAGS;
			bg_h3_quarter_fog = TRUE;
		}
		if (halo_h3_sky_layer && key.hdr == _xgpu_hdr_tag_none)
			key.hdr = (unsigned char)H3_SKY_LAYER_DRAW_TAG();
	}
#endif
	/* (an OpenSauce map's model shader extensions: bg_draw_program; its
	directional lightmaps) */
	key.opensauce_model = bg_opensauce_model_prepare();
	key.opensauce_lightmap = key.opensauce_model ? 0 : bg_opensauce_lightmap_prepare();

	{
		struct bg_program *entry;

		flags = has_depth && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] ? _bg_shader_depth_bias : 0;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		{
			BOOL taken;

			entry = bg_h2_program(program, immediate, flags, &taken, &failed);
			plasma_mask = 0;
			h2_pass = taken;
			if (taken)
			{
				key.per_pixel_lighting = 0;
				key.plasma_model = 0;
				key.opensauce_model = key.opensauce_lightmap = 0;
			}
			else
				entry = bg_draw_program(program, immediate, &key, flags, &plasma_mask, &failed);
		}
#else
		entry = bg_draw_program(program, immediate, &key, flags, &plasma_mask, &failed);
#endif
		drawn_program = entry;

		handle = entry ? entry->program : (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
#ifdef HALO_SHADER_PREP
		if (entry && !h2_pass && entry->noted != shader_prep_serial)
		{
			prep_note(&entry->noted, program, immediate, key.per_pixel_lighting != 0, plasma_mask != 0,
				flags != 0, declaration->packed_mask, &key);
		}
#endif
		vertex_shader = entry ? entry->vertex : NULL;
		fragment_shader = entry ? entry->fragment : NULL;
	}
	native = !wire && !indices && type != D3DPT_QUADLIST && type != D3DPT_TRIANGLEFAN && type != D3DPT_POLYGON &&
		type != D3DPT_LINELOOP;
	generated = native ? 0 : wire ? bg_wire_triangles(type, indices ? index_count : vertex_count) * 2 * 3 :
		bg_index_count(type, indices ? index_count : vertex_count);
	/* (Metal copies both shaders' uniform blocks for each draw, into a frame's
	space that is not to be overrun) */
	uniform_bytes = vertex_shader && fragment_shader ?
		((vertex_shader->uniform_size + 255) & ~255UL) + ((fragment_shader->uniform_size + 255) & ~255UL) : 0;
#ifdef HALO_SHADER_PREP
	/* (a map's first frame drawn first through every shader, unseen, is
	there to make the pipelines: a draw with a program, state and target an
	earlier draw of the pass had makes none, so it is left out, leaving its
	room to those that do. b30 has 13,965 such draws, most of them a part's
	other levels of detail and permutations, and its uniform space ran out
	after 4,014. Before the vertex cache, so a range only such a draw has is
	neither converted nor kept) */
	if (BGFX_HANDLE_IS_VALID(handle) && render_enumerate_active() &&
		bg_enumerate_repeat(handle, bg_state(has_depth, &stencil, &back_stencil, &rgba) |
			(wire ? BGFX_STATE_PT_LINES : bg_topology(type)), stencil, back_stencil))
	{
		draw_list_skip("shader prep's repeat");
		bgfx_discard(BGFX_DISCARD_ALL);
		bg.skipped++;
		bg.enumerate_repeats++;
		return;
	}
#endif
	/* (a Halo 2 pass draws with GLSL of its own, a pair's vertex program
	among it, which may read any register: all of them count) */
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	bg_vertex_stream_entry = NULL;
	bg_vertex_stream_reused = FALSE;
#endif
	if (!immediate && BGFX_HANDLE_IS_VALID(handle))
		cached = bg_vertex_cache_get(declaration, h2_pass ? 0xffff : program->bg_vertex_inputs, first, vertex_count,
			&cached_dynamic, &cached_start);
#ifdef HALO_SHADER_PREP
	/* (and it leaves half of the frame's uniform space and transient
	buffers to the frame that is shown: past it, its draws are left out) */
	if (BGFX_HANDLE_IS_VALID(handle) && render_enumerate_active() &&
		!bg_enumerate_room(uniform_bytes,
			BGFX_HANDLE_IS_VALID(cached) || BGFX_HANDLE_IS_VALID(cached_dynamic) ? 0 : vertex_count, generated))
	{
		draw_list_skip("shader prep's room");
		bgfx_discard(BGFX_DISCARD_ALL);
		bg.skipped++;
		bg.enumerate_skipped++;
		return;
	}
	if (render_enumerate_active())
		bg.enumerate_drawn++;
#endif
	if (!BGFX_HANDLE_IS_VALID(handle) || (!native && !generated))
	{
		if (!BGFX_HANDLE_IS_VALID(handle))
		{
			draw_list_skip(failed ? "shader failed" : "shader not made yet");
			if (!h2_pass)
				bg_shader_skipped(program, immediate, &key, flags, failed);
		}
		else
			draw_list_skip("no primitives");
		/* (drop the textures set for it) */
		bgfx_discard(BGFX_DISCARD_ALL);
		bg.skipped++;
		return;
	}
	/* a frame past the ceiling on its transient bytes: the draw is left out
	(bg_transient_cap) */
	transient_need = (BGFX_HANDLE_IS_VALID(cached) || BGFX_HANDLE_IS_VALID(cached_dynamic) || BG_STREAM_REUSED ? 0 :
		(unsigned long)vertex_count * BG_VERTEX_BYTES) + generated * sizeof(WORD);
	if (bg.transient_bytes + transient_need > BG_TRANSIENT_LIMIT(immediate, transient_need))
	{
		static BOOL capped;

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		static BOOL view_capped;

		if (bg.transient_bytes + transient_need <= bg_transient_cap())
		{
			if (!view_capped)
				platform_log("bgfx: a split screen frame passed view %d's share of its %lu MB of transient vertices "
					"and indices (the share ends at %lu MB); that view's draws past it are left out, the other views "
					"keep theirs", bg.view_share + 1, bg_transient_cap() >> 20, bg.view_share_end >> 20);
			view_capped = TRUE;
		}
		else
#endif
		if (!capped)
			platform_log("bgfx: a frame passed %lu MB of transient vertices and indices (HALO_BGFX_TRANSIENT_CAP_MB); "
				"its draws past it are left out", bg_transient_cap() >> 20);
		capped = TRUE;
		starved = past_cap = TRUE;
	}
	else if (transient_need && bg.transient_bytes <= (64UL << 20) && bg.transient_bytes + transient_need > (64UL << 20))
	{
		static BOOL grown;

		if (!grown)
			platform_log("bgfx: a frame needs more than 64 MB of transient vertices and indices; the buffers grow "
				"(up to %lu MB)", bg_transient_cap() >> 20);
		grown = TRUE;
	}
	/* a frame whose transient vertices or indices ran out (a map as dense
	as SPV3's b30, game issue #1801): the draw's own buffers, made for it and
	let go after its submit (bgfx keeps them until the frame is drawn), as
	OpenGL streams any amount. Slower than the transient ones, so only past
	them; left out only if bgfx has no buffer left to give */
	if (!starved && !BGFX_HANDLE_IS_VALID(cached) && !BGFX_HANDLE_IS_VALID(cached_dynamic) && !BG_STREAM_REUSED &&
		bgfx_get_avail_transient_vertex_buffer((uint32_t)(vertex_count + BG_OVERLAY_RESERVE_VERTICES), &bg.layout) <
			vertex_count + BG_OVERLAY_RESERVE_VERTICES)
	{
		const bgfx_memory_t *memory = bgfx_alloc((uint32_t)(vertex_count * BG_VERTEX_BYTES));

		if (immediate)
			memcpy(memory->data, device.immediate_vertices, vertex_count * BG_VERTEX_BYTES);
		else
			bg_vertices_convert(memory->data, declaration, first, vertex_count);
		/* (a slot of the pool's, given back after the submit, if it has one:
		no buffer made and freed for the draw) */
		if (bg_pool_take(vertex_count, &own_slot))
		{
			own_pooled = TRUE;
			bgfx_update_dynamic_vertex_buffer(bg_vpool.pages[own_slot.page], (uint32_t)own_slot.start, memory);
		}
		else
		{
			own_vertices = bgfx_create_vertex_buffer(memory, &bg.layout, BGFX_BUFFER_NONE);
			starved = !BGFX_HANDLE_IS_VALID(own_vertices);
		}
	}
	if (!starved && generated && bgfx_get_avail_transient_index_buffer((uint32_t)generated, false) < generated)
	{
		const bgfx_memory_t *memory = bgfx_alloc((uint32_t)(generated * sizeof(WORD)));

		bg_draw_indices(type, wire, indices, indices ? index_count : vertex_count, rebase, (WORD *)memory->data);
		own_indices = bgfx_create_index_buffer(memory, BGFX_BUFFER_NONE);
		starved = !BGFX_HANDLE_IS_VALID(own_indices);
	}
	if (own_pooled || BGFX_HANDLE_IS_VALID(own_vertices) || BGFX_HANDLE_IS_VALID(own_indices) || (starved && !past_cap))
	{
		static BOOL logged;

		if (!logged)
			platform_log("bgfx: a frame ran out of transient vertices or indices; its draws past them are drawn from "
				"buffers of their own");
		logged = TRUE;
	}
	if (starved)
	{
		/* (no buffer left: the scene loses this draw; the picture is still
		presented, bg_blit) */
		static BOOL logged;

		if (!logged)
			platform_log("bgfx: no buffer left for a draw past the frame's transient vertices or indices; it is left out");
		logged = TRUE;
		if (BGFX_HANDLE_IS_VALID(own_vertices))
			bgfx_destroy_vertex_buffer(own_vertices);
		if (own_pooled)
			bg_pool_give(&own_slot);
		draw_list_skip("no buffer");
		bg.stat_starved++;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		if (bg_view_room_on())
			bg.stat_view_left_out[bg_view_slot()]++;
#endif
		bgfx_discard(BGFX_DISCARD_ALL);
		bg.skipped++;
		return;
	}
	if (own_pooled || BGFX_HANDLE_IS_VALID(own_vertices) || BGFX_HANDLE_IS_VALID(own_indices))
		bg.stat_overflow++;
	bg.uniform_bytes += uniform_bytes;
	bg.transient_bytes += transient_need;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	if (bg_view_room_on())
		bg.view_bytes[bg_view_slot()] += transient_need;
#endif

	/* the vertices: every input register, from the declaration's elements or
	the current values the declaration leaves out (immediate vertices are
	all sixteen registers already) */
	if (BGFX_HANDLE_IS_VALID(cached))
	{
		bgfx_set_vertex_buffer(0, cached, 0, (uint32_t)vertex_count);
		bg.stat_cached_vertices += vertex_count;
	}
	else if (BGFX_HANDLE_IS_VALID(cached_dynamic))
	{
		bgfx_set_dynamic_vertex_buffer(0, cached_dynamic, (uint32_t)cached_start, (uint32_t)vertex_count);
		bg.stat_cached_vertices += vertex_count;
	}
	else if (own_pooled)
	{
		bgfx_set_dynamic_vertex_buffer(0, bg_vpool.pages[own_slot.page], (uint32_t)own_slot.start, (uint32_t)vertex_count);
		bg.stat_streamed_vertices += vertex_count;
	}
	else if (BGFX_HANDLE_IS_VALID(own_vertices))
	{
		bgfx_set_vertex_buffer(0, own_vertices, 0, (uint32_t)vertex_count);
		bg.stat_streamed_vertices += vertex_count;
	}
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	else if (bg_vertex_stream_reused)
	{
		bgfx_set_transient_vertex_buffer(0, &bg_vertex_stream_entry->streamed, 0, (uint32_t)vertex_count);
		bg.stat_cached_vertices += vertex_count;
		bg.stat_shared_vertices += vertex_count;
	}
#endif
	else
	{
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		unsigned long generation = 0;
		BOOL share = bg_vertex_stream_entry && bg_vertex_stream_watch(bg_vertex_stream_entry, &generation);

#endif
		bgfx_alloc_transient_vertex_buffer(&vertices, (uint32_t)vertex_count, &bg.layout);
		if (immediate)
			memcpy(vertices.data, device.immediate_vertices, vertex_count * BG_VERTEX_BYTES);
		else
			bg_vertices_convert(vertices.data, declaration, first, vertex_count);
		bgfx_set_transient_vertex_buffer(0, &vertices, 0, (uint32_t)vertex_count);
		bg.stat_streamed_vertices += vertex_count;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		if (share)
			bg_vertex_stream_keep(bg_vertex_stream_entry, &vertices, generation);
#endif
	}
	if (BGFX_HANDLE_IS_VALID(own_indices))
		bgfx_set_index_buffer(own_indices, 0, (uint32_t)generated);
	else if (generated)
	{
		bgfx_alloc_transient_index_buffer(&generated_indices, (uint32_t)generated, false);
		bg_draw_indices(type, wire, indices, indices ? index_count : vertex_count, rebase,
			(WORD *)generated_indices.data);
		bgfx_set_transient_index_buffer(&generated_indices, 0, (uint32_t)generated);
	}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (the translated program only: a pass's own is not scaled) */
	bg_h3_quarter_fog = bg_h3_quarter_fog && !h2_pass;
#endif
	/* (the view first: the uniforms the draw sets depend on it, bg_uniforms_send) */
	bg_view_set(bg.framebuffer, rect, FALSE);
	bg_uniforms_update(texture_scale);
	if (key.per_pixel_lighting || plasma_mask)
		bg_lighting_update(plasma_mask);
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	bg_h2_uniforms_set();
#endif
	state = bg_state(has_depth, &stencil, &back_stencil, &rgba) | (wire ? BGFX_STATE_PT_LINES : bg_topology(type));
	bgfx_set_state(state, rgba);
	bgfx_set_stencil(stencil, back_stencil);
	/* (after the view is set: its blits touch it, which drops what is set) */
	bg_apply_textures();
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	if (h2_pass)
		bg_h3m_apply_textures();
	else if (key.hdr > NUMBER_OF_XGPU_HDR_TAGS)
	{
		/* (a Halo 3 sky's layer: its values, the viewport the draw's - as the OpenGL path's h3_sky_layer_uniforms) */
		halo_h3_sky_values[0][0] = (float)scaled_pixel((float)device.viewport.X, bg.target_scale[0]);
		halo_h3_sky_values[0][1] = (float)scaled_pixel((float)device.viewport.Y, bg.target_scale[1]);
		halo_h3_sky_values[0][2] = (float)scaled_pixel((float)(device.viewport.X + device.viewport.Width), bg.target_scale[0]) -
			halo_h3_sky_values[0][0];
		halo_h3_sky_values[0][3] = (float)scaled_pixel((float)(device.viewport.Y + device.viewport.Height), bg.target_scale[1]) -
			halo_h3_sky_values[0][1];
		bgfx_set_uniform(bg.h2u, &halo_h3_sky_values[0][0], H3_SKY_LAYER_VALUES);
	}
#endif
	if (plasma_mask)
		bg_plasma_apply_textures();
	if (key.opensauce_model || key.opensauce_lightmap)
		bg_opensauce_model_update();
	if (bg.test_active)
	{
		/* (inside a visibility test: a query of its own, summed at the end) */
		bgfx_occlusion_query_handle_t query = bg.queries[bg.query_next++ % BG_QUERY_COUNT];

		bg.test_count++;
		bgfx_submit_occlusion_query(bg.view, handle, query, 0, BGFX_DISCARD_ALL);
	}
	else
	{
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		/* (display.lighting "max": into the sun's shadow map first, if it casts; and
		after it, the sun's shadow over it, if it takes one) */
		BOOL sun_shade = FALSE;

		if (!wire)
		{
			bg_sun_cast(program, immediate, bg_topology(type), state, rgba, stencil, back_stencil);
			sun_shade = flags == 0 && bg_sun_receives(state);
		}
#endif
		/* (a constant alpha beside a constant color: twice, bg_blend_two_constants) */
		two_passes = bg_blend_two_constants(state, passes, constants);
		if (two_passes)
		{
			bgfx_set_state(passes[0], constants[0]);
			bgfx_submit(bg.view, handle, 0, BGFX_DISCARD_NONE);
			bgfx_set_state(passes[1], constants[1]);
		}
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		if (sun_shade && !two_passes)
		{
			bgfx_submit(bg.view, handle, 0, BGFX_DISCARD_NONE);
			bg_sun_shade(program, immediate, bg_topology(type), stencil, back_stencil);
		}
		else
#endif
		bgfx_submit(bg.view, handle, 0, BGFX_DISCARD_ALL);
	}
#ifdef HALO_SHADER_PREP
	/* (the pipeline it is drawn with, into the map's list: made at its
	loading screen next time; a draw that went twice has two, and neither is
	the state it asked for) */
	if (drawn_program && !h2_pass && two_passes)
	{
		bg_pipeline_note(drawn_program, program, immediate, &key, plasma_mask != 0, flags != 0,
			declaration->packed_mask, passes[0], stencil, back_stencil);
		bg_pipeline_note(drawn_program, program, immediate, &key, plasma_mask != 0, flags != 0,
			declaration->packed_mask, passes[1], stencil, back_stencil);
	}
	else if (drawn_program && !h2_pass)
		bg_pipeline_note(drawn_program, program, immediate, &key, plasma_mask != 0, flags != 0,
			declaration->packed_mask, state, stencil, back_stencil);
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a pass's: into the level's own list, by its shaders' hashes) */
	else if (drawn_program && two_passes)
	{
		bg_h2_pipeline_note(drawn_program, passes[0], stencil, back_stencil);
		bg_h2_pipeline_note(drawn_program, passes[1], stencil, back_stencil);
	}
	else if (drawn_program)
		bg_h2_pipeline_note(drawn_program, state, stencil, back_stencil);
#endif
#endif
	/* (bgfx lets them go once the frame that drew from them is done; the
	pool's slot waits out its fence) */
	if (own_pooled)
		bg_pool_give(&own_slot);
	if (BGFX_HANDLE_IS_VALID(own_vertices))
		bgfx_destroy_vertex_buffer(own_vertices);
	if (BGFX_HANDLE_IS_VALID(own_indices))
		bgfx_destroy_index_buffer(own_indices);
	bg.view_used = TRUE;
	bg.drawn++;
}

static void bg_draw_vertices(D3DPRIMITIVETYPE type, unsigned long start, unsigned long count)
{
	bg_draw(type, FALSE, start, count, NULL, 0, 0);
}

static void bg_draw_indexed(D3DPRIMITIVETYPE type, unsigned long count, const WORD *indices)
{
	unsigned long minimum = 0xffff, maximum = 0, index;

	if (!count || !indices)
		return;
	for (index = 0; index < count; index++)
	{
		if (indices[index] < minimum)
			minimum = indices[index];
		if (indices[index] > maximum)
			maximum = indices[index];
	}
	/* (the vertices from the base vertex on: index i is vertex base + i;
	the indices are drawn made relative to the first vertex staged) */
	bg_draw(type, FALSE, device.base_vertex_index + minimum, maximum - minimum + 1, indices, count, minimum);
}

static void bg_draw_immediate(D3DPRIMITIVETYPE type, unsigned long count)
{
	bg_draw(type, TRUE, 0, count, NULL, 0, 0);
}

/* a quad's four vertices, a triangle strip from (x0, y0) to (-x0, -y0) in
clip space, its texture coordinates 0 to 1 */
static void bg_quad_corners(unsigned char *vertices, float x0, float y0)
{
	int corner;

	memset(vertices, 0, 4 * BG_VERTEX_BYTES);
	for (corner = 0; corner < 4; corner++)
	{
		float *out = (float *)(vertices + corner * BG_VERTEX_BYTES);

		out[0] = corner & 1 ? -x0 : x0;
		out[1] = corner & 2 ? -y0 : y0;
		out[4] = corner & 1 ? 1.0f : 0.0f;
		out[5] = corner & 2 ? 1.0f : 0.0f;
	}
}

/* a clear of some of the color channels (the Xbox's D3DCLEAR_TARGET_R, _G,
_B, _A: the fog screen clears only alpha, leaving the picture under the
fog), which bgfx's view clear can't mask: a quad over the view that writes
only those channels, the blit's program sampling white times the blend
factor, the clear's color */
static void bg_output_gamma_set(BOOL present);

static void bg_clear_channels(DWORD channels, D3DCOLOR color)
{
	uint64_t state = BGFX_STATE_PT_TRISTRIP | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_ZERO);

	if (!BGFX_HANDLE_IS_VALID(bg.blit) || !BGFX_HANDLE_IS_VALID(bg.full_quad))
		return;
	state |= channels & D3DCLEAR_TARGET_R ? BGFX_STATE_WRITE_R : 0;
	state |= channels & D3DCLEAR_TARGET_G ? BGFX_STATE_WRITE_G : 0;
	state |= channels & D3DCLEAR_TARGET_B ? BGFX_STATE_WRITE_B : 0;
	state |= channels & D3DCLEAR_TARGET_A ? BGFX_STATE_WRITE_A : 0;
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], bg.white, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(state, (uint32_t)((color << 8) | (color >> 24)));
	bg_output_gamma_set(FALSE);
	bgfx_submit(bg.view, bg.blit, 0, BGFX_DISCARD_ALL);
}

static void bg_clear(DWORD count, const D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	unsigned short rect[4];
	uint16_t clear = 0;
	DWORD channels = flags & D3DCLEAR_TARGET;
	BOOL has_depth, done;

	/* (as a pass's clear, into the rd_ draw hash: what is cleared, to what,
	where, in which target) */
	if (draw_hash_enabled())
	{
		uint64_t hash = draw_hash_word(DRAW_HASH_SEED, 0xc1ea);
		struct rd_pipeline_key target;

		bg_rd_pipeline_key(D3DPT_TRIANGLELIST, NULL, &target);
		hash = draw_hash_word(hash, flags);
		hash = draw_hash_word(hash, color);
		hash = draw_hash_floats(hash, &z, 1);
		hash = draw_hash_word(hash, stencil);
		hash = draw_hash_word(hash, (uint64_t)target.color_format[0] | (uint64_t)target.depth_format << 8 |
			(uint64_t)target.samples << 16);
		hash = draw_hash_bytes(hash, rectangles, rectangles ? count * sizeof(*rectangles) : 0);
		/* (no rectangles: the viewport, in the game's units) */
		hash = draw_hash_word(hash, (uint64_t)device.viewport.X | (uint64_t)device.viewport.Y << 16 |
			(uint64_t)device.viewport.Width << 32 | (uint64_t)device.viewport.Height << 48);
		hash = draw_hash_floats(hash, &device.viewport.MinZ, 1);
		hash = draw_hash_floats(hash, &device.viewport.MaxZ, 1);
		draw_hash_frame_add(&bg_rd_frame, draw_hash_finish(hash), 1);
	}
	if (!bg_bind_targets(&has_depth))
	{
		draw_list_skip("no target");
		return;
	}
	if (channels == D3DCLEAR_TARGET)
		clear |= BGFX_CLEAR_COLOR;
	else if (!channels || !bg.target_color)
		channels = 0;
	if (has_depth && (flags & D3DCLEAR_ZBUFFER))
		clear |= BGFX_CLEAR_DEPTH;
	if (has_depth && (flags & D3DCLEAR_STENCIL))
		clear |= BGFX_CLEAR_STENCIL;
	if (!clear && !channels)
		return;
	/* the viewport's, or each rectangle's: a view of its own, which clears
	as it starts */
	for (done = FALSE; !done; )
	{
		BOOL drawn;

		if (count && rectangles)
		{
			drawn = bg_target_rect((float)rectangles->x1, (float)rectangles->y1, (float)(rectangles->x2 - rectangles->x1),
				(float)(rectangles->y2 - rectangles->y1), rect);
			rectangles++;
			done = --count == 0;
		}
		else
		{
			drawn = bg_target_rect((float)device.viewport.X, (float)device.viewport.Y, (float)device.viewport.Width,
				(float)device.viewport.Height, rect);
			done = TRUE;
		}
		if (!drawn)
			continue;
		bg_view_set(bg.framebuffer, rect, TRUE);
		bgfx_set_view_clear(bg.view, clear, (uint32_t)((color << 8) | (color >> 24)), z, (uint8_t)stencil);
		bgfx_touch(bg.view);
		if (channels && channels != D3DCLEAR_TARGET)
			bg_clear_channels(channels, color);
		bg.view_used = TRUE;
	}
}

/* ---------- visibility tests (lens flares, The Library's lights)

Each draw inside a test is submitted with an occlusion query of its own,
which counts its samples (Metal's counting mode); a test's
count is its draws', once bgfx has them all, a frame or two later. Until then
the slot's earlier count stands, as the OpenGL path's does: the game spins on
a result it is told is incomplete. */

static void bg_visibility_begin(void)
{
	if (bg.test_active)
		return;
	bg.test_active = TRUE;
	bg.test_first = bg.query_next;
	bg.test_count = 0;
}

/* number: the test's (D3DDevice_EndVisibilityTest); FALSE when no test
was running */
static BOOL bg_visibility_end(DWORD index, unsigned long number)
{
	unsigned char count;

	if (!bg.test_active)
		return FALSE;
	bg.test_active = FALSE;
	index %= VISIBILITY_TEST_SLOTS;
	count = bg.tests[index].pending_count;
	if (count == BG_TESTS_PENDING)
	{
		/* (the oldest goes) */
		memmove(&bg.tests[index].pending[0], &bg.tests[index].pending[1],
			(BG_TESTS_PENDING - 1) * sizeof(bg.tests[index].pending[0]));
		count--;
	}
	bg.tests[index].pending[count].first = bg.test_first;
	bg.tests[index].pending[count].count = bg.test_count < BG_QUERY_COUNT ? bg.test_count : BG_QUERY_COUNT;
	bg.tests[index].pending[count].frame = bg.frame;
	bg.tests[index].pending[count].number = number;
	/* (the count in the game's pixels: lens flares divide it by their area;
	a multisampled target's queries count its samples) */
	bg.tests[index].pending[count].area = bg.target_scale[0] * bg.target_scale[1] *
		(float)(bg.target_samples > 1 ? bg.target_samples : 1);
	bg.tests[index].pending_count = (unsigned char)(count + 1);
	bg.stat_tests++;
	return TRUE;
}

/* the slot's latest count known: its newest test whose queries have their
results (bgfx's results are a query's latest, this test's once the GPU has
finished its frame, which bgfx reads that many frames later); until then,
the slot's earlier count. number: the test the count is of (0: none yet) */
static UINT bg_visibility_result(DWORD index, unsigned long *number)
{
	int test, done = -1;
	unsigned long query;

	index %= VISIBILITY_TEST_SLOTS;
	*number = bg.tests[index].known_number;
	for (test = 0; test < bg.tests[index].pending_count; test++)
	{
		/* (not one whose queries the ring has given to later tests since:
		their results are those tests') */
		if (bg.query_next - bg.tests[index].pending[test].first > BG_QUERY_COUNT)
			continue;
		if (bg.frame >= bg.tests[index].pending[test].frame + BG_QUERY_LATENCY)
			done = test;
	}
	if (done < 0)
	{
		if (bg.tests[index].pending_count)
			bg.stat_waited++;
		return bg.tests[index].known;
	}
	{
		long long samples = 0;
		BOOL complete = TRUE;

		for (query = 0; query < bg.tests[index].pending[done].count; query++)
		{
			int32_t result = 0;

			if (bgfx_get_result(bg.queries[(bg.tests[index].pending[done].first + query) % BG_QUERY_COUNT], &result) ==
				BGFX_OCCLUSION_QUERY_RESULT_NORESULT)
				complete = FALSE;
			samples += result > 0 ? result : 0;
		}
		if (complete)
		{
			float area = bg.tests[index].pending[done].area;

			bg.tests[index].known = area > 1.0f ? (UINT)(samples / area + 0.5f) : (UINT)samples;
			bg.tests[index].known_number = bg.tests[index].pending[done].number;
			*number = bg.tests[index].known_number;
			if (bg.tests[index].known)
				bg.stat_seen++;
		}
	}
	/* (it and the older ones are done with) */
	memmove(&bg.tests[index].pending[0], &bg.tests[index].pending[done + 1],
		(size_t)(bg.tests[index].pending_count - done - 1) * sizeof(bg.tests[index].pending[0]));
	bg.tests[index].pending_count = (unsigned char)(bg.tests[index].pending_count - done - 1);
	return bg.tests[index].known;
}

/* ---------- targets and presentation */

static const char bg_blit_vertex_source[] =
	"layout(location = 0) in vec4 a_position;\n"
	"layout(location = 1) in vec4 a_normal;\n"
	"out vec4 xT0;\n"
	"void main()\n"
	"{\n"
	"\txT0 = a_normal;\n"
	"\tgl_Position = vec4(a_position.xy, 0.0, 1.0);\n"
	"}\n";

/* display.dithering: each channel put on the window's step below or above
it by interleaved gradient noise (Jimenez, 2014), so that an area's mean
is the finer color the back buffer held. The noise stops short of a whole
step and does not move: what is on a step already (the HUD, text, black
and white) stays exactly there. Each channel's noise is from another
place, so that it is fainter. Based on Guven's dithering in OpenCE. */
#define BG_DITHER_GLSL \
	"float dither_noise(vec2 at)\n" \
	"{\n" \
	"\treturn fract(52.9829189 * fract(0.06711056 * at.x + 0.00583715 * at.y));\n" \
	"}\n" \
	"vec3 dithered(vec3 color, float steps)\n" \
	"{\n" \
	"\tvec3 noise = vec3(dither_noise(gl_FragCoord.xy), dither_noise(gl_FragCoord.xy + vec2(47.0, 17.0)),\n" \
	"\t\tdither_noise(gl_FragCoord.xy + vec2(13.0, 71.0)));\n" \
	"\treturn floor(clamp(color, 0.0, 1.0) * steps + 0.015625 + 0.96875 * noise) / steps;\n" \
	"}\n"

/* (display.hdr: the picture encoded for an HDR10 swap chain where
output_encoding.x says so, xgpu_tone_map.h; else as it is) */
static const char bg_blit_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 output_encoding;\n"
	/* (display.gamma: x the power the picture is raised to, 1 as drawn;
	display.dithering: y the window's steps a channel, 0 for none) */
	"uniform vec4 output_gamma;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	XGPU_PQ_ENCODE_GLSL
	BG_DITHER_GLSL
	"void main()\n"
	"{\n"
	"\tvec3 color = texture(tex0, xT0.xy).rgb;\n"
	"\tif (output_gamma.x != 1.0)\n"
	"\t\tcolor = pow(max(color, vec3(0.0)), vec3(output_gamma.x));\n"
	"\tif (output_encoding.x > 0.5)\n"
	"\t\tcolor = pq_encode(color, output_encoding);\n"
	"\tif (output_gamma.y > 0.0)\n"
	"\t\tcolor = dithered(color, output_gamma.y);\n"
	"\tfragment_color = vec4(color, 1.0);\n"
	"}\n";

/* display.hdr's tone mapping (xgpu_tone_map.h) over a window's 3D view: the
pixel's own texel of the back buffer's copy, drawn back into the back
buffer; alpha kept, the game's own */
static const char bg_tone_map_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 tone;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	XGPU_TONE_MAP_GLSL
	"void main()\n"
	"{\n"
	"\tvec4 color = texelFetch(tex0, ivec2(gl_FragCoord.xy), 0);\n"
	"\tfragment_color = vec4(tone_map(color.rgb, tone), color.a);\n"
	"}\n";

/* (a level of a texture made of the one above it, every channel: the water's
ripple maps keep their fade in alpha) */
static const char bg_copy_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tfragment_color = texture(tex0, xT0.xy);\n"
	"}\n";

/* display.crt_filter: a CRT look over the final picture (scanlines,
curvature, phosphor mask, vignette, bloom, flicker, color bleed), off by
default. The CRT filter is from Theseus by Milenko (fs_crt.sc, with its
"Classic" preset), turned into the translators' GLSL dialect. */
static const char bg_crt_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	/* x scanlines, y curvature, z phosphor mask, w vignette */
	"uniform vec4 crt_parameters1;\n"
	/* x bloom, y flicker, z color bleed, w brightness */
	"uniform vec4 crt_parameters2;\n"
	/* x time, yz the picture's size in pixels */
	"uniform vec4 crt_parameters3;\n"
	/* (display.hdr's and display.gamma's, as the blit's) */
	"uniform vec4 output_encoding;\n"
	"uniform vec4 output_gamma;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	XGPU_PQ_ENCODE_GLSL
	BG_DITHER_GLSL
	"vec2 distort(vec2 uv, float k)\n"
	"{\n"
	"\tvec2 cc = uv - 0.5;\n"
	"\treturn uv + cc * dot(cc, cc) * k;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec2 uv = xT0.xy;\n"
	"\tvec2 resolution = crt_parameters3.yz;\n"
	"\tvec3 color;\n"
	"\tif (crt_parameters1.y > 0.0)\n"
	"\t{\n"
	"\t\tuv = distort(uv, crt_parameters1.y * 0.3);\n"
	"\t\tif (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"\t\t{\n"
	"\t\t\tfragment_color = vec4(0.0, 0.0, 0.0, 1.0);\n"
	"\t\t\treturn;\n"
	"\t\t}\n"
	"\t}\n"
	"\tif (crt_parameters2.z > 0.0)\n"
	"\t{\n"
	"\t\tfloat offset = crt_parameters2.z / resolution.x;\n"
	"\t\tcolor.r = texture(tex0, vec2(uv.x + offset, uv.y)).r;\n"
	"\t\tcolor.g = texture(tex0, uv).g;\n"
	"\t\tcolor.b = texture(tex0, vec2(uv.x - offset, uv.y)).b;\n"
	"\t}\n"
	"\telse\n"
	"\t\tcolor = texture(tex0, uv).rgb;\n"
	"\tif (crt_parameters2.x > 0.0)\n"
	"\t{\n"
	"\t\tfloat ps = 1.5 / resolution.x;\n"
	"\t\tfloat pt = 1.5 / resolution.y;\n"
	"\t\tvec3 bloom = (texture(tex0, uv + vec2(-ps, -pt)).rgb + texture(tex0, uv + vec2(ps, -pt)).rgb +\n"
	"\t\t\ttexture(tex0, uv + vec2(-ps, pt)).rgb + texture(tex0, uv + vec2(ps, pt)).rgb) * 0.25;\n"
	"\t\tcolor = mix(color, max(color, bloom), crt_parameters2.x);\n"
	"\t}\n"
	"\tif (crt_parameters1.x > 0.0)\n"
	"\t{\n"
	"\t\tfloat scanline = pow(sin(uv.y * resolution.y * 3.14159) * 0.5 + 0.5, 1.5);\n"
	"\t\tcolor *= mix(1.0, scanline, crt_parameters1.x * 0.5);\n"
	"\t}\n"
	"\tif (crt_parameters1.z > 0.0)\n"
	"\t{\n"
	"\t\tint px = int(gl_FragCoord.x) - 3 * (int(gl_FragCoord.x) / 3);\n"
	"\t\tfloat dim = 1.0 - crt_parameters1.z * 0.5;\n"
	"\t\tcolor *= px == 0 ? vec3(1.0, dim, dim) : px == 1 ? vec3(dim, 1.0, dim) : vec3(dim, dim, 1.0);\n"
	"\t}\n"
	"\tif (crt_parameters2.y > 0.0)\n"
	"\t\tcolor *= 1.0 - crt_parameters2.y * 0.03 * sin(crt_parameters3.x * 15.0);\n"
	"\tif (crt_parameters1.w > 0.0)\n"
	"\t{\n"
	"\t\tvec2 vig = uv * (1.0 - uv);\n"
	"\t\tcolor *= pow(vig.x * vig.y * 16.0, crt_parameters1.w * 0.3);\n"
	"\t}\n"
	"\tcolor *= crt_parameters2.w;\n"
	"\tif (output_gamma.x != 1.0)\n"
	"\t\tcolor = pow(max(color, vec3(0.0)), vec3(output_gamma.x));\n"
	"\tif (output_encoding.x > 0.5)\n"
	"\t\tcolor = pq_encode(color, output_encoding);\n"
	"\tif (output_gamma.y > 0.0)\n"
	"\t\tcolor = dithered(color, output_gamma.y);\n"
	"\tfragment_color = vec4(color, 1.0);\n"
	"}\n";

/* bgfx's reset flags: vertical sync as every renderer's frames are shown
(platform_present_mode: display.vsync, display.vrr, tuning.present_mode), and
anisotropy when display.anisotropic_filtering forces it (bg_sampler_flags;
bgfx's samplers have either that or none), at the setting's level: 2, 4, 8
or 16 as the OpenGL path's forced_anisotropy rounds it, at most the device's
(bgfx_max_anisotropy, tools/bgfx-patches/0008, which each backend reads with
the flags). Adaptive's late frames shown at once are Vulkan's FIFO_RELAXED
(bgfx_vsync_relaxed, tools/bgfx-patches/0007), set before the swap chain is
made again; Direct3D 11 has no such mode, and there each frame waits, which
the log says once */
extern int bgfx_vsync_relaxed;
extern int bgfx_max_anisotropy;

static unsigned long bg_reset_flags(void)
{
	int present = platform_present_mode();
	unsigned long flags = present != PLATFORM_PRESENT_IMMEDIATE ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;
	long value = config_integer("display.anisotropic_filtering");

	/* (as the OpenGL path's forced_anisotropy: a mode's own default when the
	setting is not chosen - Halo 3 mode's 16 - and Halo 2 mode's floor while
	a level's full-size textures are in, h2_texture_sidecar.c's 8. Without
	them bgfx drew the ground seen at a slant from its smallest levels) */
	if (!value && halo_anisotropy_default && !config_chosen("display.anisotropic_filtering"))
		value = halo_anisotropy_default;
	value = HALO2_ANISOTROPY_FLOOR(value);
	bgfx_vsync_relaxed = present == PLATFORM_PRESENT_ADAPTIVE;
	/* (bg_d3d11: set before bgfx_init, whose flags these are first) */
	if (present == PLATFORM_PRESENT_ADAPTIVE && bg_d3d11)
	{
		static BOOL said;

		if (!said)
			platform_log("tuning: present=adaptive is not in bgfx's Direct3D %s yet: each frame waits for the display",
				bg_d3d12 ? "12" : "11");
		said = TRUE;
	}
	bgfx_max_anisotropy = value >= 16 ? 16 : value >= 8 ? 8 : value >= 4 ? 4 : value >= 2 ? 2 : 0;
	/* (a Vulkan GPU without it, as some phones' are: bgfx leaves it out of
	its samplers, and the log says so once) */
	if (bgfx_max_anisotropy && bg_telemetry.anisotropy_known && bg_telemetry.anisotropy < 2.0f)
	{
		static BOOL said;

		if (!said)
			platform_log("anisotropic filtering: this GPU's Vulkan has none, so off");
		said = TRUE;
	}
	if (bgfx_max_anisotropy)
		flags |= BGFX_RESET_MAXANISOTROPY;
	return flags;
}

/* display.hdr_output: an HDR10 swap chain (RGB10A2, SMPTE ST 2084, which
bgfx has on Direct3D 11 and 12, Vulkan and Metal) while display.hdr is on,
the renderer says the display takes it (BGFX_CAPS_HDR10: Windows with HDR
on, a Mac with an XDR or HDR display, a Vulkan surface with the color
space) and the system says the window shows HDR (platform_video_hdr). The
blit encodes for it (bg_blit, xgpu_tone_map.h). */
static BOOL bg_hdr10_wanted(void)
{
	float sdr_white, headroom;

	if (!hdr.active || !config_boolean("display.hdr_output") || !(bgfx_get_caps()->supported & BGFX_CAPS_HDR10) ||
		bg.hdr10_refused)
		return FALSE;
	return platform_video_hdr(&sdr_white, &headroom);
}

static BOOL bg_hdr10(void)
{
	return bg.swap_hdr10;
}

static void bg_swap_chain_made(void);
static BOOL bg_swap_chain_flip(int width, int height, BOOL hdr10);
static double bg_seconds_now(void);
/* when the game last asked for a swap chain: the ones bgfx makes by itself
just after, as a window is resized, are not counted against the start
(bg_swap_chain_check) */
static double bg_asked_at;

#ifdef HALO_ANDROID
/* bgfx is given the window's ANativeWindow, which SDL lets go of as the app
goes to the background. When Vulkan then says the surface is lost, bgfx
makes the surface again on the window it was last given, before the game
has a new one to give it: on a window already freed that crashed inside the
Vulkan loader (game issue #2826). So the window given to bgfx is held here
until bgfx has had a new one for a few frames: on the old one Vulkan only
fails to make a surface, which bgfx takes as the surface lost and tries
again, until the app comes back and bgfx is given the new window */
static void bg_native_window_take(void *native)
{
	if (native == bg.native_window)
		return;
	if (native)
		ANativeWindow_acquire((ANativeWindow *)native);
	if (bg.native_window_old)
		ANativeWindow_release((ANativeWindow *)bg.native_window_old);
	bg.native_window_old = bg.native_window;
	bg.native_window_old_frames = 0;
	bg.native_window = native;
}

/* the window before the one bgfx has now let go of, once bgfx has drawn a
few frames (its render thread's included) on the new one */
static void bg_native_window_old_check(void)
{
	if (bg.native_window_old && ++bg.native_window_old_frames > 4)
	{
		ANativeWindow_release((ANativeWindow *)bg.native_window_old);
		bg.native_window_old = NULL;
	}
}
#endif

static void bg_window_update(void)
{
	int width = 0, height = 0;
	unsigned long flags = bg_reset_flags();
	BOOL hdr10 = bg_hdr10_wanted();

#ifdef HALO_ANDROID
	/* (Android takes the window's ANativeWindow away when the app goes to
	the background, and the game's thread waits; it comes back with a new
	one. bgfx keeps the one it was last given, so it is given the new one,
	and Vulkan's surface and swap chain are made again on it. With none, as
	the app goes, nothing changes) */
	void *native = SDL_GetPointerProperty(SDL_GetWindowProperties(bg.window), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER,
		NULL);
	BOOL native_changed = native && native != bg.native_window;

	bg_native_window_old_check();
#else
	const BOOL native_changed = FALSE;
#endif

	SDL_GetWindowSizeInPixels(bg.window, &width, &height);
	/* (HALO_BGFX_TEST_SWAP_FLIP=1: the window taken as a pixel narrower
	every other frame, a test of bg_swap_chain_flip) */
	{
		static int test = -1;
		static BOOL odd;

		if (test < 0)
			test = getenv("HALO_BGFX_TEST_SWAP_FLIP") && strcmp(getenv("HALO_BGFX_TEST_SWAP_FLIP"), "1") == 0;
		if (test && (odd = !odd))
			width--;
	}
	if (width == bg.window_width && height == bg.window_height && flags == bg.reset_flags && hdr10 == bg.swap_hdr10 &&
		!native_changed)
	{
		return;
	}
#ifdef HALO_ANDROID
	if (native_changed)
	{
		platform_log("bgfx: the window has a new surface (the app came back): Vulkan's swap chain made again on it");
		bg_native_window_take(native);
	}
#endif
	/* (back and forth: HDR10 given up, game issue #2206) */
	if (!bg_swap_chain_flip(width, height, hdr10))
	{
		hdr10 = FALSE;
		if (width == bg.window_width && height == bg.window_height && flags == bg.reset_flags && !bg.swap_hdr10 &&
			!native_changed)
		{
			return;
		}
	}
	if (hdr10 != bg.swap_hdr10)
		platform_log("bgfx: the swap chain is %s", hdr10 ? "HDR10 (RGB10A2, PQ)" : "SDR (BGRA8)");
	bg.window_width = width;
	bg.window_height = height;
	bg.reset_flags = flags;
	{
		/* (the window's swap chain: its new size; its format and flags as
		they are, but for HDR10's) */
		bgfx_swap_chain_t swap_chain = { 0 };

		swap_chain.width = (uint32_t)width;
		swap_chain.height = (uint32_t)height;
		swap_chain.formatColor = hdr10 ? BGFX_TEXTURE_FORMAT_RGB10A2 :
			bg.swap_hdr10 ? BGFX_TEXTURE_FORMAT_BGRA8 : BGFX_TEXTURE_FORMAT_COUNT;
		swap_chain.flags = hdr10 ? BGFX_SWAP_CHAIN_HDR10 : BGFX_SWAP_CHAIN_NONE;
		swap_chain.formatDepthStencil = BGFX_TEXTURE_FORMAT_COUNT;
		swap_chain.depth = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
#ifdef HALO_ANDROID
		/* (the window's surface now, never the one bgfx started on) */
		swap_chain.nwh = bg.native_window;
#endif
		bgfx_reset((uint32_t)flags, &swap_chain);
		bg.swap_chains_asked++;
		bg_asked_at = bg_seconds_now();
		bg_swap_chain_made();
	}
	bg.swap_hdr10 = hdr10;
}

/* the present's and the overlay's encoding (xgpu_tone_map.h): PQ for the
HDR10 swap chain, the picture as it is for an SDR one */
static void bg_output_encoding_set(void)
{
	float encoding[4];

	xgpu_tone_map_encoding(encoding, bg.swap_hdr10 && hdr.output ? _xgpu_hdr_output_pq : _xgpu_hdr_output_sdr,
		hdr.paper_white / 10000.0f, &hdr.tone_mapping);
	bgfx_set_uniform(bg.output_encoding, encoding, 1);
}

/* display.gamma (BRIGHTNESS) on the blit's program: the picture raised to
1 / gamma, gamma 0.5 to 2; 1 (the default, and every other use of the
program: a clear, the copy a screenshot of an HDR10 window reads) draws it
as it is, the shader's test skipping the power. With display.dithering the
present also puts a back buffer finer than the window (RGBA16 or RGBA16F)
on the window's steps a channel: 1023 for the HDR10 swap chain's RGB10A2,
255 for BGRA8. A screenshot is taken before it. */
static void bg_output_gamma_set(BOOL present)
{
	float power[4] = { 1.0f, 0.0f, 0.0f, 0.0f };

	if (present)
	{
		double gamma = config_real("display.gamma");
		struct bg_target *back_buffer = bg_target_get(&device.back_buffer);

		if (gamma == gamma && gamma != 1.0)
			power[0] = (float)(1.0 / (gamma < 0.5 ? 0.5 : gamma > 2.0 ? 2.0 : gamma));
		if (back_buffer && (back_buffer->wide || back_buffer->deep) && bg_dithering())
			power[1] = bg.swap_hdr10 ? 1023.0f : 255.0f;
	}
	if (BGFX_HANDLE_IS_VALID(bg.output_gamma))
		bgfx_set_uniform(bg.output_gamma, power, 1);
}

static BOOL bg_hdr_targets(void)
{
	return bg.wide_targets && !bg.hdr_float_black;
}

/* a window's 3D view (the game's x0, y0 to x1, y1 on the screen) in the
back buffer's pixels: x, y, width, height; FALSE if it has none */
static BOOL bg_window_rect(const struct bg_target *back_buffer, short x0, short y0, short x1, short y1,
	unsigned short rect[4])
{
	long px0, py0, px1, py1;

	px0 = scaled_pixel((float)x0, back_buffer->scale[0]);
	py0 = scaled_pixel((float)y0, back_buffer->scale[1]);
	px1 = scaled_pixel((float)x1, back_buffer->scale[0]);
	py1 = scaled_pixel((float)y1, back_buffer->scale[1]);
	px0 = px0 < 0 ? 0 : px0;
	py0 = py0 < 0 ? 0 : py0;
	px1 = px1 > (long)back_buffer->pixel_width ? (long)back_buffer->pixel_width : px1;
	py1 = py1 > (long)back_buffer->pixel_height ? (long)back_buffer->pixel_height : py1;
	if (px1 <= px0 || py1 <= py0)
		return FALSE;
	rect[0] = (unsigned short)px0;
	rect[1] = (unsigned short)py0;
	rect[2] = (unsigned short)(px1 - px0);
	rect[3] = (unsigned short)(py1 - py0);
	return TRUE;
}

/* display.hdr's check of its tone mapping, a few times after the first map
loads, until it has seen a picture (game issue #2205: on an Intel Arc with
Direct3D 11 the 3D view was black and the HUD drawn over it was not). The
middle of the 3D view is read back before the tone mapping (from its copy)
and after it (from the back buffer, before the HUD), and the log says
which was black. A picture that the tone mapping turned black is drawn
without it for the rest of the start (bg.tone_map_refused): the curve only
rolls off what is past white, so the view is then as drawn, its highlights
clipped. A view black before the tone mapping in BG_HDR_PROBE_TRIES checks
is the scene's own (the black world on Direct3D 11 with HDR, on an Intel
Arc and an AMD RX 9070 XT, both multisampled, where Vulkan on the same PC
drew it): the view is then drawn without multisampling while HDR is on
(bg_screen_samples), and checked BG_HDR_STEP_TRIES more times; still black,
HDR is off for the rest of the start. The log says which step drew it, so
that a player sees the world either way and the next log says what was at
fault. A check counts toward that only when the view is black outright
(its brightest channel at most BG_HDR_PROBE_BLACK), not merely dark. One
every BG_HDR_PROBE_SECONDS, whatever the frame rate; never on the main
menu (its view's middle is space, black by itself), in a cinematic or
while the screen fades (both black on purpose), and the count starts again
on each map */
#define BG_HDR_PROBE_SECONDS 2.0
#define BG_HDR_PROBE_BLACK 0.001f
#define BG_HDR_PROBE_TRIES 10
#define BG_HDR_STEP_TRIES 3

/* whether the view is dark on purpose now: a cinematic, or a screen fade
under way or faded out (xgpu.h's, from port/linux/game, which has the
engine's headers) */
static BOOL bg_hdr_probe_dark_on_purpose(void)
{
	return xgpu_view_dark_on_purpose() != 0;
}

/* whether the map drawn now is the main menu's (ui) */
static BOOL bg_hdr_probe_menu(void)
{
	const char *name = bg_jobs.map, *slash;

	for (slash = name; *slash; slash++)
	{
		if (*slash == '\\' || *slash == '/')
			name = slash + 1;
	}
	return strcmp(name, "ui") == 0;
}

static BOOL bg_hdr_probe_due(const unsigned short rect[4])
{
	int index;

	double now = stats_seconds();

	if (bg.hdr_probe_done || bg.hdr_probe_pending || !bg_map_seen || bg_hdr_probe_menu() ||
		rect[2] < BG_HDR_PROBE_SIZE || rect[3] < BG_HDR_PROBE_SIZE || now < bg.hdr_probe_next)
		return FALSE;
	bg.hdr_probe_next = now + BG_HDR_PROBE_SECONDS;
	if (bg_hdr_probe_dark_on_purpose())
		return FALSE;
	for (index = 0; index < 2; index++)
	{
		if (!BGFX_HANDLE_IS_VALID(bg.hdr_probe[index]))
			bg.hdr_probe[index] = bgfx_create_texture_2d(BG_HDR_PROBE_SIZE, BG_HDR_PROBE_SIZE, false, 1,
				BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
		if (!BGFX_HANDLE_IS_VALID(bg.hdr_probe[index]))
		{
			bg.hdr_probe_done = TRUE;
			return FALSE;
		}
	}
	return TRUE;
}

/* the middle of a window's 3D view (rect, in the back buffer's pixels) copied
from a texture of the back buffer's size */
static void bg_hdr_probe_blit(bgfx_view_id_t view, bgfx_texture_handle_t probe, bgfx_texture_handle_t source,
	const unsigned short rect[4])
{
	bgfx_texture_region_t to = { 0 }, from = { 0 };

	to.handle = probe;
	to.width = BG_HDR_PROBE_SIZE;
	to.height = BG_HDR_PROBE_SIZE;
	to.depth = 1;
	from.handle = source;
	from.x = (uint16_t)(rect[0] + rect[2] / 2 - BG_HDR_PROBE_SIZE / 2);
	from.y = (uint16_t)(rect[1] + rect[3] / 2 - BG_HDR_PROBE_SIZE / 2);
	from.width = BG_HDR_PROBE_SIZE;
	from.height = BG_HDR_PROBE_SIZE;
	from.depth = 1;
	bgfx_blit(view, &to, &from);
}

/* a half float's value */
static float bg_half(uint16_t half)
{
	int exponent = (half >> 10) & 0x1f, mantissa = half & 0x3ff;
	float value = exponent == 0 ? ldexpf((float)mantissa, -24) : exponent == 31 ? (mantissa ? NAN : INFINITY) :
		ldexpf((float)(mantissa | 0x400), exponent - 25);

	return (half & 0x8000) ? -value : value;
}

/* a read-back square's mean color, its brightest channel and how many of its
channels are not numbers or infinite (which a float back buffer keeps and
an 8-bit one never has) */
static void bg_hdr_probe_measure(const uint16_t *pixels, float mean[3], float *brightest, int *not_finite)
{
	int index, channel;

	mean[0] = mean[1] = mean[2] = 0.0f;
	*brightest = 0.0f;
	*not_finite = 0;
	for (index = 0; index < BG_HDR_PROBE_SIZE * BG_HDR_PROBE_SIZE; index++)
	{
		for (channel = 0; channel < 3; channel++)
		{
			float value = bg_half(pixels[index * 4 + channel]);

			if (!isfinite(value))
			{
				(*not_finite)++;
				continue;
			}
			mean[channel] += value / (BG_HDR_PROBE_SIZE * BG_HDR_PROBE_SIZE);
			if (value > *brightest)
				*brightest = value;
		}
	}
}

static void bg_hdr_probe_read(void)
{
	float before[3], after[3], before_brightest, after_brightest;
	int before_not_finite, after_not_finite;

	bg.hdr_probe_pending = FALSE;
	bg_hdr_probe_measure(bg.hdr_probe_pixels[0], before, &before_brightest, &before_not_finite);
	bg_hdr_probe_measure(bg.hdr_probe_pixels[1], after, &after_brightest, &after_not_finite);
	/* (HALO_BGFX_TEST_HDR_BLACK: the view taken as black, "msaa" while
	multisampled and "always", a test of the steps below) */
	{
		const char *test = getenv("HALO_BGFX_TEST_HDR_BLACK");

		if (test && (strcmp(test, "always") == 0 || (strcmp(test, "msaa") == 0 && !bg.hdr_msaa_black)))
		{
			before[0] = before[1] = before[2] = before_brightest = 0.0f;
			before_not_finite = 0;
		}
	}
	if (before_brightest > 0.02f || before_not_finite)
	{
		BOOL black = after_brightest < 0.002f;

		bg.hdr_probe_done = TRUE;
		platform_log("bgfx: HDR check: the 3D view's middle is %.3f %.3f %.3f before tone mapping (%d channels not a "
			"number) and %.3f %.3f %.3f after (%d)%s%s", before[0], before[1], before[2], before_not_finite, after[0],
			after[1], after[2], after_not_finite,
			black ? ": the tone mapping turned it black, so it is left out for this start" : "",
			bg.hdr_msaa_black ? "; drawn without multisampling, which it was black with: kept so for this start" : "");
		if (black)
			bg.tone_map_refused = TRUE;
		return;
	}
	/* (dark but not black: neither a picture nor a count) */
	if (before_brightest > BG_HDR_PROBE_BLACK)
		return;
	if (++bg.hdr_probes_black < (bg.hdr_black_step ? BG_HDR_STEP_TRIES : BG_HDR_PROBE_TRIES))
		return;
	bg.hdr_probes_black = 0;
	if (!bg.hdr_black_step++)
	{
		int samples = bg_screen_samples();

		platform_log("bgfx: HDR check: the 3D view's middle was black before tone mapping in %d checks (%.3f %.3f %.3f "
			"the last): the scene itself draws black%s", BG_HDR_PROBE_TRIES, before[0], before[1], before[2],
			samples > 1 ? ", so HDR's back buffer is drawn without multisampling for this start" : "");
		if (samples > 1)
		{
			bg.hdr_msaa_black = TRUE;
			return;
		}
	}
	bg.hdr_probe_done = TRUE;
	bg.hdr_float_black = TRUE;
	/* (d3d8_gl.c's hdr_read reads the settings again, and finds no HDR
	targets: bg_hdr_targets) */
	hdr.read_at = (unsigned long)-1;
	platform_log("bgfx: HDR check: the 3D view drew black%s with HDR's RGBA16F back buffer, so HDR is off for this "
		"start", bg.hdr_msaa_black ? " without multisampling too" : "");
}

/* whether the post effects' targets that come and go (display.glow's and
display.hdr's tone mapping copies) are bgfx's transient textures, made for
the frames that draw the effect and holding no memory in the others, and
sharing it where the GPU aliases them (BGFX_CAPS_TEXTURE_ALIASING).
HALO_BGFX_TRANSIENT_TARGETS=0 keeps textures of our own, made once for the
back buffer's size, as before */
static BOOL bg_transient_targets(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		const char *text = getenv("HALO_BGFX_TRANSIENT_TARGETS");

		wanted = !(text && !strcmp(text, "0"));
	}
	return wanted;
}

/* display.hdr's tone mapping over a window's 3D view (the game's x0, y0 to
x1, y1 on the screen) before the HUD: the back buffer copied (bgfx reads no
target a draw goes into), and the curve drawn back over the rectangle, in a
view of its own; the next draw's view is a new one (bg_view_set). The
check's reads (bg_hdr_probe) go with the copy and in a view after the
pass */
static void bg_tone_map(short x0, short y0, short x1, short y1)
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	bgfx_frame_buffer_handle_t framebuffer;
	bgfx_texture_handle_t copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	unsigned short rect[4];
	float tone[4];
	BOOL probe;

	if (!back_buffer || !back_buffer->wide || bg.tone_map_refused || !BGFX_HANDLE_IS_VALID(bg.tone_map) ||
		!BGFX_HANDLE_IS_VALID(bg.full_quad) || !bg_window_rect(back_buffer, x0, y0, x1, y1, rect))
		return;
	if (bg_transient_targets())
	{
		/* (this frame's: the blit below writes all of it; and none of our
		own kept from before) */
		if (BGFX_HANDLE_IS_VALID(bg.tone_copy))
			bgfx_destroy_texture(bg.tone_copy);
		bg.tone_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		bg.tone_copy_width = back_buffer->pixel_width;
		bg.tone_copy_height = back_buffer->pixel_height;
		copy = bgfx_alloc_transient_texture_2d((uint16_t)bg.tone_copy_width, (uint16_t)bg.tone_copy_height, false, 1,
			BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}
	else if (!BGFX_HANDLE_IS_VALID(bg.tone_copy) || bg.tone_copy_width != back_buffer->pixel_width ||
		bg.tone_copy_height != back_buffer->pixel_height)
	{
		if (BGFX_HANDLE_IS_VALID(bg.tone_copy))
			bgfx_destroy_texture(bg.tone_copy);
		bg.tone_copy_width = back_buffer->pixel_width;
		bg.tone_copy_height = back_buffer->pixel_height;
		bg.tone_copy = bgfx_create_texture_2d((uint16_t)bg.tone_copy_width, (uint16_t)bg.tone_copy_height, false, 1,
			BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
	}
	if (!bg_transient_targets())
		copy = bg.tone_copy;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(copy) || !BGFX_HANDLE_IS_VALID(framebuffer))
		return;
	if (bg.view_used)
	{
		if (bg.view + 4 >= BG_MAXIMUM_VIEWS)
		{
			bg_log_once("more views than a frame has");
			return;
		}
		bg.view++;
		bg.view_used = FALSE;
	}
	/* (the copy, in a view before the pass's: bgfx blits as a view starts) */
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bg_blit_2d(bg.view, copy, 0, back_buffer->texture, (uint16_t)bg.tone_copy_width,
		(uint16_t)bg.tone_copy_height);
	probe = bg_hdr_probe_due(rect);
	if (probe)
		bg_hdr_probe_blit(bg.view, bg.hdr_probe[0], copy, rect);
	bg.view++;
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	bgfx_set_view_rect(bg.view, rect[0], rect[1], rect[2], rect[3], 0.0f, 1.0f);
	bg.view_framebuffer = framebuffer;
	memcpy(bg.view_rect, rect, sizeof(bg.view_rect));
	xgpu_tone_map_set(tone, &hdr.tone_mapping);
	bgfx_set_uniform(bg.tone, tone, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], copy, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.tone_map, 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
	if (probe)
	{
		uint32_t ready;

		bg.view++;
		bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
		bg_hdr_probe_blit(bg.view, bg.hdr_probe[1], back_buffer->texture, rect);
		bg.hdr_probe_ready = bg_read_texture(bg.hdr_probe[0], bg.hdr_probe_pixels[0]);
		ready = bg_read_texture(bg.hdr_probe[1], bg.hdr_probe_pixels[1]);
		if (ready > bg.hdr_probe_ready)
			bg.hdr_probe_ready = ready;
		bg.hdr_probe_pending = TRUE;
	}
}

/* ---------- display.glow's bloom (game issue #2036)

modern_lighting.c's bloom for OpenGL (halo_ml_bloom), drawn by bgfx: the
light past display.glow_threshold of a window's 3D view taken into a texture
of half the back buffer's size, halved six more times, added back up level
by level, and added to the view, scaled by display.glow_intensity
(halo_ml_glow_parameters). Before display.hdr's tone mapping (bg_tone_map),
or over the 8-bit view without it, as OpenGL draws it. The shaders are
modern_lighting.c's bloom_*_source, in bgfx's names (tex0, tex1, xT0,
fragment_color); every pass finds its texels from gl_FragCoord in its
target's own pixels, as the tone mapping does, so that each backend's
targets read the same way round. Not here: "shafts", the sky's light
streaked toward the sun (it needs OpenGL's copy of the depth buffer): bgfx
draws "shafts" as "on". */

static const char bg_glow_bright_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 glow;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"vec3 past_white(vec2 uv)\n"
	"{\n"
	"\tvec3 c = pow(max(textureLod(tex0, uv, 0.0).rgb, vec3(0.0)), vec3(2.2));\n"
	"\tfloat l = max(c.r, max(c.g, c.b));\n"
	"\tfloat knee = clamp(l - glow.x + glow.y, 0.0, 2.0 * glow.y);\n"
	"\tknee = knee * knee / (4.0 * glow.y + 1e-4);\n"
	"\treturn c * max(knee, l - glow.x) / max(l, 1e-4);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec2 texel = 1.0 / vec2(textureSize(tex0, 0));\n"
	"\tvec2 uv = (floor(gl_FragCoord.xy) * 2.0 + 1.0) * texel;\n"
	"\tfragment_color = vec4((past_white(uv + texel * vec2(-0.5, -0.5)) + past_white(uv + texel * vec2(0.5, -0.5)) +\n"
	"\t\tpast_white(uv + texel * vec2(-0.5, 0.5)) + past_white(uv + texel * vec2(0.5, 0.5))) * 0.25, 1.0);\n"
	"}\n";

static const char bg_glow_down_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tvec2 texel = 1.0 / vec2(textureSize(tex0, 0));\n"
	"\tvec2 uv = (floor(gl_FragCoord.xy) * 2.0 + 1.0) * texel;\n"
	"\tvec3 c = textureLod(tex0, uv, 0.0).rgb * 0.5;\n"
	"\tc += (textureLod(tex0, uv + texel * vec2(-1.0, -1.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(1.0, -1.0), 0.0).rgb +\n"
	"\t\ttextureLod(tex0, uv + texel * vec2(-1.0, 1.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(1.0, 1.0), 0.0).rgb) * 0.125;\n"
	"\tfragment_color = vec4(c, 1.0);\n"
	"}\n";

static const char bg_glow_up_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tvec2 texel = 1.0 / vec2(textureSize(tex0, 0));\n"
	"\tvec2 uv = (gl_FragCoord.xy * 0.5) * texel;\n"
	"\tvec3 c = textureLod(tex0, uv, 0.0).rgb * 4.0;\n"
	"\tc += (textureLod(tex0, uv + texel * vec2(-1.0, 0.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(1.0, 0.0), 0.0).rgb +\n"
	"\t\ttextureLod(tex0, uv + texel * vec2(0.0, -1.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(0.0, 1.0), 0.0).rgb) * 2.0;\n"
	"\tc += textureLod(tex0, uv + texel * vec2(-1.0, -1.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(1.0, -1.0), 0.0).rgb +\n"
	"\t\ttextureLod(tex0, uv + texel * vec2(-1.0, 1.0), 0.0).rgb + textureLod(tex0, uv + texel * vec2(1.0, 1.0), 0.0).rgb;\n"
	"\tfragment_color = vec4(c / 16.0, 1.0);\n"
	"}\n";

/* (alpha kept: the game keeps values of its own in destination alpha) */
static const char bg_glow_combine_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform vec4 glow;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tvec4 color = texelFetch(tex0, ivec2(gl_FragCoord.xy), 0);\n"
	"\tvec3 c = pow(max(color.rgb, vec3(0.0)), vec3(2.2));\n"
	"\tvec2 uv = gl_FragCoord.xy / vec2(textureSize(tex0, 0));\n"
	"\tc += textureLod(tex1, uv, 0.0).rgb * glow.z;\n"
	"\tfragment_color = vec4(pow(c, vec3(1.0 / 2.2)), color.a);\n"
	"}\n";

/* a level's size, from the back buffer's */
static void bg_glow_level_size(unsigned long width, unsigned long height, int level, uint16_t size[2])
{
	unsigned long level_width = width >> (level + 1), level_height = height >> (level + 1);

	size[0] = (uint16_t)(level_width > 1 ? level_width : 1);
	size[1] = (uint16_t)(level_height > 1 ? level_height : 1);
}

/* frees the bloom's textures and framebuffers */
static void bg_glow_textures_free(void)
{
	int level;

	if (BGFX_HANDLE_IS_VALID(bg.glow_copy) && !bg.glow_transient)
		bgfx_destroy_texture(bg.glow_copy);
	bg.glow_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	for (level = 0; level < BG_GLOW_LEVELS; level++)
	{
		if (BGFX_HANDLE_IS_VALID(bg.glow_framebuffers[level]) && !bg.glow_transient)
			bgfx_destroy_frame_buffer(bg.glow_framebuffers[level]);
		if (BGFX_HANDLE_IS_VALID(bg.glow_levels[level]) && !bg.glow_transient)
			bgfx_destroy_texture(bg.glow_levels[level]);
		bg.glow_framebuffers[level] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
		bg.glow_levels[level] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	}
}

/* the textures the bloom draws in, for a back buffer of this size and
format (its copy: bgfx's blit copies between one format only); FALSE if
they cannot be made. Any one missing frees them all, so no pass draws into
an invalid handle (an invalid framebuffer is the back buffer to bgfx), and
they are tried again only when the back buffer's size or format changes */
static BOOL bg_glow_textures(unsigned long width, unsigned long height, bgfx_texture_format_t format)
{
	int level;
	BOOL same;

	/* (this frame's, each time: their contents are undefined, and each pass
	writes all of its level, the copy's blit all of it) */
	if (bg_transient_targets())
	{
		bg_glow_textures_free();
		bg.glow_transient = TRUE;
		bg.glow_width = width;
		bg.glow_height = height;
		bg.glow_format = format;
		bg.glow_copy = bgfx_alloc_transient_texture_2d((uint16_t)width, (uint16_t)height, false, 1, format,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		for (level = 0; BGFX_HANDLE_IS_VALID(bg.glow_copy) && level < BG_GLOW_LEVELS; level++)
		{
			uint16_t size[2];

			bg_glow_level_size(width, height, level, size);
			bg.glow_levels[level] = bgfx_alloc_transient_texture_2d(size[0], size[1], false, 1,
				BGFX_TEXTURE_FORMAT_RGBA16F, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			if (BGFX_HANDLE_IS_VALID(bg.glow_levels[level]))
				bg.glow_framebuffers[level] = bgfx_alloc_transient_frame_buffer_from_handles(1, &bg.glow_levels[level]);
			if (!BGFX_HANDLE_IS_VALID(bg.glow_framebuffers[level]))
				break;
		}
		if (BGFX_HANDLE_IS_VALID(bg.glow_copy) && level == BG_GLOW_LEVELS)
			return TRUE;
		bg_glow_textures_free();
		bg_log_once("display.glow's transient textures could not be made this frame, no glow in it");
		return FALSE;
	}
	if (bg.glow_transient)
	{
		bg_glow_textures_free();
		bg.glow_transient = FALSE;
		bg.glow_width = bg.glow_height = 0;
	}
	same = bg.glow_width == width && bg.glow_height == height && bg.glow_format == format;
	if (same && BGFX_HANDLE_IS_VALID(bg.glow_copy))
		return TRUE;
	if (same && bg.glow_failed)
		return FALSE;
	bg_glow_textures_free();
	bg.glow_width = width;
	bg.glow_height = height;
	bg.glow_format = format;
	bg.glow_failed = FALSE;
	bg.glow_copy = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1, format,
		BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
	for (level = 0; BGFX_HANDLE_IS_VALID(bg.glow_copy) && level < BG_GLOW_LEVELS; level++)
	{
		uint16_t size[2];

		bg_glow_level_size(width, height, level, size);
		bg.glow_levels[level] = bgfx_create_texture_2d(size[0], size[1], false, 1, BGFX_TEXTURE_FORMAT_RGBA16F,
			BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (BGFX_HANDLE_IS_VALID(bg.glow_levels[level]))
			bg.glow_framebuffers[level] = bgfx_create_frame_buffer_from_handles(1, &bg.glow_levels[level], false);
		if (!BGFX_HANDLE_IS_VALID(bg.glow_framebuffers[level]))
			break;
	}
	if (level < BG_GLOW_LEVELS)
	{
		bg_glow_textures_free();
		bg.glow_failed = TRUE;
		bg_log_once("display.glow's textures could not be made, no glow at this size");
		return FALSE;
	}
	return TRUE;
}

/* a view of its own for one of the bloom's passes, into framebuffer over
rect (x, y, width, height) */
static void bg_glow_view(bgfx_frame_buffer_handle_t framebuffer, uint16_t x, uint16_t y, uint16_t width,
	uint16_t height)
{
	bg.view++;
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	bgfx_set_view_rect(bg.view, x, y, width, height, 0.0f, 1.0f);
	bg.view_framebuffer = framebuffer;
	bg.view_rect[0] = x;
	bg.view_rect[1] = y;
	bg.view_rect[2] = width;
	bg.view_rect[3] = height;
}

/* display.glow's bloom over a window's 3D view (the game's x0, y0 to x1, y1
on the screen), as halo_ml_bloom draws it: the back buffer copied (bgfx
reads no target a draw goes into), the light past the threshold of all of
it into the first level, the levels halved and added back up, and the sum
added to the window's rectangle, each pass in a view of its own; the next
draw's view is a new one (bg_view_set) */
static void bg_glow(short x0, short y0, short x1, short y1)
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	bgfx_frame_buffer_handle_t framebuffer;
	uint64_t sampler = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	unsigned short rect[4];
	uint16_t size[2];
	float glow[4], threshold, knee, intensity;
	int level, index;

	if (!back_buffer || !BGFX_HANDLE_IS_VALID(bg.full_quad) || !BGFX_HANDLE_IS_VALID(bg.glow) ||
		!bg_window_rect(back_buffer, x0, y0, x1, y1, rect))
	{
		return;
	}
	for (index = 0; index < 4; index++)
	{
		if (!BGFX_HANDLE_IS_VALID(bg.glow_programs[index]))
			return;
	}
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer) ||
		!bg_glow_textures(back_buffer->pixel_width, back_buffer->pixel_height, bg_target_format(back_buffer)))
	{
		return;
	}
	/* (the copy's view, a pass's for each level down and up, the combine's;
	and the view after them that the next draw takes) */
	if (bg.view + 2 * BG_GLOW_LEVELS + 2 >= BG_MAXIMUM_VIEWS)
	{
		bg_log_once("more views than a frame has");
		return;
	}
	halo_ml_glow_parameters(&threshold, &knee, &intensity);
	if (bg.view_used)
	{
		bg.view++;
		bg.view_used = FALSE;
	}
	/* the copy, in a view before the passes': bgfx blits as a view starts */
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bg_blit_2d(bg.view, bg.glow_copy, 0, back_buffer->texture, (uint16_t)bg.glow_width, (uint16_t)bg.glow_height);

	/* the light past the threshold, halved */
	bg_glow_level_size(bg.glow_width, bg.glow_height, 0, size);
	bg_glow_view(bg.glow_framebuffers[0], 0, 0, size[0], size[1]);
	glow[0] = threshold;
	glow[1] = knee;
	glow[2] = glow[3] = 0.0f;
	bgfx_set_uniform(bg.glow, glow, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], bg.glow_copy, sampler);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.glow_programs[0], 0, BGFX_DISCARD_ALL);

	/* halved again, level by level */
	for (level = 1; level < BG_GLOW_LEVELS; level++)
	{
		bg_glow_level_size(bg.glow_width, bg.glow_height, level, size);
		bg_glow_view(bg.glow_framebuffers[level], 0, 0, size[0], size[1]);
		bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
		bgfx_set_texture(0, bg.samplers[0], bg.glow_levels[level - 1], sampler);
		bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
		bgfx_submit(bg.view, bg.glow_programs[1], 0, BGFX_DISCARD_ALL);
	}
	/* and added back up: each level gets the one below it */
	for (level = BG_GLOW_LEVELS - 1; level > 0; level--)
	{
		bg_glow_level_size(bg.glow_width, bg.glow_height, level - 1, size);
		bg_glow_view(bg.glow_framebuffers[level - 1], 0, 0, size[0], size[1]);
		bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
		bgfx_set_texture(0, bg.samplers[0], bg.glow_levels[level], sampler);
		bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP | BGFX_STATE_BLEND_ADD, 0);
		bgfx_submit(bg.view, bg.glow_programs[2], 0, BGFX_DISCARD_ALL);
	}

	/* the sum into the window's rectangle (the levels summed: each
	level's share of the intensity) */
	bg_glow_view(framebuffer, rect[0], rect[1], rect[2], rect[3]);
	glow[0] = glow[1] = glow[3] = 0.0f;
	glow[2] = intensity / (float)(BG_GLOW_LEVELS - 2);
	bgfx_set_uniform(bg.glow, glow, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], bg.glow_copy, sampler);
	bgfx_set_texture(1, bg.samplers[1], bg.glow_levels[0], sampler);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.glow_programs[3], 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
}

/* ---------- Halo 2's bloom (h2_bloom.c's halo_bloom_pass)

The OpenGL path's bloom_pass (d3d8_gl.c), drawn by bgfx: a Halo 2 level's
frame after the 3D and before the interface - the frame at 480 lines (at
its aspect), its bright part at a quarter of that (the mean of each four by
four, past the threshold, times four), blurred four times back and
forth with taps that widen by a quarter each pass, and laid over the frame
with Halo 2's screen blend (one minus the frame's color, plus one), twice
the brightness. Without it a Halo 2 level on bgfx had no bloom at all. The
shaders take their texels from xT0, as the copy's do; h2_bloom is the
taps' step (x, y) and the value (z): the threshold, the blur's weight or
the brightness */

static const char bg_h2_bloom_threshold_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h2_bloom;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tvec2 uv = xT0.xy;\n"
	"\tvec3 sum = textureLod(tex0, uv + h2_bloom.xy, 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv + h2_bloom.xy * vec2(-1.0, 1.0), 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv + h2_bloom.xy * vec2(1.0, -1.0), 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv - h2_bloom.xy, 0.0).rgb;\n"
	"\tfragment_color = vec4(clamp((sum * 0.25 - vec3(h2_bloom.z)) * 4.0, 0.0, 1.0), 0.0);\n"
	"}\n";

static const char bg_h2_bloom_blur_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h2_bloom;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tvec2 uv = xT0.xy;\n"
	"\tvec3 sum = textureLod(tex0, uv + h2_bloom.xy, 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv + h2_bloom.xy * vec2(-1.0, 1.0), 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv + h2_bloom.xy * vec2(1.0, -1.0), 0.0).rgb;\n"
	"\tsum += textureLod(tex0, uv - h2_bloom.xy, 0.0).rgb;\n"
	"\tfragment_color = vec4(sum * h2_bloom.z, 0.0);\n"
	"}\n";

static const char bg_h2_bloom_composite_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h2_bloom;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tfragment_color = vec4(2.0 * h2_bloom.z * textureLod(tex0, xT0.xy, 0.0).rgb, 0.0);\n"
	"}\n";

static void bg_h2_bloom_textures_free(void)
{
	int index;

	if (BGFX_HANDLE_IS_VALID(bg.h2_bloom_copy))
		bgfx_destroy_texture(bg.h2_bloom_copy);
	bg.h2_bloom_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	for (index = 0; index < 4; index++)
	{
		if (BGFX_HANDLE_IS_VALID(bg.h2_bloom_framebuffers[index]))
			bgfx_destroy_frame_buffer(bg.h2_bloom_framebuffers[index]);
		if (BGFX_HANDLE_IS_VALID(bg.h2_bloom_textures[index]))
			bgfx_destroy_texture(bg.h2_bloom_textures[index]);
		bg.h2_bloom_framebuffers[index] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
		bg.h2_bloom_textures[index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	}
}

/* the bloom's textures for a back buffer of this size and format, its
targets width x height (480) and their halves and quarters; FALSE if they
cannot be made (tried again when the size or format changes) */
static BOOL bg_h2_bloom_textures(unsigned long frame_width, unsigned long frame_height, bgfx_texture_format_t format,
	unsigned long width, unsigned long height)
{
	int index;
	BOOL same = bg.h2_bloom_width == frame_width && bg.h2_bloom_height == frame_height &&
		bg.h2_bloom_format == format;

	if (same && BGFX_HANDLE_IS_VALID(bg.h2_bloom_copy))
		return TRUE;
	if (same && bg.h2_bloom_failed)
		return FALSE;
	bg_h2_bloom_textures_free();
	bg.h2_bloom_width = frame_width;
	bg.h2_bloom_height = frame_height;
	bg.h2_bloom_format = format;
	bg.h2_bloom_failed = FALSE;
	bg.h2_bloom_copy = bgfx_create_texture_2d((uint16_t)frame_width, (uint16_t)frame_height, false, 1, format,
		BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
	for (index = 0; BGFX_HANDLE_IS_VALID(bg.h2_bloom_copy) && index < 4; index++)
	{
		int shift = index == 0 ? 0 : index == 1 ? 1 : 2;
		unsigned long w = width >> shift, h = height >> shift;

		bg.h2_bloom_textures[index] = bgfx_create_texture_2d((uint16_t)(w > 1 ? w : 1), (uint16_t)(h > 1 ? h : 1), false, 1,
			BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (BGFX_HANDLE_IS_VALID(bg.h2_bloom_textures[index]))
			bg.h2_bloom_framebuffers[index] = bgfx_create_frame_buffer_from_handles(1, &bg.h2_bloom_textures[index], false);
		if (!BGFX_HANDLE_IS_VALID(bg.h2_bloom_framebuffers[index]))
			break;
	}
	if (!BGFX_HANDLE_IS_VALID(bg.h2_bloom_copy) || index < 4)
	{
		bg_h2_bloom_textures_free();
		bg.h2_bloom_failed = TRUE;
		bg_log_once("Halo 2's bloom: its textures could not be made, no bloom at this size");
		return FALSE;
	}
	return TRUE;
}

/* one of the bloom's passes, in a view of its own: program into
framebuffer (width x height) from source, the taps' step and the value */
static void bg_h2_bloom_draw(int program, bgfx_frame_buffer_handle_t framebuffer, uint16_t width, uint16_t height,
	bgfx_texture_handle_t source, float step_x, float step_y, float value, uint64_t state)
{
	float uniform[4];

	bg_glow_view(framebuffer, 0, 0, width, height);
	uniform[0] = step_x;
	uniform[1] = step_y;
	uniform[2] = value;
	uniform[3] = 0.0f;
	bgfx_set_uniform(bg.h2_bloom, uniform, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], source, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(state | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.h2_bloom_programs[program], 0, BGFX_DISCARD_ALL);
}

/* Halo 2's bloom over the frame (d3d8_gl.c's bloom_pass, its numbers):
a negative brightness draws the bloom alone, HALO_H2_BLOOM=2's debug view */
static void bg_h2_bloom(float threshold, float brightness)
{
	/* (h2_bloom.c: LIGHTING "max"'s wider blur, more passes) */
	extern float halo_bloom_spread;
	const float blur_amount = 3.992f * (halo_bloom_spread > 1.0f ? (halo_bloom_spread < 3.0f ? halo_bloom_spread : 3.0f) : 1.0f);
	static const float box_factor = 0.25f;
	struct bg_target *back_buffer;
	bgfx_frame_buffer_handle_t framebuffer;
	unsigned long frame_width, frame_height, width, height, small_width, small_height;
	int source, destination, pass, index;
	float step = 1.0f;

	if (!device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = bg_target_get(&device.back_buffer);
	if (!back_buffer || !BGFX_HANDLE_IS_VALID(bg.full_quad) || !BGFX_HANDLE_IS_VALID(bg.h2_bloom))
		return;
	for (index = 0; index < 3; index++)
	{
		if (!BGFX_HANDLE_IS_VALID(bg.h2_bloom_programs[index]))
			return;
	}
	frame_width = back_buffer->pixel_width;
	frame_height = back_buffer->pixel_height;
	if (!frame_width || !frame_height)
		return;
	height = 480;
	width = ((unsigned long)(480.0f * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3ul;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer) || !bg_h2_bloom_textures(frame_width, frame_height, bg_target_format(back_buffer), width, height))
		return;
	/* (the copy's view, the 480 lines', the threshold's, the blurs and the
	composite; and the next draw's) */
	if (bg.view + 6 + (int)blur_amount >= BG_MAXIMUM_VIEWS)
	{
		bg_log_once("more views than a frame has");
		return;
	}
	small_width = width >> 2, small_height = height >> 2;
	if (bg.view_used)
	{
		bg.view++;
		bg.view_used = FALSE;
	}
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bg_blit_2d(bg.view, bg.h2_bloom_copy, 0, back_buffer->texture, (uint16_t)frame_width, (uint16_t)frame_height);
	/* (the frame at 480 lines, as the Xbox drew it: four taps' mean, a
	quarter of a target's texel out) */
	bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[0], (uint16_t)width, (uint16_t)height, bg.h2_bloom_copy,
		0.25f / (float)width, 0.25f / (float)height, 0.25f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	/* (its bright part at a quarter of that: render_filter_bloom's 160 x 120
	from 640 x 480 - four taps a texel of the 480 lines out, each between four
	texels, so the mean of the four by four the small texel covers, and only
	then past the threshold, times four. Past the threshold first, a sign's
	lit letters bloomed each by itself where the Xbox's block mean was under it) */
	bg_h2_bloom_draw(0, bg.h2_bloom_framebuffers[2], (uint16_t)small_width, (uint16_t)small_height, bg.h2_bloom_textures[0],
		1.0f / (float)width, 1.0f / (float)height, threshold, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	/* (the blur, back and forth) */
	source = 2, destination = 3;
	for (pass = 0; (float)pass < blur_amount; pass++)
	{
		int swap = source;

		bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[destination], (uint16_t)small_width, (uint16_t)small_height,
			bg.h2_bloom_textures[source], 0.5f * step / (float)small_width, 0.5f * step / (float)small_height, 0.25f,
			BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		source = destination, destination = swap;
		step *= 1.0f + box_factor;
	}
	/* (over the frame, color only - the game keeps values of its own in
	destination alpha - with Halo 2's screen blend) */
	bg_h2_bloom_draw(2, framebuffer, (uint16_t)frame_width, (uint16_t)frame_height, bg.h2_bloom_textures[source],
		0.0f, 0.0f, brightness > 0.0f ? brightness : -brightness,
		BGFX_STATE_WRITE_RGB | (brightness > 0.0f ?
			BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_INV_DST_COLOR, BGFX_STATE_BLEND_ONE) : 0));
	bg.view_used = TRUE;
}

/* Halo 2's menus' blur of the frame so far (d3d8_gl.c's menu_blur_pass, its
numbers), with the bloom's textures and programs: the frame at 480 lines
(four corner taps' mean), stretched to half and a quarter, blurred `passes`
times with the bloom's widening taps, and stretched back over the whole
frame in its place, color only. Without it the screen under an Xbox dialog
stayed sharp on bgfx, and read through the dialog */
static void bg_h2_menu_blur(float passes)
{
	struct bg_target *back_buffer;
	bgfx_frame_buffer_handle_t framebuffer;
	unsigned long frame_width, frame_height, width, height, half_width, half_height, small_width, small_height;
	int source, destination, pass, index;
	float step = 1.0f;

	if (!device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = bg_target_get(&device.back_buffer);
	if (!back_buffer || !BGFX_HANDLE_IS_VALID(bg.full_quad) || !BGFX_HANDLE_IS_VALID(bg.h2_bloom))
		return;
	for (index = 1; index < 3; index++)
	{
		if (!BGFX_HANDLE_IS_VALID(bg.h2_bloom_programs[index]))
			return;
	}
	frame_width = back_buffer->pixel_width;
	frame_height = back_buffer->pixel_height;
	if (!frame_width || !frame_height)
		return;
	height = 480;
	width = ((unsigned long)(480.0f * (float)frame_width / (float)frame_height + 0.5f) + 3) & ~3ul;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer) || !bg_h2_bloom_textures(frame_width, frame_height, bg_target_format(back_buffer), width, height))
		return;
	/* (the copy's view, the frame at 480 lines, two stretches, the blurs
	and the composite; and the next draw's) */
	if (passes > 16.0f)
		passes = 16.0f;
	if (bg.view + 7 + (int)passes >= BG_MAXIMUM_VIEWS)
	{
		bg_log_once("more views than a frame has");
		return;
	}
	half_width = width >> 1, half_height = height >> 1;
	small_width = width >> 2, small_height = height >> 2;
	if (bg.view_used)
	{
		bg.view++;
		bg.view_used = FALSE;
	}
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bg_blit_2d(bg.view, bg.h2_bloom_copy, 0, back_buffer->texture, (uint16_t)frame_width, (uint16_t)frame_height);
	bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[0], (uint16_t)width, (uint16_t)height, bg.h2_bloom_copy,
		0.5f / (float)width, 0.5f / (float)height, 0.25f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[1], (uint16_t)half_width, (uint16_t)half_height, bg.h2_bloom_textures[0],
		0.0f, 0.0f, 0.25f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[2], (uint16_t)small_width, (uint16_t)small_height, bg.h2_bloom_textures[1],
		0.0f, 0.0f, 0.25f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	source = 2, destination = 3;
	for (pass = 0; (float)pass < passes; pass++)
	{
		int swap = source;

		bg_h2_bloom_draw(1, bg.h2_bloom_framebuffers[destination], (uint16_t)small_width, (uint16_t)small_height,
			bg.h2_bloom_textures[source], 0.5f * step / (float)small_width, 0.5f * step / (float)small_height, 0.25f,
			BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		source = destination, destination = swap;
		step *= 1.25f;
	}
	/* (in the frame's place: its color replaced, its alpha kept) */
	bg_h2_bloom_draw(2, framebuffer, (uint16_t)frame_width, (uint16_t)frame_height, bg.h2_bloom_textures[source],
		0.0f, 0.0f, 0.5f, BGFX_STATE_WRITE_RGB);
	bg.view_used = TRUE;
}

/* ---------- LIGHTING "max"'s corners' shade on a Halo 2 level
(h2_bloom.c's halo_occlusion_pass)

A shade from the depth buffer alone, laid over the frame before the bloom:
twelve taps on a spiral around each pixel, a world radius wide (its size on
the screen by the pixel's distance), each tap nearer than the pixel by more
than a little and less than the radius shading it. A tap much nearer (the
first-person weapon, a pillar in front) shades nothing, so nothing gets a
halo. Multiplied into the colour; the sky (depth 1) is left. The depth
buffer is made readable for it as for OpenSauce's post-processing
(bg_depth_readable), from the next frame on. h2_bloom: z near, z far, the
strength and the radius's pixels at a distance of one */

static const char bg_h2_occlusion_fragment_source[] =
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h2_bloom;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"float linear_depth(float d)\n"
	"{\n"
	"\treturn h2_bloom.x * h2_bloom.y / max(h2_bloom.y - d * (h2_bloom.y - h2_bloom.x), 1e-6);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec2 texel = 1.0 / vec2(textureSize(tex0, 0));\n"
	"\tfloat d = textureLod(tex0, xT0.xy, 0.0).r;\n"
	"\tif (d >= 0.99999) { fragment_color = vec4(1.0); return; }\n"
	"\tfloat z = linear_depth(d);\n"
	"\tfloat radius = 0.25;\n"
	"\tfloat pixels = clamp(h2_bloom.w * radius / z, 3.0, 64.0);\n"
	"\tfloat spin = fract(sin(dot(floor(gl_FragCoord.xy), vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;\n"
	"\tfloat shade = 0.0;\n"
	"\tfor (int i = 0; i < 12; i++)\n"
	"\t{\n"
	"\t\tfloat t = (float(i) + 0.5) / 12.0;\n"
	"\t\tfloat a = spin + float(i) * 2.3999632;\n"
	"\t\tvec2 at = xT0.xy + vec2(cos(a), sin(a)) * (pixels * sqrt(t)) * texel;\n"
	"\t\tfloat nearer = z - linear_depth(textureLod(tex0, at, 0.0).r);\n"
	"\t\tshade += smoothstep(0.02 * radius, 0.3 * radius, nearer) * (1.0 - smoothstep(radius, 2.0 * radius, nearer));\n"
	"\t}\n"
	"\tshade = clamp(shade / 12.0, 0.0, 1.0);\n"
	"\tfragment_color = vec4(vec3(1.0 - h2_bloom.z * shade * shade * (3.0 - 2.0 * shade)), 1.0);\n"
	"}\n";

static void bg_h2_occlusion(float z_near, float z_far, float strength)
{
	struct bg_target *back_buffer, *depth;
	bgfx_frame_buffer_handle_t framebuffer;
	float uniform[4];

	if (!device.render_target || device.render_target->Data != device.back_buffer.Data)
		return;
	back_buffer = bg_target_get(&device.back_buffer);
	depth = bg_target_get(&device.depth_buffer);
	if (!back_buffer || !depth || !depth->depth || !BGFX_HANDLE_IS_VALID(bg.full_quad) || !BGFX_HANDLE_IS_VALID(bg.h2_bloom) ||
		!BGFX_HANDLE_IS_VALID(bg.h2_occlusion_program) || z_far <= z_near || z_near <= 0.0f)
	{
		return;
	}
	/* (a multisampled one is made readable from the next frame: bgfx then resolves it) */
	if (depth->samples > 1 && !depth->readable)
	{
		if (!bg_depth_readable)
		{
			bg_depth_readable = TRUE;
			bg_log_once("LIGHTING max: the depth buffer is made readable for the corners' shade");
		}
		return;
	}
	if (depth->pixel_width != back_buffer->pixel_width || depth->pixel_height != back_buffer->pixel_height)
		return;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer) || bg.view + 2 >= BG_MAXIMUM_VIEWS)
		return;
	if (bg.view_used)
	{
		bg.view++;
		bg.view_used = FALSE;
	}
	bg_glow_view(framebuffer, 0, 0, (uint16_t)back_buffer->pixel_width, (uint16_t)back_buffer->pixel_height);
	uniform[0] = z_near;
	uniform[1] = z_far;
	uniform[2] = strength > 1.0f ? 1.0f : strength;
	/* (the radius's pixels at a distance of one: about 0.7 of the height, a vertical field of view near 70 degrees) */
	uniform[3] = 0.7f * (float)back_buffer->pixel_height;
	bgfx_set_uniform(bg.h2_bloom, uniform, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], depth->texture, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_PT_TRISTRIP |
		BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_SRC_COLOR), 0);
	bgfx_submit(bg.view, bg.h2_occlusion_program, 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
}

/* ---------- display.anti_aliasing's FXAA and SMAA

The OpenGL path's passes (xgpu_post.c), from the same shader text: FXAA
written after Timothy Lottes' description, and SMAA (port/third_party/smaa,
MIT) at its HIGH preset. Each window's 3D view is antialiased before the HUD
is drawn over it, after display.hdr's tone mapping: the back buffer is
copied (bgfx reads no target a draw goes into), then each pass is a view of
its own, drawn with the blit's vertex shader over the rectangle; only color
is written back, as the game keeps values of its own in destination alpha.
SMAA's edges and weights are emptied first, all of them, as OpenGL's are,
so that no edge of another window's pass is found. */

/* SMAA.hlsl's shading language for Vulkan's GLSL, where each sampler is a
texture and a sampler (bg_vulkan_glsl) and a sampler2D made of the two can
only be used where it is made, not passed to SMAA's functions: they take
and pass the two, and make the sampler2D where they sample. Elsewhere SMAA
is SMAA_GLSL_4, as OpenGL's */
static const char bg_smaa_vulkan_language[] =
	"#define SMAA_CUSTOM_SL 1\n"
	"#define SMAATexture2D(tex) texture2D tex##_texture, sampler tex##_sampler\n"
	"#define SMAATexturePass2D(tex) tex##_texture, tex##_sampler\n"
	"#define SMAA_SAMPLER_2D(tex) sampler2D(tex##_texture, tex##_sampler)\n"
	"#define SMAASampleLevelZero(tex, coord) textureLod(SMAA_SAMPLER_2D(tex), coord, 0.0)\n"
	"#define SMAASampleLevelZeroPoint(tex, coord) textureLod(SMAA_SAMPLER_2D(tex), coord, 0.0)\n"
	"#define SMAASampleLevelZeroOffset(tex, coord, offset) textureLodOffset(SMAA_SAMPLER_2D(tex), coord, 0.0, offset)\n"
	"#define SMAASample(tex, coord) texture(SMAA_SAMPLER_2D(tex), coord)\n"
	"#define SMAASamplePoint(tex, coord) texture(SMAA_SAMPLER_2D(tex), coord)\n"
	"#define SMAASampleOffset(tex, coord, offset) texture(SMAA_SAMPLER_2D(tex), coord, offset)\n"
	"#define SMAAGather(tex, coord) textureGather(SMAA_SAMPLER_2D(tex), coord)\n"
	"#define SMAA_FLATTEN\n"
	"#define SMAA_BRANCH\n"
	"#define lerp(a, b, t) mix(a, b, t)\n"
	"#define saturate(a) clamp(a, 0.0, 1.0)\n"
	"#define mad(a, b, c) fma(a, b, c)\n"
	"#define float2 vec2\n"
	"#define float3 vec3\n"
	"#define float4 vec4\n"
	"#define int2 ivec2\n"
	"#define int3 ivec3\n"
	"#define int4 ivec4\n"
	"#define bool2 bvec2\n"
	"#define bool3 bvec3\n"
	"#define bool4 bvec4\n";

/* a pass's pixel shader from xgpu_post.c's text, its samplers renamed to
the stages' (tex0 to tex2): malloc'd, or NULL */
static char *bg_anti_alias_text(int pass)
{
	static const char *const samplers[][2] =
	{
		{ "color_texture", "tex0" }, { "edges_texture", "tex0" }, { "area_texture", "tex1" },
		{ "search_texture", "tex2" }, { "weights_texture", "tex1" },
	};
	struct xgpu_text text = { 0 };
	char *source = xgpu_post_anti_alias_source(pass, bg_vulkan ? bg_smaa_vulkan_language : NULL);
	unsigned long index;

	if (!source)
		return NULL;
	xgpu_text_append(&text, "%s", source);
	free(source);
	for (index = 0; index < sizeof(samplers) / sizeof(samplers[0]); index++)
		bg_replace_all(&text, samplers[index][0], samplers[index][1]);
	return text.buffer;
}

/* a pass's program (bg_anti_alias_text) */
static bgfx_program_handle_t bg_anti_alias_program(int pass)
{
	static const char *const names[4] =
	{
		"FXAA pixel", "SMAA edge detection pixel", "SMAA blending weight pixel", "SMAA neighborhood blending pixel"
	};
	struct bg_shader *vertex, *fragment;
	char *text = bg_anti_alias_text(pass);

	if (!text)
		return (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	vertex = bg_shader_get(bg_blit_vertex_source, FALSE, 0, "blit vertex", TRUE);
	fragment = bg_shader_get(text, TRUE, 0, names[pass], TRUE);
	free(text);
	if (vertex->failed || fragment->failed || !BGFX_HANDLE_IS_VALID(vertex->shader) ||
		!BGFX_HANDLE_IS_VALID(fragment->shader))
		return (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	return bgfx_create_program(vertex->shader, fragment->shader, false);
}

/* SMAA's lookup texture (xgpu_post_smaa_lookup), or an invalid handle */
static bgfx_texture_handle_t bg_anti_alias_lookup(BOOL search)
{
	unsigned long width, height, texel_size;
	unsigned char *texels = xgpu_post_smaa_lookup(search, &width, &height, &texel_size);
	bgfx_texture_handle_t texture = BGFX_INVALID_HANDLE;

	if (texels)
		texture = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1,
			search ? BGFX_TEXTURE_FORMAT_R8 : BGFX_TEXTURE_FORMAT_RG8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
			bgfx_copy(texels, (uint32_t)(width * height * texel_size)), 0);
	free(texels);
	return texture;
}

/* FXAA's program, or SMAA's programs and lookup textures, made now (as the
setting is chosen, not in the middle of a frame: SMAA's are large); FALSE if
they cannot be (once FALSE, it stays so) */
static BOOL bg_anti_alias_prepare(BOOL smaa)
{
	int set = smaa ? 1 : 0, pass;

	if (!bg.ready)
		return TRUE;
	if (bg.anti_alias_tried[set])
		return bg.anti_alias_ready[set];
	bg.anti_alias_tried[set] = TRUE;
	for (pass = smaa ? 1 : 0; pass <= (smaa ? 3 : 0); pass++)
	{
		if (!BGFX_HANDLE_IS_VALID(bg.anti_alias[pass]))
			bg.anti_alias[pass] = bg_anti_alias_program(pass);
		if (!BGFX_HANDLE_IS_VALID(bg.anti_alias[pass]))
			return FALSE;
	}
	if (smaa)
	{
		bg.anti_alias_area = bg_anti_alias_lookup(FALSE);
		bg.anti_alias_search = bg_anti_alias_lookup(TRUE);
		if (!BGFX_HANDLE_IS_VALID(bg.anti_alias_area) || !BGFX_HANDLE_IS_VALID(bg.anti_alias_search))
		{
			platform_log("anti-aliasing: cannot inflate SMAA's lookup textures");
			return FALSE;
		}
	}
	bg.anti_alias_ready[set] = TRUE;
	return TRUE;
}

/* the back buffer's copy, and SMAA's edges and weights, at the back
buffer's size and format; FALSE if one cannot be made */
static BOOL bg_anti_alias_targets(const struct bg_target *back_buffer, BOOL smaa)
{
	if (bg.anti_alias_width != back_buffer->pixel_width || bg.anti_alias_height != back_buffer->pixel_height ||
		bg.anti_alias_format != bg_target_format(back_buffer))
	{
		bgfx_frame_buffer_handle_t *framebuffers[2] = { &bg.anti_alias_edges_framebuffer,
			&bg.anti_alias_weights_framebuffer };
		bgfx_texture_handle_t *textures[3] = { &bg.anti_alias_copy, &bg.anti_alias_edges, &bg.anti_alias_weights };
		int index;

		for (index = 0; index < 2; index++)
		{
			if (BGFX_HANDLE_IS_VALID(*framebuffers[index]))
				bgfx_destroy_frame_buffer(*framebuffers[index]);
			*framebuffers[index] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
		}
		for (index = 0; index < 3; index++)
		{
			if (BGFX_HANDLE_IS_VALID(*textures[index]))
				bgfx_destroy_texture(*textures[index]);
			*textures[index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		}
		bg.anti_alias_width = back_buffer->pixel_width;
		bg.anti_alias_height = back_buffer->pixel_height;
		bg.anti_alias_format = bg_target_format(back_buffer);
		/* (the back buffer's format: bgfx's blit copies between one format) */
		bg.anti_alias_copy = bgfx_create_texture_2d((uint16_t)bg.anti_alias_width, (uint16_t)bg.anti_alias_height,
			false, 1, bg.anti_alias_format,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
	}
	if (smaa && !BGFX_HANDLE_IS_VALID(bg.anti_alias_edges))
	{
		bg.anti_alias_edges = bgfx_create_texture_2d((uint16_t)bg.anti_alias_width, (uint16_t)bg.anti_alias_height,
			false, 1, BGFX_TEXTURE_FORMAT_RG8, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		bg.anti_alias_weights = bgfx_create_texture_2d((uint16_t)bg.anti_alias_width,
			(uint16_t)bg.anti_alias_height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
			BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (BGFX_HANDLE_IS_VALID(bg.anti_alias_edges))
			bg.anti_alias_edges_framebuffer = bgfx_create_frame_buffer_from_handles(1, &bg.anti_alias_edges, false);
		if (BGFX_HANDLE_IS_VALID(bg.anti_alias_weights))
			bg.anti_alias_weights_framebuffer = bgfx_create_frame_buffer_from_handles(1, &bg.anti_alias_weights,
				false);
	}
	return BGFX_HANDLE_IS_VALID(bg.anti_alias_copy) && (!smaa ||
		(BGFX_HANDLE_IS_VALID(bg.anti_alias_edges_framebuffer) &&
		BGFX_HANDLE_IS_VALID(bg.anti_alias_weights_framebuffer)));
}

/* a pass's view: into framebuffer over rect, emptied first (SMAA's
intermediates: all of it, the pass drawn in the rectangle alone) or not */
static void bg_anti_alias_view(bgfx_frame_buffer_handle_t framebuffer, const unsigned short rect[4], BOOL empty)
{
	bg.view++;
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_frame_buffer(bg.view, framebuffer);
	if (empty)
	{
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_COLOR, 0, 1.0f, 0);
		bgfx_set_view_rect(bg.view, 0, 0, (uint16_t)bg.anti_alias_width, (uint16_t)bg.anti_alias_height, 0.0f,
			1.0f);
		bgfx_set_scissor(rect[0], rect[1], rect[2], rect[3]);
	}
	else
	{
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
		bgfx_set_view_rect(bg.view, rect[0], rect[1], rect[2], rect[3], 0.0f, 1.0f);
	}
}

/* a pass drawn in the current view: the color alone (color_only), or every
channel of an intermediate */
static void bg_anti_alias_submit(int pass, BOOL color_only)
{
	float metrics[4];

	metrics[0] = 1.0f / (float)bg.anti_alias_width;
	metrics[1] = 1.0f / (float)bg.anti_alias_height;
	metrics[2] = (float)bg.anti_alias_width;
	metrics[3] = (float)bg.anti_alias_height;
	bgfx_set_uniform(bg.anti_alias_metrics, metrics, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | (color_only ? 0 : BGFX_STATE_WRITE_A) | BGFX_STATE_PT_TRISTRIP, 0);
	bgfx_submit(bg.view, bg.anti_alias[pass], 0, BGFX_DISCARD_ALL);
}

/* display.anti_aliasing's FXAA or SMAA over a window's 3D view (the game's
x0, y0 to x1, y1 on the screen) before the HUD; the next draw's view is a
new one (bg_view_set) */
static void bg_anti_alias(BOOL smaa, short x0, short y0, short x1, short y1)
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	bgfx_frame_buffer_handle_t framebuffer;
	unsigned short rect[4];
	const uint32_t clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	/* (made already, as the setting was chosen; a multisampled back buffer
	is the frame the setting changed in) */
	if (!bg_anti_alias_prepare(smaa) || !back_buffer || back_buffer->samples > 1 ||
		!BGFX_HANDLE_IS_VALID(bg.full_quad) || !bg_window_rect(back_buffer, x0, y0, x1, y1, rect) ||
		!bg_anti_alias_targets(back_buffer, smaa))
		return;
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer))
		return;
	if (bg.view_used)
		bg.view++;
	if (bg.view + 5 >= BG_MAXIMUM_VIEWS)
	{
		bg_log_once("more views than a frame has");
		return;
	}
	/* (the copy, in a view before the passes': bgfx blits as a view starts) */
	bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bg_blit_2d(bg.view, bg.anti_alias_copy, 0, back_buffer->texture, (uint16_t)bg.anti_alias_width,
		(uint16_t)bg.anti_alias_height);
	if (!smaa)
	{
		float bounds[4];

		/* (split screen: no texel of the next window is read) */
		bounds[0] = ((float)rect[0] + 0.5f) / (float)bg.anti_alias_width;
		bounds[1] = ((float)rect[1] + 0.5f) / (float)bg.anti_alias_height;
		bounds[2] = ((float)(rect[0] + rect[2]) - 0.5f) / (float)bg.anti_alias_width;
		bounds[3] = ((float)(rect[1] + rect[3]) - 0.5f) / (float)bg.anti_alias_height;
		bg_anti_alias_view(framebuffer, rect, FALSE);
		bgfx_set_uniform(bg.anti_alias_bounds, bounds, 1);
		bgfx_set_texture(0, bg.samplers[0], bg.anti_alias_copy, clamp);
		bg_anti_alias_submit(0, TRUE);
	}
	else
	{
		bg_anti_alias_view(bg.anti_alias_edges_framebuffer, rect, TRUE);
		bgfx_set_texture(0, bg.samplers[0], bg.anti_alias_copy, clamp);
		bg_anti_alias_submit(1, FALSE);

		bg_anti_alias_view(bg.anti_alias_weights_framebuffer, rect, TRUE);
		bgfx_set_texture(0, bg.samplers[0], bg.anti_alias_edges, clamp);
		bgfx_set_texture(1, bg.samplers[1], bg.anti_alias_area, clamp);
		bgfx_set_texture(2, bg.samplers[2], bg.anti_alias_search, clamp);
		bg_anti_alias_submit(2, FALSE);

		bg_anti_alias_view(framebuffer, rect, FALSE);
		bgfx_set_texture(0, bg.samplers[0], bg.anti_alias_copy, clamp);
		bgfx_set_texture(1, bg.samplers[1], bg.anti_alias_weights, clamp);
		bg_anti_alias_submit(3, TRUE);
	}
	bg.view_framebuffer = framebuffer;
	memcpy(bg.view_rect, rect, sizeof(bg.view_rect));
	bg.view_used = TRUE;
}

/* the texture a readback of the back buffer copies from (bgfx's blit copies
between textures of one format only): the back buffer's own, or, when it is
wide or deep, an 8-bit copy of it drawn with the blit's program, white at
most and not dithered, in the view before the present's */
static bgfx_texture_handle_t bg_sdr_source(struct bg_target *back_buffer)
{
	float encoding[4];

	if (!back_buffer->wide && !back_buffer->deep)
		return back_buffer->texture;
	if (!BGFX_HANDLE_IS_VALID(bg.sdr_copy) || bg.sdr_copy_width != back_buffer->pixel_width ||
		bg.sdr_copy_height != back_buffer->pixel_height)
	{
		if (BGFX_HANDLE_IS_VALID(bg.sdr_copy_framebuffer))
			bgfx_destroy_frame_buffer(bg.sdr_copy_framebuffer);
		if (BGFX_HANDLE_IS_VALID(bg.sdr_copy))
			bgfx_destroy_texture(bg.sdr_copy);
		bg.sdr_copy_framebuffer = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
		bg.sdr_copy_width = back_buffer->pixel_width;
		bg.sdr_copy_height = back_buffer->pixel_height;
		bg.sdr_copy = bgfx_create_texture_2d((uint16_t)bg.sdr_copy_width, (uint16_t)bg.sdr_copy_height, false, 1,
			BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		if (BGFX_HANDLE_IS_VALID(bg.sdr_copy))
			bg.sdr_copy_framebuffer = bgfx_create_frame_buffer_from_handles(1, &bg.sdr_copy, false);
	}
	if (!BGFX_HANDLE_IS_VALID(bg.sdr_copy_framebuffer) || !BGFX_HANDLE_IS_VALID(bg.blit) ||
		!BGFX_HANDLE_IS_VALID(bg.full_quad))
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bgfx_set_view_mode((bgfx_view_id_t)(bg.present_view - 1), BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear((bgfx_view_id_t)(bg.present_view - 1), BGFX_CLEAR_NONE, 0, 1.0f, 0);
	bgfx_set_view_frame_buffer((bgfx_view_id_t)(bg.present_view - 1), bg.sdr_copy_framebuffer);
	bgfx_set_view_rect((bgfx_view_id_t)(bg.present_view - 1), 0, 0, (uint16_t)bg.sdr_copy_width,
		(uint16_t)bg.sdr_copy_height, 0.0f, 1.0f);
	xgpu_tone_map_encoding(encoding, _xgpu_hdr_output_sdr, 0.0f, &hdr.tone_mapping);
	bgfx_set_uniform(bg.output_encoding, encoding, 1);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], back_buffer->texture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
	bg_output_gamma_set(FALSE);
	bgfx_submit((bgfx_view_id_t)(bg.present_view - 1), bg.blit, 0, BGFX_DISCARD_ALL);
	return bg.sdr_copy;
}

/* the back buffer into the window, letterboxed to its shape: the rectangle
it fills */
static void bg_blit(unsigned short view, int letterbox[4])
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	unsigned long width = (unsigned long)bg.window_width, height;
	float x0, y0;

	bgfx_set_view_mode(view, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_frame_buffer(view, (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE);
	bgfx_set_view_rect(view, 0, 0, (uint16_t)bg.window_width, (uint16_t)bg.window_height, 0.0f, 1.0f);
	bgfx_set_view_clear(view, BGFX_CLEAR_COLOR, 0x000000ff, 1.0f, 0);
	bgfx_touch(view);
	if (!back_buffer || !BGFX_HANDLE_IS_VALID(bg.blit) || !BGFX_HANDLE_IS_VALID(bg.present_quad))
		return;
	height = (unsigned long)((unsigned long long)bg.window_width * back_buffer->pixel_height / back_buffer->pixel_width);
	if (height > (unsigned long)bg.window_height)
	{
		height = (unsigned long)bg.window_height;
		width = (unsigned long)((unsigned long long)bg.window_height * back_buffer->pixel_width / back_buffer->pixel_height);
	}
	letterbox[0] = (int)(bg.window_width - (int)width) / 2;
	letterbox[1] = (int)(bg.window_height - (int)height) / 2;
	letterbox[2] = (int)width;
	letterbox[3] = (int)height;
	x0 = -(float)width / bg.window_width;
	y0 = (float)height / bg.window_height;
	if (x0 != bg.present_quad_corner[0] || y0 != bg.present_quad_corner[1])
	{
		unsigned char corners[4 * BG_VERTEX_BYTES];

		bg_quad_corners(corners, x0, y0);
		bgfx_update_dynamic_vertex_buffer(bg.present_quad, 0, bgfx_copy(corners, sizeof(corners)));
		bg.present_quad_corner[0] = x0;
		bg.present_quad_corner[1] = y0;
	}
	bgfx_set_dynamic_vertex_buffer(0, bg.present_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], back_buffer->texture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP, 0);
	bg_output_encoding_set();
	bg_output_gamma_set(TRUE);
	if (config_boolean("display.crt_filter") && BGFX_HANDLE_IS_VALID(bg.crt))
	{
		/* (Theseus's "Classic" preset) */
		float parameters[3][4] =
		{
			{ 0.5f, 0.4f, 0.3f, 0.3f },
			{ 0.15f, 0.2f, 1.0f, 1.05f },
			{ (float)SDL_GetTicks() / 1000.0f, (float)width, (float)height, 0.0f },
		};
		int index;

		for (index = 0; index < 3; index++)
			bgfx_set_uniform(bg.crt_parameters[index], parameters[index], 1);
		bgfx_submit(view, bg.crt, 0, BGFX_DISCARD_ALL);
		return;
	}
	bgfx_submit(view, bg.blit, 0, BGFX_DISCARD_ALL);
}

/* the loading screen's picture (loading_screen.c's, made by the CPU at the
Xbox's 640 by 480, its top row first) over the whole back buffer, as
OpenGL's halo_draw_picture puts it there: as large as the back buffer holds
it at its own shape, centered, black around it. Without it, bgfx showed a
black loading screen with its sounds playing (game issue #2614). Two views
of their own: the back buffer cleared, then the picture drawn into its
rectangle; the game's next draw starts another (bg_view_set) */
static void bg_draw_picture(const unsigned char *rgba, long width, long height)
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	bgfx_frame_buffer_handle_t framebuffer;
	unsigned short rect[4];
	long fit_width, fit_height;

	if (!back_buffer || !BGFX_HANDLE_IS_VALID(back_buffer->texture) || !BGFX_HANDLE_IS_VALID(bg.copy) ||
		!BGFX_HANDLE_IS_VALID(bg.full_quad) || width > 4096 || height > 4096)
		return;
	if (!BGFX_HANDLE_IS_VALID(bg.picture) || bg.picture_width != width || bg.picture_height != height)
	{
		if (BGFX_HANDLE_IS_VALID(bg.picture))
			bgfx_destroy_texture(bg.picture);
		bg.picture = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
		bg.picture_width = width;
		bg.picture_height = height;
		if (!BGFX_HANDLE_IS_VALID(bg.picture))
		{
			bg_log_once("no texture for the loading screen's picture");
			return;
		}
	}
	bgfx_update_texture_2d(bg.picture, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height,
		bgfx_copy(rgba, (uint32_t)(width * height * 4)), UINT16_MAX);
	framebuffer = bg_framebuffer_get(back_buffer, NULL);
	if (!BGFX_HANDLE_IS_VALID(framebuffer))
		return;
	back_buffer->last_rendered = device.frame + 1;
	back_buffer->written = ++bg.write_serial;
	back_buffer->fresh = FALSE;
	/* (the whole back buffer black) */
	rect[0] = rect[1] = 0;
	rect[2] = (unsigned short)back_buffer->pixel_width;
	rect[3] = (unsigned short)back_buffer->pixel_height;
	bg_view_set(framebuffer, rect, TRUE);
	bgfx_set_view_clear(bg.view, BGFX_CLEAR_COLOR, 0x000000ff, 1.0f, 0);
	bgfx_touch(bg.view);
	bg.view_used = TRUE;
	/* (the picture, kept to its shape) */
	fit_width = (long)back_buffer->pixel_width;
	fit_height = (long)((long long)back_buffer->pixel_width * height / width);
	if (fit_height > (long)back_buffer->pixel_height)
	{
		fit_height = (long)back_buffer->pixel_height;
		fit_width = (long)((long long)back_buffer->pixel_height * width / height);
	}
	if (fit_width <= 0 || fit_height <= 0)
		return;
	rect[0] = (unsigned short)(((long)back_buffer->pixel_width - fit_width) / 2);
	rect[1] = (unsigned short)(((long)back_buffer->pixel_height - fit_height) / 2);
	rect[2] = (unsigned short)fit_width;
	rect[3] = (unsigned short)fit_height;
	bg_view_set(framebuffer, rect, TRUE);
	bgfx_set_vertex_buffer(0, bg.full_quad, 0, 4);
	bgfx_set_texture(0, bg.samplers[0], bg.picture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_PT_TRISTRIP |
		(back_buffer->samples > 1 ? BGFX_STATE_MSAA : 0), 0);
	bgfx_submit(bg.view, bg.copy, 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
}

/* ---------- the overlay (ui_overlay.c), over the picture at the window's
resolution: its vertices and atlas as ui_overlay.c makes them, its shaders
in the translators' dialect (in window pixels from the top, as Metal's
fragment coordinates are) */

/* (its inputs at locations 0 to 4, with no gap: bgfx's Vulkan renderer takes
an unused location in the container's list (bg_vulkan_container's 0xffff)
for instance data, and gives each such one a stand-in input after the
layout's own, at locations 5 on, which landed on the texture coordinates'
10 and 11 when they were there: every shape and glyph lost its texture
coordinates, and the setup screen on bgfx showed only its shapes' left
edges. The texture coordinates are bgfx's tangent and bitangent slots, as
xgpu_bgfx_overlay_draw's layout gives them) */
static const char bg_overlay_vertex_source[] =
	"layout(location = 0) in vec2 a_position;\n"
	"layout(location = 2) in vec2 a_tangent;\n"
	"layout(location = 1) in vec4 a_normal;\n"
	"layout(location = 3) in vec2 a_bitangent;\n"
	"layout(location = 4) in vec4 a_color0;\n"
	"uniform vec2 scale;\n"
	"out vec4 xT0;\n"
	"out vec4 xT1;\n"
	"out vec4 xT2;\n"
	"out vec4 xD0;\n"
	"void main()\n"
	"{\n"
	"\txT0 = vec4(a_tangent, 0.0, 0.0);\n"
	"\txT1 = a_normal;\n"
	"\txT2 = vec4(a_bitangent, 0.0, 0.0);\n"
	"\txD0 = a_color0;\n"
	"\tgl_Position = vec4(a_position * scale - vec2(1.0, -1.0), 0.0, 1.0);\n"
	"}\n";

static const char bg_overlay_fragment_source[] =
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xD0;\n"
	"uniform sampler2D atlas;\n"
	"uniform sampler2DArray icons;\n"
	"uniform sampler2D picture;\n"
	"uniform sampler2D plasma;\n"
	"uniform sampler2D medals;\n"
	"uniform vec4 plasma_shift;\n"
	"uniform vec4 plasma_thread;\n"
	"uniform vec4 cutouts[4];\n"
	"uniform vec4 cellwall_parameters[3];\n"
	/* (display.hdr's, as the blit's: the overlay's color encoded for the
	HDR10 swap chain) */
	"uniform vec4 output_encoding;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	UI_OVERLAY_CELLWALL_GLSL
	XGPU_PQ_ENCODE_GLSL
	"vec4 overlay_color()\n"
	"{\n"
	"\tfloat alpha;\n"
	"\tvec2 p = gl_FragCoord.xy;\n"
	"\tfor (int i = 0; i < 4; i++)\n"
	"\t\tif (p.x >= cutouts[i].x && p.y >= cutouts[i].y && p.x < cutouts[i].z && p.y < cutouts[i].w)\n"
	"\t\t\tdiscard;\n"
	/* (the cellwall: ui_overlay.c's) */
	"\tif (xT2.x < -5.5)\n"
	"\t{\n"
	"\t\treturn cellwall(xT0.xy, cellwall_parameters[0], cellwall_parameters[1], cellwall_parameters[2],\n"
	"\t\t\txD0);\n"
	"\t}\n"
	/* (a medal: ui_overlay.c's) */
	"\tif (xT2.x < -4.5)\n"
	"\t{\n"
	"\t\tvec4 texel = texture(medals, xT0.xy);\n"
	"\t\treturn vec4(texel.rgb / max(texel.a, 0.001), texel.a) * xD0;\n"
	"\t}\n"
	/* (the plasma: ui_overlay.c's) */
	"\tif (xT2.x < -3.5)\n"
	"\t{\n"
	"\t\tfloat r = abs(xT2.y);\n"
	"\t\tvec2 q = abs(xT1.xy) - xT1.zw + vec2(r);\n"
	"\t\tfloat d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
	"\t\tvec4 t0 = texture(plasma, xT0.xy);\n"
	"\t\tvec4 t1 = texture(plasma, xT0.xy * plasma_shift.z + plasma_shift.xy);\n"
	"\t\tfloat a0 = t0.a * dot(t0.rgb, vec3(0.3333));\n"
	"\t\tfloat a1 = t1.a * dot(t1.rgb, vec3(0.3333));\n"
	UI_OVERLAY_MENU_PLASMA_GLSL("xT2", "xD0")
	"\t\tfloat thread = pow(clamp(1.0 - abs(a0 - a1) * 3.0, 0.0, 1.0), 8.0);\n"
	"\t\tvec3 color = xD0.rgb * (0.8 + 0.6 * a0 * a1) + plasma_thread.rgb * thread * 0.18;\n"
	"\t\treturn vec4(color, xD0.a * clamp(0.5 - d, 0.0, 1.0) * (0.92 + 0.08 * thread));\n"
	"\t}\n"
	"\tif (xT2.x < -2.5)\n"
	"\t\treturn texture(picture, xT0.xy) * xD0;\n"
	"\tif (xT2.x < -1.5)\n"
	"\t{\n"
	"\t\tvec4 texel = texture(icons, vec3(xT0.xy, xT1.x));\n"
	"\t\treturn vec4(texel.rgb / max(texel.a, 0.001), texel.a) * xD0;\n"
	"\t}\n"
	"\tif (xT0.x >= 0.0)\n"
	"\t\talpha = texture(atlas, xT0.xy).r;\n"
	"\telse\n"
	"\t{\n"
	"\t\tvec2 q = abs(xT1.xy) - xT1.zw + vec2(xT2.x);\n"
	"\t\tfloat d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - xT2.x;\n"
	"\t\talpha = clamp(0.5 - d, 0.0, 1.0);\n"
	"\t\tif (xT2.y > 0.0)\n"
	"\t\t\talpha *= clamp(d + xT2.y + 0.5, 0.0, 1.0);\n"
	"\t}\n"
	"\treturn vec4(xD0.rgb, xD0.a * alpha);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec4 color = overlay_color();\n"
	"\tif (output_encoding.x > 0.5)\n"
	"\t\tcolor.rgb = pq_encode(color.rgb, output_encoding);\n"
	"\tfragment_color = color;\n"
	"}\n";

/* the overlay's textures and program let go (what bg_overlay_prepare made
before one of them failed, #1081: nothing of a half-made overlay is kept or
bound) */
static void bg_overlay_release(void)
{
	bgfx_texture_handle_t *textures[5] = { &bg.overlay_atlas, &bg.overlay_icons, &bg.overlay_picture,
		&bg.overlay_plasma, &bg.overlay_medals };
	int index;

	for (index = 0; index < 5; index++)
	{
		if (BGFX_HANDLE_IS_VALID(*textures[index]))
			bgfx_destroy_texture(*textures[index]);
		*textures[index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	}
	if (BGFX_HANDLE_IS_VALID(bg.overlay))
		bgfx_destroy_program(bg.overlay);
	bg.overlay = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.overlay_medals_ready = FALSE;
}

/* a texture of the overlay's replaced by a new one: the old one stays,
and is still what the overlay binds, when the new one cannot be made
(#1081: never an invalid handle bound) */
static BOOL bg_overlay_replace(bgfx_texture_handle_t *texture, bgfx_texture_handle_t replacement)
{
	if (!BGFX_HANDLE_IS_VALID(replacement))
		return FALSE;
	if (BGFX_HANDLE_IS_VALID(*texture))
		bgfx_destroy_texture(*texture);
	*texture = replacement;
	return TRUE;
}

static BOOL bg_overlay_prepare(int atlas_size, const unsigned char *icons, int icon_size, int icon_count)
{
	struct bg_shader *vertex, *fragment;
	static const char *const samplers[5] = { "atlas", "icons", "picture", "plasma", "medals" };
	int index;

	if (BGFX_HANDLE_IS_VALID(bg.overlay))
		return TRUE;
	/* (one that failed is tried again a little later, not given up on for
	the session: #2028) */
	if (bg.overlay_failed && bg.frame < bg.overlay_retry_frame)
		return FALSE;
	bg.overlay_failed = TRUE;
	bg.overlay_retry_frame = bg.frame + BG_RETRY_FRAMES;
	bg.overlay_atlas = bg.overlay_icons = bg.overlay_picture = bg.overlay_plasma = bg.overlay_medals =
		(bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	/* (its uniforms before its shaders, which Vulkan's finds them by; made
	once, the retries keep them) */
	if (!bg.overlay_uniforms_made)
	{
		bg.overlay_uniforms[0] = bgfx_create_uniform("scale_v4", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.overlay_uniforms[1] = bgfx_create_uniform("cutouts", BGFX_UNIFORM_TYPE_VEC4, 4);
		bg.overlay_uniforms[2] = bgfx_create_uniform("plasma_shift", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.overlay_uniforms[3] = bgfx_create_uniform("plasma_thread", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.overlay_uniforms[4] = bgfx_create_uniform("cellwall_parameters", BGFX_UNIFORM_TYPE_VEC4, 3);
		for (index = 0; index < 5; index++)
			bg.overlay_samplers[index] = bgfx_create_uniform(samplers[index], BGFX_UNIFORM_TYPE_SAMPLER, 1);
		bg.overlay_uniforms_made = TRUE;
	}
	vertex = bg_shader_get(bg_overlay_vertex_source, FALSE, 0, "overlay vertex", TRUE);
	fragment = bg_shader_get(bg_overlay_fragment_source, TRUE, 0, "overlay pixel", TRUE);
	if (vertex->failed || fragment->failed)
		return FALSE;
	bg.overlay = bgfx_create_program(vertex->shader, fragment->shader, false);
	bgfx_vertex_layout_begin(&bg.overlay_layout, BGFX_RENDERER_TYPE_NOOP);
	bgfx_vertex_layout_add(&bg.overlay_layout, BGFX_ATTRIB_POSITION, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	/* (the texture coordinates in the tangent and bitangent slots: locations
	2 and 3, bg_overlay_vertex_source) */
	bgfx_vertex_layout_add(&bg.overlay_layout, BGFX_ATTRIB_TANGENT, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_add(&bg.overlay_layout, BGFX_ATTRIB_NORMAL, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_add(&bg.overlay_layout, BGFX_ATTRIB_BITANGENT, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_add(&bg.overlay_layout, BGFX_ATTRIB_COLOR0, 4, BGFX_ATTRIB_TYPE_UINT8, true, false);
	bgfx_vertex_layout_end(&bg.overlay_layout);
	bg.overlay_atlas = bgfx_create_texture_2d((uint16_t)atlas_size, (uint16_t)atlas_size, false, 1,
		BGFX_TEXTURE_FORMAT_R8, BGFX_TEXTURE_NONE, NULL, 0);
	/* (a new texture's texels are undefined: all of the atlas goes up) */
	bg.overlay_dirty_top = 0;
	bg.overlay_dirty_bottom = atlas_size;
	/* (the icons, a layer each, premultiplied, with smaller levels for
	small prompts) */
	bg.overlay_icons = bgfx_create_texture_2d((uint16_t)icon_size, (uint16_t)icon_size, true, (uint16_t)icon_count,
		BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE, NULL, 0);
	if (!BGFX_HANDLE_IS_VALID(bg.overlay) || !BGFX_HANDLE_IS_VALID(bg.overlay_atlas) ||
		!BGFX_HANDLE_IS_VALID(bg.overlay_icons))
	{
		platform_log("bgfx: the overlay's textures cannot be made; tried again in a moment");
		bg_overlay_release();
		return FALSE;
	}
	for (index = 0; index < icon_count && icons; index++)
	{
		unsigned long width = (unsigned long)icon_size, height = (unsigned long)icon_size;
		unsigned char *level = malloc(width * height * 4);
		int mip = 0;

		if (!level)
			break;
		memcpy(level, icons + (size_t)index * icon_size * icon_size * 4, width * height * 4);
		for (;;)
		{
			unsigned char *next;

			bgfx_update_texture_2d(bg.overlay_icons, (uint16_t)index, (uint8_t)mip, 0, 0, (uint16_t)width,
				(uint16_t)height, bgfx_copy(level, (uint32_t)(width * height * 4)), UINT16_MAX);
			if (width == 1 && height == 1)
				break;
			next = malloc((width > 1 ? width / 2 : 1) * (height > 1 ? height / 2 : 1) * 4);
			if (!next)
				break;
			bg_downsample(level, width, height, next);
			free(level);
			level = next;
			width = width > 1 ? width / 2 : 1;
			height = height > 1 ? height / 2 : 1;
			mip++;
		}
		free(level);
	}
	{
		static const unsigned char zero[4] = { 0, 0, 0, 0 };

		bg.overlay_picture = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE,
			bgfx_copy(zero, 4), 0);
		bg.overlay_plasma = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE,
			bgfx_copy(zero, 4), 0);
		bg.overlay_medals = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE,
			bgfx_copy(zero, 4), 0);
		/* (every texture the overlay binds, or none of it: the stand-ins too) */
		if (!BGFX_HANDLE_IS_VALID(bg.overlay_picture) || !BGFX_HANDLE_IS_VALID(bg.overlay_plasma) ||
			!BGFX_HANDLE_IS_VALID(bg.overlay_medals))
		{
			platform_log("bgfx: the overlay's textures cannot be made; tried again in a moment");
			bg_overlay_release();
			return FALSE;
		}
	}
	bg.overlay_failed = FALSE;
	return TRUE;
}

int xgpu_bgfx_overlay_draw(const void *vertices, int count, int vertex_bytes, const unsigned char *atlas, int atlas_size,
	int dirty_top, int dirty_bottom, const unsigned char *icons, int icon_size, int icon_count,
	const unsigned char *picture, int picture_width, int picture_height, int picture_serial,
	const unsigned char *plasma, int plasma_width, int plasma_height, int plasma_serial, const float plasma_shift[8],
	const float cellwall[12], const unsigned char *medals, int medals_width, int medals_height, int medals_serial,
	const float cutouts[4][4], int window_width, int window_height)
{
	bgfx_transient_vertex_buffer_t buffer;
	float scale[4];

	/* (the rows ui_overlay.c wrote this frame, kept until they go up: it
	forgets them once this returns, drawn or not, and a glyph never sent
	drew whatever its texels held before, lines and boxes beside the
	letters, #825) */
	if (dirty_bottom > dirty_top)
	{
		if (bg.overlay_dirty_bottom <= bg.overlay_dirty_top)
		{
			bg.overlay_dirty_top = dirty_top;
			bg.overlay_dirty_bottom = dirty_bottom;
		}
		else
		{
			if (dirty_top < bg.overlay_dirty_top)
				bg.overlay_dirty_top = dirty_top;
			if (dirty_bottom > bg.overlay_dirty_bottom)
				bg.overlay_dirty_bottom = dirty_bottom;
		}
	}
	if (!bg.ready || !count || !atlas || !bg_overlay_prepare(atlas_size, icons, icon_size, icon_count) ||
		vertex_bytes != (int)bg.overlay_layout.stride ||
		bgfx_get_avail_transient_vertex_buffer((uint32_t)count, &bg.overlay_layout) < (uint32_t)count)
		return bg.overlay_medals_ready && bg.overlay_medals_serial == medals_serial;
	if (bg.overlay_dirty_bottom > bg.overlay_dirty_top)
	{
		bgfx_update_texture_2d(bg.overlay_atlas, 0, 0, 0, (uint16_t)bg.overlay_dirty_top, (uint16_t)atlas_size,
			(uint16_t)(bg.overlay_dirty_bottom - bg.overlay_dirty_top),
			bgfx_copy(atlas + (size_t)bg.overlay_dirty_top * atlas_size,
				(uint32_t)((bg.overlay_dirty_bottom - bg.overlay_dirty_top) * atlas_size)),
			UINT16_MAX);
		bg.overlay_dirty_top = bg.overlay_dirty_bottom = 0;
	}
	if (picture && picture_serial != bg.overlay_picture_serial)
	{
		bg_overlay_replace(&bg.overlay_picture, bgfx_create_texture_2d((uint16_t)picture_width,
			(uint16_t)picture_height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE,
			bgfx_copy(picture, (uint32_t)(picture_width * picture_height * 4)), 0));
		bg.overlay_picture_serial = picture_serial;
	}
	/* (the plasma's noise map, while a plasma is drawn: the Guide's) */
	if (plasma && plasma_serial != bg.overlay_plasma_serial)
	{
		bg_overlay_replace(&bg.overlay_plasma, bgfx_create_texture_2d((uint16_t)plasma_width,
			(uint16_t)plasma_height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE,
			bgfx_copy(plasma, (uint32_t)(plasma_width * plasma_height * 4)), 0));
		bg.overlay_plasma_serial = plasma_serial;
	}
	/* (the medals' atlas, once a medal is drawn, and again when the mods'
	icons in it change: with smaller levels, as the icons have) */
	if (medals && (!bg.overlay_medals_ready || bg.overlay_medals_serial != medals_serial) && medals_width > 0 &&
		medals_height > 0)
	{
		unsigned long width = (unsigned long)medals_width, height = (unsigned long)medals_height;
		unsigned char *level = malloc(width * height * 4);
		int mip = 0;

		bg.overlay_medals_ready = TRUE;
		bg.overlay_medals_serial = medals_serial;
		/* (the stand-in stays bound if the atlas cannot be made: the medals
		then draw blank, and nothing binds an invalid handle) */
		if (!bg_overlay_replace(&bg.overlay_medals, bgfx_create_texture_2d((uint16_t)medals_width,
			(uint16_t)medals_height, true, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_NONE, NULL, 0)))
		{
			platform_log("bgfx: the medals' atlas cannot be made; medals are not drawn");
			free(level);
			level = NULL;
		}
		if (level)
			memcpy(level, medals, width * height * 4);
		while (level)
		{
			unsigned char *next;

			bgfx_update_texture_2d(bg.overlay_medals, 0, (uint8_t)mip, 0, 0, (uint16_t)width, (uint16_t)height,
				bgfx_copy(level, (uint32_t)(width * height * 4)), UINT16_MAX);
			if (width == 1 && height == 1)
				break;
			next = malloc((width > 1 ? width / 2 : 1) * (height > 1 ? height / 2 : 1) * 4);
			if (next)
				bg_downsample(level, width, height, next);
			free(level);
			level = next;
			width = width > 1 ? width / 2 : 1;
			height = height > 1 ? height / 2 : 1;
			mip++;
		}
		free(level);
	}
	bgfx_alloc_transient_vertex_buffer(&buffer, (uint32_t)count, &bg.overlay_layout);
	memcpy(buffer.data, vertices, (size_t)count * (size_t)vertex_bytes);
	scale[0] = 2.0f / (float)window_width;
	scale[1] = -2.0f / (float)window_height;
	scale[2] = scale[3] = 0.0f;
	bgfx_set_uniform(bg.overlay_uniforms[0], scale, 1);
	bgfx_set_uniform(bg.overlay_uniforms[1], cutouts, 4);
	bgfx_set_uniform(bg.overlay_uniforms[2], plasma_shift, 1);
	bgfx_set_uniform(bg.overlay_uniforms[3], plasma_shift + 4, 1);
	bgfx_set_uniform(bg.overlay_uniforms[4], cellwall, 3);
	bg_output_encoding_set();
	bgfx_set_texture(0, bg.overlay_samplers[0], bg.overlay_atlas, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_texture(1, bg.overlay_samplers[1], bg.overlay_icons, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_texture(2, bg.overlay_samplers[2], bg.overlay_picture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_texture(3, bg.overlay_samplers[3], bg.overlay_plasma, BGFX_SAMPLER_NONE);
	bgfx_set_texture(4, bg.overlay_samplers[4], bg.overlay_medals, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_transient_vertex_buffer(0, &buffer, 0, (uint32_t)count);
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA,
		BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA), 0);
	bgfx_submit(bg.present_view, bg.overlay, 0, BGFX_DISCARD_ALL);
	return bg.overlay_medals_ready && bg.overlay_medals_serial == medals_serial;
}

static void bg_callback_screen_shot(bgfx_callback_interface_t *self, const char *path, uint32_t width,
	uint32_t height, uint32_t pitch, bgfx_texture_format_t format, const void *data, uint32_t size, bool flip);

/* ---------- a bgfx start that did not get going

Each start of a bgfx backend other than Metal (Vulkan; Direct3D 11 and 12 on
Windows; bgfx's OpenGL) is made with a note in the save root
(bgfx-<word>.starting) that the game takes away once its first map (the
main menu's, or the one a command line starts on) has drawn steadily:
BG_START_FRAMES frames in a row over BG_START_SECONDS at least, with no swap
chain made again in between (bg_frame_out, bg_steady). The setup screen's
frames never count for that. A start the player closes before then takes
it away too: from the game, once its own frames have been steady as long, a
loading screen's, the intro's (xgpu_bgfx_closing, game issue #1970); from
the setup screen, once the player has used it and it has drawn steadily
while shown (xgpu_bgfx_setup_closing, #2323); and the setup screen's own
restart (xgpu_bgfx_start_note_clear, #1665). A start that never showed a
steady picture leaves it whichever way it is closed (#1046).

A note still there at the next start says the last one crashed, hung or
looped before it got going: a driver that refused a pipeline, a GPU fault, a
swap chain that never presented (#1046) or that was made again and again
(#2206). That backend is written into a record (bgfx-failed.txt) and left
out of this start, which goes on to the next one (bg_initialize: on Windows
the one display.renderer names, then the rest of Direct3D 12, Vulkan and
Direct3D 11; Vulkan elsewhere; then bgfx's OpenGL, then the OpenGL path).
The first time, the next start tries it again with no question: one start
closed early (a crash elsewhere, the game killed, a player who quit too
soon) is no backend that doesn't work, and leaving it out for good after
one would move a player off a Vulkan that works (#2989). A note found again
before it got going leaves it out at later starts too
(bgfx_backend_order.h's bg_record_after_note), rather than looping again
every other start, and each of those starts asks again whether to try it
(platform_offer_renderer: Try again). Any write of display.renderer, a pick
on the RENDERER row of any renderer, OpenGL's included, takes the record
away (sdl_platform.c, config_renderer_written), and so does a record made
under another display.renderer than the game has now. A backend that gets
going is taken out of it.

The note is written before the backend is touched at all, and kept on the
disk (posix_sync) with the log's lines until BG_START_FRAMES steady frames
of the game's are out (platform_log_durable): a driver that hangs or resets the computer's
graphics as it starts leaves both behind it, rather than a restart losing
them. HALO_BGFX_START_NOTE=off leaves the notes and the record out (a test
of the renderer that quits early). */
#define BG_START_FRAMES 60
#define BG_START_SECONDS 5.0
/* the swap chains bgfx makes by itself this soon after one the game asked
for are not counted against the start (bg_swap_chain_check) */
#define BG_ASKED_GRACE 1.0
/* the swap chains bgfx may make that the game did not ask for before a
start's note goes (bg_swap_chain_check) */
#define BG_START_SWAP_CHAINS 30
/* a swap chain made again at the size and format it had two before (the
window or the display going back and forth): at BG_FLIPS of them within
BG_FLIP_SECONDS an HDR10 one gives way to SDR for the start, and at twice
as many the start ends (bg_swap_chain_flip) */
#define BG_FLIPS 12
#define BG_FLIP_SECONDS 10.0

const char *platform_save_root(void);
void platform_offer_renderer(const char *failed_name, const char *failed_word, int earlier);
int posix_sync(int descriptor);

static BOOL bg_start_note_wanted(void)
{
	const char *setting = getenv("HALO_BGFX_START_NOTE");

	return !(setting && strcmp(setting, "off") == 0);
}

static void bg_start_note_path(int backend, char *path, size_t size)
{
	snprintf(path, size, "%s/bgfx-%s.starting", platform_save_root(), bg_backend_words[backend]);
}

static void bg_failed_path(char *path, size_t size)
{
	snprintf(path, size, "%s/bgfx-failed.txt", platform_save_root());
}

/* the backend drawing now (bg_start's), or -1 (Metal, or none yet) */
static int bg_backend_now(void)
{
#ifdef __APPLE__
	return -1;
#else
	return bg_vulkan ? _bg_backend_vulkan : bg_d3d12 ? _bg_backend_d3d12 : bg_d3d11 ? _bg_backend_d3d11 :
		bg_gl ? _bg_backend_gl : -1;
#endif
}

/* the backends the record holds, each's place in it (bgfx_backend_order.h's
_bg_record_once or _bg_record_left_out). A record made under another
renderer setting than the one the game has now is dropped: the player
picked a renderer since */
static void bg_failed_read(int failed[NUMBER_OF_BG_BACKENDS])
{
	char path[1024], line[128], setting[96] = "";
	FILE *file;
	int backend, state;

	memset(failed, 0, NUMBER_OF_BG_BACKENDS * sizeof(*failed));
	bg_failed_path(path, sizeof(path));
	if ((file = fopen(path, "rb")) == NULL)
		return;
	while (fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = '\0';
		if (strncmp(line, "renderer ", 9) == 0)
			snprintf(setting, sizeof(setting), "%s", line + 9);
		else if ((state = bg_record_line(line, bg_backend_words, &backend)) != _bg_record_none)
			failed[backend] = state;
	}
	fclose(file);
	if (strcmp(setting, config_string("display.renderer")) != 0)
	{
		memset(failed, 0, NUMBER_OF_BG_BACKENDS * sizeof(*failed));
		remove(path);
		platform_log("bgfx: the renderer setting changed since a backend was left out, so each is tried again");
	}
}

/* the record written (on the disk at once: the start that follows may be
one that resets the computer's graphics), or taken away when it holds none */
static void bg_failed_write(const int failed[NUMBER_OF_BG_BACKENDS])
{
	char path[1024];
	FILE *file;
	int backend, count = 0;

	bg_failed_path(path, sizeof(path));
	for (backend = 0; backend < NUMBER_OF_BG_BACKENDS; backend++)
		count += failed[backend] ? 1 : 0;
	if (!count)
	{
		remove(path);
		return;
	}
	if ((file = fopen(path, "wb")) == NULL)
		return;
	fprintf(file, "renderer %s\n", config_string("display.renderer"));
	for (backend = 0; backend < NUMBER_OF_BG_BACKENDS; backend++)
	{
		if (failed[backend] != _bg_record_none)
			fprintf(file, "%s%s\n", failed[backend] == _bg_record_once ? "once " : "", bg_backend_words[backend]);
	}
	if (fflush(file) == 0)
		posix_sync(fileno(file));
	fclose(file);
}

/* a backend taken out of the record: it got going, or the player asked to
try it again */
static void bg_failed_forget(int backend)
{
	int failed[NUMBER_OF_BG_BACKENDS];

	if (backend < 0 || !bg_start_note_wanted())
		return;
	bg_failed_read(failed);
	if (failed[backend] == _bg_record_none)
		return;
	failed[backend] = _bg_record_none;
	bg_failed_write(failed);
}

/* the question's Try again (platform_offer_renderer): the backend of that
word is tried at the next start */
void xgpu_bgfx_try_again(const char *word)
{
	int backend;

	for (backend = 0; backend < NUMBER_OF_BG_BACKENDS; backend++)
	{
		if (strcmp(word, bg_backend_words[backend]) == 0)
		{
			bg_failed_forget(backend);
			platform_log("bgfx: %s is tried again at the next start", bg_backend_names[backend]);
		}
	}
}

/* the backend drawing now, for the question: its name and the value of
display.renderer that picks it */
void xgpu_bgfx_backend_now(const char **name, const char **setting)
{
	static const char *const settings[NUMBER_OF_BG_BACKENDS] = { "bgfx", "d3d11", "d3d12", "bgfx-gl" };
	int backend = bg_backend_now();

	*name = backend >= 0 ? bg_backend_names[backend] : "Metal";
	*setting = backend >= 0 ? settings[backend] : "bgfx";
}

/* whether the last start of a backend left its note (which is taken away) */
static BOOL bg_last_start_failed(int backend)
{
	char path[1024];
	FILE *file;

	bg_start_note_path(backend, path, sizeof(path));
	if ((file = fopen(path, "rb")) == NULL)
		return FALSE;
	fclose(file);
	remove(path);
	return TRUE;
}

static void bg_start_note(int backend)
{
	char path[1024];
	FILE *file;

	bg_start_note_path(backend, path, sizeof(path));
	if ((file = fopen(path, "wb")) != NULL)
	{
		fprintf(file, "bgfx's %s renderer is starting; the game's first steady frames remove this file.\n"
			"Found at a start, it means the last start closed, hung or looped before them, and that start goes "
			"without it.\n", bg_backend_names[backend]);
		/* (on the disk, not only handed to the system: a start that resets
		the computer's graphics may end in a restart) */
		if (fflush(file) == 0)
			posix_sync(fileno(file));
		fclose(file);
		bg_noted_backend = backend;
	}
}

/* the start's note taken away (the start got going, or it was closed on
purpose), and the log's lines handed to the system as before */
static BOOL bg_start_note_take_back(void)
{
	char path[1024];
	int backend = bg_noted_backend;

	platform_log_durable(FALSE);
	if (backend < 0)
		return FALSE;
	bg_noted_backend = -1;
	bg_start_note_path(backend, path, sizeof(path));
	return remove(path) == 0;
}

/* the setup screen starts the game again for the settings that need it
(launcher.c): the note goes, and the next start tries the backend again
(game issue #1665) */
void xgpu_bgfx_start_note_clear(void)
{
	int backend = bg_noted_backend;

	if (!BG_START_NOTED || !bg_start_note_wanted())
		return;
	if (bg_start_note_take_back())
		platform_log("bgfx: the setup screen closed this %s start itself, so the next start tries it again",
			bg_backend_names[backend]);
}

/* a steady stretch: frames in a row since a swap chain was last made, and
when the stretch began. Steady takes BG_START_FRAMES of them over at least
BG_START_SECONDS, so that a loop coming back every second or two never
counts as steady (bg_steady). Three of them: the game's frames
(bg_frame_out), the game's since its first map loaded, and the setup
screen's while its window is shown (xgpu_bgfx_launcher_frame) */
struct bg_steady_stretch
{
	unsigned long frames;
	double since;
};

static struct bg_steady_stretch bg_steady_game, bg_steady_map, bg_steady_setup;

static double bg_seconds_now(void)
{
	return (double)SDL_GetTicks() / 1000.0;
}

static void bg_steady_frame(struct bg_steady_stretch *stretch)
{
	if (!stretch->frames)
		stretch->since = bg_seconds_now();
	if (stretch->frames < ULONG_MAX)
		stretch->frames++;
}

static BOOL bg_steady(const struct bg_steady_stretch *stretch)
{
	return stretch->frames >= BG_START_FRAMES && bg_seconds_now() - stretch->since >= BG_START_SECONDS;
}

static void bg_swap_chain_made(void)
{
	bg_steady_game.frames = bg_steady_map.frames = bg_steady_setup.frames = 0;
}

/* a start that cannot get going ends here, its note left, so that the next
start goes without this backend. Only while the note is there: a start that
got going is never ended, the game in it may be a match (the callers give up
HDR10 then, and log) */
static void bg_start_end(const char *why)
{
	int backend = bg_noted_backend;

	platform_log_durable(TRUE);
#if !defined(__APPLE__) && !defined(HALO_ANDROID)
	if (BG_START_NOTED && bg_start_note_wanted())
	{
		platform_log("bgfx: %s: this start ends, and the next one goes without %s", why, bg_backend_names[backend]);
		/* (the map's vertex buffers line first: _Exit runs no exit handlers) */
		bg_vertex_map_at_exit();
		/* (at once: the note stays, and nothing more is asked of the driver) */
		_Exit(EXIT_FAILURE);
	}
#endif
	(void)backend;
	{
		static BOOL said;

		if (!said)
			platform_log("bgfx: %s", why);
		said = TRUE;
	}
}

/* a Vulkan start whose swap chain never settles (game issue #2206: on an
Intel Arc the game's window came and went on the taskbar and the screen
flashed black until the computer was restarted). bgfx makes the swap chain
again each time the driver says it is out of date or suboptimal, and nothing
else ends that. While the start's note is there, the swap chains bgfx made
past its first that the game did not ask for (bg_window_update's resets) are
counted, but for those within BG_ASKED_GRACE of one the game asked for (a
window being resized makes a few). Past BG_START_SWAP_CHAINS an HDR10 one
gives way to SDR for the start, and an SDR one then ends the start
(bg_start_end). Each frame, the game's and the setup screen's */
extern int bgfx_vk_swapchains_made;

static void bg_swap_chain_check(void)
{
	static int allowed, seen, say_at = 1;
	int unasked;

	if (!bg_vulkan)
		return;
	if (bgfx_vk_swapchains_made != seen)
	{
		seen = bgfx_vk_swapchains_made;
		bg_swap_chain_made();
	}
	unasked = bgfx_vk_swapchains_made - 1 - bg.swap_chains_asked - allowed;
	if (unasked > 0 && (!BG_START_NOTED || bg_seconds_now() - bg_asked_at < BG_ASKED_GRACE))
	{
		allowed += unasked;
		return;
	}
	/* (for a report: the driver kept asking for a new swap chain, which also
	keeps the first map from drawing steadily, so the note stays; #2989) */
	if (unasked >= say_at && unasked <= BG_START_SWAP_CHAINS)
	{
		platform_log("bgfx: Vulkan made the swap chain again by itself, %d times the game did not ask for before the "
			"first map drew steadily (more than %d end the start)", unasked, BG_START_SWAP_CHAINS);
		say_at = unasked < 10 ? 10 : unasked + 10;
	}
	if (unasked <= BG_START_SWAP_CHAINS)
		return;
	allowed += unasked;
	say_at = 1;
	platform_log_durable(TRUE);
	if (bg.swap_hdr10 && !bg.hdr10_refused)
	{
		platform_log("bgfx: Vulkan made the HDR10 swap chain again %d times that the game did not ask for (the driver "
			"keeps refusing it), so SDR for this start", unasked);
		bg.hdr10_refused = TRUE;
		return;
	}
	{
		char why[160];

		snprintf(why, sizeof(why), "Vulkan made the swap chain again %d times that the game did not ask for before "
			"the first map drew steadily (the driver keeps refusing it)", unasked);
		bg_start_end(why);
	}
}

/* the game asks for a swap chain (bg_window_update) at the size and format
it had two before, A to B and back to A: a display going back and forth,
which shows as the screen flashing black and the window coming and going
(game issue #2206, where Direct3D 11 did it as Vulkan had: an HDR display
switching in and out of HDR as the HDR10 swap chain comes and goes would).
The game asks for each of those swap chains, so bg_swap_chain_check never
counts them. A change of size alone counts only in a fullscreen window, as
a player resizing a window may go back and forth. At BG_FLIPS within
BG_FLIP_SECONDS an HDR10 swap chain gives way to SDR for the start; at twice
as many, while the start's note is there, the start ends (bg_start_end),
and after it only the log says so. FALSE once HDR10 was given up here (the
caller's hdr10 is then SDR) */
static BOOL bg_swap_chain_flip(int width, int height, BOOL hdr10)
{
	static int before[3] = { -1, -1, -1 };
	static int flips;
	static double since;
	double now = bg_seconds_now();
	BOOL flip = width == before[0] && height == before[1] && (int)hdr10 == before[2] &&
		(width != bg.window_width || height != bg.window_height || hdr10 != bg.swap_hdr10) &&
		(hdr10 != bg.swap_hdr10 || (SDL_GetWindowFlags(bg.window) & SDL_WINDOW_FULLSCREEN));

	before[0] = bg.window_width;
	before[1] = bg.window_height;
	before[2] = bg.swap_hdr10;
	if (!flip)
		return TRUE;
	if (now - since > BG_FLIP_SECONDS)
	{
		since = now;
		flips = 0;
	}
	if (++flips == BG_FLIPS && (hdr10 || bg.swap_hdr10) && !bg.hdr10_refused)
	{
		platform_log_durable(TRUE);
		platform_log("bgfx: the swap chain went back and forth %d times in %.0f s (%dx%d %s and %dx%d %s), so SDR "
			"for this start", flips, now - since, bg.window_width, bg.window_height, bg.swap_hdr10 ? "HDR10" : "SDR",
			width, height, hdr10 ? "HDR10" : "SDR");
		bg.hdr10_refused = TRUE;
		return FALSE;
	}
	if (flips >= BG_FLIPS * 2)
	{
		char why[160];

		snprintf(why, sizeof(why), "the swap chain went back and forth %d times in %.0f s (%dx%d and %dx%d)", flips,
			now - since, bg.window_width, bg.window_height, width, height);
		flips = 0;
		bg_start_end(why);
	}
	return TRUE;
}

/* a frame of the game's went out to the window: the note goes once the
first map has drawn steadily (bg_steady), and the backend leaves the
record */
static void bg_frame_out(void)
{
	bg_swap_chain_check();
	bg_steady_frame(&bg_steady_game);
	if (bg_map_seen)
		bg_steady_frame(&bg_steady_map);
#ifdef HALO_ANDROID
	/* (a driver archive's start got as far as drawing, as d3d8_vk.inl's) */
	if (bg_vulkan && bg_steady_game.frames == 30)
		platform_vk_driver_note_clear();
#endif
	if (!BG_START_NOTED)
		return;
	/* (frames are going out: the log's lines as before) */
	if (bg_steady_game.frames == BG_START_FRAMES)
		platform_log_durable(FALSE);
	if (bg_steady(&bg_steady_map))
	{
		int backend = bg_noted_backend;

		bg_start_note_take_back();
		bg_failed_forget(backend);
	}
}

/* the player closes the game (platform_exit_window_closed: the window's
close button, Quit, a quit signal read): a start whose game drew steadily,
before its first map did, was not one that didn't get going, and its note
goes (game issue #1970). A crash, a renderer that hung (the events are read
on the thread that presents, so one stuck in a frame never reads the close)
or a start closed sooner still leaves it; the setup screen's close is
xgpu_bgfx_setup_closing's */
void xgpu_bgfx_closing(void)
{
	int backend = bg_noted_backend;

	if (!BG_START_NOTED || !bg_start_note_wanted() || !bg_steady(&bg_steady_game))
		return;
	if (bg_start_note_take_back())
	{
		platform_log("bgfx: closed after %s drew steadily, so the next start tries it again", bg_backend_names[backend]);
		bg_failed_forget(backend);
	}
}

/* the setup screen closes the game (its QUIT, Welcome's QUIT, the window
closed: launcher.c), used: the player did something on it that changed
what it shows (focus moved, a screen or dialog opened, a setting changed),
which a quit or a stray click does not. A start whose setup screen drew
steadily while shown, and was moved through, is not one that didn't get
going (game issue #2323: a player who sent their logs from it and quit was
moved off Vulkan). One the player never used, or that never drew steadily,
still leaves its note: a window that shows no picture is closed that way
too (#1046) */
void xgpu_bgfx_setup_closing(int used)
{
	int backend = bg_noted_backend;

	if (!BG_START_NOTED || !bg_start_note_wanted())
		return;
	if (!used || !bg_steady(&bg_steady_setup))
	{
		platform_log("bgfx: the setup screen closed before it %s, so this %s start's note stays",
			used ? "drew steadily" : "was used", bg_backend_names[backend]);
		return;
	}
	if (bg_start_note_take_back())
	{
		platform_log("bgfx: the setup screen was used and closed after %s drew steadily, so the next start tries it "
			"again", bg_backend_names[backend]);
		bg_failed_forget(backend);
	}
}

/* the setup launcher's frame (launcher.c), before the game draws: bgfx
started (once; the device's start then finds it so), the window cleared to
color (0xRRGGBBAA) and the overlay's quads over it, in the picture's place
(x and y its lower left corner, as OpenGL's), and the window saved to
screenshot (a .bmp's path, or NULL). FALSE if bgfx does not start */
BOOL xgpu_bgfx_launcher_frame(unsigned int color, int x, int y, int width, int height, const char *screenshot)
{
	if (!bg.ready && !bg_initialize())
		return FALSE;
	bg_swap_chain_check();
	bg_window_update();
	/* (counted while the window is shown: frames a hidden, minimized or
	covered window takes were never seen) */
	if (SDL_GetWindowFlags(bg.window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED))
		bg_steady_setup.frames = 0;
	else
		bg_steady_frame(&bg_steady_setup);
	bgfx_set_view_frame_buffer(0, (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE);
	bgfx_set_view_rect(0, 0, 0, (uint16_t)bg.window_width, (uint16_t)bg.window_height, 0.0f, 1.0f);
	bgfx_set_view_clear(0, BGFX_CLEAR_COLOR, color, 1.0f, 0);
	bgfx_touch(0);
	bg.present_view = 0;
#ifdef HALO_GAME_BROWSER
	ui_overlay_present(x, y, width, height, bg.window_width, bg.window_height);
#endif
	if (screenshot && *screenshot)
		bgfx_request_screen_shot((bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, screenshot);
	bgfx_frame(BGFX_FRAME_NONE);
	/* (the game's first frame starts its views as bg_present leaves them) */
	bgfx_set_view_clear(0, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	return TRUE;
}

#ifdef __APPLE__
/* Metal's compiles (the bgfx patch, tools/bgfx-patches) */
struct bgfx_mtl_stats_t
{
	uint32_t libraries, pipelines;
	double library_seconds, pipeline_seconds;
	/* the slowest single compile of each since it was last set to 0 */
	double library_slowest, pipeline_slowest;
};
extern struct bgfx_mtl_stats_t bgfx_mtl_stats;
#endif

/* the GPU bgfx draws with, as its renderer names it (the bgfx patch,
tools/bgfx-patches) */
extern char bgfx_gpu_name[256];
/* whether bgfx's Vulkan renderer times each frame on the GPU (the bgfx patch
0004): only for debug.gpu_stats, which logs it. NVIDIA's driver crashed in
the frame's first timestamp on Windows (game issue #939), and nothing else
reads it */
extern int bgfx_vk_gpu_timer;
/* whether bgfx's texture read-backs (bg_read_texture) wait for the GPU at
once, as before the bgfx patch 0012, rather than being read at the end of the
next frame's submit: HALO_BGFX_READ_WAITS=1, to compare the two */
extern int bgfx_read_texture_waits;

/* this frame's shader and vertex work, for debug.gpu_stats's slow frames
(D3DDevice_Present, after the frame); the next frame's starts. Pipelines are
Metal's (its compile stats) or Vulkan's (bgfx's cache callbacks: the ones it
made this frame, how many it had the cache folder's data for, and how many
it wrote there); in bgfx_frame is the frame's submit, drawing and present */
static void bg_frame_account(char *text, size_t size)
{
	snprintf(text, size, "; bgfx: %lu shaders translated %.1f ms, %lu from disk %.1f ms, %lu programs, "
		"%u pipelines %.1f ms (%u from the cache folder, %u written), Metal %u libraries %.1f ms; "
		"vertices converted %.1f ms; in bgfx_frame %.1f ms",
		bg.account.translated, bg.account.translate_seconds * 1000.0, bg.account.loaded,
		bg.account.load_seconds * 1000.0, bg.account.programs, bg.account.pipelines,
		bg.account.pipeline_seconds * 1000.0, bg.account.pipelines_cached, bg.account.pipelines_written,
		bg.account.libraries, bg.account.library_seconds * 1000.0, bg.account.vertex_seconds * 1000.0,
		bg.account.frame_seconds * 1000.0);
	memset(&bg.account, 0, sizeof(bg.account));
}

/* with vsync off, whether this frame goes to the window. On Metal a
window's picture waits for the display (Metal hands out the next one only
once the display has taken one, about 3 behind), so frames faster than the
display draw the game but go to the window only as often as the display
shows them, leaving the game to run faster as the OpenGL path does. Vulkan
(its immediate or mailbox mode, tools/bgfx-patches/0007) and Direct3D 11
show a frame without waiting, so there every frame goes to the window, as
OpenGL's do: held to the display's rate, a frame that came a little early
was left out, and a frame limit at the refresh rate (display.max_fps 144 at
144 Hz) showed a frame twice a few times a second. A swap chain that waits
all the same (neither mode: bgfx falls back to the display's pace) is
noticed by its presents (bg_window_presented) and paced as Metal's.

Only presents that wait for the display count: each held half a frame of
the display or more and came a display's frame after the one before (within
a tenth), 30 in a row. A loading screen's frames, or a busy GPU's, take long
too but come at no such beat: once they made every later frame wait for the
display, on a computer whose window never did (#1367's log: V-Sync off,
no frame limit, and bgfx at the display's rate where OpenGL ran free). A
paced window is looked at again when a setting changes and every
BG_WINDOW_RECHECK seconds, but on the Mac, whose Metal always waits. */
static double bg_window_next, bg_window_last_end;
static BOOL bg_window_paced
#ifdef __APPLE__
	= TRUE
#endif
	;
/* presents in a row that waited for the display (bg_window_presented) */
static int bg_window_waits;
#define BG_WINDOW_WAITS_TO_PACE 30
#ifndef __APPLE__
#define BG_WINDOW_RECHECK 30.0
/* when the window was paced, and config_changes() then */
static double bg_window_paced_at;
static unsigned long bg_window_paced_changes;
#endif

/* the display's frame interval, in seconds: the refresh rate every
renderer's pacing reads (sdl_platform.c's, read again after a display
event or a second), so that a window moved to another display or a new
display mode is paced to it */
static double bg_display_interval(void)
{
	float refresh = platform_display_refresh_rate();

	return refresh > 0.0f ? 1.0 / refresh : 1.0 / 60.0;
}

static BOOL bg_window_due(void)
{
	double now, next = bg_window_next, interval;

	if (bg.reset_flags & BGFX_RESET_VSYNC)
		return TRUE;
	interval = bg_display_interval();
	if (!bg_window_paced)
		return TRUE;
	now = stats_seconds();
#ifndef __APPLE__
	if (config_changes() != bg_window_paced_changes || now - bg_window_paced_at >= BG_WINDOW_RECHECK)
	{
		/* (every frame to the window again, until its presents say) */
		bg_window_paced = FALSE;
		bg_window_waits = 0;
		bg_window_last_end = 0.0;
		return TRUE;
	}
#endif
	/* (a frame a little early goes too, rather than one left out and the one
	before shown twice: with display.max_fps at the refresh rate, 60 at 60
	Hz, the Mac's Metal showed 56 a second; its present waits the rest) */
	if (now < next - interval * 0.25)
		return FALSE;
	/* (a frame more than an interval late starts the count again) */
	bg_window_next = now - next > interval ? now + interval : next + interval;
	return TRUE;
}

/* after a frame went to the window: when it waited for the display, the
next goes an interval after the display took one (the display's own
timing, which the count above drifts from); unpaced, a swap chain whose
presents keep waiting for the display, at its beat, is paced from then on */
static void bg_window_presented(double start, double end)
{
	double interval, since;

	if (bg.reset_flags & BGFX_RESET_VSYNC)
		return;
	interval = bg_display_interval();
	since = bg_window_last_end > 0.0 ? end - bg_window_last_end : 0.0;
	bg_window_last_end = end;
	if (!bg_window_paced)
	{
		BOOL waited = end - start > interval * 0.5 && since > interval * 0.9 && since < interval * 1.1;

		bg_window_waits = waited ? bg_window_waits + 1 : 0;
		if (bg_window_waits >= BG_WINDOW_WAITS_TO_PACE)
		{
			platform_log("bgfx: the window waits for the display with V-Sync off (%d presents in a row, each "
				"%.1f ms apart at %.2f Hz), so frames go to it at the display's rate", bg_window_waits,
				since * 1000.0, 1.0 / interval);
			bg_window_paced = TRUE;
			bg_window_next = end + interval;
#ifndef __APPLE__
			bg_window_paced_at = end;
			bg_window_paced_changes = config_changes();
#endif
		}
		return;
	}
	if (end - start > interval * 0.25)
		bg_window_next = end + interval;
}

/* whether the window can't be seen (bg_present's pacing): SDL's flags, and
on macOS the window's occlusion as bgfx's Metal reads it, which SDL does
not always report */
/* (a renderer measurement: debug.frame_times is set, so a covered window's
frames are not paced to the display, as the OpenGL path's are not) */
static BOOL bg_measuring(void)
{
	static int measuring = -1;

	if (measuring < 0)
		measuring = *config_string("debug.frame_times") != 0 || *config_string("debug.frame_log") != 0;
	return measuring != 0;
}

static BOOL bg_window_hidden(void)
{
#ifdef __APPLE__
	int macos_window_occluded(void *window);

	if (macos_window_occluded(SDL_GetPointerProperty(SDL_GetWindowProperties(bg.window),
		SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL)))
		return TRUE;
#endif
	return (SDL_GetWindowFlags(bg.window) & (SDL_WINDOW_OCCLUDED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
}

#ifdef HALO_CAPTURE
/* (the path bgfx is asked for a player's screenshot by, which its callback
knows as no file's) */
static const char bg_shot_path[] = "capture:screenshot";

/* a player's screenshot: the window as this frame shows it, the overlay's
screens, DELTA and the toasts on the picture, asked of bgfx (letterbox: the
picture's part of the window, from its top left, never empty: bg_present
keeps the ask until a frame has one) */
static void bg_shot_start(const int letterbox[4])
{
	memcpy(bg.shot_crop, letterbox, sizeof(bg.shot_crop));
	bgfx_request_screen_shot((bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, bg_shot_path);
	bg.shot_pending = TRUE;
	bg.shot_frames = 0;
}

/* bgfx's screenshot of the window (bg_callback_screen_shot, as bgfx_frame
draws): the picture's part copied out, its rows from the top */
static void bg_shot_taken(uint32_t width, uint32_t height, uint32_t pitch, bgfx_texture_format_t format,
	const void *data, bool flip)
{
	long x = bg.shot_crop[0], y = bg.shot_crop[1], crop_width = bg.shot_crop[2], crop_height = bg.shot_crop[3];
	long row;
	unsigned char *pixels;

	if (!bg.shot_pending || bg.shot_pixels)
		return;
	if (format != BGFX_TEXTURE_FORMAT_BGRA8 && format != BGFX_TEXTURE_FORMAT_RGBA8)
	{
		platform_log("screenshot: the window's format (%d) is not one a screenshot can be made of", (int)format);
		return;
	}
	/* (the window may have changed size since the ask) */
	if (x < 0 || y < 0 || x + crop_width > (long)width || y + crop_height > (long)height)
	{
		x = y = 0;
		crop_width = (long)width;
		crop_height = (long)height;
	}
	pixels = malloc((size_t)crop_width * (size_t)crop_height * 4);
	if (!pixels)
		return;
	for (row = 0; row < crop_height; row++)
	{
		long source = flip ? (long)height - 1 - (y + row) : y + row;

		memcpy(pixels + row * crop_width * 4, (const unsigned char *)data + source * (long)pitch + x * 4,
			(size_t)crop_width * 4);
	}
	bg.shot_pixels = pixels;
	bg.shot_width = crop_width;
	bg.shot_height = crop_height;
	bg.shot_bgra = format == BGFX_TEXTURE_FORMAT_BGRA8;
}

#endif
#ifdef HALO_CAPTURE
/* a clip's frame, when one is due and a buffer is free (0 free, 1 being
read, 2 lent) */
static void bg_clip_start(void)
{
	struct bg_target *back_buffer = bg_target_get(&device.back_buffer);
	long width, height;
	double time;
	int index;

	for (index = 0; index < 3; index++)
	{
		if (bg.clip[index].state == 2 && __atomic_load_n(&bg.clip[index].released, __ATOMIC_ACQUIRE))
			bg.clip[index].state = 0;
	}
	if (!back_buffer || !capture_clip_frame_due((long)back_buffer->pixel_width, (long)back_buffer->pixel_height,
		&width, &height, &time))
	{
		return;
	}
	for (index = 0; index < 3 && bg.clip[index].state; index++)
		;
	if (index == 3)
		return;
	if (!BGFX_HANDLE_IS_VALID(bg.clip[index].texture) || bg.clip[index].width != back_buffer->pixel_width ||
		bg.clip[index].height != back_buffer->pixel_height)
	{
		if (BGFX_HANDLE_IS_VALID(bg.clip[index].texture))
			bgfx_destroy_texture(bg.clip[index].texture);
		bg.clip[index].width = back_buffer->pixel_width;
		bg.clip[index].height = back_buffer->pixel_height;
		bg.clip[index].texture = bgfx_create_texture_2d((uint16_t)bg.clip[index].width,
			(uint16_t)bg.clip[index].height, false, 1, BGFX_TEXTURE_FORMAT_BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
		free(bg.clip[index].pixels);
		bg.clip[index].pixels = malloc(bg.clip[index].width * bg.clip[index].height * 4);
	}
	if (!bg.clip[index].pixels || !BGFX_HANDLE_IS_VALID(bg.clip[index].texture))
		return;
	bg_blit_2d(bg.present_view, bg.clip[index].texture, 0, bg_sdr_source(back_buffer), (uint16_t)bg.clip[index].width,
		(uint16_t)bg.clip[index].height);
	bg.clip[index].ready = bg_read_texture(bg.clip[index].texture, bg.clip[index].pixels);
	bg.clip[index].time = time;
	bg.clip[index].state = 1;
}

/* the frames bgfx has filled, oldest first, lent to the encoder */
static void bg_clip_finish(uint32_t frame_number)
{
	for (;;)
	{
		int index, oldest = -1;

		for (index = 0; index < 3; index++)
		{
			if (bg.clip[index].state == 1 && (oldest < 0 || bg.clip[index].time < bg.clip[oldest].time))
				oldest = index;
		}
		if (oldest < 0 || frame_number < bg.clip[oldest].ready)
			return;
		bg.clip[oldest].state = capture_clip_frame_lend(bg.clip[oldest].pixels, (long)bg.clip[oldest].width,
			(long)bg.clip[oldest].height, (long)bg.clip[oldest].width * 4, TRUE, bg.clip[oldest].time,
			&bg.clip[oldest].released) ? 2 : 0;
	}
}

#endif

/* the back buffer copied into the capture texture and read back (the
debug captures', and a player's shot on an HDR10 window): TRUE once asked,
bg.capture_ready the frame it is ready */
static BOOL bg_capture_frame(struct bg_target *back_buffer)
{
	bgfx_texture_handle_t source;

	if (!BGFX_HANDLE_IS_VALID(bg.capture) || bg.capture_width != back_buffer->pixel_width ||
		bg.capture_height != back_buffer->pixel_height)
	{
		if (BGFX_HANDLE_IS_VALID(bg.capture))
			bgfx_destroy_texture(bg.capture);
		bg.capture_width = back_buffer->pixel_width;
		bg.capture_height = back_buffer->pixel_height;
		bg.capture = bgfx_create_texture_2d((uint16_t)bg.capture_width, (uint16_t)bg.capture_height, false, 1,
			BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
		free(bg.capture_pixels);
		bg.capture_pixels = malloc(bg.capture_width * bg.capture_height * 4);
	}
	if (!bg.capture_pixels || !BGFX_HANDLE_IS_VALID(bg.capture))
		return FALSE;
	source = bg_sdr_source(back_buffer);
	if (!BGFX_HANDLE_IS_VALID(source))
		return FALSE;
	bg_blit_2d(bg.present_view, bg.capture, 0, source, (uint16_t)bg.capture_width, (uint16_t)bg.capture_height);
	bg.capture_ready = bg_read_texture(bg.capture, bg.capture_pixels);
	bg.capture_pending = TRUE;
	return TRUE;
}

static void bg_telemetry_settings(void);

/* the start's line (debug.bgfx_telemetry): the build, the renderer and GPU,
the driver where it is known (Vulkan's name for it; the system's version on
the Mac, whose Metal driver comes with it), the window and how its frames
are shown */
static void bg_telemetry_start(int width, int height)
{
	const bgfx_caps_t *caps = bgfx_get_caps();
	SDL_WindowFlags flags = SDL_GetWindowFlags(bg.window);
	const char *mode = !(flags & SDL_WINDOW_FULLSCREEN) ? "windowed" :
		SDL_GetWindowFullscreenMode(bg.window) ? "fullscreen" : "borderless";
	int present = platform_present_mode();
	char driver[220];

	bg_telemetry.on = config_boolean("debug.bgfx_telemetry");
	if (!bg_telemetry.on || bg_telemetry.started)
		return;
	bg_telemetry.started = TRUE;
	snprintf(driver, sizeof(driver), "%s", *bg_telemetry.driver ? bg_telemetry.driver : "not reported");
#ifdef __APPLE__
	{
		char version[64];
		size_t size = sizeof(version);

		if (sysctlbyname("kern.osproductversion", version, &size, NULL, 0) == 0)
			snprintf(driver, sizeof(driver), "macOS %.*s's", (int)strnlen(version, sizeof(version)), version);
	}
#endif
	platform_log("bgfx telemetry: %s", build_identity());
	platform_log("bgfx telemetry: renderer bgfx %s on %s (vendor %04x, device %04x), driver %s",
		bgfx_get_renderer_name(bgfx_get_renderer_type()), *bgfx_gpu_name ? bgfx_gpu_name : "an unnamed GPU",
		(unsigned)caps->vendorId, (unsigned)caps->deviceId, driver);
	platform_log("bgfx telemetry: window %dx%d pixels, %s, display %.2f Hz; present %s, display.max_fps %ld, "
		"smooth motion %s", width, height, mode, (double)platform_display_refresh_rate(),
		present == PLATFORM_PRESENT_IMMEDIATE ? "immediate (V-Sync off)" :
		present == PLATFORM_PRESENT_ADAPTIVE ? "adaptive (V-Sync, late frames at once)" : "V-Sync",
		config_integer("display.max_fps"), halo_interpolation_enabled() ? "on" : "off");
	bg_telemetry_settings();
}

/* the settings that change what bgfx draws, as they are in effect (the
setting where it is all bgfx was asked for, then what it got): display.
anti_aliasing (multisampling's samples here, which bg_screen_samples may
lower to the GPU's; FXAA in SMAA's place and no supersampling on Android, as
d3d8_gl.c's table has it), display.anisotropic_filtering (at most the
GPU's, where Vulkan says) and display.shadow_resolution. A line at the start
and each minute they have changed since (bg_telemetry_frame), so that a
tester's log shows what a setting did on their GPU */
static void bg_telemetry_settings(void)
{
	char anti_alias[64], anisotropy[64], text[sizeof(bg_telemetry.settings)];
	long shadow = 128 * halo_shadow_map_scale();
	int mode = anti_aliasing(), level = bgfx_max_anisotropy;
	const char *setting = anti_aliasing_values[anti_aliasing_value].name;

	if (mode == _anti_aliasing_msaa)
	{
		int samples = bg_screen_samples();

		if (samples > 1)
			snprintf(anti_alias, sizeof(anti_alias), "%s (%dx)", setting, samples);
		else
			snprintf(anti_alias, sizeof(anti_alias), "%s (none here)", setting);
	}
	else if (mode == _anti_aliasing_fxaa || mode == _anti_aliasing_smaa)
	{
		int set = mode == _anti_aliasing_smaa;

		snprintf(anti_alias, sizeof(anti_alias), "%s (%s%s)", setting, set ? "SMAA" : "FXAA",
			bg.anti_alias_tried[set] && !bg.anti_alias_ready[set] ? ", whose programs did not build" : "");
	}
	else if (mode == _anti_aliasing_ssaa)
		snprintf(anti_alias, sizeof(anti_alias), "%s (2x supersampling)", setting);
	else
		snprintf(anti_alias, sizeof(anti_alias), "%s%s", setting, strcmp(setting, "off") ? " (none here)" : "");
	if (!level)
		snprintf(anisotropy, sizeof(anisotropy), "off");
	else if (!bg_telemetry.anisotropy_known)
		snprintf(anisotropy, sizeof(anisotropy), "%dx", level);
	else if (bg_telemetry.anisotropy < 2.0f)
		snprintf(anisotropy, sizeof(anisotropy), "%dx asked (none: the GPU has none)", level);
	else
		snprintf(anisotropy, sizeof(anisotropy), "%dx (the GPU's most %.0fx)",
			(float)level > bg_telemetry.anisotropy ? (int)bg_telemetry.anisotropy : level,
			(double)bg_telemetry.anisotropy);
	snprintf(text, sizeof(text), "anti-aliasing %s, anisotropic filtering %s, shadow maps %ldx%ld", anti_alias,
		anisotropy, shadow, shadow);
	if (!strcmp(text, bg_telemetry.settings))
		return;
	snprintf(bg_telemetry.settings, sizeof(bg_telemetry.settings), "%s", text);
	platform_log("bgfx telemetry: settings: %s", text);
}

/* each frame (bg_present, after bgfx_frame): its time since the one before,
and each minute the counts, the frame times and the compiles, which then
start again */
static void bg_telemetry_frame(double now)
{
	char counts[600], map[64];

	if (!bg_telemetry.on)
		return;
	if (bg_telemetry.last_frame > 0.0)
		bgfx_telemetry_frame(&bg_telemetry.frames, (now - bg_telemetry.last_frame) * 1000.0);
	bg_telemetry.last_frame = now;
	if (!bgfx_telemetry_due(now, &bg_telemetry.next, BG_TELEMETRY_PERIOD))
		return;
	pthread_mutex_lock(&bg_jobs.lock);
	snprintf(map, sizeof(map), "%s", *bg_telemetry.map ? bg_telemetry.map : "none yet");
	pthread_mutex_unlock(&bg_jobs.lock);
	bg_telemetry_counts(counts, sizeof(counts));
	bg_telemetry_settings();
	platform_log("bgfx telemetry: handles: %s", counts);
	platform_log("bgfx telemetry: vertex cache: %lu ranges kept (%lu converted in place), %lu MB; %lu made, %lu let go "
		"and %lu converted again in the last %.0f s; at most %u vertex buffers and %u dynamic ones at once",
		bg.vertex_kept, bg.vertex_dynamic, bg.vertex_cache_bytes >> 20, bg.minute_vertex_made,
		bg.minute_vertex_dropped, bg.minute_vertex_updated, BG_TELEMETRY_PERIOD, bg_vertex_map.minute_most,
		bg_vertex_map.minute_dynamic_most);
	bg.minute_vertex_made = bg.minute_vertex_dropped = bg.minute_vertex_updated = 0;
	bg_vertex_map.minute_most = bg_vertex_map.minute_dynamic_most = 0;
	platform_log("bgfx telemetry: frames: %lu in the last %.0f s on %s, min %.2f avg %.2f p99 %.2f max %.2f ms, "
		"%lu of %.0f ms or more", bg_telemetry.frames.count, BG_TELEMETRY_PERIOD, map, bg_telemetry.frames.min_ms,
		bgfx_telemetry_frames_average(&bg_telemetry.frames),
		bgfx_telemetry_frames_percentile(&bg_telemetry.frames, 99.0), bg_telemetry.frames.max_ms,
		bg_telemetry.frames.hitches, BGFX_TELEMETRY_HITCH_MS);
#ifdef __APPLE__
	/* (the slowest single compiles since the last minute's: the bgfx
	patch's, started again here; bgfx draws on this thread) */
	bg_telemetry.metal_libraries.slowest_ms = bgfx_mtl_stats.library_slowest * 1000.0;
	bg_telemetry.metal_pipelines.slowest_ms = bgfx_mtl_stats.pipeline_slowest * 1000.0;
	bgfx_mtl_stats.library_slowest = bgfx_mtl_stats.pipeline_slowest = 0.0;
	platform_log("bgfx telemetry: compiles: %lu shaders %.0f ms (slowest %.1f ms), Metal %lu libraries %.0f ms "
		"(slowest %.1f ms), %lu pipelines %.0f ms (slowest %.1f ms)", bg_telemetry.shaders.count,
		bg_telemetry.shaders.total_ms, bg_telemetry.shaders.slowest_ms, bg_telemetry.metal_libraries.count,
		bg_telemetry.metal_libraries.total_ms, bg_telemetry.metal_libraries.slowest_ms,
		bg_telemetry.metal_pipelines.count, bg_telemetry.metal_pipelines.total_ms,
		bg_telemetry.metal_pipelines.slowest_ms);
#else
	platform_log("bgfx telemetry: compiles: %lu shaders %.0f ms (slowest %.1f ms), %lu %s pipelines %.0f ms "
		"(slowest %.1f ms)", bg_telemetry.shaders.count, bg_telemetry.shaders.total_ms,
		bg_telemetry.shaders.slowest_ms, bg_telemetry.vulkan_pipelines.count, bg_vulkan ? "Vulkan" : "timed",
		bg_telemetry.vulkan_pipelines.total_ms, bg_telemetry.vulkan_pipelines.slowest_ms);
#endif
	bgfx_telemetry_frames_reset(&bg_telemetry.frames);
	memset(&bg_telemetry.shaders, 0, sizeof(bg_telemetry.shaders));
	memset(&bg_telemetry.vulkan_pipelines, 0, sizeof(bg_telemetry.vulkan_pipelines));
	memset(&bg_telemetry.metal_libraries, 0, sizeof(bg_telemetry.metal_libraries));
	memset(&bg_telemetry.metal_pipelines, 0, sizeof(bg_telemetry.metal_pipelines));
}

#ifndef HALO_CONSOLE_NO_GPU_TRACE
#ifdef __APPLE__
/* (port/macos/src/macos_video.c) */
int macos_metal_capture_start(void *device, const char *path, char *why, unsigned long size);
void macos_metal_capture_stop(void);
#endif

/* the draw list's frame (d3d8_gl.c's tracing section): at its start (phase
0), its end once bgfx has drawn it (1), and the next frame's end (2), when
bgfx has its times. bgfx's own times for each view (BGFX_DEBUG_PROFILER, on
for those frames; the GPU's where the renderer times views, Vulkan with
debug.gpu_stats only), and with debug.gpu_capture on Metal the frame
captured for Xcode, beside the list (.gputrace) */
static void bg_draw_list_frame(int phase)
{
#ifdef __APPLE__
	static BOOL capturing;
#endif
	const bgfx_stats_t *stats;
	uint16_t index;

	if (phase == 0)
	{
		bgfx_set_debug(BGFX_DEBUG_PROFILER, (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, 0);
#ifdef __APPLE__
		if (!bg_vulkan && config_boolean("debug.gpu_capture"))
		{
			char path[1100], why[256] = "";
			const char *dot = strrchr(draw_list.path, '.');

			snprintf(path, sizeof(path), "%.*s.gputrace", dot ? (int)(dot - draw_list.path) : (int)strlen(draw_list.path),
				draw_list.path);
			capturing = macos_metal_capture_start(bgfx_get_internal_data()->context, path, why, sizeof(why));
			fprintf(draw_list.file, "# bgfx capture: %s%s\n", capturing ? path : "not made: ", capturing ? "" : why);
		}
#endif
		return;
	}
	if (phase == 1)
	{
#ifdef __APPLE__
		if (capturing)
			macos_metal_capture_stop();
		capturing = FALSE;
#endif
		return;
	}
	stats = bgfx_get_stats();
	fprintf(draw_list.file, "# bgfx frame: %u draws, %u views, cpu %.3f ms, gpu %.3f ms\n", stats->numDraw,
		(unsigned)stats->numViewStats, stats->cpuTimerFreq ? (double)(stats->cpuTimeEnd - stats->cpuTimeBegin) * 1000.0 /
		(double)stats->cpuTimerFreq : 0.0, stats->gpuTimerFreq ? (double)(stats->gpuTimeEnd - stats->gpuTimeBegin) *
		1000.0 / (double)stats->gpuTimerFreq : 0.0);
	for (index = 0; index < stats->numViewStats; index++)
	{
		const bgfx_view_stats_t *view = &stats->viewStats[index];
		static const char *const types[] = { "blit", "compute", "draw" };

		/* (the GPU's only where the renderer times views; a view has one
		for each kind of work in it) */
		fprintf(draw_list.file, "# bgfx view %u %s: cpu %.3f ms", (unsigned)view->view,
			(unsigned)view->type < 3 ? types[view->type] : "?", stats->cpuTimerFreq ?
			(double)(view->cpuTimeEnd - view->cpuTimeBegin) * 1000.0 / (double)stats->cpuTimerFreq : 0.0);
		if (view->gpuFrameNum && stats->gpuTimerFreq)
			fprintf(draw_list.file, ", gpu %.3f ms", (double)(view->gpuTimeEnd - view->gpuTimeBegin) * 1000.0 /
				(double)stats->gpuTimerFreq);
		fprintf(draw_list.file, "\n");
	}
	bgfx_set_debug(BGFX_DEBUG_NONE, (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, 0);
}
#endif

static void bg_present(void)
{
	double frame_start, frame_end;
	uint32_t frame_number;
	BOOL window;
	static long screenshot_every = -1;
	int letterbox[4] = { 0, 0, 0, 0 };

	if (screenshot_every < 0)
		screenshot_every = *config_string("debug.screenshot_directory") ? config_integer("debug.screenshot_every") : 0;
	bg_warm();
	/* (the view before the present's is the SDR copy's: bg_sdr_source) */
	bg.present_view = (unsigned short)(bg.view + 2);
	if ((window = bg_window_due()) != FALSE)
	{
		bg_blit(bg.present_view, letterbox);
#ifdef HALO_GAME_BROWSER
		/* the overlay's screens, over the picture at the window's resolution
		(ui_overlay.c; its y from the window's bottom, as OpenGL's) */
		ui_overlay_present(letterbox[0], bg.window_height - (letterbox[1] + letterbox[3]), letterbox[2], letterbox[3],
			bg.window_width, bg.window_height);
#endif
	}
	/* (debug.test_input's shot too, as the window: xinput_sdl.c) */
	if (test_screenshot_requested && *config_string("debug.screenshot_directory"))
	{
		char path[512];

		test_screenshot_requested = FALSE;
		snprintf(path, sizeof(path), "%s/window%05lu.bmp", config_string("debug.screenshot_directory"), device.frame);
		bgfx_request_screen_shot((bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, path);
	}
	if (screenshot_every > 0 && device.frame % (unsigned long)screenshot_every == 0)
	{
		char path[512];

		/* the game's frame, as the OpenGL path's (frameNNNNN.bmp: copied from
		the back buffer and read back once the GPU has it), or with
		debug.screenshot_window the window as shown (windowNNNNN.bmp) */
		struct bg_target *back_buffer = bg_target_get(&device.back_buffer);

		if (config_boolean("debug.screenshot_window") || !back_buffer || bg.capture_pending)
		{
			snprintf(path, sizeof(path), "%s/window%05lu.bmp", config_string("debug.screenshot_directory"), device.frame);
			bgfx_request_screen_shot((bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE, path);
		}
		else if (bg_capture_frame(back_buffer))
		{
			snprintf(bg.capture_path, sizeof(bg.capture_path), "%s/frame%05lu.bmp",
				config_string("debug.screenshot_directory"), device.frame);
			bg.capture_for_shot = FALSE;
		}
	}
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (a test's named shot, "@shot NAME": the game's frame as NAME_NNNNN.bmp,
	as the OpenGL path writes it; asked again next frame while another
	read-back is under way) */
	{
		extern char halo_screenshot_name[64];
		struct bg_target *back_buffer = bg_target_get(&device.back_buffer);

		if (halo_screenshot_name[0] && *config_string("debug.screenshot_directory") && back_buffer &&
			!bg.capture_pending && bg_capture_frame(back_buffer))
		{
			snprintf(bg.capture_path, sizeof(bg.capture_path), "%s/%s_%05lu.bmp",
				config_string("debug.screenshot_directory"), halo_screenshot_name, device.frame);
			bg.capture_for_shot = FALSE;
			halo_screenshot_name[0] = 0;
		}
	}
#endif
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	/* (Halo 3's own front end, h3_front_scene.inc: its background level's frame as drawn, without the overlay, read back
	once a shot to be shown again as a still while the menus come back - asked for only there; asked again next frame
	while another read-back is under way) */
	{
		int h3_front_frame_wanted(void);
		struct bg_target *back_buffer = bg_target_get(&device.back_buffer);

		if (back_buffer && !bg.capture_pending && h3_front_frame_wanted() && bg_capture_frame(back_buffer))
		{
			bg.capture_for_shot = FALSE;
			bg.capture_for_menu = TRUE;
		}
	}
#endif
#ifdef HALO_CAPTURE
	/* (a player's screenshot: the window as shown, so only a frame that
	goes to it with a picture, which bg_blit leaves out of a minimized
	window's; the ask waits for one that does) */
	if (window && letterbox[2] > 0 && letterbox[3] > 0 && !bg.shot_pending && capture_screenshot_take())
	{
		struct bg_target *back_buffer = bg_target_get(&device.back_buffer);

		/* (an HDR10 window cannot be read as 8 bits: the shot is the game's
		frame, read back as the debug captures are, without the overlay) */
		if (bg.swap_hdr10 && back_buffer && !bg.capture_pending && bg_capture_frame(back_buffer))
		{
			bg.capture_for_shot = TRUE;
			bg.shot_pending = TRUE;
			bg.shot_frames = 0;
		}
		else
			bg_shot_start(letterbox);
	}
	bg_clip_start();
#endif
	frame_start = stats_seconds();
	{
#ifdef __APPLE__
		struct bgfx_mtl_stats_t before = bgfx_mtl_stats;
#endif

		frame_number = bgfx_frame(BGFX_FRAME_NONE);
		if (debug_settings.statistics)
			bg_msaa_frame();
		bg_frame_out();
		if (draw_hash_enabled())
			bg_rd_hash_present();
#ifdef HALO_SHADER_PREP
		if (bg.warm_reset_pending && bg.warm_frame != bg.frame)
		{
			bgfx_view_id_t view;

			for (view = BG_WARM_VIEW; view < BG_WARM_VIEW + 16; view++)
				bgfx_reset_view(view);
			bg.warm_reset_pending = FALSE;
		}
#endif
		if (bg.hdr_probe_pending && frame_number >= bg.hdr_probe_ready)
			bg_hdr_probe_read();
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		bg_h3_frame_number(frame_number);
#endif
#ifdef __APPLE__
		bg.account.libraries += bgfx_mtl_stats.libraries - before.libraries;
		bg.account.pipelines += bgfx_mtl_stats.pipelines - before.pipelines;
		bg.pipelines_made += bgfx_mtl_stats.pipelines - before.pipelines;
		bg.account.library_seconds += bgfx_mtl_stats.library_seconds - before.library_seconds;
		bg.account.pipeline_seconds += bgfx_mtl_stats.pipeline_seconds - before.pipeline_seconds;
		bgfx_telemetry_compiles_add(&bg_telemetry.metal_libraries, bgfx_mtl_stats.libraries - before.libraries,
			(bgfx_mtl_stats.library_seconds - before.library_seconds) * 1000.0, 0.0);
		bgfx_telemetry_compiles_add(&bg_telemetry.metal_pipelines, bgfx_mtl_stats.pipelines - before.pipelines,
			(bgfx_mtl_stats.pipeline_seconds - before.pipeline_seconds) * 1000.0, 0.0);
		/* (the map's line, bg_pipelines_log) */
		bg_pipelines.made += bgfx_mtl_stats.pipelines - before.pipelines;
		bg_pipelines.frame_made += bgfx_mtl_stats.pipelines - before.pipelines;
		bg_pipelines.seconds += bgfx_mtl_stats.pipeline_seconds - before.pipeline_seconds;
		bg_pipelines.frame_seconds += bgfx_mtl_stats.pipeline_seconds - before.pipeline_seconds;
		if (bgfx_mtl_stats.pipeline_slowest > bg_pipelines.worst)
			bg_pipelines.worst = bgfx_mtl_stats.pipeline_slowest;
#endif
	}
	frame_end = stats_seconds();
	bg.stat_frame_wait += frame_end - frame_start;
	bg_vertex_map_frame();
	bg_telemetry_frame(frame_end);
	bg.account.frame_seconds += frame_end - frame_start;
	if (bg_pipelines.frame_made)
	{
		bg_pipelines.frames++;
		bg_pipelines.frames_seconds += frame_end - frame_start;
	}
	bg_pipelines_frame_end();
	if (window)
	{
		bg_window_presented(frame_start, frame_end);
		stats_log_frame_shown();
	}
	/* (a covered or minimized window: bgfx shows nothing then, so nothing
	waits for the display, and the game would run as fast as it can; the
	frames are paced to the display's rate here instead) */
	if (bg_window_hidden() && !bg_measuring())
	{
		static double hidden_next;
		double interval = bg_display_interval(), now = stats_seconds();

		if (hidden_next > now && hidden_next - now <= interval)
			SDL_DelayNS((Uint64)((hidden_next - now) * 1e9));
		hidden_next = (hidden_next > now ? hidden_next : now) + interval;
	}
	if (frame_number >= bg.capture_ready && bg.capture_pending)
	{
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		if (bg.capture_for_menu)
		{
			void h3_front_frame_taken(unsigned char const *pixels, long width, long height, int bgra);

			h3_front_frame_taken(bg.capture_pixels, (long)bg.capture_width, (long)bg.capture_height, TRUE);
			bg.capture_pending = FALSE;
			bg.capture_for_menu = FALSE;
		}
		else
		{
#endif
#ifdef HALO_CAPTURE
		if (bg.capture_for_shot)
		{
			/* (the player's shot: the frame's pixels, which capture.c takes) */
			unsigned char *pixels = malloc(bg.capture_width * bg.capture_height * 4);

			if (pixels && !bg.shot_pixels)
			{
				memcpy(pixels, bg.capture_pixels, bg.capture_width * bg.capture_height * 4);
				bg.shot_pixels = pixels;
				bg.shot_width = (long)bg.capture_width;
				bg.shot_height = (long)bg.capture_height;
				bg.shot_bgra = TRUE;
			}
			else
				free(pixels);
		}
		else
#endif
		bg_callback_screen_shot(NULL, bg.capture_path, (uint32_t)bg.capture_width, (uint32_t)bg.capture_height,
			(uint32_t)(bg.capture_width * 4), BGFX_TEXTURE_FORMAT_BGRA8, bg.capture_pixels,
			(uint32_t)(bg.capture_width * bg.capture_height * 4), false);
		bg.capture_pending = FALSE;
		bg.capture_for_shot = FALSE;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		}
#endif
	}
#ifdef HALO_CAPTURE
	if (bg.shot_pending && bg.shot_pixels)
	{
		/* (the pixels are capture.c's now: the next gets new ones) */
		capture_screenshot_submit(bg.shot_pixels, bg.shot_width, bg.shot_height, bg.shot_width * 4, bg.shot_bgra,
			FALSE);
		bg.shot_pixels = NULL;
		bg.shot_pending = FALSE;
	}
	else if (bg.shot_pending && ++bg.shot_frames > 8)
	{
		/* (bgfx draws as each frame is submitted, so it comes with the
		frame; a window it could not read never does) */
		platform_log("screenshot: the renderer gave no picture");
		capture_notice("Screenshot not saved", "The renderer gave no picture");
		bg.shot_pending = FALSE;
	}
	bg_clip_finish(frame_number);
#endif
	/* (this frame's buffers made and let go, the cache's trim at the last
	present's end among them) */
	if (bg_churn.frame_made || bg_churn.frame_freed)
	{
		bg_churn.frames_with++;
		if (bg_churn.frame_made + bg_churn.frame_freed > bg_churn.peak)
			bg_churn.peak = bg_churn.frame_made + bg_churn.frame_freed;
		bg_churn.made += bg_churn.frame_made;
		bg_churn.freed += bg_churn.frame_freed;
		bg_churn.frame_made = bg_churn.frame_freed = 0;
	}
	if (debug_settings.statistics && device.frame % 60 == 0)
	{
		const bgfx_stats_t *stats = bgfx_get_stats();
		double gpu = stats->gpuTimerFreq ? (double)(stats->gpuTimeEnd - stats->gpuTimeBegin) * 1000.0 /
			(double)stats->gpuTimerFreq : 0.0;
		double cpu = stats->cpuTimerFreq ? (double)stats->cpuTimeFrame * 1000.0 / (double)stats->cpuTimerFreq : 0.0;

		platform_log("bgfx frame %lu: %lu draws, %lu skipped (%lu for transient room), %lu past the transient room, "
			"%u views, %lu KB uniforms (%lu KB set); "
			"GPU %.2f ms, frame %.2f ms; %lu visibility tests, %lu seen, %lu waited; in bgfx_frame %.2f ms; vertices %lu cached, %lu streamed, "
			"cache %lu MB, %lu ranges kept (%lu made, %lu let go, %lu converted again in place), %u vertex buffers, "
			"%u dynamic; %lu pipelines since the map's first frame; vertex and index buffers %lu made, %lu let go "
			"(in %lu frames, at most %lu in one); vertex pool %lu pages, %lu ranges past it", device.frame, bg.drawn / 60, bg.skipped / 60, bg.stat_starved / 60, bg.stat_overflow / 60,
			(unsigned)bg.present_view + 1, bg.uniform_bytes / 1024, bg.uniform_set_bytes / 1024, gpu, cpu, bg.stat_tests / 60, bg.stat_seen / 60,
			bg.stat_waited / 60, bg.stat_frame_wait * 1000.0 / 60.0, bg.stat_cached_vertices / 60,
			bg.stat_streamed_vertices / 60, bg.vertex_cache_bytes >> 20, bg.vertex_kept, bg.stat_vertex_made,
			bg.stat_vertex_dropped, bg.stat_vertex_updated, (unsigned)stats->numVertexBuffers,
			(unsigned)stats->numDynamicVertexBuffers, bg.pipelines_made - bg.pipelines_at_map, bg_churn.made,
			bg_churn.freed, bg_churn.frames_with, bg_churn.peak, bg_vpool.page_count, bg_vpool.stat_own);
		bg_vpool.stat_own = 0;
		bg_churn.made = bg_churn.freed = bg_churn.frames_with = bg_churn.peak = 0;
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
		bg_view_stats_log();
#endif
		if (bg_msaa.resolves)
			platform_log("bgfx frame %lu: multisampled targets resolved %.1f times a frame (%.1f targets, the most "
				"in a frame %lu)", device.frame, bg_msaa.resolves / 60.0, bg_msaa.targets / 60.0, bg_msaa.most);
		bg_msaa.resolves = bg_msaa.targets = bg_msaa.most = 0;
		bg.stat_vertex_made = bg.stat_vertex_dropped = bg.stat_vertex_updated = 0;
		bg.stat_frame_wait = 0.0;
		bg.stat_cached_vertices = bg.stat_streamed_vertices = 0;
		bg.drawn = bg.skipped = bg.stat_starved = bg.stat_overflow = bg.stat_tests = bg.stat_seen = bg.stat_waited = 0;
	}
	platform_video_swap();
	bg_window_update();
	/* (the map's first frame drawn through every shader: what it drew and
	left out, and the pipelines made in play counted from here) */
	if (bg.enumerate_drawn || bg.enumerate_skipped || bg.enumerate_repeats)
	{
		platform_log("bgfx: the pass through every shader drew %lu draws, left out %lu that repeated a pipeline "
			"and %lu for room", bg.enumerate_drawn, bg.enumerate_repeats, bg.enumerate_skipped);
		bg.enumerate_drawn = bg.enumerate_skipped = bg.enumerate_repeats = 0;
		bg.pipelines_at_map = bg.pipelines_made;
	}
	/* the next frame's */
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	bg_view_frame_end();
	bg_vertex_budget_grow();
#endif
	bg.vertex_now = stats_seconds();
	bg.vertex_evictions = 0;
	bg_pool_frame();
	if (bg.frame % 60 == 0)
		bg_vertex_cache_trim();
	bg.frame++;
	bg.uniform_bytes = 0;
	bg.uniform_set_bytes = 0;
	bg.transient_bytes = 0;
	bg.view = 0;
	bg.view_used = FALSE;
	/* (a new frame's first draw sets them all) */
	bg_uniforms_sent.valid = FALSE;
	bgfx_set_view_mode(0, BGFX_VIEW_MODE_SEQUENTIAL);
	bgfx_set_view_clear(0, BGFX_CLEAR_NONE, 0, 1.0f, 0);
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	bg_sun_frame_end();
#endif
}

/* ---------- bgfx's callbacks: its errors to the log, screenshots as BMP */

static void bg_callback_fatal(bgfx_callback_interface_t *self, const char *file, uint16_t line, bgfx_fatal_t code,
	const char *text)
{
	(void)self;
	platform_log("bgfx: fatal %d at %s:%u: %s", (int)code, file, (unsigned)line, text);
	if (code != BGFX_FATAL_DEBUG_CHECK)
		abort();
}

static void bg_callback_trace(bgfx_callback_interface_t *self, const char *file, uint16_t line, const char *format,
	va_list arguments)
{
	(void)self;
	(void)file;
	(void)line;
	(void)format;
	(void)arguments;
}

static void bg_callback_profiler_begin(bgfx_callback_interface_t *self, const char *name, uint32_t abgr,
	const char *file, uint16_t line)
{
	(void)self, (void)name, (void)abgr, (void)file, (void)line;
}

static void bg_callback_profiler_end(bgfx_callback_interface_t *self)
{
	(void)self;
}

/* bgfx's own cache: Vulkan's pipelines (each draw state's, made the first
time it is drawn, a hitch of tens of milliseconds on some drivers), kept
beside the shaders as <hash>.pipeline so that the next run makes them from
what the driver made the last time. The driver checks the data is its own
(the device's and the driver's versions are in it) and makes the pipeline
from scratch when it is not. */
/* the pipelines read from the cache folder this run, by their data's hash:
bgfx hands each back to be written once it has made it, and when the
driver made it from that data, that is the same data again. Writing it
anyway was a file made and renamed for every pipeline a run first drew
with, in its frame (on Windows, where a new file is scanned, a few
milliseconds each) */
#define BG_PIPELINE_READ_BUCKETS 512

struct bg_pipeline_read
{
	struct bg_pipeline_read *next;
	uint64_t id;
	uint32_t size;
	Uint64 check;
};

static struct bg_pipeline_read *bg_pipelines_read[BG_PIPELINE_READ_BUCKETS];

static struct bg_pipeline_read *bg_pipeline_read_find(uint64_t id, BOOL add)
{
	struct bg_pipeline_read **bucket = &bg_pipelines_read[id % BG_PIPELINE_READ_BUCKETS], *entry;

	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->id == id)
			return entry;
	}
	if (add && (entry = calloc(1, sizeof(*entry))) != NULL)
	{
		entry->id = id;
		entry->next = *bucket;
		*bucket = entry;
	}
	return entry;
}

static void bg_pipeline_path(char *path, size_t size, uint64_t id)
{
	snprintf(path, size, "%s/%016llx.pipeline", bg_jobs.folder, (unsigned long long)id);
}

static uint32_t bg_callback_cache_read_size(bgfx_callback_interface_t *self, uint64_t id)
{
	char path[1100];
	SDL_PathInfo info;

	(void)self;
	/* (a pipeline bgfx is about to make: bg_pipelines. bgfx reads the
	cache for all of a frame's new pipelines, makes them all, then writes
	each: the time runs from the first read to the last write) */
	if (bg_pipelines.started <= 0.0)
		bg_pipelines.started = stats_seconds();
	bg_pipelines.made++;
	bg_pipelines.frame_made++;
	bg.account.pipelines++;
	bg.pipelines_made++;
	if (!*bg_jobs.folder)
		return 0;
	bg_pipeline_path(path, sizeof(path), id);
	return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE && info.size < (64U << 20) ?
		(uint32_t)info.size : 0;
}

static bool bg_callback_cache_read(bgfx_callback_interface_t *self, uint64_t id, void *data, uint32_t size)
{
	char path[1100];
	FILE *file;
	bool read;

	(void)self;
	if (!*bg_jobs.folder)
		return false;
	bg_pipeline_path(path, sizeof(path), id);
	if (!(file = fopen(path, "rb")))
		return false;
	read = fread(data, 1, size, file) == size;
	fclose(file);
	if (read)
	{
		struct bg_pipeline_read *entry = bg_pipeline_read_find(id, TRUE);

		bg_cache_touch(path);
		if (entry)
		{
			entry->size = size;
			entry->check = bg_hash(data, size, 14695981039346656037ULL);
		}
		bg_pipelines.cached++;
		bg.account.pipelines_cached++;
	}
	return read;
}

/* a pipeline's data written to the cache folder: whether it was */
static BOOL bg_pipeline_write(uint64_t id, const void *data, uint32_t size)
{
	char path[1100], temporary[1120];
	FILE *file;

	if (!*bg_jobs.folder || !size)
		return FALSE;
	{
		struct bg_pipeline_read *entry = bg_pipeline_read_find(id, FALSE);

		if (entry && entry->size == size && entry->check == bg_hash(data, size, 14695981039346656037ULL))
			return FALSE;
	}
	bg_pipeline_path(path, sizeof(path), id);
	snprintf(temporary, sizeof(temporary), "%s.tmp", path);
	if (!(file = fopen(temporary, "wb")))
		return FALSE;
	{
		BOOL written = fwrite(data, 1, size, file) == size;

		/* (SDL_RenamePath: Windows' rename does not replace a file that is
		there, so a pipeline whose data changed, after a driver update, kept
		the old file, which the driver turns down, and was made from scratch
		and written again in every run) */
		if (fclose(file) == 0 && written && SDL_RenamePath(temporary, path))
			return TRUE;
		remove(temporary);
	}
	return FALSE;
}

static void bg_callback_cache_write(bgfx_callback_interface_t *self, uint64_t id, const void *data, uint32_t size)
{
	(void)self;
	if (bg_pipeline_write(id, data, size))
	{
		bg_pipelines.written++;
		bg.account.pipelines_written++;
	}
	/* (the time since the last write, or the batch's first read: the
	first write of a batch carries the driver's compiles of all of it, the
	others their own write; the slowest is then the slowest batch) */
	if (bg_pipelines.started > 0.0)
	{
		double now = stats_seconds(), seconds = now - bg_pipelines.started;

		bg_pipelines.started = now;
		bg_pipelines.seconds += seconds;
		bg_pipelines.frame_seconds += seconds;
		if (seconds > bg_pipelines.worst)
			bg_pipelines.worst = seconds;
		bg.account.pipeline_seconds += seconds;
		bgfx_telemetry_compile(&bg_telemetry.vulkan_pipelines, seconds * 1000.0);
	}
}

static void bg_callback_screen_shot(bgfx_callback_interface_t *self, const char *path, uint32_t width,
	uint32_t height, uint32_t pitch, bgfx_texture_format_t format, const void *data, uint32_t size, bool flip)
{
	unsigned char header[54] = { 'B', 'M' };
	unsigned long image_size = (unsigned long)width * height * 4, row, column;
	FILE *file;

	(void)self, (void)format, (void)size;
#ifdef HALO_CAPTURE
	if (path && !strcmp(path, bg_shot_path))
	{
		bg_shot_taken(width, height, pitch, format, data, flip);
		return;
	}
#endif
	file = fopen(path, "wb");
	if (!file)
		return;
	*(unsigned int *)(header + 2) = (unsigned int)(54 + image_size);
	*(unsigned int *)(header + 10) = 54;
	*(unsigned int *)(header + 14) = 40;
	*(int *)(header + 18) = (int)width;
	*(int *)(header + 22) = flip ? (int)height : -(int)height;
	*(unsigned short *)(header + 26) = 1;
	*(unsigned short *)(header + 28) = 32;
	*(unsigned int *)(header + 34) = (unsigned int)image_size;
	fwrite(header, 1, sizeof(header), file);
	for (row = 0; row < height; row++)
	{
		unsigned char line[4 * 8192];
		const unsigned char *source = (const unsigned char *)data + row * pitch;

		for (column = 0; column < width && column < 8192; column++)
		{
			line[column * 4] = source[column * 4];
			line[column * 4 + 1] = source[column * 4 + 1];
			line[column * 4 + 2] = source[column * 4 + 2];
			line[column * 4 + 3] = 0xff;
		}
		fwrite(line, 4, width, file);
	}
	fclose(file);
	platform_log("bgfx: screenshot %s", path);
}

static void bg_callback_capture_begin(bgfx_callback_interface_t *self, uint32_t width, uint32_t height,
	uint32_t pitch, bgfx_texture_format_t format, bool flip)
{
	(void)self, (void)width, (void)height, (void)pitch, (void)format, (void)flip;
}

static void bg_callback_capture_end(bgfx_callback_interface_t *self)
{
	(void)self;
}

static void bg_callback_capture_frame(bgfx_callback_interface_t *self, const void *data, uint32_t size)
{
	(void)self, (void)data, (void)size;
}

static const bgfx_callback_vtbl_t bg_callback_table =
{
	bg_callback_fatal, bg_callback_trace, bg_callback_profiler_begin, bg_callback_profiler_begin,
	bg_callback_profiler_end, bg_callback_cache_read_size, bg_callback_cache_read, bg_callback_cache_write,
	bg_callback_screen_shot, bg_callback_capture_begin, bg_callback_capture_end, bg_callback_capture_frame,
	bg_callback_parallel_for,
};
static bgfx_callback_interface_t bg_callback = { &bg_callback_table };

/* ---------- start-up */

/* the renderer=... name of what draws (d3d8_gl.c's device creation) */
static const char *bg_renderer_name(void)
{
	switch (bgfx_get_renderer_type())
	{
	case BGFX_RENDERER_TYPE_METAL: return "bgfx-metal";
	case BGFX_RENDERER_TYPE_VULKAN: return "bgfx-vulkan";
	case BGFX_RENDERER_TYPE_DIRECT3D11: return "bgfx-d3d11";
	case BGFX_RENDERER_TYPE_DIRECT3D12: return "bgfx-d3d12";
	case BGFX_RENDERER_TYPE_OPENGL: return "bgfx-gl";
	default: return "bgfx";
	}
}

#ifndef __APPLE__
#include "bgfx_vulkan_check.inl"
#endif

/* bgfx started on the renderer of type, in the window (width by height
pixels): whether it did */
/* the depth buffers' formats, best first: the game's stencil needs D24S8
(bgfx makes it D32_SFLOAT_S8_UINT on a Vulkan device without
D24_UNORM_S8_UINT, AMD's: tools/bgfx-patches/0004), and the others draw
without one (the stencil's tests are left out, bg_state) */
static const struct
{
	bgfx_texture_format_t format;
	const char *name;
	BOOL stencil;
} bg_depth_formats[] = {
	{ BGFX_TEXTURE_FORMAT_D24S8, "D24S8", TRUE },
	{ BGFX_TEXTURE_FORMAT_D32F, "D32F", FALSE },
	{ BGFX_TEXTURE_FORMAT_D24, "D24", FALSE },
	{ BGFX_TEXTURE_FORMAT_D32, "D32", FALSE },
	{ BGFX_TEXTURE_FORMAT_D24F, "D24F", FALSE },
	{ BGFX_TEXTURE_FORMAT_D16, "D16", FALSE },
};

/* whether bgfx's renderer draws into a texture of the format: its caps, less
those HALO_BGFX_UNSUPPORTED names (a test's, "D24S8,D32F" say, to try the
fallbacks on a GPU that has them) */
static BOOL bg_format_drawable(const bgfx_caps_t *caps, bgfx_texture_format_t format, const char *name)
{
	const char *unsupported = getenv("HALO_BGFX_UNSUPPORTED");

	if (unsupported && *unsupported)
	{
		size_t length = strlen(name);
		const char *at;

		for (at = unsupported; (at = strstr(at, name)) != NULL; at += length)
		{
			if ((at == unsupported || at[-1] == ',') && (at[length] == ',' || at[length] == '\0'))
				return FALSE;
		}
	}
	return (caps->formats[format] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
}

#ifdef _WIN32
/* Direct3D 11's own word on the formats display.hdr draws with (game issue
#2205). bgfx's caps say whether RGBA16F can be drawn into and multisampled,
but not whether its samples can be resolved, which the multisampled back
buffer needs before the tone mapping copies it (bg_tone_map), nor whether
the HDR10 swap chain's RGB10A2 can be shown. They are asked of the device
(ID3D11Device's CheckFormatSupport, its table's 29th entry: this file
includes no Windows headers) and said in the log. An RGBA16F that cannot be
resolved leaves HDR without multisampling (bg_screen_samples); one that
cannot be drawn into, blended or read leaves the game without HDR */
#define BG_DXGI_FORMAT_R16G16B16A16_FLOAT 10u
#define BG_DXGI_FORMAT_R10G10B10A2_UNORM 24u
#define BG_D3D11_SUPPORT_SHADER_LOAD 0x100u
#define BG_D3D11_SUPPORT_RENDER_TARGET 0x4000u
#define BG_D3D11_SUPPORT_BLENDABLE 0x8000u
#define BG_D3D11_SUPPORT_MULTISAMPLE_RESOLVE 0x40000u
#define BG_D3D11_SUPPORT_DISPLAY 0x80000u
#define BG_D3D11_SUPPORT_MULTISAMPLE_RENDERTARGET 0x200000u

typedef long (__stdcall *bg_d3d11_check_format_t)(void *device, unsigned int format, unsigned int *support);

static void bg_d3d11_formats(void)
{
	const bgfx_internal_data_t *internal = bgfx_get_internal_data();
	void *device = internal ? internal->context : NULL;
	bg_d3d11_check_format_t check;
	unsigned int wide = 0, display = 0;
	const unsigned int drawn = BG_D3D11_SUPPORT_RENDER_TARGET | BG_D3D11_SUPPORT_BLENDABLE |
		BG_D3D11_SUPPORT_SHADER_LOAD;
	const unsigned int sampled = BG_D3D11_SUPPORT_MULTISAMPLE_RENDERTARGET | BG_D3D11_SUPPORT_MULTISAMPLE_RESOLVE;

	if (!device)
		return;
	check = (*(bg_d3d11_check_format_t **)device)[29];
	if (check(device, BG_DXGI_FORMAT_R16G16B16A16_FLOAT, &wide) < 0)
		wide = 0;
	if (check(device, BG_DXGI_FORMAT_R10G10B10A2_UNORM, &display) < 0)
		display = 0;
	platform_log("bgfx: Direct3D 11's formats for HDR: RGBA16F drawn %s, blended %s, read %s, multisampled %s, "
		"resolved %s; RGB10A2 shown %s", wide & BG_D3D11_SUPPORT_RENDER_TARGET ? "yes" : "no",
		wide & BG_D3D11_SUPPORT_BLENDABLE ? "yes" : "no", wide & BG_D3D11_SUPPORT_SHADER_LOAD ? "yes" : "no",
		wide & BG_D3D11_SUPPORT_MULTISAMPLE_RENDERTARGET ? "yes" : "no",
		wide & BG_D3D11_SUPPORT_MULTISAMPLE_RESOLVE ? "yes" : "no", display & BG_D3D11_SUPPORT_DISPLAY ? "yes" : "no");
	if ((wide & drawn) != drawn)
	{
		platform_log("bgfx: Direct3D 11 cannot draw HDR's RGBA16F back buffer here, so no HDR");
		bg.wide_targets = FALSE;
	}
	else if ((wide & sampled) != sampled)
		bg.wide_msaa_refused = TRUE;
}
#endif

/* the targets' formats from the renderer's caps (bg.depth_format); FALSE
when it draws into none of them, which leaves the game to OpenGL */
static BOOL bg_formats_choose(void)
{
	const bgfx_caps_t *caps = bgfx_get_caps();
	size_t index;

	if (!bg_format_drawable(caps, BGFX_TEXTURE_FORMAT_BGRA8, "BGRA8"))
	{
		platform_log("bgfx: %s draws into no BGRA8 targets, so OpenGL", bgfx_get_renderer_name(bgfx_get_renderer_type()));
		return FALSE;
	}
	/* (display.hdr's back buffer; every desktop GPU has them) */
	bg.wide_targets = bg_format_drawable(caps, BGFX_TEXTURE_FORMAT_RGBA16F, "RGBA16F");
	if (!bg.wide_targets)
		platform_log("bgfx: %s draws into no RGBA16F targets, so no HDR", bgfx_get_renderer_name(bgfx_get_renderer_type()));
#ifdef _WIN32
	else if (bg_d3d11 && !bg_d3d12)
		bg_d3d11_formats();
#endif
	/* (display.dithering's back buffer) */
	bg.deep_targets = bg_format_drawable(caps, BGFX_TEXTURE_FORMAT_RGBA16, "RGBA16");
	for (index = 0; index < sizeof(bg_depth_formats) / sizeof(bg_depth_formats[0]); index++)
	{
		if (!bg_format_drawable(caps, bg_depth_formats[index].format, bg_depth_formats[index].name))
			continue;
		bg.depth_format = bg_depth_formats[index].format;
		bg.depth_stencil = bg_depth_formats[index].stencil;
		if (index)
			platform_log("bgfx: depth buffers are %s here (no D24S8)%s", bg_depth_formats[index].name,
				bg.depth_stencil ? "" : ", without a stencil");
		return TRUE;
	}
	platform_log("bgfx: %s draws into no depth buffer format, so OpenGL",
		bgfx_get_renderer_name(bgfx_get_renderer_type()));
	return FALSE;
}

/* HALO_BGFX_RENDER_THREAD=1 (game issue #1802, for testing): bgfx draws on
a thread of its own, the game's next frame meanwhile, rather than on the
game's thread as each frame is submitted. Read once, at bgfx's first start */
static BOOL bg_render_thread_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		const char *value = getenv("HALO_BGFX_RENDER_THREAD");

		wanted = value && atoi(value) > 0;
		if (wanted)
			platform_log("bgfx: drawing on a thread of its own (HALO_BGFX_RENDER_THREAD)");
	}
	return wanted != 0;
}

static BOOL bg_start(bgfx_renderer_type_t type, int width, int height)
{
	bgfx_init_t init;

	/* (drawn on this thread: bgfx renders as each frame is submitted, unless
	bg_render_thread_wanted) */
	if (!bg_render_thread_wanted())
		bgfx_render_frame(-1);
	bgfx_init_ctor(&init);
	init.type = type;
	{
		SDL_PropertiesID properties = SDL_GetWindowProperties(bg.window);

#if defined(__APPLE__)
		init.swapChain.nwh = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
		/* (bgfx's own thread is given the window's Metal layer, made here on
		the main thread: given the window, it would make the layer on the main
		thread, which waits for it in bgfx_init) */
		if (bg_render_thread_wanted())
		{
			static SDL_MetalView view;

			if (!view)
				view = SDL_Metal_CreateView(bg.window);
			init.swapChain.nwh = view ? SDL_Metal_GetLayer(view) : NULL;
		}
#elif defined(_WIN32)
		init.swapChain.nwh = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
#elif defined(HALO_ANDROID)
		init.swapChain.nwh = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, NULL);
		bg_native_window_take(init.swapChain.nwh);
#else
		if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0)
		{
			init.platformData.type = BGFX_NATIVE_WINDOW_HANDLE_TYPE_WAYLAND;
			init.swapChain.ndt = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
			init.swapChain.nwh = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
		}
		else
		{
			init.swapChain.ndt = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
			init.swapChain.nwh = (void *)(uintptr_t)SDL_GetNumberProperty(properties,
				SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
		}
#endif
	}
	bg_vulkan = type == BGFX_RENDERER_TYPE_VULKAN;
	bg_d3d12 = type == BGFX_RENDERER_TYPE_DIRECT3D12;
	bg_d3d11 = type == BGFX_RENDERER_TYPE_DIRECT3D11 || bg_d3d12;
#if BG_HAS_GL
	bg_gl = type == BGFX_RENDERER_TYPE_OPENGL;
#endif
	init.swapChain.width = (uint32_t)width;
	init.swapChain.height = (uint32_t)height;
	init.reset = (uint32_t)bg_reset_flags();
	/* (only the renderer asked for: the shaders here are only its) */
	init.fallback = false;
	/* (the transient buffers' first size: bgfx adds more in a frame that
	needs it and gives it back after, so a draw no longer finds them full) */
	init.limits.minTransientVbSize = 64u << 20;
	init.limits.minTransientIbSize = 8u << 20;
	/* (HALO_BGFX_TRANSIENT_MB: smaller transient buffers to start with, in
	MB of vertices, to watch them grow on a stock map) */
	{
		const char *transient = getenv("HALO_BGFX_TRANSIENT_MB");

		if (transient && atoi(transient) >= 2 && atoi(transient) < 64)
		{
			init.limits.minTransientVbSize = (uint32_t)atoi(transient) << 20;
			init.limits.minTransientIbSize = (uint32_t)atoi(transient) << 17;
			platform_log("bgfx: transient buffers of %d MB of vertices, %d KB of indices (HALO_BGFX_TRANSIENT_MB)",
				atoi(transient), atoi(transient) << 7);
		}
	}
	/* (HALO_BGFX_VERTEX_CACHE=every: every range kept at its first draw, as
	before #2322, to compare) */
	{
		const char *keep = getenv("HALO_BGFX_VERTEX_CACHE");

		bg.vertex_keep_every = keep && !strcmp(keep, "every");
		if (bg.vertex_keep_every)
			platform_log("bgfx: every vertex range kept at its first draw (HALO_BGFX_VERTEX_CACHE=every)");
	}
	init.callback = &bg_callback;
	bg_pool_start();
	if (!init.swapChain.nwh)
	{
		platform_log("bgfx: the window has no handle for %s", bgfx_get_renderer_name(init.type));
		return FALSE;
	}
#ifndef __APPLE__
	/* (a computer without a working Vulkan, or with a driver the blocklist
	names, draws with OpenGL: bgfx_vulkan_check.inl) */
#ifdef HALO_ANDROID
	/* (display.vk_driver, as Android's own Vulkan renderer opens it:
	sdl_platform.c's start note, and the driver module's library given to
	bgfx in place of its own dlopen, tools/bgfx-patches/0010) */
	if (bg_vulkan)
		bg_vk_driver = platform_vk_driver_begin();
#endif
	/* (the start's note is written before this: bg_initialize) */
	if (bg_vulkan)
		platform_log("bgfx: starting Vulkan (once this start; if it closes before its first map, the next start does "
			"without it)");
	/* (no Vulkan to start is no start that didn't get going: bg_initialize
	takes the note back) */
	if (bg_vulkan && !bg_vulkan_check(&init.vendorId, &init.deviceId))
		return FALSE;
#ifdef HALO_ANDROID
	{
		extern void *bgfx_vk_library;

		if (bg_vulkan)
			bgfx_vk_library = host_vk_driver_library();
	}
#endif
	if (bg_vulkan)
		platform_log("bgfx: starting Vulkan on %s", *bg_vulkan_gpu_name ? bg_vulkan_gpu_name : "the GPU it picks");
#endif
#ifdef _WIN32
	/* (Direct3D 11's and 12's shaders are compiled at run time, by Windows'
	own compiler) */
	if (bg_d3d11 && !bg_dxbc_available())
		return FALSE;
#endif
	/* (gl_initialize's debug settings: the dump folder, the skip list) */
	debug_settings_read();
#ifdef __APPLE__
	/* (debug.gpu_capture: Metal writes a capture to a file only when the
	game was started with this in its environment) */
	if (config_boolean("debug.gpu_capture") && !getenv("MTL_CAPTURE_ENABLED"))
		platform_log("bgfx: debug.gpu_capture needs MTL_CAPTURE_ENABLED=1 in the environment the game starts with");
#endif
	bgfx_vk_gpu_timer = config_boolean("debug.gpu_stats");
	bgfx_read_texture_waits = getenv("HALO_BGFX_READ_WAITS") && atoi(getenv("HALO_BGFX_READ_WAITS")) > 0;
	if (!bgfx_init(&init))
	{
		platform_log("bgfx: %s does not start", bgfx_get_renderer_name(init.type));
		return FALSE;
	}
	/* (bgfx tries its other renderers when the one asked for fails: the
	shaders here are only the one's) */
	if (bgfx_get_renderer_type() != init.type)
	{
		platform_log("bgfx: %s does not start (bgfx offered %s)", bgfx_get_renderer_name(init.type),
			bgfx_get_renderer_name(bgfx_get_renderer_type()));
		bgfx_shutdown();
		return FALSE;
	}
	/* (Direct3D 11 and 12 fall back to Windows' software renderer, WARP, on
	a GPU they can't use, a feature level 10 laptop say: OpenGL is faster
	there. bgfx names it by Microsoft's IDs, 1414 and 008c, or the software
	rasterizer's) */
	if (bg_d3d11 && (bgfx_get_caps()->vendorId == BGFX_PCI_ID_SOFTWARE_RASTERIZER ||
		(bgfx_get_caps()->vendorId == 0x1414 && bgfx_get_caps()->deviceId == 0x008c) ||
		strstr(bgfx_gpu_name, "Basic Render Driver")))
	{
		platform_log("bgfx: Direct3D %s would draw in software (%s), so OpenGL", bg_d3d12 ? "12" : "11",
			*bgfx_gpu_name ? bgfx_gpu_name : "WARP");
		bgfx_shutdown();
		return FALSE;
	}
	if (!bg_formats_choose())
	{
		bgfx_shutdown();
		return FALSE;
	}
	/* (supersampling's limit, as the OpenGL path's GL_MAX_TEXTURE_SIZE:
	screen_mode_choose draws the screen's targets at twice the size, at
	most this) */
	maximum_target_size = (GLint)bgfx_get_caps()->limits.maxTextureSize;
	return TRUE;
}

static BOOL bg_initialize(void)
{
	unsigned long index;
	int width = 0, height = 0;
	static const unsigned int black = 0xff000000;

	/* (started already: the setup launcher draws with it before the
	device starts, xgpu_bgfx_launcher_frame) */
	if (bg.ready)
		return TRUE;

	bg.window = platform_sdl_window();
	bg.view = 0;
	bg_uniforms_sent.valid = FALSE;
	bg.blit = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.tone_map = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.tone_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.glow = (bgfx_uniform_handle_t)BGFX_INVALID_HANDLE;
	bg.glow_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.glow_failed = FALSE;
	for (index = 0; index < 4; index++)
		bg.glow_programs[index] = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.h2_bloom = (bgfx_uniform_handle_t)BGFX_INVALID_HANDLE;
	bg.h2_bloom_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.h2_bloom_failed = FALSE;
	bg.h2_bloom_width = bg.h2_bloom_height = 0;
	for (index = 0; index < 3; index++)
		bg.h2_bloom_programs[index] = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.h2_occlusion_program = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	for (index = 0; index < 4; index++)
	{
		bg.h2_bloom_textures[index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		bg.h2_bloom_framebuffers[index] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	}
	for (index = 0; index < BG_GLOW_LEVELS; index++)
	{
		bg.glow_levels[index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		bg.glow_framebuffers[index] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	}
	bg.hdr_probe[0] = bg.hdr_probe[1] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.sdr_copy = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.sdr_copy_framebuffer = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.copy = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.crt = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	for (index = 0; index < 4; index++)
		bg.anti_alias[index] = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.anti_alias_copy = bg.anti_alias_edges = bg.anti_alias_weights = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.anti_alias_area = bg.anti_alias_search = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.anti_alias_edges_framebuffer = bg.anti_alias_weights_framebuffer =
		(bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.present_quad = (bgfx_dynamic_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.full_quad = (bgfx_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.picture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg.picture_width = bg.picture_height = 0;
	bg.overlay = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg.capture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
#ifdef HALO_CAPTURE
	for (index = 0; index < 3; index++)
		bg.clip[index].texture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
#endif
	bg.framebuffer = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.view_framebuffer = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg.frame = 1;
	SDL_GetWindowSizeInPixels(bg.window, &width, &height);

	{
		/* the renderer: Metal on macOS; elsewhere the backends display.renderer
		names, in order, each tried once (bg_start): on Windows the one it
		names first ("d3d12", the default, "bgfx" for Vulkan or "d3d11"), then
		the others of Direct3D 12, Vulkan and Direct3D 11 in that order;
		Vulkan on Linux; then bgfx's own OpenGL on Windows and Linux, the only
		one with "bgfx-gl" (bgfx_backend_order.h). A backend whose last start did not
		get going, or that the record of those holds, is left out
		(bg_initialize's notes, above bg_start_note). When none starts, the
		game draws with the OpenGL path (platform_video_reopen_for_gl), with
		a fresh window */
		BOOL started = FALSE;

#if defined(__APPLE__)
		started = bg_start(BGFX_RENDERER_TYPE_METAL, width, height);
#else
		{
			static const bgfx_renderer_type_t types[NUMBER_OF_BG_BACKENDS] =
			{
				BGFX_RENDERER_TYPE_VULKAN, BGFX_RENDERER_TYPE_DIRECT3D11, BGFX_RENDERER_TYPE_DIRECT3D12,
				BGFX_RENDERER_TYPE_OPENGL
			};
			const char *renderer = config_string("display.renderer");
			BOOL noting = bg_start_note_wanted();
			int failed[NUMBER_OF_BG_BACKENDS], chain[NUMBER_OF_BG_BACKENDS], count, index, offered = -1, earlier = -1;

#ifdef _WIN32
			/* (Direct3D 12 on NVIDIA's cards flashed whole frames white and
			pulsed in 0.9.3a, #4712 and #4403: Direct3D 11 there while the
			setting follows the default, as display.vulkan_blocklist leaves
			out Vulkan drivers known to be broken. A file that names "d3d12"
			gets it) */
			config_renderer_nvidia = bg_windows_nvidia;
			if (strcmp(config_renderer_shown(), renderer))
			{
				platform_log("bgfx: NVIDIA: Direct3D 11 by default; set renderer = \"d3d12\" to choose it");
				renderer = "d3d11";
			}
			count = bg_backend_chain(renderer, 1, BG_HAS_GL, chain);
#else
			count = bg_backend_chain(renderer, 0, BG_HAS_GL, chain);
#endif
			{
				/* (the order, for a report: "Direct3D 12, Vulkan, Direct3D
				11, bgfx's OpenGL, then OpenGL") */
				char order[160] = "";
				size_t used = 0;

				for (index = 0; index < count && used < sizeof(order); index++)
					used += (size_t)snprintf(order + used, sizeof(order) - used, "%s, ",
						bg_backend_names[chain[index]]);
				platform_log("bgfx: display.renderer \"%s\": trying %sthen %s", renderer, order,
#ifdef HALO_ANDROID
					"OpenGL ES");
#else
					"OpenGL");
#endif
			}
			if (noting)
				bg_failed_read(failed);
			else
				memset(failed, 0, sizeof(failed));
			for (index = 0; index < count && !started; index++)
			{
				int backend = chain[index];
				const char *name = bg_backend_names[backend];
				const char *next = index + 1 < count ? bg_backend_names[chain[index + 1]] :
#ifdef HALO_ANDROID
					"OpenGL ES";
#else
					"OpenGL";
#endif

				/* (the note before the backend is touched: making a Vulkan
				instance can hang too) */
				if (noting && bg_last_start_failed(backend))
				{
					/* (the first time, this start only and no question: one start
					closed early is not a backend that does not work, #2989) */
					failed[backend] = bg_record_after_note(failed[backend]);
					bg_failed_write(failed);
					if (failed[backend] == _bg_record_once)
					{
						platform_log("bgfx: the last %s start closed, hung or looped before its first map drew steadily, "
							"so %s for this start; the next start tries %s again, and leaves it out if it does that "
							"again", name, next, name);
						continue;
					}
					offered = backend;
					platform_log("bgfx: the last %s start closed, hung or looped before its first map drew steadily, "
						"again, so %s for this start; %s is left out until it is tried again or a renderer is picked "
						"on the RENDERER row", name, next, name);
					continue;
				}
				if (failed[backend] == _bg_record_left_out)
				{
					platform_log("bgfx: %s is left out (an earlier start of it did not get going), so %s for this start; "
						"Try again in the question, or a renderer picked on the RENDERER row, tries it again", name,
						next);
					if (earlier < 0)
						earlier = backend;
					continue;
				}
				if (noting)
				{
					bg_start_note(backend);
					platform_log_durable(TRUE);
				}
				if (!(started = bg_start(types[backend], width, height)))
				{
					/* (one that came back did not hang: not one that didn't get
					going) */
					bg_start_note_take_back();
					platform_log("bgfx: %s did not start, so %s for this start; display.renderer stays as it is", name,
						next);
				}
			}
			/* (the question, once the window is up: stay on what draws now, or
			try the other again; asked at each start while one is left out) */
			if (offered >= 0)
				platform_offer_renderer(bg_backend_names[offered], bg_backend_words[offered], FALSE);
			else if (earlier >= 0)
				platform_offer_renderer(bg_backend_names[earlier], bg_backend_words[earlier], TRUE);
		}
#endif
		if (!started)
		{
			/* (OpenGL's lines go as before) */
			platform_log_durable(FALSE);
#ifdef HALO_ANDROID
			/* (not a crash: the start note would blame the driver) */
			platform_vk_driver_note_clear();
#endif
			return FALSE;
		}
	}
	bg.window_width = width;
	bg.window_height = height;
	bg.reset_flags = bg_reset_flags();
	/* the border colors (bg_sampler_flags) */
	{
		static const float colors[3][4] = { { 0, 0, 0, 0 }, { 0, 0, 0, 1 }, { 1, 1, 1, 1 } };
		int color;

		for (color = 0; color < 3; color++)
			bgfx_set_palette_color(color, colors[color]);
	}
	{
		const bgfx_caps_t *caps = bgfx_get_caps();

		platform_log("bgfx: %s on %s (vendor %04x, device %04x), window %dx%d",
			bgfx_get_renderer_name(bgfx_get_renderer_type()), *bgfx_gpu_name ? bgfx_gpu_name : "an unnamed GPU",
			(unsigned)caps->vendorId, (unsigned)caps->deviceId, width, height);
#ifndef HALO_CONSOLE_NO_LIGHT_EFFECTS
		{
			/* the Light effects' "auto" from the GPU bgfx draws with, as
			d3d8_gl.c's from OpenGL's renderer string: off on one in software
			(Mesa's lavapipe, SwiftShader), low on an older Intel HD
			(port/linux/game/lighting_config.c) */
			extern int xgpu_software_renderer, xgpu_weak_renderer;

			xgpu_software_renderer = caps->vendorId == BGFX_PCI_ID_SOFTWARE_RASTERIZER ||
				strstr(bgfx_gpu_name, "llvmpipe") || strstr(bgfx_gpu_name, "lavapipe") ||
				strstr(bgfx_gpu_name, "softpipe") || strstr(bgfx_gpu_name, "SwiftShader") ||
				strstr(bgfx_gpu_name, "Software") || strstr(bgfx_gpu_name, "Basic Render Driver");
			xgpu_weak_renderer = (caps->vendorId == BGFX_PCI_ID_INTEL || strstr(bgfx_gpu_name, "Intel")) &&
				strstr(bgfx_gpu_name, "HD Graphics") && !strstr(bgfx_gpu_name, "Iris");
		}
#endif
	}

	bg_telemetry_start(width, height);
	{
		/* (once, should bgfx start again) */
		static BOOL registered;

		if (!registered)
		{
			registered = TRUE;
			atexit(bg_vertex_map_at_exit);
		}
	}
	glslang_initialize_process();
	bg_cache_start();
	{
		extern void (*cache_file_map_loaded_hook)(char const *map_name);

		cache_file_map_loaded_hook = bg_map_loaded;
	}

	bgfx_vertex_layout_begin(&bg.layout, BGFX_RENDERER_TYPE_NOOP);
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		bgfx_vertex_layout_add(&bg.layout, (bgfx_attrib_t)index, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_end(&bg.layout);
	{
		unsigned char corners[4 * BG_VERTEX_BYTES];

		bg_quad_corners(corners, -1.0f, 1.0f);
		bg.full_quad = bgfx_create_vertex_buffer(bgfx_copy(corners, sizeof(corners)), &bg.layout, BGFX_BUFFER_NONE);
		bg.present_quad = bgfx_create_dynamic_vertex_buffer(4, &bg.layout, BGFX_BUFFER_NONE);
		/* (none written yet: bg_blit writes the first) */
		bg.present_quad_corner[0] = bg.present_quad_corner[1] = 0.0f;
	}
	for (index = 0; index < BG_UNIFORM_COUNT; index++)
		bg.uniforms[index] = bgfx_create_uniform(bg_uniform_sources[index].name, BGFX_UNIFORM_TYPE_VEC4,
			bg_uniform_sources[index].components == 1 ? 1 : bg_uniform_sources[index].count);
	for (index = 0; index < 4; index++)
	{
		char name[8];

		snprintf(name, sizeof(name), "tex%lu", index);
		bg.samplers[index] = bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_SAMPLER, 1);
	}
	for (index = 0; index < BG_QUERY_COUNT; index++)
		bg.queries[index] = bgfx_create_occlusion_query();
	/* what a stage without a texture samples: black, as OpenGL's unit
	without one */
	bg.blank = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE,
		bgfx_copy(&black, 4), 0);
	{
		static const unsigned int white = 0xffffffff;

		bg.white = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE,
			bgfx_copy(&white, 4), 0);
	}
	{
		unsigned int faces[6] = { black, black, black, black, black, black };

		bg.blank_cube = bgfx_create_texture_cube(1, false, 1, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE,
			bgfx_copy(faces, sizeof(faces)), 0);
		bg.blank_volume = bgfx_create_texture_3d(1, 1, 1, false, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE,
			bgfx_copy(&black, 4), 0);
	}
	{
		static const unsigned int white = 0xffffffff;

		bg.white_volume = bgfx_create_texture_3d(1, 1, 1, false, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE,
			bgfx_copy(&white, 4), 0);
		bg.plasma_samplers[0] = bgfx_create_uniform("plasma_occ_texture0", BGFX_UNIFORM_TYPE_SAMPLER, 1);
		bg.plasma_samplers[1] = bgfx_create_uniform("plasma_occ_texture1", BGFX_UNIFORM_TYPE_SAMPLER, 1);
	}
	for (index = 0; index < NUMBER_OF_OPENSAUCE_MODEL_TEXTURES; index++)
	{
		char name[8];

		snprintf(name, sizeof(name), "os_tex%lu", index);
		bg.opensauce_samplers[index] = bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_SAMPLER, 1);
	}
	{
		struct bg_shader *vertex, *fragment;

		/* (display.hdr's uniforms before the shaders, which Vulkan's finds
		them by) */
		bg.tone = bgfx_create_uniform("tone", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.output_encoding = bgfx_create_uniform("output_encoding", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.output_gamma = bgfx_create_uniform("output_gamma", BGFX_UNIFORM_TYPE_VEC4, 1);
		/* (and display.glow's, bg_glow) */
		bg.glow = bgfx_create_uniform("glow", BGFX_UNIFORM_TYPE_VEC4, 1);
		/* (and Halo 2's bloom's, bg_h2_bloom) */
		bg.h2_bloom = bgfx_create_uniform("h2_bloom", BGFX_UNIFORM_TYPE_VEC4, 1);
		/* (and display.anti_aliasing's, bg_anti_alias) */
		bg.anti_alias_metrics = bgfx_create_uniform("metrics", BGFX_UNIFORM_TYPE_VEC4, 1);
		bg.anti_alias_bounds = bgfx_create_uniform("bounds", BGFX_UNIFORM_TYPE_VEC4, 1);
		vertex = bg_shader_get(bg_blit_vertex_source, FALSE, 0, "blit vertex", TRUE);
		fragment = bg_shader_get(bg_blit_fragment_source, TRUE, 0, "blit pixel", TRUE);
		if (!vertex->failed && !fragment->failed)
			bg.blit = bgfx_create_program(vertex->shader, fragment->shader, false);
		fragment = bg_shader_get(bg_tone_map_fragment_source, TRUE, 0, "HDR tone mapping pixel", TRUE);
		if (!vertex->failed && !fragment->failed)
			bg.tone_map = bgfx_create_program(vertex->shader, fragment->shader, false);
		/* display.glow's (bg_glow) */
		{
			static const char *const glow_sources[4] =
			{
				bg_glow_bright_fragment_source, bg_glow_down_fragment_source, bg_glow_up_fragment_source,
				bg_glow_combine_fragment_source
			};
			static const char *const glow_names[4] =
			{
				"glow threshold pixel", "glow down pixel", "glow up pixel", "glow combine pixel"
			};
			int glow_index;

			for (glow_index = 0; glow_index < 4; glow_index++)
			{
				fragment = bg_shader_get(glow_sources[glow_index], TRUE, 0, glow_names[glow_index], TRUE);
				if (!vertex->failed && !fragment->failed)
					bg.glow_programs[glow_index] = bgfx_create_program(vertex->shader, fragment->shader, false);
			}
		}
		/* Halo 2's bloom's (bg_h2_bloom) */
		{
			static const char *const h2_bloom_sources[3] =
			{
				bg_h2_bloom_threshold_fragment_source, bg_h2_bloom_blur_fragment_source,
				bg_h2_bloom_composite_fragment_source
			};
			static const char *const h2_bloom_names[3] =
			{
				"Halo 2 bloom threshold pixel", "Halo 2 bloom blur pixel", "Halo 2 bloom composite pixel"
			};
			int h2_bloom_index;

			for (h2_bloom_index = 0; h2_bloom_index < 3; h2_bloom_index++)
			{
				fragment = bg_shader_get(h2_bloom_sources[h2_bloom_index], TRUE, 0, h2_bloom_names[h2_bloom_index], TRUE);
				if (!vertex->failed && !fragment->failed)
					bg.h2_bloom_programs[h2_bloom_index] = bgfx_create_program(vertex->shader, fragment->shader, false);
			}
		}
		fragment = bg_shader_get(bg_h2_occlusion_fragment_source, TRUE, 0, "Halo 2 corners' shade pixel", TRUE);
		if (!vertex->failed && !fragment->failed)
			bg.h2_occlusion_program = bgfx_create_program(vertex->shader, fragment->shader, false);
		fragment = bg_shader_get(bg_copy_fragment_source, TRUE, 0, "copy pixel", TRUE);
		if (!vertex->failed && !fragment->failed)
			bg.copy = bgfx_create_program(vertex->shader, fragment->shader, false);
		for (index = 0; index < 3; index++)
		{
			char name[24];

			snprintf(name, sizeof(name), "crt_parameters%lu", index + 1);
			bg.crt_parameters[index] = bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_VEC4, 1);
		}
		fragment = bg_shader_get(bg_crt_fragment_source, TRUE, 0, "CRT filter pixel", TRUE);
		if (!vertex->failed && !fragment->failed)
			bg.crt = bgfx_create_program(vertex->shader, fragment->shader, false);
	}

	/* (the overlay's shaders, which its first draw waits for, made by the
	compiler threads meanwhile: on Metal its compile was a frame of over
	100 ms the first time a build drew the overlay, in the menus) */
	if (bg_metal_prepares())
	{
		bg_shader_get(bg_overlay_vertex_source, FALSE, 0, "overlay vertex", FALSE);
		bg_shader_get(bg_overlay_fragment_source, TRUE, 0, "overlay pixel", FALSE);
	}

	/* (gl_initialize's: the guest memory writes that make textures stale,
	the attributes' w, and the debug settings) */
	for (index = 0; index < XGPU_VERTEX_ATTRIBUTE_COUNT; index++)
		device.attributes[index][3] = 1.0f;
	memory_watch_initialize();
	halo_screen_width();
#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
	bg.h2u = bgfx_create_uniform("h2u", BGFX_UNIFORM_TYPE_VEC4, BG_H2_UNIFORMS);
	for (index = 0; index < BG_STAGES - 4; index++)
	{
		char name[8];

		snprintf(name, sizeof(name), "tex%lu", index + 4);
		bg.material_samplers[index] = bgfx_create_uniform(name, BGFX_UNIFORM_TYPE_SAMPLER, 1);
	}
	bg_h2_install();
	bg_h3f_programs_make();
	bg_h3fo_make();
	bg_h3m_install();
#endif
	bg.ready = TRUE;
	bgfx_set_view_mode(0, BGFX_VIEW_MODE_SEQUENTIAL);
	/* (display.anti_aliasing's passes, read before bgfx started) */
	if (anti_aliasing_value >= 0)
		anti_aliasing_prepare();
	return TRUE;
}

#if defined(HALO_HALO2) && !defined(HALO_GL_ES)
/* a Halo 3 level's frame pass, its decorators */
#include "h3_frame_bgfx.inl"
#include "h3_foliage_bgfx.inl"
/* its material passes, its water */
#include "h3_materials_bgfx.inl"
#include "h3_water_bgfx.inl"
#endif

/* HALO_BGFX_SHADER_CHECK (game issue #1833) */
#include "d3d8_bgfx_check.inl"
