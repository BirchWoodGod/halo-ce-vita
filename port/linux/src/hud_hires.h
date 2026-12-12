/*
HUD_HIRES.H

The high-res HUD: textures drawn from the hand-made SVG redraws of the Halo PC
HUD sheets (port/assets/hud, made by tools/hud_assets.py), each 8x the size
of the bitmap of the Xbox maps it stands for (4x for the largest) and in that
bitmap's layout. The menus' titles, pictures of text in the maps, are drawn
the same way (port/assets/titles, made by tools/title_assets.py).
tools/embed_assets.py makes them C data (hud_hires_embedded); hud_hires.c
decodes them, and the texture cache (xbox_textures.c) draws one in place of
its bitmap whenever that bitmap's pixels are uploaded: the game still sizes
and places the bitmap by its tag, so nothing else changes.
*/

#ifndef HUD_HIRES_H
#define HUD_HIRES_H

/* (HALO_MCC: whether the MCC maps' sheets below are embedded) */
#include "../include/halo_port_features.h"

/* an embedded texture: an 8-bit RGBA PNG, and the bitmap it stands for (its
bitmap group tag's name, its index there, and the CRC-32 of its first mip
level's pixels as the English maps have them); coverage: a meter's, whose
green is how much of each texel its shapes cover; point_threshold: its red
holds exact discrete segment thresholds (zero in continuous meter sprites),
read without filtering while blue, alpha and coverage retain their mips;
title: a menu's title (made by tools/title_assets.py), drawn with
display.high_res_text rather than display.high_res_hud: 1 a classic one
(port/assets/titles), 2 the same title in the cyborg set (port/assets/
titles_cyborg, with HALO_TITLE_CHOICE), drawn in its place when
display.title_font is "cyborg"; mcc: an MCC map's stock sheet's
(port/assets/hud/mcc, made by tools/hud_assets.py mcc-layout), laid out
as MCC's sheet is and found by the game for MCC maps alone
(hud_hires_tags.c), its crc that of the sheet's first mip level as the map
stores it; keep: that sheet's cells (left, top, right, bottom in its
texels, keep_count of them) drawn with the map's own texels, which the
game copies in before the texture is made (hud_hires_mcc_keep) */
struct hud_hires_embedded
{
	const char *tag;
	int bitmap;
	unsigned int width, height;
	unsigned int crc;
	int coverage;
	int point_threshold; /* red: exact discrete meter thresholds, zero elsewhere */
	int title;
	const unsigned int *png;
	unsigned int png_size;
	int mcc;
	const unsigned short *keep;
	unsigned int keep_count;
};

extern const struct hud_hires_embedded hud_hires_embedded[];
extern const unsigned int hud_hires_embedded_count;

/* the texture standing for the bitmap whose pixels are uploaded from address
(guest virtual) with this size, its first mip level being level0_size bytes,
or -1: none, its setting (display.high_res_hud, or display.high_res_text for
a title) off, or pixels other than those the
texture was drawn for (another language's maps, which have their own text,
or modified ones) */
long hud_hires_override_find(unsigned long address, unsigned long width, unsigned long height,
	unsigned long level0_size);
/* whether the asset is an MCC map's stock sheet's, and whether it can
stand for an MCC bitmap of this size (a whole multiple of it, the same
both ways, as large or larger) */
long hud_hires_asset_mcc(long asset);
/* the game's (port/linux/game/hud_hires_tags.c): the texture standing for
an MCC map's bitmap, or -1 (mcc_texture_bridge.c asks as it registers
one); and an MCC sheet's texture's kept cells filled in from the map's own
texels (rgba: the decoded PNG, width by height) */
long hud_hires_mcc_asset(void const *bitmap);
void hud_hires_mcc_keep(long asset, unsigned char *rgba, unsigned long width, unsigned long height);
/* how many times those settings have changed while the game runs: a
texture whose stand-in was found before the last change is found again */
unsigned long hud_hires_settings(void);
/* whether display.title_font draws the titles in Cyborg Interface Gothic
("cyborg"), not the classic Chupathingy Titles (any other value): the
menus' title pictures here and in menu_files.c, the overlay's titles in
ui_overlay.c */
int hud_hires_title_font_cyborg(void);
/* its GL texture (decoded and uploaded, mipmapped, on first use; 0 if it
could not be), and the number of its mip levels */
unsigned int hud_hires_override_texture(long asset, unsigned long *levels);
/* a GL texture drawn from an 8-bit RGBA PNG (as the tools write them), with
all its mip levels, and their number; 0 if it could not be */
unsigned int hud_hires_png_texture(const void *png, unsigned long size, unsigned long *levels);
/* the asset's PNG's pixels, as hud_hires_png_pixels gives them (the
overlay's art of a bitmap it stands for: xgpu_texture_override); NULL for
none, or a title made from the player's files */
unsigned char *hud_hires_override_pixels(long asset, unsigned long *width, unsigned long *height);
/* the HUD's textures for a map's bitmaps (port/linux/game/hud_hires_tags.c),
decoded from their PNGs as it loads, on a thread of their own, so that they
are only uploaded when first drawn; and, as it is unloaded, that stopped and
what was decoded and not drawn let go */
void hud_hires_map_loaded(const long *assets, long count);
void hud_hires_map_unloaded(void);
/* whether its green is its coverage (d3d8_gl.c, nv2a_psh.c: coverage_alpha) */
int hud_hires_override_coverage(long asset);
/* whether its red holds exact segment thresholds, read unfiltered (d3d8_gl.c,
nv2a_psh.c: point_threshold) */
int hud_hires_override_point_threshold(long asset);

/* for a console's own renderer (the Switch's deko3d renderer) and the
overlay's art (menu_art_pixels): an 8-bit RGBA PNG's pixels (malloc'd, red
first, rows top down) and size; NULL if it could not be decoded */
unsigned char *hud_hires_png_pixels(const void *png, unsigned long size, unsigned long *width, unsigned long *height);
#ifdef HALO_CONSOLE_HOST_ART
/* the console's renderer's (the Switch's:
port/switch/guest/xbox_textures_dk.c): a map's sheets, for the host to
decode now; and those decoded and not drawn let go */
void dk_hud_prepare(const long *assets, long count);
void dk_hud_forget(void);
#endif

#endif
