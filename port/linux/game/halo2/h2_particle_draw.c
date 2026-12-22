/*
H2_PARTICLE_DRAW.C

Halo 2 mode: what a Halo 2 level's particles do that this engine's do not,
for the engine's one-line hooks (particles.c, effects.c, render_particles.c,
render_sprite.c). Each reads the style h2_effects.c wrote into the particle's
tag (h2_particle_styles.h); a particle without one is the engine's own:
- its own gravity and drag: a burst's smoke stops within a tick or two of
  where it was thrown, a spark falls;
- its attached particle system: a rocket's sparks shed flint, debris smoke;
- its sprite's size: twice the particle's along the longer of the sprite's
  two shares of its sheet, its width then stretched by the sheet's shape;
- its sort bias: an explosion's fire drawn over its own smoke;
- its particle model: debris as solid pieces, a blast's ring and dome.
On a Halo 2 level only: a Halo 3 one's particles are as before.
*/

#include "cseries.h"

#include "bitmaps/bitmap_color_conversion.h"
#include "bitmaps/bitmap_group.h"
#include "effects/particles.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "render/render.h"
#include "render/render_sprite.h"
#include "h2_level_fast.h"
#include "h2_particle_styles.h"

#include <stdlib.h>
#include <string.h>

boolean halo3_mode_active(void);

enum
{
	/* an attached system makes none past this many particles: the rest of the pool is the game's own effects' */
	CHILDREN_POOL_LIMIT = 768,
	CHILDREN_A_TICK = 8,
	CHILD_FRACTIONS = 4096,
	/* a particle model's triangles are quads with two corners in one place: the most in one draw */
	MESH_QUADS_A_DRAW = 4096,
};

/* (render_sprite.c's layout, private to it) */
struct mesh_vertex
{
	real_point3d point;
	real_point2d texture_coordinates;
	pixel32 color;
};

short h2_build_sprite_group(struct build_sprite_data *data, struct bitmap_data *bitmap);   /* (render_sprite.c) */

/* the part of an attached system's next particle each particle has made up: only drawing, in no game state */
static byte child_fractions[CHILD_FRACTIONS];

int h2_particle_rules(void)
{
	return h2_particle_styles_written && h2_rules_level_fast() && !halo3_mode_active();
}

/* ---------- movement */

void h2_particle_move(void const *definition, real_vector3d *velocity, real dt)
{
	if (h2_particle_rules())
		h2_particle_style_motion(definition, &velocity->i, dt);
}

/* a direction within the cone about an axis */
static void direction_in_cone(real_vector3d const *axis, real cone, real_vector3d *result)
{
	real z = real_local_random_range(-1.0f, 1.0f), around = real_local_random_range(0.0f, 2.0f * _pi);
	real r = square_root(1.0f - z * z), angle = real_local_random_range(0.0f, cone), along;
	real_vector3d random;

	set_real_vector3d(&random, r * cosine(around), r * sine(around), z);
	if (cone >= _pi - 0.01f)
	{
		*result = random;
		return;
	}
	along = dot_product3d(&random, axis);
	random.i -= along * axis->i;
	random.j -= along * axis->j;
	random.k -= along * axis->k;
	if (normalize3d(&random) <= 0.0001f)
		random = *axis;
	result->i = axis->i * cosine(angle) + random.i * sine(angle);
	result->j = axis->j * cosine(angle) + random.j * sine(angle);
	result->k = axis->k * cosine(angle) + random.k * sine(angle);
}

/* a particle's attached particle system for dt seconds: its particles made where the particle is, flying within the
system's cone about the particle's way. The particle may have died in its movement */
void h2_particle_shed(long particle_index, real dt)
{
	struct particle_datum *particle;
	struct h2_particle_child child;
	real_point3d position;
	real_vector3d axis;
	real expected;
	long count, slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index);

	if (!h2_particle_children_written || !h2_particle_rules() || slot < 0 || slot >= CHILD_FRACTIONS ||
		particle_data->count > CHILDREN_POOL_LIMIT ||
		!(particle = (struct particle_datum *)datum_try_and_get(particle_data, particle_index)) ||
		!h2_particle_style_child(particle_definition_get(particle->definition_index), &child))
	{
		return;
	}
	expected = child.rate * dt * TICKS_PER_SECOND + child_fractions[slot] / 255.0f;
	count = (long)expected;
	child_fractions[slot] = (byte)((expected - (real)count) * 255.0f);
	if (count <= 0)
		return;
	position = particle->position;
	if (particle->object_index != NONE)
	{
		if (!object_try_and_get(particle->object_index))
			return;
		matrix4x3_transform_point(object_get_node_matrix(particle->object_index, particle->node_index), &particle->position, &position);
	}
	axis = particle->translational_velocity;
	if (normalize3d(&axis) <= 0.0001f)
	{
		axis = particle->direction;
		if (normalize3d(&axis) <= 0.0001f)
			set_real_vector3d(&axis, 0.0f, 0.0f, 1.0f);
	}
	for (count = MIN(count, CHILDREN_A_TICK); count > 0; count--)
	{
		struct new_particle_data data;

		memset(&data, 0, sizeof(data));
		data.definition_index = child.definition_index;
		data.object_index = NONE;
		data.node_index = NONE;
		data.local_player_index = NONE;
		data.position = position;
		direction_in_cone(&axis, child.cone, &data.direction);
		scale_vector3d(&data.direction, real_local_random_range(child.velocity[0], child.velocity[1]), &data.velocity);
		data.rotation = real_local_random_range(0.0f, 2.0f * _pi);
		data.radius = real_local_random_range(child.radius[0], child.radius[1]);
		data.color.alpha = data.color.rgb.red = data.color.rgb.green = data.color.rgb.blue = 1.0f;
		particle_new(&data);
	}
}

/* ---------- drawing */

/* a sprite's corner from its origin, in shares of its sheet, made a share of its size: the longer of the sprite's two shares
is the whole size, and its width is then stretched by the sheet's shape. A stick filling a sheet four times as wide as it
is high is four sizes long, one size high */
void h2_sprite_true_aspect(struct bitmap_group_sprite const *sprite, struct bitmap_data const *bitmap, real *x, real *y)
{
	real longest = MAX(sprite->bounds.x1 - sprite->bounds.x0, sprite->bounds.y1 - sprite->bounds.y0);

	if (longest > 0.0f)
	{
		*x /= longest;
		*y /= longest;
	}
	if (bitmap->height > 0)
		*x *= (real)bitmap->width / (real)bitmap->height;
}

/* a quarter turn for an oriented sprite authored upright: its height along the particle's way, not its width */
real h2_particle_turn(struct particle_definition const *definition)
{
	return definition->sprite_orientation != 0 && h2_particle_rules() && h2_particle_style_vertical(definition) ? 0.5f * _pi : 0.0f;
}

/* the group's centre - what the transparent groups are sorted by - moved along the view by the particles' sort bias:
toward the camera for a negative one */
void h2_particle_sort(struct particle_definition const *definition, struct build_sprite_data *sprites)
{
	real bias = h2_particle_rules() && sprites->sprite_count > 0 ? h2_particle_style_sort_bias(definition) : 0.0f;
	real_vector3d along;

	if (bias == 0.0f)
		return;
	matrix4x3_transform_normal(&render.frustum.world_to_view, &render.camera.forward, &along);
	sprites->centroid.x += along.i * bias * (real)sprites->sprite_count;
	sprites->centroid.y += along.j * bias * (real)sprites->sprite_count;
	sprites->centroid.z += along.k * bias * (real)sprites->sprite_count;
}

/* the sprites to make room for: a particle model's most triangles for each particle */
short h2_particle_sprite_room(struct particle_definition const *definition, short particle_count)
{
	struct h2_particle_mesh const *mesh = h2_particle_rules() ? h2_particle_style_mesh(definition) : NULL;
	unsigned short const *models = (unsigned short const *)(mesh + 1);
	long most = 0, room;
	short model;

	if (!mesh)
		return particle_count;
	for (model = 0; model < (short)mesh->model_count; model++)
		most = MAX(most, models[2 * model + 1] / 3);
	room = particle_count * MAX(most, 1);
	return (short)MIN(room, MESH_QUADS_A_DRAW);
}

/* the view's axes a particle model is drawn by: its z along its way (or, one that has none or faces the view, up), its
x for one parallel to its way; turned about that axis by the particle's rotation */
static void mesh_axes(short orientation, real_vector3d const *way, real rotation, real_vector3d axes[3])
{
	real_vector3d along, side, other, turned[2];
	real s = sine(rotation), c = cosine(rotation);

	if (orientation == _build_sprite_normal || magnitude_squared3d(way) < 1.0e-8f)
	{
		way = global_up3d;
		orientation = _build_sprite_perpendicular;
	}
	matrix4x3_transform_normal(&render.frustum.world_to_view, way, &along);
	normalize3d(&along);
	cross_product3d(&along, fabs(along.k) < 0.9f ? global_up3d : global_forward3d, &side);
	normalize3d(&side);
	cross_product3d(&along, &side, &other);
	turned[0].i = side.i * c + other.i * s, turned[0].j = side.j * c + other.j * s, turned[0].k = side.k * c + other.k * s;
	turned[1].i = other.i * c - side.i * s, turned[1].j = other.j * c - side.j * s, turned[1].k = other.k * c - side.k * s;
	axes[0] = orientation == _build_sprite_parallel ? along : turned[0];
	axes[1] = orientation == _build_sprite_parallel ? turned[0] : turned[1];
	axes[2] = orientation == _build_sprite_parallel ? turned[1] : along;
}

/* the particle drawn as its model in place of its sprite; FALSE if it has none. scale: the sprite's, in the sheet's
widths (render_particles.c), its size over its life in it */
boolean h2_particle_draw_mesh(struct build_sprite_data *data, struct particle_definition const *definition, long particle_index,
	short sequence_index, short sprite_index, real_point3d const *position, real_vector3d const *way, real rotation, real scale,
	real_argb_color const *color, real fade)
{
	struct h2_particle_mesh const *mesh = h2_particle_rules() ? h2_particle_style_mesh(definition) : NULL;
	unsigned short const *models = (unsigned short const *)(mesh + 1), *indices;
	real const *vertices;
	struct bitmap_group *sheets;
	struct bitmap_group_sequence *sequence;
	struct bitmap_group_sprite *sprite;
	struct build_sprite_group *group;
	struct mesh_vertex *out;
	real_vector3d axes[3];
	real_point3d origin;
	real size = definition->runtime_oo_width > 0.0f ? 0.5f * scale / definition->runtime_oo_width : 0.0f, alpha;
	pixel32 pixel;
	short group_index;
	long first, triangles, k;

	if (!mesh)
		return FALSE;
	sheets = bitmap_group_get(data->bitmap_group_index);
	if (mesh->model_count == 0 || sequence_index < 0 || sequence_index >= sheets->sequences.count)
		return TRUE;
	sequence = TAG_BLOCK_GET_ELEMENT(&sheets->sequences, sequence_index, struct bitmap_group_sequence);
	if (sequence->first_bitmap_index == NONE || sprite_index < 0 || sprite_index >= sequence->sprites.count)
		return TRUE;
	sprite = TAG_BLOCK_GET_ELEMENT(&sequence->sprites, sprite_index, struct bitmap_group_sprite);
	if (sprite->bitmap_index == NONE ||
		(group_index = h2_build_sprite_group(data, TAG_BLOCK_GET_ELEMENT(&sheets->bitmaps, sprite->bitmap_index, struct bitmap_data))) == NONE)
	{
		return TRUE;
	}
	group = &data->groups[group_index];
	k = 2 * ((DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index) & 0x7FFF) % mesh->model_count);
	first = models[k], triangles = models[k + 1] / 3;
	if (triangles <= 0 || group->sprite_count + triangles > data->maximum_sprite_count ||
		data->sprite_count + triangles > data->maximum_sprite_count)
	{
		return TRUE;
	}
	vertices = (real const *)(models + 2 * mesh->model_count);
	indices = (unsigned short const *)(vertices + 5 * mesh->vertex_count);
	matrix4x3_transform_point(&render.frustum.world_to_view, position, &origin);
	mesh_axes(definition->sprite_orientation, way, rotation, axes);

	pixel = real_argb_color_to_pixel32(color);
	alpha = definition->shader.framebuffer_blend_function ? fade * 255.0f : (real)(pixel >> 24) * fade;
	pixel = (pixel & 0x00FFFFFF) | ((unsigned long)(byte)PIN(alpha, 0.0f, 255.0f) << 24);
	out = &((struct mesh_vertex *)group->vertices)[NUMBER_OF_VERTICES_PER_QUADRILATERAL * group->sprite_count];
	for (k = 0; k < NUMBER_OF_VERTICES_PER_QUADRILATERAL * triangles; k++, out++)
	{
		unsigned short index = indices[first + 3 * (k / NUMBER_OF_VERTICES_PER_QUADRILATERAL) + MIN(k % NUMBER_OF_VERTICES_PER_QUADRILATERAL, 2)];
		real const *v = &vertices[5 * (index < mesh->vertex_count ? index : 0)];
		real x = v[0] * size, y = v[1] * size, z = v[2] * size;

		out->point.x = origin.x + axes[0].i * x + axes[1].i * y + axes[2].i * z;
		out->point.y = origin.y + axes[0].j * x + axes[1].j * y + axes[2].j * z;
		out->point.z = origin.z + axes[0].k * x + axes[1].k * y + axes[2].k * z;
		out->texture_coordinates.x = sprite->bounds.x0 + (sprite->bounds.x1 - sprite->bounds.x0) * v[3];
		out->texture_coordinates.y = sprite->bounds.y0 + (sprite->bounds.y1 - sprite->bounds.y0) * v[4];
		out->color = pixel;
	}
	data->centroid.x += origin.x * (real)triangles;
	data->centroid.y += origin.y * (real)triangles;
	data->centroid.z += origin.z * (real)triangles;
	group->sprite_count += (short)triangles;
	data->sprite_count += (short)triangles;
	return TRUE;
}
