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

/* (main.c, each pass of the main loop) Halo 2's own front end: its main
menu's level asked for, its lobby's state (port/linux/game/halo2/h2_menu.c) */
#define HALO2_HOOK_MAIN_LOOP() \
	{ extern void halo2_mode_menu_update(void); halo2_mode_menu_update(); }

/* (main.c main_lost_map) Halo 2's main menu scene has no player to lose */
#define HALO2_HOOK_LOST_MAP() \
	{ extern int halo2_mode_menu_scene(void); if (halo2_mode_menu_scene()) return; }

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
	if ((first) && halo2_mode_menu_lobby_shown()) { rectangle2d halo2_whole; \
	halo2_whole.x0 = (short)(-(halo_screen_width() - 640) / 2); halo2_whole.x1 = (short)(640 + (halo_screen_width() - 640) / 2); \
	halo2_whole.y0 = 0; halo2_whole.y1 = 480; draw_quad(&halo2_whole, 0xFF070C18); halo2_mode_menu_lobby_draw(&halo2_whole); } }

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
opened in this engine's place */
#define HALO2_HOOK_PAUSE(controller_index, result) \
	{ extern int halo2_mode_menu_pause_open(void); \
	if ((controller_index) == 0 && !widget_globals.active_widgets[0] && halo2_mode_menu_pause_open()) return (result); }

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
	{ extern unsigned char h2_scripts_level(void); extern void h2_scripts_update(void); if (h2_scripts_level()) h2_scripts_update(); }

/* (rasterizer_xbox_environment.c, the diffuse texture pass) a Halo 2
level's lightmap holds half its light: the texture pass doubles it, the
source's colour times the destination's added to itself
(port/linux/game/halo2/h2_lighting.c h2_lighting_overbright) */
#define HALO2_HOOK_ENVIRONMENT_OVERBRIGHT(normal) \
	{ extern int halo2_mode_lighting_overbright(void); \
	if ((normal) && halo2_mode_lighting_overbright()) D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR); }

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
#define HALO2_HOOK_ITEMS() \
	{ extern int halo2_mode_rules_update_items(void); if (halo2_mode_rules_update_items()) return; }
#define HALO2_HOOK_STARTING_GRENADES(nine, fragmentation, plasma) \
	{ extern void halo2_mode_rules_starting_grenades(int, long *, long *); \
	halo2_mode_rules_starting_grenades((nine), (fragmentation), (plasma)); }

/* (object_lights.c) a Halo 2 level's object lit as Halo 2 lights it
(port/linux/game/halo2/h2_lighting.c): the lightmap under it at its full
light, its cluster sky's ambient, and Halo 2's ambient, sun, bounce and
shadow from that light */
#define HALO2_HOOK_OBJECT_LIGHTMAP(color) \
	{ extern void halo2_mode_object_lightmap_color(float *); halo2_mode_object_lightmap_color(color); }
#define HALO2_HOOK_OBJECT_SKY(position, structure_bsp) \
	{ extern int halo2_mode_lighting_overbright(void); extern void halo2_mode_object_sky(float const *); \
	if (halo2_mode_lighting_overbright()) { struct location halo2_location; float halo2_sky[3] = { 0.0f, 0.0f, 0.0f }; \
	scenario_location_from_point(&halo2_location, (position)); \
	if (halo2_location.cluster_index != NONE && VALID_INDEX(halo2_location.cluster_index, (structure_bsp)->clusters.count)) { \
	short halo2_sky_index = TAG_BLOCK_GET_ELEMENT(&(structure_bsp)->clusters, halo2_location.cluster_index, \
	struct structure_cluster)->sky_index; struct sky *halo2_s = halo2_sky_index != NONE ? scenario_get_sky(halo2_sky_index) : NULL; \
	if (halo2_s) memcpy(halo2_sky, (char const *)halo2_s + 0x48, sizeof(halo2_sky)); } halo2_mode_object_sky(halo2_sky); } }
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

/* (rasterizer_xbox_environment.c, the texture pass) a Halo 2 material's
detail maps: scaled along v apart from u, three of them blended */
#define HALO2_HOOK_DETAIL_ASPECT(shader_environment, constants) \
	{ extern void halo2_mode_material_detail_aspect(void const *, float *, float *); \
	halo2_mode_material_detail_aspect((shader_environment), &(constants)[0].j, &(constants)[0].l); }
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
	{ boolean halo2_object_static_begin(long, struct render_lighting *); \
	if (halo2_object_static_begin((object_index), (lighting))) return; }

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

/* (first_person_weapons.c) a Halo 2 weapon's first-person offset */
#define HALO2_HOOK_FP_OFFSET(weapon_definition, node_matrices, node_count) \
	{ boolean halo2_mode_active(void); \
	void halo2_first_person_offset(struct weapon_definition const *, struct real_matrix4x3 *, long); \
	if (halo2_mode_active()) halo2_first_person_offset((weapon_definition), (node_matrices), (long)(node_count)); }

/* (render.c, after the lens flares) Halo 2's bloom over a Halo 2 level's
frame - the player's window's, between the frame and its interface - as
Project Ark draws it (h2_bloom.c, its pass d3d8_gl.c's) */
#define HALO2_HOOK_BLOOM(primary) \
	{ boolean halo2_mode_active(void); void h2_bloom_render(void); \
	if ((primary) && halo2_mode_active()) h2_bloom_render(); }

#else

#define HALO2_HOOK_BLOOM(primary)
#define HALO2_HOOK_FP_OFFSET(weapon_definition, node_matrices, node_count)
#define HALO2_FP_OWN_ARMS_SKIP(weapon_definition, first_person_weapon)
#define HALO2_FP_OWN_ARMS(weapon_definition, first_person_weapon)
#define HALO2_HOOK_SCENERY_PLACE(object_index, scenario_scenery)
#define HALO2_HOOK_OBJECT_STATIC_BEGIN(object_index, lighting)
#define HALO2_WATER_DEPTH_WRITE(flags)
#define HALO2_HOOK_WATER_BEGIN(group, water)
#define HALO2_HOOK_WATER_DRAW(group, water, vertex_type, permutation_index, write_depth)
#define HALO2_CUSTOM_PROGRAM(program, immediate) NULL
#define HALO2_CUSTOM_UNIFORMS(entry)
#define HALO2_ANISOTROPY_FLOOR(anisotropy) (anisotropy)

#define HALO2_HOOK_DETAIL_ASPECT(shader_environment, constants)
#define HALO2_HOOK_TEXTURE_PASS(shader_environment, pixel_shader, normal_mode)
#define HALO2_HOOK_MATERIAL_LIGHTMAP(shader_environment, pixel_shader, lightmap_ok)
#define HALO2_HOOK_OBJECT_LIGHTMAP(color)
#define HALO2_HOOK_OBJECT_SKY(position, structure_bsp)
#define HALO2_HOOK_OBJECT_TERMS(lighting, lightmap_color, accuracy, diffuse_color, radiosity_normal)
#define HALO2_HOOK_VEHICLE_PLACEMENT(placement)
#define HALO2_HOOK_ITEMS()
#define HALO2_HOOK_STARTING_GRENADES(nine, fragmentation, plasma)
#define HALO2_HUD_DRAWN(local_player_index, unit_index) 0
#define HALO2_HUD_SHOWN() 0
#define HALO2_HOOK_ENVIRONMENT_OVERBRIGHT(normal)
#define HALO2_HOOK_HS_FUNCTION(function_index)
#define HALO2_HOOK_HS_POSTPROCESS(scenario, success, restore, saved)
#define HALO2_HOOK_HS_UPDATE()
#define HALO2_HS_FUNCTION_VALID(function_index) 0
#define HALO2_HOOK_MAIN_LOOP()
#define HALO2_HOOK_LOST_MAP()
#define HALO2_HOOK_PLAYER_SPAWN()
#define HALO2_HOOK_CINEMATIC_LETTERBOX(letterbox)
#define HALO2_HOOK_HUD_MENU()
#define HALO2_HOOK_UI_LOBBY(first)
#define HALO2_LOBBY_SHOWN() 0
#define HALO2_HOOK_UI_HOLD(widget_index, event, controller)
#define HALO2_HOOK_PAUSE(controller_index, result)

#endif

#endif
