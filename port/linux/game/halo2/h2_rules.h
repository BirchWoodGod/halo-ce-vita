/* Not yet confirmed against the original game: the rules noted here are
listed, with how each could be observed, at the top of h2_rules.c. */

/*
H2_RULES.H

port: Halo 2's multiplayer rules on a Halo 2 level (h2_rules.c): where a
player spawns (its influences), when items and vehicles come back, what a
player starts with, the base Slayer variant.
*/

#ifndef __H2_RULES_H
#define __H2_RULES_H
#pragma once

struct game_variant;
struct scenario_object_datum;

/* a level loaded (cache_files.c): a Halo 2 one's spawn influences, zones
and defaults read from its map and shared.map */
void h2_rules_map_loaded(char const *map_name);

/* a Halo 2 level is loaded (its scenario named "h2\...") */
boolean h2_rules_level(void);
/* (game_engine_slayer.c) whether a kill changes the killer's and the dead
player's speeds, as Halo CE's Slayer does: not on a Halo 2 or Halo 3 level */
boolean h2_rules_speed_for_score(void);

/* (bipeds.c) a Halo 2 level's player jumps on a press: `test`, whether the
jump button's hold is fresh enough to start a jump; else the update's count
of how long he has held it (once an update, after the test) */
boolean h2_rules_jump_pressed(long player_index, boolean test);
/* (bipeds.c) the player jumped: his hold starts no other jump */
void h2_rules_jumped(long player_index);

/* (weapons.c) walking over a weapon like one's own takes its loaded rounds
as well as its spare ones: a Halo 2 level's */
boolean h2_rules_ammo_from_loaded(void);

/* (game_engine.c) whether a game of 5 or more players has fewer grenades
(fewer lying about, fewer carried), as Halo CE's: not on a Halo 2 level */
boolean h2_rules_grenades_by_player_count(void);
/* (game_engine.c, test builds) the number of players the game's rules take
it to have: HALO_H2_TEST_PLAYER_COUNT, else as given */
long h2_rules_test_player_count(long player_count);

/* (game_engine_king.c) King counts the hill's time for its only holder: a
Halo 2 level's team King (MCC's Team King's "uncontested hill") */
boolean h2_rules_king_uncontested(void);
/* (game_engine_oddball.c) Juggernaut by Halo 2's rules (the juggernaut's
kills alone score; never without a juggernaut): a Halo 2 level's; and the
living player who becomes one, at random (NONE: nobody lives) */
boolean h2_rules_juggernaut(void);
long h2_rules_juggernaut_pick(long dead_player_index);
/* (game_engine_oddball.c) the points Juggernaut gives a player who is not
the juggernaut for killing another who is not: -1 on a Halo 2 level (they
are allies), else 0 */
long h2_rules_juggernaut_ally_kill_points(void);
/* (game_allegiance.c) whether two teams are allies in a Halo 2 level's
Juggernaut: neither is the juggernaut's */
boolean h2_rules_juggernaut_allies(short team_a, short team_b);
/* (perf/ce-floor-2) h2_rules_level_fast: h2_level_fast.h */
#include "h2_level_fast.h"

/* (players.c find_best_starting_location_index) the starting location a
player spawns at by Halo 2's influences: TRUE and the index (NONE: none
free this tick), FALSE when not a Halo 2 level's game */
boolean h2_rules_spawn_location(long player_index, long *location_index);

/* (game_engine.c game_engine_update_item_spawn) the netgame items and the
vehicles' respawn by Halo 2's rules: TRUE when done (a Halo 2 level) */
boolean h2_rules_update_items(void);

/* (game_engine.c game_engine_update) a Halo 2 level's teleporters for
the tick, by Halo 2's rules: each key's first entrance
and exit, the nearest player standing within half a unit of an entrance
and riding nothing sent, a teleporter resting its recharge time after,
a filled exit holding the player with its message every 4 seconds (no
telefrag); FALSE when not a Halo 2 level's game (this engine's) */
boolean h2_rules_update_teleporters(void);

/* (game_engine.c game_engine_postspawn_player_update) the grenades a
player starts with, before the starting equipment's flags: Halo 2's
limit (2 frags, 1 in a game of 9 or more players) and no plasma; FALSE
when not a Halo 2 level */
boolean h2_rules_starting_grenades(boolean nine_or_more_players, long *fragmentation, long *plasma);

/* (game_engine.c game_engine_vehicle_placement_allowed) whether a Halo 2
level's vehicle placement is placed in the running game type */
boolean h2_rules_vehicle_placement_allowed(struct scenario_object_datum const *placement);

/* (game_engine.c game_engine_initialize_for_new_map) a Halo 2 level's
stock game type (Slayer, Team Slayer, King, Crazy King, Team King,
Oddball, Team Oddball, Juggernaut, CTF) as MCC's default Halo 2 variant of
it: its score to win, respawn and suicide penalty */
void h2_rules_variant_defaults(struct game_variant *variant);
/* (the pregame lobby) the same before any level is loaded, in Halo 2 mode:
FALSE when the variant is not a stock game type */
boolean h2_rules_variant_shown(struct game_variant *variant);
/* (h3_gametypes.c, a game type named in Halo 2 mode) the same from the
moment it is named, so the game list and the game agree */
void h2_rules_variant_named(struct game_variant *variant);
/* the time limit in minutes a game plays to: the options' (MCC's default
Halo 2 variants have none) */
short h2_rules_time_limit(short options_time_limit);
/* (game_engine_ctf.c) the ticks a dropped CTF flag lies before it goes
home: a Halo 2 level's MCC flag reset time (30 s), else ticks */
long h2_rules_ctf_flag_return_ticks(long ticks);
/* (game_engine_ctf.c, game_engine_oddball.c) a Halo 2 level's carriers:
the speed Halo 2 moves a player toward his target speed (down at once, up
by 0.15 a second; else the target), the flag carrier's speed (0.75 times),
and the damage a carrier of a flag or of Oddball's ball deals other
players (1.5 times, else 1.0) */
real h2_rules_speed_toward(real current, real target);
void h2_rules_flag_carrier_speed(long player_index, boolean carrying);
real h2_rules_carrier_damage_scale(long damaging_player_index);

/* (h2_vehicle_wrecks.c) the ticks after a vehicle of this definition at
its home died that a new one comes: its placement's Halo 2 spawn time,
else ticks (the default) */
long h2_rules_vehicle_respawn_ticks(long definition_index, real_point3d const *home, long ticks);
/* (h2_vehicle_wrecks.c) whether Halo 2 keeps the dead vehicle a second
longer as its timer runs out: someone sits in it, or a player stands near */
boolean h2_rules_vehicle_respawn_held(long vehicle_index);
/* (hud_messaging.c) a Halo 2 level's printed HUD messages' colour, up
and fade times and line spacing, its HUD globals' messaging parameters;
FALSE where none are known */
boolean h2_rules_hud_message_style(real_argb_color *color, real *up_seconds, real *fade_seconds, real *spacing);

/* (bots.c) the tick a Halo 2 level's netgame item (by its index in the
scenario's netgame equipment) next comes: its timer's (started when the
last was picked up or moved, Halo 2's rule, not the CE engine's every
multiple of its period); NONE while none is due (the last still lies
there, or its timer has yet to start). FALSE when not a Halo 2 level's game */
boolean h2_rules_item_next_tick(long equipment_index, long *tick);

/* (game_engine.c) the share of another player's damage a player takes on a
Halo 2 level: a tenth in the second after he spawns, else all of it */
real h2_rules_spawn_protection_scale(long damaging_player_index, long damaged_player_index);

#endif
