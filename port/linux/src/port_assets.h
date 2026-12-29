/*
PORT_ASSETS.H

The game's own files (port/assets) as the mods replace them
(port/common/content/host/port_assets.c): a mod's assets folder, laid out
as port/assets is. The medals' icons use it today.
*/

#ifndef PORT_ASSETS_H
#define PORT_ASSETS_H

/* what the mods replace now: changes when the mods are found again
(port_mods_scan) or game.mods is turned on or off. What draws from the
mods' files asks each time it draws and makes its picture again when this
has changed */
unsigned long port_assets_generation(void);

/* The cells of an atlas of `count` icons, `columns` to a row, `cell` texels
square, that the mods replace: icon i's from the file
<folder>/<name(i)>.png of the mod loaded last that has it, decoded, fitted
whole within the cell less `margin` texels each side (its shape kept,
centered, shrunk by its area and grown smoothly) and written over the cell,
premultiplied as `texels` (RGBA, rows from the top) is. An icon whose file
cannot be read is logged and kept as it is. How many cells were written;
the log names the mods they are from. */
int port_assets_atlas(unsigned char *texels, int atlas_width, int atlas_height, int cell, int margin, int columns,
	int count, const char *folder, const char *(*name)(int index));

#endif
