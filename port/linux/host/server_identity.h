/*
SERVER_IDENTITY.H

Who joined the dedicated server, as the game knows them (server_joins.h
keeps it): each player that joins, or changes their name, recorded with
their machine's hardware id and address and what their client is, and
sv_history, the moderators' look at it. The server program's alone
(HALO_SERVER); in the game's own dedicated mode, nothing.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __SERVER_IDENTITY_H
#define __SERVER_IDENTITY_H

#include "command_line.h"

/* join_history and join_history_days (the settings file's; the environment's
HALO_DEDICATED_JOIN_HISTORY, _DAYS win over it) */
void server_identity_set_join_history(boolean on, long days);
boolean server_identity_join_history(void);
long server_identity_join_history_days(void);

/* (server_commands.c, each frame) the players looked at: a join, or a new
name, recorded */
void server_identity_update(void);

/* sv_history <player|name|hwid|addr#tag> */
boolean server_identity_command_history(struct command_line const *line, boolean json, struct command_output *output);

#endif
