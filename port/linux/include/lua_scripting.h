/*
LUA_SCRIPTING.H

Mods' Lua scripts written for Chimera's Lua API, run by the game
(port/linux/game/lua_scripting.c): the game's calls into them. A build
without Lua (HALO_LUA: the desktop builds define it) compiles each call to
nothing. Nothing runs unless lua.scripts is on, but a pack mode's own
scripts (lua_scripting.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef LUA_SCRIPTING_H
#define LUA_SCRIPTING_H

#ifdef HALO_LUA

/* a map's game started (game.c's game_initialize_for_new_map, at its end):
the map's scripts load, the pack's when its pack changed, then each
script's "map load" */
void lua_scripting_map_load(void);
/* the map's game ends (game_dispose_from_old_map): the map's scripts'
"unload", and they are closed */
void lua_scripting_map_unload(void);
/* a tick of the game (game_tick): "pretick" at its start, "tick" at its end */
void lua_scripting_pretick(void);
void lua_scripting_tick(void);
/* a frame of the game (game_frame): "preframe" at its start, "frame" at its
end */
void lua_scripting_preframe(void);
void lua_scripting_frame(void);
/* a console command (console.c, before it runs): FALSE when a script's
"command" blocked it */
boolean lua_scripting_command(char const *command);
/* the host's text for the console (network_distributed.c, a client: what
Halo PC prints of a server's rcon answers, and Chimera's "rcon message" is
called for): FALSE when a script's "rcon message" hid it */
boolean lua_scripting_rcon_message(char const *text);
/* whether a script has a "precamera" (main.c: the first view's camera is
then copied for it to change) */
boolean lua_scripting_precamera_wanted(void);
/* the "precamera" callback, before the view is drawn (main.c, the first
view's, after the frame's camera is placed between ticks): the camera's
position, field of view (radians), forward and up, as the scripts change
them */
void lua_scripting_precamera(float position[3], float *field_of_view, float forward[3], float up[3]);

/* script functions only a Lua script's execute_script can name, which the
game's own scripts don't have (Halo PC's, and OpenSauce's on its maps):
numbered from LUA_HS_FUNCTION_FIRST, past every other table. A name is
found only while a script's execute_script runs, so a map's scripts never
compile them; a number is its function at any time */
#define LUA_HS_FUNCTION_FIRST 0x7400
struct hs_function_definition *lua_scripting_hs_function(short index);
short lua_scripting_hs_function_find(char const *name);
/* whether a sandboxed script's execute_script names a function or global
it may not (crash, core_save, game_speed, ...): hs_find_function_by_name and
hs_find_global_by_name find none then, so the expression does not compile,
however it hides the name */
boolean lua_scripting_hs_function_refused(char const *name);

/* whether a script's preframe set this object's node matrices since the
last tick (a Chimera script that poses an object, as SPV3's first-person
legs): the frame draws them as set, not blended from the ticks' */
boolean lua_scripting_object_posed(long object_index);
/* whether a script posed any object since the map loaded: a map that draws
the player's own body below the first-person view that way (SPV3's
first-person legs), so display.first_person_legs leaves it to the map
(port/linux/game/first_person_body.c) */
boolean lua_scripting_map_poses_objects(void);
/* the text scripts' draw_text asked for this frame, drawn in the first local
player's HUD (hud.c's hud_draw_screen, after the HUD's messages): Chimera's
draw_text (lua_chimera_text.c) */
void lua_scripting_draw_text(short local_player_index);

#else

static __inline void lua_scripting_map_load(void) { }
static __inline void lua_scripting_map_unload(void) { }
static __inline void lua_scripting_pretick(void) { }
static __inline void lua_scripting_tick(void) { }
static __inline void lua_scripting_preframe(void) { }
static __inline void lua_scripting_frame(void) { }
static __inline boolean lua_scripting_command(char const *command) { (void)command; return TRUE; }
static __inline boolean lua_scripting_rcon_message(char const *text) { (void)text; return TRUE; }
static __inline boolean lua_scripting_precamera_wanted(void) { return 0; }
static __inline void lua_scripting_precamera(float position[3], float *field_of_view, float forward[3], float up[3])
{
	(void)position;
	(void)field_of_view;
	(void)forward;
	(void)up;
}
#define lua_scripting_hs_function(index) ((void)sizeof(index), (struct hs_function_definition *)0)
#define lua_scripting_hs_function_find(name) ((void)sizeof(name), (short)-1)
#define lua_scripting_hs_function_refused(name) ((void)sizeof(name), (boolean)0)
#define lua_scripting_object_posed(object_index) ((void)sizeof(object_index), (boolean)0)
#define lua_scripting_map_poses_objects() ((boolean)0)
#define lua_scripting_draw_text(local_player_index) ((void)sizeof(local_player_index))

#endif

#endif
