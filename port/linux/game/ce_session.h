/*
CE_SESSION.H

Our client in a game on a Halo Custom Edition 1.0.10 server (ce_session.c):
experimental, off unless network.ce_servers is on (config.toml, or
HALO_NET_CE_SERVERS=1), and only through the console's ce_connect <address>
for now (no menu). Only in builds with the game browser and Custom Edition
maps (HALO_GAME_BROWSER, HALO_CUSTOM_EDITION).

This first step joins the server (port/linux/src/ce_join.c), loads its map
from the game's settings, starts the game as a network client of a foreign
host, keeps the roster and shows chat and the message of the day. The
objects, our player's input and the game's state come next.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_SESSION_H
#define CE_SESSION_H

#include "cseries.h"

struct network_game;

/* a session is under way (connecting, loading or in the game): the game's
own network client is not used meanwhile */
boolean ce_session_active(void);
/* the session's game (its settings as our network game), from the start
of its map's load until the game ends; else NULL */
struct network_game *ce_session_game(void);
/* the console's ce_connect <address>[:port] (port 2302 if none) */
void ce_session_console(char const *arguments);
/* a console line (typed, or init.txt's): ce_connect <address>[:port] or
ce_disconnect, done and TRUE; anything else FALSE */
boolean ce_session_command(char const *line);
/* each frame: the server's packets, the join's timers, and a correction
of our player's place (one at most) */
void ce_session_update(void);
/* each game tick, after it: our player's input to the server */
void ce_session_tick(void);
/* an rcon request to the server (the console's rcon, a Chimera script's
execute_script: script_rcon.c), once in its game: TRUE when sent */
boolean ce_session_rcon(char const *password, char const *command);
/* leave the server (the console's ce_disconnect, or quitting) */
void ce_session_leave(void);

#endif
