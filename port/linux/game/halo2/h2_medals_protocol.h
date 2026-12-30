/* Not yet confirmed against the original game: the rules noted here are
listed, with how each could be observed, at the top of h2_medals_protocol.c. */

/*
H2_MEDALS_PROTOCOL.H

A Halo 2 game's medals and post-game counts as data, with no game in it,
so that they are tested and fuzzed on their own (port/vita/tests/
net_fuzz_h2_medals.c): a player's record, the entry the host sends its
joiners between this project's builds, the joiner's table and its rate
limit. h2_medals.c counts the records in the game and carries the entries
in the distributed netcode's messages (never on the crossplay wire).

The medals are Halo 2's own 24 (the maps' medal event names and
published rules, h2_medals.c), in the order the postgame carnage report
names them: the chains of
2..7+, sniper, collision, bash, stealth, vehicle destroyed, vehicle boarded,
plasma stick, the sprees of 5, 10, 15, 20 and 25, flag grab, flag carrier
kill, flag return, bomb plant, bomb carrier kill, bomb defused.
*/

#ifndef HALO_H2_MEDALS_PROTOCOL_H
#define HALO_H2_MEDALS_PROTOCOL_H

#include <stdint.h>

enum
{
	H2_MEDAL_MULTIPLE_KILL_2 = 0,
	H2_MEDAL_MULTIPLE_KILL_3,
	H2_MEDAL_MULTIPLE_KILL_4,
	H2_MEDAL_MULTIPLE_KILL_5,
	H2_MEDAL_MULTIPLE_KILL_6,
	H2_MEDAL_MULTIPLE_KILL_7,
	H2_MEDAL_SNIPER_KILL,
	H2_MEDAL_COLLISION_KILL,
	H2_MEDAL_BASH_KILL,
	H2_MEDAL_STEALTH_KILL,
	H2_MEDAL_KILLED_VEHICLE,
	H2_MEDAL_BOARDED_VEHICLE,
	H2_MEDAL_PLASMA_STICK,
	H2_MEDAL_5_KILLS_IN_A_ROW,
	H2_MEDAL_10_KILLS_IN_A_ROW,
	H2_MEDAL_15_KILLS_IN_A_ROW,
	H2_MEDAL_20_KILLS_IN_A_ROW,
	H2_MEDAL_25_KILLS_IN_A_ROW,
	H2_MEDAL_FLAG_GRAB,
	H2_MEDAL_FLAG_CARRIER_KILL,
	H2_MEDAL_FLAG_RETURN,
	H2_MEDAL_BOMB_PLANT,
	H2_MEDAL_BOMB_CARRIER_KILL,
	H2_MEDAL_BOMB_DEFUSED,
	H2_MEDAL_COUNT
};

/* our extra medals: not Halo 2's, counted for the report to Delta only (never
shown in the game: the HUD and the postgame report stay Halo 2's). They ride
the spare medal slots of Halo 2's own results record: its statistic table
ends with eight medal counters nothing writes ("unused1" .. "unused8", 78 to
85, src/game_results_record_and_updates.cpp g_game_results_statistic_table),
so the record keeps its shape and each extra keeps a slot of its own.
- Killjoy: a kill of an enemy on a spree of 5 or more, Halo 2's own "spree
  ended" moment (its flavor event, h2_hud.c), as a medal;
- Kill from the grave: a kill made while the killer was dead (a grenade, a
  rocket on its way) */
enum
{
	H2_EXTRA_MEDAL_KILLJOY = 0,
	H2_EXTRA_MEDAL_KILL_FROM_THE_GRAVE,
	H2_EXTRA_MEDAL_COUNT
};

/* the spare slots, and the original's statistic index of the first */
#define H2_EXTRA_MEDAL_SLOTS 8
#define H2_EXTRA_MEDAL_FIRST_STATISTIC 78
/* how many of them the host's entry carries (its two spare bytes) */
#define H2_EXTRA_MEDAL_SENT 2

typedef char h2_extra_medals_fit_check[H2_EXTRA_MEDAL_COUNT <= H2_EXTRA_MEDAL_SENT &&
	H2_EXTRA_MEDAL_SENT <= H2_EXTRA_MEDAL_SLOTS ? 1 : -1];

/* the game's players (their absolute indices), and how many of them the
kills between pairs are kept for (Halo 2's own sixteen: the report's
"killed" and "killed by" columns) */
#define H2_MEDALS_PLAYERS 128
#define H2_MEDALS_VERSUS 16

#define H2_MEDALS_NET_VERSION 2
/* what a joiner takes of the host: this many entries at once, one more
each H2_MEDALS_REFILL_MS (the host sends a player's entry twice a second
when it changed, every player's once a second at most, and all of them
once to a machine that has loaded) */
#define H2_MEDALS_BURST 256
#define H2_MEDALS_REFILL_MS 100

/* a player's record: each medal's count (capped), the longest spree, the
ticks spent alive (the report's average life), kills of each of the first
sixteen players, and the game type's two counts of the report's player
page that this engine does not keep itself: King's kills on the hill and
from it (Halo 2's statistics 28 and 27), Territories' taken and lost (43
and 44) */
struct h2_medal_record
{
	uint8_t counts[H2_MEDAL_COUNT];
	uint16_t best_spree;
	/* (was padding) the kills made by a shot to the head -
	the report's HIT STATS Head Shots */
	uint16_t head_shots;
	uint32_t life_ticks;
	uint8_t kills_of[H2_MEDALS_VERSUS];
	uint16_t type_counts[2];
	/* our extra medals' counts, by spare slot (H2_EXTRA_MEDAL_*) */
	uint8_t extras[H2_EXTRA_MEDAL_SLOTS];
};

/* the host's entry for one player (56 bytes) */
struct h2_medals_net_entry
{
	uint8_t version;
	uint8_t player;
	uint16_t best_spree;
	uint32_t life_ticks;
	uint8_t counts[H2_MEDAL_COUNT];
	uint8_t kills_of[H2_MEDALS_VERSUS];
	uint16_t type_counts[2];
	/* (version 2) the head shots, then the first two extra medals (bytes a
	build without them sent as 0 and never read: the version stays) */
	uint16_t head_shots;
	uint8_t extras[H2_EXTRA_MEDAL_SENT];
};

typedef char h2_medals_net_entry_size_check[sizeof(struct h2_medals_net_entry) == 56 ? 1 : -1];

struct h2_medals_rate
{
	int32_t tokens;
	uint32_t last_ms;
	uint8_t started;
};

struct h2_medals_table
{
	struct h2_medal_record records[H2_MEDALS_PLAYERS];
	uint8_t known[H2_MEDALS_PLAYERS];
	struct h2_medals_rate rate;
	uint32_t serial;
};

/* the medal's string id name in Halo 2's postgame string list
(ui\screens\game_shell\postgame_statistics\werds), and our own plain words
for it when the player's map has none */
char const *h2_medal_string_id(int medal);
char const *h2_medal_fallback_words(int medal);
/* an extra medal's report key and plain words, "" past the last */
char const *h2_extra_medal_key(int extra);
char const *h2_extra_medal_words(int extra);

void h2_medals_net_encode(struct h2_medals_net_entry *entry, int player, struct h2_medal_record const *record);
/* 1 and the player and record it carries; 0 for one that cannot be taken
(its version, its player out of range) */
int h2_medals_net_decode(struct h2_medals_net_entry const *entry, int *player, struct h2_medal_record *record);

void h2_medals_table_reset(struct h2_medals_table *table);
/* a joiner takes an entry of the host's: 1 when kept (its rate let it
through, it decoded, and it differs from what was kept) */
int h2_medals_table_take(struct h2_medals_table *table, struct h2_medals_net_entry const *entry, uint32_t now_ms);
struct h2_medal_record const *h2_medals_table_get(struct h2_medals_table const *table, int player);
int h2_medals_rate_take(struct h2_medals_rate *rate, uint32_t now_ms);

#endif
