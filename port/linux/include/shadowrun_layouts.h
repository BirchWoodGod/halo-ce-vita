/*
SHADOWRUN_LAYOUTS.H

Punny88's (HCH) multiplayer layouts for the Shadowrun prototype's 2005
campaign map (port/common/modes/shadowrun/game/shadowrun_layouts.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_LAYOUTS_H
#define SHADOWRUN_LAYOUTS_H

/* (game_engine_shadowrun.c, a Shadowrun game's new map) on The Artifact,
which has no netgame flags, a layout's starting locations, pickup and goal;
TRUE when one was given */
boolean shadowrun_layouts_apply(void);
/* whether a map (its file name, "missionlet") is the one the layouts are
for: a solo map they make an arena of (a dedicated server's playlist) */
boolean shadowrun_layouts_map(char const *file);
/* CTF's two flags where a Shadowrun map has none (after the starts) */
boolean shadowrun_layouts_ctf_flags(void);

#endif
