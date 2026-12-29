/*
H2_BOTS.C

port: what the multiplayer bots (mpbots.c) do differently on a Halo 2 level.

Halo 2's multiplayer levels are built over drops no player survives
(Lockout hangs over a chasm, Ascension and Colossus over open air), in floors
one over another, and much of their walls, railings and floor trims is
instanced geometry, which this engine places as scenery objects. The bots
were written for Halo CE's levels; on these:

- A bot off its path - strafing in a fight, backing off, getting unstuck,
  or walking straight on from where a path ended short of its goal - walked
  off the level. On Lockout most of the bots' deaths were falls, and a flag
  or a bomb seldom reached the other base. h2_bots_footing looks for ground
  the way the bot is about to walk and turns it, or stops it, when there is
  none; h2_bots_jump_lands does the same for a jump.
- A path that failed once (another bot standing in the way is enough) made
  the bots learn the scenery about them to be in the way, and close the
  walkable surfaces beside it to their searches for the rest of the map
  (mpbots_paths_learn: right for Halo CE's scenery, a blast door across a
  canyon). A railing or a pane beside a walkway closed the walkway, the
  searches ended short of it, and no drop or jump was planned across, as
  the regions still joined it. h2_bots_level_piece names the level's own
  pieces, which are left out of that.
- The searches' smoothing made one straight step of a way that turns
  between two floors, and the bot walked into the wall under its goal's
  floor, searched again, and walked back. h2_bots_walk_blocked walks a step
  along the ground; the bots join the search's own steps by it instead.
- A drop taken as a shortcut is weighed by the straight line from its
  landing, which says nothing of the floors between: a bot under its goal's
  floor walked back up and dropped again. h2_bots_shortcut_no_gain compares
  the walks before and after, and such a drop is left a while.
- A tall drop walked off at a run carried the bot past its landing, a ledge
  over the chasm. h2_bots_drop_pace slows it at the edge; h2_bots_hop_fell
  tells a jump or drop that ended off the level, which is then closed.
- King: a bot holding the hill strafed out of it as it fought (a hill is a
  few units across). h2_bots_hill_keep turns its strafe to stay within the
  hill's outline.
- Juggernaut: everyone but the juggernaut are allies, and a kill between
  them loses a point; shots and grenades meant for the juggernaut killed
  the others beside and behind him, and in the crowd about him a blow
  close up landed on one of them: every kill of an ally by a living bot
  was a blow. h2_bots_juggernaut_hold_fire holds a shot with one of them
  in the line of fire, h2_bots_juggernaut_hold_blow a blow with one within
  its reach.
- Skill: a bot turned to its target's true place every tick and went on
  aiming at it behind a wall, and the higher skills dealt players more
  damage than the game's. h2_bots_skill gives each skill its reaction, aim
  and memory here, and h2_bots_target_seen the target as the bot saw it a
  moment ago, which is what it aims by.
- Reactions: a bot fired the same time after first seeing a target every
  time, and as soon at one behind it as at one before it; and it judged a
  strafing target's motion by a single sight, so a turn of the strafe was
  seen the moment it showed. People's reactions spread, longer now and
  then, and a player behind must first be noticed and turned to.
  h2_bots_reaction_ticks draws a bot's reaction at each first sight and
  adds the skill's time to notice a target outside its view;
  h2_bots_target_seen judges the motion over the last few sights.
- Oddball: the ball is taken by touch, and its tag must be readied, so the
  game gives it to no player holding a trigger. A bot stopped short of a
  loose ball as of any goal, and in a fight it only strafed and fired, so
  bots stood or fought a step from a ball lying loose for seconds.
  h2_bots_loose_ball finds a loose ball near a place: the bot walks onto
  one that is its goal, in a fight onto one a few steps away, and lets go
  of its triggers at it.
- CTF: a flag is taken by touch as the ball is, and its tag must be readied
  too. A bot going for the enemy flag at its stand went to the ground under
  the flag's nav point, which floats over the flag: the first floor under
  it, which over Beaver Creek's stands is a walkway's slab a unit up, so
  bots stood on the slab over the flag for minutes. And a bot fighting at
  the stand kept its trigger held, so the game refused it the flag.
  h2_bots_loose_flag finds a loose flag near a place and its team: the bot
  walks onto the enemy flag itself, from the ground under the flag, in a
  fight onto it a few steps away, and lets go of its triggers at it (and
  at its own flag lying away from home, where its touch sends it back).
  In MCC's stock CTF the flags must reset: a team's touch does not send its
  dropped flag home, and bots of the team stood on it, all of them from
  across the map, until it went home by itself. h2_bots_ctf_flag_stays
  says so; then only those near go to it, to guard it.
- Routes: the bots' routes leave out the floor under every machine, but
  the searches only under one that is a pathfinding obstacle. Beaver
  Creek's two-way teleporters stand two units behind the flag stands, so
  the floor under each flag was left out, the bases' ground was taken to be
  the walkway's slab over it, and the routes found no way between the
  bases. h2_bots_machine_open lets the routes take machines as the
  searches do.
- Machines in the way: a Halo 2 level's machines carry no pathfinding
  obstacle flag here, so the searches walk through them, shut or not, and
  the bots learn an object to be in the way only when a path cannot be
  built round it, never when they walk into it: Zanzibar's house gate,
  shut, held the defenders' bots in their base, walking into it a hundred
  times a game. h2_bots_walked_into names what a stuck bot walks into
  (each object once a map), and the bots learn it then, past the list of
  those learnt from failed paths, which Zanzibar's crates and drums
  filled at the start of every game.
- Sight: the sight test's line passes through two-sided surfaces, which in
  Halo CE's levels are panes of glass. A Halo 2 level's are railings, grates
  and the thin panels of its walkways, and a shot stops at them: now and then
  a bot saw, turned to and fired at a player it could not hit, and one a
  player behind such a panel could not have seen. h2_bots_sight_flags has
  the line stop where a shot does.
- Grenades: a Halo 2 frag goes off a set time after it is thrown (its
  projectile tag's arming time, 1.3 seconds), wherever it has rolled to.
  The bots led a moving target by the grenade's flight alone, a sixth of
  a second at six units, so the target had walked on by the blast.
  h2_bots_grenade_lead leads by the time to the blast.

Every function here answers for a Halo 2 level alone (h2_rules_level).
*/

#include "cseries.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"

#include "devices/devices.h"
#include "devices/device_definitions.h"
#include "items/projectiles.h"
#include "items/weapons.h"
#include "items/projectile_definitions.h"

#include "h2_bots.h"
#include "h2_rules.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

#define H2_BOTS_PI 3.14159265f
/* a biped's chest over its feet, where the way ahead is looked along */
#define H2_BOTS_CHEST_HEIGHT 0.4f
/* how far ahead of a bot the ground is looked for: a few ticks' walk */
#define H2_BOTS_FOOTING_AHEAD 0.6f
/* how far below its feet ground still counts: a step or a low ledge it
walks off and back up; a drop beyond is the path's to plan (ai_nav.c's
drops), not a strafe's */
#define H2_BOTS_FOOTING_DROP 1.5f
/* a jump's reach and how high it clears (a biped jumps a little over a
unit: ai_nav.c measures 1.14 on Lockout), and the steps its reach is looked
along: no jump with the ground ending within it */
#define H2_BOTS_JUMP_REACH 2.1f
#define H2_BOTS_JUMP_HEIGHT 1.0f
#define H2_BOTS_JUMP_STEPS 3
/* the steepest ground that counts (its normal's height): a biped slides
down anything steeper */
#define H2_BOTS_GROUND_NORMAL 0.64f

/* a path's step walked along the ground: the places looked at, how far up
the ground may step between two of them and how far down */
#define H2_BOTS_WALK_STEP 0.5f
#define H2_BOTS_WALK_RISE 0.9f
#define H2_BOTS_WALK_FALL 1.3f

/* a drop tall enough that a walk's speed off its edge carries a biped past
its landing (ai_nav.c lands it under a unit beyond the edge), the pace it
is walked off at instead, and how far under a landing a bot is off the level */
#define H2_BOTS_TALL_DROP 1.5f
#define H2_BOTS_DROP_PACE 0.4f
#define H2_BOTS_FELL_UNDER 3.0f

/* King: how far ahead of a bot on the hill its place is tested: a few ticks'
walk */
#define H2_BOTS_HILL_AHEAD 0.45f
/* Juggernaut: how near the line of fire an ally is in it (a biped's width
and the aim's wander), how far past the target the line is looked along,
and how near a rocket's landing an ally is caught */
#define H2_BOTS_FIRE_LINE_WIDTH 0.7f
#define H2_BOTS_FIRE_LINE_PAST 8.0f
#define H2_BOTS_SPLASH_RADIUS 3.0f
/* ... and how near in front of a bot an ally is within its blow's reach (a
blow reaches a little over a unit: the bots strike from 1.1) */
#define H2_BOTS_BLOW_REACH 1.4f

/* the objects a stuck bot walked into this map (h2_bots_walked_into: each
named once) */
#define H2_BOTS_WALKED_MAXIMUM 32
static long h2_bots_walked[H2_BOTS_WALKED_MAXIMUM];
static long h2_bots_walked_count;

/* game_engine_king.c's: a point within the hill in play */
boolean game_engine_king_point_on_hill(real_point3d const *position);

/* ---------- code */

boolean h2_bots_level_piece(long object_index)
{
	struct object_datum *object;
	char const *name;

	if (!h2_rules_level())
		return FALSE;
	object = object_try_and_get(object_index);
	name = object ? tag_get_name(object->definition_index) : NULL;
	return name && !strncmp(name, "h2\\instances\\", 13);
}

boolean h2_bots_shortcut_no_gain(real walk_before, real walk_after)
{
	/* (a shortcut is taken for 70% of the walk at most) */
	return h2_rules_level() && walk_after > walk_before * 0.8f;
}

boolean h2_bots_shortcut_left(long ticks)
{
	return h2_rules_level() && ticks < TICKS_PER_SECOND * 120;
}

boolean h2_bots_walk_blocked(long unit_index, real_point3d const *from, real_point3d const *to)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit);
	real dx = to->x - from->x, dy = to->y - from->y;
	real length = (real)sqrt(dx * dx + dy * dy);
	long parts = (long)(length / H2_BOTS_WALK_STEP) + 1, part;
	real_point3d place = *from;

	if (!h2_rules_level() || length < H2_BOTS_WALK_STEP * 2.0f)
		return FALSE;
	for (part = 1; part <= parts; part++)
	{
		struct collision_result collision;
		real_point3d next, knee = place, above;
		real_vector3d along, down = { 0.0f, 0.0f, -(H2_BOTS_WALK_RISE + H2_BOTS_WALK_FALL) };

		next.x = from->x + dx * (real)part / (real)parts;
		next.y = from->y + dy * (real)part / (real)parts;
		next.z = place.z;
		/* (the ground under the next place: none within a step up and a
		low ledge down, the line runs off this floor) */
		above = next;
		above.z += H2_BOTS_WALK_RISE;
		if (!collision_test_vector(flags, &above, &down, unit_index, &collision))
			return TRUE;
		if (collision.type == _collision_result_object && !h2_bots_level_piece(collision.object_index))
			next.z = place.z;
		else
			next.z = collision.point.z;
		/* (and nothing of the level between the two at knee height: a wall,
		a railing, a pane) */
		knee.z += H2_BOTS_CHEST_HEIGHT;
		along.i = next.x - place.x;
		along.j = next.y - place.y;
		along.k = next.z - place.z;
		if (collision_test_vector(flags, &knee, &along, unit_index, &collision) &&
			(collision.type != _collision_result_object || h2_bots_level_piece(collision.object_index)) &&
			collision.plane.n.k < H2_BOTS_GROUND_NORMAL)
		{
			return TRUE;
		}
		place = next;
	}
	/* (and it ends on the floor the step is on) */
	return fabs(place.z - to->z) > H2_BOTS_WALK_FALL;
}

real h2_bots_drop_pace(real_point3d const *position, real_point3d const *edge, real_point3d const *landing)
{
	real dx, dy;

	if (!h2_rules_level() || edge->z - landing->z < H2_BOTS_TALL_DROP)
		return 1.0f;
	/* (in the air: on to the landing, and still over it) */
	if (position->z < edge->z - 0.3f)
	{
		dx = landing->x - position->x;
		dy = landing->y - position->y;
		return dx * dx + dy * dy < 0.25f * 0.25f ? 0.0f : 1.0f;
	}
	dx = edge->x - position->x;
	dy = edge->y - position->y;
	return dx * dx + dy * dy < 0.7f * 0.7f ? H2_BOTS_DROP_PACE : 1.0f;
}

boolean h2_bots_hop_fell(real_point3d const *came_out, real_point3d const *landing)
{
	return h2_rules_level() && came_out->z < landing->z - H2_BOTS_FELL_UNDER;
}

/* whether a bot walking `direction` from `position` has ground under it
`distance` on: a wall before that is ground enough (it walks no further),
else something to stand on within H2_BOTS_FOOTING_DROP below its feet */
static boolean h2_bots_ground_ahead(long unit_index, real_point3d const *position, real direction, real distance)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit);
	struct collision_result collision;
	real_point3d chest = *position, ahead;
	real_vector3d along = { (real)cos(direction) * distance, (real)sin(direction) * distance, 0.0f };
	real_vector3d down = { 0.0f, 0.0f, -(H2_BOTS_CHEST_HEIGHT + H2_BOTS_FOOTING_DROP) };

	chest.z += H2_BOTS_CHEST_HEIGHT;
	if (collision_test_vector(flags, &chest, &along, unit_index, &collision))
		return TRUE;
	ahead.x = chest.x + along.i;
	ahead.y = chest.y + along.j;
	ahead.z = chest.z;
	return collision_test_vector(flags, &ahead, &down, unit_index, &collision) &&
		collision.plane.n.k >= H2_BOTS_GROUND_NORMAL;
}

short h2_bots_footing(long unit_index, real_point3d const *position, real *direction)
{
	/* (the ways tried in turn: a little off the one wanted first, then
	across, then back) */
	static real const turns[] = { 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f, 1.0f };
	long turn;

	if (!h2_rules_level() || h2_bots_ground_ahead(unit_index, position, *direction, H2_BOTS_FOOTING_AHEAD))
		return 0;
	for (turn = 0; turn < (long)NUMBEROF(turns); turn++)
	{
		real turned = *direction + turns[turn] * H2_BOTS_PI;

		if (h2_bots_ground_ahead(unit_index, position, turned, H2_BOTS_FOOTING_AHEAD))
		{
			*direction = turned;
			return 1;
		}
	}
	return 2;
}

boolean h2_bots_jump_lands(long unit_index, real_point3d const *position, real direction)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit);
	real_vector3d down = { 0.0f, 0.0f, -(H2_BOTS_JUMP_HEIGHT + H2_BOTS_FOOTING_DROP) };
	long step;

	if (!h2_rules_level())
		return TRUE;
	/* (a jump clears a railing a walk stops at: the ground looked for at
	each step of its reach, from over the railing's height, until a wall
	too tall to clear ends the reach) */
	for (step = 1; step <= H2_BOTS_JUMP_STEPS; step++)
	{
		real distance = H2_BOTS_JUMP_REACH * (real)step / (real)H2_BOTS_JUMP_STEPS;
		real_vector3d along = { (real)cos(direction) * distance, (real)sin(direction) * distance, 0.0f };
		struct collision_result collision;
		real_point3d high = *position, over;

		high.z += H2_BOTS_JUMP_HEIGHT;
		if (collision_test_vector(flags, &high, &along, unit_index, &collision))
			return TRUE;
		over.x = high.x + along.i;
		over.y = high.y + along.j;
		over.z = high.z;
		if (!collision_test_vector(flags, &over, &down, unit_index, &collision) ||
			collision.plane.n.k < H2_BOTS_GROUND_NORMAL)
		{
			return FALSE;
		}
	}
	return TRUE;
}

short h2_bots_hill_keep(long unit_index, real *direction)
{
	static real const turns[] = { 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f, 1.0f };
	struct object_datum *object;
	real_point3d place;
	long turn;

	if (!h2_rules_level() || game_engine_get_variant()->game_engine_index != game_engine_king)
		return 0;
	object = object_try_and_get(unit_index);
	/* (the hill's test is of the unit's middle, as the game's is; a bot not
	on it now is the path's to bring back) */
	if (!object || !game_engine_king_point_on_hill(&object->object.bounding_sphere_center))
		return 0;
	place = object->object.bounding_sphere_center;
	place.x += (real)cos(*direction) * H2_BOTS_HILL_AHEAD;
	place.y += (real)sin(*direction) * H2_BOTS_HILL_AHEAD;
	if (game_engine_king_point_on_hill(&place))
		return 0;
	for (turn = 0; turn < (long)NUMBEROF(turns); turn++)
	{
		real turned = *direction + turns[turn] * H2_BOTS_PI;

		place = object->object.bounding_sphere_center;
		place.x += (real)cos(turned) * H2_BOTS_HILL_AHEAD;
		place.y += (real)sin(turned) * H2_BOTS_HILL_AHEAD;
		if (game_engine_king_point_on_hill(&place))
		{
			*direction = turned;
			return 1;
		}
	}
	return 2;
}

boolean h2_bots_juggernaut_allies_game(void)
{
	struct game_variant const *variant;

	if (!h2_rules_level() || h2_rules_juggernaut_ally_kill_points() >= 0)
		return FALSE;
	variant = game_engine_get_variant();
	return variant->game_engine_index == game_engine_oddball && variant->game_engine_variant.oddball.oddball_ball_type == 2;
}

boolean h2_bots_juggernaut_hold_fire(long unit_index, long target_unit_index, real_point3d const *eye,
	real_point3d const *aim_point, boolean splash)
{
	struct data_iterator iterator;
	struct player_datum *other;
	real_vector3d along;
	real reach;

	if (!h2_bots_juggernaut_allies_game())
		return FALSE;
	/* (the target an ally now: the juggernaut it shot at died, and another
	player is it) */
	if (h2_rules_juggernaut_allies(unit_index, target_unit_index))
		return TRUE;
	along.i = aim_point->x - eye->x;
	along.j = aim_point->y - eye->y;
	along.k = aim_point->z - eye->z;
	reach = (real)sqrt(along.i * along.i + along.j * along.j + along.k * along.k);
	if (reach < 0.01f)
		return FALSE;
	along.i /= reach;
	along.j /= reach;
	along.k /= reach;
	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		real_vector3d to;
		real t, dx, dy, dz;

		if (other->unit_index == NONE || other->unit_index == unit_index || other->unit_index == target_unit_index ||
			!h2_rules_juggernaut_allies(unit_index, other->unit_index))
		{
			continue;
		}
		object = object_try_and_get(other->unit_index);
		if (!object)
			continue;
		to.i = object->object.bounding_sphere_center.x - eye->x;
		to.j = object->object.bounding_sphere_center.y - eye->y;
		to.k = object->object.bounding_sphere_center.z - eye->z;
		if (splash)
		{
			dx = object->object.bounding_sphere_center.x - aim_point->x;
			dy = object->object.bounding_sphere_center.y - aim_point->y;
			dz = object->object.bounding_sphere_center.z - aim_point->z;
			if (dx * dx + dy * dy + dz * dz < H2_BOTS_SPLASH_RADIUS * H2_BOTS_SPLASH_RADIUS)
				return TRUE;
		}
		/* (the ally's nearest point to the line, from the muzzle to a way
		past the target: a miss goes on) */
		t = to.i * along.i + to.j * along.j + to.k * along.k;
		if (t < 0.0f || t > reach + H2_BOTS_FIRE_LINE_PAST)
			continue;
		dx = to.i - along.i * t;
		dy = to.j - along.j * t;
		dz = to.k - along.k * t;
		if (dx * dx + dy * dy + dz * dz < H2_BOTS_FIRE_LINE_WIDTH * H2_BOTS_FIRE_LINE_WIDTH)
			return TRUE;
	}
	return FALSE;
}

boolean h2_bots_juggernaut_hold_blow(long unit_index, long target_unit_index, real_point3d const *eye, real yaw)
{
	struct data_iterator iterator;
	struct player_datum *other;
	real facing_i = (real)cos(yaw), facing_j = (real)sin(yaw);

	if (!h2_bots_juggernaut_allies_game())
		return FALSE;
	if (h2_rules_juggernaut_allies(unit_index, target_unit_index))
		return TRUE;
	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		real dx, dy, dz;

		if (other->unit_index == NONE || other->unit_index == unit_index || other->unit_index == target_unit_index ||
			!h2_rules_juggernaut_allies(unit_index, other->unit_index))
		{
			continue;
		}
		object = object_try_and_get(other->unit_index);
		if (!object)
			continue;
		dx = object->object.bounding_sphere_center.x - eye->x;
		dy = object->object.bounding_sphere_center.y - eye->y;
		dz = object->object.bounding_sphere_center.z - eye->z;
		if (dx * dx + dy * dy + dz * dz < H2_BOTS_BLOW_REACH * H2_BOTS_BLOW_REACH && dx * facing_i + dy * facing_j > 0.0f)
			return TRUE;
	}
	return FALSE;
}

/* ---------- skill, and the target as a bot sees it */

/* The bots' skills were Normal's numbers scaled by the campaign's difficulty
table, damage and vitality with them: at Heroic a bot's shots hurt a player
1.4 times as much and a player's shots hurt it 1.2 times less, and at every
skill a bot turned to its target's true place each tick, 330 degrees a
second, so a strafing player was never led off its aim; it went on aiming
at a player gone behind a wall for half a second, and took one back in
sight within two seconds with no reaction and no aim error. On a Halo 2
level the skills are these instead: no more than the game's own damage for
anyone (mpbots.c keeps Easy's handicap alone), and the skill in what a
player's skill is - how soon it reacts, how far off its
aim starts and how fast it settles, how fast it turns, how old the sight it
aims by is (H2_BOTS_SIGHT: a player follows a target a fraction of a second
behind, and is led off by a strafe that turns), and how long out of sight a
target stays in mind.

These are this engine's stand-ins: nothing in a map's files says how a bot
should aim, and the game has no multiplayer bots to measure. They were set
by measuring the bots against each other on Lockout - the time from a new
target's sight to the trigger, the share of the firing time the aim is on a
target that strafes and on one that has just turned, the share of an SMG's
rounds that hit. Normal as it was held a target that had just turned its
strafe four ticks in five and hit with 56% of an SMG's rounds; with these,
one tick in three and 39%, with as many kills. */
static struct h2_bots_skill const h2_bots_skills[4] =
{
	/* reaction s, aim error deg, settle s, tremble x, turn deg/tick, fire cone, lead, head chance, sight delay, memory,
	notice s, motion ticks */
	{ 0.90f, 13.0f, 1.6f, 1.2f, 7.0f, 2.6f, 0.4f, 0.15f, 9, 15, 0.60f, 12 },
	{ 0.65f, 10.0f, 1.3f, 1.0f, 8.5f, 2.0f, 0.5f, 0.30f, 7, 20, 0.50f, 10 },
	{ 0.45f, 7.5f, 1.0f, 0.8f, 10.0f, 1.6f, 0.7f, 0.45f, 6, 30, 0.40f, 8 },
	{ 0.30f, 5.0f, 0.8f, 0.6f, 12.0f, 1.2f, 0.9f, 0.65f, 4, 45, 0.30f, 6 },
};

/* a reaction's spread: the least share of the skill's reaction it takes and
how much more at most (the draw squared: half of them within a fifth more
than the least); and half the view across, within which a target is
noticed at once */
#define H2_BOTS_REACTION_LEAST 0.8f
#define H2_BOTS_REACTION_SPREAD 0.8f
#define H2_BOTS_VIEW_HALF (40.0f * H2_BOTS_PI / 180.0f)

/* the sights of its target a bot keeps: one a tick, this many ticks back */
#define H2_BOTS_SIGHTS 32
#define H2_BOTS_TRACKS 16

struct h2_bots_sight
{
	long tick;
	real_point3d point;
	real_vector3d velocity;
};

struct h2_bots_track
{
	long target_unit_index;
	long tick;
	struct h2_bots_sight sights[H2_BOTS_SIGHTS];
};

static struct h2_bots_track h2_bots_tracks[H2_BOTS_TRACKS];

boolean h2_bots_skill(short skill, struct h2_bots_skill *values)
{
	if (!h2_rules_level() || skill < 0 || skill >= (short)NUMBEROF(h2_bots_skills))
		return FALSE;
	*values = h2_bots_skills[skill];
	return TRUE;
}

static void h2_bots_track_clear(struct h2_bots_track *track)
{
	long k;

	track->target_unit_index = NONE;
	track->tick = NONE;
	for (k = 0; k < H2_BOTS_SIGHTS; k++)
		track->sights[k].tick = NONE;
}

void h2_bots_new_map(void)
{
	long k;

	for (k = 0; k < H2_BOTS_TRACKS; k++)
		h2_bots_track_clear(&h2_bots_tracks[k]);
	h2_bots_walked_count = 0;
}

long h2_bots_reaction_ticks(real reaction_seconds, real notice_seconds, real bearing, real chance)
{
	real seconds = reaction_seconds;

	if (h2_rules_level())
	{
		chance = chance < 0.0f ? 0.0f : chance > 1.0f ? 1.0f : chance;
		seconds *= H2_BOTS_REACTION_LEAST + H2_BOTS_REACTION_SPREAD * chance * chance;
		bearing = (real)fabs(bearing);
		if (bearing > H2_BOTS_VIEW_HALF && notice_seconds > 0.0f)
			seconds += notice_seconds * (MIN(bearing, H2_BOTS_PI) - H2_BOTS_VIEW_HALF) / (H2_BOTS_PI - H2_BOTS_VIEW_HALF);
	}
	return (long)(seconds * TICKS_PER_SECOND + 0.5f);
}

boolean h2_bots_target_seen(long bot_index, long target_unit_index, long now, boolean in_sight, long delay_ticks,
	long motion_ticks, real_vector3d *place, real_vector3d *motion)
{
	struct h2_bots_track *track;
	struct h2_bots_sight const *sight = NULL;
	struct object_datum *target;
	real_vector3d velocity;
	long k, age, count;

	if (!h2_rules_level() || bot_index < 0 || bot_index >= H2_BOTS_TRACKS || delay_ticks <= 0 || target_unit_index == NONE)
		return FALSE;
	target = object_get(target_unit_index);
	track = &h2_bots_tracks[bot_index];
	/* (another target, or the fight taken up again after a while: nothing
	seen yet) */
	if (track->target_unit_index != target_unit_index || track->tick == NONE || now < track->tick ||
		now - track->tick > H2_BOTS_SIGHTS / 2)
	{
		h2_bots_track_clear(track);
		track->target_unit_index = target_unit_index;
	}
	track->tick = now;
	if (in_sight)
	{
		struct h2_bots_sight *seen = &track->sights[now % H2_BOTS_SIGHTS];

		seen->tick = now;
		seen->point = target->object.bounding_sphere_center;
		seen->velocity = target->object.translational_velocity;
	}
	if (delay_ticks > H2_BOTS_SIGHTS / 2)
		delay_ticks = H2_BOTS_SIGHTS / 2;
	/* the newest sight as old as the delay; with none that old yet (a
	target just taken), the oldest there is */
	for (k = 0; k < H2_BOTS_SIGHTS; k++)
	{
		struct h2_bots_sight const *other = &track->sights[k];

		if (other->tick == NONE || other->tick > now || now - other->tick >= H2_BOTS_SIGHTS)
			continue;
		if (!sight)
			sight = other;
		else if (now - sight->tick >= delay_ticks ?
			(now - other->tick >= delay_ticks && other->tick > sight->tick) :
			other->tick < sight->tick)
		{
			sight = other;
		}
	}
	if (!sight)
		return FALSE;
	/* (its motion as judged then: the mean of the sights of the last few
	ticks up to that one, so a turn is seen over those ticks, not at once) */
	velocity = sight->velocity;
	count = 1;
	if (motion_ticks > H2_BOTS_SIGHTS / 2)
		motion_ticks = H2_BOTS_SIGHTS / 2;
	for (k = 0; k < H2_BOTS_SIGHTS && motion_ticks > 1; k++)
	{
		struct h2_bots_sight const *other = &track->sights[k];

		if (other == sight || other->tick == NONE || other->tick >= sight->tick || sight->tick - other->tick >= motion_ticks)
			continue;
		velocity.i += other->velocity.i;
		velocity.j += other->velocity.j;
		velocity.k += other->velocity.k;
		count++;
	}
	velocity.i /= (real)count;
	velocity.j /= (real)count;
	velocity.k /= (real)count;
	/* (as it moved then, for as long as the delay: in sight that is where it
	is now unless it turned; out of sight it is where the bot last thought
	it was going) */
	age = now - sight->tick;
	if (age > delay_ticks)
		age = delay_ticks;
	place->i = sight->point.x + velocity.i * (real)age - target->object.bounding_sphere_center.x;
	place->j = sight->point.y + velocity.j * (real)age - target->object.bounding_sphere_center.y;
	place->k = sight->point.z + velocity.k * (real)age - target->object.bounding_sphere_center.z;
	motion->i = velocity.i - target->object.translational_velocity.i;
	motion->j = velocity.j - target->object.translational_velocity.j;
	motion->k = velocity.k - target->object.translational_velocity.k;
	return TRUE;
}

/* ---------- the game's own objects */

boolean h2_bots_loose_ball(real_point3d const *point, real across, real height, real_point3d *ball)
{
	struct object_iterator iterator;
	struct object_datum *weapon;

	if (!h2_rules_level())
		return FALSE;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((weapon = object_iterator_next(&iterator)) != NULL)
	{
		real dx = weapon->object.position.x - point->x, dy = weapon->object.position.y - point->y,
			dz = weapon->object.position.z - point->z;

		if (weapon->object.parent_object_index == NONE && weapon_is_flag(iterator.index) &&
			dx * dx + dy * dy < across * across && (real)fabs(dz) < height)
		{
			if (ball)
				*ball = weapon->object.position;
			return TRUE;
		}
	}
	return FALSE;
}

boolean h2_bots_loose_flag(real_point3d const *point, real across, real height, short *team_index, real_point3d *where)
{
	struct object_iterator iterator;
	struct object_datum *weapon;
	real nearest = across * across;
	boolean found = FALSE;

	if (!h2_rules_level())
		return FALSE;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((weapon = object_iterator_next(&iterator)) != NULL)
	{
		real dx = weapon->object.position.x - point->x, dy = weapon->object.position.y - point->y,
			dz = weapon->object.position.z - point->z;

		if (weapon->object.parent_object_index == NONE && weapon_is_flag(iterator.index) &&
			dx * dx + dy * dy < nearest && (real)fabs(dz) < height)
		{
			nearest = dx * dx + dy * dy;
			found = TRUE;
			*team_index = weapon->object.owner_team_index;
			if (where)
				*where = weapon->object.position;
		}
	}
	return found;
}

boolean h2_bots_ctf_flag_stays(void)
{
	return h2_rules_level() && game_engine && game_engine_get_variant()->game_engine_index == game_engine_ctf &&
		game_engine_get_variant()->game_engine_variant.ctf.flag_must_reset;
}

long h2_bots_walked_into(long unit_index, real_point3d const *position, real direction)
{
	real heights[2] = { 0.3f, 0.6f };
	short index;

	if (!h2_rules_level())
		return NONE;
	for (index = 0; index < 2; index++)
	{
		struct collision_result collision;
		real_point3d from = *position;
		real_vector3d along;

		from.z += heights[index];
		along.i = (real)cos(direction);
		along.j = (real)sin(direction);
		along.k = 0.0f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
				&from, &along, unit_index, &collision) &&
			collision.type == _collision_result_object && collision.object_index != NONE &&
			object_try_and_get_and_verify_type(collision.object_index, _object_mask_scenery | _object_mask_machine) &&
			!h2_bots_level_piece(collision.object_index))
		{
			long walked;

			for (walked = 0; walked < h2_bots_walked_count && h2_bots_walked[walked] != collision.object_index; walked++)
				;
			if (walked < h2_bots_walked_count || h2_bots_walked_count >= H2_BOTS_WALKED_MAXIMUM)
				return NONE;
			h2_bots_walked[h2_bots_walked_count++] = collision.object_index;
			return collision.object_index;
		}
	}
	return NONE;
}

boolean h2_bots_machine_open(long object_index)
{
	struct object_datum *object;
	struct machine_definition const *definition;

	if (!h2_rules_level() || !(object = object_try_and_get_and_verify_type(object_index, _object_mask_machine)))
		return FALSE;
	definition = machine_definition_get(object->definition_index);
	return !TEST_FLAG(definition->machine.flags, _machine_is_pathfinding_obstacle_bit) ||
		TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit);
}

/* ---------- sight */

unsigned long h2_bots_sight_flags(unsigned long flags)
{
	if (!h2_rules_level())
		return flags;
	return flags & ~FLAG(_collision_test_ignore_two_sided_surfaces_bit);
}

/* ---------- grenades */

/* the ticks from a bot's press of the throw to the grenade's making, in its
hand, where its arming time starts (measured on this engine: 3), and those
the bot aims for before it presses (mpbots.c: 3) */
#define H2_BOTS_THROW_TICKS 6

real h2_bots_grenade_lead(long projectile_definition_index, real ticks, real lead)
{
	struct projectile_definition const *definition;

	if (!h2_rules_level() || projectile_definition_index == NONE)
		return ticks;
	definition = projectile_definition_get(projectile_definition_index);
	if (definition->projectile.arming_time <= 0.0f)
		return ticks;
	return (definition->projectile.arming_time * TICKS_PER_SECOND + H2_BOTS_THROW_TICKS) * lead;
}
