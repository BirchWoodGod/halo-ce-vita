/*
H3_AI.H

Halo 3's own AI data at run time, on a Halo 3 level (h3_level.c) whose
characters h3_characters.c made on this engine's actors:

- firing: a Halo 3 character's weapon has two firing patterns (its "firing
  pattern properties" for that weapon, up its parents) and its weapons
  properties' accuracy ramp per difficulty (start, end, seconds). An actor's
  blend between the two goes back to the ramp's start when its fire target
  changes or it is not firing, else climbs toward the end; the pattern used
  is the two blended. The layout and the rule are Halo 2's (h2_ai.c's
  h2_ai_fire_update), read from the Halo 3 map as the level is made.
  HALO_H3_FIRE_OLD=1: this engine's own pattern.
- HALO_H3_FIRE_LOG=1: bursts, shots and hits in the log ("h3 fire: ...").
- HALO_H3_AI_RANGE=squad[:distance[:seconds]]: a test range. The squad is
  placed alone, the player stood that far from it on ground with a clear
  line to it (HALO_H3_AI_RANGE_AT=x,y,z: there), with a vitality that
  outlasts the test; the squad sees him after `seconds` (default 3, as the
  tag test's ai_magically_see_object typed after ai_place). Use with
  HALO_H3_SCRIPTS=0 and HALO_H3_BSP=n. Logs "h3 range: ...".

Desktop only (PC, not the Vita, not the null renderer build): elsewhere
the calls do nothing.
*/

#ifndef __H3_AI_H
#define __H3_AI_H

#include "cseries.h"

enum
{
	H3_AI_PATTERN_FIELDS = 16,
	H3_AI_VARIANT_MARK = 0x68336670,  /* 'h3fp': an actor variant's unused[0], its source in unused[1] */
	H3_AI_BERSERK_MARK = 0x62000000,  /* an actor variant's unused[2]: the mark, its berserk record in the low bits */
};

/* (the characters' write) no sources */
void h3_ai_sources_reset(void);

/* (the characters' write) a character's weapon's firing patterns (count 0
to 2, 16 reals each in the tag's order) and accuracy ramps (normal, heroic,
legendary: start, end, seconds); its index (NONE: no room) */
long h3_ai_source_add(
	char const *name,
	float const *patterns,
	short pattern_count,
	float const *ramps);

/* (the characters' write) a character's charge properties
(0xE4) as its berserking reads them - their meanings from the public tag
layout's field descriptions (Assembly's Halo3 char plugin): charge flags 0
(bit 1 berserk whenever it charges, bit 2 never berserk), leader-abandoned
berserk chance 0x38 (a leader's, when all his followers die: "actually
charge"), shield-down berserk chance 0x3C (lower bound at the ranges' far
end, upper at their near end), shield-down berserk ranges 0x44, berserk
cooldown 0x5C (how long it stays berserk after losing its target), broken
kamikaze chance 0x60 (a follower's, when its leader dies), the difficulty
limits 0x70 (6 each: most kamikazing, most berserking in a clump; easy to
legendary); its index (NONE: no room) */
struct h3_ai_charge
{
	unsigned long flags;
	float leader_chance;
	float shield_chance[2];
	float shield_range[2];
	float cooldown;
	float kamikaze_chance;
	short most_kamikaze[4];
	short most_berserk[4];
	float body_vitality;
};
long h3_ai_berserk_add(
	char const *name,
	struct h3_ai_charge const *charge);

/* (h2_ai.c's hooks, off a Halo 2 level) */
void h3_ai_fire_update(long actor_index, short state, boolean changed);
real const *h3_ai_fire_pattern(long actor_index);
void h3_ai_fire_log_burst(long actor_index, real distance, real origin_radius, real return_radius, real error, short ticks);
void h3_ai_fire_log_shot(long actor_index);
void h3_ai_fire_log_hit(long object_index, long owner_object_index, long definition_index, real shield_before, real body_before);

/* a tick of the game (hs_runtime.c): the test range */
void h3_ai_update(void);

/* (mpbots.c's path learning) whether the bots' searches leave an object alone when a path's
obstacle avoidance fails beside it: a Halo 3 level's instanced geometry object ("h3\instances\..."),
whose walkable surfaces the level's make already tested against its collision (h3_level.c's
closing: the surfaces it fills at a biped's knees and chest closed, the floor about it kept) - closing
every surface it stands across closed open floor about the low ones, and The Pit's 476 of them filled
the learnt list (32) in the first minute, after which every failure learnt "something" that was never
kept, and the bot walked with no path. FALSE elsewhere, with HALO_H3_NAV_OBJECTS=0 (not tested), and
with HALO_H3_NAV_LEARN=0 (the older rule: learnt as any scenery) */
boolean h3_ai_nav_object_tested(long definition_index);
/* whether the object's kind is a piece of a Halo 3 level's instanced geometry placed as an object ("h3\\instances\\...":
scenery or, past the scenery's kinds, a machine): part of the level, which never moves, opens or is used */
boolean h3_ai_instance_object(long definition_index);
/* (machine_update) whether a machine of that kind skips a door's search for bipeds about it: an instance kind on the
Vita, where 127 of them searching were 8.5 of Guardian's 22 ms tick. Nowhere else: with MCC's files a replay of
Guardian on a PC plays apart from tick 868 without the search (with the Xbox 360's it plays the same) */
boolean h3_ai_instance_machine_no_door(long definition_index);
/* whether mpbots.c's learnt list, full, stops learning (the path then taken without the
avoidance, as when nothing new is learnt) rather than counting what it can't keep, and whether that path
is the search's own steps (the surfaces' entry points, four at a time) rather than the smoothing's
straight line, which on The Pit ran from the lower base doors through the walls to the rocket launcher:
Halo 3 mode, unless HALO_H3_NAV_LEARN=0 */
boolean h3_ai_nav_learn_full_stops(void);

#endif
