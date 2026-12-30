/*
H2_TERRITORIES.H

Halo 2's Territories (h2_territories.c): the calls of the port's own files
past game_engine.h's (the Halo 2 rules', the menus', the network tests').
*/

#ifndef HALO_H2_TERRITORIES_H
#define HALO_H2_TERRITORIES_H

#include "game/game_engine.h"
#include "math/real_math.h"

struct h2_cache;

/* (h2_rules_map_loaded) a Halo 2 level's territories, from its scenario's
netgame flags (type 10, territory i: identifier i); none for another map */
void h2_territories_map_loaded(
	struct h2_cache *cache,
	char const *map_name);
void h2_territories_map_cleared(
	void);

/* the built-in game types: MCC's "3 Plots" (team), and the same free for all */
struct game_variant *build_game_variant_territories(
	struct game_variant *variant);
struct game_variant *build_game_variant_ffa_territories(
	struct game_variant *variant);

/* (game_engine.c's hooks) a King variant with Territories' magic; its
settings in their ranges; its engine (King's with Territories' callbacks);
whether that engine is the running game's */
boolean territories_variant(
	struct game_variant const *variant);
void territories_variant_clamp(
	struct game_variant *variant);
struct game_engine *territories_engine_get(
	void);
boolean territories_active(
	void);
/* (game_engine_render_nav_points) a territory's nav point colour (0xRRGGBB)
for the player (FALSE: the nav point's own) */
boolean territories_goal_color(
	long player_index,
	long goal_index,
	unsigned long *rgb);
/* (game_engine_port_player_goals) where a bot goes: the territories its side
does not hold; how many */
long territories_bot_goals(
	long player_index,
	real_point3d *positions,
	long maximum);
/* the territory a living player stands in, as the host's last update found
it (NONE: none); whether a territory is held by a player's side */
long h2_territories_player_in(
	long player_index);
boolean h2_territories_side_holds(
	long territory,
	long player_index);
/* the distributed netcode: the game type's state, in King's place */
long territories_network_state_size(
	void);
long territories_write_network_state(
	byte *buffer,
	long size);
boolean territories_read_network_state(
	byte const *buffer,
	long size,
	boolean first);

/* (h2_hud.c) the territories in play for the HUD's bars: each one's
holder, the contender of a neutral one, its bar's fraction; the player's
own capture progress (his charge): the count, 0 if not a Territories game */
long h2_territories_hud(
	long player_index,
	long *holders,
	long *contenders,
	real *fractions,
	long maximum,
	real *charge);

/* (h2_rules.c, a player's spawn) the middles of the territories the
player's side holds; how many */
long h2_territories_held(
	long player_index,
	real_point3d *centers,
	long maximum);

#endif
