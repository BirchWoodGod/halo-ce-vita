/*
P2P_LOBBY.C

Internet play's public games (the server browser, Join Game > Server
Browser): a public game's host publishes a signed listing of it through the
signalling brokers (p2p_signal.c), and browsers gather the listings and join
a game by the invite a listing holds, as an invite link would.

The listing (network byte order) is signed with the host's Ed25519 key,
whose X25519 form's hash is the invite's host part (p2p.c), so no one but
the host can list its invite, alter its listing, or list another's under
false details:

	"HL", format 1, the lobby version (2: HALO_PORT_NETWORK_VERSION; browsers
	hide others), flags (open, under way, teams, closed, password,
	dedicated as OpenCE's 39 says it, dedicated), sequence (4: newest wins), Unix time (4), the Ed25519 key
	(32), the invite's token (16; a password's game's sealed with the
	password's key, 56: p2p_seal_token; a tombstone's zero), players, most
	players, the gametype's engine (1 each), the game's name,
	map and gametype (a length byte, then up to 32, 32 and 24 characters of
	printable ASCII), a stamp (8: its first byte the game's kind, version 37:
	the game modes layer's mode in the low 7 bits and Hardcore in bit 7, as
	network_server_manager.c sets it, 0 to a host announcing older or in a
	tombstone; OpenCE's network version 46: its second byte the population's
	format, 1 when the players byte counts people alone and the third byte
	the bots, and its fourth the map's format, 0 not said, 1 Xbox, 2 Custom
	Edition, 3 MCC, both whatever number the host announces, none in a
	tombstone; the rest reserved, zero), and the signature (64) of
	"hceu-lobby-1" and all before it. A browser of OpenCE's 46 turns away a
	listing whose people and bots are more than its most players (or whose
	most is 0 or over 128), so a host says the bots only when they fit.

Each host has a slot, hceu/3/lobby/s/<its key's hash in hex>: its listing,
retained on every broker (and expiring there after LISTING_EXPIRY seconds
on MQTT 5), and the broker's will (set at the connection, p2p_signal.c)
clears it if the host vanishes. Browsers subscribe to every slot and ask the
hosts to publish again (hceu/3/lobby/q). Brokers are other people's: what
one deletes or keeps is no authority, so
- a host publishes every REPUBLISH_INTERVAL, and sooner (at most once each
  TRIGGER_INTERVAL) when its game changes, when asked, and when its slot is
  heard to hold anything but its listing (cleared, another's, or an older
  one of its own): a deletion is undone in seconds;
- a browser takes only a signed listing whose key's hash is its slot's,
  keeps the newest of each host (by sequence), drops one not heard in
  GAME_EXPIRY (on its own clock; a retained copy is taken only if its time
  is within RETAINED_WINDOW of this machine's, from a host that died and
  left it, and a live one only within LIVE_WINDOW, so an old listing
  published again by someone else does not list a game long gone), takes
  a host's closing listing (a tombstone) as its end, and ignores an
  emptied slot (a wipe is not a delete).
A host that stops publishes a tombstone, then clears its slot. Going private
makes a new invite (p2p.c), so a listing seen before lets no one in.

A game with a password (Server Setup's PASSWORD: p2p_set_hosting_password)
is listed with its token sealed with the password's key (Argon2id of the
password, salted with the host's key: p2p_password_key), so that only who
knows the password can join it from the server browser
(p2p_listing_unlock); its invite link, which holds the token, still joins it
as any invite does. Setting or changing the password makes a new invite, as
going private does.

Checking signatures takes work, and anyone can send listings: at most
VERIFY_BUDGET milliseconds of it each pass of the p2p thread, from a queue
of MAXIMUM_QUEUED; the rest is dropped (hosts publish again). A listing's
header is read as it is heard, before it is queued (listing_current): one
whose time is out of its window never takes a place in the queue, and when
the queue is full one this build joins takes the place of one it does not.
A broker sends every slot it keeps at once when a browser subscribes, most
of them games long gone or of other versions, and without this they filled
the queue and pushed out live games until their hosts published again. The
header is not checked yet, so a forged one keeps out only its own listing;
the signature is still checked before a game is shown.
*/

#include "platform.h"
#include "posix.h"
#include "port_config.h"
#include "p2p_internal.h"
#include "halo_port_limits.h"
#include "delta_compat.h"
#include "titles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum
{
	LISTING_FORMAT = 1,
	_listing_open = 1,
	_listing_in_progress = 2,
	_listing_has_teams = 4,
	/* a tombstone: the host stopped */
	_listing_closed = 8,
	/* its token sealed with a password's key */
	_listing_password = 16,
	/* a dedicated server's game, as OpenCE's version 39 says it: set with
	_listing_dedicated by a dedicated server that announces 39 or later
	(HALO_PORT_ADVERTISED_DEDICATED_VERSION); either bit lists a game as
	dedicated */
	_listing_dedicated_opence = 32,
	/* a dedicated server's game, nobody playing at the host (ChupathingyCE's;
	OpenCE's browsers take no notice of a bit they don't know) */
	_listing_dedicated = 128,
	STAMP_SIZE = 8,
	/* the stamp's bytes from OpenCE's version 46 (STAMP_KIND is version
	37's): the population's format, the bots, the map's format */
	STAMP_KIND = 0,
	STAMP_POPULATION = 1,
	STAMP_BOTS = 2,
	STAMP_MAP_FORMAT = 3,
	/* (ours: a Halo 2 or Halo 3 host's title, its number, its last byte;
	0 from every other host, OpenCE's included: titles.h) */
	STAMP_TITLE = TITLES_LISTING_STAMP_TITLE,
	/* the population's formats: the players byte is everyone, or people
	alone with the bots in their own byte */
	STAMP_POPULATION_TOGETHER = 0,
	STAMP_POPULATION_SEPARATE_BOTS = 1,
	/* the signed part's end: everything but the signature */
	MAXIMUM_LISTING_SIZE = 2 + 1 + 2 + 1 + 4 + 4 + P2P_KEY_SIZE + P2P_SEALED_TOKEN_SIZE + 3 +
		(1 + P2P_LISTING_NAME_SIZE) + (1 + P2P_LISTING_MAP_SIZE) + (1 + P2P_LISTING_GAMETYPE_SIZE) + STAMP_SIZE +
		P2P_SIGNATURE_SIZE,
	MINIMUM_LISTING_SIZE = 2 + 1 + 2 + 1 + 4 + 4 + P2P_KEY_SIZE + P2P_TOKEN_SIZE + 3 + 3 + STAMP_SIZE +
		P2P_SIGNATURE_SIZE,
	MAXIMUM_GAMES = 256,
	MAXIMUM_TOMBSTONES = 256,
	/* (a burst of current listings, as a broker's on subscribing: 292 bytes
	each, 37 KB in all on every platform; the original Xbox builds no
	public games, port/xbox/src/xbox_p2p.c) */
	MAXIMUM_QUEUED = 128,

	/* milliseconds */
	REPUBLISH_INTERVAL = 30000,
	TRIGGER_INTERVAL = 5000,
	QUERY_JITTER = 2000,
	GAME_EXPIRY = 90000,
	TOMBSTONE_TIME = 600000,
	VERIFY_BUDGET = 2,
	/* seconds */
	RETAINED_WINDOW = 600,
	/* (wide: a host whose clock is off is still listed) */
	LIVE_WINDOW = 3600,
};

/* (delta_compat.h tells OpenCE's dedicated servers apart by these bits) */
typedef char listing_dedicated_bits_match[_listing_dedicated_opence == DELTA_COMPAT_LISTING_DEDICATED_OPENCE &&
	_listing_dedicated == DELTA_COMPAT_LISTING_DEDICATED ? 1 : -1];

static const char signature_label[] = "hceu-lobby-1";

/* (p2p.h's sizes of a locked listing's are p2p_internal.h's) */
typedef char check_listing_sizes[P2P_LISTING_SIGNING_KEY_SIZE == P2P_KEY_SIZE &&
	P2P_LISTING_KEY_HASH_SIZE == P2P_KEY_HASH_SIZE && P2P_LISTING_SEALED_TOKEN_SIZE == P2P_SEALED_TOKEN_SIZE ? 1 : -1];

/* a listing, read */
struct listing
{
	int version;
	int flags;
	unsigned long sequence;
	unsigned long time;
	unsigned char key[P2P_KEY_SIZE];
	unsigned char token[P2P_TOKEN_SIZE];
	/* (_listing_password: its token, sealed) */
	unsigned char sealed_token[P2P_SEALED_TOKEN_SIZE];
	int player_count, maximum_player_count, engine_type;
	char name[P2P_LISTING_NAME_SIZE + 1];
	/* (as sent, for the blocked-names check: struct p2p_listing's) */
	char name_utf8[P2P_LISTING_NAME_SIZE + 1];
	char map[P2P_LISTING_MAP_SIZE + 1];
	char gametype[P2P_LISTING_GAMETYPE_SIZE + 1];
	/* the stamp's first byte: the game's kind (version 37; the rest of the
	stamp is reserved, and whatever it holds is signed over and kept) */
	unsigned char kind;
	/* the stamp's bots (-1: not said, or said wrong: more than fit) and map
	format (P2P_MAP_*: P2P_MAP_UNKNOWN for one not known) */
	int bot_count;
	int map_format;
	/* the title its host says (TITLE_UNKNOWN: none, Halo 1 unless its
	engine is the Shadowrun prototype's: titles_of_listing) */
	int title;
	/* the signed part's size */
	int signed_size;
};

struct game
{
	int used;
	unsigned char key_hash[P2P_KEY_HASH_SIZE];
	unsigned long sequence;
	unsigned long heard_time;
	/* as it came (one the same again needs no check) */
	unsigned char payload[MAXIMUM_LISTING_SIZE];
	int payload_size;
	struct p2p_listing listing;
};

struct tombstone
{
	unsigned char key_hash[P2P_KEY_HASH_SIZE];
	unsigned long sequence;
	unsigned long time;
};

struct queued
{
	unsigned char key_hash[P2P_KEY_HASH_SIZE];
	unsigned char payload[MAXIMUM_LISTING_SIZE];
	int size;
	int retained;
};

static struct
{
	/* hosting: the game as the game's server tells it
	(p2p_set_game_listing), and whether it is public (p2p_set_hosting_public) */
	int public;
	char name[P2P_LISTING_NAME_SIZE + 1];
	char map[P2P_LISTING_MAP_SIZE + 1];
	char gametype[P2P_LISTING_GAMETYPE_SIZE + 1];
	int engine_type;
	/* the game's kind (version 37: the game modes layer's mode and
	Hardcore), the stamp's first byte to a host announcing 37 or later */
	int kind;
	/* the hosted game's bots among its players (said: population_said,
	else not known) and its map's format (P2P_MAP_*), the stamp's
	(p2p_set_game_population) */
	int population_said;
	int bot_count;
	int map_format;
	int flags;
	/* a dedicated server hosts (p2p_set_hosting_dedicated) */
	int dedicated;
	int player_count, maximum_player_count;
	/* the password's key (p2p_set_hosting_password), if it has one */
	int has_password;
	unsigned char password_key[P2P_PASSWORD_KEY_SIZE];
	/* listed: with this token; its listing as last published */
	int listed;
	unsigned char token[P2P_TOKEN_SIZE];
	unsigned long sequence;
	unsigned char listing[MAXIMUM_LISTING_SIZE];
	int listing_size;
	/* (the network version it carries: a newer one the legacy table proves
	publishes it again at once, delta.c's auto-announce) */
	int listing_version;
	unsigned long published_time;
	/* a publish wanted (the game changed, a query, the slot needs mending),
	not before this */
	int republish_wanted;
	unsigned long republish_time;

	/* browsing */
	int browsing;
	int query_wanted;
	struct queued queue[MAXIMUM_QUEUED];
	int queue_count;
	struct game games[MAXIMUM_GAMES];
	struct tombstone tombstones[MAXIMUM_TOMBSTONES];
	int next_tombstone;
	/* the identifiers of games joining failed */
	unsigned char failed[MAXIMUM_GAMES][P2P_IDENTIFIER_SIZE];
	int failed_count;
} lobby;

static int elapsed(unsigned long since, unsigned long time)
{
	return (unsigned int)(p2p_now() - since) >= (unsigned int)time;
}

/* printable ASCII, as the menus' font has it (others: '?'), cut to size */
static void sanitize(char *destination, int size, const char *source, int source_size)
{
	int index;

	for (index = 0; index < size && index < source_size && source[index]; index++)
	{
		unsigned char character = (unsigned char)source[index];

		destination[index] = character >= 0x20 && character < 0x7F ? (char)character : '?';
	}
	destination[index] = 0;
}

void p2p_lobby_slot_topic(const unsigned char *key_hash, char *topic, int size)
{
	char text[2 * P2P_KEY_HASH_SIZE + 1];

	p2p_hex(key_hash, P2P_KEY_HASH_SIZE, text);
	snprintf(topic, (size_t)size, "%s%s", P2P_LOBBY_SLOT_PREFIX, text);
}

/* the hash of an Ed25519 key's X25519 form (an invite's host part); 0 if
the key has a small order */
static int signing_key_hash(const unsigned char *key, unsigned char *hash)
{
	unsigned char x25519[P2P_KEY_SIZE];

	if (!p2p_ed25519_to_x25519(key, x25519))
		return 0;
	p2p_key_hash(x25519, hash);
	return 1;
}

/* ---------- the listing */

static void put_long(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)(value >> 24);
	bytes[1] = (unsigned char)(value >> 16);
	bytes[2] = (unsigned char)(value >> 8);
	bytes[3] = (unsigned char)value;
}

static unsigned long get_long(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] << 24 | (unsigned long)bytes[1] << 16 | (unsigned long)bytes[2] << 8 | bytes[3];
}

static int put_text(unsigned char *bytes, const char *text, int maximum)
{
	int length = (int)strlen(text);

	length = length > maximum ? maximum : length;
	bytes[0] = (unsigned char)length;
	memcpy(bytes + 1, text, (size_t)length);
	return 1 + length;
}

/* the listing of the game hosted, signed: flags (_listing_closed for a
tombstone) */
static int listing_make(unsigned char *bytes, int flags)
{
	unsigned char *signed_part = bytes;
	unsigned char data[sizeof(signature_label) - 1 + MAXIMUM_LISTING_SIZE];
	int size = 0;
	int players_at;
	/* (another title's game with the closed bit: no Halo build lists it,
	titles.h) */
	int version = (int)title_advertised_version((unsigned int)delta_legacy_announce());

	if (lobby.has_password && !(flags & _listing_closed))
		flags |= _listing_password;
	if ((flags & _listing_dedicated) && version >= HALO_PORT_ADVERTISED_DEDICATED_VERSION)
		flags |= _listing_dedicated_opence;
	bytes[size++] = 'H';
	bytes[size++] = 'L';
	bytes[size++] = LISTING_FORMAT;
	bytes[size++] = (unsigned char)(version >> 8);
	bytes[size++] = (unsigned char)version;
	if (!(flags & _listing_closed))
		lobby.listing_version = version;
	bytes[size++] = (unsigned char)flags;
	put_long(bytes + size, ++lobby.sequence);
	size += 4;
	put_long(bytes + size, (unsigned long)time(NULL));
	size += 4;
	memcpy(bytes + size, p2p_signing_key(), P2P_KEY_SIZE);
	size += P2P_KEY_SIZE;
	if (flags & _listing_password)
	{
		p2p_seal_token(lobby.password_key, p2p_signing_key(), lobby.token, bytes + size);
		size += P2P_SEALED_TOKEN_SIZE;
	}
	else
	{
		/* (a tombstone's none: it may end a game with a password) */
		if (flags & _listing_closed)
			memset(bytes + size, 0, P2P_TOKEN_SIZE);
		else
			memcpy(bytes + size, lobby.token, P2P_TOKEN_SIZE);
		size += P2P_TOKEN_SIZE;
	}
	players_at = size;
	bytes[size++] = (unsigned char)(lobby.player_count > 255 ? 255 : lobby.player_count);
	bytes[size++] = (unsigned char)(lobby.maximum_player_count > 255 ? 255 : lobby.maximum_player_count);
	bytes[size++] = (unsigned char)lobby.engine_type;
	size += put_text(bytes + size, lobby.name, P2P_LISTING_NAME_SIZE);
	size += put_text(bytes + size, lobby.map, P2P_LISTING_MAP_SIZE);
	size += put_text(bytes + size, lobby.gametype, P2P_LISTING_GAMETYPE_SIZE);
	memset(bytes + size, 0, STAMP_SIZE);
	if (version >= HALO_PORT_ADVERTISED_KIND_VERSION && !(flags & _listing_closed))
		bytes[size + STAMP_KIND] = (unsigned char)lobby.kind;
	if (!(flags & _listing_closed))
	{
		int players = lobby.player_count > 255 ? 255 : lobby.player_count;

		/* (people and bots apart, when the bots are said and fit: the
		players byte is then the people's) */
		if (lobby.population_said && p2p_listing_population_fits(players - lobby.bot_count, lobby.bot_count, lobby.maximum_player_count))
		{
			bytes[size + STAMP_POPULATION] = STAMP_POPULATION_SEPARATE_BOTS;
			bytes[size + STAMP_BOTS] = (unsigned char)lobby.bot_count;
			bytes[players_at] = (unsigned char)(players - lobby.bot_count);
		}
		bytes[size + STAMP_MAP_FORMAT] = (unsigned char)(lobby.map_format >= P2P_MAP_UNKNOWN &&
			lobby.map_format <= P2P_MAP_MCC ? lobby.map_format : P2P_MAP_UNKNOWN);
		/* (a Halo 2 or Halo 3 host says its title; Halo 1's 0, as ever) */
		bytes[size + STAMP_TITLE] = (unsigned char)titles_said_number(title_current());
	}
	size += STAMP_SIZE;
	memcpy(data, signature_label, sizeof(signature_label) - 1);
	memcpy(data + sizeof(signature_label) - 1, signed_part, (size_t)size);
	p2p_sign(data, (int)(sizeof(signature_label) - 1) + size, bytes + size);
	return size + P2P_SIGNATURE_SIZE;
}

static int get_text(const unsigned char *bytes, int size, int *offset, char *text, int maximum)
{
	int length;

	if (*offset >= size)
		return 0;
	length = bytes[(*offset)++];
	if (length > maximum || *offset + length > size)
		return 0;
	sanitize(text, maximum, (const char *)bytes + *offset, length);
	*offset += length;
	return 1;
}

/* a text field as sent (UTF-8), control bytes as spaces, cut to size: the
blocked-names check's copy of a name (struct p2p_listing's name_utf8) */
static void copy_utf8(char *destination, int size, const char *source, int source_size)
{
	int index;

	for (index = 0; index < size && index < source_size && source[index]; index++)
	{
		unsigned char character = (unsigned char)source[index];

		destination[index] = character < 0x20 || character == 0x7F ? ' ' : (char)character;
	}
	destination[index] = 0;
}

/* reads a listing (not its signature); 0 if it is malformed */
static int listing_read(const unsigned char *bytes, int size, struct listing *listing)
{
	int offset = 0;

	if (size < MINIMUM_LISTING_SIZE || size > MAXIMUM_LISTING_SIZE || bytes[0] != 'H' || bytes[1] != 'L' ||
		bytes[2] != LISTING_FORMAT)
	{
		return 0;
	}
	offset = 3;
	listing->version = bytes[offset] << 8 | bytes[offset + 1];
	offset += 2;
	listing->flags = bytes[offset++];
	listing->sequence = get_long(bytes + offset);
	offset += 4;
	listing->time = get_long(bytes + offset);
	offset += 4;
	memcpy(listing->key, bytes + offset, P2P_KEY_SIZE);
	offset += P2P_KEY_SIZE;
	if (listing->flags & _listing_password)
	{
		/* (its token sealed, which is longer: the counts after it too) */
		if (offset + P2P_SEALED_TOKEN_SIZE + 3 > size)
			return 0;
		memset(listing->token, 0, P2P_TOKEN_SIZE);
		memcpy(listing->sealed_token, bytes + offset, P2P_SEALED_TOKEN_SIZE);
		offset += P2P_SEALED_TOKEN_SIZE;
	}
	else
	{
		memcpy(listing->token, bytes + offset, P2P_TOKEN_SIZE);
		offset += P2P_TOKEN_SIZE;
	}
	listing->player_count = bytes[offset++];
	listing->maximum_player_count = bytes[offset++];
	listing->engine_type = bytes[offset++];
	/* (the name's bytes as sent, before get_text makes them ASCII) */
	if (offset < size && bytes[offset] <= P2P_LISTING_NAME_SIZE && offset + 1 + bytes[offset] <= size)
		copy_utf8(listing->name_utf8, P2P_LISTING_NAME_SIZE, (const char *)bytes + offset + 1, bytes[offset]);
	else
		listing->name_utf8[0] = 0;
	if (!get_text(bytes, size, &offset, listing->name, P2P_LISTING_NAME_SIZE) ||
		!get_text(bytes, size, &offset, listing->map, P2P_LISTING_MAP_SIZE) ||
		!get_text(bytes, size, &offset, listing->gametype, P2P_LISTING_GAMETYPE_SIZE))
	{
		return 0;
	}
	if (offset + STAMP_SIZE > size)
		return 0;
	listing->kind = bytes[offset + STAMP_KIND];
	/* (OpenCE's 46: the bots apart, taken only when they fit; the map's
	format, an unknown one none) */
	listing->bot_count = bytes[offset + STAMP_POPULATION] == STAMP_POPULATION_SEPARATE_BOTS &&
		p2p_listing_population_fits(listing->player_count, bytes[offset + STAMP_BOTS], listing->maximum_player_count) ?
		bytes[offset + STAMP_BOTS] : -1;
	listing->map_format = bytes[offset + STAMP_MAP_FORMAT] <= P2P_MAP_MCC ? bytes[offset + STAMP_MAP_FORMAT] :
		P2P_MAP_UNKNOWN;
	/* (the title its host says, else none; another title's game is closed
	to this copy, and its own title's open, by that, else by the engine it
	says, never by its map: titles.h) */
	listing->title = titles_said_title(bytes[offset + STAMP_TITLE]);
	listing->version = (int)titles_version_for((unsigned int)listing->version,
		titles_of_listing(listing->title, listing->engine_type, 0), title_current());
	offset += STAMP_SIZE;
	if (offset + P2P_SIGNATURE_SIZE != size)
		return 0;
	listing->signed_size = offset;
	return 1;
}

static int listing_signed(const unsigned char *bytes, const struct listing *listing)
{
	unsigned char data[sizeof(signature_label) - 1 + MAXIMUM_LISTING_SIZE];

	memcpy(data, signature_label, sizeof(signature_label) - 1);
	memcpy(data + sizeof(signature_label) - 1, bytes, (size_t)listing->signed_size);
	return p2p_ed25519_verify(listing->key, data, (int)(sizeof(signature_label) - 1) + listing->signed_size,
		bytes + listing->signed_size);
}

/* ---------- hosting */

static void publish(void)
{
	lobby.listing_size = listing_make(lobby.listing, lobby.flags);
	lobby.published_time = p2p_now();
	lobby.republish_wanted = 0;
	p2p_signal_lobby_publish(lobby.listing, lobby.listing_size, 0);
}

/* a publish soon: at once if none was lately, else when TRIGGER_INTERVAL
has passed (plus jitter) */
static void republish_soon(unsigned long jitter)
{
	unsigned long earliest = lobby.published_time + TRIGGER_INTERVAL;
	unsigned long when = p2p_now() + jitter;

	if ((long)(earliest - when) > 0)
		when = earliest;
	if (!lobby.republish_wanted || (long)(lobby.republish_time - when) > 0)
		lobby.republish_time = when;
	lobby.republish_wanted = 1;
}

static void stop_listing(void)
{
	unsigned char tombstone[MAXIMUM_LISTING_SIZE];
	int size = listing_make(tombstone, _listing_closed);

	lobby.listed = 0;
	lobby.republish_wanted = 0;
	p2p_signal_lobby_publish(tombstone, size, 1);
	p2p_signal_lobby_topics(0, lobby.browsing);
	platform_log("Internet play: the game is no longer listed in the server browser");
}

static void update_hosting(const unsigned char *token, int player_count, int maximum_player_count)
{
	int want = token && lobby.public && config_boolean("network.public_lobby");

	if (lobby.listed && (!want || memcmp(token, lobby.token, P2P_TOKEN_SIZE)))
		stop_listing();
	if (!want)
		return;
	if (player_count != lobby.player_count || maximum_player_count != lobby.maximum_player_count)
	{
		lobby.player_count = player_count;
		lobby.maximum_player_count = maximum_player_count;
		if (lobby.listed)
			republish_soon(0);
	}
	if (!lobby.listed)
	{
		memcpy(lobby.token, token, P2P_TOKEN_SIZE);
		lobby.listed = 1;
		p2p_signal_lobby_topics(1, lobby.browsing);
		publish();
		platform_log("Internet play: the game is listed in everyone's server browser (public)");
		return;
	}
	if ((lobby.republish_wanted && (long)(p2p_now() - lobby.republish_time) >= 0) ||
		elapsed(lobby.published_time, REPUBLISH_INTERVAL) || (int)title_advertised_version((unsigned int)delta_legacy_announce()) != lobby.listing_version)
	{
		publish();
	}
}

void p2p_lobby_query_heard(void)
{
	if (lobby.listed)
	{
		unsigned short jitter;

		posix_random_bytes(&jitter, sizeof(jitter));
		republish_soon(jitter % QUERY_JITTER);
	}
}

/* the host's own slot was heard: anything but its listing is mended */
static void own_slot_heard(const unsigned char *payload, int size, int retained)
{
	struct listing listing;

	if (!lobby.listed || (size == lobby.listing_size && !memcmp(payload, lobby.listing, (size_t)size)))
		return;
	/* (an older listing of its own, forwarded live, is the echo of a publish
	before the last; as the slot's retained copy, the slot holds it) */
	if (!retained && listing_read(payload, size, &listing) && !memcmp(listing.key, p2p_signing_key(), P2P_KEY_SIZE) &&
		listing.sequence < lobby.sequence)
	{
		return;
	}
	republish_soon(0);
}

/* ---------- browsing */

static struct game *find_game(const unsigned char *key_hash)
{
	int index;

	for (index = 0; index < MAXIMUM_GAMES; index++)
	{
		if (lobby.games[index].used && !memcmp(lobby.games[index].key_hash, key_hash, P2P_KEY_HASH_SIZE))
			return &lobby.games[index];
	}
	return NULL;
}

static struct tombstone *find_tombstone(const unsigned char *key_hash)
{
	int index;

	for (index = 0; index < MAXIMUM_TOMBSTONES; index++)
	{
		struct tombstone *tombstone = &lobby.tombstones[index];

		if (tombstone->time && !elapsed(tombstone->time, TOMBSTONE_TIME) &&
			!memcmp(tombstone->key_hash, key_hash, P2P_KEY_HASH_SIZE))
		{
			return tombstone;
		}
	}
	return NULL;
}

static int identifier_failed(const unsigned char *identifier)
{
	int index;

	for (index = 0; index < lobby.failed_count; index++)
	{
		if (!memcmp(lobby.failed[index], identifier, P2P_IDENTIFIER_SIZE))
			return 1;
	}
	return 0;
}

/* whether a version is one this build joins; out-of-window listings are
kept, for the browser to mark, but never ahead of joinable ones */
static int version_joinable(int version)
{
	return version >= delta_legacy_minimum() && version <= delta_legacy_maximum();
}

/* a queued payload's version (its listing format's: bytes 3 and 4) */
static int queued_joinable(const unsigned char *payload, int size)
{
	return size >= MINIMUM_LISTING_SIZE && version_joinable(payload[3] << 8 | payload[4]);
}

/* whether a listing's header says a game of about now (its signature not
checked yet: the queue's intake and the queue read it alike). A slot's
retained copy: only one within RETAINED_WINDOW (a host that died left it,
and nothing cleared it); a live one: within LIVE_WINDOW, not one long gone,
published again by someone who kept it */
static int listing_current(const unsigned char *payload, int size, int retained)
{
	long difference, window = retained ? RETAINED_WINDOW : LIVE_WINDOW;

	if (size < MINIMUM_LISTING_SIZE || size > MAXIMUM_LISTING_SIZE || payload[0] != 'H' || payload[1] != 'L' ||
		payload[2] != LISTING_FORMAT)
	{
		return 0;
	}
	/* (the time: bytes 10 to 13) */
	difference = (long)(get_long(payload + 10) - (unsigned long)time(NULL));
	return difference <= window && difference >= -window;
}

/* (tools/p2p_lobby_check.c builds the lobby without the intake's checks too,
to show what they keep: 1 the time, 2 the version, 3 both) */
#ifndef P2P_LOBBY_INTAKE_CHECKS
#define P2P_LOBBY_INTAKE_CHECKS 3
#endif

void p2p_lobby_slot_heard(const char *hash_text, const unsigned char *payload, int size, int retained)
{
	unsigned char key_hash[P2P_KEY_HASH_SIZE];
	struct game *game;
	struct queued *queued;
	int index;

	if (strlen(hash_text) != 2 * P2P_KEY_HASH_SIZE || strspn(hash_text, "0123456789abcdef") != 2 * P2P_KEY_HASH_SIZE)
		return;
	for (index = 0; index < P2P_KEY_HASH_SIZE; index++)
	{
		unsigned int byte;

		sscanf(hash_text + 2 * index, "%2x", &byte);
		key_hash[index] = (unsigned char)byte;
	}
	{
		unsigned char own[P2P_KEY_HASH_SIZE];

		p2p_key_hash(p2p_public_key(), own);
		if (!memcmp(own, key_hash, P2P_KEY_HASH_SIZE))
			own_slot_heard(payload, size, retained);
	}
	/* (an emptied slot is no news: a wipe is not a delete) */
	if (!lobby.browsing || size < MINIMUM_LISTING_SIZE || size > MAXIMUM_LISTING_SIZE)
		return;
	/* the same listing again: heard, no work */
	game = find_game(key_hash);
	if (game && game->payload_size == size && !memcmp(game->payload, payload, (size_t)size))
	{
		game->heard_time = p2p_now();
		return;
	}
	/* (one out of its window takes no place in the queue) */
	if ((P2P_LOBBY_INTAKE_CHECKS & 1) && !listing_current(payload, size, retained))
		return;
	for (index = 0; index < lobby.queue_count; index++)
	{
		if (lobby.queue[index].size == size && !memcmp(lobby.queue[index].payload, payload, (size_t)size))
			return;
	}
	if (lobby.queue_count == MAXIMUM_QUEUED)
	{
		/* (full: a joinable listing takes the place of one that is not) */
		if (!(P2P_LOBBY_INTAKE_CHECKS & 2) || !queued_joinable(payload, size))
			return;
		for (index = lobby.queue_count - 1; index >= 0 && queued_joinable(lobby.queue[index].payload, lobby.queue[index].size);
			index--)
			;
		if (index < 0)
			return;
		memmove(lobby.queue + index, lobby.queue + index + 1, sizeof(*lobby.queue) * (size_t)(lobby.queue_count - index - 1));
		lobby.queue_count--;
	}
	queued = &lobby.queue[lobby.queue_count++];
	memcpy(queued->key_hash, key_hash, P2P_KEY_HASH_SIZE);
	memcpy(queued->payload, payload, (size_t)size);
	queued->size = size;
	queued->retained = retained;
}

/* a queued listing, its signature checked: taken or not */
static void listing_take(const struct queued *queued, const struct listing *listing)
{
	struct tombstone *tombstone = find_tombstone(queued->key_hash);
	struct game *game = find_game(queued->key_hash);
	struct p2p_listing *shown;
	unsigned char bytes[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	char text[2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];
	int index;

	if (tombstone && listing->sequence <= tombstone->sequence)
		return;
	if (game && listing->sequence <= game->sequence)
		return;
	if (listing->flags & _listing_closed)
	{
		if (!tombstone)
		{
			tombstone = &lobby.tombstones[lobby.next_tombstone];
			lobby.next_tombstone = (lobby.next_tombstone + 1) % MAXIMUM_TOMBSTONES;
			memcpy(tombstone->key_hash, queued->key_hash, P2P_KEY_HASH_SIZE);
		}
		tombstone->sequence = listing->sequence;
		tombstone->time = p2p_now() ? p2p_now() : 1;
		if (game)
			game->used = 0;
		return;
	}
	if (!game)
	{
		/* the room of one gone longest, if there is none free */
		for (index = 0; index < MAXIMUM_GAMES && lobby.games[index].used; index++)
			;
		if (index == MAXIMUM_GAMES)
		{
			int oldest = -1;
			int joinable = version_joinable(listing->version);

			/* (of those gone longest, one this build cannot join first; such a
			listing never takes a joinable one's room) */
			for (index = 0; index < MAXIMUM_GAMES; index++)
			{
				int theirs = version_joinable(lobby.games[index].listing.version);

				if (oldest < 0)
				{
					if (!theirs || joinable)
						oldest = index;
					continue;
				}
				if (version_joinable(lobby.games[oldest].listing.version) != theirs)
				{
					if (!theirs)
						oldest = index;
				}
				else if ((long)(lobby.games[index].heard_time - lobby.games[oldest].heard_time) < 0)
					oldest = index;
			}
			if (oldest < 0)
				return;
			index = oldest;
		}
		game = &lobby.games[index];
		if (!version_joinable(listing->version))
			platform_log("Internet play: a listing of network version %d is kept, to be marked (not joinable)", listing->version);
		memset(game, 0, sizeof(*game));
		memcpy(game->key_hash, queued->key_hash, P2P_KEY_HASH_SIZE);
		game->used = 1;
	}
	game->sequence = listing->sequence;
	game->heard_time = p2p_now();
	memcpy(game->payload, queued->payload, (size_t)queued->size);
	game->payload_size = queued->size;
	shown = &game->listing;
	shown->locked = (listing->flags & _listing_password) != 0;
	if (shown->locked)
	{
		/* (its invite once the password opens its token: p2p_listing_unlock) */
		shown->invite[0] = 0;
		memcpy(shown->key_hash, queued->key_hash, P2P_KEY_HASH_SIZE);
		memcpy(shown->signing_key, listing->key, P2P_KEY_SIZE);
		memcpy(shown->sealed_token, listing->sealed_token, P2P_SEALED_TOKEN_SIZE);
	}
	else
	{
		memcpy(bytes, queued->key_hash, P2P_KEY_HASH_SIZE);
		memcpy(bytes + P2P_KEY_HASH_SIZE, listing->token, P2P_TOKEN_SIZE);
		p2p_hex(bytes, sizeof(bytes), text);
		snprintf(shown->invite, sizeof(shown->invite), "halo://join/%s", text);
	}
	p2p_identifier_from_hash(queued->key_hash, shown->identifier);
	memcpy(shown->name, listing->name, sizeof(shown->name));
	memcpy(shown->name_utf8, listing->name_utf8, sizeof(shown->name_utf8));
	memcpy(shown->map, listing->map, sizeof(shown->map));
	memcpy(shown->gametype, listing->gametype, sizeof(shown->gametype));
	shown->player_count = (unsigned char)listing->player_count;
	shown->maximum_player_count = (unsigned char)listing->maximum_player_count;
	shown->engine_type = (unsigned char)listing->engine_type;
	shown->kind = listing->kind;
	shown->bot_count = (short)listing->bot_count;
	shown->map_format = (unsigned char)listing->map_format;
	shown->title = (unsigned char)listing->title;
	shown->open = (listing->flags & _listing_open) != 0;
	shown->in_progress = (listing->flags & _listing_in_progress) != 0;
	shown->has_teams = (listing->flags & _listing_has_teams) != 0;
	shown->dedicated = (listing->flags & (_listing_dedicated | _listing_dedicated_opence)) != 0;
	shown->opence_server = (unsigned char)delta_compat_opence_server_listing(listing->flags);
	shown->version = (unsigned short)listing->version;
	shown->ping = -1;
}

static void update_browsing(void)
{
	unsigned long start = p2p_now();
	int index;

	if (lobby.query_wanted)
	{
		lobby.query_wanted = 0;
		p2p_signal_lobby_query();
	}
	/* the queue, within the budget (one at least) */
	while (lobby.queue_count && (p2p_now() == start || !elapsed(start, VERIFY_BUDGET)))
	{
		struct queued queued;
		struct listing listing;
		unsigned char key_hash[P2P_KEY_HASH_SIZE];
		int good, first = 0;

		/* (the joinable ones first) */
		while (first < lobby.queue_count && !queued_joinable(lobby.queue[first].payload, lobby.queue[first].size))
			first++;
		if (first == lobby.queue_count)
			first = 0;
		queued = lobby.queue[first];
		memmove(lobby.queue + first, lobby.queue + first + 1, sizeof(*lobby.queue) * (size_t)(--lobby.queue_count - first));
		/* (a listing of a version this build cannot join is kept too, for the
		browser to mark: checked as any) */
		if (!listing_read(queued.payload, queued.size, &listing) ||
			!signing_key_hash(listing.key, key_hash) || memcmp(key_hash, queued.key_hash, P2P_KEY_HASH_SIZE))
		{
			continue;
		}
		/* (heard in its window, it may have left it since) */
		if (!listing_current(queued.payload, queued.size, queued.retained))
			continue;
		/* (the work, without the lock: the game's threads need not wait) */
		pthread_mutex_unlock(&p2p_lock);
		good = listing_signed(queued.payload, &listing);
		pthread_mutex_lock(&p2p_lock);
		if (good && lobby.browsing)
			listing_take(&queued, &listing);
	}
	if (lobby.queue_count && !lobby.browsing)
		lobby.queue_count = 0;
	for (index = 0; index < MAXIMUM_GAMES; index++)
	{
		if (lobby.games[index].used && elapsed(lobby.games[index].heard_time, GAME_EXPIRY))
			lobby.games[index].used = 0;
	}
}

/* ---------- p2p.c's side */

void p2p_lobby_update(const unsigned char *token, int player_count, int maximum_player_count)
{
	update_hosting(token, player_count, maximum_player_count);
	update_browsing();
}

int p2p_lobby_listed(void)
{
	return lobby.listed;
}

int p2p_lobby_open(void)
{
	return lobby.listed && !lobby.has_password;
}

int p2p_lobby_hosting_open(void)
{
	return lobby.public && !lobby.has_password;
}

void p2p_lobby_quit(void)
{
	if (!lobby.listed)
		return;
	stop_listing();
	/* (the game is ending: written now, not on the coming passes) */
	p2p_signal_lobby_quit();
}

/* ---------- the game's side */

void p2p_set_hosting_dedicated(int dedicated)
{
	pthread_mutex_lock(&p2p_lock);
	lobby.dedicated = dedicated ? 1 : 0;
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_set_hosting_public(int public)
{
	pthread_mutex_lock(&p2p_lock);
	/* (a new invite going private: p2p.c) */
	if (lobby.public && !public)
		p2p_new_invite_if_listed();
	lobby.public = public ? 1 : 0;
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_set_hosting_password(const char *password)
{
	unsigned char key[P2P_PASSWORD_KEY_SIZE];
	unsigned char join_key[P2P_PASSWORD_KEY_SIZE];
	int has_password = password && *password;

	/* (the keys take a while: not under the lock. The listing's, salted with
	the signing key as every browser opens it; the invite link's, salted with
	the key's hash, which the link holds) */
	if (has_password)
	{
		unsigned char hash[P2P_KEY_HASH_SIZE];

		p2p_password_key(password, p2p_signing_key(), key);
		p2p_key_hash(p2p_public_key(), hash);
		p2p_join_password_key(password, hash, join_key);
	}
	pthread_mutex_lock(&p2p_lock);
	if (has_password != lobby.has_password ||
		(has_password && !p2p_equal(key, lobby.password_key, P2P_PASSWORD_KEY_SIZE)))
	{
		/* (a new invite, listed or not: whoever has the old one, which
		joined without this password, cannot join with it; the new one is
		locked, and only the password opens it) */
		p2p_new_invite_for_password(has_password ? join_key : NULL);
		lobby.has_password = has_password;
		if (has_password)
			memcpy(lobby.password_key, key, sizeof(key));
		else
			memset(lobby.password_key, 0, sizeof(lobby.password_key));
		if (lobby.listed)
			republish_soon(0);
	}
	pthread_mutex_unlock(&p2p_lock);
	memset(key, 0, sizeof(key));
	memset(join_key, 0, sizeof(join_key));
}

void p2p_set_game_kind(int kind)
{
	kind &= 0xFF;
	if (kind == lobby.kind)
		return;
	pthread_mutex_lock(&p2p_lock);
	lobby.kind = kind;
	if (lobby.listed)
		republish_soon(0);
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_listing_population_fits(int people, int bots, int maximum)
{
	return bots >= 0 && people >= 0 && maximum > 0 && maximum <= P2P_LISTING_MAXIMUM_PLAYERS &&
		people + bots <= maximum;
}

void p2p_set_game_population(int bot_count, int map_format)
{
	int said = bot_count >= 0;

	bot_count = !said ? 0 : bot_count > 255 ? 255 : bot_count;
	if (map_format < P2P_MAP_UNKNOWN || map_format > P2P_MAP_MCC)
		map_format = P2P_MAP_UNKNOWN;
	/* (only the game's server writes these: unchanged, it need not wait
	for the lock) */
	if (said == lobby.population_said && bot_count == lobby.bot_count && map_format == lobby.map_format)
		return;
	pthread_mutex_lock(&p2p_lock);
	lobby.population_said = said;
	lobby.bot_count = bot_count;
	lobby.map_format = map_format;
	if (lobby.listed)
		republish_soon(0);
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_set_game_listing(const char *name, const char *map, const char *gametype, int engine_type, int open,
	int in_progress, int has_teams)
{
	char new_name[P2P_LISTING_NAME_SIZE + 1];
	char new_map[P2P_LISTING_MAP_SIZE + 1];
	char new_gametype[P2P_LISTING_GAMETYPE_SIZE + 1];
	int flags = (open ? _listing_open : 0) | (in_progress ? _listing_in_progress : 0) |
		(has_teams ? _listing_has_teams : 0) | (lobby.dedicated ? _listing_dedicated : 0);

	sanitize(new_name, P2P_LISTING_NAME_SIZE, name ? name : lobby.name, P2P_LISTING_NAME_SIZE);
	sanitize(new_map, P2P_LISTING_MAP_SIZE, map ? map : lobby.map, P2P_LISTING_MAP_SIZE);
	sanitize(new_gametype, P2P_LISTING_GAMETYPE_SIZE, gametype ? gametype : lobby.gametype,
		P2P_LISTING_GAMETYPE_SIZE);
	/* (only the game's server writes these: unchanged, it need not wait for
	the lock) */
	if (!strcmp(new_name, lobby.name) && !strcmp(new_map, lobby.map) && !strcmp(new_gametype, lobby.gametype) &&
		engine_type == lobby.engine_type && flags == lobby.flags)
	{
		return;
	}
	pthread_mutex_lock(&p2p_lock);
	memcpy(lobby.name, new_name, sizeof(lobby.name));
	memcpy(lobby.map, new_map, sizeof(lobby.map));
	memcpy(lobby.gametype, new_gametype, sizeof(lobby.gametype));
	lobby.engine_type = engine_type;
	lobby.flags = flags;
	if (lobby.listed)
		republish_soon(0);
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_lobby_browse(int on)
{
	pthread_mutex_lock(&p2p_lock);
	on = on && config_boolean("network.public_lobby") ? 1 : 0;
	if (on != lobby.browsing)
	{
		lobby.browsing = on;
		if (!on)
		{
			memset(lobby.games, 0, sizeof(lobby.games));
			lobby.queue_count = 0;
		}
		lobby.query_wanted = on;
		p2p_signal_lobby_topics(lobby.listed, on);
	}
	pthread_mutex_unlock(&p2p_lock);
}

void p2p_lobby_refresh(void)
{
	pthread_mutex_lock(&p2p_lock);
	if (lobby.browsing)
		lobby.query_wanted = 1;
	pthread_mutex_unlock(&p2p_lock);
}

int p2p_lobby_browsing(void)
{
	return lobby.browsing;
}

/* the order shown: the most players first; then those joining has not
failed, the open ones, and by name */
static int listing_order(const void *first, const void *second)
{
	const struct p2p_listing *a = first, *b = second;

	if (version_joinable(a->version) != version_joinable(b->version))
		return version_joinable(b->version) - version_joinable(a->version);
	if (a->player_count != b->player_count)
		return b->player_count - a->player_count;
	if (a->failed != b->failed)
		return a->failed - b->failed;
	if (a->open != b->open)
		return b->open - a->open;
	return strcmp(a->name, b->name);
}

int p2p_lobby_games(struct p2p_listing *games, int maximum_count)
{
	unsigned long heard_times[MAXIMUM_GAMES];
	unsigned char copies[MAXIMUM_GAMES];
	int count = 0, kept = 0;
	int index, pass;

	pthread_mutex_lock(&p2p_lock);
	/* (the games this build joins first: a full list does not leave them out
	for others) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < MAXIMUM_GAMES && count < maximum_count; index++)
		{
			if (!lobby.games[index].used || version_joinable(lobby.games[index].listing.version) != (pass == 0))
				continue;
			games[count] = lobby.games[index].listing;
			games[count].failed = (unsigned char)identifier_failed(games[count].identifier);
			heard_times[count] = lobby.games[index].heard_time;
			count++;
		}
	}
	pthread_mutex_unlock(&p2p_lock);
	/* a game listed under every version this client takes: once, at the
	newest (p2p_listing_hidden_copy) */
	for (index = 0; index < count; index++)
		copies[index] = (unsigned char)p2p_listing_hidden_copy(games, heard_times, count, index, delta_legacy_minimum(),
			delta_legacy_maximum());
	for (index = 0; index < count; index++)
	{
		if (!copies[index])
			games[kept++] = games[index];
	}
	qsort(games, (size_t)kept, sizeof(*games), listing_order);
	return kept;
}

int p2p_listing_unlock(struct p2p_listing *listing, const char *password)
{
	unsigned char key[P2P_PASSWORD_KEY_SIZE];
	unsigned char bytes[P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE];
	char text[2 * (P2P_KEY_HASH_SIZE + P2P_TOKEN_SIZE) + 1];
	int opened;

	if (!listing->locked)
		return 1;
	p2p_password_key(password ? password : "", listing->signing_key, key);
	memcpy(bytes, listing->key_hash, P2P_KEY_HASH_SIZE);
	opened = p2p_unseal_token(key, listing->signing_key, listing->sealed_token, bytes + P2P_KEY_HASH_SIZE);
	if (opened)
	{
		p2p_hex(bytes, sizeof(bytes), text);
		snprintf(listing->invite, sizeof(listing->invite), "halo://join/%s", text);
	}
	memset(key, 0, sizeof(key));
	memset(bytes, 0, sizeof(bytes));
	return opened;
}

void p2p_lobby_mark_failed(const unsigned char *identifier)
{
	pthread_mutex_lock(&p2p_lock);
	if (!identifier_failed(identifier) && lobby.failed_count < MAXIMUM_GAMES)
		memcpy(lobby.failed[lobby.failed_count++], identifier, P2P_IDENTIFIER_SIZE);
	pthread_mutex_unlock(&p2p_lock);
}
