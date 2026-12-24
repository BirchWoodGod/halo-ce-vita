/*
SERVER_DELTA_ONLY.H

A dedicated server's delta_only setting (server_delta_only.c): off unless
set. When on, a machine with no Delta session once Delta's handshake is
over (an OpenCE or other Legacy game) is told how to get Delta, then
dropped. Off, nothing changes for anyone.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SERVER_DELTA_ONLY_H
#define SERVER_DELTA_ONLY_H

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

void server_delta_only_set(boolean on);
boolean server_delta_only(void);
/* (each frame: server_commands_update) */
void server_delta_only_update(void);

#endif

#endif
