/*
HALO_PORT_LIMITS.H

Multiplayer session limits of the native builds (Windows, Linux, Android),
force-included by halo_linux_prefix.h and halo_windows_prefix.h.

The Xbox game allows 16 players on at most 4 machines (up to 4 players each
on split screen). The native builds allow 128 players on up to 128
machines; split screen stays at 4 players per machine.

128 is the largest session that fits the game's existing records: player,
machine and team indices are stored in signed chars (0..127 with NONE), and
a finishing place in 7 bits.
*/

#ifndef __HALO_PORT_LIMITS_H
#define __HALO_PORT_LIMITS_H

/* what a console build asks of the shared code (its capabilities) */
#include "halo_console_features.h"

/* ---------- session limits */

/* A console's build (HALO_CONSOLE_PLAYERS, the original Xbox's) stays the
Xbox: 16 players, though on as many machines as players, one each, as the
native builds' players come. HALO_CONSOLE_LIMITS gives a desktop build the
console's limits, to test the console's side of cross-play against the PC
builds on one computer (configure.py --console-limits); it is never a
release. */
#if defined(HALO_CONSOLE_PLAYERS) || defined(HALO_CONSOLE_LIMITS)
#define HALO_PORT_CONSOLE_LIMITS 1
#ifdef HALO_CONSOLE_PLAYERS
/* HALO_CONSOLE_PLAYERS (configure.py --console-players) is the players the
console's build takes: 16, the Xbox's, unless a test build asks for 32 or 64
(which a stock console's memory does not hold: the build says so when it
starts). The tables of the players, the machines and the tunnel's peers
(P2P_MAXIMUM_PEERS, p2p_internal.h) are sized by it; a host's game with more
is left as a full game is (network_client_message_handler.c). */
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS HALO_CONSOLE_PLAYERS
/* one more machine than players: a dedicated host is machine #0, so 16
players are machines #1 to #16 */
#define HALO_PORT_MAXIMUM_NETWORK_MACHINES (HALO_CONSOLE_PLAYERS + 1)
#else
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS 16
#define HALO_PORT_MAXIMUM_NETWORK_MACHINES 16
#endif
#else
#define HALO_PORT_MAXIMUM_NETWORK_PLAYERS 128
#define HALO_PORT_MAXIMUM_NETWORK_MACHINES 128
#endif

/* the slots on the network: the PC builds' (128 and 128 since network
version 11; network version 28 keeps them), which never change; a build with the console's limits folds the PCs' game settings
record and game type states into its own slots as they arrive
(port/linux/game/network_game_layout.c) */
#define HALO_PORT_WIRE_NETWORK_PLAYERS 128
#define HALO_PORT_WIRE_NETWORK_MACHINES 128

/* a host polls its listening socket and one socket per machine; the Xbox's
Winsock headers default to 64 (the prefix headers define FD_SETSIZE from
this before any of them is read) */
#define HALO_PORT_FD_SETSIZE 256

/* ---------- memory capacity for these limits (game state and pools) */

#include "halo_port_capacity.h"

/* ---------- the desktop extras a console's build leaves out */

#include "halo_port_features.h"

/* ---------- Project Ark's hooks in the shared code: nothing without HALO_ARK
(ark_hooks.h) */

#include "ark_hooks.h"

/* ---------- a dedicated server's bots, a module of their own: the shared
code's hooks for them, nothing without the module (server_bots_hooks.h) */

#include "server_bots_hooks.h"

/* ---------- struct network_game layout

The game settings record (struct network_game) is declared separately in
several networking and interface units; its layout follows from the limits.
Every copy checks its offsets against these values. The Xbox values (4
machines, 16 players) are 0x226 and 0x434. */

#define HALO_PORT_NETWORK_MACHINE_SIZE 0x44
#define HALO_PORT_NETWORK_PLAYER_SIZE 0x20
#define HALO_PORT_NETWORK_GAME_MACHINES_OFFSET 0x114
#define HALO_PORT_NETWORK_GAME_PLAYER_COUNT_OFFSET \
	(HALO_PORT_NETWORK_GAME_MACHINES_OFFSET + HALO_PORT_MAXIMUM_NETWORK_MACHINES * HALO_PORT_NETWORK_MACHINE_SIZE)
#define HALO_PORT_NETWORK_GAME_PLAYERS_OFFSET (HALO_PORT_NETWORK_GAME_PLAYER_COUNT_OFFSET + 2)
#define HALO_PORT_NETWORK_GAME_PLAYERS_END \
	(HALO_PORT_NETWORK_GAME_PLAYERS_OFFSET + HALO_PORT_MAXIMUM_NETWORK_PLAYERS * HALO_PORT_NETWORK_PLAYER_SIZE)
#define HALO_PORT_NETWORK_GAME_RANDOM_SEED_OFFSET (HALO_PORT_NETWORK_GAME_PLAYERS_END + 2)
/* (then the gametype's PC options, struct game_variant_options: 0x1C bytes) */
#define HALO_PORT_NETWORK_GAME_VARIANT_OPTIONS_OFFSET (HALO_PORT_NETWORK_GAME_PLAYERS_END + 0xA)
#define HALO_PORT_NETWORK_GAME_LOCAL_DATA_OFFSET (HALO_PORT_NETWORK_GAME_PLAYERS_END + 0x26)
#define HALO_PORT_NETWORK_GAME_SIZE (HALO_PORT_NETWORK_GAME_PLAYERS_END + 0x2A)
/* ... at the network's slots (13,120 bytes) */
#define HALO_PORT_WIRE_NETWORK_GAME_SIZE (HALO_PORT_NETWORK_GAME_MACHINES_OFFSET + \
	HALO_PORT_WIRE_NETWORK_MACHINES * HALO_PORT_NETWORK_MACHINE_SIZE + 2 + \
	HALO_PORT_WIRE_NETWORK_PLAYERS * HALO_PORT_NETWORK_PLAYER_SIZE + 0x2A)

/* ---------- system link protocol

The native builds' messages differ from the Xbox game's (longer arrays, the
game settings record in fragments), so they search for games with their own
protocol version and never see the Xbox game's, or it theirs. */

#define HALO_PORT_NETWORK_GAME_MESSAGE_VERSION 2

/* The native builds' network code has a version of its own (an unsigned
16-bit number): machines of different versions cannot play together, and a
client does not join a host of another version, but tells the player which
is newer (network_client_manager.c). A host advertises it, with its netcode,
in its game's advertisement's reserved bytes (network_server_message_handler.c),
which hosts built before there was a version send as zeros: version 0.
Raise it with any change to what the machines send each other. */
#define HALO_PORT_NETWORK_VERSION 32
/* ... the versions whose hosts a client joins: its own, and those that differ
from it only in what the other machines leave out (a message a machine of
the other version does not know it drops). Which are which is delta.h's
table (DELTA_LEGACY_VERSIONS): the minimum is its newest breaking version,
the maximum its newest and the next (DELTA_LEGACY_PRESUMED): hosts of
OpenCE's next versions are joined before a release follows them, as most of its raises leave the game's
messages as they were (they stay numbers
here, which the command repository reads). A host
never checks a client's version: the client does (network_client_manager.c),
so the range is the client's. */
#define HALO_PORT_NETWORK_VERSION_MINIMUM 11
#define HALO_PORT_NETWORK_VERSION_MAXIMUM 45
/* ... the numbers in use (port/linux/src/delta.c): the three above, until a
legacy table (docs/delta/versioning.md) widens them; code asks these, not the numbers */
int delta_legacy_announce(void);
int delta_legacy_minimum(void);
int delta_legacy_maximum(void);
/* ... and whether a game this machine hosts is under way, which holds the
number announced until its end (delta.h, auto-announce) */
void delta_legacy_hold(int hold);
/* ... the advertisement's reserved bytes: the version (a little-endian word),
then flags, then (version 37) the game's kind: an OpenCE game type in the low
seven bits, Hardcore in bit 7; our hosts send the game modes layer's kind
(docs/modes.md) when they announce 37 or later, 0 before. A Delta host's
own bytes are at the tail (delta.h, DELTA_ADVERTISED_TAG_OFFSET). */
#define HALO_PORT_ADVERTISED_VERSION_OFFSET 0
#define HALO_PORT_ADVERTISED_FLAGS_OFFSET 2
#define HALO_PORT_ADVERTISED_KIND_OFFSET 3
#define HALO_PORT_ADVERTISED_KIND_VERSION 37
/* ... the host plays the distributed netcode (always, since the lockstep
netcode was removed; hosts of version 4 built before then may not) */
#define HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG 0x01
/* ... the game is under way (loading, playing or over), not in its lobby:
the menus show it before joining it (hosts built before then never set it) */
#define HALO_PORT_ADVERTISED_IN_PROGRESS_FLAG 0x02
/* ... a dedicated server's game (version 39): set by a dedicated server that
announces 39 or later (delta_peer_advertised_flags); hosts of the old Delta
layout set 0x04 for Delta (delta.h's DELTA_ADVERTISED_FLAG) */
#define HALO_PORT_ADVERTISED_DEDICATED_FLAG 0x04
#define HALO_PORT_ADVERTISED_DEDICATED_VERSION 39
/* Only hosts setting this flag understand the high bits of the join word.
A plain 43, 44 or 45 promises no extensions. */
#define HALO_PORT_ADVERTISED_CAPABILITIES_FLAG 0x08
#define HALO_PORT_JOIN_UTF8 0x4000
#define HALO_PORT_CHAT_CAPABILITIES HALO_PORT_JOIN_UTF8

#define HALO_PORT_JOIN_ENEMY_ENTRY 0x8000
#define HALO_PORT_VEHICLE_CAPABILITIES HALO_PORT_JOIN_ENEMY_ENTRY

#define HALO_PORT_JOIN_FEATURES (HALO_PORT_CHAT_CAPABILITIES | HALO_PORT_VEHICLE_CAPABILITIES)
#define HALO_PORT_JOIN_MASK (HALO_PORT_JOIN_UTF8 | HALO_PORT_JOIN_ENEMY_ENTRY)
#define HALO_PORT_JOIN_VERSION(value) (((value) & ~HALO_PORT_JOIN_MASK) == 45 ? 45 : (value))
/* OpenCE's network version 46 (its hosts advertise 44, the number its
browsers of 44 and 45 list): the advertisement's flag 0x10 says the host
answers a roster preview before joining (messages 126 and 127) and reads
bit 13 of the join word (lobby status, distributed messages 111 and 112).
Its client of 46 sends 46 with bits 13 to 15 only to a host that sets 0x08
and 0x10 (or 0x08 and advertises 46); to 0x08 alone it sends 45 with bits
14 and 15, as a client of 45 does. No host of ours sets 0x10, so their
clients of 46 join ours as clients of 45, and ours offer 45 to their hosts
of 46, which take it. Delta never gives 0x10 or bit 13 a meaning of its own
(tools/test_opence_join_features.py) */
#define HALO_PORT_ADVERTISED_PREVIEW_FLAG 0x10
#define HALO_PORT_JOIN_LOBBY 0x2000

/* (OpenCE's 45, as this build plays it: enemy vehicle entry and UTF-8
chat. A client of ours offers them (45 | 0xC000) only to a host whose
advertisement carries the flag; to any other it says its host's number alone
(network_rules_join_request_tail). Every host of ours sets the flag, so
OpenCE's clients of 45 offer it their features, and those that offered UTF-8
chat get the chat bridge's lines as UTF-8 (delta_chat_bridge.h). All of it goes through the
OpenCE compatibility wire, source/networking/opence_wire.h;
tools/test_opence_join_features.py and tools/test_opence_wire.py check it.) */

/* a message header's 12-bit length allows messages of up to 0xFFF bytes,
header included; the per-tick update of 128 players is 3,857 */
#define HALO_PORT_MAXIMUM_NETWORK_MESSAGE_SIZE 0x1000

/* the packet codec's limit on a decoded or encoded packet; the per-tick
update of 128 players decodes to 0x1010 bytes */
#define HALO_PORT_NETWORK_PACKET_SIZE 0x1100

/* the game settings record (HALO_PORT_NETWORK_GAME_SIZE, 13,120 bytes at 128
machines and players) does not fit one message; it is sent in pieces of
this many bytes (4 pieces), each 3,594 bytes on the wire */
#define HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE 0xE00

#endif /* __HALO_PORT_LIMITS_H */
