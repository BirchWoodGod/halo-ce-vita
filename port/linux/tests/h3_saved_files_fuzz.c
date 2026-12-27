/*
H3_SAVED_FILES_FUZZ.C

libFuzzer's entry for a player's own Halo 3 file from an Xbox 360 (tools/test_host_fuzz.py builds it, target
h3_saved_files): a game variant or a map variant, bare or inside other bytes as in a save package, which a player
imports from anywhere. The input goes through what an import does before anything is kept: the container's checks
(h3sf_blf_read, else h3sf_blf_find), what kind of file it is, and the reader for its kind with every range check;
a file that reads is written again and read back.
*/

#include "../game/halo2/h3_saved_files.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t again[H3SF_MAP_VARIANT_FILE_SIZE];
	struct h3sf_game_variant *game = malloc(sizeof(*game));
	struct h3sf_map_variant *map = malloc(sizeof(*map));
	uint8_t *copy = malloc(size ? size : 1);
	char why[H3SF_WHY_SIZE];
	struct h3sf_blf blf;

	if (!game || !map || !copy)
		goto done;
	/* (an exact-size copy: a read past the end is the sanitizer's) */
	memcpy(copy, data, size);
	if (!h3sf_blf_read(copy, size, &blf, why, sizeof(why)) && !h3sf_blf_find(copy, size, &blf, why, sizeof(why)))
		goto done;
	switch (h3sf_kind(&blf, why, sizeof(why)))
	{
	case _h3sf_kind_game_variant:
		if (h3sf_game_variant_read(copy, &blf, game, why, sizeof(why)) && h3sf_game_variant_write(game, again, sizeof(again)))
		{
			struct h3sf_blf back;

			if (!h3sf_blf_read(again, H3SF_GAME_VARIANT_FILE_SIZE, &back, why, sizeof(why)) ||
				!h3sf_game_variant_read(again, &back, game, why, sizeof(why)))
			{
				abort();
			}
		}
		break;
	case _h3sf_kind_map_variant:
		if (h3sf_map_variant_read(copy, &blf, map, why, sizeof(why)) && h3sf_map_variant_write(map, again, sizeof(again)))
		{
			struct h3sf_blf back;

			if (!h3sf_blf_read(again, H3SF_MAP_VARIANT_FILE_SIZE, &back, why, sizeof(why)) ||
				!h3sf_map_variant_read(again, &back, map, why, sizeof(why)))
			{
				abort();
			}
		}
		break;
	}
done:
	free(copy);
	free(map);
	free(game);
	return 0;
}
