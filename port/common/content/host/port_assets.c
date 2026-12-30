/*
PORT_ASSETS.C

The game's own files (port/assets: the medals' icons today; fonts, HUD
buttons and menu art can follow) as the mods replace them (port_assets.h).
A mod's assets folder is laid out as port/assets is, so
mods/<mod>/assets/medals/double_kill.png replaces the double kill medal's
icon. Of the mods that are on, the one loaded last that has the file wins
(port_mods.c's load order); an icon no mod has stays the game's.

The files are found as the mods are (port_mods_scan: as a Halo map loads,
at mods_reload and at the Mods menu's OK), once at first use if nothing
has found them yet (a Halo 2 or Halo 3 game loads no Halo map), and with
game.mods false there are none. A file is read whole, decoded as a PNG
(stb_image, as the overlay's pictures are: any bit depth, palette,
interlacing) and resized into its cell, premultiplied, so its edges keep
no dark fringe. A file that cannot be read, is not a PNG or is too large
is logged and the game's own drawn.

They are this machine's look alone: nothing of them is sent, and the
site, the stats and other players see the game's own. A network game
draws them too, as nothing in it depends on them.
*/

/* (the builds with the mods folder and the overlay's pictures: the desktop
builds and Android; the dedicated server and the consoles leave this unit
empty) */
#if defined(HALO_MODS) && defined(HALO_GAME_BROWSER)

#include "../../../linux/src/platform.h"
#include "../../../linux/src/port_config.h"
#include "../../../linux/src/port_mods.h"
#include "../../../linux/src/port_assets.h"
#include "../../../linux/src/ui_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* the largest file read, and the most texels a side of its picture */
#define MAXIMUM_ASSET_FILE_SIZE (16UL * 1024 * 1024)
#define MAXIMUM_ASSET_PICTURE_SIDE 4096
#define MAXIMUM_ASSET_PATH_LENGTH 256

/* ---------- private code */

/* a mod's file whole, in a buffer of malloc's (free it), or NULL (logged) */
static unsigned char *asset_read(long file, const char *asset_path, unsigned long *size)
{
	unsigned long stamp[2];
	unsigned char *data;

	*size = 0;
	if (!port_mods_file_stamp(file, size, stamp))
	{
		platform_log("assets: %s of %s cannot be read: the game's own is drawn", asset_path, port_mods_file_mod(file));
		return NULL;
	}
	if (*size < 8 || *size > MAXIMUM_ASSET_FILE_SIZE)
	{
		platform_log("assets: %s of %s is %lu bytes (a PNG of at most %lu MB is read): the game's own is drawn",
			asset_path, port_mods_file_mod(file), *size, (unsigned long)(MAXIMUM_ASSET_FILE_SIZE >> 20));
		return NULL;
	}
	data = malloc(*size);
	if (!data || !port_mods_file_read(file, 0, data, *size))
	{
		platform_log("assets: %s of %s cannot be read: the game's own is drawn", asset_path, port_mods_file_mod(file));
		free(data);
		return NULL;
	}
	return data;
}

/* One axis of a picture resized: each of `lines` lines of `from_count`
texels (4 floats each, `from_step` floats apart, lines `from_line` apart)
into `to_count` texels. Shrinking, a texel is the average of the area it
covers; growing, the line between the two texels nearest its center. */
static void resize_axis(const float *from, int from_count, int from_step, int from_line, float *to, int to_count,
	int to_step, int to_line, int lines)
{
	double scale = (double)from_count / (double)to_count;
	int line, texel, channel;

	for (line = 0; line < lines; line++)
	{
		const float *source = from + (size_t)line * (size_t)from_line;
		float *destination = to + (size_t)line * (size_t)to_line;

		for (texel = 0; texel < to_count; texel++)
		{
			float *out = destination + (size_t)texel * (size_t)to_step;
			double sum[4] = { 0.0, 0.0, 0.0, 0.0 };

			if (scale >= 1.0)
			{
				double start = texel * scale, end = (texel + 1) * scale;
				int first = (int)floor(start), last = (int)ceil(end) - 1, index;

				if (last >= from_count)
					last = from_count - 1;
				for (index = first; index <= last; index++)
				{
					double weight = (index + 1 < end ? index + 1 : end) - (index > start ? index : start);

					for (channel = 0; channel < 4; channel++)
						sum[channel] += weight * source[(size_t)index * (size_t)from_step + channel];
				}
				for (channel = 0; channel < 4; channel++)
					out[channel] = (float)(sum[channel] / scale);
			}
			else
			{
				double center = (texel + 0.5) * scale - 0.5;
				int left, right;
				double fraction;

				if (center < 0.0)
					center = 0.0;
				left = (int)floor(center);
				if (left > from_count - 1)
					left = from_count - 1;
				right = left + 1 < from_count ? left + 1 : left;
				fraction = center - left;
				for (channel = 0; channel < 4; channel++)
				{
					out[channel] = (float)(source[(size_t)left * (size_t)from_step + channel] * (1.0 - fraction) +
						source[(size_t)right * (size_t)from_step + channel] * fraction);
				}
			}
		}
	}
}

/* a decoded picture (RGBA, straight alpha) premultiplied and resized to
width by height, written into `out` (RGBA, rows `stride` bytes apart); 0
without the memory */
static int picture_fit(const unsigned char *pixels, int picture_width, int picture_height, unsigned char *out,
	int width, int height, int stride)
{
	size_t texels = (size_t)picture_width * (size_t)picture_height, texel;
	float *source = malloc(texels * 4 * sizeof(float));
	float *across = malloc((size_t)width * (size_t)picture_height * 4 * sizeof(float));
	float *done = malloc((size_t)width * (size_t)height * 4 * sizeof(float));
	int row, column, channel;

	if (!source || !across || !done)
	{
		free(source);
		free(across);
		free(done);
		return 0;
	}
	for (texel = 0; texel < texels; texel++)
	{
		float alpha = pixels[texel * 4 + 3] / 255.0f;

		source[texel * 4] = pixels[texel * 4] * alpha;
		source[texel * 4 + 1] = pixels[texel * 4 + 1] * alpha;
		source[texel * 4 + 2] = pixels[texel * 4 + 2] * alpha;
		source[texel * 4 + 3] = (float)pixels[texel * 4 + 3];
	}
	/* (across each row, then down each column) */
	resize_axis(source, picture_width, 4, picture_width * 4, across, width, 4, width * 4, picture_height);
	resize_axis(across, picture_height, width * 4, 4, done, height, width * 4, 4, width);
	for (row = 0; row < height; row++)
	{
		for (column = 0; column < width; column++)
		{
			const float *in = done + ((size_t)row * (size_t)width + (size_t)column) * 4;
			unsigned char *to = out + (size_t)row * (size_t)stride + (size_t)column * 4;
			float alpha = in[3] < 0.0f ? 0.0f : in[3] > 255.0f ? 255.0f : in[3];

			to[3] = (unsigned char)(alpha + 0.5f);
			/* (premultiplied: no channel above its alpha) */
			for (channel = 0; channel < 3; channel++)
			{
				float value = in[channel] < 0.0f ? 0.0f : in[channel] > (float)to[3] ? (float)to[3] : in[channel];

				to[channel] = (unsigned char)(value + 0.5f);
			}
		}
	}
	free(source);
	free(across);
	free(done);
	return 1;
}

/* the file a mod has for asset_path decoded into its cell (`cell`: the
cell's top left texel in an atlas of rows `stride` bytes apart); 0 when it
cannot be used (logged), the cell as it was */
static int asset_cell(long file, const char *asset_path, unsigned char *cell, int size, int margin, int stride)
{
	unsigned long length;
	unsigned char *data = asset_read(file, asset_path, &length);
	unsigned char *pixels;
	int picture_width = 0, picture_height = 0, inner = size - 2 * margin, width, height, row, fitted;
	double scale;

	if (!data)
		return 0;
	if (memcmp(data, "\x89PNG\r\n\x1a\n", 8))
	{
		platform_log("assets: %s of %s is not a PNG: the game's own is drawn", asset_path, port_mods_file_mod(file));
		free(data);
		return 0;
	}
	pixels = posix_ui_image_decode_up_to(data, (int)length, MAXIMUM_ASSET_PICTURE_SIDE, &picture_width,
		&picture_height);
	free(data);
	if (!pixels)
	{
		platform_log("assets: %s of %s cannot be decoded, or is more than %d pixels a side: the game's own is drawn",
			asset_path, port_mods_file_mod(file), MAXIMUM_ASSET_PICTURE_SIDE);
		return 0;
	}
	/* (the whole picture within the cell's margins, its shape kept) */
	scale = (double)inner / (double)(picture_width > picture_height ? picture_width : picture_height);
	width = (int)floor(picture_width * scale + 0.5);
	height = (int)floor(picture_height * scale + 0.5);
	width = width < 1 ? 1 : width > inner ? inner : width;
	height = height < 1 ? 1 : height > inner ? inner : height;
	for (row = 0; row < size; row++)
		memset(cell + (size_t)row * (size_t)stride, 0, (size_t)size * 4);
	fitted = picture_fit(pixels, picture_width, picture_height,
		cell + (size_t)(margin + (inner - height) / 2) * (size_t)stride + (size_t)(margin + (inner - width) / 2) * 4,
		width, height, stride);
	posix_ui_image_free(pixels);
	if (!fitted)
		platform_log("assets: out of memory for %s of %s: the game's own is drawn", asset_path, port_mods_file_mod(file));
	return fitted;
}

/* ---------- public code */

unsigned long port_assets_generation(void)
{
	int on = config_boolean("game.mods");

	/* (found once if nothing has found them yet) */
	if (on && !port_mods_scans())
		port_mods_scan();
	return (port_mods_scans() << 1) | (on ? 1UL : 0UL);
}

int port_assets_atlas(unsigned char *texels, int atlas_width, int atlas_height, int cell, int margin, int columns,
	int count, const char *folder, const char *(*name)(int index))
{
	char path[MAXIMUM_ASSET_PATH_LENGTH];
	char mods[256] = "";
	const char *listed;
	long file;
	int index, written = 0;
	size_t folder_length = strlen(folder);

	if (!texels || !config_boolean("game.mods") || cell <= 2 * margin || columns <= 0)
		return 0;
	for (index = 0; index < count; index++)
	{
		int column = index % columns, row = index / columns;

		if ((column + 1) * cell > atlas_width || (row + 1) * cell > atlas_height ||
			snprintf(path, sizeof(path), "%s/%s.png", folder, name(index)) >= (int)sizeof(path))
		{
			continue;
		}
		file = port_mods_asset_find(path);
		if (file < 0)
			continue;
		if (asset_cell(file, path, texels + ((size_t)row * (size_t)cell * (size_t)atlas_width + (size_t)column * (size_t)cell) * 4,
			cell, margin, atlas_width * 4))
		{
			const char *mod = port_mods_file_mod(file);
			size_t length = strlen(mods);

			written++;
			/* (each mod named once) */
			if (!strstr(mods, mod) && length + strlen(mod) + 3 < sizeof(mods))
				snprintf(mods + length, sizeof(mods) - length, "%s%s", length ? ", " : "", mod);
		}
	}
	/* (a file in the folder that is none of its icons' names: said, so a
	misspelled name is found) */
	for (file = port_mods_asset_next(-1, &listed); file >= 0; file = port_mods_asset_next(file, &listed))
	{
		size_t length = strlen(listed);
		int known = 0;

		if (length <= folder_length + 1 || strncmp(listed, folder, folder_length) || listed[folder_length] != '\\')
			continue;
		for (index = 0; index < count && !known; index++)
		{
			snprintf(path, sizeof(path), "%s\\%s.png", folder, name(index));
			known = !strcmp(path, listed);
		}
		if (!known)
			platform_log("assets: %s of %s is not one of the %s (see docs/mod-assets.md for their names)", listed,
				port_mods_file_mod(file), folder);
	}
	if (written)
		platform_log("assets: %d of the %d %s from the mods (%s)", written, count, folder, mods);
	return written;
}

#endif
