/*
H2_CE_CHECK.C

(port) The tag check of the Custom Edition reader (h2_ce_check.h). The
reader's tags are a Custom Edition map's (or MCC's own Halo 1 map's) after
the reader's conversion: Halo PC's groups (gbxmodels until the reader makes
them models), its header, its pixels and samples in the map's resource
maps, and its shaders' types already the Xbox's. They are checked against
Halo PC's layout (tag_schema_pc.c) as such, in the reader's own tag cache,
by the game's validator, whose state for the loaded map is kept as it was
(tag_validate_other_tags_layout).
*/

#include "cseries.h"
#include "tag_schema.h"
#include "h2_ce_check.h"

#include <string.h>

void platform_log(char const *format, ...);

boolean tag_validate_custom_edition_tags_isolated(
	void *tag_header,
	long loaded_size,
	unsigned long tag_cache_size,
	struct tag_validate_file_range const *file_ranges,
	short file_range_count,
	char const *map_name,
	long *corrections)
{
#ifdef HALO_CUSTOM_EDITION
	struct tag_schema_layout layout = tag_schema_pc_layout;
#else
	/* (a build without Halo PC's maps: the Xbox's layout) */
	struct tag_schema_layout layout = tag_schema_xbox_layout;
#endif
	boolean valid;

	if (corrections)
		*corrections = 0;
	if (!tag_header || loaded_size <= 0 || !file_ranges || file_range_count < 1 ||
		tag_cache_size > TAG_VALIDATE_MAXIMUM_TAG_CACHE_SIZE || (unsigned long)loaded_size > tag_cache_size)
	{
		return FALSE;
	}
	layout.name = "Halo PC (the kit's source)";
	layout.tag_cache_size = tag_cache_size;
	/* (the reader made the shaders' types the Xbox's already) */
	layout.flags &= ~FLAG(_tag_schema_layout_pc_shader_types_bit);
	valid = tag_validate_other_tags_layout(&layout, tag_header, loaded_size, (long)file_ranges[0].size, map_name);
	if (!valid)
		platform_log("h2 kit: %s's tags failed the check", map_name);
	return valid;
}
