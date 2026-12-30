/*
P2P_INTERNAL.H

Shared internals of internet play (p2p.c, p2p_signal.c, p2p_crypto.c,
p2p_discord.c; see p2p.c for the design).
*/

#ifndef __HALO_LINUX_P2P_INTERNAL_H
#define __HALO_LINUX_P2P_INTERNAL_H

#include "p2p.h"

#include <pthread.h>

enum
{
	/* a machine's identifier: from the hash of its public key (which is new
	each run), and also its XNADDR's abEnet */
	P2P_IDENTIFIER_SIZE = 6,
	/* what an invite holds of the host's public key: the first bytes of its
	SHA-256 (of which the identifier is the first 6), so that no other key
	can be found to pass for it */
	P2P_KEY_HASH_SIZE = 16,
	/* an invite's secret */
	P2P_TOKEN_SIZE = 16,
	/* the addresses a machine offers to be reached at */
	P2P_MAXIMUM_CANDIDATES = 4,
	/* an invite link's text: "halo://join/", the host's key hash and the
	token in hexadecimal, and a terminator */
	P2P_LINK_SIZE = 12 + 2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1,
	/* a game with a password's invite (p2p_locked_invite_text): "halo://join/p",
	the host's key hash, the invite's door (P2P_TOKEN_SIZE random bytes) and a
	check of the password (P2P_INVITE_CHECK_SIZE bytes) in hexadecimal, and a
	terminator. Its token, the one the host listens with, is worked out from
	the door and the password (p2p_locked_invite_token): the link alone joins
	nothing */
	P2P_INVITE_CHECK_SIZE = 4,
	P2P_LOCKED_LINK_SIZE = 13 + 2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE + P2P_INVITE_CHECK_SIZE) + 1,
	/* the most machines one tunnels to: a host and the rest of a system
	link game's 128 machines (include/halo_port_limits.h); the console's
	build holds its own players (HALO_CONSOLE_PLAYERS, 16 for a stock Xbox)
	less itself, and turns the others away */
#ifdef HALO_CONSOLE_PLAYERS
	P2P_MAXIMUM_PEERS = HALO_CONSOLE_PLAYERS - 1,
#else
	P2P_MAXIMUM_PEERS = 127,
#endif
};

typedef char p2p_listing_invite_size_assert[P2P_LISTING_INVITE_SIZE == P2P_LINK_SIZE ? 1 : -1];

/* the prefix of a public game's slot (a key hash in hex follows), and the
topic of queries (p2p_lobby.c) */
#define P2P_LOBBY_SLOT_PREFIX "hceu/3/lobby/s/"
#define P2P_LOBBY_QUERY_TOPIC "hceu/3/lobby/q"

/* internet play's state (p2p.c), which the game's threads and the p2p
thread share */
extern pthread_mutex_t p2p_lock;

struct p2p_candidate
{
	/* network byte order */
	unsigned long address;
	unsigned short port;
};

/* ---------- p2p.c: what the signalling side calls back */

/* the milliseconds of a monotonic clock */
unsigned long p2p_now(void);
/* looks up a host name (posix_resolve_ipv4), letting go of the p2p lock
while it waits; the p2p thread's */
unsigned long p2p_resolve(const char *host);
/* registers this executable for links of scheme (posix_register_url_scheme),
unless it is an automated run (debug.exit_after, a hidden window, no
renderer), which must not take the links over. The p2p thread's: it lets
go of the p2p lock while it may wait for a program */
void p2p_register_url_scheme(const char *scheme, const char *description);
/* formats bytes as lower-case hexadecimal (text holds 2 * size + 1) */
void p2p_hex(const unsigned char *bytes, int size, char *text);
/* the addresses this machine can be reached at, for a peer that gave the
addresses peer (peer_count of them; none if it gave none yet): its home
network's only for a peer behind the same public address; returns their
count */
int p2p_local_candidates(struct p2p_candidate *candidates, int maximum_count, const struct p2p_candidate *peer,
	int peer_count);
/* this run's X25519 public key (P2P_KEY_SIZE bytes), whose hash the
identifier is (p2p_identifier) */
const unsigned char *p2p_public_key(void);
/* this run's Ed25519 public key (the X25519 one's, p2p_ed25519_to_x25519),
and a signature with it */
const unsigned char *p2p_signing_key(void);
void p2p_sign(const void *message, int size, unsigned char *signature);
/* the identifier of the machine with this public key */
void p2p_identifier_for(const unsigned char *public_key, unsigned char *identifier);
/* the hash of a public key an invite holds (P2P_KEY_HASH_SIZE bytes), and
the identifier of the machine whose key has that hash */
void p2p_key_hash(const unsigned char *public_key, unsigned char *hash);
void p2p_identifier_from_hash(const unsigned char *hash, unsigned char *identifier);
/* the X25519 secret this machine shares with the one with that public key;
0 if the key is unusable (one giving a known secret). The p2p thread's: it
lets go of the p2p lock while it works it out */
int p2p_shared_secret(const unsigned char *public_key, unsigned char *shared);
/* a joiner (on the host) or the host (on a joiner) offered its addresses
through signalling, with the secret of a session (P2P_SHA256_SIZE bytes) its
tunnel's keys come from; the tunnel starts reaching it. Returns 0 if it was
turned away: another session with that machine lives (it must lapse first),
this one has ended, or there is no room */
int p2p_peer_offered(const unsigned char *identifier, const unsigned char *secret,
	const struct p2p_candidate *candidates, int count, int is_host);
/* whether p2p_peer_offered would turn a new session with that machine away
now (it is this machine, a session with it lives, there is no room, or, as
a host, too many players are being reached): checked before its secret is
worked out */
int p2p_peer_turned_away(const unsigned char *identifier, int is_host);
/* ... more addresses of a machine whose session (that secret's) lives: 0 if
none does (a session that has ended is never taken up again: its keys'
packet numbers would start again) */
int p2p_peer_reoffered(const unsigned char *identifier, const unsigned char *secret,
	const struct p2p_candidate *candidates, int count);
/* an invite that arrived on the p2p thread (from Discord, or another copy
of the game); public: a public game's (Discord's Join), which a player in
it shares on Discord too */
void p2p_invite_received(const char *text, int public);
/* a new invite (token) for the game hosted, if its invite was listed in the
server browser or on the game list (going private, or a password: those who
saw it must not get in); under p2p_lock */
void p2p_new_invite_if_listed(void);
/* the hosted game's password changed (p2p_set_hosting_password): its
invite key (p2p_join_password_key; NULL: no password). A new invite at once,
listed or not: one that was shared before may not join any more; under
p2p_lock */
void p2p_new_invite_for_password(const unsigned char *join_key);

/* ---------- p2p.c: pings before joining (p2p_probe.c), under p2p_lock */

/* a PROBE the host heard on its topic, opened: its answer (signed; the
caller seals it) into answer, which holds P2P_PROBE_MAXIMUM_MESSAGE bytes,
and the prober's reply id (P2P_PROBE_ID_SIZE bytes); returns the answer's
size, 0 for none (not hosting, over the budget, a resend not due) */
int p2p_probe_request_heard(const unsigned char *message, int size, unsigned char *answer, unsigned char *reply);
/* the tokens of the probes waiting for an answer (whose keys may open
one); returns their count */
int p2p_probe_asking_tokens(unsigned char (*tokens)[P2P_TOKEN_SIZE], int maximum);
/* a PROBE_ANSWER opened with the key of that token */
void p2p_probe_answer_heard(const unsigned char *token, const unsigned char *message, int size);

/* ---------- p2p_signal.c: signalling through public MQTT brokers */

/* connects to the brokers, if not already; called from the p2p thread */
void p2p_signal_start(void);
/* internet play turned off (network.online, network_gate.h): every broker's
connection closed and none made, until it is turned on again */
void p2p_signal_offline(int offline);
/* adds the signalling sockets to the p2p thread's select lists */
void p2p_signal_select_sets(int *read, int *read_count, int *write, int *write_count, int maximum_count);
/* services the sockets and timers; called from the p2p thread each pass */
void p2p_signal_update(const int *read, int read_count, const int *write, int write_count);
/* hosting: listen for joiners who hold this token */
void p2p_signal_host(const unsigned char *token);
void p2p_signal_stop_hosting(void);
/* joining: ask the host whose public key has this hash (p2p_key_hash),
holding this token, until it answers (or p2p_signal_stop_joining); each call
asks anew, with a new nonce (as after the session with the host ended
before the tunnel reached it: the host makes one session of a request) */
void p2p_signal_join(const unsigned char *host_hash, const unsigned char *token);
void p2p_signal_stop_joining(void);
/* a PROBE to the host whose key has this hash, of the invite with this
token: sealed and published once on every broker (p2p_probe.c resends) */
void p2p_signal_probe(const unsigned char *host_hash, const unsigned char *token, const unsigned char *message,
	int size);
/* the prober's reply topic (hceu/3/ and the reply id in hex) listened on;
NULL for none */
void p2p_signal_probe_topic(const unsigned char *reply);
/* Delta's doorbell (32 of 0-9 and a-f; NULL or "" for none): listened for
on our brokers, as their user name, starting signalling with only them if
it was not started */
void p2p_signal_doorbell(const char *doorbell);
/* the rings heard since the last call */
int p2p_signal_doorbell_rings(void);
/* every broker's connection made anew at once: after the p2p thread was
stopped (the process was suspended, or the machine slept), the old ones
may carry nothing, and would be noticed only at their silence timeout */
void p2p_signal_reconnect(void);
/* the server browser's topics: the own slot and the queries (a listed
game), and every slot (browsing) */
void p2p_signal_lobby_topics(int listed, int browsing);
/* publishes a listing to the own slot on every broker, retained, and again
on each broker that connects later; closing: a tombstone, after which the
slot is cleared and nothing is published again */
void p2p_signal_lobby_publish(const unsigned char *listing, int size, int closing);
/* asks the hosts to publish again */
void p2p_signal_lobby_query(void);
/* the game is quitting: the tombstone published (p2p_signal_lobby_publish)
and the slot cleared on every ready broker now, whatever their buckets, and
the connections closed cleanly */
void p2p_signal_lobby_quit(void);

/* ---------- p2p_crypto.c */

enum
{
	P2P_SHA256_SIZE = 32,
	/* an X25519 secret or public key, and a shared secret */
	P2P_KEY_SIZE = 32,
	/* ChaCha20-Poly1305's nonce and tag */
	P2P_NONCE_SIZE = 12,
	P2P_TAG_SIZE = 16,
	/* what p2p_seal adds: a random nonce and the tag */
	P2P_SEAL_OVERHEAD = P2P_NONCE_SIZE + P2P_TAG_SIZE,
};

void p2p_sha256(const void *data, int size, unsigned char *digest);
void p2p_hmac_sha256(const unsigned char *key, int key_size, const void *data, int size, unsigned char *digest);
/* ChaCha20-Poly1305: encrypts plaintext with a 32-byte key and a nonce used
with that key once, and authenticates it and the additional data, into
sealed (size + P2P_TAG_SIZE bytes); returns the sealed size */
int p2p_aead_seal(const unsigned char *key, const unsigned char *nonce, const void *additional,
	int additional_size, const void *plaintext, int size, unsigned char *sealed);
/* the reverse: the plaintext size, or -1 if sealed (or the additional data)
was not made so or was altered */
int p2p_aead_open(const unsigned char *key, const unsigned char *nonce, const void *additional,
	int additional_size, const unsigned char *sealed, int size, unsigned char *plaintext);
/* the same with a random nonce ahead of the ciphertext (size +
P2P_SEAL_OVERHEAD bytes) and no additional data */
int p2p_seal(const unsigned char *key, const void *plaintext, int size, unsigned char *sealed);
int p2p_open(const unsigned char *key, const unsigned char *sealed, int size, unsigned char *plaintext);
/* whether two byte strings are the same, compared in constant time */
int p2p_equal(const void *first, const void *second, int size);
/* X25519: scalar times point (NULL: the base point, which gives the public
key of the secret key scalar) */
void p2p_x25519(unsigned char *result, const unsigned char *scalar, const unsigned char *point);

enum
{
	/* an Ed25519 seed (a run's key comes from one) and signature */
	P2P_SEED_SIZE = 32,
	P2P_SIGNATURE_SIZE = 64,
	P2P_SHA512_SIZE = 64,
};

/* Ed25519 (with SHA-512): a seed's public key (P2P_KEY_SIZE bytes) and,
unless NULL, its X25519 secret key (the scalar it signs with, whose X25519
public key is p2p_ed25519_to_x25519 of the Ed25519 one) */
void p2p_ed25519_public(const unsigned char *seed, unsigned char *public_key, unsigned char *x25519_secret);
void p2p_ed25519_sign(const unsigned char *seed, const unsigned char *public_key, const void *message, int size,
	unsigned char *signature);
/* whether the signature is the key's, of the message (never for a key of
small order, which anyone can sign for) */
int p2p_ed25519_verify(const unsigned char *public_key, const void *message, int size,
	const unsigned char *signature);
/* the X25519 public key of an Ed25519 one; 0 if it has a small order */
int p2p_ed25519_to_x25519(const unsigned char *public_key, unsigned char *x25519_public);

enum
{
	/* a password-protected listing's token, sealed (p2p_seal_token): its
	nonce (24), its tag (16), then the token sealed */
	P2P_PASSWORD_KEY_SIZE = 32,
	P2P_SEALED_TOKEN_SIZE = 24 + 16 + 16,
};

/* the key of a password (Argon2id: P2P_PASSWORD_KEY_SIZE bytes), for the
host whose Ed25519 key salt is (P2P_KEY_SIZE bytes): it takes a few
milliseconds, so that guessing passwords at a listing takes long */
void p2p_password_key(const char *password, const unsigned char *salt, unsigned char *key);
/* a token (P2P_TOKEN_SIZE bytes) sealed with a password's key, bound to the
host's Ed25519 key (P2P_SEALED_TOKEN_SIZE bytes); and opened: 0 if the key
is not the one it was sealed with (a wrong password), or it was altered */
void p2p_seal_token(const unsigned char *key, const unsigned char *signing_key, const unsigned char *token,
	unsigned char *sealed);
int p2p_unseal_token(const unsigned char *key, const unsigned char *signing_key, const unsigned char *sealed,
	unsigned char *token);

/* ---------- invites to a game with a password (p2p.c)

A host with a password never shows its token: its invite link holds a door
instead, and the token is the door keyed with the password's key, which
only who knows the password can work out. Those who read the token out of
the server browser's listing with the password (p2p_listing_unlock, OpenCE's
browsers too) join with the same token. */

/* the key of a password for invites of the host whose key has this hash
(Argon2id, as p2p_password_key, salted with the hash): a few milliseconds */
void p2p_join_password_key(const char *password, const unsigned char *key_hash, unsigned char *key);
/* the token (P2P_TOKEN_SIZE bytes) and the check (P2P_INVITE_CHECK_SIZE) of a
door, with a password's key */
void p2p_locked_invite_token(const unsigned char *key, const unsigned char *door, unsigned char *token,
	unsigned char *check);
/* the token of a locked invite, if the password is its own (its check
matches): 0 if not. It takes a few milliseconds */
int p2p_locked_invite_open(const char *password, const unsigned char *key_hash, const unsigned char *door,
	const unsigned char *check, unsigned char *token);
/* a locked invite's link (P2P_LOCKED_LINK_SIZE bytes) */
void p2p_locked_invite_text(const unsigned char *key_hash, const unsigned char *door, const unsigned char *check,
	char *text);
/* the invite in text (a link, or a bare code; other words may be around a
link): 1 an invite (its host's key hash and token), 2 a locked one (its
host's key hash, its door in token, and its check), -1 an older version's
(which this one cannot join), 0 none */
int p2p_parse_invite(const char *text, unsigned char *host_hash, unsigned char *token, unsigned char *check);

/* ---------- p2p_lobby.c: public games' listings */

/* the p2p thread's pass: the token of the game hosted for the internet
(NULL if none) and its player counts */
void p2p_lobby_update(const unsigned char *token, int player_count, int maximum_player_count);
/* whether the game hosted is listed now, and whether the browser is open */
int p2p_lobby_listed(void);
/* ... listed with no password: anyone can join it by its invite */
int p2p_lobby_open(void);
/* whether the game hosted is public and has no password, so its invite may
be shown to anyone (under p2p_lock) */
int p2p_lobby_hosting_open(void);
int p2p_lobby_browsing(void);
/* a message on a slot (its key hash in hex) through a broker; retained: the
slot's retained copy, sent on subscribing */
void p2p_lobby_slot_heard(const char *hash_text, const unsigned char *payload, int size, int retained);
/* a query was heard */
void p2p_lobby_query_heard(void);
/* the game is quitting: a listed game's tombstone, and its slot cleared,
written to the brokers at once; under p2p_lock */
void p2p_lobby_quit(void);
/* a key hash's slot */
void p2p_lobby_slot_topic(const unsigned char *key_hash, char *topic, int size);

/* ---------- p2p_discord.c: rich presence and invites through the Discord
desktop client */

/* called from the p2p thread each pass */
void p2p_discord_update(void);
/* the Discord user signed in, as told (empty if none): under p2p_lock */
void p2p_discord_user(char *id, int id_size, char *name, int name_size);
/* the public game hosted, by its invite's code (the hex after halo://join/),
and its players, for the activity's join secret; NULL for none. party: the
host's identifier (hex) for a public game this machine joined and is in,
whose invite it shares too; NULL for this machine's own game. Under
p2p_lock */
void p2p_discord_set_join(const char *code, const char *party, int player_count, int maximum_player_count);

#endif
