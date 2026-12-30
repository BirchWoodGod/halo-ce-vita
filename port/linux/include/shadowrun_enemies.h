/*
SHADOWRUN_ENEMIES.H

The Shadowrun prototype's enemies that cast (port/common/modes/shadowrun/game/shadowrun_enemies.c),
in Shadowrun mode only: its 2005 build's AI checks for Teleport, Strangle
(the Shaman's Firewall), Resurrection and Summon, its teleporting dodge,
the Firewall itself, and the unused enemies (the 2005 Ninja, the 2004
claws marine) placed by a command or a setting.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_ENEMIES_H
#define SHADOWRUN_ENEMIES_H

/* the Shadowrun actor types' choice of action (actor_types.c): the Halo
type FASA copied, then its own checks (its 0x3A610 ninja: Resurrection;
0x39E50 mook, 0x380D0 guard, 0x374F0 dwarf, 0x36CD0 commander:
Resurrection, Strangle, Summon; 0x3A2F0 necro: Resurrection, Summon) */
void shadowrun_ninja_decide_action(long actor_index);
void shadowrun_mook_decide_action(long actor_index);
void shadowrun_caster_decide_action(long actor_index);
void shadowrun_necro_decide_action(long actor_index);

/* (every actor type's choice of action, actor_types.c: the 2004 build's
types are Halo's) its Teleport toward a new firing position, where its srac
says (its 0x13D90 and 0x2E040; the 2004 build's 0x1D6F1, 0x39F42) */
void shadowrun_enemies_decide_action(long actor_index);

/* (danger avoidance, actions.c) whether the actor teleports or dashes out
of danger instead of diving (its actor's 0x7C3 and 0x7CB: its srac's
teleport and tech dash, rolled per danger), and the dodge (its 0x1DC70 and
0x1DAD0): FALSE when it can't now */
boolean shadowrun_enemies_teleport_dodges(long actor_index);
/* how far its way out of danger is looked for (its 0x1C8F0): the
teleport's least distance, untested, or the dash's; below 0 Halo's dive's */
real shadowrun_enemies_escape_distance(long actor_index, boolean *untested);
boolean shadowrun_enemies_teleport_dodge(long actor_index, short escape_direction, real escape_distance,
	real_vector2d *alignment_vector, real ledge_avoidance_distance);

/* the 2005 build's Strangle where its m2ed has the wall of fire (0x380 on:
the Shaman's elfmage tag; its 0x177E40), at a point (NULL: where the
caster aims, within the tag's range): TRUE with its cooldown when made,
FALSE when the tag has none (the 2004 thorns then) */
boolean shadowrun_firewall_cast(long unit_index, byte const *magic, real_point3d const *target, long *cooldown);

/* the unused enemies (the open map's: The Artifact's Ninja, sp2's claws
marine) placed: count of them in front of the first player, in the
nearest enemy encounter (the sr_place_ninjas command); how many */
long shadowrun_enemies_place_near_player(long count);

/* once a tick (the Firewall's fire, the setting's squad) and a new map */
void shadowrun_enemies_update(void);
void shadowrun_enemies_reset(void);

#endif
