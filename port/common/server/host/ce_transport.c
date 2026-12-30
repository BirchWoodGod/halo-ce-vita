/*
CE_TRANSPORT.C

Halo Custom Edition 1.0.10's join wire (ce_transport.h), written from our
own captures of its client and dedicated server and from reading the
retail binaries' behavior. No other project's code.

One UDP port carries everything, GameSpy Transport 2 style:
  - control packets start FE FE <type>: 01 the client's challenge (32
    characters), 02 the server's answer to it and its own challenge, 03
    the client's answer, its key agreement value (16 bytes, big-endian) and
    its connect message (the version, 616999, 4 bytes little-endian), 04
    the server's acceptance with its own value, 00 a reliable message
    (FE FE 00 <sequence:2> <next expected:2> <payload>, big-endian), 64 an
    acknowledgement (<next expected:2>), 68 closed. The handshake packets
    count in the sequence: 01 and 02 are each side's 0, 03 and 04 their 1;
  - anything else from a connected client is an unreliable payload (one
    that would start FE FE is sent as FE FE FE FE ...).
The challenge and its answer, the key agreement, the cipher and the
framing of game messages in a payload are the shared wire's
(port/linux/src/ce_wire.c), which our client's side uses too.

A connection goes: handshake, the server's new client challenge (type 4:
the challenge and the map's name), the client's join request (type 14),
with its word that it has the map (type 21) when the map is one of its
stock maps, then, for now, machine rejected (type 6) with a reason, and the
connection closed.

Nothing here logs an address.
*/

#include "../../../linux/host/ce_transport.h"
#include "../../../linux/host/ce_messages.h"

/* (the sockets' addresses, on Linux and Windows) */
#include "../../../linux/host/server_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define getpid _getpid
#endif

enum
{
	TYPE_DATA = 0x00,
	TYPE_CLIENT_CHALLENGE = 0x01,
	TYPE_SERVER_CHALLENGE = 0x02,
	TYPE_CLIENT_RESPONSE = 0x03,
	TYPE_ACCEPT = 0x04,
	TYPE_ACK = 0x64,
	/* "send me this one again" (the next expected sequence): Custom Edition's
	own server's answer to a reliable packet that came early */
	TYPE_RESEND = 0x65,
	TYPE_CLOSED = 0x68,

	/* a client's ping (its time), and the server's answer */
	MESSAGE_CLIENT_PING = 1,
	MESSAGE_SERVER_PONG = 3,
	MESSAGE_NEW_CLIENT_CHALLENGE = 4,
	MESSAGE_MACHINE_REJECTED = 6,
	/* "the game is ending: hold up", Custom Edition's own server's answer
	to a join while its game's end shows */
	MESSAGE_GAME_IS_ENDING_HOLDUP = 7,
	MESSAGE_JOIN_GAME_REQUEST = 14,
	MESSAGE_MAP_IS_PRECACHED = 21,
	MESSAGE_VERSION = CE_MESSAGE_VERSION,

	MODULUS = CE_MODULUS,
	GENERATOR = CE_GENERATOR,

	/* client updates kept for the game, at most (a client sends at most 64
	before one is taken) */
	UPDATE_QUEUE = 64,
	/* rcon requests kept for the game, at most, and taken from a client a
	second, at most (the rest dropped: scripts' commands, never the game's) */
	RCON_QUEUE = 16,
	RCON_PER_SECOND = 30,
	/* the game's answer to a join, at most this late (a client gives up
	on an unanswered join after about 15 seconds; the game waits up to 12
	for a game to start, server_ce.c) */
	AWAITING_MILLISECONDS = 14000,
	/* the server's keep-alive to a client in the game */
	KEEP_ALIVE_MILLISECONDS = 3000,
	/* a client's reliable packets that came early (ahead of the one
	expected, as packets reorder on the way), kept to take in order, at most;
	and how far ahead one may be */
	EARLY_PACKETS = 16,
	EARLY_WINDOW = 64,
	/* a resend asked for the same packet again, at most this often; and
	one of ours sent again at the client's asking at most this soon after it
	went, and this many times (the ask is unsealed: anyone can send one) */
	RESEND_ASK_MILLISECONDS = 250,
	RESEND_ASKS = 3,
	/* reliable messages not yet acknowledged, at most, and their resends */
	OUTGOING = 8,
	RESEND_MILLISECONDS = 1000,
	/* pongs to one client, at most one this often (its pings come every
	3 seconds) */
	PONG_MILLISECONDS = 250,
	/* a connection with nothing heard from it this long is dropped */
	IDLE_MILLISECONDS = 30000,
	/* and one in the game still loading its map (its join's answer, the
	game's settings and begin game, acknowledged; not yet loaded), this
	long: a slow computer or a big map can take a while, and a client's game
	may say little or nothing while it loads */
	LOADING_IDLE_MILLISECONDS = 120000,
	/* and one taken into the game that hasn't acknowledged its settings
	yet, this long, as Custom Edition's own server lets it go (15 s on the
	rig): frozen, crashed, or never there */
	UNACKNOWLEDGED_IDLE_MILLISECONDS = 15000,
	/* and a refused one this long after the refusal */
	REFUSED_MILLISECONDS = 5000,
	/* and one told to hold up this long after (Custom Edition's own server
	closes it about 6.6 seconds after; its client shows "Waiting for new
	game..." meanwhile) */
	HOLD_UP_MILLISECONDS = 6600,
	/* a close (unsealed) from a connected client: it goes this long after,
	unless something sealed comes from it meanwhile (a client that closed
	says nothing more) */
	CLOSE_MILLISECONDS = 2000,
	/* a connection that finished the handshake and has not asked to join
	is closed this long after (a client asks at once), and one left this
	long can give its place to a new connection when none is free */
	JOIN_WAIT_MILLISECONDS = 10000,
	JOIN_LATE_MILLISECONDS = 2000,
	/* connections that have not asked to join yet (still in the handshake,
	or past it) from one address, at most (a new
	one there takes the place of its oldest); its handshake answered again
	at most this often; the new handshakes answered to one address a second,
	at most, counted by its exact address (the addresses kept: one not seen
	this second gives its place to another) */
	HANDSHAKES_PER_ADDRESS = 8,
	HANDSHAKE_AGAIN_MILLISECONDS = 250,
	HANDSHAKE_ANSWERS_PER_SECOND = 8,
	HANDSHAKE_ADDRESS_PLACES = 64,
	/* and the new handshakes answered a second in all, at most (the
	GameSpy socket's own replies are counted apart: neither keeps the other
	from being answered) */
	HANDSHAKE_ANSWERS_IN_ALL = 400,
	/* a connection quiet this long is one its client has left when a new
	connection's first packet comes from the same address and port */
	RESTARTED_QUIET_MILLISECONDS = 500,
};

enum
{
	PEER_FREE,
	/* the server's challenge sent */
	PEER_CHALLENGED,
	/* accepted: messages flow */
	PEER_CONNECTED,
	/* the join refused: closed once acknowledged */
	PEER_REFUSED,
	/* the join accepted (only while testing: ce_transport_set_accept) */
	PEER_ACCEPTED,
};

static const char join_protocol[] = "message in a bot";

/* every public function holds it: the listing's thread and the game's both call in */
static pthread_mutex_t transport_mutex = PTHREAD_MUTEX_INITIALIZER;

struct outgoing
{
	int used;
	unsigned int sequence;
	unsigned int sent_time;
	/* sent again (its acknowledgement then times nothing), and how often
	at the client's asking (FE FE 65) */
	int resent;
	int asked;
	int length;
	unsigned char packet[CE_PACKET_SIZE + 16];
};

struct early
{
	int used;
	unsigned int sequence;
	int length;
	unsigned char packet[CE_PACKET_SIZE + 16];
};

struct peer
{
	int state;
	struct sockaddr_in address;
	unsigned int heard_time;
	unsigned int refused_time;
	unsigned char challenge[CE_CHALLENGE_SIZE];
	unsigned char expected[CE_CHALLENGE_SIZE];
	/* the server's handshake packet, sent again when the client repeats its own */
	unsigned char handshake[96];
	int handshake_length;
	unsigned int handshake_time;
	/* a close came (unsealed), when; and its last sealed word then */
	int closing;
	unsigned int closing_time;
	unsigned int closing_heard;
	/* when the handshake was finished (PEER_CONNECTED) */
	unsigned int connected_time;
	unsigned int exponent;
	unsigned int key[4];
	/* the next sequence to send, and the next one expected */
	unsigned int out_sequence;
	unsigned int in_sequence;
	struct outgoing outgoing[OUTGOING];
	/* reliable packets that came early, and the resend asked last (the
	sequence, when; 0 time: none) */
	struct early early[EARLY_PACKETS];
	unsigned int resend_sequence;
	unsigned int resend_time;
	/* told to hold up (between games): closed HOLD_UP_MILLISECONDS later */
	int held;
	/* the game's answer to its join (its settings and begin game): the
	reliable packet that carried it, waiting; acknowledged */
	unsigned int accept_sequence;
	int accept_waiting;
	int settings_acknowledged;
	int joined;
	int precached;
	int loaded;
	unsigned int keep_alive_time;
	/* the last pong sent, and when */
	int ponged;
	unsigned int pong_time;
	/* the round trip to the client (milliseconds, smoothed; -1: none yet),
	from its acknowledgements of reliable messages sent once */
	int round_trip;
	/* the players' pings its keep-alives carry (the game's: ce_transport_set_pings) */
	struct ce_ping pings[CE_PING_ENTRIES];
	int ping_count;
	/* the game was told of the join (events), and when */
	int game_known;
	int awaiting;
	unsigned int awaiting_time;
	/* the client's actions so far (its update deltas) */
	struct ce_client_update update;
	int updates;
	/* each update as it came, for the game to play in order */
	struct ce_client_update queue[UPDATE_QUEUE];
	int queue_first;
	int queue_count;
	/* its rcon requests, for the game's scripts, and how many this second
	(the second's start) */
	struct ce_rcon_request rcon[RCON_QUEUE];
	int rcon_first;
	int rcon_count;
	int rcon_taken;
	unsigned int rcon_second;
	struct ce_join_request request;
};

static struct
{
	ce_send_function send;
	void *context;
	ce_notice_function notice;
	char map[CE_TEXT_SIZE];
	char name[CE_TEXT_SIZE];
	int maximum_players;
	int accept;
	/* between games: a connection is told to hold up (ce_transport_set_hold_up) */
	int hold_up;
	/* the addresses (host byte order) of clients told to reconnect for the
	next game: never held up */
	unsigned int returning[CE_MAXIMUM_PEERS];
	int returning_count;
	unsigned int random;
	struct ce_event events[CE_EVENTS];
	int event_first;
	int event_count;
	unsigned int now;
	struct peer peers[CE_MAXIMUM_PEERS];
	/* handshakes answered by address (a hash's place: addresses that share
	one share its count), in the second they count for */
	struct
	{
		unsigned int address;
		unsigned int second;
		int answers;
	} handshake_places[HANDSHAKE_ADDRESS_PLACES];
	unsigned int handshake_second;
	int handshake_answers;
} transport;

/* ---------- small things */

static unsigned int next_random(void)
{
	return ce_random(&transport.random);
}

static void say(const char *format, const char *a)
{
	if (transport.notice)
		transport.notice(format, a);
}

static void new_challenge(unsigned char challenge[CE_CHALLENGE_SIZE])
{
	ce_challenge_new(&transport.random, challenge);
}

/* (the shared wire's answer, its free characters from the transport's
numbers) */
void ce_challenge_response(const unsigned char challenge[CE_CHALLENGE_SIZE], unsigned char response[CE_CHALLENGE_SIZE])
{
	ce_challenge_answer(challenge, response, &transport.random);
}


/* ---------- messages */

int ce_message_new_client_challenge(const char *challenge, int machine, const char *map, unsigned char *out, int size)
{
	int map_length = (int)strnlen(map, 127);
	int length = 1 + 8 + 1 + 4 + 4 + map_length + 1 + 1;

	if (length > size)
		return 0;
	memset(out, 0, (size_t)length);
	out[0] = MESSAGE_VERSION;
	/* (8 bytes: the challenge's text and a NUL; then a byte, two longs) */
	memcpy(out + 1, challenge, strnlen(challenge, 7));
	/* (the byte after: 1 asks the client for the compact motion (the
	retail client's 0x4c6460: 16-bit velocities); Custom Edition's own
	server sends 0, the full motion ce_messages.c writes) */
	out[9] = 0;
	/* (the client's machine number: it finds its own player in the game
	settings' roster by it. Custom Edition's own server numbers its
	clients' machines from 0, so a second client is told 1) */
	out[13] = (unsigned char)machine;
	memcpy(out + 18, map, (size_t)map_length);
	out[length - 1] = MESSAGE_NEW_CLIENT_CHALLENGE;
	return length;
}

int ce_message_machine_rejected(int reason, unsigned char *out, int size)
{
	if (size < 6)
		return 0;
	out[0] = MESSAGE_VERSION;
	out[1] = (unsigned char)((unsigned int)reason >> 24);
	out[2] = (unsigned char)((unsigned int)reason >> 16);
	out[3] = (unsigned char)((unsigned int)reason >> 8);
	out[4] = (unsigned char)reason;
	out[5] = MESSAGE_MACHINE_REJECTED;
	return 6;
}

/* big-endian 16-bit characters as ASCII */
static void wide_text(const unsigned char *data, int count, char *out)
{
	int index;

	for (index = 0; index < count; index++)
	{
		unsigned int character = ce_read_u16(data + index * 2);

		if (!character)
			break;
		out[index] = character >= 0x20 && character < 0x7f ? (char)character : '?';
	}
	out[index] = 0;
}

int ce_parse_join_request(const unsigned char *message, int length, struct ce_join_request *request)
{
	int index;

	/* version 1: protocol 16, password 9 shorts, CD key 73, a byte, name 12
	shorts, 2 shorts, 4 bytes, the answer (a long), then the type */
	memset(request, 0, sizeof(*request));
	if (length != 146 || message[0] != MESSAGE_VERSION || message[length - 1] != MESSAGE_JOIN_GAME_REQUEST)
		return 0;
	memcpy(request->protocol, message + 1, 16);
	request->protocol[16] = 0;
	wide_text(message + 17, 9, request->password);
	request->password[9] = 0;
	for (index = 0; index < 32 && message[35 + index]; index++)
	{
		char character = (char)message[35 + index];

		request->cdkey_hash[index] = ((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
			(character >= 'A' && character <= 'F')) ? character : '?';
	}
	request->cdkey_hash[index] = 0;
	wide_text(message + 109, 12, request->name);
	request->answer = ((unsigned int)message[141] << 24) | ((unsigned int)message[142] << 16) |
		((unsigned int)message[143] << 8) | message[144];
	return 1;
}

/* ---------- connections */

static struct peer *find_peer(const struct sockaddr_in *address)
{
	int index;

	for (index = 0; index < CE_MAXIMUM_PEERS; index++)
	{
		struct peer *peer = &transport.peers[index];

		if (peer->state != PEER_FREE && peer->address.sin_addr.s_addr == address->sin_addr.s_addr &&
			peer->address.sin_port == address->sin_port)
		{
			return peer;
		}
	}
	return NULL;
}

static void send_raw(struct peer *peer, const unsigned char *packet, int length)
{
	if (transport.send)
		transport.send(transport.context, &peer->address, packet, length);
}

static void send_control(struct peer *peer, int type)
{
	unsigned char packet[5];

	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = (unsigned char)type;
	if (type == TYPE_ACK || type == TYPE_RESEND)
	{
		ce_write_u16(packet + 3, peer->in_sequence);
		send_raw(peer, packet, 5);
	}
	else
		send_raw(peer, packet, 3);
}

/* a payload, reliably */
static int send_payload(struct peer *peer, const unsigned char *payload, int payload_length, unsigned int now)
{
	struct outgoing *slot = NULL;
	int sealed, index;

	for (index = 0; index < OUTGOING; index++)
	{
		if (!peer->outgoing[index].used)
		{
			slot = &peer->outgoing[index];
			break;
		}
	}
	if (!slot || payload_length <= 0)
		return 0;
	sealed = ce_seal(peer->key, payload, payload_length, slot->packet + 7, CE_PACKET_SIZE);
	if (!sealed)
		return 0;
	slot->packet[0] = 0xfe;
	slot->packet[1] = 0xfe;
	slot->packet[2] = TYPE_DATA;
	ce_write_u16(slot->packet + 3, peer->out_sequence);
	ce_write_u16(slot->packet + 5, peer->in_sequence);
	slot->length = 7 + sealed;
	slot->sequence = peer->out_sequence;
	slot->sent_time = now;
	slot->resent = 0;
	slot->asked = 0;
	slot->used = 1;
	peer->out_sequence = (peer->out_sequence + 1) & 0xffff;
	send_raw(peer, slot->packet, slot->length);
	return 1;
}

/* a payload, unreliably */
static void send_unreliable(struct peer *peer, const unsigned char *payload, int payload_length)
{
	unsigned char packet[CE_PACKET_SIZE + 16];
	int sealed;

	if (payload_length <= 0)
		return;
	sealed = ce_seal(peer->key, payload, payload_length, packet + 2, CE_PACKET_SIZE);
	if (!sealed)
		return;
	/* (one that would start FE FE is marked with FE FE first) */
	if (packet[2] == 0xfe && packet[3] == 0xfe)
	{
		packet[0] = 0xfe;
		packet[1] = 0xfe;
		send_raw(peer, packet, sealed + 2);
	}
	else
		send_raw(peer, packet + 2, sealed);
}

static void send_keep_alive(struct peer *peer, unsigned int now)
{
	unsigned char out[128];
	struct ce_payload payload;

	peer->keep_alive_time = now;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_server_keep_alive(&payload, peer->pings, peer->ping_count);
	send_unreliable(peer, out, ce_payload_end(&payload));
}

/* a game message, reliably */
static int send_message(struct peer *peer, const unsigned char *message, int length, unsigned int now)
{
	unsigned char payload[CE_PACKET_SIZE];

	return send_payload(peer, payload, ce_payload_from_message(message, length, payload, sizeof(payload)), now);
}

static void queue_update(void *context, const struct ce_client_update *update)
{
	struct peer *peer = context;

	if (peer->queue_count == UPDATE_QUEUE)
	{
		peer->queue_first = (peer->queue_first + 1) % UPDATE_QUEUE;
		peer->queue_count--;
	}
	peer->queue[(peer->queue_first + peer->queue_count) % UPDATE_QUEUE] = *update;
	peer->queue_count++;
}

/* (an rcon request: kept while there is room and it is under the rate) */
static void queue_rcon(void *context, const struct ce_rcon_request *request)
{
	struct peer *peer = context;

	if (transport.now - peer->rcon_second >= 1000)
	{
		peer->rcon_second = transport.now;
		peer->rcon_taken = 0;
	}
	if (peer->rcon_count == RCON_QUEUE || peer->rcon_taken >= RCON_PER_SECOND)
		return;
	peer->rcon_taken++;
	peer->rcon[(peer->rcon_first + peer->rcon_count) % RCON_QUEUE] = *request;
	peer->rcon_count++;
}

static int peer_number(const struct peer *peer);

static void push_event(const struct peer *peer, int type)
{
	struct ce_event *event;

	if (transport.event_count == CE_EVENTS)
	{
		transport.event_first = (transport.event_first + 1) % CE_EVENTS;
		transport.event_count--;
	}
	event = &transport.events[(transport.event_first + transport.event_count) % CE_EVENTS];
	event->peer = peer_number(peer);
	event->type = type;
	snprintf(event->name, sizeof(event->name), "%s", peer->request.name);
	event->address = ntohl(peer->address.sin_addr.s_addr);
	transport.event_count++;
}

static int peer_number(const struct peer *peer)
{
	return (int)(peer - transport.peers);
}

static void forget(struct peer *peer)
{
	if (peer->game_known)
		push_event(peer, CE_EVENT_LEFT);
	memset(peer, 0, sizeof(*peer));
	peer->state = PEER_FREE;
}

/* our reliable packets an acknowledgement frees: how many (only the real
client, which read them, can free one) */
static int acknowledged(struct peer *peer, unsigned int next_expected, unsigned int now)
{
	int index, freed = 0;

	/* (only up to what was sent: one past it acknowledges nothing) */
	if (((peer->out_sequence - next_expected) & 0xffff) >= 0x8000)
		return 0;

	for (index = 0; index < OUTGOING; index++)
	{
		struct outgoing *slot = &peer->outgoing[index];

		/* (a sequence before the next expected one, allowing for the wrap) */
		if (slot->used && ((next_expected - slot->sequence - 1) & 0xffff) < 0x8000)
		{
			slot->used = 0;
			freed++;
			/* (the game's settings and begin game, acknowledged: the client
			goes on to load the map) */
			if (peer->accept_waiting && slot->sequence == peer->accept_sequence)
			{
				peer->accept_waiting = 0;
				peer->settings_acknowledged = 1;
			}
			/* (a message sent once: its round trip, smoothed, as a ping) */
			if (!slot->resent && now - slot->sent_time < RESEND_MILLISECONDS)
			{
				int sample = (int)(now - slot->sent_time);

				peer->round_trip = peer->round_trip < 0 ? sample : (peer->round_trip * 7 + sample + 4) / 8;
			}
		}
	}
	return freed;
}

/* a reliable packet of ours sent again at the client's asking, if it is
still waiting, went at least RESEND_ASK_MILLISECONDS ago, and was not sent
again this way RESEND_ASKS times already (its regular resends go on) */
static void resend(struct peer *peer, unsigned int sequence, unsigned int now)
{
	int index;

	for (index = 0; index < OUTGOING; index++)
	{
		struct outgoing *slot = &peer->outgoing[index];

		if (slot->used && slot->sequence == sequence && now - slot->sent_time >= RESEND_ASK_MILLISECONDS &&
			slot->asked < RESEND_ASKS)
		{
			slot->asked++;
			slot->sent_time = now;
			slot->resent = 1;
			send_raw(peer, slot->packet, slot->length);
			return;
		}
	}
}

static int all_acknowledged(const struct peer *peer)
{
	int index;

	for (index = 0; index < OUTGOING; index++)
	{
		if (peer->outgoing[index].used)
			return 0;
	}
	return 1;
}

static void refuse(struct peer *peer, int reason, unsigned int now)
{
	unsigned char message[8];
	int length = ce_message_machine_rejected(reason, message, sizeof(message));

	send_message(peer, message, length, now);
	peer->state = PEER_REFUSED;
	peer->refused_time = now;
}

/* a join answered "the game is ending, hold up" (its data four zero bytes,
as Custom Edition's own server sends it), the connection closed once that
is acknowledged, as a refusal's */
static void hold_up(struct peer *peer, unsigned int now)
{
	static const unsigned char message[] = { MESSAGE_VERSION, 0, 0, 0, 0, MESSAGE_GAME_IS_ENDING_HOLDUP };

	send_message(peer, message, (int)sizeof(message), now);
	peer->state = PEER_REFUSED;
	peer->refused_time = now;
	peer->held = 1;
}

static void message_received(void *context, const unsigned char *message, int length)
{
	struct peer *peer = context;
	int type = message[length - 1];

	if (type == MESSAGE_JOIN_GAME_REQUEST && !peer->joined)
	{
		char line[CE_TEXT_SIZE * 2];

		if (!ce_parse_join_request(message, length, &peer->request))
		{
			say("ce: a Custom Edition join request could not be read%s", "");
			return;
		}
		peer->joined = 1;
		snprintf(line, sizeof(line), "\"%s\"%s", peer->request.name,
			strcmp(peer->request.protocol, join_protocol) ? " (an unknown protocol)" : "");
		say("ce: a Custom Edition player asks to join: %s", line);
	}
	else if (type == MESSAGE_MAP_IS_PRECACHED)
	{
		peer->precached = 1;
	}
	else if (type == CE_MESSAGE_CLIENT_LOADED && !peer->loaded)
	{
		peer->loaded = 1;
		say("ce: a Custom Edition player loaded the map%s", "");
		if (peer->game_known)
			push_event(peer, CE_EVENT_LOADED);
	}
}

/* a new handshake's answer to address may go now: 1 (counted), else 0.
Counted by the exact address: one address's count is never another's */
static int handshake_answer_allowed(const struct sockaddr_in *address, unsigned int now)
{
	unsigned int key = (unsigned int)address->sin_addr.s_addr, second = now / 1000 + 1;
	int index, place = -1;

	if (transport.handshake_second != second)
	{
		transport.handshake_second = second;
		transport.handshake_answers = 0;
	}
	if (transport.handshake_answers >= HANDSHAKE_ANSWERS_IN_ALL)
		return 0;

	for (index = 0; index < HANDSHAKE_ADDRESS_PLACES; index++)
	{
		if (transport.handshake_places[index].second && transport.handshake_places[index].address == key)
		{
			place = index;
			break;
		}
	}
	/* (a new address: a place not used this second, else the one used
	longest ago) */
	if (place < 0)
	{
		for (index = 0; index < HANDSHAKE_ADDRESS_PLACES; index++)
		{
			if (place < 0 || transport.handshake_places[index].second < transport.handshake_places[place].second)
				place = index;
		}
		transport.handshake_places[place].address = key;
		transport.handshake_places[place].second = 0;
	}
	if (transport.handshake_places[place].second != second)
	{
		transport.handshake_places[place].second = second;
		transport.handshake_places[place].answers = 0;
	}
	if (transport.handshake_places[place].answers >= HANDSHAKE_ANSWERS_PER_SECOND)
		return 0;
	transport.handshake_places[place].answers++;
	transport.handshake_answers++;
	return 1;
}

/* whether a connection has not asked to join yet: still in the handshake,
or past it with no join request (the game knows nothing of it) */
static int before_join(const struct peer *peer)
{
	return peer->state == PEER_CHALLENGED || (peer->state == PEER_CONNECTED && !peer->joined && !peer->game_known);
}

/* the place of the connection from address's host that has not asked to
join and was left longest, when it has HANDSHAKES_PER_ADDRESS of them;
else -1 */
static int handshake_of_address(const struct sockaddr_in *address, unsigned int now)
{
	int index, count = 0, oldest = -1;

	for (index = 0; index < CE_MAXIMUM_PEERS; index++)
	{
		const struct peer *peer = &transport.peers[index];

		if (!before_join(peer) || peer->address.sin_addr.s_addr != address->sin_addr.s_addr)
			continue;
		count++;
		if (oldest < 0 || now - peer->heard_time > now - transport.peers[oldest].heard_time)
			oldest = index;
	}
	return count >= HANDSHAKES_PER_ADDRESS ? oldest : -1;
}

static void client_challenge(const unsigned char *packet, int length, const struct sockaddr_in *address, unsigned int now)
{
	struct peer *peer = find_peer(address);
	unsigned char *reply;
	int index;

	if (length < 7 + CE_CHALLENGE_SIZE)
		return;
	if (peer && peer->state == PEER_CHALLENGED)
	{
		/* (the client's challenge again: the same answer, not too often;
		its place is had, so the new handshakes' count is not this one's) */
		if (peer->handshake_length && now - peer->handshake_time >= HANDSHAKE_AGAIN_MILLISECONDS)
		{
			peer->handshake_time = now;
			send_raw(peer, peer->handshake, peer->handshake_length);
		}
		return;
	}
	/* (a new connection from an address and port that has one: the client
	was restarted or reconnects, and the old one is gone. A first packet is
	unsealed, so an old one still talking goes as a close does, once nothing
	sealed follows; the client's next challenge is answered then) */
	if (peer && now - peer->heard_time < RESTARTED_QUIET_MILLISECONDS)
	{
		if (!peer->closing)
		{
			peer->closing = 1;
			peer->closing_time = now;
			peer->closing_heard = peer->heard_time;
		}
		return;
	}
	if (!handshake_answer_allowed(address, now))
		return;
	if (peer)
		forget(peer);
	/* (one address holds a few places in the handshake at most: its next
	takes its own oldest) */
	index = handshake_of_address(address, now);
	if (index < 0)
	{
		for (index = 0; index < CE_MAXIMUM_PEERS && transport.peers[index].state != PEER_FREE; index++)
			;
	}
	/* (none free: the place of the challenge left unanswered longest. A
	first packet is anyone's, from any address: challenges alone never keep
	a player out) */
	if (index == CE_MAXIMUM_PEERS)
	{
		int oldest = -1;

		for (index = 0; index < CE_MAXIMUM_PEERS; index++)
		{
			if (transport.peers[index].state == PEER_CHALLENGED &&
				(oldest < 0 || now - transport.peers[index].heard_time > now - transport.peers[oldest].heard_time))
			{
				oldest = index;
			}
		}
		/* (then the place of the connection that finished the handshake
		longest ago and still has not asked to join: a client asks at once,
		so one left this long is no player's) */
		if (oldest < 0)
		{
			int other;

			for (other = 0; other < CE_MAXIMUM_PEERS; other++)
			{
				const struct peer *late = &transport.peers[other];

				if (late->state == PEER_CONNECTED && before_join(late) &&
					now - late->connected_time >= JOIN_LATE_MILLISECONDS &&
					(oldest < 0 || now - late->connected_time > now - transport.peers[oldest].connected_time))
				{
					oldest = other;
				}
			}
		}
		if (oldest < 0)
			return;
		index = oldest;
	}
	peer = &transport.peers[index];
	forget(peer);
	peer->state = PEER_CHALLENGED;
	peer->address = *address;
	peer->heard_time = now;
	peer->round_trip = -1;
	peer->in_sequence = 1;
	new_challenge(peer->challenge);
	ce_challenge_response(peer->challenge, peer->expected);
	reply = peer->handshake;
	reply[0] = 0xfe;
	reply[1] = 0xfe;
	reply[2] = TYPE_SERVER_CHALLENGE;
	ce_write_u16(reply + 3, 0);
	ce_write_u16(reply + 5, peer->in_sequence);
	ce_challenge_response(packet + 7, reply + 7);
	memcpy(reply + 7 + CE_CHALLENGE_SIZE, peer->challenge, CE_CHALLENGE_SIZE);
	peer->handshake_length = 7 + 2 * CE_CHALLENGE_SIZE;
	peer->out_sequence = 1;
	peer->handshake_time = now;
	send_raw(peer, reply, peer->handshake_length);
	say("ce: a Custom Edition client is connecting%s", "");
}

/* whether an address (host byte order) is a client's told to reconnect */
static int returning(unsigned int address)
{
	int index;

	for (index = 0; index < transport.returning_count; index++)
	{
		if (transport.returning[index] == address)
			return 1;
	}
	return 0;
}

/* a key agreement value of small order (its fourth power 1) */
static int weak_value(unsigned int value)
{
	unsigned long long square = (unsigned long long)value * value % MODULUS;

	return square * square % MODULUS == 1;
}

static void client_response(struct peer *peer, const unsigned char *packet, int length, unsigned int now)
{
	unsigned char challenge_message[200];
	char challenge_text[8];
	unsigned char *reply;
	unsigned int client_value, server_value, version;
	int index, message_length;

	if (peer->state != PEER_CHALLENGED)
	{
		/* (its response again: the same acceptance) */
		if (peer->state == PEER_CONNECTED && peer->handshake_length)
			send_raw(peer, peer->handshake, peer->handshake_length);
		return;
	}
	if (length < 7 + CE_CHALLENGE_SIZE + 16 + 4)
		return;
	if (!ce_response_matches(peer->expected, packet + 7))
	{
		say("ce: a Custom Edition client's answer was wrong%s", "");
		send_control(peer, TYPE_CLOSED);
		forget(peer);
		return;
	}
	peer->heard_time = now;
	version = ce_read_u32_le(packet + 7 + CE_CHALLENGE_SIZE + 16);
	if (version != CE_CLIENT_VERSION)
	{
		say("ce: a Custom Edition client of another version was turned away%s", "");
		send_control(peer, TYPE_CLOSED);
		forget(peer);
		return;
	}
	/* (the value, big-endian in 16 bytes, is below 65537) */
	client_value = ((unsigned int)packet[7 + CE_CHALLENGE_SIZE + 13] << 16) |
		((unsigned int)packet[7 + CE_CHALLENGE_SIZE + 14] << 8) | packet[7 + CE_CHALLENGE_SIZE + 15];
	for (index = 0; index < 13; index++)
	{
		if (packet[7 + CE_CHALLENGE_SIZE + index])
			client_value = 0;
	}
	/* (and one of the four whose fourth power is 1: 1, 256, 65281 and
	65536, which would make the shared number one of those four whatever the
	server's) */
	if (client_value == 0 || client_value >= MODULUS || weak_value(client_value))
	{
		send_control(peer, TYPE_CLOSED);
		forget(peer);
		return;
	}
	peer->exponent = 2 + next_random() % (MODULUS - 3);
	server_value = ce_power(GENERATOR, peer->exponent);
	ce_key_from_secret(ce_power(client_value, peer->exponent), peer->key);
	peer->in_sequence = 2;
	reply = peer->handshake;
	memset(reply, 0, 7 + 16);
	reply[0] = 0xfe;
	reply[1] = 0xfe;
	reply[2] = TYPE_ACCEPT;
	ce_write_u16(reply + 3, 1);
	ce_write_u16(reply + 5, peer->in_sequence);
	reply[7 + 13] = (unsigned char)(server_value >> 16);
	reply[7 + 14] = (unsigned char)(server_value >> 8);
	reply[7 + 15] = (unsigned char)server_value;
	peer->handshake_length = 7 + 16;
	peer->out_sequence = 2;
	peer->state = PEER_CONNECTED;
	peer->connected_time = now;
	send_raw(peer, reply, peer->handshake_length);

	/* (between games: "hold up" in its place, as Custom Edition's own server
	answers a connection while its game's end shows or it waits for the next) */
	if (transport.hold_up && !returning(ntohl(peer->address.sin_addr.s_addr)))
	{
		hold_up(peer, now);
		say("ce: a Custom Edition client connecting between games was told to hold up%s", "");
		return;
	}
	/* (the challenge: 7 lowercase letters) */
	for (index = 0; index < 7; index++)
		challenge_text[index] = (char)('a' + next_random() % 26);
	challenge_text[7] = 0;
	message_length = ce_message_new_client_challenge(challenge_text, peer_number(peer), transport.map[0] ? transport.map : "unknown",
		challenge_message, sizeof(challenge_message));
	send_message(peer, challenge_message, message_length, now);
}

/* the client's updates in a payload; an update with an impossible facing is
refused (counted in ce_messages.c, noted once) */
static int read_updates(struct peer *peer, const unsigned char *payload, int payload_length)
{
	static int noted;
	int before = ce_refused_facings();
	int count = ce_payload_read_client_messages(payload, payload_length, &peer->update, queue_update,
		peer->state == PEER_ACCEPTED ? queue_rcon : NULL, peer);

	if (ce_refused_facings() != before && !noted)
	{
		noted = 1;
		say("ce: a Custom Edition client's update with an impossible facing was refused%s", "");
	}
	return count;
}

/* a client's pings (message 1: its own time) in a payload, each answered
at once with a pong (message 3: its time back and ours), unreliably, as
Custom Edition's own server does, joined or not (it answers while it holds
a client up too); its game shows the round trip. At most one a quarter
second a client */
struct pings
{
	unsigned int times[4];
	int count;
};

static void ping_found(void *context, const unsigned char *message, int length)
{
	struct pings *pings = context;

	if (length == 6 && message[0] == MESSAGE_VERSION && message[5] == MESSAGE_CLIENT_PING &&
		pings->count < (int)(sizeof(pings->times) / sizeof(pings->times[0])))
	{
		pings->times[pings->count++] = ((unsigned int)message[1] << 24) | ((unsigned int)message[2] << 16) |
			((unsigned int)message[3] << 8) | message[4];
	}
}

static void answer_pings(struct peer *peer, const unsigned char *payload, int payload_length, unsigned int now)
{
	struct pings pings;
	unsigned char pong[10], out[32];

	pings.count = 0;
	ce_payload_messages(payload, payload_length, ping_found, &pings);
	if (!pings.count || (peer->ponged && now - peer->pong_time < PONG_MILLISECONDS))
		return;
	peer->ponged = 1;
	peer->pong_time = now;
	pong[0] = MESSAGE_VERSION;
	pong[1] = (unsigned char)(pings.times[0] >> 24);
	pong[2] = (unsigned char)(pings.times[0] >> 16);
	pong[3] = (unsigned char)(pings.times[0] >> 8);
	pong[4] = (unsigned char)pings.times[0];
	pong[5] = (unsigned char)(now >> 24);
	pong[6] = (unsigned char)(now >> 16);
	pong[7] = (unsigned char)(now >> 8);
	pong[8] = (unsigned char)now;
	pong[9] = MESSAGE_SERVER_PONG;
	send_unreliable(peer, out, ce_payload_from_message(pong, sizeof(pong), out, sizeof(out)));
}

/* an unreliable payload from a client with a key (its updates once in the
game, its pings at any time) */
static void unreliable_payload(struct peer *peer, const unsigned char *data, int length, unsigned int now)
{
	unsigned char payload[CE_PACKET_SIZE];
	int payload_length;

	if (peer->state == PEER_CHALLENGED || peer->state == PEER_FREE)
		return;
	payload_length = ce_open(peer->key, data, length, payload, sizeof(payload));
	if (payload_length <= 0)
		return;
	peer->heard_time = now;
	answer_pings(peer, payload, payload_length, now);
	if (peer->state == PEER_ACCEPTED)
		peer->updates += read_updates(peer, payload, payload_length);
}

/* the expected reliable packet, taken: 1, else 0 (one that doesn't open:
not taken, the client sends it again) */
static int take_reliable(struct peer *peer, const unsigned char *packet, int length, unsigned int now)
{
	unsigned char payload[CE_PACKET_SIZE];
	int payload_length;

	payload_length = ce_open(peer->key, packet + 7, length - 7, payload, sizeof(payload));
	if (payload_length < 0)
		return 0;
	peer->heard_time = now;
	/* (its acknowledgement of ours: only from a packet that opens) */
	acknowledged(peer, ce_read_u16(packet + 5), now);
	peer->in_sequence = (peer->in_sequence + 1) & 0xffff;
	if (peer->state == PEER_ACCEPTED)
	{
		ce_payload_messages(payload, payload_length, message_received, peer);
		peer->updates += read_updates(peer, payload, payload_length);
	}
	if (peer->state == PEER_CONNECTED)
	{
		ce_payload_messages(payload, payload_length, message_received, peer);
		/* (the server answers the join request itself: a client asked for a
		map that isn't one of its stock maps tells nothing more until then).
		With the game taking joins, it decides (ce_transport_accept or
		ce_transport_refuse) */
		if (peer->joined && transport.accept && !peer->game_known)
		{
			peer->game_known = 1;
			peer->awaiting = 1;
			peer->awaiting_time = now;
			push_event(peer, CE_EVENT_JOIN);
			return 1;
		}
		if (peer->joined && !transport.accept)
		{
			char reason[16];

			/* (joining isn't there yet: a clean refusal) */
			snprintf(reason, sizeof(reason), "%d", CE_REJECT_UNKNOWN);
			refuse(peer, CE_REJECT_UNKNOWN, now);
			say("ce: the join was refused (reason %s): Custom Edition players can't play here yet", reason);
			/* (refused: no acknowledgement of its own, as before) */
			return 2;
		}
	}
	return 1;
}

/* a reliable packet: the expected one taken, and those that came early
after it, in order; one that came early kept (and the expected one asked
for again, as Custom Edition's own server asks: once, then again only
after a while); one already had acknowledged again */
static void reliable_data(struct peer *peer, const unsigned char *packet, int length, unsigned int now)
{
	unsigned int sequence = ce_read_u16(packet + 3);
	unsigned int ahead = (sequence - peer->in_sequence) & 0xffff;
	int index, taken;

	if (ahead == 0)
	{
		int took = take_reliable(peer, packet, length, now);

		if (took != 1)
			return;
		/* (and the early ones that follow it) */
		do
		{
			taken = 0;
			for (index = 0; index < EARLY_PACKETS && peer->state != PEER_FREE; index++)
			{
				struct early *early = &peer->early[index];

				if (early->used && early->sequence == peer->in_sequence)
				{
					early->used = 0;
					took = take_reliable(peer, early->packet, early->length, now);
					if (took == 2)
						return;
					if (!took)
						break;
					taken = 1;
				}
			}
		} while (taken);
		/* (any left behind the expected one now: already taken) */
		for (index = 0; index < EARLY_PACKETS; index++)
		{
			if (peer->early[index].used && ((peer->early[index].sequence - peer->in_sequence) & 0xffff) >= EARLY_WINDOW)
				peer->early[index].used = 0;
		}
		send_control(peer, TYPE_ACK);
		return;
	}
	if (ahead < EARLY_WINDOW && length <= (int)sizeof(peer->early[0].packet))
	{
		unsigned char payload[CE_PACKET_SIZE];
		int free_slot = -1;

		/* (only one that opens with the connection's key: junk keeps no
		place and asks for nothing) */
		if (ce_open(peer->key, packet + 7, length - 7, payload, sizeof(payload)) < 0)
			return;
		peer->heard_time = now;
		acknowledged(peer, ce_read_u16(packet + 5), now);

		for (index = 0; index < EARLY_PACKETS; index++)
		{
			if (peer->early[index].used && peer->early[index].sequence == sequence)
				break;
			if (!peer->early[index].used && free_slot < 0)
				free_slot = index;
		}
		if (index == EARLY_PACKETS && free_slot >= 0)
		{
			struct early *early = &peer->early[free_slot];

			early->used = 1;
			early->sequence = sequence;
			early->length = length;
			memcpy(early->packet, packet, (size_t)length);
		}
		if (peer->resend_sequence != peer->in_sequence || !peer->resend_time ||
			now - peer->resend_time >= RESEND_ASK_MILLISECONDS)
		{
			peer->resend_sequence = peer->in_sequence;
			peer->resend_time = now ? now : 1;
			send_control(peer, TYPE_RESEND);
		}
		return;
	}
	/* (one already had: acknowledged again, and its acknowledgement of ours
	taken if it opens; one far ahead: the client sends it again) */
	if (length <= CE_PACKET_SIZE + 16)
	{
		unsigned char payload[CE_PACKET_SIZE];

		if (ce_open(peer->key, packet + 7, length - 7, payload, sizeof(payload)) >= 0)
			acknowledged(peer, ce_read_u16(packet + 5), now);
	}
	send_control(peer, TYPE_ACK);
}



/* ---------- public code */

void ce_transport_start(ce_send_function send, void *context, ce_notice_function notice)
{
	memset(&transport, 0, sizeof(transport));
	transport.send = send;
	transport.context = context;
	transport.notice = notice;
	transport.random = (unsigned int)time(NULL) ^ ((unsigned int)getpid() << 16) ^ 0x5bd1e995u;
	next_random();
}

static void ce_transport_set_game_locked(const char *name, const char *map, int maximum_players)
{
	snprintf(transport.name, sizeof(transport.name), "%s", name ? name : "");
	snprintf(transport.map, sizeof(transport.map), "%s", map ? map : "");
	transport.maximum_players = maximum_players;
}

static void ce_transport_set_accept_locked(int accept)
{
	transport.accept = accept ? 1 : 0;
}

static int ce_transport_packet_locked(const unsigned char *packet, int length, const void *address, unsigned int now_milliseconds)
{
	const struct sockaddr_in *from = address;
	struct peer *peer;

	if (length >= 3 && packet[0] == 0xfe && packet[1] == 0xfe)
	{
		/* (an unreliable payload that starts FE FE, marked) */
		if (length >= 4 && packet[2] == 0xfe && packet[3] == 0xfe)
		{
			peer = find_peer(from);
			if (peer)
				unreliable_payload(peer, packet + 2, length - 2, now_milliseconds);
			return peer != NULL;
		}
		if (packet[2] == TYPE_CLIENT_CHALLENGE)
		{
			client_challenge(packet, length, from, now_milliseconds);
			return 1;
		}
		peer = find_peer(from);
		if (!peer)
			return packet[2] == TYPE_DATA || packet[2] == TYPE_CLIENT_RESPONSE || packet[2] == TYPE_ACK ||
				packet[2] == TYPE_CLOSED;
		/* (heard from only by a packet that opens with the connection's
		key, or the right answer to our challenge: acknowledgements, resend
		asks and closes are unsealed, and anyone who knows a player's address
		can send them, or junk) */
		switch (packet[2])
		{
		case TYPE_CLIENT_RESPONSE:
			client_response(peer, packet, length, now_milliseconds);
			break;
		case TYPE_DATA:
			if (length >= 7 + 4 && peer->state != PEER_CHALLENGED)
				reliable_data(peer, packet, length, now_milliseconds);
			break;
		case TYPE_ACK:
			if (length >= 5)
				acknowledged(peer, ce_read_u16(packet + 3), now_milliseconds);
			break;
		case TYPE_RESEND:
			/* (the client asks for one of ours again: the one it names,
			at once) */
			if (length >= 5)
				resend(peer, ce_read_u16(packet + 3), now_milliseconds);
			break;
		case TYPE_CLOSED:
			/* (still in the handshake: gone. Connected, a close is unsealed:
			it goes once nothing sealed has followed it for a while) */
			if (peer->state == PEER_CHALLENGED)
				forget(peer);
			else if (!peer->closing)
			{
				peer->closing = 1;
				peer->closing_time = now_milliseconds;
				peer->closing_heard = peer->heard_time;
			}
			break;
		}
		return 1;
	}
	/* (an unreliable payload: the client's updates, keep-alives) */
	peer = find_peer(from);
	if (peer)
	{
		unreliable_payload(peer, packet, length, now_milliseconds);
		return 1;
	}
	return 0;
}

/* how long a connection is kept without a word from it (a packet that
opens with its key): in the game and loading, with its settings
acknowledged, LOADING_IDLE_MILLISECONDS; taken into the game, its settings
not acknowledged, UNACKNOWLEDGED_IDLE_MILLISECONDS; else IDLE_MILLISECONDS */
static unsigned int idle_limit(const struct peer *peer)
{
	if (peer->state == PEER_ACCEPTED && !peer->loaded)
		return peer->settings_acknowledged ? LOADING_IDLE_MILLISECONDS : UNACKNOWLEDGED_IDLE_MILLISECONDS;
	return IDLE_MILLISECONDS;
}

static void ce_transport_update_locked(unsigned int now_milliseconds)
{
	int index, slot;

	for (index = 0; index < CE_MAXIMUM_PEERS; index++)
	{
		struct peer *peer = &transport.peers[index];

		if (peer->state == PEER_FREE)
			continue;
		/* (a close: something sealed since takes it back; nothing, and it
		goes) */
		if (peer->closing && peer->heard_time != peer->closing_heard)
			peer->closing = 0;
		if (peer->closing && now_milliseconds - peer->closing_time >= CLOSE_MILLISECONDS)
		{
			forget(peer);
			continue;
		}
		if (now_milliseconds - peer->heard_time > idle_limit(peer) ||
			(peer->state == PEER_CONNECTED && before_join(peer) &&
			now_milliseconds - peer->connected_time > JOIN_WAIT_MILLISECONDS) ||
			(peer->state == PEER_REFUSED && !peer->held && (all_acknowledged(peer) ||
			now_milliseconds - peer->refused_time > REFUSED_MILLISECONDS)) ||
			(peer->state == PEER_REFUSED && peer->held && now_milliseconds - peer->refused_time > HOLD_UP_MILLISECONDS))
		{
			send_control(peer, TYPE_CLOSED);
			forget(peer);
			continue;
		}
		if (peer->awaiting && now_milliseconds - peer->awaiting_time > AWAITING_MILLISECONDS)
		{
			peer->awaiting = 0;
			refuse(peer, CE_REJECT_UNKNOWN, now_milliseconds);
			say("ce: the game did not answer a join in time: refused%s", "");
		}
		if (peer->state == PEER_ACCEPTED && now_milliseconds - peer->keep_alive_time >= KEEP_ALIVE_MILLISECONDS)
			send_keep_alive(peer, now_milliseconds);
		for (slot = 0; slot < OUTGOING; slot++)
		{
			struct outgoing *outgoing = &peer->outgoing[slot];

			if (outgoing->used && now_milliseconds - outgoing->sent_time >= RESEND_MILLISECONDS)
			{
				outgoing->sent_time = now_milliseconds;
				outgoing->resent = 1;
				send_raw(peer, outgoing->packet, outgoing->length);
			}
		}
	}
}

static void ce_transport_stop_locked(void)
{
	int index;

	for (index = 0; index < CE_MAXIMUM_PEERS; index++)
	{
		if (transport.peers[index].state != PEER_FREE)
		{
			send_control(&transport.peers[index], TYPE_CLOSED);
			forget(&transport.peers[index]);
		}
	}
}

/* ---------- the locked entries */

void ce_transport_set_game(const char *name, const char *map, int maximum_players)
{
	pthread_mutex_lock(&transport_mutex);
	ce_transport_set_game_locked(name, map, maximum_players);
	pthread_mutex_unlock(&transport_mutex);
}

void ce_transport_set_hold_up(int hold_up, const unsigned long *returning_addresses, int count)
{
	int index;

	if (count < 0 || !returning_addresses)
		count = 0;
	if (count > CE_MAXIMUM_PEERS)
		count = CE_MAXIMUM_PEERS;
	pthread_mutex_lock(&transport_mutex);
	transport.hold_up = hold_up ? 1 : 0;
	for (index = 0; index < count; index++)
		transport.returning[index] = (unsigned int)returning_addresses[index];
	transport.returning_count = count;
	pthread_mutex_unlock(&transport_mutex);
}

void ce_transport_set_accept(int accept)
{
	pthread_mutex_lock(&transport_mutex);
	ce_transport_set_accept_locked(accept);
	pthread_mutex_unlock(&transport_mutex);
}

int ce_transport_packet(const unsigned char *packet, int length, const void *address, unsigned int now_milliseconds)
{
	int result;

	pthread_mutex_lock(&transport_mutex);
	result = ce_transport_packet_locked(packet, length, address, now_milliseconds);
	pthread_mutex_unlock(&transport_mutex);
	return result;
}

void ce_transport_update(unsigned int now_milliseconds)
{
	pthread_mutex_lock(&transport_mutex);
	transport.now = now_milliseconds;
	ce_transport_update_locked(now_milliseconds);
	pthread_mutex_unlock(&transport_mutex);
}

void ce_transport_stop(void)
{
	pthread_mutex_lock(&transport_mutex);
	ce_transport_stop_locked();
	pthread_mutex_unlock(&transport_mutex);
}

int ce_transport_next_event(struct ce_event *event)
{
	int found = 0;

	pthread_mutex_lock(&transport_mutex);
	if (transport.event_count)
	{
		*event = transport.events[transport.event_first];
		transport.event_first = (transport.event_first + 1) % CE_EVENTS;
		transport.event_count--;
		found = 1;
	}
	pthread_mutex_unlock(&transport_mutex);
	return found;
}

static struct peer *game_peer(int peer)
{
	if (peer < 0 || peer >= CE_MAXIMUM_PEERS || !transport.peers[peer].game_known)
		return NULL;
	return &transport.peers[peer];
}

int ce_transport_accept(int peer, const unsigned char *payload, int length)
{
	struct peer *accepted;
	int taken = 0;

	pthread_mutex_lock(&transport_mutex);
	accepted = game_peer(peer);
	if (accepted && accepted->awaiting)
	{
		unsigned int sequence = accepted->out_sequence;

		accepted->awaiting = 0;
		accepted->state = PEER_ACCEPTED;
		if (send_payload(accepted, payload, length, transport.now))
		{
			accepted->accept_sequence = sequence;
			accepted->accept_waiting = 1;
		}
		say("ce: a Custom Edition player was taken into the game%s", "");
		taken = 1;
	}
	pthread_mutex_unlock(&transport_mutex);
	return taken;
}

int ce_transport_awaiting(int peer)
{
	struct peer *joining;
	int awaiting;

	pthread_mutex_lock(&transport_mutex);
	joining = game_peer(peer);
	awaiting = joining && joining->awaiting;
	pthread_mutex_unlock(&transport_mutex);
	return awaiting;
}

void ce_transport_refuse(int peer, int reason)
{
	struct peer *refused;

	pthread_mutex_lock(&transport_mutex);
	refused = game_peer(peer);
	if (refused && refused->awaiting)
	{
		refused->awaiting = 0;
		refuse(refused, reason, transport.now);
	}
	pthread_mutex_unlock(&transport_mutex);
}

void ce_transport_hold_up(int peer)
{
	struct peer *held;

	pthread_mutex_lock(&transport_mutex);
	held = game_peer(peer);
	if (held && held->awaiting)
	{
		held->awaiting = 0;
		hold_up(held, transport.now);
	}
	pthread_mutex_unlock(&transport_mutex);
}

int ce_transport_send(int peer, const unsigned char *payload, int length, int reliable)
{
	struct peer *target;
	int sent = 0;

	pthread_mutex_lock(&transport_mutex);
	target = game_peer(peer);
	if (target && target->state == PEER_ACCEPTED && length > 0)
	{
		if (reliable)
			sent = send_payload(target, payload, length, transport.now);
		else
		{
			send_unreliable(target, payload, length);
			sent = 1;
		}
	}
	pthread_mutex_unlock(&transport_mutex);
	return sent;
}

int ce_transport_client_update(int peer, struct ce_client_update *update)
{
	struct peer *source;
	int result = 0;

	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED)
	{
		*update = source->update;
		result = 1 + source->updates;
	}
	pthread_mutex_unlock(&transport_mutex);
	return result;
}

void ce_transport_drop(int peer)
{
	struct peer *dropped;

	pthread_mutex_lock(&transport_mutex);
	dropped = game_peer(peer);
	if (dropped)
	{
		/* (the game asked: no event back) */
		dropped->game_known = 0;
		send_control(dropped, TYPE_CLOSED);
		forget(dropped);
	}
	pthread_mutex_unlock(&transport_mutex);
}

void ce_transport_kick(int peer, int reason)
{
	struct peer *kicked;

	pthread_mutex_lock(&transport_mutex);
	kicked = game_peer(peer);
	if (kicked)
	{
		/* (the game asked: no event back; closed once the reason is taken,
		as a refusal is) */
		kicked->game_known = 0;
		refuse(kicked, reason, transport.now);
	}
	pthread_mutex_unlock(&transport_mutex);
}

int ce_transport_next_update(int peer, struct ce_client_update *update)
{
	struct peer *source;
	int found = 0;

	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED && source->queue_count)
	{
		*update = source->queue[source->queue_first];
		source->queue_first = (source->queue_first + 1) % UPDATE_QUEUE;
		source->queue_count--;
		found = 1;
	}
	pthread_mutex_unlock(&transport_mutex);
	return found;
}

int ce_transport_next_rcon(int peer, char *password, int password_size, char *command, int command_size)
{
	struct peer *source;
	int found = 0;

	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED && source->rcon_count && password_size > 0 && command_size > 0)
	{
		const struct ce_rcon_request *request = &source->rcon[source->rcon_first];

		snprintf(password, (size_t)password_size, "%s", request->password);
		snprintf(command, (size_t)command_size, "%s", request->command);
		source->rcon_first = (source->rcon_first + 1) % RCON_QUEUE;
		source->rcon_count--;
		found = 1;
	}
	pthread_mutex_unlock(&transport_mutex);
	return found;
}

int ce_transport_ping(int peer)
{
	struct peer *source;
	int ping = -1;

	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED)
		ping = source->round_trip;
	pthread_mutex_unlock(&transport_mutex);
	return ping;
}

void ce_transport_set_pings(int peer, const struct ce_ping *pings, int count)
{
	struct peer *source;

	if (count < 0)
		count = 0;
	if (count > CE_PING_ENTRIES)
		count = CE_PING_ENTRIES;
	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED)
	{
		if (count)
			memcpy(source->pings, pings, sizeof(*pings) * (size_t)count);
		source->ping_count = count;
	}
	pthread_mutex_unlock(&transport_mutex);
}

int ce_transport_pending_updates(int peer)
{
	struct peer *source;
	int count = 0;

	pthread_mutex_lock(&transport_mutex);
	source = game_peer(peer);
	if (source && source->state == PEER_ACCEPTED)
		count = source->queue_count;
	pthread_mutex_unlock(&transport_mutex);
	return count;
}
