/* ---------- Halo 2 behaviour spec, round 1 (included by h2_ai.c)

The rules below are implemented from the plain-language behaviour specs only
(docs/spec/h2/: README.md, ai-model.md, ai-grunt.md, ai-elite.md, ai-marine.md,
combat-damage.md, weapons.md), each cited by its file and rule ID. "measured"
rules are the spec's counted values; "spec-inferred" marks a rule the spec
itself calls inferred, kept only where it is low-risk.

  - the alert status (0..9, the spec's scale) is kept per actor with the spec's
    timers (ai-model.md R-AS1..R-AS5) and is what ai_combat_status reads;
  - a wave's first sighting tells the rest of the wave (ai-model.md R-TK1):
    the others get the target as "uninspected" (4) 0..12 ticks later and go
    to search it;
  - the self-preservation/cover switches (ai-elite.md E-R1, ai-grunt.md G-R2)
    through this engine's cover seeking, held 8..140 ticks (ai-model.md 3.3);
    the Marines' default cover (ai-marine.md M-R1) is not done (see
    spec_cover_wanted);
  - AI fire cadence per weapon (weapons.md), AI damage per round
    (combat-damage.md), the Elite's shield recharge (ai-elite.md E-V2), run
    speeds by character (Movement sections);
  - an actor trace and an event log (h2_state_trace.c: HALO_STATE_TRACE_ACTORS,
    HALO_STATE_TRACE_EVENTS) that show these in the shared trace format.

HALO_H2_AI_SPEC=0: all of it off (the status read off this engine's target
type, the cover rules this engine's), for before/after comparisons. The
traces work either way.

Round 2 (docs/spec/h2/answers.md Q1-Q9, ai-perception.md, the round-2
sections of every file):
  - the status an actor has with no target is its squad's, from the level
    (ai-model.md R-AS6, answers Q4: 1, 2 or 3, default 3); after a lost
    target 1 -> 2, 3 stays 3 (R-AS8); a squad mate of a spotter wakes 1 -> 3
    (R-AS9); an unseen dead target is dropped 150 ticks after its death
    (R-AS10, answers Q2);
  - status 9 on the tick after the target fires (allies: any enemy), back to 8
    20 ticks after the last shot that counts (R-AS3b, answers Q6);
  - a target spreads by gunfire, not by squad (R-TK1b, answers Q7): every
    shot is a noise heard ~22 wu away (ai-perception.md P-H1..P-H3), the
    Covenant hearers get the shooter (an enemy) or its target (a friend's
    shot) as status 4 on the next tick - round 1's wave tell is gone;
  - close and in front is seen at once (ai-perception.md P-S1);
  - Grunts flee when the Elite of their own squad dies, peers by the same
    squad (ai-grunt.md G-F1/G-F5, answers Q1; h2_ai.c's leader_dead_retreat);
  - cover bouts by the measured lengths (answers Q8: Marines median 165,
    Grunts 140; Elites leave with the shield still at 0);
  - Jackals named (ai-jackal-brute.md round 2) for the traces and timers.

Round 3 (docs: work/spec/h2 round 3, 2026-12-10; the corrections of the round-1/2 audit):
  - the starting status from the squad's initial order's force combat status (R-AS6);
  - status 9 for 29 ticks from a target's shot within 60 deg of the line to the actor, not extended by
    later shots (R-AS3b/R-AS3c);
  - seen at once only as measured: idle Jackals, close, in front, not a camouflaged player (P-S1);
  - Grunt flee spells unbroken, their lengths by what started them (G-F2), one grenade at the leader's
    death (G-F2);
  - shield delay and refill per Elite rank and for Jackals (D-19, E-V2);
  - the shieldless Elite not sent to cover (E-R10); the unseen-dead-target hold only when nothing else is
    known (R-AS10, weakened). */

static real spec_random(void);

enum
{
	SPEC_KIND_OTHER = 0,
	SPEC_KIND_GRUNT,
	SPEC_KIND_ELITE,
	SPEC_KIND_MARINE,
	SPEC_KIND_JACKAL,
};

/* the spec's timers, by character kind (ticks; 30 a second) */
struct spec_timing
{
	short visible;      /* visible (7) -> certain (6) without line of sight: ai-model.md R-AS1 (exactly 10) */
	short certain;      /* certain (6) -> uninspected (4): ai-model.md R-AS2 (marines median 15, grunts 16) */
};

static struct spec_timing const spec_timings[] =
{
	{ 10, 15 },   /* (other characters: not measured - the marines') */
	{ 10, 16 },   /* grunt */
	{ 10, 15 },   /* elite (R-AS2: elites read 2-4 ticks in 3 cases, inferred interrupted; the marines' 15 kept) */
	{ 10, 15 },   /* marine */
	{ 10, 16 },   /* jackal (not measured: the grunts') */
};

/* spec h2/ai-model.md R-AS3c (round 3, measured): a 9 spell lasts 29 ticks from the shot that set it; shots inside the
spell do not extend it (Elites 64 of 73, Jackals 70 of 74 spells exactly 29) */
#define SPEC_THREAT_SPELL 29
/* spec h2/ai-model.md R-AS3b and section 6.1 (round 3, measured): a shot counts when its direction makes at most 60 deg
with the line from the shooter to the actor's centre, 0.35 above its feet (cos >= 0.5): 0-57.7 deg 55 of 56 went 9,
59.8 deg and more 0 of 34; whether the edge is 58 or 60 is open (the spec says build 60) */
#define SPEC_THREAT_COSINE 0.5f
#define SPEC_THREAT_CENTRE_HEIGHT 0.35f
/* spec h2/ai-perception.md P-H1 (measured): a battle-rifle burst is heard to ~22 wu (every actor within 21.6 wu
reacted, none at 23.1 or more); an AI plasma pistol's at least 15 wu (answers Q7). Every shot's reach here */
#define SPEC_HEARING_DISTANCE 22.0f
/* spec h2/ai-model.md R-AS9 / ai-perception.md P-H5 (measured): a squad mate within ~2 wu of a spotter wakes 1 -> 3 in
1-4 ticks */
#define SPEC_WAKE_DISTANCE 2.0f
/* spec h2/ai-model.md R-AS10 (measured): an unseen (status 4) target that died is dropped exactly 150 ticks after */
#define SPEC_UNSEEN_DEAD_TICKS 150
/* spec h2/ai-perception.md P-S1 (measured): idle (1) Jackals saw the player at 6.6-7.4 wu, 7 deg off their facing, in
1-4 ticks; P-S2: not at 14-20 wu. "Measured only for idle Jackals in front; not ... other characters, other angles, or
a camouflaged player - do not extend it there". Seen at once within this distance and within the generic character's
last perception set's central angle, 20 deg (tags, inferred: "sight beyond a few wu also needs the central cone") */
#define SPEC_SIGHT_AT_ONCE_DISTANCE 7.5f
#define SPEC_SIGHT_AT_ONCE_COSINE 0.9397f
/* a grunt hit this recently while dangerous takes cover (ai-grunt.md G-R2: the hit 3-18 ticks before) */
#define SPEC_GRUNT_HIT_TICKS 18

/* (ai-grunt.md G-F2: the longest flee spell the spec saw) */
#define SPEC_FLEE_LONGEST 596
static struct spec_actor
{
	long actor_index;
	long updated;
	short kind;
	short rank;         /* (SPEC_RANK_*: the character's rank - shield delay and refill, D-19) */
	short status;
	short start_status; /* (its squad's status before any contact: R-AS6) */
	boolean woken;      /* (R-AS9: woken 1 -> 3 by a squad mate's sighting) */
	long wake_tick;
	long status_tick;
	long target_unit;
	long dead_tick;     /* (R-AS10: when its unseen target was found dead) */
	long seen_tick, clear_tick, threat_tick;
	long threat_until;  /* (R-AS3c: status 9 while the tick is before it) */
	long grenade_tick;  /* (G-F2: a grenade to throw at the leader's death, NONE) */
	long panic_tick;    /* (G-F1: the leader's death tick - its flee starts on the next tick -, NONE) */
	long panic_prop;
	long tell_tick, tell_unit, tell_source, tell_from;
	short burst_shot;   /* (the round of the burst about to be fired: the plasma rifle's 4/5 alternation) */
	long cadence_weapon; /* (the held weapon its cadence was found for, NONE) */
	short cadence;       /* (its row in spec_cadences, NONE: none) */
	long cover_tick;    /* (when it went into cover, NONE: not in cover) */
	short cover_ticks;  /* (how long it stays: drawn when it goes in) */
	long hit_tick;
	short hit_status;
	long flee_tick;     /* (G-F2: when its flee began, NONE: not fleeing) */
	short flee_ticks;   /* (how long it lasts: drawn when it begins) */
	boolean had_target;
	short behaviour;
} spec_actors[RT_MAXIMUM_ACTORS];

/* the shots fired lately (every unit's: the player's too), for the threat (R-AS3b) and the noise (R-TK1b) */
#define SPEC_SHOTS 64
static struct spec_shot
{
	long unit_index;
	long tick;
	short team;
	real_point3d origin;
	real_vector3d forward;
} spec_shots[SPEC_SHOTS];
static short spec_shot_next;

H2_ALIGN static boolean spec_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(HALO_ENV_ONCE("HALO_H2_AI_SPEC") && atoi(HALO_ENV_ONCE("HALO_H2_AI_SPEC")) == 0);
	return on && rt.loaded;
}

/* the character's name as this level's actor variant has it ("h2\ai\<character> <weapon> <n>") */
H2_ALIGN static char const *spec_variant_name(struct actor_datum const *actor)
{
	char const *name, *slash;

	if (actor->meta.variant_definition_index == NONE)
		return "-";
	name = tag_get_name(actor->meta.variant_definition_index);
	slash = name ? strrchr(name, '\\') : NULL;
	return slash ? slash + 1 : name ? name : "-";
}

/* grunt / elite / marine by the Halo 2 character the variant was made of (Brutes and Jackals are not in round 1:
ai-jackal-brute.md - no rule is invented for them) */
enum
{
	SPEC_RANK_PLAIN = 0,
	SPEC_RANK_MAJOR,
	SPEC_RANK_ULTRA,
};

H2_ALIGN static short spec_rank_of(struct actor_datum const *actor)
{
	char const *name = spec_variant_name(actor), *space = strchr(name, ' '), *rank = strchr(name, '_');

	if (!rank || (space && rank > space))
		return SPEC_RANK_PLAIN;
	if (!strncmp(rank, "_major", 6))
		return SPEC_RANK_MAJOR;
	if (!strncmp(rank, "_ultra", 6))
		return SPEC_RANK_ULTRA;
	return SPEC_RANK_PLAIN;
}

H2_ALIGN static short spec_kind_of(struct actor_datum const *actor)
{
	char const *name = spec_variant_name(actor);

	if (!strncmp(name, "grunt", 5))
		return SPEC_KIND_GRUNT;
	if (!strncmp(name, "elite", 5))
		return SPEC_KIND_ELITE;
	if (!strncmp(name, "marine", 6))
		return SPEC_KIND_MARINE;
	if (!strncmp(name, "jackal", 6))
		return SPEC_KIND_JACKAL;
	return SPEC_KIND_OTHER;
}

/* spec h2/ai-model.md R-AS6 (round 3, answers Q-A, measured): every actor is created at 1 (idle); the squad's initial
order then sets it from the order's force combat status - asleep 0, idle 1, alert 2, active 3; "none" leaves 1 -
before the first tick. The initial order is the squad's own, else its group's (as h2_ai.c places it). A squad with no
initial order: 1 (created at 1, nothing sets it). An actor not of a scenario squad (a test range's): 3, as before */
H2_ALIGN static short spec_start_status(long actor_index)
{
	short squad = actor_h2_squad(actor_index), order, at, depth = 0;

	if (squad == NONE || squad >= rt.squad_count || !rt.squads)
		return 3;
	order = rt.squads[squad].initial_order;
	at = rt.squads[squad].parent;
	while (order == NONE && at >= 0 && at < rt.group_count && depth++ < 64)
	{
		order = rt.groups[at].initial_order;
		at = rt.groups[at].parent;
	}
	if (order < 0 || order >= rt.order_count || !rt.orders)
		return 1;
	/* (force combat status: 0 none, 1 asleep, 2 idle, 3 alert, 4 active) */
	switch (rt.orders[order].force_status)
	{
	case 1: return 0;
	case 2: return 1;
	case 3: return 2;
	case 4: return 3;
	default: return 1;
	}
}

/* a status with no target known: the squad's (above); after a target, R-AS8 (measured): an actor that was at 1 goes
back to 2, never to 1 by itself, one at 2 or 3 to its own; a squad mate's sighting wakes 1 -> 3 (R-AS9); ai-marine.md
M-R3: after the enemy is dead 9 -> 3 */
H2_ALIGN static short spec_base_status(struct spec_actor const *s, boolean had_target)
{
	short status = s->start_status;

	if (s->woken && status < 3)
		status = 3;
	if (had_target && status <= 1)
		status = 2;
	return status;
}

H2_ALIGN static struct spec_actor *spec_actor_get(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	struct spec_actor *s;

	if (absolute < 0 || absolute >= RT_MAXIMUM_ACTORS || !actor_try_and_get(actor_index))
		return NULL;
	s = &spec_actors[absolute];
	if (s->actor_index != actor_index)
	{
		struct actor_datum *actor = actor_get(actor_index);

		memset(s, 0, sizeof(*s));
		s->actor_index = actor_index;
		s->updated = NONE;
		s->kind = spec_kind_of(actor);
		s->rank = spec_rank_of(actor);
		s->start_status = spec_start_status(actor_index);
		s->wake_tick = s->dead_tick = NONE;
		s->status = spec_base_status(s, FALSE);
		s->status_tick = game_time_get();
		s->target_unit = NONE;
		s->seen_tick = s->clear_tick = s->threat_tick = s->threat_until = s->grenade_tick = s->panic_tick = NONE;
		s->tell_tick = s->tell_unit = s->tell_source = NONE;
		s->hit_tick = NONE;
		s->cadence_weapon = NONE;
		s->cadence = NONE;
		s->behaviour = NONE;
		s->cover_tick = NONE;
		s->flee_tick = NONE;
	}
	return s;
}

/* the behaviour the actor runs, named as the spec's table names them (ai-model.md 3.2), from this engine's action */
enum
{
	SPEC_BEH_IDLE = 0,      /* 104/5 */
	SPEC_BEH_ASLEEP,        /* 106 */
	SPEC_BEH_FIGHT,         /* 14/15 */
	SPEC_BEH_WAIT,          /* 14/5 */
	SPEC_BEH_SEARCH,        /* 14/34 */
	SPEC_BEH_INVESTIGATE,   /* 14/34/35 (this engine's uncover: walk to the last known place) */
	SPEC_BEH_PRESEARCH,     /* 14/27 */
	SPEC_BEH_COVER,         /* 42/43 */
	SPEC_BEH_FLEE,
	SPEC_BEH_CHARGE,
	SPEC_BEH_VEHICLE,       /* 4 */
	SPEC_BEH_OBEY,
	SPEC_BEH_GUARD,         /* (this engine's guard with a target, not after cover: holding a place after a search) */
	SPEC_BEH_OTHER,
	NUMBER_OF_SPEC_BEHAVIOURS
};

static char const *const spec_behaviour_names[NUMBER_OF_SPEC_BEHAVIOURS] =
{
	"idle", "asleep", "fight", "wait", "search", "investigate", "presearch", "cover", "flee", "charge", "vehicle", "obey", "guard", "other",
};

H2_ALIGN static short spec_behaviour_of(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	/* (a seated actor - a turret's gunner, a driver - runs the vehicle composite, ai-model.md 3.2: 4/2) */
	if (actor->input.vehicle_index != NONE && actor->state.action != _actor_action_sleep)
		return SPEC_BEH_VEHICLE;
	switch (actor->state.action)
	{
	case _actor_action_sleep:
		return SPEC_BEH_ASLEEP;
	case _actor_action_fight:
		if (absolute >= 0 && absolute < RT_MAXIMUM_ACTORS && presearch[absolute].actor_index == actor_index &&
			presearch[absolute].target_unit_index != NONE && !presearch[absolute].over)
		{
			return SPEC_BEH_PRESEARCH;
		}
		return SPEC_BEH_FIGHT;
	case _actor_action_wait:
		return actor->target.target_prop_index != NONE ? SPEC_BEH_WAIT : SPEC_BEH_IDLE;
	case _actor_action_search:
		return SPEC_BEH_SEARCH;
	case _actor_action_uncover:
		return SPEC_BEH_INVESTIGATE;
	case _actor_action_flee:
		return actor->state.action_data.flee.panic_type == 0 /* (no panic: cover seeking, actor_action_try_to_seek_cover) */ ? SPEC_BEH_COVER : SPEC_BEH_FLEE;
	case _actor_action_guard:
		/* (hiding after its cover seeking is still cover; a guard after a search is not) */
		if (actor->target.target_prop_index == NONE)
			return SPEC_BEH_IDLE;
		/* (a cower after a flee is the flee's: spec h2/ai-grunt.md G-F2, 56/58 run or 56/59 cower) */
		if (absolute >= 0 && absolute < RT_MAXIMUM_ACTORS && spec_actors[absolute].actor_index == actor_index &&
			(spec_actors[absolute].behaviour == SPEC_BEH_COVER || spec_actors[absolute].behaviour == SPEC_BEH_FLEE))
		{
			struct spec_actor const *f = &spec_actors[absolute];

			/* (G-F2: a flee's time up, the guard it left the Grunt in is a guard - h2-build3 r-leader_two-c4's Grunts,
			who never saw the player, stood 700 ticks in a guard counted as the flee) */
			if (f->behaviour == SPEC_BEH_FLEE && f->flee_tick != NONE &&
				game_time_get() - f->flee_tick >= (f->flee_ticks > 0 ? f->flee_ticks : SPEC_FLEE_LONGEST))
			{
				return SPEC_BEH_GUARD;
			}
			return f->behaviour;
		}
		return SPEC_BEH_GUARD;
	case _actor_action_charge:
		return SPEC_BEH_CHARGE;
	case _actor_action_vehicle:
		return SPEC_BEH_VEHICLE;
	case _actor_action_obey:
		return SPEC_BEH_OBEY;
	case _actor_action_none:
	case _actor_action_alert:
		return SPEC_BEH_IDLE;
	default:
		return SPEC_BEH_OTHER;
	}
}

/* whether a unit is dead or gone */
H2_ALIGN static boolean spec_unit_dead(long unit_index)
{
	struct object_datum *unit = unit_index != NONE ? object_try_and_get(unit_index) : NULL;

	return !unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

/* the Covenant side (spec h2/answers.md Q7, ai-perception.md: the hearers measured are Covenant actors): an enemy of
the player's team */
H2_ALIGN static boolean spec_covenant(struct actor_datum const *actor)
{
	return game_team_is_enemy((word)actor->meta.team_index, (word)_game_team_player);
}

/* spec h2/ai-model.md R-TK1b, ai-perception.md P-H2/P-H3 (measured): the actor gets a target it has not seen - a place
known, status 4 - and this engine's search/uncover walks it there (ai-grunt.md G-R1, ai-elite.md E-R3) */
H2_ALIGN static void spec_tell_apply(long actor_index, struct spec_actor *s, long now)
{
	struct actor_datum *actor = actor_get(actor_index);
	long unit = s->tell_unit, source = s->tell_source, delay = now - s->tell_from;

	short why = 0;

	s->tell_tick = s->tell_unit = s->tell_source = NONE;
	if (!object_try_and_get_and_verify_type(unit, _object_mask_unit) || spec_unit_dead(unit) || actor->target.target_prop_index != NONE)
		why = 1;
	else
	{
		if (actor->meta.encounter_index != NONE)
			encounter_force_activate(actor->meta.encounter_index);
		if (prop_get_base_by_unit_index(actor_index, unit, TRUE, FALSE) == NONE)
			why = 2;
		else if (!actor_perception_create_orphan_from_friend(actor_index, unit, NONE, NONE))
			why = 3;
	}
	/* (the trace: a heard noise that gave no target, and why - 1 no live unit / a target already, 2 no prop, 3 no orphan) */
	if (why)
	{
		if (h2_state_trace_events_on())
			h2_state_trace_event("nottold", actor_index, unit, (double)why, (double)delay, 0, 0, spec_variant_name(actor));
		return;
	}
	{
		s->had_target = TRUE;
		/* (status 4 now - "on the next tick" after the shot -, not when this engine takes the orphan as its target a
		tick later) */
		if (s->status <= 3)
		{
			if (h2_state_trace_events_on())
				h2_state_trace_event("status", actor_index, unit, s->status, 4, 0, 0, spec_variant_name(actor));
			s->status = 4;
			s->status_tick = now;
			s->target_unit = unit;
		}
		if (h2_state_trace_events_on())
			h2_state_trace_event("tell", actor_index, source != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(source) : NONE, (double)delay,
				(double)unit, 0, 0, spec_variant_name(actor));
	}
}

/* (weapons.c, a round leaving a barrel - any unit's, the player's too) spec h2/answers.md Q7 / ai-model.md R-TK1b and
ai-perception.md P-H1..P-H3 (measured): a shot is a noise. Every Covenant actor within earshot (SPEC_HEARING_DISTANCE,
walls or not) that has no target yet gets one at status 4 on the next tick: the shooter when it is the hearer's enemy
(the player firing into the air: P-H1), else the shooter's target when that is the hearer's enemy (a Jackal's first shot
at the player told squads of other groups 4-15 wu away: Q7) - whatever its squad. With no shot nothing spreads.
The shot is also kept for the threat rule (R-AS3b, spec_threat_tick) */
H2_ALIGN void h2_ai_spec_shot(
	long unit_index,
	real_point3d const *origin,
	real_vector3d const *forward)
{
	struct unit_datum *unit;
	struct data_iterator iterator;
	struct actor_datum *hearer, *shooter_actor = NULL;
	struct spec_shot *shot;
	long now = game_time_get(), target = NONE, k;
	short team;

	if (!spec_on() || !(unit = unit_try_and_get(unit_index)))
		return;
	/* (a gunner's turret: the gunner fired) */
	if (unit->unit.gunner_object_index != NONE && unit_try_and_get(unit->unit.gunner_object_index))
	{
		unit_index = unit->unit.gunner_object_index;
		unit = unit_get(unit_index);
	}
	team = unit->object.owner_team_index;
	/* (one noise a shooter a tick: a burst's several projectiles, a weapon's several markers) */
	for (k = 0; k < SPEC_SHOTS; k++)
	{
		if (spec_shots[k].unit_index == unit_index && spec_shots[k].tick == now)
			return;
	}
	shot = &spec_shots[spec_shot_next];
	spec_shot_next = (short)((spec_shot_next + 1) % SPEC_SHOTS);
	shot->unit_index = unit_index;
	shot->tick = now;
	shot->team = team;
	shot->origin = *origin;
	shot->forward = *forward;
	if (unit->unit.actor_index != NONE && (shooter_actor = actor_try_and_get(unit->unit.actor_index)) != NULL &&
		shooter_actor->target.target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_get(shooter_actor->target.target_prop_index);

		if (prop && !prop->dead && prop->unit_index != NONE)
			target = prop->unit_index;
	}
	if (h2_state_trace_events_on())
	{
		char text[128];

		/* (its direction too: R-AS3b's angle) */
		snprintf(text, sizeof(text), "%s|%.4f,%.4f,%.4f", unit->unit.actor_index != NONE && shooter_actor ? spec_variant_name(shooter_actor) : "player",
			forward->i, forward->j, forward->k);
		h2_state_trace_event("shot", unit_index, target, team, origin->x, origin->y, origin->z, text);
	}
	data_iterator_new(&iterator, actor_data);
	while ((hearer = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *hearer_unit;
		struct spec_actor *s;
		long heard;

		if (hearer->meta.swarm || hearer->meta.unit_index == NONE || hearer->meta.unit_index == unit_index ||
			!actor_alive(iterator.datum_index) || !spec_covenant(hearer) || hearer->target.target_prop_index != NONE ||
			!(hearer_unit = object_try_and_get(hearer->meta.unit_index)) ||
			distance_squared3d(&hearer_unit->object.position, origin) > SPEC_HEARING_DISTANCE * SPEC_HEARING_DISTANCE)
		{
			continue;
		}
		if (game_team_is_enemy((word)hearer->meta.team_index, (word)team))
			heard = unit_index;
		else if (target != NONE && object_try_and_get(target) &&
			game_team_is_enemy((word)hearer->meta.team_index, (word)object_get(target)->object.owner_team_index))
		{
			heard = target;
		}
		else
			continue;
		if (!(s = spec_actor_get(iterator.datum_index)) || s->status >= 4 || s->tell_tick != NONE)
			continue;
		s->tell_tick = now + 1;
		s->tell_from = now;
		s->tell_unit = heard;
		s->tell_source = unit->unit.actor_index;
		/* (a hearer this engine has put to rest - its encounter inactive, the actor dormant - gets no update to take
		the noise in: woken by it, as a noise wakes it in P-H1. h2-build3 r-hear_15-c4: five hearers at 18.9-21 wu
		stayed at 3) */
		if (hearer->meta.encounter_index != NONE)
			encounter_force_activate(hearer->meta.encounter_index);
		if (hearer->meta.dormant)
			actor_set_dormant(iterator.datum_index, FALSE);
		if (h2_state_trace_events_on())
			h2_state_trace_event("hear", iterator.datum_index, heard, (double)s->status,
				(real)sqrt(distance_squared3d(&hearer_unit->object.position, origin)), 0, 0, spec_variant_name(hearer));
	}
}

/* spec h2/ai-model.md R-AS3b (round 3, answers Q-D, measured): the tick of the newest shot, fired on the tick before now
(9 comes "on the tick after"; one tick more allowed for this engine's update order), that makes this actor's status 9 -
for the Covenant, its target's live round whose direction is within 60 deg of the line from the shooter to the actor
(misses passing near count); for allies, any enemy's shot (64 of 75 within 0-2 ticks; heard: within 22 wu). Dry
trigger pulls never count: only rounds that left a barrel are kept (h2_ai_spec_shot). NONE: none */
H2_ALIGN static long spec_threat_tick(struct actor_datum const *actor, long target_unit, long now)
{
	struct object_datum *unit = object_try_and_get(actor->meta.unit_index);
	boolean ally = !spec_covenant(actor);
	long best = NONE;
	short k;

	if (!unit)
		return NONE;
	for (k = 0; k < SPEC_SHOTS; k++)
	{
		struct spec_shot const *shot = &spec_shots[k];

		if (shot->unit_index == NONE || shot->tick >= now || now - shot->tick > 2 || shot->tick <= best)
			continue;
		if (ally)
		{
			if (!game_team_is_enemy((word)actor->meta.team_index, (word)shot->team) ||
				distance_squared3d(&unit->object.position, &shot->origin) > SPEC_HEARING_DISTANCE * SPEC_HEARING_DISTANCE)
			{
				continue;
			}
		}
		else
		{
			real_vector3d to;
			real length, along, forward = magnitude3d(&shot->forward);

			if (shot->unit_index != target_unit)
				continue;
			{
				real_point3d centre = unit->object.position;

				centre.z += SPEC_THREAT_CENTRE_HEIGHT;
				vector_from_points3d(&shot->origin, &centre, &to);
			}
			length = magnitude3d(&to);
			along = dot_product3d(&to, &shot->forward) / (forward > 0.0f ? forward : 1.0f);
			if (length > 0.0f && along < SPEC_THREAT_COSINE * length)
				continue;
		}
		best = shot->tick;
	}
	return best;
}

/* spec h2/ai-perception.md P-S1 (measured): close and in front is seen almost at once - asleep Jackals at ~7 wu, 7 deg
off their facing, went 1 -> 8 in 1-4 ticks. A Covenant actor with no target sees a player inside that distance and
angle with a clear line (the structure and scenery) on this tick: this engine's perception (its own times) is left
for everything farther */
H2_ALIGN static void spec_sight_at_once(long actor_index, struct actor_datum *actor)
{
	long players[16];
	short count, i;

	struct spec_actor const *s = spec_actor_get(actor_index);

	/* (only the measured case: an idle (1) Jackal) */
	if (actor->target.target_prop_index != NONE || !spec_covenant(actor) || actor->meta.swarm || actor->meta.dormant ||
		!s || s->kind != SPEC_KIND_JACKAL || s->status != 1)
	{
		return;
	}
	count = player_units(players, 16);
	for (i = 0; i < count; i++)
	{
		struct object_datum *target = object_try_and_get(players[i]);
		real_vector3d to, facing = actor->input.position.body_facing;
		struct collision_result collision;
		real length, flat;
		long prop_index;

		/* (not a camouflaged player: P-S1 was not measured against one) */
		if (!target || TEST_FLAG(target->object.damage_flags, _object_dead_bit) ||
			!TEST_FLAG(_object_mask_unit, target->object.type) || ((struct unit_datum *)target)->unit.active_camouflage > 0.0f ||
			!game_team_is_enemy((word)actor->meta.team_index, (word)target->object.owner_team_index))
		{
			continue;
		}
		vector_from_points3d(&actor->input.position.head_position, &target->object.bounding_sphere_center, &to);
		length = magnitude3d(&to);
		if (length > SPEC_SIGHT_AT_ONCE_DISTANCE || length <= 0.0f)
			continue;
		flat = (real)sqrt(to.i * to.i + to.j * to.j) * (real)sqrt(facing.i * facing.i + facing.j * facing.j);
		if (flat <= 0.0f || (to.i * facing.i + to.j * facing.j) < SPEC_SIGHT_AT_ONCE_COSINE * flat)
			continue;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_objects_scenery_bit), &actor->input.position.head_position, &to, actor->meta.unit_index, &collision))
		{
			continue;
		}
		if (actor->meta.encounter_index != NONE)
			encounter_force_activate(actor->meta.encounter_index);
		prop_index = prop_get_base_by_unit_index(actor_index, players[i], TRUE, FALSE);
		if (prop_index != NONE)
		{
			actor_handle_unit_effect(actor_index, prop_index, 3);   /* (_ai_unit_effect_magic_sight, ai.c) */
			if (h2_state_trace_events_on())
				h2_state_trace_event("sight", actor_index, players[i], length, 0, 0, 0, spec_variant_name(actor));
		}
		return;
	}
}

/* spec h2/ai-model.md R-AS9 (measured): a squad mate within ~2 wu of an actor that sees a target wakes 1 -> 3 in 1-4
ticks (no target yet) */
H2_ALIGN static void spec_wake_squad(long actor_index, long now)
{
	short squad = actor_h2_squad(actor_index);
	struct object_datum *unit = object_try_and_get(actor_get(actor_index)->meta.unit_index);
	struct data_iterator iterator;
	struct actor_datum *other;

	if (squad == NONE || !unit)
		return;
	data_iterator_new(&iterator, actor_data);
	while ((other = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *other_unit;
		struct spec_actor *t;

		if (iterator.datum_index == actor_index || other->meta.unit_index == NONE || !actor_alive(iterator.datum_index) ||
			actor_h2_squad(iterator.datum_index) != squad || !(other_unit = object_try_and_get(other->meta.unit_index)) ||
			distance_squared3d(&other_unit->object.position, &unit->object.position) > SPEC_WAKE_DISTANCE * SPEC_WAKE_DISTANCE)
		{
			continue;
		}
		if ((t = spec_actor_get(iterator.datum_index)) != NULL && t->status == 1 && !t->woken && t->wake_tick == NONE)
			t->wake_tick = now + 1 + DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) % 4;
	}
}

/* (h2_ai.c, leader_dead_retreat) whether another living actor of that type is in the squad (spec h2/ai-grunt.md G-F1:
the squad's leader is its Elite) */
H2_ALIGN static boolean spec_squad_has(long actor_index, short squad, short type, long excluded_unit)
{
	struct data_iterator iterator;
	struct actor_datum *other;

	data_iterator_new(&iterator, actor_data);
	while ((other = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index != actor_index && other->meta.type == type && other->meta.unit_index != excluded_unit &&
			other->meta.unit_index != NONE && actor_alive(iterator.datum_index) && !spec_unit_dead(other->meta.unit_index) &&
			actor_h2_squad(iterator.datum_index) == squad)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* (R-AS10) whether the actor knows a living enemy other than that unit (its props) */
H2_ALIGN static boolean spec_knows_other_enemy(long actor_index, long unit_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	long prop_index;

	for (prop_index = actor->meta.first_prop_index; prop_index != NONE; prop_index = prop_get(prop_index)->next_prop_index)
	{
		struct prop_datum *prop = prop_get(prop_index);

		if (prop->enemy && !prop->dead && prop->unit_index != NONE && prop->unit_index != unit_index && !spec_unit_dead(prop->unit_index))
			return TRUE;
	}
	return FALSE;
}

/* each tick after the actor's perception (h2_ai_magic_sight_update): its status by the spec's rules */
H2_ALIGN static void spec_status_update(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct spec_actor *s = spec_actor_get(actor_index);
	struct spec_timing const *timing;
	struct prop_datum *prop = NULL;
	long now = game_time_get();
	short old, status;

	if (!s || s->updated == now)
		return;
	s->updated = now;
	timing = &spec_timings[s->kind];
	/* (a noise heard last tick: the target given now, R-TK1b - "status 4 on the next tick") */
	if (s->tell_tick != NONE && now >= s->tell_tick)
	{
		if (actor->target.target_prop_index == NONE && s->status <= 3)
			spec_tell_apply(actor_index, s, now);
		else
			s->tell_tick = s->tell_unit = s->tell_source = NONE;
	}
	if (s->wake_tick != NONE && now >= s->wake_tick)
	{
		s->woken = TRUE;
		s->wake_tick = NONE;
	}
	/* (P-S1: close and in front, seen at once) */
	if (actor->target.target_prop_index == NONE && s->status <= 3)
		spec_sight_at_once(actor_index, actor);
	old = status = s->status;
	if (actor->target.target_prop_index != NONE)
		prop = prop_get(actor->target.target_prop_index);
	if (prop && (!prop->enemy || prop->unit_index == NONE))
		prop = NULL;
	/* (R-AS10: an unseen target that died is dropped 150 ticks after its death; a seen one at once) */
	if (prop && (prop->dead || spec_unit_dead(prop->unit_index)))
		prop = NULL;
	if (!prop)
	{
		/* (a heard target given this tick or last: this engine makes it the actor's target a tick later) */
		if (old == 4 && now - s->status_tick <= 2 && s->target_unit != NONE && !spec_unit_dead(s->target_unit))
			return;
		/* (R-AS10, weakened in round 3: the 150 ticks only when nothing else is known - seen for marines in
		cover; another known enemy ends it at once. Only the status is held: this engine drops the target itself
		at once) */
		if (old == 4 && s->target_unit != NONE && spec_unit_dead(s->target_unit) && !spec_knows_other_enemy(actor_index, s->target_unit))
		{
			if (s->dead_tick == NONE)
				s->dead_tick = now;
			/* (found dead on the tick after its death) */
			if (now - s->dead_tick < SPEC_UNSEEN_DEAD_TICKS - 1)
				return;
		}
		status = spec_base_status(s, s->had_target);
		s->target_unit = NONE;
		s->dead_tick = NONE;
	}
	else
	{
		boolean orphan = prop->state >= _prop_state_uninspected_orphan && prop->state <= _prop_state_inspected_orphan;
		boolean sees = !orphan && prop->visibility > _actor_perception_none;
		boolean clear = sees && prop->line_of_sight == _ai_line_of_sight_clear;
		long threat;

		s->target_unit = prop->unit_index;
		s->dead_tick = NONE;
		s->had_target = TRUE;
		/* (R-AS3b/R-AS3c: a counting shot after the last spell starts a 29-tick spell; shots inside it do not extend
		it) */
		if ((threat = spec_threat_tick(actor, prop->unit_index, now)) != NONE && (s->threat_until == NONE || now >= s->threat_until) &&
			(s->threat_until == NONE || threat >= s->threat_until))
		{
			s->threat_tick = threat;
			s->threat_until = threat + 1 + SPEC_THREAT_SPELL;
		}
		if (sees)
			s->seen_tick = now;
		if (sees && (clear || old <= 6))
		{
			/* (R-AS5: the first detection goes straight to 8, never 3 -> 6/7) */
			if (old < 8)
			{
				status = 8;
				s->clear_tick = now;
			}
			/* (R-AS3b/c: 9 from the tick after the shot, for the spell) */
			else if (s->threat_until != NONE && now < s->threat_until)
				status = 9;
			else
				status = 8;
		}
		else if (sees)
		{
			/* (in view, no clear line of fire: 7 visible) */
			status = 7;
		}
		else
		{
			switch (old)
			{
			case 9:
			case 8:
				status = 7;   /* (sight lost: 8/9 -> 7 first - the spec's commonest transitions 8->7, 9->7) */
				s->threat_until = NONE;   /* (R-AS3c: a spell ends at once when the target is lost) */
				break;
			case 7:
				if (now - s->status_tick >= timing->visible)
					status = 6;   /* R-AS1: visible -> certain after exactly 10 ticks */
				break;
			case 6:
			case 5:
				if (now - s->status_tick >= timing->certain)
					status = 4;   /* R-AS2: certain -> uninspected after ~15-16 ticks */
				break;
			case 4:
				break;
			default:
				status = 4;   /* (R-AS5, P-H3: a target it has not seen itself - heard, 1/2/3 -> 4) */
				break;
			}
		}
	}
	if (status != old)
	{
		s->status = status;
		s->status_tick = now;
		if (h2_state_trace_events_on())
			h2_state_trace_event("status", actor_index, s->target_unit, old, status, 0, 0, spec_variant_name(actor));
		/* (R-AS9: its first sighting wakes the squad mates next to it) */
		if (old <= 3 && status >= 7)
			spec_wake_squad(actor_index, now);
	}
}

/* ai-grunt.md G-R2, ai-elite.md E-R1, ai-marine.md M-R1: whether the actor's self-preservation (cover) wants to run now.
-1: not the spec's case (this engine's own rule decides) */
H2_ALIGN static short spec_cover_wanted(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct spec_actor *s = spec_actor_get(actor_index);
	long now = game_time_get();

	if (!s || !spec_on() || actor->emotions.berserk || actor->input.vehicle_passenger || actor->meta.swarm)
		return -1;
	switch (s->kind)
	{
	case SPEC_KIND_ELITE:
		/* (E-R1, measured: cover only with the shield at 0 - every entry in rounds 1-3. E-R10: re-entering cover in the
		same shield-down spell is retail too. "A shieldless Elite type was never seen; do not extend the shield-0
		trigger to characters without a shield": this engine's rule for one) */
		if (actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) ||
			object_get(actor->meta.unit_index)->object.maximum_shield_vitality <= 0.0f)
		{
			return -1;
		}
		return actor->input.shield_vitality <= 0.0f && s->status >= 6;
	case SPEC_KIND_GRUNT:
		/* (G-R2, measured: hit while at status 9, the hit 3-18 ticks before; no body threshold seen) */
		return s->hit_tick != NONE && now - s->hit_tick <= SPEC_GRUNT_HIT_TICKS && s->hit_status == 9;
	case SPEC_KIND_MARINE:
		/* (M-R1, measured: with enemies around a marine's default stance is cover - 1692 cover ticks vs 34 fight - and
		it fires about 10 % of ticks from there. Not done: this engine's cover hides the actor from its target, and
		marines sent to it as their default stance fired in 1 of 21414 cover ticks (01b, b6), told to shoot or not.
		Their own rule decides, as before) */
		return -1;
	default:
		return -1;
	}
}

/* (actions.c, actor_action_allow_cover_seeking) the spec's cover rule for a Halo 2 level's grunts, elites and marines:
1 allow, 0 refuse, -1 this engine's rule */
H2_ALIGN short h2_ai_spec_cover_allowed(
	long actor_index)
{
	if (!spec_on())
		return -1;
	return spec_cover_wanted(actor_index);
}

/* each tick, before the decision loop: grunts have no active cover seeking of their own in this engine (only its
Elites and Jackals ask for it, actor_type_elite.c / actor_type_jackal.c), so the spec's switch asks for it here:
fight -> self-preservation/cover (ai-model.md 3.3, ai-grunt.md G-R2) */
H2_ALIGN static void spec_cover_update(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct spec_actor *s = spec_actor_get(actor_index);

	if (!s || s->kind != SPEC_KIND_GRUNT || actor->meta.dormant ||
		actor->state.action != _actor_action_fight || spec_cover_wanted(actor_index) != 1)
	{
		return;
	}
	actor_action_handle_active_cover_seeking(actor_index, FALSE, FALSE);
}

/* spec h2/answers.md Q8 (measured; corrects ai-model.md 3.3's "8-140"): complete cover bouts (42/43 with the 42/2
step) last, Marines (49): p10 91, median 165, p90 368, range 68-396; Grunts (15): p10 74, median 140, p90 295, range
34-383. Each bout's length is drawn from those quantiles (straight lines between them); this engine's own hiding may end
it sooner. Elites (ai-elite.md E-R10, n=4): they do not wait for the shield - all 4 left with the shield still at 0,
9-41 ticks after the last damage, bouts 6-88 ticks; round 3's table (7 bouts) adds the exits at a full shield and after
~100 ticks without damage: spec_cover_hold. Before (round 1) an Elite whose shield had come back stayed in cover for
the rest of the fight */
struct spec_cover_length
{
	short at[5];   /* (minimum, p10, median, p90, maximum) */
};
static struct spec_cover_length const spec_cover_lengths[] =
{
	{ { 0, 0, 0, 0, 0 } },          /* (other: not held) */
	{ { 34, 74, 140, 295, 383 } },  /* grunt */
	{ { 6, 6, 8, 88, 88 } },        /* elite (the bout's bounds; its end is the hit rule below) */
	{ { 68, 91, 165, 368, 396 } },  /* marine */
	{ { 0, 0, 0, 0, 0 } },          /* jackal (not measured) */
};
#define SPEC_ELITE_COVER_AFTER_HIT_MINIMUM 9
#define SPEC_ELITE_COVER_AFTER_HIT_MAXIMUM 41
#define SPEC_ELITE_COVER_QUIET_TICKS 108
H2_ALIGN static short spec_cover_draw(struct spec_cover_length const *length)
{
	static real const at[5] = { 0.0f, 0.10f, 0.50f, 0.90f, 1.0f };
	real u = spec_random();
	short k;

	for (k = 0; k < 3 && u > at[k + 1]; k++)
		;
	return (short)(length->at[k] + (length->at[k + 1] - length->at[k]) * (u - at[k]) / (at[k + 1] - at[k]) + 0.5f);
}

H2_ALIGN static void spec_cover_hold(long actor_index, struct spec_actor *s, short behaviour)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct spec_cover_length const *length = &spec_cover_lengths[s->kind];
	long now = game_time_get();
	boolean out;

	if (behaviour != SPEC_BEH_COVER || length->at[4] == 0)
	{
		s->cover_tick = NONE;
		return;
	}
	if (s->cover_tick == NONE)
	{
		s->cover_tick = now;
		s->cover_ticks = s->kind == SPEC_KIND_ELITE ?
			(short)(SPEC_ELITE_COVER_AFTER_HIT_MINIMUM + spec_random() * (SPEC_ELITE_COVER_AFTER_HIT_MAXIMUM - SPEC_ELITE_COVER_AFTER_HIT_MINIMUM) + 0.5f) :
			spec_cover_draw(length);
		return;
	}
	if (s->kind == SPEC_KIND_ELITE)
	{
		long since = s->hit_tick != NONE && s->hit_tick > s->cover_tick ? s->hit_tick : s->cover_tick;

		/* (ai-elite.md E-R10 round-3 table and build rule (inferred from 7 bouts): out (a) to fight when its target is
		in view or threatens it - status 8/9 -, a drawn 9..41 ticks after its last damage and at least 6 ticks in
		(Elite B: bouts 8, 8, 6; exits 9, 25, 41 after its last damage), (b) when its shield is full again, on that
		tick (C, D: bouts 379 and 610), (c) ~100 ticks without damage (A: 108 after its last damage, one case). Round
		2's 88-tick bound is gone) */
		out = (now - s->cover_tick >= length->at[0] && s->status >= 8 && now - since >= s->cover_ticks) ||
			actor->input.shield_vitality >= 1.0f || now - since >= SPEC_ELITE_COVER_QUIET_TICKS;
	}
	else
		out = now - s->cover_tick >= s->cover_ticks;
	if (!out)
		return;
	/* (out: the flee done - this engine then hides, or fights -, a hiding guard's wait over) */
	if (actor->state.action == _actor_action_flee)
		actor->state.action_data.flee.done_fleeing = TRUE;
	else if (actor->state.action == _actor_action_guard)
	{
		actor->state.action_data.guard.wait_ticks = 0;
		actor->state.action_data.guard.cower = FALSE;
	}
}

/* spec h2/ai-grunt.md G-F2 (round 3 recount, measured): a flee spell is one unbroken stretch - leader-death spells 184,
355, 373, 384, 425, 432, 502, 596 ticks (median ~400), peer-death spells 207 and 326; no flee -> search -> flee gaps; it
ends through the flee-exit step into search. This engine's flee (its Halo 2 retreat's timeout from the character's
tags, action_flee.c) ended after 30-50 ticks and round 2's re-panic broke it into pieces (h2-build2 r-leader300-b7). Here
the length is drawn when the flee starts, by what started it - the leader's death (panic 8): from the eight spells
(min 184, p10 ~300, median ~400, p90 ~530, max 596); a squad mate's death (panic 3): 207..326 - and given to the retreat
as its timeout, so this engine's flee ends at it, once. Other flees (damage 51, proximity 251, the short danger flee
9-15: G-F1b) keep this engine's length. A spell is counted while the action is flee or the cower after it */
static struct spec_cover_length const spec_flee_length = { { 184, 300, 400, 530, 596 } };
static struct spec_cover_length const spec_peer_flee_length = { { 207, 219, 266, 314, 326 } };
H2_ALIGN static void spec_flee_hold(long actor_index, struct spec_actor *s, short behaviour)
{
	struct actor_datum *actor = actor_get(actor_index);
	long now = game_time_get();

	if (s->kind != SPEC_KIND_GRUNT)
		return;
	if (behaviour == SPEC_BEH_FLEE)
	{
		if (s->flee_tick == NONE)
		{
			short panic = actor->state.action == _actor_action_flee ? actor->state.action_data.flee.panic_type : actor->stimuli.panic_type;

			s->flee_tick = now;
			s->flee_ticks = panic == 8 ? spec_cover_draw(&spec_flee_length) : panic == 3 ? spec_cover_draw(&spec_peer_flee_length) : 0;
		}
		/* (any other flee - danger, damage, proximity: this engine's length - ends by the longest spell the spec saw,
		596 ticks: one Grunt hit while fighting fled 1005 ticks to the run's end, h2-build3 r-leader_other-d10) */
		if (s->flee_ticks <= 0)
		{
			if (now - s->flee_tick >= SPEC_FLEE_LONGEST)
			{
				actor->stimuli.panic_type = 0;
				if (actor->state.action == _actor_action_flee)
					actor->state.action_data.flee.done_fleeing = TRUE;
			}
			return;
		}
		/* (the retreat's timeout: what is left of the drawn length) */
		if (actor->state.action == _actor_action_flee && actor->state.action_data.flee.h2_retreat)
		{
			long left = s->flee_ticks - (now - s->flee_tick);

			actor->state.action_data.flee.h2_retreat_timeout_ticks = (short)(left > 1 ? left : 1);
			if (actor->state.action_data.flee.h2_retreat_forced_ticks > actor->state.action_data.flee.h2_retreat_timeout_ticks)
				actor->state.action_data.flee.h2_retreat_forced_ticks = actor->state.action_data.flee.h2_retreat_timeout_ticks;
		}
		/* (its time up: the flee - or the cower after it - over) */
		if (now - s->flee_tick >= s->flee_ticks)
		{
			actor->stimuli.panic_type = 0;
			if (actor->state.action == _actor_action_flee)
				actor->state.action_data.flee.done_fleeing = TRUE;
			else if (actor->state.action == _actor_action_guard)
			{
				actor->state.action_data.guard.wait_ticks = 0;
				actor->state.action_data.guard.cower = FALSE;
			}
		}
		return;
	}
	s->flee_tick = NONE;
}

/* the status an actor has by the spec (fallback: the one read off this engine's target type) */
H2_ALIGN static short spec_status_of(long actor_index, short fallback)
{
	struct spec_actor *s;

	if (!spec_on() || !(s = spec_actor_get(actor_index)))
		return fallback;
	return s->status;
}

/* (h2_ai_magic_sight_update) the spec's per-tick work for one actor, and its behaviour change logged */
H2_ALIGN static void spec_actor_update(long actor_index)
{
	struct spec_actor *s;
	short behaviour;

	if (!rt.loaded || !(s = spec_actor_get(actor_index)))
		return;
	if (spec_on())
	{
		spec_status_update(actor_index);
		spec_cover_update(actor_index);
	}
	behaviour = spec_behaviour_of(actor_index);
	if (spec_on())
	{
		spec_cover_hold(actor_index, s, behaviour);
		spec_flee_hold(actor_index, s, behaviour);
	}
	if (behaviour != s->behaviour)
	{
		if (h2_state_trace_events_on())
		{
			char text[96];

			snprintf(text, sizeof(text), "%s>%s %s", s->behaviour != NONE ? spec_behaviour_names[s->behaviour] : "-",
				spec_behaviour_names[behaviour], spec_variant_name(actor_get(actor_index)));
			h2_state_trace_event("beh", actor_index, NONE, s->behaviour, behaviour, actor_get(actor_index)->input.shield_vitality,
				actor_get(actor_index)->input.body_vitality, text);
		}
		s->behaviour = behaviour;
	}
}

/* (h2_ai_fire_log_hit) a unit of an actor damaged: when, at which status (ai-grunt.md G-R2) */
H2_ALIGN static void spec_actor_hit(long actor_index)
{
	struct spec_actor *s = spec_actor_get(actor_index);

	if (!s)
		return;
	s->hit_tick = game_time_get();
	s->hit_status = spec_on() ? s->status : NONE;
	/* (spec h2/ai-model.md R-AS3c, build note: "keep it [9] while the actor keeps taking damage" - inferred from the
	01b spells under sustained fire) */
	if (spec_on() && s->status == 9 && s->threat_until != NONE && s->threat_until < s->hit_tick + 1 + SPEC_THREAT_SPELL)
		s->threat_until = s->hit_tick + 1 + SPEC_THREAT_SPELL;
}

/* (h2_state_trace.c, HALO_STATE_TRACE_ACTORS) one actor's row: FALSE when it is not a Halo 2 level's actor.
Columns: character,squad,team,x,y,z,speed,status,beh,action,target,distance,body,shield,fire_state */
H2_ALIGN boolean h2_ai_spec_actor_row(
	long actor_index,
	char *out,
	size_t size)
{
	struct actor_datum *actor;
	struct object_datum *unit;
	short squad, status;
	real speed, distance = -1.0f;
	long target = NONE;

	if (!rt.loaded || !(actor = actor_try_and_get(actor_index)) || actor->meta.unit_index == NONE ||
		!(unit = object_try_and_get(actor->meta.unit_index)))
	{
		return FALSE;
	}
	squad = actor_h2_squad(actor_index);
	status = actor_combat_status(actor_index);
	speed = (real)sqrt(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
		unit->object.translational_velocity.j * unit->object.translational_velocity.j) * 30.0f;
	if (actor->target.target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_get(actor->target.target_prop_index);
		real_point3d at;

		target = prop->unit_index;
		if (target != NONE && object_try_and_get(target))
		{
			object_get_origin(target, &at);
			distance = (real)sqrt(distance_squared3d(&at, &unit->object.position));
		}
	}
	snprintf(out, size, "%s,%s,%d,%.4f,%.4f,%.4f,%.3f,%d,%s,%d,%ld,%.3f,%.4f,%.4f,%d,%ld,%d",
		spec_variant_name(actor), squad != NONE ? rt.squads[squad].name : "-", (int)actor->meta.team_index,
		unit->object.position.x, unit->object.position.y, unit->object.position.z, speed, (int)status,
		spec_behaviour_names[spec_behaviour_of(actor_index)], (int)actor->state.action, target, distance,
		unit->object.body_vitality, unit->object.shield_vitality, (int)actor->control.fire_state, actor->meta.unit_index,
		/* (crouching: ai-jackal-brute.md J-R1's measure) */
		unit->object.type == _object_type_biped && ((struct biped_datum *)unit)->biped.crouch > 0.5f);
	return TRUE;
}

/* ---------- AI fire cadence per weapon (spec h2/weapons.md table and W-1; ai-elite.md E-R4/E-R5, ai-grunt.md G-R4,
ai-marine.md M-R4..M-R7)

A Halo 2 level's actor firing one of these weapons fires bursts as the spec counted them in the retail game: the rounds
in a burst drawn from the spec's counts, the rounds the spec's interval apart (the plasma rifle alternating 4 and 5
ticks: W-1, 6.67 rounds a second), the pause between bursts drawn from the spec's quantiles (p10, p25, median, p75,
p90; a quantile the spec does not give is the nearest one it gives). This engine's burst (its duration, its rate,
its separation) is replaced only for these weapons; any other keeps the character's firing pattern as before. */

struct spec_cadence
{
	char const *weapon;      /* (the held weapon's tag name ends with it) */
	short interval[2];       /* ticks between rounds in a burst, alternating */
	short rounds[10];        /* rounds in a burst ... */
	short weights[10];       /* ... and how often the spec counted each (0 ends the list) */
	short pause[5];          /* pause between bursts: p10, p25, median, p75, p90 (ticks) */
	boolean held;            /* (the trigger held through the burst, the weapon's own rate pacing the rounds: automatic weapons) */
};

static struct spec_cadence const spec_cadences[] =
{
	/* weapons.md: plasma rifle (Elite) - 6: 49, 7: 33, 5: 15, 3: 11 of 136; 4 or 5 ticks alternating; pause p10 20,
	median 26, p75 68, p90 99 (p25 23: ai-elite.md E-R4) */
	{ "plasma_rifle", { 4, 5 }, { 6, 7, 5, 3 }, { 49, 33, 15, 11 }, { 20, 23, 26, 68, 99 }, TRUE },
	/* weapons.md: plasma pistol (Grunt, Elite) - 3: 245, 2: 108, 1: 50, 4: 40 of 450; 6-8 ticks, 7 most common;
	pause p10 30, p25 35, median 40, p75 46, p90 78 */
	{ "plasma_pistol", { 7, 7 }, { 3, 2, 1, 4 }, { 245, 108, 50, 40 }, { 30, 35, 40, 46, 78 }, FALSE },
	/* weapons.md / ai-marine.md M-R4: battle rifle (marine) - always 3, 2 ticks; pause p10 17, p25 21, median 28,
	p75 48 (no p90 given: p75's) */
	{ "battle_rifle", { 2, 2 }, { 3 }, { 107 }, { 17, 21, 28, 48, 48 }, TRUE },
	/* weapons.md: human turret AP (Johnson) - median 3 (118 of 158); 5 ticks; pause p25 45, median 50, p75 81 (the
	other quantiles not given: the nearest given). The seated gunner's weapon is the turret's gun; its trigger tapped
	5 ticks apart (held, it fired 24-34 rounds 2 ticks apart) */
	{ "h_turret_mp gun", { 5, 5 }, { 3 }, { 118 }, { 45, 45, 50, 81, 81 }, FALSE },
	/* weapons.md / M-R5: SMG (marine) - 2-11, 11 most common (7 of 15; the other 8 not broken down: spread over
	2..10 here); 2 ticks; pause median 194 (no other quantile given) */
	{ "smg", { 2, 2 }, { 11, 2, 3, 4, 5, 6, 7, 8, 9, 10 }, { 7, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, { 194, 194, 194, 194, 194 }, TRUE },
	/* weapons.md / M-R6: magnum (marine_dress) - 1-7, 2 most common (no counts: 2 drawn half the time, the rest
	spread); 8-13 ticks (10 here); pause median 93 */
	{ "magnum", { 10, 10 }, { 2, 1, 3, 4, 5, 6, 7 }, { 6, 1, 1, 1, 1, 1, 1 }, { 93, 93, 93, 93, 93 }, FALSE },
};

H2_ALIGN static struct spec_cadence const *spec_cadence_of(long actor_index)
{
	long held;
	char const *name;
	size_t length, k;

	struct spec_actor *s;

	if (!spec_on() || !actor_try_and_get(actor_index) || (held = actor_get_weapon(actor_index)) == NONE ||
		!object_try_and_get(held) || !(s = spec_actor_get(actor_index)))
	{
		return NULL;
	}
	/* (the row found for this weapon before: no name compares a tick) */
	if (s->cadence_weapon == held)
		return s->cadence != NONE ? &spec_cadences[s->cadence] : NULL;
	s->cadence_weapon = held;
	s->cadence = NONE;
	name = tag_get_name(object_get(held)->definition_index);
	if (!name || !strstr(name, "h2\\"))
		return NULL;
	length = strlen(name);
	for (k = 0; k < NUMBEROF(spec_cadences); k++)
	{
		size_t n = strlen(spec_cadences[k].weapon);

		if (length >= n && !strcmp(name + length - n, spec_cadences[k].weapon))
		{
			s->cadence = (short)k;
			return &spec_cadences[k];
		}
	}
	return NULL;
}

H2_ALIGN static real spec_random(void)
{
	return real_seed_random(get_global_random_seed_address());
}

/* (actor_combat.c, a burst begins) its rounds drawn: the burst lasts until its last round has gone */
H2_ALIGN void h2_ai_spec_burst_begin(
	long actor_index)
{
	struct spec_cadence const *c = spec_cadence_of(actor_index);
	struct spec_actor *s = spec_actor_get(actor_index);
	struct actor_datum *actor;
	long total = 0, pick;
	short k, rounds = 1, ticks = 0;

	if (!c || !s)
		return;
	actor = actor_get(actor_index);
	for (k = 0; k < (short)NUMBEROF(c->weights) && c->weights[k]; k++)
		total += c->weights[k];
	pick = (long)(spec_random() * (real)total);
	for (k = 0; k < (short)NUMBEROF(c->weights) && c->weights[k]; k++)
	{
		if (pick < c->weights[k])
		{
			rounds = c->rounds[k];
			break;
		}
		pick -= c->weights[k];
	}
	for (k = 0; k < rounds - 1; k++)
		ticks += c->interval[k & 1];
	s->burst_shot = 0;
	/* (the first round at once, the last one inside the burst) */
	actor->control.trigger_delay_timer = 0;
	actor->control.fire_state_timer = ticks + 1;
}

/* (actor_combat.c, a burst over) the pause drawn from the spec's quantiles */
H2_ALIGN void h2_ai_spec_burst_pause(
	long actor_index)
{
	static real const at[5] = { 0.10f, 0.25f, 0.50f, 0.75f, 0.90f };
	struct spec_cadence const *c = spec_cadence_of(actor_index);
	real u, ticks;
	short k;

	if (!c)
		return;
	u = spec_random();
	if (u <= at[0])
		ticks = c->pause[0];
	else if (u >= at[4])
		ticks = c->pause[4];
	else
	{
		for (k = 0; k < 4 && u > at[k + 1]; k++)
			;
		ticks = c->pause[k] + (c->pause[k + 1] - c->pause[k]) * (u - at[k]) / (at[k + 1] - at[k]);
	}
	actor_get(actor_index)->control.fire_state_timer = (short)(ticks + 0.5f);
}

/* (actor_combat.c, the trigger in a burst) 0: held through the burst (an automatic weapon: the plasma rifle's tapped
trigger, 4 ticks apart, came before its rate let it fire and every other press was lost - 9 ticks between rounds) */
H2_ALIGN real h2_ai_spec_rate_of_fire(
	long actor_index,
	real rate_of_fire)
{
	struct spec_cadence const *c = spec_cadence_of(actor_index);

	if (!c)
		return rate_of_fire;
	if (c->held)
		return 0.0f;
	return 30.0f / (real)c->interval[0];
}

/* (actor_combat.c, a round fired in a burst) the ticks to the next round */
H2_ALIGN short h2_ai_spec_trigger_delay(
	long actor_index,
	short ticks)
{
	struct spec_cadence const *c = spec_cadence_of(actor_index);
	struct spec_actor *s = spec_actor_get(actor_index);

	if (!c || !s)
		return ticks;
	return c->interval[(s->burst_shot++) & 1];
}

/* spec h2/combat-damage.md D-19 / ai-elite.md E-V2 (round 3): a campaign Elite's shield waits its character's own delay
after the last damage, then refills at its own rate - "delay = tag seconds x 30 (+1 tick), rate = 1 / (tag recharge
seconds x 30) of the full shield per tick": elite_major measured (first rise 301 ticks after the hit, then 1/120 a tick;
tags 10 s / 4 s), the minor elite's refill 1/180 measured (round 1) and its delay the tag's 15 s ("no rise within 155
ticks" in any natural fight), elite_ultra 5 s / 2 s (tags), Jackals 12 s / 2 s (tags). This engine counts the delay
from the hit and rises on the tick after it ends (the player's 5 s gave 151, measured as the retail 151): the ticks
here are the tag seconds x 30. Before (rounds 1-2) every Elite rose 151 ticks after damage, at 1/180 */
struct spec_shield
{
	short kind, rank;
	short delay;     /* ticks */
	short refill;    /* ticks for a full shield */
};
static struct spec_shield const spec_shields[] =
{
	{ SPEC_KIND_ELITE, SPEC_RANK_PLAIN, 15 * 30, 6 * 30 },
	{ SPEC_KIND_ELITE, SPEC_RANK_MAJOR, 10 * 30, 4 * 30 },
	{ SPEC_KIND_ELITE, SPEC_RANK_ULTRA, 5 * 30, 2 * 30 },
	{ SPEC_KIND_JACKAL, SPEC_RANK_PLAIN, 12 * 30, 2 * 30 },
	{ SPEC_KIND_JACKAL, SPEC_RANK_MAJOR, 12 * 30, 2 * 30 },
	{ SPEC_KIND_JACKAL, SPEC_RANK_ULTRA, 12 * 30, 2 * 30 },
};

H2_ALIGN static struct spec_shield const *spec_shield_of(long object_index)
{
	struct object_datum *object;
	struct spec_actor *s;
	long actor_index;
	size_t k;

	if (!spec_on() || !(object = object_try_and_get(object_index)) || !TEST_FLAG(_object_mask_unit, object->object.type) ||
		(actor_index = ((struct unit_datum *)object)->unit.actor_index) == NONE || !(s = spec_actor_get(actor_index)))
	{
		return NULL;
	}
	/* (combined build, the Fable milestone A audit's A-6: the plain row is the minor Elite's, which the spec measured;
	an Elite of another character - stealth, spec-ops, honor guard, zealot, heretic: a variant named "elite_<other>" -
	keeps its tag's shield timing. HALO_H2_SPEC_SHIELDS_ALL_ELITES=1: every non-major/ultra Elite, as round 3) */
	if (s->kind == SPEC_KIND_ELITE && s->rank == SPEC_RANK_PLAIN &&
		!(getenv("HALO_H2_SPEC_SHIELDS_ALL_ELITES") && atoi(getenv("HALO_H2_SPEC_SHIELDS_ALL_ELITES"))))
	{
		struct actor_datum *actor = actor_try_and_get(actor_index);
		char const *name = actor ? spec_variant_name(actor) : "-";
		char const *rank = strchr(name, '_'), *space = strchr(name, ' ');

		if (rank && (!space || rank < space) && strncmp(rank, "_minor", 6))
			return NULL;
	}
	for (k = 0; k < NUMBEROF(spec_shields); k++)
	{
		if (spec_shields[k].kind == s->kind && spec_shields[k].rank == s->rank)
			return &spec_shields[k];
	}
	return NULL;
}

/* (damage.c, a shield damaged: its stun ticks) the character's delay */
H2_ALIGN short h2_ai_spec_shield_delay(
	long object_index,
	short ticks)
{
	struct spec_shield const *shield = spec_shield_of(object_index);

	return shield ? shield->delay : ticks;
}

/* (damage.c, a shield recharging) the character's refill a tick (this engine's difficulty factor on top kept: 1 on
Normal) */
H2_ALIGN real h2_ai_spec_shield_recharge(
	long object_index,
	real base,
	real velocity)
{
	struct spec_shield const *shield = spec_shield_of(object_index);

	if (!shield || base <= 0.0f)
		return velocity;
	return velocity / base * (1.0f / (real)shield->refill);
}

/* (bipeds.c, a biped's ground movement) an AI unit's run speed by character: spec h2/ai-marine.md (Movement: marines
run at one fixed 2.06 wu/s - the 90th percentile and the max both 2.06) and ai-elite.md (Movement: median 2.0-2.1,
90th percentile 2.53, top 2.6-2.9 wu/s; faster than grunts and marines). This engine moves every biped at the player's
run speed (Halo 2's 2.25); a Grunt's top in the spec, 2.15-2.3, is that already. The Elite's run here is the bottom of
its measured top, 2.6 (its moving median comes out near the spec's: see the round's results). Grunts' and others' 1.
(h2-build4) spec h2/animation.md AN-14 / AN-AI (section 4) replaces that: every AI move cycle plays at 1.00 frame an
update, so each animation has one speed - the unit's move animation then gives it. h2-build5 (audit M-2): OFF by default
(HALO_H2_SPEC_AI_SPEEDS=1 on) until a trace shows the speeds per animation in this engine: work/h2-build5/impl.md */
#define SPEC_MARINE_RUN_SPEED 2.06f
#define SPEC_ELITE_RUN_SPEED 2.6f

/* (spec h2/animation.md section 4, measured wu/s) the speed of the move animation the unit plays, by character and
animation name; 0 none known (the engine's own) */
H2_ALIGN static real spec_animation_speed(short kind, char const *variant, char const *animation)
{
	boolean back = strstr(animation, "move_back") != NULL, side = strstr(animation, "move_left") || strstr(animation, "move_right");

	if (kind == SPEC_KIND_GRUNT)
	{
		if (!strncmp(animation, "flee:", 5))
			return 1.78f;                       /* flee:pistol:move_front, 668 updates */
		if (!strncmp(animation, "crouch:", 7))
			return walk_switch_on(5) ? 0.25f : 0.27f;                 /* (R6-2: 0.25, n 941) */
		if (!strncmp(animation, "patrol:", 7))
			return 0.43f;
		if (back)
			return 0.99f;
		if (side)
			return strstr(animation, "move_left") ? 0.98f : 0.91f;      /* left 0.98, right 0.87-0.95 */
		if (strstr(animation, "move_front"))
			return walk_switch_on(5) ? (strstr(animation, ":var2") ? 1.310f : strstr(animation, ":var1") ? 1.254f : 1.046f) :
				(strstr(animation, ":var2") ? 1.31f : strstr(animation, ":var1") ? 1.26f : 1.04f);
		return 0.0f;
	}
	if (kind == SPEC_KIND_ELITE)
		return strstr(animation, "move_front") ? (walk_switch_on(5) ? 2.09f : 2.07f) : 0.0f;   /* combat move_front (pistol) 2.07 (R6-2: 2.09); back ~2.8 n = 14 only */
	/* (h2-build8, R6-2: the marine's patrol walk 0.592 (patrol:unarmed:move_front, 32 frames), crouch 0.36, combat 2.059) */
	if (kind == SPEC_KIND_MARINE && walk_switch_on(5))
		return !strncmp(animation, "patrol:", 7) && strstr(animation, "move_") ? 0.592f : !strncmp(animation, "crouch:", 7) &&
			strstr(animation, "move_front") ? 0.36f : strstr(animation, "move_front") ? 2.059f : 0.0f;
	if (kind == SPEC_KIND_MARINE)
		return strstr(animation, "move_front") ? 2.06f : 0.0f;
	if (kind == SPEC_KIND_JACKAL)
		return !strncmp(animation, "patrol:", 7) && strstr(animation, "move_") ? 0.53f : 0.0f;
	if (!strncmp(variant, "hunter", 6))
		return back ? 0.44f : strstr(animation, "move_front") ? 0.50f : 0.0f;
	return 0.0f;
}

H2_ALIGN real h2_ai_spec_speed_scale(
	long unit_index,
	real run_forward_speed)
{
	struct object_datum *object;
	struct actor_datum *actor;
	long actor_index;
	short kind;
	static int by_animation = -1;

	if (!spec_on() || run_forward_speed <= 0.0f || !(object = object_try_and_get(unit_index)) ||
		!TEST_FLAG(_object_mask_unit, object->object.type) || ((struct unit_datum *)object)->unit.player_index != NONE ||
		(actor_index = ((struct unit_datum *)object)->unit.actor_index) == NONE || !(actor = actor_try_and_get(actor_index)))
	{
		return 1.0f;
	}
	kind = spec_actor_get(actor_index) ? spec_actor_get(actor_index)->kind : SPEC_KIND_OTHER;
	if (by_animation < 0)
		by_animation = getenv("HALO_H2_SPEC_AI_SPEEDS") ? atoi(getenv("HALO_H2_SPEC_AI_SPEEDS")) != 0 : walk_switch_on(5);
	/* (h2-build8, HALO_H2_WALK_SPEED - answers.md R6-2 / AM-R11: an AI's move speed is its move animation's own motion at
	one frame an update. In the alert stance bipeds.c moves it at the globals' walking speed, not the run speed: the
	animation's speed is taken over that. A marine walking (scripted or idle, the 01a walk) goes 0.592 - the port had
	0.47, the Marine's run scale on the 0.512 walk) */
	if (walk_switch_on(4) && ((struct unit_datum *)object)->unit.animation.base_seat_index == _unit_base_seat_alert)
	{
		struct game_globals_player_information const *globals = TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->player_information, 0,
			struct game_globals_player_information);
		real walk = kind == SPEC_KIND_MARINE ? 0.592f : 0.0f;

		/* (audit M-2: other characters' walks by the table only with HALO_H2_WALK_SPEED=1 - not proven here) */
		if (walk_switch_on(5) && object->object.animation.animation_graph_index != NONE && object->object.animation.state.index >= 0)
		{
			struct animation_graph *graph = animation_graph_definition_get(object->object.animation.animation_graph_index);

			if (object->object.animation.state.index < graph->animations.count)
			{
				real by_name = spec_animation_speed(kind, spec_variant_name(actor),
					TAG_BLOCK_GET_ELEMENT(&graph->animations, object->object.animation.state.index, struct animation)->name);

				if (by_name > 0.0f && by_name < 1.0f)
					walk = by_name;
			}
		}
		if (walk > 0.0f && globals->walking_speed > 0.01f)
			return walk / globals->walking_speed;
	}
	if (by_animation && object->object.animation.animation_graph_index != NONE && object->object.animation.state.index >= 0)
	{
		struct animation_graph *graph = animation_graph_definition_get(object->object.animation.animation_graph_index);

		if (object->object.animation.state.index < graph->animations.count)
		{
			char const *name = TAG_BLOCK_GET_ELEMENT(&graph->animations, object->object.animation.state.index, struct animation)->name;
			real speed = spec_animation_speed(kind, spec_variant_name(actor), name);

			/* (the engine moves it at the player's forward run, or back / sideways run - Halo 2's 2.25 / 2.0 / 2.0 -
			times this) */
			if (speed > 0.0f)
				return speed / (strstr(name, "move_front") || !strncmp(name, "flee:", 5) ? run_forward_speed : 2.0f);
			if (kind == SPEC_KIND_MARINE || kind == SPEC_KIND_ELITE || kind == SPEC_KIND_GRUNT)
				return kind == SPEC_KIND_MARINE ? SPEC_MARINE_RUN_SPEED / run_forward_speed : kind == SPEC_KIND_ELITE ?
					2.07f / run_forward_speed : 1.04f / run_forward_speed;
		}
	}
	if (kind == SPEC_KIND_MARINE)
		return SPEC_MARINE_RUN_SPEED / run_forward_speed;
	if (kind == SPEC_KIND_ELITE)
		return SPEC_ELITE_RUN_SPEED / run_forward_speed;
	return 1.0f;
}

/* (h2-build8, h2_ai_walk.inc) AM-R3 / R6-4: the speed of the move an actor is about to start - its stance's move
animation's (alert: the walk, else the combat run), for the corner push-out of a plan made at rest */
H2_ALIGN static real spec_move_speed_ahead(long actor_index, long unit_index)
{
	struct actor_datum *actor = actor_try_and_get(actor_index);
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	short kind = actor && spec_actor_get(actor_index) ? spec_actor_get(actor_index)->kind : SPEC_KIND_OTHER;
	boolean walking = unit && unit->unit.animation.base_seat_index == _unit_base_seat_alert;

	if (kind == SPEC_KIND_MARINE)
		return walking ? 0.592f : 2.059f;
	if (kind == SPEC_KIND_GRUNT)
		return walking ? 0.43f : 1.046f;
	if (kind == SPEC_KIND_ELITE)
		return 2.09f;
	if (kind == SPEC_KIND_JACKAL)
		return walking ? 0.53f : 2.78f;
	return 1.0f;   /* (other characters: 1.0 wu/s, INFERRED) */
}

/* (h2-build8, h2_ai_walk.inc) AM-R13 / R6-4: an actor's stop distance on foot - the Elite 0.30 (measured), the others 0.2
(INFERRED: Grunt 0.10-0.19 and Marine 0.11-0.27 measured rests; AM-R13 medians 0.17 / 0.14) */
H2_ALIGN static real spec_stop_distance(long actor_index)
{
	return spec_actor_get(actor_index) && spec_actor_get(actor_index)->kind == SPEC_KIND_ELITE ? 0.30f : 0.2f;
}

/* spec h2/combat-damage.md D-1/D-3 and ai-marine.md M-V1 (measured, Normal): an AI's round does the spec's points -
plasma pistol 4.9 to a body and 7.35 to a shield, plasma rifle 7.0 and 10.5 - to the player, to Elites' shields and to
Marines on foot alike ("plain marines on foot took full damage"). Here an AI's burst carried its character's firing
pattern damage modifier (a Grunt's plasma pistol bolt did 2.94 to a Marine, an Elite's plasma rifle bolt 3.5), and a
Covenant round on a Covenant had the difficulty's enemy-damage factor taken back off (4.2 to a Grunt): with the spec on,
neither (actor_combat.c, damage.c). TRUE: a Halo 2 level with the spec's rules */
H2_ALIGN boolean h2_ai_spec_full_damage(void)
{
	return spec_on();
}

/* (actors.c, an actor's unit given its vitality) spec h2/combat-damage.md D-11b (measured on Legendary): the characters'
Legendary vitality - grunt_major 75 body, elite_major 60 / 150 (tags: grunt 40, jackal 60/60, jackal_major 90/90,
elite 45/105, brute 250, marine 150); the player stays 30 / 70. The character's Legendary body and shield (its vitality
block, h2_ai.c's variant) in place of its Normal ones; a character without them keeps its Normal ones. Before, every
difficulty placed the Normal values (03a on Legendary: elite_major 45/105, grunt_major 50). Heroic is not in the spec:
left at the Normal values */
H2_ALIGN void h2_ai_spec_legendary_vitality(
	long unit_index,
	struct actor_variant_definition const *variant)
{
	real body = ((float const *)variant->unused2)[0], shield = ((float const *)variant->unused2)[1];

	if (!spec_on() || game_difficulty_level_get() != _game_difficulty_level_impossible || (body <= 0.0f && shield <= 0.0f))
		return;
	object_initialize_vitality(unit_index, &body, &shield);
}

/* (actors.c, a unit's effect on an actor: its shooting heard) spec h2/ai-perception.md P-H1 (measured): a battle-rifle
burst is heard to ~22 wu - no actor at 23.1 wu or more reacted (10 actors in 4 runs). This engine's own hearing of a
shot reached the Drones and Elites 25-36 wu away (03a, h2-build2 r-hear-b7: 3 -> 4 two ticks after the player's burst
at 26 wu). A Covenant actor does not hear a shot farther than the spec's reach (the spec's own noise rule,
h2_ai_spec_shot, tells those within it). TRUE: deaf to it */
H2_ALIGN boolean h2_ai_spec_deaf_to(
	long actor_index,
	long prop_index,
	short effect_type)
{
	struct actor_datum *actor;
	struct prop_datum *prop;
	struct object_datum *hearer, *shooter;

	/* (h3-ai2: a Halo 3 level's hearing, spec h3/ai-perception.md P-3 - h3_ai_round2.c) */
	if (__extension__ ({ boolean h3_level_direct_loaded(void); h3_level_direct_loaded(); }))
	{
		boolean h3_ai2_deaf_to(long actor_index, long prop_index, short effect_type);

		return h3_ai2_deaf_to(actor_index, prop_index, effect_type);
	}
	if (effect_type != 1 /* (_ai_unit_effect_shooting) */ || !spec_on() || !(actor = actor_try_and_get(actor_index)) ||
		!spec_covenant(actor) || actor->meta.unit_index == NONE || !(hearer = object_try_and_get(actor->meta.unit_index)))
	{
		return FALSE;
	}
	prop = prop_get(prop_index);
	if (!prop || prop->unit_index == NONE || !(shooter = object_try_and_get(prop->unit_index)))
		return FALSE;
	return distance_squared3d(&hearer->object.position, &shooter->object.position) > SPEC_HEARING_DISTANCE * SPEC_HEARING_DISTANCE;
}

/* (h2_ai.c, leader_dead_retreat: a Grunt that fled at its leader's death) spec h2/ai-grunt.md G-F2 (measured): "one
grenade on the way out" - in 3 of 4 round-2 leader kills one Grunt threw a plasma grenade on the very tick of the
leader's death (tag retreat grenade chance 1.0 for grunts); G-F1: the decision 1 tick after the death in 3 of 4 and 2
of 5 kills. Every fleeing Grunt of the squad is a candidate; the first whose throw finds a target throws (this
engine's grenade test: target, friends in the way, trajectory), the rest do not */
static long spec_grenade_thrown_for = NONE;
H2_ALIGN static void spec_leader_grenade(long actor_index, long threat)
{
	struct spec_actor *s = spec_actor_get(actor_index);

	if (s && s->kind == SPEC_KIND_GRUNT)
	{
		s->grenade_tick = game_time_get();
		/* (G-F1: "on the tick after the Elite's death (+1 tick in every case)": a panic put on at the death started
		this engine's flee 2-3 ticks later at its next decision (h2-build3 r-leader_e1_cov_inf2_3-d6), or on the death
		tick itself when forced there (c1) - here the panic is put on and the flee forced on the next tick, in
		spec_actor_orders) */
		s->panic_tick = game_time_get();
		s->panic_prop = threat;
	}
}

H2_ALIGN static boolean spec_retreat_grenade_planned(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct actor_variant_definition *variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	real_point3d target;
	long prop_index, ignore_index;

	return variant->grenade_combat.grenade_type != NONE &&
		actor_combat_find_grenade_target(actor_index, &target, &prop_index, &ignore_index) &&
		actor_combat_plan_grenade_trajectory(actor_index, variant->grenade_combat.trajectory_type, &target, prop_index, ignore_index);
}

/* (h2_ai.c, h2_ai_actor_orders: every actor's orders, each tick) the candidate's throw */
H2_ALIGN static void spec_actor_orders(long actor_index)
{
	struct spec_actor *s;
	struct actor_datum *actor;
	long now = game_time_get();

	if (!spec_on() || !(s = spec_actor_get(actor_index)))
		return;
	actor = actor_get(actor_index);
	if (s->panic_tick != NONE && now > s->panic_tick)
	{
		extern boolean actor_action_try_to_panic(long actor_index, short panic_type, long panic_prop_index, boolean force_flee_transition);

		/* (the Fable milestone A audit's A-8: not a Grunt in a seat - a turret, a vehicle - nor one a command script
		holds; the spec measured Grunts on foot) */
		if (actor->stimuli.panic_type < 8 && actor->input.vehicle_index == NONE && !command_script_of_actor(actor_index) &&
			!(actor->meta.unit_index != NONE && object_try_and_get(actor->meta.unit_index) &&
			object_get(actor->meta.unit_index)->object.parent_object_index != NONE))
		{
			actor->stimuli.panic_type = 8;
			actor->stimuli.panic_prop_index = s->panic_prop;
			if (actor->state.action != _actor_action_flee)
				actor_action_try_to_panic(actor_index, 8, s->panic_prop, TRUE);
		}
		s->panic_tick = NONE;
	}
	if (s->grenade_tick == NONE)
		return;
	if (now - s->grenade_tick > 2 || spec_grenade_thrown_for == s->grenade_tick || actor->meta.unit_index == NONE ||
		actor->input.vehicle_index != NONE)
	{
		s->grenade_tick = NONE;
		return;
	}
	/* (this engine's test, or - the retreat grenade, tag chance 1.0 - its target and trajectory alone: its enemy count
	near the target found 0 enemies for every candidate at status 4, decision 7, h2-build3 r-leader_e1_cov_inf2_3-d6) */
	if (actor_action_test_grenade(actor_index) || spec_retreat_grenade_planned(actor_index))
	{
		actor->orders.combat.throw_grenade = TRUE;
		spec_grenade_thrown_for = s->grenade_tick;
		s->grenade_tick = NONE;
		if (h2_state_trace_events_on())
			h2_state_trace_event("grenade", actor_index, NONE, 0, 0, 0, 0, spec_variant_name(actor));
	}
	else if (h2_state_trace_events_on())
	{
		/* (why not: this engine's grenade decision code - 5 encounter timeout, 7 too few enemies, 8 friends in the
		way, 9 no trajectory, other: no target) */
		h2_state_trace_event("nogrenade", actor_index, NONE, ACTOR_DEBUG_INFO_GET(actor_index)->grenade_decision, now - s->grenade_tick,
			actor->state.action, 0, spec_variant_name(actor));
	}
}

/* (h2_ai.c, a level loaded) the spec layer's per-actor and per-shot state cleared: nothing carried from the last
level (an index from an old level must not match a new actor or shooter) */
H2_ALIGN static void spec_reset(void)
{
	short k;

	for (k = 0; k < RT_MAXIMUM_ACTORS; k++)
	{
		memset(&spec_actors[k], 0, sizeof(spec_actors[k]));
		spec_actors[k].actor_index = NONE;
	}
	for (k = 0; k < SPEC_SHOTS; k++)
	{
		memset(&spec_shots[k], 0, sizeof(spec_shots[k]));
		spec_shots[k].unit_index = NONE;
		spec_shots[k].tick = NONE;
	}
	spec_shot_next = 0;
	spec_grenade_thrown_for = NONE;
}

/* (actor_perception.c, a target's place learnt from a friend; actor_stimulus.c, a friend in combat) spec h2/ai-model.md
R-TK1b and ai-perception.md P-H1b / answers Q-C (round 3, measured): "no squad or encounter sharing passes a noise on;
only a shot at a target spreads that target" - actors 23.1-36.8 wu from a burst never changed status in 440-650 ticks.
This engine's friends pass their targets on (encounter communication, a friend's target derived, a friend in combat
putting the actor into combat with no target): round 2's Drone/Elite squad 26-50 wu away got the player 2-3 ticks after
a burst into the air (h2-build2 r-hear-b10), Jackals at 23.7/27.2 wu (n03a-b10). With the spec's rules a Covenant actor
takes none of it from a friend; the spec's gunfire rule (h2_ai_spec_shot) and level scripts' magic sight (no source
actor) still give targets. TRUE: refused */
H2_ALIGN boolean h2_ai_spec_no_friend_knowledge(
	long actor_index,
	long source_actor_index)
{
	struct actor_datum *actor;

	short kind;

	/* (h3-ai2: a Halo 3 level, spec h3/ai-perception.md P-5 - no knowledge from a friend, the alarm by distance alone) */
	if (__extension__ ({ boolean h3_level_direct_loaded(void); h3_level_direct_loaded(); }))
	{
		boolean h3_ai2_no_friend_knowledge(long actor_index, long source_actor_index);

		return h3_ai2_no_friend_knowledge(actor_index, source_actor_index);
	}
	if (source_actor_index == NONE || !spec_on() || !(actor = actor_try_and_get(actor_index)))
		return FALSE;
	/* (combined build, the Fable milestone A audit's A-3: only the kinds the spec measured - Covenant Grunts, Elites
	and Jackals; Flood, Sentinels, Brutes, Hunters and the rest keep this engine's sharing. HALO_H2_SPEC_FRIENDS_ALL=1:
	every Covenant actor, as round 3) */
	kind = spec_kind_of(actor);
	if (!(getenv("HALO_H2_SPEC_FRIENDS_ALL") && atoi(getenv("HALO_H2_SPEC_FRIENDS_ALL"))) &&
		kind != SPEC_KIND_GRUNT && kind != SPEC_KIND_ELITE && kind != SPEC_KIND_JACKAL)
	{
		return FALSE;
	}
	return spec_covenant(actor);
}

/* (h2_ai_danger_crouch, actor_moving.c) spec h2/ai-jackal-brute.md J-R1 / answers Q-G (round 3, measured): crouch is a
Jackal's fight stance - crouched in 11 380 of 12 903 fight ticks, the waits and the shield-hold, moving (0.43-0.53 wu/s)
and firing crouched (86 % of firing ticks); standing to search (2 094 vs 13) and to run. This engine's Jackals crouched in
1.7 % of their ticks (h2-build3 n03a-d1). Here a Jackal crouches (stationary and moving) while its action is fight; in
any other action this engine's own rule decides. 1 crouch, -1 not the spec's case */
H2_ALIGN static short spec_jackal_crouch(long actor_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct spec_actor *s;

	if (!spec_on() || !(s = spec_actor_get(actor_index)) || s->kind != SPEC_KIND_JACKAL || actor->meta.dormant)
		return -1;
	return actor->state.action == _actor_action_fight ? 1 : -1;
}

/* (actor_stimulus.c, a friend's death seen: this engine's "leader type killed" panic, any squad's) spec h2/ai-grunt.md
G-F1 (rounds 2-3): the trigger is the death of the Elite in the Grunt's own squad, rolled once at the death, the flee
on the next tick; an Elite of another squad is not a trigger (01b: 23 deaths, no flee). With the spec on the squad rule
(h2_ai.c leader_dead_retreat) is the only one: this engine's own fired on the death tick for Grunts that saw it (+0,
h2-build3 r-leader_e1_cov_inf2_1-d9) and for other squads' Grunts (h2-build2 n01b-b11). TRUE: this engine's is off */
H2_ALIGN boolean h2_ai_spec_leader_rule(
	long actor_index)
{
	struct actor_datum *actor;
	short kind;

	if (!spec_on() || (actor = actor_try_and_get(actor_index)) == NULL || !spec_covenant(actor))
		return FALSE;
	/* (combined build, the Fable milestone A audit's A-4: off only where the spec has the answer - Grunts, whose squad
	rule replaces it, and Jackals, of whom none fled; Elites, Brutes, Hunters, Flood and the rest keep this engine's
	panic, as the replacement does nothing for them. HALO_H2_SPEC_LEADER_ALL=1: every Covenant actor, as round 3) */
	kind = spec_kind_of(actor);
	return kind == SPEC_KIND_GRUNT || kind == SPEC_KIND_JACKAL ||
		(getenv("HALO_H2_SPEC_LEADER_ALL") && atoi(getenv("HALO_H2_SPEC_LEADER_ALL")));
}
