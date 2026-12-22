/*
RASTERIZER_LIGHTS.C

symbols in this file:
00170840 0030:
	_screenshot_in_progress (0000)
00170870 0040:
	_lens_flare_parameters_get (0000)
001708B0 00f0:
	_lens_flare_occlusion_test_results_get (0000)
001709A0 0030:
	_rasterizer_lights_reset_for_new_map (0000)
001709D0 0130:
	_rasterizer_lights_begin_for_new_frame (0000)
00170B00 0010:
	_rasterizer_lights_begin (0000)
00170B10 0150:
	_rasterizer_light_submit (0000)
00170C60 0010:
	_rasterizer_lights_end (0000)
00170C70 0250:
	_lens_flare_evaluate_corona_rotation_function (0000)
00170EC0 0290:
	_rasterizer_lens_flare_submit (0000)
00171150 0190:
	_rasterizer_lens_flare_submit_for_cluster (0000)
001712E0 0190:
	_rasterizer_lens_flares_submit_occlusion_tests (0000)
00171470 08c0:
	_rasterizer_lens_flares_draw (0000)
0029E6A4 003f:
	??_C@_0DP@MMPMMAFC@lens_flare_index?$DO?$DN0?5?$CG?$CG?5lens_flar@ (0000)
0029E6E4 002e:
	??_C@_0CO@MGBADAON@c?3?2halo?2SOURCE?2rasterizer?2raster@ (0000)
0029E718 0063:
	??_C@_0GD@JPCGFHAO@lens_flare_parameters?9?$DOlight_ind@ (0000)
0029E780 0082:
	??_C@_0IC@IBFAKJOH@structure_lens_flare_index?$DO?$DN0?5?$CG?$CG@ (0000)
0029E804 0016:
	??_C@_0BG@JFBJFIEK@lens_flare_parameters?$AA@ (0000)
0029E81C 002e:
	??_C@_0CO@FCEOCGFK@?$CD?$CD?$CD?5ERROR?5too?5many?5lights?5submit@ (0000)
0029E84C 003f:
	??_C@_0DP@CJDDDBGK@parameters?9?$DOcolor?4blue?5?$DO?$DN0?40f?5?$CG?$CG@ (0000)
0029E88C 003f:
	??_C@_0DP@IFBCMKNP@parameters?9?$DOcolor?4green?$DO?$DN0?40f?5?$CG?$CG@ (0000)
0029E8CC 003d:
	??_C@_0DN@IFBOCEFD@parameters?9?$DOcolor?4red?5?$DO?$DN0?40f?5?$CG?$CG?5@ (0000)
0029E90C 003a:
	??_C@_0DK@NODNGFKL@?$CD?$CD?$CD?5ERROR?5unsupported?5lens?5flare@ (0000)
0029E948 0032:
	??_C@_0DC@BJJPKDMH@?$CD?$CD?$CD?5ERROR?5too?5many?5lens?5flares?5s@ (0000)
0029E980 004d:
	??_C@_0EN@OMGAKMEG@parameters?9?$DOlight_index?$DO?$DN0?5?$CG?$CG?5pa@ (0000)
0029E9D0 0065:
	??_C@_0GF@CKCJNIMD@structure_lens_flare_index?$DO?$DN0?5?$CG?$CG@ (0000)
0029EA38 005b:
	??_C@_0FL@ECFOOILG@parameters?9?$DOlens_flare_index?$DO?$DN0?5@ (0000)
0029EA98 006b:
	??_C@_0GL@HCLLBKGN@?$CIparameters?9?$DOcompressed_window_i@ (0000)
0029EB04 0017:
	??_C@_0BH@FDNIDAHL@parameters?9?$DOdefinition?$AA@ (0000)
0029EB1C 003c:
	??_C@_0DM@DJHNIOGP@?$CD?$CD?$CD?5ERROR?5unsupported?5lens?5flare@ (0000)
0029EB58 003b:
	??_C@_0DL@EPCOBKHO@animation_color?4blue?5?$DO?$DN0?40f?5?$CG?$CG?5a@ (0000)
0029EB94 003b:
	??_C@_0DL@CLPEFPIB@animation_color?4green?$DO?$DN0?40f?5?$CG?$CG?5a@ (0000)
0029EBD0 0039:
	??_C@_0DJ@NIJDHHFP@animation_color?4red?5?$DO?$DN0?40f?5?$CG?$CG?5an@ (0000)
0029EC0C 003b:
	??_C@_0DL@HIJLAENC@animation_color?4alpha?$DO?$DN0?40f?5?$CG?$CG?5a@ (0000)
0029EC48 0023:
	??_C@_0CD@LGKNCBJE@reflection?9?$DOanimation_period?$CB?$DN0?4@ (0000)
0029EC6C 0004:
	__real@42652ee1 (0000)
00466B80 51725:
	_bss_00466b80 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "bitmaps/bitmaps.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "math/periodic_functions.h"
#include "objects/widgets/widget_types.h"
#include "render.h"
#include "render/render_cameras_internal.h" /* port: render_frustum_sphere_visible */
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "rasterizer_widgets.h"
#include "rasterizer.h"
#include "rasterizer_lights.h"
#include "rasterizer_geometry.h"
#include "rasterizer_geometry_compression.h"
#include "rasterizer_console_vars.h"
#include "objects/widgets/widget_types.h"
#include "main/main.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
#include "main/main.h"
#endif

/* ---------- constants */

enum
{
	_rasterizer_target_render_primary = 0
};

enum
{
	_rasterizer_statistics_mode_none = 0,
	_rasterizer_statistics_mode_framerate,
	_rasterizer_statistics_mode_geometry
};

enum
{
	_lens_flare_first_person_weapon_flag = FLAG(7),
	_lens_flare_window_index_mask = ~_lens_flare_first_person_weapon_flag
};

enum
{
	_lens_flare_dynamic_light_flag = FLAG(15),
	_lens_flare_dynamic_light_index_mask = FLAG(15)-1
};

enum
{
	_lens_flare_corona_rotation_function_none = 0,
	_lens_flare_corona_rotation_function_eye_in_light_space,
	_lens_flare_corona_rotation_function_light_in_eye_space,
	_lens_flare_corona_rotation_function_eye_to_light_in_light_space,
	_lens_flare_corona_rotation_function_eye_to_light_in_eye_space,
	NUMBER_OF_LENS_FLARE_CORONA_ROTATION_FUNCTIONS
};

enum
{
	_lens_flare_occlusion_offset_direction_toward_viewer = 0,
	_lens_flare_occlusion_offset_direction_marker_forward,
	_lens_flare_occlusion_offset_direction_none,
	NUMBER_OF_LENS_FLARE_OCCLUSION_OFFSET_DIRECTIONS
};

enum
{
	_widget_type_internal_occlusion_test = 6
};

enum
{
	_lens_flare_reflection_scale_function_none = 0,
	_lens_flare_reflection_scale_function_light_direction,
	_lens_flare_reflection_scale_function_light_to_camera,
	_lens_flare_reflection_scale_function_camera_direction,
	NUMBER_OF_LENS_FLARE_REFLECTION_SCALE_FUNCTIONS
};

enum
{
	_lens_flare_reflection_rotate_from_center_of_screen_bit = 0,
	_lens_flare_reflection_radius_not_scaled_by_distance_bit,
	_lens_flare_reflection_radius_scaled_by_occlusion_bit,
	_lens_flare_reflection_zbuffer_bit,
	NUMBER_OF_LENS_FLARE_REFLECTION_FLAGS
};

enum
{
	_lens_flare_reflection_animation_color_interpolate_in_hsv_bit = 0,
	_lens_flare_reflection_animation_color_interpolate_along_farthest_hue_path_bit,
	NUMBER_OF_LENS_FLARE_REFLECTION_ANIMATION_FLAGS
};

enum
{
	_lens_flare_sun_bit = 0,
	NUMBER_OF_LENS_FLARE_DEFINITION_FLAGS
};

enum
{
	_periodic_function_one = 0,
	_periodic_function_zero
};

enum
{
	RASTERIZER_STENCIL_MODE_NONE = 0,
	RASTERIZER_STENCIL_MODE_REJECT = 2
};

/* ---------- macros */

#define LENS_FLARE_LIGHT_COLOR_ALPHA(color) ((color)>>24)
#define LENS_FLARE_LIGHT_COLOR_ALPHA_MASK 0xff000000

#define LENS_FLARE_DEFINITION_TAG 'lens'
#define lens_flare_definition_get(index) ((struct lens_flare_definition *)tag_get(LENS_FLARE_DEFINITION_TAG, (index)))

/* ---------- structures */

struct lens_flare_definition
{
	real falloff_angle;
	real cutoff_angle;
	real runtime_cosine_falloff_angle;
	real runtime_cosine_cutoff_angle;
	real occlusion_radius;
	short occlusion_offset_direction;
	word pad16;
	real near_fade_distance;
	real far_fade_distance;
	struct tag_reference primary_map;
	word flags;
	word pad32;
	byte reserved34[0x4C];
	short corona_rotation_function;
	word pad82;
	real corona_rotation_function_scale;
	byte reserved88[0x18];
	real_vector2d corona_radius_scale;
	byte reservedA8[0x1C];
	struct tag_block reflections;
	byte reservedD0[0x20];
};

struct lens_flare_reflection
{
	word flags;
	short type;
	short bitmap_index;
	word pad06;
	byte reserved08[0x14];
	real offset;
	real rotation_offset;
	byte reserved24[0x4];
	real radius_lower_bounds;
	real radius_upper_bounds;
	short radius_scale_function;
	word pad32;
	real brightness_lower_bounds;
	real brightness_upper_bounds;
	short brightness_scale_function;
	word pad3E;
	real_argb_color tint_color;
	real_argb_color animation_color_lower_bound;
	real_argb_color animation_color_upper_bound;
	word animation_flags;
	short animation_function;
	real animation_period;
	real animation_phase;
	byte reserved7C[0x4];
};

typedef char verify_lens_flare_definition_size[
	sizeof(struct lens_flare_definition) == 0xF0 ? 1 : -1];
typedef char verify_lens_flare_reflection_size[
	sizeof(struct lens_flare_reflection) == 0x80 ? 1 : -1];

struct structure_bsp
{
	byte reserved000[0x11C];
	struct tag_block lens_flares;
	struct tag_block lens_flare_markers;
	struct tag_block clusters;
};

struct structure_cluster
{
	byte reserved00[0x40];
	word first_lens_flare_marker_index;
	word lens_flare_marker_count;
	byte reserved44[0x24];
};

struct structure_lens_flare
{
	struct tag_reference lens_flare;
};

struct structure_lens_flare_marker
{
	real_point3d position;
	char i_direction;
	char j_direction;
	char k_direction;
	byte lens_flare_index;
};

struct lens_flare_occlusion_test_results
{
	short light_identifier;
	byte data[MAXIMUM_LENS_FLARES_PER_LIGHT][MAXIMUM_WINDOWS];
};

struct rasterizer_lens_flare_submit_parameters
{
	struct lens_flare_definition *definition;
	real_point3d position;
	unsigned long compressed_direction;
	unsigned long compressed_up;
	unsigned long compressed_light_color;
	short light_identifier;
	short light_index;
	short lens_flare_index;
	byte compressed_window_index;
	byte compressed_light_scale;
	long internal__occlusion_pixels;
};

typedef char verify_structure_cluster_size[
	sizeof(struct structure_cluster) == 0x68 ? 1 : -1];
typedef char verify_structure_cluster_lens_flare_marker_count_offset[
	offsetof(
		struct structure_cluster,
		lens_flare_marker_count) == 0x42 ? 1 : -1];
typedef char verify_structure_lens_flare_marker_size[
	sizeof(struct structure_lens_flare_marker) == 0x10 ? 1 : -1];
typedef char verify_lens_flare_definition_far_fade_distance_offset[
	offsetof(
		struct lens_flare_definition,
		far_fade_distance) == 0x1C ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_rasterizer_light_submit_parameters_size[
	sizeof(struct rasterizer_light_submit_parameters) == 0x38 ? 1 : -1];
#endif
typedef char verify_rasterizer_lights_frame_statistics_dynamic_light_count_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		dynamic_light_count) == 0x148 ? 1 : -1];
typedef char verify_rasterizer_lights_frame_statistics_lens_flare_count_offset[
	offsetof(
		struct rasterizer_frame_statistics_globals,
		lens_flare_count) == 0x14C ? 1 : -1];

/* ---------- prototypes */

static boolean screenshot_in_progress(
	void);
static struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters_get(
	short lens_flare_index);
static byte *lens_flare_occlusion_test_results_get(
	struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters);
static real lens_flare_evaluate_corona_rotation_function(
	short corona_rotation_function,
	struct rasterizer_lens_flare_submit_parameters const *lens_flare_parameters);
static void lens_flare_data_error(
	char const *problem);

/* ---------- globals */

/* port: the lights one view draws in a frame (MAXIMUM_LIGHTS_PER_WINDOW,
512 on the desktop builds, not the Xbox's 128). It was the 7,200 byte stand-in
of halo_linker_common.c, the Xbox's size, so a frame with more lights than
that held (about 128 on 32-bit builds, 224 on 64-bit ones) wrote over the
globals after it (scenario_globals among them): Windows x64 crash reports on
0.8.0d, on a big Custom Edition map. It is defined here, at its real size. */
struct rasterizer_lights rasterizer_lights = {0};

/* port: the rows of the queued lens flares' and the BSP markers' occlusion
results (local_lens_flare_occlusion_test_results2): the queued flares'
first, then a row for each marker. A marker's row goes into a short, so no
more than SHORT_MAX+1 rows are ever reached (rasterizer_lens_flare_submit_for_cluster
stops there); the Xbox's array had MAXIMUM_LENS_FLARE_MARKERS_PER_STRUCTURE
of them, half never used. A console that plays only the Xbox's maps
(HALO_CONSOLE_XBOX_MAP_SIZES) holds 8,192: the most markers in a retail or
Halo CE+ map's BSP is d40's 4,616 */
enum
{
#ifdef HALO_CONSOLE_XBOX_MAP_SIZES
	LENS_FLARE_OCCLUSION_RESULT_ROWS = 8192,
#else
	LENS_FLARE_OCCLUSION_RESULT_ROWS = SHORT_MAX+1,
#endif
};

static struct lens_flare_occlusion_test_results local_lens_flare_occlusion_test_results[MAXIMUM_LIGHTS_PER_MAP] = {0};
static byte local_lens_flare_occlusion_test_results2[LENS_FLARE_OCCLUSION_RESULT_ROWS][MAXIMUM_WINDOWS];
static struct rasterizer_lens_flare_submit_parameters local_lens_flare_parameters[MAXIMUM_LENS_FLARES_PER_FRAME] = {0};

#ifdef HALO_CONSOLE_RENDER_CACHES
/* port: a BSP lens flare marker's compressed direction and up vectors and its
definition, the structure's own data, kept by marker index once made
(rasterizer_lens_flare_submit_for_cluster) instead of made again every frame
for every marker in view: a perpendicular, two normalizations, two
compressions (six floors) and a tag lookup each, about 900 markers a frame in
a10's corridors. 4,096 rows by the index's low bits (a map with more markers
than that shares rows; a row holds the index it was made for), forgotten
with the BSP (lens_flare_markers_follow_structure_bsp): 64 KB on a
32-bit console, 96 KB on 64 bits. HALO_LENS_FLARE_MARKER_VERIFY=1 makes every
marker's anew and compares (platform_log). From Lord BirchWood's Vita port */
enum
{
	LENS_FLARE_MARKER_CACHE_ROWS = 4096,
};

struct lens_flare_marker_cache_row
{
	/* the marker's index plus one, 0 for none */
	unsigned int key;
	/* (compress_real_vector3d_to_int32_clamp's 32 bits) */
	unsigned int compressed_direction;
	unsigned int compressed_up;
	struct lens_flare_definition *definition;
};

static struct lens_flare_marker_cache_row lens_flare_marker_cache[LENS_FLARE_MARKER_CACHE_ROWS];
#endif
static long local_lens_flare_count = 0;
/* port: the structure BSP the BSP markers' state was last drawn in
(lens_flare_markers_follow_structure_bsp) */
static short lens_flare_markers_structure_bsp_index = NONE;
extern short global_screenshot_count;

#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
/* port: each lens flare's visibility test in a slot of its own.

The Xbox read a flare's test back at the start of the next frame, waiting
for it, from the slot of the flare's index in the frame's list. The list read
was the one tested, so the index named the same flare. Here a slot's count
comes back a frame or more after its test (the GPU's), and by then the index
is often another flare's: one came into view or went out, the clusters were
seen in another order. A flare in the open read another's 0 and went out, and
one behind a wall read another's count and shone through it.

So a flare (where its result is kept, its light's identifier, its window and
whether it is tested in the first-person weapon's view) keeps a slot while it
is tested, and its count is taken only once it is of a test of its own in
that slot (the device numbers its tests: d3d8_visibility_test_number). Until
then the flare is left as it was. The count is divided by the pixels of that
test, not this frame's. Based on work by goatbutt and the OpenH1 team. */
enum
{
	/* the slots: all but 0xfff, the transparent geometry's counter
	(rasterizer_xbox_transparent_geometry.c) */
	LENS_FLARE_TEST_SLOTS = 0xfff,
	LENS_FLARE_TEST_BUCKETS = 4096,
	/* the latest tests of a slot whose pixels are kept (counts come back
	within a few frames) */
	LENS_FLARE_TEST_HISTORY = 8,
	/* the frames a slot not tested stays its flare's (one out of view for a
	moment comes back to its own) before another may take it */
	LENS_FLARE_TEST_IDLE_FRAMES = 30
};

struct lens_flare_test_slot
{
	boolean owned;
	short identifier;
	unsigned long long key;
	/* the next slot of its bucket, plus one (0: none) */
	short next;
	/* the frame it was last given out in */
	unsigned long frame;
	/* its flare's first test in it (0: none yet) */
	unsigned long first_test;
	unsigned long tests[LENS_FLARE_TEST_HISTORY];
	long pixels[LENS_FLARE_TEST_HISTORY];
};

static struct lens_flare_test_slot lens_flare_test_slots[LENS_FLARE_TEST_SLOTS];
/* each bucket's first slot, plus one (0: none) */
static short lens_flare_test_buckets[LENS_FLARE_TEST_BUCKETS];
static short lens_flare_test_cursor = 0;
static unsigned long lens_flare_test_frame = 0;
/* the frame's flares' slots (NONE: none) and their tests' numbers (0: none) */
static short local_lens_flare_test_slots[MAXIMUM_LENS_FLARES_PER_FRAME];
static unsigned long local_lens_flare_tests[MAXIMUM_LENS_FLARES_PER_FRAME];

/* the number of the last visibility test the device ended (0: none yet;
never 0 after), port/linux/src/d3d8_gl.c */
unsigned long d3d8_visibility_test_number(void);
#endif

/* ---------- private code */

/* port: a map's BSP lens flare marker past what the BSP has; said once */
static void lens_flare_data_error(
	char const *problem)
{
	static boolean reported= FALSE;

	if (!reported)
	{
		error(_error_silent, "### ERROR a BSP lens flare marker has a bad %s index; it is skipped", problem);
		reported= TRUE;
	}

	return;
}

static boolean screenshot_in_progress(
	void)
{
	return global_screenshot_count>1 || (global_screenshot_count==1 && global_screenshot_size>1);
}

#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
/* port: a flare's test as the slots know it (above): where its occlusion
result is kept, its window and whether it is tested in the first-person
weapon's view (its light's identifier aside) */
static unsigned long long lens_flare_test_key(
	struct rasterizer_lens_flare_submit_parameters const *parameters)
{
	unsigned long long window = parameters->compressed_window_index & _lens_flare_window_index_mask;
	unsigned long long first_person = (parameters->compressed_window_index & _lens_flare_first_person_weapon_flag) != 0;
	unsigned long long location;

	if (parameters->light_index & _lens_flare_dynamic_light_flag)
	{
		location = (((unsigned long long)(parameters->light_index & _lens_flare_dynamic_light_index_mask) << 16) |
			(unsigned short)parameters->lens_flare_index) * 2 + 1;
	}
	else
	{
		location = ((unsigned long long)(unsigned short)parameters->light_index * MAXIMUM_LENS_FLARES_PER_LIGHT +
			(unsigned short)parameters->lens_flare_index) * 2;
	}

	return (location * MAXIMUM_WINDOWS + window) * 2 + first_person;
}

static long lens_flare_test_bucket(
	unsigned long long key)
{
	return (long)((((key ^ (key >> 32)) * 2654435761UL) & 0xffffffffUL) >> 20) & (LENS_FLARE_TEST_BUCKETS - 1);
}

/* port: the flare's slot, given it if it has none: in turn, one not given
out for LENS_FLARE_TEST_IDLE_FRAMES, or failing that any not given out this
frame (NONE: every slot was given out this frame) */
static short lens_flare_test_slot_take(
	unsigned long long key,
	short identifier,
	unsigned long frame)
{
	long bucket = lens_flare_test_bucket(key);
	short slot_index = NONE;
	short index;
	short pass;
	struct lens_flare_test_slot *slot;

	for (index = lens_flare_test_buckets[bucket]; index; index = lens_flare_test_slots[index - 1].next)
	{
		slot = &lens_flare_test_slots[index - 1];
		if (slot->key == key && slot->identifier == identifier)
		{
			slot->frame = frame;
			return (short)(index - 1);
		}
	}

	for (pass = 0; pass < 2 && slot_index == NONE; pass++)
	{
		for (index = 0; index < LENS_FLARE_TEST_SLOTS; index++)
		{
			short candidate = lens_flare_test_cursor;

			lens_flare_test_cursor = (short)((lens_flare_test_cursor + 1) % LENS_FLARE_TEST_SLOTS);
			slot = &lens_flare_test_slots[candidate];
			if (!slot->owned || (pass == 0 ? frame - slot->frame > LENS_FLARE_TEST_IDLE_FRAMES : slot->frame != frame))
			{
				slot_index = candidate;
				break;
			}
		}
	}
	if (slot_index == NONE)
		return NONE;

	slot = &lens_flare_test_slots[slot_index];
	if (slot->owned)
	{
		short *link = &lens_flare_test_buckets[lens_flare_test_bucket(slot->key)];

		while (*link && *link != slot_index + 1)
			link = &lens_flare_test_slots[*link - 1].next;
		if (*link)
			*link = slot->next;
	}
	memset(slot, 0, sizeof(*slot));
	slot->owned = TRUE;
	slot->key = key;
	slot->identifier = identifier;
	slot->frame = frame;
	slot->next = lens_flare_test_buckets[bucket];
	lens_flare_test_buckets[bucket] = (short)(slot_index + 1);

	return slot_index;
}

/* port: a test of the slot's flare made (test: its number; 0, none: the
device made none), of so many pixels */
static void lens_flare_test_slot_tested(
	short slot_index,
	unsigned long test,
	long pixels)
{
	struct lens_flare_test_slot *slot = &lens_flare_test_slots[slot_index];

	if (test)
	{
		if (!slot->first_test)
			slot->first_test = test;
		slot->tests[test % LENS_FLARE_TEST_HISTORY] = test;
		slot->pixels[test % LENS_FLARE_TEST_HISTORY] = pixels;
	}

	return;
}

/* port: the slot's count, if it is of a test of the slot's own flare (FALSE:
none of its own has come back yet), and the pixels of that test where they
are kept (occlusion_pixels is left as it is otherwise) */
static boolean lens_flare_test_slot_count(
	short slot_index,
	long *visible_pixels,
	long *occlusion_pixels)
{
	struct lens_flare_test_slot *slot = &lens_flare_test_slots[slot_index];
	unsigned long test;
	long count = rasterizer_widget_port_occlusion_test_count(slot_index, &test);

	/* (the numbers wrap at 2^32: a test at or after the flare's first) */
	if (!slot->first_test || !test || (((test - slot->first_test) & 0xffffffffUL) & 0x80000000UL))
		return FALSE;
	/* (the next counts are compared with this one, so that a flare in view
	for longer than half the numbers, hours, never seems to go back in time) */
	slot->first_test = test;
	*visible_pixels = count;
	if (slot->tests[test % LENS_FLARE_TEST_HISTORY] == test && slot->pixels[test % LENS_FLARE_TEST_HISTORY] > 0)
		*occlusion_pixels = slot->pixels[test % LENS_FLARE_TEST_HISTORY];

	return TRUE;
}
#endif

static struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters_get(
	short lens_flare_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		67,
		lens_flare_index>=0 && lens_flare_index<local_lens_flare_count);

	return &local_lens_flare_parameters[lens_flare_index];
}

static byte *lens_flare_occlusion_test_results_get(
	struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters)
{
	word light_index;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		76,
		lens_flare_parameters);

	light_index= lens_flare_parameters->light_index;

	if (light_index & _lens_flare_dynamic_light_flag)
	{
		long window_index= lens_flare_parameters->compressed_window_index & _lens_flare_window_index_mask;
		long structure_lens_flare_index= ((light_index & _lens_flare_dynamic_light_index_mask)<<16) |
			lens_flare_parameters->lens_flare_index;

		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
			87,
			window_index>=0 && window_index<MAXIMUM_WINDOWS);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
			88,
			structure_lens_flare_index>=0 && structure_lens_flare_index<LENS_FLARE_OCCLUSION_RESULT_ROWS);

		return &local_lens_flare_occlusion_test_results2[structure_lens_flare_index][window_index];
	}

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		94,
		lens_flare_parameters->light_index>=0 && lens_flare_parameters->light_index<MAXIMUM_LIGHTS_PER_MAP);

	return &local_lens_flare_occlusion_test_results[lens_flare_parameters->light_index].
		data[lens_flare_parameters->lens_flare_index]
		[lens_flare_parameters->compressed_window_index & _lens_flare_window_index_mask];
}

static real lens_flare_evaluate_corona_rotation_function(
	short corona_rotation_function,
	struct rasterizer_lens_flare_submit_parameters const *lens_flare_parameters)
{
	real cosine = 1.0f;
	real sine = 0.0f;
	real rotation = 0.0f;
	real_vector3d direction;
	real_vector3d offset;

#line 118 "c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c"
	assert(lens_flare_parameters);

	direction = uncompress_int32_to_real_vector3d(lens_flare_parameters->compressed_direction);

	switch (corona_rotation_function)
	{
		case _lens_flare_corona_rotation_function_none:
			break;

		case _lens_flare_corona_rotation_function_eye_in_light_space:
		{
			real_vector3d plane;

			cross_product3d(&direction, &global_window_parameters.frustum.view_to_world.forward, &plane);
			cross_product3d(&plane, &direction, &plane);
			offset.i = global_window_parameters.camera.forward.i;
			offset.j = global_window_parameters.camera.forward.j;
			offset.k = global_window_parameters.camera.forward.k;
			sine = dot_product3d(&plane, &offset);
			cosine = -dot_product3d(&direction, &offset);
			break;
		}

		case _lens_flare_corona_rotation_function_light_in_eye_space:
			offset.i = -direction.i;
			offset.j = -direction.j;
			offset.k = -direction.k;
			sine = dot_product3d(&global_window_parameters.frustum.view_to_world.forward, &offset);
			cosine = -dot_product3d(&global_window_parameters.frustum.view_to_world.up, &offset);
			break;

		case _lens_flare_corona_rotation_function_eye_to_light_in_light_space:
		{
			real_vector3d plane;

			cross_product3d(&direction, &global_window_parameters.frustum.view_to_world.forward, &plane);
			cross_product3d(&plane, &direction, &plane);
			vector_from_points3d(
				&global_window_parameters.camera.position,
				&lens_flare_parameters->position,
				&offset);
			sine = dot_product3d(&plane, &offset);
			cosine = -dot_product3d(&direction, &offset);
			break;
		}

		case _lens_flare_corona_rotation_function_eye_to_light_in_eye_space:
			vector_from_points3d(
				&global_window_parameters.camera.position,
				&lens_flare_parameters->position,
				&offset);
			sine = dot_product3d(&global_window_parameters.frustum.view_to_world.forward, &offset);
			cosine = -dot_product3d(&global_window_parameters.frustum.view_to_world.up, &offset);
			break;

		default:
#line 151 "c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c"
			vassert(FALSE, "### ERROR unsupported lens flare corona rotation function");
			break;
	}

	if (corona_rotation_function != _lens_flare_corona_rotation_function_none && sine != 0.0f)
	{
		rotation = (real)atan2(sine, cosine)*(1.0f/(2.0f*_pi));
	}

	return rotation;
}

/* ---------- public code */

void rasterizer_lights_reset_for_new_map(
	void)
{
	memset(
		local_lens_flare_occlusion_test_results,
		0,
		sizeof(local_lens_flare_occlusion_test_results));
	memset(local_lens_flare_occlusion_test_results2, 0, sizeof(local_lens_flare_occlusion_test_results2));
	local_lens_flare_count = 0;
	/* port: (whichever BSP the new map starts in is new to its markers) */
	lens_flare_markers_structure_bsp_index = NONE;
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
	/* port: (the slots: a new map's flares are other flares) */
	memset(lens_flare_test_slots, 0, sizeof(lens_flare_test_slots));
	memset(lens_flare_test_buckets, 0, sizeof(lens_flare_test_buckets));
	lens_flare_test_cursor = 0;
#endif

	return;
}

void rasterizer_lens_flare_submit(
	struct rasterizer_lens_flare_submit_parameters const *parameters)
{
	static boolean warned = FALSE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		266,
		parameters);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		267,
		parameters->definition);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		268,
		(parameters->compressed_window_index&_lens_flare_window_index_mask)==global_window_parameters.window_index);

	if (rasterizer_debug_options.draw_lens_flares && !screenshot_in_progress() &&
		global_window_parameters.rasterizer_target==_rasterizer_target_render_primary)
	{
		if (local_lens_flare_count<MAXIMUM_LENS_FLARES_PER_FRAME)
		{
			real_vector3d camera_offset;
			real camera_distance;

			vector_from_points3d(
				&global_window_parameters.camera.position,
				&parameters->position,
				&camera_offset);
			camera_distance= dot_product3d(&global_window_parameters.camera.forward, &camera_offset);

			/* port: none out of view either (behind the camera, off the
			screen): its occlusion test would count no pixels, so it would not
			be drawn, and a level of many lights (Halo PC's maps) tested
			hundreds a frame, each a draw of its own (the sphere takes in the
			test's offset point and size, rasterizer_lens_flares_submit_occlusion_tests) */
			if ((parameters->definition->far_fade_distance==0.0f ||
				camera_distance<parameters->definition->far_fade_distance) &&
				(parameters->compressed_light_color&LENS_FLARE_LIGHT_COLOR_ALPHA_MASK)>0 &&
				render_frustum_sphere_visible(&global_window_parameters.frustum, &parameters->position,
					3.0f * parameters->definition->occlusion_radius))
			{
				struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters=
					lens_flare_parameters_get((short)local_lens_flare_count++);

				memcpy(lens_flare_parameters, parameters, sizeof(*lens_flare_parameters));
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
				/* port: (no test yet: rasterizer_lens_flares_submit_occlusion_tests) */
				local_lens_flare_test_slots[local_lens_flare_count-1]= NONE;
				local_lens_flare_tests[local_lens_flare_count-1]= 0;
#endif

				if (parameters->light_identifier==NONE)
				{
					if (parameters->light_index==NONE)
					{
						lens_flare_parameters->light_index= _lens_flare_dynamic_light_flag;

						match_assert(
							"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
							310,
							parameters->lens_flare_index>=0 && parameters->lens_flare_index<MAXIMUM_QUEUED_LENS_FLARES);
					}
					else
					{
						long structure_lens_flare_index= (parameters->light_index<<16)|parameters->lens_flare_index;

						match_assert(
							"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
							321,
							structure_lens_flare_index>=0 && structure_lens_flare_index<MAXIMUM_LENS_FLARE_MARKERS_PER_STRUCTURE);

						lens_flare_parameters->lens_flare_index= (short)(structure_lens_flare_index+MAXIMUM_QUEUED_LENS_FLARES);
						lens_flare_parameters->light_index= (short)((structure_lens_flare_index>>16)|(short)_lens_flare_dynamic_light_flag);
					}
				}
				else
				{
					struct lens_flare_occlusion_test_results *occlusion_test_results=
						&local_lens_flare_occlusion_test_results[lens_flare_parameters->light_index];

					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
						338,
						parameters->light_index>=0 && parameters->light_index<MAXIMUM_LIGHTS_PER_MAP);

					if (parameters->light_identifier!=occlusion_test_results->light_identifier)
					{
						memset(occlusion_test_results->data, 0, sizeof(occlusion_test_results->data));
						occlusion_test_results->light_identifier= lens_flare_parameters->light_identifier;
					}
				}

				if (rasterizer_debug_options.statistics_mode==_rasterizer_statistics_mode_geometry)
				{
					rasterizer_frame_statistics.lens_flare_count++;
				}
			}
		}
		else
		{
			if (!warned)
			{
				error(2, "### ERROR too many lens flares submitted to frame");
				warned= TRUE;
			}
		}
	}

	return;
}

/* port: what the BSP's lens flare markers hold from frame to frame is
theirs by their index in the structure BSP: how visible each was last seen,
and (where the visibility tests come back frames late) the test slot each
was given. A BSP switched to has other markers at those indices, which
would start from the old BSP's: one lit there could be drawn through a wall
of the new BSP until its own tests came back. So when the frame starts in
another BSP than the last one drawn, all of that is dropped and the markers
start unseen, as on a new map. (Where a test is waited for, as on the
Xbox, a marker's visibility is its own from its first frame; only the
consoles' cache of the markers' vectors goes there.) Checked once the last
frame's tests are read (rasterizer_lights_begin_for_new_frame), so that
nothing of the old BSP's is written after it */
static void lens_flare_markers_follow_structure_bsp(
	void)
{
	if (lens_flare_markers_structure_bsp_index == global_structure_bsp_index)
		return;
	lens_flare_markers_structure_bsp_index = global_structure_bsp_index;
#ifdef HALO_CONSOLE_RENDER_CACHES
	memset(lens_flare_marker_cache, 0, sizeof(lens_flare_marker_cache));
#endif
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
	memset(local_lens_flare_occlusion_test_results2, 0, sizeof(local_lens_flare_occlusion_test_results2));
	memset(lens_flare_test_slots, 0, sizeof(lens_flare_test_slots));
	memset(lens_flare_test_buckets, 0, sizeof(lens_flare_test_buckets));
	lens_flare_test_cursor = 0;
#endif
}

void rasterizer_lights_begin_for_new_frame(
	void)
{
	rasterizer_profile_begin(_rasterizer_profile_lens_flare_occlusion_query);

	if (rasterizer_debug_options.draw_lens_flares && !screenshot_in_progress())
	{
		short lens_flare_index;

		for (lens_flare_index= 0; lens_flare_index<local_lens_flare_count; lens_flare_index++)
		{
			struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters= lens_flare_parameters_get(lens_flare_index);
			byte *occlusion_test_result= lens_flare_occlusion_test_results_get(lens_flare_parameters);
			byte latest_visibility;
			boolean counted= TRUE;

			if (lens_flare_parameters->internal__occlusion_pixels>0)
			{
#ifdef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
				long visible_pixels= rasterizer_widget_get_occlusion_test_result(lens_flare_index);
				long occlusion_pixels= lens_flare_parameters->internal__occlusion_pixels;
#else
				long visible_pixels= 0;
				long occlusion_pixels= lens_flare_parameters->internal__occlusion_pixels;
				short slot= local_lens_flare_test_slots[lens_flare_index];

				/* port: the count of the flare's own slot, once it is of the
				flare's own test (frames late: until then its visibility is
				left as it was). A test the device did not number (the tests
				turned off, which count 1) reads the slot's count as it is */
				if (slot==NONE)
				{
					counted= FALSE;
				}
				else if (local_lens_flare_tests[lens_flare_index])
				{
					counted= lens_flare_test_slot_count(slot, &visible_pixels, &occlusion_pixels);
				}
				else
				{
					visible_pixels= rasterizer_widget_get_occlusion_test_result(slot);
				}
#endif

				latest_visibility= counted ?
					(byte)MIN(255, (255*visible_pixels + (occlusion_pixels>>1))/occlusion_pixels) :
					0;
			}
			else
			{
				latest_visibility= 0;
			}

			if (!counted)
			{
				/* port: (left as it was) */
			}
			else if (!latest_visibility)
			{
				*occlusion_test_result= 0;
			}
			else
			{
				byte previous_visibility= *occlusion_test_result;

#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
				/* The native builds draw several frames per tick
				(port/linux/game/render_interpolation.c): move a quarter of the
				way up and half of the way down per 30 Hz tick, not per frame,
				at least a step a frame for as long as a tick's step would still
				move it. */
				real frame_ticks= main_get_seconds_elapsed()*TICKS_PER_SECOND;

				if (latest_visibility>previous_visibility)
				{
					long difference= latest_visibility - previous_visibility;

					if (difference>=4)
					{
						long step= (long)(difference*(1.f - (real)pow(0.75f, frame_ticks)) + 0.5f);

						*occlusion_test_result= (byte)(previous_visibility + PIN(step, 1, difference));
					}
				}
				else if (latest_visibility<previous_visibility)
				{
					long difference= previous_visibility - latest_visibility;
					long step= (long)(difference*(1.f - (real)pow(0.5f, frame_ticks)) + 0.5f);

					*occlusion_test_result= (byte)(previous_visibility - PIN(step, 1, difference));
				}
#else
				if (latest_visibility>previous_visibility)
				{
					*occlusion_test_result= (byte)((3*previous_visibility + latest_visibility)/4);
				}
				else if (latest_visibility<previous_visibility)
				{
					*occlusion_test_result= (byte)((previous_visibility + latest_visibility)/2);
				}
#endif
			}
		}

		local_lens_flare_count= 0;
	}
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
	/* port: (the slots' frames) */
	lens_flare_test_frame++;
#endif
	lens_flare_markers_follow_structure_bsp();

	rasterizer_profile_end(_rasterizer_profile_lens_flare_occlusion_query);

	return;
}

void rasterizer_lights_begin(
	void)
{
	rasterizer_lights.light_count = 0;

	return;
}

long rasterizer_light_submit(
	struct rasterizer_light_submit_parameters const *parameters)
{
	long light_index= NONE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		240,
		parameters);

	/* port: a light whose place, direction, reach or color is not a number
	(or is infinite) is not drawn. It is refused the way a light past the
	window's room is (NONE, which every caller handles), before the color
	checks below would stop the game over it. The passes over the level and
	the models would draw whatever it reaches with that color. A light with
	no transition was one (light_port_transition_fraction) */
	if (!valid_real(parameters->radius) ||
		!valid_real(parameters->position.x) || !valid_real(parameters->position.y) || !valid_real(parameters->position.z) ||
		!valid_real(parameters->forward.i) || !valid_real(parameters->forward.j) || !valid_real(parameters->forward.k) ||
		!valid_real(parameters->up.i) || !valid_real(parameters->up.j) || !valid_real(parameters->up.k) ||
		!valid_real(parameters->color.red) || !valid_real(parameters->color.green) || !valid_real(parameters->color.blue))
	{
		static long refused_lights= 0;

		if (refused_lights++ % 1000 == 0)
			error(_error_silent, "### ERROR a light that is not a number was submitted to the window (%ld refused so far)",
				refused_lights);
		return NONE;
	}
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		241,
		parameters->color.red >=0.0f && parameters->color.red <=1.0f);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		242,
		parameters->color.green>=0.0f && parameters->color.green<=1.0f);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
		243,
		parameters->color.blue >=0.0f && parameters->color.blue <=1.0f);

	if (rasterizer_lights.light_count<MAXIMUM_LIGHTS_PER_WINDOW)
	{
		light_index= rasterizer_lights.light_count++;
		rasterizer_lights.lights[light_index]= *parameters;

		if (rasterizer_debug_options.statistics_mode==_rasterizer_statistics_mode_geometry)
		{
			rasterizer_frame_statistics.dynamic_light_count++;
		}
	}
	else
	{
		/* port: said the first time and then once every 1,000, with how many
		so far: a scene with more lights than a view holds refused lights
		every frame, a line for each in the log. Those past the room are not
		drawn (NONE, which every caller handles) */
		static long refused_lights= 0;

		if (refused_lights++ % 1000 == 0)
		{
			error(2, "### ERROR too many lights submitted to window (%ld refused so far)",
				refused_lights);
		}
	}

	return light_index;
}

void rasterizer_lights_end(
	void)
{
	return;
}

#ifdef HALO_CONSOLE_RENDER_CACHES
void platform_log(const char *format, ...);

/* port: HALO_LENS_FLARE_MARKER_VERIFY=1, every marker's vectors and
definition made anew and compared with its row (lens_flare_marker_cache);
desktop only: a console has no environment */
static boolean lens_flare_marker_cache_verifying(
	void)
{
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	static int verify= -1;

	if (verify<0)
	{
		char const *setting= getenv("HALO_LENS_FLARE_MARKER_VERIFY");

		verify= setting && atoi(setting)!=0;
	}

	return verify>0;
#else
	return FALSE;
#endif
}

static void lens_flare_marker_cache_verify(
	struct lens_flare_marker_cache_row const *row,
	long marker_index,
	struct rasterizer_lens_flare_submit_parameters const *parameters)
{
	static unsigned long made= 0, found= 0, mismatches= 0;

	made++;
	if (row->key==(unsigned int)marker_index+1)
	{
		found++;
		if (row->compressed_direction!=parameters->compressed_direction ||
			row->compressed_up!=parameters->compressed_up ||
			row->definition!=parameters->definition)
		{
			mismatches++;
			platform_log("lens-flare-marker-cache: marker %ld mismatch: kept %08x %08x %p, made %08lx %08lx %p",
				marker_index, row->compressed_direction, row->compressed_up, (void *)row->definition,
				(unsigned long)parameters->compressed_direction, (unsigned long)parameters->compressed_up,
				(void *)parameters->definition);
		}
	}
	if (!(made%10000))
	{
		platform_log("lens-flare-marker-cache: %lu of %lu markers found in the cache, %lu mismatches", found, made, mismatches);
	}

	return;
}

#endif

void rasterizer_lens_flare_submit_for_cluster(
	short cluster_index)
{
	if (rasterizer_debug_options.draw_lens_flares && !screenshot_in_progress())
	{
		struct structure_bsp *structure_bsp= global_structure_bsp_get();
		struct structure_cluster *cluster= TAG_BLOCK_GET_ELEMENT(&structure_bsp->clusters, cluster_index, struct structure_cluster);
		long lens_flare_marker_index;
		/* port: only markers the BSP has, and no more than the occlusion
		results hold: a marker's index goes into a short, read back sign
		extended (rasterizer_lens_flare_submit), with the queued flares'
		before it (a map's range: past SHORT_MAX+1 rows the index wrapped
		negative), and a console's fewer rows (LENS_FLARE_OCCLUSION_RESULT_ROWS) */
		long marker_count= MIN(
			structure_bsp->lens_flare_markers.count,
			LENS_FLARE_OCCLUSION_RESULT_ROWS-MAXIMUM_QUEUED_LENS_FLARES);
#ifdef HALO_CONSOLE_RENDER_CACHES
		boolean marker_cache_verify= lens_flare_marker_cache_verifying();
#endif

		for (lens_flare_marker_index= 0; lens_flare_marker_index<cluster->lens_flare_marker_count; lens_flare_marker_index++)
		{
			long structure_lens_flare_marker_index= cluster->first_lens_flare_marker_index+lens_flare_marker_index;
			struct structure_lens_flare_marker *marker;
			struct structure_lens_flare *structure_lens_flare;
			struct rasterizer_lens_flare_submit_parameters parameters;
#ifdef HALO_CONSOLE_RENDER_CACHES
			struct lens_flare_marker_cache_row *cache_row;
#endif

			if (structure_lens_flare_marker_index>=marker_count)
			{
				lens_flare_data_error("marker");
				break;
			}
			marker= TAG_BLOCK_GET_ELEMENT(&structure_bsp->lens_flare_markers, structure_lens_flare_marker_index, struct structure_lens_flare_marker);
			/* port: and a lens flare the BSP has (a map's index) */
			if (marker->lens_flare_index>=structure_bsp->lens_flares.count)
			{
				lens_flare_data_error("lens flare");
				continue;
			}
			structure_lens_flare= TAG_BLOCK_GET_ELEMENT(&structure_bsp->lens_flares, marker->lens_flare_index, struct structure_lens_flare);

#ifdef HALO_CONSOLE_RENDER_CACHES
			cache_row= &lens_flare_marker_cache[structure_lens_flare_marker_index & (LENS_FLARE_MARKER_CACHE_ROWS-1)];
			if (cache_row->key==(unsigned int)structure_lens_flare_marker_index+1 && !marker_cache_verify)
			{
				parameters.compressed_direction= cache_row->compressed_direction;
				parameters.compressed_up= cache_row->compressed_up;
				parameters.definition= cache_row->definition;
			}
			else
#endif
			{
			{
				real_vector3d direction;
				real_vector3d up;

				set_real_vector3d(
					&direction,
					marker->i_direction*(1.0f/127.0f),
					marker->j_direction*(1.0f/127.0f),
					marker->k_direction*(1.0f/127.0f));

				perpendicular3d(&direction, &up);
				normalize3d(&direction);
				normalize3d(&up);

				parameters.compressed_direction= compress_real_vector3d_to_int32_clamp(&direction);
				parameters.compressed_up= compress_real_vector3d_to_int32_clamp(&up);
			}

			parameters.definition= lens_flare_definition_get(structure_lens_flare->lens_flare.index);
#ifdef HALO_CONSOLE_RENDER_CACHES
			if (marker_cache_verify)
				lens_flare_marker_cache_verify(cache_row, structure_lens_flare_marker_index, &parameters);
			cache_row->key= (unsigned int)structure_lens_flare_marker_index+1;
			cache_row->compressed_direction= (unsigned int)parameters.compressed_direction;
			cache_row->compressed_up= (unsigned int)parameters.compressed_up;
			cache_row->definition= parameters.definition;
#endif
			}
			parameters.position= marker->position;
			parameters.compressed_light_color= NONE;
			parameters.light_identifier= NONE;
			parameters.compressed_light_scale= 0;
			parameters.light_index= (short)(structure_lens_flare_marker_index>>16);
			parameters.lens_flare_index= (short)structure_lens_flare_marker_index;
			parameters.compressed_window_index= (byte)render.window_index;

			rasterizer_lens_flare_submit(&parameters);
		}
	}

	return;
}

void rasterizer_lens_flares_submit_occlusion_tests(
	void)
{
	rasterizer_profile_begin(_rasterizer_profile_lens_flare_occlusion_submit);

	if (rasterizer_debug_options.draw_lens_flares && !screenshot_in_progress() &&
		global_window_parameters.rasterizer_target == _rasterizer_target_render_primary &&
		local_lens_flare_count > 0)
	{
		short lens_flare_index;

		rasterizer_widget_begin(
			_widget_type_internal_occlusion_test,
			FLAG(_rasterizer_widget_z_enable_bit));
#ifdef HALO_CONSOLE_GL_LAYER
		/* port: nothing but the tests until d3d8_gl_visibility_tests_end, so
		the console's renderer draws the later ones with the first one's state
		(port/linux/src/d3d8_gl.c visibility_run) */
		{
			extern void d3d8_gl_visibility_tests_begin(void);

			d3d8_gl_visibility_tests_begin();
		}
#endif

		for (lens_flare_index = 0; lens_flare_index < local_lens_flare_count; lens_flare_index++)
		{
			struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters =
				lens_flare_parameters_get(lens_flare_index);
			struct lens_flare_definition *definition = lens_flare_parameters->definition;
			real_vector3d direction = uncompress_int32_to_real_vector3d(lens_flare_parameters->compressed_direction);

			if ((lens_flare_parameters->compressed_window_index & _lens_flare_window_index_mask) ==
				global_window_parameters.window_index)
			{
				real occlusion_radius = definition->occlusion_radius;
				real_point3d occlusion_point;

				switch (definition->occlusion_offset_direction)
				{
				case _lens_flare_occlusion_offset_direction_toward_viewer:
					point_from_line3d(
						&lens_flare_parameters->position,
						&global_window_parameters.camera.forward,
						-definition->occlusion_radius,
						&occlusion_point);
					break;

				case _lens_flare_occlusion_offset_direction_marker_forward:
					point_from_line3d(
						&lens_flare_parameters->position,
						&direction,
						definition->occlusion_radius * 1.41421356f,
						&occlusion_point);
					break;

				case _lens_flare_occlusion_offset_direction_none:
					occlusion_point = lens_flare_parameters->position;
					break;

				default:
#line 482 "c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c"
					vassert(FALSE, "### ERROR unsupported lens flare occlusion offset direction");
					break;
				}

#ifdef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
				lens_flare_parameters->internal__occlusion_pixels =
					rasterizer_widget_submit_occlusion_test(
						&occlusion_point,
						occlusion_radius,
						lens_flare_index);
#else
				/* port: in the flare's own slot, numbered (above) */
				{
					short slot = lens_flare_test_slot_take(lens_flare_test_key(lens_flare_parameters),
						lens_flare_parameters->light_identifier, lens_flare_test_frame);
					unsigned long test = d3d8_visibility_test_number();

					local_lens_flare_test_slots[lens_flare_index] = slot;
					local_lens_flare_tests[lens_flare_index] = 0;
					lens_flare_parameters->internal__occlusion_pixels = 0;
					if (slot != NONE)
					{
						lens_flare_parameters->internal__occlusion_pixels =
							rasterizer_widget_submit_occlusion_test(
								&occlusion_point,
								occlusion_radius,
								slot);
						if (d3d8_visibility_test_number() != test)
							local_lens_flare_tests[lens_flare_index] = d3d8_visibility_test_number();
						lens_flare_test_slot_tested(slot, local_lens_flare_tests[lens_flare_index],
							lens_flare_parameters->internal__occlusion_pixels);
					}
				}
#endif
			}
		}

#ifdef HALO_CONSOLE_GL_LAYER
		{
			extern void d3d8_gl_visibility_tests_end(void);

			d3d8_gl_visibility_tests_end();
		}
#endif
		rasterizer_widget_end();
	}

	rasterizer_profile_end(_rasterizer_profile_lens_flare_occlusion_submit);

	return;
}

void rasterizer_lens_flares_draw(
	void)
{
	rasterizer_profile_begin(_rasterizer_profile_lens_flares);

	if (rasterizer_debug_options.draw_lens_flares &&
		global_window_parameters.rasterizer_target == _rasterizer_target_render_primary &&
		local_lens_flare_count > 0)
	{
		short lens_flare_index;

		rasterizer_widget_begin(_widget_type_internal_sprite, 0);

		for (lens_flare_index = 0; lens_flare_index < local_lens_flare_count; lens_flare_index++)
		{
			struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters =
				lens_flare_parameters_get(lens_flare_index);
			byte *occlusion_test_result = lens_flare_occlusion_test_results_get(lens_flare_parameters);
			real_vector3d direction = uncompress_int32_to_real_vector3d(lens_flare_parameters->compressed_direction);

			if ((lens_flare_parameters->compressed_window_index & _lens_flare_window_index_mask) ==
				global_window_parameters.window_index)
			{
				struct lens_flare_definition *definition = lens_flare_parameters->definition;

				if (lens_flare_parameters->internal__occlusion_pixels > 0 &&
					LENS_FLARE_LIGHT_COLOR_ALPHA(lens_flare_parameters->compressed_light_color) > 0 &&
					definition->reflections.count > 0)
				{
					real_point3d corona_position = lens_flare_parameters->position;
					real_vector3d eye_to_corona_vector;
					real_vector3d corona_axis;
					real depth;
					real occlusion_fraction;
					real light_brightness;
					real corona_rotation;
					real screen_rotation;
					real cosine_scale;
					real cosine_offset;
					real scale_functions[NUMBER_OF_LENS_FLARE_REFLECTION_SCALE_FUNCTIONS];
					real light_scale;
					short reflection_index;

					vector_from_points3d(
						&global_window_parameters.camera.position,
						&corona_position,
						&eye_to_corona_vector);
					depth = dot_product3d(&global_window_parameters.camera.forward, &eye_to_corona_vector);

					scale_vector3d(&global_window_parameters.camera.forward, depth, &corona_axis);
					subtract_vectors3d(&corona_axis, &eye_to_corona_vector, &corona_axis);
					scale_vector3d(&corona_axis, 2.0f, &corona_axis);

					occlusion_fraction = *occlusion_test_result*(1.0f/255.0f);

					if (definition->far_fade_distance > 0.0f)
					{
						light_brightness = PIN(
							(depth-definition->far_fade_distance)/
								(definition->near_fade_distance-definition->far_fade_distance),
							0.0f,
							1.0f);
					}
					else
					{
						light_brightness = 1.0f;
					}

					light_brightness *= occlusion_fraction;
					light_brightness *= uncompress_int8_to_real(
						(byte)LENS_FLARE_LIGHT_COLOR_ALPHA(lens_flare_parameters->compressed_light_color));
					corona_rotation = lens_flare_evaluate_corona_rotation_function(
						definition->corona_rotation_function,
						lens_flare_parameters)*definition->corona_rotation_function_scale;
					screen_rotation = (real)atan2(
						dot_product3d(&global_window_parameters.frustum.view_to_world.forward, &eye_to_corona_vector),
						dot_product3d(&global_window_parameters.frustum.view_to_world.left, &eye_to_corona_vector))*(180.0f/((real)M_PI));

					cosine_scale = 1.0f/
						(definition->runtime_cosine_falloff_angle-definition->runtime_cosine_cutoff_angle);
					cosine_offset = -(definition->runtime_cosine_cutoff_angle*cosine_scale);

					normalize3d(&eye_to_corona_vector);

					scale_functions[_lens_flare_reflection_scale_function_none] = 1.0f;
					scale_functions[_lens_flare_reflection_scale_function_light_direction] = PIN(
						-dot_product3d(&global_window_parameters.camera.forward, &direction)*cosine_scale+cosine_offset,
						0.0f,
						1.0f);
					scale_functions[_lens_flare_reflection_scale_function_light_to_camera] = PIN(
						-dot_product3d(&direction, &eye_to_corona_vector)*cosine_scale+cosine_offset,
						0.0f,
						1.0f);
					scale_functions[_lens_flare_reflection_scale_function_camera_direction] = PIN(
						dot_product3d(&global_window_parameters.camera.forward, &eye_to_corona_vector)*cosine_scale+cosine_offset,
						0.0f,
						1.0f);

					if (light_brightness > 0.0f)
					{
						light_scale = uncompress_int8_to_real(lens_flare_parameters->compressed_light_scale);

						for (reflection_index = 0; reflection_index < definition->reflections.count; reflection_index++)
						{
							struct lens_flare_reflection *reflection = TAG_BLOCK_GET_ELEMENT(
								&definition->reflections,
								reflection_index,
								struct lens_flare_reflection);
							real brightness_lower_bound = reflection->brightness_lower_bounds;
							/* port: a scale function the table doesn't have (a map's)
							scales it to nothing */
							real brightness = (brightness_lower_bound+
								(reflection->brightness_upper_bounds-brightness_lower_bound)*light_scale)*
								(VALID_INDEX(reflection->brightness_scale_function, NUMBER_OF_LENS_FLARE_REFLECTION_SCALE_FUNCTIONS) ?
									scale_functions[reflection->brightness_scale_function] :
									0.0f)*
								light_brightness;

							if (reflection_index == 0)
							{
								light_brightness = brightness;
							}

							if (brightness > 0.0f)
							{
								real radius_lower_bound = reflection->radius_lower_bounds;
								real radius = radius_lower_bound+
									(reflection->radius_upper_bounds-radius_lower_bound)*light_scale;
								real_argb_color color;
								real_vector2d scale;
								real rotation;
								pixel32 pixel;
								real tint_factor;

								if (reflection->tint_color.alpha == 0.0f &&
									reflection->tint_color.red == 0.0f &&
									reflection->tint_color.green == 0.0f &&
									reflection->tint_color.blue == 0.0f)
								{
									pixel = (compress_real_to_int8(brightness)<<24) |
										(lens_flare_parameters->compressed_light_color & ~LENS_FLARE_LIGHT_COLOR_ALPHA_MASK);
									tint_factor = 1.0f;
								}
								else
								{
									color.rgb = reflection->tint_color.rgb; HALO2(h2_lens_reflection_tint(reflection->flags, lens_flare_parameters->compressed_light_color, &color.red);)
									color.alpha = brightness;

									if (reflection->animation_function > _periodic_function_zero)
									{
										real_argb_color animation_color;
										real animation_time;

										match_assert(
											"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
											651,
											reflection->animation_period!=0.0f);

										animation_time = periodic_function_evaluate(
											reflection->animation_function,
											(global_frame_parameters.game_time_sec+reflection->animation_phase)/
												reflection->animation_period); HALO2(animation_time = h2_lens_reflection_animation(reflection->flags, animation_time, reflection->reserved24, reflection->reserved7C);)

										rgb_colors_interpolate(
											&animation_color.rgb,
											reflection->animation_flags &
												(FLAG(_lens_flare_reflection_animation_color_interpolate_in_hsv_bit) |
												 FLAG(_lens_flare_reflection_animation_color_interpolate_along_farthest_hue_path_bit)),
											&reflection->animation_color_lower_bound.rgb,
											&reflection->animation_color_upper_bound.rgb,
											animation_time);
										scalars_interpolate(
											reflection->animation_color_lower_bound.alpha,
											reflection->animation_color_upper_bound.alpha,
											animation_time,
											&animation_color.alpha);

										match_assert(
											"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
											667,
											animation_color.alpha>=0.0f && animation_color.alpha<=1.0f);
										match_assert(
											"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
											668,
											animation_color.red >=0.0f && animation_color.red <=1.0f);
										match_assert(
											"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
											669,
											animation_color.green>=0.0f && animation_color.green<=1.0f);
										match_assert(
											"c:\\halo\\SOURCE\\rasterizer\\rasterizer_lights.c",
											670,
											animation_color.blue >=0.0f && animation_color.blue <=1.0f);

										color.alpha *= animation_color.alpha;
										color.red *= animation_color.red;
										color.green *= animation_color.green;
										color.blue *= animation_color.blue;
									}

									pixel = real_argb_color_to_pixel32(&color);
									tint_factor = reflection->tint_color.alpha;
								}

								if (reflection_index == 0)
								{
									rotation = corona_rotation+reflection->rotation_offset;
									scale = definition->corona_radius_scale;
								}
								else
								{
									rotation = reflection->rotation_offset;
									scale.i = scale.j = 1.0f;
								}

								if (TEST_FLAG(reflection->flags, _lens_flare_reflection_rotate_from_center_of_screen_bit))
								{
									rotation += screen_rotation;
								}
								if (TEST_FLAG(reflection->flags, _lens_flare_reflection_radius_scaled_by_occlusion_bit))
								{
									radius = (occlusion_fraction+1.0f)*radius*0.5f;
								}
								if (TEST_FLAG(reflection->flags, _lens_flare_reflection_radius_not_scaled_by_distance_bit))
								{
									radius *= depth;
								}

								{
									real offset = reflection->offset;
									real_point3d point;

									point.x = offset*corona_axis.i + corona_position.x;
									point.y = offset*corona_axis.j + corona_position.y;
									point.z = offset*corona_axis.k + corona_position.z;

									if (rasterizer_widget_set_texture(
										0,
										definition->primary_map.index,
										reflection->bitmap_index))
									{
										break;
									}

									rasterizer_widget_set_tint_factor(tint_factor);
									if (TEST_FLAG(reflection->flags, _lens_flare_reflection_zbuffer_bit) &&
										(lens_flare_parameters->compressed_window_index & _lens_flare_first_person_weapon_flag))
									{
										rasterizer_set_stencil_mode(RASTERIZER_STENCIL_MODE_REJECT);
									}
									else
									{
										rasterizer_set_stencil_mode(RASTERIZER_STENCIL_MODE_NONE);
									}
									rasterizer_widget_draw_sprite3d(
										&point,
										radius,
										&scale,
										rotation*(_pi/180.0f),
										pixel);
								}
							}
						}
					}
				}
			}
		}

		rasterizer_set_stencil_mode(RASTERIZER_STENCIL_MODE_NONE);
		rasterizer_widget_end();

		if (rasterizer_debug_options.lens_flare_sun_glow_enabled)
		{
			for (lens_flare_index = 0; lens_flare_index < local_lens_flare_count; lens_flare_index++)
			{
				struct rasterizer_lens_flare_submit_parameters *lens_flare_parameters =
					lens_flare_parameters_get(lens_flare_index);

				if (lens_flare_parameters->internal__occlusion_pixels > 0 &&
					(lens_flare_parameters->compressed_window_index & _lens_flare_window_index_mask) ==
						global_window_parameters.window_index &&
					(lens_flare_parameters->definition->occlusion_radius == 50.0f ||
						TEST_FLAG(lens_flare_parameters->definition->flags, _lens_flare_sun_bit)))
				{
					rasterizer_sun_glow_draw(lens_flare_parameters);
				}
			}
		}
	}

	rasterizer_profile_end(_rasterizer_profile_lens_flares);

	return;
}
