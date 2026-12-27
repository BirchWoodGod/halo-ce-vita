/* SDL's file calls as port_mods.c makes them, on the C library's, for
mod_assets_test.c (tools/test_mod_assets.py): the harness needs no SDL */
#ifndef MOD_ASSETS_TEST_SDL_H
#define MOD_ASSETS_TEST_SDL_H

#include <stdint.h>
#include <stdio.h>

typedef int64_t Sint64;
typedef FILE SDL_IOStream;
enum
{
	SDL_IO_SEEK_SET = SEEK_SET,
};

static inline SDL_IOStream *SDL_IOFromFile(const char *path, const char *mode)
{
	return fopen(path, mode);
}

static inline Sint64 SDL_SeekIO(SDL_IOStream *stream, Sint64 offset, int whence)
{
	return fseek(stream, (long)offset, whence) == 0 ? offset : -1;
}

static inline size_t SDL_ReadIO(SDL_IOStream *stream, void *buffer, size_t size)
{
	return fread(buffer, 1, size, stream);
}

static inline int SDL_CloseIO(SDL_IOStream *stream)
{
	return fclose(stream) == 0;
}

static inline int SDL_SaveFile(const char *path, const void *data, size_t size)
{
	FILE *file = fopen(path, "wb");
	int written = file && fwrite(data, 1, size, file) == size;

	if (file)
		fclose(file);
	return written;
}

static inline int SDL_RenamePath(const char *from, const char *to)
{
	return rename(from, to) == 0;
}

static inline int SDL_RemovePath(const char *path)
{
	return remove(path) == 0;
}

#endif
