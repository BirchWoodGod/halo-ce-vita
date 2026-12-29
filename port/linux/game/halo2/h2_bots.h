/*
H2_BOTS.H

port: what the multiplayer bots (mpbots.c) do differently on a Halo 2 level
(h2_bots.c). Every call here answers FALSE, or leaves its arguments alone,
on a level that is not Halo 2's, so the bots of the other games play as
before.
*/

#ifndef __H2_BOTS_H
#define __H2_BOTS_H
#pragma once

#include "math/real_math.h"

/* an object is a piece of a Halo 2 level's own geometry (its instanced
geometry, which this engine places as scenery): the bots' searches never
learn it to be in the way */
boolean h2_bots_level_piece(long object_index);

/* a bot on foot about to walk `direction` (radians) off its path: 0 when
there is ground to walk onto that way; 1 when there is none and *direction
was turned to a way that has ground; 2 when no way about it has any (it
stands) */
short h2_bots_footing(long unit_index, real_point3d const *position, real *direction);
/* a bot on foot about to jump as it walks `direction`, on its path or off
it: whether the ground goes on as far as the jump carries it (a jump clears
the railing that stops a walk) */
boolean h2_bots_jump_lands(long unit_index, real_point3d const *position, real direction);

/* a bot took a jump or drop as a shortcut with `walk_before` to walk to its
goal, and from the landing has `walk_after`: whether that left it no nearer */
boolean h2_bots_shortcut_no_gain(real walk_before, real walk_after);
/* ... and whether such a hop, found so `ticks` ago, is still left alone */
boolean h2_bots_shortcut_left(long ticks);

/* a step of a bot's path, from one place straight to the next: whether a
biped cannot walk it - the ground ends or steps too far along it, the level
stands in it, or it ends on another floor. The searches' smoothing makes
one straight step of a way that turns between floors; the caller then joins
the search's own steps by this */
boolean h2_bots_walk_blocked(long unit_index, real_point3d const *from, real_point3d const *to);

/* a bot at `position` walking off a drop's `edge` to its `landing`: how fast
(1 as it walks; less off a tall drop's edge, whose landing a walk's speed
carries it past, and 0 in the air over the landing) */
real h2_bots_drop_pace(real_point3d const *position, real_point3d const *edge, real_point3d const *landing);
/* a bot's jump or drop ended at `came_out`: whether that is off the level,
far under its `landing` */
boolean h2_bots_hop_fell(real_point3d const *came_out, real_point3d const *landing);

/* King: a bot holding the hill about to walk `direction` (a strafe): 0 when
that keeps it within the hill's outline; 1 when *direction was turned to a
way that does; 2 when none does (it stands) */
short h2_bots_hill_keep(long unit_index, real *direction);

/* Juggernaut, where a kill between two players who are not the juggernaut
loses a point: whether the game is one */
boolean h2_bots_juggernaut_allies_game(void);
/* ... and whether a bot's shot from `eye` at `aim_point` is held: its target
is no longer the juggernaut, or a player who is not stands in or near the
line of fire (`splash`: or near where a rocket would land) */
boolean h2_bots_juggernaut_hold_fire(long unit_index, long target_unit_index, real_point3d const *eye,
	real_point3d const *aim_point, boolean splash);
/* ... and whether its blow close up is held: its target is no longer the
juggernaut, or a player who is not is within the blow's reach in front of it
(`yaw`: the way it faces) */
boolean h2_bots_juggernaut_hold_blow(long unit_index, long target_unit_index, real_point3d const *eye, real yaw);

/* the bots' skill on a Halo 2 level: how a bot reacts, aims and remembers,
in mpbots.c's terms (its skill definition's fields of these names) */
struct h2_bots_skill
{
	real reaction_seconds;
	real aim_error_degrees;
	real aim_settle_seconds;
	real tremble_scale;
	real turn_degrees_per_tick;
	real fire_cone;
	real lead;
	real head_chance;
	/* how many ticks old the sight of its target it aims by is */
	short sight_delay_ticks;
	/* how many ticks out of sight make a target a new one, turned to and
	reacted to again */
	short memory_ticks;
	/* the time it takes to notice a target as far from where it faces as can
	be (behind it), on top of its reaction: none within its view */
	real notice_seconds;
	/* how many ticks of a target's motion it judges that motion by: a target
	that turns is seen to turn over this many */
	short motion_ticks;
};
/* the values of a skill (0 easy to 3 legendary) on a Halo 2 level; FALSE on
any other, *values left alone */
boolean h2_bots_skill(short skill, struct h2_bots_skill *values);
/* a bot fighting a target, this tick: the target as the bot saw it
`delay_ticks` ago - *place from the target's centre now to where it would
be had it kept moving as it did then, *motion from its velocity now to its
velocity then, that velocity the mean of the `motion_ticks` sights up to
then. Out of sight (`in_sight` FALSE), the last sight of it is all
there is: the place that motion left it. FALSE on a level that is not Halo
2's, or with nothing seen yet */
boolean h2_bots_target_seen(long bot_index, long target_unit_index, long now, boolean in_sight, long delay_ticks,
	long motion_ticks, real_vector3d *place, real_vector3d *motion);
/* a target first seen `bearing` radians off where a bot faces: the ticks
from that sight to its first shot. On a Halo 2 level, the skill's reaction
spread as people's are (`chance` 0 to 1, the bot's draw: most near the
reaction, a few up to half as long again, none much sooner), and the
skill's `notice_seconds` more the further outside its view the target
was; else the reaction as it is */
long h2_bots_reaction_ticks(real reaction_seconds, real notice_seconds, real bearing, real chance);
/* on a Halo 2 level, whether the game's ball (or a flag) lies loose, held
by no one, within `across` of `point` and `height` above or below it;
*ball (if given) where */
boolean h2_bots_loose_ball(real_point3d const *point, real across, real height, real_point3d *ball);
/* ... the nearest such flag or ball, *team_index its team's (NONE for the
ball) and *where (if given) where; FALSE for none */
boolean h2_bots_loose_flag(real_point3d const *point, real across, real height, short *team_index, real_point3d *where);
/* on a Halo 2 level in CTF whose flags must reset (MCC's stock CTF: a
dropped flag goes home by its reset time, not by its team's touch):
TRUE; FALSE on any other */
boolean h2_bots_ctf_flag_stays(void);
/* on a Halo 2 level, whether a machine leaves the walkable floor under it to
the bots' routes: it is no pathfinding obstacle, or an elevator (as the
searches' walkable copy takes machines, ai_nav.c); FALSE on any other */
boolean h2_bots_machine_open(long object_index);
/* a bot stuck walking `direction` (radians) from `position`: on a Halo 2
level, the machine or scenery (not a piece of the level's own) it walks
into, a unit ahead at its knees or its chest, each object once a map; NONE
when none, or on any other level */
long h2_bots_walked_into(long unit_index, real_point3d const *position, real direction);
/* a map loaded: nothing seen yet */
void h2_bots_new_map(void);
/* the collision flags of a bot's sight test: on a Halo 2 level, `flags`
without the bit that lets the line through two-sided surfaces */
unsigned long h2_bots_sight_flags(unsigned long flags);
/* a grenade thrown at a target in sight: the ticks of the target's motion
its aim is led by. On a Halo 2 level, the grenade's own time from the
throw to its blast (its projectile tag's arming time and the throw's
wind-up) scaled by the skill's `lead`; else `ticks` as given */
real h2_bots_grenade_lead(long projectile_definition_index, real ticks, real lead);

#endif
