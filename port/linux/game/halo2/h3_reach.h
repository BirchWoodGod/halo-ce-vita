/*
H3_REACH.H

Reach mode (exploratory; HALO_REACH=1 alone, h3_cache.h): the later title's
MCC maps through Halo 3's cache reader. Here: a level's render geometry, read
from the player's own map as triangles in the world's space.
*/

#ifndef __H3_REACH_H
#define __H3_REACH_H

#include "cseries.h"
#include "h3_cache.h"

struct h3_reach_geometry_stats
{
	long bsps;
	long meshes;
	long clusters;
	long cluster_triangles;
	long instances;
	long instances_skipped;   /* (an instance whose mesh has no vertex or index buffer) */
	long instance_triangles;
};

/* count triangles (nine reals each: three points) of one material (the
structure BSP's own index) */
typedef void h3_reach_triangles_proc(
	void *context,
	float const *triangles,
	long count,
	short material);

/* every structure BSP's clusters and instanced geometry, a part at a time;
FALSE and why if the map is not this mode's or a table cannot be read */
boolean h3_reach_level_geometry(
	struct h3_cache *cache,
	h3_reach_triangles_proc *proc,
	void *context,
	struct h3_reach_geometry_stats *stats,
	char *why,
	long why_size);

#endif
