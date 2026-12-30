/*
CE_GEARBOX_MAPS.C

Custom Edition maps made against Halo PC's look: Chimera's list of them,
by name and tag checksum, and what each relies on (ce_gearbox_maps.h).

Halo PC drew a few things differently from the Xbox (c20's renderer page,
"Gearbox regressions"), and some Custom Edition maps were made around
that. Chimera draws as the Xbox does and keeps Halo PC's behavior for the
maps on its list. This build also draws as the Xbox does; it keeps Halo
PC's behavior for the same maps where it draws that part at all.

The list (ce_gearbox_maps.inc, written by tools/ce_gearbox_maps.py from
Chimera's map_hacks_config.json) and how a map is found on it are ported
from Chimera (fix/map_hacks/map_hacks.cpp), Copyright SnowyMouse; the list
by Aerocatia and Cambidd. GPL-3.0-only.
*/

#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE_NO_CE_GEARBOX_MAPS) /* (halo_console_features.h) */

#include "cseries.h"
#include "errors.h"
#include "ce_gearbox_maps.h"
#include "../../../linux/game/content_map_header.h"

#include <ctype.h>
#include <string.h>

/* ---------- constants */

enum
{
	CE_GEARBOX_MAPS_NAME_SIZE = 32,
};

/* ---------- structures */

struct ce_gearbox_map
{
	char name[CE_GEARBOX_MAPS_NAME_SIZE];
	unsigned long tags_checksum;
	unsigned long looks;
};

/* ---------- globals */

static struct ce_gearbox_map const ce_gearbox_maps[] =
{
#include "../../../linux/game/ce_gearbox_maps.inc"
};

/* what the map loaded relies on (enum ce_look, flags) */
static unsigned long ce_gearbox_maps_looks;
/* the maps loaded so far (ce_gearbox_maps_loads) */
static unsigned long ce_gearbox_maps_load_count;

/* (the names of enum ce_look, as Chimera's list names them, for the log) */
static char const *const ce_look_names[NUMBER_OF_CE_LOOKS] =
{
	"gearbox_chicago_multiply",
	"gearbox_meters",
	"gearbox_multitexture_blend_modes",
	"alternate_bump_attenuation",
	"gearbox_bump_attenuation",
	"invert_detail_after_reflection",
	"embedded_lua",
	"hud_number_scale",
	"disable_bitmap_hud_scale_flags",
	"old_widescreen_fix",
	"gearbox_shader_environment_types",
	"block_multitexture_overlays",
	"ignore_particles_secondary_map",
};

/* ---------- private code */

/* whether `name` (lowercase) is the list's `listed`, or that without its
brackets */
static boolean ce_gearbox_maps_name_is(
	char const *name,
	char const *listed)
{
	char bare[CE_GEARBOX_MAPS_NAME_SIZE];
	size_t length = 0;

	if (!strcmp(name, listed))
		return TRUE;
	if (!strchr(listed, '['))
		return FALSE;
	for (; *listed && length < sizeof(bare) - 1; listed++)
	{
		if (*listed != '[' && *listed != ']')
			bare[length++] = *listed;
	}
	bare[length] = 0;
	return !strcmp(name, bare);
}

/* ---------- public code */

void ce_gearbox_maps_clear(
	void)
{
	ce_gearbox_maps_looks = 0;
	ce_gearbox_maps_load_count++;
}

unsigned long ce_gearbox_maps_loads(
	void)
{
	return ce_gearbox_maps_load_count;
}

void ce_gearbox_maps_select(
	char const *map_name,
	long cache_version,
	unsigned long tags_checksum)
{
	char name[CE_GEARBOX_MAPS_NAME_SIZE];
	char looks[512];
	size_t index;
	int look;

	ce_gearbox_maps_looks = 0;
	/* (Chimera's list is for Custom Edition's maps) */
	if (!map_name || content_map_family_of_version((uint32_t)cache_version) != CONTENT_MAP_FAMILY_CUSTOM_EDITION)
		return;
	/* (the header's name, lowercase, as Chimera compares it) */
	for (index = 0; index < sizeof(name) - 1 && map_name[index]; index++)
		name[index] = (char)tolower((unsigned char)map_name[index]);
	name[index] = 0;
	for (index = 0; index < NUMBEROF(ce_gearbox_maps); index++)
	{
		struct ce_gearbox_map const *map = &ce_gearbox_maps[index];

		if (map->tags_checksum == (tags_checksum & 0xffffffffUL) && ce_gearbox_maps_name_is(name, map->name))
		{
			ce_gearbox_maps_looks = map->looks;
			break;
		}
	}
	if (!ce_gearbox_maps_looks)
		return;
	looks[0] = 0;
	for (look = 0; look < NUMBER_OF_CE_LOOKS; look++)
	{
		if (ce_gearbox_maps_looks & CE_LOOK_FLAG(look))
		{
			size_t used = strlen(looks);

			snprintf(looks + used, sizeof(looks) - used, "%s%s", used ? ", " : "", ce_look_names[look]);
		}
	}
	error(_error_silent, "Custom Edition map %s: on Chimera's list of maps made for Halo PC's look (as %s): %s",
		name, ce_gearbox_maps[index].name, looks);
}

boolean ce_gearbox_map_relies_on(
	short look)
{
	return look >= 0 && look < NUMBER_OF_CE_LOOKS && (ce_gearbox_maps_looks & CE_LOOK_FLAG(look)) != 0;
}

#endif
