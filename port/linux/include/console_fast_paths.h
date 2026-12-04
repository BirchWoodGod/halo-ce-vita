/* console_fast_paths.h: a console's faster forms of the render's hottest
math, each switched on at run time, each giving the same bytes as the code it
stands in for (HALO_CONSOLE_FAST_PATHS: halo_console_features.h).

The port gives console_fast_paths(), the switches on for this frame (0 = the
game's own code everywhere), and console_fast_paths_checked(), told of each
check (CONSOLE_FAST_PATHS_VERIFY): the same bytes or not. Drawing only: no
tick, collision or network code takes these forms, so a difference could only
ever change a picture, never the game.

The NEON forms (ARMv7 with NEON: the Vita's Cortex-A9) do each lane's
arithmetic in the order the scalar code does it, a multiply and an add each
rounded (NEON's VMLA is not fused), so they give the same results for every
normal number. NEON flushes denormals to zero: a node matrix with a value
under 1.2e-38 could differ in that value's last bits; the verify mode counts
any such case. */

#ifndef CONSOLE_FAST_PATHS_H
#define CONSOLE_FAST_PATHS_H

#ifdef HALO_CONSOLE_FAST_PATHS

enum
{
	/* render_model: an object's node matrices composed with the model's
	default inverse matrices in NEON (models.c) */
	CONSOLE_FAST_PATHS_NODE_COMPOSE = 0x1,
	/* rasterizer_set_model_skinning: the vertex shader's node constants
	(scaled 3x3, transposed, with the position) built in NEON
	(rasterizer_xbox.c) */
	CONSOLE_FAST_PATHS_SKINNING = 0x2,
	/* render_objects: an object's level of detail pixels found once in
	render_object and taken again by render_object_list. Only where nothing
	moves the object between the two reads: no tick beside the render, or
	the render's view of the objects drawn (HALO_CONSOLE_RENDER_VIEW);
	beside a tick with the objects read live, 6 of 20904 checks differed on
	the Vita, and the verify counts that case apart */
	CONSOLE_FAST_PATHS_LOD_PIXELS = 0x4,
	/* render_model_parts: the parts a model draws at a detail level and
	permutations, kept from its first walk of the tag data until the next
	map, each pass drawing them from the list (models.c) */
	CONSOLE_FAST_PATHS_MODEL_PARTS = 0x8,
	/* rasterizer_set_texture_bitmap_data: a bitmap's texture cache entry,
	loaded and used, kept for the render's next asks of it: the cache's
	lookups and lock skipped, the entry touched as the cache touches it
	(the same use tick for its eviction order). Valid while the bitmap keeps
	its cache block and the entry its salt, and the tick has not held the
	cache since (xbox_texture_cache.c) */
	CONSOLE_FAST_PATHS_TEXTURE_LOOKUP = 0x10,
	/* also do it the game's way and compare (a check, never for play) */
	CONSOLE_FAST_PATHS_VERIFY = 0x100
};

unsigned long console_fast_paths(void);
void console_fast_paths_checked(unsigned long path, int same);

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define CONSOLE_FAST_PATHS_NEON 1

/* 16 bytes from an address of any alignment (the game's tag data can be
2-byte aligned: the A9 faults on an unaligned VLDR, not on VLD1.8) */
static __inline__ float32x4_t console_neon_load(void const *address)
{
	return vreinterpretq_f32_u8(vld1q_u8((unsigned char const *)address));
}

static __inline__ void console_neon_store(void *address, float32x4_t value)
{
	vst1q_u8((unsigned char *)address, vreinterpretq_u8_f32(value));
}

/* matrix4x3_multiply (matrix_math.c) in NEON: the same order of operations
in each of a row's three lanes, b's three products added left to right, then
the position's scale and a's position. result may be a or b: every input is
loaded before the first store. 52 bytes read from each (none past either),
48 + 4 written */
static __inline__ void console_neon_matrix4x3_multiply(
	void const *a_matrix,
	void const *b_matrix,
	void *result_matrix)
{
	unsigned char const *a = (unsigned char const *)a_matrix;
	unsigned char const *b = (unsigned char const *)b_matrix;
	unsigned char *result = (unsigned char *)result_matrix;
	float a_scale, b_scale;
	float32x4_t a0, a1, a2, a3, b0, b1, b2, b3, r0, r1, r2, r3;

	__builtin_memcpy(&a_scale, a, sizeof(a_scale));
	__builtin_memcpy(&b_scale, b, sizeof(b_scale));
	/* the rows (lanes 0-2; lane 3 is the next row's first, unused) */
	a0 = console_neon_load(a + 4);
	a1 = console_neon_load(a + 16);
	a2 = console_neon_load(a + 28);
	/* (the position from 36, a[2][2] first, turned to lanes 0-2) */
	a3 = console_neon_load(a + 36);
	a3 = vextq_f32(a3, a3, 1);
	b0 = console_neon_load(b + 4);
	b1 = console_neon_load(b + 16);
	b2 = console_neon_load(b + 28);
	b3 = console_neon_load(b + 36);
	b3 = vextq_f32(b3, b3, 1);

	r0 = vmulq_lane_f32(a0, vget_low_f32(b0), 0);
	r0 = vaddq_f32(r0, vmulq_lane_f32(a1, vget_low_f32(b0), 1));
	r0 = vaddq_f32(r0, vmulq_lane_f32(a2, vget_high_f32(b0), 0));
	r1 = vmulq_lane_f32(a0, vget_low_f32(b1), 0);
	r1 = vaddq_f32(r1, vmulq_lane_f32(a1, vget_low_f32(b1), 1));
	r1 = vaddq_f32(r1, vmulq_lane_f32(a2, vget_high_f32(b1), 0));
	r2 = vmulq_lane_f32(a0, vget_low_f32(b2), 0);
	r2 = vaddq_f32(r2, vmulq_lane_f32(a1, vget_low_f32(b2), 1));
	r2 = vaddq_f32(r2, vmulq_lane_f32(a2, vget_high_f32(b2), 0));
	r3 = vmulq_lane_f32(a0, vget_low_f32(b3), 0);
	r3 = vaddq_f32(r3, vmulq_lane_f32(a1, vget_low_f32(b3), 1));
	r3 = vaddq_f32(r3, vmulq_lane_f32(a2, vget_high_f32(b3), 0));
	r3 = vaddq_f32(vmulq_n_f32(r3, a_scale), a3);

	/* rows stored in order, each over the last one's unused lane; the last
	row as [r2.k r3.x r3.y r3.z] at 36, so nothing past the 52 bytes */
	console_neon_store(result + 4, r0);
	console_neon_store(result + 16, r1);
	console_neon_store(result + 28, r2);
	console_neon_store(result + 36, vextq_f32(vextq_f32(r2, r2, 3), r3, 3));
	a_scale = a_scale * b_scale;
	__builtin_memcpy(result, &a_scale, sizeof(a_scale));
}

/* rasterizer_set_model_skinning's three constants of a node (scale times
forward, left and up, transposed, with the position as the fourth column),
in NEON: one multiply each, as the scalar code. 52 bytes read, 48 written
(constants: 16-byte rows of any alignment) */
static __inline__ void console_neon_skinning_constants(
	void const *matrix_address,
	void *constants)
{
	unsigned char const *matrix = (unsigned char const *)matrix_address;
	unsigned char *out = (unsigned char *)constants;
	float scale;
	float32x4_t forward, left, up, position;
	float32x4x2_t fl, up_position;

	__builtin_memcpy(&scale, matrix, sizeof(scale));
	forward = vmulq_n_f32(console_neon_load(matrix + 4), scale);
	left = vmulq_n_f32(console_neon_load(matrix + 16), scale);
	up = vmulq_n_f32(console_neon_load(matrix + 28), scale);
	position = console_neon_load(matrix + 36);
	position = vextq_f32(position, position, 1);
	/* [f l f l] [f l f l] by lanes 0/2 and 1/3, the same for up and position */
	fl = vtrnq_f32(forward, left);
	up_position = vtrnq_f32(up, position);
	console_neon_store(out, vcombine_f32(vget_low_f32(fl.val[0]), vget_low_f32(up_position.val[0])));
	console_neon_store(out + 16, vcombine_f32(vget_low_f32(fl.val[1]), vget_low_f32(up_position.val[1])));
	console_neon_store(out + 32, vcombine_f32(vget_high_f32(fl.val[0]), vget_high_f32(up_position.val[0])));
}
#endif /* NEON */

#endif /* HALO_CONSOLE_FAST_PATHS */

#endif /* CONSOLE_FAST_PATHS_H */
