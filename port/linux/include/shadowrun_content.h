/*
SHADOWRUN_CONTENT.H

The Shadowrun prototype's 2005 build's content on its 2004 build's maps
(port/linux/game/shadowrun_content.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_CONTENT_H
#define SHADOWRUN_CONTENT_H

/* (cache_files.c, the end of scenario_tags_load, after Forge's) on a 2004
map in Shadowrun mode, the 2005 build's weapons, items and characters
brought in from its missionlet.map, and its additions to the Shadowrun
tags merged into the map's */
void shadowrun_content_tags_loaded(char const *scenario_name);

/* whether the open map has the 2005 build's Shadowrun content: a 2005 map,
or a 2004 map it was brought into (its buy menu's 2005 rows) */
boolean shadowrun_content_2005(void);

/* the version of the game (shadowrun_mode_version) the open map's tags
were merged as, NONE for a map of the 2005 build's or none merged */
short shadowrun_content_version_played(void);

#endif
