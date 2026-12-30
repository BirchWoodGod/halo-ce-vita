/*
DELTA_RATINGS.H

Service 10, ranks and ratings: a skill number per player, title and
playlist (a mean and how sure it is, as Halo 3's), experience, and the
rank shown from them (Halo 2's levels 1 to 50, Halo 3's ranks), with
penalties for quitting. Halo 2's level rules are the original's
(game/halo2/h2_level_rules.h); the site keeps the ratings.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_RATINGS_H
#define DELTA_RATINGS_H

struct delta_rating
{
	int title;
	/* the rank shown (Halo 2: 1 to 50; 0 none yet) */
	int level;
	int experience;
	double skill;
	double certainty;
	int games;
	int wins;
};

/* a player's rating in a title's playlist (player 0: this copy's own).
Today this copy's own level alone (1 to 50), as the ratings service last
said it (GET /v2/ratings/players/{account_id}, read by browser.c onto the
site's playlists): DELTA_SERVICE_OK with rating->level; NOT_YET (rating
filled with zeros: no rank shown) for another player, another title, a
playlist with no level yet, or a site without the service; OFFLINE with no
playlists heard. Skill, experience, games and other players' levels come
next. */
int delta_ratings_get(int title, const char *playlist, unsigned long long player, struct delta_rating *rating);
/* this copy's highest level in any of a title's playlists (1 to 50), and
that playlist's name: 0 when none has a level yet */
int delta_ratings_best(int title, char *playlist, int size);

#endif
