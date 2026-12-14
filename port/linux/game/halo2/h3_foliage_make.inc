/*
H3_FOLIAGE_MAKE.INC (h3-foliage1, included by h3_level.c before its decorators) - a Halo 3 level's decorators kept for
drawing (h3_foliage.h; work/spec/h3/render-foliage.md RF-1..RF-6, round 1).

At the make (decorators_find, decorators_add - every make: the level's, a part's): every decorator set of the BSP
(no name list, no triangle budget, no thinning, not baked into the level), each set's model's variants (one mesh, a
subpart a variant: an unindexed strip, made triangles), its texture (the rfix4 store's: read at the disc's size and
format), and every cluster's decorator groups' placements (16 bytes each, RF-2): position (three 16-bit steps from
the group's minimum), variant, orientation (a quaternion of four bytes), colour (three bytes), scale (one byte). Kept
in a slot of the BSP's, sorted by set, variant and group, so that a visible group's placements of one variant are one
run of the slot's placements.

Each frame (h3_foliage_level_frame, from h3_foliage.c): the slot of the BSP in, its groups culled - by the view's
planes, and by distance: a group is skipped whole when its sphere lies past its set's cut-off, 1.274 x end fade (RF-3) -
the placements of the groups seen given their light (the lightmap under each, h3_foliage_light_at, the first time they
are seen), their runs merged, handed to the GL side (h3_foliage_gl.inc), a draw a set's variant's run.

Switches: HALO_H3_FOLIAGE_ROUND1=0 (rfix6's decorators), HALO_H3_FOLIAGE_LOG=1 (the sets and groups read, each
second's counts: groups, placements, draws - RF-11's), HALO_H3_FOLIAGE_DEBUG=n (1 light, 2 albedo, 3 fade),
HALO_H3_FOLIAGE_SCALE=pow|linear (the scale byte: s / 128 by default, or the spec's 2^((s - 127) / 4)), HALO_H3_FOLIAGE_DUMP=1
(the placements' bytes' statistics per set: the layout check), HALO_H3_FOLIAGE_LIGHT_BUDGET=n (placements lit a frame,
600), HALO_H3_FOLIAGE_FADE_FACTOR=x (1.274), HALO_H3_FOLIAGE_FRONT_CW=0|1 (one-sided sets' outward winding).
*/

#include "h3_foliage.h"

/* a group of a slot: its set, its placements' runs (one a variant), its bounds */
struct foliage_group
{
	short set;
	long first[H3_FOLIAGE_MAXIMUM_VARIANTS], count[H3_FOLIAGE_MAXIMUM_VARIANTS];
	long placements;
	float centre[3], radius;
	unsigned char lit;                          /* 0 not yet, 1 its first placement's light for all, 2 each its own */
	long refined;                               /* (lit 1: its placements given their own light so far) */
};

/* a BSP's decorators */
struct foliage_slot
{
	boolean ready;
	unsigned long generation;
	int set_count;
	struct halo_h3_foliage_set sets[H3_FOLIAGE_MAXIMUM_SETS];
	long tex4[H3_FOLIAGE_MAXIMUM_SETS];         /* (the store's texture, NONE none) */
	char names[H3_FOLIAGE_MAXIMUM_SETS][32];
	float cutoff[H3_FOLIAGE_MAXIMUM_SETS];      /* (1.274 x end fade) */
	float mesh_radius[H3_FOLIAGE_MAXIMUM_SETS];
	float *vertices;
	long vertex_count;
	float *instances;
	long instance_count;
	float *light;
	unsigned long light_serial;
	struct foliage_group *groups;
	long group_count;
};

static struct
{
	pthread_mutex_t lock;
	boolean lock_made;
	struct foliage_slot slot[H3_FOLIAGE_SLOTS];
	unsigned long generation;
	long single_slot;                           /* (a level not in parts: its BSP's slot) */
	/* (the frame's) */
	struct halo_h3_foliage_draw *draws;
	long draw_capacity;
	double log_time;
	long log_frames;
	double sum_groups, sum_placements, sum_draws, sum_lit, sum_us;
	unsigned long long worst_us;
} foliage = { .single_slot = 0 };

/* (the make's: its sets as decorators_find found them - one make at a time: a level's make joins the parts' worker first) */
struct foliage_set_make
{
	long tex4;
	unsigned char fields[0x80];
	boolean fields_read;
};
static struct foliage_set_make *foliage_make_sets;

H3_ALIGN static void foliage_lock(void)
{
	if (!foliage.lock_made)
	{
		pthread_mutex_init(&foliage.lock, NULL);
		foliage.lock_made = TRUE;
	}
	pthread_mutex_lock(&foliage.lock);
}

H3_ALIGN static void foliage_unlock(void)
{
	pthread_mutex_unlock(&foliage.lock);
}

H3_ALIGN static void foliage_slot_free(struct foliage_slot *s)
{
	free(s->vertices);
	free(s->instances);
	free(s->light);
	free(s->groups);
	memset(s, 0, sizeof(*s));
}

H3_ALIGN static boolean foliage_wanted(struct build const *build)
{
	return !build->menu_level && h3_foliage_round1();
}

H3_ALIGN static boolean foliage_logging(void)
{
	return getenv("HALO_H3_FOLIAGE_LOG") && atoi(getenv("HALO_H3_FOLIAGE_LOG")) != 0;
}

/* the slot the make fills: its BSP's (a part's, or the level's first) */
H3_ALIGN static long foliage_make_slot(void)
{
	long bsp = make_part.active ? make_part.bsp : parts.on && parts.bsp_of_ce[0] != NONE ? parts.bsp_of_ce[0] : 0;

	return bsp >= 0 && bsp < H3_FOLIAGE_SLOTS ? bsp : 0;
}

/* (decorators_find) every set of the BSP: its model opened (its buffers asked for by decorators_request, with the
placements' buffers its groups name), its texture the store's */
H3_ALIGN static void foliage_find(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long set_count, i;
	unsigned long sets;

	/* (a level's make, not a part's: the old level's slots let go) */
	if (!make_part.active)
	{
		foliage_lock();
		for (i = 0; i < H3_FOLIAGE_SLOTS; i++)
			foliage_slot_free(&foliage.slot[i]);
		foliage.generation++;
		foliage_unlock();
	}
	free(foliage_make_sets);
	foliage_make_sets = NULL;
	build->decorators = NULL;
	build->decorator_count = 0;
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_DECORATOR_SETS, 0x10, &set_count, &sets))
		return;
	if (set_count > H3_FOLIAGE_MAXIMUM_SETS)
		set_count = H3_FOLIAGE_MAXIMUM_SETS;
	build->decorators = calloc(set_count + 1, sizeof(*build->decorators));
	foliage_make_sets = calloc(set_count + 1, sizeof(*foliage_make_sets));
	if (!build->decorators || !foliage_make_sets)
	{
		free(build->decorators);
		build->decorators = NULL;
		return;
	}
	for (i = 0; i < set_count; i++)
	{
		long set = h3_cache_reference(cache, sets + 0x10 * i), model, texture;
		struct h3_cache_tag t, mt;
		struct decorator_set *d = &build->decorators[build->decorator_count];
		struct foliage_set_make *m = &foliage_make_sets[build->decorator_count];
		unsigned char const *fields;

		if (!h3_cache_tag_get(cache, set, &t))
			continue;
		model = h3_cache_reference(cache, t.address);
		texture = h3_cache_reference(cache, t.address + 0x20);
		if (!h3_cache_tag_get(cache, model, &mt) || texture == NONE)
			continue;
		memset(d, 0, sizeof(*d));
		d->set_index = i;
		d->shader = NONE;
		snprintf(d->name, sizeof(d->name), "%s", tag_short_name(h3_cache_tag_name(cache, set)));
		if (!geometry_open(build, &d->geometry, h3_cache_read32(cache, mt.address + H3_MODE_RESOURCE),
			mt.address + H3_MODE_MESHES, mt.address + H3_MODE_COMPRESSION))
		{
			geometry_close(&d->geometry);
			continue;
		}
		d->geometry_open = TRUE;
		m->tex4 = h3t4_texture(build, texture, FALSE);
		fields = h3_cache_at(cache, t.address, sizeof(m->fields));
		if (fields)
		{
			memcpy(m->fields, fields, sizeof(m->fields));
			m->fields_read = TRUE;
		}
		build->decorator_count++;
	}
	if (!build->decorator_count)
		return;
	build->decorator_buffers_open = geometry_open(build, &build->decorator_buffers, h3_cache_read32(cache, build->sbsp + H3_SBSP_DECORATOR_RESOURCE),
		build->sbsp + H3_SBSP_DECORATOR_MESHES, build->sbsp + H3_SBSP_DECORATOR_COMPRESSION);
}

/* a placement's record (16 bytes, the 360's 32-bit words turned by h3_x360.c) read: its position (in the group),
variant, quaternion (x y z w), colour (0..1), scale byte */
struct foliage_placement
{
	float position[3];
	int variant;
	float q[4];
	float colour[3];
	int scale_byte;
};

/* (the layout: the 360's big-endian record - x, y, z (16 bits each), the variant's 16 bits, the quaternion's four bytes,
the colour's three bytes and the scale byte - with each 32-bit word's bytes turned; MCC's as stored) */
/* (HALO_H3_FOLIAGE_COLOUR: rgb - the colour's bytes as a D3D colour's R G B, the default -, bgr the other way, none
all white) */
H3_ALIGN static int foliage_colour_order(void)
{
	static int order = -1;

	if (order < 0)
	{
		char const *setting = getenv("HALO_H3_FOLIAGE_COLOUR");

		order = setting && !strcmp(setting, "bgr") ? 1 : setting && !strcmp(setting, "none") ? 2 : 0;
	}
	return order;
}

H3_ALIGN static void foliage_placement_read(boolean x360, unsigned char const *x, unsigned char const *group, struct foliage_placement *p)
{
	int c;

	if (x360)
	{
		/* (turned words: x at 2, y at 0, z at 6; the variant at 5 - the variant word's first byte as stored, the byte
		whose values run 0 .. the set's variants less one on every set of Sierra 117 (HALO_H3_FOLIAGE_DUMP), byte 4
		being something else -; the quaternion x y z w at 8 9 10 11, signed bytes (the reading that stands the grass
		up: its up axis's height 0.94-0.99 on Sierra's grass, ferns, leaf litter and roots, where (b - 128) / 127.5
		gives 0.3-0.5); the scale at 15, the word's first byte as stored (values 83..130); the colour r g b at 14 13 12,
		the word's other three (a D3D colour's ARGB, the scale its A)) */
		p->position[0] = readf(group + 8) + (unsigned short)read16(x + 2) * readf(group + 0x18);
		p->position[1] = readf(group + 12) + (unsigned short)read16(x) * readf(group + 0x1C);
		p->position[2] = readf(group + 16) + (unsigned short)read16(x + 6) * readf(group + 0x20);
		p->variant = x[5];
		for (c = 0; c < 4; c++)
			p->q[c] = (signed char)x[8 + c] / 127.0f;
		for (c = 0; c < 3; c++)
			p->colour[c] = x[foliage_colour_order() == 1 ? 12 + c : 14 - c] / 255.0f;
		if (foliage_colour_order() == 2)
			p->colour[0] = p->colour[1] = p->colour[2] = 1.0f;
		p->scale_byte = x[15];
	}
	else
	{
		for (c = 0; c < 3; c++)
			p->position[c] = readf(group + 8 + 4 * c) + (unsigned short)read16(x + 2 * c) * readf(group + 0x18 + 4 * c);
		p->variant = x[6];
		for (c = 0; c < 4; c++)
			p->q[c] = (x[8 + c] - 128.0f) / 127.5f;
		for (c = 0; c < 3; c++)
			p->colour[c] = x[12 + c] / 255.0f;
		p->scale_byte = x[15];
	}
}

/* the scale byte's size. RF-2 gives two readings to try against the golden frames: s / 128 (this build's before) and
2^((s - 127) / 4). On the disc the byte runs 83..130 (mean about 104) on every Sierra 117 set: the power reading makes
a mean placement 0.02 of its mesh - nothing at all is seen in sie-p0-y140 / y230 (frames fo1-2p) -, s / 128 makes it
0.6..1.0 and puts the ivy, bushes and grass where the golden frames have them (fo1-2l). s / 128 by default;
HALO_H3_FOLIAGE_SCALE=pow the other (questions.md Q-FO-1) */
H3_ALIGN static float foliage_scale_of(int s)
{
	static int pow_reading = -1;

	if (pow_reading < 0)
		pow_reading = getenv("HALO_H3_FOLIAGE_SCALE") && !strcmp(getenv("HALO_H3_FOLIAGE_SCALE"), "pow");
	return pow_reading ? exp2f((s - 127) / 4.0f) : s / 128.0f;
}

/* (HALO_H3_FOLIAGE_DUMP) the placements' bytes per set: each byte's least, most and mean; the quaternion's length as
read either way (signed bytes / 127, (b - 128) / 127.5) and its up axis's height for the two byte orders - the layout
check RF-2 asks for */
struct foliage_dump
{
	long n;
	unsigned char lo[16], hi[16];
	double sum[16];
	double length_err[2], up[2][2];
};

H3_ALIGN static void foliage_dump_add(struct foliage_dump *d, unsigned char const *x)
{
	int b, way, order;

	if (!d->n)
		memset(d->lo, 0xFF, sizeof(d->lo));
	d->n++;
	for (b = 0; b < 16; b++)
	{
		if (x[b] < d->lo[b])
			d->lo[b] = x[b];
		if (x[b] > d->hi[b])
			d->hi[b] = x[b];
		d->sum[b] += x[b];
	}
	for (way = 0; way < 2; way++)
	{
		for (order = 0; order < 2; order++)
		{
			float q[4], length = 0.0f;
			int c;

			for (c = 0; c < 4; c++)
			{
				unsigned char v = x[order ? 11 - c : 8 + c];

				q[c] = way ? (v - 128.0f) / 127.5f : (signed char)v / 127.0f;
				length += q[c] * q[c];
			}
			length = sqrtf(length);
			if (order == 0)
				d->length_err[way] += fabsf(length - 1.0f);
			if (length > 0.01f)
				for (c = 0; c < 4; c++)
					q[c] /= length;
			/* (the up axis's z: 1 - 2 (x^2 + y^2)) */
			d->up[way][order] += 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]);
		}
	}
}

/* a placement as collected: its set, variant and group (the order kept), its instance's floats */
struct foliage_sorted
{
	long set, variant, group;
	float data[H3_FOLIAGE_INSTANCE_FLOATS];
};

H3_ALIGN static int foliage_sorted_compare(void const *a, void const *b)
{
	struct foliage_sorted const *x = a, *y = b;

	if (x->set != y->set)
		return x->set < y->set ? -1 : 1;
	if (x->variant != y->variant)
		return x->variant < y->variant ? -1 : 1;
	if (x->group != y->group)
		return x->group < y->group ? -1 : 1;
	return 0;
}

/* (decorators_add) every set's variants and every group's placements kept in the BSP's slot */
H3_ALIGN static void foliage_collect(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long cluster_count, d, i, j;
	unsigned long clusters;
	struct foliage_slot made;
	boolean x360 = h3_cache_is_x360(cache), dump = getenv("HALO_H3_FOLIAGE_DUMP") != NULL;
	long slot = foliage_make_slot();
	long vertex_capacity = 0, total = 0;
	int variants[H3_FOLIAGE_MAXIMUM_SETS];
	struct foliage_dump *dumps = NULL;
	struct foliage_sorted *items = NULL;
	long item_count = 0, item_capacity = 0;

	memset(&made, 0, sizeof(made));
	if (!build->decorator_count || !build->decorator_buffers_open || !foliage_make_sets ||
		!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return;
	}
	if (dump)
		dumps = calloc(build->decorator_count, sizeof(*dumps));
	/* the sets: their variants as triangles, their fields */
	for (d = 0; d < build->decorator_count && made.set_count < H3_FOLIAGE_MAXIMUM_SETS; d++)
	{
		struct decorator_set *set = &build->decorators[d];
		struct foliage_set_make const *m = &foliage_make_sets[d];
		struct halo_h3_foliage_set *out = &made.sets[d];
		struct geometry *g = &set->geometry;
		unsigned char mesh[H3_MESH_SIZE];
		struct vertex_buffer *vb;
		float bounds[10], most = 0.0f;
		long subpart_count;
		unsigned long subparts;
		int variant_count = 0;

		made.set_count = (int)d + 1;
		variants[d] = 0;
		out->texture_id = -1;
		made.tex4[d] = m->tex4;
		snprintf(made.names[d], sizeof(made.names[d]), "%s", set->name);
		/* (the set's own fields, at the offsets where the spec's values for Sierra 117's sets lie: 0x30 its flags -
		bit 0 two-sided (INFERRED: set on the grass, ivy, bushes and vines; checked against Valhalla's rocks) -, 0x31
		the render shader (rhododendron/ivy/bush 5 shaded, leaves_dead 1 still, grass/tree_boundary 0 wind: the
		spec's order), 0x32 the light sampling pattern (hanging vines 1), 0x40 the translucency (ivy 0.35,
		rhododendron 0.5), 0x54 / 0x58 shaded dark / bright (rhododendron 0.3 / 1.3), 0x64 / 0x68 start / end fade
		(rhododendron 15 / 18, ivy 13 / 15, leaves_dead 3 / 5, tree_boundary 112 / 120)) */
		out->two_sided = 1;
		out->shader = _h3_foliage_shader_still;
		out->fade_start = 13.0f;
		out->fade_end = 15.0f;
		out->shaded_dark = 0.3f;
		out->shaded_bright = 1.3f;
		if (m->fields_read)
		{
			float start = readf(m->fields + 0x64), end = readf(m->fields + 0x68);

			out->two_sided = (m->fields[0x30] & 1) != 0;
			out->shader = m->fields[0x31] <= _h3_foliage_shader_shaded ? m->fields[0x31] : _h3_foliage_shader_still;
			if (start >= 0.0f && end > start && end < 2000.0f)
				out->fade_start = start, out->fade_end = end;
			out->shaded_dark = readf(m->fields + 0x54);
			out->shaded_bright = readf(m->fields + 0x58);
			if (getenv("HALO_H3_FOLIAGE_ALL_TWO_SIDED"))
				out->two_sided = atoi(getenv("HALO_H3_FOLIAGE_ALL_TWO_SIDED")) != 0 ? 1 : out->two_sided;
		}
		if (m->fields_read && foliage_logging())
		{
			char text[1200] = "";
			int k;

			for (k = 0; k < 0x80; k += 4)
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " %02x:%02x%02x%02x%02x(%.3g)", k, m->fields[k], m->fields[k + 1],
					m->fields[k + 2], m->fields[k + 3], readf(m->fields + k));
			platform_log("h3 foliage: set %ld %s fields%s", (long)set->set_index, set->name, text);
		}
		if (!g->mesh_count || !h3_cache_read(cache, g->meshes, H3_MESH_SIZE, mesh) ||
			read16(mesh + 0x18) < 0 || read16(mesh + 0x18) >= g->vertex_buffer_count || !g->compression_count)
		{
			continue;
		}
		vb = &g->vertex_buffers[read16(mesh + 0x18)];
		if (!vb->data || vb->stride < 12)
			continue;
		for (i = 0; i < 10; i++)
			bounds[i] = h3_cache_readf(cache, g->compression + 4 + 4 * i);
		if (!h3_cache_block(cache, g->meshes + 0xC, 8, &subpart_count, &subparts))
			subpart_count = 0;
		if (foliage_logging())
		{
			char v[100] = "";

			for (j = 0; j < vb->stride && j < 32; j++)
				snprintf(v + 3 * j, 4, "%02x ", vb->data[j]);
			platform_log("h3 foliage: set %s model: vertex stride %d, %ld vertices, %ld subparts, bounds x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f "
				"u %.2f..%.2f v %.2f..%.2f; vertex 0: %s", set->name, (int)vb->stride, (long)vb->count, subpart_count, bounds[0], bounds[1],
				bounds[2], bounds[3], bounds[4], bounds[5], bounds[6], bounds[7], bounds[8], bounds[9], v);
		}
		for (i = 0; i < subpart_count && variant_count < H3_FOLIAGE_MAXIMUM_VARIANTS; i++)
		{
			unsigned char const *sp = h3_cache_at(cache, subparts + 8 * i, 8);
			long first = sp ? (unsigned short)read16(sp) : 0, count = sp ? (unsigned short)read16(sp + 2) : 0, k;
			long start = made.vertex_count;

			if (count < 3 || first + count > vb->count)
				continue;
			if (made.vertex_count + 3 * count > vertex_capacity)
			{
				long capacity = vertex_capacity ? 2 * vertex_capacity : 4096;
				float *grown;

				while (capacity < made.vertex_count + 3 * count)
					capacity *= 2;
				grown = realloc(made.vertices, (size_t)capacity * H3_FOLIAGE_VERTEX_FLOATS * sizeof(float));
				if (!grown)
					break;
				made.vertices = grown;
				vertex_capacity = capacity;
			}
			/* (the strip's triangles, each its own three vertices: the degenerate ones left out, the odd ones turned) */
			for (k = 0; k + 2 < count; k++)
			{
				float corner[3][H3_FOLIAGE_VERTEX_FLOATS];
				int c, e;

				for (c = 0; c < 3; c++)
				{
					long at = first + k + ((k & 1) && c > 0 ? 3 - c : c);
					unsigned char const *x = vb->data + (unsigned long)vb->stride * at;
					static unsigned char const mcc_at[5] = { 0, 2, 4, 8, 10 }, x360_at[5] = { 2, 0, 6, 10, 8 };
					unsigned char const *o = x360 ? x360_at : mcc_at;

					for (e = 0; e < 3; e++)
						corner[c][e] = bounds[2 * e] + (unsigned short)read16(x + o[e]) / 65535.0f * (bounds[2 * e + 1] - bounds[2 * e]);
					for (e = 0; e < 2; e++)
						corner[c][3 + e] = bounds[6 + 2 * e] + (unsigned short)read16(x + o[3 + e]) / 65535.0f * (bounds[7 + 2 * e] - bounds[6 + 2 * e]);
				}
				if (!memcmp(corner[0], corner[1], 12) || !memcmp(corner[1], corner[2], 12) || !memcmp(corner[0], corner[2], 12))
					continue;
				for (c = 0; c < 3; c++)
				{
					float r = sqrtf(corner[c][0] * corner[c][0] + corner[c][1] * corner[c][1] + corner[c][2] * corner[c][2]);

					if (r > most)
						most = r;
					memcpy(made.vertices + (size_t)made.vertex_count * H3_FOLIAGE_VERTEX_FLOATS, corner[c], sizeof(corner[c]));
					made.vertex_count++;
				}
			}
			out->variant_first[variant_count] = start;
			out->variant_count[variant_count] = made.vertex_count - start;
			variant_count++;
		}
		variants[d] = variant_count;
		made.mesh_radius[d] = most;
	}
	/* the groups and their placements */
	for (i = 0; i < cluster_count; i++)
	{
		long group_count;
		unsigned long groups;

		if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * i + 0xE8, 0x3C, &group_count, &groups))
			continue;
		for (j = 0; j < group_count; j++)
		{
			unsigned char e[0x3C];
			struct vertex_buffer *pb;
			long n, count, offset, set_of = NONE, k;
			struct foliage_group *grown, *group;
			float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, most_scale = 0.0f;

			if (!h3_cache_read(cache, groups + 0x3C * j, 0x3C, e) || e[3] >= build->decorator_buffers.vertex_buffer_count)
				continue;
			for (k = 0; k < build->decorator_count; k++)
				if (build->decorators[k].set_index == (signed char)e[2])
					set_of = k;
			if (set_of == NONE || !variants[set_of])
				continue;
			pb = &build->decorator_buffers.vertex_buffers[e[3]];
			count = (unsigned short)read16(e);
			offset = (long)read32(e + 4) / 16;
			if (foliage_logging() && made.group_count < 4)
			{
				char text[400] = "";

				for (k = 0; k < 0x3C; k += 4)
					snprintf(text + strlen(text), sizeof(text) - strlen(text), " %02lx:%08lx(%.3g)", k, (unsigned long)read32(e + k), readf(e + k));
				platform_log("h3 foliage: group %ld of cluster %ld: set %s, %ld placements:%s", j, i, made.names[set_of], count, text);
			}
			grown = realloc(made.groups, (size_t)(made.group_count + 1) * sizeof(*grown));
			if (!grown)
				break;
			made.groups = grown;
			group = &made.groups[made.group_count];
			memset(group, 0, sizeof(*group));
			group->set = (short)set_of;
			for (n = 0; n < count && pb->data && (unsigned long)(offset + n + 1) * 16 <= pb->size; n++)
			{
				unsigned char const *x = pb->data + 16 * (offset + n);
				struct foliage_placement p;
				struct foliage_sorted *it;
				float length = 0.0f, scale;
				int c;

				if (dumps)
					foliage_dump_add(&dumps[set_of], x);
				foliage_placement_read(x360, x, e, &p);
				for (c = 0; c < 4; c++)
					length += p.q[c] * p.q[c];
				length = sqrtf(length);
				if (length < 0.01f)
					p.q[0] = p.q[1] = p.q[2] = 0.0f, p.q[3] = 1.0f, length = 1.0f;
				scale = foliage_scale_of(p.scale_byte);
				if (item_count >= item_capacity)
				{
					long capacity = item_capacity ? 2 * item_capacity : 8192;
					struct foliage_sorted *more = realloc(items, (size_t)capacity * sizeof(*more));

					if (!more)
						break;
					items = more;
					item_capacity = capacity;
				}
				it = &items[item_count++];
				it->set = set_of;
				it->variant = p.variant % variants[set_of];
				it->group = made.group_count;
				memcpy(it->data, p.position, 12);
				it->data[3] = scale;
				for (c = 0; c < 4; c++)
					it->data[4 + c] = p.q[c] / length;
				memcpy(it->data + 8, p.colour, 12);
				it->data[11] = 0.0f;
				for (c = 0; c < 3; c++)
				{
					if (p.position[c] < lo[c])
						lo[c] = p.position[c];
					if (p.position[c] > hi[c])
						hi[c] = p.position[c];
				}
				if (scale > most_scale)
					most_scale = scale;
				group->placements++;
			}
			if (!group->placements)
				continue;
			for (k = 0; k < 3; k++)
				group->centre[k] = 0.5f * (lo[k] + hi[k]);
			group->radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])) +
				made.mesh_radius[set_of] * most_scale;
			made.group_count++;
			total += group->placements;
		}
	}
	/* sorted by set, variant and group: each group's runs */
	if (item_count)
		qsort(items, (size_t)item_count, sizeof(*items), foliage_sorted_compare);
	made.instances = malloc((size_t)(item_count + 1) * H3_FOLIAGE_INSTANCE_FLOATS * sizeof(float));
	made.light = malloc((size_t)(item_count + 1) * 3 * sizeof(float));
	if (!made.instances || !made.light)
	{
		free(items);
		free(dumps);
		foliage_slot_free(&made);
		return;
	}
	for (i = 0; i < item_count; i++)
	{
		struct foliage_group *group = &made.groups[items[i].group];
		int v = (int)items[i].variant;

		memcpy(made.instances + (size_t)i * H3_FOLIAGE_INSTANCE_FLOATS, items[i].data, sizeof(items[i].data));
		/* (until it is sampled: a mid grey's root) */
		made.light[3 * i] = made.light[3 * i + 1] = made.light[3 * i + 2] = 0.7f;
		if (!group->count[v])
			group->first[v] = i;
		group->count[v]++;
	}
	made.instance_count = item_count;
	free(items);
	for (d = 0; d < made.set_count; d++)
	{
		made.cutoff[d] = 1.274f * made.sets[d].fade_end;
		if (foliage_logging() || dumps)
		{
			long placed = 0;

			for (i = 0; i < made.group_count; i++)
				if (made.groups[i].set == d)
					placed += made.groups[i].placements;
			platform_log("h3 foliage: set %ld %s: %d variants, %ld placements, mesh radius %.2f, fade %.1f..%.1f, %s, shader %d",
				d, made.names[d], variants[d], placed, made.mesh_radius[d], made.sets[d].fade_start, made.sets[d].fade_end,
				made.sets[d].two_sided ? "two-sided" : "one-sided", made.sets[d].shader);
		}
		if (dumps && dumps[d].n)
		{
			struct foliage_dump const *u = &dumps[d];
			char text[900] = "";
			int b;

			for (b = 0; b < 16; b++)
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " %d:%u..%u/%.1f", b, u->lo[b], u->hi[b], u->sum[b] / u->n);
			platform_log("h3 foliage: dump %s (%ld):%s", made.names[d], u->n, text);
			platform_log("h3 foliage: dump %s quaternion: |len-1| signed %.3f biased %.3f; up z signed %.2f/%.2f biased %.2f/%.2f (order 8..11 / 11..8)",
				made.names[d], u->length_err[0] / u->n, u->length_err[1] / u->n, u->up[0][0] / u->n, u->up[0][1] / u->n, u->up[1][0] / u->n,
				u->up[1][1] / u->n);
		}
	}
	free(dumps);
	platform_log("h3 foliage: slot %ld: %d sets, %ld groups, %ld placements, %ld vertices", slot, made.set_count, made.group_count,
		made.instance_count, made.vertex_count);
	made.ready = TRUE;
	foliage_lock();
	foliage_slot_free(&foliage.slot[slot]);
	foliage.slot[slot] = made;
	foliage.slot[slot].generation = ++foliage.generation;
	if (!make_part.active)
		foliage.single_slot = slot;
	foliage_unlock();
}

/* (the frame's) a group whose placements are still to get their own light: nearest first */
struct foliage_refine
{
	long group;
	float distance;
};

H3_ALIGN static int foliage_refine_compare(void const *a, void const *b)
{
	struct foliage_refine const *x = a, *y = b;

	return x->distance < y->distance ? -1 : x->distance > y->distance ? 1 : 0;
}

/* (HALO_H3_FOLIAGE_DUMP) a placement's up axis against the ground's normal under it, for four readings of its
quaternion's bytes: as read, x and y changed, z and w changed, both */
static double foliage_up_sum[4];
static long foliage_up_count;

H3_ALIGN static void foliage_up_check(float const *instance, float const normal[3])
{
	int way;

	for (way = 0; way < 4; way++)
	{
		float x = instance[way & 1 ? 5 : 4], y = instance[way & 1 ? 4 : 5], z = instance[way & 2 ? 7 : 6], w = instance[way & 2 ? 6 : 7];
		float up[3] = { 2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y) };

		foliage_up_sum[way] += up[0] * normal[0] + up[1] * normal[1] + up[2] * normal[2];
	}
	if (++foliage_up_count % 2000 == 0)
		platform_log("h3 foliage: orientation check over %ld placements: up . ground normal %.3f as read, %.3f x<->y, %.3f z<->w, %.3f both",
			foliage_up_count, foliage_up_sum[0] / foliage_up_count, foliage_up_sum[1] / foliage_up_count, foliage_up_sum[2] / foliage_up_count,
			foliage_up_sum[3] / foliage_up_count);
}

H3_ALIGN static int foliage_draw_compare(void const *a, void const *b)
{
	struct halo_h3_foliage_draw const *x = a, *y = b;

	if (x->set != y->set)
		return x->set < y->set ? -1 : 1;
	if (x->variant != y->variant)
		return x->variant < y->variant ? -1 : 1;
	return x->first < y->first ? -1 : x->first > y->first ? 1 : 0;
}

/* (h3_foliage.c, the player's window's frame) the BSP's decorators the view sees drawn */
void h3_foliage_level_frame(struct h3_foliage_view const *view)
{
	struct foliage_slot *s;
	struct halo_h3_foliage_frame frame;
	long slot, g, draw_count = 0, placements = 0, groups_seen = 0, lit = 0;
	static long budget = -1;
	static float fade_factor = -1.0f;
	static int front_cw = -1;
	unsigned long long began = vita_host_time_us();
	int k;
	struct foliage_refine refine[1024];
	long refine_count = 0;

	if (budget < 0)
	{
		budget = getenv("HALO_H3_FOLIAGE_LIGHT_BUDGET") ? atol(getenv("HALO_H3_FOLIAGE_LIGHT_BUDGET")) : 600;
		fade_factor = env_float("HALO_H3_FOLIAGE_FADE_FACTOR", 1.274f);
		front_cw = getenv("HALO_H3_FOLIAGE_FRONT_CW") ? atoi(getenv("HALO_H3_FOLIAGE_FRONT_CW")) : 0;   /* (counter-clockwise: clockwise showed Valhalla's rocks from inside) */
	}
	if (!halo_h3_foliage_draw || !foliage.lock_made)
		return;
	slot = parts.on ? parts.installed : foliage.single_slot;
	if (slot < 0 || slot >= H3_FOLIAGE_SLOTS)
		return;
	foliage_lock();
	s = &foliage.slot[slot];
	if (!s->ready || !s->instance_count)
	{
		foliage_unlock();
		return;
	}
	for (g = 0; g < s->group_count; g++)
	{
		struct foliage_group *group = &s->groups[g];
		float dx = group->centre[0] - view->camera[0], dy = group->centre[1] - view->camera[1], dz = group->centre[2] - view->camera[2];
		float distance = sqrtf(dx * dx + dy * dy + dz * dz);
		int p, v;
		boolean inside = TRUE;

		/* (wholly past its set's cut-off: render-foliage RF-3) */
		if (distance - group->radius > s->cutoff[group->set])
			continue;
		for (p = 0; p < 6 && inside; p++)
			inside = view->planes[p][0] * group->centre[0] + view->planes[p][1] * group->centre[1] + view->planes[p][2] * group->centre[2] +
				view->planes[p][3] >= -group->radius;
		if (!inside)
			continue;
		groups_seen++;
		placements += group->placements;
		/* (its light, the first time it is seen: one placement's for all - the first that has a lightmapped surface
		under it -, then each placement its own, the nearest groups first, under the frame's budget) */
		if (group->lit == 0)
		{
			long i, n = 0;
			float light[3] = { 0.7f, 0.7f, 0.7f };

			for (v = 0; v < H3_FOLIAGE_MAXIMUM_VARIANTS && n < 4; v++)
			{
				for (i = group->first[v]; i < group->first[v] + group->count[v] && n < 4; i++, n++)
				{
					lit++;
					if (h3_foliage_light_at(s->instances + (size_t)i * H3_FOLIAGE_INSTANCE_FLOATS, light, NULL))
					{
						n = 4;
						break;
					}
				}
			}
			for (v = 0; v < H3_FOLIAGE_MAXIMUM_VARIANTS; v++)
				for (i = group->first[v]; i < group->first[v] + group->count[v]; i++)
					memcpy(s->light + 3 * i, light, sizeof(light));
			group->lit = 1;
			group->refined = 0;
			s->light_serial++;
		}
		if (group->lit == 1 && refine_count < (long)(sizeof(refine) / sizeof(refine[0])))
		{
			refine[refine_count].group = g;
			refine[refine_count].distance = distance;
			refine_count++;
		}
		for (v = 0; v < H3_FOLIAGE_MAXIMUM_VARIANTS; v++)
		{
			if (!group->count[v])
				continue;
			if (draw_count >= foliage.draw_capacity)
			{
				long capacity = foliage.draw_capacity ? 2 * foliage.draw_capacity : 1024;
				struct halo_h3_foliage_draw *more = realloc(foliage.draws, (size_t)capacity * sizeof(*more));

				if (!more)
					break;
				foliage.draws = more;
				foliage.draw_capacity = capacity;
			}
			foliage.draws[draw_count].set = group->set;
			foliage.draws[draw_count].variant = v;
			foliage.draws[draw_count].first = group->first[v];
			foliage.draws[draw_count].count = group->count[v];
			draw_count++;
		}
	}
	/* (each placement its own light: the nearest groups first, under the budget) */
	if (refine_count && lit < budget)
	{
		long r;
		static int dump = -1;

		if (dump < 0)
			dump = getenv("HALO_H3_FOLIAGE_DUMP") != NULL;
		qsort(refine, (size_t)refine_count, sizeof(*refine), foliage_refine_compare);
		for (r = 0; r < refine_count && lit < budget; r++)
		{
			struct foliage_group *group = &s->groups[refine[r].group];
			long seen = 0;
			int v;

			for (v = 0; v < H3_FOLIAGE_MAXIMUM_VARIANTS && lit < budget; v++)
			{
				long i;

				for (i = group->first[v]; i < group->first[v] + group->count[v]; i++, seen++)
				{
					float light[3], normal[3];
					float const *instance = s->instances + (size_t)i * H3_FOLIAGE_INSTANCE_FLOATS;

					if (seen < group->refined)
						continue;
					if (lit >= budget)
						break;
					lit++;
					group->refined++;
					if (h3_foliage_light_at(instance, light, dump ? normal : NULL))
					{
						memcpy(s->light + 3 * i, light, sizeof(light));
						if (dump && normal[2] > 0.0f)
							foliage_up_check(instance, normal);
					}
				}
			}
			if (group->refined >= group->placements)
				group->lit = 2;
			s->light_serial++;
		}
	}
	/* (runs that meet made one) */
	if (draw_count > 1)
	{
		long n = 0, i;

		qsort(foliage.draws, (size_t)draw_count, sizeof(*foliage.draws), foliage_draw_compare);
		for (i = 1; i < draw_count; i++)
		{
			struct halo_h3_foliage_draw *last = &foliage.draws[n], const *d = &foliage.draws[i];

			if (d->set == last->set && d->variant == last->variant && d->first == last->first + last->count)
				last->count += d->count;
			else
				foliage.draws[++n] = *d;
		}
		draw_count = n + 1;
	}
	/* (the sets' textures made, the first time each is drawn) */
	for (k = 0; k < s->set_count; k++)
	{
		s->sets[k].texture_id = -1;
		/* (made the first time: h3t4_bind makes it and binds it at a custom program's slot 0 - once; after that only
		its id is handed on, the custom slots left as their own passes set them) */
		if (s->tex4[k] != NONE && s->tex4[k] < h3t4.texture_count && (h3t4.textures[s->tex4[k]].resident || h3t4_bind(0, s->tex4[k], 0)))
		{
			s->sets[k].texture_id = (int)s->tex4[k];
			s->sets[k].texture_linear = h3t4_curve(s->tex4[k]) > 0.5f;
		}
	}
	memset(&frame, 0, sizeof(frame));
	frame.slot = (int)slot;
	frame.generation = s->generation;
	frame.texture_generation = h3t4.generation;
	memcpy(frame.world_to_clip, view->world_to_clip, sizeof(frame.world_to_clip));
	memcpy(frame.camera, view->camera, sizeof(frame.camera));
	memcpy(frame.sun, view->sun, sizeof(frame.sun));
	frame.fade_factor = fade_factor;
	frame.debug = view->debug;
	frame.front_clockwise = front_cw;
	frame.set_count = s->set_count;
	frame.sets = s->sets;
	frame.vertices = s->vertices;
	frame.vertex_count = s->vertex_count;
	frame.instances = s->instances;
	frame.instance_count = s->instance_count;
	frame.light = s->light;
	frame.light_serial = s->light_serial;
	frame.draw_count = (int)draw_count;
	frame.draws = foliage.draws;
	if (draw_count)
		halo_h3_foliage_draw(&frame);
	foliage_unlock();
	/* (each second: the frame's mean counts - groups seen, placements submitted, draws -, the CPU's time) */
	if (foliage_logging())
	{
		double now = vita_host_time_us() / 1e6;
		unsigned long long us = vita_host_time_us() - began;

		foliage.sum_groups += groups_seen;
		foliage.sum_placements += placements;
		foliage.sum_draws += draw_count;
		foliage.sum_lit += lit;
		foliage.sum_us += (double)us;
		if (us > foliage.worst_us)
			foliage.worst_us = us;
		foliage.log_frames++;
		if (now - foliage.log_time >= 1.0)
		{
			platform_log("h3 foliage: slot %ld: a frame %.0f groups, %.0f placements, %.1f draws (%ld frames; %.0f lit), CPU %.3f ms (worst %.3f)",
				slot, foliage.sum_groups / foliage.log_frames, foliage.sum_placements / foliage.log_frames, foliage.sum_draws / foliage.log_frames,
				foliage.log_frames, foliage.sum_lit, foliage.sum_us / foliage.log_frames / 1e3, foliage.worst_us / 1e3);
			foliage.log_time = now;
			foliage.log_frames = 0;
			foliage.sum_groups = foliage.sum_placements = foliage.sum_draws = foliage.sum_lit = foliage.sum_us = 0.0;
			foliage.worst_us = 0;
		}
	}
}

/* (RF-4, round 1; after the object kinds' slots are given) an instanced plant or rock whose (mesh, scale) kind got no
slot of the 300 - drawn nowhere before (Sierra 117's bsp_010: 318 kinds) - is drawn: the slots are first shared out
again while that helps (a left-out kind takes the slot of the kind that loses least - whose placements' size
changes least going to their own mesh's next kind), then each left-out placement is placed as its mesh's kind of the
nearest scale. Its size is that kind's, not its own (logged: the worst ratio): a STAND-IN until instances have a
path of their own (the spec's other way: keyed by mesh, the scale per placement) */
/* the size ratio (>= 1) from a key to the nearest other key of its mesh that has a slot (skip: a key left out of the
search; 1e9 none) */
H3_ALIGN static float foliage_key_nearest(struct build const *build, struct object_key const *key, long skip)
{
	long k;
	float best = 1e9f;

	for (k = 0; k < build->key_count; k++)
	{
		struct object_key const *other = &build->keys[k];
		float ratio;

		if (k == skip || other == key || other->slot == NONE || other->definition != key->definition || other->model == NONE ||
			other->prop != NONE || other->equipment || other->scale <= 0 || key->scale <= 0)
		{
			continue;
		}
		ratio = (float)other->scale / (float)key->scale;
		if (ratio < 1.0f)
			ratio = 1.0f / ratio;
		if (ratio < best)
			best = ratio;
	}
	return best;
}

H3_ALIGN static boolean foliage_key_plain(struct object_key const *key)
{
	return key->model != NONE && !key->equipment && key->prop == NONE;
}

H3_ALIGN static void foliage_keys_alias(struct build *build)
{
	long i, moved = 0, still = 0, traded = 0, round;
	float worst = 1.0f;

	/* (first the slots shared out again while it helps: the left-out kind farthest from its mesh's nearest kind with
	a slot (a mesh with none: the farthest of all) takes the slot of the kind whose placements lose least going to
	their own mesh's nearest other kind) */
	for (round = 0; round < 400; round++)
	{
		long worst_key = NONE, donor = NONE;
		float worst_ratio = 1.05f, donor_cost = 1e9f;

		for (i = 0; i < build->key_count; i++)
		{
			struct object_key const *key = &build->keys[i];
			float ratio;

			if (key->slot != NONE || !foliage_key_plain(key) || !key->uses)
				continue;
			ratio = foliage_key_nearest(build, key, NONE);
			if (ratio > worst_ratio)
				worst_key = i, worst_ratio = ratio;
		}
		if (worst_key == NONE)
			break;
		for (i = 0; i < build->key_count; i++)
		{
			struct object_key const *key = &build->keys[i];
			float cost;

			if (key->slot == NONE || !foliage_key_plain(key))
				continue;
			cost = foliage_key_nearest(build, key, NONE);
			if (cost < donor_cost)
				donor = i, donor_cost = cost;
		}
		if (donor == NONE || donor_cost >= worst_ratio)
			break;
		build->keys[worst_key].slot = build->keys[donor].slot;
		build->slot_key[build->keys[worst_key].slot] = worst_key;
		build->keys[donor].slot = NONE;
		traded++;
	}
	if (traded)
		platform_log("h3 foliage: instances: %ld object kinds' slots given to left-out kinds farther from their mesh's nearest", traded);
	for (i = 0; i < build->instance_count; i++)
	{
		struct instance *instance = &build->instances[i];
		struct object_key const *key;
		long k, best = NONE;
		float best_ratio = 0.0f;

		if (instance->key == NONE || !instance->placed)
			continue;
		key = &build->keys[instance->key];
		if (key->slot != NONE || key->model == NONE || key->equipment || key->prop != NONE)
			continue;
		for (k = 0; k < build->key_count; k++)
		{
			struct object_key const *other = &build->keys[k];
			float ratio;

			if (other->slot == NONE || other->definition != key->definition || other->model == NONE || other->prop != NONE ||
				other->equipment || other->scale <= 0 || key->scale <= 0)
			{
				continue;
			}
			ratio = (float)other->scale / (float)key->scale;
			if (ratio < 1.0f)
				ratio = 1.0f / ratio;
			if (best == NONE || ratio < best_ratio)
				best = k, best_ratio = ratio;
		}
		if (best == NONE)
		{
			still++;
			continue;
		}
		instance->key = best;
		moved++;
		if (best_ratio > worst)
			worst = best_ratio;
	}
	if (moved || still)
		platform_log("h3 foliage: instances: %ld whose kind had no slot placed as their mesh's nearest scale's kind (worst size x %.3f); "
			"%ld still left out (their mesh has no slot)", moved, worst, still);
}
