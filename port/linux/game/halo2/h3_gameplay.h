/*
H3_GAMEPLAY.H

port: Halo 3's gameplay rules where this engine's differ, and the first gameplay
probe (h3_gameplay.c, which says what each is and how it was measured).
*/

#ifndef __H3_GAMEPLAY_H
#define __H3_GAMEPLAY_H

/* the player's Halo 3 damage rules (its biped's hlmt new damage info) */
struct h3_player_rules
{
	boolean have_damage;
	float body, body_minimum_stun, body_stun, body_recharge, body_fraction;
	float shield, shield_minimum_stun, shield_stun, shield_recharge;
	/* its biped's (bipd, a second's speeds; FALSE: as they are) */
	boolean have_biped;
	float jump, soft_landing_time, hard_landing_time, soft_landing, hard_landing, hard_landing_maximum, death_landing;
	float camera_standing, camera_crouching, height_standing, height_crouching, radius;
};

/* (h3_level.c, as the level is made) Halo 3's rules written into the
player's collision model (and biped definition: NULL none), this engine's
tags' bytes */
void h3_gameplay_player_rules_apply(unsigned char *collision_model, unsigned char *biped, struct h3_player_rules const *rules);

/* (halo2_mode.c, a Halo 3 level loaded) Halo 3's gravity: 4.1712594 world
units a second squared, Halo 2's (the constant sits in the disc's executable;
a jump in Xenia falls at 4.24 +-2%), where Halo CE's is 3.2087; and the level's own magnetism and movement numbers, read from MAP_NAME's globals */
void h3_gameplay_map_loaded(char const *map_name);

/* each tick (h3_equipment_update): the body's recharge, the probe */
void h3_gameplay_update(void);
/* "@equip gp ...": TRUE if it was one */
boolean h3_gameplay_test_command(char const *command);
/* (halo2_mode.c, a multiplayer spawn on a Halo 3 level) the spawn's grenades
at most the scenario's first starting profile's; FALSE: as they are */
boolean h3_gameplay_starting_grenades(long *fragmentation, long *plasma);
boolean h3_gameplay_item_unheld_spawn(long item_index);

/* a multiplayer level's starts (h3_level.c): Halo 3's neutral team, and the
byte of a starting location that holds the teams (a bit each) whose CTF
respawn zones it is in */
#define H3_NEUTRAL_TEAM 8
#define H3_START_ZONES_OFFSET 0x1C
/* (game_engine.c, a game of team starts) the rating of a neutral start for a
player's team; 0 where it is not one */
struct player_starting_location;
real h3_gameplay_neutral_start_rating(struct player_starting_location const *location, long team_index);
/* whether a start is a Halo 3 level's neutral one */
boolean h3_gameplay_neutral_start(struct player_starting_location const *location);
/* (game_engine.c, a new map's game) a Halo 3 level's stock game types as Halo 3's default variants of them */
struct game_variant;
void h3_gameplay_variant_defaults(struct game_variant *variant);
/* (h2_rules.c, CTF) a Halo 3 level's flag reset time, in ticks; FALSE on any other level */
boolean h3_gameplay_ctf_flag_reset(long *ticks);
/* (game_engine_king.c) the ticks a Halo 3 level's hill stays in one place; the engine's on any other level */
long h3_gameplay_hill_move_ticks(long ticks);

#endif
