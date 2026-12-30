/*
H3_CUBE.INC (included by h3_level.c after h3_obj8.inc)

The level's own cube maps, for objects' reflections.
*/

/* ---------- the level's own cube maps for objects' reflections

"The cube is one of the level's own cube maps (each BSP's *_cubemaps bitmap: Valhalla 55 cubes at 128x128, The Storm's
BSPs 7-17 cubes of 32/64/128; DXT5, R, G, B through the 360 curve, alpha straight). Two are bound (the object's nearest
two) and mixed by dynamic_environment_blend (1.0 = all the first in every capture)." Each cube of the bitmap (one image
each, type 2) is read at the make - its six faces' top levels (the 360's optional page: each face tiled on its own,
untiled and decoded as the main menu's cube reader does) - and kept as one store texture (h3_tex4.inc), the six faces
side by side in D3D's order (+x -x +y -y +z -z), 6 side x side, 8-bit as stored (its curve applied in the program,
its mips made by h3t4_bind). Which cube an object takes: the BSP's clusters each hold points naming a cube
(h3cube_positions; INFERRED from the tags, Sandtrap: 51 points for its 26 cubes); the object's (its bounding sphere's
centre) nearest point's cube is drawn by h3_obj8.inc (blend 1.0: the second cube's share is 0, so it is not bound).
The BSP's bitmap: <scenario>_<BSP name>_cubemaps (h3cube_bitmap_of). Before: no level cube; the environment term was a stand-in (the probe's light at the reflection).
HALO_H3_LEVEL_CUBES=0: none read (the stand-in). */

enum { H3CUBE_MAXIMUM = 512 };
static struct
{
	pthread_mutex_t lock;
	long count;
	unsigned long generation;              /* (h3t4.generation they were made in) */
	struct h3cube_entry { float position[3]; long texture; int side; boolean placed; } cubes[H3CUBE_MAXIMUM];
	/* (the clusters' points, each naming a cube: entry index) */
	long point_count;
	struct h3cube_point { float position[3]; long entry; long cluster; } points[4096];
	/* (every BSP's clusters' bounds - x0 x1 y0 y1 z0 z1 - the point lists' owners) */
	long cluster_count;
	float cluster_bounds[2048][6];
} h3cube = { PTHREAD_MUTEX_INITIALIZER };

/* (read from the tags and the resources' bytes) a 360 bitmap's images are 0x38 bytes apart. A bitmap of many small
cubes (Sandtrap's, Last Resort's, Valhalla's, the campaign's) has no resource per image (+0x8C empty) but shared ones
(+0x98, 8 bytes each): two cubes in each; the image's bytes 0x16 / 0x17 are the shared resource and the cube's slot in
it (0, 1). Each face is tiled as a surface of its own side (the row pitch rounded up to 32 blocks); where each cube
begins: h3cube_pair_place. The reader before took the second cube at blocks (16, 8) of the first's face tile, which is
right only for two 32-pixel cubes: Last Resort's 13 second cubes read about 40 times too bright (the brightness check
left them out), Valhalla's 27 read parts of the first cube, and the campaign's mixed pairs read either */
enum { H3CUBE_IMAGE_STRIDE = 0x38 };

/* a bitmap's image's header and its resource's bytes (the 360's optional page where it has one, else the required); NULL
none; slot out: -1 its own resource, else its slot in a shared one */
H3_ALIGN static unsigned char *h3cube_image_bytes_page(struct build *build, long tag, long image_index, unsigned char image[0x30],
	unsigned long *size, int *slot, boolean required, boolean *has_optional);

H3_ALIGN static unsigned char *h3cube_image_bytes(struct build *build, long tag, long image_index, unsigned char image[0x30], unsigned long *size,
	int *slot)
{
	boolean has_optional;

	return h3cube_image_bytes_page(build, tag, image_index, image, size, slot, FALSE, &has_optional);
}

/* the same, the required page's bytes when required; has_optional out: whether a 360 resource has an optional page */
H3_ALIGN static unsigned char *h3cube_image_bytes_page(struct build *build, long tag, long image_index, unsigned char image[0x30],
	unsigned long *size, int *slot, boolean required, boolean *has_optional)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count, resources_count = 0, shared_count = 0, which;
	unsigned long images, resources = 0, shared = 0;
	struct h3_resource r;
	struct h3_page_request request;
	char why[160];

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || image_index >= count ||
		!h3_cache_read(cache, images + H3CUBE_IMAGE_STRIDE * (unsigned long)image_index, 0x30, image))
	{
		return NULL;
	}
	h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resources);
	h3_cache_block(cache, t.address + 0x98, 8, &shared_count, &shared);
	if (image_index < resources_count)
	{
		*slot = -1;
		which = (long)(h3_cache_read32(cache, resources + 8 * (unsigned long)image_index) & 0xFFFF);
	}
	else
	{
		/* (the word at 0x14 as the tag holds it: its top byte the slot, the next the shared resource - Sandtrap's images
		0, 1, 2: 0x00000100, 0x01000100, 0x00010100) */
		unsigned long word = h3_cache_read32(cache, images + H3CUBE_IMAGE_STRIDE * (unsigned long)image_index + 0x14);
		unsigned long in_slot = (word >> 24) & 0xFF, shared_index = (word >> 16) & 0xFF;

		if (shared_index >= (unsigned long)shared_count || in_slot > 1)
			return NULL;
		*slot = (int)in_slot;
		which = (long)(h3_cache_read32(cache, shared + 8 * shared_index) & 0xFFFF);
	}
	if (!h3_cache_resource_get(cache, which, &r))
		return NULL;
	memset(&request, 0, sizeof(request));
	request.page = r.page[0];
	request.offset = r.offset[0];
	request.size = h3_resource_read32(&r, 0);
	if (request.size > r.size[0])
		request.size = r.size[0];
	*has_optional = h3_x360 && r.page[1] != NONE && h3_resource_read32(&r, 0x14) > 0;
	if (*has_optional && !required)
	{
		request.page = r.page[1];
		request.offset = r.offset[1];
		request.size = h3_resource_read32(&r, 0x14);
		if (request.size > r.size[1])
			request.size = r.size[1];
	}
	h3_resource_free(&r);
	if (request.page == NONE || !request.size || request.size > (16UL << 20) ||
		!h3_cache_pages_read(cache, &request, 1, why, sizeof(why), NULL) || !request.got)
	{
		free(request.out);
		return NULL;
	}
	*size = request.size;
	return request.out;
}

/* (an Xbox 360 map's shared resource) where a cube of a pair (image_index, slot) begins: whether in the required page
and at which byte. Read from the resources and matched against the same cubes on MCC's files: the larger cube of the
pair (slot 0 when the sides are equal) is laid out level by level - its top level in the optional page where there is
one, else first in the required page; each level six 32 x 32 block tiles, one face a tile. The smaller cube's top level
shares the larger's top level when the sides are equal, else the larger's second level (Sierra 117's 32-pixel cube
beside a 128-pixel one shares its 64-pixel level): half a tile on in each face's tile where the larger's faces there
are under 32 blocks, the six tiles after the larger's where they fill their tile. Seen: Sandtrap 32 + 32, Last Resort
64 + 64, Valhalla 128 + 128 (optional page), Construct 64 + 32, Sierra 117 32 + 64, 64 + 128, 128 + 32, 16 + 16 and
32 + 16 (the larger's second level shared though it has none). FALSE: a layout not seen (faces under 4 or over 32
blocks, a larger top level over 32 blocks beside a smaller cube's) */
H3_ALIGN static boolean h3cube_pair_place(struct build *build, long tag, long image_index, int slot, unsigned long tile,
	boolean has_optional, boolean *required, unsigned long *offset)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long count = 0, j;
	unsigned long images = 0, word, sides[2] = { 0, 0 }, faces;
	int k, larger, shared_level;

	if (slot < 0 || slot > 1 || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) ||
		image_index >= count)
	{
		return FALSE;
	}
	word = h3_cache_read32(cache, images + H3CUBE_IMAGE_STRIDE * (unsigned long)image_index + 0x14);
	for (j = 0; j < count; j++)
	{
		unsigned long other = h3_cache_read32(cache, images + H3CUBE_IMAGE_STRIDE * (unsigned long)j + 0x14);

		if (((other >> 16) & 0xFF) == ((word >> 16) & 0xFF) && ((other >> 24) & 0xFF) <= 1)
		{
			k = (int)((other >> 24) & 0xFF);
			sides[k] = (unsigned short)h3_cache_read16(cache, images + H3CUBE_IMAGE_STRIDE * (unsigned long)j + 4);
		}
	}
	if (!sides[slot] || sides[slot] / 4 < 4 || sides[slot] / 4 > 32)
		return FALSE;
	larger = sides[1] > sides[0] ? 1 : 0;
	/* (the larger cube, or one alone: its top level first) */
	if (slot == larger || !sides[larger])
	{
		*required = !has_optional;
		*offset = 0;
		return TRUE;
	}
	shared_level = sides[slot] == sides[larger] ? 0 : 1;
	faces = (sides[larger] >> shared_level) / 4;
	if (faces < 4 || faces > 32 || sides[larger] / 4 > 32)
		return FALSE;
	*required = shared_level > 0 || !has_optional;
	*offset = (shared_level > 0 && !has_optional ? 6 * tile : 0) + (faces < 32 ? tile / 2 : 6 * tile);
	return TRUE;
}

/* (an MCC map's cube) which stored face is the atlas's face f: MCC keeps +x, +y, -x, -y, +z, -z, the atlas the
360's +x, -x, +y, -y, +z, -z (h3cube_atlas_format). HALO_H3_MCC_CUBE_FACES=0: as stored, as before */
H3_ALIGN static int h3cube_mcc_face(int f)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_MCC_CUBE_FACES") && !atoi(getenv("HALO_H3_MCC_CUBE_FACES")));
	return on && (f == 1 || f == 2) ? 3 - f : f;
}

/* one cube image as the six faces side by side (B, G, R, A bytes: the store's format 11), NULL none; side, curve out */
H3_ALIGN static unsigned char *h3cube_atlas_format(struct build *build, long tag, long image_index, int *side_out, int *curve_out,
	int *format_out, int *image_curve_out);

H3_ALIGN static unsigned char *h3cube_atlas(struct build *build, long tag, long image_index, int *side_out, int *curve_out)
{
	int format, image_curve;

	return h3cube_atlas_format(build, tag, image_index, side_out, curve_out, &format, &image_curve);
}

/* the same, with the image's format and its own curve code (its byte 0x15) */
H3_ALIGN static unsigned char *h3cube_atlas_format(struct build *build, long tag, long image_index, int *side_out, int *curve_out,
	int *format_out, int *image_curve_out)
{
	unsigned char image[0x30];
	unsigned long size = 0;
	int slot = -1;
	boolean has_optional = FALSE, required = FALSE;
	unsigned char *bytes = h3cube_image_bytes_page(build, tag, image_index, image, &size, &slot, FALSE, &has_optional);
	unsigned long side, format, block, across, tile, last, top, bs, tw, chain = 0, second = 0;
	unsigned char *linear, *face, *atlas;
	int f;
	boolean ok = TRUE;

	if (!bytes)
		return NULL;
	side = (unsigned short)read16(image + 4);
	format = (unsigned short)read16(image + 0xC);
	if (read16(image + 0xA) != 2 || side != (unsigned short)read16(image + 6) || side < 4 || side > 512 || !mip_bytes((unsigned short)format, 4, 4))
	{
		free(bytes);
		return NULL;
	}
	bs = mip_bytes((unsigned short)format, 4, 4) == mip_bytes((unsigned short)format, 1, 1) ? 4 : 1;
	block = mip_bytes((unsigned short)format, bs, bs);
	across = (side + bs - 1) / bs;
	/* (a shared resource: each face one whole tile of 32 x 32 blocks, each cube at its own place) */
	tw = slot >= 0 ? 32 : across;
	tile = h3x_tiled_size(tw, tw, block);
	last = slot >= 0 ? tile : h3x_tiled_extent(across, across, block);
	top = mip_bytes((unsigned short)format, (unsigned short)(tw * bs), (unsigned short)(tw * bs));
	linear = malloc(top);
	face = malloc(tw * bs * tw * bs * 4);
	atlas = malloc(6 * side * side * 4);
	/* (an MCC map's cube: not tiled, in its required page, the six faces' top levels one after another, then each
	smaller level's six. Read as each face with its levels behind it, a cube with smaller levels - Last Resort's
	64-pixel ones, Valhalla's 128-pixel ones - came out as a mosaic of faces and levels. A shared resource is the 360's
	alone.
	MCC's faces are the 360's, texel for texel, but in another order: +x, +y, -x, -y, +z, -z, where the 360 keeps
	D3D's +x, -x, +y, -y, +z, -z (on Valhalla the 360's third face is the wall the level shows towards -y and its
	fourth the open water towards +y; the cube is looked up with its y axis negated). The atlas is laid out in the
	360's order, so MCC's second and third faces are read the other way round (h3cube_mcc_face). Read as stored, every
	object on MCC's files reflected the -x side of its cube where it faced +y and the reverse - the Spartan's armour
	in pale and dark patches the 360's files do not show) */
	if (!h3_x360)
	{
		int k;

		for (k = 0; k <= image[0x14]; k++)
			chain += mip_bytes((unsigned short)format, side >> k, side >> k);
	}
	/* (a cube of a pair: its own place, maybe in the other page) */
	if (h3_x360 && slot >= 0 && ok)
	{
		if (!h3cube_pair_place(build, tag, image_index, slot, tile, has_optional, &required, &second))
			ok = FALSE;
		else if (required && has_optional)
		{
			free(bytes);
			bytes = h3cube_image_bytes_page(build, tag, image_index, image, &size, &slot, TRUE, &has_optional);
			if (!bytes)
				ok = FALSE;
		}
	}
	if (!linear || !face || !atlas || !bytes || (h3_x360 ? size < 5 * tile + (slot >= 0 ? second + h3x_tiled_extent(across, across, block) : last) : slot >= 0 || !chain || size < 6 * chain))
		ok = FALSE;
	for (f = 0; ok && f < 6; f++)
	{
		unsigned long start = (unsigned long)f * tile + second;
		/* (a shared 16-pixel face - 4 blocks, its levels packed in its tile -: its top level at blocks (4, 0) of an
		8-block surface at its place. Sierra 117's three; matched against the same cubes on MCC's files) */
		unsigned long packed = h3_x360 && slot >= 0 && bs == 4 && across == 4 ? 4 : 0, surface = across + packed;
		unsigned long have = h3_x360 && size > start ? size - start : 0, y, fw = surface * bs;

		if (h3_x360 ? !have || !h3x_untile(bytes + start, have < tile ? have : tile, linear, surface, surface, block, block == 4 && bs == 1 ? 4 : 2) ||
				!image_decode((unsigned short)format, fw, fw, linear, top, face) :
			!image_decode((unsigned short)format, fw, fw, bytes + (unsigned long)h3cube_mcc_face(f) * mip_bytes((unsigned short)format, side, side),
				chain, face))
		{
			ok = FALSE;
			break;
		}
		for (y = 0; y < side; y++)
		{
			unsigned long x;

			for (x = 0; x < side; x++)
			{
				unsigned char const *in = face + 4 * (y * fw + x + packed * bs);
				unsigned char *out = atlas + 4 * (y * 6 * side + (unsigned long)f * side + x);

				out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
			}
		}
	}
	free(bytes);
	free(linear);
	free(face);
	if (!ok)
	{
		free(atlas);
		return NULL;
	}
	*side_out = (int)side;
	/* (the level cubes' R, G, B go through the 360 curve - code 0 here, h3t4_curve - their alpha straight) */
	*curve_out = 0;
	*format_out = (int)format;
	*image_curve_out = (int)image[0x15];
	return atlas;
}

/* an atlas made a store texture (its own, no tag: h3_tag -2); its index, NONE none */
H3_ALIGN static long h3cube_store(unsigned char *atlas, int side, int curve)
{
	long i = NONE;
	struct h3t4_texture *t;

	pthread_mutex_lock(&h3t4.lock);
	if (h3t4.textures && h3t4.texture_count < H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS)
	{
		i = h3t4.texture_count;
		t = &h3t4.textures[i];
		memset(t, 0, sizeof(*t));
		t->h3_tag = -2;
		t->format = 11;
		t->width = (unsigned short)(6 * side);
		t->height = (unsigned short)side;
		t->curve = (unsigned char)curve;
		t->raw = atlas;
		t->raw_size = 6UL * side * side * 4;
		t->read_done = TRUE;
		t->source.page = NONE;
		h3t4.texture_count++;
	}
	pthread_mutex_unlock(&h3t4.lock);
	if (i == NONE)
		free(atlas);
	return i;
}

/* ---------- a material's own static cube

A material whose environment choice is 1 reflects its own environment_map cube and nothing else: no level cube, no
second cube, no blend. Each such bitmap is read once a level (the same reader as the level's cubes) and kept as a store
texture, the six faces side by side. How a texel becomes light is INFERRED: a cube stored with alpha (DXT3 / DXT5, its
alpha not 255 throughout) as the level's cubes - R, G, B through the 360 curve x alpha x 256 -, one without (DXT1, or
an alpha of 255 everywhere) R, G, B through the bitmap's own curve x 1. HALO_H3_STATIC_CUBES=0: none read (such a material keeps its folded share) */
static struct
{
	unsigned long generation;
	long count;
	struct h3cube_static_entry { long tag; long texture; int side; boolean alpha; } entries[64];
} h3cube_statics;

/* (the make) the cube of bitmap tag: its store texture, side and whether its alpha scales it; FALSE not read */
H3_ALIGN static boolean h3cube_static(struct build *build, long tag, long *texture, int *side, boolean *alpha)
{
	struct h3cube_static_entry *e;
	unsigned char *atlas;
	int curve = 0, format = 0, image_curve = 0, made_side = 0;
	long i;

	if (tag == NONE || !h3t4.textures || !h3_obj8_on("HALO_H3_STATIC_CUBES"))
		return FALSE;
	if (h3cube_statics.generation != h3t4.generation)
	{
		h3cube_statics.generation = h3t4.generation;
		h3cube_statics.count = 0;
	}
	for (i = 0; i < h3cube_statics.count; i++)
	{
		e = &h3cube_statics.entries[i];
		if (e->tag == tag)
		{
			*texture = e->texture;
			*side = e->side;
			*alpha = e->alpha;
			return e->texture != NONE;
		}
	}
	if (h3cube_statics.count >= 64)
		return FALSE;
	e = &h3cube_statics.entries[h3cube_statics.count++];
	e->tag = tag;
	e->texture = NONE;
	e->side = 0;
	e->alpha = FALSE;
	atlas = h3cube_atlas_format(build, tag, 0, &made_side, &curve, &format, &image_curve);
	if (atlas)
	{
		double mean[4] = { 0.0, 0.0, 0.0, 0.0 };
		long texels = 6L * made_side * made_side, k;
		boolean alpha_used = FALSE;

		for (k = 0; k < texels; k++)
		{
			mean[0] += atlas[4 * k + 2];
			mean[1] += atlas[4 * k + 1];
			mean[2] += atlas[4 * k];
			mean[3] += atlas[4 * k + 3];
			alpha_used = alpha_used || atlas[4 * k + 3] != 255;
		}
		e->alpha = (format == 15 || format == 16) && alpha_used;
		e->side = made_side;
		/* (the store texture's curve: the 360's for a cube with alpha, as the level's; else the bitmap's own) */
		e->texture = h3cube_store(atlas, made_side, e->alpha ? 0 : image_curve);
		platform_log("h3 cube: static cube %s: %d a side, format %d, curve %d, mean codes %.0f %.0f %.0f alpha %.0f%s",
			h3_cache_tag_name(build->cache, tag), made_side, format, image_curve, mean[0] / (double)texels, mean[1] / (double)texels,
			mean[2] / (double)texels, mean[3] / (double)texels, e->texture == NONE ? " (not stored)" : "");
	}
	else
		platform_log("h3 cube: static cube %s: not read", h3_cache_tag_name(build->cache, tag));
	*texture = e->texture;
	*side = e->side;
	*alpha = e->alpha;
	return e->texture != NONE;
}

H3_ALIGN static int h3cube_positions(struct build *build, long sbsp_tag, long count, float (*out)[3]);
H3_ALIGN static void h3o8_dummy_colours_read(struct build *build);
H3_ALIGN static void h3cube_tables_read(struct build *build);
/* (the make's: this BSP's points as h3cube_positions reads them, their cube by its index in the bitmap) */
static struct h3cube_point h3cube_new_points[4096];
static long h3cube_new_point_count;
static float h3cube_new_cluster_bounds[2048][6];
static long h3cube_new_cluster_count;

/* a BSP's cube map bitmap: the bitmap named <scenario>_<the BSP's own name>_cubemaps (Sandtrap: levels\multi\shrine\
shrine_shrine_cubemaps; the scenario's BSP block names it too); NONE none */
H3_ALIGN static long h3cube_bitmap_of(struct build *build, long sbsp_tag)
{
	struct h3_cache *cache = build->cache;
	char const *name = h3_cache_tag_name(cache, sbsp_tag), *short_name;
	char want[160];
	long n = h3_cache_tag_count(cache), i;
	size_t wl;

	if (!name || !*name)
		return NONE;
	short_name = strrchr(name, '\\');
	short_name = short_name ? short_name + 1 : name;
	snprintf(want, sizeof(want), "_%s_cubemaps", short_name);
	wl = strlen(want);
	for (i = 0; i < n; i++)
	{
		struct h3_cache_tag t;
		char const *b;
		size_t bl;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'bitm' || !(b = h3_cache_tag_name(cache, i)))
			continue;
		bl = strlen(b);
		if (bl > wl && !strcmp(b + bl - wl, want))
			return i;
	}
	return NONE;
}

/* (the make, after the sandbox's records) every BSP's cube map bitmap's cubes read and placed */
H3_ALIGN static void h3cube_make(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long n = h3_cache_tag_count(cache), i, made = 0;

	/* (a part's make - a campaign zone made in play - keeps the level's: every BSP's cubes are read with the level) */
	if (make_part.active)
		return;
	h3o8_dummy_colours_read(build);
	h3cube_tables_read(build);
	pthread_mutex_lock(&h3cube.lock);
	h3cube.count = 0;
	h3cube.point_count = 0;
	h3cube.cluster_count = 0;
	h3cube.generation = h3t4.generation;
	pthread_mutex_unlock(&h3cube.lock);
	if (!h3t4_wanted() || !h3o8_objects_on() || build->menu_level || h3_odst || !h3_obj8_on("HALO_H3_LEVEL_CUBES") || !h3t4.textures)
		return;
	for (i = 0; i < n; i++)
	{
		struct h3_cache_tag t;
		long tag, image_count = 0, k;
		unsigned long images = 0;
		float (*positions)[3];
		long *entries;
		int placed;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'sbsp')
			continue;
		tag = h3cube_bitmap_of(build, i);
		if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images) || image_count < 1)
			continue;
		positions = calloc((size_t)image_count, sizeof(*positions));
		entries = calloc((size_t)image_count, sizeof(*entries));
		h3cube_new_point_count = 0;
		h3cube_new_cluster_count = 0;
		placed = positions && entries ? h3cube_positions(build, i, image_count, positions) : 0;
		for (k = 0; entries && k < image_count; k++)
			entries[k] = NONE;
		for (k = 0; entries && k < image_count && h3cube.count < H3CUBE_MAXIMUM; k++)
		{
			int side = 0, curve = 0;
			unsigned char *atlas = h3cube_atlas(build, tag, k, &side, &curve);
			long texture;

			if (!atlas)
				continue;
			/* (a cube whose mean radiance - rgb x alpha x 256 - is far above any level's: a read from the wrong place in
			its resource. The second cube of each pair in Last Resort's shared resources (64 a side, the 360's files) reads
			so, about 40 against its neighbours' 1, and every object near one - the Mongooses at the beach - reflected
			saturated gold. Such a cube is left out, and its points with it: the objects take the nearest cube that read
			well. The pair's true place in the resource is open) */
			{
				double sum = 0.0;
				long n = 6L * side * side, q;

				for (q = 0; q < n; q++)
					sum += (atlas[4 * q + 1] / 255.0) * (atlas[4 * q + 1] / 255.0) * (atlas[4 * q + 3] / 255.0) * 256.0;
				if (n > 0 && sum / (double)n > 16.0)
				{
					platform_log("h3 cube: %s cube %ld left out: mean radiance %.1f, not a cube's", h3_cache_tag_name(cache, tag), k,
						sum / (double)n);
					free(atlas);
					continue;
				}
			}
			/* (logged: each face's mean radiance - rgb x alpha x 256, the codes through a 2.2 power for the log only) */
			if (getenv("HALO_H3_OBJ8_LOG") && k < 4)
			{
				int f2;
				char line[200];
				size_t ln = 0;

				for (f2 = 0; f2 < 6; f2++)
				{
					double sum = 0.0;
					long x2, y2;

					for (y2 = 0; y2 < side; y2++)
						for (x2 = 0; x2 < side; x2++)
						{
							unsigned char const *q = atlas + 4 * ((unsigned long)y2 * 6 * side + (unsigned long)f2 * side + x2);

							sum += pow((q[1] / 255.0), 2.2) * (q[3] / 255.0) * 256.0;
						}
					ln += (size_t)snprintf(line + ln, sizeof(line) - ln, " %.3f", sum / ((double)side * side));
				}
				platform_log("h3 cube: cube %ld faces' mean green (+x -x +y -y +z -z):%s", k, line);
			}
			texture = h3cube_store(atlas, side, curve);
			if (texture == NONE)
				continue;
			pthread_mutex_lock(&h3cube.lock);
			h3cube.cubes[h3cube.count].texture = texture;
			h3cube.cubes[h3cube.count].side = side;
			h3cube.cubes[h3cube.count].placed = placed;
			if (placed)
				memcpy(h3cube.cubes[h3cube.count].position, positions[k], sizeof(positions[k]));
			entries[k] = h3cube.count;
			h3cube.count++;
			pthread_mutex_unlock(&h3cube.lock);
			made++;
			if (getenv("HALO_H3_OBJ8_LOG"))
				platform_log("h3 cube: %s cube %ld: %d a side, curve %d, %s %.1f %.1f %.1f", h3_cache_tag_name(cache, tag), k, side, curve,
					placed ? "at" : "not placed", placed ? positions[k][0] : 0.0f, placed ? positions[k][1] : 0.0f, placed ? positions[k][2] : 0.0f);
		}
		/* (the points whose cube was read; this BSP's clusters after the earlier BSPs') */
		pthread_mutex_lock(&h3cube.lock);
		{
			long first_cluster = h3cube.cluster_count;

			for (k = 0; k < h3cube_new_cluster_count && h3cube.cluster_count < 2048; k++)
				memcpy(h3cube.cluster_bounds[h3cube.cluster_count++], h3cube_new_cluster_bounds[k], sizeof(h3cube_new_cluster_bounds[k]));
			for (k = 0; entries && k < h3cube_new_point_count && h3cube.point_count < 4096; k++)
			{
				if (entries[h3cube_new_points[k].entry] == NONE)
					continue;
				h3cube.points[h3cube.point_count] = h3cube_new_points[k];
				h3cube.points[h3cube.point_count].cluster = h3cube_new_points[k].cluster == NONE ||
					first_cluster + h3cube_new_points[k].cluster >= h3cube.cluster_count ? NONE : first_cluster + h3cube_new_points[k].cluster;
				h3cube.points[h3cube.point_count++].entry = entries[h3cube_new_points[k].entry];
			}
		}
		pthread_mutex_unlock(&h3cube.lock);
		free(positions);
		free(entries);
	}
	platform_log("h3 cube: the level's cube maps: %ld cubes read, %ld points placing them", made, h3cube.point_count);
}

/* the multiplayer Spartan's own change colours for a biped with no player: its
tag's blocks 0 and 1 (obje 0xD4, 0x18 each; their initial permutations 0x20 each: weight, lower 4, upper 0x10, variant
name 0x1C), the entry named `default` (else one with no name; else the first); the point half way between the bounds
(INFERRED: the measured dummy sits on its entry's value). Given to h3_object_light.c */
void h3_obj8_dummy_colours_set(float const colours[2][3], int known);

H3_ALIGN static void h3o8_dummy_colours_read(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long tag = h3_cache_find_tag(cache, 'bipd', "objects\\characters\\masterchief\\mp_masterchief\\mp_masterchief");
	struct h3_cache_tag t;
	long count = 0, k, j;
	unsigned long colours = 0;
	float out[2][3] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
	int known = 0, c;

	if (tag != NONE && h3_cache_tag_get(cache, tag, &t) && t.address && h3_cache_block(cache, t.address + 0xD4, 0x18, &count, &colours))
	{
		for (k = 0; k < 2 && k < count; k++)
		{
			long n = 0, best = NONE, rank = 0;
			unsigned long entries = 0;

			if (!h3_cache_block(cache, colours + 0x18 * (unsigned long)k, 0x20, &n, &entries) || n < 1)
			{
				/* (a block with no entries: white) */
				out[k][0] = out[k][1] = out[k][2] = 1.0f;
				continue;
			}
			for (j = 0; j < n; j++)
			{
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, entries + 0x20 * (unsigned long)j + 0x1C));
				long r = name && !strcmp(name, "default") ? 3 : !name || !name[0] ? 2 : 1;

				if (r > rank)
					rank = r, best = j;
			}
			for (c = 0; c < 3; c++)
			{
				float lo = h3_cache_readf(cache, entries + 0x20 * (unsigned long)best + 4 + 4 * (unsigned long)c);
				float hi = h3_cache_readf(cache, entries + 0x20 * (unsigned long)best + 0x10 + 4 * (unsigned long)c);

				out[k][c] = lo >= 0.0f && lo <= 1.0f && hi >= 0.0f && hi <= 1.0f ? 0.5f * (lo + hi) : 1.0f;
			}
			known = 1;
		}
	}
	h3_obj8_dummy_colours_set(out, known);
	platform_log("h3 obj8: a Spartan with no player: %s colours %.3f %.3f %.3f / %.3f %.3f %.3f", known ? "its tag's" : "no",
		out[0][0], out[0][1], out[0][2], out[1][0], out[1][1], out[1][2]);
}

/* the area specular's two disc tables, rasterizer\\cc0236 and dd0236: 32 x 32 texels of four 16-bit floats (8 KB each,
the 360's tiling, their own resource; a column is a view angle, a row a roughness). Per texel: x the multiplier of the
probe's L0, y of its linear term along the normal, z along the view's tangent; the fourth unused. Untiled and kept as
two store textures 32 x 64, 16 bits a value over two 8-bit texels: rows 0..31 the high bytes, rows 32..63 the low;
value = code / 65535 x 32 - 1 (the second table reaches 21 at grazing angles). The object program fetches the four
texels round a point and blends them itself. h3cube_tables[2] their store textures, NONE unread */
static long h3cube_tables[2] = { NONE, NONE };
static unsigned long h3cube_tables_generation;

H3_ALIGN static float h3cube_half(unsigned short h)
{
	int e = (h >> 10) & 31, m = h & 1023;
	float v = e == 0 ? (float)m / 1024.0f / 16384.0f : e == 31 ? 65504.0f : (1.0f + (float)m / 1024.0f) * ldexpf(1.0f, e - 15);

	return h & 0x8000 ? -v : v;
}

H3_ALIGN static void h3cube_tables_read(struct build *build)
{
	static char const *const names[2] = { "rasterizer\\cc0236", "rasterizer\\dd0236" };
	int n;

	h3cube_tables[0] = h3cube_tables[1] = NONE;
	h3cube_tables_generation = h3t4.generation;
	if (!h3_obj8_on("HALO_H3_OBJ8_AREA_TABLES"))
		return;
	for (n = 0; n < 2; n++)
	{
		long tag = h3_cache_find_tag(build->cache, 'bitm', names[n]);
		unsigned char image[0x30];
		unsigned long size = 0, k;
		int slot = -1;
		unsigned char *bytes = tag != NONE ? h3cube_image_bytes(build, tag, 0, image, &size, &slot) : NULL;
		unsigned char *linear = malloc(8192), *texels = malloc(32 * 64 * 4);

		/* (an MCC map's tables: not tiled, little-endian - taken as they are. Untiled as the 360's were, MCC's
		values came out scrambled, and every object's area and environment light several times too bright) */
		if (bytes && linear && !h3_x360 && size >= 8192)
			memcpy(linear, bytes, 8192);
		if (!bytes || !linear || !texels || size < 8192 || (unsigned short)read16(image + 4) != 32 || (unsigned short)read16(image + 6) != 32 ||
			(h3_x360 && !h3x_untile(bytes, size, linear, 32, 32, 8, 2)))
		{
			platform_log("h3 cube: the area table %s not read", names[n]);
			free(bytes);
			free(linear);
			free(texels);
			continue;
		}
		for (k = 0; k < 32 * 32; k++)
		{
			int c;

			/* (B, G, R, A: the store's format 11 - x in red, y green, z blue) */
			for (c = 0; c < 3; c++)
			{
				unsigned short h = (unsigned short)(linear[8 * k + 2 * c] | (linear[8 * k + 2 * c + 1] << 8));
				float q = (h3cube_half(h) + 1.0f) / 32.0f * 65535.0f + 0.5f;
				unsigned long code = q < 0.0f ? 0 : q > 65535.0f ? 65535 : (unsigned long)q;

				texels[4 * k + 2 - c] = (unsigned char)(code >> 8);
				texels[4 * (k + 32 * 32) + 2 - c] = (unsigned char)(code & 0xFF);
			}
			texels[4 * k + 3] = texels[4 * (k + 32 * 32) + 3] = 255;
		}
		/* (a reader's check: the first table's first value at column, row (0, 0) 1.194, (8, 0) 1.128, (31, 0) 0.001,
		(0, 16) 0.992, (31, 16) 1.058, (0, 31) 0.523, (16, 31) 0.608, (31, 31) 1.029) */
		if (getenv("HALO_H3_OBJ8_LOG"))
		{
			static int const at[8][2] = { { 0, 0 }, { 8, 0 }, { 31, 0 }, { 0, 16 }, { 31, 16 }, { 0, 31 }, { 16, 31 }, { 31, 31 } };
			int j;

			for (j = 0; j < 8; j++)
			{
				unsigned long t = (unsigned long)at[j][1] * 32 + (unsigned long)at[j][0];

				platform_log("h3 cube: area table %d column %d row %d: %.3f %.3f %.3f", n, at[j][0], at[j][1],
					h3cube_half((unsigned short)(linear[8 * t] | (linear[8 * t + 1] << 8))),
					h3cube_half((unsigned short)(linear[8 * t + 2] | (linear[8 * t + 3] << 8))),
					h3cube_half((unsigned short)(linear[8 * t + 4] | (linear[8 * t + 5] << 8))));
			}
		}
		free(bytes);
		free(linear);
		{
			long i = NONE;

			pthread_mutex_lock(&h3t4.lock);
			if (h3t4.textures && h3t4.texture_count < H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS)
			{
				struct h3t4_texture *t = &h3t4.textures[h3t4.texture_count];

				memset(t, 0, sizeof(*t));
				t->h3_tag = -3;
				t->format = 11;
				t->width = 32;
				t->height = 64;
				t->curve = 3;              /* (linear: as stored) */
				t->raw = texels;
				t->raw_size = 32 * 64 * 4;
				t->read_done = TRUE;
				t->source.page = NONE;
				i = h3t4.texture_count++;
			}
			pthread_mutex_unlock(&h3t4.lock);
			if (i == NONE)
				free(texels);
			h3cube_tables[n] = i;
		}
	}
	platform_log("h3 cube: the area tables %s", h3cube_tables[0] != NONE && h3cube_tables[1] != NONE ? "read" : "not read (the stand-in)");
}

/* (render thread) the two tables bound at extra slots 9 and 10 (tex13, tex14): TRUE when both are */
H3_ALIGN static boolean h3cube_tables_bind(void)
{
	return h3cube_tables_generation == h3t4.generation && h3cube_tables[0] != NONE && h3cube_tables[1] != NONE &&
		h3t4_bind(9, h3cube_tables[0], 4) && h3t4_bind(10, h3cube_tables[1], 4);
}

/* (the render thread) the nearest placed cube to a point: its store texture and side; FALSE none */
H3_ALIGN static boolean h3cube_nearest(float const point[3], long *texture, int *side)
{
	long i, best = NONE;
	float best_d = 3.0e38f;

	if (h3cube.generation != h3t4.generation)
		return FALSE;
	pthread_mutex_lock(&h3cube.lock);
	/* (the point nearest the object's origin among those listed by the cluster that holds it - the smallest
	cluster whose bounds hold it, INFERRED for overlapping boxes; no such cluster or list: the
	nearest point of all) */
	{
		long cluster = NONE, pass;
		float volume = 3.0e38f;

		for (i = 0; i < h3cube.cluster_count; i++)
		{
			float const *b = h3cube.cluster_bounds[i];

			if (point[0] >= b[0] && point[0] <= b[1] && point[1] >= b[2] && point[1] <= b[3] && point[2] >= b[4] && point[2] <= b[5])
			{
				float v = (b[1] - b[0]) * (b[3] - b[2]) * (b[5] - b[4]);

				if (v < volume)
					volume = v, cluster = i;
			}
		}
		for (pass = cluster != NONE && h3_obj8_on("HALO_H3_CUBE_BY_CLUSTER") ? 0 : 1; pass < 2 && best == NONE; pass++)
			for (i = 0; i < h3cube.point_count; i++)
			{
				float dx = h3cube.points[i].position[0] - point[0], dy = h3cube.points[i].position[1] - point[1],
					dz = h3cube.points[i].position[2] - point[2], d = dx * dx + dy * dy + dz * dz;

				if (pass == 0 && h3cube.points[i].cluster != cluster)
					continue;
				if (d < best_d)
					best_d = d, best = h3cube.points[i].entry;
			}
	}
	for (i = 0; best == NONE && i < h3cube.count; i++)
	{
		float dx, dy, dz, d;

		if (!h3cube.cubes[i].placed)
			continue;
		dx = h3cube.cubes[i].position[0] - point[0];
		dy = h3cube.cubes[i].position[1] - point[1];
		dz = h3cube.cubes[i].position[2] - point[2];
		d = dx * dx + dy * dy + dz * dz;
		if (d < best_d)
			best_d = d, best = i;
	}
	if (best != NONE)
	{
		*texture = h3cube.cubes[best].texture;
		*side = h3cube.cubes[best].side;
	}
	pthread_mutex_unlock(&h3cube.lock);
	return best != NONE;
}

/* the cubes' places (INFERRED from the tags: each cluster's block at +0x10c, 16 bytes an entry - a point, then two shorts,
the cube maps it names (Sandtrap's clusters: (12.4, 1.4, -23.4) 15 15; (-0.2, -55.1, -21.2) 1 1, (-0.1, -41.1, -21.1) 13 13)):
a cube's place = the mean of the points that name it first. Its count of placed cubes */
H3_ALIGN static int h3cube_positions(struct build *build, long sbsp_tag, long count, float (*out)[3])
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	long cluster_count = 0, c, k, placed = 0;
	unsigned long clusters = 0;
	int *hits = calloc((size_t)count, sizeof(int));

	if (!hits || !h3_cache_tag_get(cache, sbsp_tag, &t) ||
		!h3_cache_block(cache, t.address + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		free(hits);
		return 0;
	}
	for (c = 0; c < cluster_count; c++)
	{
		long point_count = 0;
		unsigned long points = 0;
		long here = NONE;

		if (h3cube_new_cluster_count < 2048 && h3_cache_read(cache, clusters + H3_CLUSTER_SIZE * (unsigned long)c, 24,
			h3cube_new_cluster_bounds[h3cube_new_cluster_count]))
		{
			here = h3cube_new_cluster_count++;
		}

		if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * (unsigned long)c + 0x10C, 16, &point_count, &points) || point_count > 64)
			continue;
		for (k = 0; k < point_count; k++)
		{
			unsigned char const *e = h3_cache_at(cache, points + 16 * (unsigned long)k, 16);
			long cube;

			if (!e)
				continue;
			/* (position, the scenario's cube index, the bitmap's index - the image) */
			cube = (short)read16(e + 14);
			if (cube < 0 || cube >= count || !(readf(e) > -1.0e5f && readf(e) < 1.0e5f))
				continue;
			if (h3cube_new_point_count < 4096)
			{
				h3cube_new_points[h3cube_new_point_count].position[0] = readf(e);
				h3cube_new_points[h3cube_new_point_count].position[1] = readf(e + 4);
				h3cube_new_points[h3cube_new_point_count].position[2] = readf(e + 8);
				h3cube_new_points[h3cube_new_point_count].cluster = here;
				h3cube_new_points[h3cube_new_point_count++].entry = cube;
			}
			out[cube][0] += readf(e);
			out[cube][1] += readf(e + 4);
			out[cube][2] += readf(e + 8);
			hits[cube]++;
		}
	}
	for (k = 0; k < count; k++)
	{
		if (hits[k])
		{
			out[k][0] /= (float)hits[k];
			out[k][1] /= (float)hits[k];
			out[k][2] /= (float)hits[k];
			placed++;
		}
		else
			out[k][0] = out[k][1] = out[k][2] = 1.0e9f;
	}
	free(hits);
	return placed > 0;
}
