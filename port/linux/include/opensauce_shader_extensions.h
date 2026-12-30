/*
OPENSAUCE_SHADER_EXTENSIONS.H

OpenSauce's shader extensions (port/common/modes/opensauce/game/opensauce_shader_extensions.c):
a model shader in a map built with OpenSauce's tools may carry, in its tag's
padding, a base normal map, two detail normal maps, a specular color map and
specular lighting, which OpenSauce draws for each pixel. The bgfx renderer
draws them (d3d8_bgfx.inl, nv2a_psh.c) on such maps alone, with
display.opensauce_effects; nothing changes on any other map, and OpenGL
draws every map as before.
*/

#ifndef OPENSAUCE_SHADER_EXTENSIONS_H
#define OPENSAUCE_SHADER_EXTENSIONS_H

/* ---------- what a model draw hands the renderer */

/* the extension's parts (OpenSauce's shader_extension_usage bits 0 to 3; 4 is the directional
lightmaps') */
enum
{
	_opensauce_model_normal_map_bit = 0,
	_opensauce_model_detail_normal_bit,
	_opensauce_model_specular_map_bit,
	_opensauce_model_specular_lighting_bit,
	NUMBER_OF_OPENSAUCE_MODEL_BITS
};
#define OPENSAUCE_MODEL_FLAG(bit) (1 << (bit))

/* the textures' places in opensauce_model_draw.textures */
enum
{
	_opensauce_model_texture_base_normal = 0,
	_opensauce_model_texture_detail_normal_1,
	_opensauce_model_texture_detail_normal_2,
	_opensauce_model_texture_specular_color,
	NUMBER_OF_OPENSAUCE_MODEL_TEXTURES
};

/* the values' rows (the pixel shader's os_model uniform, nv2a_psh.c) */
enum
{
	/* base normal coefficient, its z coefficient, the specular color map's
	alpha as the exponent's mask (1) or not (0) */
	_opensauce_model_row_normal = 0,
	/* each detail normal map's weight (1 when it has one) and coefficient */
	_opensauce_model_row_detail,
	/* the specular color map's exponent and coefficient, the specular
	lighting's exponent and coefficient */
	_opensauce_model_row_specular,
	/* each detail normal map's scale, u and v, of the base map's coordinates */
	_opensauce_model_row_detail_scale,
	NUMBER_OF_OPENSAUCE_MODEL_ROWS
};

struct opensauce_model_draw
{
	/* _opensauce_model_*_bit */
	unsigned char features;
	/* each part's texture (the game's D3DBaseTexture), NULL where it has none */
	void const *textures[NUMBER_OF_OPENSAUCE_MODEL_TEXTURES];
	float rows[NUMBER_OF_OPENSAUCE_MODEL_ROWS][4];
};

/* the renderer's (d3d8_gl.c): the model draws until the next call are an
OpenSauce shader's with these parts (NULL: none). Only bgfx draws them */
void xgpu_opensauce_model_draw(
	struct opensauce_model_draw const *draw);

/* the same for an environment shader's lightmap draws: a BSP's directional
lightmaps (OpenSauce's lighting shader). textures[0] to [2] are the three
directional lightmaps; _opensauce_model_normal_map_bit, the shader's bump map
bends the light they give (rows[_opensauce_model_row_normal]'s first two) */
void xgpu_opensauce_lightmap_draw(
	struct opensauce_model_draw const *draw);

/* whether the renderer draws them (bgfx's) */
int xgpu_opensauce_model_supported(
	void);

/* ---------- the game's part */

/* (the 64-bit desktop builds alone, whose bgfx renderer draws them: the
32-bit and console builds' game code is as it was) */
#if defined(HALO_CUSTOM_EDITION) && defined(HALO_MAP_LIST) && defined(HALO_64BIT) && \
	!defined(HALO_WINDOW_TRANSLATED) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE) && \
	!defined(HALO_SWITCH_CONSOLE)

#define OPENSAUCE_SHADER_EXTENSIONS

struct shader;

/* the map's tags checked (opensauce_map.c): its model shaders' extensions read */
void opensauce_shader_extensions_tags_loaded(
	void *tag_instances,
	long tag_count);

/* the map unloaded: none */
void opensauce_shader_extensions_map_unloaded(
	void);

/* a model shader's draw (rasterizer_xbox_models.c): its extension handed to
the renderer for the draws until the end */
void opensauce_shader_extensions_model_begin(
	struct shader const *shader);
void opensauce_shader_extensions_model_end(
	void);

struct bitmap_data;

/* the lightmap page the environment's next lightmap draws are lit from
(rasterizer_xbox_environment.c: one of the current BSP's lightmap bitmaps,
NULL for none) */
void opensauce_shader_extensions_lightmap_page(
	struct bitmap_data const *lightmap_bitmap);

/* an environment shader's lightmap draw (rasterizer_xbox_environment.c):
the current BSP's directional lightmaps for its page handed to the renderer
for it, where the shader and the BSP's lightmap set have them */
void opensauce_shader_extensions_lightmap_begin(
	struct shader const *shader);
void opensauce_shader_extensions_lightmap_end(
	void);

#else

#define opensauce_shader_extensions_model_begin(shader) ((void)(shader))
#define opensauce_shader_extensions_model_end() ((void)0)
#define opensauce_shader_extensions_lightmap_page(lightmap_bitmap) ((void)(lightmap_bitmap))
#define opensauce_shader_extensions_lightmap_begin(shader) ((void)(shader))
#define opensauce_shader_extensions_lightmap_end() ((void)0)

#endif

#endif
