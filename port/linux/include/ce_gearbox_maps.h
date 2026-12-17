/*
CE_GEARBOX_MAPS.H

Custom Edition maps made against Halo PC's look (ce_gearbox_maps.c).
*/

#ifndef __CE_GEARBOX_MAPS_H
#define __CE_GEARBOX_MAPS_H

/* ---------- constants */

/* What Halo PC drew differently from the Xbox, where some Custom Edition
maps were made around the difference. Chimera draws as the Xbox does and
keeps Halo PC's behavior for the maps on its list that rely on it; so
does this build, where it draws that part of a map at all. In Chimera's
order (its map_hacks.hpp, ChimeraFixes) */
enum ce_look
{
	_ce_look_gearbox_chicago_multiply,
	/* (every Custom Edition map's HUD meters are drawn as Halo PC drew
	them: ce_hud.c) */
	_ce_look_gearbox_meters,
	/* HUD multitexture overlays drawn with the blending functions Halo PC
	picked, one place early in its list (hud_draw.c) */
	_ce_look_gearbox_multitexture_blend_modes,
	_ce_look_alternate_bump_attenuation,
	_ce_look_gearbox_bump_attenuation,
	_ce_look_invert_detail_after_reflection,
	_ce_look_embedded_lua,
	_ce_look_hud_number_scale,
	_ce_look_disable_bitmap_hud_scale_flags,
	_ce_look_old_widescreen_fix,
	_ce_look_gearbox_shader_environment_types,
	/* HUD multitexture overlays not drawn (hud_draw.c) */
	_ce_look_block_multitexture_overlays,
	_ce_look_ignore_particles_secondary_map,

	NUMBER_OF_CE_LOOKS
};

#define CE_LOOK_FLAG(look) (1UL << (look))

/* ---------- prototypes */

#if !defined(HALO_CUSTOM_EDITION) || defined(HALO_CONSOLE_NO_CE_GEARBOX_MAPS)
/* (no Custom Edition maps, or no list of them: none relies on anything) */
#define ce_gearbox_maps_clear() ((void)0)
#define ce_gearbox_maps_select(map_name, cache_version, tags_checksum) ((void)0)
#define ce_gearbox_map_relies_on(look) ((void)(look), FALSE)
#define ce_gearbox_maps_loads() 0UL
#else

/* The map being loaded: none on the list until ce_gearbox_maps_select
finds it there (every load begins with ce_gearbox_maps_clear). A Custom
Edition map (cache version 609) is on it by its header's name and its
tag data header's checksum (not the map's CRC: Chimera's key), as Chimera
finds it; or by that name without its brackets ("[cex]ice_land" as
"cexice_land"), as such maps are often shared renamed. */
void ce_gearbox_maps_clear(void);
void ce_gearbox_maps_select(char const *map_name, long cache_version, unsigned long tags_checksum);

/* whether the map loaded relies on Halo PC's behavior `look` (enum
ce_look): FALSE for any map not on the list */
boolean ce_gearbox_map_relies_on(short look);

/* the maps loaded so far (each ce_gearbox_maps_clear counts one, from 1):
for something said once for each map */
unsigned long ce_gearbox_maps_loads(void);
#endif

#endif
