/*
DELTA_RATINGS.H

Service 10, ranks and ratings: a skill number per player, title and
playlist (a mean and how sure it is, as Halo 3's), experience, and the
rank shown from them (Halo 2's levels 1 to 50, Halo 3's ranks), with
penalties for quitting. Planned after New Year; menus show no rank until
then.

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

/* a player's rating in a title's playlist: NOT_YET (rating filled with
zeros: no rank shown) */
int delta_ratings_get(int title, const char *playlist, unsigned long long player, struct delta_rating *rating);

#endif
