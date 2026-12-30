/*
CE_GAME.H

A Custom Edition 1.0.10 server's word on the game itself in our game
(ce_game.c): scores and the game type's state, players' statistics, the
game's end, units killed, what players' actions did, and reloads.
Desktop builds with Custom Edition maps only; elsewhere stubs.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_GAME_H
#define CE_GAME_H

struct ce_delta;

/* a game begins (its objects and players: ce_objects.c) */
void ce_game_begin(void);
/* one of the server's deltas: TRUE when it was one of these */
boolean ce_game_delta(const struct ce_delta *delta);
/* the server's game mode (a whole delta 22, as the payload reader gives it
on its own) */
void ce_game_mode(unsigned int mode);
/* its counts, for the log */
void ce_game_summary(char *out, int size);

#endif
