/*
SHADOWRUN_CONSOLE_LINK.H

The Shadowrun game type's console link on the desktop
(port/common/modes/shadowrun/game/shadowrun_console_link.c): a client's half of the link a
An Xbox Shadowrun build hosts on UDP port 5161 (port/xbox/src/xbox_shadowrun_link.c
in the Xbox Shadowrun build repository), for a game whose host is a console without
Delta Peer. The datagrams are the console's, byte for byte. The host's half
is here too, for a test only (debug.shadowrun_console_host).

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_CONSOLE_LINK_H
#define SHADOWRUN_CONSOLE_LINK_H

/* what a message is handed to: a client's state from its host, a host's
request from one of its machines (its bytes, as they came) */
struct shadowrun_console_link_handlers
{
	void (*state)(const unsigned char *bytes, int size);
	void (*request)(int machine_index, const unsigned char *bytes, int size);
};

void shadowrun_console_link_set(const struct shadowrun_console_link_handlers *handlers);

/* (each frame) a client's: whether it is in a game whose host is a console
without Delta Peer, its host's address (network byte order) and its own
machine's index */
void shadowrun_console_link_client_frame(int joined, unsigned long host_address, int machine_index);
/* whether a client is on the link (its host's state goes there) */
int shadowrun_console_link_client_joined(void);
/* a client's requests to its host; 0 when nothing was sent */
int shadowrun_console_link_send_request(const unsigned char *bytes, int size);

/* the host's, for the test (debug.shadowrun_console_host): its joined
machines, by index, with each one's address; the clients that said they
are listening; its state to them */
void shadowrun_console_link_host_frame(const unsigned char *machine_indices, const unsigned long *addresses, int count);
int shadowrun_console_link_clients(void);
int shadowrun_console_link_send_state(const unsigned char *bytes, int size);

#endif
