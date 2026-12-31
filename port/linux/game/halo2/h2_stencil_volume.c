/*
H2_STENCIL_VOLUME.C

An object's shadow volume from its posed triangles (h2_stencil_volume.h).

Stencil shadows after V (Scarlet-Noble)'s Halo 2 Enhanced; shadow volume
method after id Software's Doom 3 source (GPL).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "h2_stencil_volume.h"

#include <stdlib.h>
#include <string.h>

/* an edge's net count: how many more lit triangles run along it from low
to high than from high to low */
struct h2_stencil_volume_edge
{
	int low;
	int high;
	int count;
};

/* ---------- memory */

static int h2_stencil_volume_grow(void **memory, int *capacity, int wanted, size_t size)
{
	int grown;
	void *moved;

	if (wanted <= *capacity)
		return 1;
	grown = *capacity ? *capacity : 64;
	while (grown < wanted)
		grown *= 2;
	moved = realloc(*memory, (size_t)grown * size);
	if (!moved)
		return 0;
	*memory = moved;
	*capacity = grown;
	return 1;
}

void h2_stencil_volume_begin(struct h2_stencil_volume *volume)
{
	volume->triangle_count = 0;
	volume->failed = 0;
}

void h2_stencil_volume_free(struct h2_stencil_volume *volume)
{
	free(volume->points);
	free(volume->weld);
	free(volume->weld_table);
	free(volume->edges);
	free(volume->lit);
	memset(volume, 0, sizeof(*volume));
}

/* ---------- welding */

static unsigned h2_stencil_volume_hash_point(float const *point)
{
	unsigned bits[3], hash = 2166136261u;
	int k;

	memcpy(bits, point, sizeof(bits));
	for (k = 0; k < 3; k++)
	{
		/* (-0 and 0 are the same place) */
		if (bits[k] == 0x80000000u)
			bits[k] = 0;
		hash = (hash ^ bits[k]) * 16777619u;
		hash ^= hash >> 15;
	}
	return hash;
}

static int h2_stencil_volume_same_point(float const *a, float const *b)
{
	return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

/* each vertex's first one at its position, in volume->weld */
static int h2_stencil_volume_weld(struct h2_stencil_volume *volume, float const *positions, int vertex_count)
{
	int size = 1, v;

	while (size < vertex_count * 2)
		size *= 2;
	if (!h2_stencil_volume_grow((void **)&volume->weld, &volume->weld_capacity, vertex_count, sizeof(int)) ||
		!h2_stencil_volume_grow((void **)&volume->weld_table, &volume->weld_table_capacity, size, sizeof(int)))
	{
		return 0;
	}
	for (v = 0; v < size; v++)
		volume->weld_table[v] = -1;
	for (v = 0; v < vertex_count; v++)
	{
		unsigned slot = h2_stencil_volume_hash_point(&positions[v * 3]) & (unsigned)(size - 1);

		for (;;)
		{
			int found = volume->weld_table[slot];

			if (found < 0)
			{
				volume->weld_table[slot] = v;
				volume->weld[v] = v;
				break;
			}
			if (h2_stencil_volume_same_point(&positions[found * 3], &positions[v * 3]))
			{
				volume->weld[v] = found;
				break;
			}
			slot = (slot + 1) & (unsigned)(size - 1);
		}
	}
	return 1;
}

/* ---------- edges */

static struct h2_stencil_volume_edge *h2_stencil_volume_edge_find(struct h2_stencil_volume *volume, int size, int low,
	int high)
{
	unsigned slot = ((unsigned)low * 2654435761u ^ (unsigned)high * 2246822519u) & (unsigned)(size - 1);

	for (;;)
	{
		struct h2_stencil_volume_edge *edge = &volume->edges[slot];

		if (edge->low < 0)
		{
			edge->low = low;
			edge->high = high;
			edge->count = 0;
			return edge;
		}
		if (edge->low == low && edge->high == high)
			return edge;
		slot = (slot + 1) & (unsigned)(size - 1);
	}
}

static void h2_stencil_volume_edge_count(struct h2_stencil_volume *volume, int size, int from, int to)
{
	if (from < to)
		h2_stencil_volume_edge_find(volume, size, from, to)->count++;
	else
		h2_stencil_volume_edge_find(volume, size, to, from)->count--;
}

/* ---------- the volume */

static void h2_stencil_volume_put(float *out, float const *point, float const direction[3], float distance)
{
	out[0] = point[0] + direction[0] * distance;
	out[1] = point[1] + direction[1] * distance;
	out[2] = point[2] + direction[2] * distance;
}

/* how far a point is pushed to reach the far cap */
static float h2_stencil_volume_extrusion(float const *point, float const direction[3], float const center[3],
	float reach, float bias)
{
	float along = (point[0] - center[0]) * direction[0] + (point[1] - center[1]) * direction[1] +
		(point[2] - center[2]) * direction[2];
	float distance = reach - along;

	/* (a point already past the far cap: just past the near one) */
	return distance > bias * 2.0f ? distance : bias * 2.0f;
}

static void h2_stencil_volume_triangle(float *out, float const *a, float a_distance, float const *b, float b_distance,
	float const *c, float c_distance, float const direction[3])
{
	h2_stencil_volume_put(out, a, direction, a_distance);
	h2_stencil_volume_put(out + 3, b, direction, b_distance);
	h2_stencil_volume_put(out + 6, c, direction, c_distance);
}

int h2_stencil_volume_add(struct h2_stencil_volume *volume, float const *positions, int vertex_count,
	int const *triangles, int triangle_count, float const direction[3], float const center[3], float reach,
	float bias)
{
	int lit_count = 0, side_count = 0, size = 1, t, e, written = 0;
	float *out;

	if (volume->failed || !positions || !triangles || vertex_count <= 0 || triangle_count <= 0)
		return volume->failed ? -1 : 0;
	if (!h2_stencil_volume_weld(volume, positions, vertex_count) ||
		!h2_stencil_volume_grow((void **)&volume->lit, &volume->lit_capacity, triangle_count * 3, sizeof(int)))
	{
		volume->failed = 1;
		return -1;
	}
	/* (the triangles that face the light, welded) */
	for (t = 0; t < triangle_count; t++)
	{
		int a = triangles[t * 3], b = triangles[t * 3 + 1], c = triangles[t * 3 + 2];
		float const *pa, *pb, *pc;
		float u[3], v[3], n[3];

		if (a < 0 || b < 0 || c < 0 || a >= vertex_count || b >= vertex_count || c >= vertex_count)
			continue;
		a = volume->weld[a];
		b = volume->weld[b];
		c = volume->weld[c];
		if (a == b || b == c || a == c)
			continue;
		pa = &positions[a * 3];
		pb = &positions[b * 3];
		pc = &positions[c * 3];
		u[0] = pb[0] - pa[0]; u[1] = pb[1] - pa[1]; u[2] = pb[2] - pa[2];
		v[0] = pc[0] - pa[0]; v[1] = pc[1] - pa[1]; v[2] = pc[2] - pa[2];
		n[0] = u[1] * v[2] - u[2] * v[1];
		n[1] = u[2] * v[0] - u[0] * v[2];
		n[2] = u[0] * v[1] - u[1] * v[0];
		/* (facing the light: against the way it travels) */
		if (n[0] * direction[0] + n[1] * direction[1] + n[2] * direction[2] >= 0.0f)
			continue;
		volume->lit[lit_count * 3] = a;
		volume->lit[lit_count * 3 + 1] = b;
		volume->lit[lit_count * 3 + 2] = c;
		lit_count++;
	}
	if (!lit_count)
		return 0;
	/* (each edge's net count) */
	while (size < lit_count * 6)
		size *= 2;
	if (!h2_stencil_volume_grow((void **)&volume->edges, &volume->edge_capacity, size,
		sizeof(struct h2_stencil_volume_edge)))
	{
		volume->failed = 1;
		return -1;
	}
	for (e = 0; e < size; e++)
		volume->edges[e].low = -1;
	for (t = 0; t < lit_count; t++)
	{
		int const *corner = &volume->lit[t * 3];

		h2_stencil_volume_edge_count(volume, size, corner[0], corner[1]);
		h2_stencil_volume_edge_count(volume, size, corner[1], corner[2]);
		h2_stencil_volume_edge_count(volume, size, corner[2], corner[0]);
	}
	for (e = 0; e < size; e++)
	{
		if (volume->edges[e].low >= 0)
			side_count += abs(volume->edges[e].count);
	}
	if (!h2_stencil_volume_grow((void **)&volume->points, &volume->triangle_capacity,
		volume->triangle_count + lit_count * 2 + side_count * 2, sizeof(float) * 9))
	{
		volume->failed = 1;
		return -1;
	}
	out = volume->points + (size_t)volume->triangle_count * 9;
	/* (the caps: the near one as the triangle faces, toward the light; the
	far one turned, away from it) */
	for (t = 0; t < lit_count; t++)
	{
		float const *a = &positions[volume->lit[t * 3] * 3];
		float const *b = &positions[volume->lit[t * 3 + 1] * 3];
		float const *c = &positions[volume->lit[t * 3 + 2] * 3];

		h2_stencil_volume_triangle(out, a, bias, b, bias, c, bias, direction);
		h2_stencil_volume_triangle(out + 9, a, h2_stencil_volume_extrusion(a, direction, center, reach, bias), c,
			h2_stencil_volume_extrusion(c, direction, center, reach, bias), b,
			h2_stencil_volume_extrusion(b, direction, center, reach, bias), direction);
		out += 18;
		written += 2;
	}
	/* (the sides: an edge running from a to b in a lit triangle gets the
	quad a, b, b', a', facing out of that triangle's prism) */
	for (e = 0; e < size; e++)
	{
		struct h2_stencil_volume_edge const *edge = &volume->edges[e];
		int n;

		if (edge->low < 0 || !edge->count)
			continue;
		for (n = 0; n < abs(edge->count); n++)
		{
			float const *a = &positions[(edge->count > 0 ? edge->low : edge->high) * 3];
			float const *b = &positions[(edge->count > 0 ? edge->high : edge->low) * 3];
			float a_far = h2_stencil_volume_extrusion(a, direction, center, reach, bias);
			float b_far = h2_stencil_volume_extrusion(b, direction, center, reach, bias);

			h2_stencil_volume_triangle(out, a, bias, b, b_far, b, bias, direction);
			h2_stencil_volume_triangle(out + 9, a, bias, a, a_far, b, b_far, direction);
			out += 18;
			written += 2;
		}
	}
	volume->triangle_count += written;
	return written;
}

int h2_stencil_volume_strip(unsigned short const *indices, int index_count, int *triangles)
{
	int i, count = 0;

	for (i = 0; i + 2 < index_count; i++)
	{
		int a = indices[i], b = indices[i + 1], c = indices[i + 2];

		if (a == b || b == c || a == c)
			continue;
		if (i & 1)
		{
			int swap = a;

			a = b;
			b = swap;
		}
		triangles[count * 3] = a;
		triangles[count * 3 + 1] = b;
		triangles[count * 3 + 2] = c;
		count++;
	}
	return count;
}
