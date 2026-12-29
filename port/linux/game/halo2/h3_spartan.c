/*
H3_SPARTAN.C

Halo 3's multiplayer Spartan read from the player's own MCC files
(h3_spartan.h, which says what it does; the cache file itself: h3_cache.c).

The mode tag (fields from the file itself, named after Assembly's Halo3MCC
plugins, GPL-3.0, read as a reference, no code): regions at 0xC (0x10 each:
name, permutations at 4, 0x18 each: name, mesh index, mesh count), nodes at
0x30 (0x60 each: name, parent at 4, the default inverse matrix at 0x28),
materials at 0x48 (0x24 each: the render method's datum at 0xC), meshes at
0x68 (0x4C each: parts at 0 - 0x10 each: material, index start at 4, count
at 6 - vertex buffer at 0x18, index buffer at 0x28, rigid node at 0x2D),
compression at 0x74 (0x2C each: position then texture bounds at 4), its
geometry's resource at 0xE0.

A mesh's vertices (a rigid one's declaration 2, stride 36; a skinned one's
3, 44): position three unsigned shorts over the bounds and a pad, texture
coordinates two more, normal, tangent and binormal three signed shorts and a
pad each, then the skinned's four nodes and four weights in bytes. They are
the model's, at its default pose. Indices: triangle strips, 0xFFFF none.

Render methods (rmsh): their postprocess at 0x28 (0x8C each), its textures
at 0x10 by the template's (rmt2) names at 0x6C. Bitmaps: images at 0x60, the
top level in the resource's optional page, the smaller ones in its required
page. Change colour maps: red the primary colour, green the secondary.

Every count and offset is checked: the file is anyone's.
*/

/* ---------- headers */

#include "h3_spartan.h"
#include "h3_frame.h"

boolean h3_hud1_enabled(void);
#include "h3_cache.h"
#include "h3_x360.h"
#include "h3_level.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef malloc
#undef free
#undef realloc
#undef calloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

/* (the Vita tier - what a Halo 3 level's make allocates is the
builder's own heap's, user RAM outside newlib's 48 MB C heap, as Halo 2's
make's: h2_build_heap.h; the desktop's PC tier as before) */
#define H2_BUILD_HEAP_WRAP
#include "h2_build_heap.h"

#define H3_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
unsigned long long vita_host_time_us(void);
int platform_mcc_root(char *out, unsigned long out_size);

/* ---------- constants */

#define SPARTAN_MODE_TAG "objects\\characters\\masterchief\\mp_masterchief\\mp_masterchief"
#define ELITE_MODE_TAG "objects\\characters\\elite\\mp_elite\\mp_elite"

enum
{
	MODE_REGIONS = 0x0C,
	MODE_REGION_SIZE = 0x10,
	MODE_PERMUTATION_SIZE = 0x18,
	MODE_NODES = 0x30,
	MODE_NODE_SIZE = 0x60,
	MODE_MATERIALS = 0x48,
	MODE_MATERIAL_SIZE = 0x24,
	MODE_MESHES = 0x68,
	MODE_MESH_SIZE = 0x4C,
	MODE_PART_SIZE = 0x10,
	MODE_COMPRESSION = 0x74,
	MODE_COMPRESSION_SIZE = 0x2C,
	MODE_RESOURCE = 0xE0,

	MAXIMUM_H3_NODES = 64,
	MAXIMUM_MESHES = 64,
	MAXIMUM_REQUESTS = 3 * MAXIMUM_MESHES + 2 * H3_SPARTAN_MAXIMUM_BITMAPS, /* (+ a PRT stream a mesh) */
	MESH_REQUEST = 0x6D657368,     /* (a request's tag: a mesh's vertices, indices or PRT stream) */

	/* a multipurpose map's and a bump map's side, and the largest base map kept */
	MULTIPURPOSE_SIDE = 512,
	BUMP_SIDE = 1024,
	MAXIMUM_BASE_SIDE = 1024,

	/* the colour masks' growth: texels, a mask counted as none under this, a base
	map counted as bright above this */
	MASK_GROWTH = 2,
	MASK_EMPTY = 24,
	BRIGHT_BASE = 120,

	/* (an Elite's height against the menus' Spartan's window: tenths) */
#define OWN_SCALE 0.72f
#define IDLE_AIM_DOWN 0.4f
	OWN_SKINNED_NODES = 43,
	/* Halo 3's bitmap formats of its bump maps: two channels, BC5 and signed
	bytes (their sizes checked against the top levels' pages) */
	H3_FORMAT_A8 = 0,
	H3_FORMAT_Y8 = 1,
	H3_FORMAT_AY8 = 2,
	H3_FORMAT_A4R4G4B4 = 9,
	H3_FORMAT_X8R8G8B8 = 10,
	H3_FORMAT_A8R8G8B8 = 11,
	H3_FORMAT_V8U8 = 22,
	H3_FORMAT_DXN = 33,
	H3_FORMAT_CTX1 = 34,          /* (the 360's two-channel normal maps where MCC's are DXN: two x y end points, 2 bits a texel) */
	/* (one or two BC4 blocks, unsigned: the HUD's grenade, waypoint and
	tracker sheets are DXN_mono_alpha - the first block grey, the second
	alpha -; Assembly's bitm format list names them) */
	H3_FORMAT_ABGRFP16 = 25,      /* (four half floats a texel: the menus' gradients) */
	H3_FORMAT_DXT5A = 31,         /* (BC4: one channel - Halo 3's particle sheets: grey and alpha both, as ay8) */
	H3_FORMAT_DXT3A_ALPHA = 35,   /* (4 bits a texel, 8 bytes a block: the 360's one-channel maps where MCC's are A8R8G8B8) */
	H3_FORMAT_DXT3A_MONO = 36,
	H3_FORMAT_DXT5A_ALPHA = 37,
	H3_FORMAT_DXT5A_MONO = 38,
	H3_FORMAT_DXN_MONO_ALPHA = 39,
	/* (4096 a side, down to one texel) */
	MAXIMUM_IMAGE_LEVELS = 13,
};

/* a material's textures wanted */
enum
{
	_material_base = 0,
	_material_change_colour,
	_material_detail,
	_material_bump,
	_material_illum,
	MATERIAL_TEXTURES
};

/* ---------- structures */

struct buffer_wanted
{
	long vertex_count;
	short declaration;
	short stride;
	unsigned long vertex_offset, vertex_size;
	unsigned long index_offset, index_size;
	unsigned char *vertices;
	unsigned char *indices;
	/* (the mesh's PRT vertex stream - prt_kind 1 ambient (one byte a
	vertex), 4 linear (four signed bytes), 9 quadratic (three 10:10:10 words), 18 quadratic as MCC stores it
	(three groups of three signed 16-bit values and a zero pad); 0 none) */
	unsigned long prt_offset, prt_size;
	short prt_kind, prt_stride;
	short prt_order;            /* (prt_coefficient0's order, chosen from the data: prt_order_choose) */
	boolean prt_float;          /* (an ambient stream as MCC stores it: one little-endian float a vertex) */
	boolean prt_unsigned;       /* (a linear stream as MCC stores it: four unsigned bytes, coefficient 0 first) */
	/* the stored linear coefficient that lies along each model axis (0..2) and its sign: chosen from the data
	(prt_axes_choose); prt_axes_known FALSE: the linear part is not carried */
	signed char prt_axis[3], prt_sign[3];
	boolean prt_axes_known;
	unsigned char *prt;
};

/* a node's way to the skeleton: its rotation and offset, the skeleton's node */
struct node_map
{
	float rotation[9];
	float offset[3];
	short target;
};

/* a bitmap wanted as RGBA or as it is */
struct image_wanted
{
	long tag;
	short index;                 /* which of the bitmap's images */
	unsigned short width, height, format, levels;
	short level;                 /* the first level kept */
	unsigned char interleave_x, interleave_y; /* (the 360's second of a pair: its blocks' place in the tiles) */
	unsigned char *top;          /* the kept first level, if in the optional page */
	unsigned long top_size;
	unsigned char *chain;        /* the rest (or everything) from the required page */
	unsigned long chain_size;
	boolean blank;               /* (a dedicated server: model_read_blank) its pixels neither read nor held */
	unsigned char blank_parts;   /* (blank) 1: it has a top level (top_size), 2: a chain (chain_size) */
	long request_first;          /* its requests' first (the top level's, then the chain's) */
	/* (the level's pixel pack) what says which bytes of the map it is
	(image_identify), its page requests among the read's (from request_first), and - a read that
	takes made maps from the pack - those requests kept back, asked only when
	a maker needs the image after all (image_need) */
	unsigned char identity[H3_PIXEL_MEMO_KEY_SIZE];
	struct h3_cache *cache;
	short request_count;
	boolean deferred, failed;
	struct
	{
		long page;
		unsigned long offset, size;
		boolean top;
	} wanted[2];
};

/* ---------- private code */

H3_ALIGN static unsigned long read32(void const *p)
{
	unsigned char const *b = p;

	return (unsigned long)b[0] | ((unsigned long)b[1] << 8) | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}

H3_ALIGN static short read16(void const *p)
{
	unsigned char const *b = p;

	return (short)(b[0] | (b[1] << 8));
}

H3_ALIGN static float readf(void const *p)
{
	union { unsigned long u; float f; } v;

	v.u = read32(p);
	return v.f;
}

H3_ALIGN static void why_set(char *why, long why_size, char const *text, char const *detail)
{
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, text, detail ? detail : "");
}

/* a node's name as both skeletons can be matched by: no "bip01 ", spaces as
underscores, lower case */
H3_ALIGN static void node_key(char const *name, char *key, unsigned long size)
{
	unsigned long i = 0;

	if (!strncmp(name, "bip01 ", 6))
		name += 6;
	for (; name[i] && i + 1 < size; i++)
		key[i] = name[i] == ' ' ? '_' : (name[i] >= 'A' && name[i] <= 'Z' ? (char)(name[i] + 32) : name[i]);
	key[i] = 0;
}

/* the 3x3 inverse rotation R and position p (columns forward, left, up:
local = R v + p) */
H3_ALIGN static void matrix_columns(float const *inverse, float r[9], float p[3])
{
	int c, k;

	for (c = 0; c < 3; c++)
	{
		for (k = 0; k < 3; k++)
			r[3 * k + c] = inverse[1 + 3 * c + k];
		p[c] = inverse[10 + c];
	}
}

/* the way from a node of Halo 3's default pose to one of the skeleton's:
v' = Rc^T (Rh v + ph - pc) */
H3_ALIGN static void node_map_make_from(float const *rh, float const *ph, float const *target_inverse, short target, struct node_map *map)
{
	float rc[9], pc[3];
	int i, j, k;

	matrix_columns(target_inverse, rc, pc);
	for (i = 0; i < 3; i++)
	{
		for (j = 0; j < 3; j++)
		{
			float sum = 0.0f;

			for (k = 0; k < 3; k++)
				sum += rc[3 * k + i] * rh[3 * k + j];
			map->rotation[3 * i + j] = sum;
		}
		map->offset[i] = rc[0 + i] * (ph[0] - pc[0]) + rc[3 + i] * (ph[1] - pc[1]) + rc[6 + i] * (ph[2] - pc[2]);
	}
	map->target = target;
}

H3_ALIGN static void node_map_make(float const *h3_inverse, float const *target_inverse, short target, struct node_map *map)
{
	float rh[9], ph[3];

	matrix_columns(h3_inverse, rh, ph);
	node_map_make_from(rh, ph, target_inverse, target, map);
}

H3_ALIGN static void rotate(float const *r, float const *v, float *out)
{
	float x = r[0] * v[0] + r[1] * v[1] + r[2] * v[2];
	float y = r[3] * v[0] + r[4] * v[1] + r[5] * v[2];
	float z = r[6] * v[0] + r[7] * v[1] + r[8] * v[2];

	out[0] = x, out[1] = y, out[2] = z;
}

H3_ALIGN static void normalize(float *v)
{
	float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

	if (length > 1e-5f)
		v[0] /= length, v[1] /= length, v[2] /= length;
}

/* (HALO_H3_SPARTAN_PLAIN=0: Halo 3's uncompressed maps not read, as before) */
H3_ALIGN static boolean format_plain_read(void)
{
	static int read = -1;

	if (read < 0)
		read = !getenv("HALO_H3_SPARTAN_PLAIN") || atoi(getenv("HALO_H3_SPARTAN_PLAIN")) != 0;
	return read != 0;
}

H3_ALIGN static unsigned long mip_bytes(unsigned short format, unsigned long w, unsigned long h)
{
	w = w ? w : 1;
	h = h ? h : 1;
	if (format == 14 || format == H3_FORMAT_CTX1)
		return ((w + 3) / 4) * ((h + 3) / 4) * 8;
	if (format == 15 || format == 16 || format == H3_FORMAT_DXN || format == H3_FORMAT_DXN_MONO_ALPHA)
		return ((w + 3) / 4) * ((h + 3) / 4) * 16;
	if (format == H3_FORMAT_DXT5A_ALPHA || format == H3_FORMAT_DXT5A_MONO || format == H3_FORMAT_DXT5A ||
		format == H3_FORMAT_DXT3A_ALPHA || format == H3_FORMAT_DXT3A_MONO)
		return ((w + 3) / 4) * ((h + 3) / 4) * 8;
	if (format == H3_FORMAT_ABGRFP16)
		return w * h * 8;
	if (format == H3_FORMAT_V8U8)
		return w * h * 2;
	/* (Halo 3's uncompressed maps - an assault rifle's lights' illumination map:
	x8r8g8b8 and a8r8g8b8 four bytes a texel, a8, y8 and ay8 one) */
	if (format_plain_read() && (format == H3_FORMAT_X8R8G8B8 || format == H3_FORMAT_A8R8G8B8))
		return w * h * 4;
	if (format_plain_read() && (format == H3_FORMAT_A8 || format == H3_FORMAT_Y8 || format == H3_FORMAT_AY8))
		return w * h;
	/* (the emblems' maps: a4r4g4b4, two bytes a texel) */
	if (format_plain_read() && format == H3_FORMAT_A4R4G4B4)
		return w * h * 2;
	return 0;
}

H3_ALIGN static boolean format_plain(unsigned short format)
{
	return format_plain_read() && (format == H3_FORMAT_X8R8G8B8 || format == H3_FORMAT_A8R8G8B8 || format == H3_FORMAT_A8 || format == H3_FORMAT_Y8 ||
		format == H3_FORMAT_AY8 || format == H3_FORMAT_A4R4G4B4);
}

/* a DXT colour block */
H3_ALIGN static void dxt_block(unsigned char const *b, boolean one_bit, unsigned char out[16][4])
{
	unsigned long c0 = (unsigned long)b[0] | ((unsigned long)b[1] << 8), c1 = (unsigned long)b[2] | ((unsigned long)b[3] << 8);
	unsigned long bits = read32(b + 4);
	long p[4][3];
	int i, c;

	p[0][0] = ((c0 >> 11) & 31) * 255 / 31, p[0][1] = ((c0 >> 5) & 63) * 255 / 63, p[0][2] = (c0 & 31) * 255 / 31;
	p[1][0] = ((c1 >> 11) & 31) * 255 / 31, p[1][1] = ((c1 >> 5) & 63) * 255 / 63, p[1][2] = (c1 & 31) * 255 / 31;
	for (c = 0; c < 3; c++)
	{
		if (c0 > c1 || !one_bit)
		{
			p[2][c] = (2 * p[0][c] + p[1][c]) / 3;
			p[3][c] = (p[0][c] + 2 * p[1][c]) / 3;
		}
		else
		{
			p[2][c] = (p[0][c] + p[1][c]) / 2;
			p[3][c] = 0;
		}
	}
	for (i = 0; i < 16; i++)
	{
		long const *q = p[(bits >> (2 * i)) & 3];

		out[i][0] = (unsigned char)q[0];
		out[i][1] = (unsigned char)q[1];
		out[i][2] = (unsigned char)q[2];
		out[i][3] = 255;
	}
}

/* a DXT5 alpha block */
H3_ALIGN static void dxt_alpha(unsigned char const *b, unsigned char out[16][4])
{
	unsigned long long bits = 0;
	long a[8];
	int i;

	for (i = 0; i < 6; i++)
		bits |= (unsigned long long)b[2 + i] << (8 * i);
	a[0] = b[0], a[1] = b[1];
	if (a[0] > a[1])
	{
		for (i = 2; i < 8; i++)
			a[i] = ((8 - i) * a[0] + (i - 1) * a[1]) / 7;
	}
	else
	{
		for (i = 2; i < 6; i++)
			a[i] = ((6 - i) * a[0] + (i - 1) * a[1]) / 5;
		a[6] = 0, a[7] = 255;
	}
	for (i = 0; i < 16; i++)
		out[i][3] = (unsigned char)a[(bits >> (3 * i)) & 7];
}

/* a signed BC5 channel's block, made unsigned (0x80 zero) in out's alpha */
H3_ALIGN static void dxn_channel(unsigned char const *b, unsigned char out[16][4])
{
	unsigned long long bits = 0;
	long a[8];
	int i;

	for (i = 0; i < 6; i++)
		bits |= (unsigned long long)b[2 + i] << (8 * i);
	a[0] = (signed char)b[0], a[1] = (signed char)b[1];
	if (a[0] > a[1])
	{
		for (i = 2; i < 8; i++)
			a[i] = ((8 - i) * a[0] + (i - 1) * a[1]) / 7;
	}
	else
	{
		for (i = 2; i < 6; i++)
			a[i] = ((6 - i) * a[0] + (i - 1) * a[1]) / 5;
		a[6] = -127, a[7] = 127;
	}
	for (i = 0; i < 16; i++)
		out[i][3] = (unsigned char)(a[(bits >> (3 * i)) & 7] + 128 > 255 ? 255 : a[(bits >> (3 * i)) & 7] + 128);
}

/* a DXT level as RGBA (malloc's; NULL if the format is another) */
H3_ALIGN static unsigned char *dxt_rgba(unsigned char const *data, unsigned long size, unsigned long w, unsigned long h,
	unsigned short format)
{
	unsigned long bw = (w + 3) / 4, bh = (h + 3) / 4, x, y;
	boolean dxt3a = format == H3_FORMAT_DXT3A_ALPHA || format == H3_FORMAT_DXT3A_MONO;
	unsigned long block = format == 14 || format == H3_FORMAT_DXT5A_ALPHA || format == H3_FORMAT_DXT5A_MONO || format == H3_FORMAT_DXT5A || dxt3a ? 8 : 16;
	boolean single = format == H3_FORMAT_DXT5A_ALPHA || format == H3_FORMAT_DXT5A_MONO || format == H3_FORMAT_DXN_MONO_ALPHA ||
		format == H3_FORMAT_DXT5A || dxt3a;
	unsigned char *out;

	/* (CTX1, the 360's two-channel maps where MCC's are DXN - a distortion sheet's, distortion_shimmer -: x and y
from two end points and the thirds between, z made from them, as the level's reader (h3_level.c) decodes it.
Before, such a sheet could not be read on the 360's files and its distortion emitters were left out) */
	if (format == H3_FORMAT_CTX1)
	{
		if (mip_bytes(format, w, h) > size || !(out = h2_heap_scratch_malloc(w * h * 4)))
			return NULL;
		for (y = 0; y < bh; y++)
		{
			for (x = 0; x < bw; x++)
			{
				unsigned char const *b = data + 8 * (y * bw + x);
				unsigned long bits = (unsigned long)b[4] | ((unsigned long)b[5] << 8) | ((unsigned long)b[6] << 16) | ((unsigned long)b[7] << 24);
				unsigned long i;

				for (i = 0; i < 16; i++)
				{
					unsigned long px = x * 4 + (i & 3), py = y * 4 + (i >> 2), which = (bits >> (2 * i)) & 3;
					unsigned char *o;
					int c;
					float nx, ny, zz;

					if (px >= w || py >= h)
						continue;
					o = out + 4 * (py * w + px);
					/* (each end point y then x, as the level's reader) */
					for (c = 0; c < 2; c++)
						o[c] = which == 0 ? b[1 - c] : which == 1 ? b[3 - c] : which == 2 ? (unsigned char)((2 * b[1 - c] + b[3 - c] + 1) / 3) :
							(unsigned char)((b[1 - c] + 2 * b[3 - c] + 1) / 3);
					nx = o[0] / 127.5f - 1.0f, ny = o[1] / 127.5f - 1.0f, zz = 1.0f - nx * nx - ny * ny;
					o[2] = (unsigned char)(127.5f + 127.5f * (zz > 0.0f ? sqrtf(zz) : 0.0f));
					o[3] = 255;
				}
			}
		}
		return out;
	}
	if (format_plain(format))
	{
		unsigned long n = w * h, i;

		if (mip_bytes(format, w, h) > size || !(out = h2_heap_scratch_malloc(n * 4)))
			return NULL;
		for (i = 0; i < n; i++)
		{
			unsigned char *o = out + 4 * i;

			switch (format)
			{
			case H3_FORMAT_A8:
				o[0] = o[1] = o[2] = 255, o[3] = data[i];
				break;
			case H3_FORMAT_Y8:
				o[0] = o[1] = o[2] = data[i], o[3] = 255;
				break;
			case H3_FORMAT_AY8:
				o[0] = o[1] = o[2] = o[3] = data[i];
				break;
			case H3_FORMAT_A4R4G4B4:
			{
				unsigned long v = (unsigned long)data[2 * i] | ((unsigned long)data[2 * i + 1] << 8);

				o[0] = (unsigned char)(((v >> 8) & 15) * 17), o[1] = (unsigned char)(((v >> 4) & 15) * 17);
				o[2] = (unsigned char)((v & 15) * 17), o[3] = (unsigned char)(((v >> 12) & 15) * 17);
				break;
			}
			default:
				o[0] = data[4 * i + 2], o[1] = data[4 * i + 1], o[2] = data[4 * i];
				o[3] = format == H3_FORMAT_A8R8G8B8 ? data[4 * i + 3] : 255;
				break;
			}
		}
		return out;
	}
	/* (block formats alone: mip_bytes sizes V8U8 by the texel, this reads blocks) */
	if ((format != 14 && format != 15 && format != 16 && format != H3_FORMAT_DXN && !single) ||
		mip_bytes(format, w, h) == 0 || mip_bytes(format, w, h) > size || !(out = h2_heap_scratch_malloc(w * h * 4)))
	{
		return NULL;
	}
	for (y = 0; y < bh; y++)
	{
		for (x = 0; x < bw; x++)
		{
			unsigned char const *b = data + block * (y * bw + x);
			unsigned char texels[16][4];
			unsigned long i;

			if (single)
			{
				/* (BC4: grey and/or alpha) */
				unsigned char first[16][4], second[16][4];

				/* (DXT3A, the 360's: four bits a texel, as the level's reader decodes it - before, refused: the
				Spartan laser's and the flak cannon's luminous materials lost their illumination map, so their
				multipurpose map, on the 360's files) */
				if (dxt3a)
				{
					for (i = 0; i < 16; i++)
						first[i][3] = (unsigned char)(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
				}
				else
					dxt_alpha(b, first);
				if (format == H3_FORMAT_DXN_MONO_ALPHA)
					dxt_alpha(b + 8, second);
				for (i = 0; i < 16; i++)
				{
					/* (an alpha-only texture samples black, as A8 does) */
					unsigned char grey = format == H3_FORMAT_DXT5A_ALPHA || format == H3_FORMAT_DXT3A_ALPHA ? 0 : first[i][3];

					texels[i][0] = texels[i][1] = texels[i][2] = grey;
					texels[i][3] = format == H3_FORMAT_DXT5A_ALPHA || format == H3_FORMAT_DXT5A || format == H3_FORMAT_DXT3A_ALPHA ? first[i][3] :
						format == H3_FORMAT_DXN_MONO_ALPHA ? second[i][3] : 255;
				}
			}
			else
				dxt_block(block == 8 ? b : b + 8, block == 8, texels);
			if (format == 16)
				dxt_alpha(b, texels);
			for (i = 0; i < 16; i++)
			{
				unsigned long px = x * 4 + (i & 3), py = y * 4 + (i >> 2);

				if (px < w && py < h)
					memcpy(out + 4 * (py * w + px), texels[i], 4);
			}
		}
	}
	return out;
}

H3_ALIGN static unsigned long morton(unsigned long x, unsigned long y)
{
	unsigned long out = 0, bit;

	for (bit = 0; bit < 12; bit++)
		out |= ((x >> bit) & 1) << (2 * bit) | ((y >> bit) & 1) << (2 * bit + 1);
	return out;
}

/* a render method's texture of name: its bitmap tag, NONE */
H3_ALIGN static long method_texture(struct h3_cache *cache, long method_tag, char const *name)
{
	struct h3_cache_tag method, template_info;
	long count, name_count, texture_count, i;
	unsigned long postprocess, names, textures;
	long template_tag;

	if (!h3_cache_tag_get(cache, method_tag, &method) ||
		!h3_cache_block(cache, method.address + 0x28, 0x8C, &count, &postprocess) || count < 1)
	{
		return NONE;
	}
	template_tag = h3_cache_reference(cache, postprocess);
	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x10, h3_level_odst() ? 0x18 : 0x1C, &texture_count, &textures))
	{
		return NONE;
	}
	for (i = 0; i < name_count && i < texture_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			/* (ODST's postprocess texture is 0x18 bytes, MCC Halo 3's 0x1C: h3_level.c) */
			unsigned long texture_size = h3_level_odst() ? 0x18 : 0x1C;
			unsigned char const *texture = h3_cache_at(cache, textures + texture_size * i, texture_size);

			return texture ? h3_cache_tag_from_datum(cache, read32(texture + 0xC)) : NONE;
		}
	}
	return NONE;
}

/* a render method's value of name (four numbers; a colour's three, its alpha
fourth): FALSE if its template has none */
H3_ALIGN static boolean method_argument(struct h3_cache *cache, long method_tag, char const *name, float *out)
{
	struct h3_cache_tag method, template_info;
	long count, name_count, value_count, i;
	unsigned long postprocess, names, values;

	if (!h3_cache_tag_get(cache, method_tag, &method) ||
		!h3_cache_block(cache, method.address + 0x28, 0x8C, &count, &postprocess) || count < 1 ||
		!h3_cache_tag_get(cache, h3_cache_reference(cache, postprocess), &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x48, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x1C, 0x10, &value_count, &values))
	{
		return FALSE;
	}
	for (i = 0; i < name_count && i < value_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			unsigned char const *value = h3_cache_at(cache, values + 0x10 * (unsigned long)i, 0x10);
			int c;

			if (!value)
				return FALSE;
			for (c = 0; c < 4; c++)
				out[c] = readf(value + 4 * c);
			return TRUE;
		}
	}
	return FALSE;
}

H3_ALIGN boolean h3_material_argument(struct h3_cache *cache, long method_tag, char const *name, float *out)
{
	return method_argument(cache, method_tag, name, out);
}

/* a render method's template's option of a category (the digits of its name,
_3_2_0_1_1_2_7_0_0_1_0_0_0: albedo, bump, alpha test, specular mask, material
model, environment map, self-illumination, blend mode...): -1 if none */
H3_ALIGN static int method_option(struct h3_cache *cache, long method_tag, int category)
{
	struct h3_cache_tag method;
	long count;
	unsigned long postprocess;
	char const *path, *at;
	int i;

	if (!h3_cache_tag_get(cache, method_tag, &method) ||
		!h3_cache_block(cache, method.address + 0x28, 0x8C, &count, &postprocess) || count < 1)
	{
		return -1;
	}
	path = h3_cache_tag_name(cache, h3_cache_reference(cache, postprocess));
	at = strrchr(path, '\\');
	at = at ? at + 1 : path;
	for (i = 0; i <= category; i++)
	{
		if (*at != '_' || at[1] < '0' || at[1] > '9')
			return -1;
		if (i == category)
			return atoi(at + 1);
		at = strchr(at + 1, '_');
		if (!at)
			return -1;
	}
	return -1;
}

H3_ALIGN static unsigned long colour_packed(float const *c, float scale)
{
	unsigned long out = 0;
	int k;

	for (k = 0; k < 3; k++)
	{
		float v = c[k] * scale;

		out = (out << 8) | (unsigned long)(v <= 0.0f ? 0 : v >= 1.0f ? 255 : (long)(v * 255.0f + 0.5f));
	}
	return out;
}

/* a look's value of a name: FALSE if it names none */
H3_ALIGN static boolean look_value(char const *look, char const *key, char *out, unsigned long size)
{
	char const *at = look;
	unsigned long length = (unsigned long)strlen(key);
	boolean found = FALSE;

	while (at && *at)
	{
		char const *comma = strchr(at, ',');
		unsigned long item = comma ? (unsigned long)(comma - at) : (unsigned long)strlen(at);

		if (item > length + 1 && at[length] == '=' && !strncmp(at, key, length) && item - length - 1 < size)
		{
			memcpy(out, at + length + 1, item - length - 1);
			out[item - length - 1] = 0;
			found = TRUE;
		}
		at = comma ? comma + 1 : NULL;
	}
	return found;
}

/* a permutation is one to wear: it has a mesh, and it is not the old body's
(whose name says "legacy"; its mesh holds the arms and legs too) */
H3_ALIGN static boolean permutation_real(char const *name, short first_mesh)
{
	return first_mesh >= 0 && strcmp(name, "empty") && strncmp(name, "legacy", 6);
}

H3_ALIGN static short look_model(char const *look)
{
	char model[16];

	return look_value(look, "model", model, sizeof(model)) && !strcmp(model, "elite") ? H3_MODEL_ELITE : H3_MODEL_SPARTAN;
}

H3_ALIGN static struct h3_cache *spartan_cache(char *why, long why_size, char *directory, unsigned long directory_size, char const *mode_tag)
{
	static char const *const maps[] = H3_SPARTAN_MAPS;
	unsigned long i;

	if (!h3_spartan_maps_directory(directory, directory_size))
	{
		why_set(why, why_size, "no Halo 3 maps in the content folder%s", NULL);
		return NULL;
	}
	for (i = 0; i < sizeof(maps) / sizeof(maps[0]); i++)
	{
		struct h3_cache *cache = h3_cache_open(directory, maps[i], why, why_size);

		if (cache && h3_cache_find_tag(cache, 'mode', mode_tag) != NONE)
			return cache;
		if (cache)
			h3_cache_close(cache);
	}
	why_set(why, why_size, "no multiplayer map of Halo 3 holds the Spartan%s", NULL);
	return NULL;
}

/* the geometry resource's mesh buffers wanted (the mesh's first vertex buffer
and its index buffer) */
H3_ALIGN static boolean buffer_find(struct h3_resource const *r, short vertex_buffer, short index_buffer, struct buffer_wanted *b)
{
	unsigned long kind, at, definition, data;

	memset(b, 0, sizeof(*b));
	if (vertex_buffer < 0 || (unsigned long)vertex_buffer >= h3_resource_read32(r, r->root + 0x18) ||
		index_buffer < 0 || (unsigned long)index_buffer >= h3_resource_read32(r, r->root + 0x24))
	{
		return FALSE;
	}
	if (!h3_resource_pointer(r, r->root + 0x1C, &kind, &at) || kind != 2 ||
		!h3_resource_pointer(r, at + 12 * (unsigned long)vertex_buffer, &kind, &definition) || kind != 2 ||
		!h3_resource_pointer(r, definition + 0x14, &kind, &data) || kind != 4)
	{
		return FALSE;
	}
	b->vertex_count = (long)h3_resource_read32(r, definition);
	b->declaration = (short)(h3_resource_read32(r, definition + 4) & 0xFFFF);
	b->stride = (short)(h3_resource_read32(r, definition + 4) >> 16);
	b->vertex_size = h3_resource_read32(r, definition + 8);
	b->vertex_offset = data;
	if (!h3_resource_pointer(r, r->root + 0x28, &kind, &at) || kind != 2 ||
		!h3_resource_pointer(r, at + 12 * (unsigned long)index_buffer, &kind, &definition) || kind != 2 ||
		!h3_resource_pointer(r, definition + 0x10, &kind, &data) || kind != 4)
	{
		return FALSE;
	}
	b->index_size = h3_resource_read32(r, definition + 4);
	b->index_offset = data;
	/* (24 and 32: an Xbox 360 map's rigid and skinned vertices, made MCC's
	36 and 44 once read - h3x_model_vertices) */
	return b->vertex_count > 0 && b->vertex_count <= 0xFFFF && (b->stride == 36 || b->stride == 44 || b->stride == 24 || b->stride == 32) &&
		(unsigned long)b->vertex_count * (unsigned long)b->stride <= b->vertex_size &&
		b->vertex_offset <= r->size[0] && b->vertex_size <= r->size[0] - b->vertex_offset &&
		b->index_offset <= r->size[0] && b->index_size <= r->size[0] - b->index_offset;
}

/* a mesh's PRT vertex stream: the mesh's other vertex buffers (its
slots 1..7 at 0x18) searched for one of the vertex count whose width is a PRT stream's - 1 byte a vertex ambient (stored
four vertices to a 32-bit word: the buffer's size the count rounded up to 4), 4 signed bytes linear, 12 bytes
quadratic ("the presence and width of a mesh's PRT stream tells it"). The declaration numbers are logged
(HALO_H3_PRT_LOG=1), not relied on. HALO_H3_VERTEX_PRT=0: not read */
H3_ALIGN static boolean prt_setting(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *e = getenv("HALO_H3_VERTEX_PRT");

		on = !(e && e[0] == '0');
	}
	return on != 0;
}

H3_ALIGN static void prt_find(struct h3_resource const *r, unsigned char const *mesh, struct buffer_wanted *b, boolean x360)
{
	unsigned long kind, at, count = h3_resource_read32(r, r->root + 0x18);
	boolean log = getenv("HALO_H3_PRT_LOG") != NULL;
	int slot;

	b->prt_kind = 0;
	b->prt_float = FALSE;
	b->prt_unsigned = FALSE;
	if (!prt_setting() || !h3_resource_pointer(r, r->root + 0x1C, &kind, &at) || kind != 2)
		return;
	for (slot = 1; slot < 8; slot++)
	{
		short vb = read16(mesh + 0x18 + 2 * slot);
		unsigned long definition, data, vertices, word, size;
		short declaration, stride, found = 0;

		if (vb < 0 || (unsigned long)vb >= count || !h3_resource_pointer(r, at + 12 * (unsigned long)vb, &kind, &definition) || kind != 2 ||
			!h3_resource_pointer(r, definition + 0x14, &kind, &data) || kind != 4)
		{
			continue;
		}
		vertices = h3_resource_read32(r, definition);
		word = h3_resource_read32(r, definition + 4);
		declaration = (short)(word & 0xFFFF);
		stride = (short)(word >> 16);
		size = h3_resource_read32(r, definition + 8);
		if (log)
			platform_log("h3 prt: mesh slot %d: buffer %d declaration %d stride %d count %lu size %lu (mesh vertices %ld, type bytes %02x %02x %02x)",
				slot, (int)vb, (int)declaration, (int)stride, vertices, size, b->vertex_count, mesh[0x2C], mesh[0x2E], mesh[0x2F]);
		if (data > r->size[0] || size > r->size[0] - data || b->prt_kind)
			continue;
		/* (MCC's ambient stream, declaration 9 as the 360's: a float a vertex where the 360 packs a byte a vertex
		four to a word (its size the vertex count, never four times it) - read from MCC's Mongoose, whose occlusion comes out as the 360's does. Before: taken for
		a linear stream, the Mongoose's occlusion read from the float's top byte - about 1.7, fully open
		everywhere) */
		if (declaration == 9 && stride == 4 && vertices == (unsigned long)b->vertex_count && size >= 4 * vertices)
		{
			found = 1;
			b->prt_float = TRUE;
		}
		else if (stride == 1 && (vertices == (unsigned long)b->vertex_count || vertices == (((unsigned long)b->vertex_count + 3) & ~3UL)) && size >= (unsigned long)b->vertex_count)
			found = 1;
		else if (stride == 4 && vertices == (unsigned long)b->vertex_count && size >= 4 * vertices)
		{
			found = 4;
			/* (MCC's linear stream, declaration 10 as the 360's: four unsigned bytes, each (byte - 127) / 127 - MCC's byte is
			the 360's signed byte plus 127, every vertex of the first-person assault rifle measured; read as (byte - 127.5) /
			127.5, an open vertex's 163 came out 0.278, under the 0.2815 an open vertex has, so no MCC vertex was open -,
			coefficient 0 the first - an open vertex's 163, its linear three within 86..168 and following the
			normal's y, z, x as the 360's do. Read as the 360's signed bytes, coefficient 0 came out negative on
			about half of a mesh: those vertices drawn fully closed. HALO_H3_PRT_UNSIGNED=0: as before) */
			b->prt_unsigned = !x360 && declaration == 10 && !(getenv("HALO_H3_PRT_UNSIGNED") && !atoi(getenv("HALO_H3_PRT_UNSIGNED")));
		}
		else if (stride == 12 && vertices == (unsigned long)b->vertex_count && size >= 12 * vertices)
			found = 9;
		/* (MCC's quadratic stream, the same declaration as the 360's 12-byte one: 24 bytes a vertex, the nine
		coefficients as three groups of three little-endian signed shorts over 32767, each group padded to 8
		bytes - read from MCC's mp_masterchief, whose coefficients come out as the 360's do. Before:
		not found, and the Spartan was drawn as if nothing shaded it - its area light unoccluded) */
		else if (stride == 24 && vertices == (unsigned long)b->vertex_count && size >= 24 * vertices)
			found = 18;
		/* (an ambient stream declared a word wide: a quarter as many "vertices" as the mesh's) */
		else if (stride == 4 && vertices == ((unsigned long)b->vertex_count + 3) / 4 && size >= (unsigned long)b->vertex_count)
			found = 1;
		if (found)
		{
			b->prt_kind = found;
			b->prt_stride = stride;
			b->prt_offset = data;
			b->prt_size = size;
		}
	}
}

/* (an MCC quadratic stream's coefficient k of vertex v: group k / 3, place k % 3) */
H3_ALIGN static float prt_short(struct buffer_wanted const *b, long v, int k)
{
	unsigned long at = 24UL * (unsigned long)v + 8UL * (unsigned long)(k / 3) + 2UL * (unsigned long)(k % 3);

	if (at + 2 > b->prt_size)
		return 0.282095f;
	return (float)(short)(b->prt[at] | (b->prt[at + 1] << 8)) / 32767.0f;
}

/* a vertex's occlusion from its mesh's PRT stream (AO = coefficient 0 x 3.54491 = 2 sqrt(pi); the
ambient byte p / 255 x 3.54491, 72 fully open), 1 with no stream. order: the byte within the 32-bit word (an Xbox 360 map
stores the words big-endian) */
H3_ALIGN static float prt_coefficient0(struct buffer_wanted const *b, long v, int order)
{
	if (!b->prt || !b->prt_kind || v < 0 || v >= b->vertex_count)
		return 0.282095f;
	if (b->prt_kind == 1 && b->prt_float)
	{
		unsigned long at = 4UL * (unsigned long)v;
		unsigned int bits;
		float f;

		if (at + 4 > b->prt_size)
			return 0.282095f;
		bits = (unsigned int)b->prt[at] | ((unsigned int)b->prt[at + 1] << 8) | ((unsigned int)b->prt[at + 2] << 16) |
			((unsigned int)b->prt[at + 3] << 24);
		memcpy(&f, &bits, sizeof(f));
		return f >= -4.0f && f <= 4.0f ? f : 0.282095f;
	}
	if (b->prt_kind == 1)
	{
		unsigned long at = (unsigned long)v;

		if (order & 1)
			at ^= 3UL;
		return at < b->prt_size ? (float)b->prt[at] / 255.0f : 0.282095f;
	}
	if (b->prt_kind == 4 && !b->prt_unsigned)
	{
		unsigned long at = 4UL * (unsigned long)v + ((order & 2) ? 3UL : 0UL);

		return at < b->prt_size ? (float)(signed char)b->prt[at] / 127.0f : 0.282095f;
	}
	if (b->prt_kind == 18)
		return prt_short(b, v, 0);
	if (b->prt_kind == 4 && b->prt_unsigned)
	{
		unsigned long at = 4UL * (unsigned long)v;

		return at < b->prt_size ? ((float)b->prt[at] - 127.0f) / 127.0f : 0.282095f;
	}
	{
		unsigned long at = 12UL * (unsigned long)v;
		unsigned long w;
		long c;

		if (at + 4 > b->prt_size)
			return 0.282095f;
		w = (order & 4) ? ((unsigned long)b->prt[at] << 24) | ((unsigned long)b->prt[at + 1] << 16) | ((unsigned long)b->prt[at + 2] << 8) | b->prt[at + 3] :
			((unsigned long)b->prt[at + 3] << 24) | ((unsigned long)b->prt[at + 2] << 16) | ((unsigned long)b->prt[at + 1] << 8) | b->prt[at];
		c = (long)((order & 8) ? (w >> 22) & 0x3FF : w & 0x3FF);
		if (c & 0x200)
			c -= 0x400;
		return (float)c / 511.0f;
	}
}

/* a candidate order's score over the mesh: its share of negative coefficients (coefficient 0 is an occlusion: never
negative; another coefficient's field is, half the time) and how much it differs along the strip's edges (occlusion is
smooth over a surface; the bytes of a word read backwards are not) - the lowest is the stream's order. The layouts are
INFERRED from the data this way: only the widths are known beforehand, not the byte order */
H3_ALIGN static double prt_order_score(struct buffer_wanted const *b, int order)
{
	unsigned short const *strip = (unsigned short const *)b->indices;
	long count = (long)(b->index_size / 2), k, pairs = 0, v, negative = 0;
	double sum = 0.0, rough = 0.0;

	for (v = 0; v < b->vertex_count; v++)
	{
		float c = prt_coefficient0(b, v, order);

		sum += fabs(c);
		negative += c < 0.0f;
	}
	for (k = 0; strip && k + 1 < count; k++)
	{
		if (strip[k] < b->vertex_count && strip[k + 1] < b->vertex_count && strip[k] != strip[k + 1])
		{
			rough += fabs(prt_coefficient0(b, strip[k], order) - prt_coefficient0(b, strip[k + 1], order));
			pairs++;
		}
	}
	return 10.0 * (double)negative / (double)(b->vertex_count > 0 ? b->vertex_count : 1) +
		(pairs && sum > 0.0 ? (rough / (double)pairs) / (sum / (double)b->vertex_count) : 0.0);
}

H3_ALIGN static void prt_order_choose(struct buffer_wanted *b, boolean x360)
{
	static int forced = -2;
	int order, step = b->prt_kind == 1 ? 1 : b->prt_kind == 4 ? 2 : 4, last = b->prt_kind == 1 ? 1 : b->prt_kind == 4 ? 2 : 12;
	double best = 0.0;

	if (forced == -2)
		forced = getenv("HALO_H3_PRT_ORDER") ? atoi(getenv("HALO_H3_PRT_ORDER")) : -1;
	b->prt_order = 0;
	if (!b->prt || !b->prt_kind || b->prt_kind == 18 || b->prt_float || b->prt_unsigned)
		return;
	if (forced >= 0)
	{
		b->prt_order = (short)forced;
		return;
	}
	/* (an Xbox 360 map's, measured on Sandtrap's 244 sandbox meshes: the ambient bytes in vertex order
	(132 of 144 meshes smoother that way, 10 small ones the other), a linear vertex's coefficient 0 its word's last byte
	(32 of 32), a quadratic vertex's the first big-endian word's low ten bits (68 of 68). Any other map's: from its data) */
	if (x360)
	{
		b->prt_order = b->prt_kind == 1 ? 0 : b->prt_kind == 4 ? 2 : 4;
		return;
	}
	for (order = 0; order <= last; order += step)
	{
		double score = prt_order_score(b, order);

		if (order == 0 || score < best)
		{
			best = score;
			b->prt_order = (short)order;
		}
	}
}

/* a vertex's three linear coefficients as stored (a linear stream: the word's other three bytes, going away from
coefficient 0; a quadratic stream: the two ten-bit fields above coefficient 0 and the next word's low ten bits) */
H3_ALIGN static void prt_linear_stored(struct buffer_wanted const *b, long v, float out[3])
{
	out[0] = out[1] = out[2] = 0.0f;
	if (!b->prt || v < 0 || v >= b->vertex_count)
		return;
	if (b->prt_kind == 4 && !b->prt_unsigned)
	{
		unsigned long at = 4UL * (unsigned long)v;
		int k;

		if (at + 4 > b->prt_size)
			return;
		for (k = 0; k < 3; k++)
			out[k] = (float)(signed char)b->prt[at + ((b->prt_order & 2) ? 2 - k : 1 + k)] / 127.0f;
	}
	else if (b->prt_kind == 4 && b->prt_unsigned)
	{
		unsigned long at = 4UL * (unsigned long)v;
		int k;

		if (at + 4 > b->prt_size)
			return;
		for (k = 0; k < 3; k++)
			out[k] = ((float)b->prt[at + 1 + (unsigned long)k] - 127.0f) / 127.0f;
	}
	else if (b->prt_kind == 18)
	{
		int k;

		for (k = 0; k < 3; k++)
			out[k] = prt_short(b, v, 1 + k);
	}
	else if (b->prt_kind == 9)
	{
		unsigned long at = 12UL * (unsigned long)v, w[2];
		long c[3];
		int k;

		if (at + 8 > b->prt_size)
			return;
		for (k = 0; k < 2; k++)
		{
			unsigned char const *q = b->prt + at + 4 * k;

			w[k] = (b->prt_order & 4) ? ((unsigned long)q[0] << 24) | ((unsigned long)q[1] << 16) | ((unsigned long)q[2] << 8) | q[3] :
				((unsigned long)q[3] << 24) | ((unsigned long)q[2] << 16) | ((unsigned long)q[1] << 8) | q[0];
		}
		if (b->prt_order & 8)
		{
			c[0] = (long)((w[0] >> 12) & 0x3FF);
			c[1] = (long)((w[0] >> 2) & 0x3FF);
			c[2] = (long)((w[1] >> 22) & 0x3FF);
		}
		else
		{
			c[0] = (long)((w[0] >> 10) & 0x3FF);
			c[1] = (long)((w[0] >> 20) & 0x3FF);
			c[2] = (long)(w[1] & 0x3FF);
		}
		for (k = 0; k < 3; k++)
			out[k] = (float)(c[k] & 0x200 ? c[k] - 0x400 : c[k]) / 511.0f;
	}
}

/* which stored linear coefficient lies along which model axis, and its sign. An open vertex's linear transfer is its
normal x 0.3257, and occlusion bends it only part of the way, so over a mesh each coefficient follows one component of
the vertex normals: the signed pairing with the largest sum of products is taken. Measured on Sandtrap's sandbox
models: model x = minus the third stored, y = minus the first, z = the second (the linear band in the order y, z, x
with the usual alternating signs); the vector lies within 20 degrees of the normal on average and an open vertex's is
0.32 long. Not known (the linear part then not carried) where the pairing does not explain the data: the mean of the
vector along the normal under 0.1 */
H3_ALIGN static void prt_axes_choose(struct buffer_wanted *b)
{
	static int const orders[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
	double products[3][3] = { { 0.0 } }, best = -1.0, along = 0.0;
	long v;
	int i, j, p, chosen = 0;

	b->prt_axes_known = FALSE;
	if (!b->prt || (b->prt_kind != 4 && b->prt_kind != 9 && b->prt_kind != 18) || !b->vertices || b->stride < 18 || b->vertex_count < 8)
		return;
	for (v = 0; v < b->vertex_count; v++)
	{
		unsigned char const *in = b->vertices + (unsigned long)b->stride * (unsigned long)v;
		float c[3];

		prt_linear_stored(b, v, c);
		for (i = 0; i < 3; i++)
			for (j = 0; j < 3; j++)
				products[i][j] += (double)c[i] * (double)read16(in + 12 + 2 * j) / 32767.0;
	}
	for (p = 0; p < 6; p++)
	{
		double sum = fabs(products[orders[p][0]][0]) + fabs(products[orders[p][1]][1]) + fabs(products[orders[p][2]][2]);

		if (sum > best)
			best = sum, chosen = p;
	}
	for (j = 0; j < 3; j++)
	{
		b->prt_axis[j] = (signed char)orders[chosen][j];
		b->prt_sign[j] = products[orders[chosen][j]][j] < 0.0 ? -1 : 1;
		along += fabs(products[orders[chosen][j]][j]);
	}
	b->prt_axes_known = along / (double)b->vertex_count > 0.1;
}

/* a vertex's linear transfer along its own normal (both in the model's space): 0.3257 on an open vertex */
H3_ALIGN static float prt_linear_along_normal(struct buffer_wanted const *b, long v)
{
	unsigned char const *in = b->vertices + (unsigned long)b->stride * (unsigned long)v;
	float c[3], sum = 0.0f;
	int j;

	prt_linear_stored(b, v, c);
	for (j = 0; j < 3; j++)
		sum += (float)b->prt_sign[j] * c[b->prt_axis[j]] * (float)read16(in + 12 + 2 * j) / 32767.0f;
	return sum;
}

/* a vertex's transfer, kept in the lengths of its tangent and binormal (the object program reads the lengths back -
h3_obj8.inc, xVertexExtra; every other reader of a model vertex's tangent or binormal normalises it or does not read
it):
- the tangent's length: the occlusion AO = coefficient 0 x 3.54491, as 0.10 + 0.25 x AO on a PRT-ambient mesh and
  0.55 + 0.25 x AO on a linear or quadratic one (AO to 1.6); a whole tangent: no stream;
- the binormal's length, on a linear or quadratic mesh whose axes are known: 0.10 + 0.5 x (0.55 + the linear transfer
  along the vertex normal, -0.55 .. 0.9), so under 0.83; a whole binormal: not carried.
The linear transfer's part across the normal and a quadratic stream's five second-band coefficients are not carried.
HALO_H3_PRT_KINDS: which streams are taken (1 ambient + 2 linear + 4 quadratic; all by default) */
H3_ALIGN static void prt_vertex(struct buffer_wanted const *b, long v, float t[3], float bn[3])
{
	static int kinds = -1;
	float ao, length, scale;

	if (kinds < 0)
		kinds = getenv("HALO_H3_PRT_KINDS") ? atoi(getenv("HALO_H3_PRT_KINDS")) : 7;
	if (!b->prt || !b->prt_kind || !(kinds & (b->prt_kind == 1 ? 1 : b->prt_kind == 4 ? 2 : 4)))
		return;
	ao = prt_coefficient0(b, v, b->prt_order) * 3.54491f;
	if (!(ao > 0.0f))
		ao = 0.0f;
	if (ao > 1.6f)
		ao = 1.6f;
	length = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
	if (length < 1e-6f)
	{
		t[0] = 1.0f;
		t[1] = t[2] = 0.0f;
		length = 1.0f;
	}
	scale = ((b->prt_kind == 1 ? 0.10f : 0.55f) + 0.25f * ao) / length;
	t[0] *= scale;
	t[1] *= scale;
	t[2] *= scale;
	if (b->prt_kind != 1 && b->prt_axes_known)
	{
		float along = prt_linear_along_normal(b, v);

		along = along < -0.55f ? -0.55f : along > 0.9f ? 0.9f : along;
		length = sqrtf(bn[0] * bn[0] + bn[1] * bn[1] + bn[2] * bn[2]);
		if (length < 1e-6f)
		{
			bn[0] = 1.0f;
			bn[1] = bn[2] = 0.0f;
			length = 1.0f;
		}
		scale = (0.10f + 0.5f * (along + 0.55f)) / length;
		bn[0] *= scale;
		bn[1] *= scale;
		bn[2] *= scale;
	}
}

H3_ALIGN static void prt_log(struct buffer_wanted const *b, long mesh_index, char const *name)
{
	int order;

	if (!b->prt || !b->prt_kind)
	{
		platform_log("h3 prt: %s mesh %ld: no stream (%ld vertices)", name, mesh_index, b->vertex_count);
		return;
	}
	for (order = 0; order < 16; order += b->prt_kind == 1 ? 1 : b->prt_kind == 4 ? 2 : 4)
	{
		unsigned short const *strip = (unsigned short const *)b->indices;
		long count = (long)(b->index_size / 2), k, pairs = 0, v, open = 0, negative = 0;
		double sum = 0.0, rough = 0.0;

		if ((b->prt_kind == 1 && order > 1) || (b->prt_kind == 4 && order > 2) || (b->prt_kind == 18 && order > 0))
			break;
		for (v = 0; v < b->vertex_count; v++)
		{
			float c = prt_coefficient0(b, v, order);

			sum += c;
			open += c >= 0.2815f;
			negative += c < 0.0f;
		}
		for (k = 0; k + 1 < count; k++)
		{
			if (strip[k] < b->vertex_count && strip[k + 1] < b->vertex_count && strip[k] != strip[k + 1])
			{
				rough += fabs(prt_coefficient0(b, strip[k], order) - prt_coefficient0(b, strip[k + 1], order));
				pairs++;
			}
		}
		platform_log("h3 prt: %s mesh %ld kind %d stride %d size %lu vertices %ld order %d%s: mean c0 %.4f (AO %.3f), open %.1f%%, negative %.1f%%, edge difference %.4f",
			name, mesh_index, (int)b->prt_kind, (int)b->prt_stride, b->prt_size, b->vertex_count, order, order == b->prt_order ? " (chosen)" : "", sum / (double)b->vertex_count,
			sum / (double)b->vertex_count * 3.54491, 100.0 * (double)open / (double)b->vertex_count, 100.0 * (double)negative / (double)b->vertex_count,
			pairs ? rough / (double)pairs : 0.0);
	}
	if (b->prt_kind != 1 && b->vertices && b->vertex_count > 0)
	{
		double along = 0.0, length = 0.0, largest = 0.0, largest_length = 0.0, fit[2] = { 0.0, 0.0 };
		long v;

		/* (along the normal against coefficient 0: the least-squares slope through zero - an open vertex has
		0.3257 / 0.2821 = 1.155) */
		for (v = 0; v < b->vertex_count; v++)
		{
			float c[3], a = prt_linear_along_normal(b, v), c0 = prt_coefficient0(b, v, b->prt_order);
			double l;

			prt_linear_stored(b, v, c);
			l = sqrt((double)c[0] * c[0] + (double)c[1] * c[1] + (double)c[2] * c[2]);
			along += a;
			length += l;
			largest = a > largest ? a : largest;
			largest_length = l > largest_length ? l : largest_length;
			fit[0] += (double)a * c0;
			fit[1] += (double)c0 * c0;
		}
		platform_log("h3 prt: %s mesh %ld linear part: %s, model x y z = stored %c%d %c%d %c%d; along the normal: mean %.4f largest %.4f; length: mean %.4f largest %.4f; along / c0 %.3f",
			name, mesh_index, b->prt_axes_known ? "known" : "not known", b->prt_sign[0] < 0 ? '-' : '+', (int)b->prt_axis[0],
			b->prt_sign[1] < 0 ? '-' : '+', (int)b->prt_axis[1], b->prt_sign[2] < 0 ? '-' : '+', (int)b->prt_axis[2],
			along / (double)b->vertex_count, largest, length / (double)b->vertex_count, largest_length, fit[1] > 0.0 ? fit[0] / fit[1] : 0.0);
	}
}

/* a bitmap's requests: what it takes */
/* (h3up) the largest side a made map keeps: the level's textures' rule
(h3_level.c, HALO_H3_MAXIMUM_TEXTURE: 1024 on PC, the Vita's texture cache
256) - the sandbox's weapon, vehicle and arms maps are made as A8R8G8B8
with their mips, so at 1024 a side a Halo 3 level's sandbox kept 133 MB of
pixels (Guardian), more than the Vita's whole user memory allows beside the
make. A measured Vita fallback, the real fix named: keep the maps' own DXT
blocks (or DXT-compress the made ones) and stream the top mips */
/* a model read for the sandbox (h3_model_read: a weapon's, a
vehicle's, the arms'), not the player's Spartan for the look pack
(scene_pack_blocks.c reads A8R8G8B8 or DXT of the maps made here) */
static boolean model_read_sandbox;
/* (h3_spartan_geometry_deferred) a read of the materials and bitmaps alone:
its meshes' pages not read, no part made */
static boolean model_read_deferred;
/* (h3_sandbox.c) a level's sandbox whose maps came to more than its budget
is gathered again with its multipurpose maps DXT-encoded */
int h3_spartan_multipurpose_compact;

/* the sandbox's maps on the Vita tier: a bump map as this engine's
P8 bump - the level's bump maps' format (h3_level.c), a byte a texel where
A8R8G8B8 normals took four -, and a base map whose sides are not powers of two
DXT-encoded at its made side as the level's are (h3_level.c bitmap_got), not
A8R8G8B8. The desktop too, the sandbox's reads only: decoded
A8R8G8B8 up to 1024 a side its 17-21 weapons' and vehicles' maps were
107-131 bitmaps of 120-145 MB of pixels, more than the desktop's 96 MB
texture cache by themselves (physical_memory_map.h) - the cache thrashed
(a level map read again 100-200 times a minute) and the world drew through
the weapons' bump maps, red/green, on 11 of the 27 multiplayer maps once
the bots' weapons loaded; encoded, 38-86
MB and no bands. Halo 3 holds these maps block-compressed itself (DXT
bases, DXN bumps). HALO_H3_SPARTAN_P8_BUMP / HALO_H3_SPARTAN_DXT 0 or 1 say
either way on either tier (0 and 0: the desktop's A8R8G8B8 as before) */
H3_ALIGN static boolean sandbox_setting(char const *name)
{
	char const *setting = getenv(name);

	if (setting)
		return atoi(setting) != 0;
	return model_read_sandbox;
}

/* (a dedicated server, h2_map_source_headless: nothing it makes is drawn) a
model's maps made blank: each bitmap of the size, format and levels a
player's machine makes, but its image's pages neither read nor decoded and
its pixels never made - the level's file holds zeros for every bitmap's
pixels on a server (stream_put_pixels). The weapons', vehicles' and players'
models spent most of a Halo 3 server's sandbox reading, decoding and
remaking maps it never shows. Not for a map whose made format its pixels
choose - a base or detail map of a side not a power of two, or an
uncompressed one, that base_bitmap_make DXT-encodes, DXT1 or DXT5 by its
alpha: model_read reads it as before (image_unblank) -, nor while the
multipurpose maps are DXT-encoded. HALO_H2_HEADLESS=0: made in full */
static boolean model_read_blank;

/* (a blank image's requests: counted as before, never read - model_read
leaves them out of its pages' read) */
enum { BLANK_REQUEST = -2 };

boolean h2_map_source_headless(void);

H3_ALIGN static boolean blank_wanted(void)
{
	return h2_map_source_headless() && !h3_spartan_multipurpose_compact && !getenv("HALO_H3_SPARTAN_MP_DXT");
}

/* the sides image_rgba gives, and whether it would give any (a blank image's
too: its pixels are not needed for that) */
H3_ALIGN static boolean blank_sides(struct image_wanted const *image, unsigned long *w, unsigned long *h)
{
	unsigned short f = image->format;
	boolean top = image->blank ? (image->blank_parts & 1) != 0 : image->top != NULL;
	boolean chain = image->blank ? (image->blank_parts & 2) != 0 : image->chain != NULL;
	unsigned long size = top ? image->top_size : chain ? image->chain_size : 0;
	boolean single = f == H3_FORMAT_DXT5A_ALPHA || f == H3_FORMAT_DXT5A_MONO || f == H3_FORMAT_DXN_MONO_ALPHA || f == H3_FORMAT_DXT5A ||
		f == H3_FORMAT_DXT3A_ALPHA || f == H3_FORMAT_DXT3A_MONO;

	*w = (unsigned long)image->width >> image->level;
	*h = (unsigned long)image->height >> image->level;
	if (!top && !chain)
		return FALSE;
	if (f != H3_FORMAT_CTX1 && !format_plain(f) && f != 14 && f != 15 && f != 16 && f != H3_FORMAT_DXN && !single)
		return FALSE;
	return mip_bytes(f, *w, *h) != 0 && mip_bytes(f, *w, *h) <= size;
}

/* (a blank image) read after all: its buffers made, its requests read */
H3_ALIGN static boolean image_unblank(struct image_wanted *image, struct h3_page_request *requests)
{
	long r = image->request_first;

	if (image->blank_parts & 1)
	{
		if (!(image->top = malloc(image->top_size)))
			return FALSE;
		requests[r].out = image->top;
		requests[r++].tag = 0;
	}
	if (image->blank_parts & 2)
	{
		if (!(image->chain = malloc(image->chain_size)))
			return FALSE;
		requests[r].out = image->chain;
		requests[r].tag = 0;
	}
	image->blank = FALSE;
	image->blank_parts = 0;
	return TRUE;
}

/* (h3_level.c's rule) the power of two a side is made at: the one below it,
or the one above when the side is within 40% of it; not more than the limit */
H3_ALIGN static unsigned long side_made(unsigned long side, unsigned long limit)
{
	unsigned long p = 1;

	while (p * 2 <= side)
		p *= 2;
	if (p != side && side * 10 >= p * 14)
		p *= 2;
	while (p > limit)
		p /= 2;
	return p < 4 ? 4 : p;
}

H3_ALIGN static unsigned long base_side_limit(void)
{
	char const *setting = getenv("HALO_H3_MAXIMUM_TEXTURE");
	unsigned long limit;

#ifdef HALO_VITA
	limit = setting ? (unsigned long)atol(setting) : 256;
#else
	limit = setting ? (unsigned long)atol(setting) : h3_level_vita_make() ? 256 : MAXIMUM_BASE_SIDE;
#endif
	return limit < 4 ? 4 : limit > MAXIMUM_BASE_SIDE ? MAXIMUM_BASE_SIDE : limit;
}

/* ---------- private code: the sandbox's made maps and the level's pixel pack

A map made here of a sandbox's model (base_bitmap_make, multipurpose_make,
bump_make, illum_bitmap_make, plasma_bitmap_make) is a function of its
source images' bytes and of a few values: its key (h3_level.h) is a hash of
the maker, the name it is made under, each source image's identity and
those values, with every setting a maker reads (memo_hash_settings). Where a
level's pixel pack is written each made map's bytes are noted under its
key; where one is read, a map whose key the pack has is not made: its
source images' pages are not asked (model_read keeps an image's requests
back until a maker needs it: image_need), nothing is decoded or encoded, and
the Spartan's bitmap has no pixels - its record and its place in the pack
(H3_SPARTAN_MEMO_TAKEN). Not the model's name: two models' maps of the same
images are the same bytes, and are kept once. */

enum { MEMO_MAKERS_VERSION = 1 };   /* (raised when a maker's result changes for the same key) */

struct memo_hash
{
	unsigned long long a, b;
};

H3_ALIGN static void memo_hash_begin(struct memo_hash *h)
{
	h->a = 14695981039346656037ULL;
	h->b = 0x9E3779B97F4A7C15ULL;
}

H3_ALIGN static void memo_hash_bytes(struct memo_hash *h, void const *data, unsigned long size)
{
	unsigned char const *bytes = data;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		h->a = (h->a ^ bytes[i]) * 1099511628211ULL;
		h->b = (h->b + bytes[i] + 1) * 0xD6E8FEB86659FD93ULL;
		h->b ^= h->b >> 32;
	}
}

H3_ALIGN static void memo_hash_number(struct memo_hash *h, long long value)
{
	memo_hash_bytes(h, &value, sizeof(value));
}

H3_ALIGN static void memo_hash_string(struct memo_hash *h, char const *text)
{
	unsigned long length = text ? (unsigned long)strlen(text) : 0;

	memo_hash_number(h, (long long)length);
	memo_hash_bytes(h, text, length);
}

H3_ALIGN static void memo_hash_key(struct memo_hash const *h, unsigned char *key)
{
	memcpy(key, &h->a, 8);
	memcpy(key + 8, &h->b, 8);
}

/* 0: no pack for this read; 1: made maps are taken from the level's pack;
2: they are noted in the pack being written. A sandbox's reads alone */
H3_ALIGN static int memo_mode(void)
{
	return model_read_sandbox ? h3_level_pixel_memo_mode() : 0;
}

/* every setting the makers read */
H3_ALIGN static void memo_hash_settings(struct memo_hash *h)
{
	char const *compact = getenv("HALO_H3_SPARTAN_MP_DXT"), *curve = getenv("HALO_H3_SPARTAN_MASK_CURVE");

	memo_hash_number(h, MEMO_MAKERS_VERSION);
	/* (the bitmaps' maker reads the source images: its version, past the first, h3_level.h) */
	if (H3_LEVEL_BITMAPS_VERSION != 1)
		memo_hash_number(h, H3_LEVEL_BITMAPS_VERSION);
	memo_hash_number(h, model_read_sandbox);
	memo_hash_number(h, (long long)base_side_limit());
	memo_hash_number(h, MULTIPURPOSE_SIDE);
	memo_hash_number(h, BUMP_SIDE);
	memo_hash_number(h, MASK_GROWTH);
	memo_hash_number(h, MASK_EMPTY);
	memo_hash_number(h, BRIGHT_BASE);
	memo_hash_number(h, format_plain_read());
	memo_hash_number(h, sandbox_setting("HALO_H3_SPARTAN_P8_BUMP"));
	memo_hash_number(h, sandbox_setting("HALO_H3_SPARTAN_DXT"));
	memo_hash_number(h, (compact && atoi(compact)) || (h3_spartan_multipurpose_compact && model_read_sandbox && !compact));
	memo_hash_number(h, !(curve && !atoi(curve)));
	memo_hash_number(h, h3_hud1_enabled());
	memo_hash_string(h, getenv("HALO_H3X_TILED_SIZE"));
	memo_hash_string(h, getenv("HALO_H3X_INTERLEAVE"));
}

/* a made map's key begun: its maker, its name, the settings */
H3_ALIGN static void memo_key_begin(struct memo_hash *h, char const *maker, char const *name)
{
	memo_hash_begin(h);
	memo_hash_string(h, maker);
	memo_hash_string(h, name);
	memo_hash_settings(h);
}

/* a source image of it (NULL: none) */
H3_ALIGN static void memo_key_image(struct memo_hash *h, struct image_wanted const *image)
{
	memo_hash_number(h, image != NULL);
	if (image)
		memo_hash_bytes(h, image->identity, sizeof(image->identity));
}

/* (image_plan_index, the image planned) which bytes of the map it is: its
tag's name, which of its images, its record there, the level kept, and each
range asked of a page - the page's own record (its file, place, sizes and
checksums), the offset and size */
H3_ALIGN static void image_identify(struct h3_cache *cache, struct image_wanted *image, unsigned char const *record,
	struct h3_page_request const *requests, long first, long end)
{
	struct memo_hash h;
	long k;

	image->cache = cache;
	image->request_first = (short)first;
	image->request_count = (short)(end - first);
	memo_hash_begin(&h);
	memo_hash_string(&h, h3_cache_tag_name(cache, image->tag));
	memo_hash_number(&h, image->index);
	memo_hash_number(&h, h3_cache_is_x360(cache));
	memo_hash_number(&h, image->width);
	memo_hash_number(&h, image->height);
	memo_hash_number(&h, image->format);
	memo_hash_number(&h, image->levels);
	memo_hash_number(&h, image->level);
	memo_hash_number(&h, image->interleave_x);
	memo_hash_number(&h, image->interleave_y);
	memo_hash_bytes(&h, record, 0x30);
	for (k = first; k < end; k++)
	{
		unsigned char page[H3_CACHE_PAGE_RECORD_SIZE];
		unsigned long got = h3_cache_page_record(cache, requests[k].page, page, sizeof(page));

		memo_hash_number(&h, (long long)got);
		memo_hash_bytes(&h, page, got);
		memo_hash_number(&h, (long long)requests[k].offset);
		memo_hash_number(&h, (long long)requests[k].size);
		memo_hash_number(&h, requests[k].out == image->top ? 1 : 2);
	}
	memo_hash_key(&h, image->identity);
}

/* (an Xbox 360 map's image, read: its top level's tiles made linear) */
H3_ALIGN static void image_untile(struct image_wanted *image)
{
	unsigned long side = mip_bytes(image->format, 4, 4) == mip_bytes(image->format, 1, 1) ? 4 : 1;
	unsigned long block = mip_bytes(image->format, side, side), linear = mip_bytes(image->format, image->width, image->height);
	unsigned char *untiled;

	/* (blank: its untiled size, nothing untiled) */
	if (image->blank)
	{
		if (image->blank_parts & 1)
			image->top_size = linear;
		return;
	}
	untiled = image->top ? malloc(linear) : NULL;
	if (untiled && h3x_untile_at(image->top, image->top_size, untiled, (image->width + side - 1) / side,
		(image->height + side - 1) / side, block, block == 4 && side == 1 ? 4 : 2, image->interleave_x, image->interleave_y))
	{
		free(image->top);
		image->top = untiled;
		image->top_size = linear;
	}
	else
		free(untiled);
}

/* (model_read, a read that takes made maps from the pack; the image planned,
nothing read yet) its requests taken out of the read's, its buffers let go */
H3_ALIGN static void image_defer(struct image_wanted *image, struct h3_page_request *requests)
{
	long k;

	if (image->request_count < 1 || image->request_count > 2)
		return;
	for (k = 0; k < image->request_count; k++)
	{
		struct h3_page_request *r = &requests[image->request_first + k];

		image->wanted[k].page = r->page;
		image->wanted[k].offset = r->offset;
		image->wanted[k].size = r->size;
		image->wanted[k].top = r->out == image->top;
		r->out = NULL;
		r->size = 0;        /* (dropped from the read: model_read) */
	}
	free(image->top);
	free(image->chain);
	image->top = image->chain = NULL;
	image->deferred = TRUE;
}

/* (a maker, about to read the image's bytes) a deferred image read now, as
the model's one read would have left it; FALSE if it cannot be */
H3_ALIGN static boolean image_need(struct image_wanted *image)
{
	struct h3_page_request requests[2];
	char why[H3_SPARTAN_WHY_SIZE];
	long k;

	if (!image || !image->deferred)
		return image && !image->failed;
	image->deferred = FALSE;
	memset(requests, 0, sizeof(requests));
	for (k = 0; k < image->request_count; k++)
	{
		unsigned char *out = malloc(image->wanted[k].size);

		if (image->wanted[k].top)
			image->top = out;
		else
			image->chain = out;
		requests[k].page = image->wanted[k].page;
		requests[k].offset = image->wanted[k].offset;
		requests[k].size = image->wanted[k].size;
		requests[k].out = out;
		if (!out)
			image->failed = TRUE;
	}
	why[0] = 0;
	if (!image->failed && !h3_cache_pages_read(image->cache, requests, image->request_count, why, sizeof(why), NULL))
	{
		platform_log("h3 spartan: %s: an image kept back for the pixel pack cannot be read: %s", h3_cache_tag_name(image->cache, image->tag), why);
		image->failed = TRUE;
	}
	if (image->failed)
	{
		free(image->top);
		free(image->chain);
		image->top = image->chain = NULL;
		return FALSE;
	}
	if (h3_cache_is_x360(image->cache))
		image_untile(image);
	return TRUE;
}

struct h3_spartan;

/* a made map asked of the pack by its key: TRUE when the pack has it - a
bitmap of the Spartan as its maker would have left it, but for its pixels:
none - or when there is no room for one more (the makers' own NONE) */
H3_ALIGN static boolean memo_take(struct h3_spartan *spartan, struct memo_hash const *h, short *made);
/* a map just made (NONE: nothing), noted under its key where a pack is written */
H3_ALIGN static void memo_note(struct h3_spartan *spartan, short made, struct memo_hash const *h);

H3_ALIGN static boolean image_plan_index(struct h3_cache *cache, long tag, long index, unsigned long limit, struct image_wanted *image,
	struct h3_page_request *requests, long *request_count, long *resource_kept, struct h3_resource *resources, long maximum);

H3_ALIGN static boolean image_plan(struct h3_cache *cache, long tag, unsigned long limit, struct image_wanted *image,
	struct h3_page_request *requests, long *request_count, long *resource_kept, struct h3_resource *resources, long maximum)
{
	return image_plan_index(cache, tag, 0, limit, image, requests, request_count, resource_kept, resources, maximum);
}

/* (index: which of the bitmap's images - a weapon's counter's numbers are ten
images, 0x38 bytes each, a resource each) */
H3_ALIGN static boolean image_plan_index(struct h3_cache *cache, long tag, long index, unsigned long limit, struct image_wanted *image,
	struct h3_page_request *requests, long *request_count, long *resource_kept, struct h3_resource *resources, long maximum)
{
	struct h3_cache_tag t;
	long count, resources_count, level = 0;
	unsigned long images, resource_list, opt_size, req_size, skip = 0, chain = 0, w, h;
	unsigned char data[0x30];
	struct h3_resource *r;
	long m, first_request = *request_count;
	unsigned long interleave_skip = 0;
	unsigned char interleave_x = 0, interleave_y = 0;

	memset(image, 0, sizeof(*image));
	image->tag = tag;
	image->index = (short)index;
	if (!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count < 1 || index < 0 || index >= count ||
		!h3_cache_read(cache, images + 0x38 * (unsigned long)index, 0x30, data) ||
		!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resource_list))
	{
		return FALSE;
	}
	/* (an image of an interleaved pair - the 360's small images two to a
	resource, the bitmap's interleaved hardware textures at 0x98: the pair's
	index at the image's 0x16, which of the two at 0x17, each its pixels'
	size at 0x1C on from the resource's start; the counters' numbers_plate,
	ten 32 x 32 digits in five) */
	if (resources_count <= index)
	{
		long interleaved_count;
		unsigned long interleaved;

		if (!h3_cache_is_x360(cache) || !h3_cache_block(cache, t.address + 0x98, 8, &interleaved_count, &interleaved) ||
			data[0x16] >= interleaved_count)
		{
			return FALSE;
		}
		resource_list = interleaved + 8 * (unsigned long)data[0x16];
		/* (the second of a pair: its top level one 4 KB page on from the
		first's - the pair's resource is the first's top level, the second's,
		then the first's and the second's smaller levels, each its tiles (32
		blocks a row) rounded up to 4 KB: numbers_plate's 32 x 32 DXT1 digits
		at 0 and 0x1000, their small levels at 0x2000 and 0x3000; read from
		the retail construct.map). HALO_H3X_INTERLEAVE=offset: its offset
		less the first's, as before (wrong for numbers_plate); x / y: its
		blocks beside the first's in the same tiles */
		if (data[0x17] && index > 0)
		{
			char const *mode = getenv("HALO_H3X_INTERLEAVE");
			unsigned long side = mip_bytes((unsigned short)read16(data + 0xC), 4, 4) == mip_bytes((unsigned short)read16(data + 0xC), 1, 1) ? 4 : 1;
			unsigned long block_bytes = mip_bytes((unsigned short)read16(data + 0xC), side, side);
			unsigned long blocks_high = ((unsigned short)read16(data + 6) + side - 1) / side;
			unsigned long blocks_wide = ((unsigned short)read16(data + 4) + side - 1) / side;

			interleave_skip = ((((blocks_wide + 31) & ~31UL) * blocks_high * block_bytes) + 0xFFF) & ~0xFFFUL;
			if (mode && !strcmp(mode, "offset"))
			{
				unsigned char before[0x30];

				if (!h3_cache_read(cache, images + 0x38 * (unsigned long)(index - 1), 0x30, before) ||
					read32(data + 0x18) <= read32(before + 0x18))
				{
					return FALSE;
				}
				interleave_skip = read32(data + 0x18) - read32(before + 0x18);
			}
			else if (mode && (mode[0] == 'x' || mode[0] == 'y'))
			{
				interleave_skip = 0;
				if (mode[0] == 'x')
					interleave_x = (unsigned char)blocks_wide;
				else
					interleave_y = (unsigned char)blocks_high;
			}
		}
		index = 0;
	}
	image->width = (unsigned short)read16(data + 4);
	image->height = (unsigned short)read16(data + 6);
	image->format = (unsigned short)read16(data + 0xC);
	image->levels = (unsigned short)(1 + data[0x14]);
	if (!mip_bytes(image->format, 4, 4) || image->width < 1 || image->height < 1 || image->width > 4096 || image->height > 4096 ||
		image->levels > MAXIMUM_IMAGE_LEVELS)
	{
		return FALSE;
	}
	image->blank = model_read_blank;
	image->request_first = first_request;
	/* (a resource kept even when the plan then fails: the images' count is not
	the resources') */
	if (*resource_kept >= maximum)
		return FALSE;
	r = &resources[*resource_kept];
	if (!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resource_list + 8 * (unsigned long)index) & 0xFFFF), r))
		return FALSE;
	if (interleave_skip)
	{
		int k;

		for (k = 0; k < 2; k++)
		{
			r->offset[k] += interleave_skip;
			r->size[k] = r->size[k] > interleave_skip ? r->size[k] - interleave_skip : 0;
		}
	}
	(*resource_kept)++;
	/* (an Xbox 360 map's: its top level alone, as its tiles - the optional
	page's when it has one -, untiled once read: models_images_untile) */
	if (h3_cache_is_x360(cache))
	{
		unsigned long side = mip_bytes(image->format, 4, 4) == mip_bytes(image->format, 1, 1) ? 4 : 1;
		unsigned long tiled = (interleave_x || interleave_y ? h3x_tiled_size : h3x_tiled_extent)((image->width + side - 1) / side,
			(image->height + side - 1) / side, mip_bytes(image->format, side, side));
		int which = r->page[1] != NONE && tiled <= r->size[1] ? 1 : r->page[0] != NONE && tiled <= r->size[0] ? 0 : -1;

		if (which < 0 || (!image->blank && !(image->top = malloc(tiled))))
			return FALSE;
		image->blank_parts = image->blank ? 1 : 0;
		image->level = 0;
		image->interleave_x = interleave_x;
		image->interleave_y = interleave_y;
		if (interleave_x || interleave_y)
			tiled = h3x_tiled_size((image->width + side - 1) / side + interleave_x, (image->height + side - 1) / side + interleave_y,
				mip_bytes(image->format, side, side));
		image->top_size = tiled;
		requests[*request_count].page = r->page[which];
		requests[*request_count].offset = r->offset[which];
		requests[*request_count].size = tiled;
		requests[*request_count].out = image->top;
		requests[*request_count].tag = image->blank ? BLANK_REQUEST : 0;
		(*request_count)++;
		image_identify(cache, image, data, requests, first_request, *request_count);
		return TRUE;
	}
	req_size = h3_resource_read32(r, 0);
	opt_size = h3_resource_read32(r, 0x14);
	if ((image->width & (image->width - 1)) || (image->height & (image->height - 1)))
	{
		/* (sides not powers of two - 768, 1536 -: made again at side_made's
		(base_bitmap_make), from the smallest level not under it: the level's
		rule. Before, the level under the limit, resampled up to 1024 whatever
		the limit: six 5.3 MB maps of Guardian's sandbox at the Vita's 256) */
		unsigned long made = side_made(image->width > image->height ? image->width : image->height, limit);

		while (level + 1 < image->levels && ((unsigned long)image->width >> (level + 1)) >= made && ((unsigned long)image->height >> (level + 1)) >= made)
			level++;
	}
	else
	{
		while (level + 1 < image->levels && ((unsigned long)image->width >> level > limit || (unsigned long)image->height >> level > limit))
			level++;
	}
	/* (a side the levels shift to nothing: nothing to keep) */
	if (!((unsigned long)image->width >> level) || !((unsigned long)image->height >> level))
		return FALSE;
	image->level = (short)level;
	w = image->width;
	h = image->height;
	/* (the optional page holds the top levels, as many as its size says: one
	for most maps, two for a 2048 - the Elite's -; the required page the rest) */
	{
		long optional_levels = 0;
		unsigned long optional_bytes = 0, before = 0;

		if (r->page[1] != NONE)
		{
			while (optional_bytes < opt_size && optional_levels < image->levels)
			{
				optional_bytes += mip_bytes(image->format, w >> optional_levels, h >> optional_levels);
				optional_levels++;
			}
			if (optional_bytes != opt_size || optional_bytes > r->size[1])
				optional_levels = 0;
		}
		for (m = 0; m < level && m < optional_levels; m++)
			before += mip_bytes(image->format, w >> m, h >> m);
		if (level < optional_levels)
		{
			image->top_size = optional_bytes - before;
			if (image->blank)
				image->blank_parts |= 1;
			else if (!(image->top = malloc(image->top_size)))
				goto failed;
			requests[*request_count].page = r->page[1];
			requests[*request_count].offset = r->offset[1] + before;
			requests[*request_count].size = image->top_size;
			requests[*request_count].out = image->top;
			requests[*request_count].tag = image->blank ? BLANK_REQUEST : 0;
			(*request_count)++;
		}
		else
		{
			for (m = optional_levels; m < level; m++)
				skip += mip_bytes(image->format, w >> m, h >> m);
		}
		/* (the chain, down to 4 a side) */
		for (m = level > optional_levels ? level : optional_levels; m < image->levels && (w >> m) >= 4 && (h >> m) >= 4; m++)
			chain += mip_bytes(image->format, w >> m, h >> m);
	}
	if (!image->top && chain == 0)
		chain = mip_bytes(image->format, w >> level, h >> level);
	if (r->page[0] == NONE || skip + chain > req_size || skip + chain > r->size[0])
		chain = 0;
	if (chain)
	{
		image->chain_size = chain;
		if (image->blank)
			image->blank_parts |= 2;
		else if (!(image->chain = malloc(chain)))
			goto failed;
		requests[*request_count].page = r->page[0];
		requests[*request_count].offset = r->offset[0] + skip;
		requests[*request_count].size = chain;
		requests[*request_count].out = image->chain;
		requests[*request_count].tag = image->blank ? BLANK_REQUEST : 0;
		(*request_count)++;
	}
	if (image->top || image->chain || image->blank_parts)
	{
		image_identify(cache, image, data, requests, first_request, *request_count);
		return TRUE;
	}

failed:
	/* (nothing of it left behind: its buffers, and the requests that name them) */
	free(image->top);
	free(image->chain);
	image->top = image->chain = NULL;
	image->blank_parts = 0;
	for (m = first_request; m < *request_count; m++)
		requests[m].tag = 0;
	*request_count = first_request;
	return FALSE;
}

H3_ALIGN static void image_free(struct image_wanted *image)
{
	free(image->top);
	free(image->chain);
	image->top = image->chain = NULL;
}

/* an image's first kept level as RGBA */
H3_ALIGN static unsigned char *image_rgba(struct image_wanted const *image, unsigned long *w, unsigned long *h)
{
	*w = (unsigned long)image->width >> image->level;
	*h = (unsigned long)image->height >> image->level;
	/* (a blank image beside a read one: zeros) */
	if (image->blank)
		return blank_sides(image, w, h) ? calloc(1, *w * *h * 4) : NULL;
	return image->top ? dxt_rgba(image->top, image->top_size, *w, *h, image->format) :
		image->chain ? dxt_rgba(image->chain, image->chain_size, *w, *h, image->format) : NULL;
}

/* a bitmap made in this engine's format (pixels taken: its levels one after
another, DXT or P8 bump as h3_level.c lays them): its index */
H3_ALIGN static short made_bitmap_add(struct h3_spartan *spartan, char const *name, char const *suffix, unsigned char *pixels,
	unsigned long size, unsigned long side, unsigned short format, unsigned short mipmaps)
{
	struct h3_spartan_bitmap *bitmap;

	if (spartan->bitmap_count >= H3_SPARTAN_MAXIMUM_BITMAPS || !pixels)
	{
		free(pixels);
		return NONE;
	}
	bitmap = &spartan->bitmaps[spartan->bitmap_count];
	snprintf(bitmap->name, sizeof(bitmap->name), "%.48s %s", name, suffix);
	bitmap->width = bitmap->height = (unsigned short)side;
	bitmap->format = format;
	bitmap->mipmaps = mipmaps;
	bitmap->pixels = pixels;
	bitmap->size = size;
	bitmap->full_size = 0;
	return spartan->bitmap_count++;
}

/* a square map of side's RGBA as A8R8G8B8 with its mip levels, swizzled, a
bitmap of the Spartan's (rgba taken): its index */
H3_ALIGN static short argb_bitmap_make(struct h3_spartan *spartan, char const *name, char const *suffix, unsigned char *rgba,
	unsigned long side)
{
	struct h3_spartan_bitmap *bitmap;
	unsigned long size = 0, s, x, y, at = 0;
	unsigned short levels = 0;
	unsigned char *out;

	for (s = side; s >= 4; s /= 2)
		size += s * s * 4, levels++;
	if (spartan->bitmap_count >= H3_SPARTAN_MAXIMUM_BITMAPS || !(out = h2_heap_scratch_malloc(size)))
	{
		free(rgba);
		return NONE;
	}
	for (s = side; s >= 4; s /= 2)
	{
		for (y = 0; y < s; y++)
		{
			for (x = 0; x < s; x++)
			{
				unsigned char const *t = rgba + 4 * (y * s + x);
				unsigned char *o = out + at + 4 * morton(x, y);

				o[0] = t[2], o[1] = t[1], o[2] = t[0], o[3] = t[3];
			}
		}
		at += s * s * 4;
		/* (the next level: each four texels' mean, in place) */
		for (y = 0; y < s / 2; y++)
		{
			for (x = 0; x < s / 2; x++)
			{
				int c;

				for (c = 0; c < 4; c++)
				{
					rgba[4 * (y * (s / 2) + x) + c] = (unsigned char)((rgba[4 * (2 * y * s + 2 * x) + c] + rgba[4 * (2 * y * s + 2 * x + 1) + c] +
						rgba[4 * ((2 * y + 1) * s + 2 * x) + c] + rgba[4 * ((2 * y + 1) * s + 2 * x + 1) + c] + 2) / 4);
				}
			}
		}
	}
	free(rgba);
	bitmap = &spartan->bitmaps[spartan->bitmap_count];
	snprintf(bitmap->name, sizeof(bitmap->name), "%.48s %s", name, suffix);
	bitmap->width = bitmap->height = (unsigned short)side;
	bitmap->format = H3_SPARTAN_FORMAT_A8R8G8B8;
	bitmap->mipmaps = (unsigned short)(levels - 1);
	bitmap->pixels = out;
	bitmap->size = size;
	bitmap->full_size = 0;
	return spartan->bitmap_count++;
}

/* (a blank image's) argb_bitmap_make's bitmap of side, its pixels zeros */
H3_ALIGN static short blank_argb_add(struct h3_spartan *spartan, char const *name, char const *suffix, unsigned long side)
{
	unsigned long size = 0, s;
	unsigned short levels = 0;

	for (s = side; s >= 4; s /= 2)
		size += s * s * 4, levels++;
	return made_bitmap_add(spartan, name, suffix, malloc(size ? size : 1), size, side, H3_SPARTAN_FORMAT_A8R8G8B8,
		(unsigned short)(levels - 1));
}

H3_ALIGN static boolean memo_take(struct h3_spartan *spartan, struct memo_hash const *h, short *made)
{
	unsigned char key[H3_PIXEL_MEMO_KEY_SIZE];
	struct h3_pixel_memo memo;
	struct h3_spartan_bitmap *bitmap;

	if (spartan->bitmap_count >= H3_SPARTAN_MAXIMUM_BITMAPS)
	{
		*made = NONE;
		return TRUE;
	}
	memo_hash_key(h, key);
	if (!h3_level_pixel_memo_take(key, &memo))
	{
		platform_log("h3 spartan: a map the level's pixel pack does not have (key %02x%02x%02x%02x): made here if it can be", key[0], key[1],
			key[2], key[3]);
		return FALSE;
	}
	bitmap = &spartan->bitmaps[spartan->bitmap_count];
	memset(bitmap, 0, sizeof(*bitmap));
	snprintf(bitmap->name, sizeof(bitmap->name), "%s", memo.name);
	bitmap->width = memo.width;
	bitmap->height = memo.height;
	bitmap->format = memo.format;
	bitmap->mipmaps = memo.mipmaps;
	bitmap->size = memo.size;
	bitmap->memo = H3_SPARTAN_MEMO_TAKEN;
	memcpy(bitmap->memo_key, key, sizeof(bitmap->memo_key));
	bitmap->pack_offset = memo.pack_offset;
	*made = spartan->bitmap_count++;
	return TRUE;
}

H3_ALIGN static void memo_note(struct h3_spartan *spartan, short made, struct memo_hash const *h)
{
	struct h3_spartan_bitmap *bitmap;
	struct h3_pixel_memo memo;

	if (made < 0 || made >= spartan->bitmap_count)
		return;
	bitmap = &spartan->bitmaps[made];
	if (!bitmap->pixels || !bitmap->size)
		return;
	memset(&memo, 0, sizeof(memo));
	snprintf(memo.name, sizeof(memo.name), "%s", bitmap->name);
	memo.width = bitmap->width;
	memo.height = bitmap->height;
	memo.format = bitmap->format;
	memo.mipmaps = bitmap->mipmaps;
	memo.size = bitmap->size;
	memo_hash_key(h, bitmap->memo_key);
	h3_level_pixel_memo_note(bitmap->memo_key, &memo, bitmap->pixels);
	bitmap->memo = H3_SPARTAN_MEMO_NOTED;
}

/* its multipurpose map: red the specular mask (the base map's alpha), green
the self-illumination map's red, blue the change colour map's red (the primary
colour), alpha its green (the secondary) */
H3_ALIGN static boolean multipurpose_made(struct h3_spartan *spartan, char const *name, struct image_wanted const *base,
	struct image_wanted const *cc, struct image_wanted const *illum, short *made)
{
	unsigned long bw, bh, cw = 0, ch = 0, iw = 0, ih = 0, x, y, side = 4;
	unsigned char *b, *c, *g, *out, *grown;

	/* (blank: made of the sides alone - A8R8G8B8 whatever its maps' pixels) */
	if (model_read_blank)
	{
		boolean made_base = blank_sides(base, &bw, &bh), made_cc = cc ? blank_sides(cc, &cw, &ch) : TRUE;

		if (illum)
			blank_sides(illum, &iw, &ih);
		if (!made_base || !made_cc)
			return FALSE;
		while (side < MULTIPURPOSE_SIDE && side < base_side_limit() && (side < bw || side < bh || side < cw || side < ch || side < iw || side < ih))
			side *= 2;
		*made = blank_argb_add(spartan, name, "multipurpose", side);
		return *made != NONE;
	}
	b = image_rgba(base, &bw, &bh);
	c = cc ? image_rgba(cc, &cw, &ch) : NULL;
	g = illum ? image_rgba(illum, &iw, &ih) : NULL;

	/* (no larger than what it is made from: an armour's maps are 512s, and an
	armoury holds some twenty of them; nor than the limit the maps are kept
	at - a base of 768 keeps its 384 level for its made 256) */
	while (b && side < MULTIPURPOSE_SIDE && side < base_side_limit() && (side < bw || side < bh || side < cw || side < ch || side < iw || side < ih))
		side *= 2;
	out = malloc(side * side * 4);
	if (!b || !out || (cc && !c))
	{
		free(b);
		free(c);
		free(g);
		free(out);
		return FALSE;
	}
	for (y = 0; y < side; y++)
	{
		for (x = 0; x < side; x++)
		{
			unsigned char *o = out + 4 * (y * side + x);

			o[0] = b[4 * ((y * bh / side) * bw + x * bw / side) + 3];
			if (g)
			{
				/* (the illumination map's brightest channel: a grey mask's red, and
				a coloured map's light whatever its colour) */
				unsigned char const *t = g + 4 * ((y * ih / side) * iw + x * iw / side);

				o[1] = !format_plain_read() ? t[0] : t[0] > t[1] ? (t[0] > t[2] ? t[0] : t[2]) : (t[1] > t[2] ? t[1] : t[2]);
			}
			else
				o[1] = 0;
			o[2] = c ? c[4 * ((y * ch / side) * cw + x * cw / side)] : 0;
			o[3] = c ? c[4 * ((y * ch / side) * cw + x * cw / side) + 1] : 0;
		}
	}
	/* (the colour masks grown a few texels over the painted armour beside them:
	the base map is near white under a mask, and an island's edge that the
	smaller change colour map misses by a texel or two drew a white line round
	each plate - the EVA shoulder's outlines. The suit under the plates is dark,
	and stays unmasked) */
	if (c)
	{
		int pass;

		for (pass = 0; pass < MASK_GROWTH && (grown = malloc(side * side * 2)) != NULL; pass++)
		{
			for (y = 0; y < side; y++)
			{
				for (x = 0; x < side; x++)
				{
					unsigned char const *o = out + 4 * (y * side + x);
					unsigned char const *t = b + 4 * ((y * bh / side) * bw + x * bw / side);
					int k;

					grown[2 * (y * side + x)] = o[2];
					grown[2 * (y * side + x) + 1] = o[3];
					if (o[2] >= MASK_EMPTY || o[3] >= MASK_EMPTY || t[0] + t[1] + t[2] < 3 * BRIGHT_BASE)
						continue;
					for (k = 0; k < 2; k++)
					{
						unsigned char left = out[4 * (y * side + (x + side - 1) % side) + 2 + k], right = out[4 * (y * side + (x + 1) % side) + 2 + k];
						unsigned char up = out[4 * (((y + side - 1) % side) * side + x) + 2 + k], down = out[4 * (((y + 1) % side) * side + x) + 2 + k];
						unsigned char most = left > right ? left : right;

						most = up > most ? up : most;
						grown[2 * (y * side + x) + (unsigned long)k] = down > most ? down : most;
					}
				}
			}
			for (y = 0; y < side * side; y++)
			{
				out[4 * y + 2] = grown[2 * y];
				out[4 * y + 3] = grown[2 * y + 1];
			}
			free(grown);
		}
	}
	/* (the change colour map's red and green are read through the 360's
	piecewise curve - a code of 128 weighs its colour by 0.251, not 0.5 - so the masks are stored as those weights here:
	this pass reads them straight. Before: the codes as weights, each colour about twice as strong on half-painted texels
	(the Spartan dummy's plates dyed dark olive). HALO_H3_SPARTAN_MASK_CURVE=0: the codes, as before) */
	if (c && !(getenv("HALO_H3_SPARTAN_MASK_CURVE") && !atoi(getenv("HALO_H3_SPARTAN_MASK_CURVE"))))
	{
		static unsigned char table[256];
		static boolean made_table;

		if (!made_table)
		{
			int code;

			for (code = 0; code < 256; code++)
			{
				int slope = code < 64 ? 1 : code < 96 ? 2 : code < 192 ? 4 : 8;
				int level = code < 64 ? code : code < 96 ? 2 * code - 64 : code < 192 ? 4 * code - 256 : 8 * code - 1024;

				level += level * slope / 1024;
				table[code] = (unsigned char)((level * 255 + 511) / 1023);
			}
			made_table = TRUE;
		}
		for (y = 0; y < side * side; y++)
		{
			out[4 * y + 2] = table[out[4 * y + 2]];
			out[4 * y + 3] = table[out[4 * y + 3]];
		}
	}
	free(b);
	free(c);
	free(g);
	/* (HALO_H3_SPARTAN_MP_DXT=1: the multipurpose map DXT-encoded - a quarter
	of the bytes, but its four masks share each block's one colour line: a
	visual fallback, measured, off by default on every tier) */
	if ((getenv("HALO_H3_SPARTAN_MP_DXT") && atoi(getenv("HALO_H3_SPARTAN_MP_DXT"))) ||
		(h3_spartan_multipurpose_compact && model_read_sandbox && !getenv("HALO_H3_SPARTAN_MP_DXT")))
	{
		unsigned char *encoded = NULL;
		unsigned long encoded_size = 0;
		unsigned short format = 0, mipmaps = 0;

		if (!h3_level_image_encode(out, side, side, &encoded, &encoded_size, &format, &mipmaps))
			encoded = NULL;
		free(out);
		*made = made_bitmap_add(spartan, name, "multipurpose", encoded, encoded_size, side, format, mipmaps);
		/* (the bytes argb_bitmap_make would have made of it: h3_sandbox.c's budget) */
		if (*made != NONE && h3_spartan_multipurpose_compact && !getenv("HALO_H3_SPARTAN_MP_DXT"))
		{
			unsigned long s, full = 0;

			for (s = side; s >= 4; s /= 2)
				full += s * s * 4;
			spartan->bitmaps[*made].full_size = full;
		}
		return *made != NONE;
	}
	*made = argb_bitmap_make(spartan, name, "multipurpose", out, side);
	return *made != NONE;
}

/* its bump map as this engine's: each texel a normal in red, green and blue */
H3_ALIGN static short bump_made(struct h3_spartan *spartan, char const *name, struct image_wanted const *image)
{
	unsigned long w = (unsigned long)image->width >> image->level, h = (unsigned long)image->height >> image->level, x, y;
	unsigned long side = 4, bw = (w + 3) / 4, bh = (h + 3) / 4;
	unsigned char const *data = image->top ? image->top : image->chain;
	unsigned long size = image->top ? image->top_size : image->chain_size;
	unsigned char *xy, *out;

	/* (no larger than what it is made from: multipurpose_make's; nor than
	the limit the maps are kept at) */
	while (side < BUMP_SIDE && side < base_side_limit() && (side < w || side < h))
		side *= 2;
	/* (blank: made of its side alone, as below) */
	if (model_read_blank)
	{
		boolean has = image->blank ? image->blank_parts != 0 : data != NULL;

		if (image->blank)
			size = (image->blank_parts & 1) ? image->top_size : image->chain_size;
		if (!has || (image->format != H3_FORMAT_V8U8 && image->format != H3_FORMAT_DXN && image->format != H3_FORMAT_CTX1) ||
			mip_bytes(image->format, w, h) == 0 || mip_bytes(image->format, w, h) > size)
		{
			return NONE;
		}
		if (sandbox_setting("HALO_H3_SPARTAN_P8_BUMP"))
		{
			unsigned long total = 0, lw, lh;
			unsigned short levels = 0;

			for (lw = side, lh = side; ; lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1)
			{
				total += lw * lh;
				levels++;
				if (lw == 1 && lh == 1)
					break;
			}
			return made_bitmap_add(spartan, name, "bump", malloc(total), total, side, H3_SPARTAN_FORMAT_P8_BUMP, (unsigned short)(levels - 1));
		}
		return blank_argb_add(spartan, name, "bump", side);
	}
	xy = malloc(w * h * 2);
	out = malloc(side * side * 4);

	/* (the two channel formats alone: the other block formats are a smaller size
	than the sixteen bytes a block this reads) */
	if (!xy || !out || !data || (image->format != H3_FORMAT_V8U8 && image->format != H3_FORMAT_DXN && image->format != H3_FORMAT_CTX1) ||
		mip_bytes(image->format, w, h) == 0 || mip_bytes(image->format, w, h) > size)
	{
		free(xy);
		free(out);
		return NONE;
	}
	if (image->format == H3_FORMAT_V8U8)
	{
		/* (signed: made unsigned) */
		for (y = 0; y < w * h * 2; y++)
			xy[y] = (unsigned char)(data[y] ^ 0x80);
	}
	/* (CTX1, the 360's files' bump maps where MCC's are DXN - before, refused, and every sandbox material on the
	360's files drew without its bump map: two x y end points, a byte each, then two bits a texel - the end points and
	the thirds between -, on the word-swapped bytes, as the level's reader (h3_level.c) decodes it) */
	else if (image->format == H3_FORMAT_CTX1)
	{
		for (y = 0; y < bh; y++)
		{
			for (x = 0; x < bw; x++)
			{
				unsigned char const *b = data + 8 * (y * bw + x);
				unsigned long bits = (unsigned long)b[4] | ((unsigned long)b[5] << 8) | ((unsigned long)b[6] << 16) | ((unsigned long)b[7] << 24);
				unsigned char points[4][2];
				unsigned long i;
				int c;

				/* (each end point y then x, as the level's reader) */
				for (c = 0; c < 2; c++)
				{
					points[0][c] = b[1 - c];
					points[1][c] = b[3 - c];
					points[2][c] = (unsigned char)((2 * b[1 - c] + b[3 - c] + 1) / 3);
					points[3][c] = (unsigned char)((b[1 - c] + 2 * b[3 - c] + 1) / 3);
				}
				for (i = 0; i < 16; i++)
				{
					unsigned long px = x * 4 + (i & 3), py = y * 4 + (i >> 2);

					if (px < w && py < h)
					{
						xy[2 * (py * w + px)] = points[(bits >> (2 * i)) & 3][0];
						xy[2 * (py * w + px) + 1] = points[(bits >> (2 * i)) & 3][1];
					}
				}
			}
		}
	}
	else
	{
		for (y = 0; y < bh; y++)
		{
			for (x = 0; x < bw; x++)
			{
				unsigned char const *b = data + 16 * (y * bw + x);
				unsigned char red[16][4], green[16][4];
				unsigned long i;

				dxn_channel(b, red);
				dxn_channel(b + 8, green);
				for (i = 0; i < 16; i++)
				{
					unsigned long px = x * 4 + (i & 3), py = y * 4 + (i >> 2);

					if (px < w && py < h)
					{
						xy[2 * (py * w + px)] = red[i][3];
						xy[2 * (py * w + px) + 1] = green[i][3];
					}
				}
			}
		}
	}
	for (y = 0; y < side; y++)
	{
		for (x = 0; x < side; x++)
		{
			unsigned char const *t = xy + 2 * ((y * h / side) * w + x * w / side);
			unsigned char *o = out + 4 * (y * side + x);
			float u = (float)t[0] / 127.5f - 1.0f, v = (float)t[1] / 127.5f - 1.0f;
			float z = 1.0f - u * u - v * v;

			z = z > 0.0f ? sqrtf(z) : 0.0f;
			o[0] = t[0];
			o[1] = t[1];
			o[2] = (unsigned char)(127.5f + 127.5f * z);
			o[3] = 255;
		}
	}
	free(xy);
	if (sandbox_setting("HALO_H3_SPARTAN_P8_BUMP"))
	{
		unsigned long p8_size = 0;
		unsigned short p8_mipmaps = 0;
		unsigned char *p8 = h3_level_bump_p8_make(out, side, side, &p8_size, &p8_mipmaps);

		free(out);
		return made_bitmap_add(spartan, name, "bump", p8, p8_size, side, H3_SPARTAN_FORMAT_P8_BUMP, p8_mipmaps);
	}
	return argb_bitmap_make(spartan, name, "bump", out, side);
}

/* the kept levels one after another, a bitmap of the Spartan: its index */
H3_ALIGN static short base_bitmap_made(struct h3_spartan *spartan, struct image_wanted const *image, char const *name)
{
	struct h3_spartan_bitmap *bitmap;
	unsigned long size = image->top_size + image->chain_size;
	long m;

	if (spartan->bitmap_count >= H3_SPARTAN_MAXIMUM_BITMAPS || !size)
		return NONE;
	/* (a side not a power of two - the Elite's 768 -: this engine's textures
	are, so resampled, whole) */
	{
		unsigned long w = (unsigned long)image->width >> image->level, h = (unsigned long)image->height >> image->level;

		if ((w & (w - 1)) || (h & (h - 1)) || format_plain(image->format))
		{
			/* (the side it is made at: side_made's of the image's top, not more
			than the limit - image_plan kept the level for it) */
			unsigned long iw, ih, side = side_made(image->width > image->height ? image->width : image->height, base_side_limit()), x, y;
			unsigned char *from, *to;

			/* (blank: made of its side alone - A8R8G8B8; a map DXT-encoded here is read: image_unblank) */
			if (image->blank && !sandbox_setting("HALO_H3_SPARTAN_DXT"))
				return blank_sides(image, &iw, &ih) ? blank_argb_add(spartan, name, "base", side) : NONE;
			from = image_rgba(image, &iw, &ih);
			to = malloc(side * side * 4);
			if (!from || !to)
			{
				free(from);
				free(to);
				return NONE;
			}
			for (y = 0; y < side; y++)
			{
				for (x = 0; x < side; x++)
					memcpy(to + 4 * (y * side + x), from + 4 * ((y * ih / side) * iw + x * iw / side), 4);
			}
			free(from);
			if (sandbox_setting("HALO_H3_SPARTAN_DXT"))
			{
				unsigned char *encoded = NULL;
				unsigned long encoded_size = 0;
				unsigned short format = 0, mipmaps = 0;

				if (!h3_level_image_encode(to, side, side, &encoded, &encoded_size, &format, &mipmaps))
					encoded = NULL;
				free(to);
				return made_bitmap_add(spartan, name, "base", encoded, encoded_size, side, format, mipmaps);
			}
			return argb_bitmap_make(spartan, name, "base", to, side);
		}
	}
	bitmap = &spartan->bitmaps[spartan->bitmap_count];
	bitmap->pixels = malloc(size);
	if (!bitmap->pixels)
		return NONE;
	if (image->top)
		memcpy(bitmap->pixels, image->top, image->top_size);
	if (image->chain)
		memcpy(bitmap->pixels + image->top_size, image->chain, image->chain_size);
	snprintf(bitmap->name, sizeof(bitmap->name), "%s", name);
	bitmap->width = (unsigned short)(image->width >> image->level);
	bitmap->height = (unsigned short)(image->height >> image->level);
	bitmap->format = image->format;
	bitmap->size = size;
	bitmap->full_size = 0;
	bitmap->mipmaps = 0;
	{
		unsigned long used = mip_bytes(image->format, bitmap->width, bitmap->height);

		for (m = 1; used < size && m < MAXIMUM_IMAGE_LEVELS; m++)
		{
			used += mip_bytes(image->format, (unsigned long)bitmap->width >> m, (unsigned long)bitmap->height >> m);
			bitmap->mipmaps = (unsigned short)m;
		}
	}
	return spartan->bitmap_count++;
}

/* a self-illumination map as a bitmap drawn added: its texels times the
material's colour (its intensity in it), times their alpha where the material
says so (specular_type, kept there by material_for), opaque; NONE if its sides
are not one power of two */
H3_ALIGN static short illum_bitmap_made(struct h3_spartan *spartan, struct image_wanted const *image, struct h3_spartan_material const *m,
	char const *name)
{
	unsigned long w = 0, h = 0, i;
	unsigned char *rgba;

	/* (blank: made of its side alone - DXT1 when encoded, every texel made
	opaque below) */
	if (model_read_blank)
	{
		unsigned long total = 0, mw;
		unsigned short levels = 0;

		if (!blank_sides(image, &w, &h) || w != h || (w & (w - 1)) || w < 4)
			return NONE;
		if (!sandbox_setting("HALO_H3_SPARTAN_DXT"))
			return blank_argb_add(spartan, name, "illumination", w);
		for (mw = w; ; mw /= 2)
		{
			total += ((mw + 3) / 4) * ((mw + 3) / 4) * 8;
			if (mw <= 4)
				break;
			levels++;
		}
		return made_bitmap_add(spartan, name, "illumination", malloc(total), total, w, 14, levels);
	}
	rgba = image_rgba(image, &w, &h);
	if (!rgba || w != h || (w & (w - 1)) || w < 4)
	{
		free(rgba);
		return NONE;
	}
	/* (a weapon's on-gun screen - the assault rifle's backing glass, compass
	and digits - is light added to the frame: emitted = the image x colour x intensity (x its alpha, the compass's and
	the glass's) x g_alt_exposure (0.927 measured; this engine has none) - not a clamped colour, so the screen comes out
	the saturated cyan of retail's frames, not white. Written in the frame's square-root terms (h3_frame.c: the frame
	holds the root of light x exposure, /2 here as the level's light): sqrt(emitted x 3.78) / 2. The 3.78 and the
	image's values taken back to light as texel^1.6 are a STAND-IN fitted to retail's Valhalla digits (mean R 90-106 /
	G 214-234 / B 234-246; this port's R 80-89 / G 197 / B 212): the level's own bake exposure in its place (Halo 3's chain
	read literally) left the screen 1-2 stops dimmer on low-bake levels (Narrows) while these first-person pixels do
	not come through the pass's bake -> live exposure step as the level's do - not traced further. HALO_H3_HUD1=0:
	the clamped colour as before) */
	{
		boolean h3_hud1_enabled(void);
		boolean screen = h3_hud1_enabled() && m->illum_only &&
			(m->digit || !strcmp(m->name, "display") || !strcmp(m->name, "compass"));
		float bake = 3.78f;   /* (STAND-IN scale: see above) */

		for (i = 0; i < w * h; i++)
		{
			unsigned char *t = rgba + 4 * i;
			float alpha = m->specular_type ? t[3] / 255.0f : 1.0f;
			int c;

			for (c = 0; c < 3; c++)
			{
				float v = t[c] * m->illum_color[c] * alpha;

				if (screen)
				{
					float texel = t[c] / 255.0f, light = powf(texel, 1.6f) * m->illum_color[c] * alpha * 0.927f * bake;

					v = 255.0f * 0.5f * sqrtf(light);
				}
				t[c] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
			}
			t[3] = 255;
		}
	}
	/* (block-compressed where the sandbox's maps are: the texture cache's room) */
	if (sandbox_setting("HALO_H3_SPARTAN_DXT"))
	{
		unsigned char *encoded = NULL;
		unsigned long encoded_size = 0;
		unsigned short format = 0, mipmaps = 0;

		if (!h3_level_image_encode(rgba, w, w, &encoded, &encoded_size, &format, &mipmaps))
			encoded = NULL;
		free(rgba);
		return made_bitmap_add(spartan, name, "illumination", encoded, encoded_size, w, format, mipmaps);
	}
	return argb_bitmap_make(spartan, name, "illumination", rgba, w);
}

/* a plasma self-illumination made one map: its three colours, each times the intensity by how near the two noise maps are
to each other there, the nearer the thinner the colour's band - a moment of it, still; its light in the frame's terms, as
a weapon's screen's (illum_bitmap_make); NONE if it cannot be */
H3_ALIGN static short plasma_bitmap_made(struct h3_cache *cache, struct h3_spartan *spartan, struct image_wanted const *a, struct image_wanted const *b,
	struct h3_spartan_material const *m)
{
	static char const *const colours[3] = { "color_medium", "color_wide", "color_sharp" };
	static char const *const thinness[3] = { "thinness_medium", "thinness_wide", "thinness_sharp" };
	unsigned long w = 0, h = 0, w2 = 0, h2 = 0, i;
	unsigned char *rgba, *other;
	float colour[3][4], thin[3][4], intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	int j, c, channel[2] = { 0, 0 };

	/* (blank: made of its side alone) */
	if (model_read_blank)
	{
		boolean made_a = blank_sides(a, &w, &h), made_b = blank_sides(b, &w2, &h2);

		if (!made_a || !made_b || w != h || (w & (w - 1)) || w < 4 || !w2 || !h2)
			return NONE;
		return blank_argb_add(spartan, m->name, "illumination", w);
	}
	rgba = image_rgba(a, &w, &h);
	other = image_rgba(b, &w2, &h2);
	if (!rgba || !other || w != h || (w & (w - 1)) || w < 4 || !w2 || !h2)
	{
		free(rgba);
		free(other);
		return NONE;
	}
	h3_material_argument(cache, m->render_method, "self_illum_intensity", intensity);
	for (j = 0; j < 3; j++)
	{
		for (c = 0; c < 4; c++)
			colour[j][c] = 0.0f, thin[j][c] = 1.0f;
		h3_material_argument(cache, m->render_method, colours[j], colour[j]);
		h3_material_argument(cache, m->render_method, thinness[j], thin[j]);
		platform_log("h3 spartan: material %s: plasma %s %.2f %.2f %.2f, thinness %.2f, intensity %.2f", m->name, colours[j], colour[j][0],
			colour[j][1], colour[j][2], thin[j][0], intensity[0]);
	}
	/* (a noise is in its map's alpha when that varies, else in its red) */
	for (j = 0; j < 2; j++)
	{
		unsigned char const *t = j ? other : rgba;
		int low = 255, high = 0;

		for (i = 0; i < (j ? w2 * h2 : w * h); i++)
		{
			low = t[4 * i + 3] < low ? t[4 * i + 3] : low;
			high = t[4 * i + 3] > high ? t[4 * i + 3] : high;
		}
		channel[j] = high - low > 8 ? 3 : 0;
	}
	for (i = 0; i < w * h; i++)
	{
		unsigned char *t = rgba + 4 * i;
		unsigned char const *o = other + 4 * (((i / w) * h2 / h) * w2 + (i % w) * w2 / w);
		float meet = 1.0f - fabsf((float)t[channel[0]] - (float)o[channel[1]]) / 255.0f, light[3] = { 0.0f, 0.0f, 0.0f };

		for (j = 0; j < 3 && meet > 0.0f; j++)
		{
			float band = powf(meet, thin[j][0] > 0.0f ? thin[j][0] : 1.0f);

			for (c = 0; c < 3; c++)
				light[c] += band * colour[j][c] * intensity[0];
		}
		for (c = 0; c < 3; c++)
		{
			float v = 255.0f * 0.5f * sqrtf(light[c] * 0.927f * 3.78f);

			t[c] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
		}
		t[3] = 255;
	}
	free(other);
	return argb_bitmap_make(spartan, m->name, "illumination", rgba, w);
}

/* the makers as model_read asks them: a made map taken from the level's
pixel pack where it has it (memo_take: no image read, nothing made), else its
images read if they were kept back (image_need), the map made, and noted
where a pack is written */
H3_ALIGN static short base_bitmap_make(struct h3_spartan *spartan, struct image_wanted *image, char const *name)
{
	int mode = memo_mode();
	struct memo_hash key;
	short made = NONE;

	if (mode)
	{
		memo_key_begin(&key, "base", name);
		memo_key_image(&key, image);
		if (mode == 1 && memo_take(spartan, &key, &made))
			return made;
	}
	if (!image_need(image))
		return NONE;
	made = base_bitmap_made(spartan, image, name);
	if (mode == 2)
		memo_note(spartan, made, &key);
	return made;
}

H3_ALIGN static boolean multipurpose_make(struct h3_spartan *spartan, char const *name, struct image_wanted *base, struct image_wanted *cc,
	struct image_wanted *illum, short *made)
{
	int mode = memo_mode();
	struct memo_hash key;
	boolean ok;

	if (mode)
	{
		short taken = NONE;

		memo_key_begin(&key, "multipurpose", name);
		memo_key_image(&key, base);
		memo_key_image(&key, cc);
		memo_key_image(&key, illum);
		if (mode == 1 && memo_take(spartan, &key, &taken) && taken != NONE)
		{
			*made = taken;
			return TRUE;
		}
	}
	if (!image_need(base) || (cc && !image_need(cc)) || (illum && !image_need(illum)))
		return FALSE;
	ok = multipurpose_made(spartan, name, base, cc, illum, made);
	if (ok && mode == 2)
		memo_note(spartan, *made, &key);
	return ok;
}

H3_ALIGN static short bump_make(struct h3_spartan *spartan, char const *name, struct image_wanted *image)
{
	int mode = memo_mode();
	struct memo_hash key;
	short made = NONE;

	if (mode)
	{
		memo_key_begin(&key, "bump", name);
		memo_key_image(&key, image);
		if (mode == 1 && memo_take(spartan, &key, &made))
			return made;
	}
	if (!image_need(image))
		return NONE;
	made = bump_made(spartan, name, image);
	if (mode == 2)
		memo_note(spartan, made, &key);
	return made;
}

H3_ALIGN static short illum_bitmap_make(struct h3_spartan *spartan, struct image_wanted *image, struct h3_spartan_material const *m,
	char const *name)
{
	int mode = memo_mode();
	struct memo_hash key;
	short made = NONE;

	if (mode)
	{
		memo_key_begin(&key, "illumination", name);
		memo_key_image(&key, image);
		memo_hash_string(&key, m->name);
		memo_hash_number(&key, m->illum_only);
		memo_hash_number(&key, m->digit);
		memo_hash_number(&key, m->specular_type);
		memo_hash_bytes(&key, m->illum_color, 3 * sizeof(float));
		if (mode == 1 && memo_take(spartan, &key, &made))
			return made;
	}
	if (!image_need(image))
		return NONE;
	made = illum_bitmap_made(spartan, image, m, name);
	if (mode == 2)
		memo_note(spartan, made, &key);
	return made;
}

H3_ALIGN static short plasma_bitmap_make(struct h3_cache *cache, struct h3_spartan *spartan, struct image_wanted *a, struct image_wanted *b,
	struct h3_spartan_material const *m)
{
	static char const *const arguments[7] = { "self_illum_intensity", "color_medium", "color_wide", "color_sharp", "thinness_medium",
		"thinness_wide", "thinness_sharp" };
	int mode = memo_mode();
	struct memo_hash key;
	short made = NONE;

	if (mode)
	{
		int j;

		memo_key_begin(&key, "plasma", m->name);
		memo_key_image(&key, a);
		memo_key_image(&key, b);
		/* (the material's values the maker reads of the map) */
		for (j = 0; j < 7; j++)
		{
			float value[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			boolean got = h3_material_argument(cache, m->render_method, arguments[j], value);

			memo_hash_number(&key, got);
			memo_hash_bytes(&key, value, sizeof(value));
		}
		if (mode == 1 && memo_take(spartan, &key, &made))
			return made;
	}
	if (!image_need(a) || !image_need(b))
		return NONE;
	made = plasma_bitmap_made(cache, spartan, a, b, m);
	if (mode == 2)
		memo_note(spartan, made, &key);
	return made;
}

/* a material of the Spartan's by its render method; NONE: not drawn (a decal,
the first person arms' suit) */
H3_ALIGN static short material_for(struct h3_cache *cache, struct h3_spartan *spartan, long method, long *methods,
	long (*texture_tags)[MATERIAL_TEXTURES])
{
	struct h3_cache_tag t;
	struct h3_spartan_material *m;
	char const *path;
	char const *name;
	float value[4], coefficient = 0.0f, tint[4] = { 1, 1, 1, 1 };
	int option;
	short i;

	for (i = 0; i < spartan->material_count; i++)
	{
		if (methods[i] == method)
			return i;
	}
	if (!h3_cache_tag_get(cache, method, &t) || t.group_tag != 'rmsh' || spartan->material_count >= H3_SPARTAN_MAXIMUM_MATERIALS)
	{
		if (getenv("HALO_H3_DISPLAY_LOG") && method != NONE && h3_cache_tag_get(cache, method, &t))
			platform_log("h3 spartan: material %s: group %c%c%c%c - not drawn", h3_cache_tag_name(cache, method),
				(int)(t.group_tag >> 24) & 255, (int)(t.group_tag >> 16) & 255, (int)(t.group_tag >> 8) & 255, (int)t.group_tag & 255);
		return NONE;
	}
	path = h3_cache_tag_name(cache, method);
	name = strrchr(path, '\\');
	name = name ? name + 1 : path;
	i = spartan->material_count;
	m = &spartan->materials[i];
	memset(m, 0, sizeof(*m));
	methods[i] = method;
	snprintf(m->name, sizeof(m->name), "%s", name);
	m->render_method = method;
	m->base_bitmap = m->multipurpose_bitmap = m->detail_bitmap = m->bump_bitmap = NONE;
	texture_tags[i][_material_base] = method_texture(cache, method, "base_map");
	texture_tags[i][_material_change_colour] = method_texture(cache, method, "change_color_map");
	texture_tags[i][_material_detail] = method_texture(cache, method, "detail_map");
	texture_tags[i][_material_bump] = method_texture(cache, method, "bump_map");
	texture_tags[i][_material_illum] = method_texture(cache, method, "self_illum_map");
	/* (an alpha blended plasma's base map is a one-texel default where it has one at all - the needler's needles: a
	material of its plasma alone too) */
	if (model_read_sandbox && texture_tags[i][_material_base] != NONE && method_option(cache, method, 6) == 3 &&
		method_option(cache, method, 7) == 3 &&
		strstr(h3_cache_tag_name(cache, texture_tags[i][_material_base]), "default_bitmaps") != NULL)
	{
		texture_tags[i][_material_base] = NONE;
	}
	if (texture_tags[i][_material_base] == NONE)
	{
		float albedo[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		/* (a material of its self-illumination alone, added - a weapon's display,
		its counter's digits: a sandbox read's; HALO_H3_WEAPON_DISPLAYS=0 none) */
		method_argument(cache, method, "albedo_color", albedo);
		if (getenv("HALO_H3_DISPLAY_LOG"))
			platform_log("h3 spartan: material %s: no base map; illum %ld, options 6=%d 7=%d, albedo %.2f %.2f %.2f, sandbox %d", name,
				texture_tags[i][_material_illum], (int)method_option(cache, method, 6), (int)method_option(cache, method, 7),
				albedo[0], albedo[1], albedo[2], (int)model_read_sandbox);
		/* (a plasma self-illumination, alpha blended: its two noise maps in the illumination's and the detail's places.
		HALO_H3_WEAPON_PLASMA=0: not drawn, as before) */
		if (model_read_sandbox && method_option(cache, method, 6) == 3 && method_option(cache, method, 7) == 3 &&
			!(getenv("HALO_H3_WEAPON_PLASMA") && !atoi(getenv("HALO_H3_WEAPON_PLASMA"))))
		{
			texture_tags[i][_material_illum] = method_texture(cache, method, "noise_map_a");
			texture_tags[i][_material_detail] = method_texture(cache, method, "noise_map_b");
			m->plasma = texture_tags[i][_material_illum] != NONE && texture_tags[i][_material_detail] != NONE;
			if (!m->plasma)
				return NONE;
		}
		else if (!model_read_sandbox || texture_tags[i][_material_illum] == NONE || method_option(cache, method, 7) != 1 ||
			(method_option(cache, method, 6) != 1 && method_option(cache, method, 6) != 8) || albedo[0] + albedo[1] + albedo[2] > 0.05f ||
			(getenv("HALO_H3_WEAPON_DISPLAYS") && !atoi(getenv("HALO_H3_WEAPON_DISPLAYS"))))
		{
			return NONE;
		}
		m->illum_only = TRUE;
		m->digit = !strcmp(name, "tens") ? 1 : !strcmp(name, "ones") ? 2 : 0;
	}
	spartan->material_count++;
	m->change_colour = texture_tags[i][_material_change_colour] != NONE;
	m->visor = strstr(name, "visor") != NULL;
	m->additive = method_option(cache, method, 7) == 1;
	m->blend_mode = (unsigned char)method_option(cache, method, 7);
	m->detail_scale[0] = m->detail_scale[1] = 1.0f;
	m->bump_scale[0] = m->bump_scale[1] = 1.0f;
	if (method_argument(cache, method, "detail_map", value))
		m->detail_scale[0] = value[0], m->detail_scale[1] = value[1];
	if (method_argument(cache, method, "bump_map", value))
		m->bump_scale[0] = value[0], m->bump_scale[1] = value[1];
	/* (the highlight: Halo 3's cook-torrance lobe in Halo 2's pass, its tint
	by the coefficient, its curve by the roughness) */
	option = method_option(cache, method, 4);
	if (option > 0 && method_option(cache, method, 3) > 0)
	{
		float roughness = 0.3f;

		/* (method_argument writes a value's four numbers: the coefficient is the first) */
		if (method_argument(cache, method, "specular_coefficient", value))
			coefficient = value[0];
		if (method_argument(cache, method, "specular_tint", value))
			memcpy(tint, value, sizeof(tint));
		m->specular_color = colour_packed(tint, 1.0f);
		m->specular_glancing_color = method_argument(cache, method, "fresnel_color", value) ? colour_packed(value, 1.0f) : m->specular_color;
		if (method_argument(cache, method, "roughness", value))
			roughness = value[0];
		m->specular_type = roughness < 0.22f ? 3 : roughness < 0.33f ? 1 : 2;
		m->specular_strength = coefficient > 1.0f ? 1.0f : coefficient;
		/* (the reflection: Halo 3's environment map's share, tinted) */
		if (method_option(cache, method, 5) > 0)
		{
			float contribution = 0.0f;

			if (method_argument(cache, method, "environment_map_specular_contribution", value))
				contribution = value[0];
			m->reflection = contribution * coefficient;
			m->reflection_glancing = contribution > 0.0f ? 1.0f : 0.0f;
			m->reflection_tint[0] = m->reflection_tint[1] = m->reflection_tint[2] = 1.0f;
			if (method_argument(cache, method, "env_tint_color", value))
				memcpy(m->reflection_tint, value, sizeof(m->reflection_tint));
		}
	}
	m->illum_color[0] = m->illum_color[1] = m->illum_color[2] = 1.0f;
	if (texture_tags[i][_material_illum] != NONE)
	{
		m->illuminated = TRUE;
		if (method_argument(cache, method, "self_illum_color", value))
			memcpy(m->illum_color, value, sizeof(m->illum_color));
		if (m->illum_only)
		{
			/* (its colour times its intensity; option 8, simple with alpha mask:
			times the map's alpha too - illum_alpha) */
			float intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			int c;

			method_argument(cache, method, "self_illum_intensity", intensity);
			for (c = 0; c < 3; c++)
				m->illum_color[c] *= intensity[0];
			m->specular_type = method_option(cache, method, 6) == 8;   /* (kept here: by its alpha) */
		}
	}
	return i;
}

/* a mesh's triangles added to the Spartan's parts by material */
/* (h3pc6) mesh_add of one part's index range alone (only_part, first,
count: an instance placement's subpart of the instance mesh), its
triangles turned over (flip: a mirrored placement) */
H3_ALIGN static boolean mesh_add_range(struct h3_spartan *spartan, struct buffer_wanted const *b, float const *bounds, short rigid,
	struct node_map const *maps, short map_count, struct h3_cache *cache, unsigned long parts, long part_count,
	short const *material_of, short slot, short choice, long only_part, long only_first, long only_count, boolean flip);

H3_ALIGN static boolean mesh_add(struct h3_spartan *spartan, struct buffer_wanted const *b, float const *bounds, short rigid,
	struct node_map const *maps, short map_count, struct h3_cache *cache, unsigned long parts, long part_count,
	short const *material_of, short slot, short choice)
{
	return mesh_add_range(spartan, b, bounds, rigid, maps, map_count, cache, parts, part_count, material_of, slot, choice, NONE, 0, 0, FALSE);
}

H3_ALIGN static boolean mesh_add_range(struct h3_spartan *spartan, struct buffer_wanted const *b, float const *bounds, short rigid,
	struct node_map const *maps, short map_count, struct h3_cache *cache, unsigned long parts, long part_count,
	short const *material_of, short slot, short choice, long only_part, long only_first, long only_count, boolean flip)
{
	struct h3_spartan_vertex *converted = malloc((unsigned long)b->vertex_count * sizeof(*converted));
	long *remap = malloc((unsigned long)b->vertex_count * sizeof(long));
	unsigned short const *strip = (unsigned short const *)b->indices;
	long strip_count = (long)(b->index_size / 2), v, p;

	if (!converted || !remap)
	{
		free(converted);
		free(remap);
		return FALSE;
	}
	for (v = 0; v < b->vertex_count; v++)
	{
		unsigned char const *in = b->vertices + (unsigned long)b->stride * (unsigned long)v;
		struct h3_spartan_vertex *o = &converted[v];
		float position[3], normal[3], tangent[3], binormal[3], moved[3] = { 0, 0, 0 }, n[3] = { 0, 0, 0 }, t[3] = { 0, 0, 0 }, bn[3] = { 0, 0, 0 };
		float weights[4] = { 1, 0, 0, 0 };
		int nodes[4] = { rigid, 0, 0, 0 }, count = 1, k, c;
		float best = 0.0f, second = 0.0f;
		short target_best = 0, target_second = 0;
		float target_weight[H3_SPARTAN_MAXIMUM_NODES];
		short touched[4];
		int touched_count = 0;

		for (k = 0; k < 3; k++)
		{
			position[k] = bounds[2 * k] + (float)(unsigned short)read16(in + 2 * k) / 65535.0f * (bounds[2 * k + 1] - bounds[2 * k]);
			normal[k] = (float)read16(in + 12 + 2 * k) / 32767.0f;
			tangent[k] = (float)read16(in + 20 + 2 * k) / 32767.0f;
			binormal[k] = (float)read16(in + 28 + 2 * k) / 32767.0f;
		}
		for (k = 0; k < 2; k++)
			o->uv[k] = bounds[6 + 2 * k] + (float)(unsigned short)read16(in + 8 + 2 * k) / 65535.0f * (bounds[6 + 2 * k + 1] - bounds[6 + 2 * k]);
		if (b->stride >= 44)
		{
			count = 0;
			for (k = 0; k < 4; k++)
			{
				if (in[40 + k])
				{
					nodes[count] = in[36 + k];
					weights[count] = (float)in[40 + k] / 255.0f;
					count++;
				}
			}
			if (!count)
				count = 1, nodes[0] = in[36], weights[0] = 1.0f;
		}
		memset(target_weight, 0, sizeof(target_weight));
		for (k = 0; k < count; k++)
		{
			struct node_map const *m;
			float r[3];

			if (nodes[k] < 0 || nodes[k] >= map_count)
				nodes[k] = 0;
			m = &maps[nodes[k]];
			rotate(m->rotation, position, r);
			for (c = 0; c < 3; c++)
				moved[c] += weights[k] * (r[c] + m->offset[c]);
			rotate(m->rotation, normal, r);
			for (c = 0; c < 3; c++)
				n[c] += weights[k] * r[c];
			rotate(m->rotation, tangent, r);
			for (c = 0; c < 3; c++)
				t[c] += weights[k] * r[c];
			rotate(m->rotation, binormal, r);
			for (c = 0; c < 3; c++)
				bn[c] += weights[k] * r[c];
			if (target_weight[m->target] == 0.0f && touched_count < 4)
				touched[touched_count++] = m->target;
			target_weight[m->target] += weights[k];
		}
		{
			float total = 0.0f;

			for (k = 0; k < touched_count; k++)
			{
				float w = target_weight[touched[k]];

				total += w;
				if (w > best)
					second = best, target_second = target_best, best = w, target_best = touched[k];
				else if (w > second)
					second = w, target_second = touched[k];
			}
			(void)total;
		}
		normalize(n);
		normalize(t);
		normalize(bn);
		memcpy(o->position, moved, sizeof(moved));
		memcpy(o->normal, n, sizeof(n));
		prt_vertex(b, v, t, bn);
		memcpy(o->tangent, t, sizeof(t));
		memcpy(o->binormal, bn, sizeof(bn));
		o->nodes[0] = (unsigned char)target_best;
		o->nodes[1] = (unsigned char)(second > 0.0f ? target_second : target_best);
		o->weight = best + second > 0.0f ? best / (best + second) : 1.0f;
		{
			float d = sqrtf(moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2]);

			if (d > spartan->radius)
				spartan->radius = d;
		}
	}
	for (p = 0; p < part_count; p++)
	{
		unsigned char const *e = h3_cache_at(cache, parts + MODE_PART_SIZE * (unsigned long)p, MODE_PART_SIZE);
		long first, count, k, added = 0, used = 0, parity;
		short material;
		struct h3_spartan_part *part;
		short q;
		unsigned short *triangles;
		struct h3_spartan_vertex *vertices;

		if (!e || (only_part != NONE && p != only_part))
			continue;
		material = material_of[p];
		/* (a subpart's triangles turn as the part's strip does: its parity
from the part's start) */
		parity = only_part != NONE ? (long)(only_first - (unsigned short)read16(e + 4)) & 1 : 0;
		first = only_part != NONE ? only_first : (unsigned short)read16(e + 4);
		count = only_part != NONE ? only_count : (unsigned short)read16(e + 6);
		if (material == NONE || first > strip_count || count > strip_count - first || count < 3)
			continue;
		for (q = 0, part = NULL; q < spartan->part_count; q++)
		{
			if (spartan->parts[q].material == material && spartan->parts[q].slot == slot && spartan->parts[q].choice == choice &&
				spartan->parts[q].triangle_count + count <= H3_SPARTAN_MAXIMUM_PART_TRIANGLES)
			{
				part = &spartan->parts[q];
			}
		}
		if (!part)
		{
			if (spartan->part_count >= H3_SPARTAN_MAXIMUM_PARTS || count > H3_SPARTAN_MAXIMUM_PART_TRIANGLES)
				continue;
			part = &spartan->parts[spartan->part_count++];
			memset(part, 0, sizeof(*part));
			part->material = material;
			part->slot = slot;
			part->choice = choice;
		}
		triangles = realloc(part->triangles, ((unsigned long)part->triangle_count + (unsigned long)count) * 3 * sizeof(unsigned short));
		vertices = realloc(part->vertices, ((unsigned long)part->vertex_count + (unsigned long)b->vertex_count) * sizeof(*vertices));
		if (!triangles || !vertices)
		{
			free(converted);
			free(remap);
			if (triangles)
				part->triangles = triangles;
			if (vertices)
				part->vertices = vertices;
			return FALSE;
		}
		part->triangles = triangles;
		part->vertices = vertices;
		for (v = 0; v < b->vertex_count; v++)
			remap[v] = NONE;
		for (k = 0; k + 2 < count; k++)
		{
			unsigned short a = strip[first + k], c = strip[first + k + 1], d = strip[first + k + 2];
			unsigned short corners[3];
			int q2;

			if (a == c || c == d || a == d || a >= b->vertex_count || c >= b->vertex_count || d >= b->vertex_count)
				continue;
			corners[0] = a;
			corners[1] = ((k + parity) & 1) != (flip != 0) ? d : c;
			corners[2] = ((k + parity) & 1) != (flip != 0) ? c : d;
			for (q2 = 0; q2 < 3; q2++)
			{
				if (remap[corners[q2]] == NONE)
				{
					if (part->vertex_count + used >= 0xFFFF)
					{
						free(converted);
						free(remap);
						return FALSE;
					}
					remap[corners[q2]] = part->vertex_count + used;
					part->vertices[part->vertex_count + used] = converted[corners[q2]];
					used++;
				}
				part->triangles[3 * (part->triangle_count + added) + q2] = (unsigned short)remap[corners[q2]];
			}
			added++;
		}
		part->vertex_count += used;
		part->triangle_count += added;
		spartan->triangles += added;
		spartan->vertices += used;
	}
	free(converted);
	free(remap);
	return TRUE;
}

/* the parts left with no triangle dropped (a part's strips all degenerate): a
strip of none has no triangle count to write */
H3_ALIGN static void empty_parts_drop(struct h3_spartan *spartan)
{
	short from, to = 0;

	for (from = 0; from < spartan->part_count; from++)
	{
		if (spartan->parts[from].triangle_count < 1 || spartan->parts[from].vertex_count < 1)
		{
			free(spartan->parts[from].vertices);
			free(spartan->parts[from].triangles);
			continue;
		}
		if (to != from)
			spartan->parts[to] = spartan->parts[from];
		to++;
	}
	spartan->part_count = to;
}

/* a catalog's name: a region's or a permutation's. It goes into a pack's recipe,
a line of text, and into a look's "a=b,c=d", so only what those can carry */
H3_ALIGN static boolean catalog_name_valid(char const *name)
{
	unsigned long i;

	for (i = 0; name[i]; i++)
	{
		char c = name[i];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return FALSE;
	}
	return i > 0;
}

/* ---------- its own idle

The graph (jmad) the model's own game plays, read as the model is. Its nodes at
0x14 (0x20 each: the name), its animations at 0x50 (0x88 each: the name, frames at
0x10, its resource group and member at 0x28), its groups at 0xF8 (0xC each: the
resource's datum at 4). A resource's root is its members' block (0x30 each: frames
at 8, flags' sizes at 0xC and 0xD, static block at 0x12, animated at 0x18, the
data's pointer at 0x28); the data as Halo 2's (h2_animation.h). Offsets read from
the retail maps: rifle idle's blocks and sizes add up to the byte */

enum
{
	JMAD_NODES = 0x14,
	JMAD_NODE_SIZE = 0x20,
	JMAD_ANIMATIONS = 0x50,
	JMAD_ANIMATION_SIZE = 0x88,
	JMAD_ANIMATION_FRAMES = 0x10,
	JMAD_ANIMATION_GROUP = 0x28,
	JMAD_GROUPS = 0xF8,
	JMAD_GROUP_SIZE = 0xC,
	JMAD_MEMBER_SIZE = 0x30,
	JMAD_MAXIMUM_FRAMES = 512,
	JMAD_MAXIMUM_BYTES = 1024 * 1024,
};

/* the idle's data wanted: read with the model's */
struct idle_wanted
{
	struct h3_resource resource;
	long jmad_nodes;
	unsigned long nodes;
	long frames;
	unsigned long static_size, animated_size, static_flags, animated_flags, size;
	unsigned char *data;
};

H3_ALIGN static void idle_plan(struct h3_cache *cache, short model, char const *name, struct idle_wanted *idle, struct h3_page_request *requests,
	long *request_count)
{
	static char const *const graphs[NUMBER_OF_H3_MODELS] = { "objects\\characters\\masterchief\\masterchief", "objects\\characters\\elite\\elite" };
	/* (a multiplayer map's Elite's graph has none of its own: they are in the
	one a player's Elite plays) */
	static char const *const player_graphs[NUMBER_OF_H3_MODELS] = { NULL, "objects\\characters\\dervish\\dervish" };
	long tag = h3_cache_find_tag(cache, 'jmad', graphs[model]), count = 0, group_count = 0, i, group, member, members_count;
	unsigned long animations = 0, groups = 0, members, target, kind;
	struct h3_cache_tag t;
	unsigned char const *m;

	if (player_graphs[model] && (tag == NONE || !h3_cache_tag_get(cache, tag, &t) ||
		!h3_cache_block(cache, t.address + JMAD_ANIMATIONS, JMAD_ANIMATION_SIZE, &count, &animations) || count < 1))
	{
		tag = h3_cache_find_tag(cache, 'jmad', player_graphs[model]);
	}
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) ||
		!h3_cache_block(cache, t.address + JMAD_NODES, JMAD_NODE_SIZE, &idle->jmad_nodes, &idle->nodes) ||
		!h3_cache_block(cache, t.address + JMAD_ANIMATIONS, JMAD_ANIMATION_SIZE, &count, &animations) ||
		!h3_cache_block(cache, t.address + JMAD_GROUPS, JMAD_GROUP_SIZE, &group_count, &groups) ||
		idle->jmad_nodes < 1 || idle->jmad_nodes > H2_ANIMATION_MAXIMUM_NODES)
	{
		return;
	}
	for (i = 0; i < count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, animations + JMAD_ANIMATION_SIZE * (unsigned long)i)), name))
			break;
	}
	if (i == count)
		return;
	idle->frames = (unsigned short)h3_cache_read16(cache, animations + JMAD_ANIMATION_SIZE * (unsigned long)i + JMAD_ANIMATION_FRAMES);
	group = h3_cache_read16(cache, animations + JMAD_ANIMATION_SIZE * (unsigned long)i + JMAD_ANIMATION_GROUP);
	member = h3_cache_read16(cache, animations + JMAD_ANIMATION_SIZE * (unsigned long)i + JMAD_ANIMATION_GROUP + 2);
	if (idle->frames < 1 || idle->frames > JMAD_MAXIMUM_FRAMES || group < 0 || group >= group_count ||
		!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, groups + JMAD_GROUP_SIZE * (unsigned long)group + 4) & 0xFFFF), &idle->resource))
	{
		return;
	}
	members_count = (long)h3_resource_read32(&idle->resource, idle->resource.root);
	if (member < 0 || member >= members_count || !h3_resource_pointer(&idle->resource, idle->resource.root + 4, &kind, &members) || kind != 2 ||
		members + JMAD_MEMBER_SIZE * ((unsigned long)member + 1) > idle->resource.control_size)
	{
		return;
	}
	m = idle->resource.control + members + JMAD_MEMBER_SIZE * (unsigned long)member;
	idle->static_flags = m[0xC];
	idle->animated_flags = m[0xD];
	idle->static_size = (unsigned short)read16(m + 0x12);
	idle->animated_size = read32(m + 0x18);
	idle->size = idle->static_size + idle->animated_size + idle->static_flags + idle->animated_flags;
	if ((long)(unsigned short)read16(m + 8) != idle->frames || idle->size > JMAD_MAXIMUM_BYTES || read32(m + 0x1C) < idle->size ||
		!h3_resource_pointer(&idle->resource, members + JMAD_MEMBER_SIZE * (unsigned long)member + 0x28, &kind, &target) ||
		kind != 4 || idle->resource.page[0] == NONE || *request_count >= MAXIMUM_REQUESTS || !(idle->data = malloc(idle->size)))
	{
		return;
	}
	memset(&requests[*request_count], 0, sizeof(requests[0]));
	requests[*request_count].page = idle->resource.page[0];
	requests[*request_count].offset = idle->resource.offset[0] + target;
	requests[*request_count].size = idle->size;
	requests[*request_count].out = idle->data;
	(*request_count)++;
}

/* a x b: b first */
H3_ALIGN static void quaternion_multiply(float const *a, float const *b, float *out)
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];

	out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

/* q v q^-1 */
H3_ALIGN static void quaternion_rotate(float const *q, float const *v, float *out)
{
	float t[3], x, y, z;

	t[0] = 2.0f * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2.0f * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2.0f * (q[0] * v[1] - q[1] * v[0]);
	x = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
	y = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
	z = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
	out[0] = x, out[1] = y, out[2] = z;
}

/* a graph node's rest: the model's own node of that name; its key */
H3_ALIGN static boolean idle_node_rest(struct h3_cache *cache, struct idle_wanted const *idle, long n, unsigned long model_nodes, long model_node_count,
	struct h2_animation_pose *rest, char *key, unsigned long key_size)
{
	long i;

	memset(rest, 0, sizeof(*rest));
	rest->rotation[3] = 1.0f;
	rest->scale = 1.0f;
	node_key(h3_cache_string(cache, h3_cache_read32(cache, idle->nodes + JMAD_NODE_SIZE * (unsigned long)n)), key, key_size);
	for (i = 0; i < model_node_count; i++)
	{
		unsigned char const *node = h3_cache_at(cache, model_nodes + MODE_NODE_SIZE * (unsigned long)i, MODE_NODE_SIZE);
		char other[40];

		if (!node)
			return FALSE;
		node_key(h3_cache_string(cache, read32(node)), other, sizeof(other));
		if (!strcmp(key, other))
		{
			int c;

			for (c = 0; c < 3; c++)
				rest->translation[c] = readf(node + 0xC + 4 * c);
			for (c = 0; c < 4; c++)
				rest->rotation[c] = readf(node + 0x18 + 4 * c);
		}
	}
	return TRUE;
}

/* the model's nodes the skeleton has no such node of - fingers, on Halo CE's or
Halo 2's bones - held as the idle's first frame holds them: each is drawn on the
ancestor the skeleton has (the map's target), at the place the idle gives it from
there: a hand closed on a weapon, not Halo 3's default open hand.
x(hand) = Q (Ri v + pi) + t, Q and t the idle's way from the ancestor to the node */
H3_ALIGN static void fingers_held(struct h3_cache *cache, struct h3_spartan_skeleton const *skeleton, unsigned long model_nodes, long model_node_count,
	struct idle_wanted const *idle, struct node_map *maps)
{
	long count = idle->jmad_nodes, n, i;
	struct h2_animation_pose *poses = malloc((unsigned long)count * (unsigned long)idle->frames * sizeof(*poses));
	unsigned char *sets = calloc((unsigned long)count + 1, 1);
	struct h2_animation_pose world[H2_ANIMATION_MAXIMUM_NODES];
	char keys[H2_ANIMATION_MAXIMUM_NODES][40];

	if (!poses || !sets)
		goto done;
	for (n = 0; n < count; n++)
	{
		long f;

		if (!idle_node_rest(cache, idle, n, model_nodes, model_node_count, &poses[n], keys[n], sizeof(keys[n])))
			goto done;
		for (f = 1; f < idle->frames; f++)
			poses[f * count + n] = poses[n];
	}
	if (!h2_animation_blocks_decode(poses, sets, (short)count, (short)idle->frames, idle->data, idle->static_size, idle->animated_size,
		idle->static_flags, idle->animated_flags))
	{
		goto done;
	}
	for (n = 0; n < count; n++)
	{
		unsigned char const *node = h3_cache_at(cache, idle->nodes + JMAD_NODE_SIZE * (unsigned long)n, JMAD_NODE_SIZE);
		short parent = node ? read16(node + 8) : NONE;
		int c;

		/* (this engine's convention: idle_make's) */
		for (c = 0; c < 3; c++)
			poses[n].rotation[c] = -poses[n].rotation[c];
		world[n] = poses[n];
		if (parent >= 0 && parent < n)
		{
			float moved[3];

			quaternion_multiply(world[parent].rotation, poses[n].rotation, world[n].rotation);
			quaternion_rotate(world[parent].rotation, poses[n].translation, moved);
			for (c = 0; c < 3; c++)
				world[n].translation[c] = world[parent].translation[c] + moved[c];
		}
	}
	for (i = 0; i < model_node_count; i++)
	{
		unsigned char const *node = h3_cache_at(cache, model_nodes + MODE_NODE_SIZE * (unsigned long)i, MODE_NODE_SIZE);
		char key[40], other[40];
		long own = NONE, carrier = NONE;
		float inverse[13];

		if (!node)
			break;
		node_key(h3_cache_string(cache, read32(node)), key, sizeof(key));
		node_key(skeleton->names[maps[i].target], other, sizeof(other));
		if (!strcmp(key, other))
			continue;
		for (n = 0; n < count; n++)
		{
			if (!strcmp(keys[n], key))
				own = n;
			if (!strcmp(keys[n], other))
				carrier = n;
		}
		if (own == NONE || carrier == NONE)
			continue;
		for (n = 0; n < 13; n++)
			inverse[n] = readf(node + 0x28 + 4 * n);
		{
			float conjugate[4] = { -world[carrier].rotation[0], -world[carrier].rotation[1], -world[carrier].rotation[2], world[carrier].rotation[3] };
			float q[4], t[3], offset[3], rh[9], ph[3], ri[9], pi[3];
			int c, k;

			quaternion_multiply(conjugate, world[own].rotation, q);
			for (c = 0; c < 3; c++)
				offset[c] = world[own].translation[c] - world[carrier].translation[c];
			quaternion_rotate(conjugate, offset, t);
			matrix_columns(inverse, ri, pi);
			quaternion_rotate(q, pi, ph);
			for (c = 0; c < 3; c++)
				ph[c] += t[c];
			/* (Q Ri: Q on each column) */
			for (c = 0; c < 3; c++)
			{
				float column[3] = { ri[c], ri[3 + c], ri[6 + c] }, turned[3];

				quaternion_rotate(q, column, turned);
				for (k = 0; k < 3; k++)
					rh[3 * k + c] = turned[k];
			}
			node_map_make_from(rh, ph, skeleton->inverse[maps[i].target], maps[i].target, &maps[i]);
		}
	}
done:
	free(poses);
	free(sets);
}

/* the idle read made poses of the skeleton's nodes: by name, each of them; a node
it has no such place for stays out (idle_node_set) */
H3_ALIGN static void idle_make(struct h3_cache *cache, struct h3_spartan *spartan, struct h3_spartan_skeleton const *skeleton, boolean own,
	unsigned long model_nodes, long model_node_count, struct idle_wanted const *idle, struct idle_wanted const *aim)
{
	long count = idle->jmad_nodes, frames = idle->frames, n, f;
	struct h2_animation_pose *poses = malloc((unsigned long)count * (unsigned long)frames * sizeof(*poses));
	struct h2_animation_pose *out = malloc((unsigned long)skeleton->node_count * (unsigned long)frames * sizeof(*out));
	unsigned char *sets = calloc((unsigned long)count + 1, 1);
	long target[H2_ANIMATION_MAXIMUM_NODES];

	if (!poses || !out || !sets)
		goto done;
	/* (its rest: the model's own node of that name) */
	for (n = 0; n < count; n++)
	{
		char key[40], other[40];
		struct h2_animation_pose rest;
		short s;

		if (!idle_node_rest(cache, idle, n, model_nodes, model_node_count, &rest, key, sizeof(key)))
			goto done;
		for (f = 0; f < frames; f++)
			poses[f * count + n] = rest;
		target[n] = NONE;
		for (s = 0; s < skeleton->node_count; s++)
		{
			node_key(skeleton->names[s], other, sizeof(other));
			if (!strcmp(key, other))
				target[n] = s;
		}
	}
	if (!h2_animation_blocks_decode(poses, sets, (short)count, (short)frames, idle->data, idle->static_size, idle->animated_size,
		idle->static_flags, idle->animated_flags))
	{
		platform_log("h3 spartan: its idle is not as expected");
		goto done;
	}
	/* (the idle aims straight ahead, its rifle at its eye. As the menus' other
	characters - menu_scene_objects.c's MENU_SCENE_AIM_DOWN -, a calm stance: part of
	the way to the aim overlay's lowest, its frame 1 of its nine, frame 4 level; base
	x change. The Elite's idle stands calm as it is) */
	if (!own && aim->data && aim->jmad_nodes == count)
	{
		struct h2_animation_pose *change = calloc((unsigned long)count * (unsigned long)aim->frames, sizeof(*change));
		unsigned char *aim_sets = calloc((unsigned long)count + 1, 1);
		long at = 1;

		for (n = 0; change && n < count * aim->frames; n++)
		{
			change[n].rotation[3] = 1.0f;
			change[n].scale = 1.0f;
		}
		if (change && aim_sets && at < aim->frames && h2_animation_blocks_decode(change, aim_sets, (short)count, (short)aim->frames, aim->data, aim->static_size,
			aim->animated_size, aim->static_flags, aim->animated_flags))
		{
			for (f = 0; f < frames; f++)
			{
				for (n = 0; n < count; n++)
				{
					struct h2_animation_pose *pose = &poses[f * count + n];
					struct h2_animation_pose const *by = &change[at * count + n];
					float part[4], length = 0.0f;
					int c;

					for (c = 0; c < 4; c++)
					{
						/* (the short way from no change, whichever sign it has) */
						part[c] = (by->rotation[3] < 0.0f ? -by->rotation[c] : by->rotation[c]) * IDLE_AIM_DOWN + (c == 3 ? 1.0f - IDLE_AIM_DOWN : 0.0f);
						length += part[c] * part[c];
					}
					length = (float)sqrt(length);
					for (c = 0; c < 4 && length > 0.0f; c++)
						part[c] /= length;
					quaternion_multiply(pose->rotation, part, pose->rotation);
					for (c = 0; c < 3; c++)
						pose->translation[c] += by->translation[c] * IDLE_AIM_DOWN;
				}
			}
		}
		free(change);
		free(aim_sets);
	}
	/* (this engine's convention; and the skeleton's parents are not always Halo 3's
	- a cyborg's clavicles hang from its neck, not its spine -: each node's place in
	the model worked out, then under its parent there) */
	for (n = 0; n < count * frames; n++)
	{
		int c;

		for (c = 0; c < 3; c++)
		{
			poses[n].rotation[c] = -poses[n].rotation[c];
			poses[n].translation[c] *= own ? OWN_SCALE : 1.0f;
		}
	}
	for (f = 0; f < frames; f++)
	{
		struct h2_animation_pose *frame = &poses[f * count];
		struct h2_animation_pose *to = &out[f * skeleton->node_count];
		struct h2_animation_pose world[H2_ANIMATION_MAXIMUM_NODES], placed[H3_SPARTAN_MAXIMUM_NODES];
		boolean have[H3_SPARTAN_MAXIMUM_NODES];

		memset(have, 0, sizeof(have));
		for (n = 0; n < count; n++)
		{
			unsigned char const *node = h3_cache_at(cache, idle->nodes + JMAD_NODE_SIZE * (unsigned long)n, JMAD_NODE_SIZE);
			short parent = node ? read16(node + 8) : NONE;

			world[n] = frame[n];
			if (parent >= 0 && parent < n)
			{
				float moved[3];
				int c;

				quaternion_multiply(world[parent].rotation, frame[n].rotation, world[n].rotation);
				quaternion_rotate(world[parent].rotation, frame[n].translation, moved);
				for (c = 0; c < 3; c++)
					world[n].translation[c] = world[parent].translation[c] + moved[c];
			}
			if (target[n] != NONE)
			{
				placed[target[n]] = world[n];
				have[target[n]] = TRUE;
			}
		}
		for (n = 0; n < skeleton->node_count; n++)
		{
			short parent = skeleton->parents[n];

			if (!have[n])
				continue;
			spartan->idle_node_set[n] = TRUE;
			to[n] = placed[n];
			if (parent >= 0 && parent < skeleton->node_count && have[parent])
			{
				float inverse[4] = { -placed[parent].rotation[0], -placed[parent].rotation[1], -placed[parent].rotation[2], placed[parent].rotation[3] };
				float offset[3];
				int c;

				for (c = 0; c < 3; c++)
					offset[c] = placed[n].translation[c] - placed[parent].translation[c];
				quaternion_multiply(inverse, placed[n].rotation, to[n].rotation);
				quaternion_rotate(inverse, offset, to[n].translation);
			}
		}
	}
	spartan->idle_frames = (short)frames;
	spartan->idle_poses = out;
	out = NULL;
done:
	free(poses);
	free(out);
	free(sets);
}

/* where its weapon goes in the preview: its right hand's marker group (at 0x3C,
0x10 each: the name, its markers; a marker's node at 2, then position, rotation) */
H3_ALIGN static void hand_read(struct h3_cache *cache, struct h3_spartan *spartan, unsigned long mode, boolean own, struct node_map const *maps,
	long node_count)
{
	long count = 0, i, markers_count = 0;
	unsigned long groups = 0, markers = 0;

	if (!h3_cache_block(cache, mode + 0x3C, 0x10, &count, &groups))
		return;
	for (i = 0; i < count; i++)
	{
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, groups + 0x10 * (unsigned long)i));

		if ((!strcmp(name, "right_hand") || !strcmp(name, "right_hand_elite")) &&
			h3_cache_block(cache, groups + 0x10 * (unsigned long)i + 4, 0x24, &markers_count, &markers) && markers_count > 0)
		{
			unsigned char const *m = h3_cache_at(cache, markers, 0x24);
			int c;

			if (!m)
				return;
			if (m[2] >= node_count)
				return;
			spartan->hand_node = maps[m[2]].target;
			for (c = 0; c < 3; c++)
				spartan->hand_translation[c] = readf(m + 4 + 4 * c) * (own ? OWN_SCALE : 1.0f);
			for (c = 0; c < 4; c++)
				spartan->hand_rotation[c] = c < 3 ? -readf(m + 16 + 4 * c) : readf(m + 16 + 4 * c);
		}
	}
}

/* classic Halo 3's multiplayer armour, by permutation name; each model's own
"base" is the rows' DEFAULT. From the mp_ selections of the customized characters
of Halo 3's multiplayer_globals tag (H3EK): helmets CQB to Security, shoulders,
chests with Katana and Bungie; the Elite's four sets. MCC's additions in the same
models - legacy_ (the same armour cut for the old one-piece body), el_, belos_,
blackguard_, drengr_, raven_, spi, xbox - are left out. That tag's mp_chest_security
has no mesh in the model, so no row */
H3_ALIGN static boolean classic_permutation(char const *name)
{
	static char const *const classic[] =
	{
		"mp_cqb", "mp_eod", "mp_eva", "mp_hayabusa", "mp_mark_v", "mp_odst", "mp_recon", "mp_rogue", "mp_scout", "mp_security",
		"mp_katana", "mp_bungie",
		"mp_blades", "mp_predator", "mp_raptor", "mp_scythe",
	};
	unsigned long i;

	for (i = 0; i < sizeof(classic) / sizeof(classic[0]); i++)
	{
		if (!strcmp(classic[i], name))
			return TRUE;
	}
	return FALSE;
}

/* whether a permutation is a choice of the catalog's */
/* (a level's own map's model, h3_spartan_read_from: every permutation with a mesh is the game's own) */
static __thread boolean catalog_every;

H3_ALIGN static boolean catalog_offers(char const *name, short first_mesh)
{
	return permutation_real(name, first_mesh) && strlen(name) < H3_CATALOG_NAME_SIZE && catalog_name_valid(name) &&
		strcmp(name, "base") && (catalog_every ? !strncmp(name, "mp_", 3) : classic_permutation(name));
}

/* ---------- public code */

H3_ALIGN boolean h3_spartan_maps_directory(char *out, unsigned long out_size)
{
	/* (the content folder as the game names it: the port's fopen knows it) */
	if (!platform_mcc_root(NULL, 0))
		return FALSE;
	return snprintf(out, out_size, "d:\\mcc\\halo3\\maps\\") < (int)out_size;
}

H3_ALIGN boolean h3_spartan_offered(void)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return FALSE;
#else
	static int offered = -1;

	if (h3_level_vita_make())
		return FALSE;
	if (offered < 0)
	{
		char const *setting = getenv("HALO_H3_MODELS");
		char directory[1100], path[1200];
		FILE *file;

		offered = 0;
		if (!(setting && !strcmp(setting, "0")) && h3_spartan_maps_directory(directory, sizeof(directory)))
		{
			snprintf(path, sizeof(path), "%sshared.map", directory);
			file = fopen(path, "rb");
			if (file)
			{
				unsigned long i;
				static char const *const maps[] = H3_SPARTAN_MAPS;

				fclose(file);
				for (i = 0; i < sizeof(maps) / sizeof(maps[0]) && !offered; i++)
				{
					snprintf(path, sizeof(path), "%s%s.map", directory, maps[i]);
					file = fopen(path, "rb");
					if (file)
					{
						fclose(file);
						offered = 1;
					}
				}
			}
		}
		platform_log("h3 spartan: %s", offered ? "offered (the content folder has Halo 3's maps)" : "not offered");
	}
	return offered ? TRUE : FALSE;
#endif
}

/* whether a read is to stop (said in why) */
H3_ALIGN static boolean read_stopped(struct h3_cache_read_control const *control, char *why, long why_size)
{
	if (!control || !control->cancel || !*control->cancel)
		return FALSE;
	why_set(why, why_size, "it was stopped%s", NULL);
	return TRUE;
}

/* a render model (the tag at index tag of cache) read and rebound to skeleton:
the Spartan or the Elite (biped: the look's armour, its idle and hands read
with it - h3_spartan_read), or any other model on its own bones (h3_model_read:
a weapon's, its first-person arms' - no idle, a region's permutation the look
names, else "base", else its first with a mesh). The cache stays the caller's */
H3_ALIGN static struct h3_spartan *model_read(struct h3_cache *cache, long tag, struct h3_spartan_skeleton const *skeleton, char const *look,
	boolean biped, struct h3_cache_read_control const *control, char *why, long why_size)
{
	struct h3_spartan *spartan = NULL;
	struct h3_resource geometry;
	struct h3_resource *image_resources = NULL;
	long image_resource_count = 0;
	struct h3_cache_tag mode;
	struct node_map maps[MAXIMUM_H3_NODES];
	struct buffer_wanted buffers[MAXIMUM_MESHES];
	short mesh_slots[MAXIMUM_MESHES], mesh_choices[MAXIMUM_MESHES];
	unsigned long mesh_addresses[MAXIMUM_MESHES], meshes = 0, nodes = 0, regions = 0, materials = 0, compression = 0;
	long mesh_count = 0, node_count = 0, region_count = 0, material_count = 0, compression_count = 0;
	struct h3_page_request *requests = NULL;
	long request_count = 0;
	struct image_wanted *images = NULL;
	long methods[H3_SPARTAN_MAXIMUM_MATERIALS], texture_tags[H3_SPARTAN_MAXIMUM_MATERIALS][MATERIAL_TEXTURES];
	short material_images[H3_SPARTAN_MAXIMUM_MATERIALS][MATERIAL_TEXTURES];
	short *part_materials[MAXIMUM_MESHES];
	long image_count = 0;
	short digit_images[10] = { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE }, digit_material = NONE;
	short compass_images[8] = { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE }, compass_material = NONE;
	float bounds[10];
	long i, j, wanted = 0;
	boolean ok = FALSE;

	model_read_blank = blank_wanted();
	char log_look[256] = "";
	int log_length = 0;
	char flag_text[8];
	boolean own = biped && look_value(look, "own", flag_text, sizeof(flag_text));
	boolean armoury = biped && look_value(look, "armoury", flag_text, sizeof(flag_text));
	struct idle_wanted idle, aim;
	short slot_count = 1, slot_choices[H3_SPARTAN_MAXIMUM_SLOTS];
	unsigned long instance_masks[2] = { 0, 0 };
	long instance_entry = NONE;
	unsigned long long started = vita_host_time_us(), times[3] = { 0, 0, 0 };

	memset(&geometry, 0, sizeof(geometry));
	memset(&idle, 0, sizeof(idle));
	memset(&aim, 0, sizeof(aim));
	memset(buffers, 0, sizeof(buffers));
	memset(part_materials, 0, sizeof(part_materials));
	if (!cache)
		return NULL;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &mode) || mode.group_tag != 'mode' ||
		!h3_cache_block(cache, mode.address + MODE_NODES, MODE_NODE_SIZE, &node_count, &nodes) || node_count < 1 || node_count > MAXIMUM_H3_NODES ||
		!h3_cache_block(cache, mode.address + MODE_REGIONS, MODE_REGION_SIZE, &region_count, &regions) || region_count < 1 ||
		!h3_cache_block(cache, mode.address + MODE_MATERIALS, MODE_MATERIAL_SIZE, &material_count, &materials) ||
		!h3_cache_block(cache, mode.address + MODE_MESHES, MODE_MESH_SIZE, &mesh_count, &meshes) ||
		!h3_cache_block(cache, mode.address + MODE_COMPRESSION, MODE_COMPRESSION_SIZE, &compression_count, &compression) || compression_count < 1 ||
		!h3_cache_read(cache, compression + 4, sizeof(bounds), bounds))
	{
		why_set(why, why_size, "Halo 3's Spartan's model is not as expected%s", NULL);
		goto done;
	}
	memset(material_images, 0xFF, sizeof(material_images));
	spartan = malloc(sizeof(*spartan));
	requests = malloc(MAXIMUM_REQUESTS * sizeof(*requests));
	images = malloc(H3_SPARTAN_MAXIMUM_BITMAPS * sizeof(*images));
	image_resources = malloc(H3_SPARTAN_MAXIMUM_BITMAPS * sizeof(*image_resources));
	if (!spartan || !requests || !images || !image_resources)
	{
		why_set(why, why_size, "out of memory%s", NULL);
		goto done;
	}
	memset(spartan, 0, sizeof(*spartan));
	memset(spartan->digit_bitmaps, 0xFF, sizeof(spartan->digit_bitmaps));
	memset(spartan->compass_bitmaps, 0xFF, sizeof(spartan->compass_bitmaps));
	memset(requests, 0, MAXIMUM_REQUESTS * sizeof(*requests));
	memset(images, 0, H3_SPARTAN_MAXIMUM_BITMAPS * sizeof(*images));
	/* the nodes rebound: by name, else the nearest ancestor the skeleton has */
	for (i = 0; i < node_count; i++)
	{
		unsigned char node[MODE_NODE_SIZE];
		char key[40], other[40];
		char const *name;
		float inverse[13];
		short target = NONE;
		short s, parent;
		long up = i;
		short walked = 0;

		do
		{
			if (!h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)up, MODE_NODE_SIZE, node))
				goto done;
			name = h3_cache_string(cache, read32(node));
			parent = read16(node + 4);
			node_key(name, key, sizeof(key));
			for (s = 0; s < skeleton->node_count; s++)
			{
				node_key(skeleton->names[s], other, sizeof(other));
				if (!strcmp(key, other))
					target = s;
			}
			up = parent;
			walked++;
		} while (target == NONE && up >= 0 && up < node_count && walked < 32);
		if (target == NONE)
			target = 0;
		/* (the node's own inverse: its rotation about its own bind) */
		if (!h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)i + 0x28, sizeof(inverse), inverse))
			goto done;
		/* (a finger on the hand: moved as the hand moves) */
		{
			float hand[13];
			long source = i;
			short steps;

			for (steps = 0; steps < 32; steps++)
			{
				unsigned char walk[MODE_NODE_SIZE];

				if (!h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)source, MODE_NODE_SIZE, walk))
					goto done;
				node_key(h3_cache_string(cache, read32(walk)), key, sizeof(key));
				node_key(skeleton->names[target], other, sizeof(other));
				if (!strcmp(key, other))
				{
					memcpy(hand, walk + 0x28, sizeof(hand));
					{
						int f;

						for (f = 0; f < 13; f++)
							inverse[f] = readf(&hand[f]);
					}
					break;
				}
				source = read16(walk + 4);
				if (source < 0 || source >= node_count)
					break;
			}
		}
		if (getenv("HALO_H3_DEBUG"))
		{
			unsigned char own[MODE_NODE_SIZE];

			if (h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)i, MODE_NODE_SIZE, own))
				platform_log("h3 spartan: node %s: %s", h3_cache_string(cache, read32(own)), skeleton->names[target]);
		}
		node_map_make(inverse, skeleton->inverse[target], target, &maps[i]);
		/* (its own bones: nothing moved, all of it the preview's size) */
		if (own)
		{
			memset(maps[i].rotation, 0, sizeof(maps[i].rotation));
			memset(maps[i].offset, 0, sizeof(maps[i].offset));
			maps[i].rotation[0] = maps[i].rotation[4] = maps[i].rotation[8] = OWN_SCALE;
			/* (a finger past what the renderer skins, rasterizer.h's 44: on the
			ancestor it can) */
			for (up = i, walked = 0; up >= OWN_SKINNED_NODES && skeleton->parents[up] >= 0 && walked < 32; up = skeleton->parents[up], walked++);
			maps[i].target = (short)(up < OWN_SKINNED_NODES ? up : 0);
		}
	}
	/* the meshes of the look */
	for (i = 0; i < region_count; i++)
	{
		unsigned long region = regions + MODE_REGION_SIZE * (unsigned long)i, permutations;
		long permutation_count, chosen = NONE, k;
		short count, first;
		char name[48], wanted_name[48];

		snprintf(name, sizeof(name), "%s", h3_cache_string(cache, h3_cache_read32(cache, region)));
		boolean named = look_value(look, name, wanted_name, sizeof(wanted_name));

		short slot = 0, choice = 0;

		if (!h3_cache_block(cache, region + 4, MODE_PERMUTATION_SIZE, &permutation_count, &permutations))
			continue;
		/* (an armoury's region with choices: a slot of its own, each of them there
		beside the model's own) */
		if (armoury && catalog_name_valid(name) && strlen(name) < H3_CATALOG_NAME_SIZE)
		{
			for (j = 0; j < permutation_count; j++)
			{
				unsigned char const *p = h3_cache_at(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)j, MODE_PERMUTATION_SIZE);

				if (!p || !catalog_offers(h3_cache_string(cache, read32(p)), read16(p + 4)))
					continue;
				if (!slot)
				{
					if (slot_count >= H3_SPARTAN_MAXIMUM_SLOTS)
					{
						why_set(why, why_size, "Halo 3's model has more regions of armour than an object%s", NULL);
						goto done;
					}
					slot = slot_count++;
				}
				choice++;
				for (count = read16(p + 6), first = read16(p + 4), k = 0; first >= 0 && k < count && wanted < MAXIMUM_MESHES; k++)
				{
					if (first + k < mesh_count)
					{
						mesh_slots[wanted] = slot;
						mesh_choices[wanted] = choice;
						mesh_addresses[wanted++] = meshes + MODE_MESH_SIZE * (unsigned long)(first + k);
					}
				}
			}
			if (slot)
				slot_choices[slot] = (short)(choice + 1);
		}
		/* (what the look names, else "base" - which has no mesh where a shared
		region draws it: the Elite's chest) */
		for (j = 0; j < permutation_count; j++)
		{
			unsigned char const *p = h3_cache_at(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)j, MODE_PERMUTATION_SIZE);
			char const *text = p ? h3_cache_string(cache, read32(p)) : "";
			short first = p ? read16(p + 4) : NONE;

			if (!permutation_real(text, first))
				continue;
			if (named && !strcmp(text, wanted_name))
			{
				chosen = j;
				break;
			}
			if (!strcmp(text, "base"))
				chosen = j;
			/* (another model - a weapon's "standard" -: its first with a mesh
			where it has no "base"; the biped's shared regions keep none) */
			if (!biped && chosen == NONE && !named)
				chosen = j;
		}
		if (chosen == NONE)
			continue;
		snprintf(wanted_name, sizeof(wanted_name), "%s", h3_cache_string(cache,
			h3_cache_read32(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)chosen)));
		{
			unsigned char const *p = h3_cache_at(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)chosen, MODE_PERMUTATION_SIZE);
			short first = p ? read16(p + 4) : NONE, count = p ? read16(p + 6) : 0;

			log_length += snprintf(log_look + log_length, sizeof(log_look) - (size_t)log_length, "%s=%s ", name, wanted_name);
			if (log_length >= (int)sizeof(log_look) - 1)
				log_length = (int)sizeof(log_look) - 1;
			for (j = 0; first >= 0 && j < count && wanted < MAXIMUM_MESHES; j++)
			{
				if (first + j < mesh_count)
				{
					mesh_slots[wanted] = slot;
					mesh_choices[wanted] = 0;
					mesh_addresses[wanted++] = meshes + MODE_MESH_SIZE * (unsigned long)(first + j);
				}
			}
		}
	}
	/* (h3pc6) the instance placements the look names ("instances=LOW:HIGH",
the placements' bits, h3_characters.c's from the variant's instance
group: a Brute's armor pieces): the render model's instance mesh (0x1C),
each placement (0x20, 0x3C each: name, node 4, scale 8, forward 0xC, left
0x18, up 0x24, position 0x30) drawing its subpart of that mesh (the
mesh's subparts 0xC, 8 each: index start, count, part) on its node */
	{
		char text[48];
		long instance_mesh = (long)h3_cache_read32(cache, mode.address + 0x1C);

		if (look_value(look, "instances", text, sizeof(text)) && sscanf(text, "%lx:%lx", &instance_masks[0], &instance_masks[1]) == 2 &&
			(instance_masks[0] || instance_masks[1]) && instance_mesh >= 0 && instance_mesh < mesh_count && wanted < MAXIMUM_MESHES)
		{
			char slot_text[8];

			mesh_slots[wanted] = look_value(look, "instances_slot", slot_text, sizeof(slot_text)) ? (short)atoi(slot_text) : 0;
			mesh_choices[wanted] = 0;
			instance_entry = wanted;
			mesh_addresses[wanted++] = meshes + MODE_MESH_SIZE * (unsigned long)instance_mesh;
			log_length += snprintf(log_look + log_length, sizeof(log_look) - (size_t)log_length, "instances=%08lx:%08lx ",
				instance_masks[0], instance_masks[1]);
			if (log_length >= (int)sizeof(log_look) - 1)
				log_length = (int)sizeof(log_look) - 1;
		}
	}
	platform_log("h3 spartan: %s: %s(%ld meshes)", h3_cache_name(cache), log_look, wanted);
	if (!wanted)
	{
		why_set(why, why_size, "the look has no meshes%s", NULL);
		goto done;
	}
	if (!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, mode.address + MODE_RESOURCE) & 0xFFFF), &geometry))
	{
		why_set(why, why_size, "the Spartan's geometry resource cannot be read%s", NULL);
		goto done;
	}
	for (i = 0; i < wanted; i++)
	{
		unsigned char mesh[MODE_MESH_SIZE];
		long part_count;
		unsigned long parts;

		if (!h3_cache_read(cache, mesh_addresses[i], MODE_MESH_SIZE, mesh) ||
			!h3_cache_block(cache, mesh_addresses[i], MODE_PART_SIZE, &part_count, &parts) ||
			!buffer_find(&geometry, read16(mesh + 0x18), read16(mesh + 0x28), &buffers[i]))
		{
			why_set(why, why_size, "a mesh of the Spartan cannot be read%s", NULL);
			goto done;
		}
		/* (a deferred read: the meshes' requests counted, as they are among
		the read's, and dropped before it - nothing held for them) */
		buffers[i].vertices = model_read_deferred ? NULL : malloc(buffers[i].vertex_size);
		buffers[i].indices = model_read_deferred ? NULL : malloc(buffers[i].index_size);
		part_materials[i] = malloc(sizeof(short) * (unsigned long)(part_count + 1));
		if ((!model_read_deferred && (!buffers[i].vertices || !buffers[i].indices)) || !part_materials[i])
			goto done;
		requests[request_count].page = geometry.page[0];
		requests[request_count].offset = geometry.offset[0] + buffers[i].vertex_offset;
		requests[request_count].size = buffers[i].vertex_size;
		requests[request_count].out = buffers[i].vertices;
		requests[request_count].tag = MESH_REQUEST;
		request_count++;
		requests[request_count].page = geometry.page[0];
		requests[request_count].offset = geometry.offset[0] + buffers[i].index_offset;
		requests[request_count].size = buffers[i].index_size;
		requests[request_count].out = buffers[i].indices;
		requests[request_count].tag = MESH_REQUEST;
		request_count++;
		prt_find(&geometry, mesh, &buffers[i], h3_cache_is_x360(cache));
		if (buffers[i].prt_kind && request_count < MAXIMUM_REQUESTS &&
			(model_read_deferred || (buffers[i].prt = malloc(buffers[i].prt_size + 4)) != NULL))
		{
			requests[request_count].page = geometry.page[0];
			requests[request_count].offset = geometry.offset[0] + buffers[i].prt_offset;
			requests[request_count].size = buffers[i].prt_size;
			requests[request_count].out = buffers[i].prt;
			requests[request_count].tag = MESH_REQUEST;
			request_count++;
		}
		else
			buffers[i].prt_kind = 0;
		/* its parts' materials, and each new material's bitmaps wanted */
		for (j = 0; j < part_count; j++)
		{
			unsigned char const *p = h3_cache_at(cache, parts + MODE_PART_SIZE * (unsigned long)j, MODE_PART_SIZE);
			short material = p ? read16(p) : NONE;
			long method = NONE;
			short before = spartan->material_count;

			if (material >= 0 && material < material_count)
				method = h3_cache_reference(cache, materials + MODE_MATERIAL_SIZE * (unsigned long)material);
			part_materials[i][j] = method != NONE ? material_for(cache, spartan, method, methods, texture_tags) : NONE;
			if (spartan->material_count > before)
			{
				short m = before;
				int texture;

				for (texture = 0; texture < MATERIAL_TEXTURES; texture++)
				{
					long wanted_tag = texture_tags[m][texture], k;

					material_images[m][texture] = NONE;
					if (wanted_tag == NONE)
						continue;
					for (k = 0; k < image_count; k++)
					{
						if (images[k].tag == wanted_tag && images[k].index == 0)
							material_images[m][texture] = (short)k;
					}
					if (material_images[m][texture] == NONE && image_count < H3_SPARTAN_MAXIMUM_BITMAPS &&
						request_count + 2 <= MAXIMUM_REQUESTS && image_plan(cache, wanted_tag, base_side_limit(), &images[image_count],
							requests, &request_count, &image_resource_count, image_resources, H3_SPARTAN_MAXIMUM_BITMAPS))
					{
						material_images[m][texture] = (short)image_count++;
					}
				}
			}
			/* (a counter's digits: its numbers' ten images, once) */
			if (spartan->material_count > before && spartan->materials[before].digit && digit_images[0] == NONE &&
				texture_tags[before][_material_illum] != NONE)
			{
				long d;

				for (d = 0; d < 10; d++)
				{
					if (image_count < H3_SPARTAN_MAXIMUM_BITMAPS && request_count + 2 <= MAXIMUM_REQUESTS &&
						image_plan_index(cache, texture_tags[before][_material_illum], d, base_side_limit(), &images[image_count], requests,
							&request_count, &image_resource_count, image_resources, H3_SPARTAN_MAXIMUM_BITMAPS))
					{
						digit_images[d] = (short)image_count++;
					}
				}
				digit_material = before;
			}
			/* (a compass's eight images - the assault rifle's - once; made with HALO_H3_HUD1=0 too, so the switch never shifts tag indices - off, the first alone is drawn) */
			if (spartan->material_count > before && spartan->materials[before].illum_only && !strcmp(spartan->materials[before].name, "compass") &&
				compass_images[0] == NONE && texture_tags[before][_material_illum] != NONE)
			{
				long d;

				for (d = 0; d < 8; d++)
				{
					if (image_count < H3_SPARTAN_MAXIMUM_BITMAPS && request_count + 2 <= MAXIMUM_REQUESTS &&
						image_plan_index(cache, texture_tags[before][_material_illum], d, base_side_limit(), &images[image_count], requests,
							&request_count, &image_resource_count, image_resources, H3_SPARTAN_MAXIMUM_BITMAPS))
					{
						compass_images[d] = (short)image_count++;
					}
				}
				compass_material = before;
			}
			/* (no base map to be had, a tag's one-texel default: not drawn - but a
			material of its illumination alone, by that map) */
			if (part_materials[i][j] != NONE && material_images[part_materials[i][j]][_material_base] == NONE &&
				!(spartan->materials[part_materials[i][j]].illum_only && material_images[part_materials[i][j]][_material_illum] != NONE))
			{
				part_materials[i][j] = NONE;
			}
		}
	}
	/* (a pack on a level's bones is only drawn: only the preview's has an idle; each
reads it, for its fingers: fingers_held) */
	if (biped)
	{
		idle_plan(cache, look_model(look), "combat:rifle:idle", &idle, requests, &request_count);
		if (!skeleton->nodes || own)
			idle_plan(cache, look_model(look), "combat:rifle:aim_still_up", &aim, requests, &request_count);
	}
	/* (blank: a base or detail map whose made format its pixels choose, read) */
	if (model_read_blank && sandbox_setting("HALO_H3_SPARTAN_DXT"))
	{
		for (i = 0; i < spartan->material_count; i++)
		{
			short const *wanted_images = material_images[i];
			int k;

			for (k = 0; k < 2 && wanted_images[_material_base] != NONE; k++)
			{
				short image = wanted_images[k ? _material_detail : _material_base];
				struct image_wanted *w = image != NONE ? &images[image] : NULL;

				if (w && w->blank && ((w->width & (w->width - 1)) || (w->height & (w->height - 1)) || format_plain(w->format)) &&
					!image_unblank(w, requests))
				{
					why_set(why, why_size, "out of memory%s", NULL);
					goto done;
				}
			}
		}
	}
	if (model_read_blank)
	{
		long kept = 0;

		for (i = 0; i < request_count; i++)
		{
			if (requests[i].tag != BLANK_REQUEST)
				requests[kept++] = requests[i];
		}
		request_count = kept;
	}
	/* (made maps taken from the level's pixel pack: the images' pages are not
	asked here - an image is read when a maker needs it after all) */
	if (memo_mode() == 1)
	{
		long kept = 0;

		for (i = 0; i < image_count; i++)
			image_defer(&images[i], requests);
		for (i = 0; i < request_count; i++)
		{
			if (requests[i].size)
				requests[kept++] = requests[i];
		}
		request_count = kept;
	}
	if (model_read_deferred)
	{
		long kept = 0;

		for (i = 0; i < request_count; i++)
		{
			if (requests[i].tag != MESH_REQUEST)
				requests[kept++] = requests[i];
		}
		request_count = kept;
		spartan->geometry_deferred = TRUE;
	}
	times[0] = vita_host_time_us();
	if (read_stopped(control, why, why_size) || !h3_cache_pages_read(cache, requests, request_count, why, why_size, control))
		goto done;
	times[1] = vita_host_time_us();
	for (i = 0; i < request_count; i++)
		spartan->source_bytes += requests[i].size;
	/* (an Xbox 360 map's: its meshes' vertices made MCC's, its indices
	little-endian) */
	if (h3_cache_is_x360(cache))
	{
		for (i = 0; i < image_count; i++)
			image_untile(&images[i]);
		for (i = 0; i < wanted; i++)
		{
			if (buffers[i].indices)
				h3x_swap16(buffers[i].indices, buffers[i].index_size);
		}
		for (i = 0; i < wanted; i++)
		{
			short stride = 0;
			unsigned char *made = buffers[i].vertices ? h3x_model_vertices(buffers[i].vertices, buffers[i].vertex_count,
				buffers[i].stride, &stride) : NULL;

			if (made)
			{
				free(buffers[i].vertices);
				buffers[i].vertices = made;
				buffers[i].stride = stride;
				buffers[i].vertex_size = (unsigned long)buffers[i].vertex_count * (unsigned long)stride;
			}
		}
	}
	/* (each mesh's PRT stream's order, from its data - the indices little-endian by now) */
	for (i = 0; i < wanted && !model_read_deferred; i++)
	{
		prt_order_choose(&buffers[i], h3_cache_is_x360(cache));
		prt_axes_choose(&buffers[i]);
		if (getenv("HALO_H3_PRT_LOG"))
			prt_log(&buffers[i], i, look ? look : "");
	}
	/* (HALO_H2_DEBUG: the idle's bytes hashed, beside h3_animation.c's read
	of the same animation for the biped's graph: the two must agree) */
	if (idle.data && getenv("HALO_H2_DEBUG"))
	{
		unsigned long k, hash = 2166136261UL;

		for (k = 0; k < idle.size; k++)
			hash = (hash ^ idle.data[k]) * 16777619UL;
		platform_log("h3 spartan: idle check: combat:rifle:idle %d frames %ld nodes, %lu bytes (static %lu animated %lu flags %lu+%lu) hash %08lx",
			(int)idle.frames, idle.jmad_nodes, idle.size, idle.static_size, idle.animated_size, idle.static_flags, idle.animated_flags, hash);
	}
	spartan->hand_node = NONE;
	if (idle.data && (!skeleton->nodes || own))
		idle_make(cache, spartan, skeleton, own, nodes, node_count, &idle, &aim);
	if (idle.data && !own)
		fingers_held(cache, skeleton, nodes, node_count, &idle, maps);
	/* (its own idle's hands: where the weapon goes in them) */
	if (biped && (!skeleton->nodes || own))
		hand_read(cache, spartan, mode.address, own, maps, node_count);
	for (i = 0; i < wanted && !model_read_deferred; i++)
	{
		long part_count;
		unsigned long parts;
		unsigned char mesh[MODE_MESH_SIZE];

		if (read_stopped(control, why, why_size))
			goto done;
		if (i == instance_entry)
		{
			long placement_count = 0, subpart_count = 0, b2;
			unsigned long placements = 0, subparts = 0;

			if (!h3_cache_read(cache, mesh_addresses[i], MODE_MESH_SIZE, mesh) ||
				!h3_cache_block(cache, mesh_addresses[i], MODE_PART_SIZE, &part_count, &parts) ||
				!h3_cache_block(cache, mode.address + 0x20, 0x3C, &placement_count, &placements) ||
				!h3_cache_block(cache, mesh_addresses[i] + 0xC, 8, &subpart_count, &subparts))
			{
				continue;
			}
			for (b2 = 0; b2 < 64 && b2 < placement_count && b2 < subpart_count; b2++)
			{
				float placement[13], own_inverse[13], rn[9], pn[3], r[9], composed[9], local[3];
				struct node_map *local_maps;
				unsigned char const *sub;
				short node, part;
				long first, count;
				int a, c2, k2;

				if (!((instance_masks[b2 / 32] >> (b2 % 32)) & 1))
					continue;
				node = (short)h3_cache_read32(cache, placements + 0x3C * (unsigned long)b2 + 4);
				if (node < 0 || node >= node_count || !h3_cache_read(cache, placements + 0x3C * (unsigned long)b2 + 8, sizeof(placement), placement) ||
					!h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)node + 0x28, sizeof(own_inverse), own_inverse) ||
					!(sub = h3_cache_at(cache, subparts + 8 * (unsigned long)b2, 8)))
				{
					continue;
				}
				first = (unsigned short)read16(sub);
				count = (unsigned short)read16(sub + 2);
				part = read16(sub + 4);
				for (a = 0; a < 13; a++)
				{
					placement[a] = readf(&placement[a]);
					own_inverse[a] = readf(&own_inverse[a]);
				}
				/* (the piece in the model's bind space: scale (forward, left, up)
				v + position; then its node's own way to the skeleton) */
				matrix_columns(own_inverse, rn, pn);
				for (a = 0; a < 3; a++)
				{
					for (c2 = 0; c2 < 3; c2++)
						r[3 * a + c2] = placement[0] * placement[1 + 3 * c2 + a];
					local[a] = placement[10 + a] - pn[a];
				}
				local_maps = malloc(sizeof(struct node_map) * (unsigned long)node_count);
				if (!local_maps)
					continue;
				memcpy(local_maps, maps, sizeof(struct node_map) * (unsigned long)node_count);
				{
					float model_rotation[9], model_offset[3];

					/* model = r v + position (the placement is the model's bind
					space: each piece's middle lands within a few hundredths of
					its node - h3pc6's check, HALO_H3_DEBUG), carried by its node */
					for (a = 0; a < 3; a++)
					{
						for (c2 = 0; c2 < 3; c2++)
							model_rotation[3 * a + c2] = r[3 * a + c2];
						model_offset[a] = placement[10 + a];
					}
					/* then the node's map: M (model) + o */
					for (a = 0; a < 3; a++)
					{
						for (c2 = 0; c2 < 3; c2++)
						{
							float sum = 0.0f;

							for (k2 = 0; k2 < 3; k2++)
								sum += maps[node].rotation[3 * a + k2] * model_rotation[3 * k2 + c2];
							composed[3 * a + c2] = sum;
						}
						local_maps[node].offset[a] = maps[node].offset[a] + maps[node].rotation[3 * a] * model_offset[0] +
							maps[node].rotation[3 * a + 1] * model_offset[1] + maps[node].rotation[3 * a + 2] * model_offset[2];
					}
					memcpy(local_maps[node].rotation, composed, sizeof(composed));
				}
				if (getenv("HALO_H3_DEBUG"))
				{
					/* (its vertices' middle as read, and where each way of placing
					it puts that middle against its node's origin, the model's) */
					double sum[3] = { 0, 0, 0 };
					long used = 0, q;
					float v[3], o[3], h1[3], h2[3];
					unsigned short const *strip = (unsigned short const *)buffers[i].indices;

					for (q = first; q < first + count && (unsigned long)q < buffers[i].index_size / 2; q++)
					{
						unsigned char const *in = buffers[i].vertices + (unsigned long)buffers[i].stride * strip[q];

						if (strip[q] >= buffers[i].vertex_count)
							continue;
						for (a = 0; a < 3; a++)
							sum[a] += bounds[2 * a] + (float)(unsigned short)read16(in + 2 * a) / 65535.0f * (bounds[2 * a + 1] - bounds[2 * a]);
						used++;
					}
					for (a = 0; a < 3; a++)
					{
						v[a] = used ? (float)(sum[a] / used) : 0.0f;
						o[a] = -(rn[a] * pn[0] + rn[3 + a] * pn[1] + rn[6 + a] * pn[2]);
					}
					/* h1: node-local scale R v + P; h2: model scale R v + P */
					for (a = 0; a < 3; a++)
						h2[a] = r[3 * a] * v[0] + r[3 * a + 1] * v[1] + r[3 * a + 2] * v[2] + placement[10 + a];
					for (a = 0; a < 3; a++)
						h1[a] = rn[a] * (h2[0] - pn[0]) + rn[3 + a] * (h2[1] - pn[1]) + rn[6 + a] * (h2[2] - pn[2]);
					platform_log("h3 spartan: instance %ld on node %d: subpart %ld+%ld of part %d, scale %.2f; middle as read %.3f %.3f %.3f, "
						"node at %.3f %.3f %.3f; node-local placing %.3f %.3f %.3f, model placing %.3f %.3f %.3f",
						b2, (int)node, first, count, (int)part, placement[0], v[0], v[1], v[2], o[0], o[1], o[2], h1[0], h1[1], h1[2], h2[0], h2[1], h2[2]);
				}
				if (part >= 0 && part < part_count)
					mesh_add_range(spartan, &buffers[i], bounds, node, local_maps, (short)node_count, cache, parts, part_count, part_materials[i],
						mesh_slots[i], mesh_choices[i], part, first, count, placement[0] < 0.0f);
				free(local_maps);
			}
			continue;
		}
		if (!h3_cache_read(cache, mesh_addresses[i], MODE_MESH_SIZE, mesh) ||
			!h3_cache_block(cache, mesh_addresses[i], MODE_PART_SIZE, &part_count, &parts) ||
			!mesh_add(spartan, &buffers[i], bounds, (short)(signed char)mesh[0x2D], maps, (short)node_count, cache, parts, part_count, part_materials[i],
				mesh_slots[i], mesh_choices[i]))
		{
			why_set(why, why_size, "a mesh of the Spartan cannot be made%s", NULL);
			goto done;
		}
	}
	empty_parts_drop(spartan);
	spartan->slot_count = slot_count;
	slot_choices[0] = 1;
	memcpy(spartan->slot_choices, slot_choices, sizeof(short) * (unsigned long)slot_count);
	if (!spartan->part_count && !model_read_deferred)
	{
		why_set(why, why_size, "the look has no triangles%s", NULL);
		goto done;
	}
	times[2] = vita_host_time_us();
	/* the bitmaps */
	{
		short made_base[H3_SPARTAN_MAXIMUM_BITMAPS], made_bump[H3_SPARTAN_MAXIMUM_BITMAPS];
		short effective_illum[H3_SPARTAN_MAXIMUM_MATERIALS];

		for (i = 0; i < image_count; i++)
			made_base[i] = made_bump[i] = NONE;
		for (i = 0; i < H3_SPARTAN_MAXIMUM_MATERIALS; i++)
			effective_illum[i] = NONE;
		for (i = 0; i < spartan->material_count; i++)
		{
			struct h3_spartan_material *m = &spartan->materials[i];
			short const *wanted_images = material_images[i];
			struct image_wanted *base = wanted_images[_material_base] != NONE ? &images[wanted_images[_material_base]] : NULL;
			struct image_wanted *cc = wanted_images[_material_change_colour] != NONE ? &images[wanted_images[_material_change_colour]] : NULL;
			struct image_wanted *illum = wanted_images[_material_illum] != NONE ? &images[wanted_images[_material_illum]] : NULL;
			short image, illum_image = wanted_images[_material_illum];
			boolean illum_borrowed = FALSE;

			if (read_stopped(control, why, why_size))
				goto done;
			if (!base && m->illum_only && illum)
			{
				/* (its illumination map times its colour, added) */
				/* (a colour of nothing - a vehicle's boost glow, lit by a function
				of its own: not drawn) */
				if (m->plasma)
				{
					short const other = wanted_images[_material_detail];

					m->base_bitmap = other != NONE ? plasma_bitmap_make(cache, spartan, illum, &images[other], m) : NONE;
					m->specular_type = 0;
					m->illuminated = FALSE;
					continue;
				}
				m->base_bitmap = m->illum_color[0] + m->illum_color[1] + m->illum_color[2] > 0.01f ?
					illum_bitmap_make(spartan, illum, m, m->name) : NONE;
				platform_log("h3 spartan: material %s: its self-illumination alone (bitmap %d, colour %.2f %.2f %.2f%s%s)", m->name, m->base_bitmap,
					m->illum_color[0], m->illum_color[1], m->illum_color[2], m->specular_type ? ", by its alpha" : "",
					m->digit ? ", a counter's digit" : "");
				m->specular_type = 0;
				m->illuminated = FALSE;
				continue;
			}
			if (!base)
				continue;
			image = wanted_images[_material_base];
			if (made_base[image] == NONE)
			{
				char const *path = h3_cache_tag_name(cache, base->tag);
				char const *name = strrchr(path, '\\');

				made_base[image] = base_bitmap_make(spartan, base, name ? name + 1 : path);
			}
			m->base_bitmap = made_base[image];
			/* (a sandbox read: a material with no illumination map of its own
			takes the one another material of the same base and change colour
			maps has - a weapon's rubber and its lit body share one texture
			sheet -, so the two share one multipurpose map as they did while
			the lights' uncompressed map went unread: a 512 map each was 20 MB
			more on Valhalla, past the texture cache. It glows nothing: its
			colour none) */
			if (!illum && model_read_sandbox && (cc || m->specular_strength > 0.0f))
			{
				long other;

				for (other = 0; other < spartan->material_count && !illum; other++)
				{
					if (other != i && !spartan->materials[other].illum_only && material_images[other][_material_illum] != NONE &&
						material_images[other][_material_base] == wanted_images[_material_base] &&
						material_images[other][_material_change_colour] == wanted_images[_material_change_colour])
					{
						illum_image = material_images[other][_material_illum];
						illum = &images[illum_image];
						illum_borrowed = TRUE;
					}
				}
			}
			effective_illum[i] = illum_image;
			if (cc || illum || m->specular_strength > 0.0f)
			{
				/* (one made from the same maps is the same map: a visor's and its
				helmet's) */
				long other;

				for (other = 0; other < i; other++)
				{
					if (spartan->materials[other].multipurpose_bitmap != NONE && material_images[other][_material_base] == wanted_images[_material_base] &&
						material_images[other][_material_change_colour] == wanted_images[_material_change_colour] &&
						effective_illum[other] == illum_image)
					{
						m->multipurpose_bitmap = spartan->materials[other].multipurpose_bitmap;
						break;
					}
				}
				if (other == i)
					multipurpose_make(spartan, m->name, base, cc, illum, &m->multipurpose_bitmap);
			}
			m->change_colour = cc && m->multipurpose_bitmap != NONE;
			m->illuminated = illum && !illum_borrowed && m->multipurpose_bitmap != NONE;
			if (illum_borrowed)
				m->illum_color[0] = m->illum_color[1] = m->illum_color[2] = 0.0f;
			image = wanted_images[_material_detail];
			if (image != NONE)
			{
				if (made_base[image] == NONE)
				{
					char const *path = h3_cache_tag_name(cache, images[image].tag);
					char const *name = strrchr(path, '\\');

					made_base[image] = base_bitmap_make(spartan, &images[image], name ? name + 1 : path);
				}
				m->detail_bitmap = made_base[image];
			}
			image = wanted_images[_material_bump];
			if (image != NONE)
			{
				if (made_bump[image] == NONE)
				{
					char const *path = h3_cache_tag_name(cache, images[image].tag);
					char const *name = strrchr(path, '\\');

					made_bump[image] = bump_make(spartan, name ? name + 1 : path, &images[image]);
				}
				m->bump_bitmap = made_bump[image];
			}
			platform_log("h3 spartan: material %s: base %d multipurpose %d detail %d bump %d specular %.2f type %d reflection %.2f%s%s", m->name,
				m->base_bitmap, m->multipurpose_bitmap, m->detail_bitmap, m->bump_bitmap, m->specular_strength, m->specular_type, m->reflection,
				m->visor ? " visor" : "", m->additive ? " additive" : "");
		}
	}
	/* (a counter's digits' ten bitmaps) */
	if (digit_material != NONE)
	{
		for (i = 0; i < 10; i++)
		{
			if (digit_images[i] != NONE)
			{
				char name[32];

				snprintf(name, sizeof(name), "digit %ld", (long)i);
				spartan->digit_bitmaps[i] = illum_bitmap_make(spartan, &images[digit_images[i]], &spartan->materials[digit_material], name);
			}
		}
	}
	/* (the compass's eight bitmaps) */
	if (compass_material != NONE)
	{
		for (i = 0; i < 8; i++)
		{
			if (compass_images[i] != NONE)
			{
				char name[32];

				snprintf(name, sizeof(name), "compass %ld", (long)i);
				spartan->compass_bitmaps[i] = illum_bitmap_make(spartan, &images[compass_images[i]], &spartan->materials[compass_material], name);
			}
		}
	}
	ok = TRUE;
	platform_log("h3 spartan: %ld triangles, %ld vertices, %d materials, %d bitmaps, %lu KB read; ms: plan %.0f, pages %.0f, meshes %.0f, bitmaps %.0f",
		spartan->triangles, spartan->vertices, spartan->material_count, spartan->bitmap_count, spartan->source_bytes / 1024,
		(double)(times[0] - started) / 1000.0, (double)(times[1] - times[0]) / 1000.0, (double)(times[2] - times[1]) / 1000.0,
		(double)(vita_host_time_us() - times[2]) / 1000.0);

done:
	if (!ok && why && why_size > 0 && !why[0])
		why_set(why, why_size, "Halo 3's Spartan cannot be read%s", NULL);
	for (i = 0; i < MAXIMUM_MESHES; i++)
	{
		free(buffers[i].vertices);
		free(buffers[i].indices);
		free(buffers[i].prt);
		free(part_materials[i]);
	}
	for (i = 0; i < image_count; i++)
		image_free(&images[i]);
	for (i = 0; i < image_resource_count; i++)
		h3_resource_free(&image_resources[i]);
	free(image_resources);
	free(images);
	free(requests);
	free(idle.data);
	free(aim.data);
	h3_resource_free(&idle.resource);
	h3_resource_free(&aim.resource);
	h3_resource_free(&geometry);
	if (!ok && spartan)
	{
		h3_spartan_free(spartan);
		spartan = NULL;
	}
	return spartan;
}

H3_ALIGN struct h3_spartan *h3_spartan_read(struct h3_spartan_skeleton const *skeleton, char const *look,
	struct h3_cache_read_control const *control, char *why, long why_size)
{
	char directory[1100];
	char const *mode_tag = look_model(look) == H3_MODEL_ELITE ? ELITE_MODE_TAG : SPARTAN_MODE_TAG;
	struct h3_cache *cache = spartan_cache(why, why_size, directory, sizeof(directory), mode_tag);
	struct h3_spartan *spartan;

	if (!cache)
		return NULL;
	spartan = model_read(cache, h3_cache_find_tag(cache, 'mode', mode_tag), skeleton, look, TRUE, control, why, why_size);
	h3_cache_close(cache);
	return spartan;
}

/* (Halo 3: ODST's files: the level's player is the Rookie - the map's odst_recon, which it has in mp_masterchief's
place -, his model on the cyborg's bones as the Spartan's is. Before, a mission of these files had no player model
of its own and the kit's cyborg - Halo CE's Master Chief - was seen driving and dead. HALO_ODST_PLAYER_MODEL=0: as
before) */
#define ODST_MODE_TAG "objects\\characters\\odst_recon\\odst_recon"
boolean h3_level_odst(void);

#define ODST_SQUAD_MODE_TAG "objects\\characters\\odst\\odst"

H3_ALIGN static char const *spartan_mode_tag_in(struct h3_cache *cache)
{
	if (cache && h3_level_odst() && !(getenv("HALO_ODST_PLAYER_MODEL") && !atoi(getenv("HALO_ODST_PLAYER_MODEL"))) &&
		h3_cache_find_tag(cache, 'mode', SPARTAN_MODE_TAG) == NONE)
	{
		if (h3_cache_find_tag(cache, 'mode', ODST_MODE_TAG) != NONE)
			return ODST_MODE_TAG;
		/* (the squad's shared model, each one a permutation of it) */
		if (h3_cache_find_tag(cache, 'mode', ODST_SQUAD_MODE_TAG) != NONE)
			return ODST_SQUAD_MODE_TAG;
	}
	return SPARTAN_MODE_TAG;
}

H3_ALIGN struct h3_spartan *h3_spartan_read_from(struct h3_cache *cache, struct h3_spartan_skeleton const *skeleton, char const *look,
	char *why, long why_size)
{
	char const *mode_tag = look_model(look) == H3_MODEL_ELITE ? ELITE_MODE_TAG : spartan_mode_tag_in(cache);
	long tag = cache ? h3_cache_find_tag(cache, 'mode', mode_tag) : NONE;

	if (tag == NONE)
	{
		why_set(why, why_size, "the map has no %s", mode_tag);
		return NULL;
	}
	{
		struct h3_spartan *spartan;

		catalog_every = TRUE;
		spartan = model_read(cache, tag, skeleton, look, TRUE, NULL, why, why_size);
		catalog_every = FALSE;
		return spartan;
	}
}

H3_ALIGN struct h3_spartan *h3_model_read(struct h3_cache *cache, long mode_tag, char const *look,
	struct h3_cache_read_control const *control, char *why, long why_size)
{
	struct h3_spartan_skeleton *skeleton = calloc(1, sizeof(*skeleton));
	struct h3_cache_tag mode;
	struct h3_spartan *spartan;
	long node_count = 0, i;
	unsigned long nodes = 0;

	if (!skeleton)
	{
		why_set(why, why_size, "out of memory%s", NULL);
		return NULL;
	}
	/* its own skeleton: each node's name, parent and inverse as the model
	holds them (every node its own: nothing moved, every bone kept) */
	if (mode_tag == NONE || !h3_cache_tag_get(cache, mode_tag, &mode) || mode.group_tag != 'mode' ||
		!h3_cache_block(cache, mode.address + MODE_NODES, MODE_NODE_SIZE, &node_count, &nodes) || node_count < 1 ||
		node_count > H3_SPARTAN_MAXIMUM_NODES)
	{
		why_set(why, why_size, "Halo 3's model is not as expected%s", NULL);
		free(skeleton);
		return NULL;
	}
	skeleton->node_count = (short)node_count;
	for (i = 0; i < node_count; i++)
	{
		unsigned char node[MODE_NODE_SIZE];
		int f;

		if (!h3_cache_read(cache, nodes + MODE_NODE_SIZE * (unsigned long)i, MODE_NODE_SIZE, node))
		{
			why_set(why, why_size, "Halo 3's model's nodes cannot be read%s", NULL);
			free(skeleton);
			return NULL;
		}
		snprintf(skeleton->names[i], sizeof(skeleton->names[i]), "%s", h3_cache_string(cache, read32(node)));
		skeleton->parents[i] = read16(node + 4);
		for (f = 0; f < 13; f++)
			skeleton->inverse[i][f] = readf(node + 0x28 + 4 * f);
	}
	model_read_sandbox = TRUE;
	spartan = model_read(cache, mode_tag, skeleton, look, FALSE, control, why, why_size);
	model_read_sandbox = FALSE;
	free(skeleton);
	return spartan;
}

H3_ALIGN boolean h3_spartan_own_skeleton(char const *look, struct h3_spartan_skeleton *skeleton)
{
	/* (this engine's model node: scene_pack_blocks.c checks its size) */
	enum
	{
		NODE_SIZE = H3_SPARTAN_MODEL_NODE_SIZE,
		NODE_NEXT_SIBLING = 0x20,
		NODE_FIRST_CHILD = 0x22,
		NODE_PARENT = 0x24,
		NODE_TRANSLATION = 0x28,
		NODE_ROTATION = 0x34,
		NODE_DISTANCE = 0x44,
		NODE_INVERSE = 0x68,
	};
	char directory[1100], why[H3_SPARTAN_WHY_SIZE];
	char const *mode_tag = look_model(look) == H3_MODEL_ELITE ? ELITE_MODE_TAG : SPARTAN_MODE_TAG;
	struct h3_cache *cache = spartan_cache(why, sizeof(why), directory, sizeof(directory), mode_tag);
	struct h3_cache_tag mode;
	unsigned char *out = NULL;
	long count = 0, i;
	unsigned long nodes = 0;
	boolean ok = FALSE;

	if (!cache)
		return FALSE;
	if (h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'mode', mode_tag), &mode) &&
		h3_cache_block(cache, mode.address + MODE_NODES, MODE_NODE_SIZE, &count, &nodes) && count > 0 && count <= H3_SPARTAN_MAXIMUM_NODES &&
		(out = calloc((unsigned long)count, NODE_SIZE)) != NULL)
	{
		short children[H3_SPARTAN_MAXIMUM_NODES], siblings[H3_SPARTAN_MAXIMUM_NODES];

		ok = TRUE;
		for (i = 0; i < count; i++)
			children[i] = siblings[i] = NONE;
		for (i = count - 1; i >= 0 && ok; i--)
		{
			unsigned char const *node = h3_cache_at(cache, nodes + MODE_NODE_SIZE * (unsigned long)i, MODE_NODE_SIZE);
			unsigned char *o = out + (unsigned long)i * NODE_SIZE;
			float value, length = 0.0f;
			int c;

			if (!node || read16(node + 4) >= count)
			{
				ok = FALSE;
				break;
			}
			snprintf(skeleton->names[i], sizeof(skeleton->names[i]), "%.31s", h3_cache_string(cache, read32(node)));
			memcpy(o, skeleton->names[i], sizeof(skeleton->names[i]));
			skeleton->parents[i] = read16(node + 4);
			if (skeleton->parents[i] >= 0)
			{
				siblings[i] = children[skeleton->parents[i]];
				children[skeleton->parents[i]] = (short)i;
			}
			memcpy(o + NODE_PARENT, &skeleton->parents[i], 2);
			memcpy(o + NODE_NEXT_SIBLING, &siblings[i], 2);
			for (c = 0; c < 3; c++)
			{
				value = readf(node + 0xC + 4 * c) * OWN_SCALE;
				memcpy(o + NODE_TRANSLATION + 4 * c, &value, 4);
				length += value * value;
			}
			length = (float)sqrt(length);
			memcpy(o + NODE_DISTANCE, &length, 4);
			for (c = 0; c < 4; c++)
			{
				value = c < 3 ? -readf(node + 0x18 + 4 * c) : readf(node + 0x18 + 4 * c);
				memcpy(o + NODE_ROTATION + 4 * c, &value, 4);
			}
			for (c = 0; c < 13; c++)
			{
				skeleton->inverse[i][c] = readf(node + 0x28 + 4 * c);
				value = skeleton->inverse[i][c] * (c >= 10 ? OWN_SCALE : 1.0f);
				memcpy(o + NODE_INVERSE + 4 * c, &value, 4);
			}
		}
		for (i = 0; i < count && ok; i++)
			memcpy(out + (unsigned long)i * NODE_SIZE + NODE_FIRST_CHILD, &children[i], 2);
		/* (each's next sibling was written before its parent's list went on) */
	}
	if (ok)
	{
		skeleton->node_count = (short)count;
		skeleton->node_size = NODE_SIZE;
		skeleton->nodes = out;
	}
	else
		free(out);
	h3_cache_close(cache);
	return ok;
}

H3_ALIGN void h3_spartan_nodes_free(unsigned char *nodes)
{
	free(nodes);
}

H3_ALIGN void h3_spartan_free(struct h3_spartan *spartan)
{
	short i;

	if (!spartan)
		return;
	for (i = 0; i < spartan->part_count; i++)
	{
		free(spartan->parts[i].vertices);
		free(spartan->parts[i].triangles);
	}
	for (i = 0; i < spartan->bitmap_count; i++)
		free(spartan->bitmaps[i].pixels);
	free(spartan->idle_poses);
	free(spartan);
}

H3_ALIGN static boolean catalog_read(struct h3_cache *cache, short model, struct h3_model_catalog *catalog);

H3_ALIGN boolean h3_model_catalog_read(short model, struct h3_model_catalog *catalog)
{
	char directory[1100], why[H3_SPARTAN_WHY_SIZE];
	char const *mode_tag = model == H3_MODEL_ELITE ? ELITE_MODE_TAG : SPARTAN_MODE_TAG;
	struct h3_cache *cache = spartan_cache(why, sizeof(why), directory, sizeof(directory), mode_tag);
	boolean read;

	memset(catalog, 0, sizeof(*catalog));
	if (!cache)
		return FALSE;
	read = catalog_read(cache, model, catalog);
	h3_cache_close(cache);
	return read;
}

H3_ALIGN boolean h3_model_catalog_read_from(struct h3_cache *cache, short model, struct h3_model_catalog *catalog)
{
	boolean read;

	catalog_every = TRUE;
	read = catalog_read(cache, model, catalog);
	catalog_every = FALSE;
	return read;
}

H3_ALIGN static boolean catalog_read(struct h3_cache *cache, short model, struct h3_model_catalog *catalog)
{
	char const *mode_tag = model == H3_MODEL_ELITE ? ELITE_MODE_TAG : spartan_mode_tag_in(cache);
	struct h3_cache_tag mode;
	long region_count = 0, i, j, count;
	unsigned long regions, permutations, hash = 2166136261UL;

	memset(catalog, 0, sizeof(*catalog));
	if (!cache)
		return FALSE;
	if (h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'mode', mode_tag), &mode) &&
		h3_cache_block(cache, mode.address + MODE_REGIONS, MODE_REGION_SIZE, &region_count, &regions))
	{
		for (i = 0; i < region_count && catalog->region_count < H3_CATALOG_MAXIMUM_REGIONS; i++)
		{
			unsigned long region = regions + MODE_REGION_SIZE * (unsigned long)i;
			short out = catalog->region_count;
			char const *text = h3_cache_string(cache, h3_cache_read32(cache, region));
			unsigned long k;

			if (!catalog_name_valid(text) || strlen(text) >= H3_CATALOG_NAME_SIZE ||
				!h3_cache_block(cache, region + 4, MODE_PERMUTATION_SIZE, &count, &permutations))
			{
				continue;
			}
			snprintf(catalog->regions[out].name, H3_CATALOG_NAME_SIZE, "%s", text);
			for (j = 0; j < count && catalog->regions[out].permutation_count < H3_CATALOG_MAXIMUM_PERMUTATIONS; j++)
			{
				unsigned char const *p = h3_cache_at(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)j, MODE_PERMUTATION_SIZE);

				if (!p)
					continue;
				text = h3_cache_string(cache, read32(p));
				if (!catalog_offers(text, read16(p + 4)))
					continue;
				snprintf(catalog->regions[out].permutations[catalog->regions[out].permutation_count++], H3_CATALOG_NAME_SIZE, "%s", text);
				for (k = 0; text[k]; k++)
					hash = ((hash ^ (unsigned char)text[k]) * 16777619UL) & 0xFFFFFFFFUL;
				hash = ((hash ^ '/') * 16777619UL) & 0xFFFFFFFFUL;
			}
			catalog->region_count++;
		}
	}
	catalog->identity = hash;
	catalog->read = catalog->region_count > 0;
	return catalog->read;
}

H3_ALIGN void h3_spartan_log_permutations(void)
{
	char directory[1100], why[H3_SPARTAN_WHY_SIZE];
	struct h3_cache *cache = spartan_cache(why, sizeof(why), directory, sizeof(directory), SPARTAN_MODE_TAG);
	struct h3_cache_tag mode;
	long region_count, i, j, count;
	unsigned long regions, permutations;

	if (!cache)
	{
		platform_log("h3 spartan: %s", why);
		return;
	}
	if (h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'mode', SPARTAN_MODE_TAG), &mode) &&
		h3_cache_block(cache, mode.address + MODE_REGIONS, MODE_REGION_SIZE, &region_count, &regions))
	{
		for (i = 0; i < region_count; i++)
		{
			unsigned long region = regions + MODE_REGION_SIZE * (unsigned long)i;

			if (!h3_cache_block(cache, region + 4, MODE_PERMUTATION_SIZE, &count, &permutations))
				continue;
			for (j = 0; j < count; j++)
			{
				platform_log("h3 spartan: %s: %s", h3_cache_string(cache, h3_cache_read32(cache, region)),
					h3_cache_string(cache, h3_cache_read32(cache, permutations + MODE_PERMUTATION_SIZE * (unsigned long)j)));
			}
		}
	}
	h3_cache_close(cache);
}

/* ---------- public code: a particle model's mesh (h3_effects.inc)

A particle model ('pmdf') holds a render geometry as a model does, at other
offsets: its meshes at 4, its compression at 0x10, its resource at 0x7C. Its
first mesh is read: each vertex's position and texture coordinates (five
floats), its triangles as a list. Its resource may hold no index buffer:
the vertices are then in drawing order, a list or a strip as the mesh's
index buffer kind (a byte at 0x30) says. FALSE if it cannot be; the caller
frees both with free */
H3_ALIGN boolean h3_particle_model_read(struct h3_cache *cache, long tag, float **vertices_out, long *vertex_count_out,
	unsigned short **triangles_out, long *triangle_count_out)
{
	enum { PMDF_MESHES = 0x04, PMDF_COMPRESSION = 0x10, PMDF_RESOURCE = 0x7C, INDEX_TRIANGLE_LIST = 3 };
	struct h3_cache_tag t;
	struct h3_resource geometry;
	struct h3_page_request requests[2];
	unsigned char mesh[MODE_MESH_SIZE];
	unsigned char *vertex_bytes = NULL, *index_bytes = NULL;
	unsigned long meshes = 0, compression = 0, parts = 0, kind, at, definition, data;
	unsigned long vertex_offset = 0, vertex_size = 0, index_offset = 0, index_size = 0;
	long mesh_count = 0, compression_count = 0, part_count = 0, vertex_count = 0, index_count = 0, request_count = 0, p, v, added = 0;
	short stride = 0, vertex_buffer, index_buffer;
	int index_kind = 0;
	float bounds[10], *vertices = NULL;
	unsigned short *triangles = NULL;
	char why[128] = "";
	boolean ok = FALSE;

	*vertices_out = NULL, *triangles_out = NULL;
	*vertex_count_out = *triangle_count_out = 0;
	memset(&geometry, 0, sizeof(geometry));
	memset(mesh, 0, sizeof(mesh));
	if (!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'pmdf' ||
		!h3_cache_block(cache, t.address + PMDF_MESHES, MODE_MESH_SIZE, &mesh_count, &meshes) || mesh_count < 1 ||
		!h3_cache_block(cache, t.address + PMDF_COMPRESSION, MODE_COMPRESSION_SIZE, &compression_count, &compression) || compression_count < 1 ||
		!h3_cache_read(cache, compression + 4, sizeof(bounds), bounds) ||
		!h3_cache_read(cache, meshes, MODE_MESH_SIZE, mesh) ||
		!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, t.address + PMDF_RESOURCE) & 0xFFFF), &geometry))
	{
		return FALSE;
	}
	vertex_buffer = read16(mesh + 0x18);
	index_buffer = read16(mesh + 0x28);
	index_kind = mesh[0x30];
	if (geometry.page[0] == NONE || vertex_buffer < 0 || (unsigned long)vertex_buffer >= h3_resource_read32(&geometry, geometry.root + 0x18) ||
		!h3_resource_pointer(&geometry, geometry.root + 0x1C, &kind, &at) || kind != 2 ||
		!h3_resource_pointer(&geometry, at + 12 * (unsigned long)vertex_buffer, &kind, &definition) || kind != 2 ||
		!h3_resource_pointer(&geometry, definition + 0x14, &kind, &data) || kind != 4)
	{
		snprintf(why, sizeof(why), "no vertex buffer %d", (int)vertex_buffer);
		goto done;
	}
	vertex_count = (long)h3_resource_read32(&geometry, definition);
	stride = (short)(h3_resource_read32(&geometry, definition + 4) >> 16);
	vertex_size = h3_resource_read32(&geometry, definition + 8);
	vertex_offset = data;
	/* (a particle model's own vertex is 16 bytes on the 360: the position's four shorts and the texture
	coordinates' two, as a model's begin, then a packed normal; a model's 24 to 44 bytes are read too) */
	if (vertex_count < 3 || vertex_count > 0xFFFF || (stride != 16 && stride != 20 && stride != 24 && stride != 32 && stride != 36 && stride != 44) ||
		(unsigned long)vertex_count * (unsigned long)stride > vertex_size || vertex_offset > geometry.size[0] ||
		vertex_size > geometry.size[0] - vertex_offset)
	{
		snprintf(why, sizeof(why), "its vertices are not a model's");
		goto done;
	}
	if (index_buffer >= 0 && (unsigned long)index_buffer < h3_resource_read32(&geometry, geometry.root + 0x24) &&
		h3_resource_pointer(&geometry, geometry.root + 0x28, &kind, &at) && kind == 2 &&
		h3_resource_pointer(&geometry, at + 12 * (unsigned long)index_buffer, &kind, &definition) && kind == 2 &&
		h3_resource_pointer(&geometry, definition + 0x10, &kind, &data) && kind == 4)
	{
		index_kind = (int)h3_resource_read32(&geometry, definition);
		index_size = h3_resource_read32(&geometry, definition + 4);
		index_offset = data;
		if (index_offset > geometry.size[0] || index_size > geometry.size[0] - index_offset)
			index_size = 0;
	}
	vertex_bytes = malloc(vertex_size);
	index_bytes = index_size ? malloc(index_size) : NULL;
	if (!vertex_bytes || (index_size && !index_bytes))
		goto done;
	memset(requests, 0, sizeof(requests));
	requests[request_count].page = geometry.page[0];
	requests[request_count].offset = geometry.offset[0] + vertex_offset;
	requests[request_count].size = vertex_size;
	requests[request_count++].out = vertex_bytes;
	if (index_size)
	{
		requests[request_count].page = geometry.page[0];
		requests[request_count].offset = geometry.offset[0] + index_offset;
		requests[request_count].size = index_size;
		requests[request_count++].out = index_bytes;
	}
	if (!h3_cache_pages_read(cache, requests, request_count, why, sizeof(why), NULL))
		goto done;
	if (h3_cache_is_x360(cache))
	{
		/* (the position and texture coordinates' six shorts made little-endian, each vertex) */
		for (v = 0; v < vertex_count; v++)
			h3x_swap16(vertex_bytes + (unsigned long)stride * (unsigned long)v, 12);
		if (index_bytes)
			h3x_swap16(index_bytes, index_size);
	}
	index_count = index_size ? (long)(index_size / 2) : vertex_count;
	vertices = malloc((unsigned long)vertex_count * 5 * sizeof(float));
	triangles = malloc((unsigned long)index_count * 3 * sizeof(unsigned short));
	if (!vertices || !triangles)
		goto done;
	for (v = 0; v < vertex_count; v++)
	{
		unsigned char const *in = vertex_bytes + (unsigned long)stride * (unsigned long)v;
		int k;

		for (k = 0; k < 3; k++)
			vertices[5 * v + k] = bounds[2 * k] + (float)(unsigned short)read16(in + 2 * k) / 65535.0f * (bounds[2 * k + 1] - bounds[2 * k]);
		for (k = 0; k < 2; k++)
			vertices[5 * v + 3 + k] = bounds[6 + 2 * k] + (float)(unsigned short)read16(in + 8 + 2 * k) / 65535.0f * (bounds[6 + 2 * k + 1] - bounds[6 + 2 * k]);
	}
	/* (a mesh with no parts is all of its indices) */
	if (!h3_cache_block(cache, meshes, MODE_PART_SIZE, &part_count, &parts))
		part_count = 0;
	for (p = 0; p < (part_count > 0 ? part_count : 1); p++)
	{
		unsigned char const *e = part_count > 0 ? h3_cache_at(cache, parts + MODE_PART_SIZE * (unsigned long)p, MODE_PART_SIZE) : NULL;
		long first = e ? (unsigned short)read16(e + 4) : 0, count = e ? (unsigned short)read16(e + 6) : part_count > 0 ? 0 : index_count, k;

		if (first > index_count || count > index_count - first)
			continue;
		for (k = 0; k + 2 < count; k += index_kind == INDEX_TRIANGLE_LIST ? 3 : 1)
		{
			unsigned short corner[3];
			int c;

			for (c = 0; c < 3; c++)
				corner[c] = index_bytes ? ((unsigned short const *)index_bytes)[first + k + c] : (unsigned short)(first + k + c);
			if (corner[0] == corner[1] || corner[1] == corner[2] || corner[0] == corner[2] || corner[0] >= vertex_count ||
				corner[1] >= vertex_count || corner[2] >= vertex_count)
			{
				continue;
			}
			triangles[3 * added] = corner[0];
			triangles[3 * added + 1] = index_kind != INDEX_TRIANGLE_LIST && (k & 1) ? corner[2] : corner[1];
			triangles[3 * added + 2] = index_kind != INDEX_TRIANGLE_LIST && (k & 1) ? corner[1] : corner[2];
			added++;
		}
	}
	ok = added > 0;
done:
	if (getenv("HALO_H3_FX_DEBUG"))
		platform_log("h3 spartan: particle model %s: %ld vertices (stride %d, buffer %d of %lu), indices %ld (buffer %d of %lu, kind %d, "
			"vertex kind %d), %ld parts, %ld triangles%s%s", h3_cache_tag_name(cache, tag), vertex_count, (int)stride, (int)vertex_buffer,
			h3_resource_read32(&geometry, geometry.root + 0x18), index_count, (int)index_buffer,
			h3_resource_read32(&geometry, geometry.root + 0x24), index_kind, (int)mesh[0x2E], part_count, added, ok ? "" : ": not read: ",
			ok ? "" : why);
	free(vertex_bytes);
	free(index_bytes);
	h3_resource_free(&geometry);
	if (!ok)
	{
		free(vertices);
		free(triangles);
		return FALSE;
	}
	*vertices_out = vertices;
	*vertex_count_out = vertex_count;
	*triangles_out = triangles;
	*triangle_count_out = added;
	return TRUE;
}

H3_ALIGN boolean h3_bitmap_identity(struct h3_cache *cache, long tag, unsigned char *identity)
{
	struct h3_cache_tag t;
	struct h3_resource r;
	struct memo_hash h;
	unsigned char data[0x30];
	unsigned long images, resource_list;
	long count, resources_count;
	char const *swap = getenv("HALO_H3_SWAP_AXES");
	int k;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'bitm' ||
		!h3_cache_block(cache, t.address + 0x60, 0x30, &count, &images) || count < 1 || !h3_cache_read(cache, images, 0x30, data) ||
		!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resource_list) || resources_count < 1 ||
		!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resource_list) & 0xFFFF), &r))
	{
		return FALSE;
	}
	memo_hash_begin(&h);
	memo_hash_number(&h, MEMO_MAKERS_VERSION);
	memo_hash_string(&h, h3_cache_tag_name(cache, tag));
	memo_hash_number(&h, h3_cache_is_x360(cache));
	memo_hash_number(&h, count);
	memo_hash_bytes(&h, data, sizeof(data));
	memo_hash_number(&h, format_plain_read());
	memo_hash_number(&h, !(swap && !atoi(swap)));
	memo_hash_number(&h, getenv("HALO_H3_BYTE_TEXELS_OLD") != NULL);
	memo_hash_string(&h, getenv("HALO_H3X_TILED_SIZE"));
	memo_hash_string(&h, getenv("HALO_H3X_INTERLEAVE"));
	memo_hash_number(&h, (long long)r.control_size);
	memo_hash_bytes(&h, r.control, r.control_size);
	memo_hash_number(&h, (long long)r.root);
	memo_hash_number(&h, r.type);
	for (k = 0; k < 2; k++)
	{
		unsigned char page[H3_CACHE_PAGE_RECORD_SIZE];
		unsigned long got = r.page[k] != NONE ? h3_cache_page_record(cache, r.page[k], page, sizeof(page)) : 0;

		memo_hash_number(&h, (long long)got);
		memo_hash_bytes(&h, page, got);
		memo_hash_number(&h, (long long)r.offset[k]);
		memo_hash_number(&h, (long long)r.size[k]);
		memo_hash_number(&h, (long long)r.part_size[k]);
	}
	h3_resource_free(&r);
	memo_hash_key(&h, identity);
	return TRUE;
}

/* ---------- public code: bitmaps read whole (h3_hud.c)

A bitmap tag's first image's top level as RGBA, for the HUD's sprite sheets
(ui\chud\bitmaps: DXT1/3/5 and A8R8G8B8, sides of any size): each tag's pages
asked for in one pass (h3_cache_pages_read). pixels[i] is NULL where a tag
could not be read; the caller frees with h3_bitmap_free. */

/* (h3_bitmaps_read_rgba: two-channel maps - V8U8, DXN: a distortion
particle's offsets - read too, their red and green, when set by its caller) */
boolean h3_bitmaps_two_channel = FALSE;

/* (h3_bitmap_image_read_rgba: the image of the bitmaps read, 0 their first) */
static long bitmaps_image_wanted;

/* (an Xbox 360 map's level of texels, not blocks - its 32-bit, 16-bit and half float maps, and
its one-byte ones (a8, y8, ay8: Halo 3's particle and beam sheets - the main menu's digging beam's
energy_braids, its flashes and smoke), read as 4-texel blocks of 16 bytes before: stripes - and
its bytes a texel; V8U8 when two-channel maps are asked for. Integration build: the campaign's
and the main menu's helpers of the same names made one - the union of their formats) */
H3_ALIGN static boolean texel_format(unsigned short format)
{
	return format == 10 || format == 11 || format == H3_FORMAT_ABGRFP16 || format == H3_FORMAT_A4R4G4B4 ||
		(format == H3_FORMAT_V8U8 && h3_bitmaps_two_channel) ||
		((format == H3_FORMAT_A8 || format == H3_FORMAT_Y8 || format == H3_FORMAT_AY8) && !getenv("HALO_H3_BYTE_TEXELS_OLD"));
}

H3_ALIGN static unsigned long texel_bytes(unsigned short format)
{
	return format == H3_FORMAT_ABGRFP16 ? 8 : format == H3_FORMAT_A8 || format == H3_FORMAT_Y8 || format == H3_FORMAT_AY8 ? 1 :
		format == H3_FORMAT_V8U8 || format == H3_FORMAT_A4R4G4B4 ? 2 : 4;
}

H3_ALIGN void h3_bitmaps_read_rgba(struct h3_cache *cache, long const *tags, long count, unsigned char **pixels, unsigned long *widths,
	unsigned long *heights)
{
	struct h3_page_request *requests = calloc((size_t)count + 1, sizeof(*requests));
	unsigned short *formats = calloc((size_t)count + 1, sizeof(*formats));
	long *owner = calloc((size_t)count + 1, sizeof(*owner));
	boolean *linear = calloc((size_t)count + 1, sizeof(*linear));
	boolean *swapped = calloc((size_t)count + 1, sizeof(*swapped));
	long i, request_count = 0;
	char why[H3_CACHE_WHY_SIZE];

	for (i = 0; i < count; i++)
		pixels[i] = NULL, widths[i] = heights[i] = 0;
	if (!requests || !formats || !owner || !linear || !swapped)
		goto done;
	for (i = 0; i < count; i++)
	{
		struct h3_cache_tag t;
		struct h3_resource r;
		long image_count, resources_count;
		unsigned long images, resource_list, w, h, bytes;
		unsigned char data[0x30];
		unsigned short format;
		int which;

		if (!h3_cache_tag_get(cache, tags[i], &t) || t.group_tag != 'bitm' ||
			!h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images) || image_count <= bitmaps_image_wanted ||
			!h3_cache_read(cache, images + 0x38 * (unsigned long)bitmaps_image_wanted, 0x30, data) ||
			!h3_cache_block(cache, t.address + 0x8C, 8, &resources_count, &resource_list) || resources_count < 1)
		{
			if (bitmaps_image_wanted && getenv("HALO_H3_MENU_LOG"))
				platform_log("h3 bitmaps: image %ld: not in its tag", bitmaps_image_wanted);
			continue;
		}
		/* (each image its own resource) */
		if (bitmaps_image_wanted && bitmaps_image_wanted < resources_count)
			resource_list += 8 * (unsigned long)bitmaps_image_wanted;
		else if (bitmaps_image_wanted)
			continue;
		w = (unsigned short)read16(data + 4);
		h = (unsigned short)read16(data + 6);
		format = (unsigned short)read16(data + 0xC);
		/* (the image's flags, 0xE: bit 2 "swap axes" - stored with its axes
		swapped: Halo 3's interface gradients, 640 x 1 as stored, are 1 x 640,
		top to bottom - the lobby's channel, the main menu's background, the
		start menu's. Drawn as stored they were vertical bands across the
		panels; transposed when read, below. HALO_H3_SWAP_AXES=0: as stored) */
		swapped[i] = (read16(data + 0xE) & 4) && !(getenv("HALO_H3_SWAP_AXES") && !atoi(getenv("HALO_H3_SWAP_AXES")));
		bytes = format == 10 || format == 11 ? w * h * 4 : mip_bytes(format, w, h);
		/* (a format of texels, not blocks: its texel's bytes a block) */
		/* (an Xbox 360 map's: its top level tiled, h3_x360.h - its tiles read,
		untiled below) */
		if (!bytes || w < 1 || h < 1 || w > 4096 || h > 4096 || ((format == H3_FORMAT_V8U8 || format == H3_FORMAT_DXN || format == H3_FORMAT_CTX1) && !h3_bitmaps_two_channel) ||
			!h3_cache_resource_get(cache, (long)(h3_cache_read32(cache, resource_list) & 0xFFFF), &r))
		{
			if (bitmaps_image_wanted && getenv("HALO_H3_MENU_LOG"))
				platform_log("h3 bitmaps: image %ld: %lux%lu format %u, resource %lx not read", bitmaps_image_wanted, w, h, (unsigned)format,
					(unsigned long)h3_cache_read32(cache, resource_list));
			continue;
		}
		/* (an Xbox 360 map's: its top level tiled, h3_x360.h - its tiles read,
		untiled below -, or linear where its resource says so: the small HUD
		sheets) */
		if (h3_cache_is_x360(cache))
		{
			unsigned long side = texel_format(format) ? 1 : 4;
			unsigned long block = side == 1 ? texel_bytes(format) : mip_bytes(format, 4, 4);

			linear[i] = !(h3_resource_read32(&r, H3X_TEXTURE_TILED_WORD) & H3X_TEXTURE_TILED_BIT);
			bytes = linear[i] ? h3x_linear_size((w + side - 1) / side, (h + side - 1) / side, block) :
				h3x_tiled_extent((w + side - 1) / side, (h + side - 1) / side, block);
		}
		/* (the top level: the optional page's first bytes when it has one that
		holds it, else the required page's) */
		which = r.page[1] != NONE && h3_resource_read32(&r, 0x14) >= bytes && r.size[1] >= bytes ? 1 : 0;
		if (bitmaps_image_wanted && getenv("HALO_H3_MENU_LOG"))
			platform_log("h3 bitmaps: image %ld: %lux%lu format %u, %lu bytes, pages %ld/%ld sizes %lu/%lu, linear %d", bitmaps_image_wanted, w, h,
				(unsigned)format, bytes, (long)r.page[0], (long)r.page[1], (unsigned long)r.size[0], (unsigned long)r.size[1], (int)linear[i]);
		if (r.page[which] != NONE && r.size[which] >= bytes)
		{
			requests[request_count].page = r.page[which];
			requests[request_count].offset = r.offset[which];
			requests[request_count].size = bytes;
			requests[request_count].out = malloc(bytes);
			if (requests[request_count].out)
			{
				owner[request_count] = i;
				formats[i] = format;
				widths[i] = w;
				heights[i] = h;
				request_count++;
			}
		}
		h3_resource_free(&r);
	}
	why[0] = 0;
	if (request_count && !h3_cache_pages_read(cache, requests, request_count, why, sizeof(why), NULL))
		platform_log("h3 bitmaps: %s", why);
	for (i = 0; i < request_count; i++)
	{
		long k = owner[i];
		unsigned long w = widths[k], h = heights[k], n;

		if (requests[i].got && requests[i].out && h3_cache_is_x360(cache))
		{
			unsigned long side = texel_format(formats[k]) ? 1 : 4;
			unsigned long block = side == 1 ? texel_bytes(formats[k]) : mip_bytes(formats[k], 4, 4);
			unsigned char *made = malloc(((w + side - 1) / side) * ((h + side - 1) / side) * block);

			if (made && (linear[k] ? h3x_unlinear : h3x_untile)(requests[i].out, requests[i].size, made, (w + side - 1) / side,
				(h + side - 1) / side, block, side == 1 && block == 4 ? 4 : block == 1 ? 1 : 2))
			{
				free(requests[i].out);
				requests[i].out = made;
				requests[i].size = ((w + side - 1) / side) * ((h + side - 1) / side) * block;
			}
			else
			{
				free(made);
				free(requests[i].out);
				requests[i].out = NULL;
			}
		}
		if (requests[i].got && requests[i].out)
		{
			if (formats[k] == H3_FORMAT_ABGRFP16)
			{
				/* (half floats, red green blue alpha, clamped to bytes) */
				unsigned char *out = requests[i].size >= w * h * 8 ? malloc(w * h * 4) : NULL;

				for (n = 0; out && n < w * h * 4; n++)
				{
					unsigned short half = (unsigned short)(requests[i].out[2 * n] | (requests[i].out[2 * n + 1] << 8));
					long exponent = (half >> 10) & 0x1F, mantissa = half & 0x3FF;
					float value = exponent == 0 ? (float)mantissa / 16777216.0f : exponent == 31 ? 1.0f :
						ldexpf(1.0f + (float)mantissa / 1024.0f, (int)exponent - 15);

					value = (half & 0x8000) ? 0.0f : value > 1.0f ? 1.0f : value;
					out[n] = (unsigned char)(255.0f * value + 0.5f);
				}
				pixels[k] = out;
			}
			else if (formats[k] == H3_FORMAT_V8U8 || formats[k] == H3_FORMAT_DXN || formats[k] == H3_FORMAT_CTX1)
			{
				/* (two channels, offsets: red and green, 0x80 none - V8U8's
				signed made so -, blue and alpha full) */
				unsigned char *out = requests[i].size >= mip_bytes(formats[k], w, h) ? malloc(w * h * 4) : NULL;

				/* (CTX1, the 360's: its x and y as decoded, blue and alpha full) */
				if (out && formats[k] == H3_FORMAT_CTX1)
				{
					unsigned char *xy = dxt_rgba(requests[i].out, requests[i].size, w, h, formats[k]);

					for (n = 0; xy && n < w * h; n++)
					{
						out[4 * n] = xy[4 * n];
						out[4 * n + 1] = xy[4 * n + 1];
						out[4 * n + 2] = out[4 * n + 3] = 255;
					}
					if (!xy)
					{
						free(out);
						out = NULL;
					}
					free(xy);
				}
				else if (out && formats[k] == H3_FORMAT_V8U8)
				{
					for (n = 0; n < w * h; n++)
					{
						out[4 * n] = (unsigned char)(requests[i].out[2 * n] ^ 0x80);
						out[4 * n + 1] = (unsigned char)(requests[i].out[2 * n + 1] ^ 0x80);
						out[4 * n + 2] = out[4 * n + 3] = 255;
					}
				}
				else if (out)
				{
					unsigned long bw = (w + 3) / 4, bh = (h + 3) / 4, bx, by;

					for (by = 0; by < bh; by++)
					{
						for (bx = 0; bx < bw; bx++)
						{
							unsigned char const *b = requests[i].out + 16 * (by * bw + bx);
							unsigned char red[16][4], green[16][4];
							unsigned long t;

							/* (a distortion map's: unsigned on the 360's files, 0x80 no offset - read
							signed, its still middle came out a full offset -; signed on MCC's, 0 no offset,
							made unsigned - read unsigned, Narrows' man cannon shimmer and every distortion
							ring were near full offsets everywhere, bright squares where they drew) */
							if (h3_cache_is_x360(cache))
							{
								dxt_alpha(b, red);
								dxt_alpha(b + 8, green);
							}
							else
							{
								dxn_channel(b, red);
								dxn_channel(b + 8, green);
							}
							for (t = 0; t < 16; t++)
							{
								unsigned long px = bx * 4 + (t & 3), py = by * 4 + (t >> 2);

								if (px < w && py < h)
								{
									out[4 * (py * w + px)] = red[t][3];
									out[4 * (py * w + px) + 1] = green[t][3];
									out[4 * (py * w + px) + 2] = out[4 * (py * w + px) + 3] = 255;
								}
							}
						}
					}
				}
				pixels[k] = out;
			}
			else if (formats[k] == 10 || formats[k] == 11)
			{
				unsigned char *out = malloc(w * h * 4);

				for (n = 0; out && n < w * h; n++)
				{
					unsigned char const *p = requests[i].out + 4 * n;

					out[4 * n] = p[2], out[4 * n + 1] = p[1], out[4 * n + 2] = p[0], out[4 * n + 3] = formats[k] == 10 ? 255 : p[3];
				}
				pixels[k] = out;
			}
			else
			{
				pixels[k] = dxt_rgba(requests[i].out, requests[i].size, w, h, formats[k]);
				/* (MCC's alpha-only maps are A8 where the Xbox 360's are DXT5A: the interface's black layers and the
				scopes' masks. They sample black there and here; read white, the pause menu was washed out) */
				if (pixels[k] && formats[k] == H3_FORMAT_A8 && !h3_cache_is_x360(cache))
				{
					for (n = 0; n < w * h; n++)
						pixels[k][4 * n] = pixels[k][4 * n + 1] = pixels[k][4 * n + 2] = 0;
				}
			}
		}
		free(requests[i].out);
		if (pixels[k] && swapped[k])
		{
			unsigned char *t = malloc(w * h * 4);
			unsigned long x, y;

			if (t)
			{
				for (y = 0; y < h; y++)
					for (x = 0; x < w; x++)
						memcpy(t + 4 * (x * h + y), pixels[k] + 4 * (y * w + x), 4);
				free(pixels[k]);
				pixels[k] = t;
				widths[k] = h;
				heights[k] = w;
			}
		}
		if (!pixels[k])
			widths[k] = heights[k] = 0;
	}
done:
	free(requests);
	free(formats);
	free(owner);
	free(linear);
	free(swapped);
}

/* one image of a bitmap (its index in the bitmap's images; each its own resource) as h3_bitmaps_read_rgba reads the first */
H3_ALIGN void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height)
{
	bitmaps_image_wanted = image > 0 ? image : 0;
	h3_bitmaps_read_rgba(cache, &tag, 1, pixels, width, height);
	bitmaps_image_wanted = 0;
}

H3_ALIGN void h3_bitmap_free(unsigned char *pixels)
{
	free(pixels);
}

H3_ALIGN void h3_spartan_geometry_deferred(boolean deferred)
{
	model_read_deferred = deferred;
}
