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
traces work either way. */

static real spec_random(void);

enum
{
	SPEC_KIND_OTHER = 0,
	SPEC_KIND_GRUNT,
	SPEC_KIND_ELITE,
	SPEC_KIND_MARINE,
};

/* the spec's timers, by character kind (ticks; 30 a second) */
struct spec_timing
{
	short react;        /* clear_los (8) -> dangerous (9) after reaching 8, the target a threat: ai-model.md R-AS4 (median: grunts 20, marines 16, elites 24) */
	short threat_hold;  /* dangerous (9) -> clear_los (8) without a new threat: ai-model.md R-AS3 (median: grunts 42, marines 29, elites 48) */
	short visible;      /* visible (7) -> certain (6) without line of sight: ai-model.md R-AS1 (exactly 10) */
	short certain;      /* certain (6) -> uninspected (4): ai-model.md R-AS2 (marines median 15, grunts 16) */
};

static struct spec_timing const spec_timings[] =
{
	{ 20, 40, 10, 15 },   /* (other characters: not measured - the grunt/marine middle) */
	{ 20, 42, 10, 16 },   /* grunt */
	{ 24, 48, 10, 15 },   /* elite (R-AS2: elites read 2-4 ticks in 3 cases, inferred interrupted; the marines' 15 kept) */
	{ 16, 29, 10, 15 },   /* marine */
};

/* the wave's tell delay: 0..12 ticks (ai-model.md R-TK1) */
#define SPEC_TELL_MAXIMUM_DELAY 12
/* a grunt hit this recently while dangerous takes cover (ai-grunt.md G-R2: the hit 3-18 ticks before) */
#define SPEC_GRUNT_HIT_TICKS 18

static struct spec_actor
{
	long actor_index;
	long updated;
	short kind;
	short status;
	long status_tick;
	long target_unit;
	long seen_tick, clear_tick, threat_tick;
	long tell_tick, tell_unit, tell_source, tell_from;
	short burst_shot;   /* (the round of the burst about to be fired: the plasma rifle's 4/5 alternation) */
	long cover_tick;    /* (when it went into cover, NONE: not in cover) */
	short cover_ticks;  /* (how long it stays: drawn when it goes in) */
	long hit_tick;
	short hit_status;
	boolean had_target;
	short behaviour;
} spec_actors[RT_MAXIMUM_ACTORS];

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
	return SPEC_KIND_OTHER;
}

/* a status with no target known: this engine's way as before (0 asleep, 1 idle, 2 alert), and 3 (active) once it has
fought (ai-model.md section 1: "3 active: no target, the idle composite"; ai-marine.md M-R3: after the enemy is dead
9 -> 3) */
H2_ALIGN static short spec_base_status(struct actor_datum const *actor, boolean had_target)
{
	if (had_target || actor->state.action == _actor_action_fight)
		return 3;
	return actor->state.action == _actor_action_sleep ? 0 :
		actor->state.action == _actor_action_alert || actor->state.action == _actor_action_search ||
		actor->state.action == _actor_action_uncover ? 2 : 1;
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
		s->status = spec_base_status(actor, FALSE);
		s->status_tick = game_time_get();
		s->target_unit = NONE;
		s->seen_tick = s->clear_tick = s->threat_tick = NONE;
		s->tell_tick = s->tell_unit = s->tell_source = NONE;
		s->hit_tick = NONE;
		s->behaviour = NONE;
		s->cover_tick = NONE;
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
		return absolute >= 0 && absolute < RT_MAXIMUM_ACTORS && spec_actors[absolute].actor_index == actor_index &&
			spec_actors[absolute].behaviour == SPEC_BEH_COVER ? SPEC_BEH_COVER : SPEC_BEH_GUARD;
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

/* ai-model.md R-TK1 (measured): when one member of a wave first acquires a target (3 -> 8), the others get the same
target within 0-12 ticks as uninspected (4), even in another squad. Which squads make one wave is spec-inferred: the
squad itself and the squads of its parent squad group (01b's boarding waves: the Elite leader its own squad, its Grunts
another). The delay is drawn per actor from the actor's own index and the tick (deterministic, 0..12) */
H2_ALIGN static void spec_tell_wave(long actor_index, long unit_index, long now)
{
	struct actor_datum *source = actor_get(actor_index);
	short squad = actor_h2_squad(actor_index), group = squad != NONE ? rt.squads[squad].parent : NONE;
	struct data_iterator iterator;
	struct actor_datum *other;

	if (squad == NONE)
		return;
	data_iterator_new(&iterator, actor_data);
	while ((other = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short other_squad;
		struct spec_actor *t;

		if (iterator.datum_index == actor_index || other->meta.team_index != source->meta.team_index || other->meta.swarm ||
			!actor_alive(iterator.datum_index))
		{
			continue;
		}
		other_squad = actor_h2_squad(iterator.datum_index);
		if (other_squad == NONE || (other_squad != squad && (group == NONE || rt.squads[other_squad].parent != group)))
			continue;
		t = spec_actor_get(iterator.datum_index);
		if (!t || t->status > 3 || t->tell_tick != NONE)
			continue;
		t->tell_tick = now + (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) * 7 + now) % (SPEC_TELL_MAXIMUM_DELAY + 1);
		t->tell_from = now;
		t->tell_unit = unit_index;
		t->tell_source = actor_index;
	}
}

/* the told actor gets the target as a place it has not seen (this engine's uninspected orphan, as ai_magically_see's
remembered place above): its status 4, and this engine's search/uncover walks it to the reported place (ai-grunt.md
G-R1, ai-elite.md E-R3) */
H2_ALIGN static void spec_tell_apply(long actor_index, struct spec_actor *s, long now)
{
	struct actor_datum *actor = actor_get(actor_index);
	long unit = s->tell_unit, source = s->tell_source, delay = now - s->tell_from;

	s->tell_tick = s->tell_unit = s->tell_source = NONE;
	if (!object_try_and_get_and_verify_type(unit, _object_mask_unit) || actor->target.target_prop_index != NONE)
		return;
	if (actor->meta.encounter_index != NONE)
		encounter_force_activate(actor->meta.encounter_index);
	if (prop_get_base_by_unit_index(actor_index, unit, TRUE, FALSE) == NONE)
		return;
	if (actor_perception_create_orphan_from_friend(actor_index, unit, NONE, NONE))
	{
		s->had_target = TRUE;
		if (h2_state_trace_events_on())
			h2_state_trace_event("tell", actor_index, source != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(source) : NONE, (double)delay,
				(double)unit, 0, 0, spec_variant_name(actor));
	}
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
	old = status = s->status;
	if (actor->target.target_prop_index != NONE)
		prop = prop_get(actor->target.target_prop_index);
	if (prop && (prop->dead || !prop->enemy || prop->unit_index == NONE))
		prop = NULL;
	if (!prop)
	{
		status = spec_base_status(actor, s->had_target);
		s->target_unit = NONE;
	}
	else
	{
		boolean orphan = prop->state >= _prop_state_uninspected_orphan && prop->state <= _prop_state_inspected_orphan;
		boolean sees = !orphan && prop->visibility > _actor_perception_none;
		boolean clear = sees && prop->line_of_sight == _ai_line_of_sight_clear;

		s->target_unit = prop->unit_index;
		s->had_target = TRUE;
		/* (a threat, ai-model.md R-AS3: the target's fire noticed - a round it fired just now - or this actor hit.
		Each is an event: 9 holds for the character's median after the last one, not while a shot's sound lingers) */
		if ((prop->shooting && prop->unit_effect == 1 /* (_ai_unit_effect_shooting, ai.c) */ && prop->unit_effect_decay_ticks >= 28) ||
			(s->hit_tick != NONE && now - s->hit_tick <= 1))
		{
			s->threat_tick = now;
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
			/* (R-AS4: 8 -> 9 once the target is a threat, the character's median after reaching 8; R-AS3: back to
			8 after its hold without a new threat) */
			if (s->threat_tick != NONE && now - s->threat_tick <= timing->threat_hold)
			{
				if (status == 8 && now - s->clear_tick >= timing->react)
					status = 9;
			}
			else if (status == 9)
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
				status = 4;   /* (R-AS5: a target it has not seen itself - told, 3 -> 4) */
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
	}
	/* (R-TK1: the wave told of the first contact. The spec's first member goes 3 -> 8; here a first contact is often
	this engine's partial sight or a sound - 4 -, and the spec's measured outcome is the whole wave knowing within
	0-12 ticks of the first one, so any first contact of its own tells the wave; one it was told of does not) */
	if (old <= 3 && status >= 4 && prop && s->tell_tick == NONE)
		spec_tell_wave(actor_index, prop->unit_index, now);
	if (s->tell_tick != NONE && now >= s->tell_tick)
	{
		if (!prop && s->status <= 3)
			spec_tell_apply(actor_index, s, now);
		else
			s->tell_tick = s->tell_unit = s->tell_source = NONE;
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

/* ai-model.md 3.3 (measured): cover -> null -> emerge -> fight or search "after 8-140 ticks in cover"; ai-grunt.md G-R2:
a Grunt stays 8-140 ticks. Here an Elite whose shield had come back stayed in cover for the rest of the fight (01b:
4900 ticks, never out). A Grunt's or Elite's cover ends after a time drawn from 8..140 (uniform: the spec gives the
range only); this engine's own hiding ends it sooner as before. Marines are left (their cover is their default stance,
M-R1) */
#define SPEC_COVER_MINIMUM_TICKS 8
#define SPEC_COVER_MAXIMUM_TICKS 140
H2_ALIGN static void spec_cover_hold(long actor_index, struct spec_actor *s, short behaviour)
{
	struct actor_datum *actor = actor_get(actor_index);
	long now = game_time_get();

	if (behaviour != SPEC_BEH_COVER || (s->kind != SPEC_KIND_GRUNT && s->kind != SPEC_KIND_ELITE))
	{
		s->cover_tick = NONE;
		return;
	}
	if (s->cover_tick == NONE)
	{
		s->cover_tick = now;
		s->cover_ticks = (short)(SPEC_COVER_MINIMUM_TICKS +
			spec_random() * (real)(SPEC_COVER_MAXIMUM_TICKS - SPEC_COVER_MINIMUM_TICKS));
		return;
	}
	if (now - s->cover_tick < s->cover_ticks)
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

/* the status an actor has by the spec (fallback: the one read off this engine's target type) */
H2_ALIGN static short spec_status_of(long actor_index, short fallback)
{
	struct spec_actor *s;

	if (!spec_on() || !(s = spec_actor_get(actor_index)) || s->updated == NONE)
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
		spec_cover_hold(actor_index, s, behaviour);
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
	snprintf(out, size, "%s,%s,%d,%.4f,%.4f,%.4f,%.3f,%d,%s,%d,%ld,%.3f,%.4f,%.4f,%d",
		spec_variant_name(actor), squad != NONE ? rt.squads[squad].name : "-", (int)actor->meta.team_index,
		unit->object.position.x, unit->object.position.y, unit->object.position.z, speed, (int)status,
		spec_behaviour_names[spec_behaviour_of(actor_index)], (int)actor->state.action, target, distance,
		unit->object.body_vitality, unit->object.shield_vitality, (int)actor->control.fire_state);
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
