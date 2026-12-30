/*
H2_ASSAULT.C

Halo 2's Assault (port), on a Halo 2 level: a team carries a bomb to the
other team's plate, arms it there, and scores when it goes off.

The rules, from the behavior of Halo 2's capture the flag and assault
engine in Kirk's Halo 2 decompilation (one engine for both: the assault
side's choices noted below) and the settings of MCC's Halo 2 game variant
files (halo2/game_variants: 29_multi_bomb, 30_single_bomb, 31_single_bomb_fast,
32_neutral_bomb, 33_blast_resort):

- The map's bombs: its scenario's netgame flags of type 2 (Halo 2's "assault
  bomb spawn"), one a team (team 0 red, 1 blue) and the neutral one (a flag
  of the neutral game only, its flags' bit 2); its plates: type 3 (Halo 2's
  "assault bomb return"), each in its team's base. A flag's flags say which
  games it is in: bit 0 the multi bomb game's, bit 1 the single bomb's,
  bit 2 the neutral bomb's (a flag of none: every game's).
- Multi bomb: each team has its own bomb at its spawn and carries it to the
  other team's plate. Single bomb: one team defends its plate, the other
  attacks with its bomb; the sides switch every round. Neutral bomb: one bomb
  in the middle, either team carries it to the other's plate.
- A bomb is picked up by running over it: only its own team's (multi, single
  bomb), anyone (neutral). A bomb planted is no one's to pick up. With the
  variant's touch return (bit 2 of MCC's flags at 0xF0) a defender running
  over an enemy's dropped bomb sends it home.
- The carrier standing within a world unit of a plate he may arm (another
  team's: in single bomb the defenders') arms the bomb: after the variant's
  arming time there (MCC's 0x108: 5 s, neutral 10 s) it is planted on the
  plate, out of everyone's hands ("Bomb planted!"), and goes off after the
  fuse (MCC's 0x10A: 3 s). Leaving the plate or dying loses the arming done,
  unless sticky arming (bit 5) keeps it with the bomb until it goes home.
- It goes off: everyone within its blast dies (the plate's team's players
  are the carrier's kills, his own team's count nothing), the carrier and
  his team score a point ("#cause_team scored!"), and the bomb is home again.
- A dropped bomb no one carries goes home after the variant's reset time
  (MCC's 0xF4: 30 s, the fast game's 20 s). The countdown waits while a
  player who could carry it stands within the multiplayer globals' reset
  stop distance of it (one riding by in a vehicle, say).
- The carrier runs at the variant's speed (MCC's 0xF8: 0 slow, 0.75 times;
  1 normal; 2 fast, 1.25 times - every MCC Assault game but Blast Resort is
  slow), given back over a second and a half as Halo 2's CTF and Oddball
  carriers' (h2_rules.c, which also gives him the carrier's extra damage).
- The carrier takes no driver's seat and no gunner's: Halo 2's bomb weapon
  is flagged "prevents driving" and "prevents gunning" (its weapon flags'
  bits 20 and 21, read from the map), which a unit entering a seat of that
  kind is refused by, unless the variant allows it (bit 4 of MCC's flags, set
  in no MCC game). He may ride as a passenger.
- No defusing: Halo 2's Assault has none. A planted bomb is no one's to
  touch and goes off when its fuse is done.
- Rounds (MCC's rounds at 0x4C, score to win a round at 0x50, round time at
  0x54): the round ends when a team reaches the score to win it, or its time
  runs out (with sudden death, bit 1, not while a bomb is carried or armed);
  every player starts again at a spawn of his team, the bombs go home, and
  in single bomb the defenders change. The game ends after its rounds (or,
  of one round, when a team has the score to win), the most points winning.

The bomb is Halo 2's own weapon (h2_weapons.c's "assault_bomb", made on the
stand-in's ball as the oddball is); where the level's file has none made,
or with HALO_ASSAULT_FLAG_MODEL=1, the stand-in flag of the player's Halo
map, as CTF's.

Built on CTF: an Assault game type is a CTF variant with Assault's magic and
settings in the variant's bytes past CTF's own (struct assault_variant here;
CTF's own bytes zero), its engine CTF's with these callbacks over it
(assault_engine_get, the hooks in game_engine.c); on a Halo CE map it is CTF.

Host authoritative: only the host (a local game's machine, a network game's
host) moves the bombs, arms them and scores; its clients take the bombs'
objects, carriers, arming, rounds, scores and the events told from the game
type's state it sends (assault_write_network_state, in CTF's place, the
game engine's existing state message) and check every value before taking
it. No new message kind.

HALO_ASSAULT_LOG=1 logs the bombs, scores and rounds once a second, on a
host and on a client (what it has from the host). HALO_ASSAULT_TEST=<s> has
the host play the objective: every that many seconds the last player is
stood on his bomb, two seconds later on the plate it arms at, and kept there
while it arms; HALO_ASSAULT_TEST_DEFENDER=1 has blue defend first in single
bomb (the test's player is red); HALO_ASSAULT_TEST_SEATS=1 has the test's
carrier stood by the nearest vehicle instead of the plate, and logs which
of its seats he may take; HALO_ASSAULT_TEST_CARRIER_DRIVES=1 plays with the
variant's "carrier drives" setting on; HALO_ASSAULT_TEST_DROP=1 has the
test's carrier drop the bomb once a third armed.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "game/players_runtime.h"
#include "interface/hud_messaging.h"
#include "items/items.h"
#include "items/projectile_definitions.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "effects/effects.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "text/unicode.h"
#include "units/unit_definitions.h"
#include "units/units.h"

#include "h2_cache.h"
#include "h2_assault.h"
#include "h3_results.h"
#include "h2_medals.h"
#include "h2_rules.h"
#include "lang.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- the platform's and the game's */

void platform_log(char const *format, ...);
boolean network_game_distributed_client(void);
byte distributed_player_to_byte(long player_index);
long distributed_player_from_byte(byte player_index);
boolean h2_rules_level(void);
boolean h3_level_direct_loaded(void);
void game_engine_play_h2_announcement(char const *h2_name);
/* h2_hud.c's: Halo 2's multiplayer events (the line for one audience, the
announcer's line of one), the count read for the level */
int h2_hud_mp_event_line(int kind, int event, int audience, long cause_player_index, long effect_player_index, long effect_team,
	wchar_t *out, long out_count);
char const *h2_hud_mp_event_audience_sound(int kind, int event, int audience);
long h2_hud_mp_event_count(void);
/* network_damage.c's, damage.c's */
void network_damage_host_kill_for_player(long object_index, long player_index);
void damage_kill_object_no_statistics(long object_index);
/* game_engine_ctf.c's, game_engine.c's */
extern struct game_engine ctf_engine;
struct game_variant *build_game_variant_ctf(struct game_variant *variant);

/* ---------- constants */

enum
{
	H2A_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H2A_TEAMS = 2,
	/* the bombs: red's, blue's, the neutral one */
	H2A_SLOTS = 3,
	H2A_NEUTRAL = 2,
	H2A_MAXIMUM_PLATES = 8,
	H2A_NONE = 0xFF,
	/* Halo 2's multiplayer events of Assault (the multiplayer globals'
	assault block: its events' display strings) */
	H2A_EVENTS_KIND = 8,
	H2A_EVENT_GAME = 0,
	H2A_EVENT_TAKEN = 1,
	H2A_EVENT_DROPPED = 2,
	H2A_EVENT_RETURNED_BY = 3,
	H2A_EVENT_RESET = 4,
	H2A_EVENT_SCORED = 5,
	H2A_EVENT_SIDES = 6,
	H2A_EVENT_PLANTED = 13,
	H2A_EVENT_ARMING = 14,
	/* (a player by his team's dropped bomb, its reset waiting) */
	H2A_EVENT_CONTESTED = 16,
	/* the audiences */
	H2A_AUDIENCE_CAUSE_PLAYER = 0,
	H2A_AUDIENCE_CAUSE_TEAM = 1,
	H2A_AUDIENCE_EFFECT_TEAM = 3,
	H2A_AUDIENCE_ALL = 4,
	/* the events a client is told of, kept for it (a ring) */
	H2A_EVENT_RING = 8,
	H2A_NETWORK_STATE_VERSION = 1,
	/* the goals (nav points): each bomb's, then each plate's */
	H2A_GOAL_BOMB = 0,
	H2A_GOAL_PLATE = 3,
	/* the blast drawn: the globals' grenades' explosions */
	H2A_BLAST_EFFECTS = 2,
};

/* the plate's arming reach (world units: the decompilation's squared
distance under 1), how near home a bomb is at home, its blast's reach where
the map's damage effect is not read */
#define H2A_ARM_RADIUS 1.0f
#define H2A_HOME_RADIUS 1.0f
#define H2A_BLAST_RADIUS 2.5f
/* (the reach of a player by a dropped bomb that stops its reset, where the
multiplayer globals' is not read) */
#define H2A_RESET_STOP_RADIUS 1.0f
/* Halo 2's weapon flags: "prevents driving", "prevents gunning" */
#define H2A_WEAPON_PREVENTS_DRIVING (1UL << 20)
#define H2A_WEAPON_PREVENTS_GUNNING (1UL << 21)
/* (the same flags: its holder throws no grenades) */
#define H2A_WEAPON_PREVENTS_GRENADES (1UL << 6)

/* the game's scores no state may pass */
#define H2A_MAXIMUM_SCORE 10000L

/* ---------- the variant */

enum
{
	/* 'ASLT' */
	ASSAULT_VARIANT_MAGIC = 0x544C5341,
	ASSAULT_VARIANT_VERSION = 1,
};

enum
{
	_assault_multi_bomb = 0,
	_assault_single_bomb,
	_assault_neutral_bomb,
	NUMBER_OF_ASSAULT_MODES
};

/* MCC's flags (0xF0) */
enum
{
	_assault_sudden_death_bit = 1,
	_assault_touch_return_bit = 2,
	/* (the carrier may drive and gun) */
	_assault_carrier_drives_bit = 4,
	_assault_sticky_arming_bit = 5,
};

/* an Assault game type's settings, in the variant's bytes where CTF's are
(CTF's own first, zero) */
struct assault_variant
{
	byte ctf[8];
	unsigned long magic;
	byte version;
	byte mode;
	byte arming_seconds;
	byte fuse_seconds;
	short reset_seconds;
	byte flags;
	byte carrier_speed;
	byte enemy_bomb_waypoint;
	/* rounds in a game (0 or 1: one), seconds a round (0: no limit) */
	byte rounds;
	short round_seconds;
};

typedef char verify_assault_variant_size[
	sizeof(struct assault_variant) == 24 && sizeof(struct assault_variant) <= sizeof(union game_engine_variant) ? 1 : -1];

/* ---------- structures */

struct h2a_spawn
{
	boolean present;
	real_point3d point;
	real facing;
	/* (MCC's flags: the games it is in) */
	short games;
};

struct h2a_plate
{
	real_point3d point;
	short team;
	short games;
};

struct h2a_event
{
	byte sequence;
	byte event;
	byte cause;
	byte cause_team;
	byte effect_team;
	byte plate;
	byte pad[2];
};

/* Assault's state on the wire, where CTF's would be */
struct assault_network_state
{
	byte version;
	byte mode;
	byte round;
	byte defender;
	long bombs[H2A_SLOTS];
	byte carriers[H2A_SLOTS];
	/* arming done (0 to 255 of the arming time), the plate armed at, planted */
	byte arming[H2A_SLOTS];
	byte plates[H2A_SLOTS];
	byte planted[H2A_SLOTS];
	long team_score[H2A_TEAMS];
	long round_ticks_left;
	byte armed[H2A_PLAYERS];
	byte carrier_kills[H2A_PLAYERS];
	struct h2a_event events[H2A_EVENT_RING];
};

typedef char verify_assault_network_state_fits[
	sizeof(struct assault_network_state) <= GAME_ENGINE_MAXIMUM_NETWORK_STATE_SIZE ? 1 : -1];

static struct
{
	struct game_engine engine;
	/* the level's (h2_assault_map_loaded) */
	char map_name[64];
	struct h2a_spawn spawns[H2A_SLOTS];
	struct h2a_plate plates[H2A_MAXIMUM_PLATES];
	long plate_count;
	real blast_radius;
	real reset_stop_radius;
	/* (Halo 2's bomb weapon's flags: what its holder is refused) */
	unsigned long bomb_weapon_flags;
	/* the game's settings */
	long mode;
	long arming_ticks;
	long fuse_ticks;
	long reset_ticks;
	unsigned long flags;
	long carrier_speed;
	long rounds;
	long round_ticks;
	/* the bombs: their objects, carriers (and the last), arming done and
	where, planted (its fuse left), how long dropped */
	long bombs[H2A_SLOTS];
	long carriers[H2A_SLOTS];
	long last_carriers[H2A_SLOTS];
	long arming[H2A_SLOTS];
	long arming_plates[H2A_SLOTS];
	boolean planted[H2A_SLOTS];
	long fuses[H2A_SLOTS];
	long dropped_ticks[H2A_SLOTS];
	/* (how long it has lain with no one by it, whether someone is) */
	long lying_ticks[H2A_SLOTS];
	boolean contested[H2A_SLOTS];
	/* (the host's: dropping the bomb to plant it, no "dropped") */
	boolean planting;
	/* the game's */
	long team_score[H2A_TEAMS];
	long round_score[H2A_TEAMS];
	long round;
	long defender;
	long round_ticks_left;
	byte armed[H2A_PLAYERS];
	byte carrier_kills[H2A_PLAYERS];
	/* the events told (the host's ring; a client's last seen) */
	struct h2a_event events[H2A_EVENT_RING];
	byte sequence;
	byte seen;
	boolean seen_any;
	long blast_effects[H2A_BLAST_EFFECTS];
	/* (a game with no bomb: said once) */
	boolean none_logged;
	long test_next;
	long test_step;
} h2a;

/* ---------- the variant */

boolean assault_variant(
	struct game_variant const *variant)
{
	struct assault_variant settings;

	if (!variant || variant->game_engine_index != game_engine_ctf)
		return FALSE;
	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	return settings.magic == ASSAULT_VARIANT_MAGIC && settings.version != 0;
}

void assault_variant_clamp(
	struct game_variant *variant)
{
	struct assault_variant settings;

	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	csmemset(settings.ctf, 0, sizeof(settings.ctf));
	settings.version = ASSAULT_VARIANT_VERSION;
	settings.mode = (byte)PIN(settings.mode, 0, NUMBER_OF_ASSAULT_MODES - 1);
	settings.arming_seconds = (byte)PIN(settings.arming_seconds, 0, 15);
	settings.fuse_seconds = (byte)PIN(settings.fuse_seconds, 0, 15);
	settings.reset_seconds = (short)PIN(settings.reset_seconds, 0, 0x7FFF);
	settings.carrier_speed = (byte)PIN(settings.carrier_speed, 0, 2);
	settings.enemy_bomb_waypoint = (byte)PIN(settings.enemy_bomb_waypoint, 0, 3);
	settings.rounds = (byte)PIN(settings.rounds, 0, 16);
	settings.round_seconds = (short)PIN(settings.round_seconds, 0, 3600);
	memcpy(&variant->game_engine_variant, &settings, sizeof(settings));
	variant->universal_variant.teams = TRUE;
}

/* MCC's Halo 2 Assault variants (their settings as the files have them) */
static struct game_variant *build_game_variant_assault_mode(
	struct game_variant *variant,
	wchar_t const *name,
	long mode,
	long score_to_win,
	long rounds,
	long round_seconds,
	long arming_seconds,
	long reset_seconds)
{
	struct game_variant result;
	struct assault_variant settings;

	build_game_variant_ctf(&result);
	csmemset(result.human_readable_game_description, 0, sizeof(result.human_readable_game_description));
	ustrncpy(result.human_readable_game_description, name, NUMBEROF(result.human_readable_game_description) - 1);
	csmemset(&result.game_engine_variant, 0, sizeof(result.game_engine_variant));
	/* (MCC's: 10 s respawn, 10 s suicide penalty) */
	result.universal_variant.score_to_win = score_to_win;
	result.universal_variant.respawn_time = 10 * TICKS_PER_SECOND;
	result.universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
	csmemset(&settings, 0, sizeof(settings));
	settings.magic = ASSAULT_VARIANT_MAGIC;
	settings.version = ASSAULT_VARIANT_VERSION;
	settings.mode = (byte)mode;
	settings.arming_seconds = (byte)arming_seconds;
	settings.fuse_seconds = 3;
	settings.reset_seconds = (short)reset_seconds;
	/* (sudden death, sticky arming: MCC's 0x22) */
	settings.flags = (byte)(FLAG(_assault_sudden_death_bit) | FLAG(_assault_sticky_arming_bit));
	settings.enemy_bomb_waypoint = 1;
	settings.rounds = (byte)rounds;
	settings.round_seconds = (short)round_seconds;
	memcpy(&result.game_engine_variant, &settings, sizeof(settings));
	*variant = result;
	return variant;
}

struct game_variant *build_game_variant_assault(
	struct game_variant *variant)
{
	/* (29_multi_bomb: 3 points, one round, 5 s arming, 30 s reset) */
	return build_game_variant_assault_mode(variant, L"Assault", _assault_multi_bomb, 3, 0, 0, 5, 30);
}

struct game_variant *build_game_variant_single_bomb(
	struct game_variant *variant)
{
	/* (30_single_bomb: 5 rounds of 3 minutes, a point wins one) */
	return build_game_variant_assault_mode(variant, L"Single Bomb", _assault_single_bomb, 1, 5, 180, 5, 30);
}

struct game_variant *build_game_variant_neutral_bomb(
	struct game_variant *variant)
{
	/* (32_neutral_bomb: 5 rounds of 2 minutes, 10 s arming) */
	return build_game_variant_assault_mode(variant, L"Neutral Bomb", _assault_neutral_bomb, 1, 5, 120, 10, 30);
}

/* ---------- the level's bombs and plates */

static short h2a_read16(unsigned char const *p)
{
	return (short)((unsigned short)p[0] | ((unsigned short)p[1] << 8));
}

static real h2a_readf(unsigned char const *p)
{
	unsigned long bits = (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) |
		((unsigned long)p[3] << 24);
	real value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

void h2_assault_map_cleared(
	void)
{
	csmemset(h2a.spawns, 0, sizeof(h2a.spawns));
	h2a.plate_count = 0;
	h2a.blast_radius = H2A_BLAST_RADIUS;
	h2a.reset_stop_radius = H2A_RESET_STOP_RADIUS;
	h2a.bomb_weapon_flags = 0;
	h2a.map_name[0] = 0;
}

/* the bomb's blast: the reach of the multiplayer globals' map's assault bomb
damage (a jpt! whose name has "assault_bomb" in it: Halo 2's damage effect
begins with its radius' bounds); FALSE none read */
static boolean h2a_read_blast(struct h2_cache *cache)
{
	long count = cache ? h2_cache_tag_count(cache) : 0, k;

	for (k = 0; k < count; k++)
	{
		struct h2_cache_tag tag;
		char const *name;
		unsigned char const *p;
		real upper;

		if (!h2_cache_tag_get(cache, k, &tag) || tag.group_tag != 'jpt!')
			continue;
		name = h2_cache_tag_name(cache, k);
		if (!name || !strstr(name, "assault_bomb") || !(p = h2_cache_at(cache, tag.address, 8)))
			continue;
		/* (its full damage's reach: the lower bound) */
		upper = h2a_readf(p);
		platform_log("assault: the bomb's damage %s: radius %.2f to %.2f", name, upper, h2a_readf(p + 4));
		if (upper == upper && upper > 0.5f && upper < 20.0f)
		{
			h2a.blast_radius = upper;
			return TRUE;
		}
	}
	return FALSE;
}

/* the multiplayer globals' reset stop distance (mulg: its runtime block's
constants, the distance of a player from a dropped flag or bomb that stops
its reset) and the bomb weapon's flags, from a cache that has them */
static boolean h2a_read_globals(struct h2_cache *cache)
{
	long tag = cache ? h2_cache_tag_find(cache, 'mulg', "multiplayer\\multiplayer_globals") : NONE;
	struct h2_cache_tag mulg;
	unsigned long runtime, constants;
	long count = 0;
	unsigned char const *p;
	real radius;

	if (tag == NONE || !h2_cache_tag_get(cache, tag, &mulg) || mulg.group_tag != 'mulg' ||
		!h2_cache_block(cache, mulg.address + 8, 0x540, &count, &runtime) || count < 1)
	{
		return FALSE;
	}
	count = 0;
	if (!h2_cache_block(cache, runtime + 0x530, 0xDC, &count, &constants) || count < 1 ||
		!(p = h2_cache_at(cache, constants + 0xD8, 4)))
	{
		return FALSE;
	}
	radius = h2a_readf(p);
	platform_log("assault: the multiplayer globals' reset stop distance %.2f", radius);
	if (!(radius == radius && radius > 0.1f && radius < 10.0f))
		return FALSE;
	h2a.reset_stop_radius = radius;
	return TRUE;
}

static boolean h2a_read_bomb_weapon(struct h2_cache *cache)
{
	long tag = cache ? h2_cache_tag_find(cache, 'weap', "objects\\weapons\\multiplayer\\assault_bomb\\assault_bomb") : NONE;
	struct h2_cache_tag weapon;
	unsigned char const *p;

	if (tag == NONE || !h2_cache_tag_get(cache, tag, &weapon) || weapon.group_tag != 'weap' ||
		!(p = h2_cache_at(cache, weapon.address + 0x12C, 4)))
	{
		return FALSE;
	}
	h2a.bomb_weapon_flags = (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) |
		((unsigned long)p[3] << 24);
	platform_log("assault: the bomb weapon's flags %08lx (prevents driving %s, gunning %s, grenades %s)", h2a.bomb_weapon_flags,
		h2a.bomb_weapon_flags & H2A_WEAPON_PREVENTS_DRIVING ? "yes" : "no",
		h2a.bomb_weapon_flags & H2A_WEAPON_PREVENTS_GUNNING ? "yes" : "no",
		h2a.bomb_weapon_flags & H2A_WEAPON_PREVENTS_GRENADES ? "yes" : "no");
	return TRUE;
}

void h2_assault_map_loaded(
	struct h2_cache *cache,
	struct h2_cache *shared,
	char const *map_name)
{
	struct h2_cache_tag scenario;
	long flag_count = 0, k;
	unsigned long flags = 0;

	h2_assault_map_cleared();
	if (!cache || !h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario) ||
		!h2_cache_block(cache, scenario.address + 0x118, 0x20, &flag_count, &flags) || flag_count <= 0)
	{
		return;
	}
	snprintf(h2a.map_name, sizeof(h2a.map_name), "%s", map_name ? map_name : "");
	if (flag_count > 256)
		flag_count = 256;
	for (k = 0; k < flag_count; k++)
	{
		unsigned char const *h = h2_cache_at(cache, flags + 0x20 * k, 0x20);
		short type, team, games;
		real_point3d point;

		/* (Halo 2's netgame flag: its point, facing @0xC, type @0x10, team
		@0x12, identifier @0x14, flags @0x16) */
		if (!h || ((type = h2a_read16(h + 0x10)) != 2 && type != 3))
			continue;
		team = h2a_read16(h + 0x12);
		games = h2a_read16(h + 0x16);
		point.x = h2a_readf(h);
		point.y = h2a_readf(h + 4);
		point.z = h2a_readf(h + 8);
		if (!(point.x == point.x && point.y == point.y && point.z == point.z))
			continue;
		platform_log("assault: %s %s team %d identifier %d games %x at (%.2f %.2f %.2f)", h2a.map_name,
			type == 2 ? "bomb" : "plate", (int)team, (int)h2a_read16(h + 0x14), (unsigned)games & 0xFFFF, point.x, point.y,
			point.z);
		if (type == 2)
		{
			/* (a team's, or - a team past the two, or a flag of the neutral
			game alone - the neutral one) */
			long slot = (team == 0 || team == 1) && (games & 7) != 4 ? team : H2A_NEUTRAL;

			if (h2a.spawns[slot].present)
				continue;
			h2a.spawns[slot].present = TRUE;
			h2a.spawns[slot].point = point;
			h2a.spawns[slot].facing = h2a_readf(h + 0xC);
			h2a.spawns[slot].games = games;
		}
		else if ((team == 0 || team == 1) && h2a.plate_count < H2A_MAXIMUM_PLATES)
		{
			struct h2a_plate *plate = &h2a.plates[h2a.plate_count++];

			plate->point = point;
			plate->team = team;
			plate->games = games;
		}
	}
	if (!h2a_read_blast(shared) && !h2a_read_blast(cache))
		platform_log("assault: %s: no bomb damage read: the blast reaches %.2f", h2a.map_name, h2a.blast_radius);
	if (!h2a_read_globals(shared) && !h2a_read_globals(cache))
		platform_log("assault: %s: no reset stop distance read: %.2f", h2a.map_name, h2a.reset_stop_radius);
	if (!h2a_read_bomb_weapon(cache) && !h2a_read_bomb_weapon(shared))
		platform_log("assault: %s: no bomb weapon read: its carrier is refused no seat", h2a.map_name);
	platform_log("assault: %s has bombs red %s, blue %s, neutral %s and %ld plates", h2a.map_name,
		h2a.spawns[0].present ? "yes" : "no", h2a.spawns[1].present ? "yes" : "no", h2a.spawns[2].present ? "yes" : "no",
		h2a.plate_count);
}

/* ---------- the game's rules */

static boolean h2a_host(void)
{
	return !network_game_distributed_client();
}

boolean assault_active(
	void)
{
	return game_engine != NULL && game_engine == &h2a.engine;
}

static long h2a_absolute(long player_index)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute_index >= 0 && absolute_index < H2A_PLAYERS ? absolute_index : NONE;
}

static long h2a_team(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player && player->team_index >= 0 && player->team_index < H2A_TEAMS ? player->team_index : NONE;
}

/* (a flag's games: whether it is in the game played - a flag of no game's
bits is in every one) */
static boolean h2a_in_game(short games)
{
	return !(games & 7) || (games & (1 << h2a.mode)) != 0;
}

/* the bombs in play: each team's (multi bomb), the attackers' (single), the
neutral one */
static boolean h2a_slot_in_play(long slot)
{
	switch (h2a.mode)
	{
	case _assault_single_bomb:
		return slot >= 0 && slot < H2A_TEAMS && slot != h2a.defender && h2a.spawns[slot].present;
	case _assault_neutral_bomb:
		return slot == H2A_NEUTRAL && h2a.spawns[slot].present;
	default:
		return slot >= 0 && slot < H2A_TEAMS && h2a.spawns[slot].present;
	}
}

static long h2a_slot_of(long weapon_index)
{
	long slot;

	for (slot = 0; weapon_index != NONE && slot < H2A_SLOTS; slot++)
	{
		if (h2a.bombs[slot] == weapon_index)
			return slot;
	}
	return NONE;
}

/* whether the player may carry this bomb */
static boolean h2a_may_carry(long player_index, long slot)
{
	long team = h2a_team(player_index);

	if (team == NONE || !h2a_slot_in_play(slot) || h2a.planted[slot])
		return FALSE;
	return slot == H2A_NEUTRAL || slot == team;
}

/* whether a carrier of this team may arm a bomb on the plate */
static boolean h2a_plate_armable(long plate, long team)
{
	struct h2a_plate const *p = &h2a.plates[plate];

	if (team == NONE || p->team == team || !h2a_in_game(p->games))
		return FALSE;
	return h2a.mode != _assault_single_bomb || p->team == h2a.defender;
}

/* the living unit of a player (NONE: none) and its origin */
static long h2a_living_unit(long player_index, real_point3d *origin)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct object_datum *object;

	if (!player || player->unit_index == NONE || !(object = object_try_and_get(player->unit_index)) ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		return NONE;
	}
	if (origin)
		object_get_origin(player->unit_index, origin);
	return player->unit_index;
}

static void h2a_player_name(long player_index, char *name, long size)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	long k;

	for (k = 0; player && k < 12 && k < size - 1 && player->name[k]; k++)
		name[k] = player->name[k] > 0x20 && player->name[k] < 0x7F ? (char)player->name[k] : '_';
	name[player ? k : 0] = 0;
	if (!player)
		snprintf(name, (size_t)size, "-");
}

/* ---------- what everyone is told */

/* every machine: one of Halo 2's Assault events told to the local players
as Halo 2 tells it - each the line of the most particular audience he is in
(the cause player, the cause team, the effect team - the bomb's or plate's -,
everyone) and the announcer's line once; the stand-in words where the level
has no events */
static void h2a_tell_local(long event, long cause_player_index, long cause_team, long effect_team)
{
	char const *sound = NULL;
	boolean teams = game_engine_has_teams();
	short local;

	for (local = 0; local < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local++)
	{
		long player_index = local_player_get_player_index(local);
		long team = h2a_team(player_index);
		int audiences[4], count = 0, a;
		wchar_t line[256];

		if (player_index == NONE || !player_try_and_get(player_index))
			continue;
		if (cause_player_index != NONE && player_index == cause_player_index)
			audiences[count++] = H2A_AUDIENCE_CAUSE_PLAYER;
		if (teams && team != NONE && team == cause_team && player_index != cause_player_index)
			audiences[count++] = H2A_AUDIENCE_CAUSE_TEAM;
		if (teams && team != NONE && team == effect_team && player_index != cause_player_index)
			audiences[count++] = H2A_AUDIENCE_EFFECT_TEAM;
		audiences[count++] = H2A_AUDIENCE_ALL;
		line[0] = 0;
		for (a = 0; a < count; a++)
		{
			if (h2_hud_mp_event_line(H2A_EVENTS_KIND, (int)event, audiences[a], cause_player_index, NONE, effect_team, line,
				NUMBEROF(line)))
			{
				if (!sound)
					sound = h2_hud_mp_event_audience_sound(H2A_EVENTS_KIND, (int)event, audiences[a]);
				break;
			}
		}
		if (a == count && h2_hud_mp_event_count() <= 0)
		{
			/* (no events read: this engine's words) */
			switch (event)
			{
			case H2A_EVENT_TAKEN: usnprintf(line, NUMBEROF(line), TW(L"The bomb was taken")); break;
			case H2A_EVENT_DROPPED: usnprintf(line, NUMBEROF(line), TW(L"The bomb was dropped")); break;
			case H2A_EVENT_RETURNED_BY: case H2A_EVENT_RESET: usnprintf(line, NUMBEROF(line), TW(L"The bomb was returned")); break;
			case H2A_EVENT_SCORED: usnprintf(line, NUMBEROF(line), TW(L"The bomb went off")); break;
			case H2A_EVENT_PLANTED: usnprintf(line, NUMBEROF(line), TW(L"Bomb planted!")); break;
			case H2A_EVENT_SIDES: usnprintf(line, NUMBEROF(line), team == cause_team ? TW(L"Defend the base") : TW(L"Bomb the base")); break;
			default: line[0] = 0; break;
			}
		}
		line[NUMBEROF(line) - 1] = 0;
		if (line[0])
			hud_print_message(local, line);
	}
	if (sound)
		game_engine_play_h2_announcement(sound);
}

/* the blast drawn at a point, on every machine: a ring of the globals'
grenades' explosions about a cluster at its middle, without their damage
(the host's is h2a_blast's) */
static void h2a_blast_effects(real_point3d const *point)
{
	static real const places[][3] =
	{
		{ 0.0f, 0.0f, 0.2f }, { 0.0f, 0.0f, 0.9f }, { 0.0f, 0.0f, 1.8f }, { 1.2f, 0.0f, 0.2f }, { 0.0f, 1.2f, 0.2f },
		{ -1.2f, 0.0f, 0.2f }, { 0.0f, -1.2f, 0.2f }, { 0.85f, 0.85f, 0.6f }, { -0.85f, 0.85f, 0.6f },
		{ -0.85f, -0.85f, 0.6f }, { 0.85f, -0.85f, 0.6f },
	};
	short index;

	for (index = 0; index < (short)NUMBEROF(places); index++)
	{
		long effect_index = h2a.blast_effects[places[index][2] > 1.0f && h2a.blast_effects[1] != NONE];
		char const *marker_names[2] = { "", "gravity" };
		real_point3d points[2];
		real_vector3d forwards[2];

		if (effect_index == NONE)
			effect_index = h2a.blast_effects[0];
		if (effect_index == NONE)
			return;
		points[0].x = point->x + places[index][0];
		points[0].y = point->y + places[index][1];
		points[0].z = point->z + places[index][2];
		points[1] = points[0];
		forwards[0] = *global_up3d;
		forwards[1] = *global_down3d;
		effects_port_harmless = TRUE;
		effect_new_unattached_from_markers(effect_index, NONE, NULL, NUMBEROF(marker_names), marker_names, points,
			forwards, 0.0f, 0.0f, NULL, NULL, TRUE);
		effects_port_harmless = FALSE;
	}
}

/* an event, on every machine: told, and (a bomb gone off) its blast drawn */
static void h2a_show(struct h2a_event const *event)
{
	long cause = event->cause != H2A_NONE ? distributed_player_from_byte(event->cause) : NONE;

	h2a_tell_local(event->event, cause, event->cause_team != H2A_NONE ? event->cause_team : NONE,
		event->effect_team != H2A_NONE ? event->effect_team : NONE);
	if (event->event == H2A_EVENT_SCORED && event->plate < h2a.plate_count)
		h2a_blast_effects(&h2a.plates[event->plate].point);
}

/* the host: an event told here, and kept for the clients */
static void h2a_event(long event, long cause_player_index, long cause_team, long effect_team, long plate)
{
	struct h2a_event *entry;

	/* (a sequence of 0 is no event's) */
	if (++h2a.sequence == 0)
		h2a.sequence = 1;
	entry = &h2a.events[h2a.sequence % H2A_EVENT_RING];
	if (cause_team == NONE && cause_player_index != NONE)
		cause_team = h2a_team(cause_player_index);
	csmemset(entry, 0, sizeof(*entry));
	entry->sequence = h2a.sequence;
	entry->event = (byte)event;
	entry->cause = distributed_player_to_byte(cause_player_index);
	entry->cause_team = cause_team != NONE ? (byte)cause_team : H2A_NONE;
	entry->effect_team = effect_team != NONE ? (byte)effect_team : H2A_NONE;
	entry->plate = plate != NONE ? (byte)plate : H2A_NONE;
	h2a_show(entry);
}

/* ---------- the host's bombs */

/* the bomb out of whoever holds it (in hands or holstered: a unit's
inventory is not in the map, where it is to be put), no "dropped" told;
FALSE no holder found to drop it */
static boolean h2a_bomb_free(long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	long owner_index = NONE;
	boolean dropped;

	if (!TEST_FLAG(weapon->item.flags, _item_attached_to_unit_bit) && weapon->object.parent_object_index == NONE)
		return TRUE;
	if (weapon->object.parent_object_index != NONE &&
		object_try_and_get_and_verify_type(weapon->object.parent_object_index, _object_mask_unit))
	{
		owner_index = weapon->object.parent_object_index;
	}
	else
	{
		struct object_iterator units;

		object_iterator_new(&units, _object_mask_unit, 0);
		while (owner_index == NONE && object_iterator_next(&units))
		{
			if (unit_has_weapon(units.index, weapon_index))
				owner_index = units.index;
		}
	}
	h2a.planting = TRUE;
	dropped = owner_index != NONE && unit_drop_weapon(owner_index, weapon_index);
	h2a.planting = FALSE;
	if (!dropped)
		platform_log("assault: no unit holds the bomb it is attached to (object %lx)", (unsigned long)weapon_index);
	return dropped;
}

/* the bomb put at a point (out of its holder first) */
static boolean h2a_bomb_place(long weapon_index, real_point3d const *point)
{
	if (!h2a_bomb_free(weapon_index))
		return FALSE;
	game_engine_flag_reset(weapon_index, point);
	return TRUE;
}

static void h2a_bomb_home(long slot)
{
	long weapon_index = h2a.bombs[slot];

	h2a.carriers[slot] = NONE;
	h2a.planted[slot] = FALSE;
	h2a.fuses[slot] = 0;
	h2a.arming[slot] = 0;
	h2a.arming_plates[slot] = NONE;
	h2a.dropped_ticks[slot] = 0;
	h2a.lying_ticks[slot] = 0;
	h2a.contested[slot] = FALSE;
	if (weapon_index != NONE && weapon_try_and_get(weapon_index))
		h2a_bomb_place(weapon_index, &h2a.spawns[slot].point);
}

/* Halo 2's bomb, where the level has it made (h2_weapons.c's
"assault_bomb"); NONE none */
static long h2a_bomb_definition(void)
{
	if (getenv("HALO_ASSAULT_FLAG_MODEL") && atol(getenv("HALO_ASSAULT_FLAG_MODEL")) == 1)
		return NONE;
	return tag_loaded(WEAPON_DEFINITION_TAG, "h2\\weapons\\assault_bomb");
}

long h2_assault_bomb_definition(void)
{
	return h2a_bomb_definition();
}

static void h2a_bomb_create(long slot)
{
	struct scenario_netgame_flag flag;
	long definition_index = h2a_bomb_definition();
	long weapon_index = NONE;

	if (definition_index != NONE)
	{
		struct object_placement_data placement;

		object_placement_data_new(&placement, definition_index, NONE);
		placement.position = h2a.spawns[slot].point;
		weapon_index = object_new(&placement);
		if (weapon_index != NONE)
			object_set_automatic_deactivation(weapon_index, FALSE);
	}
	if (weapon_index == NONE)
	{
		/* (none made: the stand-in flag) */
		csmemset(&flag, 0, sizeof(flag));
		flag.position = h2a.spawns[slot].point;
		weapon_index = ctf_create_flag_object(&flag);
		definition_index = NONE;
	}
	h2a.bombs[slot] = weapon_index;
	if (weapon_index == NONE)
	{
		platform_log("assault: the bomb %ld could not be made (the level's globals have no flag)", slot);
		return;
	}
	/* (its team: red's, blue's; the neutral one none) */
	weapon_get(weapon_index)->object.owner_team_index = slot < H2A_TEAMS ? (short)slot : NONE;
	h2a_bomb_home(slot);
	platform_log("assault: bomb %ld made (object %lx, %s) at (%.2f %.2f %.2f)", slot, (unsigned long)weapon_index,
		definition_index != NONE ? "Halo 2's bomb" : "the stand-in flag", h2a.spawns[slot].point.x, h2a.spawns[slot].point.y,
		h2a.spawns[slot].point.z);
}

/* the bombs of the round, at home: a bomb out of play (single bomb's last
attackers') becomes the bomb of a slot in play without one - a flag is never
deleted - and those still missing are made */
static void h2a_bombs_for_round(void)
{
	long slot, other;

	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.bombs[slot] != NONE && !weapon_try_and_get(h2a.bombs[slot]))
			h2a.bombs[slot] = NONE;
	}
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (!h2a_slot_in_play(slot) || h2a.bombs[slot] != NONE)
			continue;
		for (other = 0; other < H2A_SLOTS; other++)
		{
			if (!h2a_slot_in_play(other) && h2a.bombs[other] != NONE)
			{
				h2a.bombs[slot] = h2a.bombs[other];
				h2a.bombs[other] = NONE;
				weapon_get(h2a.bombs[slot])->object.owner_team_index = slot < H2A_TEAMS ? (short)slot : NONE;
				platform_log("assault: bomb %ld is bomb %ld now", other, slot);
				break;
			}
		}
	}
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		h2a.carriers[slot] = h2a.last_carriers[slot] = NONE;
		if (!h2a_slot_in_play(slot))
		{
			/* (one left over: at its home, no one's to carry) */
			h2a.planted[slot] = FALSE;
			h2a.arming[slot] = 0;
			if (h2a.bombs[slot] != NONE)
				h2a_bomb_home(slot);
		}
		else if (h2a.bombs[slot] == NONE)
			h2a_bomb_create(slot);
		else
			h2a_bomb_home(slot);
	}
}

/* every player who lives back at a spawn of his team, whole */
static void h2a_players_home(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	short location_count = player_get_starting_location_count();
	long count = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct player_starting_location *chosen = NULL;
		long seen = 0, pick;
		short index;

		if (h2a_living_unit(iterator.datum_index, NULL) == NONE)
			continue;
		pick = count++;
		for (index = 0; index < location_count; index++)
		{
			struct player_starting_location *location = player_get_starting_location(index);

			if (location->team_index != player->team_index)
				continue;
			if (!chosen || seen == pick % 8)
				chosen = location;
			seen++;
		}
		if (!chosen || object_get(player->unit_index)->object.parent_object_index != NONE)
			unit_kill_no_statistics(player->unit_index);
		else
			game_engine_unit_to_starting_location(player->unit_index, chosen);
	}
}

static void h2a_start_round(boolean first)
{
	h2a.round_score[0] = h2a.round_score[1] = 0;
	h2a.round_ticks_left = h2a.round_ticks > 0 ? h2a.round_ticks : NONE;
	if (!first && h2a.mode == _assault_single_bomb)
		h2a.defender = (h2a.defender + 1) % H2A_TEAMS;
	h2a_bombs_for_round();
	if (!first)
		h2a_players_home();
	platform_log("assault: round %ld of %ld starts%s%s, red %ld blue %ld", h2a.round + 1, h2a.rounds,
		h2a.mode == _assault_single_bomb ? ", defending: " : "",
		h2a.mode == _assault_single_bomb ? (h2a.defender == 0 ? "red" : "blue") : "", h2a.team_score[0], h2a.team_score[1]);
	if (h2a.mode == _assault_single_bomb)
		h2a_event(H2A_EVENT_SIDES, NONE, h2a.defender, NONE, NONE);
}

/* the round over: the next, or the game */
static void h2a_end_round(char const *why)
{
	platform_log("assault: round %ld ends (%s): red %ld blue %ld", h2a.round + 1, why, h2a.team_score[0], h2a.team_score[1]);
	if (h2a.round + 1 >= h2a.rounds)
	{
		platform_log("assault: the game is over: red %ld blue %ld", h2a.team_score[0], h2a.team_score[1]);
		game_engine_end_game();
		return;
	}
	/* (a Halo 3 level's results: a round over that is not the game's last) */
	if (h3_level_direct_loaded())
		h3_results_round_ended();
	h2a.round++;
	h2a_start_round(FALSE);
}

/* the host: the other team's players within the blast die, the carrier's
kills (his own team's spared, as Halo 2's blast spares them without friendly
fire; with it on they die, counted nothing) */
static void h2a_blast(long carrier_index, long carrier_team, real_point3d const *point)
{
	struct data_iterator iterator;
	struct player_datum *player;
	real radius = h2a.blast_radius;
	struct game_variant_options const *options = game_variant_options_get();
	short friendly_fire = options ? options->friendly_fire : _friendly_fire_off;
	short pass;

	if (carrier_index != NONE && !player_try_and_get(carrier_index))
		carrier_index = NONE;
	/* (the other team first: the carrier alive to be credited) */
	for (pass = 0; pass < 2; pass++)
	{
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			real_point3d origin;
			long unit_index = h2a_living_unit(iterator.datum_index, &origin);
			boolean enemy = player->team_index != carrier_team;

			if (unit_index == NONE || (pass == 0) != enemy || distance_squared3d(point, &origin) > radius * radius ||
				(!enemy && friendly_fire != _friendly_fire_on && friendly_fire != _friendly_fire_explosives_only))
			{
				continue;
			}
			if (enemy && carrier_index != NONE)
				network_damage_host_kill_for_player(unit_index, carrier_index);
			else
				damage_kill_object_no_statistics(unit_index);
		}
	}
}

/* the host: the bomb on the plate goes off */
static void h2a_detonate(long slot)
{
	long plate = h2a.arming_plates[slot];
	long carrier = h2a.last_carriers[slot];
	long team = carrier != NONE ? h2a_team(carrier) : NONE;
	struct player_datum *player = carrier != NONE ? player_try_and_get(carrier) : NULL;
	real_point3d point;

	if (team == NONE)
		team = slot < H2A_TEAMS ? slot : NONE;
	point = plate != NONE ? h2a.plates[plate].point : h2a.spawns[slot].point;
	platform_log("assault: bomb %ld goes off on plate %ld (team %ld's), scored for team %ld", slot, plate,
		plate != NONE ? (long)h2a.plates[plate].team : NONE, team);
	if (team != NONE)
	{
		h2a.team_score[team] = MIN(h2a.team_score[team] + 1, H2A_MAXIMUM_SCORE);
		h2a.round_score[team]++;
	}
	if (player)
		player->statistics.multiplayer_statistics.ctf_statistics.flag_scores++;
	h2a_event(H2A_EVENT_SCORED, player ? carrier : NONE, team, plate != NONE ? h2a.plates[plate].team : NONE, plate);
	h2a_blast(player ? carrier : NONE, team, &point);
	h2a_bomb_home(slot);
	{
		long score_to_win = game_engine_get_variant()->universal_variant.score_to_win;

		if (team != NONE && score_to_win > 0)
		{
			if (h2a.rounds <= 1 && h2a.team_score[team] >= score_to_win)
			{
				platform_log("assault: team %ld has %ld of %ld: the game is over", team, h2a.team_score[team], score_to_win);
				game_engine_end_game();
			}
			else if (h2a.rounds > 1 && h2a.round_score[team] >= score_to_win)
				h2a_end_round("score");
		}
	}
}

/* the host: the carrier's bomb planted on the plate */
static void h2a_plant(long slot, long carrier, long plate)
{
	struct player_datum *player = player_get(carrier);
	long weapon_index = h2a.bombs[slot];
	long absolute_index = h2a_absolute(carrier);

	(void)player;
	if (!h2a_bomb_place(weapon_index, &h2a.plates[plate].point))
		return;
	h2a.carriers[slot] = NONE;
	h2a.planted[slot] = TRUE;
	h2a.fuses[slot] = MAX(h2a.fuse_ticks, 1);
	h2a.arming_plates[slot] = plate;
	h2a.dropped_ticks[slot] = 0;
	if (absolute_index != NONE && h2a.armed[absolute_index] < 255)
		h2a.armed[absolute_index]++;
	h2_medals_bomb_planted(carrier);
	{
		extern void h3_medals_bomb_planted(long player_index);

		h3_medals_bomb_planted(carrier);
	}
	platform_log("assault: bomb %ld planted on plate %ld by player %ld (team %ld)", slot, plate, absolute_index, h2a_team(carrier));
	h2a_event(H2A_EVENT_PLANTED, carrier, NONE, h2a.plates[plate].team, plate);
}

/* the plate the carrier stands on that he may arm his bomb at (NONE none) */
static long h2a_plate_under(long carrier)
{
	real_point3d origin;
	long plate;

	if (h2a_living_unit(carrier, &origin) == NONE)
		return NONE;
	for (plate = 0; plate < h2a.plate_count; plate++)
	{
		if (h2a_plate_armable(plate, h2a_team(carrier)) &&
			distance_squared3d(&origin, &h2a.plates[plate].point) < H2A_ARM_RADIUS * H2A_ARM_RADIUS)
		{
			return plate;
		}
	}
	return NONE;
}

/* a living player who could carry the dropped bomb (its team's; anyone,
the neutral one) within the reset stop distance of it: NONE none */
static long h2a_bomb_contester(long slot, real_point3d const *position)
{
	struct data_iterator iterator;
	real radius = h2a.reset_stop_radius;

	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		real_point3d origin;

		if (h2a_may_carry(iterator.datum_index, slot) && h2a_living_unit(iterator.datum_index, &origin) != NONE &&
			distance_squared3d(position, &origin) < radius * radius)
		{
			return iterator.datum_index;
		}
	}
	return NONE;
}

static void h2a_update_bomb(long slot)
{
	long weapon_index = h2a.bombs[slot];
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	long carrier;

	if (!weapon)
	{
		/* (gone - out of the world): another at home */
		h2a_bomb_create(slot);
		return;
	}
	if (h2a.planted[slot])
	{
		if (--h2a.fuses[slot] <= 0)
			h2a_detonate(slot);
		return;
	}
	carrier = ctf_find_flag_carrier(weapon_index);
	h2a.carriers[slot] = carrier;
	if (carrier != NONE)
	{
		long plate = h2a_plate_under(carrier);

		h2a.last_carriers[slot] = carrier;
		h2a.dropped_ticks[slot] = 0;
		h2a.lying_ticks[slot] = 0;
		h2a.contested[slot] = FALSE;
		if (plate != NONE)
		{
			if (h2a.arming[slot] == 0 || h2a.arming_plates[slot] != plate)
				h2a_event(H2A_EVENT_ARMING, carrier, NONE, h2a.plates[plate].team, plate);
			if (h2a.arming_plates[slot] != plate && !TEST_FLAG(h2a.flags, _assault_sticky_arming_bit))
				h2a.arming[slot] = 0;
			h2a.arming_plates[slot] = plate;
			if (++h2a.arming[slot] >= h2a.arming_ticks)
				h2a_plant(slot, carrier, plate);
		}
		else if (!TEST_FLAG(h2a.flags, _assault_sticky_arming_bit))
			h2a.arming[slot] = 0;
		return;
	}
	/* lying about: home after the reset time */
	{
		real_point3d position;
		long contester;

		item_get_position_even_if_in_inventory(weapon_index, &position);
		if (distance_squared3d(&position, &h2a.spawns[slot].point) <= H2A_HOME_RADIUS * H2A_HOME_RADIUS)
		{
			h2a.dropped_ticks[slot] = 0;
			h2a.lying_ticks[slot] = 0;
			h2a.contested[slot] = FALSE;
			return;
		}
		/* (someone of its team by it: its reset waits, told once where it
		had lain alone over four seconds) */
		contester = h2a_bomb_contester(slot, &position);
		if (contester != NONE)
		{
			if (!h2a.contested[slot] && h2a.lying_ticks[slot] > 4 * TICKS_PER_SECOND)
			{
				platform_log("assault: bomb %ld's reset waits: a player of its team is by it", slot);
				h2a_event(H2A_EVENT_CONTESTED, contester, NONE, slot < H2A_TEAMS ? slot : NONE, NONE);
			}
			h2a.contested[slot] = TRUE;
			h2a.lying_ticks[slot] = 0;
			return;
		}
		h2a.contested[slot] = FALSE;
		h2a.lying_ticks[slot]++;
		if (h2a.reset_ticks > 0 && ++h2a.dropped_ticks[slot] >= h2a.reset_ticks)
		{
			platform_log("assault: bomb %ld lay %ld s: home again", slot, h2a.reset_ticks / TICKS_PER_SECOND);
			h2a_bomb_home(slot);
			h2a_event(H2A_EVENT_RESET, NONE, NONE, slot < H2A_TEAMS ? slot : NONE, NONE);
		}
	}
}

/* the host's test (HALO_ASSAULT_TEST): the last player plays the objective */
static void h2a_test_update(void)
{
	static long seconds = -1;
	struct data_iterator iterator;
	long last = NONE, slot, unit_index, plate;
	real_point3d target;

	if (seconds < 0)
		seconds = getenv("HALO_ASSAULT_TEST") ? atol(getenv("HALO_ASSAULT_TEST")) : 0;
	if (seconds <= 0 || game_time_get() < h2a.test_next)
		return;
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
		last = iterator.datum_index;
	if ((unit_index = h2a_living_unit(last, NULL)) == NONE)
		return;
	for (slot = 0; slot < H2A_SLOTS && !(h2a_may_carry(last, slot) && h2a.bombs[slot] != NONE); slot++);
	if (slot == H2A_SLOTS)
		return;
	/* (HALO_ASSAULT_TEST_HOLD=1: he picks the bomb up once and keeps it,
	never walked to a plate - the carrier's controls' test) */
	if (getenv("HALO_ASSAULT_TEST_HOLD") && atol(getenv("HALO_ASSAULT_TEST_HOLD")) == 1)
	{
		static boolean held;

		if (h2a.carriers[slot] == last)
			held = TRUE;
		if (held)
			return;
	}
	if (h2a.carriers[slot] != last)
	{
		/* (on the bomb: running over it picks it up) */
		item_get_position_even_if_in_inventory(h2a.bombs[slot], &target);
		target.z += 0.05f;
		object_set_position(unit_index, &target, NULL, NULL);
		platform_log("assault: test: player stood on bomb %ld", slot);
		h2a.test_next = game_time_get() + 2 * TICKS_PER_SECOND;
		return;
	}
	if (getenv("HALO_ASSAULT_TEST_SEATS") && atol(getenv("HALO_ASSAULT_TEST_SEATS")) == 1)
	{
		/* (by the nearest vehicle of three seats or more: the seats he may
		take, logged) */
		struct object_iterator vehicles;
		long nearest = NONE;
		real nearest_distance = 0.0f;
		real_point3d origin, place;
		short seat;

		object_get_origin(unit_index, &origin);
		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			real distance;

			/* (one with a driver, a gunner and a passenger - a Warthog) */
			if (unit_definition_get(object_get(vehicles.index)->definition_index)->unit.seats.count < 3)
				continue;
			object_get_origin(vehicles.index, &place);
			distance = distance_squared3d(&origin, &place);
			if (nearest == NONE || distance < nearest_distance)
				nearest = vehicles.index, nearest_distance = distance;
		}
		h2a.test_next = game_time_get() + 600 * TICKS_PER_SECOND;
		if (nearest == NONE)
		{
			platform_log("assault: test: no vehicle for the carrier");
			return;
		}
		object_get_origin(nearest, &place);
		for (seat = 0; seat < unit_definition_get(object_get(nearest)->definition_index)->unit.seats.count; seat++)
		{
			platform_log("assault: test: the carrier and seat %d of %s (%s): %s", (int)seat,
				tag_get_name(object_get(nearest)->definition_index),
				unit_seat_is_driver(nearest, seat) ? "driver" : unit_seat_is_gunner(nearest, seat) ? "gunner" : "passenger",
				unit_can_enter_seat(unit_index, nearest, seat, NULL) ? "may enter" : "refused");
		}
		/* (at its left side, the driver's) */
		{
			struct object_datum *vehicle = object_get(nearest);
			real_vector3d left;

			cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
			place.x += 1.1f * left.i;
			place.y += 1.1f * left.j;
			place.z += 1.1f * left.k + 0.2f;
		}
		object_set_position(unit_index, &place, NULL, NULL);
		return;
	}
	for (plate = 0; plate < h2a.plate_count && !h2a_plate_armable(plate, h2a_team(last)); plate++);
	if (plate == h2a.plate_count)
		return;
	if (getenv("HALO_ASSAULT_TEST_DROP") && atol(getenv("HALO_ASSAULT_TEST_DROP")) == 1 && h2a.arming[slot] == h2a.arming_ticks / 3)
	{
		/* (a third armed: the bomb dropped where he stands, once) */
		platform_log("assault: test: the carrier drops the bomb");
		h2a.arming[slot]++;
		unit_drop_current_weapon(unit_index, TRUE);
		h2a.test_next = game_time_get() + seconds * TICKS_PER_SECOND;
		return;
	}
	target = h2a.plates[plate].point;
	target.z += 0.05f;
	object_set_position(unit_index, &target, NULL, NULL);
	if (h2a.test_step++ % 30 == 0)
		platform_log("assault: test: the carrier stands on plate %ld", plate);
	h2a.test_next = game_time_get() + 1;
	if (h2a.arming[slot] + 1 >= h2a.arming_ticks)
		h2a.test_next = game_time_get() + seconds * TICKS_PER_SECOND;
}

static void h2a_log_state(void)
{
	char text[512];
	int length = 0;
	long slot;

	if (!getenv("HALO_ASSAULT_LOG") || game_time_get() % TICKS_PER_SECOND)
		return;
	text[0] = 0;
	for (slot = 0; slot < H2A_SLOTS && length < (int)sizeof(text) - 96; slot++)
	{
		real_point3d position;
		char name[16];

		if (h2a.bombs[slot] == NONE || !weapon_try_and_get(h2a.bombs[slot]))
			continue;
		item_get_position_even_if_in_inventory(h2a.bombs[slot], &position);
		h2a_player_name(h2a.carriers[slot], name, sizeof(name));
		length += snprintf(text + length, sizeof(text) - length,
			" | bomb %ld at (%.1f %.1f %.1f) carrier %s (speed %.3f) arming %ld/%ld%s%s", slot, position.x, position.y,
			position.z, name, h2a.carriers[slot] != NONE && player_try_and_get(h2a.carriers[slot]) ?
			player_get(h2a.carriers[slot])->speed_multiplier : 1.0f, h2a.arming[slot], h2a.arming_ticks,
			h2a.planted[slot] ? " planted" : "", h2a.contested[slot] ? " reset waiting" : "");
	}
	platform_log("assault: %s tick %ld round %ld/%ld (%ld s left) red %ld blue %ld%s", h2a_host() ? "host" : "client",
		(long)game_time_get(), h2a.round + 1, h2a.rounds, h2a.round_ticks_left != NONE ? h2a.round_ticks_left / TICKS_PER_SECOND : -1L,
		h2a.team_score[0], h2a.team_score[1], text);
}

/* ---------- the engine */

/* the carrier's speed: Halo 2's values of the variant's setting (1 normal,
2 fast, any other slow) */
static real h2a_carrier_speed(void)
{
	return h2a.carrier_speed == 1 ? 1.0f : h2a.carrier_speed == 2 ? 1.25f : 0.75f;
}

/* whether the unit has one of the game's bombs in its hands */
static boolean h2a_unit_holds_bomb(long unit_index)
{
	long slot;

	for (slot = 0; unit_index != NONE && slot < H2A_SLOTS; slot++)
	{
		if (h2a.bombs[slot] != NONE && !h2a.planted[slot] && weapon_try_and_get(h2a.bombs[slot]) &&
			unit_has_weapon(unit_index, h2a.bombs[slot]))
		{
			return TRUE;
		}
	}
	return FALSE;
}

static boolean h2a_initialize_for_new_map(void)
{
	struct game_variant const *variant = game_engine_get_variant();
	struct assault_variant settings;
	struct game_globals *globals = scenario_get_game_globals();
	long slot, index;

	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	h2a.mode = PIN(settings.mode, 0, NUMBER_OF_ASSAULT_MODES - 1);
	h2a.arming_ticks = MAX(PIN(settings.arming_seconds, 0, 15) * TICKS_PER_SECOND, 1);
	h2a.fuse_ticks = PIN(settings.fuse_seconds, 0, 15) * TICKS_PER_SECOND;
	h2a.reset_ticks = PIN(settings.reset_seconds, 0, 0x7FFF) * TICKS_PER_SECOND;
	h2a.flags = settings.flags;
	h2a.carrier_speed = PIN(settings.carrier_speed, 0, 2);
	/* (the test's: the variant's "carrier drives" on) */
	if (getenv("HALO_ASSAULT_TEST_CARRIER_DRIVES") && atol(getenv("HALO_ASSAULT_TEST_CARRIER_DRIVES")) == 1)
		h2a.flags |= FLAG(_assault_carrier_drives_bit);
	h2a.rounds = MAX(settings.rounds, 1);
	h2a.round_ticks = PIN(settings.round_seconds, 0, 3600) * TICKS_PER_SECOND;
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		h2a.bombs[slot] = h2a.carriers[slot] = h2a.last_carriers[slot] = h2a.arming_plates[slot] = NONE;
		h2a.arming[slot] = h2a.fuses[slot] = h2a.dropped_ticks[slot] = h2a.lying_ticks[slot] = 0;
		h2a.planted[slot] = h2a.contested[slot] = FALSE;
	}
	h2a.planting = FALSE;
	h2a.team_score[0] = h2a.team_score[1] = 0;
	h2a.round = 0;
	/* (single bomb: red defends first. Kirk's Halo 2 decompilation: the
	game starts with the first active team, counted from team 0, defending,
	and every round after gives the plate to the next active team, back to
	the first after the last - h2a_start_round. HALO_ASSAULT_TEST_DEFENDER=1
	has blue first, for the test) */
	h2a.defender = getenv("HALO_ASSAULT_TEST_DEFENDER") && atol(getenv("HALO_ASSAULT_TEST_DEFENDER")) == 1 ? 1 : 0;
	csmemset(h2a.armed, 0, sizeof(h2a.armed));
	csmemset(h2a.carrier_kills, 0, sizeof(h2a.carrier_kills));
	csmemset(h2a.events, 0, sizeof(h2a.events));
	h2a.sequence = 0;
	h2a.seen = 0;
	h2a.seen_any = FALSE;
	h2a.none_logged = FALSE;
	h2a.test_next = 0;
	h2a.test_step = 0;
	for (index = 0; index < H2A_BLAST_EFFECTS; index++)
		h2a.blast_effects[index] = NONE;
	for (index = 0; globals && index < globals->grenades.count && index < H2A_BLAST_EFFECTS; index++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, index, struct game_globals_grenade);

		if (grenade->projectile.index != NONE)
			h2a.blast_effects[index] = projectile_definition_get(grenade->projectile.index)->projectile.effect.index;
	}
	platform_log("assault: %s: %s, %ld s arming, %ld s fuse, %ld s reset, %ld rounds of %ld s, %ld to win, carrier speed %.2f%s%s%s", h2a.map_name,
		h2a.mode == _assault_single_bomb ? "single bomb" : h2a.mode == _assault_neutral_bomb ? "neutral bomb" : "multi bomb",
		h2a.arming_ticks / TICKS_PER_SECOND, h2a.fuse_ticks / TICKS_PER_SECOND, h2a.reset_ticks / TICKS_PER_SECOND, h2a.rounds,
		h2a.round_ticks / TICKS_PER_SECOND, (long)variant->universal_variant.score_to_win, h2a_carrier_speed(),
		TEST_FLAG(h2a.flags, _assault_carrier_drives_bit) ? ", the carrier drives" : "",
		TEST_FLAG(h2a.flags, _assault_sticky_arming_bit) ? ", sticky arming" : "",
		TEST_FLAG(h2a.flags, _assault_sudden_death_bit) ? ", sudden death" : "");
	/* (the host makes the bombs; a client has the host's) */
	if (h2a_host())
		h2a_start_round(TRUE);
	return TRUE;
}

static void h2a_nothing(void)
{
	return;
}

static void h2a_game_starting(void)
{
	if (h2a_host())
		h2a_event(H2A_EVENT_GAME, NONE, NONE, NONE, NONE);
}

static void h2a_player_added(long player_index)
{
	long absolute_index = h2a_absolute(player_index);

	if (absolute_index == NONE)
		return;
	h2a.armed[absolute_index] = 0;
	h2a.carrier_kills[absolute_index] = 0;
}

/* every machine: a carrier's camouflage goes, and he runs at the carrier's
speed (his own speed back gradually once the bomb is out of his hands; a
machine's own players slow by the bomb in their hands too, ahead of the
host's word) */
static void h2a_player_update(long player_index)
{
	struct player_datum *player = player_try_and_get(player_index);
	boolean carrying = FALSE;
	long slot;

	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.carriers[slot] == player_index)
		{
			game_engine_player_depower_active_camo(player_index);
			carrying = TRUE;
		}
	}
	if (!player)
		return;
	if (!carrying && player->unit_index != NONE && (player->local_player_index != NONE || !network_game_distributed_client()))
		carrying = h2a_unit_holds_bomb(player->unit_index);
	player->speed_multiplier = h2_rules_speed_toward(player->speed_multiplier, carrying ? h2a_carrier_speed() : 1.0f);
}

static void h2a_weapon_update(long weapon_index, struct weapon_datum *weapon)
{
	(void)weapon_index;
	(void)weapon;
}

static boolean h2a_allow_pick_up(long unit_index, long weapon_index)
{
	long player_index = player_index_from_unit_index(unit_index);
	long slot = h2a_slot_of(weapon_index);
	long team = h2a_team(player_index);

	if (slot == NONE || player_index == NONE)
		return TRUE;
	if (!h2a_host())
		return h2a_may_carry(player_index, slot);
	/* (touch return: a defender over an enemy's bomb lying about sends it home) */
	if (!h2a_may_carry(player_index, slot) && !h2a.planted[slot] && team != NONE && slot < H2A_TEAMS && slot != team &&
		TEST_FLAG(h2a.flags, _assault_touch_return_bit) && h2a.carriers[slot] == NONE && game_engine_can_score())
	{
		real_point3d position;

		item_get_position_even_if_in_inventory(weapon_index, &position);
		if (distance_squared3d(&position, &h2a.spawns[slot].point) > H2A_HOME_RADIUS * H2A_HOME_RADIUS)
		{
			player_get(player_index)->statistics.multiplayer_statistics.ctf_statistics.flag_returns++;
			h2a_bomb_home(slot);
			h2a_event(H2A_EVENT_RETURNED_BY, player_index, NONE, slot, NONE);
		}
	}
	return h2a_may_carry(player_index, slot);
}

static boolean h2a_picking_up(long weapon_index, long player_index)
{
	long slot = h2a_slot_of(weapon_index);

	if (slot == NONE || player_index == NONE)
		return TRUE;
	if (!h2a_may_carry(player_index, slot))
		return FALSE;
	if (h2a_host() && game_engine_can_score() && h2a.carriers[slot] != player_index)
	{
		player_get(player_index)->statistics.multiplayer_statistics.ctf_statistics.flag_grabs++;
		h2a.carriers[slot] = h2a.last_carriers[slot] = player_index;
		h2a.dropped_ticks[slot] = 0;
		h2a_event(H2A_EVENT_TAKEN, player_index, NONE, slot < H2A_TEAMS ? slot : NONE, NONE);
	}
	return TRUE;
}

static void h2a_weapon_dropped(long weapon_index)
{
	long slot = h2a_slot_of(weapon_index);

	if (slot == NONE || !h2a_host() || h2a.planting)
		return;
	if (!TEST_FLAG(h2a.flags, _assault_sticky_arming_bit))
		h2a.arming[slot] = 0;
	if (h2a.last_carriers[slot] != NONE && game_engine_can_score())
		h2a_event(H2A_EVENT_DROPPED, h2a.last_carriers[slot], NONE, slot < H2A_TEAMS ? slot : NONE, NONE);
	h2a.carriers[slot] = NONE;
}

static void h2a_player_killed_player(long killing_player_index, long killing_object_index, long dead_player_index,
	boolean friendly_fire)
{
	long slot, absolute_index = h2a_absolute(killing_player_index);

	(void)killing_object_index;
	if (!h2a_host() || friendly_fire || killing_player_index == NONE || killing_player_index == dead_player_index ||
		absolute_index == NONE)
	{
		return;
	}
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.carriers[slot] == dead_player_index && h2a.carrier_kills[absolute_index] < 255)
		{
			h2a.carrier_kills[absolute_index]++;
			break;
		}
	}
}

/* every machine: the bombs' and plates' nav points */
static void h2a_update_goals(void)
{
	long slot, plate;

	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		real_point3d position;

		if (h2a.bombs[slot] == NONE || !weapon_try_and_get(h2a.bombs[slot]) || !h2a_slot_in_play(slot))
		{
			game_engine_clear_goal_position((short)(H2A_GOAL_BOMB + slot));
			continue;
		}
		item_get_position_even_if_in_inventory(h2a.bombs[slot], &position);
		/* (everyone's, but its own carrier's) */
		game_engine_set_goal_position((short)(H2A_GOAL_BOMB + slot), &position, 0.0f, "flag_blue", NONE, NONE, h2a.carriers[slot]);
	}
	for (plate = 0; plate < h2a.plate_count && H2A_GOAL_PLATE + plate < 32; plate++)
	{
		long carrier = NONE;

		/* (the carrier's, of a plate he may arm at) */
		for (slot = 0; slot < H2A_SLOTS && carrier == NONE; slot++)
		{
			if (h2a.carriers[slot] != NONE && h2a_plate_armable(plate, h2a_team(h2a.carriers[slot])))
				carrier = h2a.carriers[slot];
		}
		if (carrier != NONE)
			game_engine_set_goal_position((short)(H2A_GOAL_PLATE + plate), &h2a.plates[plate].point, 0.0f, "default", carrier, NONE, NONE);
		else
			game_engine_clear_goal_position((short)(H2A_GOAL_PLATE + plate));
	}
}

static void h2a_update(void)
{
	long slot;

	if (h2a_host() && game_engine_can_score())
	{
		boolean held = FALSE;

		h2a_test_update();
		for (slot = 0; slot < H2A_SLOTS; slot++)
		{
			if (h2a_slot_in_play(slot))
			{
				h2a_update_bomb(slot);
				held |= h2a.carriers[slot] != NONE || h2a.planted[slot] || h2a.arming[slot] > 0;
			}
		}
		/* the round's time (sudden death: not while a bomb is carried or armed) */
		if (h2a.rounds > 1 && h2a.round_ticks_left != NONE && h2a.round_ticks_left > 0 && --h2a.round_ticks_left == 0)
		{
			if (TEST_FLAG(h2a.flags, _assault_sudden_death_bit) && held)
				h2a.round_ticks_left = 1;
			else
				h2a_end_round("time");
		}
	}
	h2a_update_goals();
	h2a_log_state();
	for (slot = 0; slot < H2A_SLOTS && !h2a.spawns[slot].present; slot++);
	if (slot == H2A_SLOTS && !h2a.none_logged)
	{
		platform_log("assault: %s has no bomb spawn: nothing to play", h2a.map_name);
		h2a.none_logged = TRUE;
	}
}

static long h2a_get_score(long player_index, enum get_score_type score_type)
{
	struct player_datum *player = player_try_and_get(player_index);
	long team = h2a_team(player_index);

	if (!player)
		return 0;
	if (score_type == _get_score_team)
		return team != NONE ? h2a.team_score[team] : 0;
	return player->statistics.multiplayer_statistics.ctf_statistics.flag_scores;
}

static wchar_t *h2a_format_player_score(long player_index, wchar_t *buffer)
{
	usnprintf(buffer, 256, L"%d", (int)h2a_get_score(player_index, _get_score_individual));
	return buffer;
}

static wchar_t *h2a_format_team_score(long team_index, wchar_t *buffer)
{
	usnprintf(buffer, 256, L"%d", team_index >= 0 && team_index < H2A_TEAMS ? (int)h2a.team_score[team_index] : 0);
	return buffer;
}

static boolean h2a_format_message(long player_index, long message, long message_data, wchar_t *buffer, long buffer_size)
{
	(void)player_index;
	(void)message;
	(void)message_data;
	(void)buffer;
	(void)buffer_size;
	return FALSE;
}

static real h2a_starting_location_rating(long player_index, struct player_starting_location const *starting_location)
{
	(void)player_index;
	(void)starting_location;
	return 1.0f;
}

struct game_engine *assault_engine_get(
	void)
{
	h2a.engine = ctf_engine;
	h2a.engine.name = "assault";
	h2a.engine.initialize_for_new_map = h2a_initialize_for_new_map;
	h2a.engine.player_added = h2a_player_added;
	h2a.engine.game_starting = h2a_game_starting;
	h2a.engine.pregame_post_rasterize = h2a_nothing;
	h2a.engine.post_rasterize_objects = h2a_nothing;
	h2a.engine.player_update_each_tick = h2a_player_update;
	h2a.engine.objective_weapon_update = h2a_weapon_update;
	h2a.engine.picking_up = h2a_picking_up;
	h2a.engine.weapon_dropped = h2a_weapon_dropped;
	h2a.engine.update = h2a_update;
	h2a.engine.get_player_score = h2a_get_score;
	h2a.engine.format_player_score = h2a_format_player_score;
	h2a.engine.format_team_name = h2a_format_team_score;
	h2a.engine.allow_pick_up = h2a_allow_pick_up;
	h2a.engine.player_killed_player = h2a_player_killed_player;
	h2a.engine.format_message = h2a_format_message;
	h2a.engine.starting_location_rating = h2a_starting_location_rating;
	return &h2a.engine;
}

/* ---------- game_engine.c's, h2_hud.c's, h2_menu.c's, the bots' */

boolean h2_assault_hud_charge(
	long player_index,
	real *fraction)
{
	long slot;

	*fraction = 0.0f;
	if (!assault_active() || player_index == NONE)
		return FALSE;
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.carriers[slot] == player_index && h2a.arming[slot] > 0 && h2a.arming_ticks > 0)
		{
			*fraction = PIN((real)h2a.arming[slot] / (real)h2a.arming_ticks, 0.0f, 1.0f);
			return TRUE;
		}
	}
	return FALSE;
}

boolean h2_assault_refuses_seat(
	long unit_index,
	long target_unit_index,
	short seat_index)
{
	unsigned long refused = h2a.bomb_weapon_flags;

	if (!assault_active() || TEST_FLAG(h2a.flags, _assault_carrier_drives_bit) ||
		!(refused & (H2A_WEAPON_PREVENTS_DRIVING | H2A_WEAPON_PREVENTS_GUNNING)) || !h2a_unit_holds_bomb(unit_index))
	{
		return FALSE;
	}
	return ((refused & H2A_WEAPON_PREVENTS_DRIVING) && unit_seat_is_driver(target_unit_index, seat_index)) ||
		((refused & H2A_WEAPON_PREVENTS_GUNNING) && unit_seat_is_gunner(target_unit_index, seat_index));
}

boolean h2_assault_carrier_swap(
	long unit_index,
	short inventory_index,
	boolean asked)
{
	/* (the switch asked stands for a few updates: the controls are read
	more often than a player's action is made from them) */
	static struct { long unit_index; long tick; } asks[4] = { { NONE, 0 }, { NONE, 0 }, { NONE, 0 }, { NONE, 0 } };
	long weapon_index, slot, k, found = NONE, tick = (long)game_time_get();

	if (!assault_active() || unit_index == NONE)
		return FALSE;
	weapon_index = unit_inventory_get_weapon(unit_index, inventory_index);
	if (weapon_index == NONE || (slot = h2a_slot_of(weapon_index)) == NONE || h2a.planted[slot])
		return FALSE;
	for (k = 0; k < (long)NUMBEROF(asks); k++)
	{
		if (asks[k].unit_index == unit_index)
			found = k;
	}
	if (asked)
	{
		/* (its entry, or the oldest) */
		for (k = 0; found == NONE && k < (long)NUMBEROF(asks); k++)
		{
			if (asks[k].unit_index == NONE || tick - asks[k].tick > 4 || tick < asks[k].tick)
				found = k;
		}
		if (found == NONE)
			found = 0;
		asks[found].unit_index = unit_index;
		asks[found].tick = tick;
	}
	return found != NONE && tick >= asks[found].tick && tick - asks[found].tick <= 1;
}

boolean h2_assault_carrier_action(
	long unit_index,
	long weapon_index,
	unsigned long *control_flags,
	real *primary_trigger,
	short *desired_weapon_index)
{
	struct unit_datum *unit;
	long slot;

	if (!assault_active() || unit_index == NONE || weapon_index == NONE || (slot = h2a_slot_of(weapon_index)) == NONE ||
		h2a.planted[slot])
	{
		return FALSE;
	}
	unit = unit_get(unit_index);
	/* (the weapon switch lets the bomb go: his action asks for no weapon,
	or for another - player_control.c, h2_assault_carrier_swap) */
	if (*desired_weapon_index != unit->unit.current_weapon_index)
	{
		if (getenv("HALO_ASSAULT_LOG"))
			platform_log("assault: bomb %ld: its carrier switches weapons: dropped", slot);
		unit_drop_current_weapon(unit_index, TRUE);
	}
	*desired_weapon_index = unit->unit.current_weapon_index;
	/* (the trigger swings the bomb: the melee's control, and no shot) */
	if (TEST_FLAG(*control_flags, _unit_control_weapon_primary_trigger_bit))
	{
		SET_FLAG(*control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		SET_FLAG(*control_flags, _unit_control_use_equipment_bit, TRUE);
	}
	*primary_trigger = 0.0f;
	/* (no grenades with a weapon whose tag says so: Halo 2's bomb) */
	if (h2a.bomb_weapon_flags & H2A_WEAPON_PREVENTS_GRENADES)
	{
		SET_FLAG(*control_flags, _unit_control_weapon_secondary_trigger_bit, FALSE);
		SET_FLAG(*control_flags, _unit_control_throw_grenade_bit, FALSE);
	}
	return TRUE;
}

boolean h2_assault_hides_pickup(
	long weapon_definition_index)
{
	long slot;

	for (slot = 0; assault_active() && slot < H2A_SLOTS; slot++)
	{
		struct weapon_datum *weapon = h2a.bombs[slot] != NONE ? weapon_try_and_get(h2a.bombs[slot]) : NULL;

		if (weapon && object_get(h2a.bombs[slot])->definition_index == weapon_definition_index)
			return TRUE;
	}
	return FALSE;
}

void h2_assault_display_name(
	struct game_variant const *variant,
	char *text,
	long size)
{
	static char const *const names[NUMBER_OF_ASSAULT_MODES] = { "Assault", "Single Bomb", "Neutral Bomb" };
	struct assault_variant settings;
	char const *full;
	long length;

	if (!assault_variant(variant) || size <= 0)
		return;
	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	full = names[PIN(settings.mode, 0, NUMBER_OF_ASSAULT_MODES - 1)];
	length = (long)strlen(text);
	/* (a name the variant's 11 characters cut short - "Neutral Bom" -, or
	none: its mode's whole name) */
	if (length == 0 || (length == (long)NUMBEROF(variant->human_readable_game_description) - 1 &&
		!strncmp(full, text, (size_t)length) && (long)strlen(full) > length))
	{
		snprintf(text, (size_t)size, "%s", full);
	}
}

boolean h2_assault_carrying(
	long player_index)
{
	long slot;

	if (!assault_active() || player_index == NONE)
		return FALSE;
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.carriers[slot] == player_index)
			return TRUE;
	}
	return FALSE;
}

boolean h2_assault_player_counts(
	long player_index,
	long *armed,
	long *carrier_kills)
{
	long absolute_index = h2a_absolute(player_index);

	*armed = *carrier_kills = 0;
	if (!assault_active() || absolute_index == NONE)
		return FALSE;
	*armed = h2a.armed[absolute_index];
	*carrier_kills = h2a.carrier_kills[absolute_index];
	return TRUE;
}

long assault_bot_goals(
	long player_index,
	real_point3d *positions,
	long maximum)
{
	long team = h2a_team(player_index), count = 0, slot, plate;

	if (!assault_active() || team == NONE || maximum <= 0)
		return 0;
	/* (carrying: the plates it arms at) */
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		if (h2a.carriers[slot] != player_index)
			continue;
		for (plate = 0; plate < h2a.plate_count && count < maximum; plate++)
		{
			if (h2a_plate_armable(plate, team))
				positions[count++] = h2a.plates[plate].point;
		}
		return count;
	}
	/* (else, the first of these that there is: a bomb its side may take up
	with nobody carrying it - where it was dropped, or at home - for all; its
	own side's carrier, to go along with, but for every other player of the
	side, who goes for the enemy's carrier when there is one; the enemy's
	carrier; the plates the enemy arms at while a bomb of the enemy's is in
	play; the enemy's bomb where it lies. A bot is given the nearest of the
	places returned, so only one kind is: with the plates among them a bomb
	dropped across the map lay its thirty seconds and went home, its side
	all at their own plate. The bots took their own bomb and nothing else:
	its carrier went alone) */
	{
		struct data_iterator iterator;
		struct player_datum *other;
		long rank = 0, enemy_bombs = 0, fallback = NONE, own_carried = NONE, enemy_carried = NONE;

		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (iterator.datum_index != player_index && other->team_index == team &&
				DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) < DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index))
			{
				rank++;
			}
		}
		for (slot = 0; slot < H2A_SLOTS && count < maximum; slot++)
		{
			boolean ours = slot == team || slot == H2A_NEUTRAL;

			if (h2a.bombs[slot] == NONE || !weapon_try_and_get(h2a.bombs[slot]) || !h2a_slot_in_play(slot) || h2a.planted[slot])
				continue;
			if (!ours)
				enemy_bombs++;
			if (h2a.carriers[slot] != NONE)
			{
				if (h2a_team(h2a.carriers[slot]) == team)
					own_carried = slot;
				else
					enemy_carried = slot;
			}
			else if (!ours)
				fallback = slot;
			else
			{
				item_get_position_even_if_in_inventory(h2a.bombs[slot], &positions[count]);
				positions[count++].z += 0.3f;
			}
		}
		if (!count && (own_carried != NONE || enemy_carried != NONE))
		{
			slot = own_carried == NONE || ((rank & 1) && enemy_carried != NONE) ? enemy_carried : own_carried;
			item_get_position_even_if_in_inventory(h2a.bombs[slot], &positions[count]);
			positions[count++].z += 0.3f;
		}
		for (plate = 0; !count && enemy_bombs > 0 && plate < h2a.plate_count && count < maximum; plate++)
		{
			if (h2a_plate_armable(plate, team ? 0 : 1))
				positions[count++] = h2a.plates[plate].point;
		}
		if (!count && fallback != NONE)
		{
			item_get_position_even_if_in_inventory(h2a.bombs[fallback], &positions[count]);
			positions[count++].z += 0.3f;
		}
	}
	return count;
}

/* ---------- the distributed netcode */

long assault_write_network_state(
	byte *buffer,
	long size)
{
	struct assault_network_state state;
	long slot;

	if (size < (long)sizeof(state))
		return 0;
	csmemset(&state, 0, sizeof(state));
	state.version = H2A_NETWORK_STATE_VERSION;
	state.mode = (byte)h2a.mode;
	state.round = (byte)h2a.round;
	state.defender = (byte)h2a.defender;
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		state.bombs[slot] = h2a.bombs[slot];
		state.carriers[slot] = distributed_player_to_byte(h2a.carriers[slot]);
		state.arming[slot] = (byte)(h2a.arming_ticks > 0 ? PIN(h2a.arming[slot] * 255 / h2a.arming_ticks, 0, 255) : 0);
		state.plates[slot] = h2a.arming_plates[slot] != NONE ? (byte)h2a.arming_plates[slot] : H2A_NONE;
		state.planted[slot] = (byte)(h2a.planted[slot] != FALSE);
	}
	state.team_score[0] = h2a.team_score[0];
	state.team_score[1] = h2a.team_score[1];
	state.round_ticks_left = h2a.round_ticks_left;
	csmemcpy(state.armed, h2a.armed, sizeof(state.armed));
	csmemcpy(state.carrier_kills, h2a.carrier_kills, sizeof(state.carrier_kills));
	csmemcpy(state.events, h2a.events, sizeof(state.events));
	csmemcpy(buffer, &state, sizeof(state));
	return sizeof(state);
}

/* a client: a state refused, logged once a game for each reason */
static boolean h2a_refuse(long reason, char const *why)
{
	static unsigned long logged;

	if (game_time_get() < 2)
		logged = 0;
	if (!(logged & (1UL << reason)))
		platform_log("assault: the host's state refused: %s", why);
	logged |= 1UL << reason;
	return FALSE;
}

boolean assault_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	struct assault_network_state state;
	long slot, k;

	if (size != (long)sizeof(state))
		return h2a_refuse(0, "its size");
	csmemcpy(&state, buffer, sizeof(state));
	if (state.version != H2A_NETWORK_STATE_VERSION || state.mode != h2a.mode || state.defender >= H2A_TEAMS ||
		(long)state.round >= h2a.rounds)
	{
		return h2a_refuse(1, "its version, mode, round or defenders");
	}
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		struct weapon_datum *weapon = state.bombs[slot] != NONE ? weapon_try_and_get(state.bombs[slot]) : NULL;

		if ((state.bombs[slot] != NONE && weapon && !weapon_is_flag(state.bombs[slot])) ||
			(state.carriers[slot] != H2A_NONE && state.carriers[slot] >= H2A_PLAYERS) ||
			(state.plates[slot] != H2A_NONE && state.plates[slot] >= h2a.plate_count) || state.planted[slot] > 1)
		{
			return h2a_refuse(2, "a bomb");
		}
	}
	for (k = 0; k < H2A_TEAMS; k++)
	{
		if (state.team_score[k] < 0 || state.team_score[k] > H2A_MAXIMUM_SCORE)
			return h2a_refuse(3, "a score");
	}
	if (state.round_ticks_left != NONE && (state.round_ticks_left < 0 || state.round_ticks_left > 3600L * TICKS_PER_SECOND))
		return h2a_refuse(4, "the round's time");
	for (k = 0; k < H2A_EVENT_RING; k++)
	{
		struct h2a_event const *event = &state.events[k];

		if (event->sequence && (event->event > 16 || (event->cause != H2A_NONE && event->cause >= H2A_PLAYERS) ||
			(event->cause_team != H2A_NONE && event->cause_team >= H2A_TEAMS) ||
			(event->effect_team != H2A_NONE && event->effect_team >= H2A_TEAMS) ||
			(event->plate != H2A_NONE && event->plate >= h2a.plate_count)))
		{
			return h2a_refuse(5, "an event");
		}
	}
	/* (the bombs whose objects the client has: the host's, at the same
	indices everywhere) */
	h2a.round = state.round;
	h2a.defender = state.defender;
	for (slot = 0; slot < H2A_SLOTS; slot++)
	{
		h2a.bombs[slot] = state.bombs[slot];
		h2a.carriers[slot] = state.carriers[slot] != H2A_NONE ? distributed_player_from_byte(state.carriers[slot]) : NONE;
		h2a.arming[slot] = state.arming[slot] * h2a.arming_ticks / 255;
		h2a.arming_plates[slot] = state.plates[slot] != H2A_NONE ? state.plates[slot] : NONE;
		h2a.planted[slot] = state.planted[slot] != 0;
	}
	h2a.team_score[0] = state.team_score[0];
	h2a.team_score[1] = state.team_score[1];
	h2a.round_ticks_left = state.round_ticks_left;
	csmemcpy(h2a.armed, state.armed, sizeof(h2a.armed));
	csmemcpy(h2a.carrier_kills, state.carrier_kills, sizeof(h2a.carrier_kills));
	/* the events past the last seen, told in their order (the first state's
	are the past: not told) */
	{
		byte newest = 0;
		boolean any = FALSE;

		for (k = 0; k < H2A_EVENT_RING; k++)
		{
			if (state.events[k].sequence && (!any || (signed char)(state.events[k].sequence - newest) > 0))
				newest = state.events[k].sequence, any = TRUE;
		}
		if (any && h2a.seen_any && !first)
		{
			byte sequence;

			for (sequence = (byte)(h2a.seen + 1); (signed char)(newest - sequence) >= 0; sequence++)
			{
				for (k = 0; k < H2A_EVENT_RING; k++)
				{
					if (state.events[k].sequence == sequence)
					{
						platform_log("assault: the host says event %d (sequence %d)", (int)state.events[k].event, (int)sequence);
						h2a_show(&state.events[k]);
					}
				}
			}
		}
		if (any)
		{
			h2a.seen = newest;
			h2a.seen_any = TRUE;
		}
	}
	return TRUE;
}

#ifdef HALO_BIG_ENDIAN
/* the state between this machine's byte order and the wire's (its longs:
the rest are bytes) */
void distributed_wire_swap(void *data, long count, long size);

void assault_network_state_byte_swap(
	byte *buffer,
	long size)
{
	if (size != (long)sizeof(struct assault_network_state))
		return;
	distributed_wire_swap(buffer + offsetof(struct assault_network_state, bombs), H2A_SLOTS, sizeof(long));
	distributed_wire_swap(buffer + offsetof(struct assault_network_state, team_score), H2A_TEAMS + 1, sizeof(long));
}
#endif
