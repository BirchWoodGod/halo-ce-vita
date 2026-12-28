/*
H3_DECORATOR_PLACES.H

A Halo 3 level's decorators read from the player's own map when the level is in, for a renderer with no instanced
draw (the Vita's): each decorator set's fields and mesh, every cluster's decorator groups and their placements as the
map stores them (16 bytes each, decoded when drawn), and, each frame, the placements near the camera turned into one
batch of world-space triangles a set.

Nothing is made ahead or kept on disk: the map is opened, read through h3_cache.h and closed again at the first
frame of a level. The record layouts are the ones h3_foliage_make.inc reads for the desktop's instanced draw.

HALO_H3_DECORATOR_BATCH=1: on (off by default). HALO_H3_DECORATOR_BATCH_VERTICES=n: the most vertices a frame
(H3_DECORATOR_BATCH_VERTICES). HALO_H3_DECORATOR_BATCH_LOG=1: what was read, and each second's counts.
*/

#ifndef H3_DECORATOR_PLACES_H
#define H3_DECORATOR_PLACES_H

enum
{
	H3_DECORATOR_PLACES_SETS = 64,
	H3_DECORATOR_PLACES_VARIANTS = 16,
	/* (the frame's budget when the setting names none: a stand-in until the device's cost is measured) */
	H3_DECORATOR_BATCH_VERTICES = 12000,
	H3_DECORATOR_BATCH_VERTICES_MOST = 65532,
};

/* a batch's vertex: world position; the light's root at half scale and the placement's fade; the mesh's texture
coordinate. Drawn: a texel whose alpha x fade is under a half is cut, else texel x colour x 2 */
struct h3_decorator_vertex
{
	float position[3];
	unsigned char colour[4];   /* (red, green, blue, fade) */
	float coordinate[2];
};

/* a set's triangles of the frame: indices first .. first + count - 1 of the frame's indices */
struct h3_decorator_batch
{
	int set;
	long first_index, index_count;
};

/* a set as its batch is drawn */
struct h3_decorator_batch_set
{
	void const *texture;        /* (the renderer's own texture of the set's bitmap, its colours the root of light; NULL: not drawn) */
	int two_sided;
};

struct h3_decorator_batch_frame
{
	float world_to_clip[16];    /* (row r at r x 4: D3D clip = M p) */
	struct h3_decorator_vertex const *vertices;
	long vertex_count;
	unsigned short const *indices;
	long index_count;
	int batch_count;
	struct h3_decorator_batch const *batches;
	struct h3_decorator_batch_set const *sets;
	int set_count;
};

/* (the renderer's, NULL where there is none) a frame's memory for at most vertex_count vertices and index_count
indices, good until the frame is drawn; FALSE if there is none */
extern int (*halo_h3_decorator_batch_memory)(long vertex_count, long index_count, struct h3_decorator_vertex **vertices,
	unsigned short **indices);
/* (the renderer's) the frame's batches drawn into the targets set: depth tested and written, alpha tested */
extern void (*halo_h3_decorator_batch_draw)(struct h3_decorator_batch_frame const *frame);

/* whether the batched decorators are on (the setting, and a renderer that draws them) */
int h3_decorator_batch_enabled(void);
/* (h3_foliage.c's hook: after the level's opaque surfaces) the frame's decorators gathered and drawn */
void h3_decorator_batch_render(int primary);

#endif
