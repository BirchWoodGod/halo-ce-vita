/*
P2P.C

Internet play: machines that shared an invite reach each other's system
link games as if they were on one LAN, without a server of this project's.

- An invite is a link, halo://join/<host><token>: the hash of the X25519
  public key the hosting machine makes each run (16 bytes of it, which no
  other key can be found to have; the first 6 are the machine's identifier,
  which its XNADDR also carries) and a random 16-byte token. A machine
  makes one when its game starts hosting (the game listens for
  connections), logs it, and puts it on the clipboard when
  network.copy_to_clipboard says so (sdl_platform.c). Only a public game's
  is published (the server browser: p2p_lobby.c; and its Join game button
  on Discord: p2p_discord.c): without an invite there is no way to find or
  join a private game.
- Signalling (p2p_signal.c) goes through public MQTT brokers, on topics
  that are hashes of the token, with messages sealed with a key derived
  from it (p2p_crypto.c). A joiner offers its public key and the addresses
  it can be reached at; the host answers with its own, and makes the
  session once the joiner, answered, proves that it holds its key. The
  secret of their session comes from the two keys (X25519) and a nonce of
  each, and never travels.
- The tunnel is one UDP socket. Each machine learns its public address from
  public STUN servers, and both then send to each other's addresses until
  packets get through (hole punching). There is no relay: two machines whose
  NATs both map every destination to a new port cannot connect, unless a
  router forwards one of them a port. So a host asks its router to forward
  the tunnel's port (UPnP, posix_upnp.c) as soon as it hosts an internet
  game (on 2302 by default: p2p_host_port.h), or a player reaches out with
  its invite, and a joiner asks its own when it has not reached the host in
  a few seconds (network.allow_upnp); the forwarded port is one more
  of the addresses a machine offers (the joiner asks the host again every
  few seconds until they meet, and the host answers with them all). Every
  tunnel packet is sealed with a key of the session's for its direction,
  its header (the sender and the packet's number, the nonce) authenticated
  too, and a packet already received, or from further back than the last
  64, is dropped.
- Each peer gets a virtual address in 100.64.0.0/10, which the game sees
  (XNetXnAddrToInAddr maps the peer's XNADDR to it). The game's datagrams
  to a peer go onto the tunnel from xnet.c at once (p2p_send_datagram);
  otherwise xnet.c rewrites the game's destinations there to local
  stand-ins: a UDP socket here per peer and port forwards datagrams (the
  peer's to the game, and the game's from a socket connected to the
  peer), and a TCP listener per peer and port takes the game's connections,
  carried reliably over the tunnel by KCP (port/third_party/kcp). Traffic
  arriving from a peer leaves these stand-ins, and xnet.c reports it as
  coming from the peer's address. The
  game's broadcasts also go to every peer, so a host's game shows up in its
  joiners' system link lists, and joining works as on a LAN. A peer reaches
  only the game's own ports (xnet.c says which it has), and has a few
  stand-ins and connections at a time.

The work happens on a thread of its own, under p2p_lock (let go of for
whatever may wait: DNS, the desktop's link handlers); the game's threads
only look up and create stand-ins.
*/

#include "platform.h"
#include "posix.h"
#include "port_config.h"
#include "network_gate.h"
#include "p2p_internal.h"
#include "p2p_probe.h"
#include "p2p_host_port.h"
#include "p2p_public_address.h"
#include "delta.h"
#include "log_address.h"
#include "ikcp.h"
#include "thread_stop.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HALO_GAME_BROWSER
#include "browser.h"
#include "social.h"
#endif

enum
{
	/* the tunnel's version 2 (0x68 was the first) */
	TUNNEL_MAGIC = 0x69,
	/* the magic, the sender's identifier, and the packet's number */
	TUNNEL_HEADER_SIZE = 1 + P2P_IDENTIFIER_SIZE + 8,
	/* a tunnel packet's plaintext: a type, and at most the game's largest
	datagram (WSAStartup's iMaxUdpDg) with its ports */
	MAXIMUM_INNER_SIZE = 1400,
	MAXIMUM_PACKET_SIZE = TUNNEL_HEADER_SIZE + MAXIMUM_INNER_SIZE + P2P_TAG_SIZE,
	/* the packets received out of order that are still taken */
	REPLAY_WINDOW = 64,

	/* a host needs a UDP stand-in for two or three ports of every other
	machine, and a stream for each one's connection; one peer can have no
	more than these */
#ifndef P2P_JOINER_ONLY
	MAXIMUM_PROXIES = 512,
	MAXIMUM_PEER_PROXIES = 4,
	MAXIMUM_LISTENERS = 64,
	MAXIMUM_STREAMS = 160,
#else
	/* (a machine that only joins, the original Xbox's: its host's stand-ins
	and streams, a few over; each stream holds STREAM_BUFFER_SIZE) */
	MAXIMUM_PROXIES = 16,
	MAXIMUM_PEER_PROXIES = 4,
	MAXIMUM_LISTENERS = 8,
	MAXIMUM_STREAMS = 8,
#endif
	MAXIMUM_PEER_STREAMS = 4,
	MAXIMUM_PEER_OPENING_STREAMS = 2,
	/* the game's sockets' ports (xnet.c), and the ports it sent peers
	datagrams from */
	MAXIMUM_GAME_PORTS = 64,
	MAXIMUM_SENT_PORTS = 16,
	/* sessions that ended, which do not come back */
	MAXIMUM_RETIRED_SESSIONS = 16,
	/* the players a host is reaching at once (anyone with the invite can
	ask in any number of made-up names: each would have the host send to the
	addresses it gives) */
	MAXIMUM_OPENING_PEERS = 8,
	/* stand-ins closed lately, whose traffic the game may not have read yet
	(p2p_incoming) */
	MAXIMUM_CLOSED_PORTS = 128,
	CLOSED_PORT_TIME = 5000,
	/* a peer's stand-in used this lately is not closed for another: a peer
	sending from ever new ports has a few a second, not one a datagram */
	PROXY_REPLACE_TIME = 1000,
	MAXIMUM_STUN_SERVERS = 4,
	/* the rounds of pings to a peer's addresses before one answers: the
	first PUNCH_FAST_ROUNDS each PUNCH_INTERVAL, then further apart (the
	addresses are anyone's who has the invite to give) */
	PUNCH_FAST_ROUNDS = 10,
	MAXIMUM_PUNCH_ROUNDS = 20,
#ifndef P2P_JOINER_ONLY
	STREAM_BUFFER_SIZE = 16384,
#else
	/* (a message of the stream, 1.2 KB at most, is what it takes in: the
	original Xbox's eight streams hold 64 KB, not 128 KB) */
	STREAM_BUFFER_SIZE = 8192,
#endif
	STREAM_CHUNK_SIZE = 1024,
	/* the most unacknowledged messages a stream sends ahead */
	STREAM_WINDOW = 128,
	KCP_MTU = 1200,

	/* milliseconds */
	LOOP_INTERVAL = 10,
	PUNCH_INTERVAL = 200,
	PING_INTERVAL = 1000,
	ENDPOINT_SWITCH_TIME = 3000,
	PEER_TIMEOUT = 20000,
	PUNCH_TIMEOUT = 30000,
	JOIN_TIMEOUT = 90000,
	STREAM_LINGER_TIME = 10000,
	PROXY_IDLE_TIME = 60000,
	STUN_RETRY_INTERVAL = 500,
	STUN_REFRESH_INTERVAL = 25000,
	STUN_ATTEMPTS = 6,
	/* network.public_address's host is looked up again this often */
	PUBLIC_LOOKUP_INTERVAL = 300000,
	/* a joiner asks its router to forward the tunnel's port when it has not
	reached a peer in this long; a forwarding is renewed this often (its
	lease is an hour), and one refused asked for again this long after */
	UPNP_JOIN_DELAY = 5000,
	UPNP_RENEW_INTERVAL = 30 * 60 * 1000,
	UPNP_RETRY_INTERVAL = 5 * 60 * 1000,
	/* how long the game's exit waits for a request under way */
	UPNP_RELEASE_WAIT = 3000,

	/* where a running copy of the game takes invites from another one
	started to open a link (127.0.0.1), sealed with a key of the user's */
	HANDOFF_PORT = 47315,
	/* the game's ports (network_game_protocol.h): a host's, and the one a
	client's datagrams come from unless another game on the computer holds
	it (network_connection.c) */
	GAME_SERVER_PORT = 0x141E,
	GAME_CLIENT_PORT = 0x141F,
};

enum
{
	_packet_ping = 1,
	_packet_pong,
	_packet_datagram,
	_packet_stream,
	_packet_bye,
};

/* the messages of a stream, inside KCP */
enum
{
	_stream_open = 'O',
	_stream_data = 'D',
	_stream_close = 'C',
};

enum
{
	/* a peer's stream whose open has not arrived */
	_stream_awaiting_open,
	/* connecting to the local game */
	_stream_connecting,
	_stream_open_state,
};

struct peer
{
	int used;
	unsigned char identifier[P2P_IDENTIFIER_SIZE];
	char name[2 * P2P_IDENTIFIER_SIZE + 1];
	/* the session's secret, and the keys from it for each direction */
	unsigned char secret[P2P_SHA256_SIZE];
	unsigned char send_key[P2P_SHA256_SIZE];
	unsigned char receive_key[P2P_SHA256_SIZE];
	/* the last packet number sent; the highest received, and which of the
	REPLAY_WINDOW before it were (bit n: highest - n) */
	unsigned long long send_counter;
	unsigned long long receive_highest;
	unsigned long long receive_window;
	unsigned long virtual_address;
	int is_host;
	int connected;
	struct p2p_candidate candidates[P2P_MAXIMUM_CANDIDATES];
	int candidate_count;
	struct p2p_candidate endpoint;
	/* its UDP stand-ins (indices in p2p.proxies) */
	short proxies[MAXIMUM_PEER_PROXIES];
	int proxy_count;
	unsigned long offered_time;
	unsigned long heard_time;
	unsigned long endpoint_heard_time;
	unsigned long sent_time;
	/* the rounds of pings sent to its addresses (MAXIMUM_PUNCH_ROUNDS) */
	int punch_rounds;
	unsigned long round_trip;
	/* the port the game's client sends this peer's game from when it is not
	GAME_CLIENT_PORT (network byte order; 0: that port): a host of before
	OpenCE's network version 31 answers a client at GAME_CLIENT_PORT
	whatever port it sent from, which datagram_received takes there */
	unsigned short moved_client_port;
};

/* a UDP stand-in for one port of a peer */
struct proxy
{
	int socket;
	int peer;
	unsigned short remote_port;
	unsigned short local_port;
	unsigned long used_time;
	/* the game's socket connected to it, or -1: while there is one, it
	stays */
	int pinned_socket;
};

/* a port of the game's (xnet.c) */
struct game_port
{
	int socket;
	/* 0: none */
	unsigned short port;
	unsigned char stream;
	unsigned char listening;
};

/* a stand-in closed lately (p2p_incoming) */
struct closed_port
{
	unsigned short local_port;
	unsigned short remote_port;
	int stream;
	unsigned long virtual_address;
	unsigned long time;
};

struct retired_session
{
	unsigned char secret[P2P_SHA256_SIZE];
	unsigned long virtual_address;
};

/* a TCP stand-in for one port of a peer: takes the game's connections */
struct listener
{
	int socket;
	int peer;
	unsigned short remote_port;
	unsigned short local_port;
};

/* one of the game's TCP connections, carried over the tunnel */
struct stream
{
	int used;
	int peer;
	IUINT32 conversation;
	ikcpcb *kcp;
	int state;
	/* the local end: the game's connection to a listener, or a connection
	to the game made for a peer's (whose port stands for the peer's) */
	int socket;
	unsigned short local_port;
	unsigned short remote_port;
	int local_closed;
	int remote_closed;
	unsigned long created_time;
	unsigned long closed_time;
	/* (KCP has messages from this pass that its tick has not sent yet) */
	int written;
	unsigned char pending[STREAM_BUFFER_SIZE];
	int pending_size;
};

struct stun_server
{
	char host[128];
	unsigned short port;
	unsigned long address;
	unsigned char transaction[12];
	int attempts;
	unsigned long sent_time;
	int has_mapped;
	struct p2p_candidate mapped;
};

pthread_mutex_t p2p_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	int running;
	unsigned long local_address;
	int tunnel_socket;
	unsigned short tunnel_port;
	int handoff_socket;

	struct peer peers[P2P_MAXIMUM_PEERS];
	struct retired_session retired[MAXIMUM_RETIRED_SESSIONS];
	int retired_next;
	struct proxy proxies[MAXIMUM_PROXIES];
	struct listener listeners[MAXIMUM_LISTENERS];
	struct stream streams[MAXIMUM_STREAMS];
	/* recently finished streams, whose late packets are ignored */
	IUINT32 finished[16];
	int finished_next;
	struct closed_port closed[MAXIMUM_CLOSED_PORTS];
	int closed_next;
	/* what peers may reach */
	struct game_port game_ports[MAXIMUM_GAME_PORTS];
	unsigned short sent_ports[MAXIMUM_SENT_PORTS];
	int sent_port_next;
	/* the key of invites handed over (handoff_readable) */
	int has_handoff_key;
	unsigned char handoff_key[P2P_SHA256_SIZE];

	struct stun_server stun[MAXIMUM_STUN_SERVERS];
	int stun_count;
	/* from the first time a game is hosted or joined */
	int stun_started;
	int reported_symmetric;
	/* network.public_address (p2p_public_address.h), a host setting: while
	hosting, the address advertised in place of the STUN servers', and UPnP
	is not asked; looked up on the p2p thread while hosting, and again now
	and then (a dynamic DNS name). A host with one only answers the players
	who reach it there: it sends nothing to their addresses first (a relay
	passes on only what comes in through it). Joining another's game, it
	changes nothing: STUN, UPnP and hole punching as usual (public_active) */
	int public_set;
	int public_looked_up;
	int public_logged;
	char public_host[128];
	unsigned short public_port;
	unsigned long public_address;
	unsigned long public_time;

	/* hosting: while the game listens on hosting_socket, and its game may be
	joined from the internet (p2p_set_hosting_allowed) */
	int hosting_socket;
	int hosting;
	int hosting_lan_only;
	int has_token;
	unsigned char token[P2P_TOKEN_SIZE];
	/* whether the server browser's exit hook is set (lobby_quit) */
	int lobby_quit_registered;
	/* whether the server browser listed this token (p2p_lobby.c), or the
	game list (browser.c): going private or a password makes a new one */
	int token_listed;
	int token_announced;
	/* a game with a password: its invite key (p2p_join_password_key), and
	its invite's door, from which the token comes (p2p_locked_invite_token):
	its invite link is a locked one, and the token is never shown */
	int has_join_key;
	unsigned char join_key[P2P_PASSWORD_KEY_SIZE];
	unsigned char door[P2P_TOKEN_SIZE];
	char invite[P2P_LOCKED_LINK_SIZE];
	int invite_copied;
	/* the game's players and its most (p2p_set_game_player_counts; 0: not
	said, and the machines the tunnel reaches are shown) */
	int game_player_count;
	int game_player_maximum;

	/* joining: until the host is reached, or JOIN_TIMEOUT */
	int join_requested;
	int joining;
	unsigned char join_host[P2P_IDENTIFIER_SIZE];
	unsigned char join_host_hash[P2P_KEY_HASH_SIZE];
	unsigned char join_token[P2P_TOKEN_SIZE];
	unsigned long join_time;
	/* how the join went (p2p_join_failure): the host answered it (its
	addresses came), and the tunnel then could not reach it */
	int join_host_answered;
	int join_punch_failed;
	/* hosting: players whose join this host answered, and whose tunnel
	never got through (p2p_take_failed_joins) */
	int failed_joins;
	/* the invite joined is a public game's, without a password: a listing's
	(the game list's, the server browser's open one) or Discord's Join. A
	player in the game shares it on Discord too: the host makes a new one
	when its game goes private or takes a password, so it never opens one
	that is not public */
	int join_public;
	/* a locked invite (a game with a password) waiting for its password
	(p2p_locked_invite_unlock): its host's key hash, door and check */
	int locked_waiting;
	unsigned char locked_hash[P2P_KEY_HASH_SIZE];
	unsigned char locked_door[P2P_TOKEN_SIZE];
	unsigned char locked_check[P2P_INVITE_CHECK_SIZE];

	char clipboard[P2P_LOCKED_LINK_SIZE];
	int has_clipboard;

	/* UPnP (posix_upnp.c): a thread asking the router; the port it forwards
	here, and when it was last asked */
	int upnp_working;
	/* what the router said last (p2p_hosting_status): _upnp_* */
	int upnp_status;
	int upnp_asked;
	int upnp_forwarded;
	int upnp_release_registered;
	int upnp_released;
	struct p2p_candidate upnp_candidate;
	unsigned long upnp_time;

	/* the tunnel's port for hosting (p2p_host_port.h): wanted from Server
	Setup or the first hosted game, until it is tried (update_host_port);
	whether the port stays from run to run (a chosen one, or the default),
	which the host's status needs to say "forward it" */
	int host_port_wanted;
	int port_fixed;
/* (all zero, so that it is in .bss and not written into an executable:
112 KB on the console. Its sockets are none, -1, from p2p_initialize on;
nothing reads them before, as nothing runs until then) */
} p2p;

/* network.public_address applies: set, and hosting */
static int public_active(void)
{
	return p2p.public_set && p2p.hosting;
}

/* the router's answer to UPnP, as the host's status says it */
enum
{
	_upnp_not_asked = 0,
	_upnp_forwarded,
	_upnp_no_router,
	_upnp_refused,
};

/* the proxy (its index + 1) with each local port (all of theirs are on
p2p.local_address) */
#ifndef P2P_JOINER_ONLY
static unsigned short proxy_by_port[65536];
#define PROXY_BY_PORT(port) proxy_by_port[port]
#define PROXY_BY_PORT_SET(port, value) (proxy_by_port[port] = (unsigned short)(value))
#else
/* (the stand-in of a port, 1 more than its index, or 0: a machine that only
joins has a few stand-ins, which a search finds, not a 128 KB table) */
static unsigned short proxy_by_port_search(unsigned short port);
#define PROXY_BY_PORT(port) proxy_by_port_search(port)
#define PROXY_BY_PORT_SET(port, value) ((void)(port), (void)(value))

static unsigned short proxy_by_port_search(unsigned short port)
{
	int index;

	for (index = 0; index < MAXIMUM_PROXIES; index++)
	{
		if (p2p.proxies[index].socket >= 0 && p2p.proxies[index].local_port == port)
			return (unsigned short)(index + 1);
	}
	return 0;
}
#endif

static unsigned char identifier[P2P_IDENTIFIER_SIZE];
/* this run's X25519 keys, which the identifier comes from: from an Ed25519
seed, whose key signs the listing of a public game (p2p_lobby.c), so that a
listing's key is also the invite's */
static unsigned char seed[P2P_SEED_SIZE];
static unsigned char signing_key[P2P_KEY_SIZE];
static unsigned char secret_key[P2P_KEY_SIZE];
static unsigned char public_key[P2P_KEY_SIZE];
static int has_identifier;

/* ---------- helpers */

unsigned long p2p_now(void)
{
	return GetTickCount();
}

/* whether time milliseconds have passed since since; 0 is "never", which
is long ago (a machine up more than 24.8 days has a clock past 2^31
milliseconds, where the signed difference from 0 is negative and nothing
that starts from 0 would ever happen) */
static int elapsed(unsigned long since, unsigned long time)
{
	/* (unsigned, as the clock wraps: a signed difference is negative for
	half of it, which had nothing lapse from a time of 0 from 24.8 days of
	uptime on); 0 is "never", which is long ago */
	return !since || (unsigned int)(p2p_now() - since) >= (unsigned int)time;
}

unsigned long p2p_resolve(const char *host)
{
	unsigned long address;

	/* DNS can take seconds, which the game's threads must not wait for */
	pthread_mutex_unlock(&p2p_lock);
	address = posix_resolve_ipv4(host);
	pthread_mutex_lock(&p2p_lock);
	return address;
}

void p2p_register_url_scheme(const char *scheme, const char *description)
{
#ifdef HALO_SERVER
	/* (the dedicated server opens no links: the game on the same machine
	stays their program) */
	(void)scheme;
	(void)description;
#else
	int result;

	if (config_real("debug.exit_after") > 0.0 || config_boolean("debug.hidden_window") ||
		config_boolean("debug.null_renderer"))
		return;
	/* it may run a program and wait for it */
	pthread_mutex_unlock(&p2p_lock);
	result = posix_register_url_scheme(scheme, description);
	pthread_mutex_lock(&p2p_lock);
	if (result < 0)
	{
		platform_log("Internet play: another program opens %s:// links; it is left as it is (party and game "
			"links open that program)", scheme);
	}
#endif
}

void p2p_hex(const unsigned char *bytes, int size, char *text)
{
	static const char digits[] = "0123456789abcdef";
	int index;

	for (index = 0; index < size; index++)
	{
		text[index * 2] = digits[bytes[index] >> 4];
		text[index * 2 + 1] = digits[bytes[index] & 15];
	}
	text[size * 2] = 0;
}

/* (host and network byte order: the same on a big-endian machine) */
static unsigned long network_long(unsigned long value)
{
#ifdef HALO_BIG_ENDIAN
	return value;
#else
	return __builtin_bswap32(value);
#endif
}

static unsigned short network_short(unsigned short value)
{
#ifdef HALO_BIG_ENDIAN
	return value;
#else
	return (unsigned short)(value << 8 | value >> 8);
#endif
}

static void put_short(unsigned char *bytes, unsigned short value)
{
	/* value is in network byte order already */
	memcpy(bytes, &value, 2);
}

static unsigned short get_short(const unsigned char *bytes)
{
	unsigned short value;

	memcpy(&value, bytes, 2);
	return value;
}

static void make_address(struct sockaddr_in *address, unsigned long ip, unsigned short port)
{
	memset(address, 0, sizeof(*address));
	address->sin_family = AF_INET;
	address->sin_port = port;
	address->sin_addr.s_addr = ip;
}

/* (open_socket's last failure, as posix_socket_last_error had it before the
socket was closed: why a port could not be had, for the log) */
static int open_socket_error;

/* a UDP or TCP socket bound to ip:port (0 for any), not blocking; its port
through bound_port; -1 on failure (why: open_socket_error) */
static int open_socket(int type, unsigned long ip, unsigned short port, unsigned short *bound_port)
{
	struct sockaddr_in address;
	int length = sizeof(address);
	int result = posix_socket(AF_INET, type, 0);

	if (result < 0)
	{
		open_socket_error = posix_socket_last_error();
		return -1;
	}
	make_address(&address, ip, port);
	if (posix_socket_bind(result, &address, sizeof(address)) < 0 ||
		posix_socket_getsockname(result, &address, &length) < 0 ||
		posix_socket_set_nonblocking(result, 1) < 0)
	{
		open_socket_error = posix_socket_last_error();
		posix_socket_close(result);
		return -1;
	}
	/* (the game's connections, carried over the tunnel: nothing held back) */
	if (type == SOCK_STREAM)
		posix_socket_set_nodelay(result);
	if (bound_port)
		*bound_port = address.sin_port;
	return result;
}

/* why a chosen port could not be opened (open_socket_error), for the log */
static const char *port_refused_reason(int error)
{
	if (error == WSAEACCES)
		return "the system doesn't allow it; Linux keeps ports under 1024 for administrators";
	if (error == WSAEADDRINUSE)
		return "another program, or another copy of the game, uses it";
	return "the system refused it";
}

static int would_block(void)
{
	int error = posix_socket_last_error();

	return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
}

const unsigned char *p2p_identifier(void)
{
	/* its own lock: the p2p thread asks while holding p2p_lock */
	static pthread_mutex_t identifier_lock = PTHREAD_MUTEX_INITIALIZER;

	pthread_mutex_lock(&identifier_lock);
	if (!has_identifier)
	{
		posix_random_bytes(seed, sizeof(seed));
		p2p_ed25519_public(seed, signing_key, secret_key);
		p2p_x25519(public_key, secret_key, NULL);
		p2p_identifier_for(public_key, identifier);
		has_identifier = 1;
	}
	pthread_mutex_unlock(&identifier_lock);
	return identifier;
}

void p2p_key_hash(const unsigned char *key, unsigned char *hash)
{
	unsigned char digest[P2P_SHA256_SIZE];

	p2p_sha256(key, P2P_KEY_SIZE, digest);
	memcpy(hash, digest, P2P_KEY_HASH_SIZE);
}

void p2p_identifier_from_hash(const unsigned char *hash, unsigned char *result)
{
	memcpy(result, hash, P2P_IDENTIFIER_SIZE);
	/* like a locally administered unicast MAC address, as XNADDR's abEnet
	holds one */
	result[0] = (unsigned char)((result[0] & 0xFC) | 0x02);
}

void p2p_identifier_for(const unsigned char *key, unsigned char *result)
{
	unsigned char hash[P2P_KEY_HASH_SIZE];

	p2p_key_hash(key, hash);
	p2p_identifier_from_hash(hash, result);
}

const unsigned char *p2p_public_key(void)
{
	p2p_identifier();
	return public_key;
}

const unsigned char *p2p_signing_key(void)
{
	p2p_identifier();
	return signing_key;
}

void p2p_sign(const void *message, int size, unsigned char *signature)
{
	p2p_identifier();
	p2p_ed25519_sign(seed, signing_key, message, size, signature);
}

int p2p_shared_secret(const unsigned char *key, unsigned char *shared)
{
	static const unsigned char zero[P2P_KEY_SIZE];

	p2p_identifier();
	/* (milliseconds of arithmetic, which the game's threads need not wait
	for: nothing here changes meanwhile) */
	pthread_mutex_unlock(&p2p_lock);
	p2p_x25519(shared, secret_key, key);
	pthread_mutex_lock(&p2p_lock);
	/* a key of small order gives a secret anyone knows */
	return !p2p_equal(shared, zero, P2P_KEY_SIZE);
}

/* ---------- peers */

static struct peer *find_peer(const unsigned char *peer_identifier)
{
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		if (p2p.peers[index].used && !memcmp(p2p.peers[index].identifier, peer_identifier, P2P_IDENTIFIER_SIZE))
			return &p2p.peers[index];
	}
	return NULL;
}

static struct peer *find_peer_by_address(unsigned long address)
{
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		if (p2p.peers[index].used && p2p.peers[index].virtual_address == address)
			return &p2p.peers[index];
	}
	return NULL;
}

/* ---------- this machine's hardware id */

#if defined(_WIN32) || (defined(__APPLE__) && !defined(HALO_IOS))
/* win32_p2p.c's: the SMBIOS system UUID, else the registry's MachineGuid;
posix_net.c's on macOS: the hardware UUID */
int posix_hardware_id_source(char *text, int size);
#endif

/* what this machine is known by, as text (none: 0): Windows' SMBIOS UUID or
MachineGuid (win32_p2p.c); the Mac's hardware UUID (posix_net.c); Linux's
/etc/machine-id; Android's ANDROID_ID, which only the app's Java can read
and puts in hardware_id.txt (LauncherActivity.java), and iOS's vendor
identifier, which the iOS port's entry point puts there */
static int hardware_id_source(char *text, int size)
{
#if defined(_WIN32) || (defined(__APPLE__) && !defined(HALO_IOS))
	return posix_hardware_id_source(text, size);
#else
	static const char *const linux_paths[] = { "/etc/machine-id", "/var/lib/dbus/machine-id" };
	char android_path[1024];
	const char *paths[2];
	int path_count = 0;
	int index;

#ifdef HALO_ANDROID
	snprintf(android_path, sizeof(android_path), "%s/hardware_id.txt", platform_data_root());
	paths[path_count++] = android_path;
#else
	(void)android_path;
	paths[path_count++] = linux_paths[0];
	paths[path_count++] = linux_paths[1];
#endif
	for (index = 0; index < path_count; index++)
	{
		FILE *file = fopen(paths[index], "rb");
		size_t length;

		if (!file)
			continue;
		length = fread(text, 1, (size_t)size - 1, file);
		fclose(file);
		text[length] = 0;
		/* (the line, without its end) */
		text[strcspn(text, "\r\n")] = 0;
		if (text[0])
			return 1;
	}
	return 0;
#endif
}

/* this machine's hardware id, as hex (empty if it has none to tell): a hash
of what it is known by (hardware_id_source) keyed for this game, so that
what is told is no raw serial and is this game's alone; a host it joins
logs it, and refuses one it banned. Anyone with administrator or root can
change what it is known by: a stable id, not a proof */
void p2p_hardware_id(char *hex, int size)
{
	static const char key[] = "halo-ce-universal hardware id v1";
	static char cached[2 * P2P_HARDWARE_ID_BYTES + 1];
	static int computed;

	if (!computed)
	{
		char source[256];
		unsigned char digest[P2P_SHA256_SIZE];

		computed = 1;
		cached[0] = 0;
		if (hardware_id_source(source, sizeof(source)))
		{
			p2p_hmac_sha256((const unsigned char *)key, (int)sizeof(key) - 1, source, (int)strlen(source), digest);
			p2p_hex(digest, P2P_HARDWARE_ID_BYTES, cached);
		}
	}
	snprintf(hex, (size_t)size, "%s", cached);
}

void p2p_hardware_id_sanitize(char *destination, int size, const char *source)
{
	int length = 0;

	for (; source && *source && length < size - 1 && length < 2 * P2P_HARDWARE_ID_BYTES; source++)
	{
		char character = *source >= 'A' && *source <= 'F' ? *source - 'A' + 'a' : *source;

		if ((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f'))
			destination[length++] = character;
	}
	if (size > 0)
		destination[length] = 0;
}

void p2p_discord_identity(char *id, int id_size, char *name, int name_size)
{
	if (id_size > 0)
		id[0] = 0;
	if (name_size > 0)
		name[0] = 0;
	if (!p2p.running || id_size <= 0 || name_size <= 0)
		return;
	pthread_mutex_lock(&p2p_lock);
	p2p_discord_user(id, id_size, name, name_size);
	pthread_mutex_unlock(&p2p_lock);
}

unsigned long p2p_peer_endpoint_address(unsigned long virtual_address)
{
	struct peer *peer;
	unsigned long address = 0;

	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	peer = find_peer_by_address(virtual_address);
	if (peer)
		address = peer->endpoint.address ? peer->endpoint.address :
			(peer->candidate_count > 0 ? peer->candidates[0].address : 0);
	pthread_mutex_unlock(&p2p_lock);
	return address;
}

static int is_virtual_address(unsigned long address)
{
	/* 100.64.0.0/10 */
	return (network_long(address) & 0xFFC00000) == 0x64400000;
}

/* an address in 100.64.0.0/10 from the identifier, not one another peer has */
static unsigned long virtual_address_for(const unsigned char *peer_identifier)
{
	unsigned char digest[P2P_SHA256_SIZE];
	unsigned long value;

	p2p_sha256(peer_identifier, P2P_IDENTIFIER_SIZE, digest);
	value = (unsigned long)digest[0] << 16 | (unsigned long)digest[1] << 8 | digest[2];
	for (;;)
	{
		unsigned long address = 0x64400000 | (value & 0x3FFFFF);

		/* no .0 or .255, which look like network and broadcast addresses */
		if ((address & 255) != 0 && (address & 255) != 255 && !find_peer_by_address(network_long(address)))
			return network_long(address);
		value++;
	}
}

/* a tunnel packet's number, from its header */
static unsigned long long packet_counter(const unsigned char *packet)
{
	unsigned long long counter = 0;
	int index;

	for (index = 7; index >= 0; index--)
		counter = counter << 8 | packet[1 + P2P_IDENTIFIER_SIZE + index];
	return counter;
}

/* its nonce: its number (each direction has a key of its own) */
static void packet_nonce(const unsigned char *packet, unsigned char *nonce)
{
	memset(nonce, 0, P2P_NONCE_SIZE - 8);
	memcpy(nonce + P2P_NONCE_SIZE - 8, packet + 1 + P2P_IDENTIFIER_SIZE, 8);
}

static void peer_send_to(struct peer *peer, const struct p2p_candidate *to, const unsigned char *inner, int size)
{
	unsigned char packet[MAXIMUM_PACKET_SIZE];
	unsigned char nonce[P2P_NONCE_SIZE];
	struct sockaddr_in address;
	unsigned long long counter;
	int sealed;
	int index;

	if (p2p.tunnel_socket < 0 || size > MAXIMUM_INNER_SIZE)
		return;
	/* the header, authenticated with the rest */
	counter = ++peer->send_counter;
	packet[0] = TUNNEL_MAGIC;
	memcpy(packet + 1, identifier, P2P_IDENTIFIER_SIZE);
	for (index = 0; index < 8; index++)
		packet[1 + P2P_IDENTIFIER_SIZE + index] = (unsigned char)(counter >> (index * 8));
	packet_nonce(packet, nonce);
	sealed = p2p_aead_seal(peer->send_key, nonce, packet, TUNNEL_HEADER_SIZE, inner, size,
		packet + TUNNEL_HEADER_SIZE);
	make_address(&address, to->address, to->port);
	posix_socket_sendto(p2p.tunnel_socket, packet, TUNNEL_HEADER_SIZE + sealed, 0, &address, sizeof(address));
}

/* to a peer the tunnel has reached; dropped otherwise */
static void peer_send(struct peer *peer, const unsigned char *inner, int size)
{
	if (!peer->connected)
		return;
	peer_send_to(peer, &peer->endpoint, inner, size);
	peer->sent_time = p2p_now();
}

static void peer_ping(struct peer *peer, const struct p2p_candidate *to)
{
	unsigned char inner[5];
	unsigned int now = (unsigned int)p2p_now();

	inner[0] = _packet_ping;
	memcpy(inner + 1, &now, 4);
	peer_send_to(peer, to, inner, sizeof(inner));
}

static void stream_free(struct stream *stream);
static void proxy_close(struct proxy *proxy);
static void listener_close(struct listener *listener);

/* everything carrying traffic for the peer (of this index) */
static void release_peer_links(int peer_index, int streams_only)
{
	struct peer *peer = &p2p.peers[peer_index];
	int index;

	for (index = 0; index < MAXIMUM_STREAMS; index++)
	{
		if (p2p.streams[index].used && p2p.streams[index].peer == peer_index)
			stream_free(&p2p.streams[index]);
	}
	if (streams_only)
		return;
	while (peer->proxy_count > 0)
		proxy_close(&p2p.proxies[peer->proxies[peer->proxy_count - 1]]);
	for (index = 0; index < MAXIMUM_LISTENERS; index++)
	{
		if (p2p.listeners[index].socket >= 0 && p2p.listeners[index].peer == peer_index)
			listener_close(&p2p.listeners[index]);
	}
}

static int session_retired(const unsigned char *secret)
{
	int index;

	for (index = 0; index < MAXIMUM_RETIRED_SESSIONS; index++)
	{
		if (!memcmp(p2p.retired[index].secret, secret, P2P_SHA256_SIZE))
			return 1;
	}
	return 0;
}

/* whether address was a peer's, recently */
static int address_retired(unsigned long address)
{
	int index;

	for (index = 0; index < MAXIMUM_RETIRED_SESSIONS; index++)
	{
		if (p2p.retired[index].virtual_address == address)
			return 1;
	}
	return 0;
}

static void drop_peer(struct peer *peer, const char *reason)
{
	struct retired_session *retired = &p2p.retired[p2p.retired_next++ % MAXIMUM_RETIRED_SESSIONS];
	int ask_again = p2p.joining && peer->is_host && !memcmp(peer->identifier, p2p.join_host, P2P_IDENTIFIER_SIZE);

	/* (the host of the join answered, but no packet got through) */
	if (peer->is_host && !peer->connected && !memcmp(peer->identifier, p2p.join_host, P2P_IDENTIFIER_SIZE))
		p2p.join_punch_failed = 1;

	platform_log("Internet play: %s %s: %s", peer->is_host ? "host" : "player", peer->name, reason);
	if (peer->connected)
	{
		unsigned char bye = _packet_bye;

		peer_send(peer, &bye, 1);
	}
	release_peer_links((int)(peer - p2p.peers), 0);
	/* a session that ended does not come back: its packets would pass
	again */
	memcpy(retired->secret, peer->secret, P2P_SHA256_SIZE);
	retired->virtual_address = peer->virtual_address;
	memset(peer, 0, sizeof(*peer));
	/* still joining: a new request, with a nonce of its own (the host
	makes no second session from one request, which anyone who saw it could
	send again) */
	if (ask_again)
		p2p_signal_join(p2p.join_host_hash, p2p.join_token);
}

/* whether an offered address could be a machine's: not 0.0.0.0/8,
multicast, reserved or broadcast (224.0.0.0 up), nor port 0. Loopback and
LAN addresses stay: two copies on one machine or network use them */
static int candidate_usable(const struct p2p_candidate *candidate)
{
	unsigned long first = network_long(candidate->address) >> 24;

	return first != 0 && first < 224 && candidate->port != 0;
}

/* whether an address is one inside a network, not on the internet:
loopback, private (RFC 1918), shared (RFC 6598) or link-local */
static int address_inside(unsigned long address)
{
	unsigned long host = network_long(address);

	return (host >> 24) == 127 || (host >> 24) == 10 || (host >> 20) == 0xAC1 || (host >> 16) == 0xC0A8 ||
		(host >> 22) == (0x64400000UL >> 22) || (host >> 16) == 0xA9FE;
}

static int own_public_address(unsigned long address);
static int public_address_known(void);

/* whether a peer that gave these addresses (and those it gave before) is
behind this machine's public address, or knows no public address of its
own (it gave none outside a network, as p2p_local_candidates does then),
or no public address is known here: then the addresses inside its network
are worth reaching */
static int peer_on_this_network(const struct peer *peer, const struct p2p_candidate *candidates, int count)
{
	int outside = 0;
	int index;

	if (!public_address_known())
		return 1;
	for (index = 0; index < count; index++)
		outside |= candidate_usable(&candidates[index]) && !address_inside(candidates[index].address);
	for (index = 0; index < peer->candidate_count; index++)
		outside |= !address_inside(peer->candidates[index].address);
	if (!outside)
		return 1;
	for (index = 0; index < count; index++)
	{
		if (own_public_address(candidates[index].address))
			return 1;
	}
	for (index = 0; index < peer->candidate_count; index++)
	{
		if (own_public_address(peer->candidates[index].address))
			return 1;
	}
	return 0;
}

static void add_candidates(struct peer *peer, const struct p2p_candidate *candidates, int count)
{
	int same_network = peer_on_this_network(peer, candidates, count);
	int index;

	for (index = 0; index < count; index++)
	{
		int known;

		if (!candidate_usable(&candidates[index]))
			continue;
		/* (an address inside a network is another network's to anyone
		else: it is not reached) */
		if (!same_network && address_inside(candidates[index].address))
			continue;
		for (known = 0; known < peer->candidate_count; known++)
		{
			if (peer->candidates[known].address == candidates[index].address &&
				peer->candidates[known].port == candidates[index].port)
				break;
		}
		if (known < peer->candidate_count)
			continue;
		if (peer->candidate_count < P2P_MAXIMUM_CANDIDATES)
			peer->candidates[peer->candidate_count++] = candidates[index];
		else
			peer->candidates[P2P_MAXIMUM_CANDIDATES - 1] = candidates[index];
		/* (a new address, a late UPnP one say, gets the fast rounds too) */
		peer->punch_rounds = 0;
		peer->sent_time = 0;
	}
}

/* a free peer, or NULL */
static struct peer *free_peer(void)
{
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		if (!p2p.peers[index].used)
			return &p2p.peers[index];
	}
	return NULL;
}

/* the players this host is reaching and has not reached yet */
static int opening_peer_count(void)
{
	int count = 0;
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
		count += p2p.peers[index].used && !p2p.peers[index].connected && !p2p.peers[index].is_host;
	return count;
}

int p2p_peer_turned_away(const unsigned char *peer_identifier, int is_host)
{
	static unsigned long logged_time;
	const char *reason = NULL;

	/* (another session with the machine waits until the one that lives
	lapses: anyone with the invite can ask in its name) */
	if (!memcmp(peer_identifier, identifier, P2P_IDENTIFIER_SIZE) || find_peer(peer_identifier))
		return 1;
	if (!free_peer())
		reason = "too many players";
	else if (!is_host && opening_peer_count() >= MAXIMUM_OPENING_PEERS)
		reason = "too many players connecting at once";
	if (!reason)
		return 0;
	/* (anyone with the invite can ask as often as they like) */
	if (!logged_time || elapsed(logged_time, 10000))
	{
		platform_log("Internet play: %s; one more was turned away (it asks again)", reason);
		logged_time = p2p_now() | 1;
	}
	return 1;
}

int p2p_peer_offered(const unsigned char *peer_identifier, const unsigned char *secret,
	const struct p2p_candidate *candidates, int count, int is_host)
{
	struct peer *peer = find_peer(peer_identifier);

	if (!memcmp(peer_identifier, identifier, P2P_IDENTIFIER_SIZE))
		return 0;
	if (peer)
	{
		/* another session with the machine waits until this one lapses:
		anyone with the invite can ask in its name */
		if (memcmp(peer->secret, secret, P2P_SHA256_SIZE))
			return 0;
	}
	else
	{
		unsigned char joiner_key[P2P_SHA256_SIZE], host_key[P2P_SHA256_SIZE];

		if (session_retired(secret) || p2p_peer_turned_away(peer_identifier, is_host))
			return 0;
		peer = free_peer();
		memset(peer, 0, sizeof(*peer));
		peer->used = 1;
		memcpy(peer->identifier, peer_identifier, P2P_IDENTIFIER_SIZE);
		p2p_hex(peer_identifier, P2P_IDENTIFIER_SIZE, peer->name);
		/* a key for each direction, so that nothing sent one way passes the
		other */
		memcpy(peer->secret, secret, P2P_SHA256_SIZE);
		p2p_hmac_sha256(secret, P2P_SHA256_SIZE, "joiner", 6, joiner_key);
		p2p_hmac_sha256(secret, P2P_SHA256_SIZE, "host", 4, host_key);
		memcpy(peer->send_key, is_host ? joiner_key : host_key, P2P_SHA256_SIZE);
		memcpy(peer->receive_key, is_host ? host_key : joiner_key, P2P_SHA256_SIZE);
		/* (packets are numbered from 1) */
		peer->receive_window = 1;
		peer->virtual_address = virtual_address_for(peer_identifier);
		peer->is_host = is_host;
		peer->offered_time = p2p_now();
		if (is_host && !memcmp(peer_identifier, p2p.join_host, P2P_IDENTIFIER_SIZE))
			p2p.join_host_answered = 1;
		platform_log("Internet play: reaching %s %s", is_host ? "host" : "player", peer->name);
	}
	add_candidates(peer, candidates, count);
	return 1;
}

int p2p_peer_reoffered(const unsigned char *peer_identifier, const unsigned char *secret,
	const struct p2p_candidate *candidates, int count)
{
	struct peer *peer = find_peer(peer_identifier);

	if (!peer || memcmp(peer->secret, secret, P2P_SHA256_SIZE))
		return 0;
	add_candidates(peer, candidates, count);
	return 1;
}

/* whether a packet of this number from the peer is new: not received yet,
nor from before the window */
static int packet_fresh(const struct peer *peer, unsigned long long counter)
{
	unsigned long long behind;

	if (counter > peer->receive_highest)
		return 1;
	behind = peer->receive_highest - counter;
	return behind < REPLAY_WINDOW && !((peer->receive_window >> behind) & 1);
}

static void packet_received(struct peer *peer, unsigned long long counter)
{
	if (counter > peer->receive_highest)
	{
		unsigned long long ahead = counter - peer->receive_highest;

		peer->receive_window = ahead >= REPLAY_WINDOW ? 0 : peer->receive_window << ahead;
		peer->receive_highest = counter;
	}
	peer->receive_window |= 1ULL << (peer->receive_highest - counter);
}

/* how long after the last round of pings to a peer's addresses the next
goes: PUNCH_INTERVAL for the first rounds, while the other side starts
its own (each side's pings open its router to the other's), then a
second, two and four */
static unsigned long punch_interval(const struct peer *peer)
{
	int slower = peer->punch_rounds - PUNCH_FAST_ROUNDS;

	if (slower < 0)
		return PUNCH_INTERVAL;
	return 1000UL << (slower < 2 ? slower : 2);
}

/* newest: the packet is the highest numbered yet (a replayed or delayed one
does not move the peer's endpoint) */
static void peer_heard(struct peer *peer, unsigned long address, unsigned short port, int newest)
{
	unsigned long now = p2p_now();
	int same = peer->endpoint.address == address && peer->endpoint.port == port;

	peer->heard_time = now;
	if (!peer->connected)
	{
		char text[LOG_ADDRESS_SIZE];

		peer->connected = 1;
		peer->endpoint.address = address;
		peer->endpoint.port = port;
		peer->endpoint_heard_time = now;
		platform_log("Internet play: connected to %s %s at %s", peer->is_host ? "host" : "player", peer->name,
			log_address_ipv4_peer(address, port, text, sizeof(text)));
		if (peer->is_host)
		{
			if (p2p.joining && !memcmp(p2p.join_host, peer->identifier, P2P_IDENTIFIER_SIZE))
			{
				p2p.joining = 0;
				p2p_signal_stop_joining();
			}
			platform_log("Internet play: the host's game is listed under Multiplayer, System Link");
		}
	}
	else if (same)
	{
		peer->endpoint_heard_time = now;
	}
	else if (newest && elapsed(peer->endpoint_heard_time, ENDPOINT_SWITCH_TIME))
	{
		/* its address changed (a NAT's mapping, or a better path) */
		peer->endpoint.address = address;
		peer->endpoint.port = port;
		peer->endpoint_heard_time = now;
	}
}

static void update_peers(void)
{
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		struct peer *peer = &p2p.peers[index];

		if (!peer->used)
			continue;
		if (peer->connected)
		{
			if (elapsed(peer->heard_time, PEER_TIMEOUT))
				drop_peer(peer, "lost the connection");
			else if (elapsed(peer->sent_time, PING_INTERVAL))
			{
				peer_ping(peer, &peer->endpoint);
				peer->sent_time = p2p_now();
			}
		}
		else if (elapsed(peer->offered_time, PUNCH_TIMEOUT))
		{
			/* (a player's: a join this host answered) */
			if (!peer->is_host && p2p.hosting)
				p2p.failed_joins++;
			drop_peer(peer, "could not connect (a strict NAT on this side, the other or both; "
				"network.allow_upnp, or network.tunnel_port forwarded on either router, can help)");
		}
		else if (public_active() && !peer->is_host)
		{
			/* (a player reaches this host at its public address; it is
			answered where it is heard from) */
		}
		else if (peer->punch_rounds < MAXIMUM_PUNCH_ROUNDS && elapsed(peer->sent_time, punch_interval(peer)))
		{
			int candidate;

			/* (every address it gave, until a packet sealed by it arrives
			from one: then only that one, above. The addresses are anyone's
			who has the invite to give, so they are sent to no longer than
			this, and a few times in all) */
			for (candidate = 0; candidate < peer->candidate_count; candidate++)
				peer_ping(peer, &peer->candidates[candidate]);
			peer->sent_time = p2p_now();
			peer->punch_rounds++;
		}
	}
}

/* ---------- STUN (RFC 5389): this machine's public address */

static void stun_send(struct stun_server *server)
{
	unsigned char request[20];
	struct sockaddr_in address;

	if (!server->address)
		return;
	memset(request, 0, sizeof(request));
	request[1] = 0x01; /* binding request */
	request[4] = 0x21; request[5] = 0x12; request[6] = 0xA4; request[7] = 0x42;
	/* a retry is the same transaction (RFC 5389), so a late answer to an
	earlier one is taken */
	if (!server->attempts)
		posix_random_bytes(server->transaction, sizeof(server->transaction));
	memcpy(request + 8, server->transaction, sizeof(server->transaction));
	make_address(&address, server->address, server->port);
	posix_socket_sendto(p2p.tunnel_socket, request, sizeof(request), 0, &address, sizeof(address));
	server->sent_time = p2p_now();
	server->attempts++;
}

static void stun_setup(void)
{
	const char *text = config_string("network.stun_servers");

	/* (a public address set: STUN would find the address of the connection
	out, which players of this host are not to be sent to; it is still
	asked, for joining others' games) */
	if (p2p_parse_public_address(config_string("network.public_address"), p2p.public_host,
		(int)sizeof(p2p.public_host), &p2p.public_port))
	{
		p2p.public_set = 1;
		p2p.public_port = network_short(p2p.public_port);
		platform_log("Internet play: games hosted here advertise network.public_address in place of the STUN "
			"address (joining others' games is unchanged)");
	}
	else if (config_string("network.public_address")[0])
		platform_log("Internet play: network.public_address is not a host or host:port, so STUN finds the address");

	while (*text && p2p.stun_count < MAXIMUM_STUN_SERVERS)
	{
		const char *end = text + strcspn(text, ",");
		struct stun_server *server = &p2p.stun[p2p.stun_count];
		const char *colon;
		int length;

		while (text < end && *text == ' ')
			text++;
		length = (int)(end - text);
		while (length > 0 && text[length - 1] == ' ')
			length--;
		if (length > 0 && length < (int)sizeof(server->host))
		{
			memset(server, 0, sizeof(*server));
			memcpy(server->host, text, (size_t)length);
			colon = strchr(server->host, ':');
			server->port = network_short(3478);
			if (colon)
			{
				server->port = network_short((unsigned short)atoi(colon + 1));
				server->host[colon - server->host] = 0;
			}
			p2p.stun_count++;
		}
		text = *end ? end + 1 : end;
	}
}

static unsigned short public_port(void)
{
	return p2p.public_port ? p2p.public_port : p2p.tunnel_port;
}

static void public_update(void)
{
	unsigned long address;

	if (!public_active() || !p2p.stun_started)
		return;
	if (p2p.public_looked_up && !elapsed(p2p.public_time, p2p.public_address ? PUBLIC_LOOKUP_INTERVAL :
		STUN_REFRESH_INTERVAL))
		return;
	address = p2p_resolve(p2p.public_host);
	p2p.public_looked_up = 1;
	p2p.public_time = p2p_now();
	if (!address)
	{
		/* (the one found before stays) */
		/* (a host name of this machine's own leads to it: a tag, as
		log_address_name writes it) */
		if (!p2p.public_address)
		{
			char tag[LOG_ADDRESS_SIZE];

			platform_log("Internet play: cannot look up network.public_address's host %s",
				log_address_name(p2p.public_host, tag, sizeof(tag)));
		}
		return;
	}
	if (!p2p.public_logged || address != p2p.public_address)
	{
		char text[LOG_ADDRESS_SIZE];

		platform_log("Internet play: this machine's public address is %s (from network.public_address)",
			log_address_ipv4(address, public_port(), text, sizeof(text)));
		p2p.public_logged = 1;
	}
	p2p.public_address = address;
}

static void stun_update(void)
{
	int index;

	if (!p2p.stun_started)
		return;
	for (index = 0; index < p2p.stun_count; index++)
	{
		struct stun_server *server = &p2p.stun[index];

		if (!server->address && !server->attempts)
		{
			/* looked up here on the p2p thread, until it is found */
			server->address = p2p_resolve(server->host);
			if (!server->address)
			{
				platform_log("Internet play: cannot look up the STUN server %s", server->host);
				/* (looked up again a refresh's time from now, below: the
				network may not have been up yet) */
				server->attempts = STUN_ATTEMPTS;
				server->sent_time = p2p_now();
				continue;
			}
		}
		if (server->has_mapped)
		{
			/* also keeps the NAT's mapping of the tunnel alive */
			if (elapsed(server->sent_time, STUN_REFRESH_INTERVAL))
			{
				server->attempts = 0;
				stun_send(server);
			}
		}
		else if (server->attempts < STUN_ATTEMPTS && elapsed(server->sent_time, STUN_RETRY_INTERVAL))
		{
			stun_send(server);
		}
		else if (server->attempts >= STUN_ATTEMPTS && elapsed(server->sent_time, STUN_REFRESH_INTERVAL))
		{
			server->attempts = 0;
		}
	}
}

static void stun_received(const unsigned char *packet, int size, const struct sockaddr_in *from)
{
	int index;
	int offset;

	if (size < 20 || packet[0] != 0x01 || packet[1] != 0x01)
		return;
	/* the answer of a server asked, from it */
	for (index = 0; index < p2p.stun_count; index++)
	{
		struct stun_server const *server = &p2p.stun[index];

		if (server->address && server->address == from->sin_addr.s_addr && server->port == from->sin_port &&
			!memcmp(packet + 8, server->transaction, 12))
		{
			break;
		}
	}
	if (index == p2p.stun_count)
		return;
	for (offset = 20; offset + 4 <= size; )
	{
		int type = packet[offset] << 8 | packet[offset + 1];
		int length = packet[offset + 2] << 8 | packet[offset + 3];
		const unsigned char *value = packet + offset + 4;

		if (offset + 4 + length > size)
			break;
		/* XOR-MAPPED-ADDRESS, or MAPPED-ADDRESS from an old server; IPv4 */
		if ((type == 0x0020 || type == 0x0001) && length >= 8 && value[1] == 0x01)
		{
			struct stun_server *server = &p2p.stun[index];
			unsigned char port[2], ip[4];
			int byte;

			memcpy(port, value + 2, 2);
			memcpy(ip, value + 4, 4);
			if (type == 0x0020)
			{
				for (byte = 0; byte < 2; byte++)
					port[byte] ^= packet[4 + byte];
				for (byte = 0; byte < 4; byte++)
					ip[byte] ^= packet[4 + byte];
			}
			if (!server->has_mapped)
			{
				char text[LOG_ADDRESS_SIZE];
				int other;

				memcpy(&server->mapped.address, ip, 4);
				memcpy(&server->mapped.port, port, 2);
				server->has_mapped = 1;
				platform_log("Internet play: this machine's public address is %s (from %s)",
					log_address_ipv4(server->mapped.address, server->mapped.port, text, sizeof(text)), server->host);
				for (other = 0; other < p2p.stun_count; other++)
				{
					if (other != index && p2p.stun[other].has_mapped &&
						p2p.stun[other].mapped.port != server->mapped.port && !p2p.reported_symmetric)
					{
						platform_log("Internet play: this network's NAT gives each destination its own "
							"port, so it can only connect to machines behind more lenient ones");
						p2p.reported_symmetric = 1;
					}
				}
			}
			else
			{
				memcpy(&server->mapped.address, ip, 4);
				memcpy(&server->mapped.port, port, 2);
			}
			break;
		}
		offset += 4 + ((length + 3) & ~3);
	}
}

/* whether an address is one this machine is reached at from outside its
network: the public address set, the router's (UPnP) or STUN's */
static int own_public_address(unsigned long address)
{
	int index;

	if (!address)
		return 0;
	if (public_active() && p2p.public_address == address)
		return 1;
	if (p2p.upnp_forwarded && p2p.upnp_candidate.address == address)
		return 1;
	for (index = 0; index < p2p.stun_count; index++)
	{
		if (p2p.stun[index].has_mapped && p2p.stun[index].mapped.address == address)
			return 1;
	}
	return 0;
}

/* whether this machine knows any address it is reached at from outside */
static int public_address_known(void)
{
	int index;

	if ((public_active() && p2p.public_address) || p2p.upnp_forwarded)
		return 1;
	for (index = 0; index < p2p.stun_count; index++)
	{
		if (p2p.stun[index].has_mapped)
			return 1;
	}
	return 0;
}

int p2p_local_candidates(struct p2p_candidate *candidates, int maximum_count, const struct p2p_candidate *peer,
	int peer_count)
{
	unsigned long lan = posix_local_ipv4_address();
	int count = 0;
	int index;
	int same_network = !public_address_known();

	/* (the address on the home network goes only to a machine behind the
	same public address, which may need it where the router does not loop
	back; or where no public address is known, as there is nothing else to
	give. Anyone else gets the public ones alone) */
	for (index = 0; index < peer_count && !same_network; index++)
		same_network = own_public_address(peer[index].address);
	if (lan && same_network && count < maximum_count)
	{
		candidates[count].address = lan;
		candidates[count++].port = p2p.tunnel_port;
	}
	/* (the port the router forwards here, UPnP; STUN's addresses are offered
	too, even where the router names another: then either may be the one
	that works, and a machine on the LAN that answers as the router cannot
	take the real address's place) */
	/* (a public address set is the only one offered from outside: the
	router's and STUN's are the connection out's) */
	if (public_active())
	{
		if (p2p.public_address && count < maximum_count)
		{
			candidates[count].address = p2p.public_address;
			candidates[count++].port = public_port();
		}
	}
	else if (p2p.upnp_forwarded && count < maximum_count)
		candidates[count++] = p2p.upnp_candidate;
	for (index = 0; index < p2p.stun_count && count < maximum_count; index++)
	{
		int known;

		if (!p2p.stun[index].has_mapped)
			continue;
		for (known = 0; known < count; known++)
		{
			if (candidates[known].address == p2p.stun[index].mapped.address &&
				candidates[known].port == p2p.stun[index].mapped.port)
				break;
		}
		if (known == count)
			candidates[count++] = p2p.stun[index].mapped;
	}
	/* two copies of the game on one machine without a network */
	if (!count && maximum_count)
	{
		candidates[count].address = network_long(0x7F000001);
		candidates[count++].port = p2p.tunnel_port;
	}
	return count;
}

static int stun_settled(void)
{
	int index;

	if (public_active())
		return p2p.public_looked_up;
	for (index = 0; index < p2p.stun_count; index++)
	{
		if (!p2p.stun[index].has_mapped && p2p.stun[index].attempts < STUN_ATTEMPTS)
			return 0;
	}
	return 1;
}

/* the p2p thread was stopped for longer than a peer lasts: the process was
suspended (a phone app in the background) or the machine slept (a laptop).
The NAT's mapping of the tunnel may have lapsed, so this machine's public
address is asked again before an offer names it, and the brokers'
connections, which the network may have dropped, are made anew rather than
at their silence timeout (OpenCE #272, bmanturner) */
static void network_resumed(unsigned long stopped)
{
	int index;

	for (index = 0; index < p2p.stun_count; index++)
	{
		p2p.stun[index].has_mapped = 0;
		p2p.stun[index].attempts = 0;
		p2p.stun[index].sent_time = 0;
	}
	p2p.public_time = 0;
	p2p_signal_reconnect();
	platform_log("Internet play: the game was stopped for %lu seconds; its public address is asked again and "
		"the brokers reconnected", stopped / 1000);
}

/* ---------- stand-ins for peers' ports */

static void close_socket(int *socket)
{
	if (*socket >= 0)
		posix_socket_close(*socket);
	*socket = -1;
}

/* a stand-in of a peer's port closes: traffic from it that the game has not
read yet still comes from the peer (p2p_incoming) */
static void remember_closed(int stream, unsigned short local_port, int peer_index, unsigned short remote_port)
{
	struct closed_port *closed = &p2p.closed[p2p.closed_next++ % MAXIMUM_CLOSED_PORTS];

	closed->stream = stream;
	closed->local_port = local_port;
	closed->virtual_address = p2p.peers[peer_index].virtual_address;
	closed->remote_port = remote_port;
	closed->time = p2p_now();
}

/* the peer's address and port for a stand-in closed lately; 0 if none */
static int find_closed(int stream, unsigned long *address, unsigned short *port)
{
	int index;

	for (index = 0; index < MAXIMUM_CLOSED_PORTS; index++)
	{
		struct closed_port const *closed = &p2p.closed[index];

		/* (not for long: the system gives the port to other sockets again) */
		if (closed->local_port == *port && closed->stream == stream && closed->virtual_address &&
			!elapsed(closed->time, CLOSED_PORT_TIME))
		{
			*address = closed->virtual_address;
			*port = closed->remote_port;
			return 1;
		}
	}
	return 0;
}

/* a stand-in, or a socket of the game's, that has the port now: no closed
stand-in stands for it */
static void forget_closed(int stream, unsigned short local_port)
{
	int index;

	for (index = 0; index < MAXIMUM_CLOSED_PORTS; index++)
	{
		if (p2p.closed[index].local_port == local_port && p2p.closed[index].stream == stream)
			p2p.closed[index].virtual_address = 0;
	}
}

static void proxy_close(struct proxy *proxy)
{
	struct peer *peer = &p2p.peers[proxy->peer];
	int index = (int)(proxy - p2p.proxies);
	int entry;

	if (proxy->socket < 0)
		return;
	close_socket(&proxy->socket);
	PROXY_BY_PORT_SET(proxy->local_port, 0);
	remember_closed(0, proxy->local_port, proxy->peer, proxy->remote_port);
	for (entry = 0; entry < peer->proxy_count; entry++)
	{
		if (peer->proxies[entry] == index)
		{
			peer->proxies[entry] = peer->proxies[--peer->proxy_count];
			break;
		}
	}
}

static void listener_close(struct listener *listener)
{
	if (listener->socket < 0)
		return;
	close_socket(&listener->socket);
	remember_closed(1, listener->local_port, listener->peer, listener->remote_port);
}

static struct proxy *find_proxy(int peer_index, unsigned short remote_port, int create)
{
	struct peer *peer = &p2p.peers[peer_index];
	struct proxy *free_proxy = NULL;
	struct proxy *oldest = NULL;
	int index;

	/* (a peer has only a few) */
	for (index = 0; index < peer->proxy_count; index++)
	{
		struct proxy *proxy = &p2p.proxies[peer->proxies[index]];

		if (proxy->remote_port == remote_port)
		{
			proxy->used_time = p2p_now();
			return proxy;
		}
		if (proxy->pinned_socket < 0 && (!oldest || (long)(proxy->used_time - oldest->used_time) < 0))
			oldest = proxy;
	}
	if (!create)
		return NULL;
	/* past a peer's few, its least used goes: no peer takes them all */
	if (peer->proxy_count >= MAXIMUM_PEER_PROXIES)
	{
		if (!oldest || !elapsed(oldest->used_time, PROXY_REPLACE_TIME))
			return NULL;
		proxy_close(oldest);
		free_proxy = oldest;
	}
	for (index = 0; index < MAXIMUM_PROXIES && !free_proxy; index++)
	{
		if (p2p.proxies[index].socket < 0)
			free_proxy = &p2p.proxies[index];
	}
	if (!free_proxy)
		return NULL;
	free_proxy->socket = open_socket(SOCK_DGRAM, p2p.local_address, 0, &free_proxy->local_port);
	if (free_proxy->socket < 0)
		return NULL;
	free_proxy->peer = peer_index;
	free_proxy->remote_port = remote_port;
	free_proxy->used_time = p2p_now();
	free_proxy->pinned_socket = -1;
	peer->proxies[peer->proxy_count++] = (short)(free_proxy - p2p.proxies);
	PROXY_BY_PORT_SET(free_proxy->local_port, free_proxy - p2p.proxies + 1);
	forget_closed(0, free_proxy->local_port);
	return free_proxy;
}

/* stand-ins unused for a while go (a peer's ports change with its game's
sockets) */
static void expire_proxies(void)
{
	int index;

	for (index = 0; index < MAXIMUM_PROXIES; index++)
	{
		struct proxy *proxy = &p2p.proxies[index];

		if (proxy->socket >= 0 && proxy->pinned_socket < 0 && elapsed(proxy->used_time, PROXY_IDLE_TIME))
			proxy_close(proxy);
	}
}

static struct listener *find_listener(int peer_index, unsigned short remote_port)
{
	struct listener *free_listener = NULL;
	int index;

	for (index = 0; index < MAXIMUM_LISTENERS; index++)
	{
		struct listener *listener = &p2p.listeners[index];

		if (listener->socket < 0)
		{
			if (!free_listener)
				free_listener = listener;
		}
		else if (listener->peer == peer_index && listener->remote_port == remote_port)
			return listener;
	}
	if (!free_listener)
		return NULL;
	free_listener->socket = open_socket(SOCK_STREAM, p2p.local_address, 0, &free_listener->local_port);
	if (free_listener->socket < 0)
		return NULL;
	if (posix_socket_listen(free_listener->socket, 8) < 0)
	{
		close_socket(&free_listener->socket);
		return NULL;
	}
	free_listener->peer = peer_index;
	free_listener->remote_port = remote_port;
	forget_closed(1, free_listener->local_port);
	return free_listener;
}

int p2p_outgoing(int stream, int socket, unsigned long *address, unsigned short *port)
{
	struct peer *peer;
	int result = 0;

	if (!is_virtual_address(*address) || !p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	peer = find_peer_by_address(*address);
	/* a peer's, or one that was: never to the address itself (100.64.0.0/10
	is also a carrier's NAT's and some VPNs', which the game's traffic is not
	for) */
	if (!peer)
		result = address_retired(*address) ? -1 : 0;
	else if (!peer->connected)
		result = -1;
	else if (stream)
	{
		struct listener *listener = find_listener((int)(peer - p2p.peers), *port);

		result = -1;
		if (listener)
		{
			*address = p2p.local_address;
			*port = listener->local_port;
			result = 1;
		}
	}
	else
	{
		struct proxy *proxy = find_proxy((int)(peer - p2p.peers), *port, 1);

		result = -1;
		if (proxy)
		{
			*address = p2p.local_address;
			*port = proxy->local_port;
			if (socket >= 0)
				proxy->pinned_socket = socket;
			result = 1;
		}
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_incoming(int stream, unsigned long *address, unsigned short *port)
{
	int result = 0;
	int index;

	if (!p2p.running || *address != p2p.local_address)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	if (stream)
	{
		for (index = 0; index < MAXIMUM_LISTENERS && !result; index++)
		{
			struct listener *listener = &p2p.listeners[index];

			if (listener->socket >= 0 && listener->local_port == *port)
			{
				*address = p2p.peers[listener->peer].virtual_address;
				*port = listener->remote_port;
				result = 1;
			}
		}
		for (index = 0; index < MAXIMUM_STREAMS && !result; index++)
		{
			struct stream *entry = &p2p.streams[index];

			if (entry->used && entry->local_port && entry->local_port == *port)
			{
				*address = p2p.peers[entry->peer].virtual_address;
				*port = entry->remote_port;
				result = 1;
			}
		}
	}
	else if (PROXY_BY_PORT(*port))
	{
		struct proxy const *proxy = &p2p.proxies[PROXY_BY_PORT(*port) - 1];

		*address = p2p.peers[proxy->peer].virtual_address;
		*port = proxy->remote_port;
		result = 1;
	}
	/* one that closed since (a peer's stand-ins past its few, a stream
	ended before the game took its connection) is still the peer's: as
	127.0.0.1 it would be this machine's own */
	if (!result)
		result = find_closed(stream, address, port);
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_spoofed_source(unsigned long address)
{
	int result;

	/* (every datagram the game receives asks: a peer's come from the local
	address, which is no virtual one, so the lock is not taken for them) */
	if (!p2p.running || !is_virtual_address(address))
		return 0;
	pthread_mutex_lock(&p2p_lock);
	result = find_peer_by_address(address) != NULL || address_retired(address);
	pthread_mutex_unlock(&p2p_lock);
	if (result)
	{
		static unsigned long logged_time;

		/* (once in 10 seconds at most: they can come as fast as anyone sends
		them) */
		if (elapsed(logged_time, 10000))
		{
			platform_log("Internet play: dropped traffic to the game's port that claimed to come from a peer");
			logged_time = p2p_now() | 1;
		}
	}
	return result;
}

int p2p_broadcast_targets(unsigned short port, unsigned long *addresses, unsigned short *ports, int maximum_count)
{
	int count = 0;
	int index;

	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	for (index = 0; index < P2P_MAXIMUM_PEERS && count < maximum_count; index++)
	{
		struct proxy *proxy;

		if (!p2p.peers[index].used || !p2p.peers[index].connected)
			continue;
		proxy = find_proxy(index, port, 1);
		if (proxy)
		{
			addresses[count] = p2p.local_address;
			ports[count++] = proxy->local_port;
		}
	}
	pthread_mutex_unlock(&p2p_lock);
	return count;
}

static void datagram_send(struct peer *peer, unsigned short source_port, unsigned short port, const void *data,
	int size);
static void game_datagram_send(struct peer *peer, unsigned short source_port, unsigned short port,
	const void *data, int size);

int p2p_send_datagram(unsigned short source_port, unsigned long address, unsigned short port, const void *data,
	int size)
{
	struct peer *peer;
	int result;

	if (!is_virtual_address(address) || !p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	peer = find_peer_by_address(address);
	if (!peer)
		result = address_retired(address) ? -1 : 0;
	else if (!peer->connected)
		result = -1;
	else
	{
		game_datagram_send(peer, source_port, port, data, size);
		result = 1;
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_broadcast_datagram(unsigned short source_port, unsigned short port, const void *data, int size)
{
	int count = 0;
	int index;

	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		if (p2p.peers[index].used && p2p.peers[index].connected)
		{
			game_datagram_send(&p2p.peers[index], source_port, port, data, size);
			count++;
		}
	}
	pthread_mutex_unlock(&p2p_lock);
	return count;
}

int p2p_peer_address(const unsigned char *peer_identifier, unsigned long *address)
{
	struct peer *peer;
	int result = 0;

	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	/* reached or not (until it is, sending there fails: p2p_outgoing) */
	peer = find_peer(peer_identifier);
	if (peer)
	{
		*address = peer->virtual_address;
		result = 1;
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_peer_ping(const unsigned char *peer_identifier)
{
	struct peer *peer;
	int ping = -1;

	if (!p2p.running)
		return -1;
	pthread_mutex_lock(&p2p_lock);
	peer = find_peer(peer_identifier);
	if (peer && peer->connected && peer->round_trip > 0 && peer->round_trip < 10000)
		ping = (int)peer->round_trip;
	pthread_mutex_unlock(&p2p_lock);
	return ping;
}

/* ---------- the game's ports: all that peers may reach */

void p2p_socket_port(int socket, int stream, int listening, unsigned short port)
{
	struct game_port *entry = NULL;
	int index;

	if (!p2p.running || !port)
		return;
	pthread_mutex_lock(&p2p_lock);
	for (index = 0; index < MAXIMUM_GAME_PORTS; index++)
	{
		struct game_port *known = &p2p.game_ports[index];

		if (known->port && known->socket == socket)
		{
			entry = known;
			break;
		}
		if (!known->port && !entry)
			entry = known;
	}
	if (entry)
	{
		entry->socket = socket;
		entry->port = port;
		entry->stream = (unsigned char)(stream != 0);
		entry->listening |= (unsigned char)(listening != 0);
	}
	/* the game listens for connections while it hosts */
	if (stream && listening)
		p2p.hosting_socket = socket;
	/* (and no stand-in that closed has the port now) */
	forget_closed(stream != 0, port);
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_port_taken(int stream, unsigned short port)
{
	if (!p2p.running || !port)
		return;
	pthread_mutex_lock(&p2p_lock);
	forget_closed(stream != 0, port);
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_socket_closed(int socket, unsigned short datagram_port)
{
	int index;

	if (!p2p.running)
		return;
	pthread_mutex_lock(&p2p_lock);
	/* (a port it sent peers datagrams from, which the system gives again) */
	for (index = 0; index < MAXIMUM_SENT_PORTS && datagram_port; index++)
	{
		if (p2p.sent_ports[index] == datagram_port)
			p2p.sent_ports[index] = 0;
	}
	for (index = 0; index < MAXIMUM_GAME_PORTS; index++)
	{
		if (p2p.game_ports[index].port && p2p.game_ports[index].socket == socket)
			memset(&p2p.game_ports[index], 0, sizeof(p2p.game_ports[index]));
	}
	for (index = 0; index < MAXIMUM_PROXIES; index++)
	{
		if (p2p.proxies[index].socket >= 0 && p2p.proxies[index].pinned_socket == socket)
			p2p.proxies[index].pinned_socket = -1;
	}
	if (p2p.hosting_socket == socket)
		p2p.hosting_socket = -1;
	pthread_mutex_unlock(&p2p_lock);
}

/* whether a peer may reach this port of the game's: one a socket of the
game's listens on (stream), or a datagram socket's, bound or sent from to a
peer */
static int game_port_open(int stream, unsigned short port)
{
	int index;

	for (index = 0; index < MAXIMUM_GAME_PORTS; index++)
	{
		struct game_port const *entry = &p2p.game_ports[index];

		if (entry->port == port && entry->stream == (stream != 0) && (!stream || entry->listening))
			return 1;
	}
	for (index = 0; index < MAXIMUM_SENT_PORTS && !stream; index++)
	{
		if (port && p2p.sent_ports[index] == port)
			return 1;
	}
	return 0;
}

/* ---------- datagrams */

/* the port the game's client reaches the peer's game from (a datagram from
source_port to the peer's port): kept when it is not the client port */
static void note_client_port(struct peer *peer, unsigned short source_port, unsigned short port)
{
	if (port == network_short(GAME_SERVER_PORT))
		peer->moved_client_port = source_port == network_short(GAME_CLIENT_PORT) ? 0 : source_port;
}

/* a datagram from the game's port source_port to the peer's port, as the
tunnel carries it (inner); its size, -1 if it cannot be */
static int datagram_inner(unsigned short source_port, unsigned short port, const void *data, int size,
	unsigned char *inner)
{
	if (size < 0 || size > MAXIMUM_INNER_SIZE - 5)
		return -1;
	/* (the peer answers to that port) */
	if (!game_port_open(0, source_port))
		p2p.sent_ports[p2p.sent_port_next++ % MAXIMUM_SENT_PORTS] = source_port;
	inner[0] = _packet_datagram;
	put_short(inner + 1, source_port);
	put_short(inner + 3, port);
	memcpy(inner + 5, data, (size_t)size);
	return size + 5;
}

/* (from the tunnel's thread) */
static void datagram_send(struct peer *peer, unsigned short source_port, unsigned short port, const void *data,
	int size)
{
	unsigned char inner[MAXIMUM_INNER_SIZE];
	int inner_size = datagram_inner(source_port, port, data, size, inner);

	if (inner_size > 0)
		peer_send(peer, inner, inner_size);
}

#ifdef P2P_SEND_FROM_THREAD
/* the game's datagrams for peers, sent by the tunnel's thread (the
platform's sockets take one thread at a time: platform.h). A full queue
drops a datagram, as a network may */
enum
{
	MAXIMUM_QUEUED_DATAGRAMS = 16,
};

static struct
{
	unsigned char identifier[P2P_IDENTIFIER_SIZE];
	int size;
	unsigned char inner[MAXIMUM_INNER_SIZE];
} queued_datagrams[MAXIMUM_QUEUED_DATAGRAMS];
static int queued_datagram_first, queued_datagram_count;

static void send_queued_datagrams(void)
{
	while (queued_datagram_count > 0)
	{
		int index = queued_datagram_first;
		struct peer *peer = find_peer(queued_datagrams[index].identifier);

		queued_datagram_first = (queued_datagram_first + 1) % MAXIMUM_QUEUED_DATAGRAMS;
		queued_datagram_count--;
		/* (a peer that went meanwhile gets nothing) */
		if (peer && peer->connected)
			peer_send(peer, queued_datagrams[index].inner, queued_datagrams[index].size);
	}
}
#endif

/* (from the game's thread) */
static void game_datagram_send(struct peer *peer, unsigned short source_port, unsigned short port,
	const void *data, int size)
{
#ifdef P2P_SEND_FROM_THREAD
	int index;

	note_client_port(peer, source_port, port);

	if (queued_datagram_count >= MAXIMUM_QUEUED_DATAGRAMS)
		return;
	index = (queued_datagram_first + queued_datagram_count) % MAXIMUM_QUEUED_DATAGRAMS;
	queued_datagrams[index].size = datagram_inner(source_port, port, data, size, queued_datagrams[index].inner);
	if (queued_datagrams[index].size <= 0)
		return;
	memcpy(queued_datagrams[index].identifier, peer->identifier, P2P_IDENTIFIER_SIZE);
	queued_datagram_count++;
#else
	note_client_port(peer, source_port, port);
	datagram_send(peer, source_port, port, data, size);
#endif
}

/* whether a failed read leaves the datagrams behind it to be read: one too
big for the buffer (dropped), or Windows' word that an earlier datagram
found no one. Anything else (would-block above all) ends the reads */
static int receive_error_passes(void)
{
	int error = posix_socket_last_error();

	return error == WSAEMSGSIZE || error == WSAECONNRESET;
}

/* a datagram from the game to a peer, through its stand-in (from a socket
connected to it, or not bound yet: p2p_send_datagram sends the rest) */
static void proxy_readable(struct proxy *proxy)
{
	unsigned char data[MAXIMUM_INNER_SIZE - 5];
	int count;

	for (count = 0; count < 64; count++)
	{
		struct sockaddr_in from;
		int from_length = sizeof(from);
		int size = posix_socket_recvfrom(proxy->socket, data, sizeof(data), 0, &from, &from_length);

		if (size < 0)
		{
			if (receive_error_passes())
				continue;
			break;
		}
		/* only the game's own sockets use a stand-in */
		if (from.sin_addr.s_addr != p2p.local_address && from.sin_addr.s_addr != network_long(0x7F000001))
			continue;
		proxy->used_time = p2p_now();
		note_client_port(&p2p.peers[proxy->peer], from.sin_port, proxy->remote_port);
		datagram_send(&p2p.peers[proxy->peer], from.sin_port, proxy->remote_port, data, size);
	}
}

/* a datagram from a peer to the game */
#ifdef P2P_TRACE_DATAGRAMS
/* (the platform's: each datagram a peer sent the game, and what became of
it: 1 sent to the game's port, 0 not sent, -1 not a game port, -2 no
stand-in; the console logs them, port/xbox/src/xbox_p2p.c) */
void p2p_trace_datagram(unsigned short source_port, unsigned short port, int size, int result);
/* (and each packet the tunnel opened from a peer, by its type) */
void p2p_trace_packet(int type, int size);
#endif

static void datagram_received(struct peer *peer, const unsigned char *inner, int size)
{
	struct proxy *proxy;
	struct sockaddr_in to;
	unsigned short port = size >= 5 ? get_short(inner + 3) : 0;

	/* (a host of before OpenCE's network version 31 answers at the client
	port: to the port the game's client sent from, when another game on this
	computer holds that one) */
	if (port == network_short(GAME_CLIENT_PORT) && !game_port_open(0, port) && peer->moved_client_port &&
		game_port_open(0, peer->moved_client_port))
	{
		port = peer->moved_client_port;
	}
	/* only to the game */
	if (size < 5 || !game_port_open(0, port))
	{
#ifdef P2P_TRACE_DATAGRAMS
		p2p_trace_datagram(size >= 5 ? get_short(inner + 1) : 0, size >= 5 ? get_short(inner + 3) : 0, size, -1);
#endif
		return;
	}
	proxy = find_proxy((int)(peer - p2p.peers), get_short(inner + 1), 1);
	if (!proxy)
	{
#ifdef P2P_TRACE_DATAGRAMS
		p2p_trace_datagram(get_short(inner + 1), get_short(inner + 3), size, -2);
#endif
		return;
	}
	make_address(&to, p2p.local_address, port);
#ifdef P2P_TRACE_DATAGRAMS
	p2p_trace_datagram(get_short(inner + 1), port, size,
		posix_socket_sendto(proxy->socket, inner + 5, size - 5, 0, &to, sizeof(to)) >= 0);
#else
	posix_socket_sendto(proxy->socket, inner + 5, size - 5, 0, &to, sizeof(to));
#endif
}

/* ---------- streams */

static int kcp_output(const char *buffer, int size, ikcpcb *kcp, void *user)
{
	struct stream *stream = user;
	unsigned char inner[MAXIMUM_INNER_SIZE];

	(void)kcp;
	if (size + 1 > (int)sizeof(inner))
		return -1;
	inner[0] = _packet_stream;
	memcpy(inner + 1, buffer, (size_t)size);
	peer_send(&p2p.peers[stream->peer], inner, size + 1);
	return 0;
}

static struct stream *stream_new(int peer_index, IUINT32 conversation)
{
	int index;

	for (index = 0; index < MAXIMUM_STREAMS; index++)
	{
		struct stream *stream = &p2p.streams[index];

		if (stream->used)
			continue;
		/* all but the buffer, which pending_size (after it) says is empty */
		memset(stream, 0, offsetof(struct stream, pending));
		stream->pending_size = 0;
		stream->kcp = ikcp_create(conversation, stream);
		if (!stream->kcp)
			return NULL;
		stream->used = 1;
		stream->peer = peer_index;
		stream->conversation = conversation;
		stream->socket = -1;
		stream->created_time = p2p_now();
		ikcp_setoutput(stream->kcp, kcp_output);
		ikcp_nodelay(stream->kcp, 1, LOOP_INTERVAL, 2, 1);
		ikcp_wndsize(stream->kcp, 256, 256);
		ikcp_setmtu(stream->kcp, KCP_MTU);
		return stream;
	}
	return NULL;
}

static void stream_free(struct stream *stream)
{
	/* (the game may not have taken the connection made for it yet) */
	if (stream->local_port)
		remember_closed(1, stream->local_port, stream->peer, stream->remote_port);
	close_socket(&stream->socket);
	if (stream->kcp)
		ikcp_release(stream->kcp);
	p2p.finished[p2p.finished_next++ % 16] = stream->conversation;
	memset(stream, 0, offsetof(struct stream, pending));
	stream->pending_size = 0;
	stream->socket = -1;
}

static void stream_message(struct stream *stream, unsigned char type, const void *data, int size)
{
	unsigned char message[1 + STREAM_CHUNK_SIZE];

	message[0] = type;
	/* (a message of no data, a close, may come with no pointer) */
	if (size > 0)
		memcpy(message + 1, data, (size_t)size);
	ikcp_send(stream->kcp, (const char *)message, size + 1);
	stream->written = 1;
}

static void stream_local_closed(struct stream *stream)
{
	close_socket(&stream->socket);
	/* (its port the system gives again now, not when the stream is let go
	once the peer has all it sent: remembered from now, and no longer the
	peer's while the stream lingers) */
	if (stream->local_port)
	{
		remember_closed(1, stream->local_port, stream->peer, stream->remote_port);
		stream->local_port = 0;
	}
	if (!stream->local_closed)
	{
		stream->local_closed = 1;
		stream->closed_time = p2p_now();
		if (!stream->remote_closed)
			stream_message(stream, _stream_close, NULL, 0);
	}
}

/* the game connected to a stand-in listener */
static void listener_readable(struct listener *listener)
{
	for (;;)
	{
		struct sockaddr_in from;
		int from_length = sizeof(from);
		int socket = posix_socket_accept(listener->socket, &from, &from_length);
		struct stream *stream;
		IUINT32 conversation;
		unsigned char open[4];

		if (socket < 0)
			return;
		/* only the game's own sockets use a stand-in (with network.address
		a LAN address, other machines could reach it) */
		if (from.sin_addr.s_addr != p2p.local_address && from.sin_addr.s_addr != network_long(0x7F000001))
		{
			posix_socket_close(socket);
			continue;
		}
		posix_socket_set_nonblocking(socket, 1);
		posix_socket_set_nodelay(socket);
		posix_random_bytes(&conversation, sizeof(conversation));
		stream = stream_new(listener->peer, conversation | 1);
		if (!stream)
		{
			posix_socket_close(socket);
			continue;
		}
		stream->socket = socket;
		stream->state = _stream_open_state;
		put_short(open, listener->remote_port);
		put_short(open + 2, from.sin_port);
		stream_message(stream, _stream_open, open, sizeof(open));
	}
}

/* a peer's connection opened: connect to the game for it */
static void stream_opened(struct stream *stream, const unsigned char *data, int size)
{
	struct sockaddr_in to;

	if (stream->state != _stream_awaiting_open || size < 4)
		return;
	stream->remote_port = get_short(data + 2);
	/* only to where the game listens: nothing else here is the peer's to
	reach */
	if (game_port_open(1, get_short(data)))
	{
		stream->socket = open_socket(SOCK_STREAM, p2p.local_address, 0, &stream->local_port);
		if (stream->socket >= 0)
			forget_closed(1, stream->local_port);
	}
	make_address(&to, p2p.local_address, get_short(data));
	if (stream->socket < 0 || (posix_socket_connect(stream->socket, &to, sizeof(to)) < 0 && !would_block()))
	{
		stream->local_port = 0;
		stream_local_closed(stream);
		return;
	}
	stream->state = _stream_connecting;
}

static void stream_received(struct peer *peer, const unsigned char *data, int size)
{
	int peer_index = (int)(peer - p2p.peers);
	IUINT32 conversation;
	struct stream *stream = NULL;
	int count = 0, opening = 0;
	int index;

	if (size < 24)
		return;
	conversation = ikcp_getconv(data);
	for (index = 0; index < MAXIMUM_STREAMS && !stream; index++)
	{
		struct stream *entry = &p2p.streams[index];

		if (!entry->used || entry->peer != peer_index)
			continue;
		if (entry->conversation == conversation)
			stream = entry;
		count++;
		opening += entry->state == _stream_awaiting_open;
	}
	if (!stream)
	{
		for (index = 0; index < 16; index++)
		{
			if (p2p.finished[index] == conversation)
				return;
		}
		/* a peer has a few at a time: no peer takes them all */
		if (count >= MAXIMUM_PEER_STREAMS || opening >= MAXIMUM_PEER_OPENING_STREAMS)
			return;
		stream = stream_new(peer_index, conversation);
		if (!stream)
			return;
		stream->state = _stream_awaiting_open;
	}
	ikcp_input(stream->kcp, (const char *)data, size);
}

static void stream_flush_pending(struct stream *stream)
{
	while (stream->pending_size > 0 && stream->socket >= 0 && stream->state == _stream_open_state)
	{
		int sent = posix_socket_send(stream->socket, stream->pending, stream->pending_size, 0);

		if (sent < 0)
		{
			if (!would_block())
				stream_local_closed(stream);
			return;
		}
		memmove(stream->pending, stream->pending + sent, (size_t)(stream->pending_size - sent));
		stream->pending_size -= sent;
	}
}

static void stream_update(struct stream *stream)
{
	unsigned char message[1 + STREAM_CHUNK_SIZE];

	ikcp_update(stream->kcp, p2p_now());
	/* what this pass wrote goes out now, not on KCP's next tick up to
	LOOP_INTERVAL later. The same messages in the same format, only
	sooner; one flush a pass however many writes the pass made.
	Reworked for our engine, based on
	work by goatbutt and the OpenH1 team. */
	if (stream->written)
	{
		stream->written = 0;
		ikcp_flush(stream->kcp);
	}
	/* what the peer sent */
	for (;;)
	{
		int size = ikcp_peeksize(stream->kcp);

		if (size > (int)sizeof(message))
		{
			/* larger than any this sends: nothing behind it would get
			through */
			stream_local_closed(stream);
			stream->remote_closed = 1;
			break;
		}
		if (size <= 0)
			break;
		if (size - 1 > STREAM_BUFFER_SIZE - stream->pending_size)
			break;
		size = ikcp_recv(stream->kcp, (char *)message, size);
		if (size <= 0)
			break;
		switch (message[0])
		{
		case _stream_open:
			stream_opened(stream, message + 1, size - 1);
			break;
		case _stream_data:
			if (stream->socket >= 0)
			{
				memcpy(stream->pending + stream->pending_size, message + 1, (size_t)(size - 1));
				stream->pending_size += size - 1;
			}
			break;
		case _stream_close:
			stream->remote_closed = 1;
			if (!stream->closed_time)
				stream->closed_time = p2p_now();
			break;
		}
	}
	stream_flush_pending(stream);
	if (stream->remote_closed && !stream->pending_size && stream->socket >= 0)
		stream_local_closed(stream);
	/* finished: both ends closed and everything delivered, or the tunnel
	gave up on it */
	if ((stream->local_closed && stream->remote_closed && !ikcp_waitsnd(stream->kcp)) ||
		(stream->closed_time && elapsed(stream->closed_time, STREAM_LINGER_TIME)) ||
		(stream->state == _stream_awaiting_open && elapsed(stream->created_time, STREAM_LINGER_TIME)) ||
		stream->kcp->state == (IUINT32)-1)
	{
		stream_free(stream);
	}
}

static void stream_readable(struct stream *stream)
{
	unsigned char buffer[STREAM_CHUNK_SIZE];
	int count;

	for (count = 0; count < 8 && ikcp_waitsnd(stream->kcp) < STREAM_WINDOW && stream->socket >= 0; count++)
	{
		int size = posix_socket_recv(stream->socket, buffer, sizeof(buffer), 0);

		if (size == 0 || (size < 0 && !would_block()))
		{
			stream_local_closed(stream);
			return;
		}
		if (size < 0)
			return;
		stream_message(stream, _stream_data, buffer, size);
	}
}

static void stream_writeable(struct stream *stream)
{
	if (stream->state == _stream_connecting)
		stream->state = _stream_open_state;
	stream_flush_pending(stream);
}

/* ---------- the tunnel */

static void probe_packet(const unsigned char *packet, int size, const struct sockaddr_in *from);

static void tunnel_received(const unsigned char *packet, int size, const struct sockaddr_in *from)
{
	unsigned char inner[MAXIMUM_INNER_SIZE];
	unsigned char nonce[P2P_NONCE_SIZE];
	unsigned long long counter;
	struct peer *peer;
	int inner_size;
	int newest;

	/* (the magic first: a tunnel packet's bytes 4 to 7, of the sender and
	its number, can be STUN's magic cookie) */
	if (size >= 1 && packet[0] == P2P_PROBE_MAGIC)
	{
		probe_packet(packet, size, from);
		return;
	}
	if (size < 1 || packet[0] != TUNNEL_MAGIC)
	{
		if (size >= 20 && packet[4] == 0x21 && packet[5] == 0x12 && packet[6] == 0xA4 && packet[7] == 0x42)
			stun_received(packet, size, from);
		return;
	}
	if (size < TUNNEL_HEADER_SIZE + P2P_TAG_SIZE + 1 || size - TUNNEL_HEADER_SIZE - P2P_TAG_SIZE > (int)sizeof(inner))
		return;
	peer = find_peer(packet + 1);
	if (!peer)
		return;
	/* each packet once, sealed by the peer for this direction, its header
	and all */
	counter = packet_counter(packet);
	if (!packet_fresh(peer, counter))
		return;
	packet_nonce(packet, nonce);
	inner_size = p2p_aead_open(peer->receive_key, nonce, packet, TUNNEL_HEADER_SIZE, packet + TUNNEL_HEADER_SIZE,
		size - TUNNEL_HEADER_SIZE, inner);
	if (inner_size < 1)
		return;
	newest = counter > peer->receive_highest;
	packet_received(peer, counter);
	peer_heard(peer, from->sin_addr.s_addr, from->sin_port, newest);
#ifdef P2P_TRACE_DATAGRAMS
	p2p_trace_packet(inner[0], inner_size);
#endif
	switch (inner[0])
	{
	case _packet_ping:
		if (inner_size >= 5)
		{
			struct p2p_candidate to;

			inner[0] = _packet_pong;
			to.address = from->sin_addr.s_addr;
			to.port = from->sin_port;
			peer_send_to(peer, &to, inner, 5);
		}
		break;
	case _packet_pong:
		if (inner_size >= 5)
		{
			/* (4 bytes of the clock, as the ping carries) */
			unsigned int sent;

			memcpy(&sent, inner + 1, 4);
			peer->round_trip = (unsigned int)p2p_now() - sent;
		}
		break;
	case _packet_datagram:
		datagram_received(peer, inner, inner_size);
		break;
	case _packet_stream:
		stream_received(peer, inner + 1, inner_size - 1);
		break;
	case _packet_bye:
		drop_peer(peer, "left");
		break;
	}
}

static void tunnel_readable(void)
{
	unsigned char packet[2048];
	int count;

	for (count = 0; count < 256; count++)
	{
		struct sockaddr_in from;
		int from_length = sizeof(from);
		int size = posix_socket_recvfrom(p2p.tunnel_socket, packet, sizeof(packet), 0, &from, &from_length);

		if (size < 0)
		{
			if (receive_error_passes())
				continue;
			break;
		}
		tunnel_received(packet, size, &from);
	}
}

/* ---------- invites */

/* an invite given before internet play started, joined once it has (and
whether it is a public game's: join_public) */
static char pending_startup_invite[256];
static int pending_startup_public;

/* the host's key hash and the token in an invite link or code within text:
1 if it holds one, 2 if it is a locked one (a game with a password: its
door in token), -1 if it holds an older version's (with the host's
identifier alone, which a key made to have it could pass for), else 0 */
static int parse_invite(const char *text, unsigned char *host_hash, unsigned char *token)
{
	return p2p_parse_invite(text, host_hash, token, NULL);
}

/* under p2p_lock: parse_invite's result. public: the invite is a public
game's (join_public) */
static int join_invite(const char *text, int public)
{
	unsigned char hash[P2P_KEY_HASH_SIZE], host[P2P_IDENTIFIER_SIZE], token[P2P_TOKEN_SIZE];
	unsigned char check[P2P_INVITE_CHECK_SIZE];
	struct peer *peer;
	int parsed = p2p_parse_invite(text, hash, token, check);

#ifdef HALO_GAME_BROWSER
	/* (the dedicated server hosts; it joins no one) */
	if (browser_dedicated())
		return 0;
#endif
	if (parsed < 0)
		platform_log("Internet play: that invite is from an older version of the game, which this one "
			"cannot join");
	if (parsed <= 0)
		return parsed;
	p2p_identifier_from_hash(hash, host);
	if (!memcmp(host, identifier, P2P_IDENTIFIER_SIZE))
	{
		platform_log("Internet play: invite is from this machine (cannot join your own hosted game)");
		return 1;
	}
	/* a game with a password: its token comes from the door and the
	password, which the player is asked for (p2p_locked_invite_unlock) */
	if (parsed == 2)
	{
		memcpy(p2p.locked_hash, hash, sizeof(hash));
		memcpy(p2p.locked_door, token, sizeof(token));
		memcpy(p2p.locked_check, check, sizeof(check));
		p2p.locked_waiting = 1;
		platform_log("Internet play: that game has a password; it is joined once the password is typed");
		return 1;
	}
	peer = find_peer(host);
	if (peer && peer->connected)
	{
		/* (joined again through the invite: it is the joined one, as for
		any join. A game hosted in between forgot it (p2p_joining_host),
		and without it the host's verified names and this machine's game
		report have no invite to go by) */
		p2p.join_public = public;
		memcpy(p2p.join_host, host, sizeof(host));
		memcpy(p2p.join_host_hash, hash, sizeof(hash));
		memcpy(p2p.join_token, token, sizeof(token));
		platform_log("Internet play: already connected to that invite's host");
		return 1;
	}
	if ((p2p.joining || p2p.join_requested) && !memcmp(hash, p2p.join_host_hash, sizeof(hash)) &&
		!memcmp(token, p2p.join_token, sizeof(token)))
	{
		p2p.join_public |= public;
		return 1;
	}
	p2p.join_public = public;
	memcpy(p2p.join_host, host, sizeof(host));
	memcpy(p2p.join_host_hash, hash, sizeof(hash));
	memcpy(p2p.join_token, token, sizeof(token));
	p2p.join_requested = 1;
	p2p.join_host_answered = 0;
	p2p.join_punch_failed = 0;
	return 1;
}

int p2p_join_failure(void)
{
	struct peer *peer;
	int failure = P2P_JOIN_NO_ANSWER;

	pthread_mutex_lock(&p2p_lock);
	peer = find_peer(p2p.join_host);
	if (peer && peer->connected)
		failure = 0;
	else if (p2p.join_host_answered || p2p.join_punch_failed)
		failure = P2P_JOIN_NO_CONNECTION;
	pthread_mutex_unlock(&p2p_lock);
	return failure;
}

int p2p_take_failed_joins(void)
{
	int count;

	pthread_mutex_lock(&p2p_lock);
	count = p2p.failed_joins;
	p2p.failed_joins = 0;
	pthread_mutex_unlock(&p2p_lock);
	return count;
}

#ifdef HALO_GAME_BROWSER
/* the game list's confirmed players (browser.c): the public address a peer
is heard from, for the game's address of it (its virtual address), 0 if
it is not a peer's; this machine's own, as the STUN servers see it */
unsigned long p2p_peer_public_address(unsigned long game_address)
{
	struct peer *peer;
	unsigned long result = 0;

	pthread_mutex_lock(&p2p_lock);
	peer = is_virtual_address(game_address) ? find_peer_by_address(game_address) : NULL;
	if (peer && peer->connected)
		result = peer->endpoint.address;
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

unsigned long p2p_public_address(void)
{
	unsigned long result = 0;
	int index;

	pthread_mutex_lock(&p2p_lock);
	if (public_active())
		result = p2p.public_address;
	for (index = 0; index < p2p.stun_count && !result; index++)
	{
		if (p2p.stun[index].has_mapped)
			result = p2p.stun[index].mapped.address;
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

#endif

/* (and a console's reports of the games it joins: port/console/reports) */
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_GAME_REPORTS)
/* a game is being joined, whichever way (a listed game, an invite, a direct
address, the local network, a server's change of game): the invite stays
only if the host is the invite's, its identifier the one p2p_identifier_from_hash
gives; any other join forgets it, so a report of the game never goes out
under another game's invite */
void p2p_joining_host(const unsigned char *identifier)
{
	unsigned char host[P2P_IDENTIFIER_SIZE];

	pthread_mutex_lock(&p2p_lock);
	p2p_identifier_from_hash(p2p.join_host_hash, host);
	if (memcmp(host, identifier, P2P_IDENTIFIER_SIZE))
	{
		memset(p2p.join_host_hash, 0, sizeof(p2p.join_host_hash));
		memset(p2p.join_token, 0, sizeof(p2p.join_token));
		p2p.join_public = 0;
	}
	pthread_mutex_unlock(&p2p_lock);
}

/* the code of the invite this machine last joined through (its host's key
hash and token, in hexadecimal), as a host's p2p_hosting_invite */
int p2p_joined_invite(char *text, int size)
{
	unsigned char code[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	static const unsigned char none[P2P_KEY_HASH_SIZE];
	int result;

	pthread_mutex_lock(&p2p_lock);
	/* (not while hosting: a game of its own has no joined invite) */
	result = !p2p.hosting && memcmp(p2p.join_host_hash, none, sizeof(none)) != 0 &&
		size > (int)sizeof(code) * 2;
	if (result)
	{
		memcpy(code, p2p.join_host_hash, P2P_KEY_HASH_SIZE);
		memcpy(code + P2P_KEY_HASH_SIZE, p2p.join_token, P2P_TOKEN_SIZE);
		p2p_hex(code, sizeof(code), text);
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

#endif
#ifdef HALO_GAME_BROWSER
int p2p_hosting_invite(char *text, int size)
{
	int result;

	pthread_mutex_lock(&p2p_lock);
	/* (none for a game with a password: its token is never shown, and its
	locked link is for players, not the game list) */
	result = p2p.running && p2p.hosting && p2p.has_token && !p2p.has_join_key;
	if (result)
		snprintf(text, (size_t)size, "%s", p2p.invite + strlen("halo://join/"));
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_hosting_listable_invite(char *text, int size)
{
	int result;

	pthread_mutex_lock(&p2p_lock);
	result = p2p.running && p2p.hosting && p2p.has_token && !p2p.has_join_key && p2p_lobby_hosting_open();
	if (result)
		snprintf(text, (size_t)size, "%s", p2p.invite + strlen("halo://join/"));
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

/* (network_game_globals.c's network_game_host_cheats_refused) whether this
copy hosts an internet game anyone may join: public, without a password, as
the game list lists it (whether or not network.list_hosted_games lists it
there) */
int p2p_hosting_public_game(void)
{
	int result;

	pthread_mutex_lock(&p2p_lock);
	result = p2p.running && p2p.hosting && p2p_lobby_hosting_open();
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_hosting_internet(void)
{
	int result;

	pthread_mutex_lock(&p2p_lock);
	result = !p2p.hosting_lan_only;
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

int p2p_hosting_has_password(void)
{
	int result;

	pthread_mutex_lock(&p2p_lock);
	result = p2p.has_join_key;
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

void p2p_hosting_invite_announced(const char *invite)
{
	pthread_mutex_lock(&p2p_lock);
	if (p2p.has_token && !strcmp(p2p.invite + strlen("halo://join/"), invite))
	{
		p2p.token_announced = 1;
		/* (made private, or given a password, while it was being announced) */
		if (!p2p_lobby_hosting_open())
			p2p_new_invite_if_listed();
	}
	pthread_mutex_unlock(&p2p_lock);
}

#endif
/* (p2p.h) */
const char *p2p_invite_log_text(const char *invite, char *text, int size)
{
	enum { SHOWN_DIGITS = 8 };
	const char *start = invite;
	const char *search;
	size_t kept;

#ifdef HALO_GAME_BROWSER
	if (browser_dedicated())
	{
		snprintf(text, (size_t)size, "%s", invite);
		return text;
	}
#endif
	/* (after "halo://join/" or "halo://key/", if there is one) */
	for (search = invite; *search; search++)
	{
		if (!strncmp(search, "://", 3))
		{
			const char *slash = strchr(search + 3, '/');

			start = slash ? slash + 1 : search + 3;
			break;
		}
	}
	kept = (size_t)(start - invite) + SHOWN_DIGITS;
	if (strlen(invite) <= kept)
		snprintf(text, (size_t)size, "%s", invite);
	else
		snprintf(text, (size_t)size, "%.*s... (the rest is left out of the log)", (int)kept, invite);
	return text;
}

static int join_invite_text(const char *text, int public)
{
	int result;

#ifdef HALO_GAME_BROWSER
	/* (a restored player key's link, not an invite: browser.c) */
	if (browser_key_link(text))
		return 1;
#ifndef HALO_CONSOLE_NO_GUIDE
	/* (a party's link: the Guide's party joins it, browser.c) */
	if (browser_party_link(text))
		return 1;
	/* (FIND GAME's link: the menus open it, browser.c) */
	if (browser_find_link(text))
		return 1;
#endif
	if (browser_dedicated())
	{
		platform_log("dedicated server: the invite is not joined");
		return 0;
	}
#endif
	if (!text || !*text)
		return 0;
	p2p_identifier();
	/* (off since the start, or turned off in the menus since) */
	if (!network_online_allowed())
	{
		platform_log("Internet play is off (network.online in config.toml): the invite is ignored");
		return 0;
	}
	if (!p2p.running)
	{
		snprintf(pending_startup_invite, sizeof(pending_startup_invite), "%s", text);
		pending_startup_public = public;
		{
			char shown[128];

			platform_log("Internet play: stashing invite for startup: %s",
				p2p_invite_log_text(text, shown, sizeof(shown)));
		}
		return 1;
	}
	pthread_mutex_lock(&p2p_lock);
	result = join_invite(text, public);
	pthread_mutex_unlock(&p2p_lock);
	return result > 0;
}

int p2p_join_invite(const char *text)
{
	return join_invite_text(text, 0);
}

int p2p_join_listed_invite(const char *text)
{
	return join_invite_text(text, 1);
}

#ifdef HALO_GAME_BROWSER
/* an invite link opened from outside the game (the command line it was
started with, a link handed over by a second copy, macOS's open event,
Android's join_link.txt, Discord's Join): held for the menus, which join it
through Online Games once the main menu is up, as a party's link is, so the
link starts the game and goes straight in (#994). In a game it is joined
as before, its host listed under System Link (invite_prompt.c,
p2p_take_link_join). Not held for a dedicated server or the probe, which
have no menus. Under a lock of its own: the p2p thread holds p2p_lock
while it hands a link over (handoff_readable, Discord's Join,
poll_invite_file), and the game thread takes the link. */
static pthread_mutex_t link_join_lock = PTHREAD_MUTEX_INITIALIZER;
static char link_join[256];
static int link_join_public;

static int hold_link_join(const char *text, int public)
{
	unsigned char hash[P2P_KEY_HASH_SIZE], token[P2P_TOKEN_SIZE];
	char shown[128];

	if (!text || browser_headless() ||
		p2p_parse_invite(text, hash, token, NULL) <= 0)
	{
		return 0;
	}
	pthread_mutex_lock(&link_join_lock);
	snprintf(link_join, sizeof(link_join), "%s", text);
	link_join_public = public;
	pthread_mutex_unlock(&link_join_lock);
	platform_log("Internet play: opened %s; it is joined once the menus are up",
		p2p_invite_log_text(text, shown, sizeof(shown)));
	return 1;
}

int p2p_take_link_join(char *text, int size, int *public)
{
	int result;

	pthread_mutex_lock(&link_join_lock);
	result = link_join[0] != 0 && size > (int)strlen(link_join);
	if (result)
	{
		snprintf(text, (size_t)size, "%s", link_join);
		*public = link_join_public;
		link_join[0] = 0;
	}
	pthread_mutex_unlock(&link_join_lock);
	return result;
}
#endif

void p2p_link_opened(const char *text, int public)
{
#ifdef HALO_GAME_BROWSER
	if (hold_link_join(text, public))
		return;
#endif
	join_invite_text(text, public);
}

void p2p_invite_received(const char *text, int public)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_GUIDE)
	/* (a party's link opened while the game runs: the Guide asks about it,
	browser.c; join_invite alone would drop it) */
	if (browser_party_link(text))
		return;
	/* (FIND GAME's: the menus open it with the playlist chosen) */
	if (browser_find_link(text))
		return;
#endif
#ifdef HALO_GAME_BROWSER
	if (hold_link_join(text, public))
		return;
#endif
	/* (an older version's is logged as such) */
	if (!join_invite(text, public))
		platform_log("Internet play: that is not an invite");
}

static void update_joining(void)
{
	char name[2 * P2P_IDENTIFIER_SIZE + 1];

	if (p2p.join_requested)
	{
		/* the offer carries the public address, if there is one */
		p2p.stun_started = 1;
		if (!stun_settled())
			return;
		p2p.join_requested = 0;
		p2p.joining = 1;
		p2p.join_time = p2p_now();
		p2p_hex(p2p.join_host, P2P_IDENTIFIER_SIZE, name);
		platform_log("Internet play: joining %s's game", name);
		p2p_signal_start();
		p2p_signal_join(p2p.join_host_hash, p2p.join_token);
	}
	else if (p2p.joining && elapsed(p2p.join_time, JOIN_TIMEOUT))
	{
		p2p.joining = 0;
		p2p_signal_stop_joining();
		platform_log(p2p.join_host_answered ? "Internet play: could not connect to the invite's host (a strict NAT "
			"on this side, the host's or both; UPnP or a forwarded UDP port on either router can help)" :
			"Internet play: no answer from the invite's host; it may have stopped hosting or quit");
	}
}

static int connected_player_count(void)
{
	int count = 0;
	int index;

	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
		count += p2p.peers[index].used && p2p.peers[index].connected && !p2p.peers[index].is_host;
	return count;
}

/* a new invite (a new token) */
static void make_invite(void)
{
	unsigned char bytes[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	char text[2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];

	p2p.has_token = 1;
	p2p.token_listed = 0;
	p2p.token_announced = 0;
	p2p_key_hash(p2p_public_key(), bytes);
	/* (a game with a password: a locked link, its door's, whose token only
	the password works out; the server browser's listing seals the token
	with the password too, p2p_lobby.c) */
	if (p2p.has_join_key)
	{
		unsigned char check[P2P_INVITE_CHECK_SIZE];

		posix_random_bytes(p2p.door, sizeof(p2p.door));
		p2p_locked_invite_token(p2p.join_key, p2p.door, p2p.token, check);
		p2p_locked_invite_text(bytes, p2p.door, check, p2p.invite);
		return;
	}
	posix_random_bytes(p2p.token, sizeof(p2p.token));
	memcpy(bytes + P2P_KEY_HASH_SIZE, p2p.token, P2P_TOKEN_SIZE);
	p2p_hex(bytes, sizeof(bytes), text);
	snprintf(p2p.invite, sizeof(p2p.invite), "halo://join/%s", text);
}

void p2p_new_invite_if_listed(void)
{
	if (!p2p.has_token || (!p2p.token_listed && !p2p.token_announced))
		return;
	make_invite();
	{
		char shown[128];

		platform_log("Internet play: a new invite, so that the one listed lets no one in (private, or a new password): %s",
			p2p_invite_log_text(p2p.invite, shown, sizeof(shown)));
	}
	if (p2p.hosting)
	{
		p2p_signal_host(p2p.token);
		memcpy(p2p.clipboard, p2p.invite, sizeof(p2p.clipboard));
		p2p.has_clipboard = 1;
	}
}

#ifdef HALO_GAME_BROWSER
void p2p_new_invite(void)
{
	pthread_mutex_lock(&p2p_lock);
	if (p2p.has_token)
	{
		make_invite();
		if (p2p.hosting)
		{
			p2p_signal_host(p2p.token);
			memcpy(p2p.clipboard, p2p.invite, sizeof(p2p.clipboard));
			p2p.has_clipboard = 1;
		}
		platform_log("Internet play: a new invite for the next match (the last one joins no more)");
	}
	pthread_mutex_unlock(&p2p_lock);
}
#endif

void p2p_new_invite_for_password(const unsigned char *join_key)
{
	p2p.has_join_key = join_key != NULL;
	if (join_key)
		memcpy(p2p.join_key, join_key, sizeof(p2p.join_key));
	else
		memset(p2p.join_key, 0, sizeof(p2p.join_key));
	/* (none made yet: hosting makes it, with the password) */
	if (!p2p.has_token)
		return;
	make_invite();
	{
		char shown[128];

		platform_log("Internet play: a new invite, since the password changed (the old link joins no more): %s",
			p2p_invite_log_text(p2p.invite, shown, sizeof(shown)));
	}
	if (p2p.hosting)
	{
		p2p_signal_host(p2p.token);
		memcpy(p2p.clipboard, p2p.invite, sizeof(p2p.clipboard));
		p2p.has_clipboard = 1;
	}
}

int p2p_locked_invite_waiting(void)
{
	int waiting;

	pthread_mutex_lock(&p2p_lock);
	waiting = p2p.locked_waiting;
	pthread_mutex_unlock(&p2p_lock);
	return waiting;
}

void p2p_locked_invite_cancel(void)
{
	pthread_mutex_lock(&p2p_lock);
	p2p.locked_waiting = 0;
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_locked_invite_unlock(const char *password)
{
	unsigned char hash[P2P_KEY_HASH_SIZE], door[P2P_TOKEN_SIZE], check[P2P_INVITE_CHECK_SIZE];
	unsigned char token[P2P_TOKEN_SIZE];
	unsigned char bytes[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	char text[12 + 2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];
	int opened;

	pthread_mutex_lock(&p2p_lock);
	opened = p2p.locked_waiting;
	memcpy(hash, p2p.locked_hash, sizeof(hash));
	memcpy(door, p2p.locked_door, sizeof(door));
	memcpy(check, p2p.locked_check, sizeof(check));
	pthread_mutex_unlock(&p2p_lock);
	/* (the key takes a while: not under the lock) */
	if (!opened || !p2p_locked_invite_open(password, hash, door, check, token))
	{
		platform_log("Internet play: that is not the game's password");
		return 0;
	}
	memcpy(bytes, hash, sizeof(hash));
	memcpy(bytes + P2P_KEY_HASH_SIZE, token, sizeof(token));
	memcpy(text, "halo://join/", 12);
	p2p_hex(bytes, sizeof(bytes), text + 12);
	pthread_mutex_lock(&p2p_lock);
	p2p.locked_waiting = 0;
	opened = join_invite(text, 0) > 0;
	pthread_mutex_unlock(&p2p_lock);
	memset(token, 0, sizeof(token));
	memset(bytes, 0, sizeof(bytes));
	memset(text, 0, sizeof(text));
	return opened;
}

/* the hosted game's players, as the game says; else the host and the
machines the tunnel reaches */
static void hosted_player_counts(int *count, int *maximum)
{
	*count = p2p.game_player_maximum > 0 ? p2p.game_player_count : connected_player_count() + 1;
	*maximum = p2p.game_player_maximum > 0 ? p2p.game_player_maximum : P2P_MAXIMUM_PEERS + 1;
}

static void update_hosting(void)
{
	int want = p2p.hosting_socket >= 0 && !p2p.hosting_lan_only;

	if (want && !p2p.hosting)
	{
		/* one invite for the whole run, so a link keeps working from game
		to game */
		if (!p2p.has_token)
			make_invite();
		p2p.hosting = 1;
		p2p.host_port_wanted = 1;
		p2p.stun_started = 1;
		p2p_signal_start();
		p2p_signal_host(p2p.token);
		{
			char shown[128];

			/* (whole in the menus, and on the clipboard with
			network.copy_to_clipboard) */
			platform_log("Internet play: hosting. Invite players with this link (it only works while this "
				"copy of the game runs): %s",
				p2p_invite_log_text(p2p.invite, shown, sizeof(shown)));
		}
		if (!p2p.invite_copied)
		{
			memcpy(p2p.clipboard, p2p.invite, sizeof(p2p.clipboard));
			p2p.has_clipboard = 1;
			p2p.invite_copied = 1;
		}
	}
	else if (!want && p2p.hosting)
	{
		p2p.hosting = 0;
		p2p_signal_stop_hosting();
	}
}

void p2p_set_hosting_allowed(int allowed)
{
	pthread_mutex_lock(&p2p_lock);
	p2p.hosting_lan_only = !allowed;
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_invite_link(char *link, int size)
{
	int hosting;

	pthread_mutex_lock(&p2p_lock);
	hosting = p2p.hosting && p2p.has_token;
	snprintf(link, (size_t)size, "%s", hosting ? p2p.invite : "");
	pthread_mutex_unlock(&p2p_lock);
	return hosting;
}

void p2p_set_game_player_counts(int count, int maximum)
{
	/* (only the game's server writes these: unchanged, it need not wait
	for the lock) */
	count = count < 0 ? 0 : count;
	maximum = maximum < 0 ? 0 : maximum;
	if (count == p2p.game_player_count && maximum == p2p.game_player_maximum)
		return;
	pthread_mutex_lock(&p2p_lock);
	p2p.game_player_count = count;
	p2p.game_player_maximum = maximum;
	pthread_mutex_unlock(&p2p_lock);
}

/* ---------- UPnP (posix_upnp.c): the router forwards a port here */

/* the router asked, on a thread of its own (it takes seconds) */
static void *upnp_thread(void *unused)
{
	unsigned short port, previous_port = 0;
	posix_ulong address = 0;
	unsigned short external_port = 0;
	char error[160] = "";
	/* (the last refusal said, under the lock: said once while the answer
	stays the same, as a server asks again each time it hosts and its log
	had the same line every game) */
	static char said[160];
	int forwarded;

	(void)unused;
	pthread_mutex_lock(&p2p_lock);
	port = p2p.tunnel_port;
	if (p2p.upnp_forwarded)
		previous_port = p2p.upnp_candidate.port;
	pthread_mutex_unlock(&p2p_lock);
	/* a renewal asks for the port the router gave before; if it gives
	another, the old forwarding goes */
	forwarded = posix_upnp_forward_udp(port, previous_port ? previous_port : port, &address, &external_port,
		error, sizeof(error));
	if (forwarded && previous_port && previous_port != external_port)
		posix_upnp_stop_forwarding_udp(previous_port);
	pthread_mutex_lock(&p2p_lock);
	p2p.upnp_working = 0;
	p2p.upnp_time = p2p_now();
	if (forwarded)
	{
		char text[LOG_ADDRESS_SIZE];

		if (!p2p.upnp_forwarded || p2p.upnp_candidate.address != address ||
			p2p.upnp_candidate.port != external_port)
		{
			platform_log("Internet play: the router forwards %s to this machine (UPnP)",
				log_address_ipv4(address, external_port, text, sizeof(text)));
		}
		p2p.upnp_forwarded = 1;
		p2p.upnp_status = _upnp_forwarded;
		said[0] = 0;
		p2p.upnp_candidate.address = address;
		p2p.upnp_candidate.port = external_port;
	}
	else if (!p2p.upnp_forwarded)
	{
		if (strcmp(said, error))
		{
			platform_log("Internet play: UPnP: %s", error);
			snprintf(said, sizeof(said), "%s", error);
		}
		p2p.upnp_status = strstr(error, "no UPnP router") ? _upnp_no_router : _upnp_refused;
	}
	pthread_mutex_unlock(&p2p_lock);
	return NULL;
}

/* quitting: a game listed in the server browser is taken out of it at once
(not when its listing lapses), as when it stops being hosted */
static void lobby_quit(void)
{
	pthread_mutex_lock(&p2p_lock);
	p2p_lobby_quit();
	pthread_mutex_unlock(&p2p_lock);
}

/* the game exits: the router forwards the port no longer (after a request
under way, which may forward one, if it ends soon) */
static void upnp_release(void)
{
	unsigned short external_port = 0;
	unsigned long start = p2p_now();

	pthread_mutex_lock(&p2p_lock);
	p2p.upnp_released = 1;
	while (p2p.upnp_working && !elapsed(start, UPNP_RELEASE_WAIT))
	{
		pthread_mutex_unlock(&p2p_lock);
		Sleep(50);
		pthread_mutex_lock(&p2p_lock);
	}
	/* (still under way: posix_upnp.c takes one caller at a time) */
	if (p2p.upnp_forwarded && !p2p.upnp_working)
	{
		external_port = p2p.upnp_candidate.port;
		p2p.upnp_forwarded = 0;
	}
	pthread_mutex_unlock(&p2p_lock);
	if (external_port)
		posix_upnp_stop_forwarding_udp(external_port);
}

/* whether a forwarded port would help: an internet game hosted (at once:
its port mapped before anyone joins, and the host's status says whether it
was), a player reaching this host, or a peer not reached in a while (every
copy of the game listens, and so has an invite, from its start: a copy that
hosts no game asks only when its invite is used) */
static int upnp_needed(void)
{
	int index;

	if (p2p.joining && elapsed(p2p.join_time, UPNP_JOIN_DELAY))
		return 1;
	/* a hosted internet game, or one in the server browser: at once (more
	joiners get through); after its port settled (update_host_port) */
	if ((p2p.hosting && !p2p.host_port_wanted) || p2p_lobby_listed())
		return 1;
	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
	{
		struct peer const *peer = &p2p.peers[index];

		if (peer->used && !peer->connected &&
			((p2p.hosting && !peer->is_host) || elapsed(peer->offered_time, UPNP_JOIN_DELAY)))
		{
			return 1;
		}
	}
	return 0;
}

static void update_upnp(void)
{
	static int allowed = -1;
	int ask;

	if (allowed < 0)
		allowed = config_boolean("network.allow_upnp") ? 1 : 0;
	if (!allowed || public_active() || p2p.upnp_working || p2p.upnp_released)
		return;
	if (p2p.upnp_forwarded)
		ask = elapsed(p2p.upnp_time, UPNP_RENEW_INTERVAL);
	else
		ask = upnp_needed() && (!p2p.upnp_asked || elapsed(p2p.upnp_time, UPNP_RETRY_INTERVAL));
	if (!ask)
		return;
	p2p.upnp_working = 1;
	p2p.upnp_asked = 1;
	if (!p2p.upnp_release_registered)
	{
		p2p.upnp_release_registered = 1;
		atexit(upnp_release);
	}
	if (thread_stop_create("internet play UPnP", upnp_thread, NULL) != 0)
	{
		p2p.upnp_working = 0;
		p2p.upnp_time = p2p_now();
		return;
	}
}

const char *p2p_take_clipboard_text(void)
{
	static char text[P2P_LOCKED_LINK_SIZE];
	const char *result = NULL;

	if (!p2p.running)
		return NULL;
	pthread_mutex_lock(&p2p_lock);
	if (p2p.has_clipboard)
	{
		memcpy(text, p2p.clipboard, sizeof(text));
		p2p.has_clipboard = 0;
		result = text;
	}
	pthread_mutex_unlock(&p2p_lock);
	return result;
}

/* ---------- the host's reachability (p2p.h) */

void p2p_check_network(void)
{
	pthread_mutex_lock(&p2p_lock);
	if (p2p.running)
	{
		p2p.stun_started = 1;
		p2p.host_port_wanted = 1;
	}
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_hosting_status(char *text, int size)
{
	unsigned short port;
	int mapped = 0, strict = 0, settled, upnp, upnp_allowed, fixed, no_upnp;
	int index;

	if (size <= 0)
		return 0;
	text[0] = 0;
	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	port = network_short(p2p.tunnel_port);
	for (index = 0; index < p2p.stun_count; index++)
	{
		int other;

		if (!p2p.stun[index].has_mapped)
			continue;
		mapped++;
		for (other = 0; other < index; other++)
		{
			if (p2p.stun[other].has_mapped && p2p.stun[other].mapped.port != p2p.stun[index].mapped.port)
				strict = 1;
		}
	}
	settled = p2p.stun_started && stun_settled();
	upnp = p2p.upnp_forwarded ? _upnp_forwarded : p2p.upnp_status;
	/* (a chosen port, or the default one hosting took: the same next run,
	so a router can forward it) */
	fixed = p2p.port_fixed;
	pthread_mutex_unlock(&p2p_lock);
	upnp_allowed = config_boolean("network.allow_upnp");
	if (public_active())
	{
		if (!settled)
			snprintf(text, (size_t)size, "Checking your network...");
		else if (p2p.public_address)
			snprintf(text, (size_t)size, "Players reach you at the address set in network.public_address.");
		else
			snprintf(text, (size_t)size, "Can't look up the address set in network.public_address.");
		return 1;
	}
	/* (UPnP failed, or there is none: the router needs the port forwarded
	by hand) */
	no_upnp = !upnp_allowed || upnp == _upnp_no_router || upnp == _upnp_refused;

	if (upnp == _upnp_forwarded)
	{
		snprintf(text, (size_t)size, "Reachable. Your router forwards the port with UPnP.");
		return 1;
	}
	if (strict)
	{
		/* (the advice for the port this run has: a random one changes each
		run, so forwarding it needs a fixed one first) */
		if (fixed)
		{
			snprintf(text, (size_t)size, "Friends on strict networks may not reach you. "
				"Forward UDP %u on your router to this computer%s.", port,
				upnp_allowed && upnp == _upnp_not_asked ? ", or turn on UPnP there" : "");
		}
		else
		{
			snprintf(text, (size_t)size, "Friends on strict networks may not reach you. Set a fixed PORT, "
				"then forward that UDP port on your router%s.", upnp_allowed && upnp == _upnp_not_asked ?
				", or turn on UPnP there" : "");
		}
		if (upnp == _upnp_no_router || upnp == _upnp_refused)
		{
			size_t length = strlen(text);

			snprintf(text + length, (size_t)size - length, upnp == _upnp_no_router ?
				" UPnP: no router found." : " UPnP: the router refused.");
		}
		return 1;
	}
	if (mapped >= 2 || (settled && mapped))
	{
		const char *reach = mapped >= 2 ? "Most players can reach you." : "Players can likely reach you.";

		if (no_upnp && fixed)
			snprintf(text, (size_t)size, "%s If friends can't join, forward UDP %u on your router to this computer.",
				reach, port);
		else if (mapped >= 2)
			snprintf(text, (size_t)size, "Most players can reach you on UDP port %u.", port);
		else
			snprintf(text, (size_t)size, "Players can likely reach you on UDP port %u.", port);
		return 1;
	}
	if (!settled)
	{
		snprintf(text, (size_t)size, "Checking your network...");
		return 1;
	}
	/* (none answered: nothing to say about the NAT) */
	if (no_upnp && fixed)
		snprintf(text, (size_t)size, "Can't check your network. If friends can't join, forward UDP %u on your "
			"router to this computer.", port);
	else
		snprintf(text, (size_t)size, "Can't check your network right now.");
	return 1;
}

int p2p_hosting_reach(struct p2p_reach *reach)
{
	int index;

	memset(reach, 0, sizeof(*reach));
	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	reach->port = network_short(p2p.tunnel_port);
	reach->port_fixed = p2p.port_fixed;
	for (index = 0; index < p2p.stun_count; index++)
	{
		int other;

		if (!p2p.stun[index].has_mapped)
			continue;
		reach->stun_answers++;
		for (other = 0; other < index; other++)
		{
			if (p2p.stun[other].has_mapped && p2p.stun[other].mapped.port != p2p.stun[index].mapped.port)
				reach->strict = 1;
		}
	}
	reach->settled = p2p.stun_started && stun_settled();
	/* (a public address set counts as an answer: players are sent there) */
	if (public_active() && p2p.public_address)
		reach->stun_answers = 1;
	switch (p2p.upnp_forwarded ? _upnp_forwarded : p2p.upnp_status)
	{
	case _upnp_forwarded: reach->upnp = P2P_UPNP_FORWARDED; break;
	case _upnp_no_router: reach->upnp = P2P_UPNP_NO_ROUTER; break;
	case _upnp_refused: reach->upnp = P2P_UPNP_REFUSED; break;
	default: reach->upnp = P2P_UPNP_NOT_ASKED; break;
	}
	pthread_mutex_unlock(&p2p_lock);
	reach->upnp_allowed = config_boolean("network.allow_upnp");
	return 1;
}

/* ---------- invites from elsewhere */

/* the first command line argument holding an invite (or an older
version's, which the copy that takes it says it cannot join) */
static int command_line_invite(char *text, int size)
{
	int index;

	for (index = 1; posix_command_line_argument(index, text, (posix_ulong)size); index++)
	{
		unsigned char hash[P2P_KEY_HASH_SIZE], token[P2P_TOKEN_SIZE];

		if (parse_invite(text, hash, token))
			return 1;
	}
	return 0;
}

#ifndef HALO_ANDROID
/* the first command line argument a copy of the game started for a link
hands over to the one running: an invite (command_line_invite), or a
party's link (halo://party/CODE, which the running copy's Guide asks about:
p2p_invite_received), or FIND GAME's (halo://find/<playlist>, which its
menus open) */
static int command_line_link(char *text, int size)
{
	int index;

	if (command_line_invite(text, size))
		return 1;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_GUIDE)
	for (index = 1; posix_command_line_argument(index, text, (posix_ulong)size); index++)
	{
		if (social_link_handed_over(text))
			return 1;
	}
#else
	(void)index;
#endif
	return 0;
}
#endif

/* the key of this user's copies of the game, from a secret only they can
read: another user's program may have the port, and must neither read the
invites nor pass its own */
static int handoff_key(unsigned char *key)
{
	unsigned char secret[P2P_SHA256_SIZE];

	if (!posix_user_secret(secret, sizeof(secret)))
		return 0;
	p2p_hmac_sha256(secret, sizeof(secret), "halo handoff", 12, key);
	return 1;
}

/* the answer to a handed over invite: that the copy that took it has the
key */
static void handoff_answer(const unsigned char *key, const unsigned char *message, unsigned char *answer)
{
	unsigned char digest[P2P_SHA256_SIZE];

	p2p_hmac_sha256(key, P2P_SHA256_SIZE, message, 12 + P2P_NONCE_SIZE, digest);
	memcpy(answer, digest, 16);
}

int p2p_hand_off_invite(void)
{
#ifdef HALO_ANDROID
	return 0;
#else
	char invite[256];
	unsigned char key[P2P_SHA256_SIZE];
	unsigned char message[12 + sizeof(invite) + P2P_SEAL_OVERHEAD];
	unsigned char answer[16];
	struct sockaddr_in to;
	int size;
	int socket;
	int attempt;
	int result = 0;

	if (!command_line_link(invite, sizeof(invite)) || !handoff_key(key))
		return 0;
	socket = open_socket(SOCK_DGRAM, network_long(0x7F000001), 0, NULL);
	if (socket < 0)
		return 0;
	memcpy(message, "halo-invite ", 12);
	size = 12 + p2p_seal(key, invite, (int)strlen(invite), message + 12);
	handoff_answer(key, message, answer);
	make_address(&to, network_long(0x7F000001), network_short(HANDOFF_PORT));
	for (attempt = 0; attempt < 3 && !result; attempt++)
	{
		int read[1] = { socket };
		int read_count = 1, write_count = 0, error_count = 0;
		unsigned char reply[32];

		posix_socket_sendto(socket, message, size, 0, &to, sizeof(to));
		if (posix_socket_select(read, &read_count, NULL, &write_count, NULL, &error_count, 0, 150000, 0) > 0 &&
			posix_socket_recv(socket, reply, sizeof(reply), 0) == (int)sizeof(answer) &&
			p2p_equal(reply, answer, sizeof(answer)))
		{
			result = 1;
		}
	}
	posix_socket_close(socket);
	if (result)
		platform_log("Internet play: passed the link to the copy of the game already running");
	return result;
#endif
}

static void handoff_readable(void)
{
	unsigned char message[12 + 256 + P2P_SEAL_OVERHEAD];
	char invite[257];
	unsigned char answer[16];
	struct sockaddr_in from;
	int from_length = sizeof(from);
	int size = posix_socket_recvfrom(p2p.handoff_socket, message, sizeof(message), 0, &from, &from_length);

	if (size < 12 + P2P_SEAL_OVERHEAD || from.sin_addr.s_addr != network_long(0x7F000001) ||
		memcmp(message, "halo-invite ", 12) || !p2p.has_handoff_key)
		return;
	size = p2p_open(p2p.handoff_key, message + 12, size - 12, (unsigned char *)invite);
	if (size < 0)
		return;
	invite[size] = 0;
	handoff_answer(p2p.handoff_key, message, answer);
	posix_socket_sendto(p2p.handoff_socket, answer, sizeof(answer), 0, &from, sizeof(from));
	p2p_invite_received(invite, 0);
}

/* (not on the Switch, which builds as Android too: there is no app to write
the file, and the Switch host has no renameat, so the look every second
fails and fills the log) */
#if defined(HALO_ANDROID) && !defined(HALO_SWITCH_CONSOLE)
/* the app's activity writes a link it was opened with here */
static void poll_invite_file(void)
{
	static unsigned long checked_time;
	char path[512];
	char taken[512];
	char text[256];
	FILE *file;
	size_t size;

	if (!elapsed(checked_time, 1000))
		return;
	checked_time = p2p_now();
	snprintf(path, sizeof(path), "%s/join_link.txt", platform_data_root());
	snprintf(taken, sizeof(taken), "%s/join_link.taken", platform_data_root());
	/* (taken first: a link the launcher writes while this reads is left for
	the next look, not removed unread) */
	if (rename(path, taken) != 0)
		return;
	file = fopen(taken, "rb");
	if (!file)
		return;
	size = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	remove(taken);
	text[size] = 0;
	p2p_invite_received(text, 0);
}
#endif

/* ---------- the thread */

/* ---------- pings before joining (p2p_probe.c; docs/delta/list.md) */

/* a probe is never a peer: the host keeps its id a few seconds and answers
its pings, and the game never hears of it. Addresses stay in memory: none is
logged */
static struct
{
	struct p2p_probe_host host;
	struct p2p_probe_prober prober;
	int prober_started;
	/* Online Games is open (p2p_probe_browse) */
	int browsing;
	int logged_answering;
	int logged_probing;
} probe;

static void probe_send(const struct p2p_probe_address *to, const unsigned char *packet)
{
	struct sockaddr_in address;

	make_address(&address, to->address, to->port);
	posix_socket_sendto(p2p.tunnel_socket, packet, P2P_PROBE_PACKET_SIZE, 0, &address, sizeof(address));
}

/* whether pings are allowed at all: the legacy table can turn them off */
static int probe_allowed(void)
{
	return !delta_capability_disabled(_delta_capability_ping);
}

static void probe_packet(const unsigned char *packet, int size, const struct sockaddr_in *from)
{
	unsigned char answer[P2P_PROBE_PACKET_SIZE];

	if (!probe_allowed())
		return;
	if (size == P2P_PROBE_PACKET_SIZE && packet[1] == P2P_PROBE_PING)
	{
		/* (to the PING's source only, the same size) */
		if (p2p.hosting && p2p_probe_host_packet(&probe.host, p2p_now(), packet, size, answer))
		{
			struct p2p_probe_address to;

			to.address = from->sin_addr.s_addr;
			to.port = from->sin_port;
			probe_send(&to, answer);
		}
	}
	else if (probe.prober_started)
	{
		p2p_probe_prober_packet(&probe.prober, p2p_now(), packet, size, from->sin_addr.s_addr, from->sin_port);
	}
}

int p2p_probe_request_heard(const unsigned char *message, int size, unsigned char *answer, unsigned char *reply)
{
	struct p2p_probe_address addresses[P2P_PROBE_MAXIMUM_ADDRESSES];
	struct p2p_candidate candidates[P2P_MAXIMUM_CANDIDATES];
	struct p2p_candidate prober[P2P_MAXIMUM_CANDIDATES];
	unsigned char text[P2P_PROBE_MAXIMUM_MESSAGE + 32];
	unsigned char id[P2P_PROBE_ID_SIZE];
	int count, index, answer_size, text_size;

	if (!probe_allowed() || !p2p.hosting || !p2p_probe_get_request(message, size, id, reply, addresses, &count))
		return 0;
	for (index = 0; index < count; index++)
	{
		struct p2p_candidate candidate;

		candidate.address = addresses[index].address;
		candidate.port = addresses[index].port;
		/* (the punch goes only where a datagram may: never to a multicast,
		reserved or broadcast address, nor port 0) */
		if (!candidate_usable(&candidate))
		{
			addresses[index--] = addresses[--count];
		}
	}
	if (!p2p_probe_host_request(&probe.host, p2p_now(), id, addresses, count))
		return 0;
	/* (the prober's addresses say whether it is on this network) */
	for (index = 0; index < count && index < P2P_MAXIMUM_CANDIDATES; index++)
	{
		prober[index].address = addresses[index].address;
		prober[index].port = addresses[index].port;
	}
	count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, prober, index);
	if (count > P2P_PROBE_MAXIMUM_ADDRESSES)
		count = P2P_PROBE_MAXIMUM_ADDRESSES;
	for (index = 0; index < count; index++)
	{
		addresses[index].address = candidates[index].address;
		addresses[index].port = candidates[index].port;
	}
	answer_size = p2p_probe_put_answer(answer, id, p2p_signing_key(), addresses, count);
	text_size = p2p_probe_signed_text(answer, answer_size, text);
	p2p_sign(text, text_size, answer + answer_size);
	if (!probe.logged_answering)
	{
		platform_log("Internet play: answering pings from Online Games (no slot is taken)");
		probe.logged_answering = 1;
	}
	return answer_size + P2P_PROBE_SIGNATURE_SIZE;
}

int p2p_probe_asking_tokens(unsigned char (*tokens)[P2P_TOKEN_SIZE], int maximum)
{
	int count = 0;
	int index;

	for (index = 0; index < P2P_PROBE_TARGETS && count < maximum; index++)
	{
		const struct p2p_probe_target *target = &probe.prober.targets[index];

		if (target->used && target->state == P2P_PROBE_ASKING)
			memcpy(tokens[count++], target->token, P2P_TOKEN_SIZE);
	}
	return count;
}

void p2p_probe_answer_heard(const unsigned char *token, const unsigned char *message, int size)
{
	struct p2p_probe_address addresses[P2P_PROBE_MAXIMUM_ADDRESSES];
	unsigned char text[P2P_PROBE_MAXIMUM_MESSAGE + 32];
	unsigned char key[P2P_PROBE_KEY_SIZE], x25519[P2P_KEY_SIZE], hash[P2P_KEY_HASH_SIZE];
	unsigned char id[P2P_PROBE_ID_SIZE];
	int count, signed_size, text_size, index;

	if (!p2p_probe_get_answer(message, size, id, key, addresses, &count, &signed_size))
		return;
	for (index = 0; index < P2P_PROBE_TARGETS; index++)
	{
		const struct p2p_probe_target *target = &probe.prober.targets[index];

		if (target->used && target->state == P2P_PROBE_ASKING && !memcmp(target->id, id, P2P_PROBE_ID_SIZE) &&
			!memcmp(target->token, token, P2P_TOKEN_SIZE))
		{
			break;
		}
	}
	if (index == P2P_PROBE_TARGETS)
		return;
	/* the invite's host: its key has the invite's hash, and signed this */
	if (!p2p_ed25519_to_x25519(key, x25519))
		return;
	p2p_key_hash(x25519, hash);
	if (memcmp(hash, probe.prober.targets[index].host_hash, P2P_KEY_HASH_SIZE))
		return;
	text_size = p2p_probe_signed_text(message, signed_size, text);
	if (!p2p_ed25519_verify(key, text, text_size, message + signed_size))
		return;
	for (index = 0; index < count; index++)
	{
		struct p2p_candidate candidate;

		candidate.address = addresses[index].address;
		candidate.port = addresses[index].port;
		if (!candidate_usable(&candidate))
			addresses[index--] = addresses[--count];
	}
	p2p_probe_prober_answer(&probe.prober, p2p_now(), id, addresses, count);
}

/* the p2p thread's pass: the host's punches, the prober's requests and
pings */
static void update_probes(void)
{
	unsigned char packets[2 * P2P_PROBE_MAXIMUM_ADDRESSES][P2P_PROBE_PACKET_SIZE];
	struct p2p_probe_address to[2 * P2P_PROBE_MAXIMUM_ADDRESSES];
	unsigned long now = p2p_now();
	int count, index, passes;

	if (!probe_allowed())
		return;
	if (p2p.hosting)
	{
		count = p2p_probe_host_due(&probe.host, now, packets, to, 2 * P2P_PROBE_MAXIMUM_ADDRESSES);
		/* (a host with a public address set answers the pings that reach
		it there only, as it does players) */
		for (index = 0; index < count && !public_active(); index++)
			probe_send(&to[index], packets[index]);
	}
	if (!probe.browsing)
		return;
	if (!probe.prober_started)
	{
		posix_random_bytes(probe.prober.reply, P2P_PROBE_ID_SIZE);
		probe.prober_started = 1;
	}
	/* (signalling, and this machine's public address for the host's
	punch, as joining has them) */
	p2p_signal_start();
	p2p.stun_started = 1;
	p2p_signal_probe_topic(probe.prober.reply);
	for (passes = 0; passes < P2P_PROBE_TARGETS; passes++)
	{
		unsigned char random[P2P_PROBE_ID_SIZE];
		struct p2p_probe_target *target;
		int action;

		posix_random_bytes(random, sizeof(random));
		target = p2p_probe_prober_next(&probe.prober, now, random, &action, packets, to,
			2 * P2P_PROBE_MAXIMUM_ADDRESSES, &count);
		if (!target)
			break;
		if (action == 1)
		{
			struct p2p_candidate candidates[P2P_MAXIMUM_CANDIDATES];
			struct p2p_probe_address addresses[P2P_PROBE_MAXIMUM_ADDRESSES];
			unsigned char message[P2P_PROBE_MAXIMUM_MESSAGE];
			/* (whether the host is on this network is not known yet) */
			int candidate_count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, NULL, 0);
			int size;

			if (candidate_count > P2P_PROBE_MAXIMUM_ADDRESSES)
				candidate_count = P2P_PROBE_MAXIMUM_ADDRESSES;
			for (index = 0; index < candidate_count; index++)
			{
				addresses[index].address = candidates[index].address;
				addresses[index].port = candidates[index].port;
			}
			size = p2p_probe_put_request(message, target->id, probe.prober.reply, addresses, candidate_count);
			p2p_signal_probe(target->host_hash, target->token, message, size);
			if (!probe.logged_probing)
			{
				platform_log("Internet play: pinging the listed games that answer pings");
				probe.logged_probing = 1;
			}
		}
		else
		{
			for (index = 0; index < count; index++)
				probe_send(&to[index], packets[index]);
		}
	}
}

int p2p_doorbell(const char *doorbell)
{
	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	p2p_signal_doorbell(doorbell);
	pthread_mutex_unlock(&p2p_lock);
	return 1;
}

int p2p_doorbell_rings(void)
{
	int rings;

	if (!p2p.running)
		return 0;
	pthread_mutex_lock(&p2p_lock);
	rings = p2p_signal_doorbell_rings();
	pthread_mutex_unlock(&p2p_lock);
	return rings;
}

void p2p_probe_browse(int on)
{
	pthread_mutex_lock(&p2p_lock);
	/* (the p2p thread probes: none while internet play is off) */
	probe.browsing = on && config_boolean("network.ping_games");
	if (!probe.browsing)
		p2p_signal_probe_topic(NULL);
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_probe_ping(const char *invite, int wanted)
{
	unsigned char hash[P2P_KEY_HASH_SIZE], token[P2P_TOKEN_SIZE];
	struct p2p_probe_target *target;
	int ping = -1;

	if (parse_invite(invite, hash, token) != 1)
		return -1;
	pthread_mutex_lock(&p2p_lock);
	target = p2p_probe_target(&probe.prober, p2p_now(), hash, token, wanted && probe.browsing);
	if (target && target->ping >= 0)
		ping = (int)target->ping;
	pthread_mutex_unlock(&p2p_lock);
	return ping;
}

/* ---------- the tunnel's port for hosting (p2p_host_port.h) */

#if defined(HALO_SERVER) || defined(P2P_JOINER_ONLY)
/* (the dedicated server keeps the port it started with; the original Xbox
does not host internet games) */
static void update_host_port(void)
{
	p2p.host_port_wanted = 0;
}
#else
static int open_host_port(unsigned short port, void *context)
{
	int *socket = context;

	*socket = open_socket(SOCK_DGRAM, 0, network_short(port), NULL);
	return *socket >= 0;
}

/* a host's tunnel moves to network.tunnel_port (the default 2302, or the
next free one; a chosen port alone), once it is wanted (Server Setup, or the
first hosted game) and nothing uses the tunnel: no peer, join or ping under
way, and no router forwarding its port. Its public address is then learned
again. A host that already has players keeps its port. */
static void update_host_port(void)
{
	unsigned short ports[P2P_HOST_PORT_TRIES];
	unsigned short bound = network_short(p2p.tunnel_port);
	long configured;
	int chosen, count, index, socket = -1, busy = 0;

	if (!p2p.host_port_wanted)
		return;
	configured = config_integer("network.tunnel_port");
	chosen = config_chosen("network.tunnel_port");
	count = p2p_host_ports(configured, chosen, ports);
	if (!count || p2p_host_port_kept(bound, ports, count))
	{
		p2p.host_port_wanted = 0;
		return;
	}
	for (index = 0; index < P2P_MAXIMUM_PEERS; index++)
		busy |= p2p.peers[index].used;
	if (busy && p2p.hosting)
	{
		platform_log("Internet play: hosting on UDP %u (players reached this copy there already)", bound);
		p2p.host_port_wanted = 0;
		return;
	}
	/* (until the tunnel is free: a game being left, a ping or a router's
	answer) */
	if (busy || p2p.joining || p2p.join_requested || probe.browsing || p2p.upnp_working)
		return;
	p2p.host_port_wanted = 0;
	if (p2p.upnp_forwarded)
	{
		platform_log("Internet play: hosting on UDP %u (the router forwards it already)", bound);
		return;
	}
	index = p2p_host_port_open(ports, count, open_host_port, &socket);
	if (index < 0)
	{
		if (count > 1)
			platform_log("Internet play: UDP %u to %u are in use (another program, or another copy of the game); "
				"hosting on UDP %u, a new port each run", ports[0], ports[count - 1], bound);
		else
			platform_log("Internet play: cannot open network.tunnel_port %u (%s); hosting on UDP %u", ports[0],
				port_refused_reason(open_socket_error), bound);
		return;
	}
	{
		int size = 1 << 20;

		posix_socket_setsockopt(socket, SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
		posix_socket_setsockopt(socket, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size));
	}
	close_socket(&p2p.tunnel_socket);
	p2p.tunnel_socket = socket;
	p2p.tunnel_port = network_short(ports[index]);
	p2p.port_fixed = 1;
	/* (the NAT maps the new port anew: learned again, and UPnP asked for it) */
	for (index = 0; index < p2p.stun_count; index++)
	{
		p2p.stun[index].has_mapped = 0;
		p2p.stun[index].attempts = 0;
		p2p.stun[index].sent_time = 0;
	}
	p2p.reported_symmetric = 0;
	p2p.upnp_asked = 0;
	p2p.upnp_status = _upnp_not_asked;
	if (ports[0] != network_short(p2p.tunnel_port))
		platform_log("Internet play: hosting on UDP %u (UDP %u is in use: another program, or another copy of the game)",
			network_short(p2p.tunnel_port), ports[0]);
	else
		platform_log("Internet play: hosting on UDP %u", ports[0]);
}
#endif

/* a player's share of the public game it joined (join_public) on Discord:
the host's invite, under the host's party, while the host is reached */
static void discord_share_joined(void)
{
	static const unsigned char none[P2P_KEY_HASH_SIZE];
	struct peer *peer = p2p.join_public && !p2p.hosting && memcmp(p2p.join_host_hash, none, sizeof(none)) ?
		find_peer(p2p.join_host) : NULL;
	unsigned char code[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	char text[2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];
	char party[2 * P2P_IDENTIFIER_SIZE + 1];

	if (!peer || !peer->connected || !peer->is_host)
	{
		p2p_discord_set_join(NULL, NULL, 0, 0);
		return;
	}
	memcpy(code, p2p.join_host_hash, P2P_KEY_HASH_SIZE);
	memcpy(code + P2P_KEY_HASH_SIZE, p2p.join_token, P2P_TOKEN_SIZE);
	p2p_hex(code, sizeof(code), text);
	p2p_hex(p2p.join_host, P2P_IDENTIFIER_SIZE, party);
	p2p_discord_set_join(text, party, 0, 0);
}

static void *p2p_thread(void *unused)
{
	enum
	{
		MAXIMUM_SOCKETS = 2 + MAXIMUM_PROXIES + MAXIMUM_LISTENERS + MAXIMUM_STREAMS + 16,
		/* what each socket waited for is (owners) */
		_owner_tunnel = 0,
		_owner_handoff,
		_owner_proxy,
		_owner_listener,
		_owner_stream,
		_owner_signal,
	};
	/* the sockets waited for, and those that are ready (the same order,
	which posix_socket_select keeps), and whose each is: its kind in the low
	byte, its index above */
	static int read[MAXIMUM_SOCKETS], write[MAXIMUM_SOCKETS];
	static int asked_read[MAXIMUM_SOCKETS], asked_write[MAXIMUM_SOCKETS];
	static int read_owners[MAXIMUM_SOCKETS], write_owners[MAXIMUM_SOCKETS];
	int offline, was_offline = 0;

	(void)unused;
	pthread_mutex_lock(&p2p_lock);
#ifndef HALO_ANDROID
	/* (here: it may wait for a program) */
	p2p_register_url_scheme("halo", "Chupathingy link");
#endif
	/* (until the game's end asks the platform layer's threads to stop,
	thread_stop.h: a pass at most LOOP_INTERVAL * 5 away) */
	while (!thread_stop_requested())
	{
		int read_count = 0, write_count = 0, error_count = 0;
		int asked_read_count, asked_write_count;
		/* KCP's clock needs a pass every LOOP_INTERVAL while it carries
		streams; otherwise the thread can sleep longer */
		int wait = LOOP_INTERVAL * 5;
		int index, asked;
		unsigned long waited;

		/* what to wait for */
		read_owners[read_count] = _owner_tunnel;
		read[read_count++] = p2p.tunnel_socket;
		if (p2p.handoff_socket >= 0)
		{
			read_owners[read_count] = _owner_handoff;
			read[read_count++] = p2p.handoff_socket;
		}
		for (index = 0; index < MAXIMUM_PROXIES; index++)
		{
			if (p2p.proxies[index].socket >= 0)
			{
				read_owners[read_count] = _owner_proxy | index << 8;
				read[read_count++] = p2p.proxies[index].socket;
			}
		}
		for (index = 0; index < MAXIMUM_LISTENERS; index++)
		{
			if (p2p.listeners[index].socket >= 0)
			{
				read_owners[read_count] = _owner_listener | index << 8;
				read[read_count++] = p2p.listeners[index].socket;
			}
		}
		for (index = 0; index < MAXIMUM_STREAMS; index++)
		{
			struct stream *stream = &p2p.streams[index];

			if (stream->used)
				wait = LOOP_INTERVAL;
			if (!stream->used || stream->socket < 0)
				continue;
			/* (not while the tunnel's window is full, which stream_readable
			waits out, or the wait would return at once) */
			if (stream->state == _stream_open_state && ikcp_waitsnd(stream->kcp) < STREAM_WINDOW)
			{
				read_owners[read_count] = _owner_stream | index << 8;
				read[read_count++] = stream->socket;
			}
			if (stream->state == _stream_connecting || stream->pending_size)
			{
				write_owners[write_count] = _owner_stream | index << 8;
				write[write_count++] = stream->socket;
			}
		}
		asked_read_count = read_count;
		asked_write_count = write_count;
		p2p_signal_select_sets(read, &read_count, write, &write_count,
			MAXIMUM_SOCKETS - (read_count > write_count ? read_count : write_count));
		for (index = asked_read_count; index < read_count; index++)
			read_owners[index] = _owner_signal;
		for (index = asked_write_count; index < write_count; index++)
			write_owners[index] = _owner_signal;
		asked_read_count = read_count;
		asked_write_count = write_count;
		memcpy(asked_read, read, sizeof(*read) * (size_t)read_count);
		memcpy(asked_write, write, sizeof(*write) * (size_t)write_count);

#ifdef P2P_SEND_FROM_THREAD
		/* (the game's datagrams queued meanwhile go out soon) */
		wait = LOOP_INTERVAL;
		send_queued_datagrams();
#endif
		pthread_mutex_unlock(&p2p_lock);
		waited = p2p_now();
		if (posix_socket_select(read, &read_count, write, &write_count, NULL, &error_count, 0,
			wait * 1000, 0) < 0)
		{
			read_count = write_count = 0;
		}
		pthread_mutex_lock(&p2p_lock);
		/* the wait lasted far longer than asked (the process was suspended
		or the machine slept): what the sockets report is stale */
		if (elapsed(waited, (unsigned long)wait + PEER_TIMEOUT))
		{
			network_resumed(p2p_now() - waited);
			read_count = write_count = 0;
		}
#ifdef P2P_SEND_FROM_THREAD
		send_queued_datagrams();
#endif

		/* what is ready (the lists now hold only ready sockets, in the order
		asked, so each one's owner is found going along both); a socket
		closed meanwhile is not its owner's any more */
		for (index = 0, asked = 0; index < read_count; index++)
		{
			int socket = read[index];
			int owner, entry;

			while (asked < asked_read_count && asked_read[asked] != socket)
				asked++;
			if (asked == asked_read_count)
				break;
			owner = read_owners[asked++];
			entry = owner >> 8;
			switch (owner & 255)
			{
			case _owner_tunnel:
				tunnel_readable();
				break;
			case _owner_handoff:
				if (socket == p2p.handoff_socket)
					handoff_readable();
				break;
			case _owner_proxy:
				if (p2p.proxies[entry].socket == socket)
					proxy_readable(&p2p.proxies[entry]);
				break;
			case _owner_listener:
				if (p2p.listeners[entry].socket == socket)
					listener_readable(&p2p.listeners[entry]);
				break;
			case _owner_stream:
				if (p2p.streams[entry].used && p2p.streams[entry].socket == socket)
					stream_readable(&p2p.streams[entry]);
				break;
			}
		}
		for (index = 0, asked = 0; index < write_count; index++)
		{
			int socket = write[index];
			int entry;

			while (asked < asked_write_count && asked_write[asked] != socket)
				asked++;
			if (asked == asked_write_count)
				break;
			entry = write_owners[asked] >> 8;
			if ((write_owners[asked++] & 255) == _owner_stream && p2p.streams[entry].used &&
				p2p.streams[entry].socket == socket)
			{
				stream_writeable(&p2p.streams[entry]);
			}
		}
		/* a connection to the game that failed is in neither list */
		for (index = 0; index < MAXIMUM_STREAMS; index++)
		{
			struct stream *stream = &p2p.streams[index];

			if (stream->used && stream->state == _stream_connecting && elapsed(stream->created_time, 5000))
				stream_local_closed(stream);
		}
		/* (internet play turned off since, network_gate.h: the brokers let
		go, and no address looked up, no STUN, no probes and no UPnP from
		here on; a game already joined or hosted keeps its players until it
		ends) */
		offline = !network_online_allowed();
		if (offline != was_offline)
		{
			platform_log(offline ? "Internet play: turned off; no connections to the internet from now on" :
				"Internet play: turned on again");
			was_offline = offline;
		}
		p2p_signal_offline(offline);
		p2p_signal_update(read, read_count, write, write_count);

		for (index = 0; index < MAXIMUM_STREAMS; index++)
		{
			if (p2p.streams[index].used)
				stream_update(&p2p.streams[index]);
		}
		update_peers();
		expire_proxies();
		update_hosting();
		update_host_port();
		if (!offline)
		{
			stun_update();
			public_update();
		}
		/* the server browser (p2p_lobby.c): signalling while browsing too */
		if (p2p_lobby_browsing() && !offline)
			p2p_signal_start();
		{
			int count, maximum;

			hosted_player_counts(&count, &maximum);
			p2p_lobby_update(p2p.hosting && p2p.has_token ? p2p.token : NULL, count, maximum);
			if (p2p_lobby_listed())
			{
				p2p.token_listed = 1;
				if (!p2p.lobby_quit_registered)
				{
					p2p.lobby_quit_registered = 1;
					atexit(lobby_quit);
				}
			}
		}
		update_joining();
		if (!offline)
		{
			update_probes();
			update_upnp();
		}
		/* (a public game's invite is in everyone's server browser already:
		its join secret on Discord; a password game's never) */
		{
			int count = 0, maximum = 0;
			int joinable = p2p.hosting && p2p.has_token && !p2p.has_join_key && p2p_lobby_open();

			if (joinable)
			{
				hosted_player_counts(&count, &maximum);
				p2p_discord_set_join(p2p.invite + strlen("halo://join/"), NULL, count, maximum);
			}
			else
				discord_share_joined();
		}
		p2p_discord_update();
#if defined(HALO_ANDROID) && !defined(HALO_SWITCH_CONSOLE)
		poll_invite_file();
#endif
	}
	pthread_mutex_unlock(&p2p_lock);
	return NULL;
}

/* the tunnel's socket, on port (0: one the system picks). A chosen port
that can't be opened (a port under 1024, which Linux keeps for
administrators, or one another program uses) is said in the log, and the
tunnel takes a port the system picks, so internet play stays on; -1 only if
that fails too */
static int open_tunnel_socket(long port)
{
	int socket = open_socket(SOCK_DGRAM, 0, network_short((unsigned short)port), &p2p.tunnel_port);

	if (socket >= 0 || !port)
		return socket;
	platform_log("Internet play: cannot open network.tunnel_port %ld (%s); using a port the system picks",
		port, port_refused_reason(open_socket_error));
	socket = open_socket(SOCK_DGRAM, 0, 0, &p2p.tunnel_port);
	if (socket >= 0)
	{
		/* (a new port each run: not one to forward) */
		p2p.port_fixed = 0;
		platform_log("Internet play: on UDP %u for this run", network_short(p2p.tunnel_port));
	}
	return socket;
}

void p2p_initialize(unsigned long local_address)
{
	char invite[256];
	long tunnel_port = config_integer("network.tunnel_port");
	int chosen = config_chosen("network.tunnel_port");
	int index;

	if (!p2p.running)
	{
		p2p.tunnel_socket = -1;
		p2p.handoff_socket = -1;
		p2p.hosting_socket = -1;
	}
	p2p_identifier();
	if (p2p.running || !config_boolean("network.online"))
		return;
	if (tunnel_port < 0 || tunnel_port > 65535)
	{
		platform_log("Internet play: network.tunnel_port %ld is not a port (0 to 65535); the game selects one",
			tunnel_port);
		tunnel_port = 0;
	}
	/* (a chosen port from the start; the default is a host's only, and
	update_host_port moves to it) */
	tunnel_port = p2p_start_port(tunnel_port, chosen);
	p2p.port_fixed = tunnel_port > 0;
	for (index = 0; index < MAXIMUM_PROXIES; index++)
		p2p.proxies[index].socket = -1;
	for (index = 0; index < MAXIMUM_LISTENERS; index++)
		p2p.listeners[index].socket = -1;
	for (index = 0; index < MAXIMUM_STREAMS; index++)
		p2p.streams[index].socket = -1;
	p2p.local_address = local_address;
	p2p.tunnel_socket = open_tunnel_socket(tunnel_port);
	if (p2p.tunnel_socket < 0)
	{
		platform_log("Internet play: cannot open its socket (%s); it is off",
			port_refused_reason(open_socket_error));
		return;
	}
	{
		/* all of a host's traffic, up to a 128-machine game's, goes through
		this one socket: buffers as large as the game's own sockets' (at
		least 1 MB, transport_endpoint_winsock.c) */
#ifndef P2P_JOINER_ONLY
		int size = 1 << 20;
#else
		/* (the console's, 32 KB: it only joins one host's game of 16
		players, and XNet's buffers are the console's memory) */
		int size = 32 * 1024;
#endif

		posix_socket_setsockopt(p2p.tunnel_socket, SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
		posix_socket_setsockopt(p2p.tunnel_socket, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size));
	}
#ifndef HALO_ANDROID
	/* the first copy of the game takes the invites later ones are opened
	with */
	p2p.has_handoff_key = handoff_key(p2p.handoff_key);
	if (p2p.has_handoff_key)
		p2p.handoff_socket = open_socket(SOCK_DGRAM, network_long(0x7F000001), network_short(HANDOFF_PORT), NULL);
#endif
	stun_setup();
	if (thread_stop_create("internet play", p2p_thread, NULL) != 0)
	{
		close_socket(&p2p.tunnel_socket);
		close_socket(&p2p.handoff_socket);
		return;
	}
	p2p.running = 1;
	if (pending_startup_invite[0])
	{
		char shown[128];

		platform_log("Internet play: applying stashed startup invite: %s",
			p2p_invite_log_text(pending_startup_invite, shown, sizeof(shown)));
		pthread_mutex_lock(&p2p_lock);
		join_invite(pending_startup_invite, pending_startup_public);
		pthread_mutex_unlock(&p2p_lock);
		pending_startup_invite[0] = '\0';
		pending_startup_public = 0;
	}
	else if (command_line_invite(invite, sizeof(invite)))
		p2p_link_opened(invite, 0);
	/* (a listed game of another title, this copy started in its mode to
	join it: launcher.c's launcher_switch_title) */
	else if (getenv("HALO_TITLE_JOIN") && getenv("HALO_TITLE_JOIN")[0] &&
		strlen(getenv("HALO_TITLE_JOIN")) < sizeof(invite))
	{
		snprintf(invite, sizeof(invite), "%s", getenv("HALO_TITLE_JOIN"));
#ifdef _WIN32
		_putenv_s("HALO_TITLE_JOIN", "");
#else
		unsetenv("HALO_TITLE_JOIN");
#endif
		p2p_link_opened(invite, 1);
#ifdef HALO_HALO2
		/* (Halo 2 mode's menu: this join taken as its own, h2_menu.c) */
		{
			void h2_menu_join_from_outside(int system_link);
			unsigned char halo3_mode_active(void);

			if (!halo3_mode_active())
				h2_menu_join_from_outside(0);
		}
#endif
	}
}
