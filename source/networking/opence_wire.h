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
  which a client must play the same way (OPENCE_WIRE_RULES).

The first half is plain rules (no game state), tested on their own
(tools/test_opence_wire.py); the second reads the game.

Written from our own specification of OpenCE's behavior (nothing of theirs
was read for it). Enemy vehicle entry was first made by biu788 for OpenCE,
and the feature negotiation by chester; the credit is in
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
(maximum: delta_legacy_maximum): then that number with the features played */
unsigned opence_wire_join_word(unsigned host_version, int flags_known, unsigned flags, unsigned maximum);

/* a host's reading of a client's join word: its number, and its features
(*features) when the host reads feature bits (reads_features: it advertises
0x08) and the rest is OPENCE_WIRE_FEATURES_VERSION; otherwise the word as it
is, with no features (a 44 with a bit set is no 44). Bits of features this
build doesn't play (UTF-8 chat) are masked off, as if not offered */
unsigned opence_wire_join_word_read(unsigned word, int reads_features, unsigned *features);

/* whether a host announcing announce takes a client's join word: its number
is announce, or (a host that reads feature bits) OPENCE_WIRE_FEATURES_VERSION
while announce is one it plays as that (OPENCE_WIRE_FEATURES_OLDEST_HOST on) */
int opence_wire_join_word_taken(unsigned word, unsigned announce, int reads_features);

/* the advertisement's flags a host adds: HALO_PORT_ADVERTISED_CAPABILITIES_FLAG
when it reads feature bits, else none */
unsigned opence_wire_advertised_flags(int reads_features);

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

/* a dedicated server's settings (port/linux/host/dedicated.c): whether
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
/* a joined machine's features (0 for none, or a machine of no index) */
unsigned opence_wire_host_machine_features(long machine_index);

/* whether an optional rule is on for the round being played: a network
multiplayer game (host or client), by the host's round decision
(cooperative_flags), never this machine's own gametype; a local game by its
gametype's flag; never in the campaign or co-op, the editor, a film, or with
no game engine running; 0 otherwise */
int opence_wire_rule_in_play(int rule);

/* (a client, as the host's settings come) logs the optional rules the host
turned on for the round when they change: "OpenCE's enemy vehicle entry is on
for this round" */
void opence_wire_note_round(void);

#endif
