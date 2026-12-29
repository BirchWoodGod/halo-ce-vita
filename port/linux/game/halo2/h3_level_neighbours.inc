/* h3_level_neighbours.inc: a Halo 3 mission's neighbouring structure BSPs
drawn, included by h3_level.c before level_gather.

Halo 3 draws every structure BSP its zone set loads: at 120's start the
Dawn's wreck (BSP 1) and the snow slope outside its cave mouth (BSP 0, 2)
are on screen together. This engine has one structure BSP at a time (a
part, h3_level_parts.inc), so outside the made one there was only the sky.

Now a part's make also reads the BSPs that a zone set of the mission loads
with it (level_zone_masks, level_clusters_read's), nearest first, and adds
their clusters' render geometry to the made BSP's own - render only: no
collision, no instanced geometry, no objects (the player walks into the
next part as before, and that part then draws this one). The engine
draws a cluster's surfaces when its portals let the eye see that cluster
(the eye's own cluster whole), so each triangle goes in the made BSP's
cluster that looks out on it: the nearest relative to its size - the
distance to its bounds over its diagonal -, an open cluster before a
small doorway's beside it. (Tried and dropped: the nearest by bounds
alone - 120's slope went to the cave's back-door clusters, never seen
from the cave -, and the clusters on the seams the BSPs share - on 120
the seams are not at the cave mouth.)

The light: the neighbour's own lightprobe texture is read (as the made
BSP's is) and each mesh part of its clusters gets one light: the mean of
Halo 3's light (ravi_light) at its vertices' lightmap coordinates and
normals, a 4 x 4 patch on the atlas (light_pending: the bake's exposure
applies). Then the textures are let go.

Bounded by what is left of the level's vertex and surface budgets after
its own geometry, and by HALO_H3_NEIGHBOUR_VERTICES (300000). A neighbour
whose bounds and the made BSP's overlap for more than half of each one's
volume is another version of the same place (a cutscene's, a later
state's) and is left out.

HALO_H3_NEIGHBOURS=n       at most n neighbouring BSPs (3; 0 none, as before)
HALO_H3_NEIGHBOUR_VERTICES at most this many vertices of theirs (300000)
HALO_H3_NEIGHBOUR_LIGHT=0  their light the neutral patch (their lightprobe textures not read)
HALO_H3_NEIGHBOUR_ALL=1    the other versions of the place too (a test)
HALO_H3_NEIGHBOUR_CLUSTER  a test: 1 all in the largest cluster, 2 all in the start's
HALO_H3_NEIGHBOUR_DEBUG=1  the BSPs' bounds and each made cluster's share */

enum { NEIGHBOURS_MAXIMUM = 6 };

struct neighbour
{
	long bsp;                        /* the map's nth structure BSP */
	unsigned long sbsp, lbsp;
	float bounds[6];
	float distance;                  /* (to the made BSP's bounds) */
	struct geometry geometry;
	boolean open;
	long material_count;
	short *material_shader;
	long cluster_count;
	unsigned long clusters;
	long probe_side;
	float ranges[5];
	unsigned char *lightprobe_slices, *intensity_slices;
};

static struct neighbour neighbours_made[2][NEIGHBOURS_MAXIMUM];   /* (the game thread's make, the parts worker's) */
static long neighbours_made_count[2];

#define NEIGHBOURS (neighbours_made[make_part.active ? 1 : 0])
#define NEIGHBOUR_COUNT (neighbours_made_count[make_part.active ? 1 : 0])

H3_ALIGN static void neighbours_close(void)
{
	long i;

	for (i = 0; i < NEIGHBOUR_COUNT; i++)
	{
		struct neighbour *n = &NEIGHBOURS[i];

		if (n->open)
			geometry_close(&n->geometry);
		free(n->material_shader);
		free(n->lightprobe_slices);
		free(n->intensity_slices);
	}
	memset(NEIGHBOURS, 0, sizeof(NEIGHBOURS));
	NEIGHBOUR_COUNT = 0;
}

/* the address of the map's nth tag of a group (0 none) */
H3_ALIGN static unsigned long nth_tag_address(struct h3_cache *cache, unsigned long group, long nth, long *index)
{
	long i, n = 0;

	for (i = 0; i < h3_cache_tag_count(cache); i++)
	{
		struct h3_cache_tag t;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != group)
			continue;
		if (n++ == nth)
		{
			if (index)
				*index = i;
			return t.address;
		}
	}
	return 0;
}

H3_ALIGN static int neighbour_distance_compare(void const *a, void const *b)
{
	float x = ((struct neighbour const *)a)->distance, y = ((struct neighbour const *)b)->distance;

	return x < y ? -1 : x > y;
}

/* (level_read, after the made BSP's materials) the neighbours found, their
materials' shaders asked for, their clusters' buffers and their lightprobe
textures requested */
H3_ALIGN static void neighbours_read(struct build *build, struct h3_page_request **requests, long *request_count, long *request_capacity)
{
	struct h3_cache *cache = build->cache;
	long wanted = getenv("HALO_H3_NEIGHBOURS") ? atol(getenv("HALO_H3_NEIGHBOURS")) : 3;
	boolean light = !(getenv("HALO_H3_NEIGHBOUR_LIGHT") && !atoi(getenv("HALO_H3_NEIGHBOUR_LIGHT")));
	long made = NONE, i, j, found = 0;
	unsigned long mask = 0;
	float own[6], own_volume = 1.0f;
	struct neighbour candidates[32];
	unsigned char const *b;

	neighbours_close();
	/* (Halo 3: ODST's files too - its zone sets read where they are, level_clusters_read: ONI Alpha Site's start
	is on a bridge whose deck is the next BSP's, drawn now. HALO_ODST_NEIGHBOURS=0: none, as before) */
	if (wanted <= 0 || (h3_odst && getenv("HALO_ODST_NEIGHBOURS") && !atoi(getenv("HALO_ODST_NEIGHBOURS"))) || !level_zone_mask_count)
		return;
	if (wanted > NEIGHBOURS_MAXIMUM)
		wanted = NEIGHBOURS_MAXIMUM;
	for (i = 0; i < 32; i++)
	{
		unsigned long a = nth_tag_address(cache, 'sbsp', i, NULL);

		if (!a)
			break;
		if (a == build->sbsp)
		{
			made = i;
			break;
		}
	}
	if (made == NONE || made >= 32 || !(b = h3_cache_at(cache, build->sbsp + H3_SBSP_WORLD_BOUNDS, 24)))
		return;
	memcpy(own, b, sizeof(own));
	for (i = 0; i < 3; i++)
		own_volume *= own[2 * i + 1] - own[2 * i] > 0.001f ? own[2 * i + 1] - own[2 * i] : 0.001f;
	for (i = 0; i < level_zone_mask_count; i++)
		if (level_zone_masks[i] & (1UL << made))
			mask |= level_zone_masks[i];
	mask &= ~(1UL << made);
	for (i = 0; i < 32 && found < 32; i++)
	{
		struct neighbour *n = &candidates[found];
		float overlap = 1.0f, volume = 1.0f, d = 0.0f;
		int k;

		if (!(mask & (1UL << i)))
			continue;
		memset(n, 0, sizeof(*n));
		n->bsp = i;
		n->sbsp = nth_tag_address(cache, 'sbsp', i, NULL);
		n->lbsp = nth_tag_address(cache, 'Lbsp', i, NULL);
		if (!n->sbsp || !n->lbsp || !(b = h3_cache_at(cache, n->sbsp + H3_SBSP_WORLD_BOUNDS, 24)))
			continue;
		memcpy(n->bounds, b, sizeof(n->bounds));
		for (k = 0; k < 3; k++)
		{
			float lo = n->bounds[2 * k] > own[2 * k] ? n->bounds[2 * k] : own[2 * k];
			float hi = n->bounds[2 * k + 1] < own[2 * k + 1] ? n->bounds[2 * k + 1] : own[2 * k + 1];
			float gap = n->bounds[2 * k] > own[2 * k + 1] ? n->bounds[2 * k] - own[2 * k + 1] :
				own[2 * k] > n->bounds[2 * k + 1] ? own[2 * k] - n->bounds[2 * k + 1] : 0.0f;

			overlap *= hi > lo ? hi - lo : 0.0f;
			volume *= n->bounds[2 * k + 1] - n->bounds[2 * k] > 0.001f ? n->bounds[2 * k + 1] - n->bounds[2 * k] : 0.001f;
			d += gap * gap;
		}
		n->distance = sqrtf(d);
		if (getenv("HALO_H3_NEIGHBOUR_DEBUG"))
			platform_log("h3 level: neighbours: BSP %ld bounds %.1f..%.1f %.1f..%.1f %.1f..%.1f (made BSP %ld: %.1f..%.1f %.1f..%.1f %.1f..%.1f)", i,
				n->bounds[0], n->bounds[1], n->bounds[2], n->bounds[3], n->bounds[4], n->bounds[5], made, own[0], own[1], own[2], own[3], own[4], own[5]);
		if (overlap > 0.5f * volume && overlap > 0.5f * own_volume && !(getenv("HALO_H3_NEIGHBOUR_ALL") && atoi(getenv("HALO_H3_NEIGHBOUR_ALL"))))
		{
			platform_log("h3 level: neighbours: structure BSP %ld left out: %.0f%% of it inside BSP %ld's bounds, %.0f%% of that (another version of the place)",
				i, 100.0f * overlap / volume, made, 100.0f * overlap / own_volume);
			continue;
		}
		found++;
	}
	qsort(candidates, (size_t)found, sizeof(candidates[0]), neighbour_distance_compare);
	for (i = 0; i < found && NEIGHBOUR_COUNT < wanted; i++)
	{
		struct neighbour *n = &NEIGHBOURS[NEIGHBOUR_COUNT];
		long count = 0;
		unsigned long elements = 0;
		unsigned char *mesh_wanted;

		*n = candidates[i];
		/* (its materials' shaders: the made BSP's own where they are the same tags) */
		if (!h3_cache_block(cache, n->sbsp + H3_SBSP_MATERIALS, H3_MATERIAL_SIZE, &count, &elements) ||
			!h3_cache_block(cache, n->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &n->cluster_count, &n->clusters) ||
			n->cluster_count < 1 || n->cluster_count > 512 ||
			!geometry_open(build, &n->geometry, h3_cache_read32(cache, n->lbsp + H3_LBSP_GEOMETRY_RESOURCE),
				n->lbsp + H3_LBSP_MESHES, n->lbsp + H3_LBSP_COMPRESSION))
		{
			memset(n, 0, sizeof(*n));
			continue;
		}
		n->open = TRUE;
		n->material_count = count;
		n->material_shader = malloc((count + 1) * sizeof(short));
		mesh_wanted = calloc(n->geometry.mesh_count + 1, 1);
		if (!n->material_shader || !mesh_wanted)
		{
			free(mesh_wanted);
			geometry_close(&n->geometry);
			free(n->material_shader);
			memset(n, 0, sizeof(*n));
			continue;
		}
		for (j = 0; j < count; j++)
			n->material_shader[j] = shader_for(build, h3_cache_reference(cache, elements + H3_MATERIAL_SIZE * j));
		/* (its clusters' meshes alone: not its instanced geometry's) */
		for (j = 0; j < n->cluster_count; j++)
		{
			short mesh = h3_cache_read16(cache, n->clusters + H3_CLUSTER_SIZE * j + 0xD8);

			if (mesh >= 0 && mesh < n->geometry.mesh_count)
				mesh_wanted[mesh] = 1;
		}
		geometry_request_some(build, &n->geometry, mesh_wanted, requests, request_count, request_capacity);
		free(mesh_wanted);
		NEIGHBOUR_COUNT++;
		/* (its lightprobe textures, as level_read reads the made BSP's) */
		for (j = 0; light && j < 2; j++)
		{
			long tag = h3_cache_reference(cache, n->lbsp + (j ? H3_LBSP_INTENSITY_TEXTURE : H3_LBSP_LIGHTPROBE_TEXTURE));
			struct h3_cache_tag t;
			long resource_count, image_count = 0, side = H3_LIGHTPROBE_SIZE_STANDARD;
			unsigned long resources, images = 0;
			struct h3_resource r;
			struct h3_page_request *q;

			if (!h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x8C, 8, &resource_count, &resources) ||
				resource_count < 1 || !h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resources) & 0xFFFF), &r))
			{
				continue;
			}
			if (h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images) && image_count >= 1)
			{
				long w = (long)(short)h3_cache_read16(cache, images + 4), h = (long)(short)h3_cache_read16(cache, images + 6);

				if (w == h && w >= 64 && w <= 2048 && !(w & 3))
					side = w;
			}
			if (!j)
				n->probe_side = side;
			if (side == n->probe_side && r.page[0] != NONE &&
				r.size[0] >= (unsigned long)side * side * (j ? H3_INTENSITY_SLICES : H3_LIGHTPROBE_SLICES) &&
				(q = request_add(requests, request_count, request_capacity)) != NULL)
			{
				q->page = r.page[0];
				q->offset = r.offset[0];
				q->size = (unsigned long)side * side * (j ? H3_INTENSITY_SLICES : H3_LIGHTPROBE_SLICES);
				q->tag = j ? REQUEST_NEIGHBOUR_INTENSITY : REQUEST_NEIGHBOUR_LIGHTPROBE;
				q->context = (void *)(uintptr_t)((NEIGHBOUR_COUNT - 1));
			}
			h3_resource_free(&r);
		}
		for (j = 0; j < 5; j++)
			n->ranges[j] = h3_cache_readf(cache, n->lbsp + 8 + 24 * j);
		platform_log("h3 level: neighbours: structure BSP %ld drawn with BSP %ld (%.0f from its bounds): %ld clusters, %ld materials, lightprobe %ld",
			n->bsp, made, n->distance, n->cluster_count, n->material_count, n->probe_side);
	}
}

/* (level_read's requests) the neighbour whose geometry this is, NONE */
H3_ALIGN static long neighbour_index_of(void const *geometry)
{
	long i;

	for (i = 0; i < NEIGHBOUR_COUNT; i++)
		if (geometry == (void const *)&NEIGHBOURS[i].geometry)
			return i;
	return NONE;
}

/* (request_done) a neighbour's request done */
H3_ALIGN static void neighbour_got(struct build *build, long kind, long index, struct h3_page_request *r)
{
	struct neighbour *n;

	(void)build;
	if (index < 0 || index >= NEIGHBOUR_COUNT)
	{
		free(r->out);
		r->out = NULL;
		return;
	}
	n = &NEIGHBOURS[index];
	if (kind == REQUEST_NEIGHBOUR_GEOMETRY)
	{
		geometry_got(&n->geometry, r);
		return;
	}
	if (h3_x360)
	{
		unsigned long slice = (unsigned long)n->probe_side * n->probe_side, k;
		unsigned char *tiled = malloc(slice);

		for (k = 0; tiled && (k + 1) * slice <= r->size; k++)
		{
			memcpy(tiled, r->out + k * slice, slice);
			if (!h3x_untile(tiled, slice, r->out + k * slice, (unsigned long)n->probe_side / 4, (unsigned long)n->probe_side / 4, 16, 2))
				break;
		}
		free(tiled);
	}
	if (kind == REQUEST_NEIGHBOUR_LIGHTPROBE)
	{
		free(n->lightprobe_slices);
		n->lightprobe_slices = r->out;
	}
	else
	{
		free(n->intensity_slices);
		n->intensity_slices = r->out;
	}
	r->out = NULL;
}

/* a neighbour's lightprobe at a lightmap coordinate (lightprobe_sample's) */
H3_ALIGN static boolean neighbour_sample(struct neighbour const *n, float u, float v, float sh[4][3], float intensity[3])
{
	long side = n->probe_side, blocks = side / 4, x, y, t;
	unsigned long slice = (unsigned long)blocks * blocks * 16, at;
	float block_sh[16][3], block_intensity[16][3];
	int c, k;

	if (!n->lightprobe_slices || !n->intensity_slices || side < 4)
		return FALSE;
	x = (long)(u * side);
	y = (long)(v * side);
	x = x < 0 ? 0 : x >= side ? side - 1 : x;
	y = y < 0 ? 0 : y >= side ? side - 1 : y;
	at = 16UL * ((y / 4) * blocks + x / 4);
	t = (y & 3) * 4 + (x & 3);
	for (c = 0; c < 4; c++)
	{
		luvw_decode(n->lightprobe_slices + slice * (2 * c) + at, n->lightprobe_slices + slice * (2 * c + 1) + at, n->ranges[c], block_sh);
		for (k = 0; k < 3; k++)
			sh[c][k] = block_sh[t][k];
	}
	luvw_decode(n->intensity_slices + at, n->intensity_slices + slice + at, n->ranges[4], block_intensity);
	for (k = 0; k < 3; k++)
		intensity[k] = block_intensity[t][k];
	return TRUE;
}

struct neighbour_cluster { long neighbour, cluster; float distance; };

static long neighbour_cluster_triangles[512];   /* (HALO_H3_NEIGHBOUR_DEBUG: each made cluster's share) */

/* a mesh part of a neighbour's added by the made BSP's clusters: each
triangle in the cluster whose bounds are nearest its middle (inside one:
the smallest that holds it), those of a cluster added together */
H3_ALIGN static void neighbour_part_add(struct build *build, struct section const *s, struct section_part const *part,
	struct placed_page const *page, float const *bounds, long cluster_count)
{
	long triangles = part->count / 3, t, c, used;
	short *of = malloc(sizeof(short) * (size_t)(triangles + 1));
	unsigned short *sorted = malloc(sizeof(unsigned short) * (size_t)(part->count + 3));
	long *per = calloc((size_t)cluster_count + 1, sizeof(long));

	if (!of || !sorted || !per || cluster_count < 1)
	{
		free(of);
		free(sorted);
		free(per);
		return;
	}
	for (t = 0; t < triangles; t++)
	{
		float p[3] = { 0.0f, 0.0f, 0.0f }, best = 3.0e38f;
		short chosen = 0;
		int k, j;

		for (j = 0; j < 3; j++)
			for (k = 0; k < 3; k++)
				p[k] += s->positions[3 * s->indices[part->first + 3 * t + j] + k] / 3.0f;
		for (c = 0; c < cluster_count; c++)
		{
			float const *q = bounds + 6 * c;
			float d = 0.0f;

			for (k = 0; k < 3; k++)
			{
				if (p[k] < q[2 * k])
					d += (q[2 * k] - p[k]) * (q[2 * k] - p[k]);
				else if (p[k] > q[2 * k + 1])
					d += (p[k] - q[2 * k + 1]) * (p[k] - q[2 * k + 1]);
			}
			/* (the distance over the cluster's size - an open
			cluster, the one that looks out on the land, before a doorway's
			small one beside it: 120's start cave is one big cluster with
			small ones at its back door, and the slope outside it went to
			those, never seen from the cave) */
			{
				float dx = q[1] - q[0], dy = q[3] - q[2], dz = q[5] - q[4];
				float size = sqrtf(dx * dx + dy * dy + dz * dz);

				d = sqrtf(d) / (size + 1.0f) - (d == 0.0f ? size * 1e-6f : 0.0f);
			}
			if (d < best)
				best = d, chosen = (short)c;
		}
		of[t] = chosen;
		per[chosen]++;
		neighbour_cluster_triangles[chosen < 512 ? chosen : 511]++;
	}
	for (c = 0; c < cluster_count; c++)
	{
		struct section one = *s;
		struct section_part group = *part;

		if (!per[c])
			continue;
		for (t = 0, used = 0; t < triangles; t++)
		{
			if (of[t] != c)
				continue;
			sorted[used++] = s->indices[part->first + 3 * t];
			sorted[used++] = s->indices[part->first + 3 * t + 1];
			sorted[used++] = s->indices[part->first + 3 * t + 2];
		}
		group.first = 0;
		group.count = used;
		one.indices = sorted;
		one.index_count = used;
		one.part_count = 1;
		one.parts = &group;
		geometry_add(build, &one, (short)c, NULL, page);
	}
	free(of);
	free(sorted);
	free(per);
}

H3_ALIGN static int neighbour_cluster_compare(void const *a, void const *b)
{
	float x = ((struct neighbour_cluster const *)a)->distance, y = ((struct neighbour_cluster const *)b)->distance;

	return x < y ? -1 : x > y;
}

/* (level_gather, after the made BSP's own geometry) the neighbours'
clusters added, nearest to the made BSP first, while the budgets last */
H3_ALIGN static void neighbours_add(struct build *build, long budget, long surface_budget, short sky_cluster)
{
	long cluster_mode = getenv("HALO_H3_NEIGHBOUR_CLUSTER") ? atol(getenv("HALO_H3_NEIGHBOUR_CLUSTER")) : 0;
	struct h3_cache *cache = build->cache;
	long limit = getenv("HALO_H3_NEIGHBOUR_VERTICES") ? atol(getenv("HALO_H3_NEIGHBOUR_VERTICES")) : 300000;
	long total = 0, i, n, count = 0, added = 0, parts_added = 0, vertices = 0, surfaces = 0, lit = 0, left_out = 0;
	struct neighbour_cluster *order;
	short *own_shader = build->material_shader;
	long own_count = build->material_count;
	float own[6], *own_bounds;
	long own_clusters;
	unsigned char const *b = h3_cache_at(cache, build->sbsp + H3_SBSP_WORLD_BOUNDS, 24);

	if (!NEIGHBOUR_COUNT || !b)
	{
		neighbours_close();
		return;
	}
	memcpy(own, b, sizeof(own));
	/* (the made BSP's clusters' bounds, read once) */
	own_clusters = build->cluster_count;
	own_bounds = malloc(sizeof(float) * 6 * (size_t)(own_clusters + 1));
	if (!own_bounds)
	{
		neighbours_close();
		return;
	}
	for (i = 0; i < own_clusters; i++)
	{
		unsigned char const *q = h3_cache_at(cache, build->clusters + H3_CLUSTER_SIZE * i, 24);

		if (q)
			memcpy(own_bounds + 6 * i, q, 24);
		else
			own_bounds[6 * i] = 1e30f, own_bounds[6 * i + 1] = -1e30f;
	}
	for (n = 0; n < NEIGHBOUR_COUNT; n++)
		total += NEIGHBOURS[n].cluster_count;
	order = calloc((size_t)total + 1, sizeof(*order));
	if (!order)
	{
		free(own_bounds);
		neighbours_close();
		return;
	}
	for (n = 0; n < NEIGHBOUR_COUNT; n++)
	{
		for (i = 0; i < NEIGHBOURS[n].cluster_count; i++)
		{
			unsigned char const *q = h3_cache_at(cache, NEIGHBOURS[n].clusters + H3_CLUSTER_SIZE * i, 24);
			float d = 0.0f;
			int k;

			if (!q)
				continue;
			for (k = 0; k < 3; k++)
			{
				float lo = readf(q + 8 * k), hi = readf(q + 8 * k + 4);
				float gap = lo > own[2 * k + 1] ? lo - own[2 * k + 1] : own[2 * k] > hi ? own[2 * k] - hi : 0.0f;

				d += gap * gap;
			}
			order[count].neighbour = n;
			order[count].cluster = i;
			order[count].distance = d;
			count++;
		}
	}
	qsort(order, (size_t)count, sizeof(*order), neighbour_cluster_compare);
	for (i = 0; i < count && !build->result->why[0]; i++)
	{
		struct neighbour *nb = &NEIGHBOURS[order[i].neighbour];
		short mesh = h3_cache_read16(cache, nb->clusters + H3_CLUSTER_SIZE * order[i].cluster + 0xD8);
		struct section s;
		long p;

		if (!section_read(build, &nb->geometry, mesh, &s))
			continue;
		if (!s.vertex_count || vertices + s.vertex_count > limit || build->result->vertices + s.vertex_count > budget ||
			build->result->surfaces + s.index_count / 3 > surface_budget)
		{
			if (s.vertex_count)
				left_out++;
			section_free(&s);
			continue;
		}
		build->material_shader = nb->material_shader;
		build->material_count = nb->material_count;
		for (p = 0; p < s.part_count; p++)
		{
			struct section one = s;
			struct section_part const *part = &s.parts[p];
			struct placed_page patch;
			struct placed_page const *page = page_neutral(build);
			float light[3] = { 0.0f, 0.0f, 0.0f }, centre[3] = { 0.0f, 0.0f, 0.0f };
			long t, corners = 0, sampled = 0;
			int k;

			if (part->count < 3 || part->first < 0 || part->first + part->count > s.index_count)
				continue;
			for (t = part->first; t < part->first + part->count; t++)
			{
				long v = s.indices[t];
				float sh[4][3], intensity[3], normal[3], one_light[3];

				for (k = 0; k < 3; k++)
					centre[k] += s.positions[3 * v + k];
				corners++;
				if (s.lightmap_coordinates && neighbour_sample(nb, s.lightmap_coordinates[2 * v], s.lightmap_coordinates[2 * v + 1], sh, intensity))
				{
					unpack_vector(s.packed[3 * v], normal);
					ravi_light(sh, intensity, normal, one_light);
					for (k = 0; k < 3; k++)
						light[k] += one_light[k] > 0.0f ? one_light[k] : 0.0f;
					sampled++;
				}
			}
			for (k = 0; k < 3; k++)
				centre[k] /= (float)corners;
			if (sampled)
			{
				long px, py;
				short atlas = atlas_place(build, 4, 4, &px, &py);

				if (atlas != NONE)
				{
					for (k = 0; k < 3; k++)
						light[k] /= (float)sampled;
					for (k = 0; k < 16; k++)
						light_pending(build, atlas, px + (k & 3), py + (k >> 2), light);
					patch.atlas = atlas;
					patch.x = px;
					patch.y = py;
					patch.w = patch.h = 4;
					patch.whole = FALSE;
					page = &patch;
					lit++;
				}
			}
			/* (each triangle in the made BSP's cluster nearest to it - the one
			that looks out on it: the engine draws a cluster's surfaces when its
			portals let it see that cluster; a part as a whole in the cluster
			nearest its middle was drawn with a cluster the cave never sees) */
			if (cluster_mode == 1 || cluster_mode == 2)
			{
				one.part_count = 1;
				one.parts = (struct section_part *)part;
				/* (tests: 1 the sky's cluster, 2 the cluster that holds the player's start) */
				geometry_add(build, &one, cluster_mode == 1 ? sky_cluster : cluster_of_room(build, build->start_point, 0), NULL, page);
			}
			else
				neighbour_part_add(build, &s, part, page, own_bounds, own_clusters);
			parts_added++;
		}
		build->material_shader = own_shader;
		build->material_count = own_count;
		vertices += s.vertex_count;
		surfaces += s.index_count / 3;
		added++;
		section_free(&s);
	}
	build->material_shader = own_shader;
	build->material_count = own_count;
	free(order);
	if (getenv("HALO_H3_NEIGHBOUR_DEBUG"))
	{
		for (i = 0; i < own_clusters && i < 512; i++)
		{
			long portal_count = 0, k;
			unsigned long portals = 0;
			char list[160];
			size_t at = 0;

			list[0] = 0;
			if (h3_cache_block(cache, build->clusters + H3_CLUSTER_SIZE * i + 0x3C, 2, &portal_count, &portals))
			{
				for (k = 0; k < portal_count && at + 8 < sizeof(list); k++)
				{
					short portal = h3_cache_read16(cache, portals + 2 * k);
					unsigned char pp[4];
					long pc = 0;
					unsigned long pe = 0;

					if (h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTER_PORTALS, H3_PORTAL_SIZE, &pc, &pe) && portal >= 0 && portal < pc &&
						h3_cache_read(cache, pe + H3_PORTAL_SIZE * portal, 4, pp))
						at += (size_t)snprintf(list + at, sizeof(list) - at, " %d-%d", (int)read16(pp), (int)read16(pp + 2));
				}
			}
			platform_log("h3 level: neighbours: made cluster %ld: %.0f..%.0f %.0f..%.0f %.0f..%.0f, %ld neighbour triangles, portals%s", i,
				own_bounds[6 * i], own_bounds[6 * i + 1], own_bounds[6 * i + 2], own_bounds[6 * i + 3], own_bounds[6 * i + 4], own_bounds[6 * i + 5],
				neighbour_cluster_triangles[i], list);
		}
	}
	memset(neighbour_cluster_triangles, 0, sizeof(neighbour_cluster_triangles));
	free(own_bounds);
	platform_log("h3 level: neighbours: %ld of %ld clusters of %ld BSPs added (%ld vertices, %ld surfaces, %ld mesh parts, %ld lit by their own lightprobe), %ld left out for the budget",
		added, count, NEIGHBOUR_COUNT, vertices, surfaces, parts_added, lit, left_out);
	neighbours_close();
}

#undef NEIGHBOURS
#undef NEIGHBOUR_COUNT
