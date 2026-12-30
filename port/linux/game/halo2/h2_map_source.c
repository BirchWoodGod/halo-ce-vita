/*
H2_MAP_SOURCE.C

The map sources' features, layouts and subsystems (h2_map_source.h).

The Xbox's layouts are the retail maps' (build 02.09.27.09809), read from
the maps themselves; MCC's are those Halo 2 mode's makers were written
against. A subsystem is on for the Xbox's maps once a level with it was
made and played from them.
*/

/* ---------- headers */

#include "h2_map_source.h"
#include "h2_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (its buffers the level builder's allocator's, as h2_cache.c's - the
texture reads it frees and the images it gives the makers, who free them:
h2_build_heap.h) */
#undef malloc
#undef free
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
#define H2_BUILD_HEAP_WRAP
#include "h2_build_heap.h"

void platform_log(const char *format, ...);

/* ---------- constants */

static char const *const source_names[k_h2_map_source_kind_count] = {"Xbox", "MCC"};

static char const *const subsystem_names[k_h2_map_subsystem_count] =
{
	"campaign_bsps", "world_ahead", "hud", "bipeds", "weapons", "effects", "decorators", "loading",
	"script_text", "tag_window", "emblems", "bump_sidecar", "texture_sidecar", "bands", "described", "front_end",
};

static boolean const source_features[k_h2_map_source_kind_count][k_h2_map_feature_count] =
{
	/* the Xbox's */
	{
		FALSE, /* textures_dat */
		FALSE, /* resource_file_by_tag */
		FALSE, /* bsps_as_tags */
		TRUE,  /* string_ids */
		TRUE,  /* localized_strings */
		FALSE, /* animation_data_in_tag */
	},
	/* MCC's */
	{
		TRUE,
		TRUE,
		TRUE,
		TRUE,
		TRUE,
		TRUE,
	},
};

/* (what each maker is known to work on; MCC's all - they were written for it) */
static boolean const source_subsystems[k_h2_map_source_kind_count][k_h2_map_subsystem_count] =
{
	/* the Xbox's */
	{
		TRUE,  /* campaign_bsps */
		FALSE, /* world_ahead (reads BSPs as tags: MCC's) */
		TRUE,  /* hud */
		TRUE,  /* bipeds */
		TRUE,  /* weapons */
		TRUE,  /* effects */
		TRUE,  /* decorators */
		TRUE,  /* loading (mainmenu.map's globals\loading_screen bitmaps, decoded through the source) */
		TRUE,  /* script_text (the globals' language pack: its offsets the map file's) */
		FALSE, /* tag_window */
		TRUE,  /* emblems (shared.map's 16-bit 128-texel ones, made the file's size) */
		FALSE, /* bump_sidecar (textures.dat's) */
		FALSE, /* texture_sidecar (textures.dat's) */
		FALSE, /* bands */
		FALSE, /* described (made again from textures.dat at load) */
		TRUE,  /* front_end (mainmenu.map; the disc's fonts folder in the maps folder) */
	},
	/* MCC's */
	{
		TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	},
};

static struct h2_map_layout const source_layouts[k_h2_map_source_kind_count] =
{
	/* the Xbox's: a bitmap data element of 0x74 bytes, its resource at 0x1C
	and its size at 0x34; the lightmaps' palettes as they are */
	{0x74, 0x1C, 0x34, 4.0f, 1.0f, 1.0f, 0x6C, 2, 2, 0x64},
	/* MCC's: 0xA8, 0x38 and 0x50; its 32-bit pages toned down (h2_level.c) */
	{0xA8, 0x38, 0x50, 2.4f, 1.3f, 1.6f, 0x60, 1, 1, 0x68},
};

/* ---------- globals */

static struct
{
	boolean read;
	/* -1 the table's, 0 off, 1 on */
	signed char forced[k_h2_map_subsystem_count];
	signed char forced_all;
	boolean logged[k_h2_map_source_kind_count];
} overrides;

/* ---------- private code */

static void overrides_read(void)
{
	char const *setting = getenv("HALO_H2_SUBSYSTEMS");
	char word[64];
	long i;

	overrides.read = TRUE;
	overrides.forced_all = -1;
	memset(overrides.forced, -1, sizeof(overrides.forced));
	while (setting && *setting)
	{
		size_t n = strcspn(setting, ",");
		boolean on = TRUE;
		char const *name = word;

		if (n >= sizeof(word))
			n = sizeof(word) - 1;
		memcpy(word, setting, n);
		word[n] = 0;
		setting += n;
		if (*setting == ',')
			setting++;
		if (word[0] == '-')
			on = FALSE, name++;
		if (!strcmp(name, "all"))
		{
			overrides.forced_all = on ? 1 : 0;
			continue;
		}
		if (!strcmp(name, "none"))
		{
			overrides.forced_all = 0;
			continue;
		}
		for (i = 0; i < k_h2_map_subsystem_count; i++)
		{
			if (!strcmp(name, subsystem_names[i]))
				overrides.forced[i] = on ? 1 : 0;
		}
	}
}

/* ---------- public code */

enum h2_map_source_kind h2_map_source_kind(
	struct h2_cache const *cache)
{
	return cache && h2_cache_is_mcc(cache) ? _h2_map_source_mcc : _h2_map_source_xbox;
}

char const *h2_map_source_name(
	enum h2_map_source_kind kind)
{
	return kind >= 0 && kind < k_h2_map_source_kind_count ? source_names[kind] : "?";
}

boolean h2_map_source_has(
	struct h2_cache const *cache,
	enum h2_map_feature feature)
{
	if (feature < 0 || feature >= k_h2_map_feature_count)
		return FALSE;
	return source_features[h2_map_source_kind(cache)][feature];
}

struct h2_map_layout const *h2_map_source_layout(
	struct h2_cache const *cache)
{
	return &source_layouts[h2_map_source_kind(cache)];
}

unsigned long h2_map_source_animation_field(
	struct h2_cache const *cache,
	unsigned long mcc_offset)
{
	/* (the Xbox's entry: MCC's to 0x1F; MCC's loop frame 0x20, 0x22 and next
	variant 0x24 at 0x2E, 0x30 and 0x32 - between them its data's resource
	group and offset, where MCC has its data's size and address at 0x28 and
	0x2C -; MCC's 0x30 on 12 bytes on. Matched field by field on the same
	graphs of the retail Xbox and MCC maps) */
	if (h2_map_source_kind(cache) != _h2_map_source_xbox || mcc_offset < 0x20)
		return mcc_offset;
	if (mcc_offset < 0x26)
		return mcc_offset + 0x0E;
	if (mcc_offset < 0x30)
		return 0xFFFFFFFFUL;
	return mcc_offset + 0x0C;
}

boolean h2_map_source_supports(
	struct h2_cache const *cache,
	enum h2_map_subsystem subsystem)
{
	if (subsystem < 0 || subsystem >= k_h2_map_subsystem_count)
		return FALSE;
	if (!overrides.read)
		overrides_read();
	if (overrides.forced[subsystem] >= 0)
		return overrides.forced[subsystem] != 0;
	if (overrides.forced_all >= 0)
		return overrides.forced_all != 0;
	return source_subsystems[h2_map_source_kind(cache)][subsystem];
}

boolean h2_map_source_file_supports(
	char const *path,
	enum h2_map_subsystem subsystem)
{
	enum h2_map_source_kind kind = h2_cache_file_is_mcc(path) ? _h2_map_source_mcc : _h2_map_source_xbox;

	if (subsystem < 0 || subsystem >= k_h2_map_subsystem_count)
		return FALSE;
	if (!overrides.read)
		overrides_read();
	if (overrides.forced[subsystem] >= 0)
		return overrides.forced[subsystem] != 0;
	if (overrides.forced_all >= 0)
		return overrides.forced_all != 0;
	return source_subsystems[kind][subsystem];
}

void h2_map_source_log(
	struct h2_cache const *cache)
{
	enum h2_map_source_kind kind = h2_map_source_kind(cache);
	char on[512], off[512];
	long i;

	if (overrides.logged[kind])
		return;
	overrides.logged[kind] = TRUE;
	on[0] = off[0] = 0;
	for (i = 0; i < k_h2_map_subsystem_count; i++)
	{
		char *list = h2_map_source_supports(cache, (enum h2_map_subsystem)i) ? on : off;

		if (strlen(list) + strlen(subsystem_names[i]) + 2 < sizeof(on))
		{
			if (list[0])
				strcat(list, " ");
			strcat(list, subsystem_names[i]);
		}
	}
	platform_log("h2 map source: %s's map - subsystems on: %s; off: %s", h2_map_source_name(kind), on[0] ? on : "none",
		off[0] ? off : "none");
}

boolean dedicated_server_active(void); /* (port/common/server/host/dedicated.c) */

boolean h2_map_source_headless(void)
{
	static int headless = -1;

	if (headless < 0)
	{
		char const *setting = getenv("HALO_H2_HEADLESS");

		headless = dedicated_server_active() && !(setting && !atoi(setting));
		platform_log("h2 map source: %s", headless ? "a dedicated server: levels made without what only a screen needs" :
			"levels made in full");
	}
	return headless != 0;
}

/* ---------- public code: vertex buffers */

static short source_read16(unsigned char const *p)
{
	return (short)(p[0] | (p[1] << 8));
}

static void source_write_float(unsigned char *p, float f)
{
	memcpy(p, &f, 4);
}

/* a buffer's format the Xbox's alone: its MCC format and stride (0 none) */
static unsigned char xbox_format_made(unsigned char type, unsigned long stride, unsigned long *made_stride)
{
	if ((type == 0x02 && stride == 6) || (type == 0x04 && stride == 8))
		return *made_stride = 16, 0x02;
	if ((type == 0x06 && stride == 12) || (type == 0x08 && stride == 12) || (type == 0x0A && stride == 16))
		return *made_stride = 20, 0x04;
	if (type == 0x19 && stride == 4)
		return *made_stride = 8, 0x17;
	if (type == 0x1B && stride == 12)
		return *made_stride = 36, 0x19;
	return *made_stride = 0, 0;
}

/* a packed unit vector's component (bits wide, its top bit the sign: the
rest over the mask, less 1 when the sign is set - the Xbox's packed normals,
as this engine packs its own) */
static float packed_component(unsigned long raw, int bits)
{
	unsigned long sign = 1UL << (bits - 1), mask = sign - 1;
	float f = (float)(raw & mask) / (float)mask;

	return (raw & sign) ? f - 1.0f : f;
}

static void xbox_buffer_convert(unsigned char type, unsigned long stride, unsigned char const *in, unsigned long n,
	unsigned char *out)
{
	unsigned long v;

	if (type == 0x02 || type == 0x04)
	{
		/* (a rigid section's position - its node 0, the section's node
		map's first -, or a rigid boned one's, its node at 6) */
		memset(out, 0, n * 16);
		for (v = 0; v < n; v++)
		{
			unsigned char const *p = in + stride * v;
			int a;

			for (a = 0; a < 3; a++)
				source_write_float(out + 16 * v + 4 * a, (float)source_read16(p + 2 * a) / 32767.0f);
			out[16 * v + 12] = type == 0x04 ? p[6] : 0;
		}
	}
	else if (type == 0x06 || type == 0x08 || type == 0x0A)
	{
		/* (a skinned one's: 2 nodes and 2 weights after 2 bytes, 3 and 3
		right after it, or 4 and 4 after 2) */
		int nodes = type == 0x06 ? 2 : type == 0x08 ? 3 : 4;
		unsigned long node_at = type == 0x08 ? 6 : 8;

		memset(out, 0, n * 20);
		for (v = 0; v < n; v++)
		{
			unsigned char const *p = in + stride * v;
			int a;

			for (a = 0; a < 3; a++)
				source_write_float(out + 20 * v + 4 * a, (float)source_read16(p + 2 * a) / 32767.0f);
			for (a = 0; a < nodes; a++)
			{
				out[20 * v + 12 + a] = p[node_at + a];
				out[20 * v + 16 + a] = p[node_at + nodes + a];
			}
		}
	}
	else if (type == 0x1B)
	{
		/* (the normal, binormal and tangent packed 11:11:10 each, made 3
		floats each) */
		for (v = 0; v < 3 * n; v++)
		{
			unsigned long raw = (unsigned long)in[4 * v] | ((unsigned long)in[4 * v + 1] << 8) |
				((unsigned long)in[4 * v + 2] << 16) | ((unsigned long)in[4 * v + 3] << 24);

			source_write_float(out + 12 * v, packed_component(raw & 0x7FF, 11));
			source_write_float(out + 12 * v + 4, packed_component((raw >> 11) & 0x7FF, 11));
			source_write_float(out + 12 * v + 8, packed_component((raw >> 22) & 0x3FF, 10));
		}
	}
	else if (type == 0x19)
	{
		for (v = 0; v < n; v++)
		{
			source_write_float(out + 8 * v, (float)source_read16(in + 4 * v) / 32767.0f);
			source_write_float(out + 8 * v + 4, (float)source_read16(in + 4 * v + 2) / 32767.0f);
		}
	}
}

unsigned char *h2_map_source_section_vertices(
	struct h2_cache const *cache,
	unsigned char const *raw,
	unsigned long size,
	unsigned char const *descriptors,
	long count,
	unsigned char const **buffers,
	unsigned long *sizes,
	void *(*alloc)(unsigned long size))
{
	unsigned long extra = 0, at, made_stride;
	unsigned char *made;
	long k;

	if (h2_map_source_kind(cache) != _h2_map_source_xbox || !raw || !descriptors ||
		descriptors < raw || (unsigned long)(descriptors - raw) + 32UL * (unsigned long)count > size)
	{
		return NULL;
	}
	if (count > 8)
		count = 8;
	for (k = 0; k < count; k++)
	{
		unsigned long stride = descriptors[32 * k + 1];

		if (buffers[k] && stride && xbox_format_made(descriptors[32 * k], stride, &made_stride))
			extra += (sizes[k] / stride) * made_stride + 16;
	}
	if (!extra || !(made = alloc(size + extra)))
		return NULL;
	memcpy(made, raw, size);
	at = (size + 15) & ~15UL;
	for (k = 0; k < 8; k++)
	{
		if (buffers[k] && buffers[k] >= raw && buffers[k] < raw + size)
			buffers[k] = made + (buffers[k] - raw);
	}
	for (k = 0; k < count; k++)
	{
		unsigned char *d = made + (descriptors - raw) + 32 * k;
		unsigned long stride = d[1], n;
		unsigned char made_type;

		if (!buffers[k] || !stride || !(made_type = xbox_format_made(d[0], stride, &made_stride)))
			continue;
		n = sizes[k] / stride;
		if (at + n * made_stride > size + extra)
			break;
		xbox_buffer_convert(d[0], stride, buffers[k], n, made + at);
		buffers[k] = made + at;
		sizes[k] = n * made_stride;
		d[0] = made_type;
		d[1] = (unsigned char)made_stride;
		at += n * made_stride;
	}
	return made;
}

/* ---------- public code: bitmaps */

/* the Xbox's P8 bump maps' palette (format 17: a texel an index, the normal
its entry's red, green, blue - x, y, z -, A8R8G8B8): not in the maps, read
off them - each Xbox P8 bump texel's index against the same texel of MCC's
32-bit copy of that bitmap (matched over shared.map's
bump maps, 9 of them, all 256 indices, no index with two colours). Not Halo
CE's vector palette (bitmaps.c), whose flat normal is another index */
static unsigned long const source_p8_bump_palette[256] =
{
	0xFF7E7EFF, 0xFF7E7FFF, 0xFF7E80FF, 0xFF7E81FF, 0xFF7F7EFF, 0xFF7F7FFF, 0xFF7F80FF, 0xFF7F81FF,
	0xFF807EFF, 0xFF807FFF, 0xFF8080FF, 0xFF8081FF, 0xFF817EFF, 0xFF817FFF, 0xFF8180FF, 0xFF8181FF,
	0xFF7F82FF, 0xFF837FFF, 0xFF7D7FFF, 0xFF8183FF, 0xFF817CFF, 0xFF7C82FF, 0xFF8481FF, 0xFF7D7CFF,
	0xFF7F85FF, 0xFF847DFF, 0xFF7A80FF, 0xFF8484FF, 0xFF807AFF, 0xFF7C85FF, 0xFF877FFF, 0xFF7A7CFF,
	0xFF8288FF, 0xFF8479FF, 0xFF7883FF, 0xFF8884FF, 0xFF7C77FF, 0xFF7D89FF, 0xFF897BFF, 0xFF767DFF,
	0xFF8689FF, 0xFF8275FF, 0xFF7787FF, 0xFF8C81FF, 0xFF7877FF, 0xFF808DFF, 0xFF8977FF, 0xFF7381FF,
	0xFF8B88FF, 0xFF7E72FF, 0xFF788CFF, 0xFF8E7CFF, 0xFF7379FF, 0xFF858EFF, 0xFF8671FF, 0xFF7187FE,
	0xFF9085FE, 0xFF7871FE, 0xFF7C91FE, 0xFF8E76FE, 0xFF6E7EFE, 0xFF8C8EFE, 0xFF816DFE, 0xFF728EFE,
	0xFF937FFE, 0xFF7173FE, 0xFF8394FE, 0xFF8C6FFE, 0xFF6B85FE, 0xFF938BFE, 0xFF796BFE, 0xFF7794FE,
	0xFF9577FD, 0xFF6A78FD, 0xFF8B95FD, 0xFF8669FD, 0xFF6C8DFD, 0xFF9884FD, 0xFF716CFD, 0xFF7E99FD,
	0xFF936FFD, 0xFF6680FD, 0xFF9392FD, 0xFF7E65FD, 0xFF6F96FD, 0xFF9B7BFC, 0xFF6871FC, 0xFF879BFC,
	0xFF8D67FC, 0xFF658AFC, 0xFF9B8BFC, 0xFF7365FC, 0xFF779DFC, 0xFF9B71FC, 0xFF6279FC, 0xFF929AFC,
	0xFF8460FB, 0xFF6795FB, 0xFFA181FB, 0xFF6969FB, 0xFF81A1FB, 0xFF9666FB, 0xFF5E84FB, 0xFF9C94FB,
	0xFF785EFB, 0xFF6E9FFB, 0xFFA275FA, 0xFF5F71FA, 0xFF8EA2FA, 0xFF8D5DFA, 0xFF5F91FA, 0xFFA48AFA,
	0xFF6C60FA, 0xFF79A6FA, 0xFF9F68F9, 0xFF597DF9, 0xFF9B9DF9, 0xFF8058F9, 0xFF659EF9, 0xFFA97CF9,
	0xFF5F67F9, 0xFF87A9F8, 0xFF975CF8, 0xFF578BF8, 0xFFA694F8, 0xFF7157F8, 0xFF6FA8F8, 0xFFA86DF8,
	0xFF5673F7, 0xFF96A7F7, 0xFF8A54F7, 0xFF5B9AF7, 0xFFAE86F7, 0xFF625CF7, 0xFF7EAFF7, 0xFFA25EF6,
	0xFF5082F6, 0xFFA59FF6, 0xFF7A50F6, 0xFF64A8F6, 0xFFB075F6, 0xFF5567F5, 0xFF8FB0F5, 0xFF9552F5,
	0xFF5194F5, 0xFFB092F5, 0xFF6852F4, 0xFF72B2F4, 0xFFAC64F4, 0xFF4C77F4, 0xFFA1AAF4, 0xFF854AF4,
	0xFF58A5F3, 0xFFB780F3, 0xFF575BF3, 0xFF85B7F3, 0xFFA254F3, 0xFF498AF2, 0xFFB09EF2, 0xFF7149F2,
	0xFF65B3F2, 0xFFB66CF2, 0xFF4A6AF1, 0xFF99B5F1, 0xFF9248F1, 0xFF4C9EF1, 0xFFBB8DF0, 0xFF5D4FF0,
	0xFF78BCF0, 0xFFAF59F0, 0xFF427DF0, 0xFFACACEF, 0xFF7D42EF, 0xFF58B0EF, 0xFFBF78EF, 0xFF4C5CEE,
	0xFF8EBFEE, 0xFFA048EE, 0xFF4294EE, 0xFFBB9CED, 0xFF6743ED, 0xFF69BEED, 0xFFBB61ED, 0xFF3F6FED,
	0xFFA4B9EC, 0xFF8C3DEC, 0xFF4AAAEC, 0xFFC486EB, 0xFF514DEB, 0xFF80C5EB, 0xFFAF4DEB, 0xFF3A86EA,
	0xFFB8ABEA, 0xFF743AEA, 0xFF5ABCEA, 0xFFC56DE9, 0xFF405FE9, 0xFF99C4E9, 0xFF9C3DE9, 0xFF3E9FE8,
	0xFFC696E8, 0xFF5B40E8, 0xFF70C9E7, 0xFFBD55E7, 0xFF3576E7, 0xFFB1BAE7, 0xFF8334E6, 0xFF4AB6E6,
	0xFFCD7DE6, 0xFF454EE5, 0xFF8ACDE5, 0xFFAD40E5, 0xFF3391E4, 0xFFC4A7E4, 0xFF6834E4, 0xFF5EC8E3,
	0xFFCA61E3, 0xFF3465E3, 0xFFA5C8E3, 0xFF9531E2, 0xFF3BACE2, 0xFFD18EE2, 0xFF4E3FE1, 0xFF79D3E1,
	0xFFBD48E1, 0xFF2C80E0, 0xFFBEB9E0, 0xFF792CE0, 0xFF4CC3DF, 0xFFD471DF, 0xFF3852DF, 0xFF96D3DE,
	0xFFA833DE, 0xFF2F9EDD, 0xFFD1A1DD, 0xFF5B31DD, 0xFF66D4DC, 0xFFCC54DC, 0xFF296DDC, 0xFFB3C9DB,
	0xFF8C27DB, 0xFF3BBADB, 0xFFDA84DA, 0xFF4040DA, 0xFF84DBD9, 0xFFBB3AD9, 0xFF258CD9, 0xFFCBB5D8,
	0xFF6C26D8, 0xFF52D0D8, 0xFFD964D7, 0xFF2B59D7, 0xFFA4D7D6, 0xFFA027D6, 0xFF2CACD6, 0x008080FF,
};

unsigned long const *h2_map_source_p8_bump_palette(
	void)
{
	return source_p8_bump_palette;
}

boolean h2_map_source_bitmap_image(
	struct h2_cache *cache,
	unsigned long bitmap_address,
	long index,
	struct h2_map_bitmap_image *image)
{
	struct h2_map_layout const *layout = h2_map_source_layout(cache);
	long count;
	unsigned long images;
	unsigned char const *e;

	memset(image, 0, sizeof(*image));
	if (!h2_cache_block(cache, bitmap_address + 0x44, layout->bitmap_data_size, &count, &images) || index < 0 || index >= count ||
		!(e = h2_cache_at(cache, images + layout->bitmap_data_size * (unsigned long)index, layout->bitmap_data_size)))
	{
		return FALSE;
	}
	image->width = (unsigned short)source_read16(e + 4);
	image->height = (unsigned short)source_read16(e + 6);
	image->depth = (unsigned short)source_read16(e + 8);
	image->type = (unsigned short)source_read16(e + 0xA);
	image->format = (unsigned short)source_read16(e + 0xC);
	image->flags = (unsigned short)source_read16(e + 0xE);
	image->mipmaps = (unsigned short)source_read16(e + 0x12);
	memcpy(&image->reference, e + layout->bitmap_data_reference, 4);
	memcpy(&image->size, e + layout->bitmap_data_bytes, 4);
	return image->width && image->height;
}

enum
{
	/* (the largest side of a bitmap the readers take: Halo 2's largest are 2048) */
	H2_MAP_SOURCE_LARGEST_SIDE = 8192,
};

/* (the Xbox's swizzle: square tiles of the smaller side, Morton order) */
static unsigned long source_morton(unsigned long x, unsigned long y)
{
	unsigned long m = 0, bit;

	for (bit = 0; bit < 16; bit++)
		m |= ((x >> bit) & 1) << (2 * bit) | ((y >> bit) & 1) << (2 * bit + 1);
	return m;
}

static unsigned long source_texel_bytes(unsigned short format)
{
	switch (format)
	{
	case 10: case 11: return 4;     /* x8r8g8b8, a8r8g8b8 */
	case 3: case 6: case 8: case 9: case 22: return 2;   /* a8y8, r5g6b5, a1r5g5b5, a4r4g4b4, v8u8 */
	case 0: case 1: case 2: case 17: return 1;   /* a8, y8, ay8, p8 */
	default: return 0;
	}
}

unsigned char *h2_map_source_bitmap_top(
	struct h2_cache *cache,
	struct h2_map_bitmap_image const *image,
	unsigned long *bytes)
{
	unsigned long got = 0, top, texel = source_texel_bytes(image->format), w = image->width, h = image->height, y;
	unsigned char *pixels = h2_cache_texture_read(cache, image->reference, image->size, &got), *out;
	boolean dxt = image->format == 14 || image->format == 15 || image->format == 16;

	*bytes = 0;
	if (!pixels)
		return NULL;
	/* (no side past the largest a bitmap has, so that the sizes below stay
	in 32 bits) */
	if (w > H2_MAP_SOURCE_LARGEST_SIDE || h > H2_MAP_SOURCE_LARGEST_SIDE)
	{
		free(pixels);
		return NULL;
	}
	top = dxt ? ((w + 3) / 4) * ((h + 3) / 4) * (image->format == 14 ? 8UL : 16UL) : w * h * texel;
	if (!top || got < top)
	{
		free(pixels);
		return NULL;
	}
	/* (the Xbox's uncompressed texels swizzled - flags bit 3 -: made linear) */
	if (!dxt && h2_map_source_kind(cache) == _h2_map_source_xbox && (image->flags & 8))
	{
		unsigned long m = w < h ? w : h, x;

		/* (the Xbox swizzles only sides of a power of two) */
		if ((w & (w - 1)) || (h & (h - 1)))
		{
			free(pixels);
			return NULL;
		}
		if (!(out = malloc(top)))
		{
			free(pixels);
			return NULL;
		}
		for (y = 0; y < h; y++)
		{
			for (x = 0; x < w; x++)
			{
				unsigned long from = (x / m + (y / m) * (w / m)) * m * m + source_morton(x % m, y % m);

				memcpy(out + texel * (y * w + x), pixels + texel * from, texel);
			}
		}
		free(pixels);
		pixels = out;
	}
	/* (the Xbox's linear texels - not a power of two, flags bit 3 clear -
	rows 64 bytes aligned: its 83x83 motion sensor's rows 384 bytes apart)
	made rows of their own width */
	else if (!dxt && h2_map_source_kind(cache) == _h2_map_source_xbox && !(image->flags & 8))
	{
		unsigned long pitch = (w * texel + 63) & ~63UL;

		if (pitch != w * texel && got >= pitch * h)
		{
			for (y = 1; y < h; y++)
				memmove(pixels + y * w * texel, pixels + y * pitch, w * texel);
		}
	}
	*bytes = top;
	return pixels;
}

/* a 5:6:5 colour's B G R */
static void source_565(unsigned int c, unsigned char *bgr)
{
	bgr[2] = (unsigned char)((c >> 11) * 255 / 31);
	bgr[1] = (unsigned char)(((c >> 5) & 63) * 255 / 63);
	bgr[0] = (unsigned char)((c & 31) * 255 / 31);
}

static void source_dxt_block(unsigned short format, unsigned char const *block, unsigned char out[16][4])
{
	unsigned char const *colour = format == 14 ? block : block + 8;
	unsigned int c0 = colour[0] | (colour[1] << 8), c1 = colour[2] | (colour[3] << 8);
	unsigned long bits = (unsigned long)colour[4] | ((unsigned long)colour[5] << 8) | ((unsigned long)colour[6] << 16) |
		((unsigned long)colour[7] << 24);
	unsigned char palette[4][4];
	int i, k;

	source_565(c0, palette[0]);
	source_565(c1, palette[1]);
	palette[0][3] = palette[1][3] = palette[2][3] = 255;
	palette[3][3] = 255;
	for (k = 0; k < 3; k++)
	{
		if (c0 > c1 || format != 14)
		{
			palette[2][k] = (unsigned char)((2 * palette[0][k] + palette[1][k]) / 3);
			palette[3][k] = (unsigned char)((palette[0][k] + 2 * palette[1][k]) / 3);
		}
		else
		{
			palette[2][k] = (unsigned char)((palette[0][k] + palette[1][k]) / 2);
			palette[3][k] = 0;
		}
	}
	if (format == 14 && c0 <= c1)
		palette[3][3] = 0;
	for (i = 0; i < 16; i++)
		memcpy(out[i], palette[(bits >> (2 * i)) & 3], 4);
	if (format == 15)
	{
		for (i = 0; i < 16; i++)
			out[i][3] = (unsigned char)(((block[i / 2] >> (4 * (i & 1))) & 15) * 17);
	}
	else if (format == 16)
	{
		unsigned char a[8];
		unsigned long long indices = 0;

		a[0] = block[0];
		a[1] = block[1];
		for (k = 0; k < 6; k++)
			indices |= (unsigned long long)block[2 + k] << (8 * k);
		if (a[0] > a[1])
		{
			for (k = 1; k < 7; k++)
				a[k + 1] = (unsigned char)((a[0] * (7 - k) + a[1] * k) / 7);
		}
		else
		{
			for (k = 1; k < 5; k++)
				a[k + 1] = (unsigned char)((a[0] * (5 - k) + a[1] * k) / 5);
			a[6] = 0;
			a[7] = 255;
		}
		for (i = 0; i < 16; i++)
			out[i][3] = a[(indices >> (3 * i)) & 7];
	}
}

unsigned char *h2_map_source_bitmap_bgra(
	struct h2_cache *cache,
	struct h2_map_bitmap_image const *image)
{
	unsigned long bytes = 0, w = image->width, h = image->height, x, y;
	unsigned short format = image->format;
	unsigned char *top, *out;

	if (!(format == 0 || format == 1 || format == 2 || format == 3 || format == 6 || format == 8 || format == 9 || format == 10 ||
			format == 11 || format == 14 || format == 15 || format == 16 || (format == 17 && h2_map_source_kind(cache) == _h2_map_source_xbox)) ||
		!(top = h2_map_source_bitmap_top(cache, image, &bytes)))
	{
		return NULL;
	}
	if (!(out = malloc(w * h * 4)))
	{
		free(top);
		return NULL;
	}
	if (format == 14 || format == 15 || format == 16)
	{
		unsigned long block_size = format == 14 ? 8 : 16, wide = (w + 3) / 4;

		for (y = 0; y < (h + 3) / 4; y++)
		{
			for (x = 0; x < wide; x++)
			{
				unsigned char texels[16][4];
				int i;

				source_dxt_block(format, top + block_size * (y * wide + x), texels);
				for (i = 0; i < 16; i++)
				{
					unsigned long px = 4 * x + (i & 3), py = 4 * y + (i >> 2);

					if (px < w && py < h)
						memcpy(out + 4 * (py * w + px), texels[i], 4);
				}
			}
		}
	}
	else
	{
		unsigned long i, n = w * h;

		for (i = 0; i < n; i++)
		{
			unsigned char *o = out + 4 * i;
			unsigned char const *p;
			unsigned int v;

			switch (format)
			{
			case 10: case 11:
				memcpy(o, top + 4 * i, 4);
				if (format == 10)
					o[3] = 255;
				break;
			case 17:  /* the Xbox's p8 bump: its palette's entry (A R G B: index 255 the cut-out, alpha 0) */
				v = (unsigned int)source_p8_bump_palette[top[i]];
				o[0] = (unsigned char)(v & 255), o[1] = (unsigned char)(v >> 8 & 255);
				o[2] = (unsigned char)(v >> 16 & 255), o[3] = (unsigned char)(v >> 24 & 255);
				break;
			case 0:   /* a8 */
				o[0] = o[1] = o[2] = 255, o[3] = top[i];
				break;
			case 1:   /* y8 */
				o[0] = o[1] = o[2] = top[i], o[3] = 255;
				break;
			case 2:   /* ay8: the one byte both */
				o[0] = o[1] = o[2] = o[3] = top[i];
				break;
			case 3:   /* a8y8 */
				p = top + 2 * i;
				o[0] = o[1] = o[2] = p[0], o[3] = p[1];
				break;
			case 6:   /* r5g6b5 */
				v = top[2 * i] | (top[2 * i + 1] << 8);
				source_565(v, o);
				o[3] = 255;
				break;
			case 8:   /* a1r5g5b5 */
				v = top[2 * i] | (top[2 * i + 1] << 8);
				o[2] = (unsigned char)(((v >> 10) & 31) * 255 / 31);
				o[1] = (unsigned char)(((v >> 5) & 31) * 255 / 31);
				o[0] = (unsigned char)((v & 31) * 255 / 31);
				o[3] = (v & 0x8000) ? 255 : 0;
				break;
			default:  /* a4r4g4b4 */
				v = top[2 * i] | (top[2 * i + 1] << 8);
				o[0] = (unsigned char)((v & 15) * 17);
				o[1] = (unsigned char)(((v >> 4) & 15) * 17);
				o[2] = (unsigned char)(((v >> 8) & 15) * 17);
				o[3] = (unsigned char)(((v >> 12) & 15) * 17);
				break;
			}
		}
	}
	free(top);
	return out;
}

/* ---------- public code: fonts */

/* (the fonts' files are the host's: the C library's fopen, not the game's
path-translating one) */
#undef fopen

static boolean source_file_exists(char const *folder, char const *file)
{
	char path[1200];
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", folder, file);
	if (!(f = fopen(path, "rb")))
		return FALSE;
	fclose(f);
	return TRUE;
}

boolean h2_map_source_fonts_folder(
	char const *maps_folder,
	char *out,
	long out_size)
{
	char folder[1100];

	snprintf(folder, sizeof(folder), "%s/fonts", maps_folder);
	if (!source_file_exists(folder, "font_table.txt"))
		return FALSE;
	snprintf(out, (size_t)out_size, "%s", folder);
	return TRUE;
}

/* a table's line index (FALSE: none) */
static boolean source_table_line(char const *folder, char const *table, long index, char *name, long name_size)
{
	char path[1200], line[128];
	FILE *file;
	long k = 0;
	boolean found = FALSE;

	snprintf(path, sizeof(path), "%s/%s", folder, table);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	while (fgets(line, sizeof(line), file))
	{
		size_t n = strlen(line);

		while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' '))
			line[--n] = 0;
		if (k++ == index && n)
		{
			snprintf(name, (size_t)name_size, "%s", line);
			found = strchr(line, '/') == NULL && strchr(line, '\\') == NULL && strstr(line, "..") == NULL;
			break;
		}
	}
	fclose(file);
	return found;
}

boolean h2_map_source_font_file(
	char const *folder,
	long index,
	char *name,
	long name_size)
{
	return source_table_line(folder, "font_table.txt", index, name, name_size);
}
