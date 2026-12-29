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

On a console with a core to spare the walk runs on a thread of its own beside
the frame's objects (see "the walk beside the frame's objects" below).

The tables are a block of their own, made after the culling's and let go with
it; with no room for them, and while the debug view records what was culled,
the walk in structure_culling_traverse runs as everywhere else.
HALO_STRUCTURE_CULLING_CONSOLE=0: that walk always.
*/

#ifdef HALO_CONSOLE_LEVEL_WALKS

#include <stdint.h>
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

/* a bucket as the walk reads it, everything it asks of one side by side: the box as its middle and half its size, the
cone, its pairings, the first bucket after those split from its subcluster and, in the first of them, their box
together */
struct structure_culling_console_bucket
{
	float center[3], extent[3];
	float source_center[3], source_extent[3];
	float cone_center[3], cone_radius, cone_axis[3], cone_cutoff, cone_sine;
	real_rectangle3d const *source_bounds;
	long first_pairing;
	long pairing_count;
	long source_end;
	boolean facing_eligible;
	/* the box is that of the bucket's own triangles, every one of them tested */
	boolean bounds_exact;
};

/* a box this far inside a plane (world units) before it is taken as inside, and this far outside before it is taken
as outside: more than the arithmetic's error, on the side that keeps a surface */
#define STRUCTURE_CULLING_CONSOLE_BOX_MARGIN 0.01f

/* the view's six planes for the boxes' test, a plane a place (two spare, zero): the normals, their sizes, the
distances */
struct structure_culling_console_planes
{
	float i[8], j[8], k[8], d[8], size_i[8], size_j[8], size_k[8];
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
	/* (a walk beside the frame still reads the tables) */
	structure_culling_console_join();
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

/* a place among the fours with no triangle to test: never left out */
static void structure_culling_console_triangle_none(struct structure_culling_console_triangles *four, short lane)
{
	four->normal_i[lane] = four->normal_j[lane] = four->normal_k[lane] = four->normal_d[lane] = 0.0f;
	four->center_x[lane] = four->center_y[lane] = four->center_z[lane] = 0.0f;
	four->radius[lane] = 1.0e30f;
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

	structure_culling_console_triangle_none(four, lane);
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
			/* (the last four's spare places) */
			structure_culling_console_triangle_none(&structure_culling_console.triangles[p >> 2], (short)(p & 3));
		}
	}
	for (b = structure_culling.bucket_count - 1; b >= 0; --b)
	{
		struct structure_culling_bucket const *bucket = &structure_culling.buckets[b];
		struct structure_culling_console_bucket *built = &structure_culling_console.buckets[b];
		boolean joined = bucket->source_bounds && b + 1 < structure_culling.bucket_count &&
			structure_culling.buckets[b + 1].source_bounds == bucket->source_bounds;
		real_rectangle3d together = bucket->bounds;
		short axis;

		if (!(b > 0 && structure_culling.buckets[b - 1].source_bounds && structure_culling.buckets[b - 1].source_bounds == bucket->source_bounds))
		{
			/* (the first of a subcluster's buckets: the bounds of all of them, which follow it) */
			long other;

			for (other = b + 1; other < structure_culling.bucket_count && bucket->source_bounds &&
				structure_culling.buckets[other].source_bounds == bucket->source_bounds; ++other)
			{
				real_rectangle3d const *box = &structure_culling.buckets[other].bounds;
				real_point3d low;
				real_point3d high;

				low.x = box->x0, low.y = box->y0, low.z = box->z0;
				high.x = box->x1, high.y = box->y1, high.z = box->z1;
				structure_culling_bounds_add(&together, &low);
				structure_culling_bounds_add(&together, &high);
			}
		}
		for (axis = 0; axis < 3; ++axis)
		{
			real const *bounds = &bucket->bounds.x0 + axis * 2;
			real const *all = &together.x0 + axis * 2;

			/* (half the size a little over: the middle and the half are rounded) */
			built->center[axis] = 0.5f * (bounds[0] + bounds[1]);
			built->extent[axis] = 0.5f * (bounds[1] - bounds[0]) * 1.0001f + 0.0005f;
			built->source_center[axis] = 0.5f * (all[0] + all[1]);
			built->source_extent[axis] = 0.5f * (all[1] - all[0]) * 1.0001f + 0.0005f;
		}
		built->cone_center[0] = bucket->cone.center.x, built->cone_center[1] = bucket->cone.center.y;
		built->cone_center[2] = bucket->cone.center.z;
		built->cone_radius = bucket->cone.radius;
		built->cone_axis[0] = bucket->cone.axis.i, built->cone_axis[1] = bucket->cone.axis.j, built->cone_axis[2] = bucket->cone.axis.k;
		built->cone_cutoff = bucket->cone.cutoff;
		built->cone_sine = bucket->cone.cutoff > 0.0f && bucket->cone.cutoff < 1.0f ?
			square_root(1.0f - bucket->cone.cutoff * bucket->cone.cutoff) : 0.0f;
		built->source_bounds = bucket->source_bounds;
		built->first_pairing = bucket->first_pairing;
		built->pairing_count = bucket->pairing_count;
		built->source_end = joined ? structure_culling_console.buckets[b + 1].source_end : b + 1;
		built->facing_eligible = bucket->facing_eligible;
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

#ifdef STRUCTURE_CULLING_CONSOLE_NEON
/* a bit for each of four places whose mask is set */
static inline unsigned long structure_culling_console_bits(uint32x4_t mask)
{
	static const uint32_t place[4] = { 1, 2, 4, 8 };
	uint32x4_t bits = vandq_u32(mask, vld1q_u32(place));
	uint32x2_t sum = vadd_u32(vget_low_u32(bits), vget_high_u32(bits));

	return vget_lane_u32(vpadd_u32(sum, sum), 0);
}
#endif

static void structure_culling_console_planes_set(struct structure_culling_console_planes *set, real_plane3d const planes[6])
{
	short plane_index;

	memset(set, 0, sizeof(*set));
	for (plane_index = 0; plane_index < 6; ++plane_index)
	{
		set->i[plane_index] = planes[plane_index].n.i;
		set->j[plane_index] = planes[plane_index].n.j;
		set->k[plane_index] = planes[plane_index].n.k;
		set->d[plane_index] = planes[plane_index].d;
		set->size_i[plane_index] = fabsf(planes[plane_index].n.i);
		set->size_j[plane_index] = fabsf(planes[plane_index].n.j);
		set->size_k[plane_index] = fabsf(planes[plane_index].n.k);
	}
}

/* a box against the six planes, by its middle's distance and its reach along each plane's normal: 0 outside one of
them (by the margin), 2 inside all six (by the margin), else 1; *crossed: the planes it is not surely inside of */
static inline short structure_culling_console_box_test(struct structure_culling_console_planes const *planes,
	float const *center, float const *extent, unsigned long *crossed)
{
	unsigned long outside = 0;
	unsigned long across = 0;
#ifdef STRUCTURE_CULLING_CONSOLE_NEON
	short half;

	for (half = 0; half < 8; half += 4)
	{
		float32x4_t distance = vmulq_n_f32(vld1q_f32(planes->i + half), center[0]);
		float32x4_t reach = vmulq_n_f32(vld1q_f32(planes->size_i + half), extent[0]);

		distance = vmlaq_n_f32(distance, vld1q_f32(planes->j + half), center[1]);
		distance = vmlaq_n_f32(distance, vld1q_f32(planes->k + half), center[2]);
		distance = vsubq_f32(distance, vld1q_f32(planes->d + half));
		reach = vmlaq_n_f32(reach, vld1q_f32(planes->size_j + half), extent[1]);
		reach = vmlaq_n_f32(reach, vld1q_f32(planes->size_k + half), extent[2]);
		outside |= structure_culling_console_bits(
			vcgtq_f32(vsubq_f32(distance, reach), vdupq_n_f32(STRUCTURE_CULLING_CONSOLE_BOX_MARGIN))) << half;
		across |= structure_culling_console_bits(
			vcgtq_f32(vaddq_f32(distance, reach), vdupq_n_f32(-STRUCTURE_CULLING_CONSOLE_BOX_MARGIN))) << half;
	}
#else
	short plane_index;

	for (plane_index = 0; plane_index < 6; ++plane_index)
	{
		float distance = planes->i[plane_index] * center[0] + planes->j[plane_index] * center[1] +
			planes->k[plane_index] * center[2] - planes->d[plane_index];
		float reach = planes->size_i[plane_index] * extent[0] + planes->size_j[plane_index] * extent[1] +
			planes->size_k[plane_index] * extent[2];

		if (distance - reach > STRUCTURE_CULLING_CONSOLE_BOX_MARGIN)
		{
			outside |= 1UL << plane_index;
		}
		if (distance + reach > -STRUCTURE_CULLING_CONSOLE_BOX_MARGIN)
		{
			across |= 1UL << plane_index;
		}
	}
#endif
	if (outside & 0x3F)
	{
		return 0;
	}
	*crossed = across & 0x3F;
	return *crossed ? 1 : 2;
}

/* structure_culling_cone_facing from the bucket's own copy of its cone, the verdicts a hair's width more cautious:
away only when every triangle of the cone surely faces away */
static inline short structure_culling_console_cone_facing(struct structure_culling_console_bucket const *bucket,
	float const *camera)
{
	float view[3], length, sine, cosine, bound, dot, slack;

	view[0] = camera[0] - bucket->cone_center[0];
	view[1] = camera[1] - bucket->cone_center[1];
	view[2] = camera[2] - bucket->cone_center[2];
	length = sqrtf(view[0] * view[0] + view[1] * view[1] + view[2] * view[2]);
	if (bucket->cone_cutoff <= 0.0f || length <= bucket->cone_radius)
	{
		return _structure_culling_facing_mixed;
	}
	sine = bucket->cone_radius / length;
	cosine = sqrtf(1.0f - sine * sine);
	if (bucket->cone_cutoff * cosine - bucket->cone_sine * sine <= 0.0f)
	{
		return _structure_culling_facing_mixed;
	}
	bound = length * (bucket->cone_sine * cosine + bucket->cone_cutoff * sine);
	dot = bucket->cone_axis[0] * view[0] + bucket->cone_axis[1] * view[1] + bucket->cone_axis[2] * view[2];
	slack = 0.0001f * length + 0.0001f;
	if (dot < -bound - slack)
	{
		return _structure_culling_facing_away;
	}
	if (dot > bound + slack)
	{
		return _structure_culling_facing_toward;
	}
	return _structure_culling_facing_mixed;
}

/* what the triangles' test takes from the view, set once a walk: the camera and the six planes, each number in all
four places where the processor has NEON (a number put there for every four cost more than the test) */
struct structure_culling_console_view
{
#ifdef STRUCTURE_CULLING_CONSOLE_NEON
	float32x4_t camera[3], margin;
	float32x4_t plane_i[6], plane_j[6], plane_k[6], plane_d[6];
#else
	float camera[3];
	struct structure_culling_console_planes const *planes;
#endif
};

static void structure_culling_console_view_set(struct structure_culling_console_view *view, float const *camera,
	struct structure_culling_console_planes const *planes)
{
#ifdef STRUCTURE_CULLING_CONSOLE_NEON
	short index;

	for (index = 0; index < 3; ++index)
	{
		view->camera[index] = vdupq_n_f32(camera[index]);
	}
	view->margin = vdupq_n_f32(-STRUCTURE_CULLING_CONSOLE_FACING_MARGIN);
	for (index = 0; index < 6; ++index)
	{
		view->plane_i[index] = vdupq_n_f32(planes->i[index]);
		view->plane_j[index] = vdupq_n_f32(planes->j[index]);
		view->plane_k[index] = vdupq_n_f32(planes->k[index]);
		view->plane_d[index] = vdupq_n_f32(planes->d[index]);
	}
#else
	view->camera[0] = camera[0], view->camera[1] = camera[1], view->camera[2] = camera[2];
	view->planes = planes;
#endif
}

/* the triangles of a four that are left out (out[n] not zero): behind their plane where the facing is tested, their
sphere outside one of the crossed planes where the view's planes are */
static inline void structure_culling_console_four_out(struct structure_culling_console_triangles const *four,
	struct structure_culling_console_view const *view, boolean facing, unsigned long crossed, uint32_t out[4])
{
#ifdef STRUCTURE_CULLING_CONSOLE_NEON
	uint32x4_t left = vdupq_n_u32(0);

	if (facing)
	{
		float32x4_t side = vmulq_f32(vld1q_f32(four->normal_i), view->camera[0]);

		side = vmlaq_f32(side, vld1q_f32(four->normal_j), view->camera[1]);
		side = vmlaq_f32(side, vld1q_f32(four->normal_k), view->camera[2]);
		left = vcltq_f32(vsubq_f32(side, vld1q_f32(four->normal_d)), view->margin);
	}
	if (crossed)
	{
		float32x4_t x = vld1q_f32(four->center_x), y = vld1q_f32(four->center_y), z = vld1q_f32(four->center_z);
		float32x4_t radius = vld1q_f32(four->radius);
		short plane_index;

		for (plane_index = 0; crossed; ++plane_index, crossed >>= 1)
		{
			if (crossed & 1)
			{
				float32x4_t distance = vmulq_f32(x, view->plane_i[plane_index]);

				distance = vmlaq_f32(distance, y, view->plane_j[plane_index]);
				distance = vmlaq_f32(distance, z, view->plane_k[plane_index]);
				left = vorrq_u32(left, vcgtq_f32(vsubq_f32(distance, view->plane_d[plane_index]), radius));
			}
		}
	}
	vst1q_u32(out, left);
#else
	struct structure_culling_console_planes const *planes = view->planes;
	short lane;

	for (lane = 0; lane < 4; ++lane)
	{
		out[lane] = 0;
		if (facing && four->normal_i[lane] * view->camera[0] + four->normal_j[lane] * view->camera[1] +
			four->normal_k[lane] * view->camera[2] - four->normal_d[lane] < -STRUCTURE_CULLING_CONSOLE_FACING_MARGIN)
		{
			out[lane] = 1;
		}
		else if (crossed)
		{
			unsigned long mask;
			short plane_index;

			for (mask = crossed, plane_index = 0; mask; ++plane_index, mask >>= 1)
			{
				if ((mask & 1) && four->center_x[lane] * planes->i[plane_index] + four->center_y[lane] * planes->j[plane_index] +
					four->center_z[lane] * planes->k[plane_index] - planes->d[plane_index] > four->radius[lane])
				{
					out[lane] = 1;
					break;
				}
			}
		}
	}
#endif
}

/* a walk: what it takes from the view and the level, set once by the game's thread, and how far it has got. One
thread at a time walks it, a slice of a few buckets after another */
struct structure_culling_console_job
{
	struct structure_bsp *structure;
	struct structure_culling_console_planes plane_set;
	struct structure_culling_console_view view;
	struct render_frustum frustum;
	boolean whole_frustum;
	boolean bucket_facing_test, triangle_facing_test, triangle_frustum_test;
	/* the triangles two fours on, their pairings and the bucket four on asked for ahead of their tests: a level's
	tables are more than the processor's caches hold (HALO_STRUCTURE_CULLING_PREFETCH=0: not) */
	boolean prefetch;
	float camera[3];
	short order[MAXIMUM_RENDERED_CLUSTERS];
	short cluster_count;
	/* where the next slice starts: the cluster's place in the order, the bucket (NONE: the cluster's first) */
	short cluster;
	long bucket;
	long first_submitted, submitted, tested, buckets;
};

/* the buckets a slice looks at before it ends at the next subcluster's end */
#define STRUCTURE_CULLING_CONSOLE_SLICE_BUCKETS 96

/* one slice of the walk; FALSE when the walk is over */
#if defined(__GNUC__)
__attribute__((hot))
#endif
static boolean structure_culling_console_slice(struct structure_culling_console_job *job)
{
	struct structure_culling_pairing const *pairings = structure_culling.pairings;
	unsigned long surface_count = (unsigned long)job->structure->surfaces.count;
	struct structure_culling_console_planes const *plane_set = &job->plane_set;
	struct structure_culling_console_view const *view = &job->view;
	float const *camera = job->camera;
	long submitted = job->submitted;
	long tested = 0;
	long buckets = 0;
	short c = job->cluster;
	long start = job->bucket;

	for (; c < job->cluster_count && submitted < MAXIMUM_RENDERED_ENVIRONMENT_SURFACES; ++c, start = NONE)
	{
		struct rendered_cluster const *rendered_cluster = rendered_cluster_get(job->order[c]);
		struct structure_culling_cluster const *cluster = &structure_culling.clusters[rendered_cluster->cluster_index];
		struct render_frustum const *frustum = job->whole_frustum ? &job->frustum : &rendered_cluster->frustum;
		unsigned long crossed;
		long end = cluster->first_bucket + cluster->bucket_count;
		/* (the buckets split from one subcluster end at source_end: all of them inside the six planes) */
		long source_end = 0;
		boolean source_inside = FALSE;
		long b;

		if (!cluster->bucket_count)
		{
			continue;
		}
		if (start == NONE)
		{
			/* (the cluster's bounds are its buckets' together) */
			float center[3], extent[3];
			short axis;

			for (axis = 0; axis < 3; ++axis)
			{
				real const *bounds = &cluster->bounds.x0 + axis * 2;

				center[axis] = 0.5f * (bounds[0] + bounds[1]);
				extent[axis] = 0.5f * (bounds[1] - bounds[0]) * 1.0001f + 0.0005f;
			}
			if (!structure_culling_console_box_test(plane_set, center, extent, &crossed))
			{
				continue;
			}
			start = cluster->first_bucket;
		}
		for (b = start; b < end && submitted < MAXIMUM_RENDERED_ENVIRONMENT_SURFACES; ++b)
		{
			struct structure_culling_console_bucket const *bucket = &structure_culling_console.buckets[b];
			short facing = _structure_culling_facing_mixed;
			short box;
			boolean triangle_facing;
			long p;
			long last;

#if defined(__GNUC__)
			if (job->prefetch)
			{
				/* (the bucket four on: its boxes and its cone) */
				__builtin_prefetch((char const *)(bucket + 4));
				__builtin_prefetch((char const *)(bucket + 4) + 32);
				__builtin_prefetch((char const *)(bucket + 4) + 64);
			}
#endif
			if (b >= source_end)
			{
				/* (the first bucket of a subcluster's, or one of no subcluster: where a slice may end) */
				if (buckets >= STRUCTURE_CULLING_CONSOLE_SLICE_BUCKETS)
				{
					job->cluster = c;
					job->bucket = b;
					job->submitted = submitted;
					job->tested += tested;
					job->buckets += buckets;
					return TRUE;
				}
				source_end = bucket->source_end;
				source_inside = FALSE;
				if (bucket->source_bounds && !render_frustum_cube_visible(frustum, bucket->source_bounds, FALSE))
				{
					b = source_end - 1;
					continue;
				}
				if (source_end > b + 1)
				{
					box = structure_culling_console_box_test(plane_set, bucket->source_center, bucket->source_extent, &crossed);
					if (!box)
					{
						b = source_end - 1;
						continue;
					}
					source_inside = box == 2;
				}
			}
			++buckets;
			if (source_inside)
			{
				box = 2;
				crossed = 0;
			}
			else
			{
				box = structure_culling_console_box_test(plane_set, bucket->center, bucket->extent, &crossed);
				if (!box)
				{
					continue;
				}
				if (!bucket->bounds_exact)
				{
					crossed = 0x3F;
				}
			}
			if (bucket->facing_eligible && (job->bucket_facing_test || job->triangle_facing_test))
			{
				facing = structure_culling_console_cone_facing(bucket, camera);
				if (facing == _structure_culling_facing_away && job->bucket_facing_test)
				{
					continue;
				}
			}
			triangle_facing = bucket->facing_eligible && facing == _structure_culling_facing_mixed && job->triangle_facing_test;
			if (box == 2 || !job->triangle_frustum_test)
			{
				crossed = 0;
			}
			last = bucket->first_pairing + bucket->pairing_count;
			if (triangle_facing || crossed)
			{
				tested += bucket->pairing_count;
			}
			if (!triangle_facing && !crossed)
			{
				/* (nothing to test: every pairing of the bucket) */
				for (p = bucket->first_pairing; p < last && submitted < MAXIMUM_RENDERED_ENVIRONMENT_SURFACES; ++p)
				{
					unsigned long surface_index = (unsigned long)pairings[p].surface_index;

#if defined(__GNUC__)
					if (job->prefetch && !(p & 3))
					{
						__builtin_prefetch(&pairings[p + 16]);
					}
#endif
					if (surface_index < surface_count && !BIT_VECTOR_TEST_FLAG(render.environment_surface_flags, surface_index))
					{
						BIT_VECTOR_SET_FLAG(render.environment_surface_flags, surface_index, TRUE);
						++submitted;
					}
				}
				continue;
			}
			for (p = bucket->first_pairing; p < last; )
			{
				/* (the four this pairing is in: its triangles from p to the four's end or the bucket's) */
				long four_end = MIN((p | 3) + 1, last);
				struct structure_culling_console_triangles const *four = &structure_culling_console.triangles[p >> 2];
				uint32_t out[4];

#if defined(__GNUC__)
				if (job->prefetch)
				{
					/* (a level's tables are more than the processor's caches hold: a four is four of its lines) */
					__builtin_prefetch((char const *)(four + 2));
					__builtin_prefetch((char const *)(four + 2) + 32);
					__builtin_prefetch((char const *)(four + 2) + 64);
					__builtin_prefetch((char const *)(four + 2) + 96);
					__builtin_prefetch(&pairings[p + 16]);
				}
#endif
				structure_culling_console_four_out(four, view, triangle_facing, crossed, out);
				for (; p < four_end; ++p)
				{
					unsigned long surface_index = (unsigned long)pairings[p].surface_index;

					if (out[p & 3] || surface_index >= surface_count ||
						BIT_VECTOR_TEST_FLAG(render.environment_surface_flags, surface_index))
					{
						continue;
					}
					if (submitted >= MAXIMUM_RENDERED_ENVIRONMENT_SURFACES)
					{
						p = last;
						break;
					}
					BIT_VECTOR_SET_FLAG(render.environment_surface_flags, surface_index, TRUE);
					++submitted;
				}
			}
		}
	}
	job->cluster = job->cluster_count;
	job->bucket = NONE;
	job->submitted = submitted;
	job->tested += tested;
	job->buckets += buckets;
	return FALSE;
}

/* the walk's end, on the game's thread: what it submitted counted in */
static void structure_culling_console_finish(struct structure_culling_console_job const *job)
{
	structure_culling_submitted += job->submitted - job->first_submitted;
	render.environment_surface_count = (short)job->submitted;
	HALO_PERF_COUNT(_halo_perf_culling_buckets, job->buckets);
	HALO_PERF_COUNT(_halo_perf_culling_triangles, job->tested);
	HALO_PERF_COUNT(_halo_perf_culling_pairings, job->submitted);
	HALO_PERF_COUNT(_halo_perf_structure_surfaces, job->submitted);
}

/* ---------- the walk beside the frame's objects

The surfaces the walk marks are first read when the structure's passes are set up (structure_render_preprocess),
after the sky, the lights' set-up and the objects' draws, which read none of them. On a console with a core to spare
(the Vita: HALO_VITA) the walk is handed to a thread of its own as it would start, and the game's thread goes on to
the objects; at the join (structure_culling_console_join, before the structure's passes and before the next
visibility) the game's thread tells the walk's thread to stop at its slice's end and walks what is left itself, so
it never waits for more than a slice. A walk the thread had not taken up by then is the game's thread's whole. The
surfaces are the same either way: one thread at a time walks, in the same order.
HALO_STRUCTURE_CULLING_BESIDE=0: the walk where it starts, on the game's thread. HALO_STRUCTURE_CULLING_CORE (0-2: the
thread on that core and every walk handed to it; -1 any core; by default the tick's core, and each walk handed over
or not: structure_culling_console_beside_choose) and HALO_STRUCTURE_CULLING_PRIORITY (64-191, a higher number the
lesser; 150 by default): the thread's place. The render worker replays the objects' draws while the walk runs, and
the tick has the third core for the frame's first half: at their priority or under it the walk got 3 of its 18 ms a
frame (Guardian's widest view on the device) and the game's thread walked the rest; over it the walk is done by the
join.
In a timing build the spare timers 0 to 2 are the walk on its thread, the game's thread's wait at the join and its
own share of the walk; HALO_STRUCTURE_CULLING_REPORT=1 writes a line every 600 walks: how many were handed to the
thread, taken up and ended by it */

static struct structure_culling_console_job structure_culling_console_job;

#ifdef HALO_VITA
int vita_host_thread_start_stack(const char *name, void (*function)(void *), void *argument, int core, int priority,
	int stack_size);
void vita_host_thread_watch(const char *role);
int vita_host_wake_create(const char *name);
int vita_host_wake_wait(int id, unsigned long timeout_us);
void vita_host_wake_signal(int id);
unsigned long long vita_host_time_us(void);
#ifdef HALO_CONSOLE_TICK_OVERLAP
#include "tick_overlap.h"
#endif

/* the core the walk's thread is on unless the setting names one: the tick's */
#define STRUCTURE_CULLING_CONSOLE_TICK_CORE 2
/* the walk goes to its thread while the tick's updates and the walk together end this long before the frame does
(microseconds; the last frames' average, and the last frame's own by no more than this the other way), and after a
frame without that room it stays on the game's thread for this many frames */
#define STRUCTURE_CULLING_CONSOLE_ROOM_US 3000
#define STRUCTURE_CULLING_CONSOLE_HOLD_FRAMES 60

enum
{
	/* a walk's states: none, handed over (nobody walks it yet), the thread's, the game's thread's */
	_structure_culling_console_idle,
	_structure_culling_console_posted,
	_structure_culling_console_beside,
	_structure_culling_console_taken
};

static struct
{
	/* 0 not tried, 1 running, -1 none (the setting, or it could not be made) */
	int thread;
	int wake_thread, wake_game;
	volatile int state;
	volatile int stop;
	/* the thread sleeps, and the game's thread sleeps at the join */
	volatile int thread_sleeps, game_sleeps;
	/* walks, those handed over, taken up by the thread, ended by it; joins that waited for a slice */
	unsigned long walks, posted, beside, whole, waited;
	/* the setting's core (-2: the tick's, the walks chosen one by one: structure_culling_console_beside_choose);
	whether the last walk was handed over */
	int core_setting;
	boolean beside_last;
	/* (microseconds) when the last walk was handed over, a frame from one hand-over to the next, the tick's updates
	a frame without the walk's time on their core (the last two averaged over a few frames), the last walk */
	unsigned long long posted_us;
	unsigned long frame_us, tick_us;
	volatile unsigned long walk_us;
	int hold;
	/* a line every 600 walks: how many the thread took up and where (HALO_STRUCTURE_CULLING_REPORT=1) */
	boolean report;
} structure_culling_console_thread;

/* Where the next walk runs when the setting leaves it open: on its thread on the tick's core, or on the game's
thread as without a thread (FALSE). On its thread the walk is over the tick (it would get no time under it: the
tick's update starts with the frame) and delays the update by its own length. That costs nothing while the update
and the walk together still end before the frame does - a game alone, whose updates are short. Where the updates
fill the frame - a game with bots - the frame would wait for the walk as before and for the delayed update too, so
there the walk stays on the game's thread. (On the render worker's core, HALO_STRUCTURE_CULLING_CORE=1, the walk
delays the worker instead and the game's thread waits for the worker at the present: 4-5 ms of the 17 gained in
Guardian's widest view alone, and with 4 bots a game at half the frame rate it has without the thread: measured on
the device, not chosen.) */
static boolean structure_culling_console_beside_choose(void)
{
#ifdef HALO_CONSOLE_TICK_OVERLAP
	unsigned long long now = vita_host_time_us();
	unsigned long walk = __atomic_load_n(&structure_culling_console_thread.walk_us, __ATOMIC_RELAXED);
	unsigned long tick = (unsigned long)halo_tick_overlap_last_us();
	unsigned long frame = structure_culling_console_thread.posted_us ?
		(unsigned long)(now - structure_culling_console_thread.posted_us) : 0;

	structure_culling_console_thread.posted_us = now;
	/* (the last update's time holds the walk's when the walk ran on its core) */
	if (structure_culling_console_thread.beside_last)
	{
		tick = tick > walk ? tick - walk : 0;
	}
	if (!frame || frame > 500000)
	{
		/* (the first frame, a load, a pause: nothing known) */
		structure_culling_console_thread.frame_us = structure_culling_console_thread.tick_us = 0;
		structure_culling_console_thread.hold = STRUCTURE_CULLING_CONSOLE_HOLD_FRAMES;
		return FALSE;
	}
	structure_culling_console_thread.frame_us = structure_culling_console_thread.frame_us ?
		(structure_culling_console_thread.frame_us * 7 + frame) / 8 : frame;
	structure_culling_console_thread.tick_us = structure_culling_console_thread.tick_us ?
		(structure_culling_console_thread.tick_us * 7 + tick) / 8 : tick;
	if (structure_culling_console_thread.tick_us + walk + STRUCTURE_CULLING_CONSOLE_ROOM_US > structure_culling_console_thread.frame_us ||
		tick + walk > frame + STRUCTURE_CULLING_CONSOLE_ROOM_US)
	{
		structure_culling_console_thread.hold = STRUCTURE_CULLING_CONSOLE_HOLD_FRAMES;
	}
	else if (structure_culling_console_thread.hold > 0)
	{
		--structure_culling_console_thread.hold;
	}
	return !structure_culling_console_thread.hold;
#else
	return FALSE;
#endif
}

static void structure_culling_console_report(void);

static void structure_culling_console_thread_main(void *unused)
{
	(void)unused;
	vita_host_thread_watch("culling walk");
	for (;;)
	{
		int expected = _structure_culling_console_posted;

		if (!__atomic_compare_exchange_n(&structure_culling_console_thread.state, &expected, _structure_culling_console_beside,
			FALSE, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		{
			/* (nothing handed over: asleep until the next, a wake nobody waited for is tested again) */
			__atomic_store_n(&structure_culling_console_thread.thread_sleeps, 1, __ATOMIC_SEQ_CST);
			if (__atomic_load_n(&structure_culling_console_thread.state, __ATOMIC_SEQ_CST) != _structure_culling_console_posted)
			{
				vita_host_wake_wait(structure_culling_console_thread.wake_thread, 100000);
			}
			__atomic_store_n(&structure_culling_console_thread.thread_sleeps, 0, __ATOMIC_SEQ_CST);
			continue;
		}
		{
			unsigned long long started = vita_host_time_us();

			HALO_PERF_BEGIN(_halo_perf_probe_0);
			while (!__atomic_load_n(&structure_culling_console_thread.stop, __ATOMIC_SEQ_CST) &&
				structure_culling_console_slice(&structure_culling_console_job))
			{
			}
			HALO_PERF_END(_halo_perf_probe_0);
			/* (a walk stopped at the join is no shorter than this) */
			__atomic_store_n(&structure_culling_console_thread.walk_us, (unsigned long)(vita_host_time_us() - started), __ATOMIC_RELAXED);
		}
		/* (the walk is the game's thread's again: over, or stopped at a slice's end) */
		__atomic_store_n(&structure_culling_console_thread.state, _structure_culling_console_taken, __ATOMIC_SEQ_CST);
		if (__atomic_load_n(&structure_culling_console_thread.game_sleeps, __ATOMIC_SEQ_CST))
		{
			vita_host_wake_signal(structure_culling_console_thread.wake_game);
		}
	}
}

/* the walk handed to its thread; FALSE: there is none */
static boolean structure_culling_console_post(void)
{
	if (!structure_culling_console_thread.thread)
	{
		char const *setting = getenv("HALO_STRUCTURE_CULLING_BESIDE");
		char const *core_setting = getenv("HALO_STRUCTURE_CULLING_CORE");
		char const *priority_setting = getenv("HALO_STRUCTURE_CULLING_PRIORITY");
		char const *report_setting = getenv("HALO_STRUCTURE_CULLING_REPORT");
		int core = core_setting ? atoi(core_setting) : -2;
		int priority = priority_setting ? atoi(priority_setting) : 150;

		structure_culling_console_thread.thread = -1;
		structure_culling_console_thread.report = report_setting && *report_setting == '1';
		if (!(setting && *setting == '0'))
		{
			structure_culling_console_thread.wake_thread = vita_host_wake_create("culling walk");
			structure_culling_console_thread.wake_game = vita_host_wake_create("culling walk: the join");
			if (structure_culling_console_thread.wake_thread >= 0 && structure_culling_console_thread.wake_game >= 0 &&
				vita_host_thread_start_stack("culling walk", structure_culling_console_thread_main, NULL,
					core == -2 ? STRUCTURE_CULLING_CONSOLE_TICK_CORE : core >= 0 && core <= 2 ? core : -1,
					priority >= 64 && priority <= 191 ? priority : 150, 64 * 1024) >= 0)
			{
				structure_culling_console_thread.thread = 1;
				structure_culling_console_thread.core_setting = core;
			}
		}
		error(_error_silent, "structure culling: the walk %s", structure_culling_console_thread.thread > 0 ?
			"beside the objects' draws, on a thread of its own" : "on the game's thread");
	}
	if (structure_culling_console_thread.thread < 0)
	{
		return FALSE;
	}
	++structure_culling_console_thread.walks;
	if (structure_culling_console_thread.core_setting == -2)
	{
		structure_culling_console_thread.beside_last = structure_culling_console_beside_choose();
		if (!structure_culling_console_thread.beside_last)
		{
			return FALSE;
		}
	}
	++structure_culling_console_thread.posted;
	__atomic_store_n(&structure_culling_console_thread.stop, 0, __ATOMIC_SEQ_CST);
	__atomic_store_n(&structure_culling_console_thread.state, _structure_culling_console_posted, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&structure_culling_console_thread.thread_sleeps, __ATOMIC_SEQ_CST))
	{
		vita_host_wake_signal(structure_culling_console_thread.wake_thread);
	}
	return TRUE;
}

void structure_culling_console_join(void)
{
	int expected = _structure_culling_console_posted;

	if (__atomic_load_n(&structure_culling_console_thread.state, __ATOMIC_SEQ_CST) == _structure_culling_console_idle)
	{
		return;
	}
	if (!__atomic_compare_exchange_n(&structure_culling_console_thread.state, &expected, _structure_culling_console_taken,
		FALSE, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		/* (the thread walks, or has ended: told to stop, and waited for to its slice's end) */
		unsigned long spins = 0;
		boolean waited = FALSE;

		++structure_culling_console_thread.beside;
		__atomic_store_n(&structure_culling_console_thread.stop, 1, __ATOMIC_SEQ_CST);
		HALO_PERF_BEGIN(_halo_perf_probe_1);
		while (__atomic_load_n(&structure_culling_console_thread.state, __ATOMIC_SEQ_CST) != _structure_culling_console_taken)
		{
			waited = TRUE;
			if (++spins < 2000)
			{
				continue;
			}
			__atomic_store_n(&structure_culling_console_thread.game_sleeps, 1, __ATOMIC_SEQ_CST);
			if (__atomic_load_n(&structure_culling_console_thread.state, __ATOMIC_SEQ_CST) != _structure_culling_console_taken)
			{
				vita_host_wake_wait(structure_culling_console_thread.wake_game, 2000);
			}
			__atomic_store_n(&structure_culling_console_thread.game_sleeps, 0, __ATOMIC_SEQ_CST);
		}
		HALO_PERF_END(_halo_perf_probe_1);
		structure_culling_console_thread.waited += waited;
		structure_culling_console_thread.whole += structure_culling_console_job.cluster >= structure_culling_console_job.cluster_count;
	}
	HALO_PERF_BEGIN(_halo_perf_probe_2);
	while (structure_culling_console_slice(&structure_culling_console_job))
	{
	}
	HALO_PERF_END(_halo_perf_probe_2);
	__atomic_store_n(&structure_culling_console_thread.state, _structure_culling_console_idle, __ATOMIC_SEQ_CST);
	structure_culling_console_finish(&structure_culling_console_job);
	structure_culling_console_report();
}

/* the game's thread's own walk timed as the thread's is, and the report's line */
#define STRUCTURE_CULLING_CONSOLE_WALK_TIMED(walk) \
	{ \
		unsigned long long started = vita_host_time_us(); \
		walk \
		__atomic_store_n(&structure_culling_console_thread.walk_us, (unsigned long)(vita_host_time_us() - started), __ATOMIC_RELAXED); \
		structure_culling_console_report(); \
	}

static void structure_culling_console_report(void)
{
	if (structure_culling_console_thread.report && structure_culling_console_thread.walks >= 600)
	{
		error(_error_silent, "structure culling: of %lu walks %lu handed to the thread, which took up %lu and ended %lu; %lu joins "
			"waited for a slice (a frame %lu us, the tick's updates %lu, the walk %lu)",
			structure_culling_console_thread.walks, structure_culling_console_thread.posted, structure_culling_console_thread.beside,
			structure_culling_console_thread.whole, structure_culling_console_thread.waited,
			structure_culling_console_thread.frame_us, structure_culling_console_thread.tick_us,
			(unsigned long)structure_culling_console_thread.walk_us);
		structure_culling_console_thread.walks = structure_culling_console_thread.posted = structure_culling_console_thread.beside = 0;
		structure_culling_console_thread.whole = structure_culling_console_thread.waited = 0;
	}
}
#else
#define STRUCTURE_CULLING_CONSOLE_WALK_TIMED(walk) walk

static boolean structure_culling_console_post(void)
{
	return FALSE;
}

void structure_culling_console_join(void)
{
}
#endif

/* the clusters' walk of structure_culling_traverse (planes: its six, the far plane set; order: its clusters' order).
FALSE: not taken, the caller's own walk runs */
boolean structure_culling_console_walk(struct structure_bsp *structure, real_plane3d *planes, short const *order)
{
	struct structure_culling_console_job *job = &structure_culling_console_job;

	/* (a walk nobody joined - a window without the structure's passes -: ended first) */
	structure_culling_console_join();
	if (!structure_culling_console.block || structure_culling_debug_enabled)
	{
		return FALSE;
	}
	job->structure = structure;
	job->camera[0] = render.camera.position.x, job->camera[1] = render.camera.position.y, job->camera[2] = render.camera.position.z;
	/* (the six planes are the same for every cluster: the view's five and the caller's far plane) */
	memcpy(planes, render.frustum.world_planes, _structure_culling_frustum_plane_far * sizeof(*planes));
	structure_culling_console_planes_set(&job->plane_set, planes);
	structure_culling_console_view_set(&job->view, job->camera, &job->plane_set);
	job->whole_frustum = structures_use_pvs_for_vs || render.cluster_index == NONE;
	job->frustum = render.frustum;
	job->bucket_facing_test = TEST_FLAG(structure_culling_tests, _structure_culling_bucket_facing_bit);
	job->triangle_facing_test = TEST_FLAG(structure_culling_tests, _structure_culling_triangle_facing_bit);
	job->triangle_frustum_test = TEST_FLAG(structure_culling_tests, _structure_culling_triangle_frustum_bit);
	{
		static signed char prefetch = -1;

		if (prefetch < 0)
		{
			char const *setting = getenv("HALO_STRUCTURE_CULLING_PREFETCH");

			prefetch = !(setting && *setting == '0');
		}
		job->prefetch = prefetch;
	}
	job->cluster_count = render.rendered_cluster_count;
	memcpy(job->order, order, (size_t)job->cluster_count * sizeof(*order));
	job->cluster = 0;
	job->bucket = NONE;
	job->first_submitted = job->submitted = render.environment_surface_count;
	job->tested = job->buckets = 0;
	if (!structure_culling_console_post())
	{
		STRUCTURE_CULLING_CONSOLE_WALK_TIMED(
			while (structure_culling_console_slice(job))
			{
			})
		structure_culling_console_finish(job);
	}
	return TRUE;
}

#endif
