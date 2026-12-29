/*
H3_TEX4.INC (included by h3_level.c before bitmap_got)

Halo 3's textures drawn as the retail maps store them, as the original game draws them, on the PC.

What it changes (HALO_H3_TEX_ROUND4=0: none of it - the level made and drawn as before):
- a store of the level's material textures: each bitmap's top level read at the make (its own size and format: no
  side cap, no resampling to powers of two, no re-encoding), decoded to 8-bit texels where it is first
  drawn (DXT1/3/5, DXN and CTX1 two-channel normals, DXT5a / DXN mono+alpha, A8Y8, 8888: the decode the make has,
  checked bit-exact against the original's) only to make its mips: the GL texture holds the stored blocks as they
  are (DXT1/3/5 as BC1/2/3, DXN as BC5, DXT5a as BC4, swizzled where Halo 3 replicates a channel; CTX1 expanded to RG8),
  its mips made from the top level in linear light and encoded in the same format; under a byte budget
  (HALO_H3_TEXTURE_BUDGET, MB or bytes; 2048 MB by default) a texture past it is made without its top levels (Halo 3's
  fallback - by the order they are drawn, not by distance: an inferred stand-in); a texture GL refuses keeps its bytes and
  is tried again a level smaller, then drawn as before;
- a record per material (the made shader tag names it at senv 0x98: 'h3t4', the record, the store's generation):
  its textures, each with its own transform (scale x y, offset x y) and sampler (the material texture entry's
  filter and address bytes - 0x12 / 0x13), its albedo
  colour (the make's tint for it), its environment share, whether its specular mask comes from the diffuse;
- the environment's texture pass draws the record's albedo per pixel (rasterizer_xbox_environment.c,
  HALO3_HOOK_TEX4_TEXTURE_PASS): a terrain's blend map and up to four layers, each base x detail, weighed by the blend
  map's channels over their sum; a plain material's base x detail (x a second detail for two_detail) x 4.59479
  x its colour - each map through its curve to linear light first, the product clipped at 1 and written as
  its square root (this engine's frame holds the light's square root: h3_frame.c);
- the lightmap pass's relief reads the record's normal maps (HALO3_HOOK_TEX4_LIGHTMAP_PASS): the bump map at its
  stored size and precision plus the detail bump's slopes, a terrain's layers' normals weighed by the blend
  map; then the same relief the Halo 2 extension's combiners draw (h2_material_lightmap_program).

Not here (still drawn as before): objects' and instanced geometry's materials (the model shader's path), decals.

HALO_H3_TEX_ROUND4=0  as before. HALO_H3_TEX4_TERRAIN=0 / _PLAIN=0 / _RELIEF=0: that part as before.
HALO_H3_TEX4_DEBUG=n  a value drawn: 1 the blend weights, 2 layer 0's base, 3 the albedo unclipped / 4, 4 the normal.
HALO_H3_TEX4_LOG=1    the records and textures made, and the store's GL bytes now and then.
*/

#include <pthread.h>
#include "h3_tex4_gl.h"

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
	_h3t4_sky,                         /* a sky layer's maps past its base (h3_sky_maps.inc): slots 1, 2; slot 0 the base's offset */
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
	int tries;                         /* GL refusals so far */
	unsigned long gl_bytes;            /* what its GL texture holds */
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
	float animation[H3T4_SLOTS][2][7]; /* its offset x, y animated: from, to, period (s), kind (0 none, 1 constant,
	                                      2 transition, 3 periodic), wave, frequency, phase */
	float tint[3];                     /* its albedo colour (x its diffuse coefficient: the make's tint), linear */
	float add, add_colour[3];          /* its environment's share as light (material_env_share), linear */
	boolean add_by_alpha;
	boolean mask_from_diffuse;         /* (M1) its template's specular mask is the diffuse's alpha (option 3 = 1) */
	float albedo_alpha;                /* its albedo_color's alpha (the mask's factor) */
	boolean one_layer;                 /* (plain) a terrain's one layer, its template a terrain's: other options than a material's */
	float layer_add[4][3];             /* (terrain) each layer's environment and area share as light, linear; by its alpha */
	float transition[3];               /* (terrain) the layer laid over the others past a threshold + 1 (0 none), sharpness, threshold */
	/* (terrain) its static environment cube (h3t4_terrain_cube): the cube's bitmap tag (NONE none), the strongest layer's
	environment strength and colour, and each layer's strength over that one (the texture pass's alpha, the reflection's mask) */
	long env_cube;
	float env_strength, env_tint[3], env_gloss[4];
	float base_scale[2];               /* what the make put into the vertices' coordinates */
	char name[64];
	/* (h3_obj8.inc: a sandbox object's material - a vehicle's, a character's, a weapon's) its render method's tag + 1
	(0: a level material's), its albedo option (0 default, 7 two_detail, 3 two_change_color, 4 four_change_color), slot 6
	its change colour map, and the material's own change colours (where it names them; white else) */
	long object_tag_plus_one;
	unsigned char albedo;
	boolean hidden;                    /* a blended sandbox material drawn opaque by the sandbox: not drawn (h3_obj8.inc) */
	float change_default[4][3];
	unsigned char change_from_material[4];   /* change_default[i] the material's own constant */
	/* (a sky layer: h3_sky_maps.inc) its atmosphere (0 none, 1 laid over, 2 added), its colour by its alpha, its alpha 1 */
	unsigned char sky_air;
	boolean sky_added, sky_alpha_one;
};

/* a substitute: one of the make's bitmaps made again (decoded, resized, encoded: bitmap_made) kept as it was read -
its record before the make, its top level untiled - and drawn in its place (d3d8_gl.c h3t4_stage_set) from the same
texels made at the size the retail maps store, not resized nor encoded again: the model shaders' maps (objects,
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
	int tries;
	unsigned long gl_bytes;
	unsigned long file_offset;         /* its pixels' place in the virtual file: the tag's bitmap_data pixels_offset */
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
	/* (GL: the bytes made, the budget, a generation whose textures are to be let go on the render thread) */
	unsigned long long gl_bytes, budget;
	unsigned long release_pending;
	boolean ids_pending;               /* a substitute marked for its GL texture to go (index -2) */
	boolean budget_known;              /* the budget read from the device (the render thread's) */
	/* a tag index -> substitute table (open addressing; the latest make's entry for a tag index) */
	unsigned long table_datum[8192];
	short table_index[8192];
	boolean in_record_draw;            /* (M3) an environment draw of a material with a record: no substitute wanted */
	/* (the draw's) */
	boolean pass_on;
	unsigned long long decoded_bytes;
	long decoded;
} h3t4;

int (*halo_h3t4_texture_make)(int id, unsigned long generation, struct h3t4_gl_upload const *upload) = NULL;
int (*halo_h3t4_texture_bind)(int slot, int id, unsigned long generation, int sampler) = NULL;
void (*halo_h3t4_stage_set)(int stage, void const *texture, int id, unsigned long generation) = NULL;
void (*halo_h3t4_release)(unsigned long keep_generation) = NULL;
void (*halo_h3t4_release_id)(int id) = NULL;
void (*halo_h3t4_texture_stats)(long *count, unsigned long long *bytes) = NULL;
long (*halo_h3t4_vram_mb)(void) = NULL;
int halo_h3t4_no_swizzle = 0;
int (*halo_h3t4_passes)(void) = NULL;

H3_ALIGN static void h3t4_render_tick(void);
H3_ALIGN static boolean h3t4_halo3(void);
struct h3t4_record;
H3_ALIGN static void h3o8_read(struct build *build, struct h3t4_record *r, long index, unsigned long postprocess, long template_tag);
H3_ALIGN static void h3o8_change_read(struct build *build, struct h3t4_record *r, unsigned long postprocess, long template_tag,
	long object_tag);
H3_ALIGN static boolean h3o8_objects_on(void);
H3_ALIGN static int h3t4_level_change_mode(void);

/* (tests: the process's address space in use, MB - it is a 32-bit process) */
H3_ALIGN static long h3t4_vm_mb(void)
{
	/* (statm's first number: the pages of the address space; read with the system's own calls - the game's file calls
	look under its data folder) */
	extern int open(char const *, int, ...);
	char text[64];
	int fd = open("/proc/self/statm", 0), n;

	if (fd < 0)
		return -1;
	n = read(fd, text, sizeof(text) - 1);
	close(fd);
	if (n <= 0)
		return -1;
	text[n] = 0;
	return atol(text) * 4 / 1024;
}

/* (switches. A switch's text is read from the environment once, and again
when the settings change, by the line that asks: HALO_ENV_TICK. The name is a
string literal) */
H3_ALIGN static boolean h3t4_switch_of(char const *setting, boolean otherwise)
{
	return setting && *setting ? atoi(setting) != 0 : otherwise;
}

#define h3t4_switch(name, otherwise) h3t4_switch_of(HALO_ENV_TICK("" name), (otherwise))

H3_ALIGN static boolean h3t4_wanted(void)
{
	static int on = -1, passes = -1;

	if (on < 0)
		on = h3t4_switch("HALO_H3_TEX_ROUND4", TRUE);
	/* (the Vita's make on a PC: the Vita has no store) */
	if (h3_level_vita_make())
		return FALSE;
	/* (M8: a device without the hooks - the Vita's, GL ES - makes nothing of the store) */
	if (!on || !halo_h3t4_texture_make || !halo_h3t4_texture_bind || !halo_h3t4_stage_set)
		return FALSE;
	/* (a device whose passes' programs do not compile draws the level without them; asked once) */
	if (passes < 0)
	{
		passes = !halo_h3t4_passes || halo_h3t4_passes();
		if (!passes)
			platform_log("h3 tex4: the device cannot draw the material passes: the level is made without them");
	}
	return passes != 0;
}

/* the store itself - its textures, read at the make and made where they are first drawn. Also on a device that sets
the make and the bind alone, or cannot draw the passes (h3_tex4_gl.h): it then holds only the textures a draw of the
device's own reads - a decorator set's, h3_foliage_make.inc -, no record, and none of the material passes is drawn */
H3_ALIGN static boolean h3t4_store_wanted(void)
{
	static int on = -1;

	if (on < 0)
		on = h3t4_switch("HALO_H3_TEX_ROUND4", TRUE);
	return on != 0 && halo_h3t4_texture_make && halo_h3t4_texture_bind;
}

/* (H3) the store's GL byte budget: HALO_H3_TEXTURE_BUDGET (MB below 100000, else bytes), 2048 MB by default */
H3_ALIGN static unsigned long long h3t4_budget(void)
{
	char const *setting = getenv("HALO_H3_TEXTURE_BUDGET");
	unsigned long long v;

	if (!setting || !*setting)
		return 2048ULL << 20;
	v = strtoull(setting, NULL, 10);
	return v < 100000ULL ? v << 20 : v;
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
	memset(h3t4.table_datum, 0, sizeof(h3t4.table_datum));
	h3t4.generation++;
	/* (M4: the old level's GL textures let go on the render thread at its next draw) */
	h3t4.release_pending = h3t4.generation;
	h3t4.gl_bytes = 0;
	h3t4.budget = h3t4_budget();
	h3t4.budget_known = FALSE;
	pthread_mutex_unlock(&h3t4.lock);
	if (!h3t4_store_wanted())
		return;
	if (!h3t4.textures)
		h3t4.textures = calloc(H3T4_MAXIMUM_TEXTURES, sizeof(*h3t4.textures));
	if (!h3t4_wanted())
		return;
	if (!h3t4.records)
		h3t4.records = calloc(H3T4_MAXIMUM_RECORDS, sizeof(*h3t4.records));
	if (!h3t4.substitutes)
		h3t4.substitutes = calloc(H3T4_MAXIMUM_SUBSTITUTES, sizeof(*h3t4.substitutes));
}

/* (every make, a level's or a part's) */
H3_ALIGN static void h3t4_make_begin(void)
{
	h3t4.make_serial++;
	/* (the 32-bit process's address space at each make, level or part - the soak's record) */
	platform_log("h3 tex4: make %lu begins: address space %ld MB, %llu MB in GL, %llu MB of substitutes' bytes held", h3t4.make_serial,
		h3t4_vm_mb(), h3t4.gl_bytes >> 20, h3t4.substitute_raw_bytes >> 20);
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
		b->sky_added || b->sky_layer || b->sky_illum || b->sky_lit || b->haze_texel || b->flash || b->armor || b->layer_count > 1)
	{
		return;
	}
	size = mip_bytes(b->format, b->width, b->height);
	if (!size || (b->width == b->made_width && b->height == b->made_height && getenv("HALO_H3_TEX4_RESIZED_ONLY")))
		return;
	if (h3t4.substitute_count >= H3T4_MAXIMUM_SUBSTITUTES)
	{
		/* (full - an older make's let-go entry (failed, not resident, its GL texture gone) is used again) */
		long k;

		for (k = 0; k < h3t4.substitute_count; k++)
		{
			struct h3t4_substitute *o = &h3t4.substitutes[k];

			if (o->failed && !o->resident && !o->raw && o->index != -2 && o->make != h3t4.make_serial)
				break;
		}
		if (k >= h3t4.substitute_count)
			return;
		u = &h3t4.substitutes[k];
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
		return;
	}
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

/* (bitmap_got, the make's pixels placed) the substitute kept of it learns their offset in the virtual file - what its
tag's bitmap_data names (pixels_offset): with the tag index and sides, which bitmap it is, whichever part made it */
H3_ALIGN static void h3t4_substitute_offset(struct build *build, struct bitmap const *b, unsigned long offset)
{
	long i, index = (long)(b - build->bitmaps);

	for (i = h3t4.substitute_count - 1; h3t4.substitutes && i >= 0; i--)
	{
		if (h3t4.substitutes[i].make != h3t4.make_serial)
			continue;   /* (a reused slot of this make may sit among older ones) */
		if (h3t4.substitutes[i].index == index)
		{
			h3t4.substitutes[i].file_offset = offset;
			return;
		}
	}
}

/* (the tags' writer) the build bitmap index's tag */
H3_ALIGN static void h3t4_substitute_datum(long index, unsigned long datum)
{
	long i;

	if (!h3t4.substitutes)
		return;
	pthread_mutex_lock(&h3t4.lock);
	/* (H2: an older make's substitute of this tag index is another bitmap now, whatever this one is: none, its bytes
	let go, its GL texture let go on the render thread - M4) */
	for (i = 0; i < h3t4.substitute_count; i++)
	{
		struct h3t4_substitute *u = &h3t4.substitutes[i];

		if (u->datum == datum && u->make != h3t4.make_serial)
		{
			u->datum = 0xFFFFFFFFUL;
			u->failed = TRUE;
			free(u->raw);
			u->raw = NULL;
			if (u->resident)
			{
				u->index = -2;      /* (h3_tex4_stage lets its GL texture go) */
				h3t4.ids_pending = TRUE;
			}
		}
	}
	for (i = h3t4.substitute_count - 1; i >= 0; i--)
	{
		if (h3t4.substitutes[i].make != h3t4.make_serial)
			continue;   /* (a reused slot of this make may sit among older ones) */
		if (h3t4.substitutes[i].index == index)
		{
			unsigned long slot = (datum * 2654435761UL >> 19) & 8191;

			h3t4.substitutes[i].datum = datum;
			/* (the table's entry for this tag index, this make's substitute) */
			while (h3t4.table_datum[slot] && h3t4.table_datum[slot] != datum)
				slot = (slot + 1) & 8191;
			h3t4.table_datum[slot] = datum;
			h3t4.table_index[slot] = (short)i;
			break;
		}
	}
	pthread_mutex_unlock(&h3t4.lock);
}

/* the store's texture of a bitmap tag (read by the make as a mode 8 bitmap): its index, NONE none */
H3_ALIGN static long h3t4_texture(struct build *build, long tag, boolean normal)
{
	long i;

	if (tag == NONE || !h3t4.textures || !h3t4_store_wanted())
		return NONE;
	for (i = 0; i < h3t4.texture_count; i++)
	{
		/* (L5: keyed by tag and use: a map read as colour and as a normal is two textures) */
		if (h3t4.textures[i].h3_tag == tag && (h3t4.textures[i].normal != 0) == (normal != 0))
			return i;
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
		order, which the replays' object digest hashes, as before) */
		long index = bitmap_for_mode(build, tag, 8);

		if (index == NONE || index != build->bitmap_count - 1)
			return NONE;
		h3t4.textures[i].source = build->bitmaps[index];
		build->bitmap_count--;
	}
	pthread_mutex_lock(&h3t4.lock);
	h3t4.texture_count++;
	pthread_mutex_unlock(&h3t4.lock);
	return i;
}

/* MCC's DXN normal maps are signed blocks, the Xbox 360's unsigned (dxn_unsigned's note), and the GPU's format and
image_decode read them unsigned: a signed block's two end points with their top bits turned are the same block unsigned
(their order, so the block's mode, is kept, and the six value mode's -1 and 1 are 0 and 255) */
H3_ALIGN static void h3t4_dxn_make_unsigned(unsigned char *raw, unsigned long size)
{
	unsigned long i;

	for (i = 0; i + 8 <= size; i += 8)
	{
		raw[i] ^= 0x80;
		raw[i + 1] ^= 0x80;
	}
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
	{
		unsigned char *raw = malloc(size);

		if (!raw)
		{
			t->failed = TRUE;
			return;
		}
		memcpy(raw, p, size);
		if (b->format == 33 && !dxn_unsigned)
			h3t4_dxn_make_unsigned(raw, size);
		pthread_mutex_lock(&h3t4.lock);
		t->format = b->format;
		t->width = b->width;
		t->height = b->height;
		t->curve = b->curve;
		t->raw_size = size;
		t->raw = raw;
		pthread_mutex_unlock(&h3t4.lock);
	}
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

/* a texture entry's sampler: its address mode and filter mode bytes (the render method's texture entry: 0x12
address, 0x13 filter - confirmed against the original game) as d3d8_gl.c's samplers */
H3_ALIGN static unsigned char h3t4_sampler_of(unsigned char const *entry)
{
	unsigned char address, filter;
	int u, v, f;

	if (!entry || h3_odst)
		return 0;
	address = entry[0x12];
	filter = entry[0x13];
	/* (the address byte's low nibble is u, its high nibble v - 0 wrap, 1 clamp, 2
	mirror; the filter byte 1 point, 2 bilinear without mip blending, 4-6 anisotropic (2:1, 4:1 - the player's higher
	anisotropy kept, an allowed option). d3d8_gl.c's code: filter x 9 + u x 3 + v. The first reading named 0x15 for the
	transform index; as this reader sees the entries (h3_cache_at's bytes) 0x15 is 0 in every entry logged and the index
	is at 0x16 - H3_TEXTURE_TRANSFORM -, and the scales it gives are the ones measured in the original game (Valhalla's terrain 40x80
	... 150x300, gun_rack 7, the Scarab's 40/60), so 0x16 is kept: the same field, one byte apart in the two readings) */
	u = address & 15;
	v = address >> 4;
	u = u <= 2 ? u : 0;
	v = v <= 2 ? v : 0;
	f = filter == 1 ? 1 : filter == 2 ? 2 : 0;
	return (unsigned char)(f * 9 + u * 3 + v);
}

/* a render method's texture named name: its store texture, transform (scale and offset), sampler; NONE none */
H3_ALIGN static long h3t4_slot(struct build *build, unsigned long postprocess, long template_tag, char const *name, boolean normal,
	float transform[4], unsigned char *sampler);

/* a texture's offset animated by its render method: its translation functions (kinds 5 x, 6 y) of game
time modulo their period */
H3_ALIGN static void h3t4_slot_animation(struct build *build, unsigned long postprocess, long template_tag, char const *name,
	float animation[2][7])
{
	int k;

	for (k = 0; k < 2; k++)
	{
		unsigned char d[0x40];
		unsigned long got = 0;
		float period = 0.0f;

		memset(animation[k], 0, sizeof(animation[k]));
		/* (input = game seconds over the period, its fraction; kinds 1 constant (the first
		value), 2 transition (linear), 3 periodic (its wave at its frequency and phase: 6 slide, 2 cosine ... - the
		engine's periodic functions, the same ids; the shapes other than slide inferred); period 0: a constant.
		Kind 8 (curves) not read: held) */
		if (h3t4_switch("HALO_H3_TEX4_ANIMATION", TRUE) &&
			shader_function_bytes(build, postprocess, template_tag, name, 5 + k, &period, d, sizeof(d), &got) && got >= 0xC &&
			(d[0] == 1 || d[0] == 2 || (d[0] == 3 && got >= 0x2C) || (d[0] == 0 && !h3_x360)) && period >= 0.0f && period < 100000.0f)
		{
			/* (MCC's files write a plain range - the 360's transition, type 2 - as type 0) */
			if (d[0] == 0)
				d[0] = 2;
			animation[k][0] = be_float(d + 4);
			animation[k][1] = be_float(d + 8);
			animation[k][2] = period;
			animation[k][3] = (float)d[0];
			if (d[0] == 3)
			{
				animation[k][4] = (float)d[0x20];
				animation[k][5] = be_float(d + 0x24);
				animation[k][6] = be_float(d + 0x28);
			}
			if (getenv("HALO_H3_TEX4_LOG"))
				platform_log("h3 tex4:   %s offset %c animated: %.3f to %.3f in %.2f s (function %d, wave %d)", name, 'x' + k, animation[k][0],
					animation[k][1], period, (int)d[0], (int)animation[k][4]);
		}
	}
}

/* a render method's texture named name: its map's tag in the map's cache (NONE none), transform, sampler - the store
not asked (h3t4_slot asks it; h3t4_terrain_cube_made needs the tag alone, on every machine) */
H3_ALIGN static long h3t4_slot_tag(struct build *build, unsigned long postprocess, long template_tag, char const *name, boolean normal,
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
			/* (the retail default_vector - a 4 x 4 CTX1 whose every byte is 0xCD, a fill pattern, not a normal:
			read biased it tilts every surface 0.6 toward +x +y and the relief darkened Valhalla's snow and most structure
			by stops. A flat normal stands in for it - inferred: the original's draws show no such tilt; HALO_H3_TEX4_DEFAULT_VECTOR=1
			reads it as stored) */
			if (tag != NONE && normal && !strcmp(tag_short_name(h3_cache_tag_name(cache, tag)), "default_vector") &&
				!h3t4_switch("HALO_H3_TEX4_DEFAULT_VECTOR", FALSE))
				return NONE;
			if (HALO_ENV_TICK("HALO_H3_TEX4_LOG") && tag != NONE)
				platform_log("h3 tex4:   %s %s: %.3f %.3f %.3f %.3f, entry %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x", name,
					tag_short_name(h3_cache_tag_name(cache, tag)), transform[0], transform[1], transform[2], transform[3], texture[0x10],
					texture[0x11], texture[0x12], texture[0x13], texture[0x14], texture[0x15], texture[0x16], texture[0x17], texture[0x18],
					texture[0x19], texture[0x1A], texture[0x1B]);
			return tag;
		}
	}
	return NONE;
}

H3_ALIGN static long h3t4_slot(struct build *build, unsigned long postprocess, long template_tag, char const *name, boolean normal,
	float transform[4], unsigned char *sampler)
{
	return h3t4_texture(build, h3t4_slot_tag(build, postprocess, template_tag, name, normal, transform, sampler), normal);
}

/* (M4: a part made in play asks the same materials again) a record of this material made already: its index, else NONE */
H3_ALIGN static long h3t4_record_find(int kind, char const *name)
{
	long i;

	for (i = 0; h3t4.records && i < h3t4.record_count; i++)
		if (h3t4.records[i].kind == kind && !h3t4.records[i].object_tag_plus_one &&
			!strncmp(h3t4.records[i].name, name, sizeof(h3t4.records[i].name) - 1))
			return i;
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
	r->env_cube = NONE;
	snprintf(r->name, sizeof(r->name), "%s", name);
	(void)s;
	return r;
}

/* a terrain layer's environment and area specular as a share of the light on it, as material_env_share makes a plain
material's: the template's options are its blending, its environment map, then a material each layer (0 diffuse alone,
1 diffuse and specular, 2 no layer). The specular colour is the layer's tint, by its albedo_specular_tint_blend the
albedo itself (taken as the tint too: the blend's albedo half is not split off - INFERRED). The light a surface reflects is
not all that falls on it: against the original's pictures Sandtrap's copper plate asks 0.54 of it, Isolation's metal wall
0.20, and one number stands for both. HALO_H3_TERRAIN_SHARE: that scale (0: none, as before) */
H3_ALIGN static void h3t4_layer_share(struct build *build, unsigned long postprocess, long template_tag, int layer, float share[3],
	boolean area_alone)
{
	float scale = env_float("HALO_H3_TERRAIN_SHARE", 0.4f), coefficient[4], environment[4] = { 0.0f }, area[4] = { 0.0f };
	float tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, env_tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	char name[64];
	int k;

	share[0] = share[1] = share[2] = 0.0f;
	snprintf(name, sizeof(name), "specular_coefficient_m_%d", layer);
	if (scale <= 0.0f || template_option(build, template_tag, 2 + layer) != 1 ||
		!shader_constant(build, postprocess, template_tag, name, coefficient))
	{
		return;
	}
	snprintf(name, sizeof(name), "specular_tint_m_%d", layer);
	shader_constant(build, postprocess, template_tag, name, tint);
	snprintf(name, sizeof(name), "area_specular_contribution_m_%d", layer);
	shader_constant(build, postprocess, template_tag, name, area);
	snprintf(name, sizeof(name), "environment_specular_contribution_m_%d", layer);
	if (!area_alone && template_option(build, template_tag, 1) > 0 && shader_constant(build, postprocess, template_tag, name, environment))
		shader_constant(build, postprocess, template_tag, "env_tint_color", env_tint);
	for (k = 0; k < 3; k++)
	{
		float v = scale * coefficient[0] * tint[k] * (environment[0] * env_tint[k] + area[0]);

		share[k] = v > 0.0f ? v < 4.0f ? v : 4.0f : 0.0f;
	}
}

/* a terrain's static environment cube. A terrain whose environment choice (its template's second option) is 1 reflects
its own environment_map cube - Sandtrap's stone and copper, cube_icecave_a_cubemap: the original's terrain draws fetch a
cube, and its reflection is the white glare on the stone. It was folded into the layers' light as a share
(h3t4_layer_share), which gives no glare. Now the cube is drawn by this engine's reflection pass over the surface
(shader_environment's reflection, part_tags_write_b; the lightmap over it, as the pass's mask takes it) and the share keeps
the area specular alone. Not on the main menu. HALO_H3_TERRAIN_ENV_CUBE: a factor on the gain below (0: the share, as before) */
/* (the gain on the cube's light. The material gives no second strength, no exposure term and no transform for the cube
(its entry: clamped, no transform); the cube is Y8, stored linear (curve 3), 1 at most; its light x specular coefficient x
environment contribution (0.08 on Sandtrap's stone) x the light at the surface still leaves the glare about three times
under the original's. A STAND-IN, fitted to the original's Sandtrap frames: it needs a spec measurement of the original's
environment term) */
#define H3T4_TERRAIN_CUBE_GAIN 3.0f
H3_ALIGN static void h3t4_terrain_cube_find(struct build *build, struct h3t4_record *r, unsigned long postprocess, long template_tag)
{
	float scale[2];
	unsigned char image[0x30];
	long cube;

	if (build->menu_level || h3_odst || template_option(build, template_tag, 1) != 1 || env_float("HALO_H3_TERRAIN_ENV_CUBE", 1.0f) <= 0.0f)
		return;
	cube = shader_texture(build, postprocess, template_tag, "environment_map", scale);
	if (cube != NONE && bitmap_image_header(build, cube, image) && read16(image + 0xA) == 2)
		r->env_cube = cube;
}

/* each layer's environment strength - specular coefficient x environment contribution, its colour the layer's specular
tint x env_tint_color - and the strongest's: the reflection's brightness and colour, the others its mask (each layer's
strength over the strongest's, by its alpha) */
H3_ALIGN static void h3t4_terrain_cube_strengths(struct build *build, struct h3t4_record *r, unsigned long postprocess, long template_tag)
{
	float strength[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, most = 0.0f, env_tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	int i, k, best = -1;

	if (r->env_cube == NONE)
		return;
	shader_constant(build, postprocess, template_tag, "env_tint_color", env_tint);
	for (i = 0; i < 4; i++)
	{
		float coefficient[4] = { 0.0f }, environment[4] = { 0.0f };
		char name[64];

		if (!(r->layers & (1 << i)) || template_option(build, template_tag, 2 + i) != 1)
			continue;
		snprintf(name, sizeof(name), "specular_coefficient_m_%d", i);
		shader_constant(build, postprocess, template_tag, name, coefficient);
		snprintf(name, sizeof(name), "environment_specular_contribution_m_%d", i);
		shader_constant(build, postprocess, template_tag, name, environment);
		strength[i] = coefficient[0] * environment[0];
		if (!(strength[i] > 0.0f))
			strength[i] = 0.0f;
		if (strength[i] > most)
			most = strength[i], best = i;
	}
	if (best < 0 || most < 0.001f)
	{
		r->env_cube = NONE;
		for (i = 0; i < 4; i++)
			if (r->layers & (1 << i))
				h3t4_layer_share(build, postprocess, template_tag, i, r->layer_add[i], FALSE);
		return;
	}
	{
		float tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		char name[64];

		snprintf(name, sizeof(name), "specular_tint_m_%d", best);
		shader_constant(build, postprocess, template_tag, name, tint);
		for (k = 0; k < 3; k++)
			r->env_tint[k] = PIN(tint[k] * env_tint[k], 0.0f, 1.0f);
	}
	r->env_strength = most * H3T4_TERRAIN_CUBE_GAIN * env_float("HALO_H3_TERRAIN_ENV_CUBE", 1.0f);
	for (i = 0; i < 4; i++)
		r->env_gloss[i] = strength[i] / most;
	platform_log("h3 tex4: terrain %s: its static cube %s reflected, strength %.3f (layer %d), colour %.2f %.2f %.2f; layers %.2f %.2f %.2f %.2f",
		r->name, tag_short_name(h3_cache_tag_name(build->cache, r->env_cube)), r->env_strength, best, r->env_tint[0], r->env_tint[1],
		r->env_tint[2], r->env_gloss[0], r->env_gloss[1], r->env_gloss[2], r->env_gloss[3]);
}

/* a terrain's reflection cube (generated kind 9, written with the level's light: bitmap_terrain_cube_write): made on
every machine, whether it draws the material passes or not, from the material alone - its cube, its layers' base maps
named, their strengths - not from the store's record. It is a tag of the level: a joiner makes the level's objects at the
host's tag indices (h2_net_stamp.c), and a dedicated server, which draws no passes and made no record, made the level
without it - Sandbox's two cubes, every tag after them two places on. NONE: none */
H3_ALIGN static long h3t4_terrain_cube_made(struct build *build, unsigned long postprocess, long template_tag, char const *name)
{
	struct h3t4_record r;
	float transform[4];
	unsigned char sampler;
	char path[192];
	long cube;
	int i;

	if (!h3t4_switch("HALO_H3_TEX4_TERRAIN", TRUE) || build->menu_level || h3_odst)
		return NONE;
	memset(&r, 0, sizeof(r));
	r.env_cube = NONE;
	snprintf(r.name, sizeof(r.name), "%s", name);
	if (h3t4_slot_tag(build, postprocess, template_tag, "blend_map", FALSE, transform, &sampler) == NONE)
		return NONE;
	h3t4_terrain_cube_find(build, &r, postprocess, template_tag);
	if (r.env_cube == NONE)
		return NONE;
	for (i = 0; i < 4; i++)
	{
		static char const *const bases[4] = { "base_map_m_0", "base_map_m_1", "base_map_m_2", "base_map_m_3" };

		if (h3t4_slot_tag(build, postprocess, template_tag, bases[i], FALSE, transform, &sampler) != NONE)
			r.layers |= (unsigned char)(1 << i);
	}
	h3t4_terrain_cube_strengths(build, &r, postprocess, template_tag);
	if (!r.layers || r.env_cube == NONE || !(r.env_strength > 0.0f))
		return NONE;
	snprintf(path, sizeof(path), "h3\\bitmaps\\%s reflection %.4f", tag_short_name(h3_cache_tag_name(build->cache, r.env_cube)),
		r.env_strength);
	cube = bitmap_generated(build, path, 9);
	if (cube == NONE)
		return NONE;
	build->bitmaps[cube].h3_tag = r.env_cube;
	build->bitmaps[cube].product_tint[0] = r.env_strength;
	return cube;
}

/* a terrain shader given its record's cube: the terrain's reflection cube (h3t4_terrain_cube_made), drawn at brightness
1 in the record's colour (the frame holds the light's square root: the colour's root) */
H3_ALIGN static void h3t4_terrain_cube_shader(struct build *build, struct shader *s, struct h3t4_record const *r, long cube)
{
	int k;

	(void)build;
	if (r->env_cube == NONE || !(r->env_strength > 0.0f) || cube == NONE)
		return;
	s->env_cube_plus_one = cube + 1;
	s->env_reflection[0] = 1.0f;
	for (k = 0; k < 3; k++)
		s->env_reflection[1 + k] = sqrtf(r->env_tint[k]);
	s->env_terrain = TRUE;
}

/* (shader_index, a terrain made a composite) its record: the blend map and every layer's maps */
H3_ALIGN static void h3t4_terrain(struct build *build, struct shader *s, unsigned long postprocess, long template_tag, char const *name)
{
	struct h3t4_record *r;
	float transform[4];
	unsigned char sampler;
	long blend;
	int i;
	long cube = h3t4_terrain_cube_made(build, postprocess, template_tag, name);

	if (!h3t4_wanted() || !h3t4_switch("HALO_H3_TEX4_TERRAIN", TRUE) || build->menu_level || h3_odst)
		return;
	{
		long found = h3t4_record_find(_h3t4_terrain, name);

		if (found != NONE)
		{
			s->t4_record_plus_one = (short)(found + 1);
			h3t4_terrain_cube_shader(build, s, &h3t4.records[found], cube);
			return;
		}
	}
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: terrain %s", name);
	blend = h3t4_slot(build, postprocess, template_tag, "blend_map", FALSE, transform, &sampler);
	if (blend == NONE || !(r = h3t4_record_new(s, _h3t4_terrain, name)))
		return;
	r->texture[0] = (short)blend;
	memcpy(r->transform[0], transform, sizeof(transform));
	r->sampler[0] = sampler;
	h3t4_terrain_cube_find(build, r, postprocess, template_tag);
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
		{
			r->layers |= (unsigned char)(1 << i);
			h3t4_layer_share(build, postprocess, template_tag, i, r->layer_add[i], r->env_cube != NONE);
			if (getenv("HALO_H3_TEX4_LOG"))
				platform_log("h3 tex4: terrain %s layer %d: share %.3f %.3f %.3f", name, i, r->layer_add[i][0], r->layer_add[i][1], r->layer_add[i][2]);
		}
	}
	h3t4_terrain_cube_strengths(build, r, postprocess, template_tag);
	/* (the template's first option 1: one layer, named by dynamic_material, is not averaged with the others but laid over
	them where its channel of the blend map passes transition_threshold, transition_sharpness the slope of its edge -
	Isolation's rust on its metal walls, an even brown film when averaged. The ramp's shape INFERRED from the names and
	the original's picture. HALO_H3_TERRAIN_TRANSITION=0: averaged, as before) */
	if (template_option(build, template_tag, 0) == 1 && h3t4_switch("HALO_H3_TERRAIN_TRANSITION", TRUE))
	{
		float dynamic[4] = { 0.0f }, sharpness[4] = { 1.0f }, threshold[4] = { 0.0f };

		if (shader_constant(build, postprocess, template_tag, "dynamic_material", dynamic) &&
			shader_constant(build, postprocess, template_tag, "transition_sharpness", sharpness) &&
			shader_constant(build, postprocess, template_tag, "transition_threshold", threshold))
		{
			for (i = 0; i < 4; i++)
				if (dynamic[i] > 0.5f && (r->layers & (1 << i)))
				{
					r->transition[0] = (float)(i + 1);
					r->transition[1] = sharpness[0] > 0.0f ? sharpness[0] : 1.0f;
					r->transition[2] = threshold[0];
					break;
				}
		}
	}
	if (!r->layers)
		return;
	h3t4_terrain_cube_shader(build, s, r, cube);
	s->t4_record_plus_one = (short)(h3t4.record_count + 1);
	pthread_mutex_lock(&h3t4.lock);
	h3t4.record_count++;
	pthread_mutex_unlock(&h3t4.lock);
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
		s->group != 'senv' || (albedo != 0 && albedo != 7 && !((albedo == 3 || albedo == 4) && h3o8_objects_on() &&
		h3t4_level_change_mode() != 0)))
	{
		return;
	}
	b = &build->bitmaps[s->bitmap];
	if (b->generated || b->composite || b->product || (b->mode != 0 && b->mode != 3))
		return;
	{
		long found = h3t4_record_find(_h3t4_plain, name);

		if (found != NONE)
		{
			s->t4_record_plus_one = (short)(found + 1);
			return;
		}
	}
	if (getenv("HALO_H3_TEX4_LOG"))
		platform_log("h3 tex4: plain %s (albedo %d)", name, albedo);
	/* (a terrain of one layer, without a blend map: its first layer's maps) */
	base = h3t4_slot(build, postprocess, template_tag, group_tag == 'rmtr' ? "base_map_m_0" : "base_map", FALSE, transform, &sampler);
	if (base == NONE || !(r = h3t4_record_new(s, _h3t4_plain, name)))
		return;
	r->texture[0] = (short)base;
	memcpy(r->transform[0], transform, sizeof(transform));
	r->sampler[0] = sampler;
	h3t4_slot_animation(build, postprocess, template_tag, group_tag == 'rmtr' ? "base_map_m_0" : "base_map", r->animation[0]);
	{
		static char const *const plain_names[4] = { "detail_map", "detail_map2", "bump_map", "bump_detail_map" };
		static char const *const layer_names[4] = { "detail_map_m_0", "detail_map2", "bump_map_m_0", "detail_bump_m_0" };
		char const *const *names = group_tag == 'rmtr' ? layer_names : plain_names;

		for (k = 0; k < 4; k++)
		{
			long t = h3t4_slot(build, postprocess, template_tag, names[k], k >= 2, transform, &sampler);

			/* (a second detail only where the template multiplies it in: two_detail) */
			if (k == 1 && (albedo != 7 || group_tag == 'rmtr'))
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
	/* the specular mask is base.a x detail.a x albedo_color.a only where the template takes it from the
	diffuse (its specular mask option, category 3, is 1); else alpha 1 */
	{
		float colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		r->mask_from_diffuse = template_option(build, template_tag, 3) == 1;
		r->albedo_alpha = shader_constant(build, postprocess, template_tag, "albedo_color", colour) ? colour[3] : 1.0f;
		if (!(r->albedo_alpha >= 0.0f && r->albedo_alpha <= 1.0f))
			r->albedo_alpha = 1.0f;
	}
	/* (a terrain's one layer: its share by its alpha, as a blended one's) */
	if (group_tag == 'rmtr')
	{
		float share[3];

		r->one_layer = TRUE;
		h3t4_layer_share(build, postprocess, template_tag, 0, share, FALSE);
		r->add = (share[0] + share[1] + share[2]) / 3.0f;
		for (k = 0; k < 3; k++)
			r->add_colour[k] = r->add > 0.0f ? share[k] / r->add : 1.0f;
		r->add_by_alpha = r->mask_from_diffuse = TRUE;
		r->albedo_alpha = 1.0f;
	}
	r->base_scale[0] = s->base_scale[0] != 0.0f ? s->base_scale[0] : 1.0f;
	r->base_scale[1] = s->base_scale[1] != 0.0f ? s->base_scale[1] : 1.0f;
	/* (h3_obj8.inc: a change colour material - a crate's panel_crate_multi -: its change colour map and colours, for
	the model path's draws of it; the level's own texture pass draws base x detail as before) */
	r->albedo = (unsigned char)albedo;
	/* (the asking object only while a prop's model asks - shader_index's other callers, the
	level's own materials, get none) */
	h3o8_change_read(build, r, postprocess, template_tag, shader_asked_by_prop ? h3o8_asking_object : NONE);
	/* (h3_obj8.inc: its material model's constants, for the model path's draws of it) */
	h3o8_read(build, r, h3t4.record_count, postprocess, template_tag);
	s->t4_record_plus_one = (short)(h3t4.record_count + 1);
	pthread_mutex_lock(&h3t4.lock);
	h3t4.record_count++;
	pthread_mutex_unlock(&h3t4.lock);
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

/* a level material with change colour albedo (3, 4): HALO_H3_OBJ8_LEVEL_CHANGE 0 no record (the
first way), 1 a record the level's texture pass draws too (the second: base x detail, without the change colour), 2 a record for
the model path only (an instance placed as an object draws it with its colours; the level's own draws keep the old path) */
#ifndef H3T4_LEVEL_CHANGE_DEFAULT
/* (2: the A/B on Sierra and The Pit - 0 0.550, 1 0.553, 2 0.554 st, all within noise - did not show the level's draws
better with the record, so the level keeps its old path and the model path its colours) */
#define H3T4_LEVEL_CHANGE_DEFAULT 2
#endif
H3_ALIGN static int h3t4_level_change_mode(void)
{
	static int mode = -1;

	if (mode < 0)
	{
		char const *v = getenv("HALO_H3_OBJ8_LEVEL_CHANGE");

		mode = v && *v ? atoi(v) : H3T4_LEVEL_CHANGE_DEFAULT;
	}
	return mode;
}

H3_ALIGN static struct h3t4_record const *h3t4_record_of(void const *shader_environment);

/* the record a level draw of a material takes: not a change colour one kept for the model path (M7) */
H3_ALIGN static struct h3t4_record const *h3t4_level_record_of(void const *shader_environment)
{
	struct h3t4_record const *r = h3t4_record_of(shader_environment);

	if (r && (r->albedo == 3 || r->albedo == 4) && !r->object_tag_plus_one && h3t4_level_change_mode() == 2)
		return NULL;
	return r;
}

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

/* (the curve code a slot's map is read through in the shader: 0 about gamma 2 (xRGB, gamma 2, unknown), 1 linear -
an sRGB map is made an sRGB GL texture, read linear) */
H3_ALIGN static float h3t4_curve(long index)
{
	unsigned char curve = index >= 0 && index < h3t4.texture_count ? h3t4.textures[index].curve : 0;

	if (HALO_ENV_TICK("HALO_H3_CURVES") && !atoi(HALO_ENV_TICK("HALO_H3_CURVES")))
		return 0.0f;
	return curve == 3 || curve == 5 ? 1.0f : 0.0f;
}

/* (its mips' averaging: 0 as light about gamma 2, 1 as stored, 2 as light through sRGB) */
H3_ALIGN static int h3t4_mip_curve(struct h3t4_texture const *t)
{
	return t->normal || t->curve == 3 ? 1 : t->curve == 5 ? 2 : 0;
}

/* ---------- GL textures from the stored blocks (H3): the top level as stored, the mips made here */

/* a block of 16 texels (RGBA) of an image, its edge texels repeated past its sides */
H3_ALIGN static void h3t4_block_texels(unsigned char const *rgba, long w, long h, long bx, long by, unsigned char texels[16][4])
{
	int i;

	for (i = 0; i < 16; i++)
	{
		long x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);

		x = x < w ? x : w - 1;
		y = y < h ? y : h - 1;
		memcpy(texels[i], rgba + 4 * (y * w + x), 4);
	}
}

/* one channel of 16 texels as a BC4 block (the DXT5 alpha encoder's) */
H3_ALIGN static void h3t4_bc4_encode(unsigned char const texels[16][4], int channel, unsigned char out[8])
{
	unsigned char t[16][4], both[16];
	int i;

	for (i = 0; i < 16; i++)
	{
		t[i][0] = t[i][1] = t[i][2] = 0;
		t[i][3] = texels[i][channel];
	}
	{
		unsigned char block[16];

		block_encode((unsigned char const (*)[4])t, block, TRUE);
		memcpy(out, block, 8);
	}
	(void)both;
}

/* a DXT1 block keeping its 1-bit alpha: a block with a texel under half alpha drawn three-colour (c0 <= c1: 0, 1, their
middle, transparent) */
H3_ALIGN static void h3t4_bc1a_encode(unsigned char const texels[16][4], unsigned char out[8])
{
	unsigned char lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
	unsigned long c0, c1, bits = 0;
	float palette[3][3];
	boolean any = FALSE;
	int i, k;

	for (i = 0; i < 16; i++)
		any |= texels[i][3] < 128;
	if (!any)
	{
		block_encode(texels, out, FALSE);
		return;
	}
	for (i = 0; i < 16; i++)
	{
		if (texels[i][3] < 128)
			continue;
		for (k = 0; k < 3; k++)
		{
			lo[k] = texels[i][k] < lo[k] ? texels[i][k] : lo[k];
			hi[k] = texels[i][k] > hi[k] ? texels[i][k] : hi[k];
		}
	}
	if (lo[0] > hi[0])
		memset(lo, 0, 3), memset(hi, 0, 3);
	c0 = rgb565(lo);
	c1 = rgb565(hi);
	if (c0 > c1)
	{
		unsigned long t = c0;

		c0 = c1;
		c1 = t;
	}
	for (k = 0; k < 3; k++)
	{
		float e0 = k == 0 ? ((c0 >> 11) & 31) * 255.0f / 31.0f : k == 1 ? ((c0 >> 5) & 63) * 255.0f / 63.0f : (c0 & 31) * 255.0f / 31.0f;
		float e1 = k == 0 ? ((c1 >> 11) & 31) * 255.0f / 31.0f : k == 1 ? ((c1 >> 5) & 63) * 255.0f / 63.0f : (c1 & 31) * 255.0f / 31.0f;

		palette[0][k] = e0;
		palette[1][k] = e1;
		palette[2][k] = 0.5f * (e0 + e1);
	}
	for (i = 0; i < 16; i++)
	{
		unsigned long choice = 3;

		if (texels[i][3] >= 128)
		{
			float best = 1e30f;
			int j;

			for (j = 0; j < 3; j++)
			{
				float d = 0.0f;

				for (k = 0; k < 3; k++)
					d += (texels[i][k] - palette[j][k]) * (texels[i][k] - palette[j][k]);
				if (d < best)
					best = d, choice = (unsigned long)j;
			}
		}
		bits |= choice << (2 * i);
	}
	write16(out, (long)c0);
	write16(out + 2, (long)c1);
	write32(out + 4, bits);
}

/* the block size of a GL format (0: not compressed) */
H3_ALIGN static int h3t4_block_bytes(int format)
{
	switch (format % _h3t4_gl_srgb_offset)
	{
		case _h3t4_gl_bc1: case _h3t4_gl_bc1a: case _h3t4_gl_bc4:
			return 8;
		case _h3t4_gl_bc2: case _h3t4_gl_bc3: case _h3t4_gl_bc5:
			return 16;
	}
	return 0;
}

/* an RGBA level encoded in a GL format: the caller frees it; NULL out of memory */
H3_ALIGN static unsigned char *h3t4_level_encode(unsigned char const *rgba, long w, long h, int format, int swizzle, unsigned long *size)
{
	int base = format % _h3t4_gl_srgb_offset, block = h3t4_block_bytes(format);
	long bw = (w + 3) / 4, bh = (h + 3) / 4, bx, by;
	unsigned char *out;

	if (!block)
	{
		long n = w * h, i;
		int channels = base == _h3t4_gl_rg8 ? 2 : 4;

		*size = (unsigned long)(n * channels);
		out = malloc(*size + 1);
		for (i = 0; out && i < n; i++)
			memcpy(out + channels * i, rgba + 4 * i, (size_t)channels);
		return out;
	}
	*size = (unsigned long)(bw * bh * block);
	out = malloc(*size + 1);
	for (by = 0; out && by < bh; by++)
	{
		for (bx = 0; bx < bw; bx++)
		{
			unsigned char texels[16][4], *o = out + block * (by * bw + bx);
			int i;

			h3t4_block_texels(rgba, w, h, bx, by, texels);
			switch (base)
			{
				case _h3t4_gl_bc1:
					block_encode((unsigned char const (*)[4])texels, o, FALSE);
					break;
				case _h3t4_gl_bc1a:
					h3t4_bc1a_encode((unsigned char const (*)[4])texels, o);
					break;
				case _h3t4_gl_bc2:
					for (i = 0; i < 8; i++)
						o[i] = (unsigned char)((texels[2 * i][3] + 8) / 17 | ((texels[2 * i + 1][3] + 8) / 17) << 4);
					block_encode((unsigned char const (*)[4])texels, o + 8, FALSE);
					break;
				case _h3t4_gl_bc3:
					block_encode((unsigned char const (*)[4])texels, o, TRUE);
					break;
				case _h3t4_gl_bc4:
					/* (the channel the GPU reads as red: the alpha for an alpha map, else the grey) */
					h3t4_bc4_encode((unsigned char const (*)[4])texels, swizzle == 3 ? 3 : 0, o);
					break;
				case _h3t4_gl_bc5:
					h3t4_bc4_encode((unsigned char const (*)[4])texels, 0, o);
					h3t4_bc4_encode((unsigned char const (*)[4])texels, swizzle == 1 ? 3 : 1, o + 8);
					break;
			}
		}
	}
	return out;
}

/* the 360's hardware gamma curve of an xRGB map: an 8-bit code to light in four
straight pieces (c < 64: c; < 96: 2c - 64; < 192: 4c - 256; else 8c - 1024; plus floor(L x slope / 1024)), / 1023 */
static float h3t4_gamma360[256];

H3_ALIGN static float h3t4_gamma360_of(int c)
{
	if (h3t4_gamma360[255] == 0.0f)
	{
		int k;

		for (k = 0; k < 256; k++)
		{
			int slope = k < 64 ? 1 : k < 96 ? 2 : k < 192 ? 4 : 8;
			int l = k < 64 ? k : k < 96 ? 2 * k - 64 : k < 192 ? 4 * k - 256 : 8 * k - 1024;

			l += l * slope / 1024;
			h3t4_gamma360[k] = (float)l / 1023.0f;
		}
	}
	return h3t4_gamma360[c < 0 ? 0 : c > 255 ? 255 : c];
}

/* curve 0 the 360's gamma (averaged as light), 1 linear, 2 sRGB */
H3_ALIGN static float h3t4_to_light(unsigned char v, int curve)
{
	float f = v / 255.0f;

	return curve == 1 ? f : curve == 2 ? (f <= 0.04045f ? f / 12.92f : powf((f + 0.055f) / 1.055f, 2.4f)) : h3t4_gamma360_of(v);
}

H3_ALIGN static unsigned char h3t4_from_light(float l, int curve)
{
	float f;

	if (curve == 0)
	{
		int lo = 0, hi = 255;

		if (l <= 0.0f)
			return 0;
		while (hi - lo > 1)
		{
			int mid = (lo + hi) / 2;

			if (h3t4_gamma360_of(mid) <= l)
				lo = mid;
			else
				hi = mid;
		}
		return (unsigned char)(l - h3t4_gamma360_of(lo) < h3t4_gamma360_of(hi) - l ? lo : hi);
	}
	f = curve == 1 ? l : l <= 0.0031308f ? l * 12.92f : 1.055f * powf(l, 1.0f / 2.4f) - 0.055f;
	f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
	return (unsigned char)(f * 255.0f + 0.5f);
}

/* the next mip of an RGBA level (2 x 2 boxes, the edge repeated on an odd side): colour channels averaged as light
through curve (mips in linear light for gamma maps), alpha and normals (curve 1) as stored */
H3_ALIGN static unsigned char *h3t4_mip_next(unsigned char const *rgba, long w, long h, long *nw, long *nh, int curve)
{
	long x, y, ow = w > 1 ? w / 2 : 1, oh = h > 1 ? h / 2 : 1;
	unsigned char *out = malloc((size_t)(ow * oh * 4));

	*nw = ow;
	*nh = oh;
	for (y = 0; out && y < oh; y++)
	{
		for (x = 0; x < ow; x++)
		{
			long x0 = w > 1 ? 2 * x : x, x1 = w > 1 ? (2 * x + 1 < w ? 2 * x + 1 : w - 1) : x;
			long y0 = h > 1 ? 2 * y : y, y1 = h > 1 ? (2 * y + 1 < h ? 2 * y + 1 : h - 1) : y;
			unsigned char const *t[4] = { rgba + 4 * (y0 * w + x0), rgba + 4 * (y0 * w + x1), rgba + 4 * (y1 * w + x0), rgba + 4 * (y1 * w + x1) };
			int k;

			for (k = 0; k < 4; k++)
			{
				if (k == 3 || curve == 1)
					out[4 * (y * ow + x) + k] = (unsigned char)((t[0][k] + t[1][k] + t[2][k] + t[3][k] + 2) / 4);
				else
					out[4 * (y * ow + x) + k] = h3t4_from_light(0.25f * (h3t4_to_light(t[0][k], curve) + h3t4_to_light(t[1][k], curve) +
						h3t4_to_light(t[2][k], curve) + h3t4_to_light(t[3][k], curve)), curve);
			}
		}
	}
	return out;
}

/* a level of a detail map with its contrast left (0..1) about its mean, as it is stored; NULL: no memory */
H3_ALIGN static unsigned char *h3t4_level_fade(unsigned char const *rgba, long w, long h, float contrast)
{
	unsigned char *out = malloc((unsigned long)w * h * 4);
	unsigned long n = (unsigned long)w * h, i;
	int k;

	if (!out)
		return NULL;
	contrast = contrast > 0.0f ? contrast : 0.0f;
	for (k = 0; k < 4; k++)
	{
		double sum = 0.0;
		float mean;

		for (i = 0; i < n; i++)
			sum += rgba[4 * i + k];
		mean = (float)(sum / (double)n);
		for (i = 0; i < n; i++)
			out[4 * i + k] = (unsigned char)(mean + ((float)rgba[4 * i + k] - mean) * contrast + 0.5f);
	}
	return out;
}

/* a GL texture made from an RGBA top level (decoded or made) and, where given, the top level's own blocks (stored,
the disc's: used as they are when the top level is kept). first: the first level kept (the budget's). Levels encoded
in format; detail_levels: a detail map's (detail_fade_levels). FALSE: GL refused it or no memory */
H3_ALIGN static boolean h3t4_make(int id, unsigned char const *rgba, long w, long h, int format, int swizzle, int curve,
	unsigned char const *stored, unsigned long stored_size, int first, float detail_levels, unsigned long *bytes_out)
{
	struct h3t4_gl_upload upload;
	unsigned char *levels[H3T4_GL_LEVELS];
	unsigned char *mip = NULL;
	unsigned char const *at = rgba;
	long lw = w, lh = h;
	int level = 0, n = 0, i;
	boolean ok;

	memset(&upload, 0, sizeof(upload));
	memset(levels, 0, sizeof(levels));
	upload.format = format;
	upload.swizzle = swizzle;
	*bytes_out = 0;
	for (;;)
	{
		if (level >= first && n < H3T4_GL_LEVELS)
		{
			unsigned long size = 0;

			if (level == 0 && stored)
			{
				upload.levels[n].data = stored;
				size = stored_size;
			}
			else
			{
				unsigned char *faded = level > 0 && detail_levels > 0.0f ? h3t4_level_fade(at, lw, lh, 1.0f - (float)level / detail_levels) : NULL;

				levels[n] = h3t4_level_encode(faded ? faded : at, lw, lh, format, swizzle, &size);
				free(faded);
				if (!levels[n])
					break;
				upload.levels[n].data = levels[n];
			}
			upload.levels[n].size = size;
			upload.levels[n].width = (int)lw;
			upload.levels[n].height = (int)lh;
			*bytes_out += size;
			n++;
		}
		if ((lw == 1 && lh == 1) || n >= H3T4_GL_LEVELS)
			break;
		{
			long nw, nh;
			unsigned char *next = h3t4_mip_next(at, lw, lh, &nw, &nh, curve);

			free(mip);
			mip = next;
			if (!next)
				break;
			at = next;
			lw = nw;
			lh = nh;
			level++;
		}
	}
	free(mip);
	upload.level_count = n;
	ok = n > 0 && halo_h3t4_texture_make && halo_h3t4_texture_make(id, h3t4.generation, &upload) != 0;
	for (i = 0; i < n; i++)
		free(levels[i]);
	return ok;
}

/* the GL format, swizzle and the stored blocks' use of a store texture's stored format */
H3_ALIGN static int h3t4_format_of(struct h3t4_texture const *t, int *swizzle, boolean *native)
{
	int srgb = !t->normal && t->curve == 5 ? _h3t4_gl_srgb_offset : 0;

	*swizzle = 0;
	*native = TRUE;
	/* (a device without swizzles: the formats read through one decoded, every channel where it is read) */
	if (halo_h3t4_no_swizzle && (t->format == 31 || t->format == 38 || t->format == 37 || t->format == 39))
	{
		*native = FALSE;
		return _h3t4_gl_rgba8;
	}
	switch (t->format)
	{
		case 14: return _h3t4_gl_bc1a + srgb;
		case 15: return _h3t4_gl_bc2 + srgb;
		case 16: return _h3t4_gl_bc3 + srgb;
		case 31: case 38: *swizzle = 2; return _h3t4_gl_bc4;
		case 37: *swizzle = 3; return _h3t4_gl_bc4;
		case 33: return _h3t4_gl_bc5;
		case 39: *swizzle = 1; return _h3t4_gl_bc5;
	}
	/* (CTX1: expanded, RG8; the rest decoded, RGBA8) */
	*native = FALSE;
	if (t->normal)
		return _h3t4_gl_rg8;
	return _h3t4_gl_rgba8 + srgb;
}

/* (H3) the first level a texture keeps under the budget: its top level dropped until it fits, at least 64 a side.
Without HALO_H3_TEXTURE_BUDGET the budget is half the video memory the driver reports free at the level's
first texture (GL_ATI_meminfo / GL_NVX_gpu_memory_info), at most 2 GB, else 768 MB; halved while the 32-bit process's
address space is past 3 GB */
H3_ALIGN static int h3t4_budget_first(long w, long h, unsigned long bytes)
{
	int first = 0;
	unsigned long long budget;

	if (!h3t4.budget_known)
	{
		long mb = halo_h3t4_vram_mb ? halo_h3t4_vram_mb() : -1;

		h3t4.budget_known = TRUE;
		if (!getenv("HALO_H3_TEXTURE_BUDGET") || !*getenv("HALO_H3_TEXTURE_BUDGET"))
			h3t4.budget = mb > 0 ? (unsigned long long)mb << 19 : 768ULL << 20;
		/* (no more than 2 GB however much the device has: the driver keeps a 32-bit process's texture copies in its
		address space too) */
		if (h3t4.budget > 2048ULL << 20)
			h3t4.budget = 2048ULL << 20;
		platform_log("h3 tex4: texture budget %llu MB (the device reports %ld MB free video memory)", h3t4.budget >> 20, mb);
	}
	budget = h3t4.budget;
	if (h3t4_vm_mb() > 3072)
		budget /= 2;

	while (budget && h3t4.gl_bytes + bytes > budget && w > 64 && h > 64)
	{
		w /= 2;
		h /= 2;
		bytes /= 4;
		first++;
	}
	return first;
}

/* a store texture bound at extra slot slot: made the first time. FALSE: not drawable (the earlier draw then) */
H3_ALIGN static boolean h3t4_bind(int slot, long index, unsigned char sampler)
{
	struct h3t4_texture *t;
	unsigned char *rgba = NULL;
	int format, swizzle, first;
	boolean native, ok;
	unsigned long bytes = 0;

	if (index < 0 || index >= h3t4.texture_count || !halo_h3t4_texture_bind)
		return FALSE;
	t = &h3t4.textures[index];
	if (t->failed)
		return FALSE;
	if (t->resident)
		return halo_h3t4_texture_bind(slot, (int)index, h3t4.generation, sampler) != 0;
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
		pthread_mutex_unlock(&h3t4.lock);
		/* (no memory now: tried again at the next draw, a few times) */
		if (++t->tries >= 4)
			t->failed = TRUE;
		platform_log("h3 tex4: texture %ld (format %d, %ux%u) could not be decoded", index, (int)t->format, t->width, t->height);
		return FALSE;
	}
	/* (L2: DXT3a / DXT5a alpha maps read rgb 0) */
	if (t->format == 35 || t->format == 37)
	{
		unsigned long n = (unsigned long)t->width * t->height, i;

		for (i = 0; i < n; i++)
			rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = 0;
	}
	format = h3t4_format_of(t, &swizzle, &native);
	{
		unsigned long whole = h3t4_block_bytes(format) ? (unsigned long)(((t->width + 3) / 4) * ((t->height + 3) / 4) * h3t4_block_bytes(format)) :
			(unsigned long)t->width * t->height * (format % _h3t4_gl_srgb_offset == _h3t4_gl_rg8 ? 2 : 4);

		first = h3t4_budget_first(t->width, t->height, whole * 4 / 3) + t->tries;
	}
	ok = h3t4_make((int)index, rgba, t->width, t->height, format, swizzle, h3t4_mip_curve(t), native ? t->raw : NULL,
		t->raw_size, first, t->normal ? 0.0f : t->source.detail_levels, &bytes);
	if (ok)
		ok = halo_h3t4_texture_bind(slot, (int)index, h3t4.generation, sampler) != 0;
	if (ok)
	{
		t->resident = TRUE;
		t->gl_bytes = bytes;
		h3t4.gl_bytes += bytes;
		h3t4.decoded++;
		h3t4.decoded_bytes += bytes;
		free(t->raw);
		t->raw = NULL;
	}
	else if (++t->tries >= 4)
	{
		/* (GL refused it, smaller each time: its bytes kept until then; now the earlier draw) */
		t->failed = TRUE;
		free(t->raw);
		t->raw = NULL;
		platform_log("h3 tex4: texture %ld (%ux%u format %d) refused by GL %d times: drawn as before", index, t->width, t->height, (int)t->format,
			t->tries);
	}
	pthread_mutex_unlock(&h3t4.lock);
	free(rgba);
	if (HALO_ENV_TICK("HALO_H3_TEX4_LOG") && ok && ((h3t4.decoded & 31) == 1 || first) && halo_h3t4_texture_stats)
	{
		long count = 0;
		unsigned long long gl = 0;

		halo_h3t4_texture_stats(&count, &gl);
		platform_log("h3 tex4: %ld textures made, %llu MB in GL (budget %llu MB; the store's %llu MB); address space %ld MB%s", count, gl >> 20,
			h3t4.budget >> 20, h3t4.gl_bytes >> 20, h3t4_vm_mb(), first ? " - this one without its top levels" : "");
	}
	return ok;
}

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);

/* the passes' programs. h2u (the caller's u[k] is h2u[k + 1]): 1 kind (1 plain, 2 terrain), layers mask, debug,
detail multiplier; 2 the base scale the vertices carry (x y), the bump scale the lightmap pass's T0 carries (x y);
3 tint rgb, add; 4 add colour rgb, add by alpha; 5..21 the slots' transforms; 22..26 the slots' curves (4 a vec4);
27..31 the slots' present flags (4 a vec4); 32 the material colour (lightmap pass), relief strength; 34 a terrain's transition; 35..38 a terrain's
layers' shares */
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
	"uniform vec4 h2u[39];\n" \
	"uniform sampler2D tex4;\nuniform sampler2D tex5;\nuniform sampler2D tex6;\nuniform sampler2D tex7;\nuniform sampler2D tex8;\n" \
	"uniform sampler2D tex9;\nuniform sampler2D tex10;\nuniform sampler2D tex11;\nuniform sampler2D tex12;\n" \
	"vec2 xf(int i, vec2 uv) { return uv * h2u[5 + i].xy + h2u[5 + i].zw; }\n" \
	"float curve_of(int i) { return h2u[22 + i / 4][i % 4]; }\n" \
	"float has(int i) { return h2u[27 + i / 4][i % 4]; }\n" \
	"vec3 lin(vec3 v, int i)\n" \
	"{\n" \
	"	float c = curve_of(i);\n" \
	"	if (c < 0.5) { vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n" \
	"		vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n" \
	"		return (l + l * s / 1024.0) / 1023.0; }\n" \
	"	if (c < 1.5) return v;\n" \
	"	return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v));\n" \
	"}\n" \
	"vec4 weights(vec4 b)\n" \
	"{\n" \
	"	int layers = int(h2u[1].y + 0.5);\n" \
	"	vec4 present = vec4((layers & 1) != 0 ? 1.0 : 0.0, (layers & 2) != 0 ? 1.0 : 0.0, (layers & 4) != 0 ? 1.0 : 0.0, (layers & 8) != 0 ? 1.0 : 0.0);\n" \
	"	vec4 w = b * present;\n" \
	"	float sum = w.x + w.y + w.z + w.w;\n" \
	"	if (h2u[34].x > 0.5)\n" \
	"	{\n" \
	"		vec4 own = vec4(1.0) - step(vec4(0.5), abs(vec4(1.0, 2.0, 3.0, 4.0) - h2u[34].xxxx));\n" \
	"		float over = clamp((dot(w, own) - h2u[34].z) * h2u[34].y, 0.0, 1.0);\n" \
	"		vec4 rest = w * (vec4(1.0) - own);\n" \
	"		sum = rest.x + rest.y + rest.z + rest.w;\n" \
	"		return sum > 0.0001 ? rest / sum * (1.0 - over) + own * over : own;\n" \
	"	}\n" \
	"	if (sum <= 0.0001) return present.x > 0.5 ? vec4(1.0, 0.0, 0.0, 0.0) : present.y > 0.5 ? vec4(0.0, 1.0, 0.0, 0.0) :\n" \
	"		present.z > 0.5 ? vec4(0.0, 0.0, 1.0, 0.0) : vec4(0.0, 0.0, 0.0, 1.0);\n" \
	"	return w / sum;\n" \
	"}\n"

/* (two_detail: base x detail x detail 2 x 4.59479 twice - inferred, not confirmed; the earlier reading too. The
first numbers were taken against frozen-exposure frames; with the later light (live exposure, the lightmap doubled) The
Storm's two_detail ground at one test spot is -0.17 stop from the live golden frame with it (it would be about 1.1 stops
darker without) - one two_detail draw still to be measured in the original game) */
/* the texture pass: terrain units tex4 blend, tex5..tex12 the layers' base and detail (2 a layer); plain tex4 base,
tex5 detail, tex6 detail 2 */
static char const h3t4_texture_source[] =
	H3T4_SOURCE_HEAD
	/* (a layer's two maps are read where it is named: a program for bgfx may not hand a sampler to a function) */
	"vec3 layer_of(vec4 bt, vec4 dt, int i, inout float a)\n"
	"{\n"
	"	a = bt.a * dt.a;\n"
	"	return lin(bt.rgb, 1 + 4 * i) * (has(2 + 4 * i) > 0.5 ? lin(dt.rgb, 2 + 4 * i) : vec3(has(2 + 4 * i) > 0.1 ? 1.0 / h2u[1].w : 1.0));\n"
	"}\n"
	"#define layer(b, d, i, uv, a) layer_of(texture(b, xf(1 + 4 * i, uv)), has(2 + 4 * i) > 0.5 ? texture(d, xf(2 + 4 * i, uv)) : vec4(1.0), i, a)\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = xT0.xy / h2u[2].xy;\n"
	"	if (h2u[1].z > 8.5 && h2u[1].z < 9.5) { fragment_color = vec4(1.0); return; }\n"
	"	vec3 albedo;\n"
	"	vec3 detail = vec3(1.0), layers_added = vec3(0.0);\n"
	"	float alpha;\n"
	"	if (h2u[1].x > 1.5)\n"
	"	{\n"
	"		vec4 w = weights(texture(tex4, xf(0, uv)));\n"
	"		float a0 = 1.0, a1 = 1.0, a2 = 1.0, a3 = 1.0;\n"
	"		vec3 l0 = layer(tex5, tex6, 0, uv, a0), l1 = layer(tex7, tex8, 1, uv, a1);\n"
	"		vec3 l2 = layer(tex9, tex10, 2, uv, a2), l3 = layer(tex11, tex12, 3, uv, a3);\n"
	"		albedo = w.x * l0 + w.y * l1 + w.z * l2 + w.w * l3;\n"
	"		layers_added = w.x * a0 * h2u[35].rgb + w.y * a1 * h2u[36].rgb + w.z * a2 * h2u[37].rgb + w.w * a3 * h2u[38].rgb;\n"
	"		alpha = h2u[33].z > 1.5 ? w.x * a0 * h2u[35].w + w.y * a1 * h2u[36].w + w.z * a2 * h2u[37].w + w.w * a3 * h2u[38].w :\n"
	"			h2u[33].z > 0.5 ? w.x * a0 + w.y * a1 + w.z * a2 + w.w * a3 : 1.0;\n"
	"		if (h2u[1].z > 0.5 && h2u[1].z < 1.5) { fragment_color = vec4(w.rgb, 1.0); return; }\n"
	"		if (h2u[1].z > 1.5 && h2u[1].z < 2.5) { fragment_color = vec4(sqrt(l0), 1.0); return; }\n"
	"	}\n"
	"	else\n"
	"	{\n"
	"		vec4 bt = texture(tex4, xf(0, uv));\n"
	"		vec4 dt = has(1) > 0.5 ? texture(tex5, xf(1, uv)) : vec4(1.0);\n"
	"		vec4 d2 = has(2) > 0.5 ? texture(tex6, xf(2, uv)) : vec4(1.0);\n"
	"		detail = (has(1) > 0.5 ? lin(dt.rgb, 1) : vec3(has(1) > 0.1 ? 1.0 / h2u[1].w : 1.0)) * (has(2) > 0.5 ? lin(d2.rgb, 2) * h2u[1].w : vec3(1.0));\n"
	"		albedo = lin(bt.rgb, 0) * detail;\n"
	"		alpha = h2u[33].z > 0.5 ? bt.a * dt.a * d2.a * h2u[33].w : 1.0;\n"
	"		if (h2u[1].z > 4.5 && h2u[1].z < 5.5) { fragment_color = vec4(sqrt(lin(bt.rgb, 0)), 1.0); return; }\n"
	"		if (h2u[1].z > 5.5 && h2u[1].z < 6.5) { fragment_color = vec4(sqrt(clamp(lin(dt.rgb, 1) * h2u[1].w * 0.5, 0.0, 1.0)), 1.0); return; }\n"
	"		if (h2u[1].z > 6.5 && h2u[1].z < 7.5) { fragment_color = vec4(sqrt(h2u[3].rgb), 1.0); return; }\n"
	"		if (h2u[1].z > 7.5 && h2u[1].z < 8.5) { fragment_color = vec4(fract(uv), 0.0, 1.0); return; }\n"
	"	}\n"
	"	albedo *= h2u[1].w * h2u[3].rgb;\n"
	"	vec3 added = h2u[3].w * h2u[4].rgb * (h2u[4].w > 0.5 ? alpha : 1.0);\n"
	"	albedo += h2u[33].y > 0.5 && h2u[1].x < 1.5 ? added * detail * h2u[1].w : added;\n"
	"	albedo += layers_added;\n"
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
	"vec3 slope_of(vec2 b, vec2 d)\n"
	"{\n"
	"	vec2 s = b * 2.0 - 1.0;\n"
	"	s += d * 2.0 - 1.0;\n"
	"	return vec3(s, sqrt(max(1.0 - dot(s, s), 0.0)));\n"
	"}\n"
	/* (a map the layer has not: 0.5, no slope) */
	"#define slope(b, d, i, uv) slope_of(has(3 + 4 * i) > 0.5 ? texture(b, xf(3 + 4 * i, uv)).rg : vec2(0.5), has(4 + 4 * i) > 0.5 ? texture(d, xf(4 + 4 * i, uv)).rg : vec2(0.5))\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = xT0.xy / (h2u[2].zw * h2u[2].xy);\n"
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

static float h3t4_uniforms[38][4];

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
			/* (a terrain layer's map, or a detail map, not drawable: a detail as the default detail would be (L4: flag 0.25 -
			1 / 4.59479); a base drawn missing, the layer kept for its weight) */
			if ((r->kind == _h3t4_terrain && s != 0) || (r->kind == _h3t4_plain && s >= 1 && s <= 2))
			{
				u[26 + s / 4][s % 4] = 0.25f;
				continue;
			}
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
	u[32][2] = r->kind == _h3t4_terrain && r->env_cube != NONE ? 2.0f : r->mask_from_diffuse ? 1.0f : 0.0f;
	u[32][3] = r->albedo_alpha;
	u[1][0] = r->base_scale[0];
	u[1][1] = r->base_scale[1];
	u[1][2] = u[1][3] = 1.0f;
	for (i = 0; i < 3; i++)
	{
		u[2][i] = r->tint[i];
		u[3][i] = r->add_colour[i];
	}
	u[2][3] = r->add;
	for (i = 0; i < 4; i++)
	{
		memcpy(u[34 + i], r->layer_add[i], sizeof(r->layer_add[i]));
		u[34 + i][3] = r->env_gloss[i];
	}
	memcpy(u[33], r->transition, sizeof(r->transition));
	u[3][3] = r->add_by_alpha ? 1.0f : 0.0f;
	for (i = 0; i < H3T4_SLOTS; i++)
	{
		int k;

		memcpy(u[4 + i], r->transform[i], sizeof(u[4 + i]));
		u[21 + i / 4][i % 4] = h3t4_curve(r->texture[i]);
		for (k = 0; k < 2; k++)
		{
			float const *a = r->animation[i][k];
			int kind = (int)(a[3] + 0.5f);

			if (kind)
			{
				float x = a[2] > 0.0f ? time / a[2] - floorf(time / a[2]) : 0.0f, f;

				if (kind == 1)
					f = 0.0f;
				else if (kind == 2)
					f = x;
				else
				{
					real periodic_function_evaluate(short function_type, real input);
					float frequency = a[5] != 0.0f ? a[5] : 1.0f;

					f = (float)periodic_function_evaluate((short)a[4], x * frequency + a[6]);
				}
				u[4 + i][2 + k] = a[0] + (a[1] - a[0]) * f;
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
	if (!h3t4_halo3())
		return FALSE;
	h3t4_render_tick();
	if (!normal_mode || !halo_custom_fragment_program || !halo_custom_fragment_extra || !(r = h3t4_level_record_of(shader_environment)))
		return FALSE;
	if (!h3t4_prepare(r, r->kind == _h3t4_terrain ? terrain_slots : plain_slots, r->kind == _h3t4_terrain ? 9 : 3, time))
		return FALSE;
	halo_custom_fragment_program(h3t4_texture_source, &h3t4_uniforms[0][0], 38);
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
	if (!h3t4_halo3())
		return FALSE;
	h3t4_render_tick();
	if (relief_on < 0)
		relief_on = h3t4_switch("HALO_H3_TEX4_RELIEF", TRUE);
	if (!relief_on || !lightmap_ok || !halo_custom_fragment_program || !halo_custom_fragment_extra || !(r = h3t4_level_record_of(shader_environment)) ||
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
	halo_custom_fragment_program(h3t4_lightmap_source, &h3t4_uniforms[0][0], 38);
	h3t4.pass_on = TRUE;
	return TRUE;
}

/* (the render thread, each hook) the GL side of what the make threads let go: an old level's textures (M4), a
replaced substitute's */
H3_ALIGN static void h3t4_render_tick(void)
{
	long i;

	if (h3t4.release_pending && halo_h3t4_release)
	{
		halo_h3t4_release(h3t4.release_pending);
		h3t4.release_pending = 0;
	}
	if (!h3t4.ids_pending || !h3t4.substitutes || !halo_h3t4_release_id)
		return;
	h3t4.ids_pending = FALSE;
	for (i = 0; i < h3t4.substitute_count; i++)
	{
		if (h3t4.substitutes[i].index == -2)
		{
			halo_h3t4_release_id((int)(H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS + i));
			h3t4.substitutes[i].index = -3;
			h3t4.substitutes[i].resident = FALSE;
			/* (its bytes out of the budget's count) */
			h3t4.gl_bytes = h3t4.gl_bytes > h3t4.substitutes[i].gl_bytes ? h3t4.gl_bytes - h3t4.substitutes[i].gl_bytes : 0;
			h3t4.substitutes[i].gl_bytes = 0;
		}
	}
}

/* (M5) a Halo 3 level: the hooks do nothing else; a Halo 2 level loaded after one has the substitutes let go */
H3_ALIGN static boolean h3t4_halo3(void)
{
	boolean halo3_mode_active(void);

	if (halo3_mode_active())
		return TRUE;
	if (h3t4.substitute_count && h3t4.lock_made)
	{
		long i;

		pthread_mutex_lock(&h3t4.lock);
		for (i = 0; h3t4.substitutes && i < h3t4.substitute_count; i++)
		{
			free(h3t4.substitutes[i].raw);
			h3t4.substitutes[i].raw = NULL;
		}
		h3t4.substitute_count = 0;
		h3t4.texture_count = 0;
		h3t4.record_count = 0;
		h3t4.generation++;
		pthread_mutex_unlock(&h3t4.lock);
		if (halo_h3t4_release)
			halo_h3t4_release(0);
	}
	return FALSE;
}

/* (rasterizer_xbox.c rasterizer_set_texture_bitmap_data, HALO3_HOOK_TEX4_STAGE: a bitmap set at a stage) its
substitute drawn there, made the first time it is: its texels made as the make makes them, at the stored size, encoded
BC1 (opaque) or BC3 (HALO_H3_TEX4_SUBSTITUTE_RGBA=1: 8-bit) with mips, under the budget */
void h3_tex4_stage(short stage, long tag_index, short width, short height, long pixels_offset, void const *texture)
{
	struct h3t4_substitute *u = NULL;
	long i;
	static long last = -1;
	int id;

	if (!halo_h3t4_stage_set || !h3t4_halo3())
		return;
	h3t4_render_tick();
	/* (L6: every way out not drawing a substitute leaves the stage's own texture) */
	halo_h3t4_stage_set(stage, NULL, -1, 0);
	/* (M3: a material drawn by its record samples its own textures, not the stages') */
	if (!texture || !h3t4.substitutes || !h3t4.substitute_count || tag_index == NONE || h3t4.in_record_draw)
		return;
	/* (the last one found first: a model's parts set the same maps again and again) */
	/* (a part made in play may give a tag index another part's bitmap had: the made sides must be the tag's too) */
#define H3T4_SUBSTITUTE_IS(v) ((v)->datum == (unsigned long)tag_index && (v)->record.made_width == (unsigned short)width && \
	(v)->record.made_height == (unsigned short)height && (v)->file_offset == (unsigned long)pixels_offset)
	if (last >= 0 && last < h3t4.substitute_count && H3T4_SUBSTITUTE_IS(&h3t4.substitutes[last]))
		u = &h3t4.substitutes[last];
	if (!u)
	{
		/* (the tag index's table entry, not a scan) */
		unsigned long slot = ((unsigned long)tag_index * 2654435761UL >> 19) & 8191;

		while (h3t4.table_datum[slot] && h3t4.table_datum[slot] != (unsigned long)tag_index)
			slot = (slot + 1) & 8191;
		i = h3t4.table_datum[slot] ? h3t4.table_index[slot] : -1;
		if (i >= 0 && i < h3t4.substitute_count && H3T4_SUBSTITUTE_IS(&h3t4.substitutes[i]))
		{
			u = &h3t4.substitutes[i];
			last = i;
		}
	}
	if (!u || u->failed)
		return;
	id = (int)(H3T4_MAXIMUM_TEXTURES - H3T4_SUBSTITUTE_IDS + (u - h3t4.substitutes));
	if (!u->resident)
	{
		struct bitmap copy;
		unsigned char *source, *made = NULL, *rgba;
		unsigned long got = 0, bytes = 0;
		long w, h, n, k;
		int format, first;
		boolean opaque = TRUE, ok;
		static int rgba_wanted = -1;

		if (rgba_wanted < 0)
			rgba_wanted = h3t4_switch("HALO_H3_TEX4_SUBSTITUTE_RGBA", FALSE);
		/* (M6: its bytes copied under the lock - the make thread lets them go under it) */
		pthread_mutex_lock(&h3t4.lock);
		source = u->raw ? malloc(u->raw_size + 16) : NULL;
		if (source)
			memcpy(source, u->raw, u->raw_size);
		copy = u->record;
		pthread_mutex_unlock(&h3t4.lock);
		if (!source)
		{
			if (++u->tries >= 4)
				u->failed = TRUE;
			return;
		}
		copy.convert = TRUE;
		copy.made_width = copy.width;
		copy.made_height = copy.height;
		h3t4_captured = NULL;
		h3t4_capturing = TRUE;
		(void)bitmap_made(&copy, u->scaled ? &u->scale_mean : NULL, FALSE, source, &got, &made);
		h3t4_capturing = FALSE;
		free(made);
		free(source);
		rgba = h3t4_captured;
		h3t4_captured = NULL;
		if (!rgba)
		{
			if (++u->tries >= 4)
				u->failed = TRUE;
			platform_log("h3 tex4: substitute %s could not be made", u->record.path);
			return;
		}
		/* (the sides the texels were made at: the made ones, whatever the record said) */
		w = (long)h3t4_captured_width;
		h = (long)h3t4_captured_height;
		n = w * h;
		for (k = 0; k < n && opaque; k++)
			opaque = rgba[4 * k + 3] == 255;
		format = rgba_wanted ? _h3t4_gl_rgba8 : opaque ? _h3t4_gl_bc1 : _h3t4_gl_bc3;
		first = h3t4_budget_first(w, h, (unsigned long)(rgba_wanted ? n * 4 : opaque ? n / 2 : n) * 4 / 3) + u->tries;
		/* (mips as the make's DXT mips were: of the made colours) */
		ok = h3t4_make(id, rgba, w, h, format, 0, 1, NULL, 0, first, u->record.detail_levels, &bytes);
		free(rgba);
		if (!ok)
		{
			if (++u->tries >= 4)
			{
				u->failed = TRUE;
				pthread_mutex_lock(&h3t4.lock);
				free(u->raw);
				u->raw = NULL;
				pthread_mutex_unlock(&h3t4.lock);
				platform_log("h3 tex4: substitute %s refused by GL: drawn as before", u->record.path);
			}
			return;
		}
		u->width = (unsigned short)w;
		u->height = (unsigned short)h;
		u->gl_bytes = bytes;
		h3t4.gl_bytes += bytes;
		u->resident = TRUE;
		pthread_mutex_lock(&h3t4.lock);
		free(u->raw);
		u->raw = NULL;
		pthread_mutex_unlock(&h3t4.lock);
		if (getenv("HALO_H3_TEX4_LOG"))
			platform_log("h3 tex4: substitute %s made %ldx%ld format %d from level %d, %lu KB; %llu MB in GL; address space %ld MB", u->record.path,
				w, h, format, first, bytes >> 10, h3t4.gl_bytes >> 20, h3t4_vm_mb());
	}
	halo_h3t4_stage_set(stage, texture, id, h3t4.generation);
}

/* (the environment draws' start: HALO3_HOOK_TEX4_DRAW_BEGIN) whether this draw's material has a record (M3) */
void h3_tex4_draw_begin(void const *shader_environment)
{
	h3t4.in_record_draw = h3t4.records && h3t4_level_record_of(shader_environment) != NULL;
}

/* (after the draw) the translated programs again */
void h3_tex4_pass_end(void)
{
	h3t4.in_record_draw = FALSE;
	if (!h3t4.pass_on)
		return;
	h3t4.pass_on = FALSE;
	halo_custom_fragment_program(NULL, NULL, 0);
	halo_custom_fragment_extra(-1, 0, 0);
}
