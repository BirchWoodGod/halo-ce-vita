/*
STRUCTURE_CULLING_CONSOLE.INC

The structure culling's walk on a console whose processor is what holds
its frame (HALO_CONSOLE_LEVEL_WALKS), included at the end of
structure_culling.c. structure_culling_traverse's own walk tests every
triangle of the buckets in view against the view's planes and for its
facing, from its three vertices read out of the level's geometry: 25,000
triangles a frame in a wide view of a Halo 3 level, most of a handheld's
frame. This walk submits every surface that walk submits - and a few more,
never fewer - with less:

- a triangle's facing plane and the sphere about it are worked out once, as
  the tables are made, and lie side by side in fours in the pairings' order.
  A triangle is left out when the camera is behind its plane by more than a
  margin, or its sphere is outside a plane the bucket's box crosses: both
  say no more than the walk's own tests (a triangle that walk leaves out
  may be kept here, when it is nearly edge on or its sphere reaches back
  into view; the graphics chip culls and clips those as it does every
  other). Four triangles are tested at once where the processor has NEON;
- a cluster whose bounds are outside a plane is stepped over: its bounds are
  its buckets' together;
- a subcluster's own test is made once for the buckets split from it, and
  one out of view is stepped over whole; the bounds of those buckets
  together are tested first: outside a plane, they are all stepped over,
  inside all six, none of them is tested alone;
- a bucket's box is tested by two corners a plane (the one furthest inside,
  the one furthest outside) in place of eight, and its triangles' spheres
  against the planes the box crosses alone: a plane the box is wholly
  inside has every triangle of it inside.

The tables are a block of their own, made after the culling's and let go with
it; with no room for them, and while the debug view records what was culled,
the walk in structure_culling_traverse runs as everywhere else.
HALO_STRUCTURE_CULLING_CONSOLE=0: that walk always.
*/

#ifdef HALO_CONSOLE_LEVEL_WALKS

#include "halo_perf_log.h"
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define STRUCTURE_CULLING_CONSOLE_NEON
#endif

/* the camera this far behind a triangle's plane (world units) before the triangle is left out: more than the
arithmetic's error in a level's coordinates */
#define STRUCTURE_CULLING_CONSOLE_FACING_MARGIN 0.005f

/* four triangles (pairings 4n to 4n + 3): each one's facing plane - the unit normal on the side it is seen from and
the plane's distance; all zero for a triangle that is not tested or has no area: never left out - and the sphere
about it (the radius huge for one that is not tested) */
struct structure_culling_console_triangles
{
	float normal_i[4], normal_j[4], normal_k[4], normal_d[4];
	float center_x[4], center_y[4], center_z[4], radius[4];
};

struct structure_culling_console_bucket
{
	/* the first bucket after this one that is split from another subcluster */
	long source_end;
	/* (the first bucket of those split from one subcluster) their bounds together */
	real_rectangle3d source_bounds;
	/* the bounds are those of the bucket's own triangles, every one of them tested */
	boolean bounds_exact;
};

static struct
{
	void *block;
	int block_id;
	struct structure_culling_console_bucket *buckets;
	struct structure_culling_console_triangles *triangles;
} structure_culling_console;

#ifdef HALO_VITA
void *vita_host_block_alloc(const char *name, unsigned long size, int *uid);
void vita_host_block_free(int uid);
#endif

static void *structure_culling_console_block_new(unsigned long size)
{
#ifdef HALO_VITA
	/* (a memory block of its own, outside the C heap: whole 64 KB) */
	return vita_host_block_alloc("culling walk", (size + 0xFFFFUL) & ~0xFFFFUL, &structure_culling_console.block_id);
#else
	return malloc(size);
#endif
}

void structure_culling_console_dispose(void)
{
	if (structure_culling_console.block)
	{
#ifdef HALO_VITA
		vita_host_block_free(structure_culling_console.block_id);
#else
		free(structure_culling_console.block);
#endif
	}
	memset(&structure_culling_console, 0, sizeof(structure_culling_console));
}

/* a pairing's triangle into its place among the fours */
static void structure_culling_console_triangle_build(struct structure_bsp *structure, long p)
{
	struct structure_culling_pairing const *pairing = &structure_culling.pairings[p];
	struct structure_culling_console_triangles *four = &structure_culling_console.triangles[p >> 2];
	short lane = (short)(p & 3);
	real_point3d points[3];
	real_vector3d edge0;
	real_vector3d edge1;
	real_vector3d normal;
	real squared;
	real radius_squared = 0.0f;
	short i;

	four->normal_i[lane] = four->normal_j[lane] = four->normal_k[lane] = four->normal_d[lane] = 0.0f;
	four->center_x[lane] = four->center_y[lane] = four->center_z[lane] = 0.0f;
	four->radius[lane] = 1.0e30f;
	if (!pairing->testable || (unsigned long)pairing->surface_index >= (unsigned long)structure->surfaces.count)
	{
		return;
	}
	{
		struct structure_surface const *surface =
			TAG_BLOCK_GET_ELEMENT(&structure->surfaces, pairing->surface_index, struct structure_surface);
		struct structure_culling_material const *material = &structure_culling.materials[pairing->material_index];

		if (surface->vertex_indices[0] >= material->vertex_count || surface->vertex_indices[1] >= material->vertex_count ||
			surface->vertex_indices[2] >= material->vertex_count)
		{
			return;
		}
	}
	structure_culling_pairing_points(structure, pairing, points);
	for (i = 0; i < 3; ++i)
	{
		if (!(points[i].x == points[i].x && points[i].y == points[i].y && points[i].z == points[i].z))
		{
			return;
		}
	}
	four->center_x[lane] = (points[0].x + points[1].x + points[2].x) / 3.0f;
	four->center_y[lane] = (points[0].y + points[1].y + points[2].y) / 3.0f;
	four->center_z[lane] = (points[0].z + points[1].z + points[2].z) / 3.0f;
	for (i = 0; i < 3; ++i)
	{
		real dx = points[i].x - four->center_x[lane];
		real dy = points[i].y - four->center_y[lane];
		real dz = points[i].z - four->center_z[lane];
		real distance_squared = dx * dx + dy * dy + dz * dz;

		if (distance_squared > radius_squared)
		{
			radius_squared = distance_squared;
		}
	}
	/* (a little over, for the arithmetic) */
	four->radius[lane] = square_root(radius_squared) * 1.0001f + 0.0005f;
	vector_from_points3d(&points[0], &points[1], &edge0);
	vector_from_points3d(&points[0], &points[2], &edge1);
	cross_product3d(&edge0, &edge1, &normal);
	squared = magnitude_squared3d(&normal);
	if (squared > 1.0e-20f && squared <= FLT_MAX)
	{
		real scale = STRUCTURE_CULLING_FRONT_SIGN / square_root(squared);

		four->normal_i[lane] = normal.i * scale;
		four->normal_j[lane] = normal.j * scale;
		four->normal_k[lane] = normal.k * scale;
		four->normal_d[lane] = four->normal_i[lane] * points[0].x + four->normal_j[lane] * points[0].y +
			four->normal_k[lane] * points[0].z;
	}
}

void structure_culling_console_built(struct structure_bsp *structure)
{
	char const *setting = getenv("HALO_STRUCTURE_CULLING_CONSOLE");
	unsigned long fours = ((unsigned long)structure_culling.pairing_count + 3) >> 2;
	unsigned long size = fours * sizeof(*structure_culling_console.triangles) +
		(unsigned long)structure_culling.bucket_count * sizeof(*structure_culling_console.buckets);
	long b;
	long p;

	structure_culling_console_dispose();
	if (!structure_culling.bucket_count || !structure_culling.pairing_count || (setting && *setting == '0'))
	{
		return;
	}
	structure_culling_console.block = structure_culling_console_block_new(size);
	if (!structure_culling_console.block)
	{
		error(_error_silent, "structure culling: no room for the shorter walk's %lu KB: the walk as everywhere else", size >> 10);
		return;
	}
	structure_culling_console.triangles = (struct structure_culling_console_triangles *)structure_culling_console.block;
	structure_culling_console.buckets = (struct structure_culling_console_bucket *)(structure_culling_console.triangles + fours);
	for (p = 0; p < (long)(fours << 2); ++p)
	{
		if (p < structure_culling.pairing_count)
		{
			structure_culling_console_triangle_build(structure, p);
		}
		else
		{
			/* (the last four's spare places: no triangle) */
			struct structure_culling_console_triangles *four = &structure_culling_console.triangles[p >> 2];

			four->normal_i[p & 3] = four->normal_j[p & 3] = four->normal_k[p & 3] = four->normal_d[p & 3] = 0.0f;
			four->center_x[p & 3] = four->center_y[p & 3] = four->center_z[p & 3] = 0.0f;
			four->radius[p & 3] = 1.0e30f;
		}
	}
	for (b = structure_culling.bucket_count - 1; b >= 0; --b)
	{
		struct structure_culling_bucket const *bucket = &structure_culling.buckets[b];
		struct structure_culling_console_bucket *built = &structure_culling_console.buckets[b];
		boolean joined = bucket->source_bounds && b + 1 < structure_culling.bucket_count &&
			structure_culling.buckets[b + 1].source_bounds == bucket->source_bounds;

		built->source_end = joined ? structure_culling_console.buckets[b + 1].source_end : b + 1;
		built->source_bounds = bucket->bounds;
		if (joined)
		{
			real_rectangle3d const *box = &structure_culling_console.buckets[b + 1].source_bounds;
			real_point3d low;
			real_point3d high;

			low.x = box->x0, low.y = box->y0, low.z = box->z0;
			high.x = box->x1, high.y = box->y1, high.z = box->z1;
			structure_culling_bounds_add(&built->source_bounds, &low);
			structure_culling_bounds_add(&built->source_bounds, &high);
		}
		/* (a bucket with a pairing that is not testable has its subcluster's bounds, not its triangles') */
		built->bounds_exact = bucket->pairing_count > 0;
		for (p = bucket->first_pairing; p < bucket->first_pairing + bucket->pairing_count; ++p)
		{
			if (!structure_culling.pairings[p].testable)
			{
				built->bounds_exact = FALSE;
				break;
			}
		}
	}
	error(_error_silent, "structure culling: the shorter walk's tables, %lu KB (%ld triangles, %ld buckets)", size >> 10,
		structure_culling.pairing_count, structure_culling.bucket_count);
}

/* structure_culling_box_test by each plane's two deciding corners: 0 outside, 1 across a plane, 2 inside all six;
*crossed: the planes some corner is outside of */
static short structure_culling_console_box_test(real_plane3d const planes[6], real_rectangle3d const *box, unsigned long *crossed)
{
	short plane_index;
	unsigned long mask = 0;

	for (plane_index = 0; plane_index < 6; ++plane_index)
	{
		real_plane3d const *plane = &planes[plane_index];
		real_point3d inner;
		real_point3d outer;

		if (plane->n.i > 0.0f) { inner.x = box->x0; outer.x = box->x1; } else { inner.x = box->x1; outer.x = box->x0; }
		if (plane->n.j > 0.0f) { inner.y = box->y0; outer.y = box->y1; } else { inner.y = box->y1; outer.y = box->y0; }
		if (plane->n.k > 0.0f) { inner.z = box->z0; outer.z = box->z1; } else { inner.z = box->z1; outer.z = box->z0; }
		if (plane3d_distance_to_point(plane, &inner) > 0.0f)
		{
			return 0;
		}
		if (plane3d_distance_to_point(plane, &outer) > 0.0f)
		{
			mask |= 1UL << plane_index;
		}
	}
	*crossed = mask;
	return mask ? 1 : 2;
}

/* the triangles of a four that are left out (a bit each): behind their plane where the facing is tested, their sphere
outside one of the crossed planes where the view's planes are */
static unsigned long structure_culling_console_four_out(struct structure_culling_console_triangles const *four,
	real_point3d const *camera, boolean facing, real_plane3d const *planes, unsigned long crossed)
{
#ifdef STRUCTURE_CULLING_CONSOLE_NEON
	uint32x4_t out = vdupq_n_u32(0);
	uint32_t lanes[4];

	if (facing)
	{
		float32x4_t side = vmulq_n_f32(vld1q_f32(four->normal_i), camera->x);

		side = vmlaq_n_f32(side, vld1q_f32(four->normal_j), camera->y);
		side = vmlaq_n_f32(side, vld1q_f32(four->normal_k), camera->z);
		side = vsubq_f32(side, vld1q_f32(four->normal_d));
		out = vcltq_f32(side, vdupq_n_f32(-STRUCTURE_CULLING_CONSOLE_FACING_MARGIN));
	}
	if (crossed)
	{
		float32x4_t x = vld1q_f32(four->center_x), y = vld1q_f32(four->center_y), z = vld1q_f32(four->center_z);
		float32x4_t radius = vld1q_f32(four->radius);

		for (; crossed; ++planes, crossed >>= 1)
		{
			if (crossed & 1)
			{
				float32x4_t distance = vmulq_n_f32(x, planes->n.i);

				distance = vmlaq_n_f32(distance, y, planes->n.j);
				distance = vmlaq_n_f32(distance, z, planes->n.k);
				distance = vsubq_f32(distance, vdupq_n_f32(planes->d));
				out = vorrq_u32(out, vcgtq_f32(distance, radius));
			}
		}
	}
	vst1q_u32(lanes, out);
	return (lanes[0] & 1) | (lanes[1] & 2) | (lanes[2] & 4) | (lanes[3] & 8);
#else
	unsigned long out = 0;
	short lane;

	for (lane = 0; lane < 4; ++lane)
	{
		if (facing && four->normal_i[lane] * camera->x + four->normal_j[lane] * camera->y + four->normal_k[lane] * camera->z -
			four->normal_d[lane] < -STRUCTURE_CULLING_CONSOLE_FACING_MARGIN)
		{
			out |= 1UL << lane;
		}
		else if (crossed)
		{
			real_plane3d const *plane = planes;
			unsigned long mask;

			for (mask = crossed; mask; ++plane, mask >>= 1)
			{
				if ((mask & 1) && four->center_x[lane] * plane->n.i + four->center_y[lane] * plane->n.j +
					four->center_z[lane] * plane->n.k - plane->d > four->radius[lane])
				{
					out |= 1UL << lane;
					break;
				}
			}
		}
	}
	return out;
#endif
}

/* the clusters' walk of structure_culling_traverse (planes: its six, the far plane set; order: its clusters' order).
FALSE: not taken, the caller's own walk runs */
boolean structure_culling_console_walk(struct structure_bsp *structure, real_plane3d *planes, short const *order)
{
	boolean bucket_facing_test = TEST_FLAG(structure_culling_tests, _structure_culling_bucket_facing_bit);
	boolean triangle_facing_test = TEST_FLAG(structure_culling_tests, _structure_culling_triangle_facing_bit);
	boolean triangle_frustum_test = TEST_FLAG(structure_culling_tests, _structure_culling_triangle_frustum_bit);
	short c;

	if (!structure_culling_console.block || structure_culling_debug_enabled)
	{
		return FALSE;
	}
	for (c = 0; c < render.rendered_cluster_count; ++c)
	{
		struct rendered_cluster const *rendered_cluster = rendered_cluster_get(order[c]);
		struct structure_culling_cluster const *cluster = &structure_culling.clusters[rendered_cluster->cluster_index];
		struct render_frustum const *frustum =
			structures_use_pvs_for_vs || render.cluster_index == NONE ? &render.frustum : &rendered_cluster->frustum;
		unsigned long crossed;
		long end = cluster->first_bucket + cluster->bucket_count;
		/* (the buckets split from one subcluster, from source_first to source_end: all inside the six planes) */
		long source_end = 0;
		boolean source_inside = FALSE;
		long b;

		if (render.environment_surface_count >= MAXIMUM_RENDERED_ENVIRONMENT_SURFACES)
		{
			break;
		}
		memcpy(planes, render.frustum.world_planes, _structure_culling_frustum_plane_far * sizeof(*planes));
		if (!cluster->bucket_count || !structure_culling_console_box_test(planes, &cluster->bounds, &crossed))
		{
			continue;
		}
		for (b = cluster->first_bucket; b < end; ++b)
		{
			struct structure_culling_bucket const *bucket = &structure_culling.buckets[b];
			struct structure_culling_console_bucket const *console_bucket = &structure_culling_console.buckets[b];
			short facing = _structure_culling_facing_mixed;
			short box;
			boolean triangle_facing;
			long p;
			long last;

			if (render.environment_surface_count >= MAXIMUM_RENDERED_ENVIRONMENT_SURFACES)
			{
				break;
			}
			if (b >= source_end)
			{
				/* (the first bucket of a subcluster's, or one of no subcluster) */
				source_end = console_bucket->source_end;
				source_inside = FALSE;
				if (bucket->source_bounds && !render_frustum_cube_visible(frustum, bucket->source_bounds, FALSE))
				{
					b = source_end - 1;
					continue;
				}
				if (source_end > b + 1)
				{
					box = structure_culling_console_box_test(planes, &console_bucket->source_bounds, &crossed);
					if (!box)
					{
						b = source_end - 1;
						continue;
					}
					source_inside = box == 2;
				}
			}
			HALO_PERF_COUNT(_halo_perf_culling_buckets, 1);
			if (source_inside)
			{
				box = 2;
				crossed = 0;
			}
			else
			{
				box = structure_culling_console_box_test(planes, &bucket->bounds, &crossed);
				if (!box)
				{
					continue;
				}
				if (!console_bucket->bounds_exact)
				{
					crossed = 0x3F;
				}
			}
			if (bucket->facing_eligible && (bucket_facing_test || triangle_facing_test))
			{
				facing = structure_culling_cone_facing(&bucket->cone, &render.camera.position);
				if (facing == _structure_culling_facing_away && bucket_facing_test)
				{
					continue;
				}
			}
			triangle_facing = bucket->facing_eligible && facing == _structure_culling_facing_mixed && triangle_facing_test;
			if (box == 2 || !triangle_frustum_test)
			{
				crossed = 0;
			}
			last = bucket->first_pairing + bucket->pairing_count;
			for (p = bucket->first_pairing; p < last; )
			{
				/* (the four this pairing is in: its triangles from p to the four's end or the bucket's) */
				long four_end = MIN((p | 3) + 1, last);
				unsigned long out = triangle_facing || crossed ?
					structure_culling_console_four_out(&structure_culling_console.triangles[p >> 2], &render.camera.position,
						triangle_facing, planes, crossed) : 0;

				HALO_PERF_COUNT(_halo_perf_culling_triangles, triangle_facing || crossed ? four_end - p : 0);
				for (; p < four_end; ++p)
				{
					long surface_index = structure_culling.pairings[p].surface_index;

					if ((out & (1UL << (p & 3))) || (unsigned long)surface_index >= (unsigned long)structure->surfaces.count ||
						BIT_VECTOR_TEST_FLAG(render.environment_surface_flags, surface_index))
					{
						continue;
					}
					if (render.environment_surface_count >= MAXIMUM_RENDERED_ENVIRONMENT_SURFACES)
					{
						p = last;
						break;
					}
					HALO_PERF_COUNT(_halo_perf_culling_pairings, 1);
					BIT_VECTOR_SET_FLAG(render.environment_surface_flags, surface_index, TRUE);
					++render.environment_surface_count;
					++structure_culling_submitted;
				}
			}
		}
	}
	HALO_PERF_COUNT(_halo_perf_structure_surfaces, render.environment_surface_count);
	return TRUE;
}

#endif
