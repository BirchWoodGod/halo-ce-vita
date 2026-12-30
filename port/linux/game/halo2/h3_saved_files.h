/*
H3_SAVED_FILES.H

Halo 3's saved files as the Xbox 360 writes them (h3_saved_files.c): the chunked file every one of them is (a
start-of-file chunk, chunks, an end-of-file chunk), the content header with the item's name, author and map, and the
two kinds a player saves: a game variant (a custom game type) and a map variant (a Forge map). Read in either byte
order, checked whole before anything is used, and written back the same way.

Plain C with no other of this engine's headers, so the readers can be tested and fuzzed alone.
*/

#ifndef __H3_SAVED_FILES_H
#define __H3_SAVED_FILES_H

#include <stddef.h>
#include <stdint.h>

enum
{
	H3SF_NAME_LENGTH = 16,
	H3SF_DESCRIPTION_SIZE = 128,
	H3SF_AUTHOR_SIZE = 16,

	/* the item's file types (the content header's) */
	_h3sf_file_ctf = 1,
	_h3sf_file_slayer = 2,
	_h3sf_file_oddball = 3,
	_h3sf_file_king = 4,
	_h3sf_file_juggernaut = 5,
	_h3sf_file_territories = 6,
	_h3sf_file_assault = 7,
	_h3sf_file_infection = 8,
	_h3sf_file_vip = 9,
	_h3sf_file_map_variant = 10,
	_h3sf_file_film = 11,
	_h3sf_file_clip = 12,
	_h3sf_file_screenshot = 13,

	/* a game variant's game engine */
	_h3sf_engine_ctf = 1,
	_h3sf_engine_slayer = 2,
	_h3sf_engine_oddball = 3,
	_h3sf_engine_king = 4,
	_h3sf_engine_sandbox = 5,
	_h3sf_engine_vip = 6,
	_h3sf_engine_juggernaut = 7,
	_h3sf_engine_territories = 8,
	_h3sf_engine_assault = 9,
	_h3sf_engine_infection = 10,
	NUMBER_OF_H3SF_ENGINES,

	/* the end-of-file chunk's check of what is before it */
	_h3sf_authentication_none = 0,
	_h3sf_authentication_crc = 1,
	_h3sf_authentication_hash = 2,
	_h3sf_authentication_signature = 3,

	/* the sizes the Xbox 360 writes */
	H3SF_GAME_VARIANT_FILE_SIZE = 0x3BC,
	H3SF_MAP_VARIANT_FILE_SIZE = 0xE1F0,
	H3SF_GAME_VARIANT_PAYLOAD_SIZE = 0x264,
	H3SF_MAP_VARIANT_SIZE = 0xE090,

	H3SF_MAP_VARIANT_VERSION = 12,
	H3SF_MAP_VARIANT_OBJECTS = 640,
	H3SF_MAP_VARIANT_QUOTAS = 256,
	H3SF_OBJECT_TYPES = 14,
	H3SF_SIMULATION_INDICES = 80,

	H3SF_WHY_SIZE = 160,
};

/* ---------- the container */

/* a file's chunks, as found: each one's place, kind and versions */
enum
{
	H3SF_MAXIMUM_CHUNKS = 16,
};
struct h3sf_chunk
{
	uint32_t type;
	uint32_t offset, size;
	int16_t major, minor;
};
struct h3sf_blf
{
	/* the file's byte order: 1 big-endian (the Xbox 360's), 0 little */
	int big_endian;
	/* where the file begins in the buffer read (0, or past a package's own bytes) and its whole size, to its end chunk's end */
	size_t start, size;
	char name[33];
	long chunk_count;
	struct h3sf_chunk chunks[H3SF_MAXIMUM_CHUNKS];
	uint32_t end_total;
	uint8_t authentication;
};

/* a file read at data: the start-of-file chunk (its byte order mark says the byte order), each chunk's size inside
the file, the end-of-file chunk's total and, where it has one, its CRC-32 of the bytes before it. 0 and why when it
isn't one, else 1 */
int h3sf_blf_read(
	uint8_t const *data,
	size_t size,
	struct h3sf_blf *blf,
	char *why,
	size_t why_size);

/* a file inside other bytes (a save package): the first place a start-of-file chunk begins that reads whole as above.
0 and why when none does */
int h3sf_blf_find(
	uint8_t const *data,
	size_t size,
	struct h3sf_blf *blf,
	char *why,
	size_t why_size);

/* the chunk of a kind and major version in a file read (NULL: none) */
struct h3sf_chunk const *h3sf_blf_chunk(
	struct h3sf_blf const *blf,
	char const *type,
	int major);

/* CRC-32 as Halo 3 counts it (from crc, no final inversion: start with 0xFFFFFFFF) */
uint32_t h3sf_crc32(
	uint32_t crc,
	void const *data,
	size_t size);

/* ---------- the content header and every item's metadata */

struct h3sf_metadata
{
	uint64_t unique_id;
	uint16_t name[H3SF_NAME_LENGTH];
	char description[H3SF_DESCRIPTION_SIZE];
	char author[H3SF_AUTHOR_SIZE];
	int32_t file_type;
	uint8_t author_is_online;
	uint64_t author_id, size_in_bytes, date;
	int32_t length_seconds, campaign_id, map_id, game_engine_type, campaign_difficulty;
	uint16_t campaign_insertion_point;
	int16_t campaign_survival_enabled;
	uint64_t game_id;
};

struct h3sf_content_header
{
	uint16_t build_number, scenario_slot;
	struct h3sf_metadata metadata;
};

/* a file's name as plain text (characters past ASCII as '?') */
void h3sf_name_text(
	uint16_t const *name,
	char *out,
	size_t size);

/* ---------- a game variant */

/* a trait set, as the file numbers its choices (0: unchanged; player_traits.h's numbering, the level's settings') */
struct h3sf_traits
{
	uint8_t damage_resistance, shield_recharge_rate, vampirism, headshot_immunity, shield_multiplier;
	int16_t grenade_count;
	/* the multiplayer globals' weapon by its index; -1 unchanged, -2 none, -3 random */
	int8_t primary_weapon, secondary_weapon;
	uint8_t damage_modifier, recharging_grenades, infinite_ammo, weapon_pickup;
	uint8_t speed, gravity, vehicle_usage;
	uint8_t active_camo, waypoint, aura, forced_change_color;
	uint16_t motion_tracker, motion_tracker_range;
};

/* which trait sets a game variant has, h3sf_game_variant.traits */
enum
{
	_h3sf_traits_respawn = 0,
	_h3sf_traits_base,
	_h3sf_traits_red_powerup,
	_h3sf_traits_blue_powerup,
	_h3sf_traits_yellow_powerup,
	/* the game engine's own: Slayer's leader, Oddball's, CTF's and Assault's carrier, King's player in the hill,
	Juggernaut's juggernaut, Sandbox's player, Territories' defender, VIP's team */
	_h3sf_traits_engine_first,
	/* Territories' attacker, VIP's near the VIP, Assault's arming player, Infection's first zombie */
	_h3sf_traits_engine_second,
	/* VIP's VIP, Infection's safe haven defender */
	_h3sf_traits_engine_third,
	/* Infection's last human */
	_h3sf_traits_engine_fourth,
	NUMBER_OF_H3SF_TRAITS,
};

struct h3sf_game_variant
{
	struct h3sf_content_header header;
	int32_t engine;
	/* (the payload's own bytes, kept so a file read is written back as it was: the fields below are laid over them) */
	uint8_t payload[H3SF_GAME_VARIANT_PAYLOAD_SIZE];
	uint32_t checksum;
	struct h3sf_metadata metadata;
	/* every game type's */
	uint8_t miscellaneous_flags;        /* 1 teams, 2 a round resets the players, 4 it resets the map */
	uint8_t round_minutes, rounds, early_victory_rounds;
	uint8_t respawn_flags;              /* 1 inherit respawn time, 2 with a teammate, 4 at a location, 8 on kills */
	uint8_t lives, team_lives, respawn_seconds, suicide_seconds, betrayal_seconds, respawn_growth_seconds, respawn_traits_seconds;
	uint16_t social_flags;              /* 1 friendly fire, 2 betrayal booting, 4 enemy voice, 8 open voice, 0x10 dead players' voice */
	int16_t team_changing;
	uint32_t map_flags;                 /* 1 grenades on the map, 2 indestructible vehicles */
	int16_t weapon_set, vehicle_set;    /* the multiplayer globals' set by its index; -1 the map's own, -2 none */
	uint8_t powerup_seconds[3];         /* red, blue, yellow */
	uint16_t variant_flags;             /* 1 built in */
	int16_t team_scoring;
	struct h3sf_traits traits[NUMBER_OF_H3SF_TRAITS];
	/* the game engine's own, as each engine names them (h3_saved_files.c) */
	int32_t engine_flags;
	int16_t score_to_win;
	/* Slayer: kill, assist, death, suicide, betrayal, leader killed, elimination, assassination, headshot, melee,
	sticky, splatter, killing spree. Oddball: carrying, kill, ball kill, carrier kill. King: inside the hill,
	outside it, uncontested, kill. VIP: kill, takedown, kill as VIP, VIP death, destination, suicide, betrayal,
	VIP suicide. Juggernaut: kill, juggernaut kill, kill as juggernaut, destination, suicide, betrayal.
	Infection: zombie kill, infection, safe haven arrival, suicide, betrayal, last man bonus */
	int16_t points[13];
	/* the rest by engine (h3_saved_files.c names each) */
	int16_t settings[12];
};

/* the game variant file (start-of-file, content header, 'mpvr' version 3, end-of-file) in a file read. 0 and why when
it isn't one or any value is out of the original's range: refused whole */
int h3sf_game_variant_read(
	uint8_t const *data,
	struct h3sf_blf const *blf,
	struct h3sf_game_variant *variant,
	char *why,
	size_t why_size);

/* a game variant written as the Xbox 360 writes it (big-endian, its size; the payload's other bytes as variant->payload
holds them): the size, 0 if room is short */
size_t h3sf_game_variant_write(
	struct h3sf_game_variant const *variant,
	uint8_t *out,
	size_t room);

/* (a variant made here) the game variant's payload and fields cleared, a trait set's choices all "unchanged" */
void h3sf_game_variant_clear(
	struct h3sf_game_variant *variant,
	int32_t engine);

/* ---------- a map variant */

struct h3sf_map_variant_object
{
	uint16_t flags;                     /* 1 in use, 2 edited, 8 one of the scenario's, 0x20 removed, 0x100 spawned relative to a parent */
	int16_t reuse_timeout;
	int32_t object_index, helper_object_index;
	int32_t quota;
	float position[3], forward[3], up[3];
	uint32_t parent_id;
	int16_t parent_bsp;
	int8_t parent_type, parent_source;
	/* its multiplayer settings */
	uint16_t engine_flags;
	uint8_t placement_flags;            /* 4 symmetric games, 8 asymmetric */
	uint8_t team;                       /* 0 red ... 8, 9 neutral */
	uint8_t shared;                     /* (spare clips, a teleporter's channel, a hill's order) */
	uint8_t spawn_seconds;
	uint8_t type;                       /* the multiplayer object type (h3_map_variant.h's numbers) */
	uint8_t shape;                      /* 0 none, 1 sphere, 2 cylinder, 3 box */
	float width, length, top, bottom;
};

struct h3sf_map_variant_quota
{
	/* the object's tag, as the map that saved it numbers its tags */
	uint32_t definition;
	uint8_t minimum, maximum, placed, maximum_allowed;
	float price;
};

struct h3sf_map_variant
{
	struct h3sf_content_header header;
	struct h3sf_metadata metadata;
	int16_t version, scenario_objects, variant_objects, quota_count;
	int32_t map_id;
	float bounds[6];
	int32_t engine_subtype;
	float budget, spent;
	uint8_t flag, built_in;
	/* the CRC-32 of the signature in the header of the map file it was saved on */
	uint32_t map_signature_hash;
	struct h3sf_map_variant_object objects[H3SF_MAP_VARIANT_OBJECTS];
	int16_t type_start[H3SF_OBJECT_TYPES];
	struct h3sf_map_variant_quota quotas[H3SF_MAP_VARIANT_QUOTAS];
	int32_t simulation[H3SF_SIMULATION_INDICES];
};

/* the map variant file (start-of-file, content header, 'mapv' version 12, end-of-file) in a file read. 0 and why when
it isn't one or any value is out of range (a count, a place outside its bounds, an axis that is no direction, a
quota it doesn't have): refused whole */
int h3sf_map_variant_read(
	uint8_t const *data,
	struct h3sf_blf const *blf,
	struct h3sf_map_variant *variant,
	char *why,
	size_t why_size);

/* a map variant written as the Xbox 360 writes it: the size (H3SF_MAP_VARIANT_FILE_SIZE), 0 if room is short */
size_t h3sf_map_variant_write(
	struct h3sf_map_variant const *variant,
	uint8_t *out,
	size_t room);

/* ---------- either */

enum
{
	_h3sf_kind_none = 0,
	_h3sf_kind_game_variant,
	_h3sf_kind_map_variant,
};

/* what a file read is by its chunks (_h3sf_kind_none: neither, why says what it is) */
int h3sf_kind(
	struct h3sf_blf const *blf,
	char *why,
	size_t why_size);

#endif
