/*
MOD_ASSETS_TEST.C

The mods' replacements of the game's own files (port_assets.c over
port_mods.c), built with stand-ins for the platform layer
(tools/test_mod_assets.py): a mod's medal icons written over the atlas's
cells, the rest kept; a bad file logged and the game's kept; the load
order deciding between mods; a scan again (mods_reload) following the
files; game.mods false using none; and the tags' lookup kept apart.

	mod_assets_test DATA_ROOT
*/

#include "../src/port_assets.h"
#include "../src/port_mods.h"
#include "../src/posix.h"

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

/* ---------- the platform layer's, stood in for */

static const char *data_root;
static int mods_on = 1;
static char log_text[65536];

void platform_log(const char *format, ...)
{
	size_t length = strlen(log_text);
	va_list arguments;

	va_start(arguments, format);
	if (length + 2 < sizeof(log_text))
	{
		vsnprintf(log_text + length, sizeof(log_text) - length - 1, format, arguments);
		strcat(log_text, "\n");
	}
	va_end(arguments);
}

const char *platform_data_root(void)
{
	return data_root;
}

int platform_is_contiguous(const void *address)
{
	(void)address;
	return 0;
}

void memory_watch_prepare_write(void *address, unsigned long size)
{
	(void)address;
	(void)size;
}

int config_boolean(const char *name)
{
	return !strcmp(name, "game.mods") ? mods_on : 0;
}

char *config_file_read(const char *path, size_t *size)
{
	FILE *file = fopen(path, "rb");
	long length;
	char *text;

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	length = ftell(file);
	fseek(file, 0, SEEK_SET);
	text = malloc((size_t)length + 1);
	if (text && fread(text, 1, (size_t)length, file) != (size_t)length)
	{
		free(text);
		text = NULL;
	}
	fclose(file);
	if (text)
	{
		text[length] = 0;
		*size = (size_t)length;
	}
	return text;
}

void *posix_directory_open(const char *path)
{
	return opendir(path);
}

int posix_directory_next(void *directory, char *name, posix_ulong name_size)
{
	struct dirent *entry;

	while ((entry = readdir((DIR *)directory)))
	{
		if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
		{
			snprintf(name, name_size, "%s", entry->d_name);
			return 1;
		}
	}
	return 0;
}

void posix_directory_close(void *directory)
{
	closedir((DIR *)directory);
}

int posix_stat(const char *path, struct posix_file_information *information)
{
	struct stat status;

	if (stat(path, &status) != 0)
		return -1;
	memset(information, 0, sizeof(*information));
	information->flags = S_ISDIR(status.st_mode) ? _posix_file_is_directory : 0;
	information->size_low = (posix_ulong)status.st_size;
	information->modification_seconds = (posix_ulong)status.st_mtime;
	return 0;
}

int posix_is_link(const char *path)
{
	struct stat status;

	return lstat(path, &status) == 0 && S_ISLNK(status.st_mode);
}

int posix_make_directory(const char *path)
{
	return mkdir(path, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

/* (no archive mods here: their entries are listed as a folder's are) */
int map_archive_entries(const void *io, void *proc, void *context, char *error, int error_size)
{
	(void)io;
	(void)proc;
	(void)context;
	snprintf(error, (size_t)error_size, "not in the test");
	return 0;
}

int map_archive_extract_entry(const void *io, const char *name, unsigned int maximum_size, unsigned int *size,
	char *error, int error_size)
{
	(void)io;
	(void)name;
	(void)maximum_size;
	*size = 0;
	snprintf(error, (size_t)error_size, "not in the test");
	return 0;
}

/* (posix_ui_font.c's, on the same stb_image) */
unsigned char *posix_ui_image_decode_up_to(const unsigned char *data, int size, int largest, int *width, int *height)
{
	int channels = 0;
	unsigned char *pixels;

	*width = *height = 0;
	if (!data || size <= 0 || !stbi_info_from_memory(data, size, width, height, &channels) || *width <= 0 ||
		*height <= 0 || *width > largest || *height > largest)
	{
		*width = *height = 0;
		return NULL;
	}
	pixels = stbi_load_from_memory(data, size, width, height, &channels, 4);
	if (!pixels)
		*width = *height = 0;
	return pixels;
}

void posix_ui_image_free(unsigned char *pixels)
{
	stbi_image_free(pixels);
}

/* ---------- the test */

enum
{
	CELL = 64,
	MARGIN = 2,
	COLUMNS = 8,
	ICONS = 12,
	ROWS = 2,
	WIDTH = CELL * COLUMNS,
	HEIGHT = CELL * ROWS,
	/* the game's own atlas: every texel this */
	STOCK = 0x40,
};

static const char *const names[ICONS] =
{
	"victory", "perfection", "flawless", "most_kills", "wingman", "multikill",
	"flag_capture", "flag_return", "double_kill", "triple_kill", "killjoy", "revenge",
};

static int failures;

static const char *icon_name(int index)
{
	return names[index];
}

static void check(int passed, const char *what)
{
	printf("%s %s\n", passed ? "ok  " : "FAIL", what);
	if (!passed)
		failures++;
}

static void make_folder(const char *path)
{
	char partial[1024];
	size_t index;

	snprintf(partial, sizeof(partial), "%s", path);
	for (index = 1; partial[index]; index++)
	{
		if (partial[index] == '/')
		{
			partial[index] = 0;
			mkdir(partial, 0755);
			partial[index] = '/';
		}
	}
	mkdir(partial, 0755);
}

static void write_text(const char *relative, const char *text)
{
	char path[1024];
	FILE *file;

	snprintf(path, sizeof(path), "%s/%s", data_root, relative);
	file = fopen(path, "wb");
	fputs(text, file);
	fclose(file);
}

/* a mod's folder with a mod.toml and its assets/medals */
static void make_mod(const char *name)
{
	char path[1024];

	snprintf(path, sizeof(path), "%s/mods/%s/assets/medals", data_root, name);
	make_folder(path);
	snprintf(path, sizeof(path), "mods/%s/mod.toml", name);
	write_text(path, "name = \"test\"\n");
}

/* a PNG of width by height, every pixel rgba (or a checkerboard of it and
transparent, `checkered`) */
static void write_png(const char *relative, int width, int height, unsigned int rgba, int checkered)
{
	char path[1024];
	unsigned char *pixels = malloc((size_t)width * (size_t)height * 4);
	int texel;

	for (texel = 0; texel < width * height; texel++)
	{
		int on = !checkered || (((texel % width) + (texel / width)) & 1);

		pixels[texel * 4] = on ? (unsigned char)(rgba >> 24) : 0;
		pixels[texel * 4 + 1] = on ? (unsigned char)(rgba >> 16) : 0;
		pixels[texel * 4 + 2] = on ? (unsigned char)(rgba >> 8) : 0;
		pixels[texel * 4 + 3] = on ? (unsigned char)rgba : 0;
	}
	snprintf(path, sizeof(path), "%s/%s", data_root, relative);
	stbi_write_png(path, width, height, 4, pixels, width * 4);
	free(pixels);
}

static void remove_file(const char *relative)
{
	char path[1024];

	snprintf(path, sizeof(path), "%s/%s", data_root, relative);
	unlink(path);
}

static unsigned char atlas[WIDTH * HEIGHT * 4];

static void atlas_stock(void)
{
	memset(atlas, STOCK, sizeof(atlas));
}

static const unsigned char *texel_at(int icon, int x, int y)
{
	return atlas + (((size_t)(icon / COLUMNS) * CELL + (size_t)y) * WIDTH + (size_t)(icon % COLUMNS) * CELL + (size_t)x) * 4;
}

/* whether a cell is all the stock's */
static int cell_stock(int icon)
{
	int x, y;

	for (y = 0; y < CELL; y++)
	{
		for (x = 0; x < CELL; x++)
		{
			const unsigned char *texel = texel_at(icon, x, y);

			if (texel[0] != STOCK || texel[1] != STOCK || texel[2] != STOCK || texel[3] != STOCK)
				return 0;
		}
	}
	return 1;
}

static int texel_is(const unsigned char *texel, int r, int g, int b, int a, int slack)
{
	return abs(texel[0] - r) <= slack && abs(texel[1] - g) <= slack && abs(texel[2] - b) <= slack &&
		abs(texel[3] - a) <= slack;
}

/* the atlas made again over the stock, after the mods are found again */
static int rebuild(void)
{
	log_text[0] = 0;
	port_mods_scan();
	atlas_stock();
	return port_assets_atlas(atlas, WIDTH, HEIGHT, CELL, MARGIN, COLUMNS, ICONS, "medals", icon_name);
}

int main(int argc, char **argv)
{
	unsigned long generation;
	int written, icon, others;

	if (argc != 2)
	{
		fprintf(stderr, "usage: mod_assets_test DATA_ROOT\n");
		return 2;
	}
	data_root = argv[1];

	/* an empty mods folder: nothing changes */
	{
		char path[1024];

		snprintf(path, sizeof(path), "%s/mods", data_root);
		make_folder(path);
	}
	written = rebuild();
	others = 1;
	for (icon = 0; icon < ICONS; icon++)
		others = others && cell_stock(icon);
	check(written == 0 && others, "an empty mods folder leaves every icon as it is");

	/* one mod, one icon: its cell is the file's, the others the stock's */
	make_mod("a_red");
	write_png("mods/a_red/assets/medals/double_kill.png", 100, 100, 0xFF0000FFU, 0);
	written = rebuild();
	check(written == 1, "a mod's icon is written");
	check(texel_is(texel_at(8, 32, 32), 255, 0, 0, 255, 0), "its cell's middle is the file's");
	check(texel_is(texel_at(8, MARGIN, MARGIN), 255, 0, 0, 255, 0) &&
		texel_is(texel_at(8, CELL - MARGIN - 1, CELL - MARGIN - 1), 255, 0, 0, 255, 0),
		"a square icon fills the cell within its margin");
	check(texel_is(texel_at(8, 0, 0), 0, 0, 0, 0, 0) && texel_is(texel_at(8, CELL - 1, 32), 0, 0, 0, 0, 0),
		"the margin is clear");
	others = 1;
	for (icon = 0; icon < ICONS; icon++)
		others = others && (icon == 8 || cell_stock(icon));
	check(others, "the other icons are the game's (a partial set)");
	check(strstr(log_text, "assets: 1 of the 12 medals from the mods (a_red)") != NULL, "the log names the mod");

	/* the shape kept, alpha kept, premultiplied */
	write_png("mods/a_red/assets/medals/victory.png", 200, 100, 0xFFFFFF80U, 0);
	written = rebuild();
	check(written == 2, "a second icon of the same mod");
	check(texel_is(texel_at(0, 32, 32), 128, 128, 128, 128, 1), "half-transparent white is kept, premultiplied");
	/* (200 by 100 in 60 by 60: 60 by 30, rows 17 to 46) */
	check(texel_is(texel_at(0, 32, 16), 0, 0, 0, 0, 0) && texel_is(texel_at(0, 32, 17), 128, 128, 128, 128, 1) &&
		texel_is(texel_at(0, 32, 46), 128, 128, 128, 128, 1) && texel_is(texel_at(0, 32, 47), 0, 0, 0, 0, 0) &&
		texel_is(texel_at(0, MARGIN, 32), 128, 128, 128, 128, 1),
		"a wide icon keeps its shape, centered");

	/* shrinking averages; growing is smooth */
	write_png("mods/a_red/assets/medals/flawless.png", 620, 620, 0x00FF00FFU, 1);
	write_png("mods/a_red/assets/medals/most_kills.png", 4, 4, 0x0000FFFFU, 0);
	written = rebuild();
	check(written == 4, "large and small icons are written");
	check(texel_is(texel_at(2, 32, 32), 0, 128, 0, 128, 3), "a large checkerboard shrinks to its average");
	check(texel_is(texel_at(3, 32, 32), 0, 0, 255, 255, 0), "a small icon grows to the cell");
	remove_file("mods/a_red/assets/medals/flawless.png");
	remove_file("mods/a_red/assets/medals/most_kills.png");
	remove_file("mods/a_red/assets/medals/victory.png");

	/* bad files: logged, the game's own kept */
	write_text("mods/a_red/assets/medals/triple_kill.png", "not a picture at all");
	write_text("mods/a_red/assets/medals/killjoy.png", "\x89PNG\r\n\x1a\n cut short");
	write_text("mods/a_red/assets/medals/revenge.png", "");
	written = rebuild();
	check(written == 1, "bad files are not written");
	check(cell_stock(9) && cell_stock(10) && cell_stock(11), "a bad file's icon stays the game's");
	check(strstr(log_text, "triple_kill.png of a_red is not a PNG") != NULL, "a file that is not a PNG is logged");
	check(strstr(log_text, "killjoy.png of a_red cannot be decoded") != NULL, "a PNG cut short is logged");
	check(strstr(log_text, "revenge.png of a_red is 0 bytes") != NULL, "an empty file is logged");
	remove_file("mods/a_red/assets/medals/triple_kill.png");
	remove_file("mods/a_red/assets/medals/killjoy.png");
	remove_file("mods/a_red/assets/medals/revenge.png");

	/* a name that is no icon's: logged, nothing else */
	write_png("mods/a_red/assets/medals/dubble_kill.png", 8, 8, 0xFFFFFFFFU, 0);
	written = rebuild();
	check(written == 1 && strstr(log_text, "medals\\dubble_kill.png of a_red is not one of the medals") != NULL,
		"a misspelled name is logged");
	remove_file("mods/a_red/assets/medals/dubble_kill.png");

	/* the load order: the mod loaded last wins */
	make_mod("b_blue");
	write_png("mods/b_blue/assets/medals/double_kill.png", 64, 64, 0x0000FFFFU, 0);
	written = rebuild();
	check(written == 1 && texel_is(texel_at(8, 32, 32), 0, 0, 255, 255, 0), "the mod loaded last wins (b after a)");
	write_text("mods/load_order.toml", "order = [\"b_blue\", \"a_red\"]\n");
	written = rebuild();
	check(written == 1 && texel_is(texel_at(8, 32, 32), 255, 0, 0, 255, 0), "load_order.toml's order decides");
	write_text("mods/load_order.toml", "disabled = [\"a_red\"]\n");
	written = rebuild();
	check(written == 1 && texel_is(texel_at(8, 32, 32), 0, 0, 255, 255, 0), "a mod turned off is not used");
	remove_file("mods/load_order.toml");

	/* found again (mods_reload): a changed file, a file gone */
	generation = port_assets_generation();
	write_png("mods/b_blue/assets/medals/double_kill.png", 64, 64, 0x00FF00FFU, 0);
	written = rebuild();
	check(port_assets_generation() != generation, "a scan changes the generation");
	check(written == 1 && texel_is(texel_at(8, 32, 32), 0, 255, 0, 255, 0), "a changed file is read again");
	remove_file("mods/b_blue/assets/medals/double_kill.png");
	written = rebuild();
	check(written == 1 && texel_is(texel_at(8, 32, 32), 255, 0, 0, 255, 0), "a file gone gives the next mod's");
	remove_file("mods/a_red/assets/medals/double_kill.png");
	written = rebuild();
	check(written == 0 && cell_stock(8), "no file left: the game's own");

	/* game.mods false: none */
	write_png("mods/a_red/assets/medals/double_kill.png", 64, 64, 0xFF0000FFU, 0);
	generation = port_assets_generation();
	mods_on = 0;
	check(port_assets_generation() != generation, "turning game.mods off changes the generation");
	written = rebuild();
	check(written == 0 && cell_stock(8), "game.mods false uses no mod's icons");
	mods_on = 1;

	/* the tags and the assets are looked up apart */
	{
		char path[1024];

		snprintf(path, sizeof(path), "%s/mods/a_red/tags/medals", data_root);
		make_folder(path);
		write_text("mods/a_red/tags/medals/double_kill.png", "a tag folder's file");
	}
	port_mods_scan();
	check(port_mods_asset_find("medals/double_kill.png") >= 0 && port_mods_asset_find("MEDALS\\Double_Kill.PNG") >= 0,
		"an asset is found by its path, any case, either slash");
	check(port_mods_asset_find("medals/double_kill.png") != port_mods_file_find("medals/double_kill.png", "a10"),
		"a tag of the same path is another file");
	remove_file("mods/a_red/tags/medals/double_kill.png");
	port_mods_scan();
	check(port_mods_file_find("medals/double_kill.png", "a10") < 0, "an asset is never a map's tag");

	printf("%s\n", failures ? "FAILED" : "PASSED");
	return failures ? 1 : 0;
}
