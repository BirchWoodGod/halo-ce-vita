/*
H2_MAP_SOURCE.C

The map sources' features, layouts and subsystems (h2_map_source.h).

The Xbox's layouts are the retail maps' (build 02.09.27.09809), read from
the owner's own maps; MCC's are those Halo 2 mode's makers were written
against. A subsystem is on for the Xbox's maps once a level with it was
made and played from them (DUMP/H2-CHUPATHINGY.md's table).
*/

/* ---------- headers */

#include "h2_map_source.h"
#include "h2_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

/* ---------- constants */

static char const *const source_names[k_h2_map_source_kind_count] = {"Xbox", "MCC"};

static char const *const subsystem_names[k_h2_map_subsystem_count] =
{
	"campaign_bsps", "world_ahead", "hud", "bipeds", "weapons", "effects", "decorators", "loading",
	"script_text", "tag_window", "emblems", "bump_sidecar", "texture_sidecar", "bands", "described",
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
	},
	/* MCC's */
	{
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
		FALSE, /* hud */
		FALSE, /* bipeds */
		FALSE, /* weapons */
		FALSE, /* effects */
		FALSE, /* decorators */
		FALSE, /* loading */
		FALSE, /* script_text */
		FALSE, /* tag_window */
		FALSE, /* emblems */
		FALSE, /* bump_sidecar (textures.dat's) */
		FALSE, /* texture_sidecar (textures.dat's) */
		FALSE, /* bands */
		FALSE, /* described (made again from textures.dat at load) */
	},
	/* MCC's */
	{
		TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	},
};

static struct h2_map_layout const source_layouts[k_h2_map_source_kind_count] =
{
	/* the Xbox's: a bitmap data element of 0x74 bytes, its resource at 0x1C
	and its size at 0x34; the lightmaps' palettes as they are */
	{0x74, 0x1C, 0x34, 4.0f, 1.0f, 1.0f},
	/* MCC's: 0xA8, 0x38 and 0x50; its 32-bit pages toned down (h2_level.c) */
	{0xA8, 0x38, 0x50, 2.4f, 1.3f, 1.6f},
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
