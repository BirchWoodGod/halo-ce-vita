/*
The call trace's driver for rasterizer_xbox_plasma_energy.c: a plasma
shader with both noise maps, drawn without runtime parameters, then with
colors and exponents (its tint, intensity and offset sources), then with
plasma energy turned off.
*/

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "shaders/shader_definitions.h"

void trace(char const *format, ...);
double trace_pow(double base, double exponent);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_frame_begin_parameters global_frame_parameters;
struct pixel_shader_definition pixel_shader;
static real const white[3] = { 1.0f, 1.0f, 1.0f };
const union real_rgb_color *global_real_rgb_white = (const union real_rgb_color *)white;

/* the shader: a shader's header, then the plasma's definition */
static union { real reals[512]; byte bytes[2048]; } shader_memory;

double halo_pow(double base, double exponent)
{
	return trace_pow(base, exponent);
}

struct shader *shader_get_and_verify_type(struct shader *shader, short shader_type)
{
	trace("shader_get_and_verify_type %d\n", shader_type);
	(void)shader;
	return (struct shader *)shader_memory.bytes;
}

void rasterizer_set_texture(short stage, short bitmap_type, short bitmap_index, long bitmap_definition_index,
	short bitmap_sequence_index)
{
	trace("rasterizer_set_texture %d %d %d %ld %d\n", stage, bitmap_type, bitmap_index, bitmap_definition_index,
		bitmap_sequence_index);
}

void rasterizer_set_vertex_shader_permutation(short a, short b, short c)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", a, b, c);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned int const *words = (unsigned int const *)definition;
	unsigned int index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / 4; index++)
		trace(" %x", words[index]);
	trace("\n");
}

short rasterizer_transparent_geometry_get_primary_vertex_type(struct transparent_geometry_group const *group)
{
	(void)group;
	return 3;
}

void rasterizer_transparent_geometry_group_draw__internal(struct transparent_geometry_group const *group,
	boolean has_lightmap)
{
	(void)group;
	trace("rasterizer_transparent_geometry_group_draw__internal %d\n", has_lightmap);
}

void rasterizer_plasma_energy_draw(struct transparent_geometry_group const *group);

/* the group's fields the plasma reads: its permutation (the bitmap sequence)
and runtime parameters, where the shared group has them on a 64-bit build,
and as the Xbox laid them out on a 32-bit one */
#ifdef HALO_64BIT
#define GROUP_SEQUENCE_OFFSET offsetof(struct transparent_geometry_group, shader_permutation_index)
#define GROUP_RUNTIME_OFFSET offsetof(struct transparent_geometry_group, animation)
#define GROUP_BYTES sizeof(struct transparent_geometry_group)
#else
#define GROUP_SEQUENCE_OFFSET 0x10
#define GROUP_RUNTIME_OFFSET 0x6C
#define GROUP_BYTES 0x70
#endif

int main(void)
{
	static real const colors[4][3] = { { 0.5f, 0.25f, 1.0f }, { 1, 0, 0 }, { 0, 1, 0 }, { 0.75f, 0.5f, 0.25f } };
	static real const exponents[4] = { 0.5f, 0.75f, 2.0f, 0.125f };
	void const *runtime[2];
	union { void *align; byte bytes[GROUP_BYTES]; } group;
	byte *plasma = shader_memory.bytes + sizeof(struct shader);
	int index, pass;

	d3d8_log_begin();
	for (index = 0; index < 512; index++)
		shader_memory.reals[index] = 0.25f + (real)(index % 37) * 0.125f;
	/* the sources (intensity, offset, color) and the noise maps */
	*(short *)(plasma + 0x04) = 2;
	*(short *)(plasma + 0x0C) = 3;
	*(short *)(plasma + 0x58) = 4;
	*(long *)(plasma + 0xB8) = 0x00120034;
	*(long *)(plasma + 0x100) = 0x00560078;
	global_frame_parameters.game_time_sec = 12.375f;
	runtime[0] = colors;
	runtime[1] = exponents;
	for (pass = 0; pass < 3; pass++)
	{
		csmemset(&group, 0, sizeof(group));
		*(short *)(group.bytes + GROUP_SEQUENCE_OFFSET) = 5;
		if (pass == 1)
			*(void const **)(group.bytes + GROUP_RUNTIME_OFFSET) = runtime;
		rasterizer_debug_options.plasma_energy_enabled = pass < 2;
		trace("== pass %d\n", pass);
		rasterizer_plasma_energy_draw((struct transparent_geometry_group const *)group.bytes);
	}
	d3d8_log_end();
	return 0;
}
