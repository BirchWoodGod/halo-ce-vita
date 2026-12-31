/*
H2_STENCIL_SHADOWS.H

halo2.shadows "stencil" on a Halo 2 level: each object's shadow as a
shadow volume counted in the stencil, in the place of its projected one.
A look to try, off unless asked for.

Which objects cast, in which direction and how dark are the full tier's
rules (h2_shadows.h): four a view, faded with distance, each in Halo 2's
own direction (the lightmap's light at the object turned down) and its
lighting's shadow color. What changes is how the shadow is drawn:
- the object's triangles are posed on the CPU as the shadow map would draw
  them (its parts at the shadow's level of detail, the one render_model is
  given at 0.3 of the object's size on the screen, each vertex placed by
  its two nodes), and those of its children (a held weapon) with them;
- a volume is made from them (h2_stencil_volume.h): the triangles facing
  the light, the same pushed along the light to the far cap and the sides
  of the silhouette. Its far cap is where the Xbox's projected shadow
  ends, four of the object's radii past its center along the light
  (render_objects.c's render_object_shadow_end);
- the volume is drawn into the stencil with depth-fail counting (Carmack's
  reverse, as id's Doom 3 counts its volumes): its back faces add one
  where they are behind what was drawn, its front faces take one away.
  Where the count ends up nonzero, the pixel is in the shadow: the level,
  other objects and the caster itself;
- one pass over the view then multiplies those pixels by the shadow color
  and clears the count.

It is drawn where the projected shadows are (render.c, after the level's
lightmaps and before its textures), so on the level it darkens the light
the textures are later lit by, as the projected shadow does; objects are
darkened as they were drawn. The stencil's bit 0 marks the first-person
weapon there (rasterizer_xbox_models.c); it is moved to bit 7 while the
count uses bits 0 to 6, and moved back after, so the weapon takes no
world shadow and every pass after this one finds the bit as it was.

Computers with bgfx only (display.renderer): with another renderer, or
on Android, the tier draws as "full". Not in mirrors or other targets than the screen, as the projected
shadows. Drawing only: nothing the game keeps or sends changes.

HALO_H2_STENCIL_BIAS (0.02): how far, in the object's radii, the volume is
pushed along the light, so the lit faces are not shadowed by their own cap.
HALO_H2_STENCIL_DEBUG=1: the volumes drawn over the view in color.

Stencil shadows after V (Scarlet-Noble)'s Halo 2 Enhanced; shadow volume
method after id Software's Doom 3 source (GPL).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_STENCIL_SHADOWS_H
#define __H2_STENCIL_SHADOWS_H

/* (render_objects.c's render_object_shadow_begin, its shadow worked out)
the object's shadow as a stencil volume: center and radius its bounding
sphere's as drawn, direction the way the light travels (unit), color what
the shadow multiplies by. TRUE: drawn here (or nothing to draw), the
projected one left out; FALSE: not the stencil tier, the projected one
drawn as before */
unsigned char h2_stencil_shadows_cast(long object_index, float const center[3], float radius, float const direction[3],
	float const color[3]);

/* why the stencil tier can't draw here, in the menus' words, or NULL where
it can: Settings' STENCIL SHADOWS says NOT SUPPORTED with it
(settings_rows.c). Read from display.renderer as it is set, so a change
of renderer shows at once though it draws from the next start; a bgfx
that didn't start draws the tier as "full" (the log says so once) */
const char *h2_stencil_shadows_unsupported(void);

#endif
