/*
H2_EMBLEM_NET.H

(Halo 2 mode, menu round 4) Halo 2 emblems between this project's Halo 2
mode builds in a system link game, over the distributed netcode
(network_distributed.c, _distributed_message_h2_emblems): each joiner
tells the host its own players' emblems, the host keeps every machine's
(its own players' too) and tells every joiner the table, so each machine
draws every player's own emblem (the carnage report's rows, h2_menu.c;
h2_emblem.c h2_emblem_network_player). The checks are
h2_emblem_protocol.c's: a joiner names only its own players (the host
takes the machine from the connection), a host's word is taken only from
the host, and the host holds each machine to a rate.
*/

#ifndef __H2_EMBLEM_NET_H
#define __H2_EMBLEM_NET_H

#include "h2_emblem_protocol.h"

/* the size of one entry (an emblem_net_message) */
unsigned short h2_emblem_net_entry_size(void);
/* (the host, each tick) its own players' emblems into the table, and the
table's changes to every joiner */
void h2_emblem_net_host_tick(void);
/* (a joiner, each tick) its own players' emblems to the host, when they
change and every few seconds */
void h2_emblem_net_client_tick(void);
/* (the host) the whole table to a machine that has loaded */
void h2_emblem_net_send_all(long machine_index);
/* a message's entries: a joiner's on the host (machine_index its sender),
the host's on a joiner (machine_index NONE) */
void h2_emblem_net_handle(void const *entries, short count, long machine_index);
/* (menu round 5) the pregame lobby's emblems: each frame (h2_menu.c), and a
machine's stream message there (the message handlers; TRUE if it was one) */
void h2_emblem_net_lobby_tick(void);
boolean h2_emblem_net_lobby_message(long machine_index, void const *message, long size);

#endif
