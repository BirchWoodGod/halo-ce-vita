/*
RENDER_PARTICLES.C

symbols in this file:
0017BD20 00b0:
	_local_player_is_first_person (0000)
0017BDD0 0030:
	_compare_rendered_particles (0000)
0017BE00 0490:
	_render_particles (0000)
0030E180 05f8:
	_render_particles_section (0000)
*/

/* ---------- headers */

#include <stdlib.h>

#include "camera/director.h"
#include "cseries/cseries.h"
#include "cseries/profile.h"
#include "effects/particles.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "render.h"
#include "render_cameras_internal.h"
#include "render_particles.h"
#include "render_sprite.h"
#include "tag_files/tag_groups.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "rasterizer/rasterizer.h" /* port: (render_particles_cut_run) */
#include "bitmaps/bitmap_group.h" /* port: (render_particles_part_group_bound) */
#ifdef HALO_HALO2
#include "bitmaps/bitmap_color_conversion.h" /* port: (render_particle_model) */
#include "cache/texture_cache.h"
#endif

/* ---------- constants */

enum
{
#ifndef HALO_XBOX_CONSOLE
	/* render_particles lists every visible particle in an array of this size
	without a bound check, so it must stay the size of the native builds'
	particle pool (effects/particles.c, halo_port_capacity.h) */
	MAXIMUM_RENDERED_PARTICLES = HALO_PORT_MAXIMUM_PARTICLES,
#else
	MAXIMUM_RENDERED_PARTICLES = 1024,
#endif
	/* the native builds' (halo_port_capacity.h: the Xbox's 512 on Android
	and the Xbox builds) */
	MAXIMUM_RENDERED_PARTICLE_GROUPS = HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS,
};

/* ---------- macros */

/* ---------- structures */

struct rendered_particle_datum
{
	short particle_index;
	short definition_index;
	short cluster_index;
	boolean attached_to_first_person_weapon;
	byte pad;
};

typedef char rendered_particle_size_assert[
	sizeof(struct rendered_particle_datum) == 8 ? 1 : -1];

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: with a tick beside the render (tick_overlap.h), each particle the
render's walk finds is copied whole, by its slot, and drawn from the copy:
the tick deletes particles and gives their slots to new ones while the
render reads them (a particle then read half as the new one: an object of
NONE, a node of -1). A slot the tick touched since the walk found it gives
the particle as the tick deleted it (kept until the join). The copies are
on render_particles' stack (the game thread's), as many as the Xbox drew at
most; a particle past them is read live, as without the copies */
enum
{
	RENDER_PARTICLE_COPIES = 1024
};
static struct particle_datum *render_particles_copies;
/* (by slot: the particle's copy, or NONE: read live) */
static short *render_particles_copy_of_slot;
static boolean render_particles_copying;
#define RENDERED_PARTICLE_GET(rendered) \
	(render_particles_copying && render_particles_copy_of_slot[(word)(rendered)->particle_index] != NONE ? \
		&render_particles_copies[render_particles_copy_of_slot[(word)(rendered)->particle_index]] : \
		particle_get((rendered)->particle_index))
#define PLACE_OBJECT_INDEX place_object_index
#define PLACE_NODE_INDEX place_node_index
#else
#define RENDERED_PARTICLE_GET(rendered) particle_get((rendered)->particle_index)
#define PLACE_OBJECT_INDEX particle->object_index
#define PLACE_NODE_INDEX particle->node_index
#endif

/* ---------- prototypes */

/* ---------- globals */

static struct profile_section render_particles_section =
{
	"render_particles",
	NONE,
	TRUE,
};

/* ---------- public code */

boolean local_player_is_first_person(
	short local_player_index)
{
	boolean result =
		director_get_perspective(local_player_index) ==
		_director_perspective_first_person;

	if (!result)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_get(player_index);

		if (player->unit_index != NONE)
		{
			struct unit_datum *unit = unit_get(player->unit_index);

			if (unit->object.parent_object_index != NONE &&
				unit->unit.parent_seat_index != NONE)
			{
				struct unit_datum *parent_unit =
					unit_get(unit->object.parent_object_index);
				struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
					&unit_definition_get(parent_unit->definition_index)->unit.seats,
					unit->unit.parent_seat_index,
					struct unit_seat);

				if (TEST_FLAG(seat->flags, _unit_seat_gunner_bit))
					result = TRUE;
			}
		}
	}

	return result;
}

static int __cdecl compare_rendered_particles(
	void const *left_pointer,
	void const *right_pointer)
{
	struct rendered_particle_datum const *left = left_pointer;
	struct rendered_particle_datum const *right = right_pointer;
	int result = left->definition_index - right->definition_index;

	if (!result)
	{
		result = left->cluster_index - right->cluster_index;
		if (!result)
		{
			result =
				left->attached_to_first_person_weapon -
				right->attached_to_first_person_weapon;
		}
	}

	return result;
}

/* port: the visible particles in compare_rendered_particles' order, by a
radix sort on the same key (definition, cluster, attached to the
first-person weapon) a byte at a time, each pass skipped when every particle
has the same byte: qsort's (musl's smoothsort, swapping the records by
memcpy) was a third of the particles' drawing in a 64-player match. It is
stable, so a group's particles keep the order they were listed in, which
qsort never promised. */
static void rendered_particles_sort(
	struct rendered_particle_datum *particles,
	long count)
{
	static struct rendered_particle_datum scratch[MAXIMUM_RENDERED_PARTICLES];
	struct rendered_particle_datum *from = particles;
	struct rendered_particle_datum *to = scratch;
	long index;
	short pass;

	/* (least significant first: the flag, the cluster's two bytes, the
	definition's two; the signed values offset so that they sort as numbers) */
	for (pass = 0; pass < 5; pass++)
	{
		long counts[256];
		long total = 0;
		short digit;

		csmemset(counts, 0, sizeof(counts));
		for (index = 0; index < count; index++)
		{
			struct rendered_particle_datum const *particle = &from[index];
			unsigned long key = pass == 0 ? (unsigned long)(particle->attached_to_first_person_weapon != 0) :
				pass < 3 ? (unsigned long)(word)(particle->cluster_index ^ 0x8000) >> (8 * (pass - 1)) :
				(unsigned long)(word)(particle->definition_index ^ 0x8000) >> (8 * (pass - 3));

			counts[key & 0xFF]++;
		}
		for (digit = 0; digit < 256; digit++)
		{
			if (counts[digit] == count)
				break;
		}
		if (digit < 256)
			continue;
		for (digit = 0; digit < 256; digit++)
		{
			long here = counts[digit];

			counts[digit] = total;
			total += here;
		}
		for (index = 0; index < count; index++)
		{
			struct rendered_particle_datum const *particle = &from[index];
			unsigned long key = pass == 0 ? (unsigned long)(particle->attached_to_first_person_weapon != 0) :
				pass < 3 ? (unsigned long)(word)(particle->cluster_index ^ 0x8000) >> (8 * (pass - 1)) :
				(unsigned long)(word)(particle->definition_index ^ 0x8000) >> (8 * (pass - 3));

			to[counts[key & 0xFF]++] = *particle;
		}
		{
			struct rendered_particle_datum *swap = from;

			from = to;
			to = swap;
		}
	}
	if (from != particles)
		csmemcpy(particles, from, (size_t)count * sizeof(*particles));

	return;
}

/* port: the depths the transparent queue's groups sort at, and a run of
particles where they are drawn, the key of the part each is in (NONE when
it is not drawn) and the order they are built in (render_particles_cut_run):
sized for the most groups a frame may have, a console's above its memory
baseline (halo_port_capacity.h) */
static real render_particles_depths[RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS_EXTRAS];
static short render_particles_part_counts[RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS_EXTRAS + 1];
static short render_particles_part_ends[MAXIMUM_RENDERED_PARTICLES];
static real_point3d render_particles_run_positions[MAXIMUM_RENDERED_PARTICLES];
static real_vector3d render_particles_run_directions[MAXIMUM_RENDERED_PARTICLES];
static short render_particles_run_keys[MAXIMUM_RENDERED_PARTICLES];
static short render_particles_run_order[MAXIMUM_RENDERED_PARTICLES];

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* the walk's copy of a particle (the live one past the copies; NULL: none
to draw) */
static struct particle_datum *render_particle_copy(
	long particle_index,
	struct particle_datum *live,
	short *copy_count)
{
	word slot = (word)particle_index;
	struct particle_datum *copy;

	if (slot >= MAXIMUM_RENDERED_PARTICLES)
		return NULL;
	if (*copy_count >= RENDER_PARTICLE_COPIES)
	{
		render_particles_copy_of_slot[slot] = NONE;
		return live;
	}
	copy = &render_particles_copies[*copy_count];
	csmemcpy(copy, live, sizeof(*copy));
	/* (the tick marks a slot before it writes a new particle in it) */
	__atomic_thread_fence(__ATOMIC_ACQUIRE);
	if (halo_epoch_datum_state(particle_data, slot) != _halo_epoch_datum_live ||
		((struct datum_header volatile *)live)->identifier != (short)(particle_index >> 16))
	{
		struct particle_datum const *kept = halo_epoch_render_lookup(particle_data, particle_index, NULL);

		halo_tick_overlap_render_race(_tick_overlap_race_particle);
		if (!kept)
			return NULL;
		csmemcpy(copy, kept, sizeof(*copy));
	}
	render_particles_copy_of_slot[slot] = *copy_count;
	(*copy_count)++;
	return copy;
}

/* particle_get_radius, of the copy */
static real render_particle_radius(
	struct particle_datum const *particle)
{
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	return ((definition->radius_upper_bound - definition->radius_lower_bound) *
			(particle->age / particle->lifespan) + definition->radius_lower_bound) *
		particle->radius;
}
#endif

/* port: a particle's place and direction, as render_particles found them
as it built the particle's sprite: FALSE, the particle deleted, when the
object it is on is gone */
static boolean render_particle_place(
	struct rendered_particle_datum const *rendered_particle,
	real_point3d *position,
	real_vector3d *direction)
{
	struct particle_datum *particle = RENDERED_PARTICLE_GET(rendered_particle);
#ifdef HALO_CONSOLE_TICK_OVERLAP
	long const place_object_index = particle->object_index;
	short const place_node_index = particle->node_index;
#endif

	if (PLACE_OBJECT_INDEX != NONE)
	{
		real_matrix4x3 const *node_matrix;

		if (TEST_FLAG(
			particle->flags,
			_particle_datum_attached_to_local_player_bit))
		{
			node_matrix =
				first_person_weapon_get_node_matrix(
					particle->local_player_index,
					PLACE_NODE_INDEX);
		}
		else if (object_try_and_get(PLACE_OBJECT_INDEX))
		{
			node_matrix = object_get_node_matrix(
				PLACE_OBJECT_INDEX,
				PLACE_NODE_INDEX);
		}
		else
		{
#ifdef HALO_CONSOLE_TICK_OVERLAP
			/* port: (the tick's update deletes it, particles.c, when one runs
			beside the render) */
			if (!render_particles_copying)
#endif
			particle_delete(rendered_particle->particle_index);
			return FALSE;
		}

		matrix4x3_transform_point(
			node_matrix,
			&particle->position,
			position);
		matrix4x3_transform_normal(
			node_matrix,
			&particle->direction,
			direction);
		HALO2(if (TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit)) { extern void h3_beam_first_person_aim(void const *definition, long object_index, real_point3d const *eye, real_vector3d const *forward, real_vector3d const *up, real_point3d *position, real_vector3d *direction); /* port: a Halo 3 beam's pieces, from the muzzle to what the crosshair is on */ h3_beam_first_person_aim(particle_definition_get(particle->definition_index), PLACE_OBJECT_INDEX, &render.camera.position, &render.camera.forward, &render.camera.up, position, direction); })
	}
	else
	{
		/* (where it is drawn: a tick behind, as the objects, particles.c) */
#ifdef HALO_CONSOLE_TICK_OVERLAP
		/* port: (the copy's place: its index without the salt never matched
		particle_render_position's tick owner, so the place there is the
		particle's own too) */
		if (render_particles_copying)
		{
			*position = particle->position;
			*direction = particle->direction;
			return TRUE;
		}
#endif
		particle_render_position(rendered_particle->particle_index, position);
		*direction = particle->direction;
		/* (a loose particle's object set to NONE again, as the game does) */
		particle->object_index = NONE;
	}

	return TRUE;
}

/* port: the key of the part of a run of particles a particle that sorts
at particle_depth is in: the count of the depths (ascending: z_sort's, the
farthest first) the queue's other groups sort at below its own (a depth it
equals is not) */
static short render_particles_run_key(
	real particle_depth,
	real const *depths,
	long depth_count)
{
	long low = 0;
	long high = depth_count;

	while (low < high)
	{
		long middle = (low + high) / 2;

		if (depths[middle] < particle_depth)
		{
			low = middle + 1;
		}
		else
		{
			high = middle;
		}
	}

	return (short)low;
}

/* port: a run of particles (one definition's in one cluster) is one group
of the transparent queue, sorted at its particles' centroid, so an object
amid the run was drawn over all of it or under all of it: a pickup behind
a waterfall's mist showed through the mist in front of it. The run
is built in parts instead, cut at the depths the queue's other groups sort
at: each particle in the part of its key (render_particles_run_key), the
parts from the farthest, each in the run's order. A part's centroid, the
average of its particles' depths, sorts among the queue's groups where each
of its particles would alone. Returns the parts' count and where each ends
in order; a particle whose key is NONE is in none. With one key among the
particles', or more parts than maximum_part_count, the run is one part in
its order, as the Xbox built it. counts holds one a depth, and one more. */
static short render_particles_cut_run(
	short const *keys,
	short particle_count,
	long depth_count,
	short maximum_part_count,
	short *counts,
	short *order,
	short *part_ends)
{
	short particle_index;
	short part_count = 0;
	short order_count = 0;
	long key;

	for (key = 0; key <= depth_count; key++)
	{
		counts[key] = 0;
	}
	for (particle_index = 0; particle_index < particle_count; particle_index++)
	{
		if (keys[particle_index] == NONE)
		{
			continue;
		}
		if (!counts[keys[particle_index]]++)
		{
			part_count++;
		}
	}

	if (part_count > maximum_part_count)
	{
		for (particle_index = 0; particle_index < particle_count; particle_index++)
		{
			if (keys[particle_index] != NONE)
			{
				order[order_count++] = particle_index;
			}
		}
		part_ends[0] = order_count;
		return order_count ? 1 : 0;
	}

	/* (each key's count become where its part starts) */
	part_count = 0;
	for (key = 0; key <= depth_count; key++)
	{
		short count = counts[key];

		if (count)
		{
			counts[key] = order_count;
			order_count += count;
			part_ends[part_count++] = order_count;
		}
	}
	for (particle_index = 0; particle_index < particle_count; particle_index++)
	{
		if (keys[particle_index] != NONE)
		{
			order[counts[keys[particle_index]]++] = particle_index;
		}
	}

	return part_count;
}

/* port: the most parts a run may be cut into now: as many as the room left
allows (the queue's free groups or the free dynamic vertex buffers, the
fewer, less this run built whole and the later runs built whole, and no
more than the frame's cut_budget), each charged the most groups a part of
it makes (part_group_bound); one, the run whole, when there is none */
static short render_particles_maximum_part_count(
	long free_group_count,
	long free_vertex_buffer_count,
	long part_group_bound,
	long later_group_count,
	long cut_budget)
{
	long room = MIN(free_group_count, free_vertex_buffer_count) - part_group_bound - later_group_count;
	short maximum_part_count = 1;

	room = MIN(room, cut_budget);
	if (room > 0 && part_group_bound > 0)
	{
		maximum_part_count = (short)MIN(room / part_group_bound + 1, SHORT_MAX);
	}

	return maximum_part_count;
}

/* port: the most transparent groups, and dynamic vertex buffers, one part
of a run of particles of this definition makes: one a bitmap its sprites
are on, at most a build_sprites_begin call's (render_sprite.c) */
static long render_particles_part_group_bound(
	struct particle_definition const *definition)
{
	long bound = 1;

	if (definition->bitmap.index != NONE)
	{
		struct bitmap_group const *bitmap_group = bitmap_group_get(definition->bitmap.index);

		bound = PIN((long)bitmap_group->bitmaps.count, 1,
			(long)NUMBEROF(((struct build_sprite_data *)0)->groups));
	}

	return bound;
}

#ifdef HALO_HALO2
/* port: (Halo 3 mode) how much of a particle is left as it is seen edge on (h2_particle_styles.h's h2_particle_style_edge):
sine the sine of the angle between its plane and the way it is looked at */
static real render_particle_edge_share(
	struct particle_definition const *definition,
	real sine)
{
	extern int h2_particle_style_edge(void const *definition, float *from, float *to);
	float from, to;

	if (!h2_particle_style_edge(definition, &from, &to))
		return 1.0f;
	sine = asinf(PIN(sine, 0.0f, 1.0f)) * (180.0f / 3.14159265f);

	return PIN((sine - from) / (to - from), 0.0f, 1.0f);
}

/* (a sprite laid along its direction shows nothing of itself to one looking along it; one laid across it, to one
looking across) */
static real render_particle_edge_fade(
	struct particle_definition const *definition,
	real_point3d const *position,
	real_vector3d const *direction)
{
	real_point3d seen;
	real_point3d ahead, seen_ahead;
	real_vector3d along;
	real cosine;

	if (definition->sprite_orientation != 1 && definition->sprite_orientation != 2)
		return 1.0f;
	ahead.x = position->x + direction->i, ahead.y = position->y + direction->j, ahead.z = position->z + direction->k;
	matrix4x3_transform_point(&render.frustum.world_to_view, position, &seen);
	matrix4x3_transform_point(&render.frustum.world_to_view, &ahead, &seen_ahead);
	along.i = seen_ahead.x - seen.x, along.j = seen_ahead.y - seen.y, along.k = seen_ahead.z - seen.z;
	cosine = sqrtf((along.i * along.i + along.j * along.j + along.k * along.k) * (seen.x * seen.x + seen.y * seen.y + seen.z * seen.z));
	if (!(cosine > 0.0f))
		return 1.0f;
	cosine = fabsf(along.i * seen.x + along.j * seen.y + along.k * seen.z) / cosine;

	return render_particle_edge_share(definition, definition->sprite_orientation == 1 ? sqrtf(PIN(1.0f - cosine * cosine, 0.0f, 1.0f)) : cosine);
}

/* port: (Halo 2 and Halo 3 modes) a particle whose tag holds a particle
model's mesh (h2_particle_styles.h: an energy shell, a blast's ring) drawn as
that mesh about its position, in its bitmap, where its sprite would be: the
model's units times size, the level's axes. Its triangles go out as the
sprites' quadrilaterals do, each a quadrilateral of a doubled corner, so the
particle's shader draws them as it draws a sprite. FALSE if it has no mesh
or it cannot be drawn: its sprite then */
static boolean render_particle_model(
	struct particle_definition *definition,
	struct particle_datum const *particle,
	real_point3d const *position,
	real size,
	real_argb_color const *color,
	real fade,
	boolean first_person)
{
	struct model_vertex { real_point3d point; real_point2d texture_coordinates; pixel32 color; };
	extern void const *h2_particle_style_mesh(void const *definition);
	unsigned short const *header = (unsigned short const *)h2_particle_style_mesh(definition);
	struct bitmap_group *bitmap_group;
	struct bitmap_group_sequence *sequence;
	struct bitmap_group_sprite *sprite;
	struct bitmap_data *bitmap;
	float const *vertices;
	unsigned short const *indices;
	float const *normals = NULL;   /* (each vertex's, when it fades as it is seen edge on) */
	struct model_vertex *out;
	long vertex_buffer_index;
	long triangle_count, triangle;
	pixel32 pixel;
	real alpha;

	if (!header || definition->bitmap.index == NONE || header[0] < 1 || header[1] < 3)
		return FALSE;
	{
		/* (tests: HALO_H2_PARTICLE_MODEL_LOG=1 - each model drawn, a line every 30 frames) */
		static int log = -1;

		if (log < 0)
			log = getenv("HALO_H2_PARTICLE_MODEL_LOG") != NULL;
		if (log && (render.frame_index % 30) == 0)
			platform_log("particle model: %ld triangles at %.2f %.2f %.2f, size %.3f, fade %.2f, colour %.2f %.2f %.2f %.2f, blend %d, age %.2f of %.2f; "
				"object %lx node %d flags %x, its own place %.2f %.2f %.2f",
				(long)(header[5] / 3), position->x, position->y, position->z, size, fade, color ? color->alpha : 1.0f, color ? color->red : 1.0f,
				color ? color->green : 1.0f, color ? color->blue : 1.0f, (int)definition->shader.framebuffer_blend_function, particle->age,
				particle->lifespan, (unsigned long)particle->object_index, (int)particle->node_index, (unsigned)particle->flags,
				particle->position.x, particle->position.y, particle->position.z);
	}
	bitmap_group = bitmap_group_get(definition->bitmap.index);
	if (particle->sequence_index < 0 || particle->sequence_index >= bitmap_group->sequences.count)
		return FALSE;
	sequence = TAG_BLOCK_GET_ELEMENT(&bitmap_group->sequences, particle->sequence_index, struct bitmap_group_sequence);
	if (sequence->first_bitmap_index == NONE || sequence->sprites.count < 1)
		return FALSE;
	sprite = TAG_BLOCK_GET_ELEMENT(&sequence->sprites,
		particle->frame_index >= 0 && particle->frame_index < sequence->sprites.count ? particle->frame_index : 0, struct bitmap_group_sprite);
	if (sprite->bitmap_index == NONE)
		return FALSE;
	bitmap = TAG_BLOCK_GET_ELEMENT(&bitmap_group->bitmaps, sprite->bitmap_index, struct bitmap_data);
	/* (its first model's triangles: at most a vertex buffer's) */
	vertices = (float const *)(header + 4 + 2 * header[0]);
	indices = (unsigned short const *)(vertices + 5 * header[1]);
	if (header[3])
	{
		extern int h2_particle_style_edge(void const *definition, float *from, float *to);
		float from, to;

		if (h2_particle_style_edge(definition, &from, &to))
			normals = (float const *)((char const *)header + ((((char const *)(indices + header[2]) - (char const *)header) + 3) & ~3L));
	}
	indices += header[4];
	triangle_count = header[5] / 3;
	if (triangle_count < 1 || triangle_count * NUMBER_OF_VERTICES_PER_QUADRILATERAL > RASTERIZER_MAXIMUM_DYNAMIC_UNLIT_VERTICES / 2 ||
		!_texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))
	{
		return TRUE;
	}
	vertex_buffer_index = rasterizer_dynamic_vertices_new(6, NUMBER_OF_VERTICES_PER_QUADRILATERAL * triangle_count);
	if (vertex_buffer_index == NONE)
		return TRUE;
	out = (struct model_vertex *)rasterizer_dynamic_vertices_lock(vertex_buffer_index);
	if (!out)
	{
		rasterizer_dynamic_vertices_delete(vertex_buffer_index);
		return TRUE;
	}
	if (!color)
		color = global_real_argb_white;
	pixel = real_argb_color_to_pixel32(color);
	alpha = definition->shader.framebuffer_blend_function && !TEST_FLAG(definition->shader.flags, 1) ?
		fade * 255.0f : (real)(pixel >> 24) * fade;
	pixel = (pixel & 0x00ffffff) | ((unsigned long)(byte)PIN(alpha, 0.0f, 255.0f) << 24);
	{
		/* (the faces turned to the viewer are drawn, as a model's are: a shell of an outer and an inner
		skin shows its outer one from outside and its inner one from within, not both over each other.
		HALO_H2_PARTICLE_MODEL_FACES=0: both, -1: those turned away) */
		static int faces = 2;

		extern int h2_particle_style_both_sides(void const *definition);
		boolean culled;

		if (faces == 2)
			faces = getenv("HALO_H2_PARTICLE_MODEL_FACES") ? atoi(getenv("HALO_H2_PARTICLE_MODEL_FACES")) : 1;
		culled = faces != 0 && !h2_particle_style_both_sides(definition);
		for (triangle = 0; triangle < triangle_count; triangle++)
		{
			struct model_vertex *first = out;
			short corner;

			for (corner = 0; corner < NUMBER_OF_VERTICES_PER_QUADRILATERAL; corner++)
			{
				unsigned short index = indices[3 * triangle + (corner < 3 ? corner : 2)];
				float const *v = vertices + 5 * (index < header[1] ? index : 0);
				real_point3d point;

				point.x = position->x + v[0] * size;
				point.y = position->y + v[1] * size;
				point.z = position->z + v[2] * size;
				matrix4x3_transform_point(&render.frustum.world_to_view, &point, &out->point);
				out->texture_coordinates.x = sprite->bounds.x0 + v[3] * (sprite->bounds.x1 - sprite->bounds.x0);
				out->texture_coordinates.y = sprite->bounds.y0 + v[4] * (sprite->bounds.y1 - sprite->bounds.y0);
				out->color = pixel;
				if (normals)
				{
					float const *n = normals + 3 * (index < header[1] ? index : 0);
					real_point3d ahead;
					real_vector3d turned_normal;
					real length;

					ahead.x = point.x + n[0], ahead.y = point.y + n[1], ahead.z = point.z + n[2];
					matrix4x3_transform_point(&render.frustum.world_to_view, &ahead, &ahead);
					turned_normal.i = ahead.x - out->point.x, turned_normal.j = ahead.y - out->point.y, turned_normal.k = ahead.z - out->point.z;
					length = sqrtf((turned_normal.i * turned_normal.i + turned_normal.j * turned_normal.j + turned_normal.k * turned_normal.k) *
						(out->point.x * out->point.x + out->point.y * out->point.y + out->point.z * out->point.z));
					if (length > 0.0f)
					{
						real share = render_particle_edge_share(definition,
							fabsf(turned_normal.i * out->point.x + turned_normal.j * out->point.y + turned_normal.k * out->point.z) / length);

						out->color = (pixel & 0x00ffffff) | ((unsigned long)(byte)PIN(alpha * share, 0.0f, 255.0f) << 24);
					}
				}
				out++;
			}
			if (culled)
			{
				/* (the viewer is the view's origin: a face is turned to it when its normal points back along the way to it) */
				real_vector3d ab, ac, normal;
				real facing;

				ab.i = first[1].point.x - first[0].point.x, ab.j = first[1].point.y - first[0].point.y, ab.k = first[1].point.z - first[0].point.z;
				ac.i = first[2].point.x - first[0].point.x, ac.j = first[2].point.y - first[0].point.y, ac.k = first[2].point.z - first[0].point.z;
				cross_product3d(&ab, &ac, &normal);
				facing = normal.i * first[0].point.x + normal.j * first[0].point.y + normal.k * first[0].point.z;
				if ((faces > 0) == (facing > 0.0f))
					first[1].point = first[2].point = first[3].point = first[0].point;
			}
		}
	}
	rasterizer_dynamic_vertices_unlock(vertex_buffer_index);
	rasterizer_dynamic_unlit_geometry_draw(
		(struct shader const *)&definition->shader,
		bitmap,
		NULL,
		-NUMBER_OF_VERTICES_PER_QUADRILATERAL,
		vertex_buffer_index,
		2 * triangle_count,
		position,
		/* (render_sprite.c's: the vertices are the view's, and the first-person weapon's) */
		FLAG(5) | (first_person ? FLAG(7) : 0));
	rasterizer_dynamic_vertices_delete(vertex_buffer_index);

	return TRUE;
}
#endif

void render_particles(
	void)
{
	struct rendered_particle_datum rendered_particles[MAXIMUM_RENDERED_PARTICLES];
	short group_particle_counts[MAXIMUM_RENDERED_PARTICLE_GROUPS];
	short rendered_particle_count;
	struct build_sprite_data sprite_data;
	real_point3d position;
	real_vector3d direction;
	/* port: the loose particles in view (on no object, nor the first-person
	weapon's), and one in how many of them tuning.particle_thinning draws */
	long loose_particle_count = 0;
	short thinning = 1;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	struct particle_datum copies[RENDER_PARTICLE_COPIES];
	short copy_of_slot[MAXIMUM_RENDERED_PARTICLES];
	short copy_count = 0;
#endif

	rendered_particle_count = 0;
	profile_enter(render_particles_section);
#ifdef HALO_CONSOLE_TICK_OVERLAP
	render_particles_copying = halo_epoch_render_overlapped();
	render_particles_copies = copies;
	render_particles_copy_of_slot = copy_of_slot;
#endif

	if (render_particles_enabled)
	{
		short local_player_index = render.local_player_index;
		long particle_index;

		if (local_player_index == NONE ||
			!local_player_is_first_person(local_player_index))
		{
			local_player_index = MAXIMUM_LOCAL_PLAYERS;
		}

		for (particle_index = data_next_index(particle_data, NONE);
			particle_index != NONE;
			particle_index = data_next_index(particle_data, particle_index))
		{
			struct particle_datum *particle = particle_get(particle_index);
			boolean owned_by_local_player;

#ifdef HALO_CONSOLE_TICK_OVERLAP
			if (render_particles_copying && !(particle = render_particle_copy(particle_index, particle, &copy_count)))
				continue;
#endif
			owned_by_local_player =
				particle->local_player_index == local_player_index;

			if (render_location_visible(&particle->location) &&
				(!TEST_FLAG(
					particle->flags,
					_particle_datum_dont_draw_first_person_bit) ||
					!owned_by_local_player) &&
				(!TEST_FLAG(
					particle->flags,
					_particle_datum_dont_draw_third_person_bit) ||
					owned_by_local_player))
			{
				struct rendered_particle_datum *rendered_particle =
					&rendered_particles[rendered_particle_count++];

				rendered_particle->particle_index = (short)particle_index;
				rendered_particle->definition_index =
					(short)particle->definition_index;
				rendered_particle->cluster_index =
					particle->location.cluster_index;
				rendered_particle->attached_to_first_person_weapon =
					owned_by_local_player &&
					TEST_FLAG(
						particle->flags,
						_particle_datum_dont_draw_third_person_bit) HALO2(&& __extension__ ({ int h2_particle_style_beam(void const *definition, float *along); /* port: a Halo 3 beam's pieces in the level's depth: a wall ends them */ !h2_particle_style_beam(particle_definition_get(particle->definition_index), NULL); }));
				if (!rendered_particle->attached_to_first_person_weapon &&
					particle->object_index == NONE)
				{
					loose_particle_count++;
				}
			}
		}
		thinning = render_tuning_particle_thinning(loose_particle_count);

		if (rendered_particle_count > 0)
		{
			short group_count = 0;

			rendered_particles_sort(rendered_particles, rendered_particle_count);

			{
				struct rendered_particle_datum *rendered_particle =
					rendered_particles;
				short *current_sprite_group = NULL;
				short previous_definition_index = NONE;
				short previous_cluster_index = NONE;
				boolean previous_attached_to_first_person_weapon = FALSE;

				while (rendered_particle_count-- > 0)
				{
					if (rendered_particle->definition_index ==
							previous_definition_index &&
						rendered_particle->cluster_index ==
							previous_cluster_index &&
						rendered_particle->attached_to_first_person_weapon ==
							previous_attached_to_first_person_weapon)
					{
						(*current_sprite_group)++;
					}
					else
					{
						if (group_count >= MAXIMUM_RENDERED_PARTICLE_GROUPS)
							break;

						current_sprite_group =
							&group_particle_counts[group_count++];
						*current_sprite_group = 1;
						previous_definition_index =
							rendered_particle->definition_index;
						previous_cluster_index =
							rendered_particle->cluster_index;
						previous_attached_to_first_person_weapon =
							rendered_particle->attached_to_first_person_weapon;
					}

					rendered_particle++;
				}
			}

			{
				struct rendered_particle_datum *rendered_particle =
					rendered_particles;
				short group_index;
				/* port: the depths the queue's groups sort at, where a run is cut
				(render_particles_cut_run), and how many more groups the cuts may
				add this frame: a quarter of the room the runs built whole leave
				(the queue's, and the dynamic vertex buffers', one a group), so
				that the effects after these (plasma, contrails, particle
				systems) still have theirs. A part is charged the most groups it
				can make (render_particles_part_group_bound). */
				long depth_count = rasterizer_transparent_geometry_sort_depths(
					render_particles_depths, NUMBEROF(render_particles_depths));
				long whole_group_count = 0;
				long cut_budget;

				for (group_index = 0; group_index < group_count; group_index++)
				{
					whole_group_count += render_particles_part_group_bound(
						particle_definition_get(rendered_particle->definition_index));
					rendered_particle += group_particle_counts[group_index];
				}
				rendered_particle = rendered_particles;
				cut_budget = MAX(0, MIN(rasterizer_transparent_geometry_free_group_count(),
					rasterizer_dynamic_vertex_buffer_free_count()) - whole_group_count) / 4;

				for (group_index = 0; group_index < group_count; group_index++)
				{
					struct particle_definition *definition =
						particle_definition_get(
							rendered_particle->definition_index);
					short particle_count = group_particle_counts[group_index];
					long part_group_bound = render_particles_part_group_bound(definition);
					short part_count;
					short part_index;
					short run_index;
					short order_index = 0;

					/* port: each of the run's particles where it is drawn, first,
					and the part it is in by the depth it would sort at alone (the
					first-person weapon's runs, which sort after the world, one
					part) */
					for (run_index = 0; run_index < particle_count; run_index++)
					{
						render_particles_run_keys[run_index] = NONE;
						if (render_particle_place(
							&rendered_particle[run_index],
							&render_particles_run_positions[run_index],
							&render_particles_run_directions[run_index]))
						{
							render_particles_run_keys[run_index] = render_particles_run_key(
								rasterizer_dynamic_unlit_geometry_z_sort(
									(struct shader const *)&definition->shader,
									&render_particles_run_positions[run_index]),
								render_particles_depths,
								rendered_particle->attached_to_first_person_weapon ? 0 : depth_count);
						}
					}
					/* port: and the run built in parts, cut where the queue's groups
					sort among its particles, in as many as the room now allows */
					whole_group_count -= part_group_bound;
					part_count = render_particles_cut_run(
						render_particles_run_keys,
						particle_count,
						rendered_particle->attached_to_first_person_weapon ? 0 : depth_count,
						render_particles_maximum_part_count(
							rasterizer_transparent_geometry_free_group_count(),
							rasterizer_dynamic_vertex_buffer_free_count(),
							part_group_bound,
							whole_group_count,
							cut_budget),
						render_particles_part_counts,
						render_particles_run_order,
						render_particles_part_ends);
					if (part_count > 1)
					{
						cut_budget -= (part_count - 1) * part_group_bound;
					}

					for (part_index = 0; part_index < part_count; part_index++)
					{
						real total_radius = 0.0f;
						short built_particle_count = 0;
#ifdef HALO_HALO2
						/* port: a Halo 3 flash's light past white, its sprite drawn over itself (h2_particle_styles.h) */
						extern long h2_particle_style_layers(void const *definition);
						extern void h2_particle_style_stretch(void const *definition, float age, float lifespan, float stretch[3]);
						extern float build_sprite_stretch[3];
						short h2_layers = (short)h2_particle_style_layers(definition);
						short h2_layer;
#endif

						build_sprites_begin(
							&sprite_data,
							HALO2_ELSE(__extension__ ({ short h2_particle_sprite_room(struct particle_definition const *, short); /* port: a Halo 2 particle model's triangles (h2_particle_draw.c) */ h2_particle_sprite_room(definition, (short)(h2_layers * (render_particles_part_ends[part_index] - order_index))); }), render_particles_part_ends[part_index] - order_index),
							definition->bitmap.index,
							&definition->shader,
							rendered_particle->attached_to_first_person_weapon
								? FLAG(_build_sprites_first_person_bit)
								: 0);

						for (; order_index < render_particles_part_ends[part_index]; order_index++)
						{
							short particle_run_index = render_particles_run_order[order_index];
							struct particle_datum *particle =
								RENDERED_PARTICLE_GET(&rendered_particle[particle_run_index]);
							real radius =
#ifdef HALO_CONSOLE_TICK_OVERLAP
								render_particles_copying ? render_particle_radius(particle) :
#endif
								particle_get_radius(rendered_particle[particle_run_index].particle_index);

							position = render_particles_run_positions[particle_run_index];
							direction = render_particles_run_directions[particle_run_index];

							{
								real diameter =
									render_frustum_sphere_diameter_in_pixels(
										&render.frustum,
										&position,
										radius);

								if (diameter > definition->lod_cutoff)
								{
									real fade;
									real scale;
									real remaining_life;
									unsigned long flags;
									word particle_flags;

									fade = 1.0f;
									built_particle_count++;
									scale =
										(radius + radius) *
										definition->runtime_oo_width;
									remaining_life =
										particle->lifespan - particle->age;
									total_radius += radius;

									if (diameter < definition->minimum_pixels)
									{
										scale =
											(definition->minimum_pixels / diameter) * scale;
									}

									if (definition->fade_in_time > 0.0f &&
										particle->age < definition->fade_in_time)
									{
										fade = particle->age / definition->fade_in_time;
									}

									if (definition->fade_out_time > 0.0f &&
										remaining_life < definition->fade_out_time)
									{
										fade *=
											remaining_life / definition->fade_out_time;
									}

									flags = 0; HALO2(real_argb_color const *h2_color = &particle->color; real_argb_color h2_styled = particle->color; { extern int h2_particle_life_style(void const *definition, short blend, float age, float lifespan, float *scale, float *fade, float *argb); /* (h2-sfx1 H2EF-2: Halo 2's particles' colour, alpha and size over their life - h2_particle_styles.c) */ if (h2_particle_life_style(definition, definition->shader.framebuffer_blend_function, particle->age, particle->lifespan, &scale, &fade, &h2_styled.alpha)) h2_color = &h2_styled; if (__extension__ ({ int h2_particle_rules(void); int h2_particle_marked(void const *); h2_particle_rules() && h2_particle_marked(definition); })) SET_FLAG(flags, H2_BUILD_SPRITE_TRUE_ASPECT_BIT, TRUE); /* port: sized by its sprite's longer side (h2_particle_draw.c) */ })
									particle_flags = particle->flags;
									SET_FLAG(
										flags,
										_build_sprite_u_mirror_bit,
										TEST_FLAG(
											particle_flags,
											_particle_datum_u_mirror_bit));
									SET_FLAG(
										flags,
										_build_sprite_v_mirror_bit,
										TEST_FLAG(
											particle_flags,
											_particle_datum_v_mirror_bit));

									/* port: a loose particle tuning.particle_thinning
									leaves out still counts as drawn (the game deletes
									one not drawn for a while: particles.c), only its
									sprite is not built, so the game goes on the same */
									if (thinning <= 1 ||
										rendered_particle->attached_to_first_person_weapon ||
										particle->object_index != NONE ||
										render_tuning_particle_kept(
											rendered_particle[particle_run_index].particle_index,
											thinning))
									{
										HALO2({ extern boolean h3_level_direct_loaded(void); extern void h3_particle_motion_set(void const *, float const *, float, float, float); /* port: a Halo 3 particle's motion blur, drawn out by its flight in a frame (h2_particle_styles.c) */ if (h3_level_direct_loaded()) h3_particle_motion_set(definition, &particle->translational_velocity.i, radius, scale, (radius + radius) * definition->runtime_oo_width); })
										HALO2(boolean h2_particle_draw_mesh(struct build_sprite_data *, struct particle_definition const *, long, short, short, real_point3d const *, real_vector3d const *, real, real, real_argb_color const *, real); /* port: a Halo 2 particle's model in place of its sprite (h2_particle_draw.c) */ h2_particle_style_stretch(definition, particle->age, particle->lifespan, build_sprite_stretch); { extern void const *h2_particle_style_mesh(void const *definition); extern float h2_particle_style_nearer(void const *definition, float radius, float distance); if (!h2_particle_style_mesh(definition)) { real_point3d const *eye = &render.camera.position; real nearer; fade *= render_particle_edge_fade(definition, &position, &direction); nearer = rendered_particle->attached_to_first_person_weapon ? 0.0f : h2_particle_style_nearer(definition, radius, sqrtf((position.x - eye->x) * (position.x - eye->x) + (position.y - eye->y) * (position.y - eye->y) + (position.z - eye->z) * (position.z - eye->z))); if (nearer > 0.0f) { position.x += (eye->x - position.x) * nearer, position.y += (eye->y - position.y) * nearer, position.z += (eye->z - position.z) * nearer; scale *= 1.0f - nearer; } } } for (h2_layer = 0; h2_layer < h2_layers; h2_layer++) if (!h2_particle_draw_mesh(&sprite_data, definition, rendered_particle[particle_run_index].particle_index, particle->sequence_index, particle->frame_index, &position, &direction, particle->rotation, scale, h2_color, fade) &&
											!render_particle_model(definition, particle, &position, definition->runtime_oo_width > 0.0f ? 0.5f * scale / definition->runtime_oo_width : radius, h2_color, fade, rendered_particle->attached_to_first_person_weapon)))
										build_sprite(
											&sprite_data,
											definition->sprite_orientation,
											particle->sequence_index,
											particle->frame_index,
											&position,
											&direction,
											particle->rotation HALO2(+ __extension__ ({ real h2_particle_turn(struct particle_definition const *); /* port: an upright Halo 2 sprite's quarter turn (h2_particle_draw.c) */ h2_particle_turn(definition); })),
											scale,
											HALO2_ELSE(h2_color, &particle->color),
											fade,
											flags); HALO2(build_sprite_stretch[0] = build_sprite_stretch[1] = 1.0f, build_sprite_stretch[2] = 0.0f;)
									}
									else
									{
										built_particle_count--;
										total_radius -= radius;
										render_tuning_count(_render_tuning_sprites_count, 1);
									}

#ifdef HALO_CONSOLE_TICK_OVERLAP
									/* port: (drawn: the particle's own, not its copy, unless the tick deleted it) */
									if (render_particles_copying)
									{
										struct particle_datum *live = (struct particle_datum *)datum_try_and_get(particle_data,
											particle->header.identifier << 16 | (word)rendered_particle[particle_run_index].particle_index);

										if (live)
											live->last_rendered_frame_index = render.frame_index;
									}
									else
#endif
									particle->last_rendered_frame_index =
										render.frame_index;
								}
							}
						}

						((struct shader_effect_definition *)sprite_data.shader)->
							secondary_map_radius = built_particle_count ?
							total_radius / built_particle_count : 0.0f; HALO2({ void h2_particle_sort(struct particle_definition const *, struct build_sprite_data *); /* port: a Halo 2 particle's sort bias (h2_particle_draw.c) */ h2_particle_sort(definition, &sprite_data); })
						build_sprites_end(&sprite_data);
					}

					rendered_particle += particle_count;
				}
			}
		}
	}

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* (the copies were this call's) */
	render_particles_copying = FALSE;
#endif
	profile_exit(render_particles_section);
	return;
}

/* ---------- private code */
