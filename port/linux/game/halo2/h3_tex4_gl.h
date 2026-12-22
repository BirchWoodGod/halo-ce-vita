/*
H3_TEX4_GL.H (rfix4) - what h3_tex4.inc hands the PC's renderer to make and bind its textures (OpenGL: d3d8_gl.c; bgfx:
h3_foliage_bgfx.inl, h3_materials_bgfx.inl). The renderer sets the pointers; NULL on a device without them - the store is
then not made at all. A device that sets the make and the bind but not halo_h3t4_stage_set draws none of the material
passes: the store then holds only the textures a draw of the device's own reads, a decorator set's, and the bind says
whether such a texture is made.
*/

#ifndef H3_TEX4_GL_H
#define H3_TEX4_GL_H

/* a texture's GL format: the disc's blocks as they are (BC1..BC5), or 8-bit texels */
enum h3t4_gl_format
{
	_h3t4_gl_rgba8 = 0,
	_h3t4_gl_rg8,
	_h3t4_gl_bc1,           /* DXT1, opaque */
	_h3t4_gl_bc1a,          /* DXT1 with its 1-bit alpha */
	_h3t4_gl_bc2,           /* DXT3 */
	_h3t4_gl_bc3,           /* DXT5 */
	_h3t4_gl_bc4,           /* DXT5a / DXT3a-sized single channel (one BC4 block) */
	_h3t4_gl_bc5,           /* DXN, two BC4 blocks */
	_h3t4_gl_srgb_offset = 16, /* + one of the colour ones above: decoded from sRGB before filtering */
};

enum { H3T4_GL_LEVELS = 16 };

struct h3t4_gl_level
{
	void const *data;
	unsigned long size;
	int width, height;
};

struct h3t4_gl_upload
{
	int format;             /* enum h3t4_gl_format (+ _h3t4_gl_srgb_offset) */
	int level_count;
	struct h3t4_gl_level levels[H3T4_GL_LEVELS];
	/* (rgba8/rg8: a channel swizzle wanted - 1: r to rgb, g to a, as A8Y8 / DXN mono+alpha read; 2: r to rgb, a 1, as
	DXT5a mono; 3: r to a, rgb 0, as DXT5a alpha; 0 none) - also for bc4/bc5 */
	int swizzle;
};

/* make texture id of the store (generation: the level's - an id of another generation is another texture) from
upload's levels: 1 made, 0 not (GL refused it: out of memory, a format it lacks - the caller keeps its bytes) */
extern int (*halo_h3t4_texture_make)(int id, unsigned long generation, struct h3t4_gl_upload const *upload);
/* bind made texture id at a custom program's extra slot with sampler (RT-7a's code: filter x 9 + address u x 3 + address
v; filter 0 trilinear, 1 point, 2 bilinear; address 0 wrap, 1 clamp, 2 mirror): 1 bound, 0 not made */
extern int (*halo_h3t4_texture_bind)(int slot, int id, unsigned long generation, int sampler);
/* a stage's texture header drawn from made texture id instead (texture NULL: none at that stage) */
extern void (*halo_h3t4_stage_set)(int stage, void const *texture, int id, unsigned long generation);
/* let go every texture of a generation other than keep (keep 0: all); and texture id alone */
extern void (*halo_h3t4_release)(unsigned long keep_generation);
extern void (*halo_h3t4_release_id)(int id);
/* (review M7) the video memory the driver reports free, MB (-1: not reported) */
extern long (*halo_h3t4_vram_mb)(void);
/* 1 on a device whose textures have no channel swizzle (bgfx): a format read through one is then made as 8-bit texels
with every channel already where it is read, and its upload's swizzle is 0 */
extern int halo_h3t4_no_swizzle;
/* whether the device can draw the material passes - their programs compile for it. NULL: it can. 0: the level is made
and drawn without them (HALO_H3_TEX_ROUND4=0's level) */
extern int (*halo_h3t4_passes)(void);
/* (tests) the textures made and their bytes in GL (mips included) */
extern void (*halo_h3t4_texture_stats)(long *count, unsigned long long *bytes);

#endif
