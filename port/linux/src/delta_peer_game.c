/*
DELTA_PEER_GAME.C

The game's Delta Peer (delta_peer.h): one session, over a UDP socket of the
game's own Winsock layer (xnet.c), so that it goes where the game's traffic
goes: network.address binds it to the machine's loopback alias or
interface, and an invite's peers reach it through the invite tunnel (p2p.c
learns the socket's port when it is bound, as it does the game's, and a
datagram to a peer's virtual address goes onto the tunnel at once). A host
listens on DELTA_PEER_PORT; a client sends from a port the system picks.

The shared source calls the hooks from the network's main-thread idles
(network_server_manager.c, network_client_manager.c), under
HALO_GAME_BROWSER; network.protocol = "opence" turns all of it off.
*/

#include "platform.h"
#include "posix.h"
#include "port_config.h"
#include "halo_port_limits.h"
#include "halo_port_features.h" /* HALO_MCC */
#include "delta.h"
#include "delta_compat.h"
#include "delta_peer.h"
#include "delta_maps.h"
#include "halo_map_families.h"
#include "delta_moderation.h"
#include "delta_chat_game.h"
#include "server_badge.h"
#ifdef HALO_GAME_BROWSER
#include "browser.h"
#include "p2p.h"
#endif
#ifdef HALO_DELTA_PEER_IDENTITY
#include "identity.h"
#include "identity_key.h"
#include "networks_game.h"
#include "delta_profile.h"
#include "armor_unlock_rules.h"
#include <time.h>
/* (port/linux/game/profile_names.c's: the account a local player of this
machine proves as: 0 none, 1 the copy's own, 2 the one in account) */
int profile_names_local_account(int local_player, unsigned char *account);
#endif
#ifdef HALO_CONSOLE_PROFILE_ID
/* (the port's: this console's player ID while its player linked it to a
Delta profile, port/console/link/console_link.h, or put an identity file
on it) */
int console_profile_id(unsigned char *id);
#endif
#ifdef HALO_XBOX_CONSOLE
/* (the console's memory class, as log2 of megabytes: port/xbox/src/
xbox_memory.c) */
int xbox_memory_delta_class(void);
/* (port/xbox/include/xbox_player_key.h: the ID of the player key a player
put at D:\\game_list_player.key, if they did) */
int xbox_player_id(unsigned char *id);
#endif

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* updater.c's (server_platform.c's in the dedicated server) */
const char *updater_version(void);
/* the game's: the network game's map (main.c), a network game left at the
next frame (network_game_globals.c) and an error of the port's own text the
main menu shows next (ui_widget.c; the game's 16-bit wchar_t) */
char *main_get_multiplayer_map_name(void);
void network_game_abort(void);
void display_error_text_when_main_menu_loaded(const unsigned short *text);
/* whether this machine's file of a Halo PC map (<file>@ce, ...) is an
OpenSauce map whose header asks for something (port/linux/game/
opensauce_session.c) */
int opensauce_maps_named_flagged(const char *map_name);
/* the newest network version whose layout this build reads (port/linux/game/
network_rules.c) */
unsigned network_rules_layout_newest(void);
/* (and the game modes this build plays: NETWORK_RULES_MODES_PLAYED) */
#include "../game/network_rules.h"
#include "../game/game_assets.h"

/* (source/input/input.h's: boolean, a byte) */
unsigned char input_has_gamepad(short gamepad_index);

enum
{
	_role_none = 0,
	_role_client,
	_role_host
};

/* (the datagrams read: the rest's count and bytes, voice's count and bytes) */
static unsigned long delta_game_received[4];

static struct
{
	int ready;
	int protocol;
	struct delta_peer peer;
	int role;
	SOCKET socket;
	/* the socket's port (host order; 0: none open) */
	unsigned short port;
	/* a host whose port was taken said so once */
	int port_refused;
	/* the client's: the host's map (MAP) last checked against this
	machine's file, by its number (delta_peer_host_map) */
	delta_u32 map_checked;
	/* the host's moderation binding, when last read (its invite's) */
	unsigned long binding_time;
	int binding_read;
	/* the host's game's player traits (delta_peer_game_set_traits) */
	int has_traits;
	struct delta_wire_traits traits;
	/* the host's rules (delta_peer_game_set_host_rules) */
	int has_rules;
	struct delta_wire_host_rules rules;
	/* this machine's party tag, the Guide's (delta_peer_game_set_party_tag) */
	int has_party_tag;
	unsigned char party_tag[DELTA_WIRE_PARTY_TAG_SIZE];
	/* this machine's match ticket, the matchmaking client's
	(delta_peer_game_set_match_ticket); and, hosting, matchmaking mode */
	int has_match_ticket;
	unsigned char match_ticket[DELTA_WIRE_MATCH_TICKET_SIZE];
	int match_host;
	/* the host's advertisement has had the old layout (released clients
	before the tag read it): set once, kept */
	int advertised_old;
	/* the dedicated server's badge: when last looked at, and the
	certificate then (badge_size 0: none, or not good) */
	unsigned long badge_time;
	int badge_read;
	int badge_size;
	unsigned char badge[SERVER_BADGE_MAXIMUM_SIZE];
	/* (a client) its host's badge as the host proved it: 0 not known yet, 1
	proven (client_badge), -1 none */
	int client_badge_result;
	struct server_badge client_badge;
} delta_game = { 0 };

/* whether two settings' words are the same, case aside (ASCII; no
strings.h: Windows has none) */
static int same_word(const char *a, const char *b)
{
	for (;; a++, b++)
	{
		char x = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;
		char y = *b >= 'A' && *b <= 'Z' ? (char)(*b - 'A' + 'a') : *b;

		if (x != y)
			return 0;
		if (!x)
			return 1;
	}
}

/* ---------- this machine */

static int local_platform(void)
{
#if defined(HALO_DELTA_PLATFORM)
	/* (a port's own number, set by its build: -DHALO_DELTA_PLATFORM=
	_delta_platform_ps3, say; docs/delta/peer.md, "Platform numbers") */
	return HALO_DELTA_PLATFORM;
#elif defined(HALO_XBOX_CONSOLE)
	/* (before _WIN32: the console's build is a Windows target's too) */
	return _delta_platform_xbox;
#elif defined(HALO_XBOX360_CONSOLE)
	/* (before _WIN32 too, for the same reason) */
	return _delta_platform_xbox360;
#elif defined(HALO_WIIU_CONSOLE)
	return _delta_platform_wiiu;
#elif defined(HALO_STEAM_DECK)
	/* (the Steam Deck's own build, configure.py --steam-deck: SteamOS, 5,
	the number for the platform with a build of its own, in either mode) */
	return _delta_platform_steam_deck;
#elif defined(_WIN32)
	/* (the Windows build under Proton on the Deck: Steam sets SteamDeck=1
	there too) */
	const char *deck = getenv("SteamDeck");

	return deck && deck[0] == '1' ? _delta_platform_steam_deck : _delta_platform_pc_windows;
#elif defined(HALO_TVOS)
	/* (the iOS port's Apple TV build: HALO_IOS too, and an Apple target,
	so before both) */
	return _delta_platform_tvos;
#elif defined(HALO_IOS)
	/* (iPhone and iPad: an Apple target built as the Android guest is,
	HALO_ANDROID too, so before both) */
	return _delta_platform_ios;
#elif defined(__APPLE__)
	return _delta_platform_pc_macos;
#elif defined(HALO_ANDROID)
	/* (the Android game is a guest built as Linux code: HALO_ANDROID, not
	the NDK's __ANDROID__, is what it has; tools/android_build.py) */
	return _delta_platform_android;
#elif defined(__linux__)
	/* (Steam sets SteamDeck=1 in its games' environment on the Deck) */
	const char *deck = getenv("SteamDeck");

	return deck && deck[0] == '1' ? _delta_platform_steam_deck : _delta_platform_pc_linux;
#elif defined(HALO_UNIX_DELTA_PLATFORM)
	/* (the other Unix hosts': tools/unix64_build.py) */
	return HALO_UNIX_DELTA_PLATFORM;
#else
	return _delta_platform_unknown;
#endif
}

void delta_peer_platform_policy(int platform, struct delta_platform_key *key)
{
	/* the signed table's "platform_policy" section, once it has one,
	replaces the platform's row here; until then delta.h's defaults (in
	key) stand */
	(void)platform;
	(void)key;
}

static void game_platform_policy(void *context, int platform, struct delta_platform_key *key)
{
	(void)context;
	delta_peer_platform_policy(platform, key);
}

void delta_peer_local_key(struct delta_platform_key *key)
{
	const char *limits = config_string("network.platform_limits");
	int platform = local_platform();

	/* the platform policy's row for this platform (DELTA_PLATFORM_POLICY) */
	delta_platform_policy_default(platform, key);
	delta_peer_platform_policy(platform, key);
	key->platform = (unsigned char)platform;
	key->version = DELTA_PLATFORM_KEY_VERSION;
	key->flags = 0;
#ifdef HALO_XBOX_CONSOLE
	/* (the console's own memory: 64, 128 or 256 MB, 6, 7 or 8; the row's
	6 for one it cannot tell) */
	if (xbox_memory_delta_class())
		key->memory_class = (unsigned char)xbox_memory_delta_class();
#endif
#if defined(HALO_CONSOLE_PLAYERS) && HALO_CONSOLE_PLAYERS > 16
	/* a console build of more than 16 players (configure.py
	--console-players) claims its own count, whichever console it is. A
	host holds a key to its platform's row, never above it (delta_peer.c):
	the original Xbox's row hosts 16 and joins 32 unless its player sets
	network.platform_limits = "off"; the Xbox 360's and the Wii U's rows are
	32 (docs/delta/peer.md, Platform policy) */
	key->host_players = (unsigned char)HALO_CONSOLE_PLAYERS;
	key->join_players = (unsigned char)HALO_CONSOLE_PLAYERS;
	if (key->join_players_opt_in < key->join_players)
		key->join_players_opt_in = key->join_players;
#elif defined(HALO_CONSOLE_PLAYERS)
	/* a console build of 16 players or fewer joins no more than its tables
	hold, whatever its platform's row allows (the original Xbox's row joins
	32, for its builds of 32) */
	if (key->join_players > HALO_CONSOLE_PLAYERS)
		key->join_players = (unsigned char)HALO_CONSOLE_PLAYERS;
#endif
	/* (its player takes whatever the host runs: no caveat protects it) */
	if (same_word(limits, "off"))
		key->flags |= DELTA_PLATFORM_KEY_OPTED_IN;
#ifdef HALO_SERVER
	key->flags |= DELTA_PLATFORM_KEY_DEDICATED;
#endif
}

#ifdef HALO_GAME_BROWSER
static int hex_digit(char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return -1;
}

#endif

/* the profile's claim: this copy's public player ID (the site's), once the
copy is signed in to a Delta profile (browser_profile_linked: a copy that
never signed in sends no ID, which is the same in every game); the revision
is not known to the game yet (0). Other players' games show the profile's
public card by it. SHARE MY PROFILE is the site's own (the profile page
public), and changes nothing here */
static int local_profile(struct delta_wire_profile *profile)
{
#ifdef HALO_GAME_BROWSER
	char hex[2 * DELTA_WIRE_PLAYER_ID_SIZE + 8];
	int index;

	memset(profile, 0, sizeof(*profile));
	if (browser_headless() || !browser_profile_linked(NULL, 0) || !browser_player_id(hex, sizeof(hex)))
		return 0;
	for (index = 0; index < DELTA_WIRE_PLAYER_ID_SIZE; index++)
	{
		int high = hex_digit(hex[2 * index]);
		int low = high >= 0 ? hex_digit(hex[2 * index + 1]) : -1;

		if (low < 0)
			return 0;
		profile->player_id[index] = (unsigned char)(high << 4 | low);
	}
	return 1;
#else
	memset(profile, 0, sizeof(*profile));
#if defined(HALO_CONSOLE_PROFILE_ID)
	/* (only a console its player linked (Link Profile) or gave an identity
	file: on a console that is its signing in, as browser_profile_linked
	is on the desktop) */
	return console_profile_id(profile->player_id);
#elif defined(HALO_XBOX_CONSOLE)
	/* (only a copy the player gave an identity file: on a console the file
	being there is its signing in, as browser_profile_linked is on the
	desktop) */
	return xbox_player_id(profile->player_id);
#else
	return 0;
#endif
#endif
}

/* ---------- the session's needs */

static void game_send(void *context, delta_u32 ipv4, unsigned short port, const unsigned char *data, int size)
{
	struct sockaddr_in address;

	(void)context;
	if (!delta_game.port)
		return;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = halo_ws_htons(port);
	address.sin_addr.s_addr = (unsigned long)ipv4;
	/* (lost as a datagram may be: the handshake says HELLO again) */
	halo_ws_sendto(delta_game.socket, (const char *)data, size, 0, (const struct sockaddr *)&address,
		sizeof(address));
}

static void game_log(void *context, const char *text)
{
	(void)context;
	platform_log("%s", text);
}

static delta_u32 game_random(void *context)
{
	delta_u32 value = 0;

	(void)context;
	posix_random_bytes(&value, sizeof(value));
	return value;
}

#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_HTTPS)
/* (the console without HTTPS keeps no signed legacy table: nothing is
disabled) */
static int game_capability_disabled(void *context, int capability)
{
	(void)context;
	(void)capability;
	return 0;
}
#else
/* the legacy table's kill switch (a console with HTTPS fetches the table
itself: delta_legacy_refresh) */
static int game_capability_disabled(void *context, int capability)
{
	(void)context;
	return delta_capability_disabled(capability);
}
#endif

#ifdef HALO_XBOX_CONSOLE
/* the console takes no legacy table from a host, nor relays one (the table
buffers, delta_peer.h, are not in its 64 MB): it says so (TABLE_HAVE with
DELTA_WIRE_TABLE_NONE), and a host does not send it one */
static delta_u32 game_legacy_table_serial(void *context)
{
	(void)context;
	return DELTA_WIRE_TABLE_NONE;
}
#else
/* the legacy table's relay: delta.c's table (none taken or sent with a
local table in use, or no key) */
static delta_u32 game_legacy_table_serial(void *context)
{
	(void)context;
	return delta_legacy_relay() ? delta_legacy_serial() : DELTA_WIRE_TABLE_NONE;
}

static int game_legacy_table_signed(void *context, unsigned char *buffer, int size)
{
	(void)context;
	return delta_legacy_relay() ? delta_legacy_signed((char *)buffer, size) : 0;
}

static int game_legacy_table_offer(void *context, const unsigned char *table, int size)
{
	(void)context;
	return delta_legacy_relay() && delta_legacy_offer((const char *)table, size);
}
#endif

/* moderation: the moderator key's signature (browser.c's; signed only when
the player acts); a copy without a player key signs with its device key
when its certificate may moderate (the role is its verified account's) */
static int game_moderation_sign(void *context, const unsigned char *message, int size, unsigned char *key,
	unsigned char *signature)
{
	(void)context;
#ifdef HALO_GAME_BROWSER
	if (browser_moderator_sign(message, size, key, signature))
		return 1;
#ifdef HALO_DELTA_IDENTITY
	return browser_identity_moderator_sign(message, size, key, signature);
#else
	return 0;
#endif
#else
	(void)message;
	(void)size;
	(void)key;
	(void)signature;
	return 0;
#endif
}

/* the binding a host's challenge must carry: a host reached through the
invite tunnel (its virtual address, 100.64.0.0/10) is the invite's, whose
first 32 hex digits are its key's hash; a host on the LAN binds nothing */
static int game_moderation_binding(void *context, delta_u32 host_ipv4, char *binding, int size)
{
	unsigned char bytes[4];

	(void)context;
	memcpy(bytes, &host_ipv4, sizeof(bytes));
	if (!(bytes[0] == 100 && (bytes[1] & 0xC0) == 64))
		return 0;
#ifdef HALO_GAME_BROWSER
	{
		char invite[128];

		if (size > 32 && p2p_joined_invite(invite, (int)sizeof(invite)) && strlen(invite) >= 32)
		{
			memcpy(binding, invite, 32);
			binding[32] = 0;
			return 1;
		}
	}
#else
	(void)binding;
	(void)size;
#endif
	return -1;
}

/* a new revocation list: every verified player kept is checked against it
on this frame, instead of within the minute */
static void identity_revoked_changed(void)
{
#ifdef HALO_DELTA_PEER_IDENTITY
	static int changes;
	int now_changes = browser_identity_revoked_changes();

	static unsigned long networks_seen;
	unsigned long networks_now = networks_generation();

	/* (and a newer list of networks: a network no longer trusted shows its
	players by their game names again) */
	if (now_changes != changes || networks_now != networks_seen)
	{
		changes = now_changes;
		networks_seen = networks_now;
		delta_peer_identity_recheck(&delta_game.peer);
	}
#endif
}

#ifdef HALO_DELTA_PEER_IDENTITY
/* verified names (docs/delta/peer.md, Verified names): a proof checked, as a host
and as a client of a relayed card: the chain to the root keys, the dates by
this machine's clock, play, the revocation list this copy last fetched, and
the device key's signature of the host's nonce, binding, machine, local
player, serial and tag */
static int game_identity_check(void *context, const struct delta_wire_id_proof *proof, const unsigned char *nonce,
	const char *binding, int binding_length, int machine_index, unsigned long age, struct delta_peer_identity *identity)
{
	struct identity_device device;
	unsigned char message[IDENTITY_PROOF_MESSAGE_MOST], roots[NETWORKS_ROOTS_MOST][NETWORKS_KEY_SIZE];
	char network[NETWORKS_DOMAIN_SIZE];
	time_t now = time(NULL);
	int size, root_count = 0, which;

	(void)context;
	/* (signed lately by the signer's clock, as this machine's has it: an old
	proof is never taken into a later game) */
	if (now <= 0 || !identity_parse_device(proof->certificate, proof->certificate_length, &device) ||
		(proof->tag_length && !identity_tag_valid(proof->tag, proof->tag_length)) ||
		!identity_proof_fresh(proof->time, (unsigned long)now, age))
	{
		return 0;
	}
	/* (its network: the trusted one whose root key signed its issuer
	certificate, the home network's first; then the chain checked as ever,
	with that network's root keys alone. Today's certificates are the home
	network's, checked against its built-in keys exactly as before) */
	which = networks_check_issuer(proof->issuer, machine_index, (unsigned long)now, network, roots, &root_count);
	if (!which)
		return 0;
	size = identity_proof_message(nonce, binding, binding_length, machine_index, proof->local_player, device.serial,
		proof->flags, proof->time, proof->tag, proof->tag_length, message);
	if (size <= 0 || identity_check_proof(proof->issuer, IDENTITY_ISSUER_SIZE, proof->certificate,
		proof->certificate_length, (const unsigned char (*)[IDENTITY_KEY_SIZE])roots, root_count, NULL,
		(unsigned long)now, message, size, proof->signature, &device) != IDENTITY_OK)
	{
		return 0;
	}
	/* (the home network's revocation list; another network's isn't read in
	this version: its 7-day certificates are the limit) */
	if (which == 1 && browser_identity_revoked(device.device_id))
		return 0;
	memset(identity, 0, sizeof(*identity));
	snprintf(identity->network, sizeof(identity->network), "%s", network);
	identity->other_network = which == 2;
	memcpy(identity->account, device.account, sizeof(identity->account));
	memcpy(identity->device_id, device.device_id, sizeof(identity->device_id));
	memcpy(identity->device_key, device.public_key, sizeof(identity->device_key));
	snprintf(identity->handle, sizeof(identity->handle), "%s", device.handle);
	/* (the name shows only as the handle in other capitals: anything else a
	proof says is no name of this account's) */
	if (identity_tag_is_handle(proof->tag, device.handle))
		snprintf(identity->tag, sizeof(identity->tag), "%s", proof->tag);
	identity->platform = device.platform;
	identity->flags = device.flags;
	identity->capabilities = (delta_u32)device.capabilities;
	return 1;
}
#endif

#ifdef HALO_DELTA_IDENTITY
/* the certificate a local player proves with (its Halo profile's choice:
profile_names_local_account's) and the name it shows, the handle in the
capitals the profile picked, as the site last answered (none: the handle):
1 when this copy holds an in-date certificate with a profile for that
account. A signed-in player always shows who they are in a game (their
verified name, plate, grants and badges): SHARE MY PROFILE is only whether
their profile page is public on the site (#4768) */
static int local_certificate(int choice, const unsigned char *account, unsigned char *certificate,
	int *certificate_size, unsigned char *issuer, struct identity_device *device, char *tag, int *tag_length)
{
	static struct browser_profile_status status;
	static struct delta_profile profile;
	int length;

	if (!choice || browser_headless() ||
		!browser_identity_card(choice == 2 ? account : NULL, certificate, certificate_size, issuer, device) ||
		!device->handle[0])
	{
		return 0;
	}
	*tag_length = 0;
	tag[0] = 0;
	browser_profile_get(&status, &profile);
	length = (int)strlen(profile.display);
	if (!strcmp(profile.handle, device->handle) && identity_tag_valid(profile.display, length) &&
		identity_tag_is_handle(profile.display, device->handle))
	{
		memcpy(tag, profile.display, (size_t)length);
		tag[length] = 0;
		*tag_length = length;
	}
	return 1;
}

/* a local player's proof (with proof NULL, only whether it would): its
Halo profile is signed in (not a guest: profile_names_local_account) and
local_certificate has one for it */
static int game_identity_prove(void *context, int local_player, const unsigned char *nonce, const char *binding,
	int binding_length, int machine_index, int flags, struct delta_wire_id_proof *made)
{
	struct identity_device device;
	unsigned char account[IDENTITY_ID_SIZE], message[IDENTITY_PROOF_MESSAGE_MOST];
	unsigned char certificate[IDENTITY_DEVICE_MOST], issuer[IDENTITY_ISSUER_SIZE];
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
	int choice, certificate_size, size, tag_length;

	(void)context;
	choice = profile_names_local_account(local_player, account);
	if (!local_certificate(choice, account, certificate, &certificate_size, issuer, &device, tag, &tag_length))
		return 0;
	if (!made)
		return 1;
	memset(made, 0, sizeof(*made));
	made->local_player = local_player;
	made->certificate_length = certificate_size;
	memcpy(made->certificate, certificate, (size_t)certificate_size);
	memcpy(made->issuer, issuer, IDENTITY_ISSUER_SIZE);
	memcpy(made->tag, tag, (size_t)tag_length);
	made->tag_length = tag_length;
	made->flags = flags;
	made->time = (delta_u32)time(NULL);
	size = identity_proof_message(nonce, binding, binding_length, machine_index, local_player, device.serial,
		made->flags, made->time, made->tag, made->tag_length, message);
	return size > 0 && browser_identity_sign(message, size, made->signature, NULL);
}
#endif

int delta_peer_game_linked_name(int choice, const unsigned char *account, char *name, int size)
{
#ifdef HALO_DELTA_IDENTITY
	struct identity_device device;
	unsigned char certificate[IDENTITY_DEVICE_MOST], issuer[IDENTITY_ISSUER_SIZE];
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
	int certificate_size, tag_length;

	if (size <= 0 ||
		!local_certificate(choice, account, certificate, &certificate_size, issuer, &device, tag, &tag_length))
	{
		return 0;
	}
	snprintf(name, (size_t)size, "%s", tag_length ? tag : device.handle);
	return 1;
#else
	(void)choice;
	(void)account;
	(void)name;
	(void)size;
	return 0;
#endif
}

/* nameplates (docs/delta/link.md, "Nameplates"): the plate behind a
player's name in a title's lobby, a grant (CPLT) of the network's issuer
for the player's account. A local player's grant is the one that came with
this copy's certificate, for the account its Halo profile proves as; the
host takes a player's plate only when the grant checks against the home
network's root keys and names the account the player proved, on Delta */

/* (a player's checked card: defined below, with the machine queries) */
int delta_peer_game_player_identity(int machine_index, int local_player, struct delta_peer_identity *identity);

int delta_peer_game_local_nameplate(int local_player, int title, unsigned char *grant, unsigned char *issuer)
{
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	struct identity_device device;
	struct identity_nameplate nameplate;
	unsigned char account[IDENTITY_ID_SIZE], certificate[IDENTITY_DEVICE_MOST], card_issuer[IDENTITY_ISSUER_SIZE];
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
	int choice, certificate_size, tag_length;

	choice = profile_names_local_account(local_player, account);
	if (!local_certificate(choice, account, certificate, &certificate_size, card_issuer, &device, tag, &tag_length))
	{
		const char *log = getenv("HALO_NAMEPLATE_LOG");

		/* (HALO_NAMEPLATE_LOG=2 alone: said every time a lobby asks) */
		if (log && log[0] == '2')
			platform_log("nameplate: local player %d: no certificate it proves with (profile %d)", local_player, choice);
		return 0;
	}
	if (!browser_identity_nameplate(title, grant, issuer) ||
		!identity_parse_nameplate(grant, IDENTITY_NAMEPLATE_SIZE, &nameplate) ||
		memcmp(nameplate.account, device.account, IDENTITY_ID_SIZE))
	{
		return 0;
	}
#ifdef HALO_IDENTITY_TEST_KEY
	/* (a test's build alone: HALO_NAMEPLATE_TEST_TAMPER=N sends plate N in the
	grant's place, its signature as it was, for the host to refuse) */
	if (getenv("HALO_NAMEPLATE_TEST_TAMPER"))
		grant[6] = (unsigned char)atoi(getenv("HALO_NAMEPLATE_TEST_TAMPER"));
#endif
	return 1;
#else
	(void)local_player;
	(void)title;
	(void)grant;
	(void)issuer;
	return 0;
#endif
}

#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
/* (HALO_NAMEPLATE_LOG: why a grant was not taken, never its bytes) */
static void nameplate_say(int machine_index, int local_player, const char *why)
{
	if (getenv("HALO_NAMEPLATE_LOG"))
		platform_log("nameplate: machine %d player %d: %s: plain", machine_index, local_player, why);
}
#endif

int delta_peer_game_nameplate_check(int machine_index, int local_player, int own, int title, const unsigned char *grant,
	const unsigned char *issuer_data)
{
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	struct identity_issuer issuer;
	struct identity_nameplate nameplate;
	unsigned char account[IDENTITY_ID_SIZE];
	const unsigned char (*roots)[NETWORKS_KEY_SIZE];
	time_t now = time(NULL);
	int root_count;
	int unbound = 0;

	if (now <= 0 || !grant || !issuer_data || !delta_peer_game_on_delta())
		return -1;
#ifdef HALO_IDENTITY_TEST_KEY
	/* (a test's build alone: HALO_NAMEPLATE_TEST_UNBOUND=1 takes a system link
	game's unbound proofs, for loopback tests, which host no internet game) */
	unbound = getenv("HALO_NAMEPLATE_TEST_UNBOUND") != NULL;
#endif
	/* (plates in a bound game alone - an internet game's, its proofs bound
	to its host -: on system link and offline, everyone's plain, the host's
	own players too) */
	if (!delta_game.peer.moderation_binding_length && !unbound)
		return -1;
	if (own)
	{
		struct identity_device device;
		unsigned char certificate[IDENTITY_DEVICE_MOST], card_issuer[IDENTITY_ISSUER_SIZE];
		char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
		int choice, certificate_size, tag_length;

		choice = profile_names_local_account(local_player, account);
		if (!local_certificate(choice, account, certificate, &certificate_size, card_issuer, &device, tag, &tag_length))
		{
			nameplate_say(machine_index, local_player, "no certificate of its own to check it by");
			return -1;
		}
		memcpy(account, device.account, sizeof(account));
	}
	else
	{
		struct delta_peer_identity identity;

		/* (a bound proof of this network's alone: an unbound card could be
		another game's, replayed) */
		if (!delta_peer_game_player_identity(machine_index, local_player, &identity) || (!identity.bound && !unbound) ||
			identity.other_network)
		{
			nameplate_say(machine_index, local_player, "no bound proof of this network's");
			return -1;
		}
		memcpy(account, identity.account, sizeof(account));
	}
	roots = networks_home_roots(&root_count);
	if (identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE, roots, root_count, (unsigned long)now, &issuer) !=
			IDENTITY_OK ||
		identity_check_nameplate(grant, IDENTITY_NAMEPLATE_SIZE, &issuer, (unsigned long)now, &nameplate) != IDENTITY_OK ||
		nameplate.title != title || memcmp(nameplate.account, account, sizeof(account)) || nameplate.plate < 0 ||
		nameplate.plate > 7)
	{
		nameplate_say(machine_index, local_player, "a grant that doesn't check");
		return -1;
	}
	return nameplate.plate;
#else
	(void)machine_index;
	(void)local_player;
	(void)own;
	(void)title;
	(void)grant;
	(void)issuer_data;
	return -1;
#endif
}

int delta_peer_game_local_plate(int local_player, int title)
{
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	unsigned char grant[IDENTITY_NAMEPLATE_SIZE], issuer_data[IDENTITY_ISSUER_SIZE];
	struct identity_issuer issuer;
	struct identity_nameplate nameplate;
	const unsigned char (*roots)[NETWORKS_KEY_SIZE];
	time_t now = time(NULL);
	int root_count;

	/* (the grant the local player proves with, its account already the
	certificate's: checked against the home network's keys as a host
	checks it, with no game) */
	if (now <= 0 || !delta_peer_game_local_nameplate(local_player, title, grant, issuer_data))
		return -1;
	roots = networks_home_roots(&root_count);
	if (identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE, roots, root_count, (unsigned long)now, &issuer) !=
			IDENTITY_OK ||
		identity_check_nameplate(grant, IDENTITY_NAMEPLATE_SIZE, &issuer, (unsigned long)now, &nameplate) != IDENTITY_OK ||
		nameplate.title != title || nameplate.plate < 0 || nameplate.plate > 7)
	{
		return -1;
	}
	return nameplate.plate;
#else
	(void)local_player;
	(void)title;
	return -1;
#endif
}

#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY) && defined(HALO_IDENTITY_TEST_KEY)
/* (a test's build alone, identity_key.h's root keys a test's: never the real
keys) HALO_ARMOR_STAFF_TEST names, for each of this machine's local players
in turn, split by ";", a file of a test-signed issuer certificate and device
certificate in hex, a line each (developer_flames.c's HALO_DEVELOPER_FLAMES_TEST
files), or nothing for none: that player's own certificate, checked as one */
static FILE *staff_test_open(const char *path)
{
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, "r");
#pragma pop_macro("fopen")
}

static int staff_test_card(int local_player, unsigned long *capabilities)
{
	const char *list = getenv("HALO_ARMOR_STAFF_TEST");
	char path[512], line[2][1024];
	unsigned char issuer_data[IDENTITY_ISSUER_SIZE], device_data[IDENTITY_DEVICE_MOST];
	struct identity_issuer issuer;
	struct identity_device device;
	FILE *file;
	size_t path_length;
	int length[2], index;

	for (index = 0; list && index < local_player; index++)
	{
		list = strchr(list, ';');
		if (list)
			list++;
	}
	if (!list || !(path_length = strcspn(list, ";")) || path_length >= sizeof(path))
		return 0;
	memcpy(path, list, path_length);
	path[path_length] = 0;
	if (!(file = staff_test_open(path)))
		return 0;
	for (index = 0; index < 2; index++)
	{
		if (!fgets(line[index], sizeof(line[index]), file))
			line[index][0] = 0;
		length[index] = (int)strcspn(line[index], "\r\n");
	}
	fclose(file);
	if (length[0] != 2 * IDENTITY_ISSUER_SIZE || length[1] % 2 || length[1] / 2 > IDENTITY_DEVICE_MOST ||
		!identity_unhex(line[0], length[0], issuer_data, IDENTITY_ISSUER_SIZE) ||
		!identity_unhex(line[1], length[1], device_data, length[1] / 2) ||
		identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE,
			(const unsigned char (*)[IDENTITY_KEY_SIZE])identity_root_keys, IDENTITY_ROOT_KEY_COUNT,
			(unsigned long)time(NULL), &issuer) != IDENTITY_OK ||
		identity_check_device(device_data, length[1] / 2, &issuer, (unsigned long)time(NULL), &device) != IDENTITY_OK)
	{
		return 0;
	}
	*capabilities = device.capabilities;
	return 1;
}
#endif

/* armor unlocks (docs/delta/link.md, "Device identity": account marks; Halo
3's staff armor, port/linux/src/armor_unlock_rules.h): whether a player of
the game proves staff - an account mark (developer, tester, owner) on a
device certificate of this build's own network, checked against the home
network's root keys. own: one of this machine's, local_player its local
player, from its own certificate (offline too); else the machine's player as
its checked card says. In a game whose proofs are bound to its host (an
internet game's) the card must be bound; on system link, where none are, a
checked card of this network's counts unbound (Milenko, 12-26: signed proofs
are trusted there). Nothing that doesn't check is staff */
int delta_peer_game_player_staff(int machine_index, int local_player, int own)
{
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	unsigned long capabilities = 0;

	if (own)
	{
		struct identity_device device;
		struct identity_issuer issuer;
		struct identity_device checked;
		unsigned char account[IDENTITY_ID_SIZE], certificate[IDENTITY_DEVICE_MOST], issuer_data[IDENTITY_ISSUER_SIZE];
		char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
		const unsigned char (*roots)[NETWORKS_KEY_SIZE];
		int choice, certificate_size, tag_length, root_count;
		time_t now = time(NULL);

#ifdef HALO_IDENTITY_TEST_KEY
		if (getenv("HALO_ARMOR_STAFF_TEST"))
			return staff_test_card(local_player, &capabilities) && armor_unlock_marked(capabilities);
#endif
		choice = profile_names_local_account(local_player, account);
		if (now <= 0 ||
			!local_certificate(choice, account, certificate, &certificate_size, issuer_data, &device, tag, &tag_length))
		{
			return 0;
		}
		roots = networks_home_roots(&root_count);
		if (identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE, roots, root_count, (unsigned long)now, &issuer) !=
				IDENTITY_OK ||
			identity_check_device(certificate, certificate_size, &issuer, (unsigned long)now, &checked) != IDENTITY_OK)
		{
			return 0;
		}
		capabilities = checked.capabilities;
	}
	else
	{
		struct delta_peer_identity identity;

		if (!delta_peer_game_player_identity(machine_index, local_player, &identity) || identity.other_network ||
			(!identity.bound && delta_game.peer.moderation_binding_length))
		{
			return 0;
		}
		capabilities = (unsigned long)identity.capabilities;
	}
	return armor_unlock_marked(capabilities);
#else
	(void)machine_index;
	(void)local_player;
	(void)own;
	return 0;
#endif
}

#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY) && defined(HALO_IDENTITY_TEST_KEY)
/* (a test's build alone, identity_key.h's root keys a test's: never the real
keys) HALO_ARMOR_GRANT_TEST names, for each of this machine's local players
in turn, split by ";", a file of a test-signed issuer certificate, device
certificate and grants in hex, a line each, or nothing for none: that
player's own grant of the title, checked as one */
static int grant_test_record(int local_player, int title, unsigned long *unlocks, unsigned long *roles,
	unsigned char *record, unsigned char *record_issuer)
{
	const char *list = getenv("HALO_ARMOR_GRANT_TEST");
	char path[512], line[2 + IDENTITY_GRANTS_MOST][1024];
	unsigned char issuer_data[IDENTITY_ISSUER_SIZE], device_data[IDENTITY_DEVICE_MOST], grant_data[IDENTITY_GRANT_SIZE];
	struct identity_issuer issuer;
	struct identity_device device;
	struct identity_grant grant;
	unsigned long now = (unsigned long)time(NULL);
	FILE *file;
	size_t path_length;
	int length[2 + IDENTITY_GRANTS_MOST], index;

	for (index = 0; list && index < local_player; index++)
	{
		list = strchr(list, ';');
		if (list)
			list++;
	}
	if (!list || !(path_length = strcspn(list, ";")) || path_length >= sizeof(path))
		return 0;
	memcpy(path, list, path_length);
	path[path_length] = 0;
	if (!(file = staff_test_open(path)))
		return 0;
	for (index = 0; index < 2 + IDENTITY_GRANTS_MOST; index++)
	{
		if (!fgets(line[index], sizeof(line[index]), file))
			line[index][0] = 0;
		length[index] = (int)strcspn(line[index], "\r\n");
	}
	fclose(file);
	if (length[0] != 2 * IDENTITY_ISSUER_SIZE || length[1] % 2 || length[1] / 2 > IDENTITY_DEVICE_MOST ||
		!identity_unhex(line[0], length[0], issuer_data, IDENTITY_ISSUER_SIZE) ||
		!identity_unhex(line[1], length[1], device_data, length[1] / 2) ||
		identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE,
			(const unsigned char (*)[IDENTITY_KEY_SIZE])identity_root_keys, IDENTITY_ROOT_KEY_COUNT, now, &issuer) != IDENTITY_OK ||
		identity_check_device(device_data, length[1] / 2, &issuer, now, &device) != IDENTITY_OK)
	{
		return 0;
	}
	for (index = 2; index < 2 + IDENTITY_GRANTS_MOST; index++)
	{
		if (length[index] == 2 * IDENTITY_GRANT_SIZE &&
			identity_unhex(line[index], length[index], grant_data, IDENTITY_GRANT_SIZE) &&
			identity_check_grant(grant_data, IDENTITY_GRANT_SIZE, &issuer, now, &grant) == IDENTITY_OK &&
			grant.title == title && !memcmp(grant.account, device.account, IDENTITY_ID_SIZE))
		{
			*unlocks = grant.unlocks;
			*roles = grant.roles;
			if (record)
				memcpy(record, grant_data, IDENTITY_GRANT_SIZE);
			if (record_issuer)
				memcpy(record_issuer, issuer_data, IDENTITY_ISSUER_SIZE);
			return 1;
		}
	}
	return 0;
}

static int grant_test(int local_player, int title, unsigned long *unlocks, unsigned long *roles)
{
	return grant_test_record(local_player, title, unlocks, roles, NULL, NULL);
}
#endif

int delta_peer_game_local_grant(int local_player, int title, unsigned long *unlocks, unsigned long *roles)
{
	*unlocks = *roles = 0;
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	{
		struct identity_device device;
		struct identity_issuer issuer;
		struct identity_grant grant;
		unsigned char account[IDENTITY_ID_SIZE], certificate[IDENTITY_DEVICE_MOST], card_issuer[IDENTITY_ISSUER_SIZE];
		unsigned char grant_data[IDENTITY_GRANT_SIZE], issuer_data[IDENTITY_ISSUER_SIZE];
		char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
		const unsigned char (*roots)[NETWORKS_KEY_SIZE];
		int choice, certificate_size, tag_length, root_count;
		time_t now = time(NULL);

#ifdef HALO_IDENTITY_TEST_KEY
		if (getenv("HALO_ARMOR_GRANT_TEST"))
			return grant_test(local_player, title, unlocks, roles);
#endif
		choice = profile_names_local_account(local_player, account);
		if (now <= 0 ||
			!local_certificate(choice, account, certificate, &certificate_size, card_issuer, &device, tag, &tag_length) ||
			!browser_identity_grant(title, grant_data, issuer_data))
		{
			return 0;
		}
		roots = networks_home_roots(&root_count);
		if (identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE, roots, root_count, (unsigned long)now, &issuer) !=
				IDENTITY_OK ||
			identity_check_grant(grant_data, IDENTITY_GRANT_SIZE, &issuer, (unsigned long)now, &grant) != IDENTITY_OK ||
			grant.title != title || memcmp(grant.account, device.account, IDENTITY_ID_SIZE))
		{
			return 0;
		}
		*unlocks = grant.unlocks;
		*roles = grant.roles;
		return 1;
	}
#else
	(void)local_player;
	(void)title;
	return 0;
#endif
}

int delta_peer_game_local_grant_record(int local_player, int title, unsigned char *grant_data, unsigned char *issuer_data)
{
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	struct identity_device device;
	struct identity_grant grant;
	unsigned char account[IDENTITY_ID_SIZE], certificate[IDENTITY_DEVICE_MOST], card_issuer[IDENTITY_ISSUER_SIZE];
	char tag[DELTA_WIRE_IDENTITY_TAG_SIZE + 1];
	int choice, certificate_size, tag_length;

#ifdef HALO_IDENTITY_TEST_KEY
	if (getenv("HALO_ARMOR_GRANT_TEST"))
	{
		unsigned long unlocks, roles;

		return grant_test_record(local_player, title, &unlocks, &roles, grant_data, issuer_data);
	}
#endif
	/* (the grant that came with the certificate this player proves with, for
	its account: the host checks it again, against the card) */
	choice = profile_names_local_account(local_player, account);
	if (!local_certificate(choice, account, certificate, &certificate_size, card_issuer, &device, tag, &tag_length) ||
		!browser_identity_grant(title, grant_data, issuer_data) ||
		!identity_parse_grant(grant_data, IDENTITY_GRANT_SIZE, &grant) ||
		memcmp(grant.account, device.account, IDENTITY_ID_SIZE))
	{
		return 0;
	}
	return 1;
#else
	(void)local_player;
	(void)title;
	(void)grant_data;
	(void)issuer_data;
	return 0;
#endif
}

int delta_peer_game_player_grant(int machine_index, int local_player, int title, const unsigned char *grant_data,
	const unsigned char *issuer_data, unsigned long *unlocks)
{
	*unlocks = 0;
#if defined(HALO_DELTA_IDENTITY) && defined(HALO_DELTA_PEER_IDENTITY)
	{
		struct delta_peer_identity identity;
		struct identity_grant grant;
		const unsigned char (*roots)[NETWORKS_KEY_SIZE];
		time_t now = time(NULL);
		int root_count, result;

		if (now <= 0 || !grant_data || !issuer_data)
			return 0;
		/* (the player's checked card, as the account marks are: bound in an
		internet game, a checked card of this network's on system link) */
		if (!delta_peer_game_player_identity(machine_index, local_player, &identity) || identity.other_network ||
			(!identity.bound && delta_game.peer.moderation_binding_length))
		{
			return 0;
		}
		roots = networks_home_roots(&root_count);
		result = identity_check_account_grant(grant_data, issuer_data, roots, root_count, (unsigned long)now, title,
			identity.account, &grant);
		if (result != IDENTITY_OK)
		{
			if (getenv("HALO_H3_ARMOR_LOG"))
				platform_log("h3 armor: machine %d player %d: a grant that doesn't check (%d): none", machine_index,
					local_player, result);
			return 0;
		}
		*unlocks = grant.unlocks;
		return 1;
	}
#else
	(void)machine_index;
	(void)local_player;
	(void)title;
	(void)grant_data;
	(void)issuer_data;
	return 0;
#endif
}

int delta_peer_protocol(void)
{
	if (!delta_game.ready)
	{
		const char *protocol = config_string("network.protocol");
		struct delta_peer_env env;
		struct delta_peer_local local;

		delta_game.ready = 1;
		delta_game.socket = INVALID_SOCKET;
		if (same_word(protocol, "opence"))
			delta_game.protocol = _delta_peer_protocol_opence;
		else if (same_word(protocol, "delta"))
			delta_game.protocol = _delta_peer_protocol_delta;
		else
		{
			if (protocol[0] && !same_word(protocol, "auto"))
				platform_log("Delta Peer: network.protocol \"%s\" is not auto, delta or opence: auto", protocol);
			delta_game.protocol = _delta_peer_protocol_auto;
		}
#ifdef HALO_XBOX_CONSOLE
		/* (console.delta = "off" in D:\\config.toml keeps the console to the
		legacy protocol alone) */
		if (same_word(config_string("console.delta"), "off"))
		{
			delta_game.protocol = _delta_peer_protocol_opence;
			platform_log("Delta Peer: off (console.delta = \"off\"): the legacy protocol alone");
		}
		else
#endif
		if (delta_game.protocol == _delta_peer_protocol_opence)
			platform_log("Delta Peer: off (network.protocol = \"opence\"): the legacy protocol alone");

		memset(&env, 0, sizeof(env));
		env.send_datagram = game_send;
		env.log_line = game_log;
		env.random_number = game_random;
#ifdef HALO_XBOX_CONSOLE
		env.legacy_table_serial = game_legacy_table_serial;
#else
		env.legacy_table_serial = game_legacy_table_serial;
		env.legacy_table_signed = game_legacy_table_signed;
		env.legacy_table_offer = game_legacy_table_offer;
#endif
		env.capability_disabled = game_capability_disabled;
		env.platform_policy = game_platform_policy;
		env.moderation_sign = game_moderation_sign;
		env.moderation_binding = game_moderation_binding;
#ifdef HALO_DELTA_PEER_IDENTITY
		/* (verified names: every build that checks, the dedicated server's
		too; only a copy with players proves) */
		env.identity_check = game_identity_check;
#ifdef HALO_DELTA_IDENTITY
		env.identity_prove = game_identity_prove;
#endif
#endif
		memset(&local, 0, sizeof(local));
#ifdef HALO_CONSOLE_DELTA
		/* (a console says what it is: no maps or moderation; its
		profile only if the player gave it an identity file: added below) */
		local.capabilities = (delta_u32)1 << _delta_capability_platform;
#ifdef HALO_PORT_CHAT
		/* (and text chat's client: the lines and the host's own,
		port/linux/game/chat.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_chat |
			(delta_u32)1 << _delta_capability_server_messages;
#endif
#else
		local.capabilities = (delta_u32)1 << _delta_capability_platform | (delta_u32)1 << _delta_capability_profile |
			(delta_u32)1 << _delta_capability_ce_maps;
		/* (text chat and the host's own lines: docs/delta/peer.md, Chat) */
		local.capabilities |= (delta_u32)1 << _delta_capability_chat |
			(delta_u32)1 << _delta_capability_server_messages;
		/* (changing teams during a game: a host offers it once its team
		host is set, team_change.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_team_change;
		/* (the Shadowrun game type's: offered only once Shadowrun mode set
		its handlers, delta_peer.c's offered) */
		local.capabilities |= (delta_u32)1 << _delta_capability_shadowrun;
#if defined(HALO_MCC) && HALO_MCC
		/* (MCC maps and their messages: mcc_network_messages.h; a build
		without MCC maps, as a Windows app package's, says it has none) */
		local.capabilities |= (delta_u32)1 << _delta_capability_mcc_maps;
#if defined(HALO_CUSTOM_EDITION) && defined(HALO_GAME_BROWSER)
		/* (an OpenSauce map's third and fourth grenade counts, which ride
		MCC's grenade layer: mcc_network.c, which sends and takes them only
		in a build with the game browser) */
		local.capabilities |= (delta_u32)1 << _delta_capability_grenade_counts;
#endif
#if defined(HALO_CUSTOM_EDITION) && defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
		/* (OpenSauce's seats on bipeds, which this build's seat messages
		take: port/linux/game/opensauce_units.c, network_objects.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_biped_seats;
#endif
#endif
#endif
#ifdef HALO_GAME_BROWSER
#ifdef HALO_PORT_VOICE
		/* (voice: a host relays it by its rules, voice_game.c, and offers it
		once they are set; a client says and hears it; a dedicated server
		relays it without decoding it) */
		local.capabilities |= (delta_u32)1 << _delta_capability_voice;
#endif
		/* (units' shield and health and objects' names, as the host has
		them: network_objects.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_object_sync;
		/* (the host's rules for its players' extras: host_rules.c; a host
		sends them, a client plays by them) */
		local.capabilities |= (delta_u32)1 << _delta_capability_host_rules;
		/* (a client asks a dedicated server for its badge; a host offers it
		only with a certificate: host_badge, docs/server-badges.md) */
		local.capabilities |= (delta_u32)1 << _delta_capability_server_badge;
		/* (the lobby's READY: a player host offers it while its lobby is up
		(lobby_screen.c sets its lobby host); a client says it) */
		local.capabilities |= (delta_u32)1 << _delta_capability_lobby_ready;
#ifndef HALO_CONSOLE_NO_GUIDE
		/* (a party's tag: the Guide's party says it to the host, and a host
		keeps a party on one team where it can, party_teams.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_party_teams;
		/* (matchmaking's tickets: the Guide's FIND GAME shows its host the
		network's ticket; a host offers it only in matchmaking mode,
		server_matchmaking.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_match_ticket;
#endif
#endif
		/* (moderation: a client signs with its player key's moderator key; a
		host offers it only with the dedicated server's moderation) */
#ifdef HALO_GAME_BROWSER
		local.capabilities |= (delta_u32)1 << _delta_capability_moderation;
		/* (reports: a client's player reports another; a host offers it only
		with the dedicated server's reports, server_reports.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_reports;
#ifdef HALO_DELTA_PEER_IDENTITY
		/* (verified names: profile_names.c shows only these) */
		local.capabilities |= (delta_u32)1 << _delta_capability_identity;
#endif
#ifdef HALO_LUA
		/* (the scripts' rcon: a dedicated server's scripts, lua_sapp.c, and
		a player's Chimera scripts, lua_scripting.c, through script_rcon.c;
		offered once the side's scripts are set) */
		local.capabilities |= (delta_u32)1 << _delta_capability_script_rcon;
#endif
		/* (Bomb game types and their traits: game_engine_bomb.c) */
		local.capabilities |= (delta_u32)1 << _delta_capability_bomb;
		local.capabilities |= (delta_u32)1 << _delta_capability_bomb_movement;
		local.capabilities |= (delta_u32)1 << _delta_capability_bomb_traits;
		/* (the game modes layer, and which modes this build plays:
		source/game/game_modes.c, docs/modes.md) */
		local.capabilities |= (delta_u32)1 << _delta_capability_game_modes;
		local.modes = NETWORK_RULES_MODES_PLAYED;
#endif
		/* (the newest network version whose rules it plays as a client: a
		host sends it the settings record of that version's layout, by the
		number the host announces; past DELTA_LEGACY_NEWEST, a signed legacy
		table's layouts' newest) */
		local.legacy_version = network_rules_layout_newest();
		delta_peer_local_key(&local.key);
#ifdef HALO_CONSOLE_DELTA
		snprintf(local.build, sizeof(local.build), "Warthog %s", HALO_VERSION);
#else
		snprintf(local.build, sizeof(local.build), "ChupathingyCE %s", updater_version());
#endif
		local.has_profile = local_profile(&local.profile);
#ifdef HALO_CONSOLE_DELTA
		if (local.has_profile)
			local.capabilities |= (delta_u32)1 << _delta_capability_profile;
#endif
		local.ignore_platform_limits = !config_boolean("network.host_platform_limits");
		{
			const char *limits = config_string("network.platform_limits");

			if (limits[0] && !same_word(limits, "on") && !same_word(limits, "off"))
				platform_log("Delta Peer: network.platform_limits \"%s\" is not on or off: on", limits);
			if (same_word(limits, "off"))
				platform_log("Delta Peer: platform limits off (network.platform_limits): this machine joins "
					"games of any size");
		}
		if (local.ignore_platform_limits)
			platform_log("Delta Peer: network.host_platform_limits is off: games this machine hosts ignore "
				"other machines' platform limits (for testing)");
		delta_peer_initialize(&delta_game.peer, &env, &local);
	}
	return delta_game.protocol;
}

/* ---------- the socket */

static void close_socket(void)
{
	if (delta_game.socket != INVALID_SOCKET)
		halo_ws_closesocket(delta_game.socket);
	delta_game.socket = INVALID_SOCKET;
	delta_game.port = 0;
}

/* the socket open on the port (0: any); 1 if it is */
static int open_socket(unsigned short port)
{
	struct sockaddr_in address;
	int length = sizeof(address);
	u_long nonblocking = 1;

	if (delta_game.socket != INVALID_SOCKET && (!port || delta_game.port == port))
		return 1;
	close_socket();
	delta_game.socket = halo_ws_socket(AF_INET, SOCK_DGRAM, 0);
	if (delta_game.socket == INVALID_SOCKET)
		return 0;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = halo_ws_htons(port);
	address.sin_addr.s_addr = INADDR_ANY;
	/* (bound through xnet.c: network.address, and the tunnel told the port) */
	if (halo_ws_ioctlsocket(delta_game.socket, FIONBIO, &nonblocking) == SOCKET_ERROR ||
		halo_ws_bind(delta_game.socket, (const struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR ||
		halo_ws_getsockname(delta_game.socket, (struct sockaddr *)&address, &length) == SOCKET_ERROR)
	{
		close_socket();
		return 0;
	}
	delta_game.port = halo_ws_ntohs(address.sin_port);
	return delta_game.port != 0;
}

static void receive(void)
{
	unsigned char data[DELTA_WIRE_MAXIMUM_DATAGRAM + 1];
	int count = 0, voice = 0;

	/* (voice frames are read beside the rest, up to their own count, so that
	a room full of talkers never starves the handshake or the roster) */
	while (count < DELTA_PEER_FRAME_DATAGRAMS && voice < DELTA_PEER_VOICE_FRAME_DATAGRAMS &&
		delta_game.socket != INVALID_SOCKET)
	{
		struct sockaddr_in from;
		int length = sizeof(from);
		int size = halo_ws_recvfrom(delta_game.socket, (char *)data, (int)sizeof(data), 0, (struct sockaddr *)&from,
			&length);

		if (size == SOCKET_ERROR)
		{
			int error = WSAGetLastError();

			/* (one too big for the buffer, or Windows' word that an earlier
			datagram found no one, is passed over and counted: the rest
			behind it are still read. Anything else ends the frame's reads) */
			if (error != WSAEMSGSIZE && error != WSAECONNRESET)
				break;
			count++;
			continue;
		}
		if (size > 3 && (data[3] == _delta_message_voice_up || data[3] == _delta_message_voice_down))
		{
			voice++;
			delta_game_received[2]++;
			delta_game_received[3] += (unsigned long)size;
		}
		else
		{
			count++;
			delta_game_received[0]++;
			delta_game_received[1] += (unsigned long)size;
		}
		if (length < (int)sizeof(from) || from.sin_family != AF_INET)
			continue;
		/* (one byte too big is read whole and dropped by the session; a
		bigger one is cut short, and passed over above) */
		delta_peer_receive(&delta_game.peer, GetTickCount(), (delta_u32)from.sin_addr.s_addr,
			halo_ws_ntohs(from.sin_port), data, size);
	}
}

/* the datagrams Delta Peer's socket read and their bytes, the rest and
voice's (for the server monitor, port/linux/game/net_monitor.c) */
void delta_peer_game_received_counts(unsigned long *datagrams, unsigned long *bytes, unsigned long *voice_datagrams,
	unsigned long *voice_bytes)
{
	*datagrams = delta_game_received[0];
	*bytes = delta_game_received[1];
	*voice_datagrams = delta_game_received[2];
	*voice_bytes = delta_game_received[3];
}

/* ---------- Halo PC maps' identity (ce_maps) */

/* the host's: the game's map, as MAP carries it, for the session to send
(none while its file's hash is being made) */
#ifdef HALO_CONSOLE_DELTA
/* (a console takes no Halo PC maps' identities: it asks for no MAP) */
static void host_map(void)
{
}

static void client_map(void)
{
}
#else
static void host_map(void)
{
	struct delta_wire_map map;
	const char *name = main_get_multiplayer_map_name();

	if (name && name[0] && delta_maps_host_identity(name, &map) == 1)
		delta_peer_set_map(&delta_game.peer, &map);
	else
		delta_peer_set_map(&delta_game.peer, NULL);
}

/* the client's: the host's Halo PC map checked against this machine's file
of the same family and name, once each time MAP says another. One that
differs is no game to play (its objects would not be the host's): the
player is told which file and where it lives, and the game is left. One
this machine has not is the legacy join's to say (cache_files.c) */
static void client_map(void)
{
	struct delta_wire_map theirs, mine;
	delta_u32 generation = delta_peer_host_map(&delta_game.peer, &theirs);
	char name[DELTA_WIRE_MAP_NAME_SIZE + 8];
	int result;

	if (!generation || generation == delta_game.map_checked)
		return;
	if (!theirs.family || !(theirs.flags & DELTA_WIRE_MAP_HASHED))
	{
		delta_game.map_checked = generation;
		return;
	}
	if (!delta_maps_name(&theirs, name, (int)sizeof(name)))
	{
		platform_log("Delta Peer: the host's map %s is of a family this build does not know (%u)", theirs.name,
			(unsigned)theirs.family);
		delta_game.map_checked = generation;
		return;
	}
	result = delta_maps_identity(name, &mine);
	/* (being hashed: asked again next frame) */
	if (!result)
		return;
	delta_game.map_checked = generation;
	if (result < 0)
		return;
	if (mine.size_low == theirs.size_low && mine.size_high == theirs.size_high &&
		!memcmp(mine.hash, theirs.hash, sizeof(mine.hash)))
	{
		platform_log("Delta Peer: map identity: %s is the host's (size and hash match)", name);
		return;
	}
	{
		char message[256];
		unsigned short text[256];
		int index;

		platform_log("Delta Peer: map identity: this machine's %s differs from the host's (size %lu MB here, %lu MB "
			"there): leaving the game", name,
			(unsigned long)((((unsigned long long)mine.size_high << 32) | mine.size_low) >> 20),
			(unsigned long)((((unsigned long long)theirs.size_high << 32) | theirs.size_low) >> 20));
		/* (an OpenSauce map, which a host plays online only with machines
		that have its file: port/linux/game/opensauce_session.c) */
		if (theirs.family != _map_family_pack && opensauce_maps_named_flagged(name))
			snprintf(message, sizeof(message), "You need %.63s (this exact version).", theirs.name);
		/* (a map pack's, named <file>.<pack> in a MAP: its assets_halo/<pack>) */
		else if (theirs.family == _map_family_pack && strrchr(theirs.name, '.'))
		{
			const char *dot = strrchr(theirs.name, '.');
			char folder[GAME_ASSETS_NAME_LENGTH + 1];

			game_assets_pack_shown(dot + 1, folder, sizeof(folder));
			snprintf(message, sizeof(message),
				"Your %s/%.*s.map differs from the host's. Replace it with the host's in %s.", folder,
				(int)(dot - theirs.name), theirs.name, folder);
		}
		else
			snprintf(message, sizeof(message),
				"Your %s map %.63s.map differs from the host's. Replace the one in %s with the host's.",
				map_family_kind(theirs.family), theirs.name, map_family_folder(theirs.family));
		for (index = 0; message[index] && index < (int)(sizeof(text) / sizeof(text[0])) - 1; index++)
			text[index] = (unsigned short)(unsigned char)message[index];
		text[index] = 0;
		display_error_text_when_main_menu_loaded(text);
		network_game_abort();
	}
}
#endif

#ifdef HALO_CONSOLE_DELTA
int delta_peer_game_host_map_state(const char *map_name)
{
	(void)map_name;
	return -1;
}
#else
/* whether two maps' names are one, whatever their letters' case; a's
without its folder, as the game may hold it (maps\\<name>) */
static int same_map_name(const char *a, const char *b)
{
	const char *slash = strrchr(a, '\\');

	if (strrchr(a, '/') > slash)
		slash = strrchr(a, '/');
	if (slash)
		a = slash + 1;
	for (; *a && *b; a++, b++)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	}
	return !*a && !*b;
}

int delta_peer_game_host_map_state(const char *map_name)
{
	struct delta_wire_map theirs, mine;
	char name[DELTA_WIRE_MAP_NAME_SIZE + 8];
	int result;

	if (!map_name || !map_name[0] || delta_peer_protocol() == _delta_peer_protocol_opence ||
		delta_game.role != _role_client)
	{
		return -1;
	}
	/* (no answer to HELLO yet: the host may yet be a Delta one) */
	if (delta_game.peer.client_state == _delta_peer_client_off ||
		delta_game.peer.client_state == _delta_peer_client_waiting)
	{
		return 0;
	}
	if (delta_game.peer.client_state != _delta_peer_client_delta)
		return -1;
	/* (no MAP yet, or one of another map: the host's settings name the game's
	map before its MAP does) */
	if (!delta_peer_host_map(&delta_game.peer, &theirs) || !theirs.family ||
		!(theirs.flags & DELTA_WIRE_MAP_HASHED) || !delta_maps_name(&theirs, name, (int)sizeof(name)) ||
		!same_map_name(map_name, name))
	{
		return 0;
	}
	result = delta_maps_identity(name, &mine);
	if (!result)
		return 0;
	if (result < 0)
		return 2;
	return mine.size_low == theirs.size_low && mine.size_high == theirs.size_high &&
		!memcmp(mine.hash, theirs.hash, sizeof(mine.hash)) ? 1 : 2;
}
#endif

static void stop(void)
{
	delta_game.map_checked = 0;
	delta_game.client_badge_result = 0;
	delta_peer_stop(&delta_game.peer);
	close_socket();
	delta_game.role = _role_none;
}

/* ---------- the hooks */

#ifndef HALO_CONSOLE_DELTA
/* (consoles don't show badges yet: docs/server-badges.md) */

/* a host's answer to BADGE_ASK: its certificate a badge key's, in date and
of a tier this build knows, and the certificate's key's signature of this
session's nonce, the invite this game joined and the session (a proof of
the nonce alone, the first drafts', is none). A game joined without an
invite (an address typed in) has no listed badge, so nothing to prove */
static int badge_proven(const struct delta_wire_badge *answer, const char *invite, struct server_badge *badge)
{
	unsigned char message[SERVER_BADGE_MESSAGE_SIZE];
	int length;

	if (!answer->certificate_length || answer->proof != DELTA_WIRE_BADGE_PROOF_BOUND || !invite || !invite[0] ||
		!server_badge_check(answer->certificate, answer->certificate_length, (unsigned long long)time(NULL), badge))
	{
		return 0;
	}
	length = server_badge_proof_message(message, answer->nonce, invite, delta_game.peer.session);
	return length && server_badge_signature_valid(badge, message, length, answer->signature);
}

/* (a client) its host's badge judged once a session: proven, or none (not
offered, not answered in time, or a proof that fails). The list's badge for
a host that proves none is not shown (browser_server_badge_proven) */
static void client_badge(void)
{
	struct delta_wire_badge answer;
	delta_u32 start = 0;
	int state = delta_peer_client_badge(&delta_game.peer, &answer, &start);
	int result = 0;
	char invite[SERVER_BADGE_INVITE_SIZE + 1] = "";

	if (state == _delta_peer_badge_none)
	{
		delta_game.client_badge_result = 0;
		return;
	}
	if (delta_game.client_badge_result)
		return;
#ifdef HALO_GAME_BROWSER
	if (!p2p_joined_invite(invite, (int)sizeof(invite)))
		invite[0] = 0;
#endif
	if (state == _delta_peer_badge_unoffered)
		result = -1;
	else if (state == _delta_peer_badge_answered)
		result = badge_proven(&answer, invite, &delta_game.client_badge) ? 1 : -1;
	else if (GetTickCount() - start > DELTA_PEER_BADGE_ASKS * DELTA_PEER_BADGE_INTERVAL + 2000)
		result = -1;
	if (!result)
		return;
	delta_game.client_badge_result = result;
	if (result > 0)
	{
		platform_log("Delta Peer: the host proved its server badge: %s%s%s%s",
			server_badge_tier_name(delta_game.client_badge.tier), delta_game.client_badge.label[0] ? " (" : "",
			delta_game.client_badge.label, delta_game.client_badge.label[0] ? ")" : "");
	}
	else if (state == _delta_peer_badge_answered && answer.certificate_length)
		platform_log("Delta Peer: the host's server badge did not check: no badge shown");
#ifdef HALO_GAME_BROWSER
	if (invite[0])
		browser_server_badge_proven(invite, result > 0 ? &delta_game.client_badge : NULL);
#endif
}
#endif

#ifdef HALO_SERVER
/* (Delta Control's link: plain types) */
#include "../host/server_link.h"

/* a joining game's BADGE_ASK: the certificate and the link key's signature
of its nonce, this server's invite and the game's session
(docs/server-badges.md). None without an invite: a game not listed shows
no badge */
static int game_badge_answer(void *context, const unsigned char *nonce, delta_u32 session, unsigned char *signature,
	unsigned char *certificate, int size)
{
	unsigned char message[SERVER_BADGE_MESSAGE_SIZE];
	char invite[SERVER_BADGE_INVITE_SIZE + 1] = "";
	int length;

	(void)context;
#ifdef HALO_GAME_BROWSER
	if (!p2p_hosting_invite(invite, (int)sizeof(invite)))
		invite[0] = 0;
#endif
	length = server_badge_proof_message(message, nonce, invite, session);
	if (!delta_game.badge_size || delta_game.badge_size > size || !length ||
		!server_link_badge_sign(message, length, signature))
	{
		return 0;
	}
	memcpy(certificate, delta_game.badge, (size_t)delta_game.badge_size);
	return delta_game.badge_size;
}

static const struct delta_peer_badge_host game_badge_host = { NULL, game_badge_answer };

/* the server's badge looked at again (once a second): offered while it has
a good one, and what it has said in the log when that changes */
/* what this build makes of the server's certificate, for its panel and
sv_link_status (server_link_set_badge_check) */
static void report_badge(const unsigned char *certificate, int size)
{
	static const int checks[] = { _server_link_badge_unchecked, _server_link_badge_not_signed,
		_server_link_badge_unknown_tier, _server_link_badge_expired, _server_link_badge_not_yet,
		_server_link_badge_good };
	struct server_badge badge;
	int verdict = size ? server_badge_verdict(certificate, size, (unsigned long long)time(NULL), &badge)
		: _server_badge_malformed;

	if (verdict == _server_badge_malformed)
		server_link_set_badge_check(size ? _server_link_badge_malformed : _server_link_badge_unchecked, "", "", 0);
	else
		server_link_set_badge_check(checks[verdict], server_badge_tier_name(badge.tier), badge.label, badge.expires);
}

static void host_badge(void)
{
	unsigned char certificate[SERVER_BADGE_MAXIMUM_SIZE];
	struct server_badge badge;
	int size;

	if (delta_game.badge_read && GetTickCount() - delta_game.badge_time < 1000)
		return;
	delta_game.badge_time = GetTickCount();
	size = server_link_badge_certificate(certificate, (int)sizeof(certificate));
	report_badge(certificate, size);
	if (size && !server_badge_check(certificate, size, (unsigned long long)time(NULL), &badge))
	{
		/* (said once for each certificate) */
		if (!delta_game.badge_read || delta_game.badge_size || memcmp(certificate, delta_game.badge, (size_t)size))
		{
			platform_log("Delta Peer: the server badge's certificate is not good (not signed by a badge key of this "
				"build, of a tier it does not know, or expired): no badge");
		}
		memcpy(delta_game.badge, certificate, (size_t)size);
		size = 0;
	}
	else if (size && (delta_game.badge_size != size || memcmp(certificate, delta_game.badge, (size_t)size)))
	{
		platform_log("Delta Peer: server badge: %s%s%s%s", server_badge_tier_name(badge.tier),
			badge.label[0] ? " (" : "", badge.label, badge.label[0] ? ")" : "");
		memcpy(delta_game.badge, certificate, (size_t)size);
	}
	delta_game.badge_read = 1;
	delta_game.badge_size = size;
	delta_peer_set_badge_host(&delta_game.peer, size ? &game_badge_host : NULL);
}
#endif

void delta_peer_game_host_frame(const struct delta_peer_game_machine *machines, int count,
	const signed char *player_machines)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence)
		return;
	if (delta_game.role != _role_host)
	{
		stop();
		delta_game.role = _role_host;
		delta_game.port_refused = 0;
	}
	if (!open_socket(DELTA_PEER_PORT))
	{
		/* (another copy on this address has it: this game is OpenCE's alone,
		and its advertisement says so) */
		if (!delta_game.port_refused)
			platform_log("Delta Peer: cannot listen on port %d (taken?): this game is hosted without Delta",
				DELTA_PEER_PORT);
		delta_game.port_refused = 1;
		return;
	}
	if (delta_game.port_refused)
		platform_log("Delta Peer: listening on port %d", DELTA_PEER_PORT);
	else if (!delta_game.peer.roster_sent)
		platform_log("Delta Peer: hosting with Delta on port %d", DELTA_PEER_PORT);
	delta_game.port_refused = 0;
#ifdef HALO_GAME_BROWSER
	/* (the moderation challenges' binding: the invite's host, read once a
	second until it has one) */
	if (!delta_game.binding_read || GetTickCount() - delta_game.binding_time > 1000)
	{
		char invite[128];

		delta_game.binding_time = GetTickCount();
		if (p2p_hosting_invite(invite, (int)sizeof(invite)) && strlen(invite) >= 32)
		{
			invite[32] = 0;
			delta_peer_set_moderation_binding(&delta_game.peer, invite);
		}
		else
			delta_peer_set_moderation_binding(&delta_game.peer, "");
		delta_game.binding_read = 1;
	}
#endif
	delta_peer_set_match_host(&delta_game.peer, delta_game.match_host);
	receive();
	identity_revoked_changed();
#ifdef HALO_SERVER
	host_badge();
#endif
#if HALO_MPBOTS
	/* (the multiplayer bots' machines, port/linux/game/mpbots.c: marked in
	the rosters of the clients that agreed to platform) */
	{
		int mpbots_machine_is_bot(long machine_index);
		unsigned char bots[DELTA_PEER_MAXIMUM_MACHINES];
		int index;

		for (index = 0; index < DELTA_PEER_MAXIMUM_MACHINES; index++)
			bots[index] = (unsigned char)(mpbots_machine_is_bot(index) SERVER_BOTS(|| server_bots_machine_is_bot(index)) ? 1 : 0);
		delta_peer_set_bot_machines(&delta_game.peer, bots);
	}
#endif
	delta_peer_host_frame(&delta_game.peer, GetTickCount(), machines, count, player_machines);
	host_map();
	delta_peer_set_traits(&delta_game.peer, delta_game.has_traits ? &delta_game.traits : NULL);
	delta_peer_set_host_rules(&delta_game.peer, delta_game.has_rules ? &delta_game.rules : NULL);
	/* (the number this game is played at, which its Delta clients with
	mcc_maps follow when it changes in the lobby: HOST_NUMBER) */
	delta_peer_set_host_number(&delta_game.peer, (unsigned)delta_legacy_announce());
}

void delta_peer_game_client_frame(int joined, delta_u32 host_ipv4, int host_speaks_delta, int machine_index,
	const signed char *player_machines)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence)
		return;
	/* (a host's own client is the host's machine: the host's session has it) */
	if (delta_game.role == _role_host)
		return;
	if (!joined)
	{
		if (delta_game.role == _role_client)
			stop();
		return;
	}
	if (delta_game.role != _role_client)
	{
		stop();
		delta_game.role = _role_client;
	}
	if (host_speaks_delta && !open_socket(0))
		host_speaks_delta = 0;
	receive();
	identity_revoked_changed();
	delta_peer_client_set_party_tag(&delta_game.peer, delta_game.has_party_tag ? delta_game.party_tag : NULL);
	delta_peer_client_set_match_ticket(&delta_game.peer, delta_game.has_match_ticket ? delta_game.match_ticket : NULL);
	/* (the players this machine may play with, said in its HELLO: its first
	and each other controller with a gamepad, the ones split screen lets
	join, lobby_screen.c's controller_can_join. A host waits for a late
	joiner's other players only when there are some, #2067) */
	{
		short controller;
		unsigned char count = 1;

		for (controller = 1; controller < 4; controller++)
			count += input_has_gamepad(controller) ? 1 : 0;
		delta_game.peer.local.local_players = count;
	}
	delta_peer_client_frame(&delta_game.peer, GetTickCount(), joined, host_ipv4, DELTA_PEER_PORT, host_speaks_delta,
		(unsigned char)(machine_index >= 0 && machine_index < DELTA_PEER_MAXIMUM_MACHINES ? machine_index :
			DELTA_WIRE_NO_MACHINE),
		player_machines);
	client_map();
#ifndef HALO_CONSOLE_DELTA
	client_badge();
#endif
}

void delta_peer_game_stop(int host)
{
	if (delta_game.ready && delta_game.role == (host ? _role_host : _role_client))
		stop();
#ifndef HALO_CONSOLE_DELTA
	if (host)
		delta_maps_host_forget();
#endif
}

/* ---------- what the game reads */

int delta_peer_hosting_delta(void)
{
	return delta_peer_protocol() != _delta_peer_protocol_opence && delta_game.role == _role_host && delta_game.port;
}

unsigned char delta_peer_advertised_flags(void)
{
	/* (0x04: OpenCE's dedicated flag from its version 39, and the old
	layout's Delta flag, which released clients read. A dedicated server sets
	it when it announces 39 or later, whatever its protocol, and while it
	hosts with Delta: true to both readers. A host with a player at it never
	does, as OpenCE's clients of 39 would take it for a dedicated server.) */
#ifdef HALO_SERVER
	if (delta_legacy_announce() >= HALO_PORT_ADVERTISED_DEDICATED_VERSION || delta_peer_hosting_delta())
		return HALO_PORT_ADVERTISED_DEDICATED_FLAG;
#endif
	return 0;
}

typedef char delta_dedicated_flag_is_old_flag[HALO_PORT_ADVERTISED_DEDICATED_FLAG == DELTA_ADVERTISED_FLAG &&
	HALO_PORT_ADVERTISED_FLAGS_OFFSET == DELTA_ADVERTISED_FLAGS_OFFSET ? 1 : -1];

void delta_peer_advertised_wire(unsigned char *reserved, int size, int engine, int kind)
{
	if (size < DELTA_ADVERTISED_RESERVED_SIZE)
		return;
	/* (the game's kind, version 37: the game modes layer's mode and
	Hardcore (docs/modes.md), to a host announcing 37 or later; 0 before,
	where OpenCE's browsers do not read the byte) */
	memset(reserved + HALO_PORT_ADVERTISED_KIND_OFFSET, 0,
		DELTA_ADVERTISED_TAG_OFFSET - HALO_PORT_ADVERTISED_KIND_OFFSET);
	if (delta_legacy_announce() >= HALO_PORT_ADVERTISED_KIND_VERSION)
		reserved[HALO_PORT_ADVERTISED_KIND_OFFSET] = (unsigned char)kind;
	memset(reserved + DELTA_ADVERTISED_TAG_OFFSET, 0, DELTA_ADVERTISED_TAG_SIZE);
	if (!delta_peer_hosting_delta())
		return;
	delta_compat_advertise(reserved, size, DELTA_MAJOR, DELTA_WIRE);
	/* (and for released clients, the old layout where it clashes with none
	of OpenCE's meanings: with the flag, a dedicated server's, and in a game
	whose kind OpenCE's browsers do not read, nor one with a kind of its
	own, whose byte 3 is the kind's) */
	if ((reserved[DELTA_ADVERTISED_FLAGS_OFFSET] & DELTA_ADVERTISED_FLAG) && engine != DELTA_ADVERTISED_KIND_ENGINE &&
		!reserved[HALO_PORT_ADVERTISED_KIND_OFFSET])
	{
		delta_compat_advertise_old(reserved, size, DELTA_MAJOR, DELTA_WIRE);
		delta_game.advertised_old = 1;
	}
}

int delta_peer_advertised_old_layout(void)
{
	return delta_game.advertised_old;
}

int delta_peer_advertised_speaks_delta(const unsigned char *reserved, int size)
{
	return delta_peer_protocol() != _delta_peer_protocol_opence && delta_compat_speaks_delta(reserved, size);
}

int delta_peer_advertised_wire_matches(const unsigned char *reserved, int size, char *theirs, int theirs_size)
{
	if (theirs_size > 0)
		theirs[0] = 0;
	if (delta_peer_protocol() == _delta_peer_protocol_opence || !delta_compat_speaks_delta(reserved, size))
		return -1;
	return delta_compat_decide(reserved, size, DELTA_MAJOR, DELTA_WIRE, theirs, theirs_size);
}

int delta_peer_advertised_host_wire(const unsigned char *reserved, int size)
{
	struct delta_wire_id wire;

	if (delta_peer_protocol() == _delta_peer_protocol_opence || !delta_compat_host_wire(reserved, size, DELTA_MAJOR, &wire))
		return 0;
	return wire.number;
}

int delta_peer_host_player_limit(void)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return DELTA_PEER_NO_LIMIT;
	return delta_peer_room_limit(&delta_game.peer, _delta_peer_limit_players);
}

int delta_peer_host_coop(void)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 1;
	return delta_peer_room_coop(&delta_game.peer);
}

/* a game's machine's platform key (0 if not known) */
static int delta_peer_machine_key(int machine_index, struct delta_platform_key *key)
{
	struct delta_peer_machine machine;

	if (!delta_game.ready || !delta_peer_machine(&delta_game.peer, machine_index, &machine) ||
		!(machine.flags & DELTA_ROSTER_PLATFORM))
	{
		return 0;
	}
	*key = machine.key;
	return 1;
}

int delta_peer_player_platform(int player_index)
{
	struct delta_platform_key key;

	if (!delta_game.ready || player_index < 0 || player_index >= DELTA_PEER_MAXIMUM_PLAYERS ||
		!delta_peer_machine_key(delta_game.peer.player_machines[player_index], &key))
	{
		return _delta_platform_unknown;
	}
	return key.platform < NUMBER_OF_DELTA_PLATFORMS ? key.platform : _delta_platform_unknown;
}

int delta_peer_game_on_delta(void)
{
	if (!delta_game.ready)
		return 0;
	if (delta_game.role == _role_host)
		return delta_peer_hosting_delta();
	return delta_game.role == _role_client && delta_game.peer.client_state == _delta_peer_client_delta;
}

/* a verified player of the game (its machine, and its local player: its
controller): 1 and who in identity */
int delta_peer_game_player_identity(int machine_index, int local_player, struct delta_peer_identity *identity)
{
	if (!delta_game.ready || !delta_peer_game_on_delta())
		return 0;
	return delta_peer_identity(&delta_game.peer, machine_index, local_player, identity);
}

/* (the host's bans, network_distributed.c) a machine's accounts and device,
of its players' bound proofs alone (a proof not bound to this host could be
another's, relayed: it never bans anyone), as a ban line's fields
("account=<hex>[,<hex>]\tdevice=<hex>"): its length, 0 when it has none */
int delta_peer_game_machine_identity_text(int machine_index, char *text, int size)
{
	static const char digits[] = "0123456789abcdef";
	struct delta_peer_identity identity;
	unsigned char device[DELTA_WIRE_PLAYER_ID_SIZE];
	int local, used = 0, accounts = 0, index;

	if (size <= 0)
		return 0;
	text[0] = 0;
	for (local = 0; local < DELTA_WIRE_IDENTITY_LOCAL_PLAYERS; local++)
	{
		/* (another network's player: never a ban of an account here, whose
		IDs are this network's) */
		if (!delta_peer_game_player_identity(machine_index, local, &identity) || !identity.bound ||
			identity.other_network || used + 40 >= size)
		{
			continue;
		}
		used += snprintf(text + used, (size_t)(size - used), "%s", accounts ? "," : "account=");
		for (index = 0; index < DELTA_WIRE_PLAYER_ID_SIZE; index++)
		{
			text[used++] = digits[identity.account[index] >> 4];
			text[used++] = digits[identity.account[index] & 15];
		}
		text[used] = 0;
		if (!accounts)
			memcpy(device, identity.device_id, sizeof(device));
		accounts++;
	}
	if (accounts && used + 48 < size)
	{
		used += snprintf(text + used, (size_t)(size - used), "\tdevice=");
		for (index = 0; index < DELTA_WIRE_PLAYER_ID_SIZE; index++)
		{
			text[used++] = digits[device[index] >> 4];
			text[used++] = digits[device[index] & 15];
		}
		text[used] = 0;
	}
	return used;
}

/* ---------- Bomb game types (game_engine_bomb.c) */

void delta_peer_game_set_traits(const struct delta_wire_traits *traits)
{
	delta_game.has_traits = traits != NULL;
	if (traits)
		delta_game.traits = *traits;
}

delta_u32 delta_peer_game_host_traits(struct delta_wire_traits *traits)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_host_traits(&delta_game.peer, traits);
}

/* ---------- the host's rules (host_rules.c) */

int delta_peer_game_host_agreed_mcc_maps(void)
{
	return delta_game.ready && delta_game.role == _role_client &&
		delta_game.peer.client_state == _delta_peer_client_delta &&
		(delta_game.peer.agreed & ((delta_u32)1 << _delta_capability_mcc_maps)) != 0;
}

unsigned delta_peer_game_host_number(void)
{
	unsigned number = 0;

	if (!delta_game.ready || delta_game.role != _role_client ||
		!delta_peer_host_number(&delta_game.peer, &number))
		return 0;
	return number;
}

void delta_peer_game_set_host_rules(const struct delta_wire_host_rules *rules)
{
	delta_game.has_rules = rules != NULL;
	if (rules)
		delta_game.rules = *rules;
}

delta_u32 delta_peer_game_host_rules(struct delta_wire_host_rules *rules)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_host_rules(&delta_game.peer, rules);
}

int delta_peer_game_machine_lacks(int machine_index, int capability)
{
	/* (a host without Delta now: no other machine can agree to anything) */
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 1;
	return delta_peer_machine_lacks(&delta_game.peer, GetTickCount(), machine_index, capability);
}

int delta_peer_game_machine_local_players(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_local_players(&delta_game.peer, machine_index);
}

unsigned delta_peer_game_machine_modes(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return (unsigned)delta_peer_machine_modes(&delta_game.peer, machine_index);
}

int delta_peer_game_player_has(int player_index, int capability)
{
	struct delta_peer_machine machine;

	if (!delta_game.ready || delta_game.role == _role_none || player_index < 0 ||
		player_index >= DELTA_PEER_MAXIMUM_PLAYERS || capability < 0 || capability >= NUMBER_OF_DELTA_CAPABILITIES ||
		!delta_peer_machine(&delta_game.peer, delta_game.peer.player_machines[player_index], &machine))
	{
		return 0;
	}
	/* (a client's: and its host agreed to it; the client's own machine is
	all it offers) */
	if (delta_game.role == _role_client && !(delta_game.peer.agreed & ((delta_u32)1 << capability)))
		return 0;
	return (machine.capabilities & ((delta_u32)1 << capability)) != 0;
}

int delta_peer_game_machine_is_bot(int machine_index)
{
#if HALO_MPBOTS
	int mpbots_machine_is_bot(long machine_index);

	/* (this machine's own bots: a split screen game's too, with no Delta) */
	if (machine_index >= 0 && mpbots_machine_is_bot(machine_index))
		return 1;
#endif
	if (delta_peer_protocol() == _delta_peer_protocol_opence || !delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_machine_is_bot(&delta_game.peer, GetTickCount(), machine_index);
}

int delta_peer_game_machine_is_legacy(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || !delta_game.ready || !delta_peer_game_on_delta())
		return 0;
	return delta_peer_machine_is_legacy(&delta_game.peer, GetTickCount(), machine_index);
}

int delta_peer_game_machine_pending(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_pending(&delta_game.peer, GetTickCount(), machine_index);
}

int delta_peer_game_machine_session(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return -1;
	return delta_peer_machine_session(&delta_game.peer, GetTickCount(), machine_index);
}

int delta_peer_game_machine_legacy_version(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_legacy_version(&delta_game.peer, machine_index);
}

int delta_peer_game_machine_build(int machine_index, char *text, int size)
{
	if (size > 0)
		text[0] = 0;
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_build(&delta_game.peer, machine_index, text, size);
}

int delta_peer_game_machine_platform(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_platform(&delta_game.peer, machine_index);
}

int delta_peer_game_machine_memory_class(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_peer_machine_memory_class(&delta_game.peer, machine_index);
}

int delta_peer_game_machine_under_floor(int machine_index)
{
	if (delta_peer_protocol() == _delta_peer_protocol_opence || delta_game.role != _role_host || !delta_game.port)
		return 0;
	return delta_platform_floor_refuses(delta_peer_machine_platform(&delta_game.peer, machine_index),
		delta_peer_machine_legacy_version(&delta_game.peer, machine_index));
}

int delta_peer_game_under_floor(int *oldest)
{
	int platform = local_platform();

	if (oldest)
		*oldest = delta_platform_floor(platform);
	return delta_platform_floor_refuses(platform, (int)network_rules_layout_newest());
}

/* ---------- Delta List (browser.c) */

/* (delta.h's registry, its keys) */
#define PLATFORM_KEY(platform, key, tag, name, caps_name) key,
static const char *const platform_names[] = { DELTA_PLATFORM_NAMES(PLATFORM_KEY) };
#undef PLATFORM_KEY
typedef char platform_names_check[sizeof(platform_names) / sizeof(platform_names[0]) == NUMBER_OF_DELTA_PLATFORMS ?
	1 : -1];

const char *delta_peer_platform_name(int platform)
{
	return platform >= 0 && platform < NUMBER_OF_DELTA_PLATFORMS ? platform_names[platform] : "unknown";
}

int delta_peer_platform_number(const char *name)
{
	int platform;

	for (platform = 0; name && platform < NUMBER_OF_DELTA_PLATFORMS; platform++)
	{
		if (!strcmp(name, platform_names[platform]))
			return platform;
	}
	return -1;
}

int delta_peer_game_hosting_xbox(void)
{
	struct delta_peer_host_summary summary;

	return delta_game.role == _role_host && delta_peer_game_host_summary(&summary) &&
		summary.machines[_delta_platform_xbox] > 0;
}

int delta_peer_game_host_summary(struct delta_peer_host_summary *summary)
{
	const struct delta_peer *peer = &delta_game.peer;
	int index;

	memset(summary, 0, sizeof(*summary));
	delta_peer_protocol();
	summary->key = peer->local.key;
	summary->capabilities = peer->local.capabilities;
	/* (the Shadowrun game type's only where it is offered, Shadowrun mode:
	the game list shows a host's games by it, browser_screen.c) */
	if (!peer->shadowrun)
		summary->capabilities &= ~((delta_u32)1 << _delta_capability_shadowrun);
	if (delta_game.role != _role_host && delta_peer_protocol() != _delta_peer_protocol_opence)
		return 0;
	summary->delta = delta_peer_hosting_delta();
	if (!summary->delta)
		return 1;
	for (index = 0; index < peer->game_machine_count; index++)
	{
		const struct delta_peer_game_machine *game_machine = &peer->game_machines[index];
		const struct delta_peer_machine *machine = &peer->machines[game_machine->machine_index];
		int kind;

		if (game_machine->local)
		{
			if (peer->local.key.flags & DELTA_PLATFORM_KEY_DEDICATED)
				continue;
			kind = peer->local.key.platform;
		}
		else if (!machine->known)
			kind = DELTA_PEER_MACHINE_LEGACY;
		else if (machine->flags & DELTA_ROSTER_PLATFORM)
			kind = machine->key.platform;
		else
			kind = _delta_platform_unknown;
		if (kind < 0 || kind > DELTA_PEER_MACHINE_LEGACY)
			kind = _delta_platform_unknown;
		if (summary->machines[kind] < 255)
			summary->machines[kind]++;
	}
	return 1;
}

/* ---------- moderation (delta_moderation.h) */

void delta_peer_game_set_moderation_host(const struct delta_peer_moderation_host *host)
{
	delta_peer_protocol();
	delta_peer_set_moderation_host(&delta_game.peer, host);
}

int delta_peer_game_moderation_key(int machine_index, unsigned char *key)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_moderation_key(&delta_game.peer, machine_index, key);
}

int delta_peer_game_moderation_capable(int machine_index)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_moderation_capable(&delta_game.peer, machine_index);
}

int delta_peer_game_moderation_notice(int machine_index, int kind, const char *text)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_moderation_notice(&delta_game.peer, machine_index, kind, text);
}

int delta_peer_game_moderation_bind(int machine_index, unsigned int request, const char *account, const char *server)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_moderation_bind(&delta_game.peer, GetTickCount(), machine_index, request, account, server);
}

void delta_peer_game_moderation_roles_changed(void)
{
	if (delta_game.ready)
		delta_peer_moderation_roles_changed(&delta_game.peer);
}

void delta_peer_game_client_moderation(struct delta_peer_game_moderation *moderation)
{
	const struct delta_peer_client_moderation *client = &delta_game.peer.client_moderation;

	memset(moderation, 0, sizeof(*moderation));
	if (!delta_game.ready || delta_game.role != _role_client || !delta_peer_client_moderation_ready(&delta_game.peer))
		return;
	moderation->available = 1;
	moderation->signed_in = client->signed_in;
	moderation->has_state = client->has_state;
	moderation->role = client->has_state ? client->state.role : 0;
	moderation->permissions = client->has_state ? client->state.permissions : 0;
	moderation->ban_minutes = client->has_state ? client->state.ban_minutes : 0;
	moderation->actions = client->has_state ? client->state.actions : 0;
	moderation->result_count = client->result_count;
	moderation->result_ok = client->result.ok;
	memcpy(moderation->result, client->result.text, sizeof(moderation->result));
	moderation->notice_count = client->notice_count;
	moderation->notice_kind = client->notice.kind;
	memcpy(moderation->notice, client->notice.text, sizeof(moderation->notice));
	moderation->bind_waiting = client->bind_waiting;
	memcpy(moderation->bind_account, client->bind.account, sizeof(moderation->bind_account));
	memcpy(moderation->bind_server, client->bind.server, sizeof(moderation->bind_server));
}

int delta_peer_game_moderation_sign_in(void)
{
	return delta_game.ready && delta_game.role == _role_client &&
		delta_peer_client_moderation_sign_in(&delta_game.peer);
}

unsigned int delta_peer_game_moderation_action(int action, int target_machine, int minutes, const char *reason)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_moderation_action(&delta_game.peer, action, target_machine, minutes, reason);
}

int delta_peer_game_moderation_bind_answer(int accepted)
{
	return delta_game.ready && delta_game.role == _role_client &&
		delta_peer_client_moderation_bind_answer(&delta_game.peer, accepted);
}

/* ---------- chat (delta_chat_game.h) */

int delta_peer_game_role(void)
{
	return delta_game.ready ? delta_game.role : _role_none;
}

void delta_peer_game_set_chat_host(const struct delta_peer_chat_host *host)
{
	delta_peer_protocol();
	delta_peer_set_chat_host(&delta_game.peer, host);
}

void delta_peer_game_set_chat_mode(int mode, int flags)
{
	delta_peer_protocol();
	delta_peer_set_chat_mode(&delta_game.peer, mode, flags);
}

void delta_peer_game_set_chat_grows(int grows)
{
	delta_peer_set_chat_grows(&delta_game.peer, grows);
}

void delta_peer_game_set_chat_cooldown(int seconds)
{
	delta_peer_protocol();
	delta_peer_set_chat_cooldown(&delta_game.peer, seconds);
}

int delta_peer_game_chat_capable(int machine_index, int kind)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_chat_capable(&delta_game.peer, machine_index, kind);
}

int delta_peer_game_chat_line(int machine_index, const struct delta_wire_chat_line *line)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_chat_line(&delta_game.peer, machine_index, line);
}

void delta_peer_game_chat_mute(int machine_index, int mute, int minutes)
{
	if (delta_game.ready && delta_game.role == _role_host)
		delta_peer_chat_mute(&delta_game.peer, GetTickCount(), machine_index, mute, minutes);
}

int delta_peer_game_chat_muted(int machine_index)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_chat_muted(&delta_game.peer, GetTickCount(), machine_index);
}

int delta_peer_game_chat_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_chat_ready(&delta_game.peer);
}

unsigned int delta_peer_game_chat_say(int scope, const char *text, int length)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_chat_say(&delta_game.peer, scope, text, length);
}

unsigned int delta_peer_game_chat_received(void)
{
	return delta_game.ready ? delta_peer_client_chat_received(&delta_game.peer) : 0;
}

int delta_peer_game_chat_get(unsigned int index, struct delta_wire_chat_line *line)
{
	return delta_game.ready && delta_peer_client_chat_get(&delta_game.peer, index, line);
}

int delta_peer_game_chat_config(struct delta_wire_chat_config *config)
{
	if (!delta_game.ready || delta_game.role != _role_client || !delta_game.peer.client_chat.has_config)
		return 0;
	*config = delta_game.peer.client_chat.config;
	return 1;
}

unsigned int delta_peer_game_chat_refused(struct delta_wire_chat_refused *refused)
{
	if (!delta_game.ready)
		return 0;
	if (refused)
		*refused = delta_game.peer.client_chat.refused;
	return delta_game.peer.client_chat.refused_count;
}

#ifndef HALO_XBOX_CONSOLE
int delta_peer_game_read_save_file(const char *name, char *text, int size)
{
	char path[1024];
	FILE *stream;
	size_t length;

	if (!name || !name[0] || strstr(name, "..") || strchr(name, '/') || strchr(name, '\\') || size <= 0)
		return -1;
	snprintf(path, sizeof(path), "%s/%s", platform_save_root(), name);
	stream = fopen(path, "rb");
	if (!stream)
		return -1;
	length = fread(text, 1, (size_t)size - 1, stream);
	fclose(stream);
	text[length] = 0;
	return (int)length;
}
#endif

/* ---------- team changes (team_change.c) */

/* ---------- voice (port/linux/game/voice_game.c) */

void delta_peer_game_set_voice_rules(const struct delta_wire_voice_config *rules)
{
	delta_peer_protocol();
	delta_peer_set_voice_rules(&delta_game.peer, rules);
}

void delta_peer_game_set_voice_world(const struct delta_peer_voice_world *world)
{
	if (delta_game.ready && delta_game.role == _role_host)
		delta_peer_set_voice_world(&delta_game.peer, world);
}

void delta_peer_game_set_voice_client(const struct delta_peer_voice_client *client)
{
	delta_peer_protocol();
	delta_peer_set_voice_client(&delta_game.peer, client);
}

void delta_peer_game_set_voice_hears(int hears, const unsigned char *party)
{
	if (!delta_game.ready)
		return;
	if (delta_game.role == _role_host)
		delta_peer_set_voice_local(&delta_game.peer, hears, party);
	else if (delta_game.role == _role_client)
		delta_peer_client_set_voice_hears(&delta_game.peer, hears, party);
}

int delta_peer_game_voice_say(int channel, unsigned short sequence, const unsigned char *packet, int length)
{
	if (!delta_game.ready)
		return 0;
	if (delta_game.role == _role_host)
		return delta_peer_host_voice_say(&delta_game.peer, GetTickCount(), channel, sequence, packet, length);
	if (delta_game.role == _role_client)
		return delta_peer_client_voice_say(&delta_game.peer, GetTickCount(), channel, sequence, packet, length);
	return 0;
}

int delta_peer_game_voice_config(struct delta_wire_voice_config *config)
{
	if (!delta_game.ready)
		return 0;
	if (delta_game.role == _role_host)
	{
		if (!delta_game.peer.voice_hosting || !delta_game.port)
			return 0;
		if (config)
			*config = delta_game.peer.voice_rules;
		return 1;
	}
	if (delta_game.role == _role_client)
		return delta_peer_client_voice_config(&delta_game.peer, GetTickCount(), config);
	return 0;
}

void delta_peer_game_set_team_host(const struct delta_peer_team_host *host)
{
	delta_peer_protocol();
	delta_peer_set_team_host(&delta_game.peer, host);
}

void delta_peer_game_set_party_tag(const unsigned char *tag)
{
	delta_game.has_party_tag = tag != NULL;
	if (tag)
		memcpy(delta_game.party_tag, tag, sizeof(delta_game.party_tag));
	else
		memset(delta_game.party_tag, 0, sizeof(delta_game.party_tag));
}

int delta_peer_game_machine_party_tag(int machine_index, unsigned char *tag)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_machine_party_tag(&delta_game.peer, machine_index, tag);
}

void delta_peer_game_set_match_ticket(const unsigned char *ticket)
{
	delta_game.has_match_ticket = ticket != NULL;
	if (ticket)
		memcpy(delta_game.match_ticket, ticket, sizeof(delta_game.match_ticket));
	else
		memset(delta_game.match_ticket, 0, sizeof(delta_game.match_ticket));
}

void delta_peer_game_set_match_host(int on)
{
	delta_game.match_host = on != 0;
}

int delta_peer_game_machine_match_ticket(int machine_index, unsigned char *ticket, unsigned int *serial)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_machine_match_ticket(&delta_game.peer, machine_index, ticket, serial);
}

int delta_peer_game_machine_verified_account(int machine_index, unsigned char *account)
{
	struct delta_peer_identity identity;

	if (!delta_game.ready || delta_game.role != _role_host ||
		!delta_peer_game_player_identity(machine_index, 0, &identity) || !identity.bound || identity.other_network)
	{
		return 0;
	}
	memcpy(account, identity.account, DELTA_WIRE_PLAYER_ID_SIZE);
	return 1;
}

int delta_peer_game_team_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_team_ready(&delta_game.peer);
}

unsigned int delta_peer_game_team_request(int player, int team)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_team_request(&delta_game.peer, player, team);
}

unsigned int delta_peer_game_team_result(struct delta_wire_team_result *result)
{
	if (!delta_game.ready)
		return 0;
	return delta_peer_client_team_result(&delta_game.peer, result);
}

int delta_peer_game_server_badge(struct server_badge *badge)
{
	if (delta_game.role != _role_client || delta_game.client_badge_result <= 0)
		return delta_game.role == _role_client ? delta_game.client_badge_result : 0;
	if (badge)
		*badge = delta_game.client_badge;
	return 1;
}

/* ---------- reports (port/linux/game/report_player.c, port/linux/host/server_reports.c) */

void delta_peer_game_set_lobby_host(const struct delta_peer_lobby_host *host)
{
	delta_peer_protocol();
	delta_peer_set_lobby_host(&delta_game.peer, host);
}

void delta_peer_game_set_lobby_state(const struct delta_wire_lobby_state *state)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return;
	delta_peer_set_lobby_state(&delta_game.peer, state);
}

int delta_peer_game_lobby_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_lobby_ready(&delta_game.peer);
}

unsigned int delta_peer_game_lobby_say(int player, int ready)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_lobby_say(&delta_game.peer, player, ready);
}

unsigned int delta_peer_game_lobby_state(struct delta_wire_lobby_state *state)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_lobby_state(&delta_game.peer, state);
}

void delta_peer_game_set_report_host(const struct delta_peer_report_host *host)
{
	delta_peer_protocol();
	delta_peer_set_report_host(&delta_game.peer, host);
}

int delta_peer_game_report_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_report_ready(&delta_game.peer);
}

/* ---------- the scripts' rcon (port/linux/game/script_rcon.c) */

void delta_peer_game_set_script_host(const struct delta_peer_script_host *host)
{
	delta_peer_protocol();
	delta_peer_set_script_host(&delta_game.peer, host);
}

int delta_peer_game_script_capable(int machine_index)
{
	return delta_game.ready && delta_game.role == _role_host &&
		delta_peer_script_capable(&delta_game.peer, machine_index);
}

int delta_peer_game_send_script_line(int machine_index, const struct delta_wire_script_line *line)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_send_script_line(&delta_game.peer, machine_index, line);
}

void delta_peer_game_set_script_client(const struct delta_peer_script_client *client)
{
	delta_peer_protocol();
	delta_peer_set_script_client(&delta_game.peer, client);
}

int delta_peer_game_script_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_script_ready(&delta_game.peer);
}

int delta_peer_game_script_command(const struct delta_wire_script_command *command)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_script_command(&delta_game.peer, GetTickCount(), command);
}

unsigned int delta_peer_game_report(int machine_index, int player, int reason, int clip)
{
	struct delta_wire_report report;

	if (!delta_game.ready || delta_game.role != _role_client || machine_index < 0 ||
		machine_index >= DELTA_WIRE_NO_MACHINE || player < 0 || player > 255)
	{
		return 0;
	}
	memset(&report, 0, sizeof(report));
	report.target_machine = (unsigned char)machine_index;
	report.target_player = (unsigned char)player;
	report.reason = (unsigned char)reason;
	/* (a clip's token is the host's: REPORT_RESULT's, when it asks) */
	if (clip)
		report.flags = DELTA_WIRE_REPORT_CLIP;
	return delta_peer_client_report(&delta_game.peer, &report);
}

unsigned int delta_peer_game_report_result(struct delta_wire_report_result *result)
{
	if (!delta_game.ready)
		return 0;
	return delta_peer_client_report_result(&delta_game.peer, result);
}

/* ---------- object sync (port/linux/game/network_objects.c) */

int delta_peer_game_objects_clients(void)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_objects_clients(&delta_game.peer);
}

int delta_peer_game_send_unit_vitals(int machine_index, const struct delta_wire_unit_vitals *vitals)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_send_unit_vitals(&delta_game.peer, machine_index, vitals);
}

int delta_peer_game_objects_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_objects_ready(&delta_game.peer);
}

int delta_peer_game_send_object_names(int machine_index, const struct delta_wire_object_names *names)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_send_object_names(&delta_game.peer, machine_index, names);
}

void delta_peer_game_set_objects_client(const struct delta_peer_objects_client *client)
{
	delta_peer_protocol();
	delta_peer_set_objects_client(&delta_game.peer, client);
}

/* ---------- grenade counts (port/linux/game/mcc_network.c) */

int delta_peer_game_grenades_clients(void)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_grenades_clients(&delta_game.peer);
}

int delta_peer_game_send_grenade_counts(int machine_index, const struct delta_wire_grenade_counts *counts)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_send_grenade_counts(&delta_game.peer, machine_index, counts);
}

void delta_peer_game_set_grenades_client(const struct delta_peer_grenades_client *client)
{
	delta_peer_protocol();
	delta_peer_set_grenades_client(&delta_game.peer, client);
}

/* ---------- the Shadowrun game type's (port/linux/game/shadowrun_network.c) */

void delta_peer_game_set_shadowrun(const struct delta_peer_shadowrun *shadowrun)
{
	delta_peer_protocol();
	delta_peer_set_shadowrun(&delta_game.peer, shadowrun);
}

int delta_peer_game_shadowrun_clients(void)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_shadowrun_clients(&delta_game.peer);
}

int delta_peer_game_send_shadowrun_state(int machine_index, const unsigned char *bytes, int size)
{
	if (!delta_game.ready || delta_game.role != _role_host)
		return 0;
	return delta_peer_send_shadowrun_state(&delta_game.peer, machine_index, bytes, size);
}

int delta_peer_game_shadowrun_ready(void)
{
	return delta_game.ready && delta_game.role == _role_client && delta_peer_client_shadowrun_ready(&delta_game.peer);
}

int delta_peer_game_send_shadowrun_request(const unsigned char *bytes, int size)
{
	if (!delta_game.ready || delta_game.role != _role_client)
		return 0;
	return delta_peer_client_send_shadowrun_request(&delta_game.peer, bytes, size);
}

