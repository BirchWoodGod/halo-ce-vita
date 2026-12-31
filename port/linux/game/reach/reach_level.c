/*
REACH_LEVEL.C

Where Reach's maps meet Halo 3 mode (reach_level.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "reach_level.h"

#include "reach_cache.h"
#include "reach_geometry.h"
#include "h3_cache.h"
#include "h3_level.h"

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- public code */

void reach_level_refuse(struct h3_cache *cache, char const *name, char *why, long why_size)
{
	struct reach_geometry_stats stats;
	char reason[H3_CACHE_WHY_SIZE] = "";

	/* (its scenario, structure BSP, shaders and objects are not Halo 3's or
	ODST's layouts, and nothing reads them yet: before, the make read such
	a map by ODST's layouts, whose tag groups it has, and found no shaders) */
	if (reach_level_geometry(cache, NULL, NULL, &stats, reason, sizeof(reason)))
	{
		platform_log("reach: %s: its geometry read: %ld structure BSPs, %ld meshes, %ld clusters (%ld triangles), "
			"%ld instances (%ld triangles, %ld with no mesh)", name, stats.bsps, stats.meshes, stats.clusters,
			stats.cluster_triangles, stats.instances, stats.instance_triangles, stats.instances_skipped);
	}
	else
		platform_log("reach: %s: its geometry not read: %s", name, reason);
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "%s", "This build reads Reach's maps, but cannot load their levels yet");
}

char const *reach_map_game(char const *file)
{
	/* (asked as the card is drawn: the last file's answer kept) */
	static char last[256];
	static char const *answer;
	unsigned char header[REACH_HEADER_SIZE];
	char path[512];
	FILE *f;

	if (!reach_mode() || !file || !file[0])
		return NULL;
	if (!strcmp(last, file))
		return answer;
	snprintf(last, sizeof(last), "%s", file);
	answer = NULL;
	if (snprintf(path, sizeof(path), "%s%s.map", h3_maps_directory_of(file), file) >= (int)sizeof(path))
		return NULL;
	f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fread(header, 1, sizeof(header), f) == sizeof(header) && reach_header_is_reach(header, sizeof(header)))
		answer = "Halo: Reach";
	fclose(f);

	return answer;
}
