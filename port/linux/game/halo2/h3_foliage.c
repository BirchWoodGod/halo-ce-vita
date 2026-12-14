/*
H3_FOLIAGE.C (h3-foliage1) - a Halo 3 level's decorators: the engine's side (h3_foliage.h).

Each frame of the player's window, after the level's opaque surfaces and before its transparent ones (render.c,
HALO3_HOOK_FOLIAGE): the view (the world-to-clip matrix the vertex shaders are given, as modern_lighting_scene.c makes
it; its six planes; the camera), the sun of the level's atmosphere, handed to h3_foliage_make.inc's
h3_foliage_level_frame, which culls the BSP's decorator groups and draws them (h3_foliage_gl.inc).

The light at a placement (render-foliage RF-6, round 1): the level's lightmap texel under it - the ray down from just
above it to the first lightmapped surface, as an object's or a particle's light is sampled (object_lights.c) - as the
frame holds it: x 2 where the lightmap holds half its light (rfix5's overbright), so its square is the light x the
bake's exposure. Read only: nothing here writes the game's state.

Only where the frame pass draws (h3_frame_pass_drawing: a float frame, one window) and on a Halo 3 level.
HALO_H3_FOLIAGE_ROUND1=0: nothing drawn here (and the make keeps rfix6's decorators).
*/

#include "cseries.h"
#include "h3_foliage.h"

void (*halo_h3_foliage_draw)(struct halo_h3_foliage_frame const *frame) = NULL;
void (*halo_h3_foliage_release)(void) = NULL;

int h3_foliage_round1(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_FOLIAGE_ROUND1");

		on = !(setting && *setting && !atoi(setting));
	}
	return on;
}

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structures.h"
#include "structures/structure_vector_tests.h"
#include "bitmaps/bitmap_group.h"
#include "cache/texture_cache.h"
#include "h3_frame.h"
#include "h2_lighting.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
int h3_frame_pass_drawing(void);
void sample_lightmap(struct structure_material *material, struct bitmap_data *bitmap, struct structure_surface const *surface, real s,
	real t, real_rgb_color *color);

/* (a lightmapped surface's vertex as the material stores it: position, packed normal, binormal, tangent, coordinate) */
struct foliage_environment_vertex
{
	real_point3d position;
	unsigned long normal, binormal, tangent;
	real_point2d texcoord;
};

int h3_foliage_light_at(float const position[3], float light[3], float normal[3])
{
	static real_vector3d const downs[2] = { { 0.0f, 0.0f, -3.0f }, { 0.0f, 0.0f, -12.0f } };
	struct structure_bsp *structure = global_structure_bsp_get();
	int attempt;

	if (!structure || structure->lightmap_group.index == NONE)
		return FALSE;
	for (attempt = 0; attempt < 2; attempt++)
	{
		real_point3d from, at;
		short lightmap_index, material_index;
		long surface_index;
		real s, t;
		struct structure_lightmap *lightmap;
		struct structure_material *material;
		struct bitmap_data *bitmap;
		real_rgb_color color;
		float scale;

		from.x = position[0];
		from.y = position[1];
		from.z = position[2] + 0.3f;
		if (!structure_test_vector(&from, &downs[attempt], &at, &lightmap_index, &material_index, &surface_index, &s, &t))
			continue;
		if (lightmap_index < 0 || lightmap_index >= structure->lightmaps.count)
			continue;
		lightmap = TAG_BLOCK_GET_ELEMENT(&structure->lightmaps, lightmap_index, struct structure_lightmap);
		if (lightmap->bitmap_index == NONE || material_index < 0 || material_index >= lightmap->materials.count || surface_index < 0 ||
			surface_index >= structure->surfaces.count)
		{
			continue;
		}
		material = TAG_BLOCK_GET_ELEMENT(&lightmap->materials, material_index, struct structure_material);
		if (material->lightmap_vertices.type != _rasterizer_vertex_type_environment_lightmap_uncompressed &&
			material->lightmap_vertices.type != _rasterizer_vertex_type_environment_lightmap_compressed)
		{
			continue;
		}
		bitmap = bitmap_group_try_and_get_bitmap(structure->lightmap_group.index, lightmap->bitmap_index);
		if (!bitmap || !texture_cache_bitmap_load(bitmap))
			continue;
		sample_lightmap(material, bitmap, TAG_BLOCK_GET_ELEMENT(&structure->surfaces, surface_index, struct structure_surface), s, t, &color);
		/* (the surface's face normal: its triangle's corners - the orientation check's, HALO_H3_FOLIAGE_DUMP) */
		if (normal)
		{
			struct structure_surface const *surface = TAG_BLOCK_GET_ELEMENT(&structure->surfaces, surface_index, struct structure_surface);
			struct foliage_environment_vertex const *v = (struct foliage_environment_vertex const *)xbox_pointer(material->compressed_vertex_data.address);
			float a[3], b[3], length;
			int k;

			normal[0] = normal[1] = normal[2] = 0.0f;
			if (v && surface->vertex_indices[0] < material->vertices.count && surface->vertex_indices[1] < material->vertices.count &&
				surface->vertex_indices[2] < material->vertices.count)
			{
				for (k = 0; k < 3; k++)
				{
					a[k] = v[surface->vertex_indices[1]].position.n[k] - v[surface->vertex_indices[0]].position.n[k];
					b[k] = v[surface->vertex_indices[2]].position.n[k] - v[surface->vertex_indices[0]].position.n[k];
				}
				normal[0] = a[1] * b[2] - a[2] * b[1];
				normal[1] = a[2] * b[0] - a[0] * b[2];
				normal[2] = a[0] * b[1] - a[1] * b[0];
				length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
				if (length > 1e-9f)
					for (k = 0; k < 3; k++)
						normal[k] /= length;
				/* (facing up: the ray came down onto it) */
				if (normal[2] < 0.0f)
					for (k = 0; k < 3; k++)
						normal[k] = -normal[k];
			}
		}
		scale = h2_lighting_h3_overbright() ? 2.0f : 1.0f;
		light[0] = color.red * scale;
		light[1] = color.green * scale;
		light[2] = color.blue * scale;
		return TRUE;
	}
	return FALSE;
}

void h3_foliage_render(int primary)
{
	struct h3_foliage_view view;
	struct render_frustum const *frustum = &global_window_parameters.frustum;
	int column, row, k;
	static int debug = -100;

	if (!primary || !h3_foliage_round1() || !halo3_mode_active() || !halo_h3_foliage_draw || !h3_frame_pass_drawing() ||
		!frustum->projection_valid)
	{
		return;
	}
	if (debug == -100)
		debug = getenv("HALO_H3_FOLIAGE_DEBUG") ? atoi(getenv("HALO_H3_FOLIAGE_DEBUG")) : getenv("HALO_H3_FOLIAGE_LOG") ? -1 : 0;
	memset(&view, 0, sizeof(view));
	/* (as rasterizer_set_frustum_z gives the vertex shaders: modern_lighting_scene.c's frame_make) */
	for (column = 0; column < 4; column++)
	{
		for (row = 0; row < 4; row++)
		{
			real const *n = frustum->world_to_view.n[row];
			real value = n[0] * frustum->projection_matrix[0][column] + n[1] * frustum->projection_matrix[1][column] +
				n[2] * frustum->projection_matrix[2][column];

			if (row == 3)
				value += frustum->projection_matrix[3][column];
			view.world_to_clip[column * 4 + row] = value;
		}
	}
	/* (the planes of D3D's clip volume, -w <= x, y <= w, 0 <= z <= w: rows of the matrix - world_to_clip[r * 4 + c] is
	row r, column c of clip = M p) */
	{
		float m[4][4];
		int r, c;

		for (r = 0; r < 4; r++)
			for (c = 0; c < 4; c++)
				m[r][c] = view.world_to_clip[r * 4 + c];
		for (k = 0; k < 4; k++)
		{
			view.planes[0][k] = m[3][k] + m[0][k];
			view.planes[1][k] = m[3][k] - m[0][k];
			view.planes[2][k] = m[3][k] + m[1][k];
			view.planes[3][k] = m[3][k] - m[1][k];
			view.planes[4][k] = m[2][k];
			view.planes[5][k] = m[3][k] - m[2][k];
		}
		for (r = 0; r < 6; r++)
		{
			float length = sqrtf(view.planes[r][0] * view.planes[r][0] + view.planes[r][1] * view.planes[r][1] +
				view.planes[r][2] * view.planes[r][2]);

			if (length > 1e-6f)
				for (k = 0; k < 4; k++)
					view.planes[r][k] /= length;
		}
	}
	view.camera[0] = global_window_parameters.camera.position.x;
	view.camera[1] = global_window_parameters.camera.position.y;
	view.camera[2] = global_window_parameters.camera.position.z;
	{
		struct h3_frame_level const *f = h3_frame_level();

		if (f && f->valid && (f->level.sun[0] != 0.0f || f->level.sun[1] != 0.0f || f->level.sun[2] != 0.0f))
		{
			float length = sqrtf(f->level.sun[0] * f->level.sun[0] + f->level.sun[1] * f->level.sun[1] + f->level.sun[2] * f->level.sun[2]);

			for (k = 0; k < 3; k++)
				view.sun[k] = f->level.sun[k] / length;
		}
		else
			view.sun[2] = 1.0f;
	}
	view.debug = debug;
	if (debug < 0)
	{
		static float logged[3];

		if (fabsf(logged[0] - view.sun[0]) + fabsf(logged[1] - view.sun[1]) + fabsf(logged[2] - view.sun[2]) > 0.01f)
		{
			platform_log("h3 foliage: the sun (toward it) %.3f %.3f %.3f", view.sun[0], view.sun[1], view.sun[2]);
			memcpy(logged, view.sun, sizeof(logged));
		}
	}
	h3_foliage_level_frame(&view);
}

#else

int h3_foliage_light_at(float const position[3], float light[3], float normal[3])
{
	(void)position;
	(void)light;
	(void)normal;
	return 0;
}

void h3_foliage_render(int primary)
{
	(void)primary;
}

#endif
