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

#else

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
