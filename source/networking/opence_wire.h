/*
OPENCE_WIRE.H

The OpenCE compatibility wire (docs/opence-compat.md): everything this
build does to play with OpenCE's machines, as a peer of theirs, in one place.
Delta-to-Delta play is Delta's (delta.h); this is the edge where our
machines meet theirs.

What it owns:
- their version window: the numbers our clients join and our hosts announce
  (delta_legacy_minimum, _maximum and _announce in halo_port_limits.h, which
  the signed legacy table widens);
- their per-version layouts: what a host of each number sends
  (port/linux/game/network_rules.h's layouts, built in and from the table);
- their join word's feature bits (network version 45): the advertisement's
  flag 0x08 says a host reads them, and a client offers the features it plays
  in the top bits of its join request's version word;
- their optional rules: game rules an OpenCE host may turn on for a round,
  which a client must play the same way (OPENCE_WIRE_RULES);
- their lobby status (network version 46): the advertisement's flag 0x10
  says a host reads bit 13 of the join word, and to a client that set it the
  host sends each machine's round trip and its co-op extra enemies once a
  second in the lobby (message 111), which the client answers (112);
- their roster previews (network version 46): 0x10 with a game under way
  says a host answers a client's request for its players (datagram 126) a
  page of 8 at a time (127), which our hosts answer and our clients ask.

The first half is plain rules (no game state), tested on their own
(tools/test_opence_wire.py); the second reads the game.

Written from our own specification of OpenCE's behavior. Enemy vehicle
entry was first made by biu788 for OpenCE, and the feature negotiation by
chester; the roster previews are based on work by chester and Guven
(OpenCE), read under their grant of 2026-12-05. The credit is in
docs/opence-compat.md.
*/

#ifndef __OPENCE_WIRE_H
#define __OPENCE_WIRE_H
#pragma once

/* ---------- constants */

/* the first OpenCE network version whose join word may carry feature bits:
a client that offers any sends exactly this number with them, whatever its
host advertised, and a host takes the bits only with it (a 44 with a bit is
no 44) */
#define OPENCE_WIRE_FEATURES_VERSION 45

/* the numbers a host that reads feature bits plays a client of
OPENCE_WIRE_FEATURES_VERSION at: 43 to 45 share one layout and rules
(network_rules.h, 44 is 43's, 45 is 44's) */
#define OPENCE_WIRE_FEATURES_OLDEST_HOST 43

/* OpenCE's network version 46: a client offers lobby status (bit 13) with
its features in a join word of exactly this number, and only to a host whose
advertisement has 0x08 and 0x10 (or 0x08 and says 46). A host of ours reads
such a word as 45's features and the lobby bit (it plays 46 by 44's layout) */
#define OPENCE_WIRE_LOBBY_VERSION 46

/* the lobby status (111) and its answer (112), one entry each, laid out
little-endian: the host's sample time (4), each machine's round trip in
milliseconds (OPENCE_WIRE_LOBBY_MACHINES of 2, -1 not known), the co-op
extra enemies' percent per player and multiplier (1 each, both 0 for none)
and 2 bytes of 0; the answer the sample time alone. A client takes a status
only with every round trip -1 to OPENCE_WIRE_LOBBY_PING_LIMIT - 1, a percent
of 0 or 25 to 200 with no multiplier, and a multiplier of 0 or 2 to 32 */
#define OPENCE_WIRE_LOBBY_MACHINES 128
#define OPENCE_WIRE_LOBBY_STATUS_SIZE (4 + 2 * OPENCE_WIRE_LOBBY_MACHINES + 4)
#define OPENCE_WIRE_LOBBY_REPLY_SIZE 4
#define OPENCE_WIRE_LOBBY_PING_LIMIT 1000
/* once a second, a sample stale after 3 */
#define OPENCE_WIRE_LOBBY_INTERVAL 1000
#define OPENCE_WIRE_LOBBY_STALE 3000

struct opence_wire_lobby_status
{
	unsigned long sent_at;
	short pings[OPENCE_WIRE_LOBBY_MACHINES];
	unsigned char percent;
	unsigned char multiplier;
};

/* the roster preview of a game under way (network version 46): a searching
client asks the host of a game it heard advertised (flags 0x08, 0x10 and
in progress) for a page of its players with an unconnected datagram (126),
and the host answers with one of the same size (127), so an answer is never
bigger than what asked for it. Both are OPENCE_WIRE_PREVIEW_SIZE bytes, the
type last, from the client's game port to the host's. After the 2-byte
message header, little-endian: the advertisement's nonce (8), the client's
challenge (8), the time limit in minutes (2), OPENCE_WIRE_PREVIEW_ROWS rows
(a name of OPENCE_WIRE_PREVIEW_NAME UTF-16 characters with its 0, the
round trip in milliseconds, -1 not known, 2; whether on Blue, 1; whether
talking, 1), then a byte each: the page's first player, the players in all,
those on Red, the host's own player's row on this page (OPENCE_WIRE_PREVIEW_ROWS
for none), and in co-op the difficulty, friendly fire and extra enemies'
percent and multiplier; the version (46) and the type. The host lists Red
before Blue, each in the network game's order. It answers only while its
game is under way and takes players, at most once in
OPENCE_WIRE_PREVIEW_PAGE_DELAY a source address. Nothing is joined or
kept by a preview */
#define OPENCE_WIRE_PREVIEW_SIZE 254
#define OPENCE_WIRE_PREVIEW_ROWS 8
#define OPENCE_WIRE_PREVIEW_NAME 12
#define OPENCE_WIRE_PREVIEW_PLAYERS 128
#define OPENCE_WIRE_PREVIEW_REQUEST 126
#define OPENCE_WIRE_PREVIEW_REPLY 127
#define OPENCE_WIRE_PREVIEW_PAGE_DELAY 200
/* a client refreshes a page each second and forgets one 3 seconds old */
#define OPENCE_WIRE_PREVIEW_REFRESH 1000
#define OPENCE_WIRE_PREVIEW_TIMEOUT 3000

struct opence_wire_preview_row
{
	unsigned short name[OPENCE_WIRE_PREVIEW_NAME];
	short ping;
	unsigned char blue;
	unsigned char speaking;
};

struct opence_wire_preview
{
	unsigned char nonce[8];
	unsigned char challenge[8];
	short minutes;
	struct opence_wire_preview_row rows[OPENCE_WIRE_PREVIEW_ROWS];
	unsigned char first;
	unsigned char total;
	unsigned char red;
	unsigned char host;
	unsigned char difficulty;
	unsigned char friendly_fire;
	unsigned char percent;
	unsigned char multiplier;
	unsigned char version;
	unsigned char type;
};

/* King of the Hill with more than one hill at once (OpenCE's Multi-Hill,
and its 46's Headhunter, mode 4 on the King engine, two hills by default):
the host's King state has a block of hills past the plain state,
little-endian: the number of hills past the first (4 bytes, 0 to
OPENCE_WIRE_KING_EXTRA_HILLS), then OPENCE_WIRE_KING_EXTRA_HILLS hill ids (4
bytes each, unused ones 0). With one hill the host sends the plain state
alone. Our hosts never send the block, so it is no wire of ours: a client
takes the state either way and reads its plain part as before */
#define OPENCE_WIRE_KING_EXTRA_HILLS 4
#define OPENCE_WIRE_KING_HILLS_SIZE (4 + 4 * OPENCE_WIRE_KING_EXTRA_HILLS)

struct opence_wire_king_hills
{
	int count;
	int hill_ids[OPENCE_WIRE_KING_EXTRA_HILLS];
};

/* OpenCE's optional rules: X(name, join_bit, round_bit, variant_bit,
first_version).
- join_bit: the join word's bit a client sets to say it plays the rule
  (halo_port_limits.h);
- round_bit: the bit of the network game's cooperative_flags (the settings
  record's byte the Xbox left as padding) a host sets for a round the rule is
  on in; clients play by it, never by their own gametype;
- variant_bit: the gametype's universal flag that asks for it (not read by
  this build yet: docs/opence-compat.md, "Open questions");
- first_version: the first OpenCE network version with it.
A rule is never renumbered; a new one is a row here and a new wire. */
#define OPENCE_WIRE_RULES(X) \
	X(enemy_vehicle_entry, 0x8000, 4, 7, 45) /* a player may take an empty seat of a vehicle an opponent rides in (OpenCE's 1.0.9, biu788's) */

enum opence_wire_rule
{
#define OPENCE_WIRE_RULE_ENUM(name, join_bit, round_bit, variant_bit, first_version) _opence_wire_rule_##name,
	OPENCE_WIRE_RULES(OPENCE_WIRE_RULE_ENUM)
#undef OPENCE_WIRE_RULE_ENUM
	NUMBER_OF_OPENCE_WIRE_RULES
};

/* ---------- prototypes/OPENCE_WIRE.C (rules alone) */

/* the join word's features this build plays (HALO_PORT_JOIN_FEATURES) */
unsigned opence_wire_features_played(void);

/* a client's join word (16 bits) to a host: its advertised number alone,
unless the host's advertisement carried the flag 0x08 (flags_known: there was
an advertisement, or it is this machine's own game, whose flags are this
host's) and this build plays a feature and joins OPENCE_WIRE_FEATURES_VERSION
(maximum: delta_legacy_maximum): then that number with the features played;
or, to a host that also sets 0x10 or advertises OPENCE_WIRE_LOBBY_VERSION,
that number with the features and lobby status (HALO_PORT_JOIN_LOBBY) */
unsigned opence_wire_join_word(unsigned host_version, int flags_known, unsigned flags, unsigned maximum);

/* a host's reading of a client's join word: its number, and its features
(*features) when the host reads feature bits (reads_features: it advertises
0x08) and the rest is OPENCE_WIRE_FEATURES_VERSION, or
OPENCE_WIRE_LOBBY_VERSION with lobby status (read as the features of
OPENCE_WIRE_FEATURES_VERSION, its number, and HALO_PORT_JOIN_LOBBY);
otherwise the word as it is, with no features (a 44 with a bit set is no
44). Bits of features this build doesn't play (none today) are masked off,
as if not offered */
unsigned opence_wire_join_word_read(unsigned word, int reads_features, unsigned *features);

/* whether a host announcing announce takes a client's join word: its number
is announce, or (a host that reads feature bits) OPENCE_WIRE_FEATURES_VERSION
while announce is one it plays as that (OPENCE_WIRE_FEATURES_OLDEST_HOST to
OPENCE_WIRE_LOBBY_VERSION: a host announcing 46 takes a 46 client's word with
lobby status, which reads as 45's features, as OpenCE's hosts of 46 do) */
int opence_wire_join_word_taken(unsigned word, unsigned announce, int reads_features);

/* the advertisement's flags a host adds: HALO_PORT_ADVERTISED_CAPABILITIES_FLAG
when it reads feature bits, else none; and HALO_PORT_ADVERTISED_PREVIEW_FLAG
with it when it sends lobby status (lobby_status: opence_wire_host_lobby_status) */
unsigned opence_wire_advertised_flags(int reads_features, int lobby_status);

/* the lobby status's entry (OPENCE_WIRE_LOBBY_STATUS_SIZE bytes) written
and read (0: not one a client takes), and the answer's
(OPENCE_WIRE_LOBBY_REPLY_SIZE: the sample time; 0 when too short) */
void opence_wire_lobby_status_write(unsigned char *entry, struct opence_wire_lobby_status const *status);
int opence_wire_lobby_status_read(unsigned char const *entry, int size, struct opence_wire_lobby_status *status);
void opence_wire_lobby_reply_write(unsigned char *entry, unsigned long sent_at);
int opence_wire_lobby_reply_read(unsigned char const *entry, int size, unsigned long *sent_at);
/* a round trip as the status says it: -1 not known, else at most
OPENCE_WIRE_LOBBY_PING_LIMIT - 1 */
short opence_wire_lobby_ping_clamp(long milliseconds);

/* the roster preview's datagram (OPENCE_WIRE_PREVIEW_SIZE bytes) written
and read, all but its first 2 bytes (the message header, the game's) */
void opence_wire_preview_write(unsigned char *packet, struct opence_wire_preview const *preview);
void opence_wire_preview_read(unsigned char const *packet, struct opence_wire_preview *preview);
/* whether an advertisement's flags say its host answers roster previews of
the game it has under way: 0x08, 0x10 and in progress */
int opence_wire_advertises_previews(unsigned char flags);
/* whether a host takes a request: the type and version, a page that starts
a row of pages within OPENCE_WIRE_PREVIEW_PLAYERS, and a nonce not all 0 */
int opence_wire_preview_request_valid(struct opence_wire_preview const *request);
/* the rows of a page that are players: from first to total, at most a page */
int opence_wire_preview_rows(struct opence_wire_preview const *reply);
/* whether a client takes a host's page of a game of maximum players, with
teams or not: the type and version, counts that fit, a host row on the
page, co-op's settings in their ranges, and every row's round trip, team
(Blue only past Red, and only with teams) and name (ended, no control
characters) as they must be */
int opence_wire_preview_reply_valid(struct opence_wire_preview const *reply, int teams, int maximum);

/* a host's King state of size bytes, whose plain state is plain_size: the
size of its plain part (plain_size) when it is the plain state alone (no
hills past the first: *hills 0), or the plain state and a block of hills
(OPENCE_WIRE_KING_HILLS_SIZE, read into *hills when hills is not NULL); -1
for any other size, or a block of more than OPENCE_WIRE_KING_EXTRA_HILLS */
long opence_wire_king_state_plain(unsigned char const *state, long size, long plain_size,
	struct opence_wire_king_hills *hills);

/* a rule's join bit, its round bit's mask in cooperative_flags, and its first
version; 0 for no rule */
unsigned opence_wire_rule_join_bit(int rule);
unsigned opence_wire_rule_round_mask(int rule);
unsigned opence_wire_rule_first_version(int rule);

/* the rules a round's cooperative_flags turn on, as a mask of join bits (the
features a machine needs to play the round) */
unsigned opence_wire_round_needs(unsigned cooperative_flags);

/* whether a host refuses a machine whose join word offered features for a
round (or the next) that needs needs: a needed feature it did not offer
(OpenCE's hosts refuse it as "version too old"). A local machine (the host's
own) is never refused */
int opence_wire_admission_refused(unsigned needs, unsigned features, int local);

/* the seat rule: whether a player may enter a seat of a unit in which an
enemy sits (another seat), with enemy vehicle entry on or off for the round:
only into a vehicle, only with the rule on (an occupied seat is refused
before this, whoever sits there) */
int opence_wire_enemy_seat_allowed(int enemy_vehicle_entry, int target_is_vehicle);

/* ---------- prototypes/OPENCE_WIRE_GAME.C (the game's state) */

struct game_variant;
struct network_game_server;

/* a dedicated server's settings (port/common/server/host/dedicated.c): whether
this host may host OpenCE's optional rules at all (a player's host never
does: its gametype's flag is not played online), and enemy vehicle entry's
override (server.enemy_vehicle_entry_override_gametype: value takes the
place of the gametype's flag, from the next round) */
void opence_wire_host_configure(int hosts_rules, int override, int value);
/* ... the override and its value in use */
int opence_wire_host_overrides(void);
int opence_wire_host_override_value(void);
/* the round decision of enemy vehicle entry a host makes for a round of
variant (as the round starts; in the lobby, for the next one): off on a
host that hosts no rules, else the override's value, else the gametype's
universal flag bit 7 */
int opence_wire_host_round_rule(struct game_variant const *variant);
/* the join features a host needs from a machine now: in the lobby, the
next round's decision; loading or playing, the round's bit
(cooperative_flags); 0 for no host */
unsigned opence_wire_host_needs_now(struct network_game_server *server);
/* whether this machine's games, as a host, read feature bits (advertise
0x08): always, on every host of ours, a player's host and a dedicated
server alike, whether or not a rule is on, so OpenCE 45 players offer their
features to it. The features it doesn't play are masked off; a rule only
acts in a round the host turns it on for, and only then refuses a machine
that didn't offer it */
int opence_wire_host_reads_features(void);
/* whether the host's join check takes a word with feature bits (45 with
them, to a host of 43 to 45): always, as every host of ours reads them */
int opence_wire_host_takes_features(void);
/* the version the host advertises: 45 (OPENCE_WIRE_FEATURES_VERSION) while
a rule is needed now (opence_wire_host_needs_now), as an OpenCE 45 host with
the rule on does, else announce */
unsigned opence_wire_host_advertised_version(unsigned announce);
/* (the host's join handler) the features of the join request being
handled, from its word (-1: none), kept for the machine it admits */
void opence_wire_host_join_features(int word);
/* (the host's admission) whether the machine joining is refused for a
rule ("version too old"), and when not, its features kept by its index */
int opence_wire_host_admission_refused(long machine_index, int local);
/* a joined machine's features (0 for none, or a machine of no index), and
whether they have UTF-8 chat (the chat bridge sends it its lines as UTF-8) */
unsigned opence_wire_host_machine_features(long machine_index);
int opence_wire_host_machine_utf8_chat(long machine_index);

/* whether an optional rule is on for the round being played: a network
multiplayer game (host or client), by the host's round decision
(cooperative_flags), never this machine's own gametype; a local game by its
gametype's flag; never in the campaign or co-op, the editor, a film, or with
no game engine running; 0 otherwise */
int opence_wire_rule_in_play(int rule);

/* lobby status (version 46), between a network game's rounds:
- (the host's advertisement) whether it says 0x10 for it: in the lobby (while
  a game is under way, 0x10 says the host answers roster previews, below);
- (the host, each frame) the status to each machine that offered the lobby
  bit, once a second, and their answers timed;
- (network_distributed_lobby_message) a status (a client's, from its host)
  or an answer (the host's, from the machine);
- what the lobby shows: a machine's round trip as the status says it (-1:
  not known, or no status), and the host's co-op extra enemies (0: not said) */
int opence_wire_host_lobby_status(void);
/* the roster preview (version 46), a game under way:
- (the host's advertisement) whether it says 0x10 while its game is under
  way: when it answers previews (opence_wire_host_answers_previews), so an
  OpenCE client of 46 shows its players before joining;
- (the host's datagrams) a client's request answered with a page of the
  network game's players, as the request asks;
- (a client searching) the preview of an advertised game under way kept up
  to date, a page at a time, and the host's answers taken (only from the
  address asked, with this client's challenge) */
int opence_wire_host_answers_previews(void);
struct transport_address;
void opence_wire_preview_answer(struct network_game_server *server, struct transport_address const *source,
	void const *message, int size);

struct opence_wire_preview_target
{
	/* the host's address as the game's sockets have it (0: none), and its
	advertisement's nonce */
	unsigned long address;
	unsigned char nonce[8];
	short maximum;
	int teams;
};

struct opence_wire_preview_roster
{
	short total;
	short red;
	/* the host's own player (NONE: not one of the rows, or none) */
	short host;
	short minutes;
	unsigned char difficulty;
	unsigned char friendly_fire;
	unsigned char percent;
	unsigned char multiplier;
	/* the rows heard (those of a page not heard yet are empty) */
	struct opence_wire_preview_row rows[OPENCE_WIRE_PREVIEW_PLAYERS];
	unsigned char loaded[OPENCE_WIRE_PREVIEW_PLAYERS / OPENCE_WIRE_PREVIEW_ROWS];
};

struct network_game_client;
/* (a client searching, each frame it shows a preview) asks the target's
host for its pages, and copies what is known to roster: 1 when a page came
in the last OPENCE_WIRE_PREVIEW_TIMEOUT, else 0 (no target: forgotten) */
int opence_wire_preview_update(struct network_game_client *client, struct opence_wire_preview_target const *target,
	struct opence_wire_preview_roster *roster);
void opence_wire_preview_reset(void);
/* (the client's datagrams) a host's page */
void opence_wire_preview_receive(struct transport_address const *source, void const *message, int size);
void opence_wire_lobby_host_frame(void);
/* (a client, joining) the join word it sends: whether it offered the lobby bit */
void opence_wire_client_joined(unsigned word);
void opence_wire_lobby_message(long machine_index, int type, void const *entry, int size);
short opence_wire_lobby_ping(long machine_index);
int opence_wire_lobby_enemies(int *percent, int *multiplier);

/* OpenCE's shield look permission (message 113, their 46 from 1.1.0c on):
whether a player may draw their own shield look rather than the stock one.
- (network_distributed.c, a client) what a host's message 113 says (1 or 0),
  and a new game, which takes it back to "not allowed" until the host says;
- whether this machine's player may: always in co-op and with no network
  game; a host by its own permission (network_distributed_host_allows_shield_look,
  which our hosts send as 113 to the machines that joined with the lobby bit);
  a client of a network game as its host last said (an older host, which
  sends none, allows none). The shield look reads it (shield_look.c) */
void opence_wire_shield_look_heard(int allowed);
void opence_wire_shield_look_new_game(void);
int opence_wire_shield_look_allowed(void);
/* (a host) whether a machine reads 113: it joined with the lobby bit (OpenCE
  46 and our own clients); a Legacy 44 client is never sent it */
int opence_wire_host_machine_reads_shield_look(long machine_index);
/* OpenCE's kill feed policy (message 114, their 46 from 1.1.1 on): whether
this machine's players may have the kill feed (display.kill_feed).
- (network_distributed.c, a client) what a host's 114 says (1 or 0), and a
  new game, which takes it back to "allowed" until the host says;
- whether they may: with no network game, yes; a host by its own
  network.kill_feed (network_distributed_host_allows_kill_feed, sent as 114
  to the machines that read 113); a client as its host last said (a host
  that sends none leaves each player their own). game_engine.c asks it */
void opence_wire_kill_feed_heard(int allowed);
void opence_wire_kill_feed_new_game(void);
int opence_wire_kill_feed_allowed(void);

/* (a client, as the host's settings come) logs the optional rules the host
turned on for the round when they change: "OpenCE's enemy vehicle entry is on
for this round" */
void opence_wire_note_round(void);

#endif
