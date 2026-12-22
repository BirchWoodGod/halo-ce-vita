/*
H2_ASSAULT.H

Halo 2's Assault (h2_assault.c): the calls of the port's own files past
game_engine.h's (the Halo 2 rules', the menus', the HUD's, the medals').
*/

#ifndef HALO_H2_ASSAULT_H
#define HALO_H2_ASSAULT_H

#include "game/game_engine.h"
#include "math/real_math.h"

struct h2_cache;

/* (h2_rules_map_loaded) a Halo 2 level's bombs and plates, from its
scenario's netgame flags (type 2 a bomb's spawn, type 3 a plate - Halo 2's
"bomb return"); shared: the multiplayer globals' map, for the bomb's blast
(NULL: the level's own) */
void h2_assault_map_loaded(
	struct h2_cache *cache,
	struct h2_cache *shared,
	char const *map_name);
void h2_assault_map_cleared(
	void);

/* the built-in game types: MCC's Multi Bomb (Halo 2's Assault), Single Bomb
and Neutral Bomb */
struct game_variant *build_game_variant_assault(
	struct game_variant *variant);
struct game_variant *build_game_variant_single_bomb(
	struct game_variant *variant);
struct game_variant *build_game_variant_neutral_bomb(
	struct game_variant *variant);

/* (game_engine.c's hooks) a CTF variant with Assault's magic; its settings
in their ranges; its engine (CTF's with Assault's callbacks); whether that
engine is the running game's */
boolean assault_variant(
	struct game_variant const *variant);
void assault_variant_clamp(
	struct game_variant *variant);
struct game_engine *assault_engine_get(
	void);
boolean assault_active(
	void);
/* (game_engine_port_player_goals) where a bot goes: its bomb, the plate
its bomb is armed on, the enemy's bomb; how many */
long assault_bot_goals(
	long player_index,
	real_point3d *positions,
	long maximum);
/* the distributed netcode: the game type's state, in CTF's place */
long assault_write_network_state(
	byte *buffer,
	long size);
boolean assault_read_network_state(
	byte const *buffer,
	long size,
	boolean first);

/* (h2_hud.c) the player's arming meter (Halo 2's "player is arming bomb"):
TRUE and its fraction while he arms a bomb */
boolean h2_assault_hud_charge(
	long player_index,
	real *fraction);

/* (units.c's unit_can_enter_seat) the unit carries a bomb and the seat is
one Halo 2's bomb weapon refuses its holder (a driver's, a gunner's), the
variant not allowing it */
boolean h2_assault_refuses_seat(
	long unit_index,
	long target_unit_index,
	short seat_index);
/* (h2_hud.c's scoreboard, h2_menu.c's lobby) an Assault variant's name as
shown: its mode's whole name where the variant's 11 characters cut it short
("Neutral Bomb"); text the variant's name, changed in place */
void h2_assault_display_name(
	struct game_variant const *variant,
	char *text,
	long size);

/* (h2_menu.c's carnage report) the player's bombs armed and bomb carriers
killed in this game (the host's counts on every machine) */
boolean h2_assault_player_counts(
	long player_index,
	long *armed,
	long *carrier_kills);

#endif
