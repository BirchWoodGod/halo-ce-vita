/*
LINE_OF_SIGHT.H

Whether a client's reported hit had a clear line to its target, as the host
decides it (network_damage.c, network.hit_line_of_sight): the geometry of the
decision, with no game in it. The host hands in the points its history has
the shooter at (the eye, the head, the gun of the vehicle seat they hold), the
target where the report has it (its bounding sphere), and a test of a segment
against the map, the engine's collision test, which a build without the engine stands in for
with walls of its own.

A shot is taken when any of the shooter's points has a clear line to any of
the target's points: its center, the impact, and the edges of its bounding
sphere and a little more. A point of the shooter's is also tried a little to
either side and above (the host's copy of a player is where the client's
says, within a tolerance). A projectile whose path bends (it homes in, or
falls) is also taken along a path of two segments through a point as far off
the straight line as it can bend over that distance. Surfaces the segment
test calls passable (glass, a surface the projectile goes through) are gone
through.

An explosion is taken when its epicenter has a clear line to the target's
center or the edges of its sphere, or a point its core reaches (as damage.c
spreads an explosion with a core: area_of_effect_cause_damage_to_object)
has one to its center. The shooter's own position plays no part: a grenade
that went around a corner hits what its explosion sees.

Every test is counted against a budget: one the budget runs out on is
taken (a report the host cannot decide stays dealt), as is a shot with no
point of the shooter's to try.

The shooter's points are the host's copy of them at the ticks of
line_of_sight_rewind_window: rewound to where the client fired from (the
report's stamp and the round trip the host measures for that client), not
spread over every tick up to now.

What the host does with a blocked one is line_of_sight_verdict's: by
default it only logs the hit it would have refused and deals it; with
network.hit_line_of_sight on, it refuses it.
*/

#ifndef __LINE_OF_SIGHT_H
#define __LINE_OF_SIGHT_H

/* ---------- constants */

/* how far (world units) beyond the target's bounding sphere a line to it
may pass, and how far to the side or above its point a shooter is tried */
#define LINE_OF_SIGHT_TARGET_TOLERANCE 0.1f
#define LINE_OF_SIGHT_SHOOTER_TOLERANCE 0.15f
/* the target's points: center, impact, four edges, top */
#define LINE_OF_SIGHT_TARGET_POINTS 7
/* passable surfaces gone through on one segment, at most */
#define LINE_OF_SIGHT_MAXIMUM_PASSES 4
/* the segment tests a decision makes at most */
#define LINE_OF_SIGHT_DEFAULT_BUDGET 256
/* the ticks of the host's either side of the one a shooter is rewound to,
beyond twice the round trip's jitter (a client's message lands in the tick
before or after the one its round trip says) */
#define LINE_OF_SIGHT_REWIND_SLACK_TICKS 1
/* a shot fired before the window's core (the ticks of its hit) is taken
from a tick only when its projectile, from there, lands within the core:
its fewest ticks to the target no less, and its most no more, than this
share of them (the projectile's own speeds as its tags have them, a tick of
which may come out a little apart) and these ticks either side */
#define LINE_OF_SIGHT_FLIGHT_SHARE 0.15f
#define LINE_OF_SIGHT_FLIGHT_SLACK_TICKS 2
/* the per-hit log lines (refused or logged) a window of the host's report
log may have, at most; the rest are counted in its summary */
#define LINE_OF_SIGHT_LOG_LINES_PER_WINDOW 5

/* what the host does with a report it judged (line_of_sight_verdict) */
enum line_of_sight_verdict
{
	/* a clear line, or one it could not decide: dealt */
	_line_of_sight_take,
	/* blocked, and the check only logs: dealt, and the hit logged */
	_line_of_sight_take_and_log,
	/* blocked, and the check is enforced: refused (and logged) */
	_line_of_sight_refuse,
};

/* ---------- structures */

struct line_of_sight_point
{
	float x, y, z;
};

/* what a segment test found: whether it hit, how far along (0 to 1), and
whether what it hit lets the projectile through */
struct line_of_sight_hit
{
	int hit;
	float t;
	int passable;
};

/* the segment from one point to the other against the map */
typedef void (*line_of_sight_test)(void *context, struct line_of_sight_point const *from,
	struct line_of_sight_point const *to, struct line_of_sight_hit *hit);

struct line_of_sight_target
{
	struct line_of_sight_point center;
	float radius;
	/* where the shot hit it, when has_impact */
	struct line_of_sight_point impact;
	int has_impact;
};

/* how a projectile's path bends: the radius it turns in at its fastest when
it homes in (0 for none), and its fall (world units a tick squared, 0 for
none) at its slowest speed (world units a tick) */
struct line_of_sight_bend
{
	float turn_radius;
	float gravity;
	float slowest_speed;
};

/* how a projectile flies, as projectiles.c moves it (world units a tick):
from its initial speed it slows at its deceleration (its speeds squared
over twice its air damage range's span) to its final speed, starting at
once or after deceleration_delay_ticks (its timer: its damage range's
lower bound over its initial speed), for maximum_ticks at most (its range at
its slowest, twice over for a path that bends, or its timer); none when
initial_speed is 0 */
struct line_of_sight_flight
{
	float initial_speed;
	float final_speed;
	float deceleration;
	float deceleration_delay_ticks;
	float maximum_ticks;
};

/* the per-hit lines logged in the current window (line_of_sight_log_allowed) */
struct line_of_sight_log_limit
{
	/* the window (tick / window ticks; -1 for none yet) and its lines */
	long window;
	int lines;
	/* lines held back past the limit, since the summary last took them */
	long held;
};

/* the host's ticks a shot's shooter is looked for at
(line_of_sight_rewind_window): center the one it is rewound to, from
core_first to last those of the round trip's jitter around it, and from
first to core_first those of the projectile's flight before it; empty when
last < first (none the host still keeps) */
struct line_of_sight_rewind
{
	long first;
	long core_first;
	long center;
	long last;
};

struct line_of_sight_query
{
	line_of_sight_test test;
	void *context;
	/* segment tests left (counted down) */
	int budget;
};

/* ---------- prototypes/LINE_OF_SIGHT.C */

/* whether the segment is clear: passable surfaces gone through, at most
LINE_OF_SIGHT_MAXIMUM_PASSES. Returns -1 when the budget has run out. */
int line_of_sight_segment_clear(struct line_of_sight_query *query, struct line_of_sight_point const *from,
	struct line_of_sight_point const *to);

/* where the host looks for a shooter (line_of_sight_rewind): the client
fired with the host's tick stamp the latest it had heard of, from its own
player, which it drives ahead of the host's copy; the host has its copy
there once the client's word of it comes, a round trip after the stamp (the
host measures it so: its tick when a client's input comes, less the stamp
the input carries). So the window is centered on stamp + round_trip (to the
nearest tick), and goes twice the jitter and LINE_OF_SIGHT_REWIND_SLACK_TICKS
either side of it, never before the stamp nor after now (a report that came
sooner than its round trip looks at now and back); then back for as long as
the projectile flew (flight_ticks), as it was fired before it hit. None of
it before oldest, the host's oldest tick it keeps the shooter at. */
void line_of_sight_rewind_window(long stamp, long now, float round_trip, float jitter, float flight_ticks,
	long oldest, struct line_of_sight_rewind *window);

/* the fewest and most ticks the projectile takes to fly the distance (world
units): at its speeds as projectiles.c changes them, its slowing started
as late as its timer has it or at once, its firer's speed (world units a
tick) carried with it or against it, LINE_OF_SIGHT_FLIGHT_SHARE apart. A
distance it does not cover within maximum_ticks has that for its most. */
void line_of_sight_flight_ticks(struct line_of_sight_flight const *flight, float distance, float carried_speed,
	float maximum_ticks, float *fewest, float *most);

/* whether a shot fired at the tick, its projectile taking from fewest to most
ticks to the target, landed within the window's core (core_first to last,
the ticks its hit was at) give or take LINE_OF_SIGHT_FLIGHT_SLACK_TICKS */
int line_of_sight_flight_lands(long tick, float fewest, float most, struct line_of_sight_rewind const *window);

/* the target's points as seen from the point: center, impact (when it has
one), and the edges of its sphere (with the tolerance) across the line to
it and above; returns how many */
int line_of_sight_target_points(struct line_of_sight_target const *target, struct line_of_sight_point const *from,
	struct line_of_sight_point points[LINE_OF_SIGHT_TARGET_POINTS]);

/* how far off the straight line a path that bends can be at its middle over
the distance: across (homing) and up (falling) */
void line_of_sight_bend_offsets(struct line_of_sight_bend const *bend, float distance, float *across, float *up);

/* whether a shot from any of the shooter's points had a clear line to the
target (bend NULL for a straight path). 1 for clear, 0 for blocked, -1 when
the budget ran out first or there are no points to try it from (taken). A
point tried a little to the side or above its own is tried only when the
line to it from its own is clear (not through a wall it stands by). */
int line_of_sight_shot(struct line_of_sight_query *query, struct line_of_sight_point const *starts, int start_count,
	struct line_of_sight_target const *target, struct line_of_sight_bend const *bend);

/* whether an explosion at the epicenter, with the core radius, had a clear
line to the target, as for line_of_sight_shot */
int line_of_sight_explosion(struct line_of_sight_query *query, struct line_of_sight_point const *epicenter,
	float core_radius, struct line_of_sight_target const *target);

/* what the host does with a report whose line came out as clear (1),
blocked (0) or undecided (-1), as line_of_sight_shot returns: enforce is
network.hit_line_of_sight (off by default: a blocked hit is only logged) */
enum line_of_sight_verdict line_of_sight_verdict(int clear, int enforce);

/* whether a hit's line may be logged at the tick: at most
LINE_OF_SIGHT_LOG_LINES_PER_WINDOW in each window of window_ticks, which
ends at the tick the summary is due (a tick from another window, a new
game's too, starts one); one held back is counted in held */
int line_of_sight_log_allowed(struct line_of_sight_log_limit *limit, long tick, long window_ticks);

/* whether the summary is due at the tick: a window's last tick, with hits
refused or logged since the last summary */
int line_of_sight_summary_due(long tick, long window_ticks, long refused_since, long logged_since);

#endif /* __LINE_OF_SIGHT_H */
