/*
CE_TRANSPORT.H

Halo Custom Edition 1.0.10's join wire, on the GameSpy listing's UDP port
(gamespy_listing.c), off unless the server's settings turn it on
(ce_joins, server/docs/settings.md). Written from our own captures of
Custom Edition 1.0.10's client and dedicated server and from reading the
retail binaries' behavior; see ce_transport.c for the wire.

It answers a Custom Edition client's connection (the transport's
handshake, its key agreement and enciphering, its reliable messages), names
the server's map to it and reads its join request, which the game takes or
refuses (port/common/server/host/server_ce.c).

Built with the host's ABI (server_control.h's rule): only int and char
cross here.
*/

#ifndef CE_TRANSPORT_H
#define CE_TRANSPORT_H

/* (the wire's pieces our client shares: the challenge, the key agreement,
the cipher, a payload's messages) */
#include "../src/ce_wire.h"

enum
{
	/* Custom Edition clients at once, at most (Custom Edition's own game
	holds 16 players) */
	CE_MAXIMUM_PEERS = 16,
	CE_TEXT_SIZE = 80,
};

/* why a join is refused: the client's own message for each (machine
rejected's reason, as Custom Edition's server sends it) */
enum
{
	CE_REJECT_UNKNOWN = 0,
	CE_REJECT_PROTOCOL = 1,
	CE_REJECT_PASSWORD = 2,
	CE_REJECT_FULL = 3,
	CE_REJECT_CDKEY = 4,
	CE_REJECT_BANNED = 6,
	CE_REJECT_KICKED = 7,
};

enum
{
	CE_EVENTS = 64,
	/* a client asks to join (the game answers: ce_transport_accept or
	ce_transport_refuse), has loaded the map, has gone */
	CE_EVENT_JOIN = 1,
	CE_EVENT_LOADED,
	CE_EVENT_LEFT,
};

struct ce_event
{
	int peer;
	int type;
	char name[13];
	/* the client's IPv4 address, host byte order */
	unsigned int address;
};

/* what a client's join request carries */
struct ce_join_request
{
	/* the request's fixed protocol text ("message in a bot" from 1.0.10) */
	char protocol[17];
	/* ASCII, any other character as '?' */
	char password[10];
	char name[13];
	/* the client's CD key hash: 32 hex digits */
	char cdkey_hash[33];
	/* the client's answer to the server's challenge (not checked) */
	unsigned int answer;
};

/* ---------- the socket's side (the listing's thread) */

/* sends one packet to the address (a struct sockaddr_in) */
typedef void (*ce_send_function)(void *context, const void *address, const unsigned char *packet, int length);
/* a line for the server's log (one %s, a) */
typedef void (*ce_notice_function)(const char *format, const char *a);

void ce_transport_start(ce_send_function send, void *context, ce_notice_function notice);
/* the server's name, the map it plays, as Custom Edition names it
(gamespy_map_name), and its most players */
void ce_transport_set_game(const char *name, const char *map, int maximum_players);
/* 1: the game answers each join (ce_transport_accept or
ce_transport_refuse); 0: each is refused at once */
void ce_transport_set_accept(int accept);
/* 1 between games (a game's end showing, the next map loading): a client
that connects is told "the game is ending, hold up" in place of the join's
challenge, and closed 6.6 seconds later, as Custom Edition's own server
does; 0 (the default) in a game or its lobby. A client from one of the
returning addresses (host byte order: clients told to reconnect for the
next game) is never held up */
void ce_transport_set_hold_up(int hold_up, const unsigned long *returning_addresses, int count);
/* a packet from address (a struct sockaddr_in): 1 when it is Custom
Edition's join wire (handled), else 0 (the listing's to answer) */
int ce_transport_packet(const unsigned char *packet, int length, const void *address, unsigned int now_milliseconds);
/* resends and timeouts */
void ce_transport_update(unsigned int now_milliseconds);
/* every connection told it's closed, and forgotten */
void ce_transport_stop(void);

/* ---------- the game's side (any thread) */

/* the next event: 1, else 0 */
int ce_transport_next_event(struct ce_event *event);
/* the join taken: its first payload (game settings and begin game); 0
when the join is gone (refused for waiting too long, or the client left) */
int ce_transport_accept(int peer, const unsigned char *payload, int length);
void ce_transport_refuse(int peer, int reason);
/* a join answered "the game is ending, hold up" (Custom Edition's own
server's answer while its game's end shows) and the connection closed */
void ce_transport_hold_up(int peer);
/* 1 while a join waits for the game's answer */
int ce_transport_awaiting(int peer);
/* a payload to a client in the game: 1 when sent */
int ce_transport_send(int peer, const unsigned char *payload, int length, int reliable);
/* the client's actions so far (struct ce_client_update, ce_messages.h):
0 when it isn't in the game, else 1 + the updates it has sent */
struct ce_client_update;
int ce_transport_client_update(int peer, struct ce_client_update *update);
/* the client's next update, in the order sent (each the whole state, what
it left out filled in): 1, else 0 */
int ce_transport_next_update(int peer, struct ce_client_update *update);
/* the client's next rcon request (its password and command, each ended,
printable ASCII): 1, else 0 */
int ce_transport_next_rcon(int peer, char *password, int password_size, char *command, int command_size);
/* how many of the client's updates wait to be played */
int ce_transport_pending_updates(int peer);
/* the round trip to a client in the game, in milliseconds (smoothed, from
its acknowledgements): -1 when none is known yet */
int ce_transport_ping(int peer);
/* the players' pings its keep-alives carry from now on (struct ce_ping,
ce_messages.h; at most CE_PING_ENTRIES; none: one entry of 0, as before
the game says) */
struct ce_ping;
void ce_transport_set_pings(int peer, const struct ce_ping *pings, int count);
/* the client told it's closed (a kick or the game leaving it) */
void ce_transport_drop(int peer);
/* a client in the game sent away with a reason (CE_REJECT_*: its game
shows why), closed once it has the reason */
void ce_transport_kick(int peer, int reason);

/* ---------- the parts the tests use */

/* the answer to a challenge (ce_challenge_answer), its free characters
from the transport's own numbers */
void ce_challenge_response(const unsigned char challenge[CE_CHALLENGE_SIZE], unsigned char response[CE_CHALLENGE_SIZE]);
/* the server's first message (the challenge, the client's machine number
in the game settings' roster, and the map's name): its length, or 0 */
int ce_message_new_client_challenge(const char *challenge, int machine, const char *map, unsigned char *out, int size);
/* the join refused, with a reason (CE_REJECT_*): its length */
int ce_message_machine_rejected(int reason, unsigned char *out, int size);
/* a join request's message (type 14): 1 and its fields, else 0 */
int ce_parse_join_request(const unsigned char *message, int length, struct ce_join_request *request);

#endif
