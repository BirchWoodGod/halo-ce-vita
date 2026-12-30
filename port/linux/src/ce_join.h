/*
CE_JOIN.H

Our client joining a Custom Edition 1.0.10 server, on ce_client.c's
connection: the server's challenge answered with the map's checksum
(ce_map_checksum.c), the join request with the player's name and our CD
key field, the word that the map is there, the game's settings and its
start taken, "loaded" once the game has the map up, then pings and
keep-alives as the 1.0.10 client sends them. A server between games that
says "hold up" is tried again a few seconds later, a few times at most,
and the next game's reconnect is followed.

The CD key field is never a key: it is a random number made once for the
install (ce_join_new_key: anyone's servers can ban it as they would a
key, and no two players share one) with a nonce and a digest in the
layout Custom Edition's field has. A server checking keys with its master
can refuse it.

What the game does with the settings and the game's stream is the
caller's (ce_reader.c reads them); this is the session. Like
ce_client.c: no socket, no address, no clock of its own; one thread.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_JOIN_H
#define CE_JOIN_H

#include "ce_client.h"
#include "ce_reader.h"

enum
{
	/* a ping, and a keep-alive, this often once in the game */
	CE_JOIN_PING_MILLISECONDS = 3000,
	CE_JOIN_KEEP_ALIVE_MILLISECONDS = 3000,
	/* told to hold up (between games): tried again this much later, this
	many times at most (a server can ban an address that joins too often) */
	CE_JOIN_HOLD_UP_RETRY_MILLISECONDS = 8000,
	CE_JOIN_HOLD_UP_TRIES = 6,
	/* the join answered, at most this late */
	CE_JOIN_ANSWER_MILLISECONDS = 20000,
	CE_JOIN_MAP_SIZE = 128,
};

enum
{
	CE_JOIN_IDLE,
	/* the connection's handshake */
	CE_JOIN_CONNECTING,
	/* the challenge answered, the join asked: waiting for the game */
	CE_JOIN_ASKING,
	/* the game's settings and its start had: the game loads the map
	(ce_join_loaded once it has) */
	CE_JOIN_LOADING,
	CE_JOIN_PLAYING,
	/* between connections: told to hold up, or to reconnect for the next
	game */
	CE_JOIN_WAITING,
	CE_JOIN_ENDED,
};

/* why a join ended */
enum
{
	CE_JOIN_NOT_ENDED,
	/* the server refused it (refusal: CE_REJECT_*'s number) */
	CE_JOIN_REFUSED,
	/* we don't have its map */
	CE_JOIN_NO_MAP,
	/* held up too often */
	CE_JOIN_HELD_UP,
	/* the server didn't answer the join */
	CE_JOIN_NO_ANSWER,
	/* the connection ended (connection_reason: CE_CLIENT_*) */
	CE_JOIN_CONNECTION,
	/* ce_join_leave */
	CE_JOIN_LEFT,
	/* the identity's key isn't 32 hex digits (ce_join_new_key's), or is
	all zero: not started */
	CE_JOIN_BAD_KEY,
};

/* what happened, for the caller */
enum
{
	/* the server's map is known (join->map) */
	CE_JOIN_EVENT_MAP = 1,
	/* the game's settings (join->settings) */
	CE_JOIN_EVENT_SETTINGS,
	/* the game starts: load the map, then ce_join_loaded */
	CE_JOIN_EVENT_BEGIN,
	/* a round trip measured (join->ping) */
	CE_JOIN_EVENT_PING,
	/* the scores are up */
	CE_JOIN_EVENT_GAME_OVER,
	/* told to hold up, or to reconnect: connecting again soon */
	CE_JOIN_EVENT_WAITING,
	CE_JOIN_EVENT_ENDED,
};

struct ce_join_identity
{
	/* printable ASCII (anything else is sent as '?') */
	char name[13];
	char password[10];
	/* the install's CD key field number: 32 hex digits (ce_join_new_key) */
	char key[33];
};

struct ce_join;
/* a packet to the server's address */
typedef void (*ce_join_send_function)(void *context, const unsigned char *packet, int length);
/* the checksum of the map of that name (as Custom Edition names it): 1 when
we have it, else 0 */
typedef int (*ce_join_map_function)(void *context, const char *map, unsigned int *checksum);
typedef void (*ce_join_event_function)(void *context, int event, const struct ce_join *join);
/* the game's other payloads (what follows the join: the object stream),
for ce_read_server_payload */
typedef void (*ce_join_payload_function)(void *context, const unsigned char *payload, int length, int reliable);

struct ce_join
{
	int state;
	int ended_reason;
	int refusal;
	int connection_reason;
	struct ce_client client;
	struct ce_join_identity identity;
	ce_join_send_function send;
	ce_join_map_function map_checksum;
	ce_join_event_function event;
	ce_join_payload_function payload;
	void *context;
	unsigned int random;
	unsigned int now;
	/* the server's map and our machine number in its roster */
	char map[CE_JOIN_MAP_SIZE];
	int machine;
	/* the server sends the compact motion (its challenge's byte 9 is 1;
	Custom Edition's own server sends 0): for ce_reader_visitor's compact */
	int compact;
	struct ce_game_settings settings;
	int have_settings;
	unsigned int asked_time;
	unsigned int ping_time;
	unsigned int keep_alive_time;
	/* the last round trip, in milliseconds (-1: none yet) */
	int ping;
	/* between connections: connecting again at this time */
	unsigned int wait_until;
	int hold_ups;
	/* the game over (until the next game's reconnect) */
	int game_over;
	/* leaving: our leave sent (ce_join_leave), closed once the server has
	it or after a second (ce_join_tick) */
	int leaving;
	unsigned int leave_time;
};

/* a new CD key field number (32 hex digits into key) from 16 random bytes */
void ce_join_new_key(const unsigned char random[16], char key[33]);
/* the answer to a server's challenge (7 characters) with the map's checksum */
unsigned int ce_join_answer(unsigned int checksum, const char challenge[7]);
/* the join request (146 bytes into out) for our machine number (the
challenge's): its length */
int ce_join_request(const struct ce_join_identity *identity, int machine, unsigned int answer, unsigned int nonce,
	const char challenge[7], unsigned char out[146]);

/* a join started (seed: any random number; now: the caller's clock in
milliseconds): 1, else 0 (the identity's key isn't one: ended, nothing
sent) */
int ce_join_start(struct ce_join *join, const struct ce_join_identity *identity, ce_join_send_function send,
	ce_join_map_function map_checksum, ce_join_event_function event, ce_join_payload_function payload,
	void *context, unsigned int seed, unsigned int now);
/* a packet from the server's address */
void ce_join_packet(struct ce_join *join, const unsigned char *packet, int length, unsigned int now);
/* pings, keep-alives, retries and timeouts: often (each frame) */
void ce_join_tick(struct ce_join *join, unsigned int now);
/* the game has the map up */
void ce_join_loaded(struct ce_join *join, unsigned int now);
/* a payload of ours in the game (the player's updates): 1 when on its way */
int ce_join_send(struct ce_join *join, const unsigned char *payload, int length, int reliable, unsigned int now);
/* leave: in a game, the server told first as the 1.0.10 client tells it
(our player's removal and the leave, reliably), and the connection closed
once it has them (ce_join_tick, within a second: keep ticking until
CE_JOIN_ENDED); else closed at once */
void ce_join_leave(struct ce_join *join);

#endif
