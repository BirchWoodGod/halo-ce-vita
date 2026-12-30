/*
RENDER.H

header included in hcex build.
*/

#ifndef __RENDER_H
#define __RENDER_H
#pragma once

/* ---------- headers */

#include "render_cameras.h"
#include "structures/structures.h"
#include "structures/structure_render.h"

/* ---------- constants */

enum
{
	MAXIMUM_RENDERED_DISTANT_LIGHTS = 2,
	MAXIMUM_RENDERED_POINT_LIGHTS = 2,
	/* the native builds' (halo_port_capacity.h: the Xbox's 16384 on Android
	and the Xbox builds) */
	MAXIMUM_RENDERED_ENVIRONMENT_SURFACES = HALO_PORT_MAXIMUM_RENDERED_ENVIRONMENT_SURFACES,
	MAXIMUM_RENDERED_CLUSTERS = 128,
	/* port: (Halo 2 and Halo 3 modes) a Halo 3 level's own surfaces pass 0x20000 - Longshore's clusters hold
	135892 before any instance, about 361000 with them -: three times the room in a build with the modes
	(HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE_HELD) */
#ifdef HALO_HALO2
	MAXIMUM_SURFACES_PER_STRUCTURE = HALO_PORT_H3_SURFACES_PER_STRUCTURE,
#else
	MAXIMUM_SURFACES_PER_STRUCTURE = 0x20000,
#endif
	/* the native builds' (halo_port_capacity.h: the Xbox's 128 on Android
	and the Xbox builds) */
	MAXIMUM_RENDERED_LIGHTS = HALO_PORT_MAXIMUM_RENDERED_LIGHTS,
#ifndef HALO_XBOX_CONSOLE
	/* the native builds' larger light pool (halo_port_capacity.h) */
	MAXIMUM_LIGHTS_PER_MAP = HALO_PORT_MAXIMUM_LIGHTS_PER_MAP,
#else
	MAXIMUM_LIGHTS_PER_MAP = 896,
#endif
	MAXIMUM_LENS_FLARES_PER_LIGHT = 8,
	MAXIMUM_QUEUED_LENS_FLARES = 8,
};

/* port: a frame's count of level surfaces: a short, as the original's, but a long in a build that holds more than a
short counts (halo_port_capacity.h: the builds with the Halo 2 and Halo 3 modes). There only a Halo 3 level draws
past 32767; a Halo 1 or Halo 2 game stops at 32767 as in a build without the modes */
#if HALO_PORT_MAXIMUM_RENDERED_ENVIRONMENT_SURFACES > 32767
typedef long rendered_surface_count;
#define RENDERED_ENVIRONMENT_SURFACES_LIMIT() \
	(HALO2_MODE() && h3_level_direct_loaded() ? MAXIMUM_RENDERED_ENVIRONMENT_SURFACES : 32767)
#else
typedef short rendered_surface_count;
#define RENDERED_ENVIRONMENT_SURFACES_LIMIT() MAXIMUM_RENDERED_ENVIRONMENT_SURFACES
#endif

/* ---------- macros */

/* ---------- structures */

struct render_distant_light
{
	real_rgb_color color;
	real_vector3d direction;
};

struct render_lighting
{
	real_rgb_color ambient_color;
	short distant_light_count;
	word pad;
	struct render_distant_light distant_lights[MAXIMUM_RENDERED_DISTANT_LIGHTS];
	short point_light_count;
	word pad1;
	long point_light_indices[MAXIMUM_RENDERED_POINT_LIGHTS];
	real_argb_color reflection_tint_color;
	real_vector3d shadow_vector;
	real_rgb_color shadow_color;
};

/* HCEX and the PC-demo PDB type node_matrices as a non-const `real_matrix4x3 *`.
   It is declared const here because its users store const node-matrix pointers
   into it (transparent_geometry_group.node_matrices is const in HCEX as well);
   the qualifier changes no emitted byte, and the non-const spelling would add
   eleven C4090 const-qualifier warnings in five translation units. */
struct render_skinning
{
	real_matrix4x3 const *node_matrices;
	short node_matrix_count;
};


struct rendered_cluster
{
	short cluster_index;
	real_rectangle2d clip_bounds;
	struct render_frustum frustum;
};

struct render_globals
{
	long frame_index;
	long scene_index;
	short local_player_index;
	short window_index;
	real time_delta_since_tick_sec;
	struct render_camera camera;
	struct render_frustum frustum;
	struct render_fog fog;
	long leaf_index;
	long cluster_index;
	boolean under_water;
	boolean visible_sky_model;
	short visible_sky_index;

	// Bitvector of all clusters where bit set means the cluster is visible
	unsigned long visible_cluster_flags[MAXIMUM_CLUSTERS_PER_STRUCTURE / LONG_BITS];
	struct rendered_cluster rendered_clusters[MAXIMUM_RENDERED_CLUSTERS];
	short rendered_cluster_count;
#ifndef HALO_XBOX_CONSOLE
	unsigned long environment_surface_flags[MAXIMUM_SURFACES_PER_STRUCTURE];
#else
	/* port: a bit for each surface (every use is a bit vector's), not a
	long: 16 KB of the console's image, not 512 */
	unsigned long environment_surface_flags[BIT_VECTOR_SIZE_IN_LONGS(MAXIMUM_SURFACES_PER_STRUCTURE)];
#endif
	rendered_surface_count environment_surface_count;
	long environment_surface_indices[MAXIMUM_RENDERED_ENVIRONMENT_SURFACES];
};

/* ---------- prototypes/RENDER.C */

void render_effects(boolean enable);
void render_initialize(void);
void render_initialize_for_new_map(void);
void render_dispose_from_old_map(void);
void render_dispose(void);

void render_frame(
	struct render_window *windoze,
	short window_count,
	point2d const *screenshot_page_index,
	point2d const *screenshot_index,
	struct bitmap_data *screenshot_bitmap,
	real time_delta_since_tick_sec);
void render_frame_pregame(
	struct render_window const *window,
	struct bitmap_data *bitmap);
void render_frame_present(
	const point2d *screenshot_index,
	struct bitmap_data *bitmap);
boolean render_location_visible(
	struct location *location);
struct rendered_cluster *rendered_cluster_get(
	short rendered_cluster_index);

/* port: config.toml's [tuning] knobs for the drawing (render.c): the
passes tuning.effects leaves out, held in a network game. Never the lens
flares or the contrails: a charging plasma pistol's glow is a lens flare,
an overcharged bolt's trail a contrail */
enum
{
	/* the lights' shine and the specular lightmaps */
	_render_tuning_specular_bit,
	/* the reflections, their masks and the mirrors */
	_render_tuning_reflections_bit,
	_render_tuning_detail_objects_bit,
	_render_tuning_decals_bit,
	_render_tuning_weather_bit,
	NUMBER_OF_RENDER_TUNING_PASSES
};

/* port: what the [tuning] knobs (and the limits they set) left out, which
render.c says every 300 frames in a "tuning: did" line, a frame's average:
the dynamic lights let go and those lit without their shine (object_lights.c),
the particles let go or not made (particles.c), the loose particles' sprites
thinned (render_particles.c, particle_systems.c), the shadows and the
objects left out (render_objects.c) */
enum
{
	_render_tuning_lights_count,
	_render_tuning_shine_count,
	_render_tuning_particles_count,
	_render_tuning_sprites_count,
	_render_tuning_shadows_count,
	_render_tuning_objects_count,
	NUMBER_OF_RENDER_TUNING_COUNTS
};

void render_tuning_update(void);
void render_tuning_count(short what, long count);
boolean render_tuning_draws(short pass);
short render_tuning_particle_thinning(long loose_particle_count);
short render_tuning_particle_system_thinning(void);
boolean render_tuning_particle_kept(long particle_index, short thinning);
real render_tuning_shadow_pixels(void);
real render_tuning_object_cull_pixels(void);
boolean render_tuning_network_game(void);
boolean render_tuning_object_type_culled(short object_type);

/* ---------- prototypes/RENDER_CONTRAILS.C */

void render_contrails_ground_mapped(
	void);
void render_contrails_media_mapped(
	void);
void render_contrails_normal(
	void);

/* ---------- prototypes/RENDER_OBJECTS.C */

void render_objects_initialize(
	void);
void render_objects_initialize_for_new_map(
	void);
void render_objects_dispose_from_old_map(
	void);
void render_objects_dispose(
	void);
struct render_lighting *object_get_cached_render_lighting(
	long object_index,
	real level_of_detail_pixels);
void render_objects(
	void);
void render_object_shadows(
	void);
/* port: the interface's layer over the 3D view (render.c): the HUD, or the
menus' 640 columns, centered on a wider screen */
void render_interface_begin(
	boolean centered);
void render_interface_end(
	boolean centered);

/* ---------- globals */

extern struct render_globals render;
extern boolean render_particle_systems_enabled;

/* ---------- public code */

#endif // __RENDER_H
