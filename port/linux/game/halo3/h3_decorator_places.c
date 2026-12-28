/*
H3_DECORATOR_PLACES.C - a Halo 3 level's decorators read from the player's map and batched (h3_decorator_places.h).

At a level's first frame the map is opened (h3_cache.h), and from its structure BSP are kept:
- each decorator set's fields (two-sided, shader, fade distances, shaded dark and bright), its model's variants as
  indexed triangles (a variant a subpart, an unindexed strip in the map) and its texture's top level, reduced to 256 a
  side at most and made a DXT bitmap of this engine's;
- every cluster's decorator groups (set, bounds, where its placements are) and the placement buffers as the map has
  them, 16 bytes a placement: nothing is decoded until a placement is drawn.
Then the map is closed.

Each frame: the groups the view's planes and their set's cut-off (1.274 x end fade) leave, nearest first; each of
their placements inside its fade and the planes is decoded and its variant's vertices turned, sized, placed and lit
on the CPU into the frame's vertices, a batch a set, until the frame's vertex budget is used. The renderer draws a
batch in one draw.

Light, as the desktop's instanced draw (h3_foliage_gl.inc): the placement's own baked light x the bake's exposure,
x (dark + bright x saturate(sun . direction of the vertex from the placement's origin)) for a shaded set. A vertex's
colour holds half the light's root, so the renderer's program gives root(texture) x colour x 2: the frame holds the
root of light, as the level's surfaces do on a renderer without the frame pass. The light is interpolated as its
root (the desktop interpolates the light itself): the same at the vertices.

Not done here: the wind and wavy sets' motion (still on the desktop too), the sun sets' sun term (off by default on
the desktop), a level of more than one structure BSP, MCC's maps (their bitmaps' levels are laid out otherwise).
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cache/cache_files.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"

#define H2_HEAP_IMPLEMENTATION
#include "../halo2/h2_heap.h"
#include "../halo2/h3_cache.h"
#include "../halo2/h3_frame.h"
#include "../halo2/h3_level.h"
#include "../halo2/h3_x360.h"
#include "h3_decorator_places.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
unsigned long long vita_host_time_us(void);
extern unsigned long halo_map_generation;
#ifdef HALO_VITA
void *vita_host_block_alloc(const char *name, unsigned long size, int *uid);
void vita_host_block_free(int uid);
#endif

int (*halo_h3_decorator_batch_memory)(long vertex_count, long index_count, struct h3_decorator_vertex **vertices,
	unsigned short **indices) = NULL;
void (*halo_h3_decorator_batch_draw)(struct h3_decorator_batch_frame const *frame) = NULL;

enum
{
	/* (the map's layouts, as h3_level.c and h3_foliage_make.inc read them) */
	SBSP_CLUSTERS = 0xC4,
	SBSP_DECORATOR_SETS = 0x1CC,
	SBSP_DECORATOR_RESOURCE = 0x254,
	CLUSTER_SIZE = 0x118,
	CLUSTER_DECORATOR_GROUPS = 0xE8,
	GROUP_SIZE = 0x3C,
	MODE_MESHES = 0x68,
	MODE_COMPRESSION = 0x74,
	MODE_RESOURCE = 0xE0,
	MESH_SIZE = 0x4C,
	COMPRESSION_SIZE = 0x2C,
	PLACEMENT_SIZE = 16,
	SET_FIELDS = 0x80,
	TEXTURE_SIDE_MOST = 256,
	TEXTURE_HEAP_SPARE = 256 * 1024,
	FORMAT_DXT1 = 14,
	FORMAT_DXT3 = 15,
	FORMAT_DXT5 = 16,
	/* (bitmaps.c's) */
	BITMAP_TYPE_2D = 0,
	BITMAP_POWER_OF_TWO_BIT = 0,
	BITMAP_COMPRESSED_BIT = 1,
	BITMAP_ALLOCATED_BIT = 6,
	SHADER_SHADED = 5,
	MAXIMUM_BLOCKS = 8 + H3_DECORATOR_PLACES_SETS,
	MAXIMUM_BUFFERS = 256,
	/* (a level's sets' meshes as they are read: Valhalla's are 5886 vertices) */
	MESH_VERTICES_MOST = 24576,
	MESH_INDICES_MOST = 3 * MESH_VERTICES_MOST,
};

/* a mesh vertex: its place in the mesh, its direction from the mesh's origin (signed bytes over 127), its
texture coordinate */
struct mesh_vertex
{
	float position[3];
	signed char direction[3];
	unsigned char pad;
	float coordinate[2];
};

struct places_set
{
	char name[32];
	boolean two_sided;
	int shader;
	float fade_start, fade_end, cutoff;
	float shaded_dark, shaded_bright;
	float mesh_radius;
	int variant_count;
	long vertex_first[H3_DECORATOR_PLACES_VARIANTS], vertex_count[H3_DECORATOR_PLACES_VARIANTS];
	long index_first[H3_DECORATOR_PLACES_VARIANTS], index_count[H3_DECORATOR_PLACES_VARIANTS];
	long placements;
	struct bitmap_data bitmap;
	boolean bitmap_made;
	short source_width, source_height;
	boolean texture_linear;
	/* (a shaded set: the root of dark + bright x cosine, the cosine 0 .. 127 over 127) */
	float shade_root[128];
};

struct places_group
{
	short set;
	unsigned short count;
	unsigned char const *placements;
	float minimum[3], step[3];
	float centre[3], radius;
};

static struct
{
	boolean tried, loaded;
	long scenario_index;
	unsigned long generation;
	boolean x360;
	int set_count;
	struct places_set sets[H3_DECORATOR_PLACES_SETS];
	struct mesh_vertex *vertices;
	long vertex_count;
	unsigned short *indices;
	long index_count;
	struct places_group *groups;
	long group_count;
	long placement_count;
	unsigned long placement_bytes;
	unsigned long kept_bytes, texture_bytes;
	void *blocks[MAXIMUM_BLOCKS];
	int block_count;
	/* (the frame's) */
	long *order;
	float *order_distance;
	struct h3_decorator_batch batches[H3_DECORATOR_PLACES_SETS];
	struct h3_decorator_batch_set batch_sets[H3_DECORATOR_PLACES_SETS];
	/* (the log's second) */
	double log_time;
	long log_frames;
	double sum_groups, sum_wanted, sum_drawn, sum_vertices, sum_triangles, sum_us;
} places;

static float light_scale[256];

/* ---------- settings */

static int setting_int(char const *name, int otherwise)
{
	char const *setting = getenv(name);

	return setting && *setting ? atoi(setting) : otherwise;
}

static int places_logging(void)
{
	static int on = -1;

	if (on < 0)
		on = setting_int("HALO_H3_DECORATOR_BATCH_LOG", 0) != 0;
	return on;
}

/* (HALO_H3_DECORATOR_BATCH_LOG=2 where no renderer draws the batches: the level read and each frame gathered into
memory of its own, to count what a renderer would be given) */
static int places_dry(void)
{
	return !halo_h3_decorator_batch_draw && setting_int("HALO_H3_DECORATOR_BATCH_LOG", 0) >= 2;
}

static int dry_memory(long vertex_count, long index_count, struct h3_decorator_vertex **vertices, unsigned short **indices)
{
	static struct h3_decorator_vertex *dry_vertices;
	static unsigned short *dry_indices;

	if (!dry_vertices)
	{
		dry_vertices = malloc((size_t)H3_DECORATOR_BATCH_VERTICES_MOST * sizeof(*dry_vertices));
		dry_indices = malloc((size_t)H3_DECORATOR_BATCH_VERTICES_MOST * 3 * sizeof(*dry_indices));
	}
	*vertices = dry_vertices;
	*indices = dry_indices;
	return dry_vertices && dry_indices && vertex_count <= H3_DECORATOR_BATCH_VERTICES_MOST && index_count <= 3 * H3_DECORATOR_BATCH_VERTICES_MOST;
}

int h3_decorator_batch_enabled(void)
{
	static int on = -1;

	if (on < 0)
		on = setting_int("HALO_H3_DECORATOR_BATCH", 0) != 0;
	return on && ((halo_h3_decorator_batch_draw && halo_h3_decorator_batch_memory) || places_dry());
}

/* ---------- memory */

/* On the Vita nothing here comes from the game's heap (the Xbox window's: a Halo 3 level leaves it under 1 MB) or the
C heap: what is kept while the level is in and what is worked in while it is read are blocks of the console's own
memory. Elsewhere the game's allocator's */
struct scratch_header
{
	long uid;
	unsigned long size;
};

static void *scratch_alloc(unsigned long size, char const *name)
{
	struct scratch_header *header;
	int uid = NONE;

#ifdef HALO_VITA
	header = vita_host_block_alloc(name, (size + sizeof(*header) + 4095) & ~4095UL, &uid);
#else
	(void)name;
	header = malloc(size + sizeof(*header));
#endif
	if (!header)
		return NULL;
	header->uid = uid;
	header->size = size;
	return header + 1;
}

static void scratch_free(void *memory)
{
	if (memory)
	{
#ifdef HALO_VITA
		vita_host_block_free((int)((struct scratch_header *)memory - 1)->uid);
#else
		free((struct scratch_header *)memory - 1);
#endif
	}
}

/* bytes kept while the level is in */
static void *places_alloc(unsigned long size, char const *name)
{
	void *memory = places.block_count < MAXIMUM_BLOCKS ? scratch_alloc(size, name) : NULL;

	if (memory)
	{
		places.blocks[places.block_count++] = memory;
		places.kept_bytes += size;
	}
	return memory;
}

static void places_discard(void)
{
	int i;

	for (i = 0; i < places.set_count; i++)
	{
		if (places.sets[i].bitmap_made)
			rasterizer_bitmap_delete(&places.sets[i].bitmap);
	}
	for (i = 0; i < places.block_count; i++)
		scratch_free(places.blocks[i]);
	memset(&places, 0, sizeof(places));
}

/* ---------- the map's bytes */

static unsigned short le16(unsigned char const *p)
{
	return (unsigned short)(p[0] | (p[1] << 8));
}

static unsigned long le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static float lef(unsigned char const *p)
{
	union { unsigned int word; float value; } u;

	u.word = (unsigned int)le32(p);
	return u.value;
}

/* a render geometry resource's vertex buffers (its root: their count at 0x18, the list at 0x1C; a buffer's
definition: count, declaration and stride, size, its data's place in the required page at 0x14) */
struct buffer_place
{
	short declaration, stride;
	long count;
	unsigned long offset, size;
};

static long buffers_find(struct h3_resource const *r, struct buffer_place *out, long room)
{
	unsigned long kind, at;
	long count = (long)h3_resource_read32(r, r->root + 0x18), i;

	if (r->page[0] == NONE || count <= 0 || count > room || !h3_resource_pointer(r, r->root + 0x1C, &kind, &at) || kind != 2 ||
		at + 12 * (unsigned long)count > r->control_size)
	{
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		unsigned long definition, data_kind, data;
		struct buffer_place *b = &out[i];

		memset(b, 0, sizeof(*b));
		b->declaration = -1;
		if (!h3_resource_pointer(r, at + 12 * (unsigned long)i, &kind, &definition) || kind != 2 || definition + 0x18 > r->control_size ||
			!h3_resource_pointer(r, definition + 0x14, &data_kind, &data) || data_kind != 4)
		{
			continue;
		}
		b->count = (long)h3_resource_read32(r, definition);
		b->stride = (short)(h3_resource_read32(r, definition + 4) >> 16);
		b->size = h3_resource_read32(r, definition + 8);
		b->offset = data;
		if (b->stride > 0 && b->count >= 0 && (unsigned long)b->count * (unsigned long)b->stride <= b->size && b->offset <= r->size[0] &&
			b->size <= r->size[0] - b->offset)
		{
			b->declaration = (short)(h3_resource_read32(r, definition + 4) & 0xFFFF);
		}
	}
	return count;
}

static boolean page_range_read(struct h3_cache *cache, long page, unsigned long offset, unsigned long size, unsigned char *out)
{
	struct h3_page_request request;
	char why[H3_CACHE_WHY_SIZE];

	memset(&request, 0, sizeof(request));
	request.page = page;
	request.offset = offset;
	request.size = size;
	request.out = out;
	why[0] = 0;
	return h3_cache_pages_read(cache, &request, 1, why, sizeof(why), NULL) && request.got;
}

/* ---------- a set's mesh */

/* the set's model's first mesh: each subpart a variant, an unindexed strip of 16-bit vertices (position and texture
coordinate within the model's compression bounds), kept as indexed triangles - the degenerate ones left out, the odd
ones turned */
static boolean set_mesh_read(struct h3_cache *cache, long model, struct places_set *set, struct mesh_vertex *vertices, long *vertex_count,
	unsigned short *indices, long *index_count)
{
	static unsigned char const mcc_at[5] = { 0, 2, 4, 8, 10 }, x360_at[5] = { 2, 0, 6, 10, 8 };
	unsigned char const *at = places.x360 ? x360_at : mcc_at;
	struct h3_cache_tag tag;
	struct h3_resource resource;
	struct buffer_place buffers[16];
	unsigned char mesh[MESH_SIZE];
	unsigned long meshes, compression, subparts;
	long mesh_count, compression_count, subpart_count, buffer_count, i, k;
	float bounds[10];
	unsigned char *data = NULL;
	struct buffer_place const *vb;
	boolean read = FALSE;
	unsigned long datum;

	if (!h3_cache_tag_get(cache, model, &tag) || !h3_cache_block(cache, tag.address + MODE_MESHES, MESH_SIZE, &mesh_count, &meshes) ||
		!h3_cache_block(cache, tag.address + MODE_COMPRESSION, COMPRESSION_SIZE, &compression_count, &compression) || mesh_count < 1 ||
		compression_count < 1 || !h3_cache_read(cache, meshes, MESH_SIZE, mesh))
	{
		return FALSE;
	}
	datum = h3_cache_read32(cache, tag.address + MODE_RESOURCE);
	if (datum == 0xFFFFFFFFUL || !h3_cache_resource_get(cache, (long)(datum & 0xFFFF), &resource))
		return FALSE;
	buffer_count = buffers_find(&resource, buffers, 16);
	i = (short)le16(mesh + 0x18);
	if (i < 0 || i >= buffer_count || buffers[i].declaration < 0 || buffers[i].stride < 12 ||
		!h3_cache_block(cache, meshes + 0xC, 8, &subpart_count, &subparts))
	{
		goto done;
	}
	vb = &buffers[i];
	for (i = 0; i < 10; i++)
		bounds[i] = h3_cache_readf(cache, compression + 4 + 4 * (unsigned long)i);
	data = scratch_alloc(vb->size ? vb->size : 1, "h3 decorator model");
	if (!data || !page_range_read(cache, resource.page[0], resource.offset[0] + vb->offset, vb->size, data))
		goto done;
	if (places.x360)
		h3x_swap_vertices(vb->declaration, vb->stride, data, vb->size);
	for (i = 0; i < subpart_count && set->variant_count < H3_DECORATOR_PLACES_VARIANTS; i++)
	{
		unsigned char const *sp = h3_cache_at(cache, subparts + 8 * (unsigned long)i, 8);
		long first = sp ? le16(sp) : 0, count = sp ? le16(sp + 2) : 0;
		int v = set->variant_count;

		if (count < 3 || count > 65535 || first + count > vb->count)
			continue;
		if (*vertex_count + count > MESH_VERTICES_MOST || *index_count + 3 * count > MESH_INDICES_MOST)
		{
			platform_log("h3 decorators: set %s: no room for its mesh's variant %ld (%ld vertices): left out", set->name, i, count);
			continue;
		}
		set->vertex_first[v] = *vertex_count;
		set->vertex_count[v] = count;
		set->index_first[v] = *index_count;
		for (k = 0; k < count; k++)
		{
			unsigned char const *x = data + (unsigned long)vb->stride * (unsigned long)(first + k);
			struct mesh_vertex *out = &vertices[*vertex_count + k];
			float length;
			int e;

			for (e = 0; e < 3; e++)
				out->position[e] = bounds[2 * e] + le16(x + at[e]) / 65535.0f * (bounds[2 * e + 1] - bounds[2 * e]);
			for (e = 0; e < 2; e++)
				out->coordinate[e] = bounds[6 + 2 * e] + le16(x + at[3 + e]) / 65535.0f * (bounds[7 + 2 * e] - bounds[6 + 2 * e]);
			length = sqrtf(out->position[0] * out->position[0] + out->position[1] * out->position[1] + out->position[2] * out->position[2]);
			for (e = 0; e < 3; e++)
				out->direction[e] = (signed char)(length > 1e-6f ? lrintf(127.0f * out->position[e] / length) : 0);
			out->pad = 0;
			if (length > set->mesh_radius)
				set->mesh_radius = length;
		}
		for (k = 0; k + 2 < count; k++)
		{
			struct mesh_vertex const *base = &vertices[*vertex_count];
			long a = k, b = k + ((k & 1) ? 2 : 1), c = k + ((k & 1) ? 1 : 2);

			if (!memcmp(base[a].position, base[b].position, 12) || !memcmp(base[b].position, base[c].position, 12) ||
				!memcmp(base[a].position, base[c].position, 12))
			{
				continue;
			}
			indices[(*index_count)++] = (unsigned short)a;
			indices[(*index_count)++] = (unsigned short)b;
			indices[(*index_count)++] = (unsigned short)c;
		}
		set->index_count[v] = *index_count - set->index_first[v];
		*vertex_count += count;
		set->variant_count++;
	}
	read = set->variant_count > 0;
done:
	scratch_free(data);
	h3_resource_free(&resource);
	return read;
}

/* ---------- a set's texture */

static unsigned long dxt_bytes(int format, unsigned long w, unsigned long h)
{
	return ((w + 3) / 4) * ((h + 3) / 4) * (format == FORMAT_DXT1 ? 8UL : 16UL);
}

/* a DXT block's 16 texels (RGBA) */
static void dxt_block_decode(unsigned char const *block, int format, unsigned char out[16][4])
{
	unsigned char const *colour = format == FORMAT_DXT1 ? block : block + 8;
	unsigned short c0 = le16(colour), c1 = le16(colour + 2);
	unsigned long bits = le32(colour + 4);
	unsigned char palette[4][4];
	int i, k;

	for (i = 0; i < 2; i++)
	{
		unsigned short c = i ? c1 : c0;

		palette[i][0] = (unsigned char)(((c >> 11) & 31) * 255 / 31);
		palette[i][1] = (unsigned char)(((c >> 5) & 63) * 255 / 63);
		palette[i][2] = (unsigned char)((c & 31) * 255 / 31);
		palette[i][3] = 255;
	}
	for (k = 0; k < 4; k++)
	{
		if (format != FORMAT_DXT1 || c0 > c1)
		{
			palette[2][k] = (unsigned char)((2 * palette[0][k] + palette[1][k] + 1) / 3);
			palette[3][k] = (unsigned char)((palette[0][k] + 2 * palette[1][k] + 1) / 3);
		}
		else
		{
			palette[2][k] = (unsigned char)((palette[0][k] + palette[1][k]) / 2);
			palette[3][k] = 0;
		}
	}
	for (i = 0; i < 16; i++)
		memcpy(out[i], palette[(bits >> (2 * i)) & 3], 4);
	if (format == FORMAT_DXT3)
	{
		for (i = 0; i < 16; i++)
			out[i][3] = (unsigned char)(((block[i / 2] >> (4 * (i & 1))) & 15) * 17);
	}
	else if (format == FORMAT_DXT5)
	{
		unsigned char alpha[8];
		unsigned long long codes = 0;

		alpha[0] = block[0];
		alpha[1] = block[1];
		for (i = 2; i < 8; i++)
		{
			if (alpha[0] > alpha[1])
				alpha[i] = (unsigned char)(((8 - i) * alpha[0] + (i - 1) * alpha[1] + 3) / 7);
			else
				alpha[i] = i < 6 ? (unsigned char)(((6 - i) * alpha[0] + (i - 1) * alpha[1] + 2) / 5) : i == 6 ? 0 : 255;
		}
		for (i = 0; i < 6; i++)
			codes |= (unsigned long long)block[2 + i] << (8 * i);
		for (i = 0; i < 16; i++)
			out[i][3] = alpha[(codes >> (3 * i)) & 7];
	}
}

/* a 4 x 4 block of RGBA texels encoded: its colours between the block's least and most of each channel, each texel
the nearest of the four; DXT5's alpha the same between its least and most, eight steps */
static void dxt_block_encode(unsigned char texels[16][4], int format, unsigned char *out)
{
	unsigned char lo[4] = { 255, 255, 255, 255 }, hi[4] = { 0, 0, 0, 0 }, palette[4][3];
	unsigned short c0, c1;
	unsigned long bits = 0;
	int i, k;

	for (i = 0; i < 16; i++)
	{
		for (k = 0; k < 4; k++)
		{
			if (texels[i][k] < lo[k])
				lo[k] = texels[i][k];
			if (texels[i][k] > hi[k])
				hi[k] = texels[i][k];
		}
	}
	c0 = (unsigned short)(((hi[0] >> 3) << 11) | ((hi[1] >> 2) << 5) | (hi[2] >> 3));
	c1 = (unsigned short)(((lo[0] >> 3) << 11) | ((lo[1] >> 2) << 5) | (lo[2] >> 3));
	if (c0 < c1)
	{
		unsigned short swap = c0;

		c0 = c1;
		c1 = swap;
	}
	for (i = 0; i < 2; i++)
	{
		unsigned short c = i ? c1 : c0;

		palette[i][0] = (unsigned char)(((c >> 11) & 31) * 255 / 31);
		palette[i][1] = (unsigned char)(((c >> 5) & 63) * 255 / 63);
		palette[i][2] = (unsigned char)((c & 31) * 255 / 31);
	}
	for (k = 0; k < 3; k++)
	{
		palette[2][k] = (unsigned char)((2 * palette[0][k] + palette[1][k] + 1) / 3);
		palette[3][k] = (unsigned char)((palette[0][k] + 2 * palette[1][k] + 1) / 3);
	}
	/* (equal ends would read as DXT1's three-colour block: every texel the first) */
	for (i = 0; i < 16 && c0 != c1; i++)
	{
		long best = 0, best_error = 0x7FFFFFFF;

		for (k = 0; k < 4; k++)
		{
			long dr = texels[i][0] - palette[k][0], dg = texels[i][1] - palette[k][1], db = texels[i][2] - palette[k][2];
			long error = dr * dr + dg * dg + db * db;

			if (error < best_error)
				best = k, best_error = error;
		}
		bits |= (unsigned long)best << (2 * i);
	}
	if (format == FORMAT_DXT5)
	{
		unsigned char alpha[8];
		unsigned long long codes = 0;

		alpha[0] = hi[3];
		alpha[1] = lo[3];
		for (i = 2; i < 8; i++)
			alpha[i] = (unsigned char)(((8 - i) * alpha[0] + (i - 1) * alpha[1] + 3) / 7);
		for (i = 0; i < 16 && alpha[0] != alpha[1]; i++)
		{
			int best = 0, best_error = 256;

			for (k = 0; k < 8; k++)
			{
				int error = abs(texels[i][3] - alpha[k]);

				if (error < best_error)
					best = k, best_error = error;
			}
			codes |= (unsigned long long)best << (3 * i);
		}
		out[0] = alpha[0];
		out[1] = alpha[1];
		for (i = 0; i < 6; i++)
			out[2 + i] = (unsigned char)(codes >> (8 * i));
		out += 8;
	}
	out[0] = (unsigned char)c0, out[1] = (unsigned char)(c0 >> 8);
	out[2] = (unsigned char)c1, out[3] = (unsigned char)(c1 >> 8);
	out[4] = (unsigned char)bits, out[5] = (unsigned char)(bits >> 8), out[6] = (unsigned char)(bits >> 16), out[7] = (unsigned char)(bits >> 24);
}

static unsigned long side_kept(unsigned long side)
{
	unsigned long kept = 4;

	while (2 * kept <= side && 2 * kept <= TEXTURE_SIDE_MOST)
		kept *= 2;
	return kept;
}

/* the set's texture's top level read from an Xbox 360 map (its tiles, the optional page's when it has one), untiled
and decoded; made a bitmap of this engine's: each side the largest power of two within the level's and 256, each
texel the mean of the texels over it - their colours taken to light (the map's curve), averaged, and kept as the
light's root, so the renderer's program multiplies and takes no curve; the alpha as it is -, its mips halved the
same way down to 4 a side; DXT5 when a texel is not opaque, else DXT1. Worked in blocks of the console's memory,
let go at the end */
static boolean set_texture_read(struct h3_cache *cache, long texture, struct places_set *set)
{
	struct h3_cache_tag tag;
	struct h3_resource resource;
	unsigned char image[0x30];
	unsigned long images, list, tiled_size, linear_size, w, h, ow, oh, datum, block_bytes, x, y, total = 0, mw, mh, at;
	long image_count, list_count;
	int format, which, out_format = FORMAT_DXT1, levels = 0, c;
	unsigned char *tiled = NULL, *linear = NULL, *rgba = NULL, *made = NULL;
	void *copy = NULL, *probe;
	float *sums = NULL, light_of[256];
	unsigned short *counts = NULL;
	boolean done = FALSE;

	if (!places.x360 || !h3_cache_tag_get(cache, texture, &tag) || tag.group_tag != 'bitm' ||
		!h3_cache_block(cache, tag.address + 0x60, 0x30, &image_count, &images) || image_count < 1 ||
		!h3_cache_read(cache, images, 0x30, image) || !h3_cache_block(cache, tag.address + 0x8C, 8, &list_count, &list) || list_count < 1)
	{
		return FALSE;
	}
	w = le16(image + 4);
	h = le16(image + 6);
	format = le16(image + 0xC);
	set->texture_linear = image[0x15] == 3 || image[0x15] == 5;
	if ((format != FORMAT_DXT1 && format != FORMAT_DXT3 && format != FORMAT_DXT5) || w < 4 || h < 4 || w > 2048 || h > 2048 || (w & 3) || (h & 3))
	{
		platform_log("h3 decorators: set %s: its texture (format %d, %lu x %lu) is not one read here: not drawn", set->name, format, w, h);
		return FALSE;
	}
	datum = h3_cache_read32(cache, list);
	if (datum == 0xFFFFFFFFUL || !h3_cache_resource_get(cache, (long)(datum & 0xFFFF), &resource))
		return FALSE;
	block_bytes = format == FORMAT_DXT1 ? 8 : 16;
	tiled_size = h3x_tiled_extent(w / 4, h / 4, block_bytes);
	linear_size = dxt_bytes(format, w, h);
	which = resource.page[1] != NONE && tiled_size <= resource.size[1] ? 1 : resource.page[0] != NONE && tiled_size <= resource.size[0] ? 0 : -1;
	ow = side_kept(w);
	oh = side_kept(h);
	if (which < 0)
		goto finished;
	tiled = scratch_alloc(tiled_size, "h3 decorator texture tiles");
	linear = scratch_alloc(linear_size, "h3 decorator texture blocks");
	sums = scratch_alloc(ow * oh * 4 * sizeof(*sums), "h3 decorator texture sums");
	counts = scratch_alloc(ow * oh * sizeof(*counts), "h3 decorator texture counts");
	rgba = scratch_alloc(ow * oh * 4, "h3 decorator texture texels");
	if (!tiled || !linear || !sums || !counts || !rgba || !page_range_read(cache, resource.page[which], resource.offset[which], tiled_size, tiled) ||
		!h3x_untile(tiled, tiled_size, linear, w / 4, h / 4, block_bytes, 2))
	{
		goto finished;
	}
	memset(sums, 0, ow * oh * 4 * sizeof(*sums));
	memset(counts, 0, ow * oh * sizeof(*counts));
	/* (a stored colour byte as light: the 360's piecewise gamma curve - h3_foliage_gl.inc's lin -, or the byte itself
	for a map that holds light as it is) */
	for (c = 0; c < 256; c++)
	{
		float k = (float)c, slope = k < 64.0f ? 1.0f : k < 96.0f ? 2.0f : k < 192.0f ? 4.0f : 8.0f;
		float l = slope * k - (k < 64.0f ? 0.0f : k < 96.0f ? 64.0f : k < 192.0f ? 256.0f : 1024.0f);

		light_of[c] = set->texture_linear ? k / 255.0f : (l + l * slope / 1024.0f) / 1023.0f;
	}
	for (y = 0; y < h / 4; y++)
	{
		for (x = 0; x < w / 4; x++)
		{
			unsigned char texels[16][4];
			int i;

			dxt_block_decode(linear + (y * (w / 4) + x) * block_bytes, format, texels);
			for (i = 0; i < 16; i++)
			{
				unsigned long to = ((4 * y + (unsigned long)(i / 4)) * oh / h) * ow + (4 * x + (unsigned long)(i % 4)) * ow / w;

				for (c = 0; c < 3; c++)
					sums[4 * to + c] += light_of[texels[i][c]];
				sums[4 * to + 3] += texels[i][3];
				counts[to]++;
			}
		}
	}
	for (x = 0; x < ow * oh; x++)
	{
		float n = counts[x] ? (float)counts[x] : 1.0f;

		for (c = 0; c < 3; c++)
		{
			float root = 255.0f * sqrtf(sums[4 * x + c] / n);

			rgba[4 * x + c] = (unsigned char)(root >= 255.0f ? 255 : lrintf(root));
		}
		rgba[4 * x + 3] = (unsigned char)lrintf(sums[4 * x + 3] / n);
		if (rgba[4 * x + 3] < 250)
			out_format = FORMAT_DXT5;
	}
	for (mw = ow, mh = oh; ; mw /= 2, mh /= 2)
	{
		total += dxt_bytes(out_format, mw, mh);
		if (mw <= 4 || mh <= 4)
			break;
		levels++;
	}
	made = scratch_alloc(total, "h3 decorator texture made");
	if (!made)
		goto finished;
	for (mw = ow, mh = oh, at = 0; ; mw /= 2, mh /= 2)
	{
		for (y = 0; y < mh / 4; y++)
		{
			for (x = 0; x < mw / 4; x++)
			{
				unsigned char texels[16][4];
				int i;

				for (i = 0; i < 16; i++)
					memcpy(texels[i], rgba + 4 * ((4 * y + (unsigned long)(i / 4)) * mw + 4 * x + (unsigned long)(i % 4)), 4);
				dxt_block_encode(texels, out_format, made + at);
				at += out_format == FORMAT_DXT1 ? 8 : 16;
			}
		}
		if (mw <= 4 || mh <= 4)
			break;
		/* (the next level in place: each texel its four's mean) */
		for (y = 0; y < mh / 2; y++)
		{
			for (x = 0; x < mw / 2; x++)
			{
				unsigned char const *a = rgba + 4 * (2 * y * mw + 2 * x), *b = a + 4 * mw;

				for (c = 0; c < 3; c++)
					rgba[4 * (y * (mw / 2) + x) + c] = (unsigned char)lrintf(sqrtf(((float)a[c] * a[c] + (float)a[4 + c] * a[4 + c] + (float)b[c] * b[c] +
						(float)b[4 + c] * b[4 + c]) / 4.0f));
				rgba[4 * (y * (mw / 2) + x) + 3] = (unsigned char)((a[3] + a[7] + b[3] + b[7] + 2) / 4);
			}
		}
	}
	places.texture_bytes += total;
	memset(&set->bitmap, 0, sizeof(set->bitmap));
	set->bitmap.signature = 'bitm';
	set->bitmap.width = (short)ow;
	set->bitmap.height = (short)oh;
	set->bitmap.depth = 1;
	set->bitmap.type = BITMAP_TYPE_2D;
	set->bitmap.format = (short)out_format;
	set->bitmap.flags = (unsigned short)(FLAG(BITMAP_POWER_OF_TWO_BIT) | FLAG(BITMAP_COMPRESSED_BIT) | FLAG(BITMAP_ALLOCATED_BIT));
	set->bitmap.mipmap_count = (short)levels;
	set->bitmap.pixels_size = (long)total;
	set->bitmap.tag_index = NONE;
	set->bitmap.cache_block_index = NONE;
	set->bitmap.hardware_format = XBOX_NULL;
	set->source_width = (short)w;
	set->source_height = (short)h;
	/* (the renderer's texture holds the blocks from here on, in the game's heap - a Halo 3 level leaves the Vita's
	about 1 MB: no texture is made unless the heap has twice its bytes and TEXTURE_HEAP_SPARE to spare, so a full
	heap leaves a set undrawn and never halts the game. The pixels' Xbox address is a copy's while they are handed
	over: h2_heap.h) */
	probe = h2_heap_malloc(2 * total + TEXTURE_HEAP_SPARE);
	if (!probe)
	{
		platform_log("h3 decorators: set %s: the game's heap has no %lu KB to spare for its texture: not drawn", set->name,
			(2 * total + TEXTURE_HEAP_SPARE) / 1024);
		goto finished;
	}
	h2_heap_free(probe);
	set->bitmap.base_address = h2_heap_address_for(made, total, &copy);
	if (set->bitmap.base_address && rasterizer_bitmap_new(&set->bitmap) && set->bitmap.hardware_format)
	{
		rasterizer_bitmap_changed(&set->bitmap);
		set->bitmap_made = TRUE;
		done = TRUE;
	}
	else
		set->bitmap.hardware_format = XBOX_NULL;
	set->bitmap.base_address = XBOX_NULL;
	h2_heap_free(copy);
finished:
	scratch_free(made);
	scratch_free(tiled);
	scratch_free(linear);
	scratch_free(sums);
	scratch_free(counts);
	scratch_free(rgba);
	h3_resource_free(&resource);
	return done;
}

/* ---------- the level */

/* the structure BSP's decorator sets, groups and placements read (FALSE: none, or the map is not one read here) */
static boolean places_read(struct h3_cache *cache)
{
	static struct buffer_place buffers[MAXIMUM_BUFFERS];
	static unsigned long buffer_at[MAXIMUM_BUFFERS];
	static unsigned char wanted[MAXIMUM_BUFFERS];
	struct h3_cache_tag tag;
	struct h3_resource resource;
	long sbsp = h3_cache_find_tag(cache, 'sbsp', NULL), i, j, set_count, cluster_count, buffer_count = 0, bsp_count = 0, group_room = 0;
	unsigned long sets, clusters, datum, placement_bytes = 0;
	short set_of[128];
	struct mesh_vertex *vertices = NULL;
	unsigned short *indices = NULL;
	unsigned char *bytes = NULL;
	long vertex_count = 0, index_count = 0;
	boolean textures = halo_h3_decorator_batch_draw != NULL, have_resource = FALSE, read = FALSE;
	int pass;

	for (i = 0; i < h3_cache_tag_count(cache); i++)
		bsp_count += h3_cache_tag_get(cache, i, &tag) && tag.group_tag == 'sbsp';
	if (sbsp == NONE || bsp_count != 1 || !h3_cache_tag_get(cache, sbsp, &tag) || !tag.address)
	{
		platform_log("h3 decorators: %s: %ld structure BSPs: only a level of one is read here", h3_cache_name(cache), bsp_count);
		return FALSE;
	}
	places.x360 = h3_cache_is_x360(cache);
	if (!h3_cache_block(cache, tag.address + SBSP_DECORATOR_SETS, 0x10, &set_count, &sets) || set_count < 1 ||
		!h3_cache_block(cache, tag.address + SBSP_CLUSTERS, CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return FALSE;
	}
	vertices = scratch_alloc(MESH_VERTICES_MOST * sizeof(*vertices), "h3 decorator meshes read");
	indices = scratch_alloc(MESH_INDICES_MOST * sizeof(*indices), "h3 decorator mesh indices read");
	if (!vertices || !indices)
		goto done;
	memset(set_of, 0xFF, sizeof(set_of));
	for (i = 0; i < set_count && i < 128 && places.set_count < H3_DECORATOR_PLACES_SETS; i++)
	{
		long set_tag = h3_cache_reference(cache, sets + 0x10 * (unsigned long)i), model, texture;
		struct h3_cache_tag st;
		struct places_set *set = &places.sets[places.set_count];
		unsigned char const *fields;
		char const *name, *slash;
		int k;

		if (!h3_cache_tag_get(cache, set_tag, &st) || !st.address)
			continue;
		model = h3_cache_reference(cache, st.address);
		texture = h3_cache_reference(cache, st.address + 0x20);
		if (model == NONE || texture == NONE)
			continue;
		memset(set, 0, sizeof(*set));
		name = h3_cache_tag_name(cache, set_tag);
		slash = strrchr(name, '\\');
		snprintf(set->name, sizeof(set->name), "%s", slash ? slash + 1 : name);
		/* (the set's own fields: 0x30 bit 0 two-sided, 0x31 the render shader, 0x54 / 0x58 shaded dark / bright, 0x64 /
		0x68 start / end fade; the values h3_foliage_make.inc stands in where they do not read) */
		set->two_sided = TRUE;
		set->shader = 1;
		set->fade_start = 13.0f;
		set->fade_end = 15.0f;
		set->shaded_dark = 0.3f;
		set->shaded_bright = 1.3f;
		fields = h3_cache_at(cache, st.address, SET_FIELDS);
		if (fields)
		{
			float start = lef(fields + 0x64), end = lef(fields + 0x68);

			set->two_sided = (fields[0x30] & 1) != 0;
			set->shader = fields[0x31] <= SHADER_SHADED ? fields[0x31] : 1;
			if (start >= 0.0f && end > start && end < 2000.0f)
				set->fade_start = start, set->fade_end = end;
			set->shaded_dark = lef(fields + 0x54);
			set->shaded_bright = lef(fields + 0x58);
		}
		set->cutoff = 1.274f * set->fade_end;
		for (k = 0; k < 128; k++)
		{
			float shade = set->shader == SHADER_SHADED ? set->shaded_dark + set->shaded_bright * (float)k / 127.0f : 1.0f;

			set->shade_root[k] = sqrtf(shade > 0.0f ? shade : 0.0f);
		}
		if (!set_mesh_read(cache, model, set, vertices, &vertex_count, indices, &index_count))
			continue;
		if (textures && !set_texture_read(cache, texture, set))
			platform_log("h3 decorators: set %s: no texture: not drawn", set->name);
		set_of[i] = (short)places.set_count++;
	}
	if (!places.set_count)
		goto done;
	datum = h3_cache_read32(cache, tag.address + SBSP_DECORATOR_RESOURCE);
	if (datum == 0xFFFFFFFFUL || !h3_cache_resource_get(cache, (long)(datum & 0xFFFF), &resource))
		goto done;
	have_resource = TRUE;
	buffer_count = buffers_find(&resource, buffers, MAXIMUM_BUFFERS);
	memset(wanted, 0, sizeof(wanted));
	/* the groups: counted and the placement buffers they name marked, then kept - the buffers read whole as the map
	has them, one after another in one block */
	for (pass = 0; pass < 2; pass++)
	{
		if (pass)
		{
			if (!group_room)
				goto done;
			places.groups = places_alloc((unsigned long)group_room * sizeof(*places.groups), "h3 decorator groups");
			bytes = places_alloc(placement_bytes ? placement_bytes : 1, "h3 decorator placements");
			if (!places.groups || !bytes)
				goto done;
			for (i = 0; i < buffer_count; i++)
			{
				if (!wanted[i])
					continue;
				if (!page_range_read(cache, resource.page[0], resource.offset[0] + buffers[i].offset, buffers[i].size, bytes + buffer_at[i]))
					goto done;
				if (places.x360)
					h3x_swap_vertices(buffers[i].declaration, buffers[i].stride, bytes + buffer_at[i], buffers[i].size);
			}
		}
		for (i = 0; i < cluster_count; i++)
		{
			long group_count;
			unsigned long groups;

			if (!h3_cache_block(cache, clusters + CLUSTER_SIZE * (unsigned long)i + CLUSTER_DECORATOR_GROUPS, GROUP_SIZE, &group_count, &groups))
				continue;
			for (j = 0; j < group_count; j++)
			{
				unsigned char e[GROUP_SIZE];
				struct places_group *group;
				struct buffer_place const *b;
				unsigned long first, count;
				int k;

				if (!h3_cache_read(cache, groups + GROUP_SIZE * (unsigned long)j, GROUP_SIZE, e) || e[3] >= buffer_count || e[2] >= 128 ||
					set_of[e[2]] < 0)
				{
					continue;
				}
				b = &buffers[e[3]];
				count = le16(e);
				first = le32(e + 4);
				if (b->declaration < 0 || b->stride != PLACEMENT_SIZE || !count || first > b->size || count * PLACEMENT_SIZE > b->size - first)
					continue;
				if (!pass)
				{
					if (!wanted[e[3]])
					{
						wanted[e[3]] = 1;
						buffer_at[e[3]] = placement_bytes;
						placement_bytes += b->size;
					}
					group_room++;
					continue;
				}
				if (places.group_count >= group_room)
					break;
				group = &places.groups[places.group_count++];
				memset(group, 0, sizeof(*group));
				group->set = set_of[e[2]];
				group->count = (unsigned short)count;
				group->placements = bytes + buffer_at[e[3]] + first;
				for (k = 0; k < 3; k++)
				{
					group->minimum[k] = lef(e + 8 + 4 * k);
					group->step[k] = lef(e + 0x18 + 4 * k);
				}
				places.sets[group->set].placements += (long)count;
				places.placement_count += (long)count;
			}
		}
	}
	places.placement_bytes = placement_bytes;
	places.vertices = places_alloc((unsigned long)(vertex_count ? vertex_count : 1) * sizeof(*vertices), "h3 decorator meshes");
	places.indices = places_alloc((unsigned long)(index_count ? index_count : 1) * sizeof(*indices), "h3 decorator mesh indices");
	places.order = places_alloc((unsigned long)(places.group_count + 1) * sizeof(*places.order), "h3 decorator order");
	places.order_distance = places_alloc((unsigned long)(places.group_count + 1) * sizeof(*places.order_distance), "h3 decorator order");
	if (!places.vertices || !places.indices || !places.order || !places.order_distance)
		goto done;
	memcpy(places.vertices, vertices, (size_t)vertex_count * sizeof(*vertices));
	memcpy(places.indices, indices, (size_t)index_count * sizeof(*indices));
	places.vertex_count = vertex_count;
	places.index_count = index_count;
	read = places.group_count > 0;
done:
	scratch_free(vertices);
	scratch_free(indices);
	if (have_resource)
		h3_resource_free(&resource);
	return read;
}

/* a placement's 16 bytes decoded (the layout h3_foliage_make.inc measured; a 360 map's as h3x_swap_vertices leaves
them): its position three 16-bit steps from the group's minimum, its variant, its quaternion (not of unit length:
twice its squared length is the placement's size), its light's three bytes and their shared exponent */
struct placement
{
	float position[3];
	int variant;
	float q[4];
	float size;
	float light[3];
};

static void placement_decode(unsigned char const *x, struct places_group const *group, struct placement *p)
{
	boolean x360 = places.x360;
	float scale = light_scale[x[15]], length = 0.0f;
	int c;

	p->position[0] = group->minimum[0] + le16(x + (x360 ? 2 : 0)) * group->step[0];
	p->position[1] = group->minimum[1] + le16(x + (x360 ? 0 : 2)) * group->step[1];
	p->position[2] = group->minimum[2] + le16(x + (x360 ? 6 : 4)) * group->step[2];
	p->variant = x[x360 ? 5 : 7];
	for (c = 0; c < 4; c++)
	{
		p->q[c] = x360 ? (signed char)x[8 + c] / 127.0f : (x[8 + c] - 127.5f) / 127.5f;
		length += p->q[c] * p->q[c];
	}
	p->size = 2.0f * length;
	length = sqrtf(length);
	if (length < 0.01f)
	{
		p->q[0] = p->q[1] = p->q[2] = 0.0f;
		p->q[3] = 1.0f;
		p->size = 0.0f;
	}
	else
	{
		for (c = 0; c < 4; c++)
			p->q[c] /= length;
	}
	for (c = 0; c < 3; c++)
		p->light[c] = x[12 + c] * scale;
}

/* each group's bounds (its placements' box and the largest mesh's reach) and what was read, logged */
static void places_bounds(void)
{
	long g, n;
	int k;

	for (k = 0; k < 256; k++)
		light_scale[k] = exp2f((k - 127) / 4.0f) / 255.0f;
	for (g = 0; g < places.group_count; g++)
	{
		struct places_group *group = &places.groups[g];
		float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, most = 0.0f;

		for (n = 0; n < group->count; n++)
		{
			struct placement p;

			placement_decode(group->placements + PLACEMENT_SIZE * n, group, &p);
			for (k = 0; k < 3; k++)
			{
				if (p.position[k] < lo[k])
					lo[k] = p.position[k];
				if (p.position[k] > hi[k])
					hi[k] = p.position[k];
			}
			if (p.size > most)
				most = p.size;
		}
		for (k = 0; k < 3; k++)
			group->centre[k] = 0.5f * (lo[k] + hi[k]);
		group->radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])) +
			places.sets[group->set].mesh_radius * most;
	}
}

static void places_report(char const *name, unsigned long long us)
{
	unsigned long long vertices_all = 0, triangles_all = 0;
	int s, v;

	for (s = 0; s < places.set_count; s++)
	{
		struct places_set const *set = &places.sets[s];
		long vertices = 0, triangles = 0;

		for (v = 0; v < set->variant_count; v++)
		{
			vertices += set->vertex_count[v];
			triangles += set->index_count[v] / 3;
		}
		/* (every placement drawn, its variants taken as equally often used) */
		vertices_all += (unsigned long long)set->placements * (unsigned long long)vertices / (unsigned long long)set->variant_count;
		triangles_all += (unsigned long long)set->placements * (unsigned long long)triangles / (unsigned long long)set->variant_count;
		if (places_logging())
		{
			platform_log("h3 decorators: set %d %s: %d variants (%ld vertices, %ld triangles), %ld placements, fade %.1f..%.1f, %s, shader %d, "
				"texture %s", s, set->name, set->variant_count, vertices, triangles, set->placements, set->fade_start, set->fade_end,
				set->two_sided ? "two-sided" : "one-sided", set->shader, set->bitmap_made ? set->bitmap.format == FORMAT_DXT1 ? "DXT1" : "DXT5" : "none");
			if (set->bitmap_made)
				platform_log("h3 decorators: set %d %s: texture %d x %d (the map's %d x %d), %d mips, %ld bytes%s", s, set->name, (int)set->bitmap.width,
					(int)set->bitmap.height, (int)set->source_width, (int)set->source_height, (int)set->bitmap.mipmap_count, set->bitmap.pixels_size,
					set->texture_linear ? ", linear" : "");
		}
	}
	platform_log("h3 decorators: %s: %d sets, %ld groups, %ld placements read from the map in %.0f ms; kept %lu KB in %d blocks (placement buffers "
		"%lu KB, groups %lu KB, meshes %lu KB: %ld vertices, %ld indices; textures %lu KB); all drawn would be %llu vertices, %llu triangles", name,
		places.set_count, places.group_count, places.placement_count, us / 1e3, places.kept_bytes / 1024, places.block_count,
		places.placement_bytes / 1024, (unsigned long)places.group_count * (unsigned long)sizeof(struct places_group) / 1024,
		((unsigned long)places.vertex_count * (unsigned long)sizeof(struct mesh_vertex) + (unsigned long)places.index_count * 2) / 1024, places.vertex_count,
		places.index_count, places.texture_bytes / 1024, vertices_all, triangles_all);
}

/* the level's decorators, read the first time it is asked for after the level changed */
static boolean places_level(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	unsigned long long began;

	if (places.tried && places.scenario_index == global_scenario_index && places.generation == halo_map_generation)
		return places.loaded;
	places_discard();
	places.tried = TRUE;
	places.scenario_index = global_scenario_index;
	places.generation = halo_map_generation;
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || h3_level_direct_odst())
		return FALSE;
	began = vita_host_time_us();
	why[0] = 0;
	cache = h3_cache_open(h3_maps_directory_of(scenario + 3), scenario + 3, why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 decorators: %s: %s: none drawn", scenario + 3, why);
		return FALSE;
	}
	places.loaded = places_read(cache);
	h3_cache_close(cache);
	if (places.loaded)
	{
		places_bounds();
		places_report(scenario + 3, vita_host_time_us() - began);
	}
	else
	{
		/* (what was kept of a level not read through is let go; the level stays tried) */
		long scenario_index = places.scenario_index;
		unsigned long generation = places.generation;

		places_discard();
		places.tried = TRUE;
		places.scenario_index = scenario_index;
		places.generation = generation;
	}
	return places.loaded;
}

/* ---------- the frame */

static int root_byte(float value)
{
	/* (half the root, clamped: a light up to 4 keeps its value) */
	long byte = lrintf(127.5f * sqrtf(value > 0.0f ? value : 0.0f));

	return byte > 255 ? 255 : (int)byte;
}

/* the view's decorators into the frame's memory: FALSE none */
static boolean places_gather(float const camera[3], float planes[6][4], float const sun[3], float exposure, long budget,
	struct h3_decorator_batch_frame *frame)
{
	struct h3_decorator_vertex *out_vertices;
	unsigned short *out_indices;
	long visible = 0, g, i, vertex_count = 0, index_count = 0, wanted = 0, drawn = 0, index_budget;
	int s, batch_count = 0;
	boolean full = FALSE;
	unsigned long long began = vita_host_time_us();

	/* the groups the planes and their set's cut-off leave, nearest first */
	for (g = 0; g < places.group_count; g++)
	{
		struct places_group const *group = &places.groups[g];
		float dx = group->centre[0] - camera[0], dy = group->centre[1] - camera[1], dz = group->centre[2] - camera[2];
		float distance = sqrtf(dx * dx + dy * dy + dz * dz) - group->radius;
		boolean inside = distance <= places.sets[group->set].cutoff && (places.sets[group->set].bitmap_made || !halo_h3_decorator_batch_draw);
		int p;

		for (p = 0; p < 6 && inside; p++)
			inside = planes[p][0] * group->centre[0] + planes[p][1] * group->centre[1] + planes[p][2] * group->centre[2] + planes[p][3] >= -group->radius;
		if (!inside)
			continue;
		for (i = visible; i > 0 && places.order_distance[i - 1] > distance; i--)
		{
			places.order[i] = places.order[i - 1];
			places.order_distance[i] = places.order_distance[i - 1];
		}
		places.order[i] = g;
		places.order_distance[i] = distance;
		visible++;
	}
	if (!visible)
		return FALSE;
	/* (an index budget of the vertices': the meshes are strips, about three indices a vertex) */
	index_budget = 3 * budget;
	if (!(halo_h3_decorator_batch_draw ? halo_h3_decorator_batch_memory : dry_memory)(budget, index_budget, &out_vertices, &out_indices))
		return FALSE;
	/* a batch a set: the sets one after another, so each set's triangles are one run of the indices */
	for (s = 0; s < places.set_count; s++)
	{
		struct places_set const *set = &places.sets[s];
		long first_index = index_count;

		for (i = 0; i < visible; i++)
		{
			struct places_group const *group = &places.groups[places.order[i]];
			long n;

			if (group->set != s)
				continue;
			for (n = 0; n < group->count; n++)
			{
				struct placement p;
				struct mesh_vertex const *mesh;
				unsigned short const *mesh_indices;
				float dx, dy, dz, d, fade, m[3][3], local_sun[3], reach;
				float xx, yy, zz, xy, xz, yz, wx, wy, wz;
				long count, indices, k;
				int v, c, base[3], fade_byte, plane;
				boolean inside = TRUE;

				placement_decode(group->placements + PLACEMENT_SIZE * n, group, &p);
				dx = p.position[0] - camera[0], dy = p.position[1] - camera[1], dz = p.position[2] - camera[2];
				d = sqrtf(dx * dx + dy * dy + dz * dz);
				/* (the desktop program's fade: 0.3 or under is not drawn) */
				fade = 0.3f + 0.7f * (set->fade_end - d / 1.274f) / (set->fade_end - set->fade_start > 0.001f ? set->fade_end - set->fade_start : 0.001f);
				if (fade <= 0.3f || p.size <= 0.0f)
					continue;
				reach = set->mesh_radius * p.size;
				for (plane = 0; plane < 6 && inside; plane++)
					inside = planes[plane][0] * p.position[0] + planes[plane][1] * p.position[1] + planes[plane][2] * p.position[2] + planes[plane][3] >= -reach;
				if (!inside)
					continue;
				wanted++;
				v = p.variant % set->variant_count;
				count = set->vertex_count[v];
				indices = set->index_count[v];
				if (full || vertex_count + count > budget || index_count + indices > index_budget)
				{
					full = TRUE;
					continue;
				}
				drawn++;
				fade_byte = fade >= 1.0f ? 255 : (int)lrintf(255.0f * fade);
				/* (the placement's turn and size as a matrix; the sun in the mesh's own axes) */
				xx = p.q[0] * p.q[0], yy = p.q[1] * p.q[1], zz = p.q[2] * p.q[2];
				xy = p.q[0] * p.q[1], xz = p.q[0] * p.q[2], yz = p.q[1] * p.q[2];
				wx = p.q[3] * p.q[0], wy = p.q[3] * p.q[1], wz = p.q[3] * p.q[2];
				m[0][0] = 1.0f - 2.0f * (yy + zz), m[0][1] = 2.0f * (xy - wz), m[0][2] = 2.0f * (xz + wy);
				m[1][0] = 2.0f * (xy + wz), m[1][1] = 1.0f - 2.0f * (xx + zz), m[1][2] = 2.0f * (yz - wx);
				m[2][0] = 2.0f * (xz - wy), m[2][1] = 2.0f * (yz + wx), m[2][2] = 1.0f - 2.0f * (xx + yy);
				for (c = 0; c < 3; c++)
				{
					local_sun[c] = m[0][c] * sun[0] + m[1][c] * sun[1] + m[2][c] * sun[2];
					base[c] = root_byte(p.light[c] * exposure);
				}
				for (c = 0; c < 3; c++)
					m[c][0] *= p.size, m[c][1] *= p.size, m[c][2] *= p.size;
				mesh = places.vertices + set->vertex_first[v];
				for (k = 0; k < count; k++)
				{
					struct mesh_vertex const *in = &mesh[k];
					struct h3_decorator_vertex *out = &out_vertices[vertex_count + k];

					out->position[0] = p.position[0] + m[0][0] * in->position[0] + m[0][1] * in->position[1] + m[0][2] * in->position[2];
					out->position[1] = p.position[1] + m[1][0] * in->position[0] + m[1][1] * in->position[1] + m[1][2] * in->position[2];
					out->position[2] = p.position[2] + m[2][0] * in->position[0] + m[2][1] * in->position[1] + m[2][2] * in->position[2];
					if (set->shader == SHADER_SHADED)
					{
						float cosine = local_sun[0] * in->direction[0] + local_sun[1] * in->direction[1] + local_sun[2] * in->direction[2];
						float root = set->shade_root[cosine <= 0.0f ? 0 : cosine >= 127.0f ? 127 : (int)cosine];

						for (c = 0; c < 3; c++)
						{
							int byte = (int)(base[c] * root);

							out->colour[c] = (unsigned char)(byte > 255 ? 255 : byte);
						}
					}
					else
					{
						out->colour[0] = (unsigned char)base[0];
						out->colour[1] = (unsigned char)base[1];
						out->colour[2] = (unsigned char)base[2];
					}
					out->colour[3] = (unsigned char)fade_byte;
					out->coordinate[0] = in->coordinate[0];
					out->coordinate[1] = in->coordinate[1];
				}
				mesh_indices = places.indices + set->index_first[v];
				for (k = 0; k < indices; k++)
					out_indices[index_count + k] = (unsigned short)(vertex_count + mesh_indices[k]);
				vertex_count += count;
				index_count += indices;
			}
		}
		if (index_count > first_index)
		{
			places.batches[batch_count].set = s;
			places.batches[batch_count].first_index = first_index;
			places.batches[batch_count].index_count = index_count - first_index;
			batch_count++;
		}
		places.batch_sets[s].texture = set->bitmap_made && set->bitmap.hardware_format ? XBOX_POINTER(void, set->bitmap.hardware_format) : NULL;
		places.batch_sets[s].two_sided = set->two_sided;
	}
	frame->vertices = out_vertices;
	frame->vertex_count = vertex_count;
	frame->indices = out_indices;
	frame->index_count = index_count;
	frame->batch_count = batch_count;
	frame->batches = places.batches;
	frame->sets = places.batch_sets;
	frame->set_count = places.set_count;
	if (places_logging())
	{
		double now = vita_host_time_us() / 1e6;

		places.sum_groups += visible;
		places.sum_wanted += wanted;
		places.sum_drawn += drawn;
		places.sum_vertices += vertex_count;
		places.sum_triangles += index_count / 3;
		places.sum_us += (double)(vita_host_time_us() - began);
		places.log_frames++;
		if (now - places.log_time >= 1.0)
		{
			platform_log("h3 decorators: a frame %.0f groups, %.0f placements in view and fade, %.0f drawn (budget %ld vertices), %.0f vertices, "
				"%.0f triangles, %d batches (%ld frames), CPU %.3f ms", places.sum_groups / places.log_frames, places.sum_wanted / places.log_frames,
				places.sum_drawn / places.log_frames, budget, places.sum_vertices / places.log_frames, places.sum_triangles / places.log_frames,
				batch_count, places.log_frames, places.sum_us / places.log_frames / 1e3);
			places.log_time = now;
			places.log_frames = 0;
			places.sum_groups = places.sum_wanted = places.sum_drawn = places.sum_vertices = places.sum_triangles = places.sum_us = 0.0;
		}
	}
	return batch_count > 0;
}

void h3_decorator_batch_render(int primary)
{
	struct render_frustum const *frustum = &global_window_parameters.frustum;
	struct h3_decorator_batch_frame frame;
	struct h3_frame_level const *level;
	float planes[6][4], camera[3], sun[3] = { 0.0f, 0.0f, 1.0f }, m[4][4], exposure;
	static long budget = -1;
	int column, row, k, r;

	if (!primary || !h3_decorator_batch_enabled() || !halo3_mode_active() || !frustum->projection_valid || !places_level())
		return;
	if (budget < 0)
	{
		budget = setting_int("HALO_H3_DECORATOR_BATCH_VERTICES", H3_DECORATOR_BATCH_VERTICES);
		budget = budget < 256 ? 256 : budget > H3_DECORATOR_BATCH_VERTICES_MOST ? H3_DECORATOR_BATCH_VERTICES_MOST : budget;
	}
	memset(&frame, 0, sizeof(frame));
	/* (the matrix and planes as h3_foliage.c makes them for the desktop's draw: D3D clip = M p) */
	for (column = 0; column < 4; column++)
	{
		for (row = 0; row < 4; row++)
		{
			real const *n = frustum->world_to_view.n[row];
			real value = n[0] * frustum->projection_matrix[0][column] + n[1] * frustum->projection_matrix[1][column] +
				n[2] * frustum->projection_matrix[2][column];

			if (row == 3)
				value += frustum->projection_matrix[3][column];
			frame.world_to_clip[column * 4 + row] = value;
		}
	}
	for (r = 0; r < 4; r++)
		for (k = 0; k < 4; k++)
			m[r][k] = frame.world_to_clip[r * 4 + k];
	for (k = 0; k < 4; k++)
	{
		planes[0][k] = m[3][k] + m[0][k];
		planes[1][k] = m[3][k] - m[0][k];
		planes[2][k] = m[3][k] + m[1][k];
		planes[3][k] = m[3][k] - m[1][k];
		planes[4][k] = m[2][k];
		planes[5][k] = m[3][k] - m[2][k];
	}
	for (r = 0; r < 6; r++)
	{
		float length = sqrtf(planes[r][0] * planes[r][0] + planes[r][1] * planes[r][1] + planes[r][2] * planes[r][2]);

		if (length > 1e-6f)
			for (k = 0; k < 4; k++)
				planes[r][k] /= length;
	}
	camera[0] = global_window_parameters.camera.position.x;
	camera[1] = global_window_parameters.camera.position.y;
	camera[2] = global_window_parameters.camera.position.z;
	level = h3_frame_level();
	if (level && level->valid && (level->level.sun[0] != 0.0f || level->level.sun[1] != 0.0f || level->level.sun[2] != 0.0f))
	{
		float length = sqrtf(level->level.sun[0] * level->level.sun[0] + level->level.sun[1] * level->level.sun[1] +
			level->level.sun[2] * level->level.sun[2]);

		for (k = 0; k < 3; k++)
			sun[k] = level->level.sun[k] / length;
	}
	exposure = level && level->valid && level->bake_exposure > 0.0f ? level->bake_exposure : 1.0f;
	if (places_gather(camera, planes, sun, exposure, budget, &frame) && halo_h3_decorator_batch_draw)
		halo_h3_decorator_batch_draw(&frame);
}
