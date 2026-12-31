/*
HALO2_HOOKS.H

(port) The engine's calls into Halo 2 mode (port/linux/game/halo2_mode.c),
each a macro written on a line of the engine's own: without HALO_HALO2
they are nothing, and every unit compiles line for line as it did (the
debug memory's and the asserts' lines unchanged), which
tools/port_neutrality_check.py proves. Force-included with the prefix
header (halo_linux_prefix.h).
*/

#ifndef HALO2_HOOKS_H
#define HALO2_HOOKS_H

#ifdef HALO_HALO2

#include "halo2_prototypes.h"

/* (main.c, each pass of the main loop) Halo 2's own front end: its main
menu's level asked for, its lobby's state (port/linux/game/halo2/h2_menu.c) */
#define HALO2_HOOK_MAIN_LOOP() \
	{ extern void halo2_mode_menu_update(void); extern void halo2_test_commands_update(void); \
	halo2_mode_menu_update(); halo2_test_commands_update(); }

/* (main.c main_lost_map) Halo 2's main menu scene has no player to lose */
#define HALO2_HOOK_LOST_MAP() \
	{ extern int halo2_mode_menu_scene(void); if (halo2_mode_menu_scene()) return; \
	if (halo2_mode_active() && local_player_get_player_index(0) != NONE) { long halo2_unit = player_get(local_player_get_player_index(0))->unit_index; \
	platform_log("main: the game lost: the first player's unit %08lx%s", (unsigned long)halo2_unit, \
	halo2_unit != NONE && !object_try_and_get(halo2_unit) ? " (no longer an object)" : ""); } }

/* (players.c player_spawn) Halo 2 mode: the player's own species, Spartan or
Elite, from its appearance (port/linux/game/halo2/player_models.c; the host
decides, every machine sees the unit it sent) */
#define HALO2_HOOK_PLAYER_UNIT(player_index, unit_definition_index) \
	{ extern long player_models_unit(long, long); (unit_definition_index) = player_models_unit((player_index), (unit_definition_index)); }

/* (network_client_manager.c, a player's join asked for) Halo 2 mode's menus
choose no Halo profile for the first player: the one its appearance belongs
to, so the host gives the player its own colour (halo2_mode.c) */
#define HALO2_HOOK_JOIN_PROFILE(local_player_index, profile) \
	{ extern void halo2_mode_join_profile(short, struct player_profile *); halo2_mode_join_profile((local_player_index), (profile)); }

/* (players.c player_spawn) nor any to spawn: its camera is its own */
#define HALO2_HOOK_PLAYER_SPAWN() \
	{ extern int halo2_mode_menu_scene(void); if (halo2_mode_menu_scene()) return; }

/* (cinematics.c cinematic_start) its flythrough shows no letterbox */
#define HALO2_HOOK_CINEMATIC_LETTERBOX(letterbox) \
	{ extern int halo2_mode_menu_scene(void); if (halo2_mode_menu_scene()) (letterbox) = FALSE; }

/* (hud.c hud_draw_screen) Halo 2's menu drawn over its scene in the HUD's
place: the HUD ended and left */
#define HALO2_HOOK_HUD_MENU() \
	{ extern int halo2_mode_menu_draw(void); if (halo2_mode_menu_draw()) { rasterizer_hud_end(); return; } }

/* (ui_widget.c, the screens drawn) Halo 2's lobby over this engine's, the
whole screen */
#define HALO2_HOOK_UI_LOBBY(first) \
	{ extern int halo2_mode_menu_lobby_shown(void); extern int halo2_mode_menu_lobby_draw(rectangle2d const *); \
	extern int halo2_mode_menu_lobby_see_through(void); \
	if ((first) && halo2_mode_menu_lobby_shown()) { rectangle2d halo2_whole; \
	halo2_whole.x0 = (short)(-(halo_screen_width() - 640) / 2); halo2_whole.x1 = (short)(640 + (halo_screen_width() - 640) / 2); \
	halo2_whole.y0 = 0; halo2_whole.y1 = 480; if (!halo2_mode_menu_lobby_see_through()) draw_quad(&halo2_whole, 0xFF070C18); \
	halo2_mode_menu_lobby_draw(&halo2_whole); } }

/* (ui_widget.c) whether Halo 2's lobby is shown: this engine's code-drawn
lobby (lobby_screen.c) not drawn under it */
#define HALO2_LOBBY_SHOWN() \
	(__extension__ ({ extern int halo2_mode_menu_lobby_shown(void); halo2_mode_menu_lobby_shown(); }))

/* (ui_widget.c, a screen's events) taken by Halo 2's lobby over it */
#define HALO2_HOOK_UI_HOLD(widget_index, event, controller) \
	{ extern int halo2_mode_menu_lobby_holds_input(void); \
	if ((widget_index) == 0 && halo2_mode_menu_lobby_holds_input()) { while (get_next_event(&(event), (controller))) ; \
	memset(&(event), 0, sizeof(event)); } }

/* (ui_widget.c, START pressed in a game) a Halo 2 level's own pause menu
opened in this engine's place (the first controller's; a Halo 3 mission's in
split screen any player's); on Halo 2's front end (its main menu's scene
is a game to this engine) START is the front end's own button, any
controller's: no pause screen of this engine over it */
#define HALO2_HOOK_PAUSE(controller_index, result) \
	{ extern int halo2_mode_menu_pause_open(void); extern int halo2_mode_menu_scene(void); \
	if (!widget_globals.active_widgets[controller_index] && halo2_mode_menu_scene()) return (result); \
	{ extern int halo2_mode_menu_pause_open_controller(short); \
	if (!widget_globals.active_widgets[controller_index] && halo2_mode_menu_pause_open_controller((short)(controller_index))) return (result); } }

/* (hs.c hs_function_get) a Halo 2 level's own script functions, past this
engine's (port/linux/game/halo2/h2_scripts.c: H2_SCRIPTS_FUNCTION_BASE) */
#define HALO2_HOOK_HS_FUNCTION(function_index) \
	{ extern unsigned char h2_scripts_function_index_valid(short); \
	extern struct hs_function_definition *h2_scripts_function_get(short); \
	if ((function_index) >= 0x4000 && h2_scripts_function_index_valid(function_index)) \
		return h2_scripts_function_get(function_index); }

/* (hs_runtime.c) whether a call's index is a Halo 2 level's own function */
#define HALO2_HS_FUNCTION_VALID(function_index) \
	(__extension__ ({ extern unsigned char h2_scripts_function_index_valid(short); \
	(function_index) >= 0x4000 && h2_scripts_function_index_valid(function_index); }))

/* (hs.c hs_scenario_postprocess) a Halo 2 level's scripts given functions
by name there, in place of this engine's postprocess */
#define HALO2_HOOK_HS_POSTPROCESS(scenario, success, restore, saved) \
	{ extern unsigned char h2_scripts_level(void); extern unsigned char h2_scripts_postprocess(struct scenario *); \
	extern void hs_scenario_scripts_disable(struct scenario *); \
	if (h2_scripts_level()) { if (!h2_scripts_postprocess(scenario)) { data_delete_all(hs_syntax_data); \
	hs_scenario_scripts_disable(scenario); (success) = FALSE; } if (restore) hs_syntax_data = (saved); return (success); } }

/* (hs_runtime.c, each tick's scripts run) a Halo 2 level's script state */
#define HALO2_HOOK_HS_UPDATE() \
	{ extern unsigned char h2_scripts_level(void); extern void h2_scripts_update(void); extern void halo3_mode_update(void); \
	if (h2_scripts_level()) h2_scripts_update(); halo3_mode_update(); }

/* (rasterizer_xbox_environment.c, the diffuse texture pass) a Halo 2
level's lightmap holds half its light: the texture pass doubles it, the
source's colour times the destination's added to itself
(port/linux/game/halo2/h2_lighting.c h2_lighting_overbright) */
/* (the doubled blend doubles the alpha too - the specular mask the later passes read reaches 2 on a
Halo 3 level, in step with the doubled diffuse; it rests on the frame being a float target there, h3_frame.c) */
#define HALO2_HOOK_ENVIRONMENT_OVERBRIGHT(normal) \
	{ extern int halo2_mode_environment_overbright(void); \
	if ((normal) && halo2_mode_environment_overbright()) D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR); }

/* (hud.c) a Halo 2 level's own HUD (port/linux/game/halo2/h2_hud.c) drawn
in place of this engine's weapon and unit HUD and its damage chevrons:
whether it was, and whether the last one drawn was */
#define HALO2_HUD_DRAWN(local_player_index, unit_index) \
	(__extension__ ({ extern int halo2_mode_hud_draw(short, long); halo2_mode_hud_draw((local_player_index), (unit_index)); }))
#define HALO2_HUD_SHOWN() \
	(__extension__ ({ extern int halo2_mode_hud_shown(void); halo2_mode_hud_shown(); }))

/* (game_engine.c) a Halo 2 level's game rules (port/linux/game/halo2/
h2_rules.c): which vehicles it places, its items and vehicles coming back
by Halo 2's rules, its starting grenades */
#define HALO2_HOOK_VEHICLE_PLACEMENT(placement) \
	{ extern int halo2_mode_rules_vehicle_placement(void const *, int *); int halo2_allowed; \
	if (halo2_mode_rules_vehicle_placement((placement), &halo2_allowed)) return halo2_allowed; }
/* (game_engine.c) a Halo 3 level's vehicle kept as it is: its tags are
not the kit's globals' multiplayer vehicles the remap knows */
#define HALO2_HOOK_VEHICLE_REMAP(definition_index) \
	{ extern int halo2_mode_rules_vehicle_remap(void); if (halo2_mode_rules_vehicle_remap()) return (definition_index); }
#define HALO2_HOOK_ITEMS() \
	{ extern int halo2_mode_rules_update_items(void); if (halo2_mode_rules_update_items()) return; }
#define HALO2_HOOK_STARTING_GRENADES(nine, fragmentation, plasma) \
	{ extern void halo2_mode_rules_starting_grenades(int, long *, long *); \
	halo2_mode_rules_starting_grenades((nine), (fragmentation), (plasma)); }

/* (object_lights.c) a Halo 2 level's object lit as Halo 2 lights it
(port/linux/game/halo2/h2_lighting.c): the lightmap under it at its full
light, its cluster sky's ambient (an indoor cluster's - marked 'h2in' at
0x18 by h2_level.c - handed as -1: no sky's), and Halo 2's ambient, sun,
bounce and shadow from that light */
#define HALO2_HOOK_OBJECT_LIGHTMAP(color) \
	{ extern void halo2_mode_object_lightmap_color(float *); halo2_mode_object_lightmap_color(color); }
#define HALO2_HOOK_OBJECT_SKY(position, structure_bsp) \
	{ extern int halo2_mode_lighting_overbright(void); extern void halo2_mode_object_sky(float const *); \
	if (halo2_mode_lighting_overbright()) { struct location halo2_location; float halo2_sky[3] = { 0.0f, 0.0f, 0.0f }; \
	scenario_location_from_point(&halo2_location, (position)); \
	if (halo2_location.cluster_index != NONE && VALID_INDEX(halo2_location.cluster_index, (structure_bsp)->clusters.count)) { \
	short halo2_sky_index = TAG_BLOCK_GET_ELEMENT(&(structure_bsp)->clusters, halo2_location.cluster_index, \
	struct structure_cluster)->sky_index; struct sky *halo2_s = halo2_sky_index != NONE ? scenario_get_sky(halo2_sky_index) : NULL; \
	if (halo2_s) memcpy(halo2_sky, (char const *)halo2_s + 0x48, sizeof(halo2_sky)); \
	if (*(unsigned long const *)((char const *)TAG_BLOCK_GET_ELEMENT(&(structure_bsp)->clusters, halo2_location.cluster_index, \
	struct structure_cluster) + 0x18) == 0x6832696EUL) halo2_sky[0] = -1.0f; } halo2_mode_object_sky(halo2_sky); } }
#define HALO2_HOOK_OBJECT_TERMS(lighting, lightmap_color, accuracy, diffuse_color, radiosity_normal) \
	{ extern int halo2_mode_object_terms(float const *, float, float const *, float *, float *, float *, float *, \
	float *, float *); \
	if (halo2_mode_object_terms((lightmap_color)->n, (accuracy), (diffuse_color)->n, (lighting)->ambient_color.n, \
	(lighting)->distant_lights[0].color.n, (lighting)->distant_lights[1].color.n, (lighting)->shadow_color.n, \
	(lighting)->reflection_tint_color.rgb.n, &(lighting)->reflection_tint_color.alpha)) \
		(lighting)->distant_lights[1].direction = *(radiosity_normal); }

/* (rasterizer_xbox_environment.c, the lightmap pass) a Halo 2 material's
lightmap as Halo 2's (port/linux/game/halo2/h2_render_port.c) */
#define HALO2_HOOK_MATERIAL_LIGHTMAP(shader_environment, pixel_shader, lightmap_ok) \
	{ extern void halo2_mode_material_lightmap(void const *, void *, short, int, int); \
	halo2_mode_material_lightmap((shader_environment), (pixel_shader), \
	(shader_environment)->environment.self_illumination.map.index, \
	TEST_FLAG((shader_environment)->environment.flags, _shader_environment_alpha_tested_bit) ? 1 : 0, (lightmap_ok)); }

/* (rasterizer_xbox_environment.c, the lightmap pass's draw) display.lighting "max": a Halo 2 material's lightmap lit
again for each pixel by a program of its own (h2_render_port.c), and the program taken away after the draw */
#define HALO2_HOOK_MATERIAL_LIGHTMAP_MAX(shader_environment, material_color, lightmap_ok) \
	{ extern void halo2_mode_material_lightmap_max(void const *, unsigned long, short, int, int); \
	halo2_mode_material_lightmap_max((shader_environment), (material_color), \
	(shader_environment)->environment.self_illumination.map.index, \
	TEST_FLAG((shader_environment)->environment.flags, _shader_environment_alpha_tested_bit) ? 1 : 0, (lightmap_ok)); }
#define HALO2_HOOK_MATERIAL_LIGHTMAP_END() { extern void halo2_mode_material_lightmap_end(void); halo2_mode_material_lightmap_end(); }

/* (rasterizer_xbox_environment.c's texture and lightmap passes) a Halo 3 level's material drawn per pixel by
its own program from its textures as the disc stores them (port/linux/game/halo2/h3_tex4.inc); HALO3_HOOK_TEX4_END
after the draw gives the translated programs back */
#define HALO3_HOOK_TEX4_TEXTURE_PASS(shader_environment, normal_mode) \
	{ extern boolean h3_tex4_texture_pass(void const *, int, float); \
	h3_tex4_texture_pass((shader_environment), (normal_mode), global_frame_parameters.game_time_sec); }
#define HALO3_HOOK_TEX4_LIGHTMAP_PASS(shader_environment, material_color, bump_scale, self_illumination_map, lightmap_ok) \
	{ extern boolean h3_tex4_lightmap_pass(void const *, unsigned long, float const *, short, int, float); \
	h3_tex4_lightmap_pass((shader_environment), (material_color), (bump_scale), (self_illumination_map), (lightmap_ok), \
	global_frame_parameters.game_time_sec); }
#define HALO3_HOOK_TEX4_END() { extern void h3_tex4_pass_end(void); h3_tex4_pass_end(); }
/* (an object's light is not capped) a Halo 3 level's model draws - not the sky's - with
their lights, reflection and self-illumination at a quarter (the NV2A's vertex colours and combiners stop at 1) and the
draw's colour times 4 into the float frame (d3d8_gl.c, nv2a_psh.c's _xgpu_hdr_tag_h3_object): h3_object_light.c */
#define HALO3_HOOK_MODEL_BEGIN(sky, parameters) \
	{ extern void h3_model_scale_begin(int, int, int, long); h3_model_scale_begin((sky), (parameters)->effect.type, \
	TEST_FLAG((parameters)->geometry_flags, _rasterizer_geometry_first_person_bit) ? 1 : 0, (parameters)->unique_identifier); }
#define HALO3_HOOK_MODEL_END() { extern void h3_model_scale_end(void); h3_model_scale_end(); }
#define HALO3_HOOK_MODEL_LIGHTING(c) \
	{ extern float h3_model_scale_light(void); extern void h3_obj8_point_lights(void const *); \
	float h3_s_ = h3_model_scale_light(); int h3_i_; \
	h3_obj8_point_lights(&(c).point_lights[0]); \
	if (h3_s_ != 1.0f) { \
		for (h3_i_ = 0; h3_i_ < MAXIMUM_RENDERED_POINT_LIGHTS; h3_i_++) { \
			(c).point_lights[h3_i_].color.red *= h3_s_; (c).point_lights[h3_i_].color.green *= h3_s_; \
			(c).point_lights[h3_i_].color.blue *= h3_s_; } \
		for (h3_i_ = 0; h3_i_ < MAXIMUM_RENDERED_DISTANT_LIGHTS; h3_i_++) { \
			(c).distant_lights[h3_i_].color.red *= h3_s_; (c).distant_lights[h3_i_].color.green *= h3_s_; \
			(c).distant_lights[h3_i_].color.blue *= h3_s_; } \
		(c).ambient_color.red *= h3_s_; (c).ambient_color.green *= h3_s_; (c).ambient_color.blue *= h3_s_; } }
#define HALO3_HOOK_MODEL_DRAW(self_illumination, perpendicular, parallel) \
	{ extern float h3_model_scale_light(void); float h3_s_ = h3_model_scale_light(); \
	if (h3_s_ != 1.0f) { (self_illumination).red *= h3_s_; (self_illumination).green *= h3_s_; \
		(self_illumination).blue *= h3_s_; (perpendicular).alpha *= h3_s_; (parallel).alpha *= h3_s_; } } \
	HALO3_HOOK_MODEL_DRAW_FLAG(1)
#define HALO3_HOOK_MODEL_DRAW_FLAG(on) { extern void h3_model_scale_draw(int); h3_model_scale_draw(on); }
/* a model draw's fog constants (the final combiner's planar colour, its error, the
atmospheric colour x density: out = (1 - v0.a) r0 c0.a + v0.a c0 + c1[5] - v0.a c0[5]) at the quarter its lights are
given, for the draw's colour x 4 (d3d8_gl.c, nv2a_psh.c) - fog no longer x4 at distance */
#define HALO3_HOOK_MODEL_FOG(cc0, cc0_error, cc1) \
	{ extern float h3_model_scale_light(void); float h3_f_ = h3_model_scale_light(); \
	if (h3_f_ != 1.0f) { (cc0).red *= h3_f_; (cc0).green *= h3_f_; (cc0).blue *= h3_f_; \
		(cc0_error).red *= h3_f_; (cc0_error).green *= h3_f_; (cc0_error).blue *= h3_f_; \
		(cc1).red *= h3_f_; (cc1).green *= h3_f_; (cc1).blue *= h3_f_; } }
/* (a Halo 3 material drawn through the model path per pixel - h3_obj8.inc) before the
model draw's vertex program is chosen: its reflection permutation where the draw is drawn there; before it draws: its
program and textures; after: the translated programs again. environment: the shader is an environment shader (the
Scarab's hull drawn as a model) */
/* (rfix9, the rfix7 audit's L3: a planar-fogged draw keeps its permutation and the translated programs) */
/* (a Halo 3 sky's draws of one shader begin: its layer's own atmosphere - h3_frame.c h3_sky_layer_shader) */
#define HALO3_HOOK_SKY_LAYER(shader) { extern void h3_sky_layer_shader(void const *); h3_sky_layer_shader((shader)); }
#define HALO3_HOOK_OBJ8_PERMUTATION(shader, environment, permutation) \
	HALO3_HOOK_SKY_LAYER(shader) \
	{ extern int h3_obj8_wanted(void const *, int); extern void h3_obj8_planar_fog(int); \
	h3_obj8_planar_fog((permutation) == _model_vertex_shader_permutation_planar_fog); \
	if ((permutation) != _model_vertex_shader_permutation_planar_fog && h3_obj8_wanted((shader), (environment))) \
		(permutation) = _model_vertex_shader_permutation_reflection; }
#define HALO3_HOOK_OBJ8_BEGIN(shader, environment, lighting, alpha_tested, blended, true_fog) \
	{ extern void h3_obj8_begin(void const *, int, void const *, void const *, void const *, int, int, int); \
	h3_obj8_begin((shader), (environment), (lighting), &global_window_parameters.camera, &global_window_parameters.frustum, \
		(alpha_tested) ? 1 : 0, (blended) ? 1 : 0, (true_fog) ? 1 : 0); }
#define HALO3_HOOK_OBJ8_END() { extern void h3_obj8_end(void); h3_obj8_end(); }
/* (h3_obj8.inc) a model draw's change colours (its render animation's four), before HALO3_HOOK_OBJ8_BEGIN */
#define HALO3_HOOK_OBJ8_COLOURS(colours) { extern void h3_obj8_colours(void const *); h3_obj8_colours((colours)); }
#define HALO3_HOOK_TEX4_DRAW_BEGIN(shader_environment) \
	{ extern void h3_tex4_draw_begin(void const *); h3_tex4_draw_begin(shader_environment); }
/* (rasterizer_xbox.c rasterizer_set_texture_bitmap_data) a Halo 3 level's bitmap set at a stage drawn from its
texels at the size the disc stores (h3_tex4.inc's substitutes) */
#define HALO3_HOOK_TEX4_STAGE(stage, bitmap, texture) \
	{ extern void h3_tex4_stage(short, long, short, short, long, void const *); \
	h3_tex4_stage((stage), (bitmap)->tag_index, (bitmap)->width, (bitmap)->height, (bitmap)->pixels_offset, (texture)); }

/* (structure_render.c, after the environment's texture pass) a Halo 3
level's self-illumination added, unlit and not times the base map, as Halo 3
adds it (rasterizer_xbox_environment.c rasterizer_environment_glow_*: its
materials of h3_level.c's _h2_material_glow_added_bit) */
#define HALO2_HOOK_ENVIRONMENT_GLOW() \
	{ extern boolean rasterizer_environment_glow_begin(void); extern void rasterizer_environment_glow_end(void); \
	extern void rasterizer_environment_glow_lightmap_begin(struct bitmap_data const *); \
	extern void rasterizer_environment_glow_draw(struct shader const *, short, long, long, long, struct vertex_buffer const *); \
	if (rasterizer_environment_glow_begin()) { structure_render_pass(render.environment_surface_indices, \
	render.environment_surface_count, structure_render_globals.environment_triangles_index, \
	rasterizer_environment_glow_lightmap_begin, rasterizer_environment_glow_draw, NULL, NULL); \
	rasterizer_environment_glow_end(); } }

/* (rasterizer_xbox_environment.c, the texture pass) a Halo 2 material's
detail maps: scaled along v apart from u, three of them blended */
#define HALO2_HOOK_DETAIL_ASPECT(shader_environment, constants) \
	{ extern void halo2_mode_material_detail_aspect(void const *, float *, float *); \
	halo2_mode_material_detail_aspect((shader_environment), &(constants)[0].j, &(constants)[0].l); }
/* (rasterizer_xbox_environment.c, a surface's specular lightmap pass) a
Halo 2 material's own lightmap specular drawn in its place (the end of that
file; h2_render_port.c) */
#define HALO2_HOOK_SPECULAR_LIGHTMAP(shader, bitmap_index, dynamic_triangles, first_triangle, count, vertices) \
	{ boolean rasterizer_environment_halo2_specular_lightmap_draw(struct shader const *, short, long, long, long, \
	struct vertex_buffer const *); if (rasterizer_environment_halo2_specular_lightmap_draw((shader), (bitmap_index), \
	(dynamic_triangles), (first_triangle), (count), (vertices))) return; }

#define HALO2_HOOK_TEXTURE_PASS(shader_environment, pixel_shader, normal_mode) \
	{ extern void halo2_mode_material_texture_pass(void const *, void *, int); \
	halo2_mode_material_texture_pass((shader_environment), (pixel_shader), (normal_mode)); }

/* (d3d8_gl.c, a sampler's anisotropy) at least a Halo 2 level's own while
its bitmaps are read full size (h2_texture_sidecar.c: Ark's PC tier, 8) */
#define HALO2_ANISOTROPY_FLOOR(anisotropy) (__extension__ ({ extern int halo_texture_anisotropy_floor; \
	__typeof__(anisotropy) halo2_anisotropy_ = (anisotropy); \
	halo_texture_anisotropy_floor > 0 && (__typeof__(anisotropy))halo_texture_anisotropy_floor > halo2_anisotropy_ ? \
	(__typeof__(anisotropy))halo_texture_anisotropy_floor : halo2_anisotropy_; }))

/* (d3d8_gl.c, a draw's program) the draw's vertex program with a Halo 2
pass's own fragment program while one is set (halo_custom_fragment_program:
the water's, Project Ark's) - NULL otherwise, the translated programs; and
that program's uniforms (h2u) */
#define HALO2_CUSTOM_PROGRAM(program, immediate) (__extension__ ({ \
	struct program_entry *halo2_custom_program_entry(struct vertex_shader_object *, BOOL); \
	halo2_custom_program_entry((program), (immediate)); }))
#define HALO2_CUSTOM_UNIFORMS(entry) { void halo2_custom_uniforms(struct program_entry *); halo2_custom_uniforms(entry); }
struct program_entry;
struct program_entry *halo2_custom_uniforms_then(struct program_entry *entry);
/* (game_state_xbox.c) the profile's saved game file: savegame_h2.bin for a
Halo 2 campaign level's (its checkpoints, Save and Quit, Resume), apart from
the Halo CE campaign's savegame.bin (h2_port_stubs.c) */
char const *halo2_save_file_name(void);
/* (game_state_xbox.c) the profile's folder, a separator last: the active
profile's, or in a game the last one found (h2_port_stubs.c) */
int halo2_profile_directory(char *path);
/* (game_state.c game_state_save) a Halo 2 campaign level's checkpoint, also
written as the profile's saved game: TRUE (asked with TRUE) when it is one,
savegame_h2.bin chosen until it is called again with FALSE */
int halo2_checkpoint_to_profile(int begin);
/* (rasterizer_xbox_models.c, an opaque model part drawn) a Halo 2
material's per-pixel pass over it (bump, specular; the end of that file) */
/* (not over a part the per-pixel material program drew - h3_obj8.inc) */
/* (rasterizer_xbox_models.c, a model part's combiners set) a Halo 3 two change colour material's secondary colour
(rasterizer_model_h3_secondary: a Halo 3 level's alone) */
#define HALO3_HOOK_MODEL_SECONDARY(shader_model, vertices, dynamic_vertices) \
	{ void rasterizer_model_h3_secondary(struct shader_model_definition const *, boolean); \
	rasterizer_model_h3_secondary((shader_model), (vertices) ? (vertices)->type == _rasterizer_vertex_type_model_compressed : \
		rasterizer_dynamic_vertices_get_type(dynamic_vertices) == _rasterizer_vertex_type_model_compressed); }
#define HALO2_MODEL_PASS(shader_model, permutation, triangles, dynamic_triangles, count, vertices, dynamic_vertices, \
	decal) { void rasterizer_model_h2_pass_after_part(struct shader_model_definition const *, short, \
	struct triangle_buffer const *, long, long, struct vertex_buffer const *, long, boolean); extern int h3_obj8_drew(void); \
	if (!h3_obj8_drew()) rasterizer_model_h2_pass_after_part((shader_model), (permutation), (triangles), (dynamic_triangles), (count), \
	(vertices), (dynamic_vertices), (decal)); }

/* (rasterizer_xbox_water.c) a Halo 2 level's water: no depth written
(its flag 4, h2_level.c), and drawn by Halo 2's own pass (flag 5) - the
scene copied before the ripple target is bound, then the pass instead of
this engine's reflection pass */
#define HALO2_WATER_DEPTH_WRITE(flags) && !(TEST_FLAG((flags), 4) && __extension__ ({ boolean halo2_mode_active(void); halo2_mode_active(); }))
#define HALO2_HOOK_WATER_BEGIN(group, water) \
	{ void rasterizer_halo2_water_begin(struct transparent_geometry_group const *, struct shader_transparent_water_definition const *); \
	rasterizer_halo2_water_begin((group), (water)); }
#define HALO2_HOOK_WATER_DRAW(group, water, vertex_type, permutation_index, write_depth) \
	{ boolean rasterizer_halo2_water_draw(struct transparent_geometry_group const *, struct shader_transparent_water_definition *, \
		short, short, boolean); \
	if (rasterizer_halo2_water_draw((group), (water), (vertex_type), (permutation_index), (write_depth))) return; }

/* (object_lights.c lights_prepare_for_object_static) a Halo 2 level's
object: a cinematic's or a PRT object's light in place of the sample */
#define HALO2_HOOK_OBJECT_STATIC_BEGIN(object_index, lighting) \
	{ boolean halo2_object_static_begin(long, struct render_lighting *); void halo3_object_light_reset(void); \
	halo3_object_light_reset(); if (halo2_object_static_begin((object_index), (lighting))) return; }

/* (scenery.c scenery_place) a Halo 2 level's scenery: its baked light's
key and its placement's scale */
#define HALO2_HOOK_SCENERY_PLACE(object_index, scenario_scenery) \
	{ void halo2_scenery_placed(long, struct scenario_scenery_datum *); halo2_scenery_placed((object_index), (scenario_scenery)); }

/* (first_person_weapons.c) a Halo 2 weapon's first-person model has its
own arms (h2_weapons.c flags it): no hands drawn with it - their table not
made - and the weapon drawn by its own table alone, as Project Ark's */
#define HALO2_FP_OWN_ARMS_SKIP(weapon_definition, first_person_weapon) \
	(__extension__ ({ boolean halo2_mode_active(void); \
	!(halo2_mode_active() && TEST_FLAG((weapon_definition)->weapon.flags, _weapon_first_person_model_has_hands_bit)) || \
	((first_person_weapon)->hands_node_remapping_table_valid = FALSE); })) &&
#define HALO2_FP_OWN_ARMS(weapon_definition, first_person_weapon) \
	|| ((first_person_weapon)->weapon_node_remapping_table_valid && __extension__ ({ boolean halo2_mode_active(void); \
	halo2_mode_active() && TEST_FLAG((weapon_definition)->weapon.flags, _weapon_first_person_model_has_hands_bit); }))

/* (first_person_weapons.c) a weapon's first-person model and animation graph for the unit that holds it: an Elite's own
set on a Halo 2 level (h2_dual_fp.c) */
#define HALO2_FP_MODEL(weapon_definition, unit_index) \
	(__extension__ ({ long h2_fp_model(struct weapon_definition const *, long); h2_fp_model((weapon_definition), (unit_index)); }))
#define HALO2_FP_ANIMATIONS(weapon_definition, unit_index) \
	(__extension__ ({ long h2_fp_animations(struct weapon_definition const *, long); h2_fp_animations((weapon_definition), (unit_index)); }))

/* (first_person_weapons.c) the rate a first-person weapon's sway moves by: a Halo 2 weapon's own where it has one
(h2_dual_fp.c), the engine's otherwise */
#define HALO2_FP_SWAY(weapon_definition, kind, rate) \
	(__extension__ ({ real h2_fp_sway_rate(struct weapon_definition const *, short, real); h2_fp_sway_rate((weapon_definition), (kind), (rate)); }))

/* (first_person_weapons.c) the updates a first-person weapon's walk is blended in (starting TRUE) or out over: a Halo 2
level's (h2_dual_fp.c), the engine's otherwise */
#define HALO2_FP_MOVING_BLEND(starting, frames) \
	(__extension__ ({ short h2_fp_moving_blend(boolean, short); h2_fp_moving_blend((starting), (frames)); }))

/* (first_person_weapons.c) a Halo 2 weapon's first-person offset */
#define HALO2_HOOK_FP_OFFSET(weapon_definition, node_matrices, node_count) \
	{ boolean halo2_mode_active(void); \
	void halo2_first_person_offset(struct weapon_definition const *, struct real_matrix4x3 *, long); \
	void h2_dual_fp_right_arm(struct weapon_definition const *, struct real_matrix4x3 *, long); \
	if (halo2_mode_active()) { halo2_first_person_offset((weapon_definition), (node_matrices), (long)(node_count)); \
	h2_dual_fp_right_arm((weapon_definition), (node_matrices), (long)(node_count)); } }

/* (the rasterizer's draw code) the per-draw log's label for the draws
that follow: the pass and the shader's tag data (d3d8_gl.c,
HALO_RENDER_DRAWLOG); render_model's: the model and its light */
#define HALO2_DRAW_LABEL(pass, shader) \
	{ void xgpu_draw_label(char const *, void const *); xgpu_draw_label((pass), (shader)); }
#define HALO2_DRAW_LABEL_MODEL(model_index, lighting, flags, first_person) \
	{ void xgpu_draw_label_model(long, void const *, unsigned long, int); \
	xgpu_draw_label_model((long)(model_index), (lighting), (unsigned long)(flags), (first_person)); }

/* (render.c, after the lens flares) Halo 2's bloom over a Halo 2 level's
frame - the player's window's, between the frame and its interface - as
Project Ark draws it (h2_bloom.c, its pass d3d8_gl.c's) */
/* (render.c, a view's objects about to be drawn) display.lighting "max": the sun's shadow map set up for the frame,
and the opaque passes of the objects and the level cast into it (port/linux/game/halo2/h2_sun_shadows.c) */
#define HALO2_HOOK_SUN_SHADOWS_BEGIN(camera, primary) \
	{ struct render_camera; void h2_sun_shadows_begin(struct render_camera const *, int); \
	h2_sun_shadows_begin((camera), (primary) ? 1 : 0); }
#define HALO2_HOOK_SUN_SHADOWS_CAST(kind) { void h2_sun_shadows_cast(int); h2_sun_shadows_cast(kind); }
/* (render_objects.c, a root object's draw) one the sun does not light kept out of the map (h2_sun_shadows.h) */
#define HALO2_HOOK_SUN_SHADOWS_OBJECT_BEGIN(casting, lighting) \
	{ struct render_lighting; int h2_sun_shadows_object_begin(struct render_lighting const *); \
	(casting) = h2_sun_shadows_object_begin(lighting); }
#define HALO2_HOOK_SUN_SHADOWS_OBJECT_END(casting) { void h2_sun_shadows_object_end(int); h2_sun_shadows_object_end(casting); }

#define HALO2_HOOK_BLOOM(primary) \
	{ boolean halo2_mode_active(void); boolean halo3_mode_active(void); void h2_bloom_render(void); void h3_frame_render(void); \
	if ((primary) && halo3_mode_active()) h3_frame_render(); else if ((primary) && halo2_mode_active()) h2_bloom_render(); }

/* (render.c, before the effects: weather, particles, contrails, the sorted
transparents) a Halo 3 level's frame as it stands kept, so its pass exposes
the level but not the effects drawn over it (h3_frame.c) */
#define HALO2_HOOK_EFFECTS_BEGIN(primary) \
	{ boolean halo3_mode_active(void); void h3_frame_effects_begin(void); \
	if ((primary) && halo3_mode_active()) h3_frame_effects_begin(); }
/* (render.c: after the opaque surfaces' passes, before the level's transparent geometry) a Halo 3
level's decorators (port/linux/game/halo2/h3_foliage.c) */
#define HALO3_HOOK_FOLIAGE(primary) \
	{ void h3_foliage_render(int); h3_foliage_render((primary) ? 1 : 0); }
/* (render.c: after the particles and contrails, before the sorted transparents) the frame as it stands
kept again: what the particles added glows (h3_frame.c's effects_bloom) */
#define HALO2_HOOK_PARTICLES_END(primary) \
	{ boolean halo3_mode_active(void); void h3_frame_particles_end(void); \
	if ((primary) && halo3_mode_active()) h3_frame_particles_end(); }

/* (tag_validate.c, a block's count) a Halo 2 level's scenario's object
blocks past Halo CE's maximums kept; (cache_files.c) asked for before a
mode-made level's tags are checked */
#define HALO2_LEVEL_BLOCK_LIFTED(validation, field) \
	&& !__extension__ ({ boolean tag_validate_halo2_block_lifted(struct tag_validation const *, struct tag_schema_field const *); \
	tag_validate_halo2_block_lifted((validation), (field)); })
#define HALO2_HOOK_TOOL_MAXIMUMS(header) \
	{ void tag_validate_allow_tool_maximums(boolean); int h2_caps_level_lifted(void const *); boolean halo2_mode_active(void); \
	void halo2_mode_tags_check_begin(void); \
	tag_validate_allow_tool_maximums(halo2_mode_active() && h2_caps_level_lifted(header) ? TRUE : FALSE); \
	halo2_mode_tags_check_begin(); }

/* (main.c, a frame's elapsed time) HALO_FIXED_TICK=1: one tick a frame */
#define HALO2_FIXED_TICK_SECONDS(seconds) (__extension__ ({ real halo2_fixed_tick_seconds(real); halo2_fixed_tick_seconds(seconds); }))

/* (hs_runtime.c) a Halo 2 level's scripts as Project Ark's runtime runs
them: dormant scripts' threads made on demand, the threads walked in Halo
2's order, an if's branch a tail call (Halo 2's conds are long chains of
ifs, 20 deep in 01b), a negative sleep a wait for now, and the campaign
harness's script and call events (HALO_H2_RUN) */
#define HALO2_HS_ENDED_RESET() { void halo2_hs_ended_reset(void); halo2_hs_ended_reset(); }
#define HALO2_HS_DORMANT_LATER(script) \
	&& !__extension__ ({ boolean halo2_hs_dormant_later(short); halo2_hs_dormant_later((script)->script_type); })
#define HALO2_HS_UPDATE_ORDER(time, running) \
	if (__extension__ ({ boolean halo2_hs_update_order(long, boolean *); halo2_hs_update_order((time), (running)); })) \
		thread_index = NONE; else
#define HALO2_HS_WAKE_MAKE(thread_index, script) \
	{ long halo2_hs_wake_make(short); if ((thread_index) == NONE) (thread_index) = halo2_hs_wake_make((short)(script)); }
#define HALO2_HS_IF_TAIL(thread, expression_index) \
	{ boolean h2_scripts_level(void); \
	if (h2_scripts_level() && !TEST_FLAG(hs_syntax_get(*(expression_index))->flags, _hs_syntax_node_primitive_bit)) \
	{ (thread)->stack->expression_index = *(expression_index); (thread)->stack->size = 0; \
	SET_FLAG((thread)->flags, _hs_thread_in_function_call_bit, TRUE); return; } }
#define HALO2_HS_SLEEP_NEGATIVE(forever) \
	(__extension__ ({ boolean h2_scripts_level(void); h2_scripts_level() ? game_time_get() : (forever); }))
#define HALO2_HS_SCRIPT_START(script) { void halo2_hs_script_start(struct hs_script const *); halo2_hs_script_start(script); }
#define HALO2_HS_SCRIPT_END(thread_index, script) \
	{ void halo2_hs_script_end(long, struct hs_script const *); halo2_hs_script_end((thread_index), (script)); }
#define HALO2_HS_CALL(expression_index) { void halo2_hs_call(long); halo2_hs_call(expression_index); }

/* (actors.c actor_update) a Halo 2 level's actor as Project Ark's AI
updates it (h2_ai.c): its ai_magically_see marks after its perception, its
command script's orders (a cs_go_to's point, a face, a shoot) before its
destination and moves, a scripted driver's output before its unit's
control, and no idle chatter while a command script runs it */
#define HALO2_AI_ACTIVE() __extension__ ({ boolean halo2_mode_active(void); halo2_mode_active(); })
#define HALO2_AI_PERCEIVED(actor_index) \
	{ void h2_ai_magic_sight_update(long); if (HALO2_AI_ACTIVE()) h2_ai_magic_sight_update(actor_index); }
#define HALO2_AI_ORDERS(actor_index) \
	{ void h2_ai_actor_orders(long); void h3_ai_actor_orders(long); boolean halo3_mode_active(void); \
	if (HALO2_AI_ACTIVE()) h2_ai_actor_orders(actor_index); if (halo3_mode_active()) h3_ai_actor_orders(actor_index); }
#define HALO2_AI_OUTPUT(actor_index) \
	{ void h2_ai_actor_output(long); if (HALO2_AI_ACTIVE()) h2_ai_actor_output(actor_index); }
#define HALO2_AI_SPEAK_GATE(actor_index) \
	if (!HALO2_AI_ACTIVE() || __extension__ ({ boolean h2_ai_actor_may_speak(long); h2_ai_actor_may_speak(actor_index); }))

/* (input_abstraction.c's default controls, player_ui.c's controls from a
profile) Halo 2 and Halo 3 modes' own button layout over Halo's, each game's
chosen on its own menu (controller_layout.c, halo2_mode.c); Halo's own as
the profile has it */
#define HALO2_HOOK_GAME_BUTTONS(buttons) \
	{ extern void halo2_mode_controls_buttons(unsigned char *); halo2_mode_controls_buttons(buttons); }

/* (hud_messaging.c, a prompt's button) a bumper as the pad in use names it
in Halo 2 and Halo 3 modes ("Hold RB to pick up", R1 on a DualSense), or
NULL: the button's bitmap, as Halo draws it */
#define HALO2_PROMPT_BUTTON_TEXT(button) \
	(__extension__ ({ extern wchar_t const *halo2_mode_prompt_button_text(short); halo2_mode_prompt_button_text(button); }))

/* Project Ark's Halo 2 code moved into an engine file on one of its own
lines (tools: transplant): the code itself with the mode, nothing without */
#define HALO2(...) __VA_ARGS__
/* whether this game is a Halo 2 or Halo 3 one (halo2_mode.c): a hook in shared code that can change a Halo 1
game's state asks it, so that a Halo 1 game plays bit for bit as in a build without the modes */
#define HALO2_MODE() (__extension__ ({ boolean halo2_mode_active(void); halo2_mode_active(); }))
/* the Halo 2 test range's hooks (h2_range.c: test builds only - not release,
not the Vita), on an engine file's own line as HALO2's */
#if !defined(HALO_RELEASE) && !defined(HALO_VITA)
#define HALO2_RANGE(...) __VA_ARGS__
#endif
#ifndef HALO2_RANGE
#define HALO2_RANGE(...)
#endif
/* a value with the mode, another without (hs.c: a Halo 2 level's scripts
past Halo CE's 512 - Ark's 1024; 08b has 552) */
#define HALO2_ELSE(with_mode, without) (with_mode)
/* (first_person_weapons.c) a held weapon's definition as its holder sees it in first person: a Halo 3 level's Elite
with his own arms and animations (h3_appearance.c), anyone else the weapon's own */
#define HALO2_FIRST_PERSON_DEFINITION(weapon) (__extension__ ({ extern struct weapon_definition *h3_first_person_definition( \
	struct weapon_datum const *); h3_first_person_definition(weapon); }))
/* (main.c) the main menu's map: Halo 2's own main menu in Halo 2 mode,
ui_map_name otherwise (halo2_mode.c, the shell) */
#define HALO2_SHELL_MAP(ui_map_name) (__extension__ ({ char const *halo2_mode_shell_map(char const *); \
	halo2_mode_shell_map(ui_map_name); }))
/* (hs.c) a Halo 2 level's script node array is its own size (h2_scripts.c
makes it), as Project Ark reads it */
#define HALO2_SCRIPTS_LEVEL() __extension__ ({ unsigned char h2_rules_level(void); h2_rules_level(); })
/* (collisions.c) an object with no model of its own but a collision model -
a Halo 2 level's instanced floors, rocks and slabs, invisible because the
level's BSP draws them - collides all the same (Project Ark's
collision_object_carries_collision): its invisible flag masked out of the
test */
#define HALO2_COLLIDES_INVISIBLE_MASK(object) (__extension__ ({ boolean halo2_mode_active(void); \
	struct object_definition const *halo2_definition_ = object_definition_get((object)->definition_index); \
	halo2_mode_active() && halo2_definition_ && halo2_definition_->object.model.index == NONE && \
	halo2_definition_->object.collision_model.index != NONE ? ~(unsigned long)FLAG(_object_invisible_bit) : ~0UL; }))
#ifndef HALO2_UNIT
/* (an engine file's moved Ark code: the units' inline "is this a Halo 2
level?" answers - h2_level_fast.h, h2_object_sleep.h, h2_item_physics.h -
as their plain calls, the same answers) */
unsigned char h2_rules_level(void);
unsigned char h2_damage_rules(void);
unsigned char h2_player_physics_level(void);
unsigned char h2_lighting_overbright(void);
void h2_object_sleep_wake(long object_index);
void h2_item_physics_trace(long object_index);
#define h2_rules_level_fast() h2_rules_level()
/* (h2_particle_styles.h's, for effects.c's moved code) */
#define H2_EFFECT_SHAPE_MARK (('h' << 24) | ('2' << 16) | ('s' << 8) | 'h')
/* (render_sprite.c's build_sprite flag for a Halo 2 particle, past the engine's own: h2_particle_draw.c) */
#define H2_BUILD_SPRITE_TRUE_ASPECT_BIT 8
#define H2_EFFECT_ACCELERATION_MARK (('h' << 24) | ('2' << 16) | ('a' << 8) | 'c')
#define H3_EFFECT_SCREEN_MARK (('h' << 24) | ('3' << 16) | ('s' << 8) | 'e')
#define H2_EMISSION_SHAPE_SPRAYER 0
#define H2_EMISSION_SHAPE_DISC 1
#define H2_EMISSION_SHAPE_GLOBE 2
#define H2_EMISSION_SHAPE_IMPLODE 3
#define H2_EMISSION_SHAPE_TUBE 4
#define H2_EMISSION_SHAPE_HALO 5
#define H2_EMISSION_SHAPE_IMPACT_CONTOUR 6
#define H2_EMISSION_SHAPE_IMPACT_AREA 7
#define H2_EMISSION_SHAPE_DEBRIS 8
#define H2_EMISSION_SHAPE_LINE 9
#define H2_EMISSION_SHAPE_CUSTOM_POINTS 10
#define h2_scripts_level_fast() h2_rules_level()
#define h2_damage_rules_fast() h2_damage_rules()
#define h2_player_physics_level_fast() h2_player_physics_level()
/* (Ark's action_flee.c's own name for it) */
#define h2_player_physics_level_flee() h2_player_physics_level()
/* (Ark's test range's statistics, h2_range.c: not the fork's - nothing) */
#ifndef RANGE_STAT
#define RANGE_STAT(actor_index, key, value) ((void)0)
#endif
#define h2_object_sleep_wake_fast(object_index) (h2_rules_level() ? h2_object_sleep_wake(object_index) : (void)0)
#define h2_item_physics_trace_fast(object_index) h2_item_physics_trace(object_index)
#ifndef HALO_ENV_ONCE
#define HALO_ENV_ONCE(name) (__extension__ ({ static int halo_env_read_; static char const *halo_env_value_; \
	if (!halo_env_read_) { halo_env_value_ = getenv(name); halo_env_read_ = 1; } halo_env_value_; }))
#endif
#endif
void platform_log(const char *format, ...);
/* (weapons.c, Project Ark's private trigger flag: a half tick owed) */
#define _weapon_trigger_half_tick_owed_bit 7
/* (h2_vehicles.c, a vehicle's unit flags: its gun's barrel staggers its fire across its markers, h2_burst.c) */
#define H2_UNIT_GUN_STAGGERED_BIT 30

#else

#define HALO2(...)
#define HALO2_MODE() 0
#define HALO2_RANGE(...)
#define HALO2_ELSE(with_mode, without) without
#define HALO2_FIRST_PERSON_DEFINITION(weapon) NULL
#define HALO2_SHELL_MAP(ui_map_name) (ui_map_name)
/* (helpers used only inside HALO2(...) hooks: never expanded without the mode) */
#define HALO2_AI_ACTIVE() 0
#define HALO2_COLLIDES_INVISIBLE_MASK(object) 0
#define HALO2_SCRIPTS_LEVEL() 0
#define HALO2_AI_PERCEIVED(actor_index)
#define HALO2_AI_ORDERS(actor_index)
#define HALO2_AI_OUTPUT(actor_index)
#define HALO2_AI_SPEAK_GATE(actor_index)
#define HALO2_HS_ENDED_RESET()
#define HALO2_HS_DORMANT_LATER(script)
#define HALO2_HS_UPDATE_ORDER(time, running)
#define HALO2_HS_WAKE_MAKE(thread_index, script)
#define HALO2_HS_IF_TAIL(thread, expression_index)
#define HALO2_HS_SLEEP_NEGATIVE(forever) (forever)
#define HALO2_HS_SCRIPT_START(script)
#define HALO2_HS_SCRIPT_END(thread_index, script)
#define HALO2_HS_CALL(expression_index)
#define HALO2_FIXED_TICK_SECONDS(seconds) (seconds)
#define HALO2_LEVEL_BLOCK_LIFTED(validation, field)
#define HALO2_HOOK_TOOL_MAXIMUMS(header)
#define HALO2_HOOK_SUN_SHADOWS_BEGIN(camera, primary)
#define HALO2_HOOK_SUN_SHADOWS_CAST(kind)
#define HALO2_HOOK_SUN_SHADOWS_OBJECT_BEGIN(casting, lighting)
#define HALO2_HOOK_SUN_SHADOWS_OBJECT_END(casting)
#define HALO2_HOOK_BLOOM(primary)
#define HALO2_HOOK_EFFECTS_BEGIN(primary)
#define HALO2_HOOK_PARTICLES_END(primary)
#define HALO3_HOOK_FOLIAGE(primary)
#define HALO2_HOOK_FP_OFFSET(weapon_definition, node_matrices, node_count)
#define HALO2_FP_MODEL(weapon_definition, unit_index) 0
#define HALO2_FP_ANIMATIONS(weapon_definition, unit_index) 0
#define HALO2_FP_SWAY(weapon_definition, kind, rate) 0
#define HALO2_FP_MOVING_BLEND(starting, frames) 0
#define HALO2_DRAW_LABEL(pass, shader)
#define HALO2_HOOK_SPECULAR_LIGHTMAP(shader, bitmap_index, dynamic_triangles, first_triangle, count, vertices)
#define HALO2_DRAW_LABEL_MODEL(model_index, lighting, flags, first_person)
#define HALO2_FP_OWN_ARMS_SKIP(weapon_definition, first_person_weapon)
#define HALO2_FP_OWN_ARMS(weapon_definition, first_person_weapon)
#define HALO2_HOOK_SCENERY_PLACE(object_index, scenario_scenery)
#define HALO2_HOOK_OBJECT_STATIC_BEGIN(object_index, lighting)
#define HALO2_WATER_DEPTH_WRITE(flags)
#define HALO2_HOOK_WATER_BEGIN(group, water)
#define HALO2_HOOK_WATER_DRAW(group, water, vertex_type, permutation_index, write_depth)
#define HALO2_CUSTOM_PROGRAM(program, immediate) NULL
#define HALO2_CUSTOM_UNIFORMS(entry)
#define HALO2_MODEL_PASS(shader_model, permutation, triangles, dynamic_triangles, count, vertices, dynamic_vertices, decal)
#define HALO3_HOOK_MODEL_SECONDARY(shader_model, vertices, dynamic_vertices)
#define HALO2_ANISOTROPY_FLOOR(anisotropy) (anisotropy)

#define HALO2_HOOK_DETAIL_ASPECT(shader_environment, constants)
#define HALO2_HOOK_TEXTURE_PASS(shader_environment, pixel_shader, normal_mode)
#define HALO3_HOOK_TEX4_TEXTURE_PASS(shader_environment, normal_mode)
#define HALO3_HOOK_TEX4_LIGHTMAP_PASS(shader_environment, material_color, bump_scale, self_illumination_map, lightmap_ok)
#define HALO3_HOOK_TEX4_END()
#define HALO3_HOOK_MODEL_BEGIN(sky, parameters)
#define HALO3_HOOK_MODEL_END()
#define HALO3_HOOK_MODEL_LIGHTING(c)
#define HALO3_HOOK_MODEL_DRAW(self_illumination, perpendicular, parallel)
#define HALO3_HOOK_MODEL_DRAW_FLAG(on)
#define HALO3_HOOK_MODEL_FOG(cc0, cc0_error, cc1)
#define HALO3_HOOK_SKY_LAYER(shader)
#define HALO3_HOOK_OBJ8_PERMUTATION(shader, environment, permutation)
#define HALO3_HOOK_OBJ8_BEGIN(shader, environment, lighting, alpha_tested, blended, true_fog)
#define HALO3_HOOK_OBJ8_END()
#define HALO3_HOOK_OBJ8_COLOURS(colours)
#define HALO3_HOOK_TEX4_DRAW_BEGIN(shader_environment)
#define HALO3_HOOK_TEX4_STAGE(stage, bitmap, texture)
#define HALO2_HOOK_MATERIAL_LIGHTMAP(shader_environment, pixel_shader, lightmap_ok)
#define HALO2_HOOK_MATERIAL_LIGHTMAP_MAX(shader_environment, material_color, lightmap_ok)
#define HALO2_HOOK_MATERIAL_LIGHTMAP_END()
#define HALO2_HOOK_OBJECT_LIGHTMAP(color)
#define HALO2_HOOK_OBJECT_SKY(position, structure_bsp)
#define HALO2_HOOK_OBJECT_TERMS(lighting, lightmap_color, accuracy, diffuse_color, radiosity_normal)
#define HALO2_HOOK_VEHICLE_PLACEMENT(placement)
#define HALO2_HOOK_VEHICLE_REMAP(definition_index)
#define HALO2_HOOK_ITEMS()
#define HALO2_HOOK_STARTING_GRENADES(nine, fragmentation, plasma)
#define HALO2_HUD_DRAWN(local_player_index, unit_index) 0
#define HALO2_HUD_SHOWN() 0
#define HALO2_HOOK_ENVIRONMENT_OVERBRIGHT(normal)
#define HALO2_HOOK_ENVIRONMENT_GLOW()
#define HALO2_HOOK_HS_FUNCTION(function_index)
#define HALO2_HOOK_HS_POSTPROCESS(scenario, success, restore, saved)
#define HALO2_HOOK_HS_UPDATE()
#define HALO2_HS_FUNCTION_VALID(function_index) 0
#define HALO2_HOOK_MAIN_LOOP()
#define HALO2_HOOK_GAME_BUTTONS(buttons)
#define HALO2_PROMPT_BUTTON_TEXT(button) NULL
#define HALO2_HOOK_LOST_MAP()
#define HALO2_HOOK_PLAYER_SPAWN()
#define HALO2_HOOK_PLAYER_UNIT(player_index, unit_definition_index)
#define HALO2_HOOK_JOIN_PROFILE(local_player_index, profile)
#define HALO2_HOOK_CINEMATIC_LETTERBOX(letterbox)
#define HALO2_HOOK_HUD_MENU()
#define HALO2_HOOK_UI_LOBBY(first)
#define HALO2_LOBBY_SHOWN() 0
#define HALO2_HOOK_UI_HOLD(widget_index, event, controller)
#define HALO2_HOOK_PAUSE(controller_index, result)

#endif

#endif
