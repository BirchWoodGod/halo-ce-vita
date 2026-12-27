/*
H2_MATCH.H

(Halo 2 mode) XBOX LIVE's Quick Match and OptiMatch on Delta matchmaking:
the site's Halo 2 playlists (its own list: no other title's), searched
through the Guide's one search (guide.h's guide_match_*), the game found
joined through Halo 2's own invite join. A party's leader searches for
the whole party, as Halo 2's squad leader did.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_MATCH_H
#define H2_MATCH_H

#include "h2_menu.h"

/* XBOX LIVE's Quick Match (quick: the playlist last searched this run, at
once; none yet, the playlists) or OptiMatch (the playlists): 1 if the
dialog is to open, 0 when the site has no Halo 2 matchmaking (the menu
does as it did without it) */
int h2_match_open(int quick);
/* the dialog's header and rows: the playlists, or the search */
void h2_match_fill(struct h2_menu_file_screen *shown);
/* a row chosen (by its id): 1 if something was done */
int h2_match_choose(char const *id);
/* B on the dialog: the leader's search cancelled (Halo 2's B left
matchmaking); 1 if it was */
int h2_match_back(void);
/* whether the site has Halo 2 matchmaking (its playlists heard, for these
files or not) */
int h2_match_available(void);
/* whether a search or a found game is on */
int h2_match_busy(void);
/* AVAILABLE GAMES' QUICK MATCH row's line: the search on, no playlist for
these files, or what it does */
char const *h2_match_line(void);

#endif
