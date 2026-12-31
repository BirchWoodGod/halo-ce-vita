/*
REACH_GEOMETRY.H

Reach's MCC maps through Halo 3's cache reader (reach_cache.h, h3_cache.h;
built only with configure.py --reach, read only with HALO_REACH=1). Here: a
level's render geometry, read from the player's own map as triangles in the
world's space.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef REACH_GEOMETRY_H
#define REACH_GEOMETRY_H

#include "cseries.h"
#include "h3_cache.h"

struct reach_geometry_stats
{
	long bsps;
	long meshes;
	long clusters;
	long cluster_triangles;
	long instances;
	long instances_skipped;   /* (an instance whose mesh has no vertex or index buffer) */
	long instance_triangles;
};

/* count triangles of one material (the structure BSP's own index): fifteen
reals each, three corners of x, y, z (the world's), u, v (the texture's) */
typedef void reach_triangles_proc(
	void *context,
	float const *triangles,
	long count,
	short material);

/* every structure BSP's clusters and instanced geometry, a part at a time;
FALSE and why if the map is not this mode's or a table cannot be read */
boolean reach_level_geometry(
	struct h3_cache *cache,
	reach_triangles_proc *proc,
	void *context,
	struct reach_geometry_stats *stats,
	char *why,
	long why_size);

#endif
