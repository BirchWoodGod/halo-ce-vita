/*
REACH_GEOMETRY.C

Reach's maps (reach_geometry.h): a level's render geometry through Halo 3's
cache reader (h3_cache.c), as triangles in the world.

What Reach's maps hold, measured on the player's own MCC files
(20_sword_slayer and others, read in place); the field names from Assembly's
published ReachMCC plugins (XboxChaos: format facts only, no code):

- the lightmap BSP (Lbsp, one of a structure BSP's name) holds the render
  geometry, as Halo 3's does: meshes at 0x7C (0x5C each: parts at 0 - 0x18
  each: material, index start at 4 and count at 8 -, vertex buffers at
  0x18, index buffer at 0x28), their compression at 0x88 (0x34 each: flags,
  then the bounds of x, y and z) and the geometry's resource at 0x10C. The
  resource's root is Halo 3's: vertex buffers at 0x18, index buffers at
  0x24, each a definition (count, declaration and stride, size, data at
  0x14);
- a vertex is 36 bytes whatever its declaration, three reals first: a
  cluster's (declaration 1) the world's own, an instance's (2) fractions of
  its compression's bounds when the flags' first bit is set. The texture
  coordinates at 0x10: a cluster's two halves (16-bit floats), an
  instance's two 16-bit fractions of its compression's texture bounds (u
  and v, low and high, at 0x1C);
- index buffers are 16-bit, lists (3) or strips (5);
- the structure BSP's clusters are at 0x138 (0x8C each: the mesh at 0x40);
- its instances are not in the tag: they are in its resource at 0x520,
  the block at the root's 0x48, 0x9C each: scale, forward, left, up,
  position (thirteen reals), the mesh at 0x34, the compression at 0x38.

Nothing here is read unless the cache is Reach's (h3_cache_is_reach).
Read only; every count and offset checked: the file is anyone's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "reach_geometry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (what is allocated here is the C library's, as h3_cache.c's kept pages
are: no 32-bit field points to it, and the engine's checked heap is not
its place) */
#undef malloc
#undef free
#undef realloc
#undef calloc

/* ---------- constants */

enum
{
	LBSP_MESHES = 0x7C,
	LBSP_COMPRESSION = 0x88,
	LBSP_RESOURCE = 0x10C,
	MESH_SIZE = 0x5C,
	PART_SIZE = 0x18,
	COMPRESSION_SIZE = 0x34,
	VERTEX_SIZE = 36,
	SBSP_CLUSTERS = 0x138,
	CLUSTER_SIZE = 0x8C,
	CLUSTER_MESH = 0x40,
	SBSP_INSTANCES_RESOURCE = 0x520,
	INSTANCES_ROOT_BLOCK = 0x48,
	INSTANCE_SIZE = 0x9C,
	MAXIMUM_BUFFER_BYTES = 64 * 1024 * 1024,
	TRIANGLES_PER_CALL = 4096,
	CORNER_REALS = 5,
};

/* ---------- structures */

struct reach_mesh
{
	boolean tried;
	long vertex_count;
	short declaration;
	float *positions;        /* three a vertex, as stored */
	float *coordinates;      /* two a vertex: a cluster's as they are, an instance's fractions */
	long index_count;
	long index_type;
	unsigned short *indices;
	long part_count;
	unsigned long parts;
};

struct reach_geometry
{
	struct h3_cache *cache;
	struct h3_resource resource;
	long mesh_count, compression_count;
	unsigned long meshes, compression;
	unsigned long vertex_buffers, index_buffers;
	long vertex_buffer_count, index_buffer_count;
	struct reach_mesh *loaded;
	float *out;
};

/* ---------- private code */


static float real_of(unsigned char const *b)
{
	float f;
	unsigned long v = b[0] | (b[1] << 8) | (b[2] << 16) | ((unsigned long)b[3] << 24);
	unsigned int w = (unsigned int)v;

	memcpy(&f, &w, 4);
	return f;
}

/* a 16-bit float (IEEE half) */
static float half_of(unsigned char const *b)
{
	unsigned int h = (unsigned int)(b[0] | (b[1] << 8)), sign = (h >> 15) & 1, exponent = (h >> 10) & 0x1F, mantissa = h & 0x3FF;
	float value;

	if (!exponent)
		value = (float)mantissa / 1024.0f / 16384.0f;
	else if (exponent == 31)
		value = 0.0f;
	else
	{
		value = 1.0f + (float)mantissa / 1024.0f;
		while (exponent > 15)
			value *= 2.0f, exponent--;
		while (exponent < 15)
			value *= 0.5f, exponent++;
	}
	return sign ? -value : value;
}

static void why_set(char *why, long why_size, char const *text)
{
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "%s", text);
}

/* a buffer table's entry: its definition in the control */
static boolean buffer_definition(struct h3_resource const *r, unsigned long table, long index, unsigned long size,
	unsigned long *definition)
{
	unsigned long kind;

	return h3_resource_pointer(r, table + 12 * (unsigned long)index, &kind, definition) && kind == 2 &&
		*definition + size <= r->control_size;
}

static void mesh_load(struct reach_geometry *g, long index)
{
	struct reach_mesh *mesh = &g->loaded[index];
	unsigned char e[MESH_SIZE];
	unsigned long definition, kind, data, size;
	long vertex_buffer, index_buffer, count, stride, i;
	unsigned char *raw = NULL;

	mesh->tried = TRUE;
	if (!h3_cache_read(g->cache, g->meshes + MESH_SIZE * (unsigned long)index, MESH_SIZE, e))
		return;
	vertex_buffer = e[0x18] | (e[0x19] << 8);
	index_buffer = e[0x28] | (e[0x29] << 8);
	if (vertex_buffer >= g->vertex_buffer_count || index_buffer >= g->index_buffer_count ||
		!h3_cache_block(g->cache, g->meshes + MESH_SIZE * (unsigned long)index, PART_SIZE, &mesh->part_count, &mesh->parts))
	{
		return;
	}
	/* the vertices: their positions alone kept */
	if (!buffer_definition(&g->resource, g->vertex_buffers, vertex_buffer, 0x18, &definition) ||
		!h3_resource_pointer(&g->resource, definition + 0x14, &kind, &data) || kind != 4)
	{
		return;
	}
	count = (long)h3_resource_read32(&g->resource, definition);
	mesh->declaration = (short)(h3_resource_read32(&g->resource, definition + 4) & 0xFFFF);
	stride = (long)(h3_resource_read32(&g->resource, definition + 4) >> 16);
	size = h3_resource_read32(&g->resource, definition + 8);
	if (count <= 0 || stride < 12 || stride > 256 || size > MAXIMUM_BUFFER_BYTES || (unsigned long)count * (unsigned long)stride > size ||
		(mesh->declaration != 1 && mesh->declaration != 2))
	{
		return;
	}
	raw = malloc(size);
	mesh->positions = malloc(12 * (size_t)count);
	mesh->coordinates = malloc(8 * (size_t)count);
	if (!raw || !mesh->positions || !mesh->coordinates || stride < 0x14 ||
		!h3_resource_data_read(g->cache, &g->resource, data, size, raw))
	{
		goto failed;
	}
	for (i = 0; i < count; i++)
	{
		unsigned char const *v = raw + stride * i;

		mesh->positions[3 * i] = real_of(v);
		mesh->positions[3 * i + 1] = real_of(v + 4);
		mesh->positions[3 * i + 2] = real_of(v + 8);
		if (mesh->declaration == 1)
		{
			mesh->coordinates[2 * i] = half_of(v + 0x10);
			mesh->coordinates[2 * i + 1] = half_of(v + 0x12);
		}
		else
		{
			mesh->coordinates[2 * i] = (float)(v[0x10] | (v[0x11] << 8)) / 65535.0f;
			mesh->coordinates[2 * i + 1] = (float)(v[0x12] | (v[0x13] << 8)) / 65535.0f;
		}
	}
	if (raw)
		free(raw);
	raw = NULL;
	/* the indices */
	if (!buffer_definition(&g->resource, g->index_buffers, index_buffer, 0x18, &definition) ||
		!h3_resource_pointer(&g->resource, definition + 0x14, &kind, &data) || kind != 4)
	{
		goto failed;
	}
	mesh->index_type = (long)h3_resource_read32(&g->resource, definition);
	size = h3_resource_read32(&g->resource, definition + 8);
	if ((mesh->index_type != 3 && mesh->index_type != 5) || size < 6 || size > MAXIMUM_BUFFER_BYTES)
		goto failed;
	raw = malloc(size);
	mesh->indices = malloc(size);
	if (!raw || !mesh->indices || !h3_resource_data_read(g->cache, &g->resource, data, size, raw))
		goto failed;
	mesh->index_count = (long)(size / 2);
	for (i = 0; i < mesh->index_count; i++)
		mesh->indices[i] = (unsigned short)(raw[2 * i] | (raw[2 * i + 1] << 8));
	if (raw)
		free(raw);
	mesh->vertex_count = count;
	return;

failed:
	if (raw)
		free(raw);
	if (mesh->positions)
		free(mesh->positions);
	if (mesh->coordinates)
		free(mesh->coordinates);
	if (mesh->indices)
		free(mesh->indices);
	mesh->positions = NULL;
	mesh->coordinates = NULL;
	mesh->indices = NULL;
	mesh->vertex_count = 0;
}

/* a mesh's triangles given: each point scaled into bounds (NULL: as it
is; x, y, z, then u, v, each low and high), then through transform (NULL:
none; scale, forward, left, up, position). Its triangles' count, -1 if the
mesh has none to draw */
static long mesh_emit(struct reach_geometry *g, long index, float const *bounds, float const *transform,
	reach_triangles_proc *proc, void *context)
{
	struct reach_mesh *mesh;
	long part, total = 0;

	if (index < 0 || index >= g->mesh_count)
		return -1;
	mesh = &g->loaded[index];
	if (!mesh->tried)
		mesh_load(g, index);
	if (!mesh->vertex_count)
		return -1;
	for (part = 0; part < mesh->part_count; part++)
	{
		unsigned char p[PART_SIZE];
		unsigned long start, count, k, step;
		short material;
		long held = 0;

		if (!h3_cache_read(g->cache, mesh->parts + PART_SIZE * (unsigned long)part, PART_SIZE, p))
			continue;
		material = (short)(p[0] | (p[1] << 8));
		start = p[4] | (p[5] << 8) | (p[6] << 16) | ((unsigned long)p[7] << 24);
		count = p[8] | (p[9] << 8) | (p[10] << 16) | ((unsigned long)p[11] << 24);
		if (start > (unsigned long)mesh->index_count || count > (unsigned long)mesh->index_count - start || count < 3)
			continue;
		step = mesh->index_type == 5 ? 1 : 3;
		for (k = 0; k + 3 <= count; k += step)
		{
			unsigned short const *t = mesh->indices + start + k;
			unsigned short a = t[0], b = t[1], c = t[2];
			unsigned short corner[3];
			int n;

			if (mesh->index_type == 5)
			{
				if (a == b || b == c || a == c)
					continue;
				if (k & 1)
				{
					unsigned short swap = a;

					a = b;
					b = swap;
				}
			}
			if (a >= mesh->vertex_count || b >= mesh->vertex_count || c >= mesh->vertex_count)
				continue;
			corner[0] = a;
			corner[1] = b;
			corner[2] = c;
			for (n = 0; n < 3; n++)
			{
				float const *s = mesh->positions + 3 * corner[n];
				float const *st = mesh->coordinates + 2 * corner[n];
				float x = s[0], y = s[1], z = s[2], u = st[0], v = st[1];
				float *o = g->out + CORNER_REALS * (3 * held + n);

				if (bounds)
				{
					x = bounds[0] + x * (bounds[1] - bounds[0]);
					y = bounds[2] + y * (bounds[3] - bounds[2]);
					z = bounds[4] + z * (bounds[5] - bounds[4]);
					u = bounds[6] + u * (bounds[7] - bounds[6]);
					v = bounds[8] + v * (bounds[9] - bounds[8]);
				}
				o[3] = u;
				o[4] = v;
				if (transform)
				{
					float scale = transform[0];

					o[0] = scale * (x * transform[1] + y * transform[4] + z * transform[7]) + transform[10];
					o[1] = scale * (x * transform[2] + y * transform[5] + z * transform[8]) + transform[11];
					o[2] = scale * (x * transform[3] + y * transform[6] + z * transform[9]) + transform[12];
				}
				else
				{
					o[0] = x;
					o[1] = y;
					o[2] = z;
				}
			}
			if (++held == TRIANGLES_PER_CALL)
			{
				if (proc)
					proc(context, g->out, held, material);
				total += held;
				held = 0;
			}
		}
		if (held && proc)
			proc(context, g->out, held, material);
		total += held;
	}
	return total;
}

static void geometry_end(struct reach_geometry *g)
{
	long i;

	for (i = 0; g->loaded && i < g->mesh_count; i++)
	{
		if (g->loaded[i].positions)
			free(g->loaded[i].positions);
		if (g->loaded[i].indices)
			free(g->loaded[i].indices);
		if (g->loaded[i].coordinates)
			free(g->loaded[i].coordinates);
	}
	if (g->loaded)
		free(g->loaded);
	if (g->out)
		free(g->out);
	if (g->resource.control)
		h3_resource_free(&g->resource);
	memset(g, 0, sizeof(*g));
}

/* a lightmap BSP's geometry begun: its tables and its resource's */
static boolean geometry_begin(struct reach_geometry *g, struct h3_cache *cache, unsigned long lbsp)
{
	unsigned long datum, kind;
	struct h3_resource *r = &g->resource;

	memset(g, 0, sizeof(*g));
	g->cache = cache;
	datum = h3_cache_read32(cache, lbsp + LBSP_RESOURCE);
	if (!h3_cache_block(cache, lbsp + LBSP_MESHES, MESH_SIZE, &g->mesh_count, &g->meshes) ||
		!h3_cache_block(cache, lbsp + LBSP_COMPRESSION, COMPRESSION_SIZE, &g->compression_count, &g->compression) ||
		g->mesh_count <= 0 || g->mesh_count > 0x10000 || datum == 0xFFFFFFFFUL ||
		!h3_cache_resource_get(cache, (long)(datum & 0xFFFF), r) || r->page[0] == NONE ||
		r->root + 0x30 > r->control_size)
	{
		return FALSE;
	}
	g->vertex_buffer_count = (long)h3_resource_read32(r, r->root + 0x18);
	g->index_buffer_count = (long)h3_resource_read32(r, r->root + 0x24);
	if (g->vertex_buffer_count <= 0 || g->vertex_buffer_count > 0x10000 || g->index_buffer_count <= 0 || g->index_buffer_count > 0x10000 ||
		!h3_resource_pointer(r, r->root + 0x1C, &kind, &g->vertex_buffers) || kind != 2 ||
		g->vertex_buffers + 12 * (unsigned long)g->vertex_buffer_count > r->control_size ||
		!h3_resource_pointer(r, r->root + 0x28, &kind, &g->index_buffers) || kind != 2 ||
		g->index_buffers + 12 * (unsigned long)g->index_buffer_count > r->control_size)
	{
		return FALSE;
	}
	g->loaded = calloc((size_t)g->mesh_count, sizeof(*g->loaded));
	g->out = malloc(sizeof(float) * 3 * CORNER_REALS * TRIANGLES_PER_CALL);

	return g->loaded && g->out;
}

/* ---------- public code */

boolean reach_level_geometry(struct h3_cache *cache, reach_triangles_proc *proc, void *context,
	struct reach_geometry_stats *stats, char *why, long why_size)
{
	struct reach_geometry_stats none;
	long tag_count, tag;

	if (!stats)
		stats = &none;
	memset(stats, 0, sizeof(*stats));
	if (!h3_cache_is_reach(cache))
	{
		why_set(why, why_size, "it is not a Reach map");
		return FALSE;
	}
	tag_count = h3_cache_tag_count(cache);
	for (tag = 0; tag < tag_count; tag++)
	{
		struct h3_cache_tag sbsp, lbsp;
		struct reach_geometry g;
		struct h3_resource placed;
		long lightmap, count, i;
		unsigned long elements, datum, kind, at;

		if (!h3_cache_tag_get(cache, tag, &sbsp) || sbsp.group_tag != 'sbsp')
			continue;
		/* (the lightmap BSP of the structure BSP's own name; a BSP with none - a "hidden" one - has nothing to draw) */
		lightmap = h3_cache_find_tag(cache, 'Lbsp', h3_cache_tag_name(cache, tag));
		if (lightmap == NONE || !h3_cache_tag_get(cache, lightmap, &lbsp))
			continue;
		if (!geometry_begin(&g, cache, lbsp.address))
		{
			geometry_end(&g);
			why_set(why, why_size, "a level's geometry tables cannot be read");
			return FALSE;
		}
		stats->bsps++;
		stats->meshes += g.mesh_count;
		/* the clusters: the world's own vertices */
		if (h3_cache_block(cache, sbsp.address + SBSP_CLUSTERS, CLUSTER_SIZE, &count, &elements))
		{
			for (i = 0; i < count; i++)
			{
				long mesh = (unsigned short)h3_cache_read16(cache, elements + CLUSTER_SIZE * (unsigned long)i + CLUSTER_MESH);
				long made = mesh == 0xFFFF ? -1 : mesh_emit(&g, mesh, NULL, NULL, proc, context);

				stats->clusters++;
				if (made > 0)
					stats->cluster_triangles += made;
			}
		}
		/* the instances, in the structure BSP's own resource */
		memset(&placed, 0, sizeof(placed));
		datum = h3_cache_read32(cache, sbsp.address + SBSP_INSTANCES_RESOURCE);
		if (datum != 0xFFFFFFFFUL && h3_cache_resource_get(cache, (long)(datum & 0xFFFF), &placed) &&
			placed.root + INSTANCES_ROOT_BLOCK + 8 <= placed.control_size)
		{
			count = (long)h3_resource_read32(&placed, placed.root + INSTANCES_ROOT_BLOCK);
			if (count > 0 && count <= 0x100000 && h3_resource_pointer(&placed, placed.root + INSTANCES_ROOT_BLOCK + 4, &kind, &at) &&
				kind == 2 && at + INSTANCE_SIZE * (unsigned long)count <= placed.control_size)
			{
				for (i = 0; i < count; i++)
				{
					unsigned char const *e = placed.control + at + INSTANCE_SIZE * (unsigned long)i;
					float transform[13], bounds[10];
					long mesh = e[0x34] | (e[0x35] << 8), compression = e[0x38] | (e[0x39] << 8), made;
					boolean scaled = FALSE;
					int k;

					for (k = 0; k < 13; k++)
						transform[k] = real_of(e + 4 * k);
					if (compression < g.compression_count)
					{
						unsigned char c[COMPRESSION_SIZE];

						if (h3_cache_read(cache, g.compression + COMPRESSION_SIZE * (unsigned long)compression, COMPRESSION_SIZE, c) && (c[0] & 1))
						{
							for (k = 0; k < 10; k++)
								bounds[k] = real_of(c + 4 + 4 * k);
							scaled = TRUE;
						}
					}
					made = mesh_emit(&g, mesh, scaled ? bounds : NULL, transform, proc, context);
					if (made < 0)
						stats->instances_skipped++;
					else
					{
						stats->instances++;
						stats->instance_triangles += made;
					}
				}
			}
		}
		if (placed.control)
			h3_resource_free(&placed);
		geometry_end(&g);
	}
	if (!stats->bsps)
	{
		why_set(why, why_size, "it has no structure BSP with a lightmap BSP");
		return FALSE;
	}
	return TRUE;
}
