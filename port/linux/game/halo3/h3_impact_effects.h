/*
H3_IMPACT_EFFECTS.H

A Halo 3 level's impact effects by the surface hit.

Halo 3 picks what a projectile shows where it lands from the projectile's
material effects by the global material of the very surface it hit, and by
that material's parents where the list has no line for it (Aaron Summers'
Halo 3 decomp, summers-aaron/halo-3, commit fd0106503afb:
source/items/projectiles.cpp, source/effects/material_effects.cpp). This
engine's projectile holds one effect for each of its 33 material types, and
many of Halo 3's materials share a type: the Forerunner metal of Valhalla's
bases took the thick metal's effect, its unbreakable glass the stone's.

So the level's make (h3_effects.inc) leaves here, for each made projectile
and each collision material of the level's structure, the name of the effect
Halo 3 shows there; and the projectile's impact (source/items/projectiles.c)
asks for it. A surface with no line keeps its type's effect.

The table is the make's, plain data: a dedicated server's kept level puts it
back (h2_make_state.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_IMPACT_EFFECTS_H
#define __H3_IMPACT_EFFECTS_H

/* (the make, before a level's effects are made) no lines */
void h3_impact_effects_clear(void);

/* (the make) projectile (this engine's tag name) shows effect (this
engine's tag name) on the structure's collision material material_index.
FALSE: no room, the line left out */
unsigned char h3_impact_effects_add(char const *projectile, long material_index, char const *effect);

/* (the make) projectile shows effect as well - the line's second effect, the weapon's own impact - on the
structure's collision material material_index, or (NONE) on anything with no line of its own */
unsigned char h3_impact_effects_add_second(char const *projectile, long material_index, char const *effect);

/* how many lines there are */
long h3_impact_effects_count(void);

/* the effect a projectile (its definition's tag index) shows on the
structure's collision material material_index: Halo 3's for that surface, or
chosen where there is no line (or its tag is not loaded) */
long h3_impact_effect(long projectile_definition_index, long material_index, long chosen);

/* the second effect a projectile shows where it lands (material_index NONE: not on the structure), NONE */
long h3_impact_second_effect(long projectile_definition_index, long material_index);

#endif
