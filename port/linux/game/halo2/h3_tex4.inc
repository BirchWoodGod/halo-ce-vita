/*
H3_TEX4.INC (rfix4, included by h3_level.c before bitmap_got)

Halo 3's textures drawn as the disc stores them (work/spec/h3/render-textures.md RT-1..RT-7), on the PC.

What it changes (HALO_H3_TEX_ROUND4=0: none of it - the level made and drawn as Milestone B.2):
- a store of the level's material textures: each bitmap's top level read at the make (its own size and format: no
  side cap, no resampling to powers of two, no re-encoding; RT-4, RT-5), decoded to 8-bit texels where it is first
  drawn (DXT1/3/5, DXN and CTX1 two-channel normals, DXT5a / DXN mono+alpha, A8Y8, 8888: the decode the make has,
  checked bit-exact by the spec writer, RT-10) and made a GL texture of that size with its mips made from it
  (RT-9 allows regenerated mips); the bytes read are let go once it is made;
- a record per material (the made shader tag names it at senv 0x98: 'h3t4', the record, the store's generation):
  its textures, each with its own transform (scale x y, offset x y: RT-6) and sampler (the material texture entry's
  filter and address bytes: RT-7), its albedo colour (the make's tint for it), its environment share;
- the environment's texture pass draws the record's albedo per pixel (rasterizer_xbox_environment.c,
  HALO3_HOOK_TEX4_TEXTURE_PASS): a terrain's blend map and up to four layers, each base x detail, weighed by the blend
  map's channels over their sum (RT-1); a plain material's base x detail (x a second detail for two_detail) x 4.59479
  x its colour (RT-3) - each map through its curve to linear light first, the product clipped at 1 and written as
  its square root (this engine's frame holds the light's square root: h3_frame.c);
- the lightmap pass's relief reads the record's normal maps (HALO3_HOOK_TEX4_LIGHTMAP_PASS): the bump map at its
  stored size and precision plus the detail bump's slopes (RT-2), a terrain's layers' normals weighed by the blend
  map; then the same relief the Halo 2 extension's combiners draw (h2_material_lightmap_program).

Not here (still Milestone B.2's): objects' and instanced geometry's materials (the model shader's path), decals.

HALO_H3_TEX_ROUND4=0  as B.2. HALO_H3_TEX4_TERRAIN=0 / _PLAIN=0 / _RELIEF=0: that part as B.2.
HALO_H3_TEX4_DEBUG=n  a value drawn: 1 the blend weights, 2 layer 0's base, 3 the albedo unclipped / 4, 4 the normal.
HALO_H3_TEX4_LOG=1    the records and textures made, and the store's GL bytes now and then.
*/

#include <pthread.h>

enum
{
	H3T4_MAXIMUM_TEXTURES = 8192,       /* (d3d8_gl.c's H3T4_GL_TEXTURES) */
	H3T4_MAXIMUM_RECORDS = 4096,
	H3T4_SLOTS = 17,
	H3T4_MAGIC = 0x68337434,            /* 'h3t4' */
	H3T4_SENV_OFFSET = 0x98,            /* (shader_environment's reserved98: 0x18 bytes no reader uses) */
};

enum
{
	_h3t4_plain = 1,
	_h3t4_terrain,
};

/* a texture of the store */
struct h3t4_texture
{
	long h3_tag;
	unsigned short format, width, height;
	unsigned char curve;               /* its image's curve (0x15): 3 linear, 5 sRGB, else about gamma 2 */
	unsigned char normal;              /* drawn as a normal map: two channels */
	unsigned char *raw;                /* its top level untiled, its format's blocks; let go once made */
	unsigned long raw_size;
	boolean wanted;                    /* asked for: read by the make (REQUEST_T4) */
	boolean read_done;
	struct bitmap source;              /* where its top level is (bitmap_for_mode's mode 8 record: no tag of its own) */
	boolean resident;                  /* a GL texture now */
	boolean failed;
};

/* a material's record: slots plain 0 base, 1 detail, 2 detail 2, 3 bump, 4 detail bump; terrain 0 the blend map,
1 + 4 i layer i's base, 2 + 4 i its detail, 3 + 4 i its bump, 4 + 4 i its detail bump */
struct h3t4_record
{
	unsigned char kind;
	unsigned char layers;              /* (terrain) a bit for each layer it has */
	short texture[H3T4_SLOTS];         /* the store's, NONE none */
	float transform[H3T4_SLOTS][4];    /* scale x y, offset x y */
	unsigned char sampler[H3T4_SLOTS]; /* d3d8_gl.c's: 0 trilinear, 1 point, 2 clamped, 3 mirrored along u */
	float animation[H3T4_SLOTS][2][3]; /* (RT-6) its offset x, y animated: from, to, period (s; 0 held) */
	float tint[3];                     /* its albedo colour (x its diffuse coefficient: the make's tint), linear */
	float add, add_colour[3];          /* its environment's share as light (material_env_share), linear */
	boolean add_by_alpha;
	float base_scale[2];               /* what the make put into the vertices' coordinates */
	char name[64];
};

/* a substitute: one of the make's bitmaps made again (decoded, resized, encoded: bitmap_made) kept as it was read -
its record before the make, its top level untiled - and drawn in its place (d3d8_gl.c h3t4_stage_set) from the same
texels made at the size the disc stores, not resized nor encoded again (RT-4, RT-5): the model shaders' maps (objects,
weapons, vehicles, the Scarab), and every other draw of it through rasterizer_set_texture */
struct h3t4_substitute
{
	unsigned long make;                /* (the make it is of: h3t4.make_serial) */
	long index;                        /* its build bitmap's */
	unsigned long datum;               /* its tag's (0xFFFFFFFF not yet written) */
	struct bitmap record;              /* as before the make made it */
	float scale_mean;
	boolean scaled;
	unsigned char *raw;
	unsigned long raw_size;
	boolean resident, failed;
	unsigned short width, height;
};

enum { H3T4_MAXIMUM_SUBSTITUTES = 4096, H3T4_SUBSTITUTE_IDS = 4096 };

static struct
{
	unsigned long generation;
	long texture_count, record_count;
	struct h3t4_texture *textures;
	struct h3t4_record *records;
	pthread_mutex_t lock;
	boolean lock_made;
	/* (substitutes: the make's bitmaps drawn at their stored size, their texels made as the make makes them) */
	struct h3t4_substitute *substitutes;
	long substitute_count;
	unsigned long make_serial;
	unsigned long long substitute_raw_bytes;
	/* (the draw's) */
	boolean pass_on;
	unsigned long long decoded_bytes;
	long decoded;
} h3t4;

int (*halo_h3t4_texture_bind)(int slot, int id, unsigned long generation, int width, int height, int channels,
	const unsigned char *pixels, int sampler) = NULL;
void (*halo_h3t4_texture_stats)(long *count, unsigned long long *bytes) = NULL;

/* (switches, read once) */
H3_ALIGN static boolean h3t4_switch(char const *name, boolean otherwise)
{
	char const *setting = getenv(name);

	return setting && *setting ? atoi(setting) != 0 : otherwise;
}

H3_ALIGN static boolean h3t4_wanted(void)
{
	static int on = -1;

	if (on < 0)
		on = h3t4_switch("HALO_H3_TEX_ROUND4", TRUE);
	return on != 0;
}

/* (a full level's make begins: a new store - its GL textures are let go as their ids are used again) */
H3_ALIGN static void h3t4_reset(void)
{
	long i;

	if (!h3t4.lock_made)
	{
		pthread_mutex_init(&h3t4.lock, NULL);
		h3t4.lock_made = TRUE;
	}
	pthread_mutex_lock(&h3t4.lock);
	for (i = 0; h3t4.textures && i < h3t4.texture_count; i++)
	{
		free(h3t4.textures[i].raw);
		h3t4.textures[i].raw = NULL;
	}
	h3t4.texture_count = 0;
	h3t4.record_count = 0;
	for (i = 0; h3t4.substitutes && i < h3t4.substitute_count; i++)
	{
		free(h3t4.substitutes[i].raw);
		h3t4.substitutes[i].raw = NULL;
	}
	h3t4.substitute_count = 0;
	h3t4.substitute_raw_bytes = 0;
	h3t4.generation++;
	pthread_mutex_unlock(&h3t4.lock);
	if (!h3t4_wanted())
		return;
	if (!h3t4.textures)
		h3t4.textures = calloc(H3T4_MAXIMUM_TEXTURES, sizeof(*h3t4.textures));
	if (!h3t4.records)
		h3t4.records = calloc(H3T4_MAXIMUM_RECORDS, sizeof(*h3t4.records));
	if (!h3t4.substitutes)
		h3t4.substitutes = calloc(H3T4_MAXIMUM_SUBSTITUTES, sizeof(*h3t4.substitutes));
}

/* (every make, a level's or a part's) */
H3_ALIGN static void h3t4_make_begin(void)
{
	h3t4.make_serial++;
}

/* (bitmap_got, before bitmap_made) a bitmap the make will make again kept as a substitute: the model shaders' and the
rest of the plain colour maps (no sky, water, sprite, generated or composite map); HALO_H3_TEX4_OBJECTS=0 none */
H3_ALIGN static void h3t4_substitute_keep(struct build *build, struct bitmap const *b, unsigned char const *p, float const *scale_mean)
{
	static int on = -1;
	struct h3t4_substitute *u;
	unsigned long size;

	if (on < 0)
		on = h3t4_switch("HALO_H3_TEX4_OBJECTS", TRUE);
	if (!on || !h3t4_wanted() || !h3t4.substitutes || !p || build->menu_level || h3_odst || !b->convert || b->native ||
		(b->mode != 0 && b->mode != 1 && b->mode != 3) || b->generated || b->composite || b->product || b->hazed || b->sprite ||
		b->premultiplied || b->additive || b->white || b->cloud || b->force_alpha || b->tint || b->type != 0 || b->h3_tag == NONE ||
		b->sky_added || b->sky_layer || b->sky_illum || b->sky_lit || b->haze_texel || b->flash || b->armor || b->layer_count > 1 ||
		h3t4.substitute_count >= H3T4_MAXIMUM_SUBSTITUTES)
	{
		return;
	}
	size = mip_bytes(b->format, b->width, b->height);
	if (!size || (b->width == b->made_width && b->height == b->made_height && getenv("HALO_H3_TEX4_RESIZED_ONLY")))
		return;
	u = &h3t4.substitutes[h3t4.substitute_count];
	memset(u, 0, sizeof(*u));
	u->raw = malloc(size);
	if (!u->raw)
		return;
	memcpy(u->raw, p, size);
	u->raw_size = size;
	u->make = h3t4.make_serial;
	u->index = (long)(b - build->bitmaps);
	u->datum = 0xFFFFFFFFUL;
	u->record = *b;
	u->record.kept = NULL;
	u->record.keep = FALSE;
	u->record.held_rgba = NULL;
	u->record.haze_cells = u->record.haze_grid = NULL;
	u->scaled = scale_mean != NULL;
	u->scale_mean = scale_mean ? *scale_mean : 0.0f;
	u->width = b->width;
	u->height = b->height;
	h3t4.substitute_raw_bytes += size;
	h3t4.substitute_count++;
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: substitute %ld %s %ux%u (made %ux%u) format %d mode %d, %llu MB kept", h3t4.substitute_count - 1, b->path,
			b->width, b->height, b->made_width, b->made_height, (int)b->format, (int)b->mode, h3t4.substitute_raw_bytes >> 20);
}

/* (the tags' writer) the build bitmap index's tag */
H3_ALIGN static void h3t4_substitute_datum(long index, unsigned long datum)
{
	long i;

	for (i = h3t4.substitute_count - 1; h3t4.substitutes && i >= 0; i--)
	{
		if (h3t4.substitutes[i].make != h3t4.make_serial)
			break;
		if (h3t4.substitutes[i].index == index)
		{
			long k;

			/* (an older make's substitute of the same tag index is another bitmap: none now) */
			for (k = 0; k < i; k++)
				if (h3t4.substitutes[k].datum == datum && h3t4.substitutes[k].make != h3t4.make_serial)
					h3t4.substitutes[k].datum = 0xFFFFFFFFUL;
			h3t4.substitutes[i].datum = datum;
			return;
		}
	}
}

/* the store's texture of a bitmap tag (read by the make as a mode 8 bitmap): its index, NONE none */
H3_ALIGN static long h3t4_texture(struct build *build, long tag, boolean normal)
{
	long i;

	if (tag == NONE || !h3t4.textures || !h3t4_wanted())
		return NONE;
	for (i = 0; i < h3t4.texture_count; i++)
	{
		if (h3t4.textures[i].h3_tag == tag)
		{
			if (normal)
				h3t4.textures[i].normal = TRUE;
			return i;
		}
	}
	if (h3t4.texture_count >= H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS)
		return NONE;
	i = h3t4.texture_count;
	memset(&h3t4.textures[i], 0, sizeof(h3t4.textures[i]));
	h3t4.textures[i].h3_tag = tag;
	h3t4.textures[i].normal = normal;
	h3t4.textures[i].wanted = TRUE;
	{
		/* (bitmap_for_mode's record of its top level, taken off the build's bitmaps: no tag is made of it - the tags'
		order, which the replays' object digest hashes, as B.2's) */
		long index = bitmap_for_mode(build, tag, 8);

		if (index == NONE || index != build->bitmap_count - 1)
			return NONE;
		h3t4.textures[i].source = build->bitmaps[index];
		build->bitmap_count--;
	}
	h3t4.texture_count++;
	return i;
}

/* (REQUEST_T4: a store texture's top level as read) untiled and kept */
H3_ALIGN static void h3t4_texture_read(long index, unsigned char *p)
{
	struct h3t4_texture *t;
	struct bitmap *b;
	unsigned long size;

	if (!h3t4.textures || index < 0 || index >= h3t4.texture_count || !p)
		return;
	t = &h3t4.textures[index];
	b = &t->source;
	t->read_done = TRUE;
	bitmap_untile(b, p);
	size = mip_bytes(b->format, b->width, b->height);
	if (!size || t->raw || t->resident)
		return;
	t->raw = malloc(size);
	if (!t->raw)
	{
		t->failed = TRUE;
		return;
	}
	memcpy(t->raw, p, size);
	t->raw_size = size;
	t->format = b->format;
	t->width = b->width;
	t->height = b->height;
	t->curve = b->curve;
	if (getenv("HALO_H3_TEX4_LOG"))
	{
		unsigned char *rgba = malloc((unsigned long)b->width * b->height * 4);
		double sum[4] = { 0, 0, 0, 0 };
		unsigned long n = (unsigned long)b->width * b->height, k;
		int c;

		if (rgba && image_decode(b->format, b->width, b->height, p, size, rgba))
			for (k = 0; k < n; k++)
				for (c = 0; c < 4; c++)
					sum[c] += rgba[4 * k + c];
		free(rgba);
		platform_log("h3 tex4: texture %ld %s %ux%u format %d curve %d%s (%lu bytes) mean %.3f %.3f %.3f %.3f", index, b->path, b->width,
			b->height, (int)b->format, (int)b->curve, t->normal ? " normal" : "", size, sum[0] / n / 255.0, sum[1] / n / 255.0,
			sum[2] / n / 255.0, sum[3] / n / 255.0);
	}
}

/* a texture entry's sampler (RT-7): its address mode and filter mode bytes (the render method's texture entry: 0x12
address - 0 wrap, 2 mirror along u, 17 clamp -, 0x13 filter - 0 trilinear, 1 point, 4 anisotropic; INFERRED from the
values seen on Valhalla: 0x12 is 0 or 2, 0x13 0 or 4, the transform's index at 0x16) as d3d8_gl.c's samplers */
H3_ALIGN static unsigned char h3t4_sampler_of(unsigned char const *entry)
{
	unsigned char address, filter;

	if (!entry || h3_odst)
		return 0;
	address = entry[0x12];
	filter = entry[0x13];
	if (filter == 1)
		return 1;
	if (address == 17 || address == 1)
		return 2;
	if (address == 2)
		return 3;
	return 0;
}

/* a render method's texture named name: its store texture, transform (scale and offset), sampler; NONE none */
H3_ALIGN static long h3t4_slot(struct build *build, unsigned long postprocess, long template_tag, char const *name, boolean normal,
	float transform[4], unsigned char *sampler);

/* (RT-6) a texture's offset animated by its render method: its translation functions (kinds 5 x, 6 y) of time, a
transition or a line from their first value to their second over their period, again each period - INFERRED from the
spec's moving offsets (The Ark's sand bump, Sierra 117's vines); others held at the stored offset */
H3_ALIGN static void h3t4_slot_animation(struct build *build, unsigned long postprocess, long template_tag, char const *name,
	float animation[2][3])
{
	int k;

	for (k = 0; k < 2; k++)
	{
		unsigned char d[0x20];
		unsigned long got = 0;
		float period = 0.0f;

		animation[k][0] = animation[k][1] = animation[k][2] = 0.0f;
		if (h3t4_switch("HALO_H3_TEX4_ANIMATION", TRUE) &&
			shader_function_bytes(build, postprocess, template_tag, name, 5 + k, &period, d, sizeof(d), &got) && got >= 0xC &&
			period > 0.001f && period < 100000.0f && (d[0] == 2 || d[0] == 4 || d[0] == 5) && be_float(d + 4) != be_float(d + 8))
		{
			animation[k][0] = be_float(d + 4);
			animation[k][1] = be_float(d + 8);
			animation[k][2] = period;
			if (getenv("HALO_H3_TEX4_LOG"))
				platform_log("h3 tex4:   %s offset %c animated: %.3f to %.3f in %.2f s (function %d)", name, 'x' + k, animation[k][0],
					animation[k][1], period, (int)d[0]);
		}
	}
}

H3_ALIGN static long h3t4_slot(struct build *build, unsigned long postprocess, long template_tag, char const *name, boolean normal,
	float transform[4], unsigned char *sampler)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, texture_count, constant_count, i;
	unsigned long names, textures, constants;

	transform[0] = transform[1] = 1.0f;
	transform[2] = transform[3] = 0.0f;
	*sampler = 0;
	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x10, H3_TEXTURE_SIZE, &texture_count, &textures) ||
		!h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants))
	{
		return NONE;
	}
	for (i = 0; i < name_count && i < texture_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			unsigned char const *texture = h3_cache_at(cache, textures + H3_TEXTURE_SIZE * i, H3_TEXTURE_SIZE);
			signed char index = texture ? (signed char)texture[H3_TEXTURE_TRANSFORM] : -1;
			long tag;
			int k;

			if (!texture)
				return NONE;
			if (index >= 0 && index < constant_count)
			{
				for (k = 0; k < 4; k++)
					transform[k] = h3_cache_readf(cache, constants + 0x10 * index + 4 * k);
				for (k = 0; k < 2; k++)
					if (!(fabsf(transform[k]) > 0.0001f && fabsf(transform[k]) < 10000.0f))
						transform[k] = 1.0f;
				for (k = 2; k < 4; k++)
					if (!(fabsf(transform[k]) < 10000.0f))
						transform[k] = 0.0f;
			}
			*sampler = h3t4_sampler_of(texture);
			tag = h3_cache_tag_from_datum(cache, read32(texture + 0xC));
			if (getenv("HALO_H3_TEX4_LOG") && tag != NONE)
				platform_log("h3 tex4:   %s %s: %.3f %.3f %.3f %.3f, entry %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x", name,
					tag_short_name(h3_cache_tag_name(cache, tag)), transform[0], transform[1], transform[2], transform[3], texture[0x10],
					texture[0x11], texture[0x12], texture[0x13], texture[0x14], texture[0x15], texture[0x16], texture[0x17], texture[0x18],
					texture[0x19], texture[0x1A], texture[0x1B]);
			return h3t4_texture(build, tag, normal);
		}
	}
	return NONE;
}

H3_ALIGN static struct h3t4_record *h3t4_record_new(struct shader *s, int kind, char const *name)
{
	struct h3t4_record *r;
	int k;

	if (!h3t4.records || h3t4.record_count >= H3T4_MAXIMUM_RECORDS)
		return NULL;
	r = &h3t4.records[h3t4.record_count];
	memset(r, 0, sizeof(*r));
	r->kind = (unsigned char)kind;
	for (k = 0; k < H3T4_SLOTS; k++)
	{
		r->texture[k] = NONE;
		r->transform[k][0] = r->transform[k][1] = 1.0f;
	}
	r->tint[0] = r->tint[1] = r->tint[2] = 1.0f;
	r->add_colour[0] = r->add_colour[1] = r->add_colour[2] = 1.0f;
	r->base_scale[0] = r->base_scale[1] = 1.0f;
	snprintf(r->name, sizeof(r->name), "%s", name);
	(void)s;
	return r;
}

/* (shader_index, a terrain made a composite) its record: the blend map and every layer's maps */
H3_ALIGN static void h3t4_terrain(struct build *build, struct shader *s, unsigned long postprocess, long template_tag, char const *name)
{
	struct h3t4_record *r;
	float transform[4];
	unsigned char sampler;
	long blend;
	int i;

	if (!h3t4_wanted() || !h3t4_switch("HALO_H3_TEX4_TERRAIN", TRUE) || build->menu_level || h3_odst)
		return;
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: terrain %s", name);
	blend = h3t4_slot(build, postprocess, template_tag, "blend_map", FALSE, transform, &sampler);
	if (blend == NONE || !(r = h3t4_record_new(s, _h3t4_terrain, name)))
		return;
	r->texture[0] = (short)blend;
	memcpy(r->transform[0], transform, sizeof(transform));
	r->sampler[0] = sampler;
	for (i = 0; i < 4; i++)
	{
		static char const *const names[4][4] =
		{
			{ "base_map_m_0", "detail_map_m_0", "bump_map_m_0", "detail_bump_m_0" },
			{ "base_map_m_1", "detail_map_m_1", "bump_map_m_1", "detail_bump_m_1" },
			{ "base_map_m_2", "detail_map_m_2", "bump_map_m_2", "detail_bump_m_2" },
			{ "base_map_m_3", "detail_map_m_3", "bump_map_m_3", "detail_bump_m_3" },
		};
		int k;

		for (k = 0; k < 4; k++)
		{
			long t = h3t4_slot(build, postprocess, template_tag, names[i][k], k >= 2, transform, &sampler);

			r->texture[1 + 4 * i + k] = (short)t;
			memcpy(r->transform[1 + 4 * i + k], transform, sizeof(transform));
			r->sampler[1 + 4 * i + k] = sampler;
			if (t != NONE)
				h3t4_slot_animation(build, postprocess, template_tag, names[i][k], r->animation[1 + 4 * i + k]);
		}
		if (r->texture[1 + 4 * i] != NONE)
			r->layers |= (unsigned char)(1 << i);
	}
	if (!r->layers)
		return;
	s->t4_record_plus_one = (short)(h3t4.record_count + 1);
	h3t4.record_count++;
}

/* (shader_index, a plain material - albedo default or two_detail, opaque, its base drawn lit) its record */
H3_ALIGN static void h3t4_plain(struct build *build, struct shader *s, unsigned long postprocess, long template_tag, char const *name,
	unsigned long group_tag, int albedo)
{
	struct h3t4_record *r;
	float transform[4];
	unsigned char sampler;
	long base;
	struct bitmap const *b;
	int k;

	if (!h3t4_wanted() || !h3t4_switch("HALO_H3_TEX4_PLAIN", TRUE) || build->menu_level || h3_odst || s->t4_record_plus_one)
		return;
	if ((group_tag != 'rmsh' && group_tag != 'rmtr') || s->water || s->dome || s->blended || s->blend || s->bitmap == NONE ||
		s->group != 'senv' || (albedo != 0 && albedo != 7))
	{
		return;
	}
	b = &build->bitmaps[s->bitmap];
	if (b->generated || b->composite || b->product || (b->mode != 0 && b->mode != 3))
		return;
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: plain %s (albedo %d)", name, albedo);
	base = h3t4_slot(build, postprocess, template_tag, "base_map", FALSE, transform, &sampler);
	if (base == NONE || !(r = h3t4_record_new(s, _h3t4_plain, name)))
		return;
	r->texture[0] = (short)base;
	memcpy(r->transform[0], transform, sizeof(transform));
	r->sampler[0] = sampler;
	h3t4_slot_animation(build, postprocess, template_tag, "base_map", r->animation[0]);
	{
		static char const *const names[4] = { "detail_map", "detail_map2", "bump_map", "bump_detail_map" };

		for (k = 0; k < 4; k++)
		{
			long t = h3t4_slot(build, postprocess, template_tag, names[k], k >= 2, transform, &sampler);

			/* (a second detail only where the template multiplies it in: two_detail) */
			if (k == 1 && albedo != 7)
				t = NONE;
			r->texture[1 + k] = (short)t;
			memcpy(r->transform[1 + k], transform, sizeof(transform));
			r->sampler[1 + k] = sampler;
			if (t != NONE)
				h3t4_slot_animation(build, postprocess, template_tag, names[k], r->animation[1 + k]);
		}
	}
	b = &build->bitmaps[s->bitmap];
	if (b->tint_key)
	{
		for (k = 0; k < 3; k++)
		{
			r->tint[k] = b->material_tint[k];
			r->add_colour[k] = b->material_add_colour[k];
		}
		r->add = b->material_add;
		r->add_by_alpha = b->add_by_alpha;
	}
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: plain %s: tint %.3f %.3f %.3f add %.3f (%.2f %.2f %.2f%s), base bitmap %s mode %d mean %.3f %.3f %.3f %.3f", name,
			r->tint[0], r->tint[1], r->tint[2], r->add, r->add_colour[0], r->add_colour[1], r->add_colour[2], r->add_by_alpha ? " by alpha" : "",
			b->path, (int)b->mode, b->mean[0], b->mean[1], b->mean[2], b->mean[3]);
	r->base_scale[0] = s->base_scale[0] != 0.0f ? s->base_scale[0] : 1.0f;
	r->base_scale[1] = s->base_scale[1] != 0.0f ? s->base_scale[1] : 1.0f;
	s->t4_record_plus_one = (short)(h3t4.record_count + 1);
	h3t4.record_count++;
}

/* (the senv's writer) its record named at 0x98 */
H3_ALIGN static void h3t4_shader_write(unsigned char *senv, struct shader const *s)
{
	if (!senv || !s->t4_record_plus_one || !h3t4_wanted())
		return;
	write32(senv + H3T4_SENV_OFFSET, H3T4_MAGIC);
	write32(senv + H3T4_SENV_OFFSET + 4, (unsigned long)(s->t4_record_plus_one - 1));
	write32(senv + H3T4_SENV_OFFSET + 8, h3t4.generation);
}

/* ---------- where they are drawn (the render thread) */

H3_ALIGN static struct h3t4_record const *h3t4_record_of(void const *shader_environment)
{
	unsigned char const *senv = shader_environment;
	unsigned long index;

	if (!senv || !h3t4.records || read32(senv + H3T4_SENV_OFFSET) != H3T4_MAGIC ||
		read32(senv + H3T4_SENV_OFFSET + 8) != h3t4.generation)
	{
		return NULL;
	}
	index = read32(senv + H3T4_SENV_OFFSET + 4);
	return index < (unsigned long)h3t4.record_count ? &h3t4.records[index] : NULL;
}

/* a store texture bound at extra slot slot: decoded and made the first time. FALSE: not drawable */
H3_ALIGN static boolean h3t4_bind(int slot, long index, unsigned char sampler)
{
	struct h3t4_texture *t;
	unsigned char *rgba = NULL, *pixels = NULL;
	boolean ok;

	if (index < 0 || index >= h3t4.texture_count || !halo_h3t4_texture_bind)
		return FALSE;
	t = &h3t4.textures[index];
	if (t->failed)
		return FALSE;
	if (t->resident)
		return halo_h3t4_texture_bind(slot, (int)index, h3t4.generation, t->width, t->height, t->normal ? 2 : 4, NULL, sampler) != 0;
	pthread_mutex_lock(&h3t4.lock);
	if (!t->raw || !t->width || !t->height)
	{
		pthread_mutex_unlock(&h3t4.lock);
		return FALSE;
	}
	rgba = malloc((unsigned long)t->width * t->height * 4);
	if (!rgba || !image_decode(t->format, t->width, t->height, t->raw, t->raw_size, rgba))
	{
		free(rgba);
		t->failed = TRUE;
		pthread_mutex_unlock(&h3t4.lock);
		platform_log("h3 tex4: texture %ld (format %d, %ux%u) could not be decoded", index, (int)t->format, t->width, t->height);
		return FALSE;
	}
	pixels = rgba;
	if (t->normal)
	{
		/* (two channels: x, y) */
		unsigned long n = (unsigned long)t->width * t->height, i;

		for (i = 0; i < n; i++)
		{
			rgba[2 * i] = rgba[4 * i];
			rgba[2 * i + 1] = rgba[4 * i + 1];
		}
	}
	ok = halo_h3t4_texture_bind(slot, (int)index, h3t4.generation, t->width, t->height, t->normal ? 2 : 4, pixels, sampler) != 0;
	if (ok)
	{
		t->resident = TRUE;
		h3t4.decoded++;
		h3t4.decoded_bytes += (unsigned long long)t->width * t->height * (t->normal ? 2 : 4);
		free(t->raw);
		t->raw = NULL;
	}
	pthread_mutex_unlock(&h3t4.lock);
	free(rgba);
	if (getenv("HALO_H3_TEX4_LOG") && ok && (h3t4.decoded & 31) == 1 && halo_h3t4_texture_stats)
	{
		long count = 0;
		unsigned long long bytes = 0;

		halo_h3t4_texture_stats(&count, &bytes);
		platform_log("h3 tex4: %ld textures made, %llu MB (mips included)", count, bytes >> 20);
	}
	return ok;
}

/* (the curve code a slot's map is read through: 0 about gamma 2 (xRGB, gamma 2, unknown), 1 linear, 2 sRGB) */
H3_ALIGN static float h3t4_curve(long index)
{
	unsigned char curve = index >= 0 && index < h3t4.texture_count ? h3t4.textures[index].curve : 0;

	if (getenv("HALO_H3_CURVES") && !atoi(getenv("HALO_H3_CURVES")))
		return 0.0f;
	return curve == 3 ? 1.0f : curve == 5 ? 2.0f : 0.0f;
}

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);

/* the passes' programs. h2u (the caller's u[k] is h2u[k + 1]): 1 kind (1 plain, 2 terrain), layers mask, debug,
detail multiplier; 2 the base scale the vertices carry (x y), the bump scale the lightmap pass's T0 carries (x y);
3 tint rgb, add; 4 add colour rgb, add by alpha; 5..21 the slots' transforms; 22..26 the slots' curves (4 a vec4);
27..31 the slots' present flags (4 a vec4); 32 the material colour (lightmap pass), relief strength */
#define H3T4_SOURCE_HEAD \
	"#version 450 core\n" \
	"in vec4 xD0;\n" \
	"in vec4 xD1;\n" \
	"in vec4 xT0;\n" \
	"in vec4 xT1;\n" \
	"in vec4 xT2;\n" \
	"in vec4 xT3;\n" \
	"in float xFog;\n" \
	"layout(location = 0) out vec4 fragment_color;\n" \
	"uniform vec4 texture_scale[4];\n" \
	"uniform vec4 h2u[35];\n" \
	"uniform sampler2D tex4;\nuniform sampler2D tex5;\nuniform sampler2D tex6;\nuniform sampler2D tex7;\nuniform sampler2D tex8;\n" \
	"uniform sampler2D tex9;\nuniform sampler2D tex10;\nuniform sampler2D tex11;\nuniform sampler2D tex12;\n" \
	"vec2 xf(int i, vec2 uv) { return uv * h2u[5 + i].xy + h2u[5 + i].zw; }\n" \
	"float curve_of(int i) { return h2u[22 + i / 4][i % 4]; }\n" \
	"float has(int i) { return h2u[27 + i / 4][i % 4]; }\n" \
	"vec3 lin(vec3 v, int i)\n" \
	"{\n" \
	"	float c = curve_of(i);\n" \
	"	if (c < 0.5) return v * v;\n" \
	"	if (c < 1.5) return v;\n" \
	"	return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v));\n" \
	"}\n" \
	"vec4 weights(vec4 b)\n" \
	"{\n" \
	"	vec4 present = vec4(has(1), has(5), has(9), has(13));\n" \
	"	vec4 w = b * present;\n" \
	"	float sum = w.x + w.y + w.z + w.w;\n" \
	"	if (sum <= 0.0001) return present.x > 0.5 ? vec4(1.0, 0.0, 0.0, 0.0) : present.y > 0.5 ? vec4(0.0, 1.0, 0.0, 0.0) :\n" \
	"		present.z > 0.5 ? vec4(0.0, 0.0, 1.0, 0.0) : vec4(0.0, 0.0, 0.0, 1.0);\n" \
	"	return w / sum;\n" \
	"}\n"

/* the texture pass: terrain units tex4 blend, tex5..tex12 the layers' base and detail (2 a layer); plain tex4 base,
tex5 detail, tex6 detail 2 */
static char const h3t4_texture_source[] =
	H3T4_SOURCE_HEAD
	"vec3 layer(sampler2D b, sampler2D d, int i, vec2 uv, inout float a)\n"
	"{\n"
	"	vec4 bt = texture(b, xf(1 + 4 * i, uv));\n"
	"	vec4 dt = has(2 + 4 * i) > 0.5 ? texture(d, xf(2 + 4 * i, uv)) : vec4(1.0);\n"
	"	a = bt.a * dt.a;\n"
	"	return lin(bt.rgb, 1 + 4 * i) * (has(2 + 4 * i) > 0.5 ? lin(dt.rgb, 2 + 4 * i) : vec3(1.0));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = xT0.xy / h2u[2].xy;\n"
	"	vec3 albedo;\n"
	"	vec3 detail = vec3(1.0);\n"
	"	float alpha;\n"
	"	if (h2u[1].x > 1.5)\n"
	"	{\n"
	"		vec4 w = weights(texture(tex4, xf(0, uv)));\n"
	"		float a0 = 1.0, a1 = 1.0, a2 = 1.0, a3 = 1.0;\n"
	"		vec3 l0 = layer(tex5, tex6, 0, uv, a0), l1 = layer(tex7, tex8, 1, uv, a1);\n"
	"		vec3 l2 = layer(tex9, tex10, 2, uv, a2), l3 = layer(tex11, tex12, 3, uv, a3);\n"
	"		albedo = w.x * l0 + w.y * l1 + w.z * l2 + w.w * l3;\n"
	"		alpha = w.x * a0 + w.y * a1 + w.z * a2 + w.w * a3;\n"
	"		if (h2u[1].z > 0.5 && h2u[1].z < 1.5) { fragment_color = vec4(w.rgb, 1.0); return; }\n"
	"		if (h2u[1].z > 1.5 && h2u[1].z < 2.5) { fragment_color = vec4(sqrt(l0), 1.0); return; }\n"
	"	}\n"
	"	else\n"
	"	{\n"
	"		vec4 bt = texture(tex4, xf(0, uv));\n"
	"		vec4 dt = has(1) > 0.5 ? texture(tex5, xf(1, uv)) : vec4(1.0);\n"
	"		vec4 d2 = has(2) > 0.5 ? texture(tex6, xf(2, uv)) : vec4(1.0);\n"
	"		detail = (has(1) > 0.5 ? lin(dt.rgb, 1) : vec3(1.0)) * (has(2) > 0.5 ? lin(d2.rgb, 2) * h2u[1].w : vec3(1.0));\n"
	"		albedo = lin(bt.rgb, 0) * detail;\n"
	"		alpha = bt.a * dt.a * d2.a;\n"
	"		if (h2u[1].z > 4.5 && h2u[1].z < 5.5) { fragment_color = vec4(sqrt(lin(bt.rgb, 0)), 1.0); return; }\n"
	"		if (h2u[1].z > 5.5 && h2u[1].z < 6.5) { fragment_color = vec4(sqrt(clamp(lin(dt.rgb, 1) * h2u[1].w * 0.5, 0.0, 1.0)), 1.0); return; }\n"
	"		if (h2u[1].z > 6.5 && h2u[1].z < 7.5) { fragment_color = vec4(sqrt(h2u[3].rgb), 1.0); return; }\n"
	"		if (h2u[1].z > 7.5 && h2u[1].z < 8.5) { fragment_color = vec4(fract(uv), 0.0, 1.0); return; }\n"
	"	}\n"
	"	albedo *= h2u[1].w * h2u[3].rgb;\n"
	"	vec3 added = h2u[3].w * h2u[4].rgb * (h2u[4].w > 0.5 ? alpha : 1.0);\n"
	"	albedo += h2u[33].y > 0.5 && h2u[1].x < 1.5 ? added * detail * h2u[1].w : added;\n"
	"	if (h2u[33].x > 0.5) alpha = 1.0;\n"
	"	if (h2u[1].z > 2.5 && h2u[1].z < 3.5) { fragment_color = vec4(sqrt(albedo * 0.25), 1.0); return; }\n"
	"	fragment_color = vec4(sqrt(clamp(albedo, 0.0, 1.0)), clamp(alpha, 0.0, 1.0));\n"
	"}\n";

/* the lightmap pass's relief: tex2 the lightmap, tex3 the normalization cube (the draw's own); terrain units tex4 blend,
tex5..tex12 the layers' bump and detail bump (2 a layer); plain tex5 bump, tex6 detail bump; tex0 the draw's bump (its
alpha the alpha test's). As h2_material_lightmap_program: r1.a = a(N.L - Lz), lit = c + c r1.a, times the colour */
static char const h3t4_lightmap_source[] =
	H3T4_SOURCE_HEAD
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex2;\n"
	"uniform samplerCube tex3;\n"
	"vec3 slope(sampler2D b, sampler2D d, int i, vec2 uv)\n"
	"{\n"
	"	vec2 s = has(3 + 4 * i) > 0.5 ? texture(b, xf(3 + 4 * i, uv)).rg * 2.0 - 1.0 : vec2(0.0);\n"
	"	if (has(4 + 4 * i) > 0.5) s += texture(d, xf(4 + 4 * i, uv)).rg * 2.0 - 1.0;\n"
	"	return vec3(s, sqrt(max(1.0 - dot(s, s), 0.0)));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = xT0.xy / h2u[2].zw;\n"
	"	vec3 n;\n"
	"	if (h2u[1].x > 1.5)\n"
	"	{\n"
	"		vec4 w = weights(texture(tex4, xf(0, uv)));\n"
	"		n = w.x * slope(tex5, tex6, 0, uv) + w.y * slope(tex7, tex8, 1, uv) + w.z * slope(tex9, tex10, 2, uv) + w.w * slope(tex11, tex12, 3, uv);\n"
	"	}\n"
	"	else\n"
	"	{\n"
	"		vec2 b = has(3) > 0.5 ? texture(tex5, xf(3, uv)).rg * 2.0 - 1.0 : vec2(0.0);\n"
	"		float bz = sqrt(max(1.0 - dot(b, b), 0.0));\n"
	"		if (has(4) > 0.5) b += texture(tex6, xf(4, uv)).rg * 2.0 - 1.0;\n"
	"		n = vec3(b, bz);\n"
	"	}\n"
	"	n = normalize(n + vec3(0.0, 0.0, 1e-5));\n"
	"	vec3 l = texture(tex3, xT3.xyz).rgb * 2.0 - 1.0;\n"
	"	vec3 c = texture(tex2, xT2.xy * texture_scale[2].xy).rgb;\n"
	"	float relief = clamp(clamp(xD0.a * clamp(dot(n, l) - l.z, -1.0, 1.0), -1.0, 1.0) * h2u[32].w, -1.0, 1.0);\n"
	"	vec3 lit = clamp(c + c * relief, -1.0, 1.0);\n"
	"	if (h2u[1].z > 3.5 && h2u[1].z < 4.5) { fragment_color = vec4(n * 0.5 + 0.5, 1.0); return; }\n"
	"	fragment_color = vec4(clamp(lit * h2u[32].rgb, 0.0, 1.0), texture(tex0, xT0.xy * texture_scale[0].xy).a);\n"
	"}\n";

static float h3t4_uniforms[34][4];

/* the record's slots bound (units tex4.. in order of slots[]) and its uniforms made; FALSE: one would not bind */
H3_ALIGN static boolean h3t4_prepare(struct h3t4_record const *r, int const *slots, int slot_count, float time)
{
	int i, unit = 0;
	float (*u)[4] = h3t4_uniforms;

	memset(h3t4_uniforms, 0, sizeof(h3t4_uniforms));
	halo_custom_fragment_extra(-1, 0, 0);
	for (i = 0; i < slot_count; i++, unit++)
	{
		int s = slots[i];

		if (s < 0)
			continue;
		if (r->texture[s] == NONE)
			continue;
		if (!h3t4_bind(unit, r->texture[s], r->sampler[s]))
		{
			/* (a terrain layer's map not drawable: drawn as missing, the layer kept for its weight) */
			if (r->kind == _h3t4_terrain && s != 0)
				continue;
			halo_custom_fragment_extra(-1, 0, 0);
			return FALSE;
		}
		u[26 + s / 4][s % 4] = 1.0f;
	}
	{
		static float debug = -1.0f, multiplier = -1.0f;

		if (debug < 0.0f)
		{
			debug = getenv("HALO_H3_TEX4_DEBUG") ? (float)atof(getenv("HALO_H3_TEX4_DEBUG")) : 0.0f;
			multiplier = env_float("HALO_H3_DETAIL_MULTIPLIER", 4.59479f);
		}
		u[0][0] = (float)r->kind;
		u[0][1] = (float)r->layers;
		u[0][2] = debug;
		u[0][3] = multiplier;
	}
	{
		static int alpha_one = -1, add_detail = -1;

		if (alpha_one < 0)
		{
			alpha_one = h3t4_switch("HALO_H3_TEX4_ALPHA_ONE", FALSE);
			add_detail = h3t4_switch("HALO_H3_TEX4_ADD_DETAIL", FALSE);
		}
		u[32][0] = alpha_one ? 1.0f : 0.0f;
		u[32][1] = add_detail ? 1.0f : 0.0f;
	}
	u[1][0] = r->base_scale[0];
	u[1][1] = r->base_scale[1];
	u[1][2] = u[1][3] = 1.0f;
	for (i = 0; i < 3; i++)
	{
		u[2][i] = r->tint[i];
		u[3][i] = r->add_colour[i];
	}
	u[2][3] = r->add;
	u[3][3] = r->add_by_alpha ? 1.0f : 0.0f;
	for (i = 0; i < H3T4_SLOTS; i++)
	{
		int k;

		memcpy(u[4 + i], r->transform[i], sizeof(u[4 + i]));
		u[21 + i / 4][i % 4] = h3t4_curve(r->texture[i]);
		for (k = 0; k < 2; k++)
		{
			float const *a = r->animation[i][k];

			if (a[2] > 0.0f)
			{
				float f = time / a[2];

				u[4 + i][2 + k] = a[0] + (a[1] - a[0]) * (f - floorf(f));
			}
		}
	}
	return TRUE;
}

/* (rasterizer_xbox_environment.c's texture pass, normal drawing mode) TRUE: the record's program set for the draw */
boolean h3_tex4_texture_pass(void const *shader_environment, int normal_mode, float time)
{
	struct h3t4_record const *r;
	static int const terrain_slots[9] = { 0, 1, 2, 5, 6, 9, 10, 13, 14 };
	static int const plain_slots[3] = { 0, 1, 2 };

	h3t4.pass_on = FALSE;
	if (!normal_mode || !halo_custom_fragment_program || !halo_custom_fragment_extra || !(r = h3t4_record_of(shader_environment)))
		return FALSE;
	if (!h3t4_prepare(r, r->kind == _h3t4_terrain ? terrain_slots : plain_slots, r->kind == _h3t4_terrain ? 9 : 3, time))
		return FALSE;
	halo_custom_fragment_program(h3t4_texture_source, &h3t4_uniforms[0][0], 34);
	h3t4.pass_on = TRUE;
	return TRUE;
}

/* (its lightmap pass, the extension's relief drawn: lightmap present, normal mode, no self-illumination in it)
TRUE: the record's normals drawn by the pass. material_color: the pass's colour (ARGB); bump_scale: the T0
coordinates' scale (the senv's runtime bump map scale) */
boolean h3_tex4_lightmap_pass(void const *shader_environment, unsigned long material_color, float const *bump_scale, short self_illumination_map,
	int lightmap_ok, float time)
{
	struct h3t4_record const *r;
	struct h2_material_extension const *extension;
	static int const terrain_slots[9] = { 0, 3, 4, 7, 8, 11, 12, 15, 16 };
	static int const plain_slots[3] = { -1, 3, 4 };
	static int relief_on = -1;

	h3t4.pass_on = FALSE;
	if (relief_on < 0)
		relief_on = h3t4_switch("HALO_H3_TEX4_RELIEF", TRUE);
	if (!relief_on || !lightmap_ok || !halo_custom_fragment_program || !halo_custom_fragment_extra || !(r = h3t4_record_of(shader_environment)) ||
		!(extension = h2_material_extension_get(shader_environment)) || !(extension->flags & _h2_material_relative_bump_bit) ||
		h2_materials_tier() == _h2_materials_cheap)
	{
		return FALSE;
	}
	if (self_illumination_map != NONE && !(extension->flags & _h2_material_glow_added_bit))
		return FALSE;
	if (r->kind == _h3t4_plain && r->texture[3] == NONE)
		return FALSE;
	if (!h3t4_prepare(r, r->kind == _h3t4_terrain ? terrain_slots : plain_slots, r->kind == _h3t4_terrain ? 9 : 3, time))
		return FALSE;
	h3t4_uniforms[1][2] = bump_scale && bump_scale[0] != 0.0f ? bump_scale[0] : 1.0f;
	h3t4_uniforms[1][3] = bump_scale && bump_scale[1] != 0.0f ? bump_scale[1] : 1.0f;
	h3t4_uniforms[31][0] = (float)((material_color >> 16) & 255) / 255.0f;
	h3t4_uniforms[31][1] = (float)((material_color >> 8) & 255) / 255.0f;
	h3t4_uniforms[31][2] = (float)(material_color & 255) / 255.0f;
	/* (the relief's strength: the extension's, relief_once here - Halo 3's materials) */
	h3t4_uniforms[31][3] = (extension->flags & _h2_material_relief_once_bit) ? 1.0f : (float)h2_material_level_relief();
	halo_custom_fragment_program(h3t4_lightmap_source, &h3t4_uniforms[0][0], 34);
	h3t4.pass_on = TRUE;
	return TRUE;
}

void (*halo_h3t4_stage_set)(int stage, void const *texture, int id, unsigned long generation, int width, int height,
	const unsigned char *pixels) = NULL;

/* (rasterizer_xbox.c rasterizer_set_texture_bitmap_data, HALO3_HOOK_TEX4_STAGE: a bitmap set at a stage) its
substitute drawn there, made the first time it is */
void h3_tex4_stage(short stage, long tag_index, short width, short height, void const *texture)
{
	struct h3t4_substitute *u = NULL;
	long i;
	static long last = -1;

	if (!halo_h3t4_stage_set || !texture || !h3t4.substitutes || !h3t4.substitute_count || tag_index == NONE)
		return;
	/* (the last one found first: a model's parts set the same maps again and again) */
	/* (a part made in play may give a tag index another part's bitmap had: the made sides must be the tag's too) */
#define H3T4_SUBSTITUTE_IS(v) ((v)->datum == (unsigned long)tag_index && (v)->record.made_width == (unsigned short)width && \
	(v)->record.made_height == (unsigned short)height)
	if (last >= 0 && last < h3t4.substitute_count && H3T4_SUBSTITUTE_IS(&h3t4.substitutes[last]))
		u = &h3t4.substitutes[last];
	for (i = h3t4.substitute_count - 1; !u && i >= 0; i--)
	{
		if (H3T4_SUBSTITUTE_IS(&h3t4.substitutes[i]))
		{
			u = &h3t4.substitutes[i];
			last = i;
		}
	}
	if (!u || u->failed)
	{
		halo_h3t4_stage_set(stage, NULL, -1, 0, 0, 0, NULL);
		return;
	}
	if (!u->resident)
	{
		struct bitmap copy = u->record;
		unsigned char *source = u->raw ? malloc(u->raw_size + 16) : NULL;
		unsigned char *made = NULL;
		unsigned long got = 0;
		boolean ok;

		if (!source)
		{
			u->failed = TRUE;
			return;
		}
		memcpy(source, u->raw, u->raw_size);
		copy.convert = TRUE;
		copy.made_width = copy.width;
		copy.made_height = copy.height;
		pthread_mutex_lock(&h3t4.lock);
		h3t4_captured = NULL;
		h3t4_capturing = TRUE;
		(void)bitmap_made(&copy, u->scaled ? &u->scale_mean : NULL, FALSE, source, &got, &made);
		h3t4_capturing = FALSE;
		pthread_mutex_unlock(&h3t4.lock);
		free(made);
		free(source);
		if (!h3t4_captured)
		{
			u->failed = TRUE;
			platform_log("h3 tex4: substitute %s could not be made", u->record.path);
			return;
		}
		/* (the sides the texels were made at: the made ones, whatever the record said) */
		u->width = (unsigned short)h3t4_captured_width;
		u->height = (unsigned short)h3t4_captured_height;
		if (getenv("HALO_H3_TEX4_LOG"))
			platform_log("h3 tex4: substitute %s made %ux%u (record %ux%u)", u->record.path, u->width, u->height, u->record.width,
				u->record.height);
		halo_h3t4_stage_set(stage, texture, (int)(H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS + (u - h3t4.substitutes)), h3t4.generation,
			u->width, u->height, h3t4_captured);
		ok = TRUE;
		free(h3t4_captured);
		h3t4_captured = NULL;
		u->resident = ok;
		free(u->raw);
		u->raw = NULL;
		return;
	}
	halo_h3t4_stage_set(stage, texture, (int)(H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS + (u - h3t4.substitutes)), h3t4.generation,
		u->width, u->height, NULL);
}

/* (after the draw) the translated programs again */
void h3_tex4_pass_end(void)
{
	if (!h3t4.pass_on)
		return;
	h3t4.pass_on = FALSE;
	halo_custom_fragment_program(NULL, NULL, 0);
	halo_custom_fragment_extra(-1, 0, 0);
}
