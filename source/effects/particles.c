/*
PARTICLES.C

symbols in this file:
0008FAF0 0030:
	_particles_initialize (0000)
0008FB20 0010:
	_particles_initialize_for_new_map (0000)
0008FB30 0010:
	_particles_dispose_from_old_map (0000)
0008FB40 0020:
	_particles_dispose (0000)
0008FB60 0020:
	_particle_delete (0000)
0008FB80 0070:
	_particles_stop_on_first_person_weapon (0000)
0008FBF0 0010:
	_particles_disconnect_from_structure_bsp (0000)
0008FC00 00d0:
	_particles_reconnect_to_structure_bsp (0000)
0008FCD0 0010:
	_new_particle_is_visible (0000)
0008FCE0 0040:
	_particle_get_radius (0000)
0008FD20 0060:
	_valid_real_point3d (0000)
0008FD80 0060:
	_valid_real_argb_color (0000)
0008FDE0 0150:
	_particle_effect_new (0000)
0008FF30 0050:
	_particle_die (0000)
0008FF80 0180:
	_particle_next_sequence (0000)
00090100 00d0:
	_particle_next_frame (0000)
000901D0 00d0:
	_particle_update_frame_time (0000)
000902A0 03a0:
	_particle_update_physics (0000)
00090640 05a0:
	_particle_new (0000)
00090BE0 0120:
	_particles_update (0000)
0025A8F0 0008:
	??_C@_07GFBFDLBM@gravity?$AA@ (0000)
0025A8F8 0008:
	_particle_collision_effect_scale_bounds (0000)
0025A900 0011:
	??_C@_0BB@HHDONMHD@particles_update?$AA@ (0000)
0025A914 0023:
	??_C@_0CD@JPDMOBBK@couldn?8t?5allocate?5particle?5globa@ (0000)
0025A938 0023:
	??_C@_0CD@IKBENHKF@c?3?2halo?2SOURCE?2effects?2particles@ (0000)
0025A95C 0009:
	??_C@_08HIJBMAOA@?$CGdiffuse?$AA@ (0000)
0025A968 0007:
	??_C@_06IOIMBPOK@?$CGlight?$AA@ (0000)
0025A970 0031:
	??_C@_0DB@EEHLCDHM@?$CFs?3?5assert_valid_real_argb_color@ (0000)
0025A9A4 000d:
	??_C@_0N@MNPLGION@?$CGdata?9?$DOcolor?$AA@ (0000)
0025A9B4 002a:
	??_C@_0CK@EAOMHCPC@?$CFs?3?5assert_valid_real_point3d?$CI?$CFf@ (0000)
0025A9E0 0010:
	??_C@_0BA@IFGIHPJG@?$CGdata?9?$DOposition?$AA@ (0000)
0025A9F0 002b:
	??_C@_0CL@HMPNAHGK@?$CFs?3?5assert_valid_real_vector2d?$CI?$CF@ (0000)
0025AA1C 0010:
	??_C@_0BA@OHENJGHL@?$CGdata?9?$DOvelocity?$AA@ (0000)
002DD7A0 0600:
	_particles_update_section (0000)
*/

/* ---------- headers */

#include "effects/particles.h"

#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "effects/effect_definitions.h"
#include "effects/effects.h"
#include "effects/material_effects.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "memory/data.h"
#include "objects/object_lights.h"
#include "objects/objects.h"
#include "physics/point_physics.h"
#include "render/render.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#ifdef HALO_CONSOLE_COLLISION_CACHES
#include "physics/point_leaf_cache.h"
#endif

/* ---------- constants */

enum
{
	MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT = 15,
	NUMBER_OF_PARTICLE_EFFECT_MARKERS = 2
};

#define PARTICLE_SHARED_LIFESPAN 0.7f

enum particle_effect_markers
{
	_particle_effect_velocity_marker = 0,
	_particle_effect_gravity_marker
};

enum material_effect_event
{
	_material_effect_impact = 8
};

enum particle_collision_scale_bounds
{
	_particle_collision_scale_upper_bound = 0,
	_particle_collision_scale_lower_bound
};

enum particle_definition_flags
{
	_particle_definition_can_animate_backwards_bit = 0,
	_particle_definition_animation_stops_at_rest_bit,
	_particle_definition_animation_starts_on_random_frame_bit,
	_particle_definition_animate_once_per_frame_bit,
	_particle_definition_dies_at_rest_bit,
	_particle_definition_dies_on_contact_with_structure_bit,
	_particle_definition_tint_from_diffuse_texture_bit,
	_particle_definition_dies_on_contact_with_water_bit,
	_particle_definition_dies_on_contact_with_air_bit,
	_particle_definition_self_illuminated_bit,
	_particle_definition_random_horizontal_mirroring_bit,
	_particle_definition_random_vertical_mirroring_bit,
	NUMBER_OF_PARTICLE_DEFINITION_FLAGS
};

enum particle_states
{
	_particle_state_next_sequence_initial = 0,
	_particle_state_next_sequence_looping,
	_particle_state_still_looping,
	_particle_state_next_sequence_final,
	NUMBER_OF_PARTICLE_STATES
};

/* ---------- macros */

#define match_assert_valid_real_argb_color(file, line, color)		\
match_vassert(																\
	file,																\
	line,																\
	valid_real_argb_color(color),									\
	csprintf(															\
		temporary,														\
		"%s: assert_valid_real_argb_color(%f, %f, %f, %f)",			\
		#color, (*color).alpha,											\
		(*color).rgb.red, (*color).rgb.green, (*color).rgb.blue		\
	)																	\
)

#define match_assert_valid_real_rgb_color(file, line, rgb)			\
match_vassert(																\
	file,																\
	line,																\
	valid_real_rgb_color(rgb),										\
	csprintf(															\
		temporary,														\
		"%s: assert_valid_real_rgb_color(%f, %f, %f)",					\
		#rgb, (*rgb).red, (*rgb).green, (*rgb).blue					\
	)																	\
)

/* ---------- structures */

/* ---------- prototypes */

static boolean new_particle_is_visible(
	struct particle_definition const *definition,
	struct location const *location,
	real_point3d const *position,
	real radius);
static void particle_effect_new(
	struct particle_datum *particle,
	unsigned long group_tag,
	long effect_index,
	real scale);
static void particle_die(
	long particle_index);
static boolean particle_next_sequence(
	long particle_index);
static boolean particle_next_frame(
	long particle_index);
static boolean particle_update_frame_time(
	long particle_index,
	real dt);
static boolean particle_update_physics(
	long particle_index,
	real dt);

/* ---------- globals */

// {upper, lower} bounds of the collision speed that scales a particle collision effect
static real const particle_collision_effect_scale_bounds[2] = {1.5f, 0.5f};

static struct profile_section particles_update_section = {"particles_update", NONE, TRUE};
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
/* A frame was a tick on the Xbox. The native builds draw several frames per
tick (port/linux/game/render_interpolation.c), so what counted frames counts
30 Hz ticks of game time instead: particles that animate once a frame step
once a tick, and a particle is deleted once it has gone unrendered for
MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT ticks, the frame index drawn at each
of the last ones kept here. */
static real particles_leftover_ticks = 0.f;
static long particles_update_ticks = 0;
static long particles_tick_frame_indices[MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT + 1];
static long particles_tick_frame_head = 0;
#endif

/* port: a particle that is not attached to an object moves (and casts its
collision rays) once a 30 Hz tick, as on the Xbox, rather than at each of the
several frames the native builds draw in a tick - two at 60 frames a second,
four at 120: with 64 players shooting, the rays were about a sixth of the
Switch's game thread. Each such particle keeps where it was at the tick
before, and is drawn between the two by the time into the tick
(particle_render_position): a tick behind, as the objects are drawn
(render_interpolation.c). A new particle stands at its start until its
first tick, as on the Xbox. One not drawn since the tick before (off the
screen, behind a wall, too small to draw) moves once every
PARTICLE_UNSEEN_TICKS ticks instead, by all the time it was owed: unseen
for MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT ticks it is deleted anyway, and
in a 64-player game most of a match's sparks and casings are another
player's. display.particle_ticks off moves them each frame, as before (the
desktop's default; the consoles' is on, HALO_CONSOLE_PARTICLE_TICKS). The
slots are by the particle's absolute index, with its whole datum index to
tell a reused slot; none of it is game state. */
#define PARTICLE_UNSEEN_TICKS 4

/* port: display.particle_limit, the most particles alive at once (0: the
pool's, HALO_PORT_MAXIMUM_PARTICLES; the Xbox's was 1024). With 64 players in
a small map the pool's 8192 filled, and the particles were 30% of the
Switch's game thread. Past the limit the oldest particle goes to make room
for the new one - a fresh spark rather than old smoke, which is fading
anyway - found in a ring of the particles in the order they were made; the
first-person weapon's are never the ones let go. Read each frame; how many
lived is said every 10 s of play. */
static long particles_limit;
/* the fewest particles a network game keeps (the Xbox's own limit) */
#define PARTICLES_NETWORK_FLOOR 1024
static long particles_refused;
static long particles_retired;
static long particles_made_order[HALO_PORT_MAXIMUM_PARTICLES];
static long particles_made_oldest, particles_made_count;
/* the particle particles_update is updating, which the effects of its own
collision may make room for others with: never the one let go */
static long particles_updating_index = NONE;

/* (room for one more under the limit: the oldest that is still alive let go) */
static boolean particles_make_room(
	void)
{
	while (particles_made_count > 0)
	{
		long particle_index = particles_made_order[particles_made_oldest];
		struct particle_datum *particle = datum_try_and_get(particle_data, particle_index);

		particles_made_oldest = (particles_made_oldest + 1) % HALO_PORT_MAXIMUM_PARTICLES;
		particles_made_count--;
		if (particle && particle_index != particles_updating_index &&
			!TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit))
		{
			datum_delete(particle_data, particle_index);
			particles_retired++;
			render_tuning_count(_render_tuning_particles_count, 1);
			return TRUE;
		}
	}
	return FALSE;
}

/* (the particle made, the newest in the ring: a full ring forgets its oldest) */
static void particles_made(
	long particle_index)
{
	if (particles_made_count == HALO_PORT_MAXIMUM_PARTICLES)
	{
		particles_made_oldest = (particles_made_oldest + 1) % HALO_PORT_MAXIMUM_PARTICLES;
		particles_made_count--;
	}
	particles_made_order[(particles_made_oldest + particles_made_count) % HALO_PORT_MAXIMUM_PARTICLES] = particle_index;
	particles_made_count++;
}

static boolean particles_each_frame;
static long particle_tick_owner[HALO_PORT_MAXIMUM_PARTICLES];
static real_point3d particle_tick_previous[HALO_PORT_MAXIMUM_PARTICLES];
static short particle_tick_owed[HALO_PORT_MAXIMUM_PARTICLES];

static char const *particle_effect_marker_names[NUMBER_OF_PARTICLE_EFFECT_MARKERS] =
{
	"velocity",
	"gravity"
};

/* ---------- public code */

void particles_initialize(
	void)
{
#ifndef HALO_XBOX_CONSOLE
	/* the native builds' larger particle pool (halo_port_capacity.h);
	render_particles sizes its unchecked list of visible particles by the same
	value */
	particle_data = game_state_data_new("particle", HALO_PORT_MAXIMUM_PARTICLES, 0x70);
#else
	particle_data = game_state_data_new("particle", 1024, 0x70);
#endif
	if (!particle_data)
		error(_error_immediate, "couldn't allocate particle globals");

	return;
}

void particles_initialize_for_new_map(
	void)
{
	extern int config_boolean(const char *name);
	long slot;

	data_make_valid(particle_data);
	particles_each_frame = config_boolean("display.particle_ticks") == 0;
	particles_made_oldest = particles_made_count = 0;
	for (slot = 0; slot < HALO_PORT_MAXIMUM_PARTICLES; slot++)
		particle_tick_owner[slot] = NONE;

	return;
}

void particles_dispose_from_old_map(
	void)
{
	data_make_invalid(particle_data);

	return;
}

void particles_dispose(
	void)
{
	if (particle_data)
		particle_data = NULL;

	return;
}

void particle_delete(
	long particle_index)
{
	datum_delete(particle_data, particle_index);

	return;
}

void particles_stop_on_first_person_weapon(
	short local_player_index)
{
	long particle_index;

	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);

		if (particle->local_player_index == local_player_index &&
			TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit) &&
			particle->object_index != NONE)
		{
			datum_delete(particle_data, particle_index);
		}
	}

	return;
}

void particles_disconnect_from_structure_bsp(
	void)
{
	return;
}

void particles_reconnect_to_structure_bsp(
	void)
{
	long particle_index;

	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);
		real_point3d const *position;

		if (particle->object_index == NONE)
		{
			position = &particle->position;
		}
		else if (TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit))
		{
			position = &first_person_weapon_get_node_matrix(
				particle->local_player_index,
				particle->node_index)->position;
		}
		else if (object_try_and_get(particle->object_index))
		{
			position = &object_get_node_matrix(
				particle->object_index,
				particle->node_index)->position;
		}
		else
		{
			position = NULL;
		}

		if (!position)
		{
			particle_delete(particle_index);
		}
		else
		{
			scenario_location_from_point(&particle->location, position);
			if (particle->location.cluster_index == NONE)
			{
				particle_delete(particle_index);
			}
		}
	}

	return;
}

static boolean new_particle_is_visible(
	struct particle_definition const *definition,
	struct location const *location,
	real_point3d const *position,
	real radius)
{
	if (scenario_location_potentially_visible_local(location))
		return TRUE;

	return FALSE;
}

real particle_get_radius(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	return ((definition->radius_upper_bound - definition->radius_lower_bound) *
			(particle->age / particle->lifespan) + definition->radius_lower_bound) *
		particle->radius;
}

boolean valid_real_argb_color(
	real_argb_color const *color)
{
	return valid_real(color->alpha) &&
		color->alpha >= 0.0f &&
		color->alpha <= 1.0f &&
		valid_real_rgb_color(&color->rgb);
}

static void particle_effect_new(
	struct particle_datum *particle,
	unsigned long group_tag,
	long effect_index,
	real scale)
{
	real_vector3d velocity;

	velocity.i = particle->translational_velocity.i * (1.0f / TICKS_PER_SECOND);
	velocity.j = particle->translational_velocity.j * (1.0f / TICKS_PER_SECOND);
	velocity.k = particle->translational_velocity.k * (1.0f / TICKS_PER_SECOND);

	if (group_tag == EFFECT_DEFINITION_TAG)
	{
		real_point3d marker_points[NUMBER_OF_PARTICLE_EFFECT_MARKERS];
		real_vector3d marker_forwards[NUMBER_OF_PARTICLE_EFFECT_MARKERS];

		marker_points[_particle_effect_gravity_marker] = particle->position;
		marker_points[_particle_effect_velocity_marker] = particle->position;
		marker_forwards[_particle_effect_velocity_marker] = particle->direction;
		marker_forwards[_particle_effect_gravity_marker] = *global_down3d;

		normalize3d(&marker_forwards[_particle_effect_velocity_marker]);

		effect_new_unattached_from_markers(
			effect_index,
			NONE,
			&velocity,
			NUMBER_OF_PARTICLE_EFFECT_MARKERS,
			particle_effect_marker_names,
			marker_points,
			marker_forwards,
			scale,
			0.0f,
			NULL,
			NULL,
			FALSE);
	}
	else if (group_tag == SOUND_DEFINITION_TAG)
	{
		struct sound_location sound_location;

		sound_location.position = particle->position;
		sound_location.forward = *global_forward3d;
		sound_location.translational_velocity = velocity;
		sound_location.game_location = particle->location;

		unattached_impulse_sound_new(effect_index, &sound_location, scale);
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\effects\\particles.c",
			799,
			FALSE,
			NULL);
	}

	return;
}

static void particle_die(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	if (definition->effect.index != NONE)
	{
		particle_effect_new(
			particle,
			definition->effect.group_tag,
			definition->effect.index,
			0.0f);
	}

	datum_delete(particle_data, particle_index);

	return;
}

static boolean particle_next_sequence(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);

	particle->sequence_index = NONE;

	if (particle->state == _particle_state_next_sequence_initial)
	{
		if (definition->initial_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->first_sequence_index +
				local_random_range(0, definition->initial_sequence_count));
		}

		particle->state++;
	}

	if ((particle->sequence_index == NONE &&
			particle->state == _particle_state_next_sequence_looping) ||
		particle->state == _particle_state_still_looping)
	{
		if (particle->state == _particle_state_next_sequence_looping)
			particle->state = _particle_state_still_looping;

		if (particle->age < particle->lifespan &&
			definition->looping_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->initial_sequence_count +
				definition->first_sequence_index +
				local_random_range(0, definition->looping_sequence_count));
		}
		else
		{
			particle->state++;
		}
	}

	if (particle->sequence_index == NONE &&
		particle->state == _particle_state_next_sequence_final)
	{
		if (definition->final_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->looping_sequence_count +
				definition->initial_sequence_count +
				definition->first_sequence_index +
				local_random_range(0, definition->final_sequence_count));
		}

		particle->state++;
	}

	if (particle->sequence_index == NONE || !bitmap->sequences.count)
	{
		particle_die(particle_index);

		return FALSE;
	}

	particle->sequence_index = (short)PIN(particle->sequence_index, 0, bitmap->sequences.count - 1);

	return TRUE;
}

static boolean particle_next_frame(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);
	boolean result = TRUE;

	particle->frame_time = 0.0f;

	if (TEST_FLAG(particle->flags, _particle_datum_animates_backwards_bit))
	{
		if (particle->frame_index > 0)
		{
			particle->frame_index--;
		}
		else
		{
			result = particle_next_sequence(particle_index);

			if (result)
			{
				struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
					&bitmap->sequences,
					particle->sequence_index,
					struct bitmap_group_sequence);

				particle->frame_index = (short)(sequence->sprites.count - 1);
			}
		}
	}
	else
	{
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
			&bitmap->sequences,
			particle->sequence_index,
			struct bitmap_group_sequence);

		if (particle->frame_index + 1 < sequence->sprites.count)
		{
			particle->frame_index++;
		}
		else
		{
			result = particle_next_sequence(particle_index);
			particle->frame_index = 0;
		}
	}

	return result;
}

static boolean particle_update_frame_time(
	long particle_index,
	real dt)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	boolean result = TRUE;

	if (!TEST_FLAG(definition->flags, _particle_definition_animation_stops_at_rest_bit) ||
		!TEST_FLAG(particle->flags, _particle_datum_at_rest_bit))
	{
		if (TEST_FLAG(definition->flags, _particle_definition_animate_once_per_frame_bit))
		{
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
			if (dt != 0.0f && particles_update_ticks > 0)
#else
			if (dt != 0.0f)
#endif
				return particle_next_frame(particle_index);
		}
		else
		{
			if (particle->frame_time == -1.0f)
			{
				result = particle_next_frame(particle_index);
				particle->frame_time = 0.0f;
			}

			while (dt > 0.0f && result)
			{
				real frame_time_remaining = particle->frame_span - particle->frame_time;

				if (frame_time_remaining <= dt)
				{
					result = particle_next_frame(particle_index);
					dt = dt - frame_time_remaining;
				}
				else
				{
					particle->frame_time = dt + particle->frame_time;

					break;
				}
			}
		}
	}

	return result;
}

static boolean particle_update_physics(
	long particle_index,
	real dt)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	if (!TEST_FLAG(particle->flags, _particle_datum_at_rest_bit))
	{
		boolean settled = FALSE;
		struct point_physics_definition *physics = point_physics_definition_get(definition->physics.index);
HALO2(		{ extern boolean halo3_mode_active(void); extern int h2_particle_style_motion(void const *definition, float velocity[3], float dt); if (particle->object_index != NONE && halo3_mode_active()) h2_particle_style_motion(definition, &particle->translational_velocity.i, dt); } /* port: the gravity and air friction of a Halo 3 particle attached to an object (a free one's: below) */)
		if (particle->object_index == NONE)
		{
			real_vector3d collision_normal;
			short collision_material_type;
			unsigned long collision_flags; HALO2({ void h2_particle_move(void const *, real_vector3d *, real); /* port: a Halo 2 particle's own gravity and drag (h2_particle_draw.c) */ h2_particle_move(definition, &particle->translational_velocity, dt); })

			HALO2({ extern boolean halo3_mode_active(void); int h2_particle_style_motion(void const *, float *, float); /* port: a Halo 3 particle's own gravity and drag (a tag made by h2_effects.c alone: h2_particle_styles.c); a Halo 2 one's: h2_particle_move above, once a tick */ if (halo3_mode_active()) h2_particle_style_motion(definition, &particle->translational_velocity.i, dt); })

#ifdef HALO_CONSOLE_COLLISION_CACHES
			/* port: the particle names its cell (point_leaf_cache.c) */
			collision_flags = point_physics_update_keyed(
				POINT_LEAF_KEY(_point_leaf_particle, particle_index),
#else
			collision_flags = point_physics_update(
#endif
				0,
				physics,
				&particle->location,
				NONE,
				&particle->position,
				&particle->translational_velocity,
				NULL,
				&collision_normal,
				&collision_material_type,
				particle_get_radius(particle_index),
				dt);

			if (TEST_FLAG(collision_flags, _point_physics_collided_with_structure_bit))
			{
				long collision_effect_index = definition->collision_effect.index;

				HALO2({ boolean h3_level_direct_loaded(void); void h3_sound1_particle_collision(long, long, real_point3d const *, real_vector3d const *, real_vector3d const *, short); /* port: a Halo 3 particle's first collision plays its own collision attachments - a casing's (h3_sound1.c) */ if (h3_level_direct_loaded()) h3_sound1_particle_collision(particle->definition_index, particle_index, &particle->position, &collision_normal, &particle->translational_velocity, collision_material_type); })

				if (collision_effect_index != NONE ||
					definition->collision_material_effects.index)
				{
					real scale = (magnitude3d(&particle->translational_velocity) -
						particle_collision_effect_scale_bounds[_particle_collision_scale_lower_bound]) /
						(particle_collision_effect_scale_bounds[_particle_collision_scale_upper_bound] -
							particle_collision_effect_scale_bounds[_particle_collision_scale_lower_bound]);

					if (scale < 0.0f)
						scale = 0.0f;
					else if (scale > 1.0f)
						scale = 1.0f;

					if (collision_effect_index != NONE)
					{
						particle_effect_new(
							particle,
							definition->collision_effect.group_tag,
							collision_effect_index,
							scale);
					}

					if (definition->collision_material_effects.index != NONE &&
						material_effect_visible(&particle->position))
					{
						material_effect_new(
							definition->collision_material_effects.index,
							_material_effect_impact,
							collision_material_type,
							&particle->position,
							&collision_normal,
							&particle->location,
							scale);
					}
				}

				if (TEST_FLAG(definition->flags,
					_particle_definition_dies_on_contact_with_structure_bit))
				{
					if (definition->collision_effect.index == NONE)
						particle_die(particle_index);
					else
						particle_delete(particle_index);

					return FALSE;
				}
			}

			if ((TEST_FLAG(collision_flags, _point_physics_in_air_bit) &&
					TEST_FLAG(definition->flags,
						_particle_definition_dies_on_contact_with_air_bit)) ||
				(TEST_FLAG(collision_flags, _point_physics_in_water_bit) &&
					TEST_FLAG(definition->flags,
						_particle_definition_dies_on_contact_with_water_bit)))
			{
				particle_die(particle_index);

				return FALSE;
			}

			if (TEST_FLAG(collision_flags, _point_physics_collided_with_structure_bit) ||
				TEST_FLAG(collision_flags, _point_physics_collided_with_water_bit))
			{
				if (collision_normal.k > 0.8f)
					settled = TRUE;

				particle->frame_span = definition->frames_per_second_contact_deterioration +
					particle->frame_span;
			}
		}
		else
		{
			real radius;
			real friction;
			real mass;
			real scale;

			if (!TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit) &&
				!object_try_and_get(particle->object_index))
			{
				datum_delete(particle_data, particle_index);

				return FALSE;
			}

			radius = particle_get_radius(particle_index);
			friction = physics->air_friction * radius * radius;
			mass = point_physics_definition_get_mass(physics, radius);

			if (mass == 0.0f)
			{
				scale = (friction == 0.0f) ? 1.0f : 0.0f;
			}
			else
			{
				scale = 1.0f - friction / mass * dt;
				if (scale < 0.0f)
					scale = 0.0f;
				else if (scale > 1.0f)
					scale = 1.0f;
			}

			particle->translational_velocity.i = scale * particle->translational_velocity.i;
			particle->translational_velocity.j = scale * particle->translational_velocity.j;
			particle->translational_velocity.k = scale * particle->translational_velocity.k;

			particle->position.x = particle->translational_velocity.i * dt + particle->position.x;
			particle->position.y = particle->translational_velocity.j * dt + particle->position.y;
			particle->position.z = particle->translational_velocity.k * dt + particle->position.z;

			settled = TRUE;
		}

		if (magnitude_squared3d(&particle->translational_velocity) < 0.0625f)
		{
			if (settled)
			{
				if (TEST_FLAG(definition->flags, _particle_definition_dies_at_rest_bit))
				{
					particle_die(particle_index);

					return FALSE;
				}

				SET_FLAG(particle->flags, _particle_datum_at_rest_bit, TRUE);
			}
		}
		else
		{
			particle->direction = particle->translational_velocity;
		}

		particle->rotation = dt * particle->angular_velocity + particle->rotation;
	}
	else if (particle->object_index != NONE && !object_try_and_get(particle->object_index))
	{
		datum_delete(particle_data, particle_index);

		return FALSE;
	}

	return TRUE;
}

void particle_new(
	struct new_particle_data const *data)
{
	struct particle_definition *definition;
	struct particle_datum *particle;
	struct location location;
	real_point3d position;
	long particle_index; HALO2(if (__extension__ ({ boolean halo2_mode_active(void); halo2_mode_active(); }) && (data->velocity.i != data->velocity.i || data->velocity.j != data->velocity.j || data->velocity.k != data->velocity.k || data->position.x != data->position.x)) return;)
#ifdef HALO_CONSOLE_COLLISION_CACHES
	struct point_leaf_cell seed;
#endif

	match_assert_valid_real_vector3d(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		109,
		&data->velocity);
	match_assert_valid_real_point3d(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		110,
		&data->position);
	match_assert_valid_real_argb_color(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		111,
		&data->color);

	if (data->definition_index == NONE)
		return;

	definition = particle_definition_get(data->definition_index);

	if (data->object_index != NONE)
	{
		if (data->attached_to_local_player)
		{
			matrix4x3_transform_point(
				first_person_weapon_get_node_matrix(data->local_player_index, data->node_index),
				&data->position,
				&position);
		}
		else
		{
			matrix4x3_transform_point(
				object_get_node_matrix(data->object_index, data->node_index),
				&data->position,
				&position);
		}
	}
	else
	{
		position = data->position;
	}

#ifdef HALO_CONSOLE_COLLISION_CACHES
	/* port: the point's cell kept for the particle's first move
	(point_leaf_cache.c): the same leaf */
	scenario_location_from_point_seed(&location, &position, &seed);
#else
	scenario_location_from_point(&location, &position);
#endif

	if (location.leaf_index == NONE ||
		!new_particle_is_visible(definition, &location, &position, data->radius))
	{
		return;
	}

	if (particles_limit > 0 && particle_data->actual_count >= particles_limit && !particles_make_room())
	{
		particles_refused++;
		render_tuning_count(_render_tuning_particles_count, 1);
		return;
	}
	particle_index = datum_new(particle_data);

	if (particle_index == NONE)
		return;
#ifdef HALO_CONSOLE_COLLISION_CACHES
	point_leaf_cache_seed_store(POINT_LEAF_KEY(_point_leaf_particle, particle_index), &seed);
#endif
	particles_made(particle_index);

	particle = particle_get(particle_index);

	particle->flags = 0;
	if (TEST_FLAG(definition->flags, _particle_definition_can_animate_backwards_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_animates_backwards_bit);
	}
	if (TEST_FLAG(definition->flags, _particle_definition_random_horizontal_mirroring_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_u_mirror_bit);
	}
	if (TEST_FLAG(definition->flags, _particle_definition_random_vertical_mirroring_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_v_mirror_bit);
	}
	SET_FLAG(particle->flags, _particle_datum_dont_draw_first_person_bit,
		data->dont_draw_first_person);
	SET_FLAG(particle->flags, _particle_datum_dont_draw_third_person_bit,
		data->dont_draw_third_person);
	SET_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit,
		data->attached_to_local_player);

	particle->definition_index = data->definition_index;
	particle->local_player_index = (byte)data->local_player_index;
	particle->object_index = data->object_index;
	particle->node_index = data->node_index;
	particle->state = _particle_state_next_sequence_initial;
	particle->last_rendered_frame_index = render.frame_index;

	particle->lifespan = real_local_random_range(
		definition->life_span_lower_bound,
		definition->life_span_upper_bound);
	if (particle->lifespan > PARTICLE_SHARED_LIFESPAN)
	{
		particle->lifespan = (particle->lifespan - PARTICLE_SHARED_LIFESPAN) /
			local_player_count() + PARTICLE_SHARED_LIFESPAN;
	}

	particle->frame_span = definition->frames_per_second_upper_bound != 0.0f
		? 1.0f / real_local_random_range(
			definition->frames_per_second_lower_bound,
			definition->frames_per_second_upper_bound)
		: FLT_MAX;
	particle->frame_time = -1.0f;

	particle->location = location;
	particle->position = data->position;
	particle->direction = data->direction;
	particle->rotation = data->rotation;
	particle->radius = data->radius;
	particle->color = data->color;
	particle->translational_velocity = data->velocity;

	if (particle->object_index == NONE)
	{
		real mass = point_physics_definition_get_mass(
			point_physics_definition_get(definition->physics.index),
			particle_get_radius(particle_index));

		particle->translational_velocity.i = data->initial_impulse.i * mass +
			particle->translational_velocity.i;
		particle->translational_velocity.j = data->initial_impulse.j * mass +
			particle->translational_velocity.j;
		particle->translational_velocity.k = data->initial_impulse.k * mass +
			particle->translational_velocity.k;
	}

	particle->angular_velocity = data->angular_velocity;

	if (!TEST_FLAG(definition->flags, _particle_definition_self_illuminated_bit) ||
		TEST_FLAG(definition->flags, _particle_definition_tint_from_diffuse_texture_bit))
	{
		real_rgb_color light;
		real_rgb_color diffuse;

		light_particle(&position, &light, &diffuse, FALSE);

		match_assert_valid_real_rgb_color(
			"c:\\halo\\SOURCE\\effects\\particles.c",
			207,
			&light);
		match_assert_valid_real_rgb_color(
			"c:\\halo\\SOURCE\\effects\\particles.c",
			208,
			&diffuse);

		if (!TEST_FLAG(definition->flags, _particle_definition_self_illuminated_bit))
		{
			particle->color.rgb.red *= light.red;
			particle->color.rgb.green *= light.green;
			particle->color.rgb.blue *= light.blue;
		}

		if (TEST_FLAG(definition->flags, _particle_definition_tint_from_diffuse_texture_bit))
		{
			particle->color.rgb.red *= diffuse.red;
			particle->color.rgb.green *= diffuse.green;
			particle->color.rgb.blue *= diffuse.blue;
		}
	}

	if (particle_next_sequence(particle_index))
	{
		struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
			&bitmap->sequences,
			particle->sequence_index,
			struct bitmap_group_sequence);

		if (TEST_FLAG(definition->flags,
			_particle_definition_animation_starts_on_random_frame_bit))
		{
			particle->frame_index = (short)((TEST_FLAG(particle->flags,
					_particle_datum_animates_backwards_bit) ? 1 : NONE) +
				local_random_range(0, (short)sequence->sprites.count));
		}
		else if (TEST_FLAG(particle->flags, _particle_datum_animates_backwards_bit))
		{
			particle->frame_index = (short)sequence->sprites.count;
		}
		else
		{
			particle->frame_index = NONE;
		}
	}

	return;
}

/* port: display.plasma_sparks. A particle that plays one sequence of a
single sprite and ends (no looping or final sequences) is made in a tick, and on the Xbox the first
update after it, a whole tick, ran a frame of it out before it was drawn: one
whose sequence is a single frame at 30 frames a second never showed. The blue
bolts off a live plasma grenade (detonation start's plasma electric bolts:
one sprite at 30 frames a second) are such particles. The native builds
update particles every frame, so at high frame rates they showed for a frame
or two, and at 30 not at all. Off (the default): a new particle's first update
is a whole tick, as on the Xbox, at any frame rate. On: it is drawn once
before its first update, at any frame rate. Thanks to ugoboom. */
static boolean particles_plasma_sparks;

static real particle_first_frame_time(
	struct particle_definition const *definition,
	real dt)
{
	struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);
	short sequence;

	if (definition->looping_sequence_count > 0 ||
		definition->final_sequence_count > 0 ||
		TEST_FLAG(definition->flags, _particle_definition_animate_once_per_frame_bit))
	{
		return dt;
	}
	/* (only one whose sequences are a single sprite each, which the first
	update ran out: one with more frames is left as it was) */
	for (sequence = definition->first_sequence_index;
		sequence < definition->first_sequence_index + definition->initial_sequence_count;
		sequence++)
	{
		if (sequence < 0 || sequence >= bitmap->sequences.count ||
			TAG_BLOCK_GET_ELEMENT(&bitmap->sequences, sequence, struct bitmap_group_sequence)->sprites.count > 1)
		{
			return dt;
		}
	}
	if (particles_plasma_sparks)
		return 0.0f;
	return MAX(dt, 1.0f / TICKS_PER_SECOND);
}

void particles_update(
	real dt)
{
	long particle_index;

	profile_enter(particles_update_section);

	/* port: a stream of particles from an object held back in the tick,
	made as the frames between the ticks reach them
	(port/linux/game/render_interpolation.c) */
	render_interpolation_particles_due();

	{
		extern long config_integer(const char *name);
		extern int config_boolean(const char *name);
		extern void platform_log(const char *format, ...);
		static long counted_frames, counted_alive, counted_most;
		static real counted_seconds;

#ifdef HALO_CONSOLE_SETTINGS_ON_CHANGE
		{
			/* (read again only when the settings change: halo_port_features.h) */
			extern unsigned long config_changes(void);
			static unsigned long limit_read_at = (unsigned long)-1;
			static long limit;

			if (limit_read_at != config_changes())
			{
				limit_read_at = config_changes();
				limit = config_integer("display.particle_limit");
			}
			particles_limit = limit;
		}
#else
		particles_limit = config_integer("display.particle_limit");
#endif
		/* port: in a network game nobody sees fewer particles than the Xbox
		kept, its 1024: a lower display.particle_limit would take away smoke
		and dust that hide players ([tuning] in config.toml is for what is
		drawn, never for an edge). Said once a value */
		if (particles_limit > 0 && particles_limit < PARTICLES_NETWORK_FLOOR &&
			(game_connection() == _game_connection_network_client ||
			game_connection() == _game_connection_network_server))
		{
			static long said_for;

			if (said_for != particles_limit)
			{
				said_for = particles_limit;
				platform_log("tuning: display.particle_limit %ld held at %d in a network game (the Xbox's own)",
					particles_limit, PARTICLES_NETWORK_FLOOR);
			}
			particles_limit = PARTICLES_NETWORK_FLOOR;
		}
#ifdef HALO_XBOX_CONSOLE
		/* (the original Xbox's default and a network game's floor are its
		pool's 1024: at it, no limit of the port's, so a full pool makes no
		new particle, as retail) */
		if (particles_limit >= 1024)
			particles_limit = 0;
#endif
		{
			/* (read again only when the settings change: a string's
			lookup each frame on the consoles) */
			extern unsigned long config_changes(void);
			static unsigned long plasma_sparks_read_at = (unsigned long)-1;

			if (plasma_sparks_read_at != config_changes())
			{
				plasma_sparks_read_at = config_changes();
				particles_plasma_sparks = config_boolean("display.plasma_sparks") != 0;
			}
		}
		counted_frames++;
		counted_alive += particle_data->actual_count;
		counted_most = MAX(counted_most, (long)particle_data->actual_count);
		counted_seconds += dt;
		if (counted_seconds >= 10.0f)
		{
			if (counted_most > 0)
				platform_log("particles: %.0f alive on average, %ld the most; past display.particle_limit (%ld), %ld of the "
					"oldest let go for new ones, %ld not made", (double)counted_alive / counted_frames, counted_most,
					particles_limit, particles_retired, particles_refused);
			counted_frames = counted_alive = counted_most = 0;
			particles_refused = particles_retired = 0;
			counted_seconds = 0.0f;
		}
	}

#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
	{
		long tick;

		particles_leftover_ticks += dt * TICKS_PER_SECOND;
		particles_update_ticks = (long)particles_leftover_ticks;
		particles_leftover_ticks -= (real)particles_update_ticks;
		for (tick = 0;
			tick < MIN(particles_update_ticks, (long)NUMBEROF(particles_tick_frame_indices));
			tick++)
		{
			particles_tick_frame_head =
				(particles_tick_frame_head + 1) % NUMBEROF(particles_tick_frame_indices);
			particles_tick_frame_indices[particles_tick_frame_head] = render.frame_index;
		}
	}

#endif
	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);
		struct particle_definition *definition = particle_definition_get(particle->definition_index);
		boolean was_new = (particle->age == 0.0f);

		particles_updating_index = particle_index;

#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
		if (render.frame_index - particle->last_rendered_frame_index >
			MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT &&
			particle->last_rendered_frame_index < particles_tick_frame_indices[
				(particles_tick_frame_head + 1) % NUMBEROF(particles_tick_frame_indices)])
#else
		if (render.frame_index - particle->last_rendered_frame_index >
			MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT)
#endif
		{
			datum_delete(particle_data, particle_index);
		}
		else
		{
			particle->age = dt + particle->age;

			if (particle->age >= particle->lifespan &&
				!was_new &&
				!definition->final_sequence_count)
			{
				particle_die(particle_index);
			}
			else
			{
				if (particle_update_frame_time(particle_index,
					was_new ? particle_first_frame_time(definition, dt) : dt))
				{
#ifdef HALO_XBOX_CONSOLE
					/* the Xbox runs at the game's 30 Hz; the tick mode's tables are left out to save its memory */
					particle_update_physics(particle_index, dt);
#else
					long slot = particle_index & 0xFFFF;

					if (particles_each_frame || particle->object_index != NONE ||
						slot >= HALO_PORT_MAXIMUM_PARTICLES)
					{
						particle_update_physics(particle_index, dt);
					}
					/* (port: moved once a tick, the time of the ticks passed;
					drawn between the two ticks' positions) */
					else if (particles_update_ticks > 0)
					{
						/* (drawn since the tick before this frame's: the frame index
						drawn at that tick, particles_tick_frame_indices, past the
						ticks this frame has recorded) */
						long seen_since = particles_tick_frame_indices[
							(particles_tick_frame_head + NUMBEROF(particles_tick_frame_indices) -
								MIN(particles_update_ticks, (long)NUMBEROF(particles_tick_frame_indices) - 1)) %
							NUMBEROF(particles_tick_frame_indices)];
						long ticks = particles_update_ticks;

						if (particle_tick_owner[slot] == particle_index)
							ticks += particle_tick_owed[slot];
						if (particle_tick_owner[slot] == particle_index &&
							particle->last_rendered_frame_index < seen_since &&
							ticks < PARTICLE_UNSEEN_TICKS)
						{
							particle_tick_owed[slot] = (short)ticks;
						}
						else
						{
							particle_tick_previous[slot] = particle->position;
							particle_tick_owner[slot] = particle_index;
							particle_tick_owed[slot] = 0;
							particle_update_physics(particle_index, (real)ticks / (real)TICKS_PER_SECOND);
						}
					}
#endif
					HALO2({ void h2_particle_shed(long, real); /* port: a Halo 2 particle's attached particle system (h2_particle_draw.c) */ if (!was_new) h2_particle_shed(particle_index, dt); })
				}
			}
		}
	}

	particles_updating_index = NONE;
	profile_exit(particles_update_section);

	return;
}

/* port: where a particle not attached to an object is drawn: between the
positions of its last two ticks, by the time into the tick (particles_update) */
void particle_render_position(
	long particle_index,
	real_point3d *position)
{
	struct particle_datum *particle = particle_get(particle_index);
#ifndef HALO_XBOX_CONSOLE
	long slot = particle_index & 0xFFFF;
#endif

	*position = particle->position;
#ifndef HALO_XBOX_CONSOLE
	if (!particles_each_frame && slot < HALO_PORT_MAXIMUM_PARTICLES &&
		particle_tick_owner[slot] == particle_index &&
		!TEST_FLAG(particle->flags, _particle_datum_at_rest_bit))
	{
		real_point3d const *previous = &particle_tick_previous[slot];
		real t = PIN(particles_leftover_ticks, 0.0f, 1.0f);

		position->x = previous->x + (particle->position.x - previous->x) * t;
		position->y = previous->y + (particle->position.y - previous->y) * t;
		position->z = previous->z + (particle->position.z - previous->z) * t;
	}
#endif

	return;
}

/* ---------- private code */
