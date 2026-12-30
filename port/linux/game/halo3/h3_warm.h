/*
H3_WARM.H

A Halo 3 level's reads that would hold up a frame of play, made ahead of it
(h3_warm.c). HALO_H3_WARM=0: none made ahead, each at its first use.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_WARM_H
#define __H3_WARM_H

/* (the loading screen over the level's first frame) the HUD's definitions
and sprites, the score display's parts and the waypoints' sheet read from
the map now, not at the HUD's first draw */
void h3_warm_hud(void);

#endif
