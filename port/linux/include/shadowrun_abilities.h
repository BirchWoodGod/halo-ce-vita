/*
SHADOWRUN_ABILITIES.H

The Shadowrun prototype's magic and tech on its units
(port/linux/game/shadowrun_abilities.c), in Shadowrun mode only.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_ABILITIES_H
#define SHADOWRUN_ABILITIES_H

/* a unit's abilities for this tick, at the end of unit_update (its own
executable's unit update casts and moves them there, 0x169A87 on): nothing
outside Shadowrun mode */
void shadowrun_abilities_unit_update(long unit_index);

/* every unit's abilities forgotten (a new map) */
void shadowrun_abilities_reset(void);

#endif
