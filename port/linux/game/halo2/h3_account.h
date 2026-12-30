/*
H3_ACCOUNT.H

(Halo 3 mode) What Halo 3 read for each player at sign-in - its unlocks,
hopper access and the bans in force - filled from Delta (h3_account.c; the
rules in h3_account_rules.h), for the game's own checks: the armor a player
may wear, whether START MATCHMAKING may search, whether voice is heard in a
matchmade game.
*/

#ifndef __H3_ACCOUNT_H
#define __H3_ACCOUNT_H

#include "h3_account_rules.h"

/* this machine's local player's record (0 to 3), looked at again every 2 s: a grant or ban that comes later counts */
void h3_account_local(short local_player_index, struct h3_account *account);

/* START MATCHMAKING: whether a local player is kept out of matchmaking, and the line why */
boolean h3_account_matchmaking_refused(char *why, int size);

/* whether this machine's player may talk in a game (a matchmade one: not with the voice ban) */
boolean h3_account_voice_allowed_now(boolean matchmaking);

#endif
