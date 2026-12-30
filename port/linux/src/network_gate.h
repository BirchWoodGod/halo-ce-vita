/*
NETWORK_GATE.H

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later

Internet play's switch (network.online) for every request this copy makes
to another computer. Off, the copy connects to no other computer of its own
accord. What still goes out:
- a request to this computer (127.0.0.1, localhost or [::1]: a test's own
  servers, http_url_on_this_computer);
- System Link on the local network, and a game the player joins by its
  address (Direct IP): the game's own sockets, not these requests;
- what the player asks for there and then, made on a thread inside
  network_player_asks_begin/_end: a profile page opened, a device signed
  in or approved, a clip uploaded, logs sent, a game's art fetched, the
  setup screen's Check Now and the update it offers.

The HTTP layers ask network_request_allowed before each connection
(posix_browser.c's requests and downloads, the self-updater's downloads:
posix_update.c, win32_update.c), so a feature that forgets its own check
still makes no request: it gets "internet play is off" as its error.
*/

#ifndef NETWORK_GATE_H
#define NETWORK_GATE_H

/* internet play's setting, network.online (port_config.c): every build */
int network_online_allowed(void);

/* (posix_browser.c: the builds with the game list, HALO_GAME_BROWSER) */
/* whether a request to url may be made now: internet play is on, url is on
this computer, or the calling thread is inside network_player_asks_begin */
int network_request_allowed(const char *url);
/* the calling thread's requests from here to network_player_asks_end are
the player's own, asked for there and then (they nest) */
void network_player_asks_begin(void);
void network_player_asks_end(void);

/* the error a refused request gives */
#define NETWORK_GATE_REFUSED "internet play is off (network.online)"

#endif
