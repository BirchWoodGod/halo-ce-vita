/*
H3_FOLIAGE.C - a Halo 3 level's decorators: the engine's side (h3_foliage.h).

Each frame of the player's window, after the level's opaque surfaces and before its transparent ones (render.c,
HALO3_HOOK_FOLIAGE): the view (the world-to-clip matrix the vertex shaders are given, as modern_lighting_scene.c makes
it; its six planes; the camera), the sun of the level's atmosphere, handed to h3_foliage_make.inc's
h3_foliage_level_frame, which culls the BSP's decorator groups and draws them (h3_foliage_gl.inc).

The light at a placement: its own baked light, read at
the make from its bytes (no lightmap is read); here only the bake's exposure is handed on, the frame holding the root of
light x it. Read only: nothing here writes the game's state.

Only where the frame pass draws (h3_frame_pass_drawing: a float frame, one window) and on a Halo 3 level.
HALO_H3_FOLIAGE_ROUND1=0: nothing drawn here (and the make keeps the older decorators). The make keeps them too
when h3_foliage_draw_possible says this draw cannot run.
*/

#include "cseries.h"
#include "h3_foliage.h"
#include "../halo3/h3_decorator_places.h"

void (*halo_h3_foliage_draw)(struct halo_h3_foliage_frame const *frame) = NULL;
void (*halo_h3_foliage_release)(void) = NULL;
int (*halo_h3_foliage_capable)(void) = NULL;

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
#include "h3_frame.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
int h3_frame_pass_drawing(void);
int h3_frame_enabled(void);

/* the window count is not known yet when a level is made (the local players are made after it), so split
screen is drawn here too (h3_foliage_render: every window, its colour as the level's there) and only the frame pass's
switch decides with the GL side */
int h3_foliage_draw_possible(void)
{
	return h3_foliage_round1() && halo_h3_foliage_draw && halo_h3_foliage_capable && halo_h3_foliage_capable() &&
		h3_frame_enabled();
}

void h3_foliage_render(int primary)
{
	struct h3_foliage_view view;
	struct render_frustum const *frustum = &global_window_parameters.frustum;
	int column, row, k;
	static int debug = -100;

	/* (a count of the batched draw's frame, where a renderer has none: h3_decorator_places.h) */
	if (h3_decorator_batch_enabled())
		h3_decorator_batch_render(primary);
	if (!primary || !h3_foliage_round1() || !halo3_mode_active() || !halo_h3_foliage_draw || !h3_frame_enabled() ||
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
		/* (the sun sets' sun colour - the level atmosphere's sun colour, its peak 1. Inferred: the measured rules give
		The Ark's constant (0.844 0.722 0.571, toward -0.455 0.542 0.707) but not where the program's constant comes from -
		not yet known. Off by default until that is confirmed (the atmosphere's sun is 83 degrees
		from the measured one on The Ark); HALO_H3_FOLIAGE_SUN_LIGHT=1: on) */
		{
			float most = 0.0f;

			for (k = 0; k < 3; k++)
				if (f && f->valid && f->level.sun_intensity[k] > most)
					most = f->level.sun_intensity[k];
			for (k = 0; k < 3; k++)
				view.sun_colour[k] = most > 0.0f && getenv("HALO_H3_FOLIAGE_SUN_LIGHT") && atoi(getenv("HALO_H3_FOLIAGE_SUN_LIGHT")) ?
					f->level.sun_intensity[k] / most : 0.0f;
		}
		view.bake_exposure = f && f->valid && f->bake_exposure > 0.0f ? f->bake_exposure : 1.0f;
		/* (split screen - no frame pass, so no doubling texture pass either: a level texel shows at half the
		root the pass would take back to light; the decorators the same) */
		view.display_scale = h3_frame_pass_drawing() ? 1.0f : 0.5f;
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

int h3_foliage_draw_possible(void)
{
	return 0;
}

/* (no instanced draw here: the batched one, when it is switched on - h3_decorator_places.h) */
void h3_foliage_render(int primary)
{
	if (h3_decorator_batch_enabled())
		h3_decorator_batch_render(primary);
}

#endif
