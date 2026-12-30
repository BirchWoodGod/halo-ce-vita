/*
CE_OBJECTS.H

A Custom Edition 1.0.10 server's objects and players in our game
(ce_objects.c), for its session (ce_session.c): the objects it makes, moves
and deletes, the players it spawns and the other players' actions and
places. Only while a session's game is up.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_OBJECTS_H
#define CE_OBJECTS_H

#include "cseries.h"

struct ce_delta;
struct ce_correction_motion;

/* the game is up (its map loaded, our player in place): nothing from the
server yet. our_player: this machine's player's number on the server */
void ce_objects_begin(int our_player);
/* the game goes: what the server numbered forgotten */
void ce_objects_end(void);
/* one of the server's deltas: TRUE when it was one of these */
boolean ce_objects_delta(const struct ce_delta *delta);
/* its counts, for the log */
void ce_objects_summary(char *out, int size);
/* each frame, while the game is up */
void ce_objects_update(void);
/* the object the server numbers so (NONE: none) */
long ce_objects_object(int number);
/* our player for the server's player number (NONE: none) */
long ce_objects_player(int number);
/* our player for the server's handle of a player (player_create; NONE:
none) */
long ce_objects_player_handle(unsigned int handle);
/* the player at a roster slot left: the server's numbers for it, and its
actions kept, forgotten */
void ce_objects_player_left(int slot);
/* our player at a roster slot (0 to 15; NONE: none) */
long ce_objects_slot_player(int slot);
/* a weapon's magazine's rounds as the server has them (held to what the
weapon's magazine holds) */
void ce_objects_weapon_rounds(long weapon_index, int magazine, int total, boolean have_loaded, int loaded);
/* the server's word on the vehicle our unit drives (local player vehicle
update, 36): its motion taken, glided to as other objects' are. TRUE when
our unit drives that vehicle */
boolean ce_objects_correct_vehicle(long unit_index, struct ce_correction_motion const *motion);

#endif
