/*
HALO_PERF_LOG.H

The frame timing log (console.perf_log): once a second, one line in
debug.txt with the frame time (average and worst), the time each part of the
main loop took (game ticks and their parts, the distributed netcode's
per-tick state, the render's parts, sound, network, present and the wait
for the vertical blank), the draw calls and objects drawn, and a
line when the player zooms in or out. For finding what a slow scene spends
its time on, on hardware with no profiler attached.

A port that has it defines HALO_PERF_LOG (the original Xbox's prefix,
halo_xbox_prefix.h) and gives the functions below (port/xbox/game/
xbox_perf_log.c). The consoles on the shared GL layer (HALO_CONSOLE_GL_LAYER:
the Xbox 360, the Wii U) have it from here, with the functions in
port/console/game/console_perf_log.c. Elsewhere, and while the setting is
off, each hook is a test of one flag. Counters and timers only: nothing is
formatted until the second's line.
*/

#ifndef __HALO_PERF_LOG_H
#define __HALO_PERF_LOG_H

#if defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_PERF_LOG)
#define HALO_PERF_LOG
#endif

/* the parts of a frame that are timed. The render's own parts (world to
HUD, and setup to end) are inside render; sound is partly inside the game
tick (game_frame's game_sound_update) and partly inside render
(sound_render). The waits (occlusion, texture) are inside whichever part
they happen in, and are logged on their own as well */
enum halo_perf_phase
{
	_halo_perf_tick,
	_halo_perf_render,
	_halo_perf_render_world,
	_halo_perf_render_objects,
	_halo_perf_render_transparent,
	_halo_perf_render_effects,
	_halo_perf_render_hud,
	_halo_perf_sound,
	_halo_perf_network,
	_halo_perf_present,
	_halo_perf_vsync_wait,
	/* the render's finer parts, on the second line: the frame's start
	(rasterizer_frame_begin), a player view's setup before its window (fog,
	visibility, a mirror's view), the lens flares (their visibility tests
	and their drawing, split from world and effects), the
	HUD's screen effect (the scope's mask, blur and night vision, split from
	hud) and the end (the console window, EndScene, rasterizer_frame_end) */
	_halo_perf_render_begin,
	_halo_perf_render_setup,
	_halo_perf_render_lens_flares,
	_halo_perf_render_screen_effect,
	_halo_perf_render_end,
	/* (the sound's share that is inside render: sound_render) */
	_halo_perf_render_sound,
	/* the processor waiting on the graphics chip for the lens flares'
	occlusion results, and on the disc for a texture the cache had to load
	before drawing */
	_halo_perf_occlusion_wait,
	_halo_perf_texture_wait,
	/* the game tick's parts (game_tick, game.c), each inside tick: the
	units' and players' updates, the AI (or, on a client of the distributed
	netcode, the host's actors driven), the effects, the game type's update
	and the objects' update; inside that last, the vehicles' physics
	(physics_update). The collision tests (collision_test_vector) are timed
	wherever in the tick they are made, and nest in the others. The
	distributed netcode's per-tick state (network_distributed_tick) runs
	after each tick, outside it */
	_halo_perf_tick_units,
	_halo_perf_tick_ai,
	_halo_perf_tick_effects,
	_halo_perf_tick_game_engine,
	_halo_perf_tick_objects,
	_halo_perf_tick_physics,
	_halo_perf_tick_collision,
	_halo_perf_tick_netcode,
	/* the objects' update's parts (objects_update, objects.c), each inside
	tick objects: each type's own update (object_type_update: the bipeds',
	with their units' and animations' work, the vehicles' without their
	physics, the weapons', the equipment's and garbage's, the projectiles',
	and the rest: scenery, machines, controls, lights, sound scenery), the
	damage update, the node matrices (computed and postprocessed), the
	function values and change colors, the lights' reconnecting, the
	clusters' activation and the garbage collection */
	_halo_perf_objects_bipeds,
	_halo_perf_objects_vehicles,
	_halo_perf_objects_weapons,
	_halo_perf_objects_items,
	_halo_perf_objects_projectiles,
	_halo_perf_objects_other_types,
	_halo_perf_objects_damage,
	_halo_perf_objects_nodes,
	_halo_perf_objects_functions,
	_halo_perf_objects_lights,
	_halo_perf_objects_activation,
	_halo_perf_objects_garbage,
	/* the bipeds' update split (biped_update), each inside objects
	bipeds and timed only there: by who drives the biped (this machine's
	players, other machines' players; the rest, the AI's actors and the
	empty bodies, are what is left), and by its parts: the unit's own update
	(unit_update: weapons, aim, the seat), the movement (turning, moving,
	the air, landing and slipping) with the physics inside it
	(biped_update_physics), the animation (unit_update_animation), and the
	collision tests made anywhere in it. The physics is the tick's physics
	too, beside the vehicles' */
	_halo_perf_bipeds_local,
	_halo_perf_bipeds_remote,
	_halo_perf_bipeds_unit,
	_halo_perf_bipeds_movement,
	_halo_perf_bipeds_physics,
	_halo_perf_bipeds_animation,
	_halo_perf_bipeds_collision,
	/* the render's world part split (render_window), each inside world: the
	visibility (the clusters and surfaces in view), the sky, the lights'
	setup for the scene, the structure's surfaces sorted and its lightmap
	pass, the dynamic lights' passes, the decals' layers, the structure's
	texture pass, its shine and reflections, the fog, the detail objects,
	and the debug and editor drawing after the scene */
	_halo_perf_world_visibility,
	_halo_perf_world_sky,
	_halo_perf_world_lights_setup,
	_halo_perf_world_structure_setup,
	_halo_perf_world_lightmaps,
	_halo_perf_world_lights,
	_halo_perf_world_decals,
	_halo_perf_world_textures,
	_halo_perf_world_shine,
	_halo_perf_world_fog,
	_halo_perf_world_detail_objects,
	_halo_perf_world_debug,
	/* the render's objects part split: the first-person weapon's update,
	the objects' models (render_objects), their shadows, and the game
	type's and Forge's markers */
	_halo_perf_objects_first_person,
	_halo_perf_objects_models,
	_halo_perf_objects_shadows,
	_halo_perf_objects_markers,
	/* the render's HUD part split: the HUD itself (interface_draw_screen),
	the screen flash, and the menus' widgets with the interface's begin
	and end */
	_halo_perf_hud_interface,
	_halo_perf_hud_flash,
	_halo_perf_hud_widgets,
	/* spare timers for a search: placed by hand around what is looked at,
	in a test build, and taken out again (they nest in anything) */
	_halo_perf_probe_0,
	_halo_perf_probe_1,
	_halo_perf_probe_2,
	_halo_perf_probe_3,
	_halo_perf_probe_4,
	_halo_perf_probe_5,
	_halo_perf_probe_6,
	_halo_perf_probe_7,
	NUMBER_OF_HALO_PERF_PHASES
};

/* what is counted each frame */
enum halo_perf_counter
{
	_halo_perf_ticks,
	_halo_perf_draws,
	_halo_perf_objects,
	_halo_perf_models,
	_halo_perf_models_high_lod,
	/* textures the cache started loading, and the screen effect's passes */
	_halo_perf_texture_loads,
	_halo_perf_screen_effect_passes,
	/* the lens flares' visibility (occlusion) tests drawn */
	_halo_perf_visibility_tests,
	/* the objects updated in the ticks (object_update's calls, children
	included) */
	_halo_perf_objects_updated,
	/* the bipeds updated, and those of them this machine's players' and
	other machines' players' */
	_halo_perf_bipeds_updated,
	_halo_perf_bipeds_local_updated,
	_halo_perf_bipeds_remote_updated,
	/* the dead bipeds updated (bodies), those of them at rest as the tick
	found them, and the limp bodies' relaxations onto the ground run
	(biped_update_dead: about 20 ticks a body after it dies, comes to rest
	again after a push, or is moved by a client's correction) */
	_halo_perf_bipeds_dead_updated,
	_halo_perf_bipeds_dead_at_rest_updated,
	_halo_perf_bipeds_limp_relaxing,
	/* a client's frames the spiral guard held to a few ticks, and the
	ticks it left unrun (game_time.c) */
	_halo_perf_tick_guard_frames,
	_halo_perf_tick_guard_ticks_left,
	/* the structure culling's walk (structure_culling_traverse): the buckets
	looked at, the surfaces in the buckets kept, the triangles tested one by
	one, and the surfaces the frame's structure passes then draw */
	_halo_perf_culling_buckets,
	_halo_perf_culling_pairings,
	_halo_perf_culling_triangles,
	_halo_perf_structure_surfaces,
	NUMBER_OF_HALO_PERF_COUNTERS
};

#ifdef HALO_PERF_LOG
extern int halo_perf_log_on;
extern unsigned long halo_perf_counters[NUMBER_OF_HALO_PERF_COUNTERS];

/* (a phase may nest in itself, as a collision test made inside another:
only the outermost is timed. The collision tests count only inside a tick,
and the bipeds' parts only inside objects bipeds:
HALO_PERF_PHASE_OUTSIDE) */
void halo_perf_begin(int phase);
void halo_perf_end(int phase);
/* the render's parts follow each other: the one now running (NONE: none) */
void halo_perf_render_part(int phase);
/* once each pass of the main loop, at its end */
void halo_perf_frame(void);
/* the render's part running now (an enum halo_perf_phase), or NONE while
the setting is off or no part runs: a console's renderer counts each part's
draws (the Xbox 360's frame counters) */
int halo_perf_render_part_now(void);

/* whether a phase is outside what it is timed in, so not timed (the
backends' halo_perf_begin and halo_perf_end, from their depth counts) */
#define HALO_PERF_PHASE_OUTSIDE(phase, depth) \
	(((phase) == _halo_perf_tick_collision && !(depth)[_halo_perf_tick]) || \
	((phase) >= _halo_perf_bipeds_local && (phase) <= _halo_perf_bipeds_collision && \
	!(depth)[_halo_perf_objects_bipeds]))

#define HALO_PERF_BEGIN(phase) do { if (halo_perf_log_on) halo_perf_begin(phase); } while (0)
#define HALO_PERF_END(phase) do { if (halo_perf_log_on) halo_perf_end(phase); } while (0)
#define HALO_PERF_RENDER_PART(phase) do { if (halo_perf_log_on) halo_perf_render_part(phase); } while (0)
#define HALO_PERF_COUNT(counter, count) do { if (halo_perf_log_on) halo_perf_counters[counter] += (count); } while (0)
#define HALO_PERF_FRAME() halo_perf_frame()
#else
#define HALO_PERF_BEGIN(phase) ((void)0)
#define HALO_PERF_END(phase) ((void)0)
#define HALO_PERF_RENDER_PART(phase) ((void)0)
#define HALO_PERF_COUNT(counter, count) ((void)0)
#define HALO_PERF_FRAME() ((void)0)
#endif

#endif
