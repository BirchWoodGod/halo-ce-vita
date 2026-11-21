/*
H2_RENDER_PORT.C

(port) Halo 2 mode's render hooks that need this engine's shader and
render structures: what Project Ark's rasterizer_xbox_environment.c asks
of h2_materials_render.c on a Halo 2 level, called from the fork's own
(port/linux/include/halo2_hooks.h). Nothing here runs on a Halo CE map: no
Halo CE shader carries a Halo 2 material's extension.
*/

#include "cseries.h"
#include "h2_materials.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

boolean halo2_mode_active(void);

/* the environment's lightmap pass on a Halo 2 level: the lightmap as Halo
2's - its bump relative to the flat surface (h2_material_lightmap_program);
with a self-illumination map, the lightmap unbumped, unless its glow is
added after the texture pass as Halo 2 adds it (Ark's h2_glow_added: an
opaque shader of the builder's _h2_material_glow_added_bit). lightmap_ok:
the pass draws the lightmap normally (none missing, the normal modes) */
void halo2_mode_material_lightmap(void const *shader, void *pixel_shader, short self_illumination_map, int alpha_tested,
	int lightmap_ok)
{
	struct pixel_shader_definition *ps = pixel_shader;
	struct h2_material_extension const *extension;
	boolean glow_added;

	if (!halo2_mode_active() || !(extension = h2_material_extension_get(shader)))
		return;
	glow_added = (extension->flags & _h2_material_glow_added_bit) && self_illumination_map != NONE && !alpha_tested;
	if (self_illumination_map != NONE && !glow_added)
		ps->alpha_inputs[4] = 0x20200000;
	if ((self_illumination_map == NONE || glow_added) && lightmap_ok)
		h2_material_lightmap_program(extension, ps, ps->final_combiner_constant_0, alpha_tested ? TRUE : FALSE);
}
