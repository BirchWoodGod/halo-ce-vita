/*
VITA_GXM.C

The GXM renderer behind the Vita's Direct3D device (port/vita/include/
vita_gxm.h). Built with VitaSDK's GCC: the Sce structures depend on its ABI.

- Display: two 960x544 buffers in CDRAM, flipped through the display queue.
- Memory: the contiguous window (the game's "physical" memory) is mapped for
  the GPU as it is; three per-frame rings (uncached) hold what draws copy;
  a texture pool in CDRAM holds decoded textures.
- Programs: the ones the levels make ship compiled in the VPK
  (app0:shaders.pak); any other Cg is compiled on the device by SceShaccCg
  (libshacccg.suprx, which Vita3K and every Vita that runs Xita have), on a
  thread of its own, and the result is kept on the memory card
  (ux0:data/warthog-vita/shaders) for the next start.
- Scenes: one per run of draws into the same targets; depth-stencil surfaces
  are loaded and stored at every scene, so a target keeps its depth across
  switches, as the game expects.

Frame ring reuse is fenced by the GPU's fragment notification at the end of
each frame's presentation.
*/

#include <psp2/common_dialog.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/shacccg.h>

#include <malloc.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_controls.h"
#include "vita_folder.h"
#include "vita_gxm.h"
#include "vita_compare.h"
#include "vita_host.h"
#include "vita_overlay_font.h"

/* Menu style (port/linux/src/menu_files.c, halo_menus.h) */
int halo_menu_style_halo3(void);
int halo_menu_style_online(void);
int halo_main_menu_loaded(void);
#include "vita_shader_cache.h"
#include "vita_update.h"
#include "vita_shader_generator_id.h"
#include "lang.h"
#include "overlay_font.h"
#include "tlsf.h"

#define DISPLAY_WIDTH 960
#define DISPLAY_HEIGHT 544
#define DISPLAY_STRIDE 960
/* the display's buffers: two, and a third made when frame interpolation
first asks for it (vgxm_display_buffering) */
#define DISPLAY_BUFFER_COUNT 3
#define DISPLAY_BUFFERS_AT_START 2
#define RING_COUNT 4
/* the per-frame rings' and the shader patcher's sizes, all user RAM held
for the whole run (RING_COUNT of each ring; a patcher buffer and two USSE
blocks): 46 MB with these. A build with less to spare sets smaller ones at
start-up, in KB (buffer_sizes_configure): HALO_GXM_RING_KB,
HALO_GXM_WORKER_RING_KB, HALO_GXM_PATCHER_KB, HALO_GXM_PATCHER_USSE_KB. A
frame's most of each ring is in the 300-frame line (ring, worker ring); a
ring that fills says so and drops what asked. */
#ifdef HALO_VITA_SMALL_BUFFERS
/* (build.py's --vita-halo2-device: 16 MB. Lockout on the device fills
357 KB of a frame ring, 16 KB of a worker ring and 13 KB of the patcher) */
#define RING_SIZE_DEFAULT (2 * 1024 * 1024)
#define WORKER_RING_SIZE_DEFAULT (1024 * 1024)
#define PATCHER_BUFFER_SIZE_DEFAULT (2 * 1024 * 1024)
#define PATCHER_USSE_SIZE_DEFAULT (1024 * 1024)
#else
#define RING_SIZE_DEFAULT (6 * 1024 * 1024)
#define WORKER_RING_SIZE_DEFAULT (2 * 1024 * 1024)
#define PATCHER_BUFFER_SIZE_DEFAULT (6 * 1024 * 1024)
#define PATCHER_USSE_SIZE_DEFAULT (4 * 1024 * 1024)
#endif
static unsigned int ring_size = RING_SIZE_DEFAULT, worker_ring_size = WORKER_RING_SIZE_DEFAULT;
static unsigned int patcher_buffer_size = PATCHER_BUFFER_SIZE_DEFAULT, patcher_usse_size = PATCHER_USSE_SIZE_DEFAULT;
static unsigned int worker_ring_offset_peak;
static void buffer_sizes_configure(void);
#define RING_SIZE ring_size
#define WORKER_RING_SIZE worker_ring_size
#define PATCHER_BUFFER_SIZE patcher_buffer_size
#define PATCHER_USSE_SIZE patcher_usse_size
/* (Warthog) the game folder of this build (the data folder, port/vita/build.py,
or its like on uma0: or imc0:: vita_folder.h; chosen before the renderer
starts), never Halo CE Vita's: its shader cache and its retired copies are
this app's alone */
#define SHADER_PARENT vita_folder()
#define SHADER_NAME "shaders"
/* "<game folder>/shaders" and a file in it (name: "/x.gxp", or "" for the
folder itself) */
static const char *shader_path(char *path, size_t size, const char *name)
{
	snprintf(path, size, "%s/" SHADER_NAME "%s", SHADER_PARENT, name);
	return path;
}
/* the GPU's cores, each counting a visibility test's samples into its own
part of the buffer (sceGxmSetVisibilityBuffer's stride per core) */
#define VISIBILITY_CORES 4
#define VISIBILITY_CORE_STRIDE (VGXM_VISIBILITY_SLOTS * 4)

#define ALIGN(value, alignment) (((value) + (alignment) - 1) & ~((alignment) - 1))

/* Direct3D values the draws carry (port/include/xdk) */
#define D3DCLEAR_ZBUFFER 0x1
#define D3DCLEAR_STENCIL 0x2
#define D3DCLEAR_TARGET_R 0x10
#define D3DCLEAR_TARGET_G 0x20
#define D3DCLEAR_TARGET_B 0x40
#define D3DCLEAR_TARGET_A 0x80
#define D3DCULL_CW 2304
#define D3DCULL_CCW 2305
#define D3DPT_POINTLIST 1
#define D3DPT_LINELIST 2
#define D3DPT_TRIANGLELIST 5
#define D3DPT_TRIANGLESTRIP 6
#define D3DPT_TRIANGLEFAN 7

static void log_line(const char *format, ...)
{
	char line[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	vita_host_log(line);
}

/* ---------- memory blocks */

struct block
{
	SceUID uid;
	void *base;
	unsigned int size;
};

static unsigned long memory_model_free(void);
static int memory_figure_wanted(void);

static void *block_allocate(struct block *block, SceKernelMemBlockType type, unsigned int size, int map,
	const char *name)
{
	size = ALIGN(size, type == SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW ? 256 * 1024 : 4096);
	block->uid = sceKernelAllocMemBlock(name, type, size, NULL);
	if (block->uid < 0)
	{
		/* (with the kernel's free CDRAM, in its 1 MB steps, and the
		model's: on the owner's Vita the model counted 4.8-9 MB free when a
		1.25-4 MB block was refused, NO_FREE_PHYSICAL_PAGE_CDRAM - CDRAM
		the bookkeeping does not see, or free in pieces) */
		SceKernelFreeMemorySizeInfo info;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetFreeMemorySize(&info) < 0)
			info.size_cdram = info.size_user = -1024;
		log_line("gxm: cannot allocate %s (%u bytes): 0x%08x (the kernel's free: CDRAM %d KB, user %d KB; the model's "
			"CDRAM %lu KB)", name, size, (unsigned)block->uid, info.size_cdram / 1024, info.size_user / 1024,
			memory_model_free() / 1024);
		block->base = NULL;
		return NULL;
	}
	sceKernelGetMemBlockBase(block->uid, &block->base);
	block->size = size;
	if (map)
	{
		int result = sceGxmMapMemory(block->base, size, SCE_GXM_MEMORY_ATTRIB_READ | SCE_GXM_MEMORY_ATTRIB_WRITE);

		if (result < 0)
		{
			log_line("gxm: cannot map %s: 0x%08x", name, (unsigned)result);
			sceKernelFreeMemBlock(block->uid);
			block->base = NULL;
			return NULL;
		}
	}
	return block->base;
}

/* the video memory's bookkeeping (port/vita/include/vgxm_memory.h): a
block of CDRAM, or of user RAM (uncached, as the rings) for the texture
pool's segments that CDRAM has no room for, mapped for the GPU */
static int memory_os_allocate(int user, unsigned int size, const char *name, struct block *block)
{
	return block_allocate(block, user ? SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE : SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
		size, 1, name) != NULL;
}

static void memory_os_free(struct block *block)
{
	sceGxmUnmapMemory(block->base);
	sceKernelFreeMemBlock(block->uid);
}

/* whether the kernel's free CDRAM figure follows what is freed (the
hardware's does, in 1 MB steps: every hardware log since Oct 6 has 114688 KB,
113664 KB with a 256 KB block, 114688 KB after it; Vita3K's falls with every
block freed): tried at start-up (memory_figure_check); 1 exact, 2 in steps
of up to 1 MB. The free CDRAM is then the smaller of it and the model's
(vgxm_memory.h memory_cdram_free) */
static int memory_figure_trusted;

static long memory_os_free_kb(int user)
{
	SceKernelFreeMemorySizeInfo info;

	if (!user && (!memory_figure_trusted || !memory_figure_wanted()))
		return -1;
	memset(&info, 0, sizeof(info));
	info.size = sizeof(info);
	if (sceKernelGetFreeMemorySize(&info) < 0)
		return -1;
	return (user ? info.size_user : info.size_cdram) / 1024;
}

static void memory_figure_check(void)
{
	SceKernelFreeMemorySizeInfo info[3];
	SceUID block = -1;
	int index;

	memset(info, 0, sizeof(info));
	for (index = 0; index < 3; index++)
	{
		info[index].size = sizeof(info[index]);
		if (index == 1)
			block = sceKernelAllocMemBlock("cdram check", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 256 * 1024, NULL);
		if (index == 2 && block >= 0)
			sceKernelFreeMemBlock(block);
		sceKernelGetFreeMemorySize(&info[index]);
	}
	memory_figure_trusted = block < 0 || info[0].size_cdram != info[2].size_cdram ? 0 :
		info[0].size_cdram - info[1].size_cdram == 256 * 1024 ? 1 :
		info[0].size_cdram - info[1].size_cdram >= 256 * 1024 && info[0].size_cdram - info[1].size_cdram <= 1024 * 1024 ?
		2 : 0;
	log_line("gxm: the free CDRAM figure %s (%d KB, %d KB with a 256 KB block, %d KB after it)",
		!memory_figure_trusted ? "does not follow what is freed: the model's used" :
		!memory_figure_wanted() ? "follows what is freed, but the model's used (HALO_CDRAM_FIGURE=model)" :
		memory_figure_trusted == 1 ? "follows what is freed: used, with the model's as the most" :
		"follows what is freed in steps of 1 MB: used, with the model's as the most",
		info[0].size_cdram / 1024, info[1].size_cdram / 1024, info[2].size_cdram / 1024);
}

static unsigned long memory_target_headroom(void);

#include "vgxm_memory.h"

/* ---------- state */

struct display_data
{
	void *address;
	/* the frame's notification value (frame_timing) */
	unsigned int frame;
};

/* The GPU's time per frame (the dynamic resolution's measure, and the
overlay's GPU line): a frame's main work is handed to the GPU from when the
worker begins it (vgxm_frame_submit_begin: the records it held back for
the present) to its present's last scene; the display queue's callback
runs once the GPU has finished the frame, which is stamped there. The GPU
time is from the later of the submission's start and the previous frame's
finish to this one's finish; the tail, from the later of the submission's
end and the previous finish (what the GPU still had to do once it had
everything: near the whole when the GPU is the wall, a scene or two when
the worker is). Times in microseconds, the low 32 bits. */
#define FRAME_TIMING_SLOTS 16

static struct
{
	unsigned int begin_us, end_us;
	volatile unsigned int done_us;
	float scale;
	unsigned long tag;
} frame_timing[FRAME_TIMING_SLOTS];
/* (vgxm_frame_tag: the next present's) */
static unsigned long frame_tag_next;
/* the newest frame the callback has stamped, the newest measured, and
the start of the submission under way (0: the last present's end) */
static volatile unsigned int frame_timing_done;
static unsigned int frame_timing_read, frame_submit_begin_us, frame_last_end_us;
static int frame_submit_begun;
/* (the overlay's GPU line: the frames' GPU time, averaged) */
static float gpu_ms_average;

struct shader
{
	uint64_t hash;
	SceGxmShaderPatcherId id;
	const SceGxmProgram *program;
	int fragment;
	/* parameter resource indices: vertex inputs v<n>_in, samplers tex<n> */
	int input_index[16];
	int sampler_index[4];
};

struct target
{
	int depth;
	unsigned int width, height, stride;
	/* the screen-sized targets' render scale (HALO_RENDER_SCALE): the target is
	that fraction of the size asked for, and viewports and clips into it are
	scaled to match. The dynamic resolution (vgxm_render_rect_set) draws
	into a smaller rectangle at its top left, rect_width x rect_height, the
	memory staying as it was made: scale_x and scale_y are that rectangle
	over the size asked for (asked_width x asked_height); 0 for 1 */
	float scale_x, scale_y;
	unsigned int rect_width, rect_height;
	unsigned int asked_width, asked_height;
	/* a screen-sized target (480 lines, 640 columns or more), whatever the
	scale: its render target object is kept as a spare when it is given
	back (render_target_give_back) */
	int scale_kind;
	/* the serial of the last scene that drew into it (0: none yet) */
	unsigned int written_serial;
	/* the drawn rectangle as that scene had it (0: rect_width's): a
	picture kept over frames (render.c's menu backdrop) is scaled up at the
	size it was drawn at, whatever the dynamic resolution has since made
	the rectangle (blit) */
	unsigned int written_width, written_height;
	struct block memory;
	SceGxmColorSurface color;
	SceGxmDepthStencilSurface depth_stencil;
	SceGxmRenderTarget *render_target;
	/* a cell of an atlas (vgxm_target_create_cell): the atlas target's id
	(its memory, surface and render target object), and where in it the
	cell lies; 0 for a target of its own */
	unsigned int atlas, cell_x, cell_y;
	/* where the target's picture starts, in its pixels: 0 but for the
	display while the interface draws there (vgxm_interface_begin: the
	picture's place on the display), its viewports and clips moved by it */
	float offset_x, offset_y;
};

#define MAXIMUM_SHADERS 8192
#define MAXIMUM_TARGETS 256
/* the display buffer drawn this frame as a target (the slot after the
targets'), while the interface is drawn there: vgxm_interface_begin */
#define DISPLAY_TARGET (MAXIMUM_TARGETS + 1)

static unsigned int gxm_scene_count, gxm_scene_splits;
static unsigned int scene_histogram[128];
/* CPU time in scene begins and ends: [0] the first (main) target, [1] the rest */
static unsigned long long scene_switch_us[2];

static struct
{
	unsigned int ring_offset_peak;
	SceGxmContext *context;
	SceGxmShaderPatcher *patcher;
	struct block vdm_ring, vertex_ring, fragment_ring, fragment_usse_ring;
	unsigned int fragment_usse_offset;
	struct block patcher_buffer, patcher_vertex_usse, patcher_fragment_usse;
	unsigned int patcher_vertex_usse_offset, patcher_fragment_usse_offset;
	unsigned char context_host_memory[SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE];

	struct block display_memory[DISPLAY_BUFFER_COUNT];
	/* the depth buffer a system dialog draws with (vgxm_common_dialog),
	made the first time one is shown */
	struct block dialog_depth;
	SceGxmColorSurface display_surface[DISPLAY_BUFFER_COUNT];
	SceGxmSyncObject *display_sync[DISPLAY_BUFFER_COUNT];
	SceGxmRenderTarget *display_render_target;
	unsigned int back_buffer, front_buffer;
	/* the buffers made, those the display goes round, and those asked for */
	unsigned int display_made, display_count;
	volatile int display_wanted;

	struct block rings[RING_COUNT];
	unsigned int ring_offset;
	unsigned int ring_index;
	/* the worker's own per-frame rings (its draws' fragment uniforms, the
	clears, blits and overlay), rotated at its present */
	struct block worker_rings[RING_COUNT];
	unsigned int worker_ring_offset;
	unsigned int worker_ring_index;

	/* visibility tests: a buffer per worker ring (a frame's tests count
	into the buffer of the ring the worker executes it in); the frame
	number whose notification completes it (0 while it is recorded), the
	render scale its tests were drawn at, its highest slot used, and the
	ring whose buffer the context has */
	struct block visibility;
	volatile unsigned int visibility_frame[RING_COUNT];
	volatile unsigned long visibility_game_frame[RING_COUNT];
	unsigned long visibility_next_game_frame;
	float visibility_scale[RING_COUNT];  /* (of the area: scale_x x scale_y) */
	unsigned int visibility_slots_used[RING_COUNT];
	int visibility_bound;

	volatile unsigned int *notification;
	unsigned int frame;

	struct shader shaders[MAXIMUM_SHADERS];
	unsigned int shader_count;
	struct target targets[MAXIMUM_TARGETS + 1];
	unsigned int target_count;
	/* the interface drawn on the display (vgxm_interface_begin): the
	target whose draws go there instead until the present, and the display
	scenes the interface began again (another target drawn between, or a
	scene's draw limit), for the report */
	int interface_active;
	unsigned long interface_source;
	unsigned int interface_scenes_again;
	/* the interface layer (interface_layer_ready): a 960x544 target of
	its own in CDRAM the interface is drawn into, copied to the display at
	the present; whether this frame's interface is there (else on the
	display buffer, as before), and the frames of the report drawn each
	way or not split (100% scale) */
	struct block interface_memory;
	SceGxmColorSurface interface_surface;
	int interface_layer;
	unsigned int interface_layer_used;
	unsigned int interface_layer_frames, interface_display_frames, interface_full_frames;

	/* the scene being recorded (an atlas's when the colour target is a
	cell of it: scene_cell is that cell) */
	int in_scene;
	unsigned int scene_draws;
	/* (HALO_GXM_SCENE_INDICES) the scene's indices drawn so far */
	unsigned long scene_indices;
	unsigned long scene_color, scene_depth, scene_cell;
	unsigned long wanted_color, wanted_depth;
	/* a draw samples a cell of the open atlas scene that another cell's
	draws in it wrote: the scene is begun again, waiting */
	int sampled_cell_conflict;

	/* render to texture (scene_dependency_needed): the game scenes' serial
	numbers, the last scene begun with SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY,
	whether a scene into a target other than the presented one has been
	begun since, the newest scene that drew a target the next draw samples
	(vgxm_note_sampled_target), the target last presented, and the waits
	and splits since the last report */
	unsigned int scene_serial, wait_serial;
	int texture_scene_since_wait;
	unsigned int sampled_serial;
	unsigned long presented_target;
	unsigned int dependency_waits, dependency_splits;

	/* built-in programs */
	unsigned long clear_vertex, clear_fragment, blit_vertex, blit_fragment;
	unsigned long overlay_vertex, overlay_fragment, text_vertex, text_fragment;
	int overlay_enabled, overlay_programs;
	float overlay_fps, overlay_tick_ms, overlay_render_ms;
	/* the settings panel's text, written by the game's thread and drawn by
	the worker: two copies, the index flips when one is complete */
	char menu_text[2][3072];
	volatile int menu_index, menu_visible, menu_selected;
	/* (Menu style Halo 3, read on the game's thread as the text is set) */
	volatile int menu_halo3;
	/* (Menu style Online: its panel, online_panel) */
	volatile int menu_online;
	/* the frame's scale to the display (HALO_UPSCALE_FILTER): 0 smooth
	(bilinear), 1 sharp (nearest), both at the display's height; and the
	picture's rectangle on the display, the rest black (vgxm_present) */
	volatile int upscale_filter;
	float picture_left, picture_top, picture_width, picture_height;
	int shacccg_ready;
	int ready;
} gxm;

static void shader_precompile(void);
static void shader_ids_make(void);
static void shader_cache_check(void);

/* ---------- start-up */

static void display_callback(const void *callback_data)
{
	const struct display_data *data = callback_data;
	SceDisplayFrameBuf frame_buffer;
	static int raised;

	if (!raised)
	{
		/* this runs on GXM's display queue thread. With the game, the
		render worker and the tick each pinned to a core and busy, it got
		no core at the default priority, and sceGxmDisplayQueueAddEntry
		waited 30-50 ms a frame for it (measured as "GPU time"; 0.2 ms
		with the tick off). The highest user priority: it does little. */
		raised = 1;
		{
			SceUID self = sceKernelGetThreadId();
			int result = sceKernelChangeThreadPriority(self, 64);
			SceKernelThreadInfo info;

			memset(&info, 0, sizeof(info));
			info.size = sizeof(info);
			sceKernelGetThreadInfo(self, &info);
			log_line("gxm: display queue thread priority -> 64: 0x%08x (now %d, affinity 0x%x)", (unsigned)result,
				info.currentPriority, (unsigned)info.currentCpuAffinityMask);
		}
		/* Fourth core helpers, All async: off the game's cores too, where
		the system allows it (vita_fourth_core.c; as in Bruno Santana's
		modified build). It wakes once a frame, when the GPU is done, to
		name the next buffer; at 64 it comes before the game's threads
		wherever it runs, and on cores 0-2 it puts one of them off each
		time. HALO_FOURTH_CORE_DISPLAY=0 leaves it there (a test) */
		{
			const char *setting = getenv("HALO_FOURTH_CORE_DISPLAY");

			if (setting && atoi(setting) == 0)
				vita_host_thread_watch("display queue");
			else
				vita_host_fourth_core_join("display queue", 2);
		}
	}
	/* (the GPU has finished the frame: frame_timing) */
	frame_timing[data->frame % FRAME_TIMING_SLOTS].done_us = (unsigned int)sceKernelGetProcessTimeWide();
	__atomic_store_n(&frame_timing_done, data->frame, __ATOMIC_RELEASE);
	memset(&frame_buffer, 0, sizeof(frame_buffer));
	frame_buffer.size = sizeof(frame_buffer);
	frame_buffer.base = data->address;
	frame_buffer.pitch = DISPLAY_STRIDE;
	frame_buffer.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
	frame_buffer.width = DISPLAY_WIDTH;
	frame_buffer.height = DISPLAY_HEIGHT;
	sceDisplaySetFrameBuf(&frame_buffer, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

static void *patcher_host_alloc(void *user, unsigned int size) { (void)user; return malloc(size); }
static void patcher_host_free(void *user, void *memory) { (void)user; free(memory); }

/* a render target object of its own for every target: each may have up to
scenesPerFrame scenes in flight, and the small ones are rendered many times
a frame */
static SceGxmRenderTarget *render_target_for(unsigned int width, unsigned int height)
{
	SceGxmRenderTargetParams parameters;
	SceGxmRenderTarget *target = NULL;
	int result;

	memset(&parameters, 0, sizeof(parameters));
	parameters.width = width;
	parameters.height = height;
	parameters.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
	parameters.driverMemBlock = -1;
	/* the game draws into a target several times a frame (the targets of a
	size share this object) */
	parameters.scenesPerFrame = 8; /* SCE_GXM_MAX_SCENES_PER_RENDERTARGET */
	result = sceGxmCreateRenderTarget(&parameters, &target);
	{
		/* (a driver error, once more after a moment: Vita3K's renderer
		thread failed a few creations while the screen's targets were made
		again) */
		int retry;

		for (retry = 0; retry < 3 && result == (int)SCE_GXM_ERROR_DRIVER; retry++)
		{
			sceKernelDelayThread(2000);
			result = sceGxmCreateRenderTarget(&parameters, &target);
		}
	}
	if (result < 0)
	{
		log_line("gxm: cannot create a %ux%u render target: 0x%08x", width, height, (unsigned)result);
		return NULL;
	}
	return target;
}

static const char clear_vertex_source[] =
	"void main(float3 position, out float4 out_position : POSITION)\n"
	"{\n"
	"	out_position = float4(position, 1.0);\n"
	"}\n";

static const char clear_fragment_source[] =
	"float4 main(uniform float4 color[1] : BUFFER[0]) : COLOR\n"
	"{\n"
	"	return color[0];\n"
	"}\n";

static const char overlay_vertex_source[] =
	"void main(float2 position, float4 color, out float4 out_position : POSITION,\n"
	"	out float4 out_color : COLOR0)\n"
	"{\n"
	"	out_position = float4(position, 0.5, 1.0);\n"
	"	out_color = color;\n"
	"}\n";

static const char overlay_fragment_source[] =
	"float4 main(float4 color : COLOR0) : COLOR\n"
	"{\n"
	"	return color;\n"
	"}\n";

/* the settings panel's Halo 3 text: a character's coverage from the
fonts' atlas (vita_overlay_font.c), in the vertex's colour */
static const char text_vertex_source[] =
	"void main(float2 position, float2 texcoord, float4 color, out float4 out_position : POSITION,\n"
	"	out float2 out_texcoord : TEXCOORD0, out float4 out_color : COLOR0)\n"
	"{\n"
	"	out_position = float4(position, 0.5, 1.0);\n"
	"	out_texcoord = texcoord;\n"
	"	out_color = color;\n"
	"}\n";

static const char text_fragment_source[] =
	"float4 main(float2 texcoord : TEXCOORD0, float4 color : COLOR0, uniform sampler2D atlas) : COLOR\n"
	"{\n"
	"	return float4(color.rgb, color.a * tex2D(atlas, texcoord).a);\n"
	"}\n";

static const char blit_vertex_source[] =
	"void main(float2 position, float2 texcoord, out float4 out_position : POSITION,\n"
	"	out float2 out_texcoord : TEXCOORD0)\n"
	"{\n"
	"	out_position = float4(position, 0.5, 1.0);\n"
	"	out_texcoord = texcoord;\n"
	"}\n";

/* (the brightness curve, c + k * c * (1 - c): halo_brightness_curve,
port_config.c. k is the first of the uniform buffer 0, 0 for the blits that
are not the 3D picture. Part of the blit that is made anyway: no pass) */
static const char blit_fragment_source[] =
	"float4 main(float2 texcoord : TEXCOORD0, uniform sampler2D source, uniform float4 grade[1] : BUFFER[0]) : COLOR\n"
	"{\n"
	"	float3 c = tex2D(source, texcoord).rgb;\n"
	"	return float4(c + grade[0].x * c * (1.0 - c), 1.0);\n"
	"}\n";

float halo_brightness_curve(void);
/* the curve the next blit_texture applies (0: none) */
static float blit_curve;

#ifdef HALO_HALO2
/* ---------- a Halo 3 level's screen curve

A Halo 3 level's frame holds the square root of its light at the level's
exposure, clamped at white (the engine's h3_frame.c). The desktop squares it
back, clips it at the tone curve's white (1.4938) and takes the tone curve
(1.0041 c - 0.15 c^3); the Xbox 360 then shows the toned value through its
display ramp, c^(1 / 1.95) (h3_screen_value). The Vita showed the stored
value as it is: close to that ramp in the shade, but its brights not rolled
off by the tone curve's shoulder. Here
the 3D picture is scaled to the display through that curve, on Halo 3 levels
only, in the blit that is made anyway (the interface is drawn after it, as
the desktop draws it after its pass: the split is made at every scale on
those levels). The curve is a degree-5 polynomial of the stored value
fitted by least squares to the exact one (within one 8-bit step), the
display's brightness setting folded in. No bloom and no auto-exposure (the
level's own exposure, as the bake). HALO_H3_SCREEN_CURVE=0: none (as
before) */
static const char blit_h3_fragment_source[] =
	"float4 main(float2 texcoord : TEXCOORD0, uniform sampler2D source, uniform float4 grade[2] : BUFFER[0]) : COLOR\n"
	"{\n"
	"	float3 s = tex2D(source, texcoord).rgb;\n"
	"	float3 c = ((((grade[1].y * s + grade[1].x) * s + grade[0].w) * s + grade[0].z) * s + grade[0].y) * s + grade[0].x;\n"
	"	return float4(saturate(c), 1.0);\n"
	"}\n";

/* (d3d8_gxm.c's present, on the game's thread: this frame is a Halo 3 level's, not its main menu's) */
volatile int vgxm_h3_screen_level;
/* (the same: this frame is a Halo 2 or Halo 3 game's or their menus' - interface_full_scale) */
volatile int vgxm_interface_title_split;
/* (the program, made at its first use: 0 not tried, -1 failed) */
static long blit_h3_fragment;
static float blit_h3_coefficients[8];
static float blit_h3_brightness = -100.0f;
/* the next blit_texture's program and values (0: the plain blit's) */
static unsigned long blit_program_next;

/* the picture for a stored value s (0..1): the tone curve, then the Xbox 360's display ramp - its toned value
(read back from its 7e3 target, which decodes to the value itself) to the power 1 / 1.95 (the game's gamma ramp,
_gamma_ramp_7e3 with gamma 1.95 at the default setting). HALO_H3_SCREEN_TRANSFER=1: the desktop's fitted 32-step
table instead (d3d8_gl.c's composite, darker under 2% of white) */
static float h3_screen_value(float s)
{
	static const float ramp[36] = { 0.0000f, 0.0137f, 0.0205f, 0.0274f, 0.0342f, 0.0401f, 0.0459f, 0.0528f, 0.0587f, 0.0714f,
		0.0841f, 0.0958f, 0.1075f, 0.1281f, 0.1466f, 0.1632f, 0.1799f, 0.2102f, 0.2366f, 0.2620f, 0.2854f, 0.3294f, 0.3685f,
		0.4057f, 0.4399f, 0.5044f, 0.5630f, 0.6178f, 0.6676f, 0.7615f, 0.8465f, 0.9267f, 1.0f, 1.0f, 1.0f, 1.0f };
	float c = s * s, y, v, t, f;
	int e, i;

	if (c > 1.4938015821857215f)
		c = 1.4938015821857215f;
	c = ((c * -0.15f) * c + 1.0041494251232542f) * c;
	if (c < 0.0f)
		c = 0.0f;
	{
		static int table = -1;

		if (table < 0)
			table = getenv("HALO_H3_SCREEN_TRANSFER") && atoi(getenv("HALO_H3_SCREEN_TRANSFER")) == 1;
		if (!table)
			return powf(c > 1.0f ? 1.0f : c, 1.0f / 1.95f);
	}
	y = (c > 1.0f ? 1.0f : c) * 32.0f;
	if (y <= 0.25f)
		v = y * 512.0f;
	else
	{
		for (e = -2; e < 4 && y >= (float)(2 << (e + 2)) / 4.0f; e++)
			;
		/* (e = floor(log2(y)), at most 4) */
		v = 128.0f * (float)(e + 3) + (y / (e >= 0 ? (float)(1 << e) : 1.0f / (float)(1 << -e)) - 1.0f) * 128.0f;
		if (v > 128.0f * (float)(e + 3) + 127.0f)
			v = 128.0f * (float)(e + 3) + 127.0f;
	}
	t = (v > 1023.0f ? 1023.0f : v) / 32.0f;
	i = (int)t;
	if (i > 31)
		i = 31;
	f = t - (float)i;
	return ramp[i] + (ramp[i + 1] - ramp[i]) * f;
}

/* the curve's polynomial (degree 5) fitted to h3_screen_value then the brightness curve, by least squares */
static void h3_screen_fit(float brightness)
{
	double a[6][7];
	int n, i, j, k;

	memset(a, 0, sizeof(a));
	for (n = 0; n <= 512; n++)
	{
		double s = n / 512.0, p[6], y = h3_screen_value((float)s);

		y = y + brightness * y * (1.0 - y);
		p[0] = 1.0;
		for (i = 1; i < 6; i++)
			p[i] = p[i - 1] * s;
		for (i = 0; i < 6; i++)
		{
			for (j = 0; j < 6; j++)
				a[i][j] += p[i] * p[j];
			a[i][6] += p[i] * y;
		}
	}
	for (i = 0; i < 6; i++)
	{
		int best = i;

		for (k = i + 1; k < 6; k++)
			if ((a[k][i] < 0 ? -a[k][i] : a[k][i]) > (a[best][i] < 0 ? -a[best][i] : a[best][i]))
				best = k;
		for (j = 0; j < 7; j++)
		{
			double t = a[i][j];

			a[i][j] = a[best][j];
			a[best][j] = t;
		}
		for (k = 0; k < 6; k++)
		{
			double m;

			if (k == i || a[i][i] == 0.0)
				continue;
			m = a[k][i] / a[i][i];
			for (j = i; j < 7; j++)
				a[k][j] -= m * a[i][j];
		}
	}
	memset(blit_h3_coefficients, 0, sizeof(blit_h3_coefficients));
	for (i = 0; i < 6; i++)
		blit_h3_coefficients[i] = a[i][i] != 0.0 ? (float)(a[i][6] / a[i][i]) : 0.0f;
}

/* whether this frame's 3D picture takes the Halo 3 screen curve */
static int h3_screen_curve_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		const char *setting = getenv("HALO_H3_SCREEN_CURVE");

		on = !setting || !*setting || atoi(setting) != 0;
	}
	return on && blit_h3_fragment >= 0 && vgxm_h3_screen_level;
}

/* (blit) the curve's program and values set for the next blit_texture; FALSE: none */
static int h3_screen_curve_begin(void)
{
	float brightness;

	if (!h3_screen_curve_on())
		return 0;
	if (!blit_h3_fragment)
	{
		blit_h3_fragment = (long)vgxm_shader_get(blit_h3_fragment_source, 1);
		log_line("gxm: the Halo 3 screen curve's program %s", blit_h3_fragment ? "made" : "did not compile: the picture as stored");
		if (!blit_h3_fragment)
		{
			blit_h3_fragment = -1;
			return 0;
		}
	}
	brightness = halo_brightness_curve();
	if (brightness != blit_h3_brightness)
	{
		blit_h3_brightness = brightness;
		h3_screen_fit(brightness);
	}
	blit_program_next = (unsigned long)blit_h3_fragment;
	return 1;
}
#endif

/* (debug, HALO_MEMORY_LOW) the free memory after a step of the start-up */
static void memory_stage(const char *when)
{
	if (getenv("HALO_MEMORY_LOW") && atoi(getenv("HALO_MEMORY_LOW")))
		vita_host_log_memory(when);
}

int vgxm_initialize(void *arena, unsigned long arena_size)
{
	SceGxmInitializeParams initialize;
	SceGxmContextParams context;
	SceGxmShaderPatcherParams patcher;
	unsigned int index;
	int result;

	memset(&initialize, 0, sizeof(initialize));
	initialize.flags = 0;
	/* (one frame waiting for the display, with two buffers or three: the
	third keeps the GPU from drawing into the one still being scanned out,
	vgxm_display_buffering) */
	initialize.displayQueueMaxPendingCount = 1;
	initialize.displayQueueCallback = display_callback;
	initialize.displayQueueCallbackDataSize = sizeof(struct display_data);
	{
		/* HALO_GXM_PARAMETER_MB: the parameter buffer (tiled primitives per
		scene). The 16 MB default overflows at 848x480 and the GPU falls
		into partial renders: ~75 ms/frame in a fight, 1-4 ms at 640x480 */
		const char *setting = getenv("HALO_GXM_PARAMETER_MB");
		unsigned int megabytes = setting ? (unsigned int)atoi(setting) : 40;

		if (megabytes < 8 || megabytes > 64)
			megabytes = 40;
		initialize.parameterBufferSize = megabytes * 1024 * 1024;
	}
	memory_stage("before the renderer");
	memory_figure_check();
	memory_configure(initialize.parameterBufferSize);
	result = sceGxmInitialize(&initialize);
	if (result < 0)
	{
		log_line("gxm: sceGxmInitialize failed: 0x%08x", (unsigned)result);
		return -1;
	}
	memory_stage("after sceGxmInitialize");
	gxm.notification = sceGxmGetNotificationRegion();
	*gxm.notification = 0;

	if (!block_allocate(&gxm.vdm_ring, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE, 1, "vdm ring") ||
		!block_allocate(&gxm.vertex_ring, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE, 1, "vertex ring") ||
		!block_allocate(&gxm.fragment_ring, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE, 1, "fragment ring") ||
		!block_allocate(&gxm.fragment_usse_ring, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE, 0, "fragment usse ring"))
		return -1;
	sceGxmMapFragmentUsseMemory(gxm.fragment_usse_ring.base, gxm.fragment_usse_ring.size, &gxm.fragment_usse_offset);

	memset(&context, 0, sizeof(context));
	context.hostMem = gxm.context_host_memory;
	context.hostMemSize = sizeof(gxm.context_host_memory);
	context.vdmRingBufferMem = gxm.vdm_ring.base;
	context.vdmRingBufferMemSize = gxm.vdm_ring.size;
	context.vertexRingBufferMem = gxm.vertex_ring.base;
	context.vertexRingBufferMemSize = gxm.vertex_ring.size;
	context.fragmentRingBufferMem = gxm.fragment_ring.base;
	context.fragmentRingBufferMemSize = gxm.fragment_ring.size;
	context.fragmentUsseRingBufferMem = gxm.fragment_usse_ring.base;
	context.fragmentUsseRingBufferMemSize = gxm.fragment_usse_ring.size;
	context.fragmentUsseRingBufferOffset = gxm.fragment_usse_offset;
	result = sceGxmCreateContext(&context, &gxm.context);
	if (result < 0)
	{
		log_line("gxm: sceGxmCreateContext failed: 0x%08x", (unsigned)result);
		return -1;
	}
	{
		/* (debug, issue #9) HALO_GXM_WCLAMP=0 turns the GPU's W clamping
		off, =<value> sets its clamp value; unset keeps GXM's default. For
		telling on the hardware whether models that cross the camera plane
		(a tree's crown overhead, the Chief in the a10 cryo tube looking
		down, a Covenant shield close by) drop out in the GPU's handling of
		vertices behind the camera rather than in the game's culling, which
		matches the drawn frustum in every off-hardware test
		(triage/cull-status.md) */
		const char *setting = getenv("HALO_GXM_WCLAMP");

		if (setting && *setting)
		{
			float value = (float)atof(setting);

			if (value <= 0.0f)
				sceGxmSetWClampEnable(gxm.context, SCE_GXM_WCLAMP_MODE_DISABLED);
			else
			{
				sceGxmSetWClampEnable(gxm.context, SCE_GXM_WCLAMP_MODE_ENABLED);
				sceGxmSetWClampValue(gxm.context, value);
			}
			log_line("gxm: W clamping %s (HALO_GXM_WCLAMP=%s)", value <= 0.0f ? "off" : "on", setting);
		}
	}

	/* the display */
	gxm.display_render_target = render_target_for(DISPLAY_WIDTH, DISPLAY_HEIGHT);
	for (index = 0; index < DISPLAY_BUFFERS_AT_START; index++)
	{
		void *memory = block_allocate(&gxm.display_memory[index], SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
			4 * DISPLAY_STRIDE * DISPLAY_HEIGHT, 1, "display");

		if (!memory)
			return -1;
		memory_bytes[_memory_display] += gxm.display_memory[index].size;
		memset(memory, 0, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT);
		sceGxmColorSurfaceInit(&gxm.display_surface[index], SCE_GXM_COLOR_FORMAT_A8B8G8R8,
			SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
			DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE, memory);
		sceGxmSyncObjectCreate(&gxm.display_sync[index]);
	}
	gxm.display_made = gxm.display_count = DISPLAY_BUFFERS_AT_START;
	gxm.display_wanted = DISPLAY_BUFFERS_AT_START;
	gxm.back_buffer = 0;
	gxm.front_buffer = DISPLAY_BUFFERS_AT_START - 1;

	memory_stage("after the context and the display buffers");
	buffer_sizes_configure();
	/* the shader patcher */
	if (!block_allocate(&gxm.patcher_buffer, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, PATCHER_BUFFER_SIZE, 1, "patcher") ||
		!block_allocate(&gxm.patcher_vertex_usse, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, PATCHER_USSE_SIZE, 0, "patcher vertex usse") ||
		!block_allocate(&gxm.patcher_fragment_usse, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, PATCHER_USSE_SIZE, 0, "patcher fragment usse"))
		return -1;
	sceGxmMapVertexUsseMemory(gxm.patcher_vertex_usse.base, gxm.patcher_vertex_usse.size, &gxm.patcher_vertex_usse_offset);
	sceGxmMapFragmentUsseMemory(gxm.patcher_fragment_usse.base, gxm.patcher_fragment_usse.size, &gxm.patcher_fragment_usse_offset);
	memset(&patcher, 0, sizeof(patcher));
	patcher.hostAllocCallback = patcher_host_alloc;
	patcher.hostFreeCallback = patcher_host_free;
	patcher.bufferMem = gxm.patcher_buffer.base;
	patcher.bufferMemSize = gxm.patcher_buffer.size;
	patcher.vertexUsseMem = gxm.patcher_vertex_usse.base;
	patcher.vertexUsseMemSize = gxm.patcher_vertex_usse.size;
	patcher.vertexUsseOffset = gxm.patcher_vertex_usse_offset;
	patcher.fragmentUsseMem = gxm.patcher_fragment_usse.base;
	patcher.fragmentUsseMemSize = gxm.patcher_fragment_usse.size;
	patcher.fragmentUsseOffset = gxm.patcher_fragment_usse_offset;
	result = sceGxmShaderPatcherCreate(&patcher, &gxm.patcher);
	if (result < 0)
	{
		log_line("gxm: sceGxmShaderPatcherCreate failed: 0x%08x", (unsigned)result);
		return -1;
	}

	/* the game's memory, the rings and the texture pool */
	memory_stage("after the patcher");
	result = sceGxmMapMemory(arena, arena_size, SCE_GXM_MEMORY_ATTRIB_READ | SCE_GXM_MEMORY_ATTRIB_WRITE);
	if (result < 0)
	{
		log_line("gxm: cannot map the memory window: 0x%08x", (unsigned)result);
		return -1;
	}
	memory_stage("after the window is mapped");
	for (index = 0; index < RING_COUNT; index++)
	{
		if (!block_allocate(&gxm.rings[index], SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, RING_SIZE, 1, "frame ring"))
			return -1;
		if (!block_allocate(&gxm.worker_rings[index], SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, WORKER_RING_SIZE, 1, "worker ring"))
			return -1;
	}
	memory_stage("after the rings");
	if (!pool_initialize())
		return -1;
	if (block_allocate(&gxm.visibility, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
		RING_COUNT * VISIBILITY_CORES * VISIBILITY_CORE_STRIDE, 1, "visibility"))
		memset(gxm.visibility.base, 0, gxm.visibility.size);
	gxm.visibility_bound = -1;

	memory_stage("after the texture pool and the visibility buffer");
	shader_ids_make();
	shader_cache_check();
	gxm.clear_vertex = vgxm_shader_get(clear_vertex_source, 0);
	gxm.clear_fragment = vgxm_shader_get(clear_fragment_source, 1);
	gxm.blit_vertex = vgxm_shader_get(blit_vertex_source, 0);
	gxm.blit_fragment = vgxm_shader_get(blit_fragment_source, 1);
	gxm.overlay_vertex = vgxm_shader_get(overlay_vertex_source, 0);
	gxm.overlay_fragment = vgxm_shader_get(overlay_fragment_source, 1);
	gxm.text_vertex = vgxm_shader_get(text_vertex_source, 0);
	gxm.text_fragment = vgxm_shader_get(text_fragment_source, 1);
	{
		const char *setting = getenv("XV_FPS");

		gxm.overlay_programs = gxm.overlay_vertex && gxm.overlay_fragment;
		/* (1: the full overlay, 2: frames per second only) */
		gxm.overlay_enabled = setting && gxm.overlay_programs ? atoi(setting) : 0;
	}
	if (!gxm.clear_vertex || !gxm.clear_fragment || !gxm.blit_vertex || !gxm.blit_fragment)
	{
		log_line("gxm: the built-in programs do not compile");
		return -1;
	}
	memory_stage("after the shipped shaders");
	shader_precompile();
	{
		const char *setting = getenv("HALO_UPSCALE_FILTER");

		gxm.upscale_filter = setting && atoi(setting) == 1;
	}
	gxm.ready = 1;
	vita_host_log_memory("with the renderer up");
	log_line("gxm: ready: %ux%u display, %u MB rings, %u MB texture pool (made as it fills), window %p (%lu MB) mapped",
		DISPLAY_WIDTH, DISPLAY_HEIGHT, RING_COUNT * RING_SIZE >> 20, POOL_BYTES >> 20, arena, arena_size >> 20);
	return 0;
}

/* ---------- memory */

/* (the sizes above) env.txt's, each from 256 KB up to 32 MB; logged when
any is set */
static void buffer_sizes_configure(void)
{
	static const struct { const char *name; unsigned int *size; } settings[] = {
		{ "HALO_GXM_RING_KB", &ring_size }, { "HALO_GXM_WORKER_RING_KB", &worker_ring_size },
		{ "HALO_GXM_PATCHER_KB", &patcher_buffer_size }, { "HALO_GXM_PATCHER_USSE_KB", &patcher_usse_size } };
	unsigned int index, changed = 0;

	for (index = 0; index < sizeof(settings) / sizeof(settings[0]); index++)
	{
		const char *setting = getenv(settings[index].name);
		long kilobytes = setting ? atol(setting) : 0;

		if (kilobytes >= 256 && kilobytes <= 32 * 1024)
		{
			*settings[index].size = (unsigned int)kilobytes * 1024;
			changed = 1;
		}
	}
	if (changed)
		log_line("gxm: frame rings %u KB each, worker rings %u KB each, shader patcher %u KB + 2 x %u KB (env.txt)",
			ring_size / 1024, worker_ring_size / 1024, patcher_buffer_size / 1024, patcher_usse_size / 1024);
}

/* (debug, HALO_RING_LOG=1) who asks the frame ring for how much: bytes and
asks by caller since the last 300-frame line, the largest first */
enum { RING_SITES = 12 };
static struct { void *caller; unsigned int bytes, asks; } ring_sites[RING_SITES];
static int ring_log = -1;

static void ring_sites_log(void)
{
	int index;

	for (index = 0; index < RING_SITES && ring_sites[index].caller; index++)
		log_line("gxm: ring: %u KB in %u asks for %p", ring_sites[index].bytes / 1024, ring_sites[index].asks,
			ring_sites[index].caller);
	memset(ring_sites, 0, sizeof(ring_sites));
}

void *vgxm_ring_alloc(unsigned long size, unsigned long alignment)
{
	if (ring_log < 0)
		ring_log = getenv("HALO_RING_LOG") && atoi(getenv("HALO_RING_LOG"));
	if (ring_log)
	{
		void *caller = __builtin_return_address(0);
		int index;

		for (index = 0; index < RING_SITES - 1 && ring_sites[index].caller && ring_sites[index].caller != caller; index++)
			;
		ring_sites[index].caller = caller;
		ring_sites[index].bytes += (unsigned int)size;
		ring_sites[index].asks++;
	}
	/* (two threads allocate: the game's records and the worker's own) */
	unsigned int reserved = __atomic_fetch_add(&gxm.ring_offset, (unsigned int)(size + alignment), __ATOMIC_RELAXED);
	unsigned int offset = ALIGN(reserved, (unsigned int)alignment);

	if (offset + size > RING_SIZE)
	{
		static unsigned int reported;

		if (reported++ < 8)
			log_line("gxm: the frame ring is full (%u bytes)", RING_SIZE);
		return NULL;
	}
	return (unsigned char *)gxm.rings[gxm.ring_index].base + offset;
}

/* the worker thread's GPU-visible bytes for the frame it is executing (one
thread: no atomics); the ring is reused four presents later, when the GPU,
at most two frames behind, is done with it */
void *vgxm_worker_alloc(unsigned long size, unsigned long alignment)
{
	unsigned int offset = ALIGN(gxm.worker_ring_offset, (unsigned int)alignment);

	if (offset + size > WORKER_RING_SIZE)
	{
		static unsigned int reported;

		if (reported++ < 8)
			log_line("gxm: the worker ring is full (%u bytes)", WORKER_RING_SIZE);
		return NULL;
	}
	gxm.worker_ring_offset = offset + (unsigned int)size;
	if (gxm.worker_ring_offset > worker_ring_offset_peak)
		worker_ring_offset_peak = gxm.worker_ring_offset;
	return (unsigned char *)gxm.worker_rings[gxm.worker_ring_index].base + offset;
}

void vgxm_ring_next(unsigned long frame)
{
	if (gxm.ring_offset > gxm.ring_offset_peak)
		gxm.ring_offset_peak = gxm.ring_offset;
	gxm.ring_index = (unsigned int)(frame % RING_COUNT);
	__atomic_store_n(&gxm.ring_offset, 0u, __ATOMIC_RELEASE);
}

void *vgxm_pool_alloc(unsigned long size, unsigned long alignment)
{
	return pool_allocate(size, alignment);
}

void vgxm_pool_reset(void)
{
	if (gxm.in_scene)
	{
		sceGxmEndScene(gxm.context, NULL, NULL);
		gxm.in_scene = 0;
	}
	sceGxmFinish(gxm.context);
	/* (the sequential indices live at the pool's start and survive resets) */
	if (!pool_floor)
		pool_floor = 65536 * 2;
	pool_forget();
}

unsigned long vgxm_pool_held(void)
{
	return pool_held();
}

unsigned long vgxm_pool_release(void)
{
	if (gxm.in_scene)
	{
		sceGxmEndScene(gxm.context, NULL, NULL);
		gxm.in_scene = 0;
	}
	sceGxmFinish(gxm.context);
	if (!pool_floor)
		pool_floor = 65536 * 2;
	return pool_release();
}

int vgxm_pool_segment_of(const void *memory)
{
	return pool_segment_of(memory);
}

int vgxm_pool_recycle(void **base, unsigned long *size, const unsigned long *segment_frames, unsigned long frame)
{
	/* (as vgxm_pool_reset: the GPU done with every texture before one's
	memory is decoded into again) */
	if (gxm.in_scene)
	{
		sceGxmEndScene(gxm.context, NULL, NULL);
		gxm.in_scene = 0;
	}
	sceGxmFinish(gxm.context);
	if (!pool_floor)
		pool_floor = 65536 * 2;
	return pool_recycle(base, size, segment_frames, frame);
}

unsigned long vgxm_pool_used(void)
{
	return pool_offset + pool_jumbo_bytes;
}

/* ---------- shaders */

static SceShaccCgSourceFile shacccg_source;

static SceShaccCgSourceFile *shacccg_open(const char *name, const SceShaccCgSourceLocation *included_from,
	const SceShaccCgCompileOptions *options, const char **error)
{
	(void)name;
	(void)included_from;
	(void)options;
	(void)error;
	return &shacccg_source;
}

static SceShaccCgCallbackList shacccg_callbacks;

/* ---------- the shader compiler's heap

SceShaccCg allocates through the callbacks it is given, and was given the
C heap's malloc and free: newlib's 48 MB, which the game, the system's
libraries and the renderer share, ~42 MB of it in use at the main menu.
Measured in Vita3K (its SceShaccCg is the device's own, Oct 8 2026, with
the shipped programs off so that every one compiled): the first compile
kept 1.5 MB of it, each later one a few KB to 550 KB more (the compiler
keeps what it grew to), and one program wanted 6 MB at once and left 4 MB
behind when it failed: 6.9 MB kept after 26 compiles, 1.4 MB of the heap
left, and the next custom map refused ("there is not enough memory for
it"). On the owner's Vita (Oct 8, test 8), after Yoyorast Island, carousel
and Extinction in one session, the compiles of Extinction's programs ran
the C heap out: 113 programs did not compile ("fatal internal error"), the
game's own allocations failed (its bitmaps' rebuilds, the menus' tag check:
"this map file is damaged") and it crashed.

So the compiler has a heap of its own: TLSF (port/third_party/tlsf) in a
memory block of user RAM (HALO_SHADER_HEAP_MB, 10 by default), made at the
first compile (a session that compiles nothing - its programs shipped or
on the memory card - never makes it). Past it the compiler may borrow from
the C heap only while that keeps SHADER_HEAP_C_RESERVE free for the game;
an allocation it has no room for is refused (NULL), the compile fails
("fatal internal error", as it did when newlib's heap was full) and that
program's surfaces are not drawn, while the game goes on. In Vita3K with
every program compiled (the shipped ones off), 50 programs took the heap
to 7.0 MB at most and left 4.0 MB in it. The compiler is never released:
sceShaccCgReleaseCompiler after a failed compile took a recursive lock and
called sceClibAbort (Vita3K, Oct 8 2026, with this heap and with
SceLibKernel's mspace alike), which ends the process on the hardware, and
the compile after a release faulted in Oct 2's test. A program compiled is
kept on the memory card (cache_write_file), so a session compiles each one
once and the next session not at all. Without the block (no room), the C
heap is used as before. Allocations carry their size in front (8 bytes)
for the heap's figures. */
/* newlib's fixed C heap (vita_main.c) */
extern unsigned int _newlib_heap_size_user;

#define SHADER_HEAP_DEFAULT_MB 10
#define SHADER_HEAP_C_RESERVE (8u * 1024 * 1024)
#define SHADER_HEAP_HEADER 8
#define SHADER_HEAP_POOLS 16

/* A device build of the Halo 2/3 modes (HALO_VITA_SMALL_BUFFERS) grows the heap
as the compiler asks, a block of user RAM of 1 MB or more at a time
(HALO_SHADER_HEAP_STEP_MB), up to HALO_SHADER_HEAP_MB in all, rather than
taking all 10 MB at the first compile: a level that compiles one new program
in play has 20 MB of user RAM to spare on a Vita, and the compiler kept 1.5 MB
after its first compile and 7 MB at most after 50 (an allocation of 6 MB at
once gets a block of its own). Other builds take the whole heap at once, as
before (a step of 0). */
#if defined(HALO_VITA_SMALL_BUFFERS)
#define SHADER_HEAP_DEFAULT_STEP_MB 1
#else
#define SHADER_HEAP_DEFAULT_STEP_MB 0
#endif

static struct
{
	/* the blocks the heap is made of; size = their sum, most = its limit, step = a new block's least size */
	SceUID blocks[SHADER_HEAP_POOLS];
	unsigned char *bases[SHADER_HEAP_POOLS];
	unsigned long sizes[SHADER_HEAP_POOLS];
	int block_count;
	unsigned long size, most, step;
	tlsf_t heap;
	/* bytes given out (with their headers) now and at most */
	unsigned long in_use, peak;
	/* compiles; compiles that found the heap full; allocations it borrowed
	from the C heap */
	unsigned long compiles, exhausted, borrowed;
	/* an allocation the heap refused since the last compile began */
	volatile int refused;
} shader_heap;

static int shader_heap_owns(const void *pointer)
{
	int index;

	if (!shader_heap.heap)
		return 0;
	for (index = 0; index < shader_heap.block_count; index++)
		if ((const unsigned char *)pointer >= shader_heap.bases[index] &&
			(const unsigned char *)pointer < shader_heap.bases[index] + shader_heap.sizes[index])
		{
			return 1;
		}
	return 0;
}

/* a block of user RAM of at least bytes (whole megabytes) added to the heap (the first one made it), if the limit
allows; 0 if not */
static int shader_heap_grow(unsigned long bytes)
{
	unsigned long size = (bytes + 0xFFFFFUL) & ~0xFFFFFUL;
	void *base = NULL;
	SceUID block;

	if (size < shader_heap.step)
		size = shader_heap.step;
	if (shader_heap.size + size > shader_heap.most)
		size = shader_heap.most - shader_heap.size;
	if (size < bytes || shader_heap.block_count >= SHADER_HEAP_POOLS)
		return 0;
	block = sceKernelAllocMemBlock("shader compiler heap", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, NULL);
	if (block < 0)
		return 0;
	if (sceKernelGetMemBlockBase(block, &base) < 0 || !base ||
		!(shader_heap.heap ? (void *)tlsf_add_pool(shader_heap.heap, base, size) :
			(void *)(shader_heap.heap = tlsf_create_with_pool(base, size))))
	{
		sceKernelFreeMemBlock(block);
		return 0;
	}
	shader_heap.blocks[shader_heap.block_count] = block;
	shader_heap.bases[shader_heap.block_count] = base;
	shader_heap.sizes[shader_heap.block_count++] = size;
	shader_heap.size += size;
	return 1;
}

static void *shader_heap_malloc(unsigned int size)
{
	unsigned char *block;

	if (!shader_heap.heap)
		return malloc(size);
	block = size <= 0x7fffffffU - SHADER_HEAP_HEADER ? tlsf_malloc(shader_heap.heap, size + SHADER_HEAP_HEADER) : NULL;
	/* (a heap that grows: a block more, with room for this one and the pool's own words) */
	if (!block && size <= 0x7fffffffU - SHADER_HEAP_HEADER - 4096 &&
		shader_heap_grow(size + SHADER_HEAP_HEADER + tlsf_pool_overhead() + tlsf_alloc_overhead() + 64))
	{
		block = tlsf_malloc(shader_heap.heap, size + SHADER_HEAP_HEADER);
	}
	if (!block)
	{
		/* (the C heap's, while it keeps its reserve) */
		void *borrowed = NULL;

		if (size < SHADER_HEAP_C_RESERVE &&
			(unsigned long)mallinfo().uordblks + size + SHADER_HEAP_C_RESERVE <= _newlib_heap_size_user)
		{
			borrowed = malloc(size);
		}
		if (!borrowed)
			shader_heap.refused = 1;
		else
			shader_heap.borrowed++;
		return borrowed;
	}
	*(unsigned int *)block = size + SHADER_HEAP_HEADER;
	shader_heap.in_use += size + SHADER_HEAP_HEADER;
	if (shader_heap.in_use > shader_heap.peak)
		shader_heap.peak = shader_heap.in_use;
	return block + SHADER_HEAP_HEADER;
}

static void shader_heap_free(void *pointer)
{
	unsigned char *block;

	if (!pointer)
		return;
	if (!shader_heap_owns(pointer))
	{
		free(pointer);
		return;
	}
	block = (unsigned char *)pointer - SHADER_HEAP_HEADER;
	shader_heap.in_use -= *(unsigned int *)block;
	tlsf_free(shader_heap.heap, block);
}

/* the heap's (first) block, if there is none yet */
static void shader_heap_make(void)
{
	const char *setting = getenv("HALO_SHADER_HEAP_MB"), *step = getenv("HALO_SHADER_HEAP_STEP_MB");
	long megabytes = setting ? atol(setting) : SHADER_HEAP_DEFAULT_MB;
	long step_megabytes = step ? atol(step) : SHADER_HEAP_DEFAULT_STEP_MB;

	if (shader_heap.heap || megabytes <= 0)
		return;
	shader_heap.most = (unsigned long)megabytes * 1024 * 1024;
	shader_heap.step = step_megabytes > 0 && step_megabytes < megabytes ? (unsigned long)step_megabytes * 1024 * 1024 :
		shader_heap.most;
	if (!shader_heap_grow(shader_heap.step))
	{
		log_line("gxm: no room for the shader compiler's %lu MB heap: it compiles in the C heap",
			shader_heap.step >> 20);
		shader_heap.heap = NULL;
		shader_heap.size = shader_heap.most = 0;
		return;
	}
	shader_heap.in_use = shader_heap.peak = 0;
}

/* (the logs) the compiler heap's line */
static void shader_heap_describe(char *text, size_t size)
{
	if (shader_heap.heap)
		snprintf(text, size, "shader compiler heap %lu KB in use (peak %lu) of %lu KB in %d blocks (%lu most), %lu compiles, %lu borrowed, %lu no room",
			shader_heap.in_use / 1024, shader_heap.peak / 1024, shader_heap.size / 1024, shader_heap.block_count,
			shader_heap.most / 1024, shader_heap.compiles, shader_heap.borrowed, shader_heap.exhausted);
	else
		snprintf(text, size, "shader compiler heap not made");
}

static int shacccg_start(void)
{
	static const char *const paths[] = {
		"ur0:data/libshacccg.suprx", "ux0:data/libshacccg.suprx", "ux0:data/xita/libshacccg.suprx",
	};
	unsigned int index;

	if (gxm.shacccg_ready)
		return gxm.shacccg_ready > 0;
	gxm.shacccg_ready = -1;
	for (index = 0; index < sizeof(paths) / sizeof(paths[0]); index++)
	{
		SceIoStat stat;

		if (sceIoGetstat(paths[index], &stat) < 0)
			continue;
		if (sceKernelLoadStartModule(paths[index], 0, NULL, 0, NULL, NULL) >= 0)
		{
			/* (its own heap: shader_heap) */
			sceShaccCgSetDefaultAllocator(shader_heap_malloc, shader_heap_free);
			sceShaccCgInitializeCallbackList(&shacccg_callbacks, SCE_SHACCCG_TRIVIAL);
			shacccg_callbacks.openFile = shacccg_open;
			gxm.shacccg_ready = 1;
			log_line("gxm: shader compiler %s", sceShaccCgGetVersionString());
			return 1;
		}
	}
	log_line("gxm: no libshacccg.suprx (ur0:data/): shaders cannot be compiled");
	return 0;
}

/* what the compiler is told besides the source: compile() takes it from
here, and its text is hashed into the compile id (vita_shader_cache.h), so
a program cached or shipped with other settings is never used */
static const struct
{
	int optimization_level, warning_level, locale;
	const char *main_file, *entry;
} shader_compile_settings = { 3, 1, SCE_SHACCCG_ENGLISH, "halo.cg", "main" };

static struct vshc_ids shader_ids;

static void shader_ids_make(void)
{
	char settings[160];

	snprintf(settings, sizeof(settings), "shacc profiles %d/%d optimization %d warnings %d locale %d file %s entry %s",
		(int)SCE_SHACCCG_PROFILE_VP, (int)SCE_SHACCCG_PROFILE_FP, shader_compile_settings.optimization_level,
		shader_compile_settings.warning_level, shader_compile_settings.locale, shader_compile_settings.main_file,
		shader_compile_settings.entry);
	shader_ids.compile_id = vshc_compile_id(settings);
	shader_ids.generator_id = VSHC_GENERATOR_ID;
	log_line("gxm: shader ids: compile %016llx, generator %016llx", (unsigned long long)shader_ids.compile_id,
		(unsigned long long)shader_ids.generator_id);
}

/* (the logs) the C heap's bytes the compiles left behind, all told */
static volatile long compile_heap_kept;

static SceGxmProgram *compile_once(const char *source, int fragment);

/* a malloc'd GXP program for the source (the C heap's, not the compiler's),
or NULL */
static SceGxmProgram *compile(const char *source, int fragment)
{
	SceGxmProgram *program = NULL;
	long heap_before = mallinfo().uordblks;

	if (!shacccg_start())
		return NULL;
	shader_heap_make();
	shader_heap.refused = 0;
	program = compile_once(source, fragment);
	shader_heap.compiles++;
	if (!program && shader_heap.refused)
		shader_heap.exhausted++;
	compile_heap_kept += (long)mallinfo().uordblks - heap_before - (program ? (long)sceGxmProgramGetSize(program) : 0);
	return program;
}

/* compile's one attempt */
static SceGxmProgram *compile_once(const char *source, int fragment)
{
	SceShaccCgCompileOptions options;
	const SceShaccCgCompileOutput *output;
	SceGxmProgram *program = NULL;
	int index;

	sceShaccCgInitializeCompileOptions(&options);
	options.mainSourceFile = shader_compile_settings.main_file;
	options.targetProfile = fragment ? SCE_SHACCCG_PROFILE_FP : SCE_SHACCCG_PROFILE_VP;
	options.entryFunctionName = shader_compile_settings.entry;
	options.locale = shader_compile_settings.locale;
	options.optimizationLevel = shader_compile_settings.optimization_level;
	options.warningLevel = shader_compile_settings.warning_level;
	shacccg_source.fileName = shader_compile_settings.main_file;
	shacccg_source.text = source;
	shacccg_source.size = strlen(source);
	output = sceShaccCgCompileProgram(&options, &shacccg_callbacks, 0);
	if (!output)
		return NULL;
	if (output->programData && output->programSize)
	{
		program = malloc(output->programSize);
		if (program)
			memcpy(program, output->programData, output->programSize);
		else
			log_line("gxm: no room in the C heap for a compiled %u byte program", (unsigned)output->programSize);
	}
	else
	{
		{
			/* (the heaps: a compile that fails for want of memory says
			"fatal internal error") */
			struct mallinfo heap = mallinfo();
			char compiler_heap[160];

			shader_heap_describe(compiler_heap, sizeof(compiler_heap));
			log_line("gxm: a %s program does not compile (%s%s; C heap %d KB in use, %d KB free of %d KB)",
				fragment ? "fragment" : "vertex", compiler_heap, shader_heap.refused ? ", which refused an allocation" : "",
				heap.uordblks / 1024, heap.fordblks / 1024, heap.arena / 1024);
		}
		for (index = 0; index < output->diagnosticCount; index++)
		{
			const SceShaccCgDiagnosticMessage *message = &output->diagnostics[index];

			if (message->level >= SCE_SHACCCG_DIAGNOSTIC_LEVEL_ERROR)
				log_line("gxm: shader line %d: %s", message->location ? (int)message->location->lineNumber : -1,
					message->message ? message->message : "");
		}
	}
	sceShaccCgDestroyCompileOutput(output);
	return program;
}

#define source_hash vshc_source_hash

/* the cached program for the hash (malloc'd), or NULL. A file is used only
if its header (vita_shader_cache.h) says it is this build's program for
that very Cg and its bytes are the ones written: a file cut short (the
process killed while writing it), damaged, written by another build or not
a program, registered, can hang the patcher or the GPU or draw nothing (a
black screen, issue #28) at every run - so it is removed and compiled again */
static SceGxmProgram *cache_read(uint64_t hash)
{
	char path[128];
	SceUID file;
	SceIoStat stat;
	SceGxmProgram *program = NULL;
	unsigned char header[VSHC_HEADER_SIZE];
	uint32_t size = 0;
	enum vshc_result result;

	snprintf(path, sizeof(path), "%s/" SHADER_NAME "/%016llx.gxp", SHADER_PARENT, (unsigned long long)hash);
	if (sceIoGetstat(path, &stat) < 0 || stat.st_size <= 0)
		return NULL;
	file = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (file < 0)
		return NULL;
	if (stat.st_size < VSHC_HEADER_SIZE || sceIoRead(file, header, VSHC_HEADER_SIZE) != VSHC_HEADER_SIZE)
		result = VSHC_SHORT;
	else if ((result = vshc_header_check(header, (size_t)stat.st_size, &shader_ids, hash, &size)) == VSHC_OK)
	{
		program = memalign(16, size);
		if (!program)
		{
			sceIoClose(file);
			return NULL;
		}
		if (sceIoRead(file, program, size) != (int)size)
			result = VSHC_SHORT;
		else if ((result = vshc_program_check(header, program, size)) == VSHC_OK &&
			(sceGxmProgramCheck(program) < 0 || sceGxmProgramGetSize(program) != size))
			result = VSHC_NOT_PROGRAM;
	}
	sceIoClose(file);
	if (result != VSHC_OK)
	{
		log_line("gxm: shader cache %016llx %s (%ld bytes), removed", (unsigned long long)hash,
			vshc_result_name(result), (long)stat.st_size);
		free(program);
		sceIoRemove(path);
		return NULL;
	}
	return program;
}

/* the memory card through vshc_fs (vita_shader_cache.h) */
static int fs_rename(void *context, const char *from, const char *to)
{
	(void)context;
	return sceIoRename(from, to);
}

static int fs_make_directory(void *context, const char *path)
{
	(void)context;
	return sceIoMkdir(path, 0777);
}

static int fs_remove(void *context, const char *path)
{
	(void)context;
	return sceIoRemove(path);
}

static int fs_remove_directory(void *context, const char *path)
{
	(void)context;
	return sceIoRmdir(path);
}

static int fs_write_text(void *context, const char *path, const char *text)
{
	SceUID file = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	int written;

	(void)context;
	if (file < 0)
		return file;
	written = sceIoWrite(file, text, strlen(text));
	sceIoClose(file);
	return written == (int)strlen(text) ? 0 : -1;
}

static int fs_exists(void *context, const char *path)
{
	SceIoStat stat;

	(void)context;
	return sceIoGetstat(path, &stat) >= 0;
}

static int fs_read_head(void *context, const char *path, void *buffer, unsigned int size)
{
	SceUID file = sceIoOpen(path, SCE_O_RDONLY, 0);
	int count;

	(void)context;
	if (file < 0)
		return file;
	count = sceIoRead(file, buffer, size);
	sceIoClose(file);
	return count;
}

static int fs_list(void *context, const char *path, void (*each)(void *argument, const char *name), void *argument)
{
	SceUID listing = sceIoDopen(path);
	SceIoDirent entry;

	(void)context;
	if (listing < 0)
		return listing;
	memset(&entry, 0, sizeof(entry));
	while (sceIoDread(listing, &entry) > 0)
	{
		if (strcmp(entry.d_name, ".") && strcmp(entry.d_name, ".."))
			each(argument, entry.d_name);
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(listing);
	return 0;
}

static const struct vshc_fs memory_card = { NULL, fs_rename, fs_make_directory, fs_remove, fs_remove_directory,
	fs_write_text, fs_exists, fs_read_head, fs_list };

/* At start-up: the memory card's cache is this build's, or it is put
aside. The id file there names the compile and generator ids of the build
that wrote the cache; when they are not this build's (an update, or a cache
from before the ids), the folder is renamed to shaders.old-<n> in one
operation and an empty one made in its place (vshc_retire): removing its
files one by one here kept a Vita on a black screen for 65 s (632 files,
v1.1.0). The old folder is removed later, in the background
(shader_sweep_start). Each file's own header is checked when it is read as
well (cache_read), so a file of another build is never used either way. */
static void shader_cache_check(void)
{
	char folder[128], id_path[160], id_temporary[160];
	char contents[64], text[64], old_ids[64];
	SceUID file;
	int length = 0, created, index = 0;
	unsigned long long before = sceKernelGetProcessTimeWide();
	enum vshc_retire_result result = VSHC_RETIRE_RENAMED;

	shader_path(folder, sizeof(folder), "");
	shader_path(id_path, sizeof(id_path), "/" VSHC_ID_FILE_NAME);
	shader_path(id_temporary, sizeof(id_temporary), "/" VSHC_ID_FILE_NAME ".tmp");
	created = sceIoMkdir(folder, 0777) >= 0;
	if (!created && (file = sceIoOpen(id_path, SCE_O_RDONLY, 0)) >= 0)
	{
		length = sceIoRead(file, contents, sizeof(contents) - 1);
		sceIoClose(file);
		if (length < 0)
			length = 0;
	}
	if (!created && vshc_id_matches(contents, (size_t)length, &shader_ids))
		return;
	/* (a folder just made is empty: nothing to put aside) */
	if (!created)
	{
		result = vshc_retire(&memory_card, SHADER_PARENT, SHADER_NAME, &index);
		contents[length] = 0;
		snprintf(old_ids, sizeof(old_ids), "%.*s", (int)strcspn(contents, "\r\n"), contents);
		log_line("gxm: shader cache made by another build (%s; this build %016llx %016llx): %s (%.1f ms)",
			length > 0 ? old_ids : "no id file", (unsigned long long)shader_ids.compile_id,
			(unsigned long long)shader_ids.generator_id,
			result == VSHC_RETIRE_RENAMED ? "moved aside, removed in the background" :
			result == VSHC_RETIRE_IN_PLACE ? "the folder cannot be renamed: its old files are removed in the background" :
				"the folder cannot be renamed or marked: its old files stay (each refused when read)",
			(sceKernelGetProcessTimeWide() - before) / 1000.0);
		if (result == VSHC_RETIRE_RENAMED)
			log_line("gxm: old shader cache now %s" VSHC_OLD_FOLDER_SUFFIX "%d", folder, index);
	}
	vshc_id_text(text, sizeof(text), &shader_ids);
	if ((file = sceIoOpen(id_temporary, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666)) >= 0)
	{
		int written = sceIoWrite(file, text, strlen(text));

		sceIoClose(file);
		if (written == (int)strlen(text))
		{
			sceIoRemove(id_path);
			sceIoRename(id_temporary, id_path);
		}
		else
			sceIoRemove(id_temporary);
	}
}

/* ---------- the old caches' clean-up

Another build's cache folders (shaders.old-<n>, or the cache folder itself
marked to be swept in place: vita_shader_cache.h) are removed by a thread of
the lowest priority, started once the game is up (SHADER_SWEEP_FRAME frames
presented). It removes one file at a time and only while the game has read
no file for SHADER_SWEEP_QUIET_US (vita_host_file_read_note: a level
loading, textures or sounds streaming), so the memory card stays the
game's. Quitting part way leaves the rest for the next start.
HALO_SHADER_SWEEP=0 leaves the old folders alone. */
#define SHADER_SWEEP_FRAME 300
#define SHADER_SWEEP_QUIET_US 1000000ULL
#define SHADER_SWEEP_POLL_US 100000
#define SHADER_SWEEP_GAP_US 20000

static volatile unsigned int file_reads;

void vita_host_file_read_note(void)
{
	__atomic_add_fetch(&file_reads, 1, __ATOMIC_RELAXED);
}

static struct
{
	unsigned int reads;
	unsigned long long quiet_since, waited_us;
	int started;
} shader_sweep;

/* before each removal: waits until the game has read no file for a while */
static int shader_sweep_pace(void *argument)
{
	(void)argument;
	for (;;)
	{
		unsigned int reads = __atomic_load_n(&file_reads, __ATOMIC_RELAXED);
		unsigned long long now = sceKernelGetProcessTimeWide();

		if (reads != shader_sweep.reads)
		{
			shader_sweep.reads = reads;
			shader_sweep.quiet_since = now;
		}
		else if (now - shader_sweep.quiet_since >= SHADER_SWEEP_QUIET_US)
			break;
		sceKernelDelayThread(SHADER_SWEEP_POLL_US);
		shader_sweep.waited_us += SHADER_SWEEP_POLL_US;
	}
	sceKernelDelayThread(SHADER_SWEEP_GAP_US);
	return 1;
}

static int shader_sweep_thread(SceSize size, void *argument)
{
	struct vshc_sweep_counts counts;
	unsigned long long before = sceKernelGetProcessTimeWide();
	int done;

	(void)size;
	(void)argument;
	/* (Fourth core helpers: removing files is nothing a frame waits for) */
	vita_host_fourth_core_join("shader cache clean-up", 2);
	if (vshc_sweep_pending(&memory_card, SHADER_PARENT, SHADER_NAME))
	{
		shader_sweep.reads = __atomic_load_n(&file_reads, __ATOMIC_RELAXED);
		shader_sweep.quiet_since = before;
		done = vshc_sweep(&memory_card, SHADER_PARENT, SHADER_NAME, &shader_ids, shader_sweep_pace, NULL, &counts);
		log_line("gxm: old shader cache clean-up: %lu old files removed in %.1f s (%.1f s of it waiting for the "
			"game's file reads), %lu old folder%s removed%s", counts.removed,
			(sceKernelGetProcessTimeWide() - before) / 1e6, shader_sweep.waited_us / 1e6, counts.folders,
			counts.folders == 1 ? "" : "s",
			done ? "" : counts.left ? ", files not the cache's left in place" : ", the rest at the next start");
	}
	return sceKernelExitDeleteThread(0);
}

/* (from vgxm_present, on the thread that presents) */
static void shader_sweep_start(void)
{
	const char *setting = getenv("HALO_SHADER_SWEEP");
	SceUID thread;

	shader_sweep.started = 1;
	if (setting && atoi(setting) == 0)
		return;
	/* (191: the lowest priority a user thread has; any core) */
	thread = sceKernelCreateThread("shader cache clean-up", shader_sweep_thread, 191, 32 * 1024, 0, 0, NULL);
	if (thread >= 0)
		sceKernelStartThread(thread, 0, NULL);
}

volatile unsigned long long vgxm_cache_write_us;

static void cache_write_file(uint64_t hash, const SceGxmProgram *program);

/* (timed for the hitch log: the memory card's writes, file creation and
rename, can be slow) */
static void cache_write(uint64_t hash, const SceGxmProgram *program)
{
	unsigned long long before = sceKernelGetProcessTimeWide();

	cache_write_file(hash, program);
	vgxm_cache_write_us += sceKernelGetProcessTimeWide() - before;
}

static void cache_write_file(uint64_t hash, const SceGxmProgram *program)
{
	char path[128], temporary[128];
	unsigned char header[VSHC_HEADER_SIZE];
	uint32_t size = sceGxmProgramGetSize(program);
	SceUID file;

	/* written under another name and renamed into place, so a reader
	never sees a partial file */
	snprintf(path, sizeof(path), "%s/" SHADER_NAME "/%016llx.gxp", SHADER_PARENT, (unsigned long long)hash);
	snprintf(temporary, sizeof(temporary), "%s/" SHADER_NAME "/%016llx.tmp", SHADER_PARENT, (unsigned long long)hash);
	vshc_header_make(header, &shader_ids, hash, program, size);
	file = sceIoOpen(temporary, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (file < 0)
		return;
	if (sceIoWrite(file, header, VSHC_HEADER_SIZE) != VSHC_HEADER_SIZE || sceIoWrite(file, program, size) != (int)size)
	{
		sceIoClose(file);
		sceIoRemove(temporary);
		return;
	}
	sceIoClose(file);
	sceIoRemove(path);
	sceIoRename(temporary, path);
}

/* (the hitch log, d3d8_gxm.c) shaders compiled on the device since it last
looked, and the rest of what the worker spent on programs: loading them
(the shipped pack, the memory card's cache, writing the cache, registering)
and linking them. A compile in the background (HALO_SHADER_ASYNC) is
counted in vgxm_compiles_background, not in the worker's time. */
volatile unsigned long long vgxm_compile_us, vgxm_shader_load_us, vgxm_link_us;
volatile unsigned long vgxm_compiles, vgxm_shader_loads, vgxm_links, vgxm_compiles_background;

/* ---------- the shipped programs

The programs the campaign levels, the multiplayer maps and the menus make
(303 in the pack of Oct 8 2026, the blend folds among them), compiled ahead by
the same SceShaccCg (tools/vita_shader_pack.py, from the sources the Linux
gxm-null harness collects with HALO_SHADER_COLLECT), so a first visit to an
area compiles nothing on the device. One file in the VPK, read whole at
start-up (it is small; the format: vita_shader_cache.h). A pack whose
compile id is not this build's (made with other compiler settings, or an
older format: a pack from another build put beside this eboot) is not used,
nor a program whose bytes fail its checksum. HALO_SHADER_PACK=0 leaves it
unread. */
#define SHADER_PACK_NAME "shaders.pak"

static struct
{
	unsigned char *data;
	struct vshp_pack pack;
	unsigned long size;
	int opened;
} shader_pack;

static void shader_pack_open(void)
{
	char shader_pack_path[256];
	SceUID file;
	SceIoStat stat;
	const char *setting = getenv("HALO_SHADER_PACK");
	enum vshc_result result;

	if (shader_pack.opened)
		return;
	shader_pack.opened = 1;
	if (setting && atoi(setting) == 0)
		return;
	/* (an updated version's own pack is in its slot: vita_update.h) */
	vita_update_app_file(SHADER_PACK_NAME, shader_pack_path, sizeof(shader_pack_path));
	if (sceIoGetstat(shader_pack_path, &stat) < 0 || stat.st_size < 16)
	{
		log_line("gxm: no shipped shaders (%s)", shader_pack_path);
		return;
	}
	shader_pack.data = memalign(16, (size_t)stat.st_size);
	if (!shader_pack.data)
		return;
	file = sceIoOpen(shader_pack_path, SCE_O_RDONLY, 0);
	if (file < 0 || sceIoRead(file, shader_pack.data, (SceSize)stat.st_size) != (int)stat.st_size)
		result = VSHC_SHORT;
	else
		result = vshp_open(&shader_pack.pack, shader_pack.data, (size_t)stat.st_size, shader_ids.compile_id);
	if (file >= 0)
		sceIoClose(file);
	if (result != VSHC_OK)
	{
		log_line("gxm: the shipped shaders (%s) are %s: not used (this build's compile id %016llx)", shader_pack_path,
			vshc_result_name(result), (unsigned long long)shader_ids.compile_id);
		free(shader_pack.data);
		shader_pack.data = NULL;
		return;
	}
	shader_pack.size = (unsigned long)stat.st_size;
	log_line("gxm: %u shipped shaders (%ld KB)%s", shader_pack.pack.count, (long)(stat.st_size / 1024),
		shader_pack.pack.generator_id == shader_ids.generator_id ? "" :
			", made for an earlier Cg generator (programs still matched by their Cg)");
}

/* the shipped program for the hash (in the pack's memory, kept for good), or NULL */
static SceGxmProgram *shader_pack_find(uint64_t hash)
{
	SceGxmProgram *program;
	uint32_t size;

	if (!shader_pack.data)
		return NULL;
	program = (SceGxmProgram *)vshp_find(&shader_pack.pack, hash, &size);
	if (program && (sceGxmProgramCheck(program) < 0 || sceGxmProgramGetSize(program) != size))
		program = NULL;
	return program;
}

static int shader_pack_owns(const SceGxmProgram *program)
{
	return shader_pack.data && (const unsigned char *)program >= shader_pack.data &&
		(const unsigned char *)program < shader_pack.data + shader_pack.size;
}

/* ---------- collecting the sources (for the pack)

HALO_SHADER_COLLECT=<directory>: each program's Cg is written there as
<hash>.vp.cg or <hash>.fp.cg, its exact bytes (the hash is of them), for
tools/vita_shader_pack.py. HALO_SHADER_PRECOMPILE=<directory>: at start-up
every such file there is compiled into the memory card's cache (on Vita3K,
whose SceShaccCg is the device's own), which the pack is then made from. */
static void shader_collect(uint64_t hash, const char *source, int fragment)
{
	static int checked;
	static const char *directory;
	char path[256];
	SceUID file;
	SceIoStat stat;

	if (!checked)
	{
		checked = 1;
		directory = getenv("HALO_SHADER_COLLECT");
		if (directory && !*directory)
			directory = NULL;
		if (directory)
			sceIoMkdir(directory, 0777);
	}
	if (!directory)
		return;
	snprintf(path, sizeof(path), "%s/%016llx.%s.cg", directory, (unsigned long long)hash, fragment ? "fp" : "vp");
	if (sceIoGetstat(path, &stat) >= 0)
		return;
	file = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (file < 0)
		return;
	sceIoWrite(file, source, strlen(source));
	sceIoClose(file);
}

/* ---------- registered programs */

static unsigned long shader_find(uint64_t hash)
{
	unsigned int index;

	for (index = 0; index < gxm.shader_count; index++)
	{
		if (gxm.shaders[index].hash == hash)
			return index + 1;
	}
	return 0;
}

/* registers a loaded or compiled program (malloc'd, or the pack's) */
static unsigned long shader_register(uint64_t hash, int fragment, SceGxmProgram *program)
{
	struct shader *shader;
	unsigned int index;
	int result;

	if (gxm.shader_count >= MAXIMUM_SHADERS)
	{
		if (!shader_pack_owns(program))
			free(program);
		return 0;
	}
	shader = &gxm.shaders[gxm.shader_count];
	memset(shader, 0, sizeof(*shader));
	result = sceGxmShaderPatcherRegisterProgram(gxm.patcher, program, &shader->id);
	if (result < 0)
	{
		log_line("gxm: cannot register a program: 0x%08x", (unsigned)result);
		if (!shader_pack_owns(program))
			free(program);
		return 0;
	}
	shader->hash = hash;
	shader->fragment = fragment;
	shader->program = sceGxmShaderPatcherGetProgramFromId(shader->id);
	for (index = 0; index < 16; index++)
	{
		char name[16];
		const SceGxmProgramParameter *parameter;

		snprintf(name, sizeof(name), "v%u_in", index);
		parameter = sceGxmProgramFindParameterByName(shader->program, name);
		shader->input_index[index] = parameter ? (int)sceGxmProgramParameterGetResourceIndex(parameter) : -1;
	}
	for (index = 0; index < 4; index++)
	{
		char name[16];
		const SceGxmProgramParameter *parameter;

		snprintf(name, sizeof(name), "tex%u", index);
		parameter = sceGxmProgramFindParameterByName(shader->program, name);
		shader->sampler_index[index] = parameter ? (int)sceGxmProgramParameterGetResourceIndex(parameter) : -1;
	}
	return ++gxm.shader_count;
}

/* Programs that did not compile, by hash: asked for again - the same Cg
comes from many of the renderer's keys, each its own entry - they are not
compiled again. On the owner's Vita (Oct 8) the same failing programs were
queued and compiled again and again, six times for one, each failing at
once for want of memory, while the frames waited on the full heap. Kept
for the session, as the renderer keeps a failed program's entry. */
#define FAILED_SHADERS 512

static struct
{
	uint64_t hashes[FAILED_SHADERS];
	unsigned int count, next;
} failed_shaders;

static int shader_failed(uint64_t hash)
{
	unsigned int index;

	for (index = 0; index < failed_shaders.count; index++)
		if (failed_shaders.hashes[index] == hash)
			return 1;
	return 0;
}

static void shader_failed_add(uint64_t hash)
{
	if (shader_failed(hash))
		return;
	failed_shaders.hashes[failed_shaders.next] = hash;
	failed_shaders.next = (failed_shaders.next + 1) % FAILED_SHADERS;
	if (failed_shaders.count < FAILED_SHADERS)
		failed_shaders.count++;
}

unsigned long vgxm_shader_get(const char *source, int fragment)
{
	uint64_t hash = source_hash(source, fragment);
	SceGxmProgram *program;
	unsigned long id;
	unsigned long long before;

	if ((id = shader_find(hash)) != 0)
		return id;
	if (shader_failed(hash))
		return 0;
	if (gxm.shader_count >= MAXIMUM_SHADERS)
		return 0;
	if (getenv("HALO_TRACE_FILES"))
		log_line("trace: shader %016llx (%s), %u registered", (unsigned long long)hash, fragment ? "fragment" : "vertex",
			gxm.shader_count);
	shader_collect(hash, source, fragment);
	before = sceKernelGetProcessTimeWide();
	shader_pack_open();
	program = shader_pack_find(hash);
	if (!program)
		program = cache_read(hash);
	if (!program)
	{
		unsigned long long compile_from = sceKernelGetProcessTimeWide();

		vgxm_shader_load_us += compile_from - before;
		program = compile(source, fragment);
		before = sceKernelGetProcessTimeWide();
		vgxm_compile_us += before - compile_from;
		vgxm_compiles++;
		if (!program)
		{
			shader_failed_add(hash);
			return 0;
		}
		cache_write(hash, program);
	}
	id = shader_register(hash, fragment, program);
	vgxm_shader_load_us += sceKernelGetProcessTimeWide() - before;
	vgxm_shader_loads++;
	return id;
}

/* ---------- compiling in the background (HALO_SHADER_ASYNC)

A program neither shipped nor cached is compiled on a thread of its own, at
a low priority, and read from the memory card's cache there too: the worker
never waits for the compiler (0.6-1.5 s a program on the hardware) nor for
the memory card. Until it is ready the draws that need it are skipped
(VGXM_SHADER_PENDING), so a program the pack misses costs a surface missing
for a second instead of a frozen frame. Only the worker asks; only the
compiler thread compiles once it is running (SceShaccCg and the source
callback are used from one thread). Registering with the patcher stays on
the worker. */
struct shader_job
{
	struct shader_job *next;
	uint64_t hash;
	int fragment;
	char *source;
	SceGxmProgram *program;
	/* 0 queued, 1 being compiled, 2 done (program NULL: it does not compile) */
	volatile int state;
	int from_cache;
	unsigned long long queued_us, done_us, compile_us;
};

static struct
{
	SceUID lock, ready;
	struct shader_job *jobs;
	int started, enabled;
	unsigned long queued;
} shader_async;

static void shader_compiler_thread(void *unused)
{
	(void)unused;
	/* (Fourth core helpers: the worker never waits for a compile) */
	vita_host_fourth_core_join("shader compiler", 2);
	for (;;)
	{
		struct shader_job *job;
		SceGxmProgram *program;
		unsigned long long from;

		sceKernelWaitSema(shader_async.ready, 1, NULL);
		sceKernelWaitSema(shader_async.lock, 1, NULL);
		for (job = shader_async.jobs; job; job = job->next)
		{
			if (job->state == 0)
			{
				job->state = 1;
				break;
			}
		}
		sceKernelSignalSema(shader_async.lock, 1);
		if (!job)
			continue;
		from = sceKernelGetProcessTimeWide();
		program = cache_read(job->hash);
		job->from_cache = program != NULL;
		if (!program)
		{
			program = compile(job->source, job->fragment);
			job->compile_us = sceKernelGetProcessTimeWide() - from;
			if (program)
				cache_write_file(job->hash, program);
		}
		free(job->source);
		job->source = NULL;
		job->program = program;
		job->done_us = sceKernelGetProcessTimeWide();
		__atomic_store_n(&job->state, 2, __ATOMIC_RELEASE);
	}
}

static int shader_async_enabled(void)
{
	if (!shader_async.started)
	{
		const char *setting = getenv("HALO_SHADER_ASYNC");

		shader_async.started = 1;
		shader_async.enabled = !setting || atoi(setting) != 0;
		if (shader_async.enabled)
		{
			shader_async.lock = sceKernelCreateSema("shader jobs", 0, 1, 1, NULL);
			shader_async.ready = sceKernelCreateSema("shader jobs ready", 0, 0, 0x7fffffff, NULL);
			/* (any core, below the game's threads: it takes the time they leave) */
			if (shader_async.lock < 0 || shader_async.ready < 0 ||
				vita_host_thread_start_priority("shader compiler", shader_compiler_thread, NULL, -1, 180) != 0)
			{
				log_line("gxm: cannot start the shader compiler thread: shaders are compiled as the worker needs them");
				shader_async.enabled = 0;
			}
		}
	}
	return shader_async.enabled;
}

unsigned long vgxm_shader_request(const char *source, int fragment)
{
	uint64_t hash;
	struct shader_job *job, **link;
	SceGxmProgram *program;
	unsigned long id;
	unsigned long long before;

	if (!shader_async_enabled())
		return vgxm_shader_get(source, fragment);
	hash = source_hash(source, fragment);
	if ((id = shader_find(hash)) != 0)
		return id;
	if (gxm.shader_count >= MAXIMUM_SHADERS || shader_failed(hash))
		return 0;
	sceKernelWaitSema(shader_async.lock, 1, NULL);
	for (link = &shader_async.jobs; (job = *link) != NULL; link = &job->next)
	{
		if (job->hash == hash)
			break;
	}
	if (job)
	{
		if (__atomic_load_n(&job->state, __ATOMIC_ACQUIRE) != 2)
		{
			sceKernelSignalSema(shader_async.lock, 1);
			return VGXM_SHADER_PENDING;
		}
		*link = job->next;
		sceKernelSignalSema(shader_async.lock, 1);
		before = sceKernelGetProcessTimeWide();
		program = job->program;
		if (!job->from_cache)
		{
			vgxm_compiles_background++;
			log_line("gxm: shader %016llx compiled in the background in %.1f ms (ready %.1f ms after it was first drawn)%s; "
				"the compiles have kept %ld KB of the C heap", (unsigned long long)hash, job->compile_us / 1000.0,
				(job->done_us - job->queued_us) / 1000.0, program ? "" : ", but it does not compile", compile_heap_kept / 1024);
		}
		free(job);
		if (!program)
			shader_failed_add(hash);
		id = program ? shader_register(hash, fragment, program) : 0;
		vgxm_shader_load_us += sceKernelGetProcessTimeWide() - before;
		vgxm_shader_loads++;
		return id;
	}
	sceKernelSignalSema(shader_async.lock, 1);
	shader_collect(hash, source, fragment);
	/* shipped: registered now, no waiting */
	before = sceKernelGetProcessTimeWide();
	shader_pack_open();
	if ((program = shader_pack_find(hash)) != NULL)
	{
		id = shader_register(hash, fragment, program);
		vgxm_shader_load_us += sceKernelGetProcessTimeWide() - before;
		vgxm_shader_loads++;
		return id;
	}
	job = calloc(1, sizeof(*job));
	if (!job || !(job->source = strdup(source)))
	{
		/* (asked again at the next draw; never compiled here, beside the
		compiler thread) */
		free(job);
		return VGXM_SHADER_PENDING;
	}
	job->hash = hash;
	job->fragment = fragment;
	job->queued_us = sceKernelGetProcessTimeWide();
	sceKernelWaitSema(shader_async.lock, 1, NULL);
	job->next = shader_async.jobs;
	shader_async.jobs = job;
	shader_async.queued++;
	sceKernelSignalSema(shader_async.lock, 1);
	sceKernelSignalSema(shader_async.ready, 1);
	return VGXM_SHADER_PENDING;
}

/* HALO_SHADER_PRECOMPILE=<directory> (start-up): every <hash>.vp.cg and
<hash>.fp.cg there into the memory card's cache, unless it is there */
static void shader_precompile(void)
{
	const char *directory = getenv("HALO_SHADER_PRECOMPILE");
	SceUID listing;
	SceIoDirent entry;
	unsigned long compiled = 0, cached = 0, failed = 0, mismatched = 0;
	unsigned long long from = sceKernelGetProcessTimeWide();

	if (!directory || !*directory)
		return;
	listing = sceIoDopen(directory);
	if (listing < 0)
	{
		log_line("shader precompile: cannot list %s", directory);
		return;
	}
	while (sceIoDread(listing, &entry) > 0)
	{
		char path[320];
		unsigned long long hash;
		int fragment;
		size_t length = strlen(entry.d_name);
		SceUID file;
		char *source;
		SceGxmProgram *program;
		SceIoStat stat;

		if (length != 22 || strcmp(entry.d_name + 19, ".cg") || entry.d_name[16] != '.' ||
			(strncmp(entry.d_name + 17, "fp", 2) && strncmp(entry.d_name + 17, "vp", 2)))
			continue;
		fragment = entry.d_name[17] == 'f';
		hash = strtoull(entry.d_name, NULL, 16);
		snprintf(path, sizeof(path), "%s/%s", directory, entry.d_name);
		if (sceIoGetstat(path, &stat) < 0 || stat.st_size <= 0)
			continue;
		source = malloc((size_t)stat.st_size + 1);
		file = sceIoOpen(path, SCE_O_RDONLY, 0);
		if (!source || file < 0 || sceIoRead(file, source, (SceSize)stat.st_size) != (int)stat.st_size)
		{
			if (file >= 0)
				sceIoClose(file);
			free(source);
			continue;
		}
		sceIoClose(file);
		source[stat.st_size] = 0;
		if (source_hash(source, fragment) != hash)
		{
			mismatched++;
			free(source);
			continue;
		}
		if ((program = cache_read(hash)) != NULL)
		{
			cached++;
			free(program);
		}
		else if ((program = compile(source, fragment)) != NULL)
		{
			cache_write(hash, program);
			compiled++;
			free(program);
			if (compiled % 25 == 0)
			{
				/* (the heap the compiler allocates from, to see whether it keeps growing) */
				struct mallinfo heap = mallinfo();

				log_line("shader precompile: %lu compiled, heap %d KB in use, %d KB free of %d KB",
					compiled, heap.uordblks / 1024, heap.fordblks / 1024, heap.arena / 1024);
			}
		}
		else
		{
			log_line("shader precompile: %s does not compile", entry.d_name);
			failed++;
		}
		free(source);
	}
	sceIoDclose(listing);
	log_line("shader precompile: %lu compiled, %lu already cached, %lu failed, %lu with a wrong name, in %.1f s",
		compiled, cached, failed, mismatched, (sceKernelGetProcessTimeWide() - from) / 1e6);
}

/* ---------- linked programs */

struct vertex_program_key
{
	unsigned long shader;
	unsigned long attribute_count;
	struct vgxm_attribute attributes[VGXM_ATTRIBUTE_COUNT];
	unsigned long stream_count;
	unsigned long strides[VGXM_STREAM_COUNT];
};

struct vertex_program_entry
{
	struct vertex_program_entry *next;
	struct vertex_program_key key;
	SceGxmVertexProgram *program;
};

struct fragment_program_entry
{
	struct fragment_program_entry *next;
	unsigned long shader, vertex_shader;
	uint32_t blend;
	SceGxmFragmentProgram *program;
};

#define PROGRAM_BUCKETS 2048
static unsigned int vertex_program_count, fragment_program_count;

static struct vertex_program_entry *vertex_programs[PROGRAM_BUCKETS];
static struct fragment_program_entry *fragment_programs[PROGRAM_BUCKETS];

/* (a word at a time: a vertex program key is 204 bytes, hashed on every
draw that changes the program, and a byte at a time was 204 dependent
multiplies; the hash only picks the bucket, the key is compared in full) */
static uint32_t hash_words(const void *data, unsigned int size)
{
	const uint32_t *words = data;
	uint32_t hash = 2166136261U;

	for (size /= 4; size; size--)
		hash = (hash ^ *words++) * 16777619U;
	return hash;
}
typedef char vertex_program_key_size_assert[sizeof(struct vertex_program_key) % 4 == 0 ? 1 : -1];

static SceGxmAttributeFormat attribute_format(unsigned int format)
{
	switch (format)
	{
	case _vgxm_attribute_u8n: return SCE_GXM_ATTRIBUTE_FORMAT_U8N;
	case _vgxm_attribute_u8: return SCE_GXM_ATTRIBUTE_FORMAT_U8;
	case _vgxm_attribute_s16: return SCE_GXM_ATTRIBUTE_FORMAT_S16;
	case _vgxm_attribute_s16n: return SCE_GXM_ATTRIBUTE_FORMAT_S16N;
	default: return SCE_GXM_ATTRIBUTE_FORMAT_F32;
	}
}

static SceGxmVertexProgram *vertex_program_get(const struct vertex_program_key *key)
{
	static struct vertex_program_entry *last;
	uint32_t hash;
	struct vertex_program_entry **bucket;
	struct vertex_program_entry *entry;
	const struct shader *shader = &gxm.shaders[key->shader - 1];
	SceGxmVertexAttribute attributes[VGXM_ATTRIBUTE_COUNT];
	SceGxmVertexStream streams[VGXM_STREAM_COUNT];
	unsigned int index, count = 0;
	int result;

	if (last && !memcmp(&last->key, key, sizeof(*key)))
		return last->program;
	hash = hash_words(key, sizeof(*key));
	bucket = &vertex_programs[hash % PROGRAM_BUCKETS];
	for (entry = *bucket; entry; entry = entry->next)
	{
		if (!memcmp(&entry->key, key, sizeof(*key)))
		{
			last = entry;
			return entry->program;
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->key = *key;
	for (index = 0; index < key->attribute_count; index++)
	{
		const struct vgxm_attribute *attribute = &key->attributes[index];
		int input = attribute->reg < 16 ? shader->input_index[attribute->reg] : -1;

		if (input < 0)
			continue;
		attributes[count].streamIndex = attribute->stream;
		attributes[count].offset = attribute->offset;
		attributes[count].format = attribute_format(attribute->format);
		attributes[count].componentCount = attribute->components;
		attributes[count].regIndex = (uint16_t)input;
		count++;
	}
	for (index = 0; index < key->stream_count; index++)
	{
		streams[index].stride = (uint16_t)key->strides[index];
		streams[index].indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
	}
	{
		unsigned long long before = sceKernelGetProcessTimeWide();

		result = sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, attributes, count, streams,
			key->stream_count, &entry->program);
		vgxm_link_us += sceKernelGetProcessTimeWide() - before;
		vgxm_links++;
	}
	if (result < 0)
	{
		log_line("gxm: cannot link a vertex program: 0x%08x", (unsigned)result);
		entry->program = NULL;
	}
	else
		vertex_program_count++;
	entry->next = *bucket;
	*bucket = entry;
	last = entry;
	return entry->program;
}

static SceGxmFragmentProgram *fragment_program_get(unsigned long shader, unsigned long vertex_shader,
	const SceGxmBlendInfo *blend)
{
	uint32_t blend_word = 0;
	uint32_t hash;
	struct fragment_program_entry **bucket, *entry;
	int result;

	if (blend)
		memcpy(&blend_word, blend, sizeof(*blend) < 4 ? sizeof(*blend) : 4);
	else
		blend_word = 0xffffffffU;
	{
		static struct fragment_program_entry *last;

		if (last && last->shader == shader && last->vertex_shader == vertex_shader && last->blend == blend_word)
			return last->program;
		hash = (uint32_t)shader * 2654435761U ^ (uint32_t)vertex_shader * 40503U ^ blend_word;
		bucket = &fragment_programs[hash % PROGRAM_BUCKETS];
		for (entry = *bucket; entry; entry = entry->next)
		{
			if (entry->shader == shader && entry->vertex_shader == vertex_shader && entry->blend == blend_word)
			{
				last = entry;
				return entry->program;
			}
		}
	}
	entry = calloc(1, sizeof(*entry));
	entry->shader = shader;
	entry->vertex_shader = vertex_shader;
	entry->blend = blend_word;
	{
		unsigned long long before = sceKernelGetProcessTimeWide();

		result = sceGxmShaderPatcherCreateFragmentProgram(gxm.patcher, gxm.shaders[shader - 1].id,
			SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4, SCE_GXM_MULTISAMPLE_NONE, blend,
			gxm.shaders[vertex_shader - 1].program, &entry->program);
		vgxm_link_us += sceKernelGetProcessTimeWide() - before;
		vgxm_links++;
	}
	if (result < 0)
	{
		log_line("gxm: cannot link a fragment program: 0x%08x", (unsigned)result);
		entry->program = NULL;
	}
	else
		fragment_program_count++;
	entry->next = *bucket;
	*bucket = entry;
	return entry->program;
}

/* ---------- the high-res text's atlas (Warthog, HALO_CONSOLE_HOST_ART)

The game's sharp text (display.high_res_text, port/linux/src/text_hires.c)
draws its glyphs from an atlas of coverage, a byte a texel, standing for a
placeholder bitmap: here a texture of one byte a texel in CDRAM (4 MB for
the game's 2048 square), the byte read into all four channels: the glyphs'
colour is the draw's, and a pass that weighs by the texture's colour rather
than its alpha (the menus' labels') sees nothing outside a glyph (with the
colour white the labels' glyphs came out in boxes). Its rows are copied in as the game writes glyphs into them
(d3d8_gxm.c, when the placeholder is bound: the game's thread, the one that
writes them); a glyph is new rows only, so the rows a frame in flight reads
do not change under it. Made when first needed; none when CDRAM has no room
(the maps' own fonts are drawn for the rest of the run then: d3d8_gxm.c). */
static struct
{
	struct block memory;
	SceGxmTexture texture;
	unsigned long size;
	int state; /* 0 not made, 1 made, -1 refused */
} text_atlas;

int vgxm_text_atlas_update(const unsigned char *coverage, unsigned long size, unsigned long top, unsigned long bottom)
{
	if (!text_atlas.state)
	{
		text_atlas.state = -1;
		if (size && size <= 4096 && !(size & 7) &&
			cdram_block_get(_memory_other, (unsigned int)(size * size), "text atlas", &text_atlas.memory) &&
			sceGxmTextureInitLinear(&text_atlas.texture, text_atlas.memory.base, SCE_GXM_TEXTURE_FORMAT_U8_RRRR,
				(unsigned int)size, (unsigned int)size, 0) >= 0)
		{
			sceGxmTextureSetMinFilter(&text_atlas.texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
			sceGxmTextureSetMagFilter(&text_atlas.texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
			memset(text_atlas.memory.base, 0, size * size);
			text_atlas.size = size;
			text_atlas.state = 1;
			log_line("gxm: the high-res text's atlas: %lux%lu, one byte a texel (%lu KB of CDRAM)", size, size,
				size * size / 1024);
		}
		else
			log_line("gxm: no room for the high-res text's atlas (%lux%lu): the maps' fonts", size, size);
	}
	if (text_atlas.state != 1 || size != text_atlas.size)
		return 0;
	if (bottom > size)
		bottom = size;
	if (top < bottom)
		memcpy((unsigned char *)text_atlas.memory.base + top * size, coverage + top * size, (bottom - top) * size);
	return 1;
}

const struct vgxm_texture *vgxm_text_atlas(void)
{
	return text_atlas.state == 1 ? (const struct vgxm_texture *)&text_atlas.texture : NULL;
}

const char *vgxm_counts(void)
{
	static char line[160];

	snprintf(line, sizeof(line), "shaders %u, programs %u+%u, targets %u, patcher %u KB/%u KB",
		gxm.shader_count, vertex_program_count, fragment_program_count, gxm.target_count,
		(unsigned)(sceGxmShaderPatcherGetBufferMemAllocated(gxm.patcher) / 1024),
		(unsigned)(sceGxmShaderPatcherGetFragmentUsseMemAllocated(gxm.patcher) / 1024));
	return line;
}

/* ---------- textures */

int vgxm_texture_initialize(struct vgxm_texture *texture, const void *data, unsigned long format,
	unsigned long layout, unsigned long width, unsigned long height, unsigned long levels)
{
	SceGxmTexture *gxm_texture = (SceGxmTexture *)texture;
	SceGxmTextureFormat texture_format;
	const void *palette = NULL;
	int result;

	switch (format)
	{
	case _vgxm_texture_dxt1: texture_format = SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR; break;
	case _vgxm_texture_dxt3: texture_format = SCE_GXM_TEXTURE_FORMAT_UBC2_ABGR; break;
	case _vgxm_texture_dxt5: texture_format = SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR; break;
	/* (Direct3D's R5G6B5 words, R in the top bits: U5U6U5_RGB on the
	hardware - the dev Vita, Nov 8 2026: Cairo's lightmaps kept 16-bit drew
	pixel for pixel what their BGRA decode draws, where _BGR swapped red and
	blue. Vita3K reads them the other way round: HALO_TEX_565_RGB=0 there) */
	case _vgxm_texture_rgb565:
	{
		static int rgb = -1;

		if (rgb < 0)
			rgb = !getenv("HALO_TEX_565_RGB") || atoi(getenv("HALO_TEX_565_RGB")) != 0;
		texture_format = rgb ? SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB : SCE_GXM_TEXTURE_FORMAT_U5U6U5_BGR;
		break;
	}
	/* (a palettized texture: its 256 D3DCOLOR entries - B,G,R,A bytes, as
	U8U8U8U8_ARGB reads the BGRA textures - first, the indices after them;
	the GPU looks each index up and filters the colours, HALO_TEX_NATIVE_FORMATS) */
	case _vgxm_texture_p8:
		texture_format = SCE_GXM_TEXTURE_FORMAT_P8_ARGB;
		palette = data;
		data = (const unsigned char *)data + 1024;
		break;
	default: texture_format = SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB; break;
	}
	switch (layout)
	{
	case _vgxm_texture_swizzled:
		result = sceGxmTextureInitSwizzled(gxm_texture, data, texture_format, width, height, levels);
		break;
	case _vgxm_texture_cube:
		result = sceGxmTextureInitCube(gxm_texture, data, texture_format, width, height, levels);
		break;
	default:
		result = sceGxmTextureInitLinear(gxm_texture, data, texture_format, width, height, levels);
		break;
	}
	if (result < 0)
	{
		log_line("gxm: texture %lux%lu format %lu layout %lu levels %lu: 0x%08x", width, height, format, layout,
			levels, (unsigned)result);
		return -1;
	}
	if (palette && (result = sceGxmTextureSetPalette(gxm_texture, palette)) < 0)
	{
		log_line("gxm: texture %lux%lu: palette refused: 0x%08x", width, height, (unsigned)result);
		return -1;
	}
	return 0;
}

void vgxm_texture_set_sampler(struct vgxm_texture *texture, unsigned long min_filter, unsigned long mag_filter,
	unsigned long mip_filter, unsigned long address_u, unsigned long address_v, float lod_bias)
{
	SceGxmTexture *gxm_texture = (SceGxmTexture *)texture;
	static const SceGxmTextureAddrMode modes[] = {
		SCE_GXM_TEXTURE_ADDR_REPEAT,       /* 0 */
		SCE_GXM_TEXTURE_ADDR_REPEAT,       /* D3DTADDRESS_WRAP */
		SCE_GXM_TEXTURE_ADDR_MIRROR,       /* D3DTADDRESS_MIRROR */
		SCE_GXM_TEXTURE_ADDR_CLAMP,        /* D3DTADDRESS_CLAMP */
		SCE_GXM_TEXTURE_ADDR_CLAMP,        /* D3DTADDRESS_BORDER */
		SCE_GXM_TEXTURE_ADDR_CLAMP,        /* D3DTADDRESS_CLAMPTOEDGE */
	};

	(void)lod_bias;
	sceGxmTextureSetMinFilter(gxm_texture, min_filter == 1 ? SCE_GXM_TEXTURE_FILTER_POINT : SCE_GXM_TEXTURE_FILTER_LINEAR);
	sceGxmTextureSetMagFilter(gxm_texture, mag_filter == 1 ? SCE_GXM_TEXTURE_FILTER_POINT : SCE_GXM_TEXTURE_FILTER_LINEAR);
	sceGxmTextureSetMipFilter(gxm_texture, mip_filter ? SCE_GXM_TEXTURE_MIP_FILTER_ENABLED : SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);
	/* cube maps address as they must */
	if (sceGxmTextureGetType(gxm_texture) != SCE_GXM_TEXTURE_CUBE)
	{
		SceGxmTextureAddrMode u = modes[address_u < 6 ? address_u : 0], v = modes[address_v < 6 ? address_v : 0];
		int result_u = sceGxmTextureSetUAddrMode(gxm_texture, u), result_v = sceGxmTextureSetVAddrMode(gxm_texture, v);

		if (result_u < 0 || result_v < 0)
		{
			/* (an address mode the library refuses for the texture's
			type keeps the one it had: logged, a few times) */
			static unsigned int reported;

			if (reported < 8)
			{
				reported++;
				log_line("gxm: address mode %d/%d refused for a %ux%u texture of type %08x: 0x%08x 0x%08x", (int)u, (int)v,
					sceGxmTextureGetWidth(gxm_texture), sceGxmTextureGetHeight(gxm_texture),
					(unsigned)sceGxmTextureGetType(gxm_texture), (unsigned)result_u, (unsigned)result_v);
			}
		}
	}
}

void vgxm_texture_set_level_count(struct vgxm_texture *texture, unsigned long levels)
{
	SceGxmTexture *gxm_texture = (SceGxmTexture *)texture;

	if (levels && levels < sceGxmTextureGetMipmapCount(gxm_texture))
		sceGxmTextureSetMipmapCount(gxm_texture, levels);
}

/* ---------- render targets */

/* Render target objects of the screen-sized targets given back (a live
change of the render scale or width: vgxm_target_release), kept for the
next target of their size instead of destroyed: switching back and forth
between two settings then creates none (each creation is the driver's
work and memory, and there are only so many render target objects). One
set's worth is kept; the oldest is destroyed to make room. */
#define SPARE_RENDER_TARGETS 4

static struct
{
	SceGxmRenderTarget *object;
	unsigned int width, height;
} spare_render_targets[SPARE_RENDER_TARGETS];

static void render_target_give_back(SceGxmRenderTarget *object, unsigned int width, unsigned int height)
{
	int i;

	if (spare_render_targets[SPARE_RENDER_TARGETS - 1].object)
		sceGxmDestroyRenderTarget(spare_render_targets[SPARE_RENDER_TARGETS - 1].object);
	for (i = SPARE_RENDER_TARGETS - 1; i > 0; i--)
		spare_render_targets[i] = spare_render_targets[i - 1];
	spare_render_targets[0].object = object;
	spare_render_targets[0].width = width;
	spare_render_targets[0].height = height;
}

/* a spare render target object of this size, or a new one */
static SceGxmRenderTarget *render_target_take(unsigned int width, unsigned int height)
{
	int i;

	for (i = 0; i < SPARE_RENDER_TARGETS; i++)
	{
		if (spare_render_targets[i].object && spare_render_targets[i].width == width &&
			spare_render_targets[i].height == height)
		{
			SceGxmRenderTarget *object = spare_render_targets[i].object;

			for (; i < SPARE_RENDER_TARGETS - 1; i++)
				spare_render_targets[i] = spare_render_targets[i + 1];
			spare_render_targets[SPARE_RENDER_TARGETS - 1].object = NULL;
			return object;
		}
	}
	return render_target_for(width, height);
}

/* gives a target slot back its memory and its render target object (a
screen-sized one's kept as spares: render_target_give_back,
screen_block_keep) */
static void target_release(struct target *target)
{
	if (target->render_target && target->scale_kind)
		render_target_give_back(target->render_target, target->width, target->height);
	else if (target->render_target)
		sceGxmDestroyRenderTarget(target->render_target);
	target_memory_give_back(&target->memory, target->depth, target->scale_kind, target->width, target->height);
	memset(target, 0, sizeof(*target));
}

/* The render scale (HALO_RENDER_SCALE=<0.5..1>): the screen-sized targets
(480 lines: the back buffer, its depth, the screen effects' copies) are
made at that fraction of the size, for a GPU that cannot fill 848x480 in a
frame; the blit to the display scales the picture up. Read at the first
target; the settings panel changes it between frames (vgxm_render_scale_set,
d3d8_gxm.c screen_settings_apply), and the screen-sized targets are then
made again at the new size. HALO_RENDER_SCALE=dynamic (the dynamic
resolution, d3d8_gxm.c): made at the full size, the ceiling, and drawn into
a part of it (vgxm_render_rect_set). */
static float render_scale = -1.0f;

static float render_scale_get(void)
{
	if (render_scale < 0.0f)
	{
		const char *setting = getenv("HALO_RENDER_SCALE");

		render_scale = setting && strcmp(setting, "dynamic") ? (float)atof(setting) : 1.0f;
		/* (written so that a NaN is out of range too: never a target size
		from it) */
		if (!(render_scale >= 0.5f && render_scale <= 1.0f))
			render_scale = 1.0f;
		if (render_scale < 1.0f)
			log_line("gxm: screen-sized targets at %.0f%% (HALO_RENDER_SCALE)", render_scale * 100.0f);
	}
	return render_scale;
}

float vgxm_render_scale(void)
{
	return render_scale_get();
}

void vgxm_render_scale_set(float scale)
{
	if (!(scale >= 0.5f && scale <= VGXM_RENDER_SCALE_MAXIMUM))
		scale = 1.0f;
	render_scale = scale;
}

/* The dynamic resolution's scale (d3d8_gxm.c, on the worker between two
frames): the screen-sized targets are drawn into their top left, this
fraction of the size asked for (at most their memory's size: the render
scale); 1 draws into the whole target. Viewports, clips, clears, the
visibility counts, the targets' textures, the blit to the display and the
screenshots all go by each target's rectangle (target_rect_update). */
static float render_rect_wanted = 1.0f;

static float render_rect_get(void)
{
	float scale = render_scale_get();

	return render_rect_wanted < scale ? render_rect_wanted : scale;
}

/* a target's drawn rectangle at the scale in effect (all of it unless it
is a screen-sized one) */
static void target_rect_update(struct target *target)
{
	float scale = render_rect_get();
	unsigned int width, height;

	if (!target->scale_kind || target->atlas)
	{
		target->rect_width = target->width;
		target->rect_height = target->height;
		target->scale_x = target->scale_y = 0.0f;
		return;
	}
	width = (unsigned int)(target->asked_width * scale + 0.5f) & ~1u;
	height = (unsigned int)(target->asked_height * scale + 0.5f) & ~1u;
	if (width > target->width || scale >= render_scale_get())
		width = target->width;
	if (height > target->height || scale >= render_scale_get())
		height = target->height;
	if (width < 2)
		width = 2;
	if (height < 2)
		height = 2;
	target->rect_width = width;
	target->rect_height = height;
	if (width == target->asked_width && height == target->asked_height)
		target->scale_x = target->scale_y = 0.0f;
	else
	{
		target->scale_x = (float)width / (float)target->asked_width;
		target->scale_y = (float)height / (float)target->asked_height;
	}
}

float vgxm_render_rect(void)
{
	return render_rect_get();
}

float vgxm_render_rect_set(float scale)
{
	unsigned int index;

	if (scale < 0.25f || scale > 1.0f)
		scale = 1.0f;
	render_rect_wanted = scale;
	if (!gxm.ready)
		return render_rect_get();
	for (index = 0; index < gxm.target_count; index++)
	{
		struct target *target = &gxm.targets[index];

		if (target->scale_kind && target->memory.base && !target->atlas)
			target_rect_update(target);
	}
	return render_rect_get();
}

/* a texture over a colour target's drawn rectangle: strided, rows as its
memory's */
static int target_rect_texture(const struct target *target, struct vgxm_texture *texture)
{
	return sceGxmTextureInitLinearStrided((SceGxmTexture *)texture, target->memory.base,
		SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, target->rect_width, target->rect_height, target->stride * 4);
}

void vgxm_target_texture(unsigned long id, struct vgxm_texture *texture)
{
	const struct target *target;

	if (!gxm.ready || !id || id > gxm.target_count || !texture)
		return;
	target = &gxm.targets[id - 1];
	if (target->depth || !target->memory.base || !target->scale_kind || target->atlas)
		return;
	target_rect_texture(target, texture);
}

void vgxm_target_release(unsigned long id)
{
	struct target *target;

	if (!gxm.ready || !id || id > gxm.target_count)
		return;
	target = &gxm.targets[id - 1];
	/* (never a cell of an atlas, nor the scene being recorded) */
	if (target->atlas || (gxm.in_scene && (gxm.scene_color == id || gxm.scene_depth == id || gxm.scene_cell == id)))
		return;
	{
		/* (debug) HALO_LIVE_KEEP_MEMORY=1: the memory is not given back (a
		leak), so no new target lands where an old one of another size
		was: tells an emulator's surface cache, which goes by address,
		from a fault of the change itself */
		static int keep = -1;

		if (keep < 0)
			keep = getenv("HALO_LIVE_KEEP_MEMORY") && atoi(getenv("HALO_LIVE_KEEP_MEMORY")) != 0;
		if (keep)
			memset(&target->memory, 0, sizeof(target->memory));
	}
	target_release(target);
	if (gxm.presented_target == id)
		gxm.presented_target = 0;
	/* (the draw state cache is begun again with every scene) */
}

void vgxm_target_stats(unsigned long *targets, unsigned long *cdram_bytes, unsigned long *cached_bytes,
	unsigned long *cdram_free)
{
	*targets = gxm.target_count;
	/* (the cache's blocks are not the targets': screen_block_keep) */
	*cdram_bytes = memory_bytes[_memory_screen] + memory_bytes[_memory_target] + memory_bytes[_memory_small];
	*cached_bytes = memory_bytes[_memory_cache];
	*cdram_free = memory_cdram_free();
}

/* (vgxm_memory.h) the headroom the texture pool leaves the targets: the
screen-sized targets' bytes at 100% and 848 columns or more */
static unsigned long memory_target_headroom(void)
{
	unsigned long ceiling = 0;
	unsigned int index;

	for (index = 0; index < gxm.target_count; index++)
	{
		const struct target *target = &gxm.targets[index];

		if (target->scale_kind && target->memory.base && !target->atlas)
			ceiling += memory_screen_ceiling(target->depth, target->asked_width);
	}
	return memory_headroom_from(ceiling);
}

unsigned long vgxm_cdram_free(void)
{
	return memory_cdram_free();
}

unsigned long vgxm_cdram_wanted(void)
{
	unsigned long wanted = memory_wanted_bytes;

	memory_wanted_bytes = 0;
	return wanted;
}

unsigned long vgxm_memory_trim(void)
{
	unsigned long freed = screen_blocks_flush();

	return freed + small_blocks_release();
}

unsigned long vgxm_pool_demote(void **base, unsigned long *size)
{
	return pool_demote(base, size);
}

int vgxm_pool_promote(void **base, unsigned long *size)
{
	return pool_promote(base, size);
}

/* makes a target in a slot: its memory, surface, render target object and
texture; 0 on failure (what was made is given back) */
static int target_make(struct target *target, unsigned long width, unsigned long height, int depth,
	struct vgxm_texture *texture)
{
	unsigned long width_asked = width, height_asked = height;
	int result;

	memset(target, 0, sizeof(*target));
	target->depth = depth;
	{
		/* (a screen-sized target at the render scale: render_scale) */
		float scale = render_scale_get();

		if (scale != 1.0f && height == 480 && width >= 640)
		{
			width = (unsigned long)(width * scale + 0.5f) & ~1UL;
			height = (unsigned long)(height * scale + 0.5f) & ~1UL;
		}
	}
	target->width = (unsigned int)width;
	target->height = (unsigned int)height;
	target->asked_width = (unsigned int)width_asked;
	target->asked_height = (unsigned int)height_asked;
	/* (a screen-sized target: its render target object may be a spare) */
	target->scale_kind = height_asked == 480 && width_asked >= 640;
	/* (drawn into the dynamic resolution's rectangle of it) */
	target_rect_update(target);
	target->render_target = target->scale_kind ? render_target_take(target->width, target->height) :
		render_target_for(target->width, target->height);
	if (!target->render_target)
	{
		target_release(target);
		return 0;
	}
	if (depth)
	{
		unsigned int aligned_width = ALIGN(target->width, SCE_GXM_TILE_SIZEX);
		unsigned int aligned_height = ALIGN(target->height, SCE_GXM_TILE_SIZEY);

		if (!target_memory_get(&target->memory, 4 * aligned_width * aligned_height, 1, target->scale_kind, target->width,
			target->height, "depth target"))
		{
			/* (the render target object is not kept for a retry: each
			failed attempt, every 30 frames, leaked one, and the driver's
			memory for them ran out - "cannot create a 128x128 render
			target: 0x805b0027") */
			target_release(target);
			return 0;
		}
		result = sceGxmDepthStencilSurfaceInit(&target->depth_stencil, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
			SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, aligned_width, target->memory.base, NULL);
		if (result < 0)
		{
			log_line("gxm: depth surface %lux%lu: 0x%08x", width, height, (unsigned)result);
			target_release(target);
			return 0;
		}
		/* keep the depth across scenes */
		sceGxmDepthStencilSurfaceSetForceLoadMode(&target->depth_stencil, SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED);
		sceGxmDepthStencilSurfaceSetForceStoreMode(&target->depth_stencil, SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED);
	}
	else
	{
		target->stride = ALIGN(target->width, 32);
		if (!target_memory_get(&target->memory, 4 * target->stride * target->height, 0, target->scale_kind, target->width,
			target->height, "colour target"))
		{
			target_release(target);
			return 0;
		}
		memset(target->memory.base, 0, 4 * target->stride * target->height);
		result = sceGxmColorSurfaceInit(&target->color, SCE_GXM_COLOR_FORMAT_A8R8G8B8, SCE_GXM_COLOR_SURFACE_LINEAR,
			SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, target->width, target->height,
			target->stride, target->memory.base);
		if (result < 0)
		{
			log_line("gxm: colour surface %lux%lu: 0x%08x", width, height, (unsigned)result);
			target_release(target);
			return 0;
		}
		if (texture)
		{
			/* a power-of-two target whose rows are ALIGN(width, 8) texels
			apart (32 and more wide) is described as a LINEAR texture, the
			type of every texture in the texture cache, which the hardware
			samples with D3DTADDRESS_WRAP everywhere. A LINEAR_STRIDED
			texture is the SGX's stride texture, made for clamped copies.
			The water's 128x128 ripple map is the one target the game samples
			with WRAP, at 25-50 repeats: with a single level (c10's swamp,
			#23) or a chain that could not be made (b30 in #20's log) it was
			strided, and on the hardware only the reflection drew the cube
			map as a mirror (Vita3K with the ripple map clamped draws the
			photos' dark trunk shapes). Same memory either way.
			HALO_TARGET_TEXTURE_LINEAR=0: every target strided, as before */
			static int linear_targets = -1;

			if (linear_targets < 0)
			{
				const char *setting = getenv("HALO_TARGET_TEXTURE_LINEAR");

				linear_targets = !setting || atoi(setting) != 0;
				if (!linear_targets)
					log_line("gxm: render targets sampled as strided textures (HALO_TARGET_TEXTURE_LINEAR=0)");
			}
			if (target->scale_kind)
			{
				/* (over its drawn rectangle: target_rect_texture) */
				result = target_rect_texture(target, texture);
			}
			else if (linear_targets && !(target->width & (target->width - 1)) && !(target->height & (target->height - 1)) &&
				target->stride == ALIGN(target->width, 8))
			{
				result = sceGxmTextureInitLinear((SceGxmTexture *)texture, target->memory.base,
					SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, target->width, target->height, 1);
			}
			else
			{
				result = sceGxmTextureInitLinearStrided((SceGxmTexture *)texture, target->memory.base,
					SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, target->width, target->height, target->stride * 4);
			}
			if (result < 0)
				log_line("gxm: target texture %lux%lu: 0x%08x", width, height, (unsigned)result);
		}
	}
	return 1;
}

unsigned long vgxm_target_create(unsigned long width, unsigned long height, int depth, struct vgxm_texture *texture)
{
	{
		/* (debug) HALO_TARGET_LIMIT=n: fewer targets, to exercise the
		recycling of unused ones (d3d8_gxm.c render_target_recycle) */
		static int limit = -1;

		if (limit < 0)
		{
			const char *setting = getenv("HALO_TARGET_LIMIT");

			limit = setting && atoi(setting) > 0 && atoi(setting) < MAXIMUM_TARGETS ? atoi(setting) : MAXIMUM_TARGETS;
		}
		if (!gxm.ready || gxm.target_count >= (unsigned)limit || !width || !height)
			return 0;
	}
	if (getenv("HALO_TRACE_FILES"))
		log_line("trace: target %lux%lu depth %d (%u made)", width, height, depth, gxm.target_count);
	if (!target_make(&gxm.targets[gxm.target_count], width, height, depth, texture))
		return 0;
	return ++gxm.target_count;
}

/* Atlases: a small colour surface the game draws many copies of a frame
(the object shadows and their blurs, a copy per object:
d3d8_gxm.c render_target_get_version) gets one target holding
ATLAS_COLUMNS x ATLAS_ROWS cells, a copy in each. The copies' draws then go
to one scene, each cell's through the viewport and region clip moved to
the cell, instead of a scene, a render target object and a scene switch
each; a cell is sampled through a texture over its own pixels (linear,
strided as the atlas), which filters and addresses exactly as the copy's
own target did. HALO_TARGET_ATLAS=0: a target per copy, as before. */
#define ATLAS_COLUMNS 6
#define ATLAS_ROWS 4
#define MAXIMUM_ATLASES 6

static struct
{
	unsigned long key, width, height;
	unsigned int id;
	unsigned int cells[ATLAS_COLUMNS * ATLAS_ROWS];
} atlases[MAXIMUM_ATLASES];

static int target_atlas_enabled(void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		const char *setting = getenv("HALO_TARGET_ATLAS");

		enabled = !setting || atoi(setting) != 0;
		if (!enabled)
			log_line("gxm: a target for every copy of a small target (HALO_TARGET_ATLAS=0)");
	}
	return enabled;
}

unsigned long vgxm_target_create_cell(unsigned long key, unsigned long index, unsigned long width, unsigned long height,
	struct vgxm_texture *texture)
{
	unsigned int atlas, slot;
	struct target *cell, *parent;
	int result;

	if (!gxm.ready || !target_atlas_enabled() || !width || !height || width > 128 || height > 128 || index < 1 ||
		index > ATLAS_COLUMNS * ATLAS_ROWS)
		return 0;
	for (atlas = 0; atlas < MAXIMUM_ATLASES; atlas++)
		if (atlases[atlas].id && atlases[atlas].key == key && atlases[atlas].width == width && atlases[atlas].height == height)
			break;
	if (atlas == MAXIMUM_ATLASES)
	{
		for (atlas = 0; atlas < MAXIMUM_ATLASES && atlases[atlas].id; atlas++)
			;
		if (atlas == MAXIMUM_ATLASES || gxm.target_count >= MAXIMUM_TARGETS)
			return 0;
		if (!target_make(&gxm.targets[gxm.target_count], width * ATLAS_COLUMNS, height * ATLAS_ROWS, 0, NULL))
			return 0;
		memset(&atlases[atlas], 0, sizeof(atlases[atlas]));
		atlases[atlas].key = key;
		atlases[atlas].width = width;
		atlases[atlas].height = height;
		atlases[atlas].id = ++gxm.target_count;
		log_line("gxm: an atlas of %ux%u cells of %lux%lu (target %u)", ATLAS_COLUMNS, ATLAS_ROWS, width, height,
			atlases[atlas].id);
	}
	parent = &gxm.targets[atlases[atlas].id - 1];
	if (atlases[atlas].cells[index - 1])
	{
		/* (asked again: the same cell) */
		slot = atlases[atlas].cells[index - 1] - 1;
		cell = &gxm.targets[slot];
	}
	else
	{
		if (gxm.target_count >= MAXIMUM_TARGETS)
			return 0;
		slot = gxm.target_count;
		cell = &gxm.targets[slot];
		memset(cell, 0, sizeof(*cell));
		cell->width = (unsigned int)width;
		cell->height = (unsigned int)height;
		cell->stride = parent->stride;
		cell->atlas = atlases[atlas].id;
		cell->cell_x = (unsigned int)(((index - 1) % ATLAS_COLUMNS) * width);
		cell->cell_y = (unsigned int)(((index - 1) / ATLAS_COLUMNS) * height);
	}
	if (texture)
	{
		result = sceGxmTextureInitLinearStrided((SceGxmTexture *)texture,
			(unsigned char *)parent->memory.base + 4 * (cell->cell_y * parent->stride + cell->cell_x),
			SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, cell->width, cell->height, parent->stride * 4);
		if (result < 0)
		{
			log_line("gxm: cell texture %lux%lu: 0x%08x", width, height, (unsigned)result);
			memset(cell, 0, sizeof(*cell));
			return 0;
		}
	}
	if (!atlases[atlas].cells[index - 1])
		atlases[atlas].cells[index - 1] = ++gxm.target_count;
	return atlases[atlas].cells[index - 1];
}

static int target_is_atlas(unsigned long id)
{
	int atlas;

	for (atlas = 0; atlas < MAXIMUM_ATLASES; atlas++)
		if (atlases[atlas].id == id)
			return 1;
	return 0;
}

unsigned long vgxm_targets_sweep(const unsigned char *referenced, unsigned long count)
{
	unsigned long bytes = 0, swept = 0;
	unsigned int index;

	if (!gxm.ready)
		return 0;
	for (index = 0; index < gxm.target_count; index++)
	{
		struct target *target = &gxm.targets[index];
		unsigned long id = index + 1;

		if ((id < count && referenced[id]) || target->atlas || target_is_atlas(id) ||
			(!target->memory.base && !target->render_target) ||
			(gxm.in_scene && (gxm.scene_color == id || gxm.scene_depth == id || gxm.scene_cell == id)))
		{
			continue;
		}
		if (target->memory.uid)
			bytes += target->memory.size;
		target_release(target);
		if (gxm.presented_target == id)
			gxm.presented_target = 0;
		swept++;
	}
	if (swept)
		log_line("gxm: %lu targets nothing refers to given back (%lu KB)", swept, bytes / 1024);
	return bytes;
}

void vgxm_memory_census(const char *const *roles, unsigned long count, int detail)
{
	char line[480];
	unsigned int index;
	long user_free = memory_os_free_kb(1);

	memory_census_line(line, sizeof(line), 0);
	log_line("cdram census: %s", line);
	memory_census_line(line, sizeof(line), 1);
	log_line("cdram census: %s", line);
	log_line("cdram census: in user RAM (not CDRAM): frame rings %u KB, worker rings %u KB, GXM's VDM/vertex/fragment "
		"rings %u KB, shader patcher %u KB, visibility %u KB, system dialog depth %u KB, texture pool %lu KB; %ld KB of "
		"user RAM free", RING_COUNT * RING_SIZE / 1024, RING_COUNT * WORKER_RING_SIZE / 1024,
		(gxm.vdm_ring.size + gxm.vertex_ring.size + gxm.fragment_ring.size + gxm.fragment_usse_ring.size) / 1024,
		(gxm.patcher_buffer.size + gxm.patcher_vertex_usse.size + gxm.patcher_fragment_usse.size) / 1024,
		gxm.visibility.size / 1024, gxm.dialog_depth.size / 1024, memory_bytes[_memory_pool_user] / 1024, user_free);
	if (!detail)
		return;
	for (index = 0; index < gxm.target_count; index++)
	{
		const struct target *target = &gxm.targets[index];
		unsigned long id = index + 1;
		const char *role = id < count && roles[id] ? roles[id] : target_is_atlas(id) ?
			"the copies of a small surface (the shadows, their blurs)" : "nothing refers to it";

		if (target->atlas)
			continue;
		if (!target->memory.base && !target->render_target)
		{
			if (id < count && roles[id])
				log_line("cdram census: target %lu: no memory now (%s)", id, role);
			continue;
		}
		log_line("cdram census: target %lu: %ux%u %s, %u KB %s%s: %s", id, target->width, target->height,
			target->depth ? "depth" : "colour", target->memory.size / 1024,
			target->memory.uid == -1 ? "share of a small-target block" : target->memory.uid == 0 ? "in its chain's block" :
			"block of its own", target_is_atlas(id) ? " (an atlas)" : target->scale_kind ? " (screen-sized)" : "", role);
	}
}

int vgxm_target_remake(unsigned long id, unsigned long width, unsigned long height, int depth,
	struct vgxm_texture *texture)
{
	struct target *target;

	if (!gxm.ready || !id || id > gxm.target_count || !width || !height)
		return 0;
	target = &gxm.targets[id - 1];
	/* (never the scene being recorded: a target is remade only once
	nothing has used it for hundreds of frames; never a cell of an atlas) */
	if (gxm.in_scene && (gxm.scene_color == id || gxm.scene_depth == id || gxm.scene_cell == id))
		return 0;
	if (target->atlas)
		return 0;
	target_release(target);
	if (!target_make(target, width, height, depth, texture))
	{
		log_line("gxm: cannot remake target %lu as %lux%lu %s", id, width, height, depth ? "depth" : "colour");
		return 0;
	}
	return 1;
}

/* gives back what a chain that could not be completed made: its levels'
render target objects (their slots, the last ones made, are free again) and
its memory */
static void chain_abandon(unsigned int first_slot, struct block *chain)
{
	while (gxm.target_count > first_slot)
	{
		struct target *target = &gxm.targets[--gxm.target_count];

		if (target->render_target)
			sceGxmDestroyRenderTarget(target->render_target);
		memset(target, 0, sizeof(*target));
	}
	target_memory_give_back(chain, 0, 0, 0, 0);
}

int vgxm_target_create_chain(unsigned long width, unsigned long height, unsigned long levels,
	unsigned long *ids, struct vgxm_texture *texture)
{
	struct block chain;
	unsigned int size = 0, offset = 0, level, first_slot = gxm.target_count;
	int result;

	if (!gxm.ready || !levels || gxm.target_count + levels > MAXIMUM_TARGETS)
		return -1;
	for (level = 0; level < levels; level++)
	{
		unsigned int level_width = width >> level ? width >> level : 1, level_height = height >> level ? height >> level : 1;

		size += 4 * ALIGN(level_width, 8) * level_height;
	}
	if (!target_memory_get(&chain, size, 0, 0, 0, 0, "colour target chain"))
		return -1;
	memset(chain.base, 0, size);
	for (level = 0; level < levels; level++)
	{
		unsigned int level_width = width >> level ? width >> level : 1, level_height = height >> level ? height >> level : 1;
		struct target *target = &gxm.targets[gxm.target_count];

		memset(target, 0, sizeof(*target));
		target->width = level_width;
		target->height = level_height;
		target->stride = ALIGN(level_width, 8);
		target->render_target = render_target_for(target->width, target->height);
		/* (the chain's block is the first level's) */
		target->memory.base = (unsigned char *)chain.base + offset;
		target->memory.size = 4 * target->stride * level_height;
		/* (the slot counts as made from here, so a failure gives its
		render target object back too; the chain's memory is given back
		as a whole, never through a level: target->memory.uid stays 0
		until the chain is complete) */
		gxm.target_count++;
		if (!target->render_target)
		{
			log_line("gxm: no render target for a chained %ux%u level", level_width, level_height);
			chain_abandon(first_slot, &chain);
			return -1;
		}
		result = sceGxmColorSurfaceInit(&target->color, SCE_GXM_COLOR_FORMAT_A8R8G8B8, SCE_GXM_COLOR_SURFACE_LINEAR,
			SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, target->width, target->height,
			target->stride, target->memory.base);
		if (result < 0)
		{
			log_line("gxm: chained colour surface %ux%u (level %u): 0x%08x", level_width, level_height, level, (unsigned)result);
			chain_abandon(first_slot, &chain);
			return -1;
		}
		ids[level] = gxm.target_count;
		offset += 4 * target->stride * level_height;
	}
	{
		/* (debug) HALO_CHAIN_BASE_LEVEL=n: the texture starts at level n
		(to tell aliasing from a missing mip chain) */
		const char *setting = getenv("HALO_CHAIN_BASE_LEVEL");
		unsigned int base_level = setting ? (unsigned int)atoi(setting) : 0, skip = 0;

		if (base_level >= levels)
			base_level = 0;
		for (level = 0; level < base_level; level++)
			skip += 4 * ALIGN(width >> level, 8) * (height >> level);
		result = sceGxmTextureInitLinear((SceGxmTexture *)texture, (unsigned char *)chain.base + skip,
			SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, width >> base_level, height >> base_level, levels - base_level);
	}
	if (result < 0)
	{
		log_line("gxm: chained target texture %lux%lu, %lu levels: 0x%08x", width, height, levels, (unsigned)result);
		chain_abandon(first_slot, &chain);
		return -1;
	}
	/* (the first level holds the chain's memory: given back with it) */
	gxm.targets[first_slot].memory.uid = chain.uid;
	gxm.targets[first_slot].memory.size = chain.size;
	log_line("gxm: a %lux%lu colour target with %lu levels (%u KB)", width, height, levels, size / 1024);
	return 0;
}

void vgxm_set_targets(unsigned long color, unsigned long depth)
{
	/* (the interface's draws into the back buffer go to the display, which
	has no depth buffer: vgxm_interface_begin) */
	if (gxm.interface_active && color && color == gxm.interface_source)
	{
		color = DISPLAY_TARGET;
		depth = 0;
	}
	gxm.wanted_color = color;
	gxm.wanted_depth = depth;
}

static void shadow_invalidate(void);

/* begins a scene for the wanted targets if the current one is not for them */
static unsigned int *visibility_buffer(unsigned int ring)
{
	return (unsigned int *)((unsigned char *)gxm.visibility.base + ring * VISIBILITY_CORES * VISIBILITY_CORE_STRIDE);
}

/* HALO_GXM_RTT_SYNC (default 1): render to texture with the GPU's scene
dependencies. Every game scene sets one (SCE_GXM_SCENE_FRAGMENT_SET_DEPENDENCY),
and a scene that samples a target drawn by a scene before it, with no wait
between, waits for it (SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY): without the
wait the GPU may run the next scene while the one that draws its texture is
still being drawn, and samples what was in the target's memory before. The
zoom draws the screen into a copy and the copy back over the screen in the
very next scenes (#17: at 50% render resolution the scope showed a stale,
misaligned picture, and black before the copy was first written); the active
camouflage's copy of the screen is sampled the same way. 0: no flags, as
before */
static int rtt_sync_enabled(void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		const char *setting = getenv("HALO_GXM_RTT_SYNC");

		enabled = !setting || atoi(setting) != 0;
		if (!enabled)
			log_line("gxm: scenes that sample a target drawn just before do not wait for it (HALO_GXM_RTT_SYNC=0)");
	}
	return enabled;
}

void vgxm_debug_name_target(unsigned long id, unsigned long long name)
{
	(void)id;
	(void)name;
}

void vgxm_note_sampled_target(unsigned long id)
{
	if (id && id <= gxm.target_count && gxm.targets[id - 1].written_serial > gxm.sampled_serial)
		gxm.sampled_serial = gxm.targets[id - 1].written_serial;
	/* (another cell of the atlas being drawn, drawn in this scene: what its
	draws wrote may not be there yet) */
	if (id && id <= gxm.target_count && gxm.targets[id - 1].atlas && gxm.in_scene &&
		gxm.targets[id - 1].atlas == gxm.scene_color && id != gxm.wanted_color &&
		gxm.targets[id - 1].written_serial == gxm.scene_serial)
		gxm.sampled_cell_conflict = 1;
}

/* the target a scene for this colour target is begun on: its atlas for a cell */
static unsigned long scene_target(unsigned long color)
{
	return color && color <= gxm.target_count && gxm.targets[color - 1].atlas ? gxm.targets[color - 1].atlas : color;
}

/* whether the next draw's scene must wait for the scenes before it: it
samples a target drawn since the last wait, or it is the first scene into
the presented target since a scene into another one (the shadows, the glow,
the zoom's copy: sampled in it). A scene already open (open_serial, else 0)
that drew the sampled target itself needs no wait */
static int scene_dependency_needed(unsigned int open_serial)
{
	if (!rtt_sync_enabled())
		return 0;
	if (gxm.sampled_cell_conflict)
		return 1;
	if (gxm.sampled_serial && gxm.sampled_serial >= gxm.wait_serial && gxm.sampled_serial != open_serial)
		return 1;
	return !open_serial && gxm.texture_scene_since_wait && gxm.wanted_color && gxm.wanted_color == gxm.presented_target;
}

/* begins a scene on the display buffer this frame is drawn into, for the
interface (vgxm_interface_begin, and scene_ensure when its draws come back
to it after another target's): no depth buffer, and no dependency set -
no later scene waits for the display's, whose fragments wait for its
buffer to be off the screen. wait: after the scenes before it */
static int display_scene_begin(int wait)
{
	int result = sceGxmBeginScene(gxm.context, wait ? SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY : 0,
		gxm.display_render_target, NULL, NULL, gxm.display_sync[gxm.back_buffer],
		&gxm.display_surface[gxm.back_buffer], NULL);

	if (result < 0)
	{
		static unsigned int reported;

		if (reported++ < 16)
			log_line("gxm: cannot begin the interface's display scene: 0x%08x", (unsigned)result);
		return 0;
	}
	gxm.in_scene = 1;
	gxm.scene_draws = 0;
	gxm.scene_indices = 0;
	gxm.scene_serial++;
	if (wait)
	{
		gxm.wait_serial = gxm.scene_serial;
		gxm.texture_scene_since_wait = 0;
	}
	gxm.targets[DISPLAY_TARGET - 1].written_serial = gxm.scene_serial;
	shadow_invalidate();
	gxm.scene_color = DISPLAY_TARGET;
	gxm.scene_cell = 0;
	gxm.scene_depth = 0;
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	return 1;
}

/* begins a scene on the interface layer (vgxm_interface_begin, and
scene_ensure when the interface's draws come back to it): no depth buffer,
no display buffer - nothing waits for the display - and a dependency set,
for the present's display scene that copies it. wait: after the scenes
before it */
static int interface_scene_begin(int wait)
{
	unsigned int flags = (wait ? SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY : 0) |
		(rtt_sync_enabled() ? SCE_GXM_SCENE_FRAGMENT_SET_DEPENDENCY : 0);
	int result = sceGxmBeginScene(gxm.context, flags, gxm.display_render_target, NULL, NULL, NULL,
		&gxm.interface_surface, NULL);

	if (result < 0)
	{
		static unsigned int reported;

		if (reported++ < 16)
			log_line("gxm: cannot begin the interface layer's scene: 0x%08x", (unsigned)result);
		return 0;
	}
	gxm.in_scene = 1;
	gxm.scene_draws = 0;
	gxm.scene_indices = 0;
	gxm.scene_serial++;
	if (wait)
	{
		gxm.wait_serial = gxm.scene_serial;
		gxm.texture_scene_since_wait = 0;
	}
	gxm.targets[DISPLAY_TARGET - 1].written_serial = gxm.scene_serial;
	shadow_invalidate();
	gxm.scene_color = DISPLAY_TARGET;
	gxm.scene_cell = 0;
	gxm.scene_depth = 0;
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	return 1;
}

static int scene_ensure(void)
{
	struct target *color, *depth;
	unsigned int width, height;
	int result;

	unsigned int scene_flags = 0;
	unsigned long wanted_scene_color = scene_target(gxm.wanted_color);

	if (gxm.in_scene && gxm.scene_color == wanted_scene_color && gxm.scene_depth == gxm.wanted_depth &&
		scene_dependency_needed(gxm.scene_serial))
	{
		/* (an open scene samples what a scene before it drew, with no
		wait between: begun again, waiting) */
		gxm.dependency_splits++;
	}
	else if (gxm.in_scene && gxm.scene_color == wanted_scene_color && gxm.scene_depth == gxm.wanted_depth)
	{
		/* HALO_GXM_SCENE_DRAWS (default 300): a scene with this many draws
		is ended and begun again on the same targets, so its primitives fit
		the parameter buffer; an overflowing scene falls into partial
		renders (~75 ms/frame in a fight at 848x480, 1-4 ms when it fits).
		The depth is kept across scenes (force load/store), the colour is */
		static int scene_draw_limit = -1;
		/* HALO_GXM_SCENE_INDICES=n (the 60 fps plan's B1, a measurement;
		0, the default, off): the scene is ended at n indices drawn - the
		parameter buffer fills with the primitives, not the draws - instead
		of at HALO_GXM_SCENE_DRAWS draws, so the main scene of a frame of
		many small draws is not split in two for nothing */
		static long scene_index_limit = -1;

		if (scene_draw_limit < 0)
		{
			const char *setting = getenv("HALO_GXM_SCENE_DRAWS");
			const char *indices = getenv("HALO_GXM_SCENE_INDICES");

			scene_draw_limit = setting ? atoi(setting) : 300;
			scene_index_limit = indices ? atol(indices) : 0;
			if (scene_index_limit > 0)
			{
				log_line("gxm: scenes split at %ld indices instead of %d draws (HALO_GXM_SCENE_INDICES)", scene_index_limit,
					scene_draw_limit);
				scene_draw_limit = 0;
			}
		}
		if ((scene_draw_limit <= 0 || gxm.scene_draws < (unsigned int)scene_draw_limit) &&
			(scene_index_limit <= 0 || gxm.scene_indices < (unsigned long)scene_index_limit))
		{
			unsigned long cell = wanted_scene_color != gxm.wanted_color ? gxm.wanted_color : 0;

			if (cell != gxm.scene_cell)
			{
				/* (another cell of the atlas: its own viewport and clip) */
				gxm.scene_cell = cell;
				shadow_invalidate();
			}
			if (gxm.scene_cell)
				gxm.targets[gxm.scene_cell - 1].written_serial = gxm.scene_serial;
			return 1;
		}
		gxm_scene_splits++;
	}
	if (gxm.in_scene)
	{
		unsigned long long before = sceKernelGetProcessTimeWide();

		sceGxmEndScene(gxm.context, NULL, NULL);
		scene_switch_us[gxm.scene_color == 1 ? 0 : 1] += sceKernelGetProcessTimeWide() - before;
		gxm.in_scene = 0;
	}
	if (wanted_scene_color == DISPLAY_TARGET)
	{
		/* (the interface's draws back on the display: its scene again,
		waiting if a draw samples what a scene since drew) */
		gxm.interface_scenes_again++;
		return gxm.interface_layer ? interface_scene_begin(scene_dependency_needed(0)) :
			display_scene_begin(scene_dependency_needed(0));
	}
	color = wanted_scene_color ? &gxm.targets[wanted_scene_color - 1] : NULL;
	depth = gxm.wanted_depth ? &gxm.targets[gxm.wanted_depth - 1] : NULL;
	if (!color && !depth)
		return 0;
	width = color ? color->width : depth->width;
	height = color ? color->height : depth->height;
	/* a depth target smaller than the colour target cannot serve it */
	if (color && depth && (depth->width < color->width || depth->height < color->height))
		depth = NULL;
	if (gxm.visibility.base && gxm.visibility_bound != (int)gxm.worker_ring_index)
	{
		/* (set between scenes: the frame's tests count into its ring's
		buffer) */
		gxm.visibility_bound = (int)gxm.worker_ring_index;
		sceGxmSetVisibilityBuffer(gxm.context, visibility_buffer(gxm.worker_ring_index), VISIBILITY_CORE_STRIDE);
	}
	if (rtt_sync_enabled())
	{
		scene_flags = SCE_GXM_SCENE_FRAGMENT_SET_DEPENDENCY;
		if (scene_dependency_needed(0))
			scene_flags |= SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY;
	}
	{
		unsigned long long before = sceKernelGetProcessTimeWide();

		/* (a target drawn into a part of it, the dynamic resolution's: only
		the tiles of that part are rendered, loaded and stored -
		HALO_DYNRES_VALID_REGION=0 renders them all) */
		static int valid_regions = -1;
		const struct target *drawn = color ? color : depth;
		SceGxmValidRegion region;
		const SceGxmValidRegion *valid = NULL;

		if (valid_regions < 0)
			valid_regions = !getenv("HALO_DYNRES_VALID_REGION") || atoi(getenv("HALO_DYNRES_VALID_REGION")) != 0;
		if (valid_regions && drawn->scale_kind && (drawn->rect_width < drawn->width || drawn->rect_height < drawn->height))
		{
			/* (the largest coordinates, kept inside the surface: one more
			than the last pixel is still in it, whichever way the driver
			counts) */
			region.xMax = drawn->rect_width < drawn->width ? drawn->rect_width : drawn->width - 1;
			region.yMax = drawn->rect_height < drawn->height ? drawn->rect_height : drawn->height - 1;
			valid = &region;
		}
		result = sceGxmBeginScene(gxm.context, scene_flags, color ? color->render_target : depth->render_target, valid,
			NULL, NULL, color ? &color->color : NULL, depth ? &depth->depth_stencil : NULL);
		if (result < 0 && valid)
		{
			/* (refused: the whole target, and never again) */
			log_line("gxm: a scene's valid region %ux%u refused: 0x%08x; whole targets from now on",
				(unsigned)region.xMax, (unsigned)region.yMax, (unsigned)result);
			valid_regions = 0;
			result = sceGxmBeginScene(gxm.context, scene_flags, color ? color->render_target : depth->render_target, NULL,
				NULL, NULL, color ? &color->color : NULL, depth ? &depth->depth_stencil : NULL);
		}
		scene_switch_us[gxm.wanted_color == 1 ? 0 : 1] += sceKernelGetProcessTimeWide() - before;
	}
	if (result < 0)
	{
		static unsigned int reported;

		if (reported++ < 16)
			log_line("gxm: cannot begin a %ux%u scene: 0x%08x", width, height, (unsigned)result);
		return 0;
	}
	gxm.in_scene = 1;
	gxm.scene_draws = 0;
	gxm.scene_indices = 0;
	gxm_scene_count++;
	gxm.scene_serial++;
	if (scene_flags & SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY)
	{
		gxm.wait_serial = gxm.scene_serial;
		gxm.texture_scene_since_wait = 0;
		gxm.dependency_waits++;
	}
	if (gxm.wanted_color != gxm.presented_target)
		gxm.texture_scene_since_wait = 1;
	if (color)
	{
		color->written_serial = gxm.scene_serial;
		color->written_width = color->rect_width;
		color->written_height = color->rect_height;
	}
	if (depth)
		depth->written_serial = gxm.scene_serial;
	{
		/* which targets the scenes are for (the report at present) */
		unsigned int slot = (unsigned int)(wanted_scene_color ? wanted_scene_color : gxm.wanted_depth + 64) % 128;

		scene_histogram[slot]++;
	}
	shadow_invalidate();
	gxm.scene_color = wanted_scene_color;
	gxm.scene_cell = wanted_scene_color != gxm.wanted_color ? gxm.wanted_color : 0;
	if (gxm.scene_cell)
		gxm.targets[gxm.scene_cell - 1].written_serial = gxm.scene_serial;
	gxm.scene_depth = gxm.wanted_depth;
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	return 1;
}

/* scene_ensure for a draw or clear: the targets its draw samples
(vgxm_note_sampled_target) are taken into account once */
static int scene_ensure_sampling(void)
{
	int result = scene_ensure();

	gxm.sampled_serial = 0;
	gxm.sampled_cell_conflict = 0;
	return result;
}

/* ---------- state */

static SceGxmBlendFactor blend_factor(unsigned long factor)
{
	/* HALO_DSTCOLOR_AS_ONE=1: the colour factors (DST_COLOR, SRC_COLOR)
	stand in as ONE, to measure whether the factor itself is what the
	multiplicative passes cost the GPU (the image is wrong) */
	static int dstcolor_as_one = -1;

	if (dstcolor_as_one < 0)
	{
		const char *setting = getenv("HALO_DSTCOLOR_AS_ONE");
		dstcolor_as_one = setting && atoi(setting) != 0;
	}
	if (dstcolor_as_one && (factor == 774 || factor == 768 || factor == 769))
		return SCE_GXM_BLEND_FACTOR_ONE;
	switch (factor)
	{
	case 0: return SCE_GXM_BLEND_FACTOR_ZERO;
	case 1: return SCE_GXM_BLEND_FACTOR_ONE;
	case 768: return SCE_GXM_BLEND_FACTOR_SRC_COLOR;
	case 769: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
	case 770: return SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
	case 771: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	case 772: return SCE_GXM_BLEND_FACTOR_DST_ALPHA;
	case 773: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
	case 774: return SCE_GXM_BLEND_FACTOR_DST_COLOR;
	case 775: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
	case 776: return SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE;
	/* GXM has no constant colour factors (d3d8_gxm.c makes the draws
	that have one of GXM's: blend_constant.h) */
	default: return SCE_GXM_BLEND_FACTOR_ONE;
	}
}

static SceGxmBlendFunc blend_function(unsigned long operation)
{
	switch (operation)
	{
	case 32778: return SCE_GXM_BLEND_FUNC_SUBTRACT;
	case 32779: case 61445: return SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT;
	case 32775: return SCE_GXM_BLEND_FUNC_MIN;
	case 32776: return SCE_GXM_BLEND_FUNC_MAX;
	default: return SCE_GXM_BLEND_FUNC_ADD;
	}
}

static uint8_t color_mask(unsigned long write)
{
	return (uint8_t)(((write & (1UL << 16)) ? SCE_GXM_COLOR_MASK_R : 0) | ((write & (1UL << 8)) ? SCE_GXM_COLOR_MASK_G : 0) |
		((write & 1UL) ? SCE_GXM_COLOR_MASK_B : 0) | ((write & (1UL << 24)) ? SCE_GXM_COLOR_MASK_A : 0));
}

/* a Direct3D comparison (D3DCMP_*, 0x200 + GL's order) as GXM's */
static unsigned int comparison(unsigned long function, unsigned int shift)
{
	return ((unsigned int)(function ? function : 0x200) & 7) << shift;
}

static SceGxmStencilOp stencil_operation(unsigned long operation)
{
	switch (operation)
	{
	case 0: return SCE_GXM_STENCIL_OP_ZERO;
	case 7681: return SCE_GXM_STENCIL_OP_REPLACE;
	case 7682: return SCE_GXM_STENCIL_OP_INCR;
	case 7683: return SCE_GXM_STENCIL_OP_DECR;
	case 5386: return SCE_GXM_STENCIL_OP_INVERT;
	case 34055: return SCE_GXM_STENCIL_OP_INCR_WRAP;
	case 34056: return SCE_GXM_STENCIL_OP_DECR_WRAP;
	default: return SCE_GXM_STENCIL_OP_KEEP;
	}
}

static SceGxmPrimitiveType primitive_type(unsigned long primitive)
{
	switch (primitive)
	{
	case D3DPT_POINTLIST: return SCE_GXM_PRIMITIVE_POINTS;
	case D3DPT_LINELIST: return SCE_GXM_PRIMITIVE_LINES;
	case D3DPT_TRIANGLESTRIP: return SCE_GXM_PRIMITIVE_TRIANGLE_STRIP;
	case D3DPT_TRIANGLEFAN: return SCE_GXM_PRIMITIVE_TRIANGLE_FAN;
	default: return SCE_GXM_PRIMITIVE_TRIANGLES;
	}
}

/* the scene's target: its render scale across and down (1 for most) and
its drawn rectangle (target_rect_update) */
static const struct target *scene_drawn_target(void)
{
	return gxm.scene_color ? &gxm.targets[gxm.scene_color - 1] :
		gxm.scene_depth ? &gxm.targets[gxm.scene_depth - 1] : NULL;
}

static void scene_scales(float *scale_x, float *scale_y)
{
	const struct target *target = scene_drawn_target();

	*scale_x = target && target->scale_x > 0.0f ? target->scale_x : 1.0f;
	*scale_y = target && target->scale_y > 0.0f ? target->scale_y : 1.0f;
}

static void set_clip(const long unscaled[4])
{
	const struct target *target = scene_drawn_target();
	float scale_x, scale_y, offset_x = 0.0f, offset_y = 0.0f;
	long clip[4];
	long x0, y0, x1, y1;

	scene_scales(&scale_x, &scale_y);
	if (target && !gxm.scene_cell)
	{
		offset_x = target->offset_x;
		offset_y = target->offset_y;
	}
	if (scale_x != 1.0f || scale_y != 1.0f || offset_x != 0.0f || offset_y != 0.0f)
	{
		clip[0] = (long)(offset_x + unscaled[0] * scale_x);
		clip[1] = (long)(offset_y + unscaled[1] * scale_y);
		clip[2] = (long)(offset_x + unscaled[2] * scale_x + 0.999f);
		clip[3] = (long)(offset_y + unscaled[3] * scale_y + 0.999f);
		/* (nothing outside the drawn rectangle: a target of the dynamic
		resolution keeps its memory's size; the interface on the display,
		nothing outside the picture - from its offset to rect_width x
		rect_height there) */
		if (target && !gxm.scene_cell)
		{
			if (clip[0] < (long)offset_x)
				clip[0] = (long)offset_x;
			if (clip[1] < (long)offset_y)
				clip[1] = (long)offset_y;
			if (clip[2] > (long)target->rect_width)
				clip[2] = (long)target->rect_width;
			if (clip[3] > (long)target->rect_height)
				clip[3] = (long)target->rect_height;
		}
	}
	else
		memcpy(clip, unscaled, sizeof(clip));
	x0 = clip[0] < 0 ? 0 : clip[0];
	y0 = clip[1] < 0 ? 0 : clip[1];
	x1 = clip[2];
	y1 = clip[3];

	if (x1 <= x0 || y1 <= y0)
		sceGxmSetRegionClip(gxm.context, SCE_GXM_REGION_CLIP_ALL, 0, 0, 0, 0);
	else
		sceGxmSetRegionClip(gxm.context, SCE_GXM_REGION_CLIP_OUTSIDE, (unsigned int)x0, (unsigned int)y0,
			(unsigned int)x1 - 1, (unsigned int)y1 - 1);
}

/* ---------- the context's state, set only when it changes */

static struct
{
	const SceGxmVertexProgram *vertex_program;
	const SceGxmFragmentProgram *fragment_program;
	const void *streams[VGXM_STREAM_COUNT];
	const void *vertex_chunks[6], *vertex_uniforms, *fragment_uniforms[2];
	unsigned long textures[4][4];
	int texture_set[4];
	SceGxmDepthFunc depth_function;
	int depth_write;
	unsigned long stencil[7];
	int cull;
	int bias[2];
	float viewport[6];
	long clip[4];
	float clip_scale[2];
	int valid;
} shadow;

static void shadow_invalidate(void)
{
	memset(&shadow, 0, sizeof(shadow));
	shadow.valid = 1;
	shadow.depth_function = (SceGxmDepthFunc)0xffffffffu;
	shadow.depth_write = -1;
	shadow.cull = -1;
	shadow.bias[0] = shadow.bias[1] = 0x7fffffff;
	memset(shadow.stencil, 0xff, sizeof(shadow.stencil));
	memset(shadow.viewport, 0xff, sizeof(shadow.viewport));
	memset(shadow.clip, 0xff, sizeof(shadow.clip));
}

/* a draw into a cell of an atlas: its viewport moved to the cell, its clip
kept to the cell and moved with it (offsets of whole cells: the same
pixels, sample positions and clip as in a target of its own) */
static void cell_place(float viewport[6], long clip[4])
{
	const struct target *cell = &gxm.targets[gxm.scene_cell - 1];

	viewport[0] += (float)cell->cell_x;
	viewport[1] += (float)cell->cell_y;
	if (clip[0] < 0)
		clip[0] = 0;
	if (clip[1] < 0)
		clip[1] = 0;
	if (clip[2] > (long)cell->width)
		clip[2] = (long)cell->width;
	if (clip[3] > (long)cell->height)
		clip[3] = (long)cell->height;
	if (clip[2] < clip[0])
		clip[2] = clip[0];
	if (clip[3] < clip[1])
		clip[3] = clip[1];
	clip[0] += (long)cell->cell_x;
	clip[2] += (long)cell->cell_x;
	clip[1] += (long)cell->cell_y;
	clip[3] += (long)cell->cell_y;
}

/* (the direct draw packets' program memos: vita_gxm.h vgxm_program_memo) */
static int program_memo_verify_on;
static unsigned long program_memo_mismatch_count, program_memo_taken, program_memo_filled;

void vgxm_program_memo_verify(int on)
{
	program_memo_verify_on = on;
}

unsigned long vgxm_program_memo_mismatches(void)
{
	return program_memo_mismatch_count;
}

void vgxm_program_memo_counts(unsigned long *taken, unsigned long *filled)
{
	*taken = program_memo_taken;
	*filled = program_memo_filled;
}

void vgxm_draw(const struct vgxm_draw *draw)
{
	struct vertex_program_key key;
	SceGxmVertexProgram *vertex_program;
	SceGxmFragmentProgram *fragment_program;
	SceGxmBlendInfo blend;
	const SceGxmBlendInfo *blend_info = NULL;
	const struct shader *fragment_shader;
	unsigned int index;

	if (!gxm.ready || !draw->index_count || !scene_ensure_sampling())
		return;
	if (draw->blend || color_mask(draw->color_write) != SCE_GXM_COLOR_MASK_ALL)
	{
		memset(&blend, 0, sizeof(blend));
		blend.colorMask = color_mask(draw->color_write);
		if (draw->blend)
		{
			blend.colorFunc = blend.alphaFunc = blend_function(draw->blend_operation);
			blend.colorSrc = blend.alphaSrc = blend_factor(draw->blend_source);
			blend.colorDst = blend.alphaDst = blend_factor(draw->blend_destination);
			/* MIN and MAX do not use the factors (on the Xbox as in OpenGL),
			and GXM links them only with ONE: the needler's max screen flash,
			INVDESTCOLOR/INVCONSTANTCOLOR, was "cannot link a fragment program:
			0x805b0003" and not drawn (d3d8_gxm.c makes it ONE/ONE before
			this; here for any other way in) */
			if (blend.colorFunc == SCE_GXM_BLEND_FUNC_MIN || blend.colorFunc == SCE_GXM_BLEND_FUNC_MAX)
				blend.colorSrc = blend.alphaSrc = blend.colorDst = blend.alphaDst = SCE_GXM_BLEND_FACTOR_ONE;
		}
		else
		{
			blend.colorFunc = blend.alphaFunc = SCE_GXM_BLEND_FUNC_NONE;
			blend.colorSrc = blend.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE;
			blend.colorDst = blend.alphaDst = SCE_GXM_BLEND_FACTOR_ZERO;
		}
		blend_info = &blend;
	}
	{
		/* (a direct draw packet's draw: the programs it linked last, while
		it asks for the same; vgxm_program_memo) */
		struct vgxm_program_memo *memo = draw->program_memo;
		uint32_t blend_word = 0xffffffffU;

		if (blend_info)
		{
			blend_word = 0;
			memcpy(&blend_word, blend_info, sizeof(*blend_info) < 4 ? sizeof(*blend_info) : 4);
		}
		if (memo && memo->valid && memo->vertex_shader == draw->vertex_shader &&
			memo->fragment_shader == draw->fragment_shader && memo->blend_word == blend_word &&
			memo->attribute_count == draw->attribute_count && memo->stream_count == draw->stream_count &&
			!memcmp(memo->strides, draw->strides, sizeof(draw->strides[0]) * draw->stream_count) &&
			!memcmp(memo->attributes, draw->attributes, sizeof(draw->attributes[0]) * draw->attribute_count))
		{
			vertex_program = memo->vertex_program;
			fragment_program = memo->fragment_program;
			program_memo_taken++;
			if (program_memo_verify_on)
			{
				memset(&key, 0, sizeof(key));
				key.shader = draw->vertex_shader;
				key.attribute_count = draw->attribute_count;
				memcpy(key.attributes, draw->attributes, sizeof(key.attributes[0]) * draw->attribute_count);
				key.stream_count = draw->stream_count;
				memcpy(key.strides, draw->strides, sizeof(key.strides[0]) * draw->stream_count);
				if (vertex_program_get(&key) != vertex_program ||
					fragment_program_get(draw->fragment_shader, draw->vertex_shader, blend_info) != fragment_program)
				{
					if (program_memo_mismatch_count++ < 8)
						log_line("gxm: direct draw packet: its memo's programs are not the ones looked up (shaders %lu/%lu)",
							draw->vertex_shader, draw->fragment_shader);
				}
			}
		}
		else
		{
			memset(&key, 0, sizeof(key));
			key.shader = draw->vertex_shader;
			key.attribute_count = draw->attribute_count;
			memcpy(key.attributes, draw->attributes, sizeof(key.attributes[0]) * draw->attribute_count);
			key.stream_count = draw->stream_count;
			memcpy(key.strides, draw->strides, sizeof(key.strides[0]) * draw->stream_count);
			vertex_program = vertex_program_get(&key);
			fragment_program = fragment_program_get(draw->fragment_shader, draw->vertex_shader, blend_info);
			if (memo && vertex_program && fragment_program && draw->attribute_count <= VGXM_ATTRIBUTE_COUNT &&
				draw->stream_count <= VGXM_STREAM_COUNT)
			{
				memo->vertex_shader = draw->vertex_shader;
				memo->fragment_shader = draw->fragment_shader;
				memo->blend_word = blend_word;
				memo->attribute_count = draw->attribute_count;
				memo->stream_count = draw->stream_count;
				memcpy(memo->strides, draw->strides, sizeof(draw->strides[0]) * draw->stream_count);
				memcpy(memo->attributes, draw->attributes, sizeof(draw->attributes[0]) * draw->attribute_count);
				memo->vertex_program = vertex_program;
				memo->fragment_program = fragment_program;
				memo->valid = 1;
				program_memo_filled++;
			}
		}
	}
	if (!vertex_program || !fragment_program)
		return;
	if (!shadow.valid)
		shadow_invalidate();
	if (shadow.vertex_program != vertex_program)
	{
		shadow.vertex_program = vertex_program;
		sceGxmSetVertexProgram(gxm.context, vertex_program);
	}
	if (shadow.fragment_program != fragment_program)
	{
		shadow.fragment_program = fragment_program;
		sceGxmSetFragmentProgram(gxm.context, fragment_program);
	}
	for (index = 0; index < draw->stream_count; index++)
	{
		if (shadow.streams[index] != draw->streams[index])
		{
			shadow.streams[index] = draw->streams[index];
			sceGxmSetVertexStream(gxm.context, index, draw->streams[index]);
		}
	}
	{
		/* the constant chunks' BUFFER indices (vita_xgpu.h VITA_VC_BUFFER) */
		static const unsigned int chunk_buffer[6] = { 0, 2, 3, 4, 5, 6 };
		unsigned int chunk;

		for (chunk = 0; chunk < 6; chunk++)
		{
			if (draw->vertex_chunks[chunk] && shadow.vertex_chunks[chunk] != draw->vertex_chunks[chunk])
			{
				shadow.vertex_chunks[chunk] = draw->vertex_chunks[chunk];
				sceGxmSetVertexUniformBuffer(gxm.context, chunk_buffer[chunk], draw->vertex_chunks[chunk]);
			}
		}
	}
	if (shadow.vertex_uniforms != draw->vertex_uniforms)
	{
		shadow.vertex_uniforms = draw->vertex_uniforms;
		sceGxmSetVertexUniformBuffer(gxm.context, 1, draw->vertex_uniforms);
	}
	for (index = 0; index < 2; index++)
	{
		if (shadow.fragment_uniforms[index] != draw->fragment_uniforms[index])
		{
			shadow.fragment_uniforms[index] = draw->fragment_uniforms[index];
			sceGxmSetFragmentUniformBuffer(gxm.context, index, draw->fragment_uniforms[index]);
		}
	}
	fragment_shader = &gxm.shaders[draw->fragment_shader - 1];
	for (index = 0; index < 4; index++)
	{
		int slot = fragment_shader->sampler_index[index];

		if (slot < 0 || !draw->textures[index])
			continue;
		/* (the device declares a sampler only for a stage with a texture) */
		if (!shadow.texture_set[slot] || vita_words_differ(shadow.textures[slot], draw->textures[index]->control, 4))
		{
			memcpy(shadow.textures[slot], draw->textures[index]->control, 16);
			shadow.texture_set[slot] = 1;
			sceGxmSetFragmentTexture(gxm.context, (unsigned int)slot, (const SceGxmTexture *)draw->textures[index]);
		}
	}

	{
		/* (the interface on the display has no depth buffer: no depth or
		stencil test there, vgxm_interface_begin) */
		int depthless = gxm.scene_color == DISPLAY_TARGET;
		SceGxmDepthFunc depth_function = draw->depth_test && !depthless ?
			(SceGxmDepthFunc)comparison(draw->depth_function, 22) : SCE_GXM_DEPTH_FUNC_ALWAYS;
		int depth_write = draw->depth_write && !depthless ? 1 : 0;
		unsigned long stencil[7];
		int cull = draw->cull == D3DCULL_CW ? SCE_GXM_CULL_CW : draw->cull == D3DCULL_CCW ? SCE_GXM_CULL_CCW : SCE_GXM_CULL_NONE;
		int bias[2];

		if (shadow.depth_function != depth_function)
		{
			shadow.depth_function = depth_function;
			sceGxmSetFrontDepthFunc(gxm.context, depth_function);
		}
		if (shadow.depth_write != depth_write)
		{
			shadow.depth_write = depth_write;
			sceGxmSetFrontDepthWriteEnable(gxm.context, depth_write ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED);
		}
		if (draw->stencil_test && !depthless)
		{
			stencil[0] = comparison(draw->stencil_function, 25);
			stencil[1] = stencil_operation(draw->stencil_fail);
			stencil[2] = stencil_operation(draw->stencil_depth_fail);
			stencil[3] = stencil_operation(draw->stencil_pass);
			stencil[4] = draw->stencil_read_mask & 0xff;
			stencil[5] = draw->stencil_write_mask & 0xff;
			stencil[6] = draw->stencil_reference & 0xff;
		}
		else
		{
			stencil[0] = SCE_GXM_STENCIL_FUNC_ALWAYS;
			stencil[1] = stencil[2] = stencil[3] = SCE_GXM_STENCIL_OP_KEEP;
			stencil[4] = stencil[5] = stencil[6] = 0;
		}
		if (vita_words_differ(shadow.stencil, stencil, sizeof(stencil) / 4))
		{
			memcpy(shadow.stencil, stencil, sizeof(stencil));
			sceGxmSetFrontStencilFunc(gxm.context, (SceGxmStencilFunc)stencil[0], (SceGxmStencilOp)stencil[1],
				(SceGxmStencilOp)stencil[2], (SceGxmStencilOp)stencil[3], (unsigned char)stencil[4], (unsigned char)stencil[5]);
			sceGxmSetFrontStencilRef(gxm.context, (unsigned int)stencil[6]);
		}
		if (shadow.cull != cull)
		{
			shadow.cull = cull;
			sceGxmSetCullMode(gxm.context, (SceGxmCullMode)cull);
		}
		{
			/* (debug, #26 effects flicker) HALO_GXM_DEPTH_BIAS=<scale>: the
			draws' depth bias (D3DRS_ZBIAS as polygon offset: the effects'
			particles, the decals) times this; 0 = none. Unset: as the game
			sets it. For telling on the hardware whether the SGX takes the
			units on another scale than the Xbox's, which the emulator
			cannot show */
			static float bias_scale = -1.0f;

			if (bias_scale < 0.0f)
			{
				const char *setting = getenv("HALO_GXM_DEPTH_BIAS");

				bias_scale = setting && *setting ? (float)atof(setting) : 1.0f;
				if (bias_scale < 0.0f)
					bias_scale = 1.0f;
				if (setting && *setting)
					log_line("gxm: depth bias times %.2f (HALO_GXM_DEPTH_BIAS)", bias_scale);
			}
			bias[0] = (int)(draw->depth_bias_slope * bias_scale);
			bias[1] = (int)(draw->depth_bias_units * bias_scale);
		}
		if (shadow.bias[0] != bias[0] || shadow.bias[1] != bias[1])
		{
			shadow.bias[0] = bias[0];
			shadow.bias[1] = bias[1];
			sceGxmSetFrontDepthBias(gxm.context, bias[0], bias[1]);
		}
		{
			/* (the viewport in the target's pixels: scaled with it, and moved
			to the picture on the display for the interface) */
			float scale_x, scale_y;
			float viewport[6];
			long clip[4];
			const struct target *drawn = gxm.scene_cell ? NULL : scene_drawn_target();

			scene_scales(&scale_x, &scale_y);
			viewport[0] = draw->viewport_offset[0] * scale_x + (drawn ? drawn->offset_x : 0.0f);
			viewport[1] = draw->viewport_offset[1] * scale_y + (drawn ? drawn->offset_y : 0.0f);
			viewport[2] = draw->viewport_offset[2];
			viewport[3] = draw->viewport_scale[0] * scale_x;
			viewport[4] = draw->viewport_scale[1] * scale_y;
			viewport[5] = draw->viewport_scale[2];
			memcpy(clip, draw->clip, sizeof(clip));
			if (gxm.scene_cell)
				cell_place(viewport, clip);
			if (vita_words_differ(shadow.viewport, viewport, sizeof(viewport) / 4))
			{
				memcpy(shadow.viewport, viewport, sizeof(viewport));
				sceGxmSetViewport(gxm.context, viewport[0], viewport[3], viewport[1], viewport[4], viewport[2], viewport[5]);
			}
			if (vita_words_differ(shadow.clip, clip, sizeof(shadow.clip) / 4) || shadow.clip_scale[0] != scale_x ||
				shadow.clip_scale[1] != scale_y)
			{
				memcpy(shadow.clip, clip, sizeof(shadow.clip));
				shadow.clip_scale[0] = scale_x;
				shadow.clip_scale[1] = scale_y;
				set_clip(clip);
			}
		}
	}
	if (draw->visibility_index && draw->visibility_index < VGXM_VISIBILITY_SLOTS && gxm.visibility.base)
	{
		/* a visibility test's draw (a lens flare's occlusion quad): its
		samples that pass count into its slot */
		unsigned int ring = gxm.worker_ring_index;

		sceGxmSetFrontVisibilityTestIndex(gxm.context, (unsigned int)draw->visibility_index);
		sceGxmSetBackVisibilityTestIndex(gxm.context, (unsigned int)draw->visibility_index);
		sceGxmSetFrontVisibilityTestOp(gxm.context, SCE_GXM_VISIBILITY_TEST_OP_INCREMENT);
		sceGxmSetBackVisibilityTestOp(gxm.context, SCE_GXM_VISIBILITY_TEST_OP_INCREMENT);
		sceGxmSetFrontVisibilityTestEnable(gxm.context, SCE_GXM_VISIBILITY_TEST_ENABLED);
		sceGxmSetBackVisibilityTestEnable(gxm.context, SCE_GXM_VISIBILITY_TEST_ENABLED);
		sceGxmDraw(gxm.context, primitive_type(draw->primitive), SCE_GXM_INDEX_FORMAT_U16, draw->indices,
			(unsigned int)draw->index_count);
		/* (off again at once: no other draw, clear or blit counts) */
		sceGxmSetFrontVisibilityTestEnable(gxm.context, SCE_GXM_VISIBILITY_TEST_DISABLED);
		sceGxmSetBackVisibilityTestEnable(gxm.context, SCE_GXM_VISIBILITY_TEST_DISABLED);
		{
			float scale_x, scale_y;

			scene_scales(&scale_x, &scale_y);
			gxm.visibility_scale[ring] = scale_x * scale_y;
		}
		if (draw->visibility_index > gxm.visibility_slots_used[ring])
			gxm.visibility_slots_used[ring] = (unsigned int)draw->visibility_index;
		gxm.scene_draws++;
		return;
	}
	sceGxmDraw(gxm.context, primitive_type(draw->primitive), SCE_GXM_INDEX_FORMAT_U16, draw->indices,
		(unsigned int)draw->index_count);
	gxm.scene_draws++;
	gxm.scene_indices += draw->index_count;
}

void vgxm_clear(unsigned long flags, unsigned long color, float depth, unsigned long stencil, const long clip[4])
{
	struct vertex_program_key key;
	SceGxmVertexProgram *vertex_program;
	SceGxmFragmentProgram *fragment_program;
	SceGxmBlendInfo blend;
	struct target *target;
	float *vertices, *uniforms;
	unsigned short *indices;
	unsigned int width, height;
	uint8_t mask = 0;

	if (!gxm.ready || !scene_ensure_sampling())
		return;
	target = gxm.scene_cell ? &gxm.targets[gxm.scene_cell - 1] :
		gxm.scene_color ? &gxm.targets[gxm.scene_color - 1] : &gxm.targets[gxm.scene_depth - 1];
	width = target->width;
	height = target->height;
	/* (the interface on the display: no depth buffer) */
	if (gxm.scene_color == DISPLAY_TARGET)
		flags &= ~(unsigned long)(D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL);
	if (flags & D3DCLEAR_TARGET_R) mask |= SCE_GXM_COLOR_MASK_R;
	if (flags & D3DCLEAR_TARGET_G) mask |= SCE_GXM_COLOR_MASK_G;
	if (flags & D3DCLEAR_TARGET_B) mask |= SCE_GXM_COLOR_MASK_B;
	if (flags & D3DCLEAR_TARGET_A) mask |= SCE_GXM_COLOR_MASK_A;
	if (!gxm.scene_color)
		mask = 0;
	if (!mask && !(flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)))
		return;
	vertices = vgxm_worker_alloc(4 * 3 * sizeof(float), 16);
	uniforms = vgxm_worker_alloc(4 * sizeof(float), 16);
	indices = vgxm_worker_alloc(4 * sizeof(unsigned short), 16);
	if (!vertices || !uniforms || !indices)
		return;
	{
		/* (the clip is in the game's pixels: in a scaled target's, as
		set_clip has it - a part of a scaled target was cleared at the
		unscaled place before, and only where that overlapped the clip) */
		float scale_x = 1.0f, scale_y = 1.0f, offset_x = 0.0f, offset_y = 0.0f, x0, x1, y0, y1;

		if (!gxm.scene_cell)
		{
			scene_scales(&scale_x, &scale_y);
			offset_x = target->offset_x;
			offset_y = target->offset_y;
		}
		x0 = 2.0f * ((float)clip[0] * scale_x + offset_x) / (float)width - 1.0f;
		x1 = 2.0f * ((float)clip[2] * scale_x + offset_x) / (float)width - 1.0f;
		y0 = 1.0f - 2.0f * ((float)clip[1] * scale_y + offset_y) / (float)height;
		y1 = 1.0f - 2.0f * ((float)clip[3] * scale_y + offset_y) / (float)height;
		{
			float corners[4][3] = { { x0, y0, depth }, { x1, y0, depth }, { x0, y1, depth }, { x1, y1, depth } };

			memcpy(vertices, corners, sizeof(corners));
		}
	}
	uniforms[0] = ((color >> 16) & 0xff) / 255.0f;
	uniforms[1] = ((color >> 8) & 0xff) / 255.0f;
	uniforms[2] = (color & 0xff) / 255.0f;
	uniforms[3] = ((color >> 24) & 0xff) / 255.0f;
	indices[0] = 0; indices[1] = 1; indices[2] = 2; indices[3] = 3;

	memset(&key, 0, sizeof(key));
	key.shader = gxm.clear_vertex;
	key.attribute_count = 1;
	key.attributes[0].reg = 0xff;
	key.stream_count = 1;
	key.strides[0] = 3 * sizeof(float);
	{
		/* the clear program's input is named position */
		static SceGxmVertexProgram *program;

		if (!program)
		{
			const struct shader *shader = &gxm.shaders[gxm.clear_vertex - 1];
			const SceGxmProgramParameter *parameter = sceGxmProgramFindParameterByName(shader->program, "position");
			SceGxmVertexAttribute attribute;
			SceGxmVertexStream stream;

			attribute.streamIndex = 0;
			attribute.offset = 0;
			attribute.format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
			attribute.componentCount = 3;
			attribute.regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(parameter);
			stream.stride = 3 * sizeof(float);
			stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
			sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, &attribute, 1, &stream, 1, &program);
		}
		vertex_program = program;
	}
	(void)key;
	memset(&blend, 0, sizeof(blend));
	blend.colorMask = mask;
	blend.colorFunc = blend.alphaFunc = SCE_GXM_BLEND_FUNC_NONE;
	blend.colorSrc = blend.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE;
	blend.colorDst = blend.alphaDst = SCE_GXM_BLEND_FACTOR_ZERO;
	fragment_program = fragment_program_get(gxm.clear_fragment, gxm.clear_vertex, &blend);
	if (!vertex_program || !fragment_program)
		return;
	shadow.valid = 0;
	sceGxmSetVertexProgram(gxm.context, vertex_program);
	sceGxmSetFragmentProgram(gxm.context, fragment_program);
	sceGxmSetVertexStream(gxm.context, 0, vertices);
	sceGxmSetFragmentUniformBuffer(gxm.context, 0, uniforms);
	sceGxmSetFrontDepthFunc(gxm.context, SCE_GXM_DEPTH_FUNC_ALWAYS);
	sceGxmSetFrontDepthWriteEnable(gxm.context, (flags & D3DCLEAR_ZBUFFER) ? SCE_GXM_DEPTH_WRITE_ENABLED :
		SCE_GXM_DEPTH_WRITE_DISABLED);
	if (flags & D3DCLEAR_STENCIL)
	{
		sceGxmSetFrontStencilFunc(gxm.context, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_REPLACE,
			SCE_GXM_STENCIL_OP_REPLACE, SCE_GXM_STENCIL_OP_REPLACE, 0xff, 0xff);
		sceGxmSetFrontStencilRef(gxm.context, stencil & 0xff);
	}
	else
	{
		sceGxmSetFrontStencilFunc(gxm.context, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP,
			SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, 0, 0);
	}
	sceGxmSetCullMode(gxm.context, SCE_GXM_CULL_NONE);
	sceGxmSetFrontDepthBias(gxm.context, 0, 0);
	{
		float viewport[6] = { width * 0.5f, height * 0.5f, 0.0f, width * 0.5f, -(float)height * 0.5f, 1.0f };
		long placed[4];

		memcpy(placed, clip, sizeof(placed));
		if (gxm.scene_cell)
			cell_place(viewport, placed);
		sceGxmSetViewport(gxm.context, viewport[0], viewport[3], viewport[1], viewport[4], viewport[2], viewport[5]);
		set_clip(placed);
	}
	sceGxmDraw(gxm.context, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, indices, 4);
	gxm.scene_draws++;
}

void vgxm_visibility_frame(unsigned long frame)
{
	gxm.visibility_next_game_frame = frame;
}

/* (the game's thread) the newest buffer whose frame the GPU has finished:
the game asks at the start of the next frame, when that frame is still
ahead of the GPU, and takes a result a frame or two old rather than wait */
int vgxm_visibility_newest(unsigned long *frame)
{
	unsigned int ring, newest_frame = 0, completed = *gxm.notification;
	int newest = -1;

	if (!gxm.visibility.base)
		return -1;
	for (ring = 0; ring < RING_COUNT; ring++)
	{
		unsigned int gpu_frame = gxm.visibility_frame[ring];

		if (gpu_frame && (int)(completed - gpu_frame) >= 0 && (newest < 0 || (int)(gpu_frame - newest_frame) > 0))
		{
			newest = (int)ring;
			newest_frame = gpu_frame;
		}
	}
	if (newest >= 0)
		*frame = gxm.visibility_game_frame[newest];
	return newest;
}

#define VISIBILITY_COUNT_MAXIMUM (1ull << 20)

unsigned long vgxm_visibility_count(int buffer, unsigned long slot)
{
	const unsigned int *counts;
	unsigned long long samples = 0;
	unsigned int core;
	float scale;

	if (!gxm.visibility.base || buffer < 0 || buffer >= RING_COUNT || slot >= VGXM_VISIBILITY_SLOTS)
		return 0;
	counts = visibility_buffer((unsigned int)buffer);
	for (core = 0; core < VISIBILITY_CORES; core++)
		samples += counts[core * (VISIBILITY_CORE_STRIDE / 4) + slot];
	/* (samples of a scaled target: the game counts its own pixels) */
	scale = gxm.visibility_scale[buffer];
	if (scale > 0.0f && scale < 1.0f)
		samples = (unsigned long long)(samples / scale + 0.5f);
	/* (no more than a quad can cover, many times over: the lens flares
	work out 255 x visible / expected in 32 bits, and Vita3K leaves the
	counts at 0xffffffff - summed over the cores and scaled, that wrapped
	or overflowed differently at each render scale, and the flares' glow
	showed at 100% only) */
	if (samples > VISIBILITY_COUNT_MAXIMUM)
		samples = VISIBILITY_COUNT_MAXIMUM;
	return (unsigned long)samples;
}

/* ---------- frames */

/* the built-in blit's vertex program (position, texcoord), made once */
static SceGxmVertexProgram *blit_vertex_program(void)
{
	static SceGxmVertexProgram *vertex_program;

	if (!vertex_program)
	{
		const struct shader *shader = &gxm.shaders[gxm.blit_vertex - 1];
		SceGxmVertexAttribute attributes[2];
		SceGxmVertexStream stream;

		attributes[0].streamIndex = 0;
		attributes[0].offset = 0;
		attributes[0].format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
		attributes[0].componentCount = 2;
		attributes[0].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(
			sceGxmProgramFindParameterByName(shader->program, "position"));
		attributes[1].streamIndex = 0;
		attributes[1].offset = 2 * sizeof(float);
		attributes[1].format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
		attributes[1].componentCount = 2;
		attributes[1].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(
			sceGxmProgramFindParameterByName(shader->program, "texcoord"));
		stream.stride = 4 * sizeof(float);
		stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
		if (sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, attributes, 2, &stream, 1, &vertex_program) < 0)
			return NULL;
	}
	return vertex_program;
}

/* the texture, opaque, over the display's pixels left..left+width,
top..top+height, with the built-in blit programs (the display scene is
the current one) */
static void blit_texture(const SceGxmTexture *texture, float left, float top, float width, float height)
{
	SceGxmVertexProgram *vertex_program = blit_vertex_program();
	SceGxmFragmentProgram *fragment_program;
	float *vertices, *uniforms;
	unsigned short *indices;
	float x0, x1, y0, y1;

	if (!vertex_program)
		return;
#ifdef HALO_HALO2
	if (blit_program_next)
	{
		fragment_program = fragment_program_get(blit_program_next, gxm.blit_vertex, NULL);
		uniforms = vgxm_worker_alloc(8 * sizeof(float), 16);
		if (uniforms)
			memcpy(uniforms, blit_h3_coefficients, 8 * sizeof(float));
		blit_program_next = 0;
	}
	else
#endif
	{
		fragment_program = fragment_program_get(gxm.blit_fragment, gxm.blit_vertex, NULL);
		uniforms = vgxm_worker_alloc(4 * sizeof(float), 16);
		if (uniforms)
		{
			uniforms[0] = blit_curve;
			uniforms[1] = uniforms[2] = uniforms[3] = 0.0f;
		}
	}
	vertices = vgxm_worker_alloc(4 * 4 * sizeof(float), 16);
	indices = vgxm_worker_alloc(4 * sizeof(unsigned short), 16);
	if (!fragment_program || !vertices || !indices || !uniforms)
		return;
	x0 = 2.0f * left / DISPLAY_WIDTH - 1.0f;
	x1 = 2.0f * (left + width) / DISPLAY_WIDTH - 1.0f;
	y0 = 1.0f - 2.0f * top / DISPLAY_HEIGHT;
	y1 = 1.0f - 2.0f * (top + height) / DISPLAY_HEIGHT;
	{
		float quad[4][4] = {
			{ x0, y0, 0.0f, 0.0f }, { x1, y0, 1.0f, 0.0f },
			{ x0, y1, 0.0f, 1.0f }, { x1, y1, 1.0f, 1.0f },
		};

		memcpy(vertices, quad, sizeof(quad));
	}
	indices[0] = 0; indices[1] = 1; indices[2] = 2; indices[3] = 3;
	shadow.valid = 0;
	sceGxmSetVertexProgram(gxm.context, vertex_program);
	sceGxmSetFragmentProgram(gxm.context, fragment_program);
	sceGxmSetVertexStream(gxm.context, 0, vertices);
	sceGxmSetFragmentTexture(gxm.context, 0, texture);
	sceGxmSetFragmentUniformBuffer(gxm.context, 0, uniforms);
	sceGxmSetFrontDepthFunc(gxm.context, SCE_GXM_DEPTH_FUNC_ALWAYS);
	sceGxmSetFrontDepthWriteEnable(gxm.context, SCE_GXM_DEPTH_WRITE_DISABLED);
	sceGxmSetFrontStencilFunc(gxm.context, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP,
		SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, 0, 0);
	sceGxmSetCullMode(gxm.context, SCE_GXM_CULL_NONE);
	sceGxmSetFrontDepthBias(gxm.context, 0, 0);
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	sceGxmSetViewport(gxm.context, DISPLAY_WIDTH * 0.5f, DISPLAY_WIDTH * 0.5f, DISPLAY_HEIGHT * 0.5f,
		-DISPLAY_HEIGHT * 0.5f, 0.0f, 1.0f);
	sceGxmSetRegionClip(gxm.context, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
	sceGxmDraw(gxm.context, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, indices, 4);
	gxm.scene_draws++;
}

static void blit(struct target *source)
{
	SceGxmTexture texture;
	float width, height;

	/* the picture at the display's height, its shape kept (a 4:3 frame,
	HALO_DISPLAY_WIDTH=640, between black bars); sharp: the same size,
	sampled nearest rather than bilinear */
	/* (the shape the game drew, the size asked for: the dynamic
	resolution's rectangle rounds its sides apart) */
	unsigned int shape_width = source->asked_width ? source->asked_width : source->width;
	unsigned int shape_height = source->asked_height ? source->asked_height : source->height;
	unsigned int drawn_width = source->written_width ? source->written_width :
		source->rect_width ? source->rect_width : source->width;
	unsigned int drawn_height = source->written_height ? source->written_height :
		source->rect_height ? source->rect_height : source->height;

	height = (float)DISPLAY_HEIGHT;
	width = height * (float)shape_width / (float)shape_height;
	if (width > DISPLAY_WIDTH)
	{
		/* (wider than the display: the whole width, and the height kept
		within a few lines of the display's, as 848 columns are) */
		width = DISPLAY_WIDTH;
		height = width * (float)shape_height / (float)shape_width;
		if (height > DISPLAY_HEIGHT - 4)
			height = DISPLAY_HEIGHT;
	}
	/* (whole pixels, the picture centred) */
	gxm.picture_width = (float)(int)(width + 0.5f);
	gxm.picture_height = (float)(int)(height + 0.5f);
	gxm.picture_left = (float)(int)((DISPLAY_WIDTH - gxm.picture_width) / 2.0f);
	gxm.picture_top = (float)(int)((DISPLAY_HEIGHT - gxm.picture_height) / 2.0f);
	/* (its drawn rectangle: all of it but for the dynamic resolution) */
	sceGxmTextureInitLinearStrided(&texture, source->memory.base, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB, drawn_width,
		drawn_height, source->stride * 4);
	{
		SceGxmTextureFilter filter = gxm.upscale_filter == 1 ? SCE_GXM_TEXTURE_FILTER_POINT : SCE_GXM_TEXTURE_FILTER_LINEAR;

		sceGxmTextureSetMinFilter(&texture, filter);
		sceGxmTextureSetMagFilter(&texture, filter);
	}
	/* (the 3D picture, and the interface in it when it is not on its own
	layer: the display's brightness setting) */
	blit_curve = halo_brightness_curve();
#ifdef HALO_HALO2
	/* (a Halo 3 level's: its screen curve, the brightness in it) */
	h3_screen_curve_begin();
#endif
	blit_texture(&texture, gxm.picture_left, gxm.picture_top, gxm.picture_width, gxm.picture_height);
	blit_curve = 0.0f;
}

/* ---------- the movie (d3d8_gxm.c halo_d3d_movie_*)

The movies' frames (bink_vita.c, vita_movie.c's conversion) are written by
the CPU into memory of the renderer's own that the GPU reads as it is -
user RAM mapped uncached (as the rings), or CDRAM - and drawn at the
present over the frame's picture, at the display's resolution, with the
built-in blit programs (shipped in every build: no program of the game's
combiners is needed, which a Vita without the shader compiler could not
make - the movie's own was missing from shaders.pak, the picture black
while the sound played). */
static struct block movie_memory;
static int movie_memory_cdram;
static struct
{
	const void *pixels;
	unsigned int width, height, pitch;
	float rect[4];
	int pending;
	unsigned long drawn;
} movie_frame;

void vgxm_movie_memory_free(void)
{
	if (!movie_memory.base)
		return;
	if (movie_memory_cdram)
		memory_bytes[_memory_other] -= movie_memory.size;
	memory_os_free(&movie_memory);
	memset(&movie_memory, 0, sizeof(movie_memory));
	memset(&movie_frame, 0, sizeof(movie_frame));
}

void *vgxm_movie_memory(unsigned long bytes, int cdram_first, const char **kind)
{
	int attempt;

	vgxm_movie_memory_free();
	for (attempt = 0; attempt < 2; attempt++)
	{
		int cdram = (attempt == 0) == (cdram_first != 0);

		if (block_allocate(&movie_memory, cdram ? SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW :
			SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, (unsigned int)bytes, 1, "movie frames"))
		{
			movie_memory_cdram = cdram;
			if (cdram)
				memory_bytes[_memory_other] += movie_memory.size;
			if (kind)
				*kind = cdram ? "CDRAM" : "user RAM, uncached (USER_RW_UNCACHE)";
			return movie_memory.base;
		}
		memset(&movie_memory, 0, sizeof(movie_memory));
	}
	return NULL;
}

/* ---------- render geometry apart from the tag cache (the game's Halo 2 mode,
port/linux/game/halo2/h2_level.c): a made level's models' and structure
BSP's vertices and strips, which nothing in its tags but their pointers
names, read into blocks of their own the GPU reads where they are (the
renderer's static memory, d3d8_gxm.c memory_is_static) - user RAM, uncached
as the rings, first: CDRAM is the textures'; CDRAM when user RAM has no
room. Two at most (the level's models, its BSP's) */
enum { GEOMETRY_BLOCKS = 4 };
static struct block geometry_blocks[GEOMETRY_BLOCKS];
static int geometry_cdram[GEOMETRY_BLOCKS];

unsigned char *halo_world_geometry_acquire(unsigned long bytes)
{
	int slot, attempt;

	if (!bytes)
		return NULL;
	for (slot = 0; slot < GEOMETRY_BLOCKS && geometry_blocks[slot].base; slot++)
		;
	if (slot == GEOMETRY_BLOCKS)
		return NULL;
	for (attempt = 0; attempt < 2; attempt++)
	{
		int cdram = attempt == 1;

		if (block_allocate(&geometry_blocks[slot], cdram ? SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW :
			SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, (unsigned int)bytes, 1, "level geometry"))
		{
			geometry_cdram[slot] = cdram;
			if (cdram)
				memory_bytes[_memory_other] += geometry_blocks[slot].size;
			log_line("gxm: %lu KB of a level's geometry apart from its tag cache, in %s at %p", bytes / 1024,
				cdram ? "CDRAM" : "user RAM (uncached)", geometry_blocks[slot].base);
			return geometry_blocks[slot].base;
		}
		memset(&geometry_blocks[slot], 0, sizeof(geometry_blocks[slot]));
	}
	return NULL;
}

/* (the GPU done with it first: the frames already handed over) */
void halo_world_geometry_release(void *address)
{
	int slot;

	if (!address)
		return;
	for (slot = 0; slot < GEOMETRY_BLOCKS && geometry_blocks[slot].base != address; slot++)
		;
	if (slot == GEOMETRY_BLOCKS)
		return;
	vgxm_wait_gpu_idle();
	if (geometry_cdram[slot])
		memory_bytes[_memory_other] -= geometry_blocks[slot].size;
	memory_os_free(&geometry_blocks[slot]);
	memset(&geometry_blocks[slot], 0, sizeof(geometry_blocks[slot]));
	geometry_cdram[slot] = 0;
}

int halo_world_geometry_holds(const void *address, unsigned long size)
{
	uintptr_t at = (uintptr_t)address;
	int slot;

	for (slot = 0; slot < GEOMETRY_BLOCKS; slot++)
	{
		uintptr_t base = (uintptr_t)geometry_blocks[slot].base;

		if (base && at >= base && at + size <= base + geometry_blocks[slot].size)
			return 1;
	}
	return 0;
}

void vgxm_movie_present(const void *pixels, unsigned long width, unsigned long height, unsigned long pitch,
	const float rect[4])
{
	if (!pixels || !width || !height)
		return;
	movie_frame.pixels = pixels;
	movie_frame.width = (unsigned int)width;
	movie_frame.height = (unsigned int)height;
	movie_frame.pitch = (unsigned int)pitch;
	memcpy(movie_frame.rect, rect, sizeof(movie_frame.rect));
	movie_frame.pending = 1;
}

/* (the present, in the display scene) the movie frame given for it */
static void movie_draw(void)
{
	SceGxmTexture texture;
	float left = gxm.picture_left, top = gxm.picture_top, width = gxm.picture_width, height = gxm.picture_height;
	int result;

	if (!movie_frame.pending)
		return;
	movie_frame.pending = 0;
	result = sceGxmTextureInitLinearStrided(&texture, movie_frame.pixels, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB,
		movie_frame.width, movie_frame.height, movie_frame.pitch);
	if (result < 0)
	{
		static unsigned int logged;

		if (logged++ < 4)
			log_line("gxm: the movie frame %ux%u (rows %u bytes apart) at %p is no texture: 0x%08x", movie_frame.width,
				movie_frame.height, movie_frame.pitch, movie_frame.pixels, (unsigned)result);
		return;
	}
	sceGxmTextureSetMinFilter(&texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
	sceGxmTextureSetMagFilter(&texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
	if (width <= 0.0f || height <= 0.0f)
	{
		left = top = 0.0f;
		width = DISPLAY_WIDTH;
		height = DISPLAY_HEIGHT;
	}
	blit_texture(&texture, left + movie_frame.rect[0] * width, top + movie_frame.rect[1] * height,
		(movie_frame.rect[2] - movie_frame.rect[0]) * width, (movie_frame.rect[3] - movie_frame.rect[1]) * height);
	if (movie_frame.drawn++ == 0)
		log_line("gxm: the movie drawn at the present: %ux%u from %p (%s), over the display's %.0f,%.0f %.0fx%.0f",
			movie_frame.width, movie_frame.height, movie_frame.pixels, movie_memory_cdram ? "CDRAM" : "uncached user RAM",
			left + movie_frame.rect[0] * width, top + movie_frame.rect[1] * height,
			(movie_frame.rect[2] - movie_frame.rect[0]) * width, (movie_frame.rect[3] - movie_frame.rect[1]) * height);
}

/* ---------- the game's overlay (Online Games, the Delta Guide: the game's
port/linux/src/ui_overlay.c, its console_overlay_draw in
platform/vita_ui_overlay.c)

The overlay gathers its shapes and text on the game's thread and hands
them over at the Direct3D device's present: its triangles (in the
display's pixels), the glyphs' atlas and the button icons, the picture and
the plasma's noise. Their textures are made here once, in user RAM mapped
uncached for the GPU (the atlas's changed rows and a new picture copied in
as they come), and the triangles are kept for the next present, which
draws them over the picture with programs of its own: ui_overlay.c's
fragment shader in Cg (rounded rectangles and outlines by their distance,
the atlas's coverage, the icons, the picture and the plasma; no cellwall,
no medals). Each frame's triangles go to the worker's ring. */

struct ui_texture
{
	struct block memory;
	SceGxmTexture texture;
	unsigned long width, height, stride;
	int serial, made;
};

static struct
{
	SceUID lock;
	int failed;
	unsigned long vertex_shader, fragment_shader;
	SceGxmVertexProgram *vertex_program;
	/* the next present's triangles (count of them vertices), and the
	fragment program's parameters (the plasma's shift and threads' colour,
	the cutouts, the icons' count) */
	unsigned char *vertices;
	unsigned long capacity, count, vertex_bytes;
	int pending;
	float parameters[7][4];
	unsigned short *indices;
	unsigned long index_count;
	struct block index_memory;
	struct ui_texture atlas, icons, picture, plasma;
	unsigned long frames, largest;
} ui;

static const char ui_vertex_source[] =
	"void main(float2 position, float2 texcoord, float4 shape, float2 edge, float4 color,\n"
	"	out float4 out_position : POSITION, out float2 out_texcoord : TEXCOORD0, out float4 out_shape : TEXCOORD1,\n"
	"	out float2 out_edge : TEXCOORD2, out float4 out_color : COLOR0)\n"
	"{\n"
	"	out_position = float4(position.x * (2.0 / 960.0) - 1.0, 1.0 - position.y * (2.0 / 544.0), 0.5, 1.0);\n"
	"	out_texcoord = texcoord;\n"
	"	out_shape = shape;\n"
	"	out_edge = edge;\n"
	"	out_color = color;\n"
	"}\n";

/* (ui_overlay.c's fragment_source, but the cellwall and the medals:
parameters[0] the plasma's shift, [1] its threads' colour, [2..5] the
cutouts, [6].x the icons' count) */
static const char ui_fragment_source[] =
	"float4 main(float2 texcoord : TEXCOORD0, float4 shape : TEXCOORD1, float2 edge : TEXCOORD2,\n"
	"	float4 color : COLOR0, float4 place : WPOS,\n"
	"	uniform sampler2D tex0, uniform sampler2D tex1, uniform sampler2D tex2, uniform sampler2D tex3,\n"
	"	uniform float4 parameters[7] : BUFFER[0]) : COLOR\n"
	"{\n"
	"	float alpha;\n"
	"	for (int i = 0; i < 4; i++)\n"
	"	{\n"
	"		float4 cut = parameters[2 + i];\n"
	"		if (place.x >= cut.x && place.y >= cut.y && place.x < cut.z && place.y < cut.w)\n"
	"			discard;\n"
	"	}\n"
	"	if (edge.x < -3.5)\n"
	"	{\n"
	"		float2 q = abs(shape.xy) - shape.zw + float2(edge.y, edge.y);\n"
	"		float d = length(max(q, float2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - edge.y;\n"
	"		float4 t0 = tex2D(tex3, texcoord);\n"
	"		float4 t1 = tex2D(tex3, texcoord * parameters[0].z + parameters[0].xy);\n"
	"		float a0 = t0.a * dot(t0.rgb, float3(0.3333, 0.3333, 0.3333));\n"
	"		float a1 = t1.a * dot(t1.rgb, float3(0.3333, 0.3333, 0.3333));\n"
	"		float thread = pow(saturate(1.0 - abs(a0 - a1) * 3.0), 8.0);\n"
	"		float3 c = color.rgb * (0.8 + 0.6 * a0 * a1) + parameters[1].rgb * thread * 0.18;\n"
	"		return float4(c, color.a * saturate(0.5 - d) * (0.92 + 0.08 * thread));\n"
	"	}\n"
	"	if (edge.x < -2.5)\n"
	"		return tex2D(tex2, texcoord) * color;\n"
	"	if (edge.x < -1.5)\n"
	"	{\n"
	"		float4 texel = tex2D(tex1, float2(texcoord.x, (texcoord.y + shape.x) / parameters[6].x));\n"
	"		return float4(texel.rgb / max(texel.a, 0.001), texel.a) * color;\n"
	"	}\n"
	"	if (texcoord.x >= 0.0)\n"
	"		alpha = tex2D(tex0, texcoord).r;\n"
	"	else\n"
	"	{\n"
	"		float2 q = abs(shape.xy) - shape.zw + float2(edge.x, edge.x);\n"
	"		float d = length(max(q, float2(0.0, 0.0))) + min(max(q.x, q.y), 0.0) - edge.x;\n"
	"		alpha = saturate(0.5 - d);\n"
	"		if (edge.y > 0.0)\n"
	"			alpha *= saturate(d + edge.y + 0.5);\n"
	"	}\n"
	"	return float4(color.rgb, color.a * alpha);\n"
	"}\n";

/* a texture of width x height texels of bytes bytes each (rows padded to 8
texels), made the first time or when it grows */
static int ui_texture_make(struct ui_texture *texture, unsigned long width, unsigned long height, int bytes,
	SceGxmTextureFormat format, int repeat, const char *name)
{
	unsigned long stride = ((width + 7) & ~7ul) * (unsigned long)bytes;

	if (texture->made && texture->width == width && texture->height == height)
		return 1;
	if (texture->made && texture->memory.size >= stride * height)
	{
		/* (the same memory, its texels from now on another size) */
	}
	else
	{
		if (texture->made)
		{
			vgxm_wait_gpu_idle();
			memory_os_free(&texture->memory);
			memset(&texture->memory, 0, sizeof(texture->memory));
			texture->made = 0;
		}
		if (!block_allocate(&texture->memory, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, (unsigned int)(stride * height),
			1, name))
			return 0;
		memset(texture->memory.base, 0, texture->memory.size);
	}
	if (sceGxmTextureInitLinearStrided(&texture->texture, texture->memory.base, format, (unsigned int)width,
		(unsigned int)height, (unsigned int)stride) < 0)
		return 0;
	sceGxmTextureSetMinFilter(&texture->texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
	sceGxmTextureSetMagFilter(&texture->texture, SCE_GXM_TEXTURE_FILTER_LINEAR);
	sceGxmTextureSetUAddrMode(&texture->texture, repeat ? SCE_GXM_TEXTURE_ADDR_REPEAT : SCE_GXM_TEXTURE_ADDR_CLAMP);
	sceGxmTextureSetVAddrMode(&texture->texture, repeat ? SCE_GXM_TEXTURE_ADDR_REPEAT : SCE_GXM_TEXTURE_ADDR_CLAMP);
	texture->width = width;
	texture->height = height;
	texture->stride = stride;
	texture->made = 1;
	return 1;
}

/* rows of a texture's texels copied in (from rows pitch bytes apart) */
static void ui_texture_rows(struct ui_texture *texture, const unsigned char *pixels, unsigned long pitch,
	unsigned long top, unsigned long bottom, int bytes)
{
	unsigned long row;

	for (row = top; row < bottom && row < texture->height; row++)
		memcpy((unsigned char *)texture->memory.base + row * texture->stride, pixels + row * pitch,
			texture->width * (unsigned long)bytes);
}

int vgxm_ui_overlay_submit(const struct vgxm_ui_overlay *frame)
{
	unsigned long bytes = (unsigned long)frame->count * (unsigned long)frame->vertex_bytes;
	int index;

	if (ui.failed || frame->count <= 0 || frame->vertex_bytes <= 0)
		return 0;
	if (!ui.lock)
	{
		ui.lock = sceKernelCreateMutex("ui overlay", 0, 0, NULL);
		if (ui.lock < 0)
		{
			ui.lock = 0;
			ui.failed = 1;
			return 0;
		}
	}
	sceKernelLockMutex(ui.lock, 1, NULL);
	/* the textures: the atlas's changed rows, the icons once, a new
	picture and noise (the GPU may still be reading the frame before:
	the atlas's rows that change are ones it has not drawn from since it
	started over, and a picture changes seldom) */
	if (frame->atlas && ui_texture_make(&ui.atlas, frame->atlas_size, frame->atlas_size, 1,
		SCE_GXM_TEXTURE_FORMAT_U8_RRRR, 0, "overlay atlas"))
	{
		if (!ui.atlas.serial)
		{
			ui_texture_rows(&ui.atlas, frame->atlas, frame->atlas_size, 0, frame->atlas_size, 1);
			ui.atlas.serial = 1;
		}
		else if (frame->dirty_top < frame->dirty_bottom)
			ui_texture_rows(&ui.atlas, frame->atlas, frame->atlas_size, frame->dirty_top, frame->dirty_bottom, 1);
	}
	if (frame->icons && !ui.icons.serial && ui_texture_make(&ui.icons, frame->icon_size,
		frame->icon_size * frame->icon_count, 4, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, 0, "overlay icons"))
	{
		ui_texture_rows(&ui.icons, frame->icons, frame->icon_size * 4, 0, frame->icon_size * frame->icon_count, 4);
		ui.icons.serial = 1;
	}
	if (frame->picture && frame->picture_serial != ui.picture.serial && frame->picture_width &&
		frame->picture_height && ui_texture_make(&ui.picture, frame->picture_width, frame->picture_height, 4,
		SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, 0, "overlay picture"))
	{
		ui_texture_rows(&ui.picture, frame->picture, frame->picture_width * 4, 0, frame->picture_height, 4);
		ui.picture.serial = frame->picture_serial;
	}
	if (frame->plasma && frame->plasma_serial != ui.plasma.serial && frame->plasma_width && frame->plasma_height &&
		ui_texture_make(&ui.plasma, frame->plasma_width, frame->plasma_height, 4, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR,
		1, "overlay plasma"))
	{
		ui_texture_rows(&ui.plasma, frame->plasma, frame->plasma_width * 4, 0, frame->plasma_height, 4);
		ui.plasma.serial = frame->plasma_serial;
	}
	/* the triangles, for the next present */
	if (bytes > ui.capacity)
	{
		unsigned char *grown = realloc(ui.vertices, bytes);

		if (!grown)
		{
			sceKernelUnlockMutex(ui.lock, 1);
			return 0;
		}
		ui.vertices = grown;
		ui.capacity = bytes;
	}
	memcpy(ui.vertices, frame->vertices, bytes);
	ui.count = (unsigned long)frame->count;
	ui.vertex_bytes = (unsigned long)frame->vertex_bytes;
	ui.parameters[0][0] = frame->plasma_shift[0];
	ui.parameters[0][1] = frame->plasma_shift[1];
	ui.parameters[0][2] = frame->plasma_shift[2];
	ui.parameters[0][3] = 0.0f;
	ui.parameters[1][0] = frame->plasma_shift[4];
	ui.parameters[1][1] = frame->plasma_shift[5];
	ui.parameters[1][2] = frame->plasma_shift[6];
	ui.parameters[1][3] = frame->plasma_shift[7];
	for (index = 0; index < 4; index++)
		memcpy(ui.parameters[2 + index], frame->cutouts[index], sizeof(ui.parameters[0]));
	ui.parameters[6][0] = (float)(frame->icon_count > 0 ? frame->icon_count : 1);
	ui.parameters[6][1] = ui.parameters[6][2] = ui.parameters[6][3] = 0.0f;
	ui.pending = 1;
	sceKernelUnlockMutex(ui.lock, 1);
	return 1;
}

void vgxm_picture_place(float place[4])
{
	place[0] = gxm.picture_left;
	place[1] = gxm.picture_top;
	place[2] = gxm.picture_width;
	place[3] = gxm.picture_height;
}

static int ui_programs(void)
{
	static const struct { const char *name; unsigned int offset; SceGxmAttributeFormat format; int components; } inputs[5] = {
		{ "position", 0, SCE_GXM_ATTRIBUTE_FORMAT_F32, 2 },
		{ "texcoord", 8, SCE_GXM_ATTRIBUTE_FORMAT_F32, 2 },
		{ "shape", 16, SCE_GXM_ATTRIBUTE_FORMAT_F32, 4 },
		{ "edge", 32, SCE_GXM_ATTRIBUTE_FORMAT_F32, 2 },
		{ "color", 40, SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4 },
	};
	SceGxmVertexAttribute attributes[5];
	SceGxmVertexStream stream;
	const struct shader *shader;
	int index;

	if (ui.vertex_program)
		return 1;
	if (ui.failed)
		return 0;
	ui.failed = 1;
	ui.vertex_shader = vgxm_shader_get(ui_vertex_source, 0);
	ui.fragment_shader = vgxm_shader_get(ui_fragment_source, 1);
	if (!ui.vertex_shader || !ui.fragment_shader || ui.vertex_bytes != 44)
	{
		log_line("gxm: the game's overlay has no programs (vertex %lu, fragment %lu, %lu-byte vertices): not drawn",
			ui.vertex_shader, ui.fragment_shader, ui.vertex_bytes);
		return 0;
	}
	shader = &gxm.shaders[ui.vertex_shader - 1];
	for (index = 0; index < 5; index++)
	{
		const SceGxmProgramParameter *parameter = sceGxmProgramFindParameterByName(shader->program, inputs[index].name);

		if (!parameter)
		{
			log_line("gxm: the game's overlay's vertex program has no %s", inputs[index].name);
			return 0;
		}
		attributes[index].streamIndex = 0;
		attributes[index].offset = (uint16_t)inputs[index].offset;
		attributes[index].format = inputs[index].format;
		attributes[index].componentCount = (uint8_t)inputs[index].components;
		attributes[index].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(parameter);
	}
	stream.stride = (uint16_t)ui.vertex_bytes;
	stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
	if (sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, attributes, 5, &stream, 1,
		&ui.vertex_program) < 0)
	{
		ui.vertex_program = NULL;
		return 0;
	}
	ui.failed = 0;
	log_line("gxm: the game's overlay's programs made");
	return 1;
}

static void ui_overlay_draw(void)
{
	SceGxmFragmentProgram *fragment_program;
	SceGxmBlendInfo blend;
	const struct shader *fragment;
	void *vertices;
	float *parameters;
	unsigned long count, bytes, index;

	if (!ui.lock)
		return;
	sceKernelLockMutex(ui.lock, 1, NULL);
	if (!ui.pending || !ui.count || !ui_programs())
	{
		ui.pending = 0;
		sceKernelUnlockMutex(ui.lock, 1);
		return;
	}
	ui.pending = 0;
	count = ui.count > 65535 ? 65535 : ui.count;
	bytes = count * ui.vertex_bytes;
	vertices = vgxm_worker_alloc(bytes, 16);
	parameters = vgxm_worker_alloc(sizeof(ui.parameters), 16);
	if (vertices)
		memcpy(vertices, ui.vertices, bytes);
	if (parameters)
		memcpy(parameters, ui.parameters, sizeof(ui.parameters));
	sceKernelUnlockMutex(ui.lock, 1);
	if (!vertices || !parameters)
		return;
	/* (0, 1, 2 ... in a block of their own, as long as the longest frame) */
	if (count > ui.index_count)
	{
		unsigned long wanted = (count + 4095) & ~4095ul;

		if (wanted > 65536)
			wanted = 65536;
		if (ui.index_memory.base)
		{
			vgxm_wait_gpu_idle();
			memory_os_free(&ui.index_memory);
			memset(&ui.index_memory, 0, sizeof(ui.index_memory));
		}
		if (!block_allocate(&ui.index_memory, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
			(unsigned int)(wanted * sizeof(unsigned short)), 1, "overlay indices"))
		{
			ui.index_count = 0;
			return;
		}
		ui.indices = ui.index_memory.base;
		for (index = 0; index < wanted; index++)
			ui.indices[index] = (unsigned short)index;
		ui.index_count = wanted;
	}
	memset(&blend, 0, sizeof(blend));
	blend.colorMask = SCE_GXM_COLOR_MASK_ALL;
	blend.colorFunc = blend.alphaFunc = SCE_GXM_BLEND_FUNC_ADD;
	blend.colorSrc = SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
	blend.colorDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	blend.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE;
	blend.alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	fragment_program = fragment_program_get(ui.fragment_shader, ui.vertex_shader, &blend);
	if (!fragment_program)
		return;
	fragment = &gxm.shaders[ui.fragment_shader - 1];
	shadow.valid = 0;
	sceGxmSetVertexProgram(gxm.context, ui.vertex_program);
	sceGxmSetFragmentProgram(gxm.context, fragment_program);
	sceGxmSetVertexStream(gxm.context, 0, vertices);
	if (ui.atlas.made && fragment->sampler_index[0] >= 0)
		sceGxmSetFragmentTexture(gxm.context, (unsigned int)fragment->sampler_index[0], &ui.atlas.texture);
	if (ui.icons.made && fragment->sampler_index[1] >= 0)
		sceGxmSetFragmentTexture(gxm.context, (unsigned int)fragment->sampler_index[1], &ui.icons.texture);
	if (fragment->sampler_index[2] >= 0)
		sceGxmSetFragmentTexture(gxm.context, (unsigned int)fragment->sampler_index[2],
			ui.picture.made ? &ui.picture.texture : &ui.atlas.texture);
	if (fragment->sampler_index[3] >= 0)
		sceGxmSetFragmentTexture(gxm.context, (unsigned int)fragment->sampler_index[3],
			ui.plasma.made ? &ui.plasma.texture : &ui.atlas.texture);
	sceGxmSetFragmentUniformBuffer(gxm.context, 0, parameters);
	sceGxmSetFrontDepthFunc(gxm.context, SCE_GXM_DEPTH_FUNC_ALWAYS);
	sceGxmSetFrontDepthWriteEnable(gxm.context, SCE_GXM_DEPTH_WRITE_DISABLED);
	sceGxmSetFrontStencilFunc(gxm.context, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP,
		SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, 0, 0);
	sceGxmSetCullMode(gxm.context, SCE_GXM_CULL_NONE);
	sceGxmSetFrontDepthBias(gxm.context, 0, 0);
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	sceGxmSetViewport(gxm.context, DISPLAY_WIDTH * 0.5f, DISPLAY_WIDTH * 0.5f, DISPLAY_HEIGHT * 0.5f,
		-DISPLAY_HEIGHT * 0.5f, 0.0f, 1.0f);
	sceGxmSetRegionClip(gxm.context, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
	sceGxmDraw(gxm.context, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, ui.indices, (unsigned int)count);
	gxm.scene_draws++;
	if (count > ui.largest)
		ui.largest = count;
	if (ui.frames++ == 0)
		log_line("gxm: the game's overlay drawn (%lu vertices; atlas %lux%lu, icons %lux%lu: %lu KB of user RAM)",
			count, ui.atlas.width, ui.atlas.height, ui.icons.width, ui.icons.height,
			(unsigned long)(ui.atlas.memory.size + ui.icons.memory.size + ui.picture.memory.size +
			ui.plasma.memory.size + ui.index_memory.size) / 1024);
}

/* ---------- the overlay (Xita's panel: fps, game and render ms, cores) */

struct overlay_vertex
{
	float x, y;
	unsigned char color[4];
};

static unsigned int overlay_rect(struct overlay_vertex *vertices, unsigned int count, float x, float y, float width,
	float height, uint32_t abgr)
{
	struct overlay_vertex *v = vertices + count * 6;
	float x0 = 2.0f * x / DISPLAY_WIDTH - 1.0f, x1 = 2.0f * (x + width) / DISPLAY_WIDTH - 1.0f;
	float y0 = 1.0f - 2.0f * y / DISPLAY_HEIGHT, y1 = 1.0f - 2.0f * (y + height) / DISPLAY_HEIGHT;
	int index;

	v[0].x = x0; v[0].y = y0;
	v[1].x = x1; v[1].y = y0;
	v[2].x = x0; v[2].y = y1;
	v[3].x = x1; v[3].y = y0;
	v[4].x = x1; v[4].y = y1;
	v[5].x = x0; v[5].y = y1;
	for (index = 0; index < 6; index++)
		memcpy(v[index].color, &abgr, 4);
	return count + 1;
}

/* UTF-8 text in the 8x8 font at scale (a translated text's accented
letters with their marks in the rows above the cell: overlay_font.h
overlay_glyph): a rectangle per run of lit pixels, a run the row below
repeats made one taller rectangle (the panel's text fits in the overlay's
8192 rectangles, the 16-bit indices' limit) */
static unsigned int overlay_text(struct overlay_vertex *vertices, unsigned int count, unsigned int limit, float x,
	float y, float scale, uint32_t color, const char *text)
{
	const float top = y - OVERLAY_ROWS_ABOVE * scale;

	for (; *text; x += 8.0f * scale)
	{
		unsigned char glyph[OVERLAY_ROWS];
		/* the runs still growing down: column, length, first row */
		unsigned char open_column[8], open_length[8], open_row[8];
		int open_count = 0, row;

		if (!overlay_glyph(&text, glyph))
			continue;
		for (row = 0; row <= OVERLAY_ROWS; row++)
		{
			unsigned char bits = row < OVERLAY_ROWS ? glyph[row] : 0;
			unsigned char run_column[8], run_length[8], run_used[8];
			int run_count = 0, column, index;

			for (column = 0; column < 8; column++)
			{
				int run = 0;

				while (column + run < 8 && (bits & (0x80 >> (column + run))))
					run++;
				if (run)
				{
					run_column[run_count] = (unsigned char)column;
					run_length[run_count] = (unsigned char)run;
					run_used[run_count++] = 0;
				}
				column += run;
			}
			/* (a run this row repeats grows; one it does not is drawn) */
			for (index = 0; index < open_count; )
			{
				int run, kept = 0;

				for (run = 0; run < run_count; run++)
					if (!run_used[run] && run_column[run] == open_column[index] && run_length[run] == open_length[index])
					{
						run_used[run] = 1;
						kept = 1;
						break;
					}
				if (kept)
				{
					index++;
					continue;
				}
				if (count < limit)
					count = overlay_rect(vertices, count, x + open_column[index] * scale, top + open_row[index] * scale,
						scale * open_length[index], scale * (float)(row - open_row[index]), color);
				open_count--;
				open_column[index] = open_column[open_count];
				open_length[index] = open_length[open_count];
				open_row[index] = open_row[open_count];
			}
			for (index = 0; index < run_count; index++)
				if (!run_used[index])
				{
					open_column[open_count] = run_column[index];
					open_length[open_count] = run_length[index];
					open_row[open_count++] = (unsigned char)row;
				}
		}
	}
	return count;
}

void vgxm_overlay_enable(int enabled)
{
	gxm.overlay_enabled = gxm.overlay_programs ? enabled : 0;
}

/* (the overlay's RES line says D while the dynamic resolution runs) */
static volatile int overlay_dynamic;

void vgxm_overlay_dynamic(int dynamic)
{
	overlay_dynamic = dynamic;
}

void vgxm_upscale_filter_set(int filter)
{
	gxm.upscale_filter = filter;
}

const void *vgxm_display_pixels(unsigned long *pitch, unsigned long *width, unsigned long *height)
{
	if (!gxm.ready)
		return NULL;
	/* (the buffer last queued, once the GPU has drawn it) */
	sceGxmFinish(gxm.context);
	*pitch = DISPLAY_STRIDE * 4;
	*width = DISPLAY_WIDTH;
	*height = DISPLAY_HEIGHT;
	return gxm.display_memory[gxm.front_buffer].base;
}

void vgxm_menu_set(const char *text, int selected)
{
	if (!text)
	{
		gxm.menu_visible = 0;
		return;
	}
	{
		int next = !gxm.menu_index;

		strncpy(gxm.menu_text[next], text, sizeof(gxm.menu_text[next]) - 1);
		gxm.menu_text[next][sizeof(gxm.menu_text[next]) - 1] = 0;
		gxm.menu_selected = selected;
		gxm.menu_halo3 = halo_menu_style_halo3();
		gxm.menu_online = halo_menu_style_online();
		__atomic_store_n(&gxm.menu_index, next, __ATOMIC_RELEASE);
		gxm.menu_visible = 1;
	}
}

/* the settings panel's colours (0xAABBGGRR), after the game's own menus:
a dark blue-black panel, their light blue for what is chosen and for the
values, white text */
#define MENU_PANEL 0xF0180E08u
#define MENU_ACCENT 0xFFF09E4Au
#define MENU_RULE 0xFF6E4628u
#define MENU_CHOSEN 0xFF5C3A1Eu
#define MENU_LABEL 0xFFEBE2DCu
#define MENU_VALUE 0xFFFFC88Cu
#define MENU_INFO 0xFFB9A596u
#define MENU_HELP 0xFFE1D2C8u
#define MENU_FOOTER 0xFFD29664u
#define MENU_TAB 0xFFB9A08Cu
#define MENU_WARNING 0xFF40C0FFu

/* the settings panel's tab bar (a first line that starts with a tab): the
tabs' names with '|' between them, the shown one marked by a '*' before its
name, drawn in a row with the shown one on a bar, and the shoulder buttons
that change it at the ends */
static unsigned int menu_tabs(struct overlay_vertex *vertices, unsigned int count, unsigned int limit, float left,
	float y, float width, const char *tabs)
{
	const float scale = 2.0f, character = 8.0f * scale;
	char name[64];
	float x = left + 20.0f;
	/* a character either side of a name, or half of one when the names
	(a translation's, longer) would reach the R; their lengths in
	characters, not UTF-8's bytes */
	float pad = 2.0f, room = width - 40.0f - 4.0f * character, needed = 0.0f;
	const char *at;

	for (at = tabs; *at; )
	{
		size_t length = strcspn(at, "|");
		int shown = *at == '*', characters = 0;
		size_t index;

		for (index = (size_t)shown; index < length; index++)
			characters += ((unsigned char)at[index] & 0xC0) != 0x80;
		needed += (characters + 2.0f) * character + 8.0f;
		at += length + (at[length] == '|');
	}
	if (needed > room)
		pad = 1.0f;
	count = overlay_text(vertices, count, limit, x, y, scale, MENU_ACCENT, "L");
	x += 3.0f * character;
	while (*tabs)
	{
		size_t length = strcspn(tabs, "|");
		int shown = *tabs == '*';
		size_t name_length = length - (size_t)shown;

		if (name_length > sizeof(name) - 1)
			name_length = sizeof(name) - 1;
		memcpy(name, tabs + shown, name_length);
		name[name_length] = 0;
		{
			float characters = (float)lang_utf8_length(name);

			if (shown)
				count = overlay_rect(vertices, count, x, y - 6.0f, (characters + pad) * character, character + 12.0f,
					MENU_ACCENT);
			count = overlay_text(vertices, count, limit, x + pad * character / 2.0f, y, scale,
				shown ? 0xFF000000u : MENU_TAB, name);
			x += (characters + pad) * character + 8.0f;
		}
		tabs += length;
		if (*tabs == '|')
			tabs++;
	}
	count = overlay_text(vertices, count, limit, left + width - 20.0f - character, y, scale, MENU_ACCENT, "R");
	return count;
}

/* the touch zones' diagram (vita_settings.c touch_diagram: a character per
zone, S the chosen row's, s the same while Off, A set, - Off; then a space
and each zone's Xbox button, 'a' + its VITA_XBOX_* index, or 'A' + it for
the action's short name with the Button icons PlayStation): the front screen
and the rear pad as small rectangles at (x, y), each zone on them blue
when it is the row's, grey when set, dark when Off, a set one with its Xbox
button's short name (A, LT, RS...; Jp, Gr, Zm...) */
static unsigned int menu_touch_diagram(struct overlay_vertex *vertices, unsigned int count, unsigned int limit,
	float x, float y, const char *zones)
{
	const float scale = 144.0f / VITA_TOUCH_WIDTH;
	const float box_width = 144.0f, box_height = VITA_TOUCH_HEIGHT * scale;
	static const char *const short_names[VITA_XBOX_COUNT] = { VITA_XBOX_SHORT_NAMES };
	static const char *const action_short_names[VITA_XBOX_COUNT] = { VITA_XBOX_ACTION_SHORT_NAMES };
	const char *buttons = strlen(zones) > VITA_ZONE_COUNT ? zones + VITA_ZONE_COUNT + 1 : "";
	int panel, zone;

	for (panel = 0; panel < 2; panel++)
	{
		float top = y + panel * (box_height + 28.0f) + 16.0f;

		count = overlay_text(vertices, count, limit, x, top - 15.0f, 1.5f, 0xFFA0A0A0u,
			panel == VITA_TOUCH_FRONT ? T("Front") : T("Rear"));
		count = overlay_rect(vertices, count, x, top, box_width, box_height, 0xFF707070u);
		count = overlay_rect(vertices, count, x + 1.0f, top + 1.0f, box_width - 2.0f, box_height - 2.0f, 0xFF202020u);
		for (zone = 0; zone < VITA_ZONE_COUNT && zones[zone]; zone++)
		{
			const struct vita_touch_zone *rectangle = &vita_touch_zones[zone];
			char mark = zones[zone];
			uint32_t color = mark == 'S' ? MENU_ACCENT : mark == 's' ? 0xFF805A30u : mark == 'A' ? 0xFF909090u :
				0xFF404040u;

			if (rectangle->panel != panel)
				continue;
			/* (the row's zone has a border, also while Off) */
			if (mark == 'S' || mark == 's')
				count = overlay_rect(vertices, count, x + rectangle->left * scale - 2.0f,
					top + rectangle->top * scale - 2.0f, (rectangle->right - rectangle->left) * scale + 4.0f,
					(rectangle->bottom - rectangle->top) * scale + 4.0f, 0xFFFFFFFFu);
			count = overlay_rect(vertices, count, x + rectangle->left * scale + 1.0f, top + rectangle->top * scale + 1.0f,
				(rectangle->right - rectangle->left) * scale - 2.0f, (rectangle->bottom - rectangle->top) * scale - 2.0f,
				color);
			/* (the Xbox button it presses, in its middle) */
			if ((mark == 'S' || mark == 'A') && zone < (int)strlen(buttons) && ((buttons[zone] > 'a' &&
				buttons[zone] < 'a' + VITA_XBOX_COUNT) || (buttons[zone] > 'A' && buttons[zone] < 'A' + VITA_XBOX_COUNT)))
			{
				const char *name = buttons[zone] >= 'a' ? short_names[buttons[zone] - 'a'] :
					action_short_names[buttons[zone] - 'A'];

				count = overlay_text(vertices, count, limit,
					x + (rectangle->left + rectangle->right) * scale / 2.0f - 4.0f * (float)strlen(name),
					top + (rectangle->top + rectangle->bottom) * scale / 2.0f - 4.0f, 1.0f, 0xFF000000u, name);
			}
		}
	}
	return count;
}

/* a row of the settings panel: its label, and after a '\x02' its value,
which starts at `value_x` (the values of a page make a column); a '\x07'
in the value greys out the rest of it (the choices a build does not offer:
vita_settings.c choice_disabled) */
static unsigned int menu_row(struct overlay_vertex *vertices, unsigned int count, unsigned int limit, float x,
	float value_x, float y, uint32_t label_color, uint32_t value_color, const char *line)
{
	const char *value = strchr(line, '\x02');
	char label[64];
	size_t length = value ? (size_t)(value - line) : strlen(line);

	if (length > sizeof(label) - 1)
		length = sizeof(label) - 1;
	memcpy(label, line, length);
	label[length] = 0;
	count = overlay_text(vertices, count, limit, x, y, 2.0f, label_color, label);
	if (value)
	{
		const char *greyed = strchr(value + 1, '\x07');
		char shown[96];
		size_t index, characters = 0;

		length = greyed ? (size_t)(greyed - value - 1) : strlen(value + 1);
		if (length > sizeof(shown) - 1)
			length = sizeof(shown) - 1;
		memcpy(shown, value + 1, length);
		shown[length] = 0;
		count = overlay_text(vertices, count, limit, value_x, y, 2.0f, value_color, shown);
		/* (its characters, not UTF-8's bytes, 16 pixels each) */
		for (index = 0; index < length; index++)
			characters += ((unsigned char)shown[index] & 0xC0) != 0x80;
		if (greyed)
			count = overlay_text(vertices, count, limit, value_x + 16.0f * (float)characters, y, 2.0f, MENU_INFO,
				greyed + 1);
	}
	return count;
}

/* ---------- the settings panel in the Halo 3 style (Menu style Halo 3:
docs/superpowers/specs/2026-10-18-halo3-menus-design.md, after Halo 3's and
Halo Online's settings screens): a black title strip, a navy band with the
tabs and the rows, an orange bar on the chosen row and its value as
"< value >", a side panel with the chosen row's name, its value large and
its help, and a strip of the panel's buttons with their PlayStation
symbols. Its rectangles go with the overlay's; its text, in the fonts of
vita_overlay_font.c (app0:menus/halo3/overlay_*.bin), is drawn over them in
a pass of its own (h3_draw). Without the fonts: the panel as before */

#define H3_ATLAS_WIDTH 512
#define H3_ATLAS_HEIGHT 512
#define H3_GLYPHS 4096

/* (0xAABBGGRR, the design's colours) */
#define H3_DIM 0x60000000u
#define H3_STRIP 0xE00A0502u
#define H3_RULE 0x8CCDB4A0u
#define H3_BAND_TOP 0xED46291Bu
#define H3_BAND_MIDDLE 0xE0452718u
#define H3_BAND_BOTTOM 0xE6251006u
#define H3_BAR 0x8C2878C8u
#define H3_BAR_FADED 0x1F2878C8u
#define H3_TAB_LINE 0xF23C8CDCu
#define H3_TITLE 0xFFF4F4F4u
#define H3_LABEL 0xFFA8A8A8u
#define H3_LABEL_CHOSEN 0xFFEBEBEBu
#define H3_VALUE 0xFF9A8777u
#define H3_VALUE_CHOSEN 0xFFE0D1C2u
#define H3_ARROW 0xFF68A8E7u
#define H3_TAB 0xFF8A7C6Fu
#define H3_HEADING 0xFFCCB49Fu
#define H3_TAB_SHOWN 0xFFF2F2F2u
#define H3_HELP 0xFFD3CBC3u
#define H3_BUTTON_TEXT 0xFFECECECu
#define H3_KEY 0xFF4A423Au
#define H3_DISC 0xFF3A332Du

/* the layout, on the 960x544 display */
#define H3_LEFT 82.0f
#define H3_RIGHT (DISPLAY_WIDTH - 82.0f)
#define H3_ROWS_RIGHT 610.0f
#define H3_SIDE_LEFT 648.0f
#define H3_STRIP_TOP 34.0f
#define H3_STRIP_HEIGHT 58.0f
#define H3_BAND_END 480.0f
#define H3_FOOT_TOP 488.0f
#define H3_FOOT_HEIGHT 40.0f

struct text_vertex
{
	float x, y, u, v;
	unsigned char color[4];
};

static struct
{
	int state; /* 0 not read yet, 1 ready, -1 not there */
	struct overlay_atlas atlas;
	struct overlay_face title, item, small;
	struct block memory;
	SceGxmTexture texture;
	/* the frame's characters, 6 vertices each */
	struct text_vertex *built;
	unsigned int count;
	uint32_t color;
} h3;

static int h3_face_read(struct overlay_face *face, const char *name)
{
	char path[128];
	SceIoStat stat;
	SceUID file;
	unsigned char *data;
	int result = -1;

	snprintf(path, sizeof(path), "app0:menus/halo3/%s", name);
	if (sceIoGetstat(path, &stat) < 0 || stat.st_size <= 0 || stat.st_size > 1024 * 1024)
		return -1;
	data = malloc((size_t)stat.st_size);
	file = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (data && file >= 0 && sceIoRead(file, data, (SceSize)stat.st_size) == (int)stat.st_size)
		result = overlay_face_read(face, &h3.atlas, data, (unsigned long)stat.st_size);
	if (file >= 0)
		sceIoClose(file);
	free(data);
	return result;
}

/* the fonts read and their atlas a texture, the first time the panel shows
in this style (1), or not there (0: once, the panel as before) */
static int h3_ready(void)
{
	unsigned int rows;

	if (h3.state)
		return h3.state > 0;
	h3.state = -1;
	/* (the programs are in the shipped pack: a Vita without SceShaccCg's
	module compiles nothing, and on the owner's, set up again, the panel was
	as before) */
	if (!gxm.text_vertex || !gxm.text_fragment)
	{
		log_line("gxm: the Halo 3 settings text programs did not load (not in shaders.pak, not compiled): the panel as "
			"before");
		return 0;
	}
	if (overlay_atlas_init(&h3.atlas, H3_ATLAS_WIDTH, H3_ATLAS_HEIGHT) < 0)
		return 0;
	if (h3_face_read(&h3.title, "overlay_title.bin") < 0 || h3_face_read(&h3.item, "overlay_item.bin") < 0 ||
		h3_face_read(&h3.small, "overlay_small.bin") < 0 ||
		!(h3.built = malloc(H3_GLYPHS * 6 * sizeof(*h3.built))))
	{
		log_line("gxm: the Halo 3 settings fonts (app0:menus/halo3/overlay_*.bin) not read: the panel as before");
		overlay_atlas_free(&h3.atlas);
		return 0;
	}
	/* (the texture only the rows the characters use; the quads' texture
	coordinates are by the atlas's height, made that) */
	rows = ((unsigned int)h3.atlas.used_height + 7u) & ~7u;
	if (!block_allocate(&h3.memory, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, H3_ATLAS_WIDTH * rows, 1,
		"settings fonts"))
	{
		log_line("gxm: no memory for the Halo 3 settings fonts: the panel as before");
		overlay_atlas_free(&h3.atlas);
		free(h3.built);
		h3.built = NULL;
		return 0;
	}
	memcpy(h3.memory.base, h3.atlas.pixels, H3_ATLAS_WIDTH * rows);
	h3.atlas.height = (int)rows;
	sceGxmTextureInitLinear(&h3.texture, h3.memory.base, SCE_GXM_TEXTURE_FORMAT_U8_RRRR, H3_ATLAS_WIDTH, rows, 0);
	sceGxmTextureSetMinFilter(&h3.texture, SCE_GXM_TEXTURE_FILTER_POINT);
	sceGxmTextureSetMagFilter(&h3.texture, SCE_GXM_TEXTURE_FILTER_POINT);
	log_line("gxm: the Halo 3 settings fonts: %ux%u atlas", H3_ATLAS_WIDTH, rows);
	h3.state = 1;
	return 1;
}

static void h3_quad(void *user, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1)
{
	struct text_vertex *v;
	const float cx0 = 2.0f * x0 / DISPLAY_WIDTH - 1.0f, cx1 = 2.0f * x1 / DISPLAY_WIDTH - 1.0f;
	const float cy0 = 1.0f - 2.0f * y0 / DISPLAY_HEIGHT, cy1 = 1.0f - 2.0f * y1 / DISPLAY_HEIGHT;
	int index;

	(void)user;
	if (h3.count >= H3_GLYPHS)
		return;
	v = h3.built + h3.count++ * 6;
	v[0].x = cx0; v[0].y = cy0; v[0].u = u0; v[0].v = v0;
	v[1].x = cx1; v[1].y = cy0; v[1].u = u1; v[1].v = v0;
	v[2].x = cx0; v[2].y = cy1; v[2].u = u0; v[2].v = v1;
	v[3] = v[1];
	v[4].x = cx1; v[4].y = cy1; v[4].u = u1; v[4].v = v1;
	v[5] = v[2];
	for (index = 0; index < 6; index++)
		memcpy(v[index].color, &h3.color, 4);
}

/* text from the pen at x on the baseline (whole pixels: the atlas is
sampled 1:1); upper: in capitals. Returns its width */
static float h3_text(const struct overlay_face *face, float x, float baseline, uint32_t color, const char *text,
	int upper)
{
	h3.color = color;
	return overlay_face_draw(face, &h3.atlas, (float)(int)x, (float)(int)baseline, text, upper, h3_quad, NULL);
}

/* a capital's height (the baseline of text centred in a box: its top plus
half of the box's height and half of this) */
static float h3_capital(const struct overlay_face *face)
{
	return face->glyphs['H'].origin_y;
}

/* a rectangle with a colour at each corner */
static unsigned int h3_rect(struct overlay_vertex *vertices, unsigned int count, float x, float y, float width,
	float height, uint32_t top_left, uint32_t top_right, uint32_t bottom_left, uint32_t bottom_right)
{
	struct overlay_vertex *v = vertices + count * 6;

	count = overlay_rect(vertices, count, x, y, width, height, top_left);
	memcpy(v[1].color, &top_right, 4);
	memcpy(v[3].color, &top_right, 4);
	memcpy(v[2].color, &bottom_left, 4);
	memcpy(v[5].color, &bottom_left, 4);
	memcpy(v[4].color, &bottom_right, 4);
	return count;
}

/* a 1-pixel rule across the display, fading out at both ends */
static unsigned int h3_rule(struct overlay_vertex *vertices, unsigned int count, float y)
{
	const uint32_t clear = H3_RULE & 0x00FFFFFFu;

	count = h3_rect(vertices, count, 0.0f, y, DISPLAY_WIDTH * 0.2f, 1.0f, clear, H3_RULE, clear, H3_RULE);
	count = overlay_rect(vertices, count, DISPLAY_WIDTH * 0.2f, y, DISPLAY_WIDTH * 0.6f, 1.0f, H3_RULE);
	return h3_rect(vertices, count, DISPLAY_WIDTH * 0.8f, y, DISPLAY_WIDTH * 0.2f, 1.0f, H3_RULE, clear, H3_RULE,
		clear);
}

/* the chosen row's bar: orange, fading to the right */
static unsigned int h3_bar(struct overlay_vertex *vertices, unsigned int count, float x, float y, float width,
	float height)
{
	const float solid = width * 0.85f;

	count = h3_rect(vertices, count, x, y, solid, height, H3_BAR, H3_BAR_FADED, H3_BAR, H3_BAR_FADED);
	return h3_rect(vertices, count, x + solid, y, width - solid, height, H3_BAR_FADED, H3_BAR_FADED & 0x00FFFFFFu,
		H3_BAR_FADED, H3_BAR_FADED & 0x00FFFFFFu);
}

/* a key's name in a small box (L, R, Left/right); returns its width */
static float h3_key(struct overlay_vertex *vertices, unsigned int *count, float x, float baseline, const char *name)
{
	const float cap = h3_capital(&h3.small), width = overlay_face_width(&h3.small, name, 0) + 12.0f;

	*count = overlay_rect(vertices, *count, x, baseline - cap - 5.0f, width, cap + 10.0f, H3_KEY);
	h3_text(&h3.small, x + 6.0f, baseline, H3_BUTTON_TEXT, name, 0);
	return width;
}

/* the PlayStation button a footer's key names (1 cross, 2 circle, 3
triangle, 4 square: the item font's symbols; 0 none), in English or a
translation's words */
static int h3_symbol(const char *key, uint32_t *color)
{
	static const struct { const char *name; int symbol; uint32_t color; } keys[] = {
		{ "Cross", 1, 0xFFFFC29Cu }, { "Cruz", 1, 0xFFFFC29Cu },
		{ "Circle", 2, 0xFF7A7AFFu }, { "C\xc3\xadrculo", 2, 0xFF7A7AFFu }, { "O", 2, 0xFF7A7AFFu },
		{ "Triangle", 3, 0xFFA8E04Fu }, { "Tri\xc3\xa1ngulo", 3, 0xFFA8E04Fu },
		{ "Square", 4, 0xFFE49BFFu }, { "Cuadrado", 4, 0xFFE49BFFu },
	};
	size_t index;

	for (index = 0; index < sizeof(keys) / sizeof(keys[0]); index++)
		if (!strcmp(key, keys[index].name))
		{
			*color = keys[index].color;
			return keys[index].symbol;
		}
	return 0;
}

/* the panel's buttons ("Cross: select   Circle: back", parts two or more
spaces apart) in the strip: each its button's symbol on a dark disc, or its
key in a box, then what it does */
static unsigned int h3_buttons(struct overlay_vertex *vertices, unsigned int count, float x, float top,
	float height, const char *text)
{
	const float baseline = top + (height + h3_capital(&h3.item)) / 2.0f;

	while (*text)
	{
		char part[96];
		size_t length = 0;
		char *colon;

		while (*text == ' ')
			text++;
		while (text[length] && !(text[length] == ' ' && text[length + 1] == ' '))
			length++;
		if (!length)
			break;
		if (length > sizeof(part) - 1)
			length = sizeof(part) - 1;
		memcpy(part, text, length);
		part[length] = 0;
		text += length;
		colon = strstr(part, ": ");
		if (colon)
		{
			uint32_t color = 0;
			int symbol;

			*colon = 0;
			symbol = h3_symbol(part, &color);
			if (symbol)
			{
				char mark[2] = { (char)symbol, 0 };

				h3_text(&h3.item, x, baseline, H3_DISC, "\x05", 0);
				x += h3_text(&h3.item, x, baseline, color, mark, 0);
			}
			else
				x += h3_key(vertices, &count, x, baseline, part) + 8.0f;
		}
		{
			/* (what it does with a capital, as Halo 3's "Select", "Back") */
			char *label = colon ? colon + 2 : part;

			if (label[0] >= 'a' && label[0] <= 'z')
				label[0] = (char)(label[0] - 'a' + 'A');
			x += h3_text(&h3.item, x, baseline, H3_BUTTON_TEXT, label, 0) + 30.0f;
		}
	}
	return count;
}

/* text wrapped at width, its lines line_height apart from the baseline y;
returns the baseline after the last */
static float h3_wrapped(const struct overlay_face *face, float x, float y, float width, float line_height,
	uint32_t color, const char *text)
{
	char line[256];
	size_t length = 0;

	while (text && *text)
	{
		const char *end = text;
		size_t word;

		while (*end == ' ')
			end++;
		while (*end && *end != ' ' && *end != '\n')
			end++;
		word = (size_t)(end - text);
		if (length + word >= sizeof(line))
			break;
		memcpy(line + length, text, word);
		line[length + word] = 0;
		if (length && overlay_face_width(face, line, 0) > width)
		{
			/* (the line so far, then the word without its spaces starts the next) */
			line[length] = 0;
			h3_text(face, x, y, color, line, 0);
			y += line_height;
			while (*text == ' ')
				text++;
			word = (size_t)(end - text);
			memcpy(line, text, word);
			length = word;
			line[length] = 0;
		}
		else
			length += word;
		text = end;
		if (*text == '\n')
		{
			line[length] = 0;
			h3_text(face, x, y, color, line, 0);
			y += line_height;
			length = 0;
			text++;
		}
	}
	if (length)
	{
		line[length] = 0;
		h3_text(face, x, y, color, line, 0);
		y += line_height;
	}
	return y;
}

/* a row's value without the classic panel's marks: the arrows ("< 544p >"),
the spaces around it, the choices this build lacks ('\x07' on) */
static void h3_value(char *out, size_t size, const char *value, int *left, int *right)
{
	const char *end = strchr(value, '\x07');
	size_t length;

	if (!end)
		end = value + strlen(value);
	while (value < end && *value == ' ')
		value++;
	*left = value < end && *value == '<';
	if (*left)
		value++;
	while (end > value && end[-1] == ' ')
		end--;
	*right = end > value && end[-1] == '>';
	if (*right)
		end--;
	while (value < end && *value == ' ')
		value++;
	while (end > value && end[-1] == ' ')
		end--;
	length = (size_t)(end - value);
	if (length > size - 1)
		length = size - 1;
	memcpy(out, value, length);
	out[length] = 0;
}

/* the tab bar: L, the tabs (the shown one bright and underlined in
orange), R */
static unsigned int h3_tabs(struct overlay_vertex *vertices, unsigned int count, float y, const char *tabs)
{
	const struct overlay_face *face = &h3.item;
	const float cap = h3_capital(&h3.item), baseline = y + cap;
	float x = H3_LEFT, needed = 0.0f, gap = 26.0f;
	const char *at;
	char name[64];

	for (at = tabs; *at; )
	{
		size_t length = strcspn(at, "|"), shown = *at == '*';

		if (length - shown < sizeof(name))
		{
			memcpy(name, at + shown, length - shown);
			name[length - shown] = 0;
			needed += overlay_face_width(face, name, 1) + gap;
		}
		at += length + (at[length] == '|');
	}
	/* (a translation's longer names: the smaller font) */
	if (needed > H3_RIGHT - H3_LEFT - 80.0f)
		face = &h3.small;
	x += h3_key(vertices, &count, x, baseline, "L") + 18.0f;
	while (*tabs)
	{
		size_t length = strcspn(tabs, "|"), shown = *tabs == '*', name_length = length - shown;
		float width;

		if (name_length > sizeof(name) - 1)
			name_length = sizeof(name) - 1;
		memcpy(name, tabs + shown, name_length);
		name[name_length] = 0;
		width = h3_text(face, x, baseline, shown ? H3_TAB_SHOWN : H3_TAB, name, 1);
		if (shown)
			count = h3_rect(vertices, count, x, baseline + 6.0f, width, 2.0f, H3_TAB_LINE, H3_TAB_LINE & 0x00FFFFFFu,
				H3_TAB_LINE, H3_TAB_LINE & 0x00FFFFFFu);
		x += width + gap;
		tabs += length;
		if (*tabs == '|')
			tabs++;
	}
	h3_key(vertices, &count, x - gap + 18.0f, baseline, "R");
	return count;
}

/* the panel with a tab bar (menu_build's lines; diagram: the touch zones') */
static unsigned int h3_panel(struct overlay_vertex *vertices, unsigned int count, unsigned int limit,
	const char **lines, int line_count, const char *diagram)
{
	const float row_width = H3_ROWS_RIGHT - H3_LEFT, side_width = H3_RIGHT - H3_SIDE_LEFT;
	const float item_cap = h3_capital(&h3.item), small_cap = h3_capital(&h3.small);
	const char *help = NULL, *footer = NULL;
	char chosen_label[64] = "", chosen_value[96] = "";
	float y, rows_top = 0.0f, row_height, units = 0.0f;
	int index, headings = 0, headings_dropped = 0, headings_seen = 0;

	count = overlay_rect(vertices, count, 0.0f, 0.0f, DISPLAY_WIDTH, DISPLAY_HEIGHT, H3_DIM);
	count = overlay_rect(vertices, count, 0.0f, H3_STRIP_TOP, DISPLAY_WIDTH, H3_STRIP_HEIGHT, H3_STRIP);
	h3_text(&h3.title, H3_LEFT, H3_STRIP_TOP + (H3_STRIP_HEIGHT + h3_capital(&h3.title)) / 2.0f, H3_TITLE,
		T("Settings"), 1);
	y = H3_STRIP_TOP + H3_STRIP_HEIGHT;
	count = h3_rect(vertices, count, 0.0f, y, DISPLAY_WIDTH, 78.0f, H3_BAND_TOP, H3_BAND_TOP, H3_BAND_MIDDLE,
		H3_BAND_MIDDLE);
	count = h3_rect(vertices, count, 0.0f, y + 78.0f, DISPLAY_WIDTH, H3_BAND_END - y - 78.0f, H3_BAND_MIDDLE,
		H3_BAND_MIDDLE, H3_BAND_BOTTOM, H3_BAND_BOTTOM);
	count = h3_rule(vertices, count, y);
	count = h3_rule(vertices, count, H3_BAND_END);
	count = h3_tabs(vertices, count, y + 16.0f, lines[0] + 1);
	y += 54.0f;
	/* (the rows' height: as many as there are in the band, 22 to 34
	pixels; a gap half a row) */
	for (index = 1; index < line_count; index++)
	{
		char mark = lines[index][0];

		if (mark == '\x03')
			y += 26.0f;
		else if (mark == '\x08')
		{
			y += 24.0f;
			headings++;
		}
		else if (!mark)
			units += 0.5f;
		else if (mark != '\x05' && mark != '\x06')
			units += 1.0f;
	}
	row_height = units > 0.0f ? (H3_BAND_END - 10.0f - y) / units : 34.0f;
	/* (rows that would be less than 22 pixels: the first headings give way,
	as the classic panel's do, vita_settings.c show_list) */
	while (units > 0.0f && row_height < 22.0f && headings_dropped < headings)
	{
		headings_dropped++;
		y -= 24.0f;
		row_height = (H3_BAND_END - 10.0f - y) / units;
	}
	if (row_height > 34.0f)
		row_height = 34.0f;
	if (row_height < 22.0f)
		row_height = 22.0f;
	y = H3_STRIP_TOP + H3_STRIP_HEIGHT + 54.0f;
	for (index = 1; index < line_count && y < H3_BAND_END; index++)
	{
		const char *line = lines[index];
		int chosen = index == gxm.menu_selected;

		if (line[0] == '\x05')
		{
			help = line + 1;
			continue;
		}
		if (line[0] == '\x06')
		{
			footer = line + 1;
			continue;
		}
		if (line[0] == '\x03')
		{
			h3_text(&h3.small, H3_LEFT, y + small_cap, H3_VALUE, line + 1, 1);
			y += 26.0f;
			continue;
		}
		/* (a heading, centred over the rows, as Halo Online's; the first
		given way when the rows would not fit) */
		if (line[0] == '\x08' && headings_seen++ < headings_dropped)
			continue;
		if (line[0] == '\x08')
		{
			h3_text(&h3.item, H3_LEFT + (row_width - overlay_face_width(&h3.item, line + 1, 1)) / 2.0f,
				y + 4.0f + item_cap, H3_HEADING, line + 1, 1);
			y += 24.0f;
			continue;
		}
		if (!line[0])
		{
			y += row_height / 2.0f;
			continue;
		}
		if (!rows_top)
			rows_top = y;
		if (chosen)
			count = h3_bar(vertices, count, H3_LEFT, y, diagram ? row_width : row_width, row_height - 2.0f);
		{
			const float baseline = y + (row_height - 2.0f + item_cap) / 2.0f;

			if (line[0] == '\x04')
				h3_text(&h3.small, H3_LEFT + 12.0f, y + (row_height - 2.0f + small_cap) / 2.0f, H3_VALUE, line + 1, 0);
			else if (line[0] == '!')
				h3_text(&h3.item, H3_LEFT + 12.0f, baseline, MENU_WARNING, line + 1, 0);
			else
			{
				const char *split = strchr(line, '\x02');
				char label[64], value[96];
				size_t length = split ? (size_t)(split - line) : strlen(line);
				int left = 0, right = 0;
				float x = H3_ROWS_RIGHT - 12.0f;

				if (length > sizeof(label) - 1)
					length = sizeof(label) - 1;
				memcpy(label, line, length);
				label[length] = 0;
				value[0] = 0;
				if (split)
					h3_value(value, sizeof(value), split + 1, &left, &right);
				h3_text(&h3.item, H3_LEFT + 12.0f, baseline, chosen ? H3_LABEL_CHOSEN : H3_LABEL, label, 1);
				/* (the value right-aligned; the chosen row's arrows where it
				can change) */
				if (chosen && right)
				{
					x -= overlay_face_width(&h3.item, ">", 0);
					h3_text(&h3.item, x, baseline, H3_ARROW, ">", 0);
					x -= 10.0f;
				}
				x -= overlay_face_width(&h3.item, value, 1);
				h3_text(&h3.item, x, baseline, chosen ? H3_VALUE_CHOSEN : H3_VALUE, value, 1);
				if (chosen && left)
					h3_text(&h3.item, x - 10.0f - overlay_face_width(&h3.item, "<", 0), baseline, H3_ARROW, "<", 0);
				if (chosen)
				{
					snprintf(chosen_label, sizeof(chosen_label), "%s", label);
					snprintf(chosen_value, sizeof(chosen_value), "%s", value);
				}
			}
		}
		y += row_height;
	}
	if (!rows_top)
		rows_top = H3_STRIP_TOP + H3_STRIP_HEIGHT + 54.0f;
	/* the side panel: the chosen row, its value large, its help; the touch
	zones' diagram above the help on that page */
	y = rows_top;
	if (diagram)
	{
		count = menu_touch_diagram(vertices, count, limit, H3_SIDE_LEFT + 40.0f, y - 8.0f, diagram);
		y += 250.0f;
	}
	else if (chosen_label[0])
	{
		const struct overlay_face *big = overlay_face_width(&h3.title, chosen_value, 1) <= side_width ? &h3.title :
			&h3.item;

		h3_text(&h3.small, H3_SIDE_LEFT, y + small_cap, H3_VALUE, chosen_label, 1);
		y += small_cap + 10.0f;
		if (chosen_value[0])
		{
			h3_text(big, H3_SIDE_LEFT, y + h3_capital(big), H3_TITLE, chosen_value, 1);
			y += h3_capital(big) + 14.0f;
		}
		count = overlay_rect(vertices, count, H3_SIDE_LEFT, y, side_width, 1.0f, 0x5A9A8777u);
		y += 10.0f;
	}
	if (help && help[0])
		h3_wrapped(&h3.small, H3_SIDE_LEFT, y + small_cap, side_width, small_cap + 9.0f, H3_HELP, help);
	/* the buttons' strip */
	count = overlay_rect(vertices, count, 0.0f, H3_FOOT_TOP, DISPLAY_WIDTH, H3_FOOT_HEIGHT, H3_STRIP);
	if (footer)
		count = h3_buttons(vertices, count, H3_LEFT, H3_FOOT_TOP, H3_FOOT_HEIGHT, footer);
	return count;
}

/* ---- Menu style Online's settings panel: the online look's SETTINGS
screen - its title in a dark band across the top, the tabs under it (GAME,
CONTROLS, VIDEO, SOUND, MULTIPLAYER, DEV: the panel's own), the rows in one
see-through navy column with the headings centred over them, each value in
a column of its own and, for a value stepped through a range, a slider
('\x0b' choice/last after it: vita_settings.c), the chosen row on the
orange bar, its help under the column, the buttons in the strip at the
foot. The same lines as h3_panel draws (menu_build's), the same rows and
actions: only the look. */
#define ONLINE_LEFT 132.0f
#define ONLINE_RIGHT (DISPLAY_WIDTH - 132.0f)
#define ONLINE_TITLE_TOP 26.0f
#define ONLINE_TITLE_HEIGHT 44.0f
#define ONLINE_TABS_TOP 70.0f
#define ONLINE_BODY_TOP 102.0f
#define ONLINE_BODY_END 456.0f
#define ONLINE_FOOT_TOP 470.0f
#define ONLINE_FOOT_HEIGHT 36.0f
#define ONLINE_DIM 0xB0100804u
#define ONLINE_BAND 0xE8180C06u
#define ONLINE_BODY_TOP_COLOR 0xC8582E1Au
#define ONLINE_BODY_BOTTOM_COLOR 0xD0381C0Eu
#define ONLINE_BAR 0xF03E6CBAu
#define ONLINE_BAR_FADED 0xC0305496u
#define ONLINE_LABEL 0xFFE6DDD4u
#define ONLINE_VALUE 0xFFEFE9E2u
#define ONLINE_TAB 0xFF9C8C7Cu
#define ONLINE_HEADING 0xFFE8D2BCu
#define ONLINE_TRACK 0x80D2B49Au
#define ONLINE_KNOB 0xFFF8F0E8u

static unsigned int online_tabs(struct overlay_vertex *vertices, unsigned int count, float y, const char *tabs)
{
	const float cap = h3_capital(&h3.item), baseline = y + cap + 4.0f;
	float x = ONLINE_LEFT + 4.0f;
	char name[64];

	while (*tabs)
	{
		size_t length = strcspn(tabs, "|"), shown = *tabs == '*', name_length = length - shown;

		if (name_length > sizeof(name) - 1)
			name_length = sizeof(name) - 1;
		memcpy(name, tabs + shown, name_length);
		name[name_length] = 0;
		x += h3_text(&h3.item, x, baseline, shown ? H3_TAB_SHOWN : ONLINE_TAB, name, 1) + 16.0f;
		tabs += length;
		if (*tabs == '|')
			tabs++;
	}
	/* (L and R change them, as the online screen's bumpers) */
	x += 6.0f;
	x += h3_key(vertices, &count, x, baseline, "L") + 4.0f;
	h3_key(vertices, &count, x, baseline, "R");
	return count;
}

static unsigned int online_panel(struct overlay_vertex *vertices, unsigned int count, const char **lines,
	int line_count)
{
	const float width = ONLINE_RIGHT - ONLINE_LEFT, value_x = ONLINE_LEFT + width * 0.54f;
	const float small_cap = h3_capital(&h3.small), item_cap = h3_capital(&h3.item);
	const char *help = NULL, *footer = NULL;
	float y, row_height, units = 0.0f;
	int index;

	count = overlay_rect(vertices, count, 0.0f, 0.0f, DISPLAY_WIDTH, DISPLAY_HEIGHT, ONLINE_DIM);
	/* (the title's band, the tabs' under it) */
	count = overlay_rect(vertices, count, 0.0f, ONLINE_TITLE_TOP, DISPLAY_WIDTH, ONLINE_TITLE_HEIGHT, ONLINE_BAND);
	h3_text(&h3.title, ONLINE_LEFT, ONLINE_TITLE_TOP + (ONLINE_TITLE_HEIGHT + h3_capital(&h3.title)) / 2.0f,
		H3_TITLE, T("Settings"), 1);
	count = h3_rect(vertices, count, 0.0f, ONLINE_TABS_TOP, DISPLAY_WIDTH, ONLINE_BODY_END - ONLINE_TABS_TOP,
		ONLINE_BODY_TOP_COLOR, ONLINE_BODY_TOP_COLOR, ONLINE_BODY_BOTTOM_COLOR, ONLINE_BODY_BOTTOM_COLOR);
	count = online_tabs(vertices, count, ONLINE_TABS_TOP, lines[0] + 1);
	count = overlay_rect(vertices, count, ONLINE_LEFT, ONLINE_BODY_TOP - 6.0f, width, 1.0f, H3_RULE);
	/* (the rows' height: as many as fit, 20 to 26 pixels) */
	y = ONLINE_BODY_TOP;
	for (index = 1; index < line_count; index++)
	{
		char mark = lines[index][0];

		if (mark == '\x03' || mark == '\x08')
			y += 22.0f;
		else if (!mark)
			units += 0.4f;
		else if (mark == '\x05')
			help = lines[index] + 1;
		else if (mark == '\x06')
			footer = lines[index] + 1;
		else
			units += 1.0f;
	}
	row_height = units > 0.0f ? (ONLINE_BODY_END - 40.0f - y) / units : 26.0f;
	if (row_height > 26.0f)
		row_height = 26.0f;
	if (row_height < 18.0f)
		row_height = 18.0f;
	y = ONLINE_BODY_TOP;
	for (index = 1; index < line_count && y < ONLINE_BODY_END - 30.0f; index++)
	{
		const char *line = lines[index];
		int chosen = index == gxm.menu_selected;
		const float baseline = y + (row_height - 2.0f + small_cap) / 2.0f;

		if (line[0] == '\x05' || line[0] == '\x06')
			continue;
		if (line[0] == '\x03' || line[0] == '\x08')
		{
			/* (a page's title and the headings: centred, as the online
			screen's sections) */
			const struct overlay_face *face = line[0] == '\x08' ? &h3.item : &h3.small;

			h3_text(face, ONLINE_LEFT + (width - overlay_face_width(face, line + 1, 1)) / 2.0f,
				y + 2.0f + (line[0] == '\x08' ? item_cap : small_cap), ONLINE_HEADING, line + 1, 1);
			y += 22.0f;
			continue;
		}
		if (!line[0])
		{
			y += row_height * 0.4f;
			continue;
		}
		if (chosen)
			count = h3_rect(vertices, count, ONLINE_LEFT, y, width, row_height - 2.0f, ONLINE_BAR, ONLINE_BAR_FADED,
				ONLINE_BAR, ONLINE_BAR_FADED);
		if (line[0] == '\x04')
			h3_text(&h3.small, ONLINE_LEFT + 16.0f, baseline, H3_VALUE_CHOSEN, line + 1, 0);
		else if (line[0] == '!')
			h3_text(&h3.small, ONLINE_LEFT + 16.0f, baseline, MENU_WARNING, line + 1, 0);
		else
		{
			const char *split = strchr(line, '\x02');
			const char *range = split ? strchr(split, '\x0b') : NULL;
			char label[64], value[96];
			size_t length = split ? (size_t)(split - line) : strlen(line);
			int left = 0, right = 0, choice = 0, last = 0;
			float x = value_x;

			if (length > sizeof(label) - 1)
				length = sizeof(label) - 1;
			memcpy(label, line, length);
			label[length] = 0;
			value[0] = 0;
			if (split)
			{
				char raw[160];
				size_t raw_length = range ? (size_t)(range - split - 1) : strlen(split + 1);

				if (raw_length > sizeof(raw) - 1)
					raw_length = sizeof(raw) - 1;
				memcpy(raw, split + 1, raw_length);
				raw[raw_length] = 0;
				h3_value(value, sizeof(value), raw, &left, &right);
			}
			if (range && sscanf(range + 1, "%d/%d", &choice, &last) != 2)
				last = 0;
			h3_text(&h3.small, ONLINE_LEFT + 16.0f, baseline, ONLINE_LABEL, label, 1);
			if (chosen && left)
				h3_text(&h3.small, x - 12.0f, baseline, H3_ARROW, "<", 0);
			h3_text(&h3.small, x, baseline, ONLINE_VALUE, value, 1);
			/* (a value of a range of numbers: its slider, the knob where
			the choice stands) */
			if (last >= 3 && value[0] >= '0' && value[0] <= '9')
			{
				const float value_end = value_x + overlay_face_width(&h3.small, value, 1) + 16.0f;
				const float track_x = value_end > value_x + 60.0f ? value_end : value_x + 60.0f;
				const float track_width = ONLINE_RIGHT - 34.0f - track_x;
				const float knob = track_x + track_width * (float)choice / (float)last;

				count = overlay_rect(vertices, count, track_x, y + row_height / 2.0f - 1.0f, track_width, 1.0f,
					ONLINE_TRACK);
				count = overlay_rect(vertices, count, knob - 1.5f, y + row_height / 2.0f - 5.0f, 3.0f, 9.0f,
					ONLINE_KNOB);
			}
			if (chosen && right)
				h3_text(&h3.small, ONLINE_RIGHT - 22.0f, baseline, H3_ARROW, ">", 0);
		}
		y += row_height;
	}
	/* (the chosen row's help, under the column) */
	if (help && help[0])
	{
		count = overlay_rect(vertices, count, ONLINE_LEFT, ONLINE_BODY_END - 36.0f, width, 1.0f, H3_RULE);
		h3_wrapped(&h3.small, ONLINE_LEFT + 16.0f, ONLINE_BODY_END - 30.0f + small_cap, width - 32.0f,
			small_cap + 7.0f, H3_HELP, help);
	}
	count = overlay_rect(vertices, count, 0.0f, ONLINE_FOOT_TOP, DISPLAY_WIDTH, ONLINE_FOOT_HEIGHT, H3_STRIP);
	if (footer)
		count = h3_buttons(vertices, count, ONLINE_LEFT, ONLINE_FOOT_TOP, ONLINE_FOOT_HEIGHT, footer);
	return count;
}

/* the panel without a tab bar (a message, a question, the guide, a screen an
action opens): Halo 3's dialog, a band across the screen, its title in a
strip above, its lines (the chosen one on the orange bar) and its buttons
in a strip below */
static unsigned int h3_dialog(struct overlay_vertex *vertices, unsigned int count, const char **lines, int line_count)
{
	const float item_cap = h3_capital(&h3.item), text_width = H3_RIGHT - H3_LEFT;
	const int body = line_count - 2;
	float row_height = 30.0f, height, top, y;
	int index;

	if (body > 0 && 56.0f + body * row_height + 20.0f + 48.0f > DISPLAY_HEIGHT - 16.0f)
		row_height = (DISPLAY_HEIGHT - 16.0f - 56.0f - 20.0f - 48.0f) / (float)body;
	height = 56.0f + (body > 0 ? body : 0) * row_height + 20.0f;
	top = (float)(int)((DISPLAY_HEIGHT - height - 48.0f) / 2.0f);
	count = overlay_rect(vertices, count, 0.0f, 0.0f, DISPLAY_WIDTH, DISPLAY_HEIGHT, H3_DIM);
	count = overlay_rect(vertices, count, 0.0f, top, DISPLAY_WIDTH, 56.0f, H3_STRIP);
	{
		const struct overlay_face *face = overlay_face_width(&h3.title, lines[0], 1) <= text_width ? &h3.title :
			&h3.item;

		h3_text(face, H3_LEFT, top + (56.0f + h3_capital(face)) / 2.0f, H3_TITLE, lines[0], 1);
	}
	count = h3_rect(vertices, count, 0.0f, top + 56.0f, DISPLAY_WIDTH, height - 56.0f, H3_BAND_TOP, H3_BAND_TOP,
		H3_BAND_BOTTOM, H3_BAND_BOTTOM);
	count = h3_rule(vertices, count, top + 56.0f);
	count = h3_rule(vertices, count, top + height);
	for (index = 1, y = top + 66.0f; index < line_count - 1; index++, y += row_height)
	{
		const char *line = lines[index];
		uint32_t color = H3_LABEL_CHOSEN;
		const struct overlay_face *face = &h3.item;

		if (index == gxm.menu_selected)
			count = h3_bar(vertices, count, H3_LEFT, y, text_width, row_height - 2.0f);
		if (line[0] == '!')
		{
			color = MENU_WARNING;
			line++;
		}
		if (overlay_face_width(face, line, 0) > text_width - 24.0f)
			face = &h3.small;
		h3_text(face, H3_LEFT + 12.0f, y + (row_height - 2.0f + (face == &h3.item ? item_cap :
			h3_capital(&h3.small))) / 2.0f, color, line, 0);
	}
	count = overlay_rect(vertices, count, 0.0f, top + height + 8.0f, DISPLAY_WIDTH, H3_FOOT_HEIGHT, H3_STRIP);
	return h3_buttons(vertices, count, H3_LEFT, top + height + 8.0f, H3_FOOT_HEIGHT, lines[line_count - 1]);
}

/* the frame's characters over the overlay's rectangles */
static void h3_draw(void)
{
	static SceGxmVertexProgram *vertex_program;
	SceGxmFragmentProgram *fragment_program;
	SceGxmBlendInfo blend;
	struct text_vertex *vertices;
	unsigned short *indices;
	unsigned int index, total = h3.count * 6;

	if (!total)
		return;
	if (!vertex_program)
	{
		const struct shader *shader = &gxm.shaders[gxm.text_vertex - 1];
		static const struct { const char *name; unsigned int offset; SceGxmAttributeFormat format; } inputs[3] = {
			{ "position", 0, SCE_GXM_ATTRIBUTE_FORMAT_F32 },
			{ "texcoord", 2 * sizeof(float), SCE_GXM_ATTRIBUTE_FORMAT_F32 },
			{ "color", 4 * sizeof(float), SCE_GXM_ATTRIBUTE_FORMAT_U8N },
		};
		SceGxmVertexAttribute attributes[3];
		SceGxmVertexStream stream;

		for (index = 0; index < 3; index++)
		{
			attributes[index].streamIndex = 0;
			attributes[index].offset = (uint16_t)inputs[index].offset;
			attributes[index].format = inputs[index].format;
			attributes[index].componentCount = index == 2 ? 4 : 2;
			attributes[index].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(
				sceGxmProgramFindParameterByName(shader->program, inputs[index].name));
		}
		stream.stride = sizeof(struct text_vertex);
		stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
		if (sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, attributes, 3, &stream, 1, &vertex_program) < 0)
			return;
	}
	memset(&blend, 0, sizeof(blend));
	blend.colorMask = SCE_GXM_COLOR_MASK_ALL;
	blend.colorFunc = blend.alphaFunc = SCE_GXM_BLEND_FUNC_ADD;
	blend.colorSrc = blend.alphaSrc = SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
	blend.colorDst = blend.alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	fragment_program = fragment_program_get(gxm.text_fragment, gxm.text_vertex, &blend);
	vertices = vgxm_worker_alloc(total * sizeof(*vertices), 16);
	indices = vgxm_worker_alloc(total * sizeof(*indices), 16);
	if (!fragment_program || !vertices || !indices)
		return;
	memcpy(vertices, h3.built, total * sizeof(*vertices));
	for (index = 0; index < total; index++)
		indices[index] = (unsigned short)index;
	shadow.valid = 0;
	sceGxmSetVertexProgram(gxm.context, vertex_program);
	sceGxmSetFragmentProgram(gxm.context, fragment_program);
	sceGxmSetVertexStream(gxm.context, 0, vertices);
	sceGxmSetFragmentTexture(gxm.context, 0, &h3.texture);
	sceGxmDraw(gxm.context, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, total);
	gxm.scene_draws++;
}

/* the settings panel. With a tab bar (a first line that starts with a
tab, vita_settings.c show_list): the panel the height of the screen, the
tab bar at its top, a page's title ('\x03'), the rows (label '\x02' value)
with the chosen one on a bar, lines that are not rows ('\x04', dimmer), a
heading over rows ('\x08', smaller), an
empty line for a gap, the chosen row's help ('\x05') and the panel's
buttons ('\x06') on the last two lines, and the touch zones' diagram (a
line of '\x01' and zone marks) at the right. Without one (a message, a
question, the guide, a screen an action opens): centred, its height the
lines', the first line its title and the last its buttons. A line that
starts with '!' is a warning, in amber */
static unsigned int menu_build(struct overlay_vertex *vertices, unsigned int count, unsigned int limit)
{
	const char *text = gxm.menu_text[__atomic_load_n(&gxm.menu_index, __ATOMIC_ACQUIRE)];
	const char *lines[32];
	const char *diagram = NULL;
	int line_count = 0, index;
	const float width = 880.0f, left = (DISPLAY_WIDTH - width) / 2.0f;
	char copy[3072];
	char *cursor;

	strncpy(copy, text, sizeof(copy) - 1);
	copy[sizeof(copy) - 1] = 0;
	for (cursor = copy; cursor && line_count < 32; )
	{
		char *newline = strchr(cursor, '\n');

		if (cursor[0] == '\x01')
			diagram = cursor + 1;
		else
			lines[line_count++] = cursor;
		if (newline)
			*newline = 0;
		cursor = newline ? newline + 1 : NULL;
	}
	if (line_count < 2)
		return count;
	if (gxm.menu_online && h3_ready() && lines[0][0] == '\t' && !diagram)
		return online_panel(vertices, count, lines, line_count);
	if (gxm.menu_halo3 && h3_ready())
		return lines[0][0] == '\t' ? h3_panel(vertices, count, limit, lines, line_count, diagram) :
			h3_dialog(vertices, count, lines, line_count);
	if (lines[0][0] == '\t')
	{
		const float top = 12.0f, height = DISPLAY_HEIGHT - 24.0f, bottom = top + height;
		const float row_height = 28.0f, x = left + 28.0f, value_x = left + 28.0f + 23.0f * 16.0f;
		float y = top + 64.0f, rows_top = 0.0f;

		count = overlay_rect(vertices, count, left, top, width, height, MENU_PANEL);
		count = overlay_rect(vertices, count, left, top, width, 2.0f, MENU_ACCENT);
		count = menu_tabs(vertices, count, limit, left, top + 18.0f, width, lines[0] + 1);
		count = overlay_rect(vertices, count, left + 12.0f, top + 48.0f, width - 24.0f, 2.0f, MENU_RULE);
		/* (the help and the buttons under a rule at the bottom) */
		count = overlay_rect(vertices, count, left + 12.0f, bottom - 64.0f, width - 24.0f, 2.0f, MENU_RULE);
		for (index = 1; index < line_count; index++)
		{
			const char *line = lines[index];
			uint32_t label_color = MENU_LABEL, value_color = MENU_VALUE;

			if (line[0] == '\x05')
			{
				count = overlay_text(vertices, count, limit, x, bottom - 50.0f, 1.5f, MENU_HELP, line + 1);
				continue;
			}
			if (line[0] == '\x06')
			{
				count = overlay_text(vertices, count, limit, x, bottom - 24.0f, 1.5f, MENU_FOOTER, line + 1);
				continue;
			}
			if (line[0] == '\x03')
			{
				count = overlay_text(vertices, count, limit, x, y, 2.0f, MENU_ACCENT, line + 1);
				y += 36.0f;
				continue;
			}
			if (line[0] == '\x08')
			{
				count = overlay_text(vertices, count, limit, x, y + 2.0f, 1.5f, MENU_TAB, line + 1);
				y += 22.0f;
				continue;
			}
			if (!line[0])
			{
				y += row_height / 2.0f;
				continue;
			}
			if (!rows_top)
				rows_top = y;
			if (index == gxm.menu_selected)
			{
				/* (the bar ends before the touch zones' diagram) */
				count = overlay_rect(vertices, count, left + 12.0f, y - 6.0f, width - (diagram ? 212.0f : 24.0f),
					row_height, MENU_CHOSEN);
				count = overlay_rect(vertices, count, left + 12.0f, y - 6.0f, 4.0f, row_height, MENU_ACCENT);
				label_color = 0xFFFFFFFFu;
			}
			if (line[0] == '\x04')
			{
				label_color = value_color = MENU_INFO;
				line++;
			}
			else if (line[0] == '!')
			{
				label_color = value_color = MENU_WARNING;
				line++;
			}
			count = menu_row(vertices, count, limit, x, value_x, y, label_color, value_color, line);
			y += row_height;
		}
		/* (right of the values: "< Right trigger >" ends 664 pixels in) */
		if (diagram)
			count = menu_touch_diagram(vertices, count, limit, left + width - 176.0f, rows_top ? rows_top - 8.0f :
				top + 64.0f, diagram);
		return count;
	}
	{
		const float row_height = 26.0f;
		float height = 24.0f + row_height * line_count, top, y;

		if (height > DISPLAY_HEIGHT - 8.0f)
			height = DISPLAY_HEIGHT - 8.0f;
		top = (float)(int)((DISPLAY_HEIGHT - height) / 2.0f);
		count = overlay_rect(vertices, count, left, top, width, height, MENU_PANEL);
		count = overlay_rect(vertices, count, left, top, width, 2.0f, MENU_ACCENT);
		for (index = 0, y = top + 14.0f; index < line_count; index++, y += row_height)
		{
			const char *line = lines[index];
			int last = index == line_count - 1;
			uint32_t color = index == 0 ? MENU_ACCENT : last ? MENU_FOOTER : MENU_LABEL;

			if (index == gxm.menu_selected)
			{
				count = overlay_rect(vertices, count, left + 12.0f, y - 5.0f, width - 24.0f, row_height, MENU_CHOSEN);
				count = overlay_rect(vertices, count, left + 12.0f, y - 5.0f, 4.0f, row_height, MENU_ACCENT);
				color = 0xFFFFFFFFu;
			}
			if (line[0] == '!')
			{
				color = MENU_WARNING;
				line++;
			}
			count = overlay_text(vertices, count, limit, left + 28.0f, y, last ? 1.5f : 2.0f, color, line);
		}
	}
	return count;
}

void vgxm_overlay_set(float fps, float tick_ms, float render_ms)
{
	gxm.overlay_fps = fps;
	gxm.overlay_tick_ms = tick_ms;
	gxm.overlay_render_ms = render_ms;
}

static void overlay_draw(void)
{
	static SceGxmVertexProgram *vertex_program;
	SceGxmFragmentProgram *fragment_program;
	SceGxmBlendInfo blend;
	/* (built in a cached array, then copied to the worker's ring as large
	as it came out) */
	static struct overlay_vertex *built;
	struct overlay_vertex *vertices;
	unsigned short *indices;
	const unsigned int limit = 8192;
	unsigned int count = 0, index;
	unsigned char busy[4];
	char text[32];
	const float scale = 2.0f;
	const float left = DISPLAY_WIDTH - 190.0f;

	/* (black bars around a picture smaller than the display, every frame:
	the overlay and the panel draw there too, and nothing else clears it) */
	int bars = gxm.picture_width > 0.0f &&
		(gxm.picture_width < DISPLAY_WIDTH || gxm.picture_height < DISPLAY_HEIGHT);

	if (!gxm.overlay_programs || (!gxm.overlay_enabled && !gxm.menu_visible && !bars))
		return;
	if (!built)
		built = malloc(limit * 6 * sizeof(*built));
	if (!built)
		return;
	if (!vertex_program)
	{
		const struct shader *shader = &gxm.shaders[gxm.overlay_vertex - 1];
		SceGxmVertexAttribute attributes[2];
		SceGxmVertexStream stream;

		attributes[0].streamIndex = 0;
		attributes[0].offset = 0;
		attributes[0].format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
		attributes[0].componentCount = 2;
		attributes[0].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(
			sceGxmProgramFindParameterByName(shader->program, "position"));
		attributes[1].streamIndex = 0;
		attributes[1].offset = 2 * sizeof(float);
		attributes[1].format = SCE_GXM_ATTRIBUTE_FORMAT_U8N;
		attributes[1].componentCount = 4;
		attributes[1].regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(
			sceGxmProgramFindParameterByName(shader->program, "color"));
		stream.stride = sizeof(struct overlay_vertex);
		stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
		if (sceGxmShaderPatcherCreateVertexProgram(gxm.patcher, shader->id, attributes, 2, &stream, 1, &vertex_program) < 0)
			return;
	}
	memset(&blend, 0, sizeof(blend));
	blend.colorMask = SCE_GXM_COLOR_MASK_ALL;
	blend.colorFunc = blend.alphaFunc = SCE_GXM_BLEND_FUNC_ADD;
	blend.colorSrc = blend.alphaSrc = SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
	blend.colorDst = blend.alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	fragment_program = fragment_program_get(gxm.overlay_fragment, gxm.overlay_vertex, &blend);
	if (!fragment_program)
		return;
	vertices = built;
	if (bars)
	{
		const float right = gxm.picture_left + gxm.picture_width, bottom = gxm.picture_top + gxm.picture_height;

		if (gxm.picture_left > 0.0f)
			count = overlay_rect(vertices, count, 0.0f, 0.0f, gxm.picture_left, DISPLAY_HEIGHT, 0xFF000000u);
		if (right < DISPLAY_WIDTH)
			count = overlay_rect(vertices, count, right, 0.0f, DISPLAY_WIDTH - right, DISPLAY_HEIGHT, 0xFF000000u);
		if (gxm.picture_top > 0.0f)
			count = overlay_rect(vertices, count, gxm.picture_left, 0.0f, gxm.picture_width, gxm.picture_top, 0xFF000000u);
		if (bottom < DISPLAY_HEIGHT)
			count = overlay_rect(vertices, count, gxm.picture_left, bottom, gxm.picture_width, DISPLAY_HEIGHT - bottom,
				0xFF000000u);
	}
	if (gxm.overlay_enabled == 2)
	{
		/* (frames per second only: a small box) */
		count = overlay_rect(vertices, count, DISPLAY_WIDTH - 118.0f, 6.0f, 112.0f, 26.0f, 0xA0000000u);
		snprintf(text, sizeof(text), "FPS %3.0f", (double)gxm.overlay_fps);
		count = overlay_text(vertices, count, limit, DISPLAY_WIDTH - 112.0f, 11.0f, scale, 0xFF40FF40u, text);
	}
	else if (gxm.overlay_enabled)
	{
		vita_host_cpu_usage(busy);
		count = overlay_rect(vertices, count, left, 6.0f, 184.0f, 211.0f, 0xA0000000u);
		snprintf(text, sizeof(text), "FPS %3.0f", (double)gxm.overlay_fps);
		count = overlay_text(vertices, count, limit, left + 6.0f, 11.0f, scale, 0xFF40FF40u, text);
		snprintf(text, sizeof(text), "GAME %3.0f MS", (double)gxm.overlay_tick_ms);
		count = overlay_text(vertices, count, limit, left + 6.0f, 31.0f, scale, 0xFF40D0FFu, text);
		snprintf(text, sizeof(text), "REND %3.0f MS", (double)gxm.overlay_render_ms);
		count = overlay_text(vertices, count, limit, left + 6.0f, 51.0f, scale, 0xFFFFC040u, text);
		/* (the fourth core's too: the system's, and the helpers' with
		Fourth core helpers and CapUnlocker - vita_fourth_core.c) */
		for (index = 0; index < 4; index++)
		{
			float y = 75.0f + 19.0f * index;
			uint32_t color = busy[index] == 255 ? 0xFF808080u : busy[index] > 85 ? 0xFF4040FFu : 0xFFE0E0E0u;

			if (busy[index] == 255)
				snprintf(text, sizeof(text), "C%u  N/A", index);
			else
				snprintf(text, sizeof(text), "C%u %3u%%", index, busy[index]);
			count = overlay_text(vertices, count, limit, left + 6.0f, y, scale, color, text);
			/* a bar to the right of the label */
			count = overlay_rect(vertices, count, left + 108.0f, y + 2.0f, 70.0f, 12.0f, 0xFF303030u);
			if (busy[index] != 255)
				count = overlay_rect(vertices, count, left + 108.0f, y + 2.0f, busy[index] * 0.7f, 12.0f, color);
		}
		/* the render scale the frame is drawn at (the dynamic resolution's
		now, D after it) and the GPU's time a frame (vgxm_gpu_frame_next) */
		snprintf(text, sizeof(text), "RES %3.0f%%%s", (double)(render_rect_get() * 100.0f),
			overlay_dynamic ? " D" : "");
		count = overlay_text(vertices, count, limit, left + 6.0f, 153.0f, scale, 0xFFFFFFFFu, text);
		snprintf(text, sizeof(text), "GPU %3.0f MS", (double)gpu_ms_average);
		count = overlay_text(vertices, count, limit, left + 6.0f, 173.0f, scale, 0xFFFF80C0u, text);
		{
			/* the CDRAM free (vgxm_memory.h), read twice a second; yellow
			while part of the texture pool is in user RAM */
			static unsigned long free_bytes, read_frame;
			static int pool_in_user;

			if (!read_frame || gxm.frame - read_frame >= 30)
			{
				read_frame = gxm.frame ? gxm.frame : 1;
				free_bytes = memory_cdram_free();
				pool_in_user = memory_bytes[_memory_pool_user] != 0;
			}
			snprintf(text, sizeof(text), "VRAM %4.1fMB", (double)free_bytes / (1024.0 * 1024.0));
			count = overlay_text(vertices, count, limit, left + 6.0f, 193.0f, scale,
				pool_in_user ? 0xFF40E0FFu : 0xFFE0E0E0u, text);
		}
	}
	h3.count = 0;
	if (gxm.menu_visible)
		count = menu_build(vertices, count, limit);
	if (!count)
		return;
	vertices = vgxm_worker_alloc(count * 6 * sizeof(*vertices), 16);
	indices = vgxm_worker_alloc(count * 6 * sizeof(*indices), 16);
	if (!vertices || !indices)
		return;
	memcpy(vertices, built, count * 6 * sizeof(*vertices));
	for (index = 0; index < count * 6; index++)
		indices[index] = (unsigned short)index;
	shadow.valid = 0;
	sceGxmSetVertexProgram(gxm.context, vertex_program);
	sceGxmSetFragmentProgram(gxm.context, fragment_program);
	sceGxmSetVertexStream(gxm.context, 0, vertices);
	sceGxmSetFrontDepthFunc(gxm.context, SCE_GXM_DEPTH_FUNC_ALWAYS);
	sceGxmSetFrontDepthWriteEnable(gxm.context, SCE_GXM_DEPTH_WRITE_DISABLED);
	sceGxmSetFrontStencilFunc(gxm.context, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP,
		SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, 0, 0);
	sceGxmSetCullMode(gxm.context, SCE_GXM_CULL_NONE);
	/* (the display's own viewport: the interface's draws, Sharp interface,
	may have left theirs, and a depth bias) */
	sceGxmSetFrontDepthBias(gxm.context, 0, 0);
	sceGxmSetViewportEnable(gxm.context, SCE_GXM_VIEWPORT_ENABLED);
	sceGxmSetViewport(gxm.context, DISPLAY_WIDTH * 0.5f, DISPLAY_WIDTH * 0.5f, DISPLAY_HEIGHT * 0.5f,
		-DISPLAY_HEIGHT * 0.5f, 0.0f, 1.0f);
	sceGxmSetRegionClip(gxm.context, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);
	sceGxmDraw(gxm.context, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, count * 6);
	gxm.scene_draws++;
	h3_draw();
}

/* ---------- system dialogs (the ad hoc group's network check dialog,
vita_net.c): the system draws one over each finished frame, into the
display buffer about to be shown, while vgxm_common_dialog(1) holds */

static volatile int common_dialog_wanted;

void vgxm_common_dialog(int active)
{
	common_dialog_wanted = active;
}

static void common_dialog_update(void)
{
	static int logged;
	SceCommonDialogUpdateParam update;
	int result;

	if (!gxm.dialog_depth.base &&
		!block_allocate(&gxm.dialog_depth, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
			ALIGN(DISPLAY_WIDTH, 32) * ALIGN(DISPLAY_HEIGHT, 32) * 4, 1, "dialog depth"))
		return;
	memset(&update, 0, sizeof(update));
	update.renderTarget.colorFormat = SCE_GXM_COLOR_FORMAT_A8B8G8R8;
	update.renderTarget.surfaceType = SCE_GXM_COLOR_SURFACE_LINEAR;
	update.renderTarget.width = DISPLAY_WIDTH;
	update.renderTarget.height = DISPLAY_HEIGHT;
	update.renderTarget.strideInPixels = DISPLAY_STRIDE;
	update.renderTarget.colorSurfaceData = gxm.display_memory[gxm.back_buffer].base;
	update.renderTarget.depthSurfaceData = gxm.dialog_depth.base;
	update.displaySyncObject = gxm.display_sync[gxm.back_buffer];
	result = sceCommonDialogUpdate(&update);
	if (logged < 2 || (result < 0 && logged < 8))
	{
		logged++;
		log_line("gxm: system dialog drawn: 0x%08x", (unsigned)result);
	}
}

/* where vgxm_present's time goes: 0 ending the main scene, 1 beginning
the display scene, 2 the blit and its scene end, 3 the display queue */
static unsigned long long present_mark, present_step_us[4];
static void present_step(int step)
{
	unsigned long long now = sceKernelGetProcessTimeWide();

	present_step_us[step] += now - present_mark;
	present_mark = now;
}

/* (port) How often the waits for the GPU look at its notification
(Sierra-III's handoff, Oct 21 2026, for the battery): every 1 ms, not every
0.1 ms - ten times fewer wake-ups of a core with nothing to do. The present's
wait (the GPU two frames behind) leaves the GPU a frame and more queued, so a
later look delays no GPU work; the others are rare (a map's change, a
setting's). sceGxmNotificationWait is not used: the SDK says nothing of
what it waits for, Vita3K's waits for the value exactly, and a GPU already
past it would wait for ever. HALO_GPU_WAIT_POLL_US=<50..5000>: another
step, for the hardware's measures (100: as before) */
static SceUInt gpu_wait_poll_us(void)
{
	static SceUInt poll;

	if (!poll)
	{
		const char *setting = getenv("HALO_GPU_WAIT_POLL_US");
		long value = setting ? atol(setting) : 0;

		poll = value >= 50 && value <= 5000 ? (SceUInt)value : 1000;
	}
	return poll;
}

void vgxm_wait_gpu_idle(void)
{
	unsigned int frame = __atomic_load_n(&gxm.frame, __ATOMIC_ACQUIRE);

	if (!gxm.ready)
		return;
	while ((int)(*gxm.notification - frame) < 0)
		sceKernelDelayThread(gpu_wait_poll_us());
}

void vgxm_frame_submit_begin(void)
{
	frame_submit_begin_us = (unsigned int)sceKernelGetProcessTimeWide();
	frame_submit_begun = 1;
}

/* the GPU time of a frame over this long is a stall (a load, a shader
compiled), not its work: the overlay's average leaves it out */
#define GPU_FRAME_STALL_US 250000u

void vgxm_frame_tag(unsigned long tag)
{
	frame_tag_next = tag;
}

int vgxm_gpu_frame_next(struct vgxm_gpu_frame *frame)
{
	unsigned int done = __atomic_load_n(&frame_timing_done, __ATOMIC_ACQUIRE), next, previous_done, start, end;

	if (!gxm.ready || (int)(done - frame_timing_read) <= 0)
		return 0;
	next = frame_timing_read + 1;
	if ((int)(done - next) >= FRAME_TIMING_SLOTS - 2)
	{
		/* (fallen behind: the slots were reused) */
		frame_timing_read = done;
		return 0;
	}
	frame_timing_read = next;
	previous_done = next > 1 ? frame_timing[(next - 1) % FRAME_TIMING_SLOTS].done_us : 0;
	start = frame_timing[next % FRAME_TIMING_SLOTS].begin_us;
	end = frame_timing[next % FRAME_TIMING_SLOTS].end_us;
	if (previous_done && (int)(previous_done - start) > 0)
		start = previous_done;
	if (previous_done && (int)(previous_done - end) > 0)
		end = previous_done;
	done = frame_timing[next % FRAME_TIMING_SLOTS].done_us;
	frame->frame = next;
	frame->gpu_ms = (int)(done - start) > 0 ? (done - start) / 1000.0f : 0.0f;
	frame->tail_ms = (int)(done - end) > 0 ? (done - end) / 1000.0f : 0.0f;
	frame->interval_ms = previous_done && (int)(done - previous_done) > 0 ? (done - previous_done) / 1000.0f : 0.0f;
	frame->scale = frame_timing[next % FRAME_TIMING_SLOTS].scale;
	frame->tag = frame_timing[next % FRAME_TIMING_SLOTS].tag;
	if (frame->gpu_ms * 1000.0f < GPU_FRAME_STALL_US)
		gpu_ms_average = gpu_ms_average > 0.0f ? gpu_ms_average * 0.9f + frame->gpu_ms * 0.1f : frame->gpu_ms;
	return 1;
}

/* ---------- the display's buffers

Two display buffers, the first drawn into while the second is on the
screen, and swapped at the vertical blank after each frame (no vsync wait:
the display queue's callback, display_callback, sets the next buffer and
returns). With a frame every 33 ms the buffer released when a frame is
shown is drawn into again a whole frame later, well after the vertical
blank that takes it off the screen. Frame interpolation presents up to 60
frames a second: the released buffer was drawn into again within the same
16.7 ms, often before that blank, while the display still scanned it out -
a torn picture (the top of one frame, the bottom of the next). A third
buffer (triple buffering, as in Bruno Santana's "TripleBuffer" build) puts
a frame between: the buffer drawn into was released a frame earlier. Made
the first time frame interpolation asks for it (2 MB of CDRAM, given to
nothing else then: the cdram census counts it under display), kept after,
and used only while frame interpolation is on, so without it the display
works as before. The display queue still holds one frame, as with two: the
GPU runs no further ahead of the display. */
void vgxm_display_buffering(int buffers)
{
	gxm.display_wanted = buffers >= 3 ? 3 : 2;
}

/* (the worker, before a frame's display scene) */
static void display_buffering_apply(void)
{
	int wanted = gxm.display_wanted;

	if (wanted > (int)gxm.display_made)
	{
		static int refused;
		struct block *block = &gxm.display_memory[gxm.display_made];
		void *memory = cdram_block_get(_memory_display, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT, "display", block);

		if (!memory && screen_blocks_flush())
			memory = cdram_block_get(_memory_display, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT, "display", block);
		if (!memory)
		{
			if (!refused++)
				log_line("gxm: no CDRAM for a third display buffer (%lu KB free): frame interpolation double buffered",
					memory_cdram_free() / 1024);
			gxm.display_wanted = wanted = gxm.display_made;
		}
		else
		{
			/* (black, as the first two were made: the letterbox is never
			drawn) */
			memset(memory, 0, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT);
			sceGxmColorSurfaceInit(&gxm.display_surface[gxm.display_made], SCE_GXM_COLOR_FORMAT_A8B8G8R8,
				SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
				DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE, memory);
			sceGxmSyncObjectCreate(&gxm.display_sync[gxm.display_made]);
			gxm.display_made++;
			log_line("gxm: a third display buffer for frame interpolation: %u KB of CDRAM, %lu KB free after it",
				block->size / 1024, memory_cdram_free() / 1024);
		}
	}
	if ((unsigned int)wanted != gxm.display_count)
	{
		gxm.display_count = (unsigned int)wanted;
		/* (the next buffer drawn: after the one on the screen, of those
		now gone round) */
		gxm.back_buffer = (gxm.front_buffer + 1) % gxm.display_count;
		log_line("gxm: %s buffering", gxm.display_count == 3 ? "triple" : "double");
	}
}

/* The interface at the display's resolution (Sharp interface, d3d8_gxm.c
halo_d3d_interface_begin). The frame's 3D picture is in the back buffer, at
the render scale; where the game's interface begins, the picture is scaled
up to the display's size as the present would (blit) into the interface
layer - a 960x544 target of its own in CDRAM (interface_layer_ready) - and
the game's draws and clears into the back buffer from then on go there
instead (vgxm_set_targets): a target of its own (DISPLAY_TARGET) whose size
asked for is the back buffer's, so the viewports and clips the game gives
in its 640 or 848 by 480 are scaled to the picture and moved to where it
starts (4:3's bars), as a render-scaled target's are scaled down to its
pixels. It has no depth buffer (the interface draws without the depth and
stencil tests: vgxm_draw, vgxm_clear). A draw into another target in
between (a copy the loading screen blurs) ends its scene, and the next one
into the back buffer begins it again (scene_ensure). The present copies
the layer to the display buffer (vgxm_present), and the settings panel and
the overlay are drawn after it, as before.

Until 1.1.1-insider.11 the interface was drawn on the display buffer
itself, its scene begun mid-frame: with double buffering the buffer is
free only once the display has flipped away from it, so the GPU's work
after it waited for the vertical blank. The layer is drawn whenever, and
only the present's scene waits for the display, as without the Sharp
interface. HALO_SHARP_UI_LAYER=0 (debug): on the display buffer, as before;
also when the layer's 2 MB of CDRAM cannot be had.

At 100% (the back buffer drawn at the size asked for, the dynamic
resolution's part of it all of it) there is no split: the interface is
drawn with the picture and scaled up with it at the present, as without the
Sharp interface (HALO_SHARP_UI_FULL=1, debug: split anyway). */
static int interface_layer_ready(void)
{
	static int enabled = -1;
	static unsigned int retry_frame;

	if (enabled < 0)
	{
		const char *setting = getenv("HALO_SHARP_UI_LAYER");

		enabled = !setting || !*setting || atoi(setting) != 0;
		if (!enabled)
			log_line("gxm: Sharp interface on the display buffer (HALO_SHARP_UI_LAYER=0)");
	}
	if (!enabled)
		return 0;
	if (gxm.interface_memory.base)
		return 1;
	/* (refused: asked again 10 s later, not every frame) */
	if (retry_frame && gxm.frame < retry_frame)
		return 0;
	if (!cdram_block_get(_memory_other, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT, "interface layer", &gxm.interface_memory))
	{
		retry_frame = gxm.frame + 600;
		log_line("gxm: no CDRAM for the Sharp interface's layer (%u KB, %lu KB free): drawn on the display buffer",
			4 * DISPLAY_STRIDE * DISPLAY_HEIGHT / 1024, memory_cdram_free() / 1024);
		return 0;
	}
	memset(gxm.interface_memory.base, 0, 4 * DISPLAY_STRIDE * DISPLAY_HEIGHT);
	sceGxmColorSurfaceInit(&gxm.interface_surface, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR,
		SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, DISPLAY_WIDTH, DISPLAY_HEIGHT,
		DISPLAY_STRIDE, gxm.interface_memory.base);
	log_line("gxm: Sharp interface layer: %ux%u, %u KB of CDRAM at %p", DISPLAY_WIDTH, DISPLAY_HEIGHT,
		gxm.interface_memory.size / 1024, gxm.interface_memory.base);
	return 1;
}

/* the back buffer drawn at 100%: no split (above) */
static int interface_full_scale(const struct target *source)
{
	static int split_anyway = -1;

	if (split_anyway < 0)
	{
		const char *setting = getenv("HALO_SHARP_UI_FULL");

		split_anyway = setting && atoi(setting) != 0;
	}
	/* (Menu style Online's menus: split at 100% too, their text and lines
	drawn at the display's pixels - its sharp fonts, menu_tags.c - not scaled
	up with the picture; in play as ever) */
	if (halo_menu_style_online() && halo_main_menu_loaded())
		return 0;
#ifdef HALO_HALO2
	/* (a Halo 3 level's screen curve: the picture alone takes it, the interface drawn after, at any scale) */
	if (h3_screen_curve_on())
		return 0;
	/* (a Halo 2 or Halo 3 game: its HUD and menus at the display's 960x544 at every scale - at 100% the back buffer is
	848x480 and the present would scale them up with the picture -, as the desktop draws them at its window's pixels) */
	if (vgxm_interface_title_split)
		return 0;
#endif
	return !split_anyway && source->scale_x <= 0.0f && source->scale_y <= 0.0f;
}

void vgxm_interface_begin(unsigned long color_target)
{
	struct target *source, *display = &gxm.targets[DISPLAY_TARGET - 1];
	unsigned int asked_width, asked_height;
	int layer;

	if (!gxm.ready || gxm.interface_active || !color_target || color_target > gxm.target_count)
		return;
	source = &gxm.targets[color_target - 1];
	if (source->depth || !source->memory.base || source->atlas)
		return;
	if (interface_full_scale(source))
	{
		gxm.interface_full_frames++;
		return;
	}
	if (gxm.in_scene)
	{
		sceGxmEndScene(gxm.context, NULL, NULL);
		gxm.in_scene = 0;
	}
	gxm.presented_target = color_target;
	layer = interface_layer_ready();
	if (layer)
	{
		if (!interface_scene_begin(rtt_sync_enabled() && gxm.scene_serial))
			return;
	}
	else
	{
		/* (the display buffer this frame is drawn into, as the present has it) */
		if (gxm.display_wanted != (int)gxm.display_count)
			display_buffering_apply();
		if (!display_scene_begin(rtt_sync_enabled() && gxm.scene_serial))
			return;
	}
	blit(source);
	asked_width = source->asked_width ? source->asked_width : source->width;
	asked_height = source->asked_height ? source->asked_height : source->height;
	memset(display, 0, sizeof(*display));
	display->width = DISPLAY_WIDTH;
	display->height = DISPLAY_HEIGHT;
	display->stride = DISPLAY_STRIDE;
	display->asked_width = asked_width;
	display->asked_height = asked_height;
	display->scale_x = gxm.picture_width / (float)asked_width;
	display->scale_y = gxm.picture_height / (float)asked_height;
	display->offset_x = gxm.picture_left;
	display->offset_y = gxm.picture_top;
	display->rect_width = (unsigned int)(gxm.picture_left + gxm.picture_width);
	display->rect_height = (unsigned int)(gxm.picture_top + gxm.picture_height);
	display->written_serial = gxm.scene_serial;
	display->color = layer ? gxm.interface_surface : gxm.display_surface[gxm.back_buffer];
	display->render_target = gxm.display_render_target;
	gxm.interface_source = color_target;
	gxm.interface_active = 1;
	gxm.interface_layer = layer;
	if (layer)
	{
		gxm.interface_layer_frames++;
		gxm.interface_layer_used = gxm.frame;
	}
	else
		gxm.interface_display_frames++;
}

/* (the present, in the display scene) the interface layer over the whole
display, texel for texel */
static void interface_layer_copy(void)
{
	SceGxmTexture texture;

	if (sceGxmTextureInitLinearStrided(&texture, gxm.interface_memory.base, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR,
		DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_STRIDE * 4) < 0)
		return;
	sceGxmTextureSetMinFilter(&texture, SCE_GXM_TEXTURE_FILTER_POINT);
	sceGxmTextureSetMagFilter(&texture, SCE_GXM_TEXTURE_FILTER_POINT);
	blit_texture(&texture, 0.0f, 0.0f, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void vgxm_present(unsigned long color_target, unsigned long width, unsigned long height)
{
	struct display_data data;
	SceGxmNotification notification;
	unsigned int wait_for;

	(void)width;
	(void)height;
	if (!gxm.ready)
		return;
	present_mark = sceKernelGetProcessTimeWide();
	if (gxm.interface_active && gxm.interface_layer)
	{
		/* (the interface layer, the picture and the interface in it, copied
		to the display in the present's scene, which waits for it) */
		if (gxm.in_scene)
		{
			sceGxmEndScene(gxm.context, NULL, NULL);
			gxm.in_scene = 0;
		}
		present_step(0);
		if (gxm.display_wanted != (int)gxm.display_count)
			display_buffering_apply();
		sceGxmBeginScene(gxm.context, rtt_sync_enabled() ? SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY : 0,
			gxm.display_render_target, NULL, NULL, gxm.display_sync[gxm.back_buffer],
			&gxm.display_surface[gxm.back_buffer], NULL);
		present_step(1);
		interface_layer_copy();
	}
	else if (gxm.interface_active && gxm.in_scene && gxm.scene_color == DISPLAY_TARGET)
	{
		/* (the interface's display scene, the picture and the interface in
		it: the overlay goes on) */
		present_step(0);
		present_step(1);
	}
	else
	{
		if (gxm.in_scene)
		{
			sceGxmEndScene(gxm.context, NULL, NULL);
			gxm.in_scene = 0;
		}
		present_step(0);
		/* (not while the interface is drawn: its display buffer is this
		frame's) */
		if (gxm.display_wanted != (int)gxm.display_count && !gxm.interface_active)
			display_buffering_apply();
		/* the frame on the display, in a scene of its own (it samples the
		target the scene before drew: HALO_GXM_RTT_SYNC) */
		gxm.presented_target = color_target;
		sceGxmBeginScene(gxm.context, rtt_sync_enabled() && gxm.scene_serial ? SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY : 0,
			gxm.display_render_target, NULL, NULL, gxm.display_sync[gxm.back_buffer],
			&gxm.display_surface[gxm.back_buffer], NULL);
		present_step(1);
		/* (the letterbox stays as the buffers were cleared at start-up; the
		interface's display has the picture already) */
		if (!gxm.interface_active && color_target && color_target <= gxm.target_count &&
			!gxm.targets[color_target - 1].depth)
			blit(&gxm.targets[color_target - 1]);
	}
	movie_draw();
	ui_overlay_draw();
	overlay_draw();
	notification.address = gxm.notification;
	notification.value = ++gxm.frame;
	if (gxm.frame >= SHADER_SWEEP_FRAME && !shader_sweep.started)
		shader_sweep_start();
	sceGxmEndScene(gxm.context, NULL, &notification);
	gxm.in_scene = 0;
	if (gxm.interface_memory.base && gxm.frame - gxm.interface_layer_used > 600)
	{
		/* (not drawn for 10 s - the Sharp interface off, 100%, a split
		screen: the GPU long done with it) its CDRAM given back, made again
		when next drawn */
		cdram_block_put(_memory_other, &gxm.interface_memory);
		memset(&gxm.interface_memory, 0, sizeof(gxm.interface_memory));
		log_line("gxm: the Sharp interface's layer let go (not drawn for 10 s)");
	}
	gxm.interface_active = 0;
	gxm.interface_layer = 0;
	{
		/* (the frame is all the GPU's now: frame_timing) */
		unsigned int now = (unsigned int)sceKernelGetProcessTimeWide(), slot = gxm.frame % FRAME_TIMING_SLOTS;

		frame_timing[slot].begin_us = frame_submit_begun ? frame_submit_begin_us : frame_last_end_us;
		frame_timing[slot].end_us = now;
		frame_timing[slot].done_us = 0;
		frame_timing[slot].scale = render_rect_get();
		frame_timing[slot].tag = frame_tag_next;
		frame_last_end_us = now;
		frame_submit_begun = 0;
	}
	if (common_dialog_wanted)
		common_dialog_update();
	present_step(2);
	data.address = gxm.display_memory[gxm.back_buffer].base;
	data.frame = gxm.frame;
	sceGxmDisplayQueueAddEntry(gxm.display_sync[gxm.front_buffer], gxm.display_sync[gxm.back_buffer], &data);
	present_step(3);
	gxm.front_buffer = gxm.back_buffer;
	gxm.back_buffer = (gxm.front_buffer + 1) % gxm.display_count;

	/* the GPU may run up to two frames behind (the recorder is a frame
	ahead of this thread, and a ring is reused only once its frame's GPU
	work is done: vgxm_ring_next) */
	wait_for = gxm.frame >= 2 ? gxm.frame - 2 : 0;
	{
		/* how long the CPU waits for the GPU (it is the GPU's frame that is
		too long when this grows), and how many scenes a frame has */
		static unsigned long long waited, started;
		static unsigned int frames;
		unsigned long long before = sceKernelGetProcessTimeWide();

		while ((int)(*gxm.notification - wait_for) < 0)
			sceKernelDelayThread(gpu_wait_poll_us());
		waited += sceKernelGetProcessTimeWide() - before;
		if (!started)
			started = before;
		if (++frames == 300)
		{
			unsigned long long elapsed = sceKernelGetProcessTimeWide() - started;

			/* (the game has drawn for a while: host/vita_update.c) */
			vita_update_frames();

			if (ring_log > 0)
				ring_sites_log();
			log_line("gxm: %u frames in %llu ms: %.2f ms/frame waiting for the GPU, %.1f scenes/frame (%.1f splits), ring %u KB, worker ring %u KB; present: end-scene %.2f begin-display %.2f blit+end %.2f queue %.2f ms/frame",
				frames, elapsed / 1000, waited / 1000.0 / frames, (double)gxm_scene_count / frames, (double)gxm_scene_splits / frames, gxm.ring_offset_peak / 1024, worker_ring_offset_peak / 1024,
				present_step_us[0] / 1000.0 / frames, present_step_us[1] / 1000.0 / frames, present_step_us[2] / 1000.0 / frames, present_step_us[3] / 1000.0 / frames);
			/* (a session's memory as it goes: the C heap, which the game,
			the system's libraries and the shader compiler share, and the
			programs) */
			{
				struct mallinfo heap = mallinfo();

				char compiler_heap[160];

				shader_heap_describe(compiler_heap, sizeof(compiler_heap));
				log_line("gxm: C heap %d KB in use, %d KB free; %s; %s; compiles kept %ld KB of the C heap",
					heap.uordblks / 1024, (int)(_newlib_heap_size_user / 1024) - heap.uordblks / 1024, vgxm_counts(),
					compiler_heap, compile_heap_kept / 1024);
			}
			if (gxm.dependency_waits || gxm.dependency_splits)
				log_line("gxm: render to texture: %.1f scene waits/frame, %.2f scenes begun again to wait/frame",
					(double)gxm.dependency_waits / frames, (double)gxm.dependency_splits / frames);
			gxm.dependency_waits = gxm.dependency_splits = 0;
			if (gxm.interface_scenes_again || gxm.interface_layer_frames || gxm.interface_display_frames ||
				gxm.interface_full_frames)
				log_line("gxm: Sharp interface: %u of %u frames on the layer, %u on the display buffer, %u at 100%% (no split); "
					"%.2f interface scenes begun again/frame", gxm.interface_layer_frames, frames,
					gxm.interface_display_frames, gxm.interface_full_frames, (double)gxm.interface_scenes_again / frames);
			gxm.interface_scenes_again = 0;
			gxm.interface_layer_frames = gxm.interface_display_frames = gxm.interface_full_frames = 0;
			memset(present_step_us, 0, sizeof(present_step_us));
			gxm_scene_splits = 0;
			{
				char line[400];
				int length = 0;
				unsigned int slot;

				for (slot = 0; slot < 128 && length < 300; slot++)
				{
					if (!scene_histogram[slot])
						continue;
					if (slot < 64 && slot <= gxm.target_count)
						length += snprintf(line + length, sizeof(line) - length, " %ux%u:%.1f",
							gxm.targets[slot - 1].width, gxm.targets[slot - 1].height, (double)scene_histogram[slot] / frames);
					else if (slot >= 64 && slot - 64 <= gxm.target_count && slot > 64)
						length += snprintf(line + length, sizeof(line) - length, " depth%ux%u:%.1f",
							gxm.targets[slot - 65].width, gxm.targets[slot - 65].height, (double)scene_histogram[slot] / frames);
					scene_histogram[slot] = 0;
				}
				log_line("gxm: scenes/frame by target:%s; begin/end CPU: main %.2f ms/frame, others %.2f ms/frame", line,
					scene_switch_us[0] / 1000.0 / frames, scene_switch_us[1] / 1000.0 / frames);
				scene_switch_us[0] = scene_switch_us[1] = 0;
			}
			waited = 0;
			frames = 0;
			started = 0;
			gxm_scene_count = 0;
			gxm.ring_offset_peak = 0;
			worker_ring_offset_peak = 0;
		}
	}
	/* this frame's visibility counts are known once its notification is */
	gxm.visibility_game_frame[gxm.worker_ring_index] = gxm.visibility_next_game_frame;
	__atomic_store_n(&gxm.visibility_frame[gxm.worker_ring_index], gxm.frame, __ATOMIC_RELEASE);
	/* the worker's next frame goes to its next ring */
	gxm.worker_ring_index = (gxm.worker_ring_index + 1) % RING_COUNT;
	gxm.worker_ring_offset = 0;
	if (gxm.visibility.base)
	{
		/* its visibility buffer, last counted into four frames ago (the GPU
		is done with it: above), starts at zero again - the slots used */
		unsigned int ring = gxm.worker_ring_index, used = gxm.visibility_slots_used[ring], core;

		gxm.visibility_frame[ring] = 0;
		if (used)
			for (core = 0; core < VISIBILITY_CORES; core++)
				memset(visibility_buffer(ring) + core * (VISIBILITY_CORE_STRIDE / 4), 0, (used + 1) * 4);
		gxm.visibility_slots_used[ring] = 0;
	}
}

const void *vgxm_target_pixels(unsigned long color_target, unsigned long *pitch, unsigned long *width,
	unsigned long *height)
{
	struct target *target;

	if (!gxm.ready || !color_target || color_target > gxm.target_count)
		return NULL;
	target = &gxm.targets[color_target - 1];
	if (target->depth)
		return NULL;
	/* (a scaled target, HALO_RENDER_SCALE: its own, smaller size; the
	dynamic resolution's rectangle of it) */
	*width = target->rect_width ? target->rect_width : target->width;
	*height = target->rect_height ? target->rect_height : target->height;
	if (gxm.in_scene)
	{
		sceGxmEndScene(gxm.context, NULL, NULL);
		gxm.in_scene = 0;
	}
	sceGxmFinish(gxm.context);
	*pitch = target->stride * 4;
	return target->memory.base;
}
