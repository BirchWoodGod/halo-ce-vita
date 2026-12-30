/*
RENDER_DEVICE.H

The renderer's own interface (docs/renderer/DESIGN.md): what the game's
rasterizer (source/rasterizer/xbox) will draw through in place of the Xbox's
Direct3D 8, one calling file at a time. Each platform has one backend, chosen
when it is built, with no indirection at a call.

---------- backends

Every call is declared below with RD_API in front:

- A console port's build.py (in its own repository) defines
  RD_BACKEND_HEADER, and RD_BACKEND_MINOR, the minor version its backend
  implements. RD_API is then "static inline", and that header, included at
  the end of this one, defines every call up to its minor version. The
  declarations here check its definitions: a call whose form differs fails to
  compile, and one it leaves out is a static function never defined (an
  error with -Werror). Calls of a later minor version than the backend's
  aren't declared for it at all, so a backend still builds, warning-free,
  until it moves up.
- Without it, RD_API is empty and the calls are ordinary functions of the
  one backend the build links (the desktop's and Android's: bgfx).

Every call is made from one thread, the one that draws.

---------- versions

A backend checks itself against the version it was written for:

	_Static_assert(RD_INTERFACE_MAJOR == 1 && RD_INTERFACE_MINOR >= 0, "render_device.h: see its history");

A change that breaks backends (a call's form, a layout, a value moved)
raises the major version and sets the minor to 0. One that only adds raises
the minor: a call (declared inside "#if RD_BACKEND_MINOR >= n"), a value at
the end of a list, a field at the end of a description, a capability. An
existing backend still builds, and implements the addition when it moves up.
Game code that calls a later minor version's call does so inside the same
"#if RD_BACKEND_MINOR >= n": for an older backend the call isn't declared.
Descriptions given to a call start with their size (RD_SIZE), so a backend
tells an older caller's from a newer one's. What a backend can do beyond the
common ground (compute, more color targets, two-sided stencil) it says in
rd_capabilities, and the game asks before it uses it: that is where the
renderer grows without breaking the consoles.

tools/test_render_device.py checks the layouts and the value of every list,
on 64-bit and 32-bit, little- and big-endian targets, with the original
Xbox's compiler flags among them, and a backend of stubs built both ways.

---------- byte order

Data is handed over as the game laid it out, never converted first: what a
map's cache file holds (its vertices, indices and bitmaps) is little-endian;
what the processor writes is in its own order. Each stream, index buffer and
texture says which it is (RD_LITTLE_ENDIAN). A backend reads it in place or
copies it as it likes: on a big-endian console its GPU swaps (Xenos' fetch
constants per stream, GX2's formats), or it swaps the copy. Every element of
a stream has the stream's order.

---------- values

The values the setters take are OpenGL's numbers, which are the original
Xbox's Direct3D 8 values too (D3DBLEND_SRCALPHA is 0x302, GL_SRC_ALPHA's;
D3DCMP_LESS is GL_LESS), and the Xbox's own lists where OpenGL has none
(primitives, texture addressing and filters, texture stage states, the
pixel shader's render states). So the Xbox's backend passes them on as they
are. The pipeline key keeps each in a byte instead, as a small code
(rd_blend_code and the others below): a lookup the backends that build keys
do, never the Xbox's. Target formats are small codes too, 0 for none.
Textures keep the format their content gives (a Halo bitmap's,
content_bitmap_format.h).

---------- not part of it

What the original Xbox does with its Direct3D 8 outside drawing
(InsertCallback, KickPushBuffer and resource fences, PersistDisplay, the
vertical blank callback, SetShaderConstantMode) stays in its platform code.
port/linux/include/console_renderer.h, the Xbox 360's renderer under the
Direct3D 8 layer today, is replaced by this one when the 360's backend moves
onto it; until then a console implements one or the other, not both.

Nothing calls this yet: the first calling files move onto it in their own
changes, each with the draw hash taken at this line the same before and
after.
*/

#ifndef RENDER_DEVICE_H
#define RENDER_DEVICE_H

#include <stddef.h>
#include <stdint.h>

#define RD_INTERFACE_MAJOR 1
#define RD_INTERFACE_MINOR 9

#ifdef RD_BACKEND_HEADER
#define RD_API static inline
#ifndef RD_BACKEND_MINOR
#error "a backend header says which minor version it implements: RD_BACKEND_MINOR"
#endif
#else
#define RD_API
#endif
/* (the backend the build links implements the interface as it is) */
#ifndef RD_BACKEND_MINOR
#define RD_BACKEND_MINOR RD_INTERFACE_MINOR
#endif
#if RD_BACKEND_MINOR > RD_INTERFACE_MINOR
#error "the backend implements a minor version this render_device.h doesn't have yet"
#endif

/* frames that a frame's memory, a ring's bytes, and a freed resource stay
valid for after the frame that used them (the Xbox's and bgfx's: 2). A
backend that keeps more frames in flight keeps them longer itself */
#define RD_FRAMES_IN_FLIGHT 2

/* a description's size, its first field: the backend reads only what the
caller's version had */
#define RD_SIZE(description) ((uint32_t)sizeof(description))

/* data in a map's byte order (streams, indices, textures) */
#define RD_LITTLE_ENDIAN 1

/* ---------- handles (0: none) */

typedef struct { uint32_t id; } rd_buffer;
typedef struct { uint32_t id; } rd_texture;
typedef struct { uint32_t id; } rd_target;
typedef struct { uint32_t id; } rd_vertex_program;
typedef struct { uint32_t id; } rd_pixel_program;
typedef struct { uint32_t id; } rd_pipeline;
/* a vertex layout: the elements of rd_layout_make, made once */
typedef struct { uint32_t id; } rd_layout;

/* the frame's memory (rd_frame_alloc) as a buffer: streams and indices
drawn from it by offset */
#define RD_FRAME_MEMORY 0xffffffffu
/* an offset into the frame's memory for none */
#define RD_NO_OFFSET 0xffffffffu

/* ---------- what a backend can do (rd_capabilities) */

enum
{
	/* two-sided stencil (rd_set_back_stencil): not the original Xbox's
	Direct3D 8 */
	_rd_capability_two_sided_stencil_bit = 1 << 0,
	/* rd_target_read */
	_rd_capability_target_read_bit = 1 << 1,
	/* RGBA16F targets, blended and multisampled */
	_rd_capability_wide_targets_bit = 1 << 2,
	/* GPU times (rd_timer_*) */
	_rd_capability_timers_bit = 1 << 3,
	/* compute (a later minor version's calls) */
	_rd_capability_compute_bit = 1 << 4,
	/* BC7 textures read as they are, not decoded first */
	_rd_capability_bc7_bit = 1 << 5,
	/* the 16-bit and floating-point depth targets as they are, not in
	another format with the same behavior */
	_rd_capability_xbox_target_formats_bit = 1 << 6,
	/* records of its commands (rd_command) for a backend that plays a frame
	later */
	_rd_capability_records_bit = 1 << 7,
};

struct rd_capabilities
{
	uint32_t size;
	uint32_t flags;
	/* the most samples a target has, the most color targets a pass has, the
	largest texture's side, the most visibility test and read-back slots */
	uint32_t maximum_samples, maximum_color_targets, maximum_texture_size, query_slots;
	/* bytes of frame memory a frame has */
	uint32_t frame_memory;
};

/* ---------- buffers, by lifetime */

enum
{
	/* made once (a level's structure, a model's parts), uploaded once, and
	again only where rd_buffer_update says */
	_rd_buffer_static = 0,
	/* the session's: written again from a start, over and over, as a ring
	(the game's dynamic vertex and index buffers, each frame; the detail
	objects', at each new cell): the space rd_ring_write gives, or from 1.8
	the caller's own offsets, mapped with _rd_map_discard at each start and
	_rd_map_no_overwrite after it. Never cached nor watched */
	_rd_buffer_ring = 1,
	NUMBER_OF_RD_BUFFER_KINDS = 2
};

enum
{
	_rd_buffer_vertices = 0,
	_rd_buffer_indices16 = 1,
	NUMBER_OF_RD_BUFFER_USES = 2
};

/* how a buffer's bytes are mapped (1.8, rd_buffer_map_as): the values are
the original Xbox's lock flags, which its Direct3D 8 takes as they are */
enum
{
	/* a start: no draw made after it reads what the buffer held before it
	(a ring's first bytes each time it starts over). The Xbox waits for the
	GPU to be done with the buffer here (its lock with no flags); a backend
	with memory of its own gives the buffer new memory and nothing waits.
	rd_buffer_map maps this way */
	_rd_map_discard = 0,
	/* bytes no draw already made reads (a ring's after its start, a cache's
	free room): written where they are, and nothing waits (the Xbox's
	D3DLOCK_READONLY, which there only leaves the wait out) */
	_rd_map_no_overwrite = 0x80
};

/* a ring's space, written by the caller (data) and drawn from at (buffer,
offset) for RD_FRAMES_IN_FLIGHT frames. It holds a pointer: never recorded */
struct rd_ring_space
{
	void *data;
	rd_buffer buffer;
	uint32_t offset;
};

/* ---------- vertices: the formats Halo's own content uses (console_renderer.h's).
A Custom Edition or MCC map's other formats are converted before they come
here. Immediate mode (the game's Begin, SetVertexData and End) is vertices
the game writes into frame memory and draws from there */

enum
{
	_rd_vertex_none = 0,
	_rd_vertex_float1 = 1,
	_rd_vertex_float2 = 2,
	_rd_vertex_float3 = 3,
	_rd_vertex_float4 = 4,
	/* D3DCOLOR: B, G, R, A bytes */
	_rd_vertex_color = 5,
	_rd_vertex_short2 = 6,
	_rd_vertex_short4 = 7,
	_rd_vertex_short2n = 8,
	_rd_vertex_short4n = 9,
	_rd_vertex_ubyte4n = 10,
	/* the Xbox's 11:11:10 normal */
	_rd_vertex_normpacked3 = 11,
	/* (1.8) three unsigned bytes, each read as 0 to 1 (the Xbox's PBYTE3: the
	detail objects' position and color) */
	_rd_vertex_ubyte3n = 12,
	/* (1.8) one short, read as it is (the detail objects' sprite) */
	_rd_vertex_short1 = 13,
	/* (1.9) two unsigned bytes, each read as 0 to 1 (the Xbox's PBYTE2: a
	compressed model vertex's node indices) */
	_rd_vertex_ubyte2n = 14,
	/* (1.9) one short, read as -1 to 1 (the Xbox's NORMSHORT1: a compressed
	model vertex's node weight) */
	_rd_vertex_short1n = 15,
	NUMBER_OF_RD_VERTEX_FORMATS = 16
};

#define RD_VERTEX_STREAMS 16
#define RD_VERTEX_REGISTERS 16

/* an element: the register it feeds, from which stream, its format and
flags (_rd_vertex_element_*_bit; 0 before 1.6), where in a vertex */
struct rd_vertex_element
{
	uint8_t reg, stream, format, flags;
	uint16_t offset, pad2;
};

/* (1.6) held: every vertex has the element's value (frame memory is a
whole vertex stream, as any backend draws it), and the byte after the value
says whether that vertex gives it anew (nonzero) or holds the value before
it, as immediate mode's registers hold (0: the caller writes the value
held). The first vertex gives every held element. A backend that replays
immediate mode (the Direct3D 8 one) writes the element only where it is
given, so a color set once for several vertices is set once; others read
the value and ignore the byte. For rasterizer_xbox_debug.c's lines,
triangles and line strips */
enum
{
	_rd_vertex_element_held_bit = 1 << 0
};

/* a stream for a draw: a buffer (or RD_FRAME_MEMORY), where its first vertex
is, its stride and its byte order */
struct rd_stream
{
	rd_buffer buffer;
	uint32_t offset;
	uint16_t stride;
	uint8_t byte_order, pad;
};

/* ---------- textures

A texture is registered where it is: the game's memory, as its content laid
it out. The original Xbox's backend hands that memory to its Direct3D 8 as
it is (swizzled, P8 with its palette, 8- and 16-bit formats): no copy and no
memory of its own, for the 64 MB budget. Another backend reads it, converts
it as it needs (the unswizzle and decoders of xbox_textures.c and
content_bitmap_format.c), and reads it again where rd_texture_written says.
A P8 texture's palette is the texture's; the Xbox's backend sets it on the
stage the texture is sampled on (its Direct3D 8 keeps palettes by stage).
The game has one: the bump maps' */

enum
{
	_rd_texture_2d = 0,
	_rd_texture_cube = 1,
	_rd_texture_volume = 2,
	NUMBER_OF_RD_TEXTURE_KINDS = 3
};

enum
{
	/* the Xbox's swizzled (Morton) order, level after level */
	_rd_texture_swizzled_bit = 1 << 0,
	/* rows, pitch bytes apart */
	_rd_texture_linear_bit = 1 << 1,
	/* laid out as Halo PC's bitmaps are (a Custom Edition map's) */
	_rd_texture_pc_layout_bit = 1 << 2,
	/* in a map's byte order */
	_rd_texture_little_endian_bit = 1 << 3,
	/* its channels as Halo PC's multipurpose maps or meters have them,
	which a backend moves where the shaders read them */
	_rd_texture_pc_multipurpose_bit = 1 << 4,
	_rd_texture_pc_meter_bit = 1 << 5,
};

/* the formats past the Halo bitmap formats (content_bitmap_format.h's,
A8 0 to P8 bump 17) */
enum
{
	_rd_texture_format_bc7 = 18,
	NUMBER_OF_RD_TEXTURE_FORMATS = 19
};

/* rd_texture_written's level for a P8 texture's palette */
#define RD_PALETTE_LEVEL 0xffffffffu

struct rd_texture_source
{
	uint32_t size;
	/* a Halo bitmap format, or _rd_texture_format_bc7, and the layout bits */
	uint32_t format, layout;
	uint32_t kind, width, height, depth, levels, pitch;
	/* the texels (the game's memory) and, for P8, its 256 colors (ARGB) */
	const void *texels;
	const uint32_t *palette;
};

/* A texture the backend keeps the texels of is registered with none
(texels NULL), then written level by level through a mapping (1.3): each
level, each face of a cube map, mapped, written as the texture's layout
says, and unmapped. texels NULL means that only from 1.3 on: a caller
that registers one uses rd_texture_map, so it builds only against a 1.3
backend. A swizzled level is written as one block, in the Xbox's swizzled
order (row_bytes unused); rows, and a compressed format's rows of blocks,
row_bytes apart. The original Xbox's Direct3D 8 keeps them so (its
managed textures, locked and unlocked), and the game's bitmaps made at run
time are written so: the text's character cache, the menus' and HUD's own
bitmaps (rasterizer_bitmap_changed swizzles them in) */

/* a cube map's faces (the Xbox's D3DCUBEMAP_FACES) */
enum
{
	_rd_cube_face_positive_x = 0,
	_rd_cube_face_negative_x = 1,
	_rd_cube_face_positive_y = 2,
	_rd_cube_face_negative_y = 3,
	_rd_cube_face_positive_z = 4,
	_rd_cube_face_negative_z = 5,
	NUMBER_OF_RD_CUBE_FACES = 6
};

/* where a mapped level is written (rd_texture_map) */
struct rd_texture_mapping
{
	uint32_t size;
	/* its rows, and a volume's slices, that many bytes apart */
	uint32_t row_bytes, slice_bytes;
	void *texels;
};

/* ---------- targets: the Xbox's own (rasterizer_xbox.c makes each of them) */

enum
{
	_rd_target_none = 0,
	_rd_target_argb8 = 1,
	/* with room above white (display.hdr) */
	_rd_target_rgba16f = 2,
	_rd_target_depth24_stencil8 = 3,
	/* the shadow maps' */
	_rd_target_r5g6b5 = 4,
	/* the Xbox's floating-point depth (its floating-point z-buffer) */
	_rd_target_depth24f_stencil8 = 5,
	NUMBER_OF_RD_TARGET_FORMATS = 6
};

/* A backend without the last two (_rd_capability_xbox_target_formats_bit)
makes argb8 and depth24_stencil8 in their place and draws alike */

enum
{
	/* a multisampled depth buffer that can be read (resolved: its samples'
	first), for post-processing that reads depth */
	_rd_target_readable_bit = 1 << 0,
	/* drawn, then shown: the window's (the back buffer) */
	_rd_target_shown_bit = 1 << 1,
	/* rows, not swizzled (the Xbox's secondary target: D3DFMT_LIN_*) */
	_rd_target_linear_bit = 1 << 2,
};

struct rd_target_description
{
	uint32_t size;
	uint32_t format, width, height, samples, flags;
	/* mip levels, each drawn as its own attachment (the water's) */
	uint32_t levels;
};

/* the color targets a pass may have at once (rd_capabilities says how many
this backend has: 1 at least) */
#define RD_COLOR_TARGETS 4

/* what a pass does with a target's pixels as it begins and ends: on a GPU
that draws in tiles (the Switch's, a phone's, the 360's EDRAM) loading and
keeping them cost memory traffic, so a pass says when it doesn't need to */
enum
{
	/* begin: as they are */
	_rd_load_keep = 0,
	/* begin: cleared to the pass's values */
	_rd_load_clear = 1,
	/* begin: anything (every pixel will be drawn) */
	_rd_load_any = 2,
};

enum
{
	/* end: kept */
	_rd_store_keep = 0,
	/* end: not needed after the pass (a depth buffer only this pass reads) */
	_rd_store_discard = 1,
};

/* a pass's targets: each color target and the depth target, the level of
each drawn into, and what is done with their pixels. No pointers: recorded
as it is */
struct rd_pass_description
{
	uint32_t size;
	rd_target color[RD_COLOR_TARGETS];
	rd_target depth;
	uint8_t color_level[RD_COLOR_TARGETS], depth_level, pad0[3];
	uint8_t color_load[RD_COLOR_TARGETS], color_store[RD_COLOR_TARGETS];
	uint8_t depth_load, depth_store, pad1[2];
	uint32_t clear_color;
	float clear_depth;
	uint32_t clear_stencil;
};

/* a target's samples resolved into a texture's level (the 360's EDRAM out
to memory), then cleared there if asked, as Xenos resolves */
struct rd_resolve
{
	uint32_t size;
	/* the target's pixels (x0, y0, x1, y1), into texture's level at at */
	uint16_t rectangle[4], at[2];
	rd_texture texture;
	uint32_t level;
	/* then cleared: flags 1 color, 2 depth, 4 stencil; to these values */
	uint32_t clear_flags, clear_color;
	float clear_depth;
	uint32_t clear_stencil;
};

/* how the shown picture is encoded for the display */
enum
{
	_rd_output_sdr = 0,
	/* HDR10: Rec. 2020 colors, the PQ curve */
	_rd_output_hdr10 = 1,
	/* scRGB: linear, Rec. 709 colors, 1.0 at 80 nits */
	_rd_output_scrgb = 2,
};

/* ---------- programs

The game's two programs, made and set apart, as it does: its vertex program
(the Xbox's microcode words) and its pixel shader (the register combiners'
words, D3DPIXELSHADERDEF's: the order of the Xbox's pixel shader render
states, D3DRS_PSALPHAINPUTS0 0 to D3DRS_PSFINALCOMBINERCONSTANTS 56). A
backend pairs them at a draw. It translates them (the desktop's through
nv2a_vsh.c and nv2a_psh.c, as today) or, on the Xbox, makes them as they
are. The game also writes a few combiner words after it sets a pixel shader
(rd_set_pixel_word), and sets the pixel side's other state with the setters
below. What of that state picks the shader a translating backend makes is
the pixel variant (struct rd_pixel_variant): its hash is part of the
pipeline key. A look's options (per-pixel lighting, room above white) are
the backend's choices from the settings: never the game's, and never part of
the rd_ draw hash. A software renderer reads the same words */

/* the pixel shader's words (D3DRS_PS_MAX) */
#define RD_PIXEL_WORDS 57
/* (the texture modes' word, D3DPIXELSHADERDEF's PSTextureModes: the only
one whose Xbox render state isn't its number, D3DRS_PSTEXTUREMODES) */
#define RD_PIXEL_WORD_TEXTURE_MODES 54

struct rd_vertex_program_source
{
	uint32_t size;
	const uint32_t *words;
	uint32_t word_count;
	/* the forms the game draws it in (xgpu_shader_keys.h's bits: immediate,
	lit for each pixel, depth bias, the Light effects') */
	uint32_t forms;
};

/* ---------- state values: OpenGL's numbers, the Xbox's D3D8 values */

enum
{
	_rd_compare_never = 0x200,
	_rd_compare_less = 0x201,
	_rd_compare_equal = 0x202,
	_rd_compare_less_equal = 0x203,
	_rd_compare_greater = 0x204,
	_rd_compare_not_equal = 0x205,
	_rd_compare_greater_equal = 0x206,
	_rd_compare_always = 0x207,
};

enum
{
	_rd_blend_zero = 0,
	_rd_blend_one = 1,
	_rd_blend_source_color = 0x300,
	_rd_blend_inverse_source_color = 0x301,
	_rd_blend_source_alpha = 0x302,
	_rd_blend_inverse_source_alpha = 0x303,
	_rd_blend_destination_alpha = 0x304,
	_rd_blend_inverse_destination_alpha = 0x305,
	_rd_blend_destination_color = 0x306,
	_rd_blend_inverse_destination_color = 0x307,
	_rd_blend_source_alpha_saturate = 0x308,
	_rd_blend_constant_color = 0x8001,
	_rd_blend_inverse_constant_color = 0x8002,
	_rd_blend_constant_alpha = 0x8003,
	_rd_blend_inverse_constant_alpha = 0x8004,
};

enum
{
	_rd_blend_add = 0x8006,
	_rd_blend_minimum = 0x8007,
	_rd_blend_maximum = 0x8008,
	_rd_blend_subtract = 0x800a,
	_rd_blend_reverse_subtract = 0x800b,
};

enum
{
	_rd_stencil_zero = 0,
	_rd_stencil_invert = 0x150a,
	_rd_stencil_keep = 0x1e00,
	_rd_stencil_replace = 0x1e01,
	_rd_stencil_increment_saturate = 0x1e02,
	_rd_stencil_decrement_saturate = 0x1e03,
	_rd_stencil_increment = 0x8507,
	_rd_stencil_decrement = 0x8508,
};

/* cull mode and front face (GL_CW, GL_CCW) */
enum
{
	_rd_cull_none = 0,
	_rd_cull_clockwise = 0x900,
	_rd_cull_counterclockwise = 0x901,
};

enum
{
	_rd_fill_point = 0x1b00,
	_rd_fill_wireframe = 0x1b01,
	_rd_fill_solid = 0x1b02,
};

/* fog modes: the Xbox's D3DFOGMODE */
enum
{
	_rd_fog_none = 0,
	_rd_fog_exponential = 1,
	_rd_fog_exponential_squared = 2,
	_rd_fog_linear = 3,
};

/* primitives: the Xbox's D3DPRIMITIVETYPE. A backend whose GPU has no fans or
quads makes their indices itself */
enum
{
	_rd_primitive_points = 1,
	_rd_primitive_lines = 2,
	_rd_primitive_line_strip = 4,
	_rd_primitive_triangles = 5,
	_rd_primitive_triangle_strip = 6,
	_rd_primitive_triangle_fan = 7,
	_rd_primitive_quads = 8,
};

/* the color channels written: bits 1 red, 2 green, 4 blue, 8 alpha */
#define RD_WRITE_ALL 0xf

/* ---------- the pixel variant

The pixel side's state that picks the shader a translating backend makes
from a pixel program (its key there, as xgpu_program_key has it): the alpha
test, fog, each stage's alpha kill, color sign, texture coordinate index,
color key and the kind of texture it samples, the pixel shader's texture
modes, dot mapping and input textures, the combiner words the game wrote
after setting the program (its inputs, outputs, counts and modes), and
what only the game's code knows of the draw (extensions). The constant
words (D3DRS_PSCONSTANT0_0 to 1_7 and the final combiner's two:
RD_PIXEL_CONSTANT_WORD) are per-draw values, as rd_set_pixel_constants and
rd_set_final_constants give them, even when the game writes one through
rd_set_pixel_word: never part of the variant, so no pipeline is keyed on a
tint. A backend takes them with the draw (as uniforms), and the variant's
hash leaves their slots out even where their mask bits are set. The setters fill it, and a draw the stages' kinds from its
samplers' textures; rd_pixel_variant_hash names it in a pipeline key (64
bits), and rd_pipeline_prepare is given it to make the shader ahead of time.

The hash only names a variant: a backend keeps each pipeline's whole
variant and compares it on a hit, so two variants of the same hash never
share a shader. A word the game didn't write after setting the program (its
mask bit clear) is 0 in the variant, and isn't hashed.

A look's options (per-pixel lighting, room above white, multisampling) are
the backend's choices from the settings, never part of the variant */

/* extensions: what only the game's code knows of a draw, and its content
(OpenSauce's maps, MCC's), which picks the shader as the rest of the
variant does */
#define RD_EXTENSION_HDR_KIND_MASK 0x000000ffu /* halo_hdr_draw_kind's HALO_HDR_KIND_* bits */
#define RD_EXTENSION_HDR_KIND_SHIFT 0
#define RD_EXTENSION_OPENSAUCE_MODEL_MASK 0x0000ff00u /* _opensauce_model_*_bit, each a bit */
#define RD_EXTENSION_OPENSAUCE_MODEL_SHIFT 8
#define RD_EXTENSION_OPENSAUCE_LIGHTMAP_MASK 0x00ff0000u /* nv2a_pixel_shader_key.opensauce_lightmap */
#define RD_EXTENSION_OPENSAUCE_LIGHTMAP_SHIFT 16
#define RD_EXTENSION_MCC_BUMP_ATTENUATION 0x01000000u /* an MCC map's environment bump attenuation */

#define RD_TEXTURE_STAGES 4

struct rd_pixel_variant
{
	uint32_t size;
	uint32_t alpha_test, alpha_compare, fog, fog_mode;
	uint32_t alpha_kill[RD_TEXTURE_STAGES], color_sign[RD_TEXTURE_STAGES];
	uint32_t texture_coordinate_index[RD_TEXTURE_STAGES], color_key_operation[RD_TEXTURE_STAGES];
	/* _rd_texture_2d, _cube or _volume: what each stage's texture is */
	uint32_t texture_kind[RD_TEXTURE_STAGES];
	uint32_t texture_modes, dot_mapping, input_texture;
	/* RD_EXTENSION_* */
	uint32_t extensions;
	/* the combiner words written after the program was set: which, and to
	what (the program's own where a bit is clear) */
	uint32_t word_mask[2];
	uint32_t words[RD_PIXEL_WORDS];
};

/* (FNV-1a, 64 bits, in two 32-bit halves: a word's four bytes in) */
static inline void rd_hash_word(uint32_t hash[2], uint32_t word)
{
	int byte;

	for (byte = 0; byte < 4; byte++)
	{
		/* (hash ^= byte; hash *= 0x100000001b3, the halves carried by hand:
		the same on every machine and with any compiler) */
		uint32_t low = hash[0] ^ ((word >> (8 * byte)) & 0xff), high = hash[1];
		uint32_t product_low = (low & 0xffffu) * 0x1b3u;
		uint32_t middle = (low >> 16) * 0x1b3u + (product_low >> 16);

		hash[1] = high * 0x1b3u + (middle >> 16) + (low << 8);
		hash[0] = (product_low & 0xffffu) | (middle << 16);
	}
}

/* whether a pixel program word is a constant (a value with each draw, not
part of the variant): the combiners' two per stage (words 10 to 25) and
the final combiner's two (43 and 44) */
#define RD_PIXEL_CONSTANT_WORD(word) (((word) >= 10 && (word) <= 25) || (word) == 43 || (word) == 44)
/* (their bits in word_mask[0] and [1]) */
#define RD_PIXEL_CONSTANT_MASK0 0x03fffc00u
#define RD_PIXEL_CONSTANT_MASK1 0x00001800u

/* the variant's hash, 64 bits in hash[0] (low) and hash[1] (high): the same
on every machine. The combiner words whose mask bit is clear aren't hashed,
nor the constant words (RD_PIXEL_CONSTANT_WORD), nor their mask bits */
static inline void rd_pixel_variant_hash(const struct rd_pixel_variant *variant, uint32_t hash[2])
{
	const uint32_t *words = &variant->alpha_test;
	size_t index, count = (size_t)(variant->word_mask - words);

	hash[0] = 0x84222325u;
	hash[1] = 0xcbf29ce4u;
	for (index = 0; index < count; index++)
		rd_hash_word(hash, words[index]);
	rd_hash_word(hash, variant->word_mask[0] & ~RD_PIXEL_CONSTANT_MASK0);
	rd_hash_word(hash, variant->word_mask[1] & ~RD_PIXEL_CONSTANT_MASK1);
	for (index = 0; index < RD_PIXEL_WORDS; index++)
	{
		if ((variant->word_mask[index / 32] & (1u << (index % 32))) && !RD_PIXEL_CONSTANT_WORD(index))
			rd_hash_word(hash, variant->words[index]);
	}
}

/* ---------- the pipeline key

Everything a pipeline is made of, packed: equal keys are equal bytes, so a
backend hashes and compares them as bytes. What goes with each draw instead:
the stencil reference, the blend constant, the alpha reference, the depth
bias's amounts, the viewport and scissor, constants. Handles are numbers
within one session, so a warm-up list stores the programs' shader keys, the
pixel variant and the layout's elements, and the backend makes the key again
when it reads one. Built from rd_pipeline_key_clear, its values the codes
below */

struct rd_pipeline_key
{
	rd_vertex_program vertex_program;
	rd_pixel_program pixel_program;
	/* rd_pixel_variant_hash of the draw's pixel variant: low, high */
	uint32_t pixel_variant[2];
	rd_layout layout;
	/* rd_primitive_code, rd_cull_code, channels of color target 0, flags */
	uint8_t primitive, cull, color_write, flags;
	/* color, then alpha: rd_blend_code, rd_blend_operation_code; lines'
	width in pixels */
	uint8_t blend_source, blend_destination, blend_operation, line_width;
	/* front_face: the winding of a front face, in rd_cull_code's codes (1
	clockwise, 2 counterclockwise) */
	uint8_t alpha_source, alpha_destination, alpha_operation, front_face;
	/* rd_compare_code */
	uint8_t depth_compare, stencil_compare, stencil_read_mask, stencil_write_mask;
	/* front, then back: fail, depth fail, pass (rd_stencil_code) */
	uint8_t stencil_operations[6];
	uint8_t back_stencil_compare, more_flags;
	/* the targets' formats (rd_target formats), then their samples (1: one) */
	uint8_t color_format[RD_COLOR_TARGETS];
	uint8_t depth_format, samples, color_count, pad;
	/* (room for a later minor version's state: 0 until then) */
	uint8_t reserved[4];
};

enum
{
	_rd_pipeline_blend_bit = 1 << 0,
	_rd_pipeline_depth_test_bit = 1 << 1,
	_rd_pipeline_depth_write_bit = 1 << 2,
	_rd_pipeline_stencil_bit = 1 << 3,
	_rd_pipeline_two_sided_stencil_bit = 1 << 4,
	_rd_pipeline_wireframe_bit = 1 << 5,
	_rd_pipeline_alpha_to_coverage_bit = 1 << 6,
	_rd_pipeline_depth_bias_bit = 1 << 7,
};

/* more_flags: none yet (a later minor version's, 0 until then) */

static inline void rd_pipeline_key_clear(struct rd_pipeline_key *key)
{
	unsigned char *bytes = (unsigned char *)key;
	size_t index;

	for (index = 0; index < sizeof(*key); index++)
		bytes[index] = 0;
	key->color_write = RD_WRITE_ALL;
	key->line_width = 1;
	key->samples = 1;
	key->color_count = 1;
}

/* the codes the key keeps (0 up), from the setters' values */
static inline uint8_t rd_compare_code(uint32_t compare)
{
	return (uint8_t)((compare - _rd_compare_never) & 7);
}

static inline uint8_t rd_blend_code(uint32_t blend)
{
	if (blend <= _rd_blend_one)
		return (uint8_t)blend;
	if (blend >= _rd_blend_source_color && blend <= _rd_blend_source_alpha_saturate)
		return (uint8_t)(2 + blend - _rd_blend_source_color);
	return (uint8_t)(11 + ((blend - _rd_blend_constant_color) & 3));
}

static inline uint8_t rd_blend_operation_code(uint32_t operation)
{
	switch (operation)
	{
	case _rd_blend_subtract: return 1;
	case _rd_blend_reverse_subtract: return 2;
	case _rd_blend_minimum: return 3;
	case _rd_blend_maximum: return 4;
	default: return 0;
	}
}

static inline uint8_t rd_stencil_code(uint32_t operation)
{
	switch (operation)
	{
	case _rd_stencil_zero: return 1;
	case _rd_stencil_replace: return 2;
	case _rd_stencil_increment_saturate: return 3;
	case _rd_stencil_decrement_saturate: return 4;
	case _rd_stencil_invert: return 5;
	case _rd_stencil_increment: return 6;
	case _rd_stencil_decrement: return 7;
	default: return 0; /* keep */
	}
}

static inline uint8_t rd_cull_code(uint32_t cull)
{
	return (uint8_t)(cull == _rd_cull_clockwise ? 1 : cull == _rd_cull_counterclockwise ? 2 : 0);
}

static inline uint8_t rd_primitive_code(uint32_t primitive)
{
	return (uint8_t)primitive;
}

/* ---------- samplers and texture stages */

struct rd_sampler
{
	uint32_t size;
	rd_texture texture;
	/* addressing u, v, w: the Xbox's D3DTADDRESS (1 wrap, 2 mirror, 3 clamp,
	4 border, 5 clamp to edge) */
	uint8_t address[3];
	/* filters: the Xbox's D3DTEXTUREFILTERTYPE (0 none, 1 point, 2 linear,
	3 anisotropic, 4 quincunx, 5 gaussian cubic); the most anisotropy */
	uint8_t magnify, minify, mip, anisotropy, pad;
	uint32_t border;
	float lod_bias;
	uint32_t top_level;
};

/* a sampler's addressing (the Xbox's D3DTADDRESS) and filters (its
D3DTEXTUREFILTERTYPE) */
enum
{
	_rd_address_wrap = 1,
	_rd_address_mirror = 2,
	_rd_address_clamp = 3,
	_rd_address_border = 4,
	_rd_address_clamp_to_edge = 5
};

enum
{
	_rd_filter_none = 0,
	_rd_filter_point = 1,
	_rd_filter_linear = 2,
	_rd_filter_anisotropic = 3,
	_rd_filter_quincunx = 4,
	_rd_filter_gaussian_cubic = 5
};

/* the parts of a sampler rd_set_sampler_parts sets (1.1) */
enum
{
	_rd_sampler_texture_bit = 1 << 0,
	_rd_sampler_address_u_bit = 1 << 1,
	_rd_sampler_address_v_bit = 1 << 2,
	_rd_sampler_address_w_bit = 1 << 3,
	_rd_sampler_magnify_bit = 1 << 4,
	_rd_sampler_minify_bit = 1 << 5,
	_rd_sampler_mip_bit = 1 << 6,
	_rd_sampler_anisotropy_bit = 1 << 7,
	_rd_sampler_border_bit = 1 << 8,
	_rd_sampler_lod_bias_bit = 1 << 9,
	_rd_sampler_top_level_bit = 1 << 10,
	_rd_sampler_all = 0x7ff
};

/* the parts of the cull, depth, blend and texture stage state their parts
setters set (1.2) */
enum
{
	_rd_cull_mode_bit = 1 << 0,
	_rd_cull_front_face_bit = 1 << 1
};

enum
{
	_rd_depth_test_bit = 1 << 0,
	_rd_depth_write_bit = 1 << 1,
	_rd_depth_compare_bit = 1 << 2
};

enum
{
	_rd_blend_enable_bit = 1 << 0,
	_rd_blend_source_bit = 1 << 1,
	_rd_blend_destination_bit = 1 << 2,
	_rd_blend_operation_bit = 1 << 3
};

enum
{
	_rd_stage_alpha_kill_bit = 1 << 0,
	_rd_stage_color_key_operation_bit = 1 << 1,
	_rd_stage_color_key_color_bit = 1 << 2,
	_rd_stage_color_sign_bit = 1 << 3,
	_rd_stage_texture_coordinate_index_bit = 1 << 4,
	_rd_stage_bump_matrix_bit = 1 << 5,
	_rd_stage_bump_scale_bit = 1 << 6,
	_rd_stage_bump_offset_bit = 1 << 7,
	_rd_stage_all = 0xff
};

/* the parts of the alpha test rd_set_alpha_test_parts sets (1.4) */
enum
{
	_rd_alpha_test_enable_bit = 1 << 0,
	_rd_alpha_test_compare_bit = 1 << 1,
	_rd_alpha_test_reference_bit = 1 << 2
};

/* a stage's other state, which the pixel shader reads: the Xbox's texture
stage states (D3DTSS_ALPHAKILL, COLORKEYOP, COLORKEYCOLOR, COLORSIGN,
TEXCOORDINDEX, BUMPENVMAT00 to 11, BUMPENVLSCALE, BUMPENVLOFFSET). The first
four of alpha kill, color sign, coordinate index and color key operation are
in the pixel variant; the rest go with each draw */
struct rd_texture_stage
{
	uint32_t size;
	uint32_t alpha_kill, color_key_operation, color_key_color, color_sign;
	uint32_t texture_coordinate_index;
	float bump_matrix[4], bump_scale, bump_offset;
};

/* ---------- records

What a backend that builds pipelines (bgfx, and later Xenos, GX2, deko3d)
makes of the calls, as a backend that plays a frame later (the Switch's)
records them (_rd_capability_records_bit): a list of commands, each a kind
and the number of its record in that kind's list, all without pointers. The
original Xbox's backend has none: its setters are the Direct3D 8 calls
themselves */

enum
{
	_rd_command_pass_begin = 0, /* an rd_pass_description */
	_rd_command_pass_end = 1,
	_rd_command_clear = 2, /* an rd_clear_record */
	_rd_command_resolve = 3, /* an rd_resolve_record */
	_rd_command_copy = 4, /* an rd_copy_record */
	_rd_command_query_begin = 5, /* the slot in index */
	_rd_command_query_end = 6,
	_rd_command_timer_begin = 7,
	_rd_command_timer_end = 8,
	_rd_command_post = 9, /* an rd_post_record */
	_rd_command_marker_push = 10, /* the name in the frame's memory, at index */
	_rd_command_marker_pop = 11,
	_rd_command_draw = 12, /* an rd_draw_record */
	NUMBER_OF_RD_COMMANDS = 13
};

struct rd_command
{
	uint16_t kind, pad;
	uint32_t index;
};

struct rd_clear_record
{
	uint32_t flags, color, stencil;
	float depth;
	/* the rectangles (x0, y0, x1, y1 each) in the frame's memory, or none:
	the viewport */
	uint32_t rectangles_offset, rectangle_count;
	uint16_t viewport[4];
};

struct rd_resolve_record
{
	rd_target target;
	struct rd_resolve resolve;
};

struct rd_copy_record
{
	rd_target from, to;
	uint16_t rectangle[4], at[2];
};

struct rd_post_record
{
	uint32_t step;
	rd_target target;
};

/* the streams a recorded draw keeps (Halo's draws use 1 to 4): a backend
that records draws refuses a draw of more */
#define RD_RECORD_STREAMS 4

/* a stage's values that go with each draw */
struct rd_stage_values
{
	float bump_matrix[4], bump_scale, bump_offset;
	uint32_t color_key_color;
};

struct rd_draw_record
{
	rd_pipeline pipeline;
	/* indices: a buffer (or RD_FRAME_MEMORY) and where, or none */
	rd_buffer indices;
	uint32_t indices_offset, index_count;
	uint32_t first_vertex, vertex_count, base_vertex;
	/* in the frame's memory: vectors of four floats from register
	first_vertex_constant (-96 to 95); the combiners' constants as ARGB words
	(two a stage, then the final combiner's two); the registers no stream
	feeds (rd_set_vertex_attribute), four floats each for the registers in
	attribute_mask; and the stages' values (an rd_stage_values a stage, or
	RD_NO_OFFSET: the bump environment's, which only the water sets) */
	uint32_t vertex_constants_offset, vertex_constants_count;
	int32_t first_vertex_constant;
	uint32_t pixel_constants_offset, pixel_constants_count;
	uint32_t attributes_offset;
	uint16_t attribute_mask, pass;
	uint32_t stencil_reference, blend_constant, alpha_reference, fog_color, texture_factor;
	float fog_start, fog_end, fog_density;
	float depth_bias, slope_bias;
	uint16_t viewport[4], scissor[4];
	float depth_range[2];
	/* the visibility test it counts into, or -1 */
	int16_t query_slot;
	uint8_t stream_count, sampler_count;
	uint8_t index_byte_order, scissor_enabled, pad[2];
	uint32_t stage_values_offset;
	struct rd_stream streams[RD_RECORD_STREAMS];
	struct rd_sampler samplers[RD_TEXTURE_STAGES];
};

/* ---------- the port's own steps between the game's draws */

enum
{
	/* a 3D view is drawn: tone mapping, anti-aliasing, OpenSauce's post
	processing on it (the game's own screen effects are its draws, after) */
	_rd_post_view_done = 0,
	/* the frame is drawn, but for the port's overlay */
	_rd_post_frame_done = 1,
	NUMBER_OF_RD_POSTS = 2
};

/* ---------- the calls

State is set as the game sets it today, a part at a time, and holds until it
is set again; a draw draws with all of it. On a backend that builds
pipelines the setters only note what changed, and the draw looks its
pipeline up by key (made ahead of time where it can be: rd_pipeline_prepare).
On the original Xbox each setter is the Direct3D 8 call, or the few, it
stands for. Where the game sets one state of a group (one stencil
operation), the Xbox's backend keeps the group's others to set them again;
and immediate mode becomes frame memory and a draw where the Xbox wrote its
vertices into the push buffer: near zero cost, not zero, both to be measured
on the console before a file moves */

/* what this backend can do */
RD_API void rd_capabilities_get(struct rd_capabilities *capabilities);

/* the frame: begun before its first pass; ended with the picture shown, in
the output's encoding */
RD_API void rd_frame_begin(void);
RD_API void rd_frame_end(rd_target picture, uint32_t output);

/* memory for this frame's draws, valid for RD_FRAMES_IN_FLIGHT frames
(immediate draws' vertices, generated indices, a record's constants), at
offset in RD_FRAME_MEMORY: NULL if the frame's is used up */
RD_API void *rd_frame_alloc(uint32_t bytes, uint32_t *offset);

/* buffers (freed for good RD_FRAMES_IN_FLIGHT frames after their last draw) */
RD_API rd_buffer rd_buffer_make(uint32_t kind, uint32_t use, uint32_t bytes, const void *data);
/* a static buffer's bytes written again */
RD_API void rd_buffer_update(rd_buffer buffer, uint32_t offset, uint32_t bytes, const void *data);
RD_API void rd_buffer_free(rd_buffer buffer);
/* a ring's next bytes for this frame: nonzero, or 0 when the ring has no
room left this frame (frame memory then) */
RD_API int rd_ring_write(rd_buffer ring, uint32_t bytes, struct rd_ring_space *space);
RD_API rd_layout rd_layout_make(const struct rd_vertex_element *elements, uint32_t count);

/* textures, where they are */
RD_API rd_texture rd_texture_register(const struct rd_texture_source *source);
/* its texels written again: a level's rows first_row to last_row (both 0:
the whole texture), or its palette (RD_PALETTE_LEVEL) */
RD_API void rd_texture_written(rd_texture texture, uint32_t level, uint32_t first_row, uint32_t last_row);
RD_API void rd_texture_free(rd_texture texture);

/* targets */
RD_API rd_target rd_target_make(const struct rd_target_description *description);
/* a color target's pixels as a texture (all its levels), resolved first if
they need it */
RD_API rd_texture rd_target_texture(rd_target target);
/* its samples resolved now, into a texture's level, and cleared there if
asked (on the 360, out of EDRAM; else rd_target_texture does it when no
resolve was asked for) */
RD_API void rd_target_resolve(rd_target target, const struct rd_resolve *resolve);
/* a rectangle (x0, y0, x1, y1) of a target's pixels into another's, at at
(the game's CopyRects) */
RD_API void rd_target_copy(rd_target from, rd_target to, const uint16_t rectangle[4], const uint16_t at[2]);
/* a rectangle of its pixels read back into slot, read later with
rd_target_read_result, never waited for (screenshots, picture checks, the
HDR check; _rd_capability_target_read_bit) */
RD_API void rd_target_read(rd_target target, const uint16_t rectangle[4], uint32_t slot);
/* nonzero once slot's pixels are known, copied into pixels (rows of 32-bit
ARGB, or four halves for RGBA16F) */
RD_API int rd_target_read_result(uint32_t slot, void *pixels, uint32_t bytes);
RD_API void rd_target_free(rd_target target);

/* programs, each the game's */
RD_API rd_vertex_program rd_vertex_program_make(const struct rd_vertex_program_source *source);
RD_API void rd_vertex_program_free(rd_vertex_program program);
/* from the combiners' RD_PIXEL_WORDS words */
RD_API rd_pixel_program rd_pixel_program_make(const uint32_t *words);
RD_API void rd_pixel_program_free(rd_pixel_program program);

/* a pass: the targets the draws that follow go to, and what is done with
their pixels as it begins and ends */
RD_API void rd_pass_begin(const struct rd_pass_description *description);
RD_API void rd_pass_end(void);
/* within a pass: its pixels cleared (flags 1 color, 2 depth, 4 stencil; the
color's channels as the Xbox names them, 0x10 red to 0x80 alpha, none named
all four), in rectangles (x0, y0, x1, y1) or the viewport */
RD_API void rd_clear(uint32_t flags, const uint16_t *rectangles, uint32_t rectangle_count, uint32_t color,
	float depth, uint32_t stencil);
RD_API void rd_set_viewport(uint16_t x, uint16_t y, uint16_t width, uint16_t height, float minimum_z,
	float maximum_z);
RD_API void rd_set_scissor(int enabled, const uint16_t rectangle[4]);

/* the port's own step here (_rd_post), on this target */
RD_API void rd_post(uint32_t step, rd_target target);

/* the pipeline's state */
RD_API void rd_set_vertex_program(rd_vertex_program program);
RD_API void rd_set_pixel_program(rd_pixel_program program);
/* one of the pixel program's words (0 to RD_PIXEL_WORDS - 1, the Xbox's
pixel shader render state) written after it was set: until it is set again */
RD_API void rd_set_pixel_word(uint32_t word, uint32_t value);
RD_API void rd_set_layout(rd_layout layout);
RD_API void rd_set_blend(int enabled, uint32_t source, uint32_t destination, uint32_t operation);
RD_API void rd_set_alpha_blend(uint32_t source, uint32_t destination, uint32_t operation);
RD_API void rd_set_color_write(uint32_t channels);
RD_API void rd_set_depth(int test, int write, uint32_t compare);
RD_API void rd_set_depth_bias(int enabled);
/* front, and back while two-sided stencil is off */
RD_API void rd_set_stencil(int enabled, uint32_t compare, uint32_t read_mask, uint32_t write_mask, uint32_t fail,
	uint32_t depth_fail, uint32_t pass);
/* back (_rd_capability_two_sided_stencil_bit) */
RD_API void rd_set_back_stencil(int two_sided, uint32_t compare, uint32_t fail, uint32_t depth_fail, uint32_t pass);
RD_API void rd_set_cull(uint32_t cull, uint32_t front_face);
RD_API void rd_set_fill(uint32_t fill);
RD_API void rd_set_line_width(float width);
RD_API void rd_set_alpha_to_coverage(int enabled);
/* the pixel variant's state (and the reference, which goes with each draw) */
RD_API void rd_set_alpha_test(int enabled, uint32_t compare, uint32_t reference);
RD_API void rd_set_fog(int enabled, uint32_t mode, uint32_t color, float start, float end, float density);
/* the pixel shader's texture modes, dot mapping and input textures (the
Xbox's D3DRS_PSTEXTUREMODES, PSDOTMAPPING, PSINPUTTEXTURE) */
RD_API void rd_set_pixel_modes(uint32_t texture_modes, uint32_t dot_mapping, uint32_t input_texture);
RD_API void rd_set_texture_stage(uint32_t stage, const struct rd_texture_stage *texture_stage);
/* the draws' extensions (RD_EXTENSION_*) until set again */
RD_API void rd_set_pixel_extensions(uint32_t extensions);

/* what goes with each draw */
RD_API void rd_set_stencil_reference(uint32_t reference);
RD_API void rd_set_blend_constant(uint32_t argb);
/* the game's D3DRS_ZBIAS converted: in the depth buffer's units of 2^-24,
and per unit of slope */
RD_API void rd_set_depth_bias_amounts(float constant, float slope);
RD_API void rd_set_texture_factor(uint32_t argb);
/* the combiners' constants as ARGB words: a stage's two (stage 0 to 7), and
the final combiner's */
RD_API void rd_set_pixel_constants(uint32_t stage, uint32_t constant0, uint32_t constant1);
RD_API void rd_set_final_constants(uint32_t constant0, uint32_t constant1);
RD_API void rd_set_sampler(uint32_t stage, const struct rd_sampler *sampler);
/* vectors of four floats from register first: -96 to 95, as the Xbox's
192-constant mode numbers them */
RD_API void rd_set_constants(int32_t first, const float *vectors, uint32_t count);
/* the value a register no stream feeds reads in every vertex (the game's
SetVertexData outside Begin and End) */
RD_API void rd_set_vertex_attribute(uint32_t reg, const float value[4]);
/* at most RD_VERTEX_STREAMS; a backend that records draws takes
RD_RECORD_STREAMS */
RD_API void rd_set_streams(const struct rd_stream *streams, uint32_t count);
/* a buffer of 16-bit indices (or RD_FRAME_MEMORY), where, in which byte order */
RD_API void rd_set_indices(rd_buffer buffer, uint32_t offset, uint32_t byte_order);

/* draws */
RD_API void rd_draw(uint32_t primitive, uint32_t first_vertex, uint32_t vertex_count);
RD_API void rd_draw_indexed(uint32_t primitive, uint32_t first_index, uint32_t index_count, uint32_t base_vertex);

/* a pipeline made now, unseen, if this backend makes them (the loading
screen's warm-up), with the pixel variant its key names; nothing on one that
doesn't */
RD_API void rd_pipeline_prepare(const struct rd_pipeline_key *key, const struct rd_pixel_variant *variant);

/* visibility tests: a test's draws are counted into its slot, read a frame or
more later, never waited for */
RD_API void rd_query_begin(uint32_t slot);
RD_API void rd_query_end(uint32_t slot);
/* nonzero, with the count of samples, once the slot's last test is known */
RD_API int rd_query_result(uint32_t slot, uint32_t *samples);

/* GPU times (_rd_capability_timers_bit): the draws between begin and end in
slot, in microseconds, read a frame or more later */
RD_API void rd_timer_begin(uint32_t slot);
RD_API void rd_timer_end(uint32_t slot);
RD_API int rd_timer_result(uint32_t slot, uint32_t *microseconds);

/* a name for the draws until its pop, in a GPU capture (Xcode, RenderDoc,
PIX); nothing elsewhere */
RD_API void rd_marker_push(const char *name);
RD_API void rd_marker_pop(void);

#if RD_BACKEND_MINOR >= 1
/* (1.1) only the parts of a stage's sampler named (_rd_sampler_*_bit), the
others as they were: for a calling file that sets some of a sampler while
the game's files not yet moved set the rest, where what they leave there
differs from draw to draw (a stage's w addressing under the text) */
RD_API void rd_set_sampler_parts(uint32_t stage, uint32_t parts, const struct rd_sampler *sampler);
#endif

#if RD_BACKEND_MINOR >= 2
/* (1.2) only the parts named (_rd_cull_*_bit, _rd_depth_*_bit,
_rd_blend_*_bit, _rd_stage_*_bit), the others as they were: a moved file
sets exactly what it set before, while the files not yet moved set the
rest */
RD_API void rd_set_cull_parts(uint32_t parts, uint32_t cull, uint32_t front_face);
RD_API void rd_set_depth_parts(uint32_t parts, int test, int write, uint32_t compare);
RD_API void rd_set_blend_parts(uint32_t parts, int enabled, uint32_t source, uint32_t destination,
	uint32_t operation);
RD_API void rd_set_texture_stage_parts(uint32_t stage, uint32_t parts, const struct rd_texture_stage *texture_stage);
#endif

#if RD_BACKEND_MINOR >= 3
/* (1.3) a level of a texture the backend keeps the texels of (registered
with none), and of a cube map one face (_rd_cube_face_*; 0 otherwise),
mapped to be written: nonzero, with mapping filled in, or 0 if it can't be.
kind is the kind it was registered as (_rd_texture_2d, _cube, _volume), so
a backend needn't keep it. Written as the texture's layout says, then
unmapped: nonzero, or 0 if that failed */
RD_API int rd_texture_map(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level,
	struct rd_texture_mapping *mapping);
RD_API int rd_texture_unmap(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level);
#endif

#if RD_BACKEND_MINOR >= 4
/* (1.4) only the parts of the alpha test named (_rd_alpha_test_*_bit), the
others as they were */
RD_API void rd_set_alpha_test_parts(uint32_t parts, int enabled, uint32_t compare, uint32_t reference);
#endif

#if RD_BACKEND_MINOR >= 5
/* (1.5) a static buffer made with no data, written by the caller: bytes
from offset mapped (nonzero, with *data where to write them; 0 and NULL if
they can't be), written, and unmapped (nonzero, or 0 if that failed). use
is what it was made for, so a backend needn't keep it. As the game makes
its static vertex and index buffers (rasterizer_xbox_hardware_geometry.c) */
RD_API int rd_buffer_map(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, void **data);
RD_API int rd_buffer_unmap(rd_buffer buffer, uint32_t use);
#endif

#if RD_BACKEND_MINOR >= 6
/* (1.6) the depth bias as the game's z bias, a whole number: a constant of
-bias and a slope of a quarter of that (the Xbox's D3DRS_ZBIAS). As the
debug drawing sets the developer's z bias (rasterizer_xbox_debug.c) */
RD_API void rd_set_z_bias(uint32_t bias);
#endif

#if RD_BACKEND_MINOR >= 7
/* (1.7) a visibility test read back as the game reads it
(rasterizer_xbox_widgets.c's lens flares):
- rd_query_finish: rd_query_end, and nonzero, or 0 if the test couldn't be
  ended;
- rd_query_poll: the slot's count as it stands, never waited for: 1 once it
  is known, 0 while it isn't, or the backend's own negative code if reading
  it failed (for the log). Wherever it returns, *samples is the count the
  backend has for the slot and *test the number of the test that count is
  of (the backend numbers the tests as they end, from 1, wrapping at 2^32
  and never 0). A backend that doesn't number them gives whatever stamp it
  has, or 0: the original Xbox's is its hardware time stamp, cut to 32
  bits. Only the port's counts read it (rasterizer_lights.c, builds that
  never wait).
A console that waits for a count (the original Xbox's) polls until it is
known, so a backend there (Xenos, GX2) has to move the GPU along on a poll
that finds it pending (a kick or a flush), or the wait never ends */
RD_API int rd_query_finish(uint32_t slot);
RD_API int rd_query_poll(uint32_t slot, uint32_t *samples, uint32_t *test);
#endif

#if RD_BACKEND_MINOR >= 8
/* (1.8) a buffer over the caller's memory, where it is, as a texture is
registered: bytes of a use (_rd_buffer_vertices, _rd_buffer_indices16) at
memory, which stays the caller's for as long as the buffer (until
rd_buffer_free) and which the caller writes itself, each time between
rd_buffer_map_as and rd_buffer_unmap of the bytes it writes (the map gives
the caller's own memory back). A backend that draws from memory of its own
copies what is unmapped. None if it can't be made. As the decals keep their
vertices (rasterizer_xbox_decals.c: a cache in the game state's memory).
A registered buffer can't be given new memory, since the memory is the
caller's: a backend with memory of its own keeps its copy, and at a
_rd_map_discard it waits for the draws already made from that copy or
moves to another copy of its own */
RD_API rd_buffer rd_buffer_register(uint32_t use, void *memory, uint32_t bytes);
/* (1.8) bytes from offset mapped as rd_buffer_map maps them, saying how
(_rd_map_*): a ring's, a static buffer's or a registered one's. One map of a
buffer at a time: rd_buffer_unmap names no bytes, so a backend that copies
what was written keeps the last map's range until its unmap */
RD_API int rd_buffer_map_as(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, uint32_t how,
	void **data);
/* (1.8) the value a register no stream feeds reads, in a vertex format
(_rd_vertex_float1 to _float4, _color, _short2, _ubyte4n; a float format's
missing values 0, 0, 1): as the game gives it (SetVertexData4f, 2f, 4ub, 2s
and Color), where rd_set_vertex_attribute takes four floats */
RD_API void rd_set_vertex_attribute_as(uint32_t reg, uint32_t format, const void *value);
#endif

/* (a later minor version's calls go here, each inside
#if RD_BACKEND_MINOR >= its minor) */

#ifdef RD_BACKEND_HEADER
#include RD_BACKEND_HEADER
#endif

#endif
