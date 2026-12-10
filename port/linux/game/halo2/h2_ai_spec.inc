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
  - Jackals named (ai-jackal-brute.md round 2) for the traces and timers. */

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

/* spec h2/ai-model.md R-AS3b (answers Q6, measured): 9 -> 8 about 20 ticks after the last shot that counts */
#define SPEC_THREAT_HOLD 20
/* spec h2/ai-perception.md P-H1 (measured): a battle-rifle burst is heard to ~22 wu (every actor within 21.6 wu
reacted, none at 23.1 or more); an AI plasma pistol's at least 15 wu (answers Q7). Every shot's reach here */
#define SPEC_HEARING_DISTANCE 22.0f
/* spec h2/ai-model.md R-AS9 / ai-perception.md P-H5 (measured): a squad mate within ~2 wu of a spotter wakes 1 -> 3 in
1-4 ticks */
#define SPEC_WAKE_DISTANCE 2.0f
/* spec h2/ai-model.md R-AS10 (measured): an unseen (status 4) target that died is dropped exactly 150 ticks after */
#define SPEC_UNSEEN_DEAD_TICKS 150
/* spec h2/ai-perception.md P-S1 (measured): asleep Jackals saw the player at 6.6-7.0 wu, 7 deg off their facing, in
1-4 ticks; P-S2: not at 14-20 wu. Seen at once within this distance and angle (the angle: the generic character's
last perception set's maximum angle, 50 deg - the spec's tag values, inferred) */
#define SPEC_SIGHT_AT_ONCE_DISTANCE 7.5f
#define SPEC_SIGHT_AT_ONCE_COSINE 0.6428f
/* a grunt hit this recently while dangerous takes cover (ai-grunt.md G-R2: the hit 3-18 ticks before) */
#define SPEC_GRUNT_HIT_TICKS 18

static struct spec_actor
{
	long actor_index;
	long updated;
	short kind;
	short status;
	short start_status; /* (its squad's status before any contact: R-AS6) */
	boolean woken;      /* (R-AS9: woken 1 -> 3 by a squad mate's sighting) */
	long wake_tick;
	long status_tick;
	long target_unit;
	long dead_tick;     /* (R-AS10: when its unseen target was found dead) */
	long seen_tick, clear_tick, threat_tick;
	long tell_tick, tell_unit, tell_source, tell_from;
	short burst_shot;   /* (the round of the burst about to be fired: the plasma rifle's 4/5 alternation) */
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

/* spec h2/ai-model.md R-AS6 (answers Q4, measured): the status before any contact is level data, set per squad at its
placement: 1, 2 or 3, default 3 (01b: every actor). The squad's value (h2_ai.c, rt_squad start_status) is the spec's
default for every squad for now: the field the spec names does not read as it says in this port (h2_ai.c). An actor
not of a scenario squad (a test range's): 3 */
H2_ALIGN static short spec_start_status(long actor_index)
{
	short squad = actor_h2_squad(actor_index);

	if (squad == NONE || squad >= rt.squad_count || !rt.squads)
		return 3;
	return rt.squads[squad].start_status >= 1 && rt.squads[squad].start_status <= 3 ? rt.squads[squad].start_status : 3;
}

/* a status with no target known: the squad's (above); after a target, R-AS8 (measured): an actor that was at 1 goes
back to 2, never to 1 by itself, one at 2 or 3 to its own; a squad mate's sighting wakes 1 -> 3 (R-AS9); ai-marine.md
M-R3: after the enemy is dead 9 -> 3 */
H2_ALIGN static short spec_base_status(struct spec_actor const *s, boolean had_target)
{
	short status = s->start_status;

	if (s->woken && status < 3)
		status = 3;
	if (had_target && status == 1)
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
		s->start_status = spec_start_status(actor_index);
		s->wake_tick = s->dead_tick = NONE;
		s->status = spec_base_status(s, FALSE);
		s->status_tick = game_time_get();
		s->target_unit = NONE;
		s->seen_tick = s->clear_tick = s->threat_tick = NONE;
		s->tell_tick = s->tell_unit = s->tell_source = NONE;
		s->hit_tick = NONE;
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
			return spec_actors[absolute].behaviour;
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

	s->tell_tick = s->tell_unit = s->tell_source = NONE;
	if (!object_try_and_get_and_verify_type(unit, _object_mask_unit) || spec_unit_dead(unit) || actor->target.target_prop_index != NONE)
		return;
	if (actor->meta.encounter_index != NONE)
		encounter_force_activate(actor->meta.encounter_index);
	if (prop_get_base_by_unit_index(actor_index, unit, TRUE, FALSE) == NONE)
		return;
	if (actor_perception_create_orphan_from_friend(actor_index, unit, NONE, NONE))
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
		h2_state_trace_event("shot", unit_index, target, team, origin->x, origin->y, origin->z,
			unit->unit.actor_index != NONE && shooter_actor ? spec_variant_name(shooter_actor) : "player");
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
		if (h2_state_trace_events_on())
			h2_state_trace_event("hear", iterator.datum_index, heard, (double)s->status,
				(real)sqrt(distance_squared3d(&hearer_unit->object.position, origin)), 0, 0, spec_variant_name(hearer));
	}
}

/* spec h2/ai-model.md R-AS3b (answers Q6, measured): the last tick before now a shot that makes this actor's status 9
was fired - for the Covenant, their target's (Elites 84 of 87, Grunts 232 of 245); for allies, any enemy's (64 of 75).
"Not every shot refreshes it (inferred: only shots toward the actor)" and an armed player firing into the air raised
no one at 8 (E-25): a Covenant actor's target's shot counts when it leaves within 45 deg of the line to the actor (the
spec leaves the angle open; this one keeps the measured cases apart). An ally counts an enemy's shot it could hear */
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

		if (shot->unit_index == NONE || shot->tick >= now || now - shot->tick > SPEC_THREAT_HOLD || shot->tick <= best)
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
			real length, along;

			if (shot->unit_index != target_unit)
				continue;
			vector_from_points3d(&shot->origin, &unit->object.bounding_sphere_center, &to);
			length = magnitude3d(&to);
			along = dot_product3d(&to, &shot->forward) / (magnitude3d(&shot->forward) > 0.0f ? magnitude3d(&shot->forward) : 1.0f);
			if (length > 0.0f && along < 0.7071f * length)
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

	if (actor->target.target_prop_index != NONE || !spec_covenant(actor) || actor->meta.swarm || actor->meta.dormant)
		return;
	count = player_units(players, 16);
	for (i = 0; i < count; i++)
	{
		struct object_datum *target = object_try_and_get(players[i]);
		real_vector3d to, facing = actor->input.position.body_facing;
		struct collision_result collision;
		real length, flat;
		long prop_index;

		if (!target || TEST_FLAG(target->object.damage_flags, _object_dead_bit) ||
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
		if (old == 4 && s->target_unit != NONE && spec_unit_dead(s->target_unit))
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
		/* (R-AS3b: the threat is a shot - the target's, toward this actor, for the Covenant; any enemy's for allies) */
		if ((threat = spec_threat_tick(actor, prop->unit_index, now)) != NONE)
			s->threat_tick = threat;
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
			/* (R-AS3b: 9 on the tick after the shot, back to 8 SPEC_THREAT_HOLD ticks after the last one) */
			else if (s->threat_tick != NONE && now - s->threat_tick < SPEC_THREAT_HOLD)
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
		/* (E-R1, measured: cover only with the shield at 0 - 7 of 7 entries) */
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
9-41 ticks after the last damage, bouts 6-88 ticks: an Elite leaves a drawn 9..41 ticks after its last hit (at least 6
ticks in, at most 88). Before (round 1) an Elite whose shield had come back stayed in cover for the rest of the fight */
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

		out = (now - s->cover_tick >= length->at[0] && now - since >= s->cover_ticks) || now - s->cover_tick >= length->at[4];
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

/* spec h2/ai-grunt.md G-F2 (measured, n=11): a Grunt's flee (run 56/58 or cower 56/59) lasts 81-596 ticks, median ~380,
then 70/2 -> search. This engine's flee and its cower ended after 30-50 ticks (03a range, h2-build2 r-leader300-b4).
The length drawn from the spec's minimum, median and maximum (p10 and p90 put a fifth of the way from the median to
each end: the spec gives no others); a Grunt whose flee ends sooner while it still has a target flees again from it */
static struct spec_cover_length const spec_flee_length = { { 81, 141, 380, 553, 596 } };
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
			s->flee_tick = now;
			s->flee_ticks = spec_cover_draw(&spec_flee_length);
		}
		/* (its time up: the flee - or the cower after it - over; this engine's flee alone ran on past 800 ticks) */
		else if (now - s->flee_tick >= s->flee_ticks)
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
	if (s->flee_tick == NONE)
		return;
	if (now - s->flee_tick < s->flee_ticks && actor->target.target_prop_index != NONE && actor_alive(actor_index) &&
		!actor->meta.dormant)
	{
		actor->stimuli.panic_type = 8;   /* (_actor_panic_friend_leader_type_killed: h2_ai.c's leader_dead_retreat) */
		actor->stimuli.panic_prop_index = actor->target.target_prop_index;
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

	if (!spec_on() || !actor_try_and_get(actor_index) || (held = actor_get_weapon(actor_index)) == NONE ||
		!object_try_and_get(held))
	{
		return NULL;
	}
	name = tag_get_name(object_get(held)->definition_index);
	if (!name || !strstr(name, "h2\\"))
		return NULL;
	length = strlen(name);
	for (k = 0; k < NUMBEROF(spec_cadences); k++)
	{
		size_t n = strlen(spec_cadences[k].weapon);

		if (length >= n && !strcmp(name + length - n, spec_cadences[k].weapon))
			return &spec_cadences[k];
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

/* (damage.c, a shield recharging) spec h2/ai-elite.md E-V2 (combat-damage.md D-6), measured: an Elite's shield, once
recharging, rises 1/180 of full a tick (Normal; 30 of 30 recharges). This engine's difficulty factor on top is kept
(1 on Normal). Measured on the minor "elite" only: the other Elite ranks get the same (not measured) */
H2_ALIGN real h2_ai_spec_shield_recharge(
	long object_index,
	real base,
	real velocity)
{
	struct object_datum *object;
	struct actor_datum *actor;
	long actor_index;

	if (!spec_on() || !(object = object_try_and_get(object_index)) || !TEST_FLAG(_object_mask_unit, object->object.type) ||
		(actor_index = ((struct unit_datum *)object)->unit.actor_index) == NONE || !(actor = actor_try_and_get(actor_index)) ||
		spec_kind_of(actor) != SPEC_KIND_ELITE || base <= 0.0f)
	{
		return velocity;
	}
	return velocity / base * (1.0f / 180.0f);
}

/* (bipeds.c, a biped's ground movement) an AI unit's run speed by character: spec h2/ai-marine.md (Movement: marines
run at one fixed 2.06 wu/s - the 90th percentile and the max both 2.06) and ai-elite.md (Movement: median 2.0-2.1,
90th percentile 2.53, top 2.6-2.9 wu/s; faster than grunts and marines). This engine moves every biped at the player's
run speed (Halo 2's 2.25); a Grunt's top in the spec, 2.15-2.3, is that already. The Elite's run here is the bottom of
its measured top, 2.6 (its moving median comes out near the spec's: see the round's results). Grunts' and others' 1 */
#define SPEC_MARINE_RUN_SPEED 2.06f
#define SPEC_ELITE_RUN_SPEED 2.6f
H2_ALIGN real h2_ai_spec_speed_scale(
	long unit_index,
	real run_forward_speed)
{
	struct object_datum *object;
	struct actor_datum *actor;
	long actor_index;
	short kind;

	if (!spec_on() || run_forward_speed <= 0.0f || !(object = object_try_and_get(unit_index)) ||
		!TEST_FLAG(_object_mask_unit, object->object.type) || ((struct unit_datum *)object)->unit.player_index != NONE ||
		(actor_index = ((struct unit_datum *)object)->unit.actor_index) == NONE || !(actor = actor_try_and_get(actor_index)))
	{
		return 1.0f;
	}
	kind = spec_kind_of(actor);
	if (kind == SPEC_KIND_MARINE)
		return SPEC_MARINE_RUN_SPEED / run_forward_speed;
	if (kind == SPEC_KIND_ELITE)
		return SPEC_ELITE_RUN_SPEED / run_forward_speed;
	return 1.0f;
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
