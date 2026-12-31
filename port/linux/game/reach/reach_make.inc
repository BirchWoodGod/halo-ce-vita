/*
REACH_MAKE.INC

A Reach level made by Halo 3 mode's level make (halo2/h3_level.c, which
includes this as a part of itself with HALO_REACH: built only with
configure.py --reach, read only with HALO_REACH=1).

Reach's tags are not Halo 3's layouts, and the make reads Halo 3's in many
places. So the make is given stand-ins in Halo 3's layout (reach_level_tags):
a scenario, a structure BSP and a lightmap BSP of zeros, held by the cache's
overlays (h3_cache_overlay_block) - every block in them empty but the
clusters, one cluster as big as the level. Everything read through them
reads as nothing there. What the level has is put in by this part, in place
of the make's own read and gather:
- reach_level_read: the shaders (now one plain grey one for every material);
- reach_level_gather: the level's render geometry (reach_geometry.c: every
  structure BSP's clusters and instances, in the world) as the make's
  sections, in the one cluster, each triangle under one of a few plain
  lights by the way it faces (reach_make_light: a stand-in for the level's
  lightmaps, not read yet).
- its collision: none yet but the one node this engine's structure BSP
  must have (reach_level_open_space): the whole level open, the camera
  flies through it.
Not made yet: textures, the sky, collision, spawns, objects.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../reach/reach_geometry.h"

enum
{
	/* (the stand-ins' sizes: past every Halo 3 field the make reads in them) */
	REACH_STAND_IN_SCENARIO = 0x1000,
	REACH_STAND_IN_BSP = 0x800,
	/* (the cache's addresses the stand-ins' overlays are keyed by: never a tag field's) */
	REACH_STAND_IN_KEY = 0xDFFFF000UL,
};

enum { REACH_LIGHT_STEPS = 16 };

/* (the stand-in lights: made once a make, reach_level_gather) */
static struct placed_page reach_lights[REACH_LIGHT_STEPS];
static boolean reach_lights_made[REACH_LIGHT_STEPS];

/* a triangle's step of light: a sun high in the south-east, and a sky's
light from everywhere */
H3_ALIGN static int reach_make_step(float const *a, float const *b, float const *c)
{
	float u[3], v[3], n[3], length, facing;
	int k;

	for (k = 0; k < 3; k++)
		u[k] = b[k] - a[k], v[k] = c[k] - a[k];
	n[0] = u[1] * v[2] - u[2] * v[1];
	n[1] = u[2] * v[0] - u[0] * v[2];
	n[2] = u[0] * v[1] - u[1] * v[0];
	length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (length <= 0.0f)
		return REACH_LIGHT_STEPS / 2;
	facing = (0.40f * n[0] - 0.30f * n[1] + 0.866f * n[2]) / length;
	facing = 0.5f + 0.5f * facing;
	k = (int)(facing * (REACH_LIGHT_STEPS - 1) + 0.5f);
	return k < 0 ? 0 : k >= REACH_LIGHT_STEPS ? REACH_LIGHT_STEPS - 1 : k;
}

H3_ALIGN static struct placed_page const *reach_make_light(struct build *build, int step)
{
	if (!reach_lights_made[step])
	{
		float light[3], level = 0.22f + 0.78f * (float)step / (float)(REACH_LIGHT_STEPS - 1);

		light[0] = level;
		light[1] = level * 0.97f;
		light[2] = level * 0.92f;
		reach_lights[step] = patch_place(build, light);
		reach_lights_made[step] = TRUE;
	}
	return &reach_lights[step];
}

struct reach_make
{
	struct build *build;
	boolean adding;
	float lo[3], hi[3];
	double sum[3];
	long triangles;
};

/* (reach_level_geometry's triangles) counted into the bounds, or made the level's */
H3_ALIGN static void reach_make_triangles(void *context, float const *corners, long count, short material)
{
	struct reach_make *m = context;
	struct section s;
	long i, k, held;
	unsigned char *steps;
	int step;

	(void)material;
	m->triangles += count;
	if (!m->adding)
	{
		for (i = 0; i < 3 * count; i++)
		{
			for (k = 0; k < 3; k++)
			{
				float v = corners[5 * i + k];

				if (v < m->lo[k])
					m->lo[k] = v;
				if (v > m->hi[k])
					m->hi[k] = v;
				m->sum[k] += v;
			}
		}
		return;
	}
	steps = malloc((size_t)count);
	if (!steps)
	{
		build_fail(m->build, "out of memory");
		return;
	}
	for (i = 0; i < count; i++)
		steps[i] = (unsigned char)reach_make_step(corners + 15 * i, corners + 15 * i + 5, corners + 15 * i + 10);
	for (step = 0; step < REACH_LIGHT_STEPS && !m->build->result->why[0]; step++)
	{
	memset(&s, 0, sizeof(s));
	for (i = 0, held = 0; i < count; i++)
		held += steps[i] == step;
	if (!held)
		continue;
	s.vertex_count = 3 * held;
	s.index_count = 3 * held;
	s.part_count = 1;
	s.positions = malloc(sizeof(float) * 3 * (size_t)s.vertex_count);
	s.coordinates = malloc(sizeof(float) * 2 * (size_t)s.vertex_count);
	s.packed = calloc(3 * (size_t)s.vertex_count, sizeof(unsigned long));
	s.indices = malloc(sizeof(unsigned short) * (size_t)s.index_count);
	s.parts = calloc(1, sizeof(*s.parts));
	if (!s.positions || !s.coordinates || !s.packed || !s.indices || !s.parts)
	{
		section_free(&s);
		build_fail(m->build, "out of memory");
		break;
	}
	for (i = 0, held = 0; i < 3 * count; i++)
	{
		if (steps[i / 3] != step)
			continue;
		memcpy(s.positions + 3 * held, corners + 5 * i, 3 * sizeof(float));
		s.coordinates[2 * held] = corners[5 * i + 3];
		s.coordinates[2 * held + 1] = corners[5 * i + 4];
		s.indices[held] = (unsigned short)held;
		held++;
	}
	/* (one material for now: the plain shader, reach_level_read) */
	s.parts[0].material = 0;
	s.parts[0].first = 0;
	s.parts[0].count = s.index_count;
	section_frame(&s);
	geometry_add(m->build, &s, 0, NULL, reach_make_light(m->build, step));
	section_free(&s);
	}
	free(steps);
}

/* the stand-ins (above), and the level's bounds in the stand-in structure
BSP's world bounds and its one cluster's; FALSE and why if they cannot be */
H3_ALIGN static boolean reach_level_tags(struct build *build)
{
	struct h3_cache *cache = build->cache;
	static unsigned char scenario[REACH_STAND_IN_SCENARIO], sbsp[REACH_STAND_IN_BSP], lbsp[REACH_STAND_IN_BSP];
	unsigned char cluster[H3_CLUSTER_SIZE];
	struct reach_make m;
	struct reach_geometry_stats stats;
	char why[H3_CACHE_WHY_SIZE] = "";
	long count;
	int k;

	memset(&m, 0, sizeof(m));
	m.build = build;
	for (k = 0; k < 3; k++)
		m.lo[k] = 1e30f, m.hi[k] = -1e30f;
	if (!reach_level_geometry(cache, reach_make_triangles, &m, &stats, why, sizeof(why)) || !m.triangles)
		return build_fail(build, why[0] ? why : "it has no geometry"), FALSE;
	platform_log("reach: %s: %ld structure BSPs, %ld clusters (%ld triangles), %ld instances (%ld triangles); "
		"bounds %.1f %.1f %.1f .. %.1f %.1f %.1f", h3_cache_name(cache), stats.bsps, stats.clusters, stats.cluster_triangles,
		stats.instances, stats.instance_triangles, m.lo[0], m.lo[1], m.lo[2], m.hi[0], m.hi[1], m.hi[2]);
	memset(scenario, 0, sizeof(scenario));
	memset(sbsp, 0, sizeof(sbsp));
	memset(lbsp, 0, sizeof(lbsp));
	/* (world bounds: x, y, z, each low and high) */
	for (k = 0; k < 3; k++)
	{
		writef(sbsp + H3_SBSP_WORLD_BOUNDS + 8 * k, m.lo[k]);
		writef(sbsp + H3_SBSP_WORLD_BOUNDS + 8 * k + 4, m.hi[k]);
	}
	if (!h3_cache_overlay_block(cache, REACH_STAND_IN_KEY, sizeof(scenario), 1, scenario) ||
		!h3_cache_overlay_block(cache, REACH_STAND_IN_KEY + 4, sizeof(sbsp), 1, sbsp) ||
		!h3_cache_overlay_block(cache, REACH_STAND_IN_KEY + 8, sizeof(lbsp), 1, lbsp) ||
		!h3_cache_block(cache, REACH_STAND_IN_KEY, sizeof(scenario), &count, &build->scenario) ||
		!h3_cache_block(cache, REACH_STAND_IN_KEY + 4, sizeof(sbsp), &count, &build->sbsp) ||
		!h3_cache_block(cache, REACH_STAND_IN_KEY + 8, sizeof(lbsp), &count, &build->lbsp))
	{
		return build_fail(build, "no room for its stand-in tags"), FALSE;
	}
	/* the one cluster: its bounds (as the world's), no portals, no mesh of its own */
	memset(cluster, 0, sizeof(cluster));
	memcpy(cluster, sbsp + H3_SBSP_WORLD_BOUNDS, 24);
	write16(cluster + 0xD8, -1);
	if (!h3_cache_overlay_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, 1, cluster))
		return build_fail(build, "no room for its stand-in tags"), FALSE;
	/* (a start at the triangles' mean, a little above it: the level's far scenery makes its bounds
	many times the playable space - Sword Base's -6794 .. 7956 across, its base near -128 39 26) */
	for (k = 0; k < 3; k++)
		build->start_point[k] = (float)(m.sum[k] / (3.0 * (double)m.triangles));
	build->start_point[2] += 2.0f;
	build->start_known = TRUE;
	return TRUE;
}

/* in place of level_read: the shaders */
H3_ALIGN static boolean reach_level_read(struct build *build)
{
	struct shader *s;
	long plain;

	build->material_count = 1;
	build->material_shader = malloc(sizeof(short));
	if (!build->material_shader || build->shader_count >= MAXIMUM_SHADERS)
		return build_fail(build, "out of memory"), FALSE;
	plain = bitmap_generated(build, "h3\\bitmaps\\plain 9a9a9a", 5);
	if (plain == NONE)
		return build_fail(build, "out of memory"), FALSE;
	build->bitmaps[plain].product_tint[0] = build->bitmaps[plain].product_tint[1] = build->bitmaps[plain].product_tint[2] = 0.78f;
	s = &build->shaders[build->shader_count];
	memset(s, 0, sizeof(*s));
	s->h3_tag = NONE;
	s->change_map = NONE;
	s->bitmap = plain;
	s->detail = s->detail2 = NONE;
	s->ripple = s->reflection = NONE;
	s->base_scale[0] = s->base_scale[1] = 1.0f;
	s->bump = NONE;
	s->bump_scale[0] = s->bump_scale[1] = 1.0f;
	s->detail_aspect = 1.0f;
	s->model_glow = s->model_glow_white = NONE;
	s->terrain_bumps[0] = s->terrain_bumps[1] = s->terrain_bumps[2] = s->terrain_bumps[3] = NONE;
	s->group = 'senv';
	s->rendered = TRUE;
	snprintf(s->path, sizeof(s->path), "%s", "reach\\shaders\\plain");
	build->material_shader[0] = (short)build->shader_count++;
	return TRUE;
}

/* a collision BSP of one node and one empty leaf (ODST's large layout,
h3_collision_large_sizes): every point is in that leaf, open space. The
node's plane is the level's floor, flat, below it */
H3_ALIGN static boolean reach_level_open_space(struct build *build)
{
	struct collision_bsp *bsp = &build->collision;
	unsigned char *node = calloc(1, 12), *plane = calloc(1, 16), *leaf = calloc(1, 8);

	if (!node || !plane || !leaf)
	{
		free(node);
		free(plane);
		free(leaf);
		return build_fail(build, "out of memory"), FALSE;
	}
	memset(bsp, 0, sizeof(*bsp));
	bsp->large = TRUE;
	/* (plane 0; both children leaf 0, a leaf's index flagged by the top bit) */
	write32(node + 4, 0x80000000UL);
	write32(node + 8, 0x80000000UL);
	writef(plane + 8, 1.0f);
	writef(plane + 12, h3_cache_readf(build->cache, build->sbsp + H3_SBSP_WORLD_BOUNDS + 16) - 1.0f);
	bsp->counts[0] = bsp->counts[1] = bsp->counts[2] = 1;
	bsp->arrays[0] = node;
	bsp->arrays[1] = plane;
	bsp->arrays[2] = leaf;
	build->leaf_cluster[0] = 0;
	build->leaf_count = 1;
	return TRUE;
}

/* in place of level_gather: the level's geometry, in the one cluster */
H3_ALIGN static boolean reach_level_gather(struct build *build)
{
	struct reach_make m;
	char why[H3_CACHE_WHY_SIZE] = "";

	build->leaf_count = 0;
	build->leaf_cluster = malloc(sizeof(short));
	if (!build->leaf_cluster || !reach_level_open_space(build))
		return build_fail(build, "out of memory"), FALSE;
	build->lightmap_scale = 1.0f;
	light_gamma = 1.0f;
	light_texel_begin();
	build->vertex_light_scale = 6.0f;
	page_neutral(build);
	memset(reach_lights_made, 0, sizeof(reach_lights_made));
	if (!h3_cache_block(build->cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &build->cluster_count, &build->clusters) ||
		build->cluster_count != 1)
	{
		return build_fail(build, "its stand-in cluster is missing"), FALSE;
	}
	memset(&m, 0, sizeof(m));
	m.build = build;
	m.adding = TRUE;
	if (!reach_level_geometry(build->cache, reach_make_triangles, &m, NULL, why, sizeof(why)))
		return build_fail(build, why), FALSE;
	platform_log("reach: %s: %ld triangles made the level's", h3_cache_name(build->cache), m.triangles);
	return !build->result->why[0];
}
