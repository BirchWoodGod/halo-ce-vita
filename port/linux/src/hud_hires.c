/*
HUD_HIRES.C

The high-res HUD's textures (hud_hires.h): which one stands for a bitmap being
uploaded, and each one's GL texture.

Which bitmap is at an address the game knows (from the loaded map's tags:
port/linux/game/hud_hires_tags.c). Each texture is uploaded from its PNG when
first drawn and kept: up to 84 of the HUD's, about 80 MB with their mip
levels, though a game draws only some (the scopes' only when zoomed), and
the titles of the menus shown, about 3 MB each (11 MB for the carnage
report's, a whole panel). The HUD's PNGs in a map are decoded as it loads,
on a thread of their own, so that the HUD's first frame only uploads them
(decoding them there held that frame up); what is decoded and not drawn is
let go when the map is unloaded.
They are drawn with linear filtering and their mip levels (d3d8_gl.c,
configure_sampler), as they are larger than they appear.

The PNGs are the ones tools/hud_assets.py and title_assets.py write, so only
what they write is read: 8-bit RGBA, not interlaced, its data inflated with
the port's zlib (port/third_party/zlib: a menus folder's PNGs are anyone's).
*/

#include "hud_hires.h"
#include "platform.h"
#include "port_config.h"
#include "port_mods.h"
#include "title_tool.h"
#include "xgpu.h"

#include "zlib_prefixed.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the game's (port/linux/game/hud_hires_tags.c) */
long hud_hires_asset_at(unsigned long address, long width, long height);
#ifdef HALO_MODS
/* (port/common/content/game/mod_hud_pictures.c) */
long mod_hud_picture_at(unsigned long address, long width, long height);
#endif

/* (the HUD's, both sets of titles and the MCC maps' sheets: 84, 35, 35
and 80 now; the titles made from the player's files are counted apart) */
#define MAXIMUM_TEXTURES 256
/* a PNG's inflated rows and its texels, which are held at once: 128 MB for
a 4096 by 4096 sheet (the largest shipped, 2048 by 2048, takes 32 MB), and
no more for a small file that names a large size (a menus folder's) */
#define MAXIMUM_DECODED_SIZE (192UL << 20)

/* a texture's PNG decoded ahead of its first draw (decode_state) */
enum
{
	_decode_none,
	_decode_queued,
	_decode_decoding,
	_decode_done,
};

static struct
{
	unsigned int texture;
	unsigned long levels;
	int failed;
	int other_pixels_logged;
	/* (decoded ahead: these, the decoding thread's until it is done, under
	decode_lock) */
	int decode_state;
	unsigned char *pixels;
	unsigned long width, height;
} textures[MAXIMUM_TEXTURES];

/* (the thread, detached, is waited for by its decode_running) */
static pthread_mutex_t decode_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t decode_finished = PTHREAD_COND_INITIALIZER;
static int decode_running, decode_stopping;

static unsigned char *png_decode(const unsigned char *data, unsigned long size, unsigned long *png_width,
	unsigned long *png_height);
static unsigned long big_endian_long(const unsigned char *bytes);
static unsigned int png_pixels_texture(unsigned char *pixels, unsigned long width, unsigned long height,
	unsigned long *levels);

long hud_hires_asset_count(void)
{
	return hud_hires_embedded_count < MAXIMUM_TEXTURES ? (long)hud_hires_embedded_count : MAXIMUM_TEXTURES;
}

char const *hud_hires_asset_tag(long asset)
{
	return hud_hires_embedded[asset].tag;
}

long hud_hires_asset_bitmap(long asset)
{
	return hud_hires_embedded[asset].bitmap;
}

/* whether the texture can stand for a bitmap of this size: a whole multiple
of it, the same both ways */
long hud_hires_asset_fits(long asset, long width, long height)
{
	const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];

	return width > 0 && height > 0 && embedded->width % width == 0 && embedded->height % height == 0 &&
		embedded->width / width == embedded->height / height && embedded->width / width > 1;
}

long hud_hires_asset_mcc(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].mcc;
}

static int hud_enabled, titles_enabled, titles_cyborg, titles_from_files;
static unsigned long settings_changes;

/* the settings read again when the configuration has changed, counted when
either is not as it was */
static void settings_read(void)
{
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		int hud = config_boolean("display.high_res_hud");
		int titles = config_boolean("display.high_res_text");
		const char *title_font = config_string("display.title_font");
		int cyborg = title_font && !strcmp(title_font, "cyborg");
		int from_files = title_font && !strcmp(title_font, "halo");

		if (read_at != (unsigned long)-1 && (hud != hud_enabled || titles != titles_enabled || cyborg != titles_cyborg ||
			from_files != titles_from_files))
			settings_changes++;
		read_at = config_changes();
		hud_enabled = hud;
		titles_enabled = titles;
		titles_cyborg = cyborg;
		titles_from_files = from_files;
	}
}

unsigned long hud_hires_settings(void)
{
	settings_read();
	return settings_changes;
}

/* ---------- the mods' pictures

A mod's high-res picture of one of the map's HUD bitmaps
(port/common/content/game/mod_hud_pictures.c) stands for it as the HUD's own
textures do, as asset MOD_PICTURES + its slot here: read from its file when
first asked for, made a texture when first drawn, and kept while its file
is as it was (a few: a mod replaces few HUD bitmaps). Based on work by Guven
and chester (OpenCE #918), relicensed under their 12-05 grant. */

#define MOD_PICTURES (2 * MAXIMUM_TEXTURES)
#define MOD_PICTURE_COUNT 32
/* the largest file read (a 2048 by 2048 picture is a few MB) */
#define MAXIMUM_MOD_PNG_SIZE (16UL << 20)

static struct
{
	char *path;
	unsigned long size, stamp[2];
	/* the picture's size, from its header */
	unsigned long width, height;
	unsigned char *png;
	unsigned int texture;
	unsigned long levels;
	int failed;
	/* (its misfit said once) */
	int misfit_logged;
} mod_pictures[MOD_PICTURE_COUNT];

void hud_hires_mod_pictures_changed(void)
{
	settings_changes++;
}

static int mod_picture_asset(long asset)
{
	return asset >= MOD_PICTURES && asset < MOD_PICTURES + MOD_PICTURE_COUNT && mod_pictures[asset - MOD_PICTURES].path;
}

#ifdef HALO_MODS
/* the slot of the mods' file's picture (read now if it is new or changed),
if it can stand for a bitmap of this size, else -1 */
static long mod_picture_slot(long file, unsigned long width, unsigned long height)
{
	static int mod_pictures_full_logged;
	const char *path = port_mods_file_path(file);
	unsigned long size, stamp[2];
	long index, slot = -1;

	if (!path || !port_mods_file_stamp(file, &size, stamp) || !width || !height)
		return -1;
	for (index = 0; index < MOD_PICTURE_COUNT; index++)
	{
		if (mod_pictures[index].path && !strcmp(mod_pictures[index].path, path))
		{
			slot = index;
			break;
		}
		if (slot < 0 && !mod_pictures[index].path)
			slot = index;
	}
	if (slot < 0)
	{
		if (!mod_pictures_full_logged)
			platform_log("mods: more than %d HUD pictures drawn: %s's bitmap is drawn as it is", MOD_PICTURE_COUNT, path);
		mod_pictures_full_logged = 1;
		return -1;
	}
	/* (new, or its file changed: read again; a texture made of the old one is
	kept, as a draw may still hold it, and not drawn again) */
	if (!mod_pictures[slot].path || mod_pictures[slot].size != size || mod_pictures[slot].stamp[0] != stamp[0] ||
		mod_pictures[slot].stamp[1] != stamp[1])
	{
		unsigned char *png;

		free(mod_pictures[slot].png);
		if (!mod_pictures[slot].path)
		{
			mod_pictures[slot].path = malloc(strlen(path) + 1);
			if (!mod_pictures[slot].path)
				return -1;
			strcpy(mod_pictures[slot].path, path);
		}
		mod_pictures[slot].size = size;
		mod_pictures[slot].stamp[0] = stamp[0];
		mod_pictures[slot].stamp[1] = stamp[1];
		mod_pictures[slot].png = NULL;
		mod_pictures[slot].texture = 0;
		mod_pictures[slot].failed = 1;
		mod_pictures[slot].misfit_logged = 0;
		png = size >= 33 && size <= MAXIMUM_MOD_PNG_SIZE ? malloc(size) : NULL;
		/* (8-bit RGBA, not interlaced: what png_decode reads) */
		if (!png || !port_mods_file_read(file, 0, png, size) || memcmp(png, "\x89PNG\r\n\x1a\n", 8) ||
			memcmp(png + 12, "IHDR", 4) || png[24] != 8 || png[25] != 6 || png[28] != 0)
		{
			platform_log("mods: %s is not an 8-bit RGBA PNG: its bitmap is drawn as it is", path);
			free(png);
			return -1;
		}
		mod_pictures[slot].png = png;
		mod_pictures[slot].width = big_endian_long(png + 16);
		mod_pictures[slot].height = big_endian_long(png + 20);
		mod_pictures[slot].failed = 0;
	}
	if (mod_pictures[slot].failed)
		return -1;
	/* (a whole multiple of the bitmap's size, the same both ways, as the
	HUD's own textures are: hud_hires_asset_fits) */
	if (mod_pictures[slot].width % width || mod_pictures[slot].height % height ||
		mod_pictures[slot].width / width != mod_pictures[slot].height / height || mod_pictures[slot].width / width < 2)
	{
		if (!mod_pictures[slot].misfit_logged)
			platform_log("mods: %s is %lux%lu, not a multiple of its %lux%lu bitmap: the bitmap is drawn as it is",
				path, mod_pictures[slot].width, mod_pictures[slot].height, width, height);
		mod_pictures[slot].misfit_logged = 1;
		return -1;
	}
	return slot;
}
#endif

int hud_hires_title_font_cyborg(void)
{
#ifdef HALO_CONSOLE_NO_TITLE_CHOICE
	/* (a console has the classic titles alone: a "cyborg" in its
	config.toml changes nothing, its overlay's titles included) */
	return 0;
#else
	settings_read();
	return titles_cyborg;
#endif
}

/* whether the asset is a title of the cyborg set, which stands in for its
classic one (hud_hires_tags.c leaves it out of a map's bitmaps) */
long hud_hires_asset_alternate(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].title == 2;
}

/* the cyborg set's title for a classic one, or the classic one itself if
the build has no cyborg set (HALO_CONSOLE_NO_TITLE_CHOICE) */
static long cyborg_title(long asset)
{
	const struct hud_hires_embedded *classic = &hud_hires_embedded[asset];
	long other;

	for (other = 0; other < hud_hires_asset_count(); other++)
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[other];

		if (embedded->title == 2 && embedded->bitmap == classic->bitmap && embedded->crc == classic->crc &&
			!strcmp(embedded->tag, classic->tag))
		{
			return other;
		}
	}
	return asset;
}

/* ---------- the titles from the player's own files (display.title_font =
"halo": title_tool.h). A classic title the tool makes is found as
GENERATED + its asset, its texture made from the player's ui.map when first
drawn and kept */

#define GENERATED MAXIMUM_TEXTURES

#ifdef HALO_TITLE_CHOICE
static struct title_tool *title_tool;
static int title_tool_tried;
/* each classic title's in title_tool_titles, or -1 */
static long title_tool_index[MAXIMUM_TEXTURES];
static struct
{
	unsigned int texture;
	unsigned long levels;
	int failed;
} generated[MAXIMUM_TEXTURES];

/* the tool, made from the ui.map once, the first time a title is wanted */
static void title_tool_load(void)
{
	char path[1024];
	long asset, index;
	clock_t started = clock();

	if (title_tool_tried)
		return;
	title_tool_tried = 1;
	for (asset = 0; asset < MAXIMUM_TEXTURES; asset++)
		title_tool_index[asset] = -1;
	platform_translate_path("d:\\maps\\ui.map", path, sizeof(path));
	title_tool = title_tool_new(path, title_tool_titles, (long)title_tool_title_count);
	if (!title_tool)
	{
		platform_log("titles: none could be made from ui.map (its titles are not the English ones): "
			"the classic ones are drawn");
		return;
	}
	for (asset = 0; asset < hud_hires_asset_count(); asset++)
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];

		if (embedded->title != 1)
			continue;
		for (index = 0; index < (long)title_tool_title_count; index++)
		{
			const struct title_tool_title *title = &title_tool_titles[index];

			if (title->bitmap == embedded->bitmap && title->crc == embedded->crc && !strcmp(title->tag, embedded->tag) &&
				title_tool_has(title_tool, index))
				title_tool_index[asset] = index;
		}
	}
	platform_log("titles: Halo's titles made from ui.map in %ld ms",
		(long)((clock() - started) * 1000 / CLOCKS_PER_SEC));
}

/* the title from the player's files standing for a classic one, or the
classic one itself (the tool cannot make it) */
static long from_files_title(long asset)
{
	title_tool_load();
	if (title_tool_index[asset] < 0 || generated[asset].failed)
		return asset;
	return GENERATED + asset;
}

static unsigned int from_files_texture(long asset, unsigned long *levels)
{
	unsigned long width = 0, height = 0;
	unsigned char *pixels;

	if (generated[asset].failed)
		return 0;
	if (!generated[asset].texture)
	{
		pixels = title_tool_render(title_tool, title_tool_index[asset], &width, &height);
		generated[asset].texture = png_pixels_texture(pixels, width, height, &generated[asset].levels);
		if (!generated[asset].texture)
		{
			platform_log("titles: could not make %s bitmap %d from ui.map", hud_hires_embedded[asset].tag,
				hud_hires_embedded[asset].bitmap);
			generated[asset].failed = 1;
			return 0;
		}
	}
	*levels = generated[asset].levels;
	return generated[asset].texture;
}
#endif

long hud_hires_override_find(unsigned long address, unsigned long width, unsigned long height,
	unsigned long level0_size)
{
	long asset;

	settings_read();
	if (!hud_enabled && !titles_enabled)
		return -1;
#ifdef HALO_MODS
	/* (a mod's picture of the bitmap first: the HUD's, any pixels) */
	if (hud_enabled)
	{
		long file = mod_hud_picture_at(address, (long)width, (long)height);
		long slot = file >= 0 ? mod_picture_slot(file, width, height) : -1;

		if (slot >= 0)
			return MOD_PICTURES + slot;
	}
#endif
	asset = hud_hires_asset_at(address, (long)width, (long)height);
	if (asset < 0 || asset >= hud_hires_asset_count())
		return -1;
	if (!(hud_hires_embedded[asset].title ? titles_enabled : hud_enabled))
		return -1;
	/* (display.title_font's set) */
	if (hud_hires_embedded[asset].title == 1 && hud_hires_title_font_cyborg())
		asset = cyborg_title(asset);
#ifdef HALO_64BIT
	/* (an Xbox address: the texture's pixels in the contiguous memory) */
	if (crc32(0L, (const Bytef *)xbox_pointer(address), (uInt)level0_size) != hud_hires_embedded[asset].crc)
#else
	if (crc32(0L, (const Bytef *)address, (uInt)level0_size) != hud_hires_embedded[asset].crc)
#endif
	{
		if (!textures[asset].other_pixels_logged)
		{
			platform_log("high-res hud: %s bitmap %d is not the one its texture was drawn for here "
				"(another language's or a modified map): drawn as it is",
				hud_hires_embedded[asset].tag, hud_hires_embedded[asset].bitmap);
			textures[asset].other_pixels_logged = 1;
		}
		return -1;
	}
#ifdef HALO_TITLE_CHOICE
	/* (display.title_font = "halo": the classic title's, from the player's
	ui.map, where the tool can make it) */
	if (hud_hires_embedded[asset].title == 1 && titles_from_files)
		asset = from_files_title(asset);
#endif
	return asset;
}

int hud_hires_override_coverage(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].coverage;
}

int hud_hires_override_point_threshold(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].point_threshold;
}

/* ---------- decoding */

static unsigned long big_endian_long(const unsigned char *bytes)
{
	return ((unsigned long)bytes[0] << 24) | ((unsigned long)bytes[1] << 16) |
		((unsigned long)bytes[2] << 8) | bytes[3];
}

static unsigned char paeth(unsigned char left, unsigned char up, unsigned char up_left)
{
	int estimate = (int)left + up - up_left;
	int to_left = abs(estimate - left), to_up = abs(estimate - up), to_up_left = abs(estimate - up_left);

	if (to_left <= to_up && to_left <= to_up_left)
		return left;
	return to_up <= to_up_left ? up : up_left;
}

/* the PNG's texels, RGBA in rows top first, and its size; NULL if it is not
one that tools/hud_assets.py writes */
static unsigned char *png_decode(const unsigned char *data, unsigned long size, unsigned long *png_width,
	unsigned long *png_height)
{
	unsigned long position = 8;
	unsigned long width = size >= 33 ? big_endian_long(data + 16) : 0;
	unsigned long height = size >= 33 ? big_endian_long(data + 20) : 0;
	unsigned long stride = width * 4, filtered_size = height * (stride + 1);
	unsigned char *compressed = NULL, *filtered = NULL, *pixels = NULL;
	unsigned long compressed_size = 0, row, column;
	uLongf inflated_size = filtered_size;
	int result;

	if (size < 33 || memcmp(data, "\x89PNG\r\n\x1a\n", 8) || memcmp(data + 12, "IHDR", 4) ||
		!width || !height || width > 8192 || height > 8192 ||
		data[24] != 8 || data[25] != 6 || data[28] != 0)
		return NULL;
	if (filtered_size + stride * height > MAXIMUM_DECODED_SIZE)
	{
		platform_log("png: %lux%lu is too large to decode (more than %lu MB)", width, height,
			(unsigned long)(MAXIMUM_DECODED_SIZE >> 20));
		return NULL;
	}
	*png_width = width;
	*png_height = height;
	compressed = malloc(size);
	while (compressed && position + 12 <= size)
	{
		unsigned long length = big_endian_long(data + position);

		if (length > size - position - 12)
			break;
		if (!memcmp(data + position + 4, "IDAT", 4))
		{
			memcpy(compressed + compressed_size, data + position + 8, length);
			compressed_size += length;
		}
		else if (!memcmp(data + position + 4, "IEND", 4))
		{
			break;
		}
		position += 12 + length;
	}
	filtered = compressed ? malloc(filtered_size) : NULL;
	pixels = filtered ? malloc(stride * height) : NULL;
	if (!pixels)
		goto failed;
	result = uncompress(filtered, &inflated_size, compressed, compressed_size);
	/* (the game's zlib is 1.1, which can stop short of saying the stream has
	ended when the output is exactly full: all of it is enough) */
	if ((result != Z_OK && result != Z_BUF_ERROR) || inflated_size != filtered_size)
		goto failed;
	/* (each row by its filter, the first pixel's 4 bytes, which have none to
	their left, apart; the first row has none above: zeroes) */
	for (row = 0; row < height; row++)
	{
		const unsigned char *line = filtered + row * (stride + 1) + 1;
		unsigned char filter = line[-1];
		unsigned char *out = pixels + row * stride;
		const unsigned char *above = row ? out - stride : NULL;

		if (filter > 4)
			goto failed;
		if (!above && filter == 2)
			filter = 0; /* (up: zero) */
		else if (!above && filter == 4)
			filter = 1; /* (Paeth of left, zero and zero: left) */
		switch (filter)
		{
		case 0:
			memcpy(out, line, stride);
			break;
		case 1:
			memcpy(out, line, 4);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] + out[column - 4]);
			break;
		case 2:
			for (column = 0; column < stride; column++)
				out[column] = (unsigned char)(line[column] + above[column]);
			break;
		case 3:
			for (column = 0; column < 4; column++)
				out[column] = (unsigned char)(line[column] + (above ? above[column] : 0) / 2);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] +
					((unsigned)out[column - 4] + (above ? above[column] : 0)) / 2);
			break;
		default:
			/* (Paeth of zero, up and zero: up) */
			for (column = 0; column < 4; column++)
				out[column] = (unsigned char)(line[column] + above[column]);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] + paeth(out[column - 4], above[column], above[column - 4]));
			break;
		}
	}
	free(compressed);
	free(filtered);
	return pixels;

failed:
	free(compressed);
	free(filtered);
	free(pixels);
	return NULL;
}

/* a GL texture of a decoded PNG's texels (which it frees), as below */
static unsigned int png_pixels_texture(unsigned char *pixels, unsigned long width, unsigned long height,
	unsigned long *levels)
{
	unsigned long largest;
	GLuint texture;

	if (!pixels)
		return 0;
	*levels = 1;
	for (largest = width > height ? width : height; largest > 1; largest >>= 1)
		(*levels)++;
#ifdef HALO_BGFX
	if (xgpu_bgfx)
	{
		/* (the bgfx backend's texture: d3d8_bgfx.inl) */
		unsigned int name = xgpu_bgfx_texture_create(width, height, pixels, TRUE);

		free(pixels);
		return name;
	}
#endif
#ifdef HALO_VULKAN
	if (xgpu_vulkan)
	{
		/* (the Vulkan backend's image: d3d8_vk.inl) */
		unsigned int name = xgpu_vulkan_texture_create(width, height, pixels, TRUE);

		free(pixels);
		return name;
	}
#endif
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	xgpu_gl_state_invalidate();
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)*levels - 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glGenerateMipmap(GL_TEXTURE_2D);
	xgpu_gl_state_invalidate();
	free(pixels);
	return texture;
}

unsigned int hud_hires_png_texture(const void *png, unsigned long size, unsigned long *levels)
{
	unsigned long width = 0, height = 0;
	unsigned char *pixels = png_decode(png, size, &width, &height);

	return png_pixels_texture(pixels, width, height, levels);
}

unsigned char *hud_hires_png_pixels(const void *png, unsigned long size, unsigned long *width, unsigned long *height)
{
	*width = *height = 0;
	return png_decode(png, size, width, height);
}

unsigned char *hud_hires_override_pixels(long asset, unsigned long *width, unsigned long *height)
{
	*width = *height = 0;
	if (mod_picture_asset(asset))
	{
		long slot = asset - MOD_PICTURES;

		return mod_pictures[slot].png ? png_decode(mod_pictures[slot].png, mod_pictures[slot].size, width, height) : NULL;
	}
	if (asset < 0 || asset >= hud_hires_asset_count())
		return NULL;
	return png_decode((const unsigned char *)hud_hires_embedded[asset].png, hud_hires_embedded[asset].png_size, width,
		height);
}

unsigned int hud_hires_override_texture(long asset, unsigned long *levels)
{
	const struct hud_hires_embedded *embedded;

#ifdef HALO_TITLE_CHOICE
	if (asset >= GENERATED && asset - GENERATED < hud_hires_asset_count())
		return from_files_texture(asset - GENERATED, levels);
#endif
	if (mod_picture_asset(asset))
	{
		long slot = asset - MOD_PICTURES;
		unsigned long width = 0, height = 0;

		if (!mod_pictures[slot].texture && mod_pictures[slot].png && !mod_pictures[slot].failed)
		{
			mod_pictures[slot].texture = png_pixels_texture(png_decode(mod_pictures[slot].png, mod_pictures[slot].size,
				&width, &height), width, height, &mod_pictures[slot].levels);
			if (!mod_pictures[slot].texture)
			{
				platform_log("mods: %s could not be decoded: its bitmap is drawn as it is", mod_pictures[slot].path);
				mod_pictures[slot].failed = 1;
			}
		}
		*levels = mod_pictures[slot].levels;
		return mod_pictures[slot].texture;
	}
	if (asset < 0 || asset >= hud_hires_asset_count() || textures[asset].failed)
		return 0;
	if (textures[asset].texture)
	{
		*levels = textures[asset].levels;
		return textures[asset].texture;
	}
	embedded = &hud_hires_embedded[asset];
	{
		unsigned char *pixels = NULL;
		unsigned long width = 0, height = 0;
		int decoded = 0;

		/* (its PNG decoded as the map loaded, or being decoded: waited for) */
		pthread_mutex_lock(&decode_lock);
		while (textures[asset].decode_state == _decode_decoding)
			pthread_cond_wait(&decode_finished, &decode_lock);
		if (textures[asset].decode_state == _decode_done)
		{
			pixels = textures[asset].pixels;
			width = textures[asset].width;
			height = textures[asset].height;
			textures[asset].pixels = NULL;
			decoded = 1;
		}
		textures[asset].decode_state = _decode_none;
		pthread_mutex_unlock(&decode_lock);
		if (!decoded)
			pixels = png_decode((const unsigned char *)embedded->png, embedded->png_size, &width, &height);
		/* (an MCC sheet's cells that stay the map's own) */
		if (pixels && embedded->mcc && embedded->keep_count)
			hud_hires_mcc_keep(asset, pixels, width, height);
		textures[asset].texture = png_pixels_texture(pixels, width, height, &textures[asset].levels);
	}
	if (!textures[asset].texture)
	{
		platform_log("high-res hud: could not decode the texture for %s bitmap %d", embedded->tag, embedded->bitmap);
		textures[asset].failed = 1;
		return 0;
	}
	*levels = textures[asset].levels;
	return textures[asset].texture;
}

/* ---------- decoding ahead */

static void *decode_thread_main(void *unused)
{
	long asset, count = hud_hires_asset_count();

	(void)unused;
	for (asset = 0; asset < count; asset++)
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];
		unsigned long width = 0, height = 0;
		unsigned char *pixels;

		pthread_mutex_lock(&decode_lock);
		if (decode_stopping)
		{
			pthread_mutex_unlock(&decode_lock);
			break;
		}
		if (textures[asset].decode_state != _decode_queued)
		{
			pthread_mutex_unlock(&decode_lock);
			continue;
		}
		textures[asset].decode_state = _decode_decoding;
		pthread_mutex_unlock(&decode_lock);
		pixels = png_decode((const unsigned char *)embedded->png, embedded->png_size, &width, &height);
		pthread_mutex_lock(&decode_lock);
		textures[asset].pixels = pixels;
		textures[asset].width = width;
		textures[asset].height = height;
		textures[asset].decode_state = _decode_done;
		pthread_cond_broadcast(&decode_finished);
		pthread_mutex_unlock(&decode_lock);
	}
	pthread_mutex_lock(&decode_lock);
	decode_running = 0;
	pthread_cond_broadcast(&decode_finished);
	pthread_mutex_unlock(&decode_lock);
	return NULL;
}

#ifdef HALO_CONSOLE_HOST_ART
static long assets_queued[MAXIMUM_TEXTURES];
#endif

void hud_hires_map_unloaded(void)
{
	long asset;

#ifdef HALO_CONSOLE_HOST_ART
	/* (the host's sheets decoded for the map and not drawn) */
	dk_hud_forget();
#endif
	pthread_mutex_lock(&decode_lock);
	decode_stopping = 1;
	while (decode_running)
		pthread_cond_wait(&decode_finished, &decode_lock);
	pthread_mutex_unlock(&decode_lock);
	for (asset = 0; asset < MAXIMUM_TEXTURES; asset++)
	{
		free(textures[asset].pixels);
		textures[asset].pixels = NULL;
		textures[asset].decode_state = _decode_none;
	}
}

void hud_hires_map_loaded(const long *assets, long count)
{
	long index, queued = 0;
	pthread_t thread;

	hud_hires_map_unloaded();
#ifdef HALO_CONSOLE_HOST_ART
	/* (decoded by the host, on a thread of its own, into its own memory:
	the Switch's, port/switch/host/host_dk_hud.c. The titles' are decoded when first drawn) */
	if (!config_boolean("display.high_res_hud"))
		return;
	for (index = 0; index < count; index++)
	{
		if (assets[index] >= 0 && assets[index] < hud_hires_asset_count() &&
			!hud_hires_embedded[assets[index]].title)
			assets_queued[queued++] = assets[index];
	}
	dk_hud_prepare(assets_queued, queued);
	(void)thread;
	return;
#endif
#if defined(HALO_SERVER) || defined(HALO_ANDROID) || defined(HALO_CONSOLE_HUD_ON_DEMAND)
	/* (the dedicated server draws nothing; Android, whose memory is the
	tightest, and a console that asks (HALO_CONSOLE_HUD_ON_DEMAND) decode
	each when first drawn: holding a map's decoded HUD pictures takes about
	60 MB more at once) */
	(void)assets;
	(void)count;
	return;
#endif
	/* (none for a test's run that draws nothing, or with the high-res HUD
	off: then each is decoded when first drawn, as titles are) */
	if (!config_boolean("display.high_res_hud") || config_boolean("debug.null_renderer"))
		return;
	for (index = 0; index < count; index++)
	{
		long asset = assets[index];

		if (asset >= 0 && asset < hud_hires_asset_count() && !hud_hires_embedded[asset].title &&
			!textures[asset].texture && !textures[asset].failed)
		{
			textures[asset].decode_state = _decode_queued;
			queued++;
		}
	}
	if (!queued)
		return;
	decode_stopping = 0;
	decode_running = 1;
	if (pthread_create(&thread, NULL, decode_thread_main, NULL) == 0)
	{
		pthread_detach(thread);
	}
	else
	{
		decode_running = 0;
		for (index = 0; index < MAXIMUM_TEXTURES; index++)
			textures[index].decode_state = _decode_none;
	}
}
