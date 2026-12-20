/*
H2_AI_WANDER.C

port, Halo 2 mode (h2-build10): idle actors with an order wander between
points of their order's area (spec h2/ai-movement.md section 10, AM-R21;
answers.md R9-3, the owner's "enemies stuck on Armory" - 01a's 14 crew
marines).

Retail (measured, AM-R21): an idle actor (no target, no command script) with
an order keeps moving: a trip of 1.1-5.0 wu of route (0.1-4.9 wu straight
line) at the patrol walk to a point of its order's area, then a stand of
122-151 updates (4.1-5.0 s), again and again; none stands still longer than
151 updates. Its first move follows AM-R20 (16 updates, one actor per
update, slow start: h2_ai.c's first-move gate, which holds the throttle).

This engine: Halo 2's idle runs on the guard action (action_guard.c), which
picks a new spot only after its wait ran down, and the wait runs down only
while the actor is moving - an actor placed on or near a firing position
never leaves it. Here, on a Halo 2 level, action_guard_perform hands an
eligible actor to h2_guard_wander (one HALO2 hook on an existing line), which
drives the guard's own "go to a point" (guard location type 2:
action_guard_control walks there with actor_move_to_point and halts inside
the radius):
- stand: halted (guard location type 1) for 72-101 updates, then (the
  next leg's turn in place, AM-R10, the guard's timeslice and the slow start
  add ~50 still updates: 122-151 in all, INFERRED split; audit L4), then
- pick: one of the actor's order-area firing positions (the guard search's
  group mask, Halo 2's allowed and non-search positions, h2_ai.c) whose
  straight-line distance is 1.0-4.9 wu and which is not the place it stands
  on (INFERRED: the spec gives route lengths 1.1-5.0; the straight-line band
  keeps a trip within it); none in the band: the nearest beyond 1.0 wu within
  8 wu; none at all: stand again; only points within 1.2 wu of its feet's
  height (INFERRED: its floor or a step off it);
- walk: until within 0.35 wu of the point (INFERRED radius), or 20 s
  (INFERRED: a point it cannot reach), or 2.5 s without moving 0.1 wu (audit L6); arrived: stand; not arrived:
  pick another at once and skip that point for 20 s - after four in a row,
  a full stand first (audit L5).
The draws are a hash of the actor and the tick and draw none of the game's
random numbers - but the engine's guard search this replaces did draw them
(action_guard.c), so with the switch on the game's random sequence differs
from the first idle actor on (audit L12; deterministic). Not in the saved game: after a revert each actor picks again
at once (INFERRED). Alerted, targeting, cowering, post-combat, seated, swarm
and scripted actors are left to the engine as before (AM-R21 builder plan 3).

Campaign levels only: in a multiplayer game (a game engine running) the guard
is the engine's own, as with the switch off.

HALO_H2_IDLE_WANDER=0: as before (build9). HALO_H2_IDLE_WANDER_LOG=1: a line
per trip.
*/

#include "cseries.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/actions.h"
#include "ai/actor_definitions.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/encounters.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "objects/objects.h"
#include "h2_level_fast.h"

#include <math.h>
#include <stdlib.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h2_ai_actor_may_wander(long actor_index);
boolean h2_ai_firing_position_allowed(long actor_index, struct firing_position_definition const *position);
boolean h2_ai_firing_position_search_area(struct firing_position_definition const *position);

enum
{
	WANDER_SLOTS = 1024,
	WANDER_STAND_MIN = 72,
	WANDER_STAND_SPREAD = 30,       /* (72..101 standing; the turn in place (AM-R10), the guard's timeslice and the slow start add ~50: 122..151 still in all, audit L4 - measured 144-183 with 100..129) */
	WANDER_FAILED_RUN = 4,          /* (audit L5: after four points in a row it could not reach, a full stand before the next) */
	WANDER_TRIP_LIMIT = 600,        /* (20 s: INFERRED) */
	WANDER_STALL_LIMIT = 75,        /* (2.5 s without 0.1 wu of progress - a first trip's AM-R20 wait and turn included: INFERRED) */
	WANDER_FAILED = 4,              /* (points it could not reach, skipped for 20 s) */
	WANDER_FAILED_TICKS = 600,
};
#define WANDER_MAXIMUM_POSITIONS 512 /* (actor_firing_position.c's MAXIMUM_NUMBER_OF_FIRING_POSITIONS_PER_ENCOUNTER) */
#define WANDER_NEAR 1.0f
#define WANDER_FAR 4.9f
#define WANDER_FALLBACK 8.0f
#define WANDER_ARRIVED 0.35f

enum { WANDER_STAND = 0, WANDER_WALK = 1 };

static struct wander_slot
{
	long actor_index;
	long last_tick;
	long until;                 /* (stand: the tick it picks; walk: the trip's start) */
	long stall_tick;
	real stall_distance;
	real_point3d stall_at;          /* (audit L6: where it last made 0.1 wu of headway) */
	unsigned long generation;       /* (audit L7) */
	short failed_run;
	short phase;
	short position_index;
	short failed[WANDER_FAILED];
	long failed_tick[WANDER_FAILED];
	short failed_next;
	real_point3d goal;
	long goal_surface;
	real_point3d from;
} wander[WANDER_SLOTS];

static int wander_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *v = getenv("HALO_H2_IDLE_WANDER");

		on = !(v && atoi(v) == 0);
	}
	return on;
}

static int wander_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H2_IDLE_WANDER_LOG") && atoi(getenv("HALO_H2_IDLE_WANDER_LOG"));
	return log;
}

/* a draw 0..n-1 from the actor, the tick and a salt (not the game's random numbers) */
static unsigned long wander_hash(long actor_index, long tick, unsigned long salt, unsigned long n)
{
	unsigned long h = (unsigned long)actor_index * 2654435761UL ^ (unsigned long)tick * 40503UL ^ salt * 2246822519UL;

	h ^= h >> 15;
	h *= 2246822519UL;
	h ^= h >> 13;
	h *= 3266489917UL;
	h ^= h >> 16;
	return n ? h % n : 0;
}

static real wander_distance2d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y;

	return sqrtf(dx * dx + dy * dy);
}

static boolean wander_eligible(long actor_index, struct actor_datum *actor, struct guard_state_data const *g)
{
	if (actor->meta.swarm || actor->input.vehicle_passenger || actor->input.vehicle_index != NONE || actor->state.flying)
		return FALSE;
	if (actor->meta.unit_index == NONE || actor->meta.encounter_index == NONE)
		return FALSE;
	if (actor->target.target_prop_index != NONE || actor->state.combat_status > 1)
		return FALSE;
	if (g->cower || g->post_combat || g->post_combat_shooting || g->h2_cower || g->guard_look_prop_index != NONE)
		return FALSE;
	return h2_ai_actor_may_wander(actor_index);
}

/* a point of its order's area for the next trip, NONE for none */
static short wander_pick_pass(long actor_index, struct actor_datum *actor, struct wander_slot *w, long now, boolean skip_failed)
{
	struct encounter_definition *encounter = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->ai_encounters,
		DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index), struct encounter_definition);
	long mask = actor_get_firing_position_group(actor_index, _firing_point_evaluation_mode_guard, _firing_position_group_normal);
	real_point3d const *at = &actor->input.position.body_position;
	short band[WANDER_MAXIMUM_POSITIONS], band_count = 0, nearest = NONE, k;
	real nearest_distance = WANDER_FALLBACK;
	long count = encounter->firing_positions.count;

	if (count > WANDER_MAXIMUM_POSITIONS)
		count = WANDER_MAXIMUM_POSITIONS;
	for (k = 0; k < count; k++)
	{
		struct firing_position_definition const *p = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, k,
			struct firing_position_definition);
		real d;

		if (!TEST_FLAG(mask, p->group_index) || p->surface_index == NONE || k == w->position_index)
			continue;
		if (!h2_ai_firing_position_allowed(actor_index, p) || h2_ai_firing_position_search_area(p))
			continue;
		if (fabsf(p->position.z - object_get(actor->meta.unit_index)->object.position.z) > 1.2f)
			continue;
		if (skip_failed)
		{
			short f;

			for (f = 0; f < WANDER_FAILED && !(w->failed[f] == k && now - w->failed_tick[f] < WANDER_FAILED_TICKS && now >= w->failed_tick[f]); f++)
				;
			if (f < WANDER_FAILED)
				continue;
		}
		d = wander_distance2d(&p->position, at);
		if (d < WANDER_NEAR)
			continue;
		if (d <= WANDER_FAR)
			band[band_count++] = k;
		else if (d < nearest_distance)
			nearest_distance = d, nearest = k;
	}
	if (band_count > 0)
		return band[wander_hash(actor_index, now, 1, (unsigned long)band_count)];
	return nearest;
}

/* (after the audit's L5 change, measured on 46d11bc8c: an actor whose four skipped points were all its area offered
stood out their 20 s - 455-799 still updates. Nothing else left: the skipped points again) */
static short wander_pick(long actor_index, struct actor_datum *actor, struct wander_slot *w, long now)
{
	short k = wander_pick_pass(actor_index, actor, w, now, TRUE);

	return k != NONE ? k : wander_pick_pass(actor_index, actor, w, now, FALSE);
}

/* (action_guard.c, action_guard_perform) TRUE: the actor's guard is driven here this tick (the engine's own
search for a guard position skipped) */
H2_ALIGN boolean h2_guard_wander(
	long actor_index,
	struct guard_state_data *g)
{
	struct actor_datum *actor;
	struct wander_slot *w;
	long now, absolute;

	if (!h2_rules_level_fast() || !wander_on() || game_engine_running())
		return FALSE;
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	if (absolute < 0 || absolute >= WANDER_SLOTS)
		return FALSE;
	w = &wander[absolute];
	actor = actor_get(actor_index);
	now = (long)game_time_get();
	if (!wander_eligible(actor_index, actor, g))
	{
		/* (handed back: the engine picks a guard position of its own again) */
		if (w->actor_index == actor_index)
		{
			w->actor_index = NONE;
			g->guard_location_type = 0;
			g->find_new_guard_position = TRUE;
		}
		return FALSE;
	}
	/* (new to the wander, or the game went back in time - a revert, a new level: a pick at once; AM-R20's gate in h2_ai.c holds a placed actor 16+ updates) */
	if (w->actor_index != actor_index || w->generation != halo_scenario_generation || now < w->last_tick || now > w->last_tick + 30)
	{
		/* (audit L8: the firing position the engine's guard had claimed let go, so others may take it) */
		if (g->guard_location_type == 3 && actor->firing_positions.current_position_index != NONE)
		{
			actor_discard_firing_position(actor_index, actor->firing_positions.current_position_index, FALSE);
			actor->firing_positions.current_position_index = NONE;
		}
		w->actor_index = actor_index;
		w->generation = halo_scenario_generation;
		w->failed_run = 0;
		w->phase = WANDER_STAND;
		w->until = now;
		w->position_index = NONE;
		w->failed[0] = w->failed[1] = w->failed[2] = w->failed[3] = NONE;
		w->failed_next = 0;
	}
	w->last_tick = now;
	if (w->phase == WANDER_WALK)
	{
		real d = wander_distance2d(&actor->input.position.body_position, &w->goal);

		/* (audit L6: headway is distance moved - a route round an obstacle closes no distance for a while) */
		if (wander_distance2d(&actor->input.position.body_position, &w->stall_at) > 0.1f)
			w->stall_at = actor->input.position.body_position, w->stall_tick = now;
		if (d < WANDER_ARRIVED || now - w->until > WANDER_TRIP_LIMIT || now - w->stall_tick > WANDER_STALL_LIMIT)
		{
			if (wander_log())
				platform_log("h2 wander: tick %ld actor %lx stands (%s) at %.2f %.2f %.2f, trip %.2f wu straight in %ld updates",
					now, (unsigned long)actor_index, d < WANDER_ARRIVED ? "arrived" : "gave up", actor->input.position.body_position.x,
					actor->input.position.body_position.y, actor->input.position.body_position.z,
					wander_distance2d(&actor->input.position.body_position, &w->from), now - w->until);
			w->phase = WANDER_STAND;
			w->until = now + WANDER_STAND_MIN + (long)wander_hash(actor_index, now, 3, WANDER_STAND_SPREAD);
			/* (a point it did not reach: skipped a while, and another picked at once - a stand only after an arrival) */
			if (d >= WANDER_ARRIVED)
			{
				w->failed[w->failed_next] = w->position_index;
				w->failed_tick[w->failed_next] = now;
				w->failed_next = (short)((w->failed_next + 1) % WANDER_FAILED);
				if (++w->failed_run < WANDER_FAILED_RUN)
					w->until = now;
				else
					w->failed_run = 0;
			}
			else
				w->failed_run = 0;
		}
	}
	if (w->phase == WANDER_STAND && now >= w->until)
	{
		short k = wander_pick(actor_index, actor, w, now);

		if (k == NONE)
		{
			w->until = now + WANDER_STAND_MIN;
		}
		else
		{
			struct encounter_definition *encounter = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->ai_encounters,
				DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index), struct encounter_definition);
			struct firing_position_definition const *p = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, k,
				struct firing_position_definition);

			w->phase = WANDER_WALK;
			w->position_index = k;
			w->goal = p->position;
			w->goal_surface = p->surface_index;
			w->from = actor->input.position.body_position;
			w->until = now;
			w->stall_tick = now;
			w->stall_at = w->from;
			w->stall_distance = wander_distance2d(&w->from, &w->goal);
			if (wander_log())
				platform_log("h2 wander: tick %ld actor %lx (status %d) walks to position %d at %.2f %.2f %.2f, %.2f wu straight",
					now, (unsigned long)actor_index, (int)actor->state.combat_status, (int)k, p->position.x, p->position.y,
					p->position.z, w->stall_distance);
		}
	}
	g->find_new_guard_position = FALSE;
	g->has_guard_direction = FALSE;
	if (w->phase == WANDER_WALK)
	{
		g->guard_location_type = 2;
		g->guard_point.position = w->goal;
		g->guard_point.surface_index = w->goal_surface;
		g->guard_point.radius = WANDER_ARRIVED * 0.5f;
	}
	else
	{
		g->guard_location_type = 1;
	}
	return TRUE;
}
