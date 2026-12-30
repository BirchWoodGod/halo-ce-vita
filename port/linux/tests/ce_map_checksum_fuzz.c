/*
CE_MAP_CHECKSUM_FUZZ.C

libFuzzer's entry for a Custom Edition map's checksum
(port/common/content/host/ce_map_checksum.c): each input a map file, laid over a
cache file's header (so the parts' offsets are followed) half the time.
Built by tools/test_host_fuzz.py (target ce_map_checksum).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_map_checksum.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char *map;
	unsigned int checksum;
	size_t length = size < 2048 ? 2048 : size;

	map = calloc(1, length);
	if (!map)
		return 0;
	memcpy(map, data, size);
	if (size && (data[0] & 1))
	{
		memcpy(map, "daeh", 4);
		map[4] = 0x61;
		map[5] = 0x02;
		map[6] = 0;
		map[7] = 0;
	}
	ce_map_checksum_memory(map, length, &checksum);
	free(map);
	return 0;
}
