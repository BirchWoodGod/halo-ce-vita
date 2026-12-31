/*
H2_STENCIL_VOLUME.H

halo2.shadows "stencil" (h2_stencil_shadows.h): an object's shadow volume,
made on the CPU from its posed triangles.

The volume is the sum of one closed prism for each triangle that faces the
light: the triangle itself (the near cap), the same triangle pushed away
from the light (the far cap) and a side for each of its edges. The sides
of two lit triangles that share an edge face opposite ways and cancel, so
an edge only gets a side where its count comes out uneven: a silhouette
edge (lit on one side, unlit on the other) or an open edge of a lit
triangle. The result is closed even when the mesh is not, which is what
lets the stencil count it with depth-fail (h2_stencil_shadows.c).

Vertices at the same position are welded first, so the seams a model's
texture coordinates split it at are not taken for open edges.

Every triangle written faces out of the volume by the right-hand rule
((b - a) x (c - a)), as the mesh's own front faces do.

Plain C with no engine types: tools/test_h2_stencil_volume.py builds and
tests it alone.

Stencil shadows after V (Scarlet-Noble)'s Halo 2 Enhanced; shadow volume
method after id Software's Doom 3 source (GPL).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_STENCIL_VOLUME_H
#define __H2_STENCIL_VOLUME_H

struct h2_stencil_volume
{
	/* the volume's triangles, three points of three floats each */
	float *points;
	int triangle_count;
	int triangle_capacity;
	/* (scratch kept between builds) */
	int *weld;
	int weld_capacity;
	int *weld_table;
	int weld_table_capacity;
	struct h2_stencil_volume_edge *edges;
	int edge_capacity;
	int *lit;
	int lit_capacity;
	/* set once memory ran out: nothing more is added until the next begin */
	int failed;
};

/* a volume with no triangles; its memory kept */
void h2_stencil_volume_begin(struct h2_stencil_volume *volume);

/* one mesh's prisms added to the volume: positions (vertex_count points),
triangles (triangle_count of three indices each; one out of range or
repeated is passed over), direction the way the light travels (unit),
center and reach where the far cap lies (each point is pushed along
direction until it is reach past center), bias how far the whole volume is
pushed along direction first (so the lit faces are outside it). The
triangles added, or -1 if there was no memory */
int h2_stencil_volume_add(struct h2_stencil_volume *volume, float const *positions, int vertex_count,
	int const *triangles, int triangle_count, float const direction[3], float const center[3], float reach,
	float bias);

void h2_stencil_volume_free(struct h2_stencil_volume *volume);

/* the triangles of a strip of indices as a list (even ones as they come,
odd ones turned, so all face the same way as the strip's first), into
triangles (room for index_count - 2); their count. Repeated indices (the
strip's joins) are left out */
int h2_stencil_volume_strip(unsigned short const *indices, int index_count, int *triangles);

#endif
