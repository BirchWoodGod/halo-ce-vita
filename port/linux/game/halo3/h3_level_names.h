/*
H3_LEVEL_NAMES.H

A Halo 3 level's display name ("Sierra 117", "The Pit") from the level's own
maps\info\<file>.mapinfo, for text that names a level by its file today.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_LEVEL_NAMES_H
#define H3_LEVEL_NAMES_H

/* the level's English display name, UTF-8, from its .mapinfo; `level` is a
file name ("010_jungle") or a scenario path ending in one
("levels\solo\010_jungle\010_jungle"). NULL when the file has no .mapinfo or
its name is empty. The text is kept until the process ends */
char const *h3_level_display_name(char const *level);

/* whether `level` (as above) is Halo 3's own front end level, mainmenu */
int h3_level_is_main_menu(char const *level);

#endif
