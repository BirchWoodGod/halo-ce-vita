/*
H2_AI_WALK.INC (included by h2_ai.c; Halo 2 levels only)

port: h2-build8, the AI's walk routes as the clean-room spec gives them
(spec h2/ai-movement.md, round 5; the table of rules and evidence:
work/h2-build8/impl.md, local). Before this round an actor on foot walked
this engine's own paths over the converted collision surfaces; Halo 2's own
pathfinding mesh (rt_nav: each structure BSP's sectors, links and vertices)
was used only for routes with a jump or a hoist, stuck actors and charges.

- ROUTES (HALO_H2_WALK_ROUTES, AM-R1..R6): every move on foot - a command
  script's go-to and the actor's own destination - over Halo 2's sectors. A
  destination whose straight line crosses no mesh boundary: walked straight
  at, no points (AM-R2). Otherwise the sectors' A* corridor (nav_path_search,
  the same search and foot rules as before) string-pulled into corner
  points, each pushed out from its mesh corner by the walker's capsule
  radius + 0.06 s x its walking speed (AM-R3, the formula INFERRED by the
  spec), at most three points plus the destination kept and the plan made
  again when they are used (AM-R2); straight legs, no smoothing (AM-R4).
  A route with a jump or a hoist is still the route-with-hops driver's.
- STEER (HALO_H2_WALK_STEER, AM-R8/R10): a point is left for the next within
  0.1 wu (=0: 0.5 wu, as the routes before; dev builds 0.15 passed the points at 0.15-0.2,
  the spec median 0.07-0.08); an actor at rest sent along a
  first leg more than 90 degrees off its facing turns on the spot at 6 degrees
  a tick first (the 90 is INFERRED: "a point behind it"), then walks. The
  body's turn while moving is the biped's own moving turning speed (Halo 2's
  0x1EC, h2_biped.c), as before.
- ARRIVE (HALO_H2_WALK_ARRIVE, AM-R12/R13): a go-to on foot ordered within
  0.2 wu of its point is done at once; walking, it stops at 0.13 wu, the
  measured rest distance (this engine's biped does not slide on), level
  distance; the 0.6 wu tolerance and the 0.25 wu stand-in of the 01a fix go; this engine's destination tolerance (0.5) is
  0.2 for an actor on foot (h2_ai_destination_tolerance, actors.c).
- FRAMES (HALO_H2_WALK_FRAMES, AM-R15/R16b): a go-to's point on a machine
  (a lift's deck, the tram's floor - a point in a reference frame) is
  followed where the machine has it now, every tick; the route runs over the
  mesh to the mesh's edge nearest the point, then straight onto the
  machine; an actor standing on a machine walks straight at a point on it
  (the tram carries him, his walk is his own).

Round 6 answers (answers.md "Round 6", ai-movement.md section 8), folded in:
- AM-R19: a straight line and the walk's A* cross an open link (far side -1) through the joining links its
  type-0 hint chain names (hint words: type, next, link), and step over 0x800 lips; only 0x1 sectors are entered
  (0x2018 - 05a's landing-zone ridge - is not walkable). Guns' zapper line is clear now. The player's play-harness
  route uses the same joins.
- SPEED (HALO_H2_WALK_SPEED, AM-R11 / R6-2): the move animation's own speed at one frame an update - a marine walking
  0.592, the table by animation (h2_ai_spec.inc), the walk's throttle full; the push-out uses the speed of the move
  about to start; turn on the spot past 25 degrees (combat too); the Elite stops at 0.30; an actor blocked within 0.6
  of its end for a second is there.
- A machine's point: off a machine at the mesh's nearest edge when the point is elsewhere; a point on a moving
  machine is arrived at where the walk stopped.

Audit fixes (work/review-fable/h2-build8-review.md):
- H-1: a command script's walk blocked within 0.6 of its point gives the move back, and the go-to ends there (B.1's
  0.6; INFERRED - what retail does with an occupied point was not measured; spec question asked).
- M-1: the walks are cleared on a checkpoint revert. M-2: WALK_SPEED by default only the marine's walk (0.592, the
  proven rule); HALO_H2_WALK_SPEED=1 every stance by the R6-2 table (tests). M-3: a line ending outside the goal's
  sector is not clear. M-5: the foot routes' search budget, failed plans retried after 15, 30, 60, 120, 240 ticks.
- h2-build9, AM-R17 (answers.md R7-2): routes are planned through doors whatever their state; a walk whose next leg
  meets a door machine not fully open stops about 0.5 wu short of it, keeps its route and waits with no time limit, and
  sets off with a fresh plan ~15 updates after the door reads 1. The old "three stalls: this engine's move for 3 s" is
  gone (a stall re-plans). HALO_H2_WALK_DOORS=0: as before.
- INFERRED stand-ins: blocked within 0.6 = there; lips up to 0.2; the join gap 0.05; push-out speed 1.0 for other
  characters; stop 0.2 for Grunts and Marines; the hint layout (one chain of three).

HALO_H2_BUILD8=0 turns this round's rules off together (each switch =1 still
turns its own on). HALO_H2_WALK_TRACE=<file>: every actor on foot each tick
(T rows) and each plan (P rows); HALO_H2_WALK_LOG=1: the plans in the log.
*/

#include "units/biped_definitions.h"
#include "devices/device_definitions.h"

static long walk_door_ahead(struct object_datum *unit, long unit_index, real_point3d const *at, real_point3d const *target, real reach);

static short nav_ring(struct rt_nav const *n, long sector, long *links, short room);
static void nav_link_ends(struct rt_nav const *n, long sector, long link, real_point3d *a, real_point3d *b);
static boolean actor_path_settings(long actor_index, struct rt_path_settings *settings);
static long nav_grid_cell(float value, float origin, float inverse, long size);
static __inline__ boolean nav_locate_try(struct rt_nav const *n, long k, real_point3d const *point, real *dz);

enum
{
	WALK_KEEP = 3,          /* (AM-R2: three planned points plus the destination) */
	WALK_POINTS = WALK_KEEP + 3,   /* (a machine's edge, 3 corners, the mesh end of a point on a machine, the point) */
	WALK_CORNERS = 32,
	WALK_PORTALS = 258,
};

struct rt_walk
{
	long actor_index;
	real_point3d goal;      /* (the destination the plan is for) */
	real_point3d points[WALK_POINTS];
	short count, index;
	boolean truncated;      /* (more corners than kept: planned again when they are used) */
	boolean planned, turning, straight, framed;
	long plan_time, episode_time, last_tick;
	real speed;             /* (its walking speed, a running mean, wu/s) */
	real magnitude;         /* (its throttle's size, this engine's last) */
	real_point3d progress_at;
	long progress_time;
	short stalls;
	long yield_until;       /* (this engine's own moves until: a route that did not get it on) */
	long at_end;            /* (the last tick it stood stopped at its end) */
	long near_end;          /* (the last time it was found blocked within 0.6 of its end: there - INFERRED, audit section 2) */
	short plan_failures;    /* (plans failed in a row for this goal: the retry backs off) */
	boolean door_held;      /* (AM-R17: waiting at a door not fully open) */
	long door;              /* (that door machine) */
	long door_open_at;      /* (the first update it read fully open, 0 not yet) */
};

static struct
{
	int read;
	int routes, steer, arrive, frames, speed, log, doors;
	FILE *trace;
} walk_sw;

static int walk_env(char const *name, int fallback)
{
	char const *value = getenv(name);

	return value && *value ? atoi(value) != 0 : fallback;
}

/* (the trace a host file, as h2_state_trace.c's: not the Xbox drive's memory files) */
#pragma push_macro("fopen")
#undef fopen
static FILE *walk_host_fopen(char const *path, char const *mode)
{
	return fopen(path, mode);
}
#pragma pop_macro("fopen")

static void walk_switches(void)
{
	char const *round, *trace;
	int on;

	if (walk_sw.read)
		return;
	walk_sw.read = 1;
	round = getenv("HALO_H2_BUILD8");
	on = !(round && *round && !atoi(round));
	walk_sw.routes = walk_env("HALO_H2_WALK_ROUTES", on);
	walk_sw.steer = walk_env("HALO_H2_WALK_STEER", on);
	walk_sw.arrive = walk_env("HALO_H2_WALK_ARRIVE", on);
	walk_sw.frames = walk_env("HALO_H2_WALK_FRAMES", on);
	/* (audit M-2: by default only the proven rule - the marine's walk, 0.592; HALO_H2_WALK_SPEED=1 every stance by the
	R6-2 table (tests only: not traced against retail per animation); =0 none) */
	{
		char const *speed = getenv("HALO_H2_WALK_SPEED");

		walk_sw.speed = speed && *speed ? (atoi(speed) ? 2 : 0) : (on ? 1 : 0);
	}
	walk_sw.log = walk_env("HALO_H2_WALK_LOG", 0);
	/* (h2-build9, AM-R17 / answers.md R7-2) */
	walk_sw.doors = walk_env("HALO_H2_WALK_DOORS", on);
	trace = getenv("HALO_H2_WALK_TRACE");
	if (trace && *trace && (walk_sw.trace = walk_host_fopen(trace, "w")) != NULL)
		fprintf(walk_sw.trace, "# h2-build8 walk trace: T,tick,actor,char,x,y,z,yaw,speed,driving,turning,index,count,tx,ty,gx,gy,scripted\n"
			"# P,tick,actor,char,sx,sy,gx,gy,kind,truncated,count,x,y,...\n");
	platform_log("h2 walk (h2-build8): routes %d steer %d arrive %d frames %d speed %d", walk_sw.routes, walk_sw.steer, walk_sw.arrive, walk_sw.frames,
		walk_sw.speed);
}

/* (cs_go_to_step) a switch: 0 routes, 1 steer, 2 arrive, 3 frames, 4 speed (the marine walk), 5 speed for every stance */
static int walk_switch_on(int which)
{
	walk_switches();
	return which == 0 ? walk_sw.routes : which == 1 ? walk_sw.steer : which == 2 ? walk_sw.arrive : which == 3 ? walk_sw.frames :
		which == 4 ? walk_sw.speed != 0 : walk_sw.speed == 2;
}

/* (cs_go_to_step) a go-to its actor walks: on foot, not a flier's, not cs_go_by's (passed, 1.5 wu), not a
driver's, not a charging Hunter's */
static boolean walk_on_foot_go_to(struct rt_command_script const *c, char const *name)
{
	struct actor_datum *actor;

	if (!c || !strncmp(name, "cs_fly", 6) || !strcmp(name, "cs_go_by") || !actor_alive(c->actor_index))
		return FALSE;
	actor = actor_get(c->actor_index);
	return actor->meta.unit_index != NONE && object_try_and_get(actor->meta.unit_index) &&
		object_get(actor->meta.unit_index)->object.parent_object_index == NONE && !actor->state.flying &&
		actor->state.action != _actor_action_charge;
}

static char const *walk_name(long unit_index);

/* (cs_go_to_step, HALO_H2_WALK_LOG=1) a go-to's start and end */
static void walk_log_go_to(struct rt_command_script const *c, char const *name, char const *what, real_point3d const *point, real_point3d const *origin)
{
	walk_switches();
	if (!walk_sw.log || !c)
		return;
	platform_log("h2 walk: tick %ld actor %lx %s %s %s point %.2f %.2f %.2f from %.2f %.2f %.2f (level %.3f wu)%s", (long)game_time_get(),
		(unsigned long)c->actor_index, actor_alive(c->actor_index) ? walk_name(actor_get(c->actor_index)->meta.unit_index) : "-", name, what,
		point->x, point->y, point->z, origin->x, origin->y, origin->z, (real)sqrt((point->x - origin->x) * (point->x - origin->x) +
		(point->y - origin->y) * (point->y - origin->y)), c->move_framed ? " (a machine's point)" : "");
}

static char const *walk_name(long unit_index)
{
	char const *name = unit_index != NONE && object_try_and_get(unit_index) ? tag_get_name(object_get(unit_index)->definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "";
}

static struct rt_walk *walk_of(long actor_index, boolean make)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	struct rt_walk *w;

	if (absolute < 0 || absolute >= RT_MAXIMUM_ACTORS)
		return NULL;
	w = rt.walks[absolute];
	if (!w && make)
		w = rt.walks[absolute] = calloc(1, sizeof(struct rt_walk));
	if (w && w->actor_index != actor_index)
	{
		if (!make)
			return NULL;
		memset(w, 0, sizeof(*w));
		w->actor_index = actor_index;
	}
	return w;
}

/* (cs_go_to_step, the glide and the failure) whether the walk drives the actor now */
static boolean walk_driving(long actor_index)
{
	struct rt_walk *w = walk_of(actor_index, FALSE);

	return w && w->planned && w->last_tick >= game_time_get() - 1 && w->yield_until <= game_time_get();
}

/* (cs_go_to_step) the walk stopped at its end last tick: a point on a moving machine is judged where the walk saw it
(the tram moves on between the script's test and the walk's - 01a: Johnson stood 0.11 from his tram point by the walk,
0.14-0.15 by the script's test, for 300 ticks) */
static boolean walk_stopped_at_end(long actor_index)
{
	struct rt_walk *w = walk_of(actor_index, FALSE);

	return w && w->planned && w->at_end >= game_time_get() - 1;
}

/* (cs_go_to_step, audit H-1) the walk found its actor blocked within 0.6 of its end in the last 3 s - INFERRED stand-in
(retail with an occupied point: not measured; spec question) */
static boolean walk_blocked_near_end(long actor_index)
{
	struct rt_walk *w = walk_of(actor_index, FALSE);

	return w && w->near_end && game_time_get() - w->near_end >= 0 && game_time_get() - w->near_end < 90;
}

/* (actors.c actor_destination_tolerance, HALO2 hook) an actor on foot of a Halo 2 level: 0.2 wu (AM-R12/R13) */
real h2_ai_destination_tolerance(long actor_index, real tolerance)
{
	struct actor_datum *actor;

	if (!rt.loaded)
		return tolerance;
	walk_switches();
	if (!walk_sw.arrive)
		return tolerance;
	actor = actor_get(actor_index);
	if (actor->input.vehicle_index != NONE || actor->state.flying || actor->state.action == _actor_action_vehicle || tolerance > 0.5f)
		return tolerance;
	/* (R6-4: actors rest where they stop - the Elite at 0.30, the others ~0.2; one the walk found blocked within 0.6 of
	its end: 0.6) */
	{
		struct rt_walk *w = walk_of(actor_index, FALSE);

		if (w && w->near_end && game_time_get() - w->near_end >= 0 && game_time_get() - w->near_end < 90)
			return 0.6f;
	}
	return spec_stop_distance(actor_index);
}

static real walk_triarea2(real_point3d const *a, real_point3d const *b, real_point3d const *c)
{
	real ax = b->x - a->x, ay = b->y - a->y, bx = c->x - a->x, by = c->y - a->y;

	return bx * ay - ax * by;
}

/* a sector's winding: TRUE counter-clockwise (seen from above) */
static boolean walk_sector_ccw(struct rt_nav const *n, long sector)
{
	long ring[64];
	short count = nav_ring(n, sector, ring, 64), q;
	real area = 0.0f;

	for (q = 0; q < count; q++)
	{
		real_point3d a, e;

		nav_link_ends(n, sector, ring[q], &a, &e);
		area += a.x * e.y - e.x * a.y;
	}
	return area > 0.0f;
}

/* (the last line found blocked: where, for the log) */
static struct { long sector, link, other; unsigned short sector_flags, link_flags; real x, y; short steps; } walk_block;

/* AM-R2: does the straight line from one point (in sector s) to another (in g) stay on the mesh - cross no link
without a walkable sector on its other side? */
static boolean walk_line_clear(struct rt_nav const *n, long s, real_point3d const *from, long g, real_point3d const *to)
{
	long sector = s;
	real t_in = 0.0f, dx = to->x - from->x, dy = to->y - from->y;
	short guard;

	for (guard = 0; guard < 512; guard++)
	{
		long ring[64], exit_link = NONE, other;
		short count, q;
		real best = 2.0f;
		struct rt_nav_link const *l;

		if (sector == g)
			return TRUE;
		count = nav_ring(n, sector, ring, 64);
		for (q = 0; q < count; q++)
		{
			real_point3d a, e;
			real ex, ey, den, t, u;

			nav_link_ends(n, sector, ring[q], &a, &e);
			ex = e.x - a.x, ey = e.y - a.y;
			den = dx * ey - dy * ex;
			if (fabsf(den) < 1e-9f)
				continue;
			t = ((a.x - from->x) * ey - (a.y - from->y) * ex) / den;
			u = ((a.x - from->x) * dy - (a.y - from->y) * dx) / den;
			if (u < -1e-4f || u > 1.0f + 1e-4f || t <= t_in + 1e-5f)
				continue;
			if (t < best)
				best = t, exit_link = ring[q];
		}
		/* (the line ends in this sector's polygon: clear only when that is the goal's sector - a goal on a floor above
		this one, or a numerical miss, is the A*'s (audit M-3)) */
		if (exit_link == NONE || best >= 1.0f)
		{
			real dz;

			/* (layers overlap in plan - a second layer's sector over the structure's -: this sector holds the end at its
			height too, within half a wu) */
			return sector == g || (nav_locate_try(n, sector, to, &dz) && dz < 0.5f) ||
				(g >= 0 && g < n->sector_count && fabsf(n->bounds[6 * sector + 4] - n->bounds[6 * g + 4]) < 0.5f &&
				fabsf(n->bounds[6 * sector + 5] - n->bounds[6 * g + 5]) < 0.5f);
		}
		l = &n->links[exit_link];
		other = l->left == sector ? l->right : l->left;
		/* (AM-R19, answers.md R6-1: an open link whose intersection hints name joining links - the structure floor's
		edge along a second layer's lip - continues in the joining link's other sector where the line crosses it:
		01a, Guns' zapper line 10953 -> 706 -> 6942 ...) */
		if (other >= n->sector_count && l->hint >= 0 && l->hint < n->hint_count)
		{
			short h = l->hint, guard = 0;
			real_point3d cross;
			long beyond = NONE;
			real best_gap = 0.05f;   /* (the joining link within 0.05 of the crossing: INFERRED) */

			cross.x = from->x + best * dx, cross.y = from->y + best * dy;
			while (h >= 0 && h < n->hint_count && guard++ < 16)
			{
				long join = n->hint_link[h];

				if (n->hint_type[h] == 0 && join >= 0 && join < n->link_count)
				{
					struct rt_nav_link const *j = &n->links[join];
					long side = j->left == sector ? j->right : j->right == sector ? j->left : NONE;
					real_point3d a, e;
					real ex, ey, len2, u, gx, gy, gap;

					nav_link_ends(n, sector, join, &a, &e);
					ex = e.x - a.x, ey = e.y - a.y, len2 = ex * ex + ey * ey;
					u = len2 > 1e-9f ? ((cross.x - a.x) * ex + (cross.y - a.y) * ey) / len2 : 0.0f;
					u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
					gx = a.x + u * ex - cross.x, gy = a.y + u * ey - cross.y, gap = (real)sqrt(gx * gx + gy * gy);
					if (side != NONE && side < n->sector_count && (n->sector_flags[side] & 1) && gap < best_gap)
						best_gap = gap, beyond = side;
				}
				h = n->hint_next[h];
			}
			if (beyond != NONE)
			{
				sector = beyond;
				t_in = best;
				continue;
			}
		}
		/* (AM-R19: a vertical lip between layer pieces - 0x800, ~0.1 high, no area in plan - is stepped over; a face
		higher than 0.2 is not a lip - the 0.2 INFERRED) */
		if (other < n->sector_count && !(n->sector_flags[other] & 1) && (n->sector_flags[other] & 0x800) &&
			n->bounds[6 * other + 5] - n->bounds[6 * other + 4] <= 0.2f)
		{
			sector = other;
			t_in = best;
			continue;
		}
		if (other >= n->sector_count || !(n->sector_flags[other] & 1))
		{
			walk_block.sector = sector, walk_block.link = exit_link, walk_block.other = other < n->sector_count ? other : NONE;
			walk_block.sector_flags = other < n->sector_count ? n->sector_flags[other] : 0, walk_block.link_flags = l->flags;
			walk_block.x = from->x + best * dx, walk_block.y = from->y + best * dy, walk_block.steps = guard;
			return FALSE;
		}
		sector = other;
		t_in = best;
	}
	return FALSE;
}

/* a point off the mesh (on a machine): the nearest point of a walkable sector's edge within 3 wu, a little inside
it, and the sector (FALSE: none) */
static boolean walk_nearest_on_mesh(struct rt_nav const *n, real_point3d const *p, real_point3d *out, long *sector_out)
{
	long x0, x1, y0, y1, x, y;
	real best = 9.0f;
	long chosen = NONE;
	real_point3d chosen_point = *p;

	if (!n->grid_first)
		return FALSE;
	x0 = nav_grid_cell(p->x - 3.0f, n->grid_x0, n->grid_inverse, n->grid_w), x1 = nav_grid_cell(p->x + 3.0f, n->grid_x0, n->grid_inverse, n->grid_w);
	y0 = nav_grid_cell(p->y - 3.0f, n->grid_y0, n->grid_inverse, n->grid_h), y1 = nav_grid_cell(p->y + 3.0f, n->grid_y0, n->grid_inverse, n->grid_h);
	for (y = y0; y <= y1; y++)
	{
		for (x = x0; x <= x1; x++)
		{
			long cell = y * n->grid_w + x, item;

			for (item = n->grid_first[cell]; item < n->grid_first[cell + 1]; item++)
			{
				long k = n->grid_items[item], ring[64];
				short count, q;

				if (!(n->sector_flags[k] & 1))
					continue;
				count = nav_ring(n, k, ring, 64);
				for (q = 0; q < count; q++)
				{
					real_point3d a, e, c;
					real ex, ey, length, u, d;

					nav_link_ends(n, k, ring[q], &a, &e);
					ex = e.x - a.x, ey = e.y - a.y;
					length = ex * ex + ey * ey;
					u = length > 1e-9f ? ((p->x - a.x) * ex + (p->y - a.y) * ey) / length : 0.0f;
					u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
					c.x = a.x + u * ex, c.y = a.y + u * ey, c.z = a.z + u * (e.z - a.z);
					if (fabsf(c.z - p->z) > 1.5f)
						continue;
					d = (c.x - p->x) * (c.x - p->x) + (c.y - p->y) * (c.y - p->y);
					if (d < best)
					{
						real_point3d center;
						float const *box = &n->bounds[6 * k];
						real cx, cy, cl;

						center.x = 0.5f * (box[0] + box[2]), center.y = 0.5f * (box[1] + box[3]);
						cx = center.x - c.x, cy = center.y - c.y, cl = (real)sqrt(cx * cx + cy * cy);
						if (cl > 0.001f)
							c.x += 0.05f * cx / cl, c.y += 0.05f * cy / cl;
						best = d, chosen = k, chosen_point = c;
					}
				}
			}
		}
	}
	if (chosen == NONE)
		return FALSE;
	*out = chosen_point;
	*sector_out = chosen;
	return TRUE;
}

/* the machine under a point (a lift's deck, the tram's floor): its object, NONE none */
static long walk_machine_under(long unit_index, real_point3d const *at)
{
	real_point3d from = *at;
	real_vector3d down = { 0.0f, 0.0f, -0.8f };
	struct collision_result collision;

	from.z += 0.3f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit), &from, &down, unit_index, &collision) &&
		collision.object_index != NONE && object_try_and_get(collision.object_index) &&
		object_get(collision.object_index)->object.type == _object_type_machine)
	{
		return collision.object_index;
	}
	return NONE;
}

static void walk_trace_plan(long actor_index, struct actor_datum *actor, struct rt_walk *w, real_point3d const *from, char const *kind)
{
	short q;

	if (walk_sw.trace)
	{
		fprintf(walk_sw.trace, "P,%ld,%ld,%s,%.4f,%.4f,%.4f,%.4f,%s,%d,%d", (long)game_time_get(), (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index),
			walk_name(actor->meta.unit_index), from->x, from->y, w->goal.x, w->goal.y, kind, (int)w->truncated, (int)w->count);
		for (q = 0; q < w->count; q++)
			fprintf(walk_sw.trace, ",%.4f,%.4f", w->points[q].x, w->points[q].y);
		fputc('\n', walk_sw.trace);
	}
	if (walk_sw.log)
	{
		char line[512];
		int at = 0;

		for (q = 0; q < w->count && at < (int)sizeof(line) - 32; q++)
			at += snprintf(line + at, sizeof(line) - (size_t)at, " %.2f,%.2f", w->points[q].x, w->points[q].y);
		platform_log("h2 walk: tick %ld actor %lx %s from %.2f %.2f %.2f %s%s:%s", (long)game_time_get(), (unsigned long)actor_index,
			walk_name(actor->meta.unit_index), from->x, from->y, from->z, kind, w->truncated ? " (more)" : "", line);
	}
}

/* AM-R2/R3: the plan from a point to the walk's goal: TRUE made (FALSE: none - no mesh route, a route with a
hop, or no search left this tick - this engine's own move instead) */
static boolean walk_plan(long actor_index, struct actor_datum *actor, struct object_datum *unit, struct rt_nav *n, struct rt_walk *w,
	real_point3d const *at)
{
	long s, g;
	real_point3d end = w->goal, off_machine;
	boolean off_goal = FALSE;
	real radius, push;

	w->count = 0, w->index = 0, w->truncated = FALSE, w->straight = FALSE;
	w->plan_time = game_time_get();
	/* (on a machine, its point on the same machine: straight at it, AM-R16b. On a machine, the point elsewhere - off the
	lift at its top to the tram, AM-R15 -: off it at the mesh's nearest edge first, then over the mesh) */
	{
		long under = walk_machine_under(actor->meta.unit_index, at);

		if (under != NONE && w->framed && walk_machine_under(actor->meta.unit_index, &w->goal) == under)
		{
			w->points[w->count++] = w->goal;
			w->straight = TRUE;
			walk_trace_plan(actor_index, actor, w, at, "machine");
			return TRUE;
		}
		if (under != NONE && walk_nearest_on_mesh(n, at, &off_machine, &s))
		{
			w->points[w->count++] = off_machine;
			at = &off_machine;
		}
	}
	s = nav_locate(n, at);
	g = nav_locate(n, &w->goal);
	if (s == NONE)
	{
		/* (off the mesh - a machine's deck, a ledge the sectors do not cover -: straight, as before) */
		if (!w->framed)
			return FALSE;
		w->points[w->count++] = w->goal;
		w->straight = TRUE;
		walk_trace_plan(actor_index, actor, w, at, "offmesh");
		return TRUE;
	}
	if (g == NONE)
	{
		/* (AM-R15: a point off the mesh - on a machine -: over the mesh to its nearest edge, then onto it) */
		if (!w->framed || !walk_nearest_on_mesh(n, &w->goal, &end, &g))
			return FALSE;
		off_goal = TRUE;
	}
	if (walk_line_clear(n, s, at, g, &end))
	{
		if (off_goal)
			w->points[w->count++] = end;
		w->points[w->count++] = w->goal;
		walk_trace_plan(actor_index, actor, w, at, "clear");
		return TRUE;
	}
	if (walk_sw.log)
		platform_log("h2 walk: line from sector %ld to %ld blocked at %.2f %.2f after %d sectors: sector %ld's link %ld (flags %04x), other side %ld (flags %04x)",
			s, g, walk_block.x, walk_block.y, (int)walk_block.steps, walk_block.sector, walk_block.link, (unsigned)walk_block.link_flags, walk_block.other,
			(unsigned)walk_block.sector_flags);
	/* (the corridor: the sectors' A*, the foot route's rules and search budget) */
	if (rt.foot_search_tick != game_time_get())
	{
		rt.foot_search_tick = game_time_get();
		rt.foot_searches_this_tick = 0;
	}
	/* (audit M-5: the foot routes' own budget - 4 searches a tick on the desktop, 1 of at most 96 sectors on the Vita
	tier (foot_route_search)) */
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	if (rt.foot_searches_this_tick >= 1)
		return FALSE;
#else
	if (rt.foot_searches_this_tick >= (HALO_ENV_ONCE("HALO_H2_ROUTE_TIGHT") ? 1 : 4))
		return FALSE;
#endif
	rt.foot_searches_this_tick++;
	{
		real_point3d scratch[RT_ROUTE_POINTS];
		real_point3d left[WALK_PORTALS], right[WALK_PORTALS], corners[WALK_CORNERS];
		unsigned char corner_side[WALK_CORNERS];
		short count, portal_count = 0, corner_count = 0, q, kept;
		long current = s;

		n->use_hops = TRUE;
		n->filter_hops = actor_path_settings(actor_index, &n->settings);
		n->foot_rules_old = getenv("HALO_H2_FOOT_RULES_OLD") != NULL;
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
		n->search_limit = 96;
#else
		n->search_limit = HALO_ENV_ONCE("HALO_H2_ROUTE_TIGHT") ? 96 : 0;
#endif
		n->walk_joins = TRUE;
		count = nav_path(n, at, &end, 1.0f, scratch, RT_ROUTE_POINTS);
		n->walk_joins = FALSE;
		n->search_limit = 0;
		n->use_hops = FALSE;
		n->filter_hops = FALSE;
		if (count <= 0 || n->walk_crossed_count <= 0 || n->walk_start != s || n->walk_goal != g)
		{
			/* (a machine's point with no corridor to the mesh's edge nearest it - the edge's sector is a lift's
			threshold the foot rules do not enter -: straight to the edge and onto the machine, as AM-R15's walk is; else
			none) */
			if (!off_goal)
				return FALSE;
			w->points[w->count++] = end;
			w->points[w->count++] = w->goal;
			walk_trace_plan(actor_index, actor, w, at, "edge");
			return TRUE;
		}
		left[portal_count] = *at, right[portal_count] = *at, portal_count++;
		for (q = n->walk_crossed_count - 1; q >= 0 && portal_count < WALK_PORTALS - 1; q--)
		{
			long link = n->walk_crossed[q];
			struct rt_nav_link const *l;
			real_point3d a, e;

			/* (a jump or a hoist on the way: the route-with-hops driver's) */
			if (link <= -2)
				return FALSE;
			l = &n->links[link];
			nav_link_ends(n, current, link, &a, &e);
			if (walk_sector_ccw(n, current))
				left[portal_count] = e, right[portal_count] = a;
			else
				left[portal_count] = a, right[portal_count] = e;
			portal_count++;
			current = l->left == current ? l->right : l->left;
			if (current >= n->sector_count)
				return FALSE;
		}
		left[portal_count] = end, right[portal_count] = end, portal_count++;
		/* (the string pulled through the portals: the simple stupid funnel) */
		{
			real_point3d apex = left[0], portal_left = left[0], portal_right = right[0];
			short apex_index = 0, left_index = 0, right_index = 0, i;

			for (i = 1; i < portal_count && corner_count < WALK_CORNERS - 1; i++)
			{
				real_point3d const *pl = &left[i], *pr = &right[i];

				if (walk_triarea2(&apex, &portal_right, pr) <= 0.0f)
				{
					if ((apex.x == portal_right.x && apex.y == portal_right.y) || walk_triarea2(&apex, &portal_left, pr) > 0.0f)
						portal_right = *pr, right_index = i;
					else
					{
						corners[corner_count] = portal_left, corner_side[corner_count++] = 1;
						apex = portal_left, apex_index = left_index;
						portal_left = portal_right = apex, left_index = right_index = apex_index;
						i = apex_index;
						continue;
					}
				}
				if (walk_triarea2(&apex, &portal_left, pl) >= 0.0f)
				{
					if ((apex.x == portal_left.x && apex.y == portal_left.y) || walk_triarea2(&apex, &portal_right, pl) < 0.0f)
						portal_left = *pl, left_index = i;
					else
					{
						corners[corner_count] = portal_right, corner_side[corner_count++] = 2;
						apex = portal_right, apex_index = right_index;
						portal_left = portal_right = apex, left_index = right_index = apex_index;
						i = apex_index;
						continue;
					}
				}
			}
		}
		/* (the same corner twice in a row - a join's zero-length portals -: once) */
		{
			short from_q, to_q = 0;

			for (from_q = 0; from_q < corner_count; from_q++)
			{
				if (to_q > 0 && fabsf(corners[from_q].x - corners[to_q - 1].x) < 0.01f && fabsf(corners[from_q].y - corners[to_q - 1].y) < 0.01f)
					continue;
				corners[to_q] = corners[from_q], corner_side[to_q] = corner_side[from_q], to_q++;
			}
			corner_count = to_q;
		}
		/* (a corner on the end itself - the last portal's - is the end) */
		while (corner_count > 0 && fabsf(corners[corner_count - 1].x - end.x) < 0.01f && fabsf(corners[corner_count - 1].y - end.y) < 0.01f)
			corner_count--;
		/* (AM-R3: each corner pushed out from the mesh's corner by radius + 0.06 s x speed, along its bend's outside) */
		radius = 0.12f;
		if (unit->object.type == _object_type_biped)
			radius = biped_definition_get(unit->definition_index)->biped.collision_radius;
		if (!(radius > 0.01f && radius < 1.0f))
			radius = 0.12f;
		/* (R6-4: the speed of the move about to start - at rest, its stance's move animation's; walking, its own) */
		{
			real_vector3d const *v = &unit->object.translational_velocity;
			real now_speed = (real)sqrt(v->i * v->i + v->j * v->j) * TICKS_PER_SECOND;

			push = radius + 0.06f * (now_speed > 0.2f && w->speed > 0.1f ? w->speed : spec_move_speed_ahead(actor_index, actor->meta.unit_index));
		}
		kept = corner_count < WALK_KEEP ? corner_count : WALK_KEEP;
		for (q = 0; q < kept; q++)
		{
			real_point3d const *previous = q > 0 ? &corners[q - 1] : at;
			real_point3d const *next = q + 1 < corner_count ? &corners[q + 1] : &end;
			real ux = corners[q].x - previous->x, uy = corners[q].y - previous->y, wx = next->x - corners[q].x, wy = next->y - corners[q].y;
			real ul = (real)sqrt(ux * ux + uy * uy), wl = (real)sqrt(wx * wx + wy * wy), dx, dy, dl;
			real_point3d p;
			short tries;

			if (ul < 1e-4f || wl < 1e-4f)
			{
				w->points[w->count++] = corners[q];
				continue;
			}
			ux /= ul, uy /= ul, wx /= wl, wy /= wl;
			dx = ux - wx, dy = uy - wy;
			dl = (real)sqrt(dx * dx + dy * dy);
			/* (out to the walk's right of a corner on its left, and the other way) */
			if (dl < 0.05f)
				dx = corner_side[q] == 1 ? uy : -uy, dy = corner_side[q] == 1 ? -ux : ux, dl = 1.0f;
			dx /= dl, dy /= dl;
			if ((corner_side[q] == 1 && dx * uy - dy * ux < 0.0f) || (corner_side[q] == 2 && dx * uy - dy * ux > 0.0f))
				dx = -dx, dy = -dy;
			for (tries = 0; tries < 3; tries++)
			{
				real d = push * (tries == 0 ? 1.0f : tries == 1 ? 0.5f : 0.1f);

				p = corners[q];
				p.x += d * dx, p.y += d * dy;
				if (nav_locate(n, &p) != NONE)
					break;
			}
			w->points[w->count++] = p;
		}
		w->truncated = corner_count > kept;
		if (!w->truncated)
		{
			if (off_goal)
				w->points[w->count++] = end;
			w->points[w->count++] = w->goal;
		}
		else
			w->points[w->count++] = w->goal;
		{
			char kind[48];

			snprintf(kind, sizeof(kind), "corridor/r%.3f/push%.3f", radius, push);
			walk_trace_plan(actor_index, actor, w, at, kind);
		}
	}
	return w->count > 0;
}

/* (h2_ai_actor_output) the walk of an actor on foot: TRUE when it set the actor's throttle (and facing) this tick */
static boolean walk_drive(long actor_index, struct actor_datum *actor, struct object_datum *unit)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), now = game_time_get();
	struct rt_command_script *c;
	struct rt_nav *n;
	struct rt_walk *w;
	real_point3d at, goal, target;
	real_vector3d const *v = &unit->object.translational_velocity;
	real speed = (real)sqrt(v->i * v->i + v->j * v->j);
	boolean scripted = FALSE, framed = FALSE, new_episode = FALSE;
	real dx, dy, length, ce_size;

	walk_switches();
	if (!walk_sw.routes || absolute < 0 || absolute >= RT_MAXIMUM_ACTORS || actor->state.flying || actor->meta.swarm ||
		unit->object.type != _object_type_biped || unit->object.parent_object_index != NONE ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		return FALSE;
	}
	n = global_structure_bsp_index >= 0 && global_structure_bsp_index < RT_MAXIMUM_FRAME_BSPS ? rt.nav[global_structure_bsp_index] : NULL;
	if (!n)
		return FALSE;
	at = unit->object.position;
	c = command_script_of_actor(actor_index);
	if (c && (c->flags & CS_MOVE))
	{
		goal = c->move_point;
		framed = c->move_framed;
		scripted = TRUE;
	}
	else if (actor->control.moving && !actor->control.path.at_destination &&
		actor->control.path.destination_orders.destination_type != _destination_none &&
		actor->control.path.destination_orders.destination_type != _destination_halt)
	{
		goal = actor->control.path.destination.point;
	}
	else
	{
		if ((w = walk_of(actor_index, FALSE)) != NULL)
			w->planned = FALSE, w->turning = FALSE;
		return FALSE;
	}
	/* (a route with a hop, a stuck actor's, a charge's: that driver's) */
	if (rt.foot_route_until[absolute] > now && rt.routes[absolute] && rt.routes[absolute]->count > 0)
		return FALSE;
	w = walk_of(actor_index, TRUE);
	if (!w)
		return FALSE;
	if (now < w->yield_until)
		return FALSE;
	if (speed * TICKS_PER_SECOND > 0.2f)
		w->speed = w->speed > 0.0f ? 0.9f * w->speed + 0.1f * speed * TICKS_PER_SECOND : speed * TICKS_PER_SECOND;
	ce_size = (real)sqrt(actor->output.throttle.i * actor->output.throttle.i + actor->output.throttle.j * actor->output.throttle.j);
	if (ce_size > 0.05f)
		w->magnitude = MIN(ce_size, 1.0f);
	else if (w->magnitude <= 0.0f)
		w->magnitude = 1.0f;
	w->framed = framed && walk_sw.frames;
	/* (a new destination - more than a wu from the last -: a new walk; nearer: the same walk planned again) */
	if (!w->planned || (dx = goal.x - w->goal.x, dy = goal.y - w->goal.y, dx * dx + dy * dy > 1.0f) || fabsf(goal.z - w->goal.z) > 1.5f)
	{
		new_episode = TRUE;
		if ((goal.x - w->goal.x) * (goal.x - w->goal.x) + (goal.y - w->goal.y) * (goal.y - w->goal.y) > 1.0f)
			w->plan_failures = 0;
		w->episode_time = now;
		w->stalls = 0;
		w->near_end = 0;
		w->progress_at = at, w->progress_time = now;
		w->goal = goal;
		if (!walk_plan(actor_index, actor, unit, n, w, &at))
		{
			/* (no plan - no route on the mesh, a hop, no search left -: this engine's move a while, then again: 15, 30, 60,
			120, then every 240 ticks while the goal stays (audit M-5)) */
			w->planned = FALSE;
			w->yield_until = now + (15L << MIN(w->plan_failures, 4));
			if (w->plan_failures < 8)
				w->plan_failures++;
			return FALSE;
		}
		w->planned = TRUE;
		w->plan_failures = 0;
	}
	else if (w->framed)
	{
		/* (a machine's point moves with it: the end followed every tick) */
		w->goal = goal;
		w->points[w->count - 1] = goal;
	}
	else if (dx = goal.x - w->goal.x, dy = goal.y - w->goal.y, dx * dx + dy * dy > 0.3f * 0.3f)
	{
		w->goal = goal;
		if (!walk_plan(actor_index, actor, unit, n, w, &at))
		{
			w->planned = FALSE;
			return FALSE;
		}
	}
	w->last_tick = now;
	/* (AM-R8: a point left for the next within 0.1 wu - 0.5 before) */
	{
		real reach = walk_sw.steer ? 0.1f : 0.5f;

		while (w->index < w->count - 1)
		{
			dx = w->points[w->index].x - at.x, dy = w->points[w->index].y - at.y;
			if (dx * dx + dy * dy > reach * reach)
				break;
			w->index++;
		}
	}
	/* (AM-R2: the kept points used - the next plan from here) */
	if (w->truncated && w->index >= w->count - 1)
	{
		if (!walk_plan(actor_index, actor, unit, n, w, &at))
		{
			w->planned = FALSE;
			return FALSE;
		}
	}
	target = w->points[w->index];
	dx = target.x - at.x, dy = target.y - at.y;
	length = (real)sqrt(dx * dx + dy * dy);
	/* (AM-R17, answers.md R7-2: the next leg through a door not fully open - stop ~0.5 wu short, keep the route, wait
	with no time limit; ~15 updates after the door reads 1, a fresh plan and off) */
	if (walk_sw.doors && !w->turning)
	{
		if (!w->door_held)
		{
			long door = walk_door_ahead(unit, actor->meta.unit_index, &at, &target, 0.5f);

			if (door != NONE)
			{
				w->door_held = TRUE, w->door = door, w->door_open_at = 0;
				rt.walk_door_waits++;
				if (walk_sw.log)
					platform_log("h2 walk: tick %ld actor %lx %s waits at door %lx (position %.2f), %.2f wu off", (long)now,
						(unsigned long)actor_index, walk_name(actor->meta.unit_index), (unsigned long)door, device_get_position(door), length);
			}
		}
		if (w->door_held)
		{
			if (!object_try_and_get(w->door))
				w->door_held = FALSE;
			else if (device_get_position(w->door) >= 1.0f)
			{
				if (!w->door_open_at)
					w->door_open_at = now;
				if (now - w->door_open_at >= 15)
				{
					w->door_held = FALSE;
					if (walk_sw.log)
						platform_log("h2 walk: tick %ld actor %lx %s: the door open 15 updates - planned again", (long)now,
							(unsigned long)actor_index, walk_name(actor->meta.unit_index));
					if (!walk_plan(actor_index, actor, unit, n, w, &at))
					{
						w->planned = FALSE;
						return FALSE;
					}
					target = w->points[w->index];
					dx = target.x - at.x, dy = target.y - at.y;
					length = (real)sqrt(dx * dx + dy * dy);
				}
			}
			else
				w->door_open_at = 0;
			if (w->door_held)
			{
				actor->output.throttle.i = actor->output.throttle.j = actor->output.throttle.k = 0.0f;
				w->progress_at = at, w->progress_time = now, w->stalls = 0;
				return TRUE;
			}
		}
	}
	/* (progress: a second pressing with less than 0.12 wu got - planned again; three times - this engine's move
	for 3 s, only with HALO_H2_WALK_DOORS=0: AM-R17 has no such give-up) */
	if (!w->turning)
	{
		real px = at.x - w->progress_at.x, py = at.y - w->progress_at.y;

		if (px * px + py * py >= 0.12f * 0.12f)
			w->progress_at = at, w->progress_time = now, w->stalls = 0;
		else if (now - w->progress_time >= 30 && w->index >= w->count - 1 && length <= 0.6f)
		{
			/* (INFERRED - a port stand-in, not in the spec (audit section 2; spec question asked): pressing a second within
			0.6 of its end without getting nearer - another actor on its spot, a crate's foot -: there. It pressed on between 0.2 and 0.25 for good before (05a's landing zone: Marines walking on the spot
			instead of fighting); this engine's destination test is given 0.6 for it, below) */
			w->near_end = now;
			w->progress_at = at, w->progress_time = now;
			/* (audit H-1: a command script's walk does not stay pressing there - it gives the move back (this engine's own
			move, the glide / no-path failsafe), and cs_go_to_step ends a go-to so blocked at B.1's 0.6) */
			if (scripted)
			{
				w->planned = FALSE;
				w->yield_until = now + 90;
				return FALSE;
			}
		}
		else if (now - w->progress_time >= 30 && length > 0.25f)
		{
			w->progress_at = at, w->progress_time = now;
			if (!walk_sw.doors && ++w->stalls >= 3)
			{
				w->stalls = 0;
				w->yield_until = now + 90;
				w->planned = FALSE;
				rt.walk_yields++;
				if (walk_sw.log)
					platform_log("h2 walk: tick %ld actor %lx %s stalled at %.2f %.2f %.2f: this engine's move for 3 s", (long)now,
						(unsigned long)actor_index, walk_name(actor->meta.unit_index), at.x, at.y, at.z);
				return FALSE;
			}
			if (!walk_plan(actor_index, actor, unit, n, w, &at))
			{
				w->planned = FALSE;
				return FALSE;
			}
			target = w->points[w->index];
			dx = target.x - at.x, dy = target.y - at.y;
			length = (real)sqrt(dx * dx + dy * dy);
		}
	}
	/* (at the end: stopped - a script's go-to is done within 0.2 wu, AM-R12) */
	if (w->index >= w->count - 1 && (length <= (scripted && walk_sw.arrive ? WALK_GO_TO_STOP : walk_sw.arrive ? spec_stop_distance(actor_index) : 0.2f) ||
		(!scripted && length <= 0.6f && w->near_end && now - w->near_end < 90)))
	{
		actor->output.throttle.i = actor->output.throttle.j = actor->output.throttle.k = 0.0f;
		w->turning = FALSE;
		w->at_end = now;
		return TRUE;
	}
	if (length < 1e-4f)
		return FALSE;
	dx /= length, dy /= length;
	/* (AM-R10: at rest, sent along a first leg behind it: turned on the spot at 6 degrees a tick, then off) */
	/* (AM-R10 corrected, answers.md R6-4: the 50 % point is ~25 deg - 6 % below 15, 95 % above 95; patrol and combat
	alike: turn on the spot when the first leg is more than 25 deg off the facing) */
	if (walk_sw.steer && new_episode && speed * TICKS_PER_SECOND < 0.2f &&
		dx * unit->object.forward.i + dy * unit->object.forward.j < 0.9063078f)
	{
		w->turning = TRUE;
	}
	if (w->turning)
	{
		real fx = unit->object.forward.i, fy = unit->object.forward.j, fl = (real)sqrt(fx * fx + fy * fy);
		real cosine = 0.99452189f, sine = 0.10452846f; /* (6 degrees) */
		real cross, dot;

		if (fl > 1e-4f)
			fx /= fl, fy /= fl;
		cross = fx * dy - fy * dx, dot = fx * dx + fy * dy;
		if (dot >= cosine)
		{
			fx = dx, fy = dy;
			w->turning = FALSE;
		}
		else
		{
			real nx, ny;

			if (cross < 0.0f)
				sine = -sine;
			nx = fx * cosine - fy * sine, ny = fx * sine + fy * cosine;
			fx = nx, fy = ny;
		}
		unit->object.forward.i = fx, unit->object.forward.j = fy, unit->object.forward.k = 0.0f;
		unit->object.up = *global_up3d;
		actor->output.facing_vector.i = fx, actor->output.facing_vector.j = fy, actor->output.facing_vector.k = 0.0f;
		actor->output.throttle.i = actor->output.throttle.j = actor->output.throttle.k = 0.0f;
		if (w->turning)
			return TRUE;
	}
	/* (the throttle is the unit's own: forward, left) */
	{
		real_vector3d const *f = &actor->input.facing_vector;
		/* (WALK_SPEED, R6-2: the speed is the move animation's own - a full throttle - where that rule is on: a marine's
		walk (the alert stance), or every stance with HALO_H2_WALK_SPEED=1; else this engine's last size (audit M-2)) */
		boolean by_animation = walk_sw.speed == 2 || (walk_sw.speed == 1 &&
			((struct unit_datum *)unit)->unit.animation.base_seat_index == _unit_base_seat_alert &&
			spec_actor_get(actor_index) && spec_actor_get(actor_index)->kind == SPEC_KIND_MARINE);
		real m = by_animation ? 1.0f : w->magnitude;
		real cx = actor->output.throttle.i * f->i - actor->output.throttle.j * f->j;
		real cy = actor->output.throttle.i * f->j + actor->output.throttle.j * f->i;
		real cl = (real)sqrt(cx * cx + cy * cy);
		boolean facing_moves = cl < 0.05f ? actor->target.target_prop_index == NONE || scripted :
			(cx * actor->output.facing_vector.i + cy * actor->output.facing_vector.j) / cl > 0.95f;

		real ti = m * (dx * f->i + dy * f->j), tj = m * (dy * f->i - dx * f->j);

		/* (actors.c asserts a throttle within 1 on each axis: never more, never a NaN) */
		if (!(ti == ti && tj == tj))
		{
			platform_log("h2 walk: actor %lx: throttle not a number (to %.3f %.3f, facing %.3f %.3f, size %.3f, target %.3f %.3f %d/%d): this engine's move",
				(unsigned long)actor_index, dx, dy, f->i, f->j, m, target.x, target.y, (int)w->index, (int)w->count);
			w->planned = FALSE;
			w->yield_until = now + 30;
			return FALSE;
		}
		actor->output.throttle.i = PIN(ti, -1.0f, 1.0f);
		actor->output.throttle.j = PIN(tj, -1.0f, 1.0f);
		actor->output.throttle.k = 0.0f;
		/* (it faces its way, as this engine had it face its own path's - unless it faces a target, a point) */
		/* (walking in the alert stance a biped moves only along its facing - bipeds.c, no sideways speed -: a command
		script's walker faces its way whatever it looks at; 01a's Guns, looking at the player, walked 10 deg off his line
		into the mat's lip. Only scripted walks: for every alert walker it cost 05a's landing-zone Marines their aim, the
		walker died at the ridge - 3784 against 5107) */
		if ((facing_moves && !(scripted && (c->flags & (CS_FACE | CS_AIM | CS_LOOK)))) ||
			(scripted && ((struct unit_datum *)unit)->unit.animation.base_seat_index == _unit_base_seat_alert))
		{
			actor->output.facing_vector.i = dx, actor->output.facing_vector.j = dy, actor->output.facing_vector.k = 0.0f;
		}
	}
	return TRUE;
}

/* (AM-R17) a door machine not fully open on the leg from `at` to `target`, within `reach` wu of `at`: NONE if none. A
line at knee and chest height against the machines alone */
static long walk_door_ahead(struct object_datum *unit, long unit_index, real_point3d const *at, real_point3d const *target, real reach)
{
	real dx = target->x - at->x, dy = target->y - at->y, length = (real)sqrt(dx * dx + dy * dy);
	int h;

	if (length < 1e-3f)
		return NONE;
	reach = MIN(reach, length);
	for (h = 0; h < 2; h++)
	{
		struct collision_result hit;
		real_point3d from = *at;
		real_vector3d way;

		from.z += h ? 1.2f : 0.4f;
		way.i = dx / length * reach, way.j = dy / length * reach, way.k = 0.0f;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
			FLAG(_collision_test_objects_machines_bit), &from, &way, unit_index, &hit) && hit.type == _collision_result_object &&
			object_try_and_get_and_verify_type(hit.object_index, _object_mask_machine))
		{
			struct machine_definition *machine = (struct machine_definition *)tag_get('mach', object_get(hit.object_index)->definition_index);

			if (machine && machine->machine.type == 0 /* (_machine_type_door) */ && device_get_position(hit.object_index) < 1.0f)
				return hit.object_index;
		}
	}
	(void)unit;
	return NONE;
}

/* (h2_ai_actor_output) HALO_H2_WALK_TRACE: one row an actor on foot a tick */
static void walk_trace_row(long actor_index, struct actor_datum *actor, struct object_datum *unit, boolean driving)
{
	struct rt_walk *w;
	struct rt_command_script *c;
	real_vector3d const *v = &unit->object.translational_velocity;

	static long flushed;

	if (!walk_sw.trace)
		return;
	if (game_time_get() - flushed >= 30 || game_time_get() < flushed)
	{
		fflush(walk_sw.trace);
		flushed = game_time_get();
	}
	w = walk_of(actor_index, FALSE);
	c = command_script_of_actor(actor_index);
	fprintf(walk_sw.trace, "T,%ld,%ld,%s,%.4f,%.4f,%.4f,%.2f,%.3f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%d\n", (long)game_time_get(),
		(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), walk_name(actor->meta.unit_index), unit->object.position.x, unit->object.position.y,
		unit->object.position.z, atan2f(unit->object.forward.j, unit->object.forward.i) * 57.2957795f,
		(real)sqrt(v->i * v->i + v->j * v->j) * TICKS_PER_SECOND, (int)driving, w ? (int)w->turning : 0,
		w ? (int)w->index : -1, w ? (int)w->count : 0, w && w->count ? w->points[w->index].x : 0.0f, w && w->count ? w->points[w->index].y : 0.0f,
		w ? w->goal.x : 0.0f, w ? w->goal.y : 0.0f, c && (c->flags & CS_MOVE) ? 1 : 0);
}
