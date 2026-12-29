/*
P2P_LOBBY_CHECK.C

A check of internet play's signatures and the server browser's listings
(port/linux/src/p2p_crypto.c, port/linux/src/p2p_lobby.c), built with the
platform layer's flags by tools/test_linux_port.py: RFC 8032's Ed25519
vectors; the X25519 key a seed gives against its Ed25519 key's conversion;
bad signatures, other keys and small-order keys turned away; and a listing
from a host (this program, through stand-ins for p2p.c and p2p_signal.c) to
a browser (this program again): taken, and a tampered one, one on another's
slot, an older one, a retained one of long ago, a tombstone and a listing
older than it each handled as they must be; and a game with a password,
listed locked (its token nowhere in the listing), opened by its password
alone, and never listed by its invite on the game list (nor a private game),
each change making a new invite; and a broker's burst on subscribing (most
of its slots games long gone or of other versions, a few dozen live), after
which every live game is listed. Prints PASS or the failures; "burst" checks
the burst alone (tools/test_linux_port.py builds the lobby without the
queue's intake checks too, P2P_LOBBY_INTAKE_CHECKS, and sees live games lost).
*/

#include "p2p_internal.h"
#include "halo_port_limits.h"
#include "titles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------- stand-ins for the rest of internet play */

pthread_mutex_t p2p_lock = PTHREAD_MUTEX_INITIALIZER;

static unsigned long clock_now = 1000;
static unsigned char seed[P2P_SEED_SIZE] = { 42 };
static unsigned char signing_key[P2P_KEY_SIZE], x25519_secret[P2P_KEY_SIZE], x25519_public[P2P_KEY_SIZE];
static unsigned char published[512];
static int published_size, published_closing, publish_count;
/* the game hosted (its invite's token; NULL: none) */
static const unsigned char *hosting_token;

void posix_random_bytes(void *buffer, unsigned long size) { memset(buffer, 0x5a, size); }
unsigned long p2p_now(void) { return clock_now; }
int config_boolean(const char *name) { (void)name; return 1; }
void platform_log(const char *format, ...) { (void)format; }
/* (delta.c's legacy number: the built-in one) */
int delta_legacy_announce(void) { return HALO_PORT_NETWORK_VERSION; }
/* (titles.c's: the copy's title, Halo 1 but where a check says) */
static int check_title = TITLE_HALO1;
int title_current(void) { return check_title; }
unsigned int title_advertised_version(unsigned int version) { return titles_advertised_version(version, check_title); }
int delta_legacy_minimum(void) { return HALO_PORT_NETWORK_VERSION_MINIMUM; }
int delta_legacy_maximum(void) { return HALO_PORT_NETWORK_VERSION_MAXIMUM; }

void p2p_hex(const unsigned char *bytes, int size, char *text)
{
	int index;

	for (index = 0; index < size; index++)
		sprintf(text + 2 * index, "%02x", bytes[index]);
	text[2 * size] = 0;
}

void p2p_key_hash(const unsigned char *key, unsigned char *hash)
{
	unsigned char digest[P2P_SHA256_SIZE];

	p2p_sha256(key, P2P_KEY_SIZE, digest);
	memcpy(hash, digest, P2P_KEY_HASH_SIZE);
}

void p2p_identifier_from_hash(const unsigned char *hash, unsigned char *identifier)
{
	memcpy(identifier, hash, P2P_IDENTIFIER_SIZE);
	identifier[0] = (unsigned char)((identifier[0] & 0xFC) | 0x02);
}

const unsigned char *p2p_public_key(void) { return x25519_public; }
const unsigned char *p2p_signing_key(void) { return signing_key; }
void p2p_sign(const void *message, int size, unsigned char *signature)
{
	p2p_ed25519_sign(seed, signing_key, message, size, signature);
}
/* (p2p.c makes a new invite if the old one was listed) */
static int new_invite_count;
void p2p_new_invite_if_listed(void) { new_invite_count++; }
void p2p_new_invite_for_password(const unsigned char *join_key) { (void)join_key; new_invite_count++; }
void p2p_signal_lobby_topics(int listed, int browsing) { (void)listed; (void)browsing; }
void p2p_signal_lobby_query(void) {}
void p2p_signal_lobby_publish(const unsigned char *listing, int size, int closing)
{
	memcpy(published, listing, (size_t)size);
	published_size = size;
	published_closing = closing;
	publish_count++;
}
void p2p_signal_lobby_quit(void) {}

/* the p2p thread's calls: under p2p_lock, as there (p2p_lobby_update lets
go of it while it checks signatures) */
static void lobby_update(const unsigned char *token, int player_count, int maximum_player_count)
{
	pthread_mutex_lock(&p2p_lock);
	p2p_lobby_update(token, player_count, maximum_player_count);
	pthread_mutex_unlock(&p2p_lock);
}

static int hosting_open(void)
{
	int open;

	pthread_mutex_lock(&p2p_lock);
	open = p2p_lobby_hosting_open();
	pthread_mutex_unlock(&p2p_lock);
	return open;
}

/* ---------- the checks */

static int failures;

static void check(int good, const char *what)
{
	if (!good)
	{
		failures++;
		printf("FAIL: %s\n", what);
	}
}

static void unhex(const char *text, unsigned char *bytes)
{
	size_t index;

	for (index = 0; index < strlen(text) / 2; index++)
	{
		unsigned int byte;

		sscanf(text + 2 * index, "%2x", &byte);
		bytes[index] = (unsigned char)byte;
	}
}

static void rfc8032(const char *seed_hex, const char *public_hex, const char *message_hex, const char *signature_hex)
{
	unsigned char test_seed[32], expected_public[32], public_key[32], message[64], expected[64], signature[64];
	int size = (int)strlen(message_hex) / 2;

	unhex(seed_hex, test_seed);
	unhex(public_hex, expected_public);
	unhex(message_hex, message);
	unhex(signature_hex, expected);
	p2p_ed25519_public(test_seed, public_key, NULL);
	p2p_ed25519_sign(test_seed, public_key, message, size, signature);
	check(!memcmp(public_key, expected_public, 32), "RFC 8032 public key");
	check(!memcmp(signature, expected, 64), "RFC 8032 signature");
	check(p2p_ed25519_verify(public_key, message, size, signature), "RFC 8032 verification");
}

static void crypto_checks(void)
{
	unsigned char test_seed[32], ed[32], secret[32], derived[32], converted[32], signature[64], other_ed[32];
	unsigned char small[32] = { 1 };
	unsigned char forged[64] = { 1 };
	int index;

	rfc8032("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
		"d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
		"e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
	rfc8032("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
		"3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
		"92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
	/* the X25519 key from a seed is its Ed25519 key's conversion, and
	agrees on secrets */
	for (index = 0; index < 16; index++)
	{
		unsigned char other[32], other_public[32], first[32], second[32];

		memset(test_seed, index * 13 + 1, sizeof(test_seed));
		p2p_ed25519_public(test_seed, ed, secret);
		p2p_x25519(derived, secret, NULL);
		check(p2p_ed25519_to_x25519(ed, converted) && !memcmp(converted, derived, 32), "X25519 key of a seed");
		memset(other, index + 99, sizeof(other));
		p2p_x25519(other_public, other, NULL);
		p2p_x25519(first, secret, other_public);
		p2p_x25519(second, other, converted);
		check(!memcmp(first, second, 32), "secrets agree");
	}
	memset(test_seed, 3, sizeof(test_seed));
	p2p_ed25519_public(test_seed, ed, NULL);
	p2p_ed25519_sign(test_seed, ed, "listing", 7, signature);
	check(p2p_ed25519_verify(ed, "listing", 7, signature), "a good signature");
	check(!p2p_ed25519_verify(ed, "listinG", 7, signature), "another message");
	signature[5] ^= 1;
	check(!p2p_ed25519_verify(ed, "listing", 7, signature), "an altered R");
	signature[5] ^= 1;
	signature[40] ^= 1;
	check(!p2p_ed25519_verify(ed, "listing", 7, signature), "an altered S");
	signature[40] ^= 1;
	memset(test_seed, 4, sizeof(test_seed));
	p2p_ed25519_public(test_seed, other_ed, NULL);
	check(!p2p_ed25519_verify(other_ed, "listing", 7, signature), "another key");
	/* the identity, an order-8 point, and a signature anyone makes for the
	identity */
	check(!p2p_ed25519_to_x25519(small, converted), "the identity's conversion");
	unhex("c7176a703d4dd84fba3c0b760d10670f2a2053fa2c39ccc64ec7fd7792ac037a", small);
	check(!p2p_ed25519_to_x25519(small, converted), "an order-8 key's conversion");
	memset(small, 0, sizeof(small));
	small[0] = 1;
	check(!p2p_ed25519_verify(small, "anything", 8, forged), "a small-order key's signature");
}

static int games(struct p2p_listing *listing)
{
	struct p2p_listing all[4];
	int count = p2p_lobby_games(all, 4);

	if (count && listing)
		*listing = all[0];
	return count;
}

/* a copy of a listing with another time, signed again (as its host would
have, then) */
static void restamp(const unsigned char *payload, int size, long offset, unsigned char *copy)
{
	static const char label[] = "hceu-lobby-1";
	unsigned char data[sizeof(label) - 1 + 512];
	unsigned long when = (unsigned long)time(NULL) + (unsigned long)offset;
	int signed_size = size - P2P_SIGNATURE_SIZE;

	memcpy(copy, payload, (size_t)size);
	copy[10] = (unsigned char)(when >> 24);
	copy[11] = (unsigned char)(when >> 16);
	copy[12] = (unsigned char)(when >> 8);
	copy[13] = (unsigned char)when;
	memcpy(data, label, sizeof(label) - 1);
	memcpy(data + sizeof(label) - 1, copy, (size_t)signed_size);
	p2p_sign(data, (int)(sizeof(label) - 1) + signed_size, copy + signed_size);
}

/* a copy of a listing with another sequence (bytes 6 to 9), signed again now */
static void sequenced(const unsigned char *payload, int size, unsigned long sequence, unsigned char *copy)
{
	unsigned char renumbered[512];

	memcpy(renumbered, payload, (size_t)size);
	renumbered[6] = (unsigned char)(sequence >> 24);
	renumbered[7] = (unsigned char)(sequence >> 16);
	renumbered[8] = (unsigned char)(sequence >> 8);
	renumbered[9] = (unsigned char)sequence;
	restamp(renumbered, size, 0, copy);
}

/* a payload heard on the host's slot (or another), then the browser's pass */
static void hear(const unsigned char *payload, int size, int retained, const char *slot)
{
	unsigned char hash[P2P_KEY_HASH_SIZE];
	char own[2 * P2P_KEY_HASH_SIZE + 1];

	p2p_key_hash(x25519_public, hash);
	p2p_hex(hash, P2P_KEY_HASH_SIZE, own);
	pthread_mutex_lock(&p2p_lock);
	p2p_lobby_slot_heard(slot ? slot : own, payload, size, retained);
	pthread_mutex_unlock(&p2p_lock);
	lobby_update(hosting_token, 3, 16);
}

static void lobby_checks(void)
{
	static const unsigned char token[P2P_TOKEN_SIZE] = { 7, 7, 7 };
	unsigned char first[512], tampered[512], old[512];
	int first_size, count;
	struct p2p_listing listing;
	char expected_invite[P2P_LINK_SIZE];

	p2p_ed25519_public(seed, signing_key, x25519_secret);
	p2p_x25519(x25519_public, x25519_secret, NULL);
	hosting_token = token;
	/* hosting a public game: listed */
	p2p_set_hosting_public(1);
	p2p_set_game_listing("Test game", "bloodgulch", "Slayer", 2, 1, 0, 1);
	lobby_update(token, 3, 16);
	check(publish_count == 1 && !published_closing && p2p_lobby_listed(), "the host publishes its listing");
	memcpy(first, published, (size_t)published_size);
	first_size = published_size;
	/* the browser takes it */
	p2p_lobby_browse(1);
	hear(first, first_size, 0, NULL);
	count = games(&listing);
	check(count == 1, "the browser takes the listing");
	{
		unsigned char bytes[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
		char text[2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];

		p2p_key_hash(x25519_public, bytes);
		memcpy(bytes + P2P_KEY_HASH_SIZE, token, P2P_TOKEN_SIZE);
		p2p_hex(bytes, sizeof(bytes), text);
		snprintf(expected_invite, sizeof(expected_invite), "halo://join/%s", text);
	}
	check(count == 1 && !strcmp(listing.invite, expected_invite), "the listing's invite is the host's");
	check(count == 1 && !strcmp(listing.name, "Test game") && !strcmp(listing.map, "bloodgulch") &&
		!strcmp(listing.gametype, "Slayer") && listing.player_count == 3 && listing.maximum_player_count == 16 &&
		listing.engine_type == 2 && listing.open && listing.has_teams && !listing.in_progress, "the listing's details");
	/* a change: published again after TRIGGER_INTERVAL */
	p2p_set_game_listing(NULL, NULL, NULL, 2, 1, 1, 1);
	clock_now += 1000;
	lobby_update(token, 3, 16);
	check(publish_count == 1, "no publish sooner than 5 s after the last");
	clock_now += 5000;
	lobby_update(token, 3, 16);
	check(publish_count == 2, "a change published within 5 s");
	hear(published, published_size, 0, NULL);
	check(games(&listing) == 1 && listing.in_progress, "the browser takes the newer listing");
	/* the older one again: no change */
	hear(first, first_size, 0, NULL);
	check(games(&listing) == 1 && listing.in_progress, "an older listing is ignored");
	/* tampered: a newer sequence and another name, with the old signature */
	memcpy(tampered, published, (size_t)published_size);
	tampered[9] = (unsigned char)(tampered[9] + 50);
	tampered[66] = 'X';
	hear(tampered, published_size, 0, NULL);
	check(games(&listing) == 1 && listing.name[0] == 'T', "a tampered listing is ignored");
	/* on another's slot */
	hear(published, published_size, 0, "00112233445566778899aabbccddeeff");
	check(games(NULL) == 1, "a listing on another's slot is ignored");
	/* an emptied slot is no news */
	hear(published, 0, 0, NULL);
	check(games(NULL) == 1, "an emptied slot is not a delete");
	/* expiry: 90 s unheard */
	clock_now += 91000;
	lobby_update(token, 3, 16);
	check(games(NULL) == 0, "a listing unheard for 90 s expires");
	/* signed long ago, published again by someone who kept it: ignored,
	live or retained */
	restamp(published, published_size, -2 * 3600, old);
	hear(old, published_size, 0, NULL);
	check(games(NULL) == 0, "a live listing of long ago is ignored");
	hear(old, published_size, 1, NULL);
	check(games(NULL) == 0, "a retained listing of long ago is ignored");
	/* a host whose clock is half an hour off: still listed live */
	restamp(published, published_size, -1800, old);
	hear(old, published_size, 0, NULL);
	check(games(NULL) == 1, "a live listing half an hour off is taken");
	clock_now += 91000;
	lobby_update(token, 3, 16);
	/* the slot's retained copy, of about now: taken (the host published it
	again on its 30 s) */
	lobby_update(token, 3, 16);
	hear(published, published_size, 1, NULL);
	check(games(NULL) == 1, "a retained listing of about now is taken");
	/* the host stops: a tombstone, which removes the game */
	p2p_set_hosting_public(0);
	lobby_update(token, 3, 16);
	check(published_closing && !p2p_lobby_listed(), "the host publishes a tombstone");
	hear(published, published_size, 0, NULL);
	check(games(NULL) == 0, "a tombstone removes the game");
	/* the listing before the tombstone does not bring it back */
	hear(first, first_size, 0, NULL);
	check(games(NULL) == 0, "a listing older than the tombstone is ignored");
	/* listed again (a new sequence): shown again */
	p2p_set_hosting_public(1);
	clock_now += 10000;
	lobby_update(token, 3, 16);
	hear(published, published_size, 0, NULL);
	check(games(NULL) == 1, "a listing newer than the tombstone is taken");
	check(hosting_open(), "a public game without a password may be listed by its invite");
	/* a password: listed locked, its token sealed */
	count = new_invite_count;
	p2p_set_hosting_password("hunter2");
	check(new_invite_count == count + 1, "a password makes a new invite");
	check(!hosting_open(), "a game with a password is not listed by its invite");
	clock_now += 6000;
	lobby_update(token, 3, 16);
	hear(published, published_size, 0, NULL);
	check(games(&listing) == 1 && listing.locked && !listing.invite[0], "a game with a password is listed locked");
	{
		int offset, found = 0;

		for (offset = 0; offset + P2P_TOKEN_SIZE <= published_size; offset++)
			found |= !memcmp(published + offset, token, P2P_TOKEN_SIZE);
		check(!found, "a locked listing does not hold its token");
	}
	check(!p2p_listing_unlock(&listing, "hunter3") && !listing.invite[0], "a wrong password opens nothing");
	check(!p2p_listing_unlock(&listing, "") && !listing.invite[0], "no password opens nothing");
	check(p2p_listing_unlock(&listing, "hunter2") && !strcmp(listing.invite, expected_invite),
		"the password opens the host's invite");
	/* the password taken off: listed open again */
	p2p_set_hosting_password(NULL);
	clock_now += 6000;
	lobby_update(token, 3, 16);
	hear(published, published_size, 0, NULL);
	check(games(&listing) == 1 && !listing.locked && !strcmp(listing.invite, expected_invite),
		"a game whose password is taken off is listed open");
	check(hosting_open(), "a game whose password is taken off may be listed by its invite");
	/* private: not listed by its invite, and a new one */
	count = new_invite_count;
	p2p_set_hosting_public(0);
	check(new_invite_count == count + 1 && !hosting_open(), "a private game makes a new invite and is not listed by it");
	p2p_set_hosting_public(1);
	/* OpenCE's network version 46's stamp: people and bots apart, and the
	map's format */
	{
		unsigned char careless[512];
		int stamp;

		check(games(&listing) == 1 && listing.bot_count == -1 && listing.map_format == P2P_MAP_UNKNOWN,
			"a listing that says nothing of bots counts everyone");
		p2p_set_game_population(2, P2P_MAP_XBOX);
		clock_now += 6000;
		lobby_update(token, 5, 16);
		stamp = published_size - P2P_SIGNATURE_SIZE - 8;
		hear(published, published_size, 0, NULL);
		check(published[stamp + 1] == 1 && published[stamp + 2] == 2 && published[stamp + 3] == P2P_MAP_XBOX &&
			!published[stamp + 4] && !published[stamp + 7], "the stamp says the bots and the map's format");
		check(games(&listing) == 1 && listing.player_count == 3 && listing.bot_count == 2 &&
			listing.map_format == P2P_MAP_XBOX, "the people and bots are listed apart");
		/* more bots than fit: everyone in the players byte, no bots said
		(OpenCE's browsers of 46 would turn the listing away) */
		p2p_set_game_population(20, P2P_MAP_CE);
		clock_now += 6000;
		lobby_update(token, 5, 16);
		hear(published, published_size, 0, NULL);
		check(published[stamp + 1] == 0 && published[stamp + 2] == 0 && published[stamp + 3] == P2P_MAP_CE,
			"bots that do not fit are not said");
		check(games(&listing) == 1 && listing.player_count == 5 && listing.bot_count == -1 &&
			listing.map_format == P2P_MAP_CE, "a listing whose bots do not fit counts everyone");
		/* not said again (the game ended): the stamp as before 46 */
		p2p_set_game_population(-1, P2P_MAP_UNKNOWN);
		clock_now += 6000;
		lobby_update(token, 4, 16);
		check(published[stamp + 1] == 0 && published[stamp + 2] == 0 && published[stamp + 3] == 0, "the stamp unsaid");
		hear(published, published_size, 0, NULL);
		check(games(&listing) == 1 && listing.player_count == 4 && listing.bot_count == -1,
			"a listing with its bots unsaid counts everyone");
		/* another host's careless listing, its bots more than fit: kept, its
		bots not taken; a map format past MCC is none */
		memcpy(careless, published, (size_t)published_size);
		careless[stamp + 1] = 1;
		careless[stamp + 2] = 200;
		careless[stamp + 3] = 9;
		careless[9] = (unsigned char)(careless[9] + 1);
		{
			unsigned char signed_again[512];

			restamp(careless, published_size, 0, signed_again);
			hear(signed_again, published_size, 0, NULL);
		}
		check(games(&listing) == 1 && listing.player_count == 4 && listing.bot_count == -1 &&
			listing.map_format == P2P_MAP_UNKNOWN, "a careless count is kept, its bots not taken");
	}
	/* a listing of a network version this build cannot join: kept, its
	version shown for the browser to mark, but a tampered one still not */
	{
		unsigned char other[512], signed_again[512];
		int newer = HALO_PORT_NETWORK_VERSION_MAXIMUM + 3;

		memcpy(other, published, (size_t)published_size);
		other[3] = (unsigned char)(newer >> 8);
		other[4] = (unsigned char)newer;
		other[9] = (unsigned char)(other[9] + 60);
		restamp(other, published_size, 0, signed_again);
		hear(signed_again, published_size, 0, NULL);
		check(games(&listing) == 1 && listing.version == newer, "a listing of a newer version is kept, with its version");
		signed_again[9] = (unsigned char)(signed_again[9] + 1);
		hear(signed_again, published_size, 0, NULL);
		check(games(&listing) == 1 && listing.version == newer, "a tampered one of another version is ignored");
	}
	/* titles: a Halo 3 host says its title in the stamp's last byte (a Halo
	1 host's is 0, as above), and each title's browser believes it: open to
	Halo 3's, closed to Halo 1's. A Halo 1 game's closed bit (a GOAT H1
	host's) never makes it another title's. Each copy heard is given a
	sequence past the newer one heard above (sequenced), else it is older */
	{
		unsigned char halo3[512], halo1[512], signed_again[512];
		int stamp, halo3_size, halo1_size;
		unsigned long sequence = 0x10000000ul;

		check_title = TITLE_HALO3;
		clock_now += 6000;
		lobby_update(token, 4, 16);
		stamp = published_size - P2P_SIGNATURE_SIZE - 8;
		halo3_size = published_size;
		memcpy(halo3, published, (size_t)published_size);
		check(halo3[stamp + 7] == TITLE_HALO3 && ((halo3[3] << 8 | halo3[4]) & TITLES_CLOSED_VERSION) &&
			!halo3[stamp + 4] && !halo3[stamp + 5] && !halo3[stamp + 6], "a Halo 3 host says its title, closed");
		sequenced(halo3, halo3_size, sequence++, signed_again);
		hear(signed_again, halo3_size, 0, NULL);
		check(games(&listing) == 1 && listing.title == TITLE_HALO3 && !(listing.version & TITLES_CLOSED_VERSION),
			"a Halo 3 copy reads a Halo 3 listing as its own, open");
		check_title = TITLE_HALO1;
		sequenced(halo3, halo3_size, sequence++, signed_again);
		hear(signed_again, halo3_size, 0, NULL);
		check(games(&listing) == 1 && listing.title == TITLE_HALO3 && (listing.version & TITLES_CLOSED_VERSION),
			"a Halo 1 copy reads it as another title's, closed");
		/* (a Halo 1 host's own listing again: no title, as before titles) */
		clock_now += 6000;
		lobby_update(token, 3, 16);
		halo1_size = published_size;
		memcpy(halo1, published, (size_t)published_size);
		check(!halo1[stamp + 7] && !((halo1[3] << 8 | halo1[4]) & TITLES_CLOSED_VERSION), "a Halo 1 host says no title");
		/* (and closed, as a GOAT H1 host closes its game) */
		halo1[3] = (unsigned char)(halo1[3] | 0x80);
		check_title = TITLE_HALO3;
		sequenced(halo1, halo1_size, sequence++, signed_again);
		hear(signed_again, halo1_size, 0, NULL);
		check(games(&listing) == 1 && listing.title == 0 && (listing.version & TITLES_CLOSED_VERSION),
			"a closed Halo 1 game is closed to a Halo 3 copy");
		check_title = TITLE_HALO1;
		sequenced(halo1, halo1_size, sequence++, signed_again);
		hear(signed_again, halo1_size, 0, NULL);
		check(games(&listing) == 1 && listing.title == 0 && (listing.version & TITLES_CLOSED_VERSION),
			"and stays closed to a Halo 1 copy");
	}
}

/* ---------- a broker's burst on subscribing */

enum
{
	BURST_STALE = 1400,
	BURST_OTHER_VERSION = 200,
};

/* a host's listing: the template's, its key one of its own (from a seed of
its number), of a version, signed at an offset from now, named by its number */
static void burst_listing(const unsigned char *template, int size, int number, int version, long offset,
	unsigned char *payload, char *slot)
{
	static const char label[] = "hceu-lobby-1";
	unsigned char host_seed[P2P_SEED_SIZE], key[P2P_KEY_SIZE], secret[P2P_KEY_SIZE], x25519[P2P_KEY_SIZE];
	unsigned char hash[P2P_KEY_HASH_SIZE], data[sizeof(label) - 1 + 512];
	unsigned long when = (unsigned long)time(NULL) + (unsigned long)offset;
	int signed_size = size - P2P_SIGNATURE_SIZE, name = -1, index;

	memset(host_seed, 0, sizeof(host_seed));
	host_seed[0] = 0xb0;
	host_seed[1] = (unsigned char)(number >> 8);
	host_seed[2] = (unsigned char)number;
	p2p_ed25519_public(host_seed, key, secret);
	memcpy(payload, template, (size_t)size);
	payload[3] = (unsigned char)(version >> 8);
	payload[4] = (unsigned char)version;
	for (index = 10; index < 14; index++)
		payload[index] = (unsigned char)(when >> (8 * (13 - index)));
	memcpy(payload + 14, key, P2P_KEY_SIZE);
	for (index = 0; index + 9 <= size; index++)
	{
		if (!memcmp(payload + index, "Test game", 9))
		{
			name = index;
			break;
		}
	}
	if (name >= 0)
	{
		char text[10];

		snprintf(text, sizeof(text), "Game %04d", number % 10000);
		memcpy(payload + name, text, 9);
	}
	memcpy(data, label, sizeof(label) - 1);
	memcpy(data + sizeof(label) - 1, payload, (size_t)signed_size);
	p2p_ed25519_sign(host_seed, key, data, (int)(sizeof(label) - 1) + signed_size, payload + signed_size);
	p2p_ed25519_to_x25519(key, x25519);
	p2p_key_hash(x25519, hash);
	p2p_hex(hash, P2P_KEY_HASH_SIZE, slot);
}

/* every slot a broker keeps, heard at once (retained, in a shuffled order):
games long gone (signed hours ago, this version and others), live games of
versions this build does not join, and live games of this version; then the
queue's passes. Whether every live game is listed */
static int burst_check(int live)
{
	static struct p2p_listing all[256];
	unsigned char template[512], payload[512];
	char slot[2 * P2P_KEY_HASH_SIZE + 1];
	int template_size, total = BURST_STALE + BURST_OTHER_VERSION + live;
	int count, kept = 0, index, step;
	unsigned long order = 12345;
	int *numbers = malloc(sizeof(*numbers) * (size_t)total);

	p2p_ed25519_public(seed, signing_key, x25519_secret);
	p2p_x25519(x25519_public, x25519_secret, NULL);
	p2p_set_hosting_public(1);
	p2p_set_game_listing("Test game", "bloodgulch", "Slayer", 2, 1, 0, 1);
	clock_now += 100000;
	lobby_update(NULL, 3, 16);
	lobby_update((const unsigned char *)"0123456789abcdef", 3, 16);
	memcpy(template, published, (size_t)published_size);
	template_size = published_size;
	p2p_set_hosting_public(0);
	lobby_update(NULL, 3, 16);
	/* (a browser that just opened the list) */
	p2p_lobby_browse(0);
	lobby_update(NULL, 3, 16);
	p2p_lobby_browse(1);
	for (index = 0; index < total; index++)
		numbers[index] = index;
	for (index = total - 1; index > 0; index--)
	{
		int other, swap;

		order = order * 1103515245ul + 12345ul;
		other = (int)((order >> 8) % (unsigned long)(index + 1));
		swap = numbers[index];
		numbers[index] = numbers[other];
		numbers[other] = swap;
	}
	pthread_mutex_lock(&p2p_lock);
	for (index = 0; index < total; index++)
	{
		int number = numbers[index];

		if (number < BURST_STALE)
		{
			/* (gone: this version's and others', hours or days ago) */
			int version = number % 3 == 0 ? HALO_PORT_NETWORK_VERSION : number % 3 == 1 ?
				HALO_PORT_NETWORK_VERSION_MINIMUM - 1 : HALO_PORT_NETWORK_VERSION_MAXIMUM + 1;

			burst_listing(template, template_size, number, version, -3700 - 60L * (number % 2000), payload, slot);
		}
		else if (number < BURST_STALE + BURST_OTHER_VERSION)
		{
			int version = number % 2 ? HALO_PORT_NETWORK_VERSION_MINIMUM - 1 : HALO_PORT_NETWORK_VERSION_MAXIMUM + 1;

			burst_listing(template, template_size, number, version, -(number % 25), payload, slot);
		}
		else
			burst_listing(template, template_size, number, HALO_PORT_NETWORK_VERSION, -(number % 25), payload, slot);
		p2p_lobby_slot_heard(slot, payload, template_size, 1);
	}
	pthread_mutex_unlock(&p2p_lock);
	free(numbers);
	for (step = 0; step < 64; step++)
		lobby_update(NULL, 3, 16);
	count = p2p_lobby_games(all, 256);
	for (index = 0; index < count; index++)
		kept += all[index].version == HALO_PORT_NETWORK_VERSION;
	printf("burst: %d of %d live games listed (%d slots heard)\n", kept, live, total);
	p2p_lobby_browse(0);
	lobby_update(NULL, 3, 16);
	return kept == live;
}

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "burst"))
	{
		int good = burst_check(31);

		good &= burst_check(70);
		printf("%s\n", good ? "BURST PASS" : "BURST FAIL");
		return !good;
	}
	crypto_checks();
	lobby_checks();
	check(burst_check(31), "a broker's burst: every live game listed (31 live)");
	check(burst_check(70), "a broker's burst: every live game listed (70 live)");
	printf("%s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
	return failures != 0;
}
