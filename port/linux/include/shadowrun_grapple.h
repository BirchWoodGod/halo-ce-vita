/*
SHADOWRUN_GRAPPLE.H

The Shadowrun prototype's 2005 Grapple (port/common/modes/shadowrun/game/shadowrun_grapple.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_GRAPPLE_H
#define SHADOWRUN_GRAPPLE_H

/* a unit that has the Grapple fires it (or, with its rope out, lets go)
at its next update: what the 2005 build's slot holding it does (its
0x17AB30, item 6) */
void shadowrun_grapple_request(long unit_index);

/* (units.c, each unit's update in Shadowrun mode) its hook's flight, its
rope, the jump letting go, its line */
void shadowrun_grapple_unit_update(long unit_index);

/* (bipeds.c, before a biped's physics) a pulled, hanging or caught biped's
velocity and no movement of its own: TRUE when it flies so (the physics'
flying) */
boolean shadowrun_grapple_biped_physics(long biped_index, boolean airborne, real_vector3d *velocity,
	real_vector3d *movement_desired);

/* every grapple let go (a new map) */
void shadowrun_grapple_reset(void);

#endif
