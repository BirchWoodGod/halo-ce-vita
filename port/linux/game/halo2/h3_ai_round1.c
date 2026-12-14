/*
H3_AI_ROUND1.C

port: Halo 3's AI behaviours, builder round "h3-ai1", from the written Halo 3
behaviour spec h3/ai-behaviours.md (AIB-1..AIB-13 and its section 11 builder
plan; the spec files are not in this repository), with h3/ai-allies.md
(AL-12, AL-13) and h3/ai-model.md. On a Halo 3 campaign level only.

Steps (spec section 11), each with its own switch (1 = on, the default; built
one commit each, step 0 first):
- step 0 (AIB-13) HALO_H3_AI1_WAKE: nobody stays asleep - allies awake and
  kept updated from placement; an enemy squad wakes as a whole in the update
  any member perceives an enemy, hears combat within its hearing distance or
  is damaged;
- step 1 (section 1b) HALO_H3_AI1_OBJECTIVES: the mission's AI objectives
  read where they are (h3_campaign.c's reader looked at the wrong place);
- step 2 (AIB-1, AIB-2, AIB-5) HALO_H3_AI1_TASKS: each objective's task tree
  run - activation conditions through the mission's own script evaluator,
  priority, gates, filters, latch, exhaustion, hand-over;
- step 3 (AIB-1e, AIB-6) HALO_H3_AI1_AREAS: an actor takes firing positions
  only in its task's areas; follow tasks nearest the player;
- step 4 (AIB-7, AIB-8) HALO_H3_AI1_SHARE: a squad shares what one member
  knows of its target;
- step 5 (AIB-10) HALO_H3_AI1_GRENADES: the mission's ai_grenades switch.
HALO_H3_AI_ROUND1=0: none of it (Milestone B.2 exactly).

Measuring (tests only, changes nothing): HALO_H3_AI1_METRICS=FILE writes
every actor every 2nd update (its side, status, action, distance to the
player) and the AI's rounds, hits on the player and grenades, for
work/h3-ai1/tools/metrics.py. HALO_H3_AI1_LOG=1: events logged.
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "game/game.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "game/game_allegiance.h"
#include "objects/objects.h"
#include "units/units.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/encounters.h"
#include "ai/props.h"
#include "ai/actor_definitions.h"
#include "ai/ai_scenario_definitions.h"
#include "memory/data.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef fopen
#undef malloc
#undef free
#undef calloc
#undef realloc

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
short h3_spec_ai_status(long actor_index);

/* ---------- switches */

static struct
{
	int round;          /* -1 not asked */
	int steps[6];
	int log;
} a1 = { .round = -1 };

static void a1_switches(void)
{
	static char const *const names[6] = { "HALO_H3_AI1_WAKE", "HALO_H3_AI1_OBJECTIVES", "HALO_H3_AI1_TASKS", "HALO_H3_AI1_AREAS",
		"HALO_H3_AI1_SHARE", "HALO_H3_AI1_GRENADES" };
	int k;

	if (a1.round >= 0)
		return;
	a1.round = !(getenv("HALO_H3_AI_ROUND1") && !atoi(getenv("HALO_H3_AI_ROUND1")));
	for (k = 0; k < 6; k++)
		a1.steps[k] = a1.round && !(getenv(names[k]) && !atoi(getenv(names[k])));
	a1.log = getenv("HALO_H3_AI1_LOG") && atoi(getenv("HALO_H3_AI1_LOG"));
}

/* a Halo 3 campaign level, the round on and the step's switch on */
H2_ALIGN boolean h3_ai1_step(int step)
{
	a1_switches();
	return step >= 0 && step < 6 && a1.steps[step] && h3_level_direct_loaded() && !game_engine_running();
}

/* ---------- measuring (HALO_H3_AI1_METRICS=FILE) */

static struct
{
	int asked;
	FILE *file;
	void const *scenario;
	long last_tick;
	unsigned char throwing[MAXIMUM_ACTORS];
	long throws_tick;
} m1;

#define M1_CENTI(x) ((long)floor((x) * 100.0 + 0.5))

static FILE *m1_file(void)
{
	if (!m1.asked)
	{
		char const *path = getenv("HALO_H3_AI1_METRICS");

		m1.asked = 1;
		if (path && *path)
		{
			m1.file = fopen(path, "w");
			if (m1.file)
				fputs("# h3-ai1 metrics 1: A tick actor ally variant encounter mode cs action h3status dormant active dist x y z target_player\n"
					"# P tick x y z; S tick actor ally; H tick victim_is_player owner_actor ally; G tick actor ally\n", m1.file);
		}
	}
	return h3_level_direct_loaded() ? m1.file : NULL;
}

static boolean m1_player(long *unit_index, real_point3d *at, short *team)
{
	long player = local_player_get_player_index(0);
	struct object_datum *object;

	if (player == NONE || (*unit_index = player_get(player)->unit_index) == NONE || !(object = object_try_and_get(*unit_index)))
		return FALSE;
	object_get_origin(object->object.parent_object_index != NONE ? object->object.parent_object_index : *unit_index, at);
	*team = object->object.owner_team_index;
	return TRUE;
}

static char const *m1_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "-";
}

static boolean m1_actor_ally(struct actor_datum const *actor, short player_team)
{
	struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;

	return !game_team_is_enemy(unit ? unit->object.owner_team_index : actor->meta.team_index, player_team);
}

static void m1_sample(long tick)
{
	FILE *file = m1_file();
	long player_unit;
	real_point3d at;
	short team;
	struct data_iterator iterator;
	struct actor_datum *actor;

	if (!file || !actor_data || tick == m1.last_tick || !m1_player(&player_unit, &at, &team))
		return;
	m1.last_tick = tick;
	if (tick & 1)
		return;
	if (m1.scenario != (void const *)global_scenario_get())
	{
		m1.scenario = global_scenario_get();
		fprintf(file, "L %ld %s\n", tick, global_scenario_get() ? tag_get_name(global_scenario_index) : "-");
	}
	fprintf(file, "P %ld %ld %ld %ld\n", tick, M1_CENTI(at.x), M1_CENTI(at.y), M1_CENTI(at.z));
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
		real_point3d origin;
		long encounter = actor->meta.encounter_index;
		boolean active = FALSE, target_player = FALSE;

		if (!unit || actor->meta.swarm || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		object_get_origin(actor->meta.unit_index, &origin);
		if (encounter != NONE && encounter_data)
		{
			struct encounter_datum *e = encounter_try_and_get(encounter);

			active = e ? e->active || e->force_active : FALSE;
		}
		if (actor->target.target_prop_index != NONE)
		{
			struct prop_datum *prop = prop_get(actor->target.target_prop_index);

			target_player = prop->unit_index == player_unit;
		}
		char variant[64];
		char *c;

		snprintf(variant, sizeof(variant), "%s", m1_short_name(actor->meta.variant_definition_index));
		for (c = variant; *c; c++)
			if (*c == ' ')
				*c = '_';
		/* (positions in hundredths: this build's -malign-double passes a double to the C library's printf where it does not
		look) */
		fprintf(file, "A %ld %lx %d %s %ld %d %d %d %d %d %d %ld %ld %ld %ld %d\n", tick, (unsigned long)iterator.datum_index,
			(int)m1_actor_ally(actor, team), variant, encounter != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(encounter) : -1L,
			(int)actor->state.mode, (int)actor->state.combat_status, (int)actor->state.action, (int)h3_spec_ai_status(iterator.datum_index),
			(int)actor->meta.dormant, (int)active, M1_CENTI(sqrt(distance_squared3d(&origin, &at))), M1_CENTI(origin.x), M1_CENTI(origin.y),
			M1_CENTI(origin.z), (int)target_player);
	}
}

/* (h3_ai.c h3_ai_fire_log_shot: each round an actor fires) */
H2_ALIGN void h3_ai1_metric_shot(long actor_index)
{
	FILE *file = m1_file();
	long player_unit;
	real_point3d at;
	short team;
	struct actor_datum *actor;

	if (!file || !(actor = actor_try_and_get(actor_index)) || !m1_player(&player_unit, &at, &team))
		return;
	fprintf(file, "S %ld %lx %d\n", (long)game_time_get(), (unsigned long)actor_index, m1_actor_ally(actor, team));
}

/* (h3_ai.c h3_ai_fire_log_hit: damage done to a unit by an AI's unit) */
H2_ALIGN void h3_ai1_metric_hit(long object_index, long owner_object_index)
{
	FILE *file = m1_file();
	long player_unit, owner_actor;
	real_point3d at;
	short team;
	struct object_datum *owner;
	struct actor_datum *actor;

	if (!file || owner_object_index == NONE || !(owner = object_try_and_get(owner_object_index)) ||
		!TEST_FLAG(_object_mask_unit, owner->object.type) || (owner_actor = ((struct unit_datum *)owner)->unit.actor_index) == NONE ||
		!(actor = actor_try_and_get(owner_actor)) || !m1_player(&player_unit, &at, &team))
	{
		return;
	}
	fprintf(file, "H %ld %d %lx %d\n", (long)game_time_get(), object_index == player_unit, (unsigned long)owner_actor, m1_actor_ally(actor, team));
}


/* ---------- step 0 (spec h3/ai-behaviours.md AIB-13, section 11 step 0): nobody stays asleep

This engine lets an encounter none of whose actors a player can see go
dormant (encounters.c: no update, no perception, no hearing), and an actor
knows of an enemy only by its own perception. Halo 3's allies are never
asleep, and an enemy squad wakes as a whole in the update any member
perceives an enemy, hears combat within its hearing distance or is damaged
(AIB-13, AIB-7, AM-1). Here:
- every squad of the player's side with a living actor is kept active
  wherever it is (Milestone B.2 kept them so only within 40 wu of the player,
  h3_ai.c h3a_allies_awake_update, which stands down while this is on);
- an enemy squad with a living actor within the hearing distance (40 wu,
  ai-model section 6) of the player, or of a fight (an actor of any side
  with an enemy in sight), is kept active, so it perceives and hears as the
  engine's actors do; let go past 50 wu (INFERRED margin, as h3_ai.c's);
- the squad wakes as a whole: in the update one member perceives an enemy
  (its target an enemy it has seen, the engine's "definite" or better) or is
  damaged, every member that knows of no enemy (combat status 0) is given
  that enemy (the engine's magic sight on it, as ai_magically_see_unit:
  its prop made and seen for 150 updates - the member's own perception
  carries on from there); one in the engine's sleeping mode is woken.
HALO_H3_AI1_WAKE=0: none of it (B.2's kept-awake ring stands again). */

enum
{
	W0_ENCOUNTERS = 1024,
};
#define W0_NEAR 40.0f
#define W0_FAR 50.0f

static struct
{
	void const *scenario;
	unsigned char forced[W0_ENCOUNTERS];        /* (1: this file set the encounter's force_active) */
	unsigned char forced_actor[MAXIMUM_ACTORS];  /* (encounterless actors) */
	float last_vitality[MAXIMUM_ACTORS];        /* (shield + body, -1 none: a hit seen by its fall) */
	long last_owner[MAXIMUM_ACTORS];
	long actor_of[MAXIMUM_ACTORS];
	long squads_woken, actors_woken, kept_now, woken_from_sleep;
	long last_logged;
} w0;

extern void actor_handle_unit_effect(long actor_index, long prop_index, short effect_type);
extern long prop_get_base_by_unit_index(long actor_index, long unit_index, boolean create_if_missing, boolean update_status);
extern void encounter_force_activate(long encounter_index);

enum
{
	W0_EFFECT_MAGIC_SIGHT = 3,      /* (ai.c's _ai_unit_effect_magic_sight) */
	W0_MODE_ASLEEP = 1,
	W0_MODE_ALERT = 2,
	W0_STATUS_DEFINITE = 3,
};

/* the enemy unit an actor perceives (its target, seen), NONE none */
static long w0_perceived_enemy(struct actor_datum const *actor)
{
	struct prop_datum *prop;

	if (actor->target.target_prop_index == NONE || actor->state.combat_status < W0_STATUS_DEFINITE)
		return NONE;
	prop = prop_get(actor->target.target_prop_index);
	if (!prop->enemy || prop->unit_index == NONE || !object_try_and_get(prop->unit_index))
		return NONE;
	return prop->unit_index;
}

/* an actor told of an enemy unit as ai_magically_see_unit tells it; TRUE told */
static boolean w0_tell(long actor_index, long unit_index)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct object_datum *unit = object_try_and_get(unit_index);
	long prop_index;

	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || actor->meta.swarm || actor->meta.unit_index == NONE)
		return FALSE;
	if (actor->meta.encounter_index != NONE)
		encounter_force_activate(actor->meta.encounter_index);
	prop_index = prop_get_base_by_unit_index(actor_index, unit_index, TRUE, FALSE);
	if (prop_index == NONE)
		return FALSE;
	actor_handle_unit_effect(actor_index, prop_index, W0_EFFECT_MAGIC_SIGHT);
	if (actor->state.mode == W0_MODE_ASLEEP)
	{
		actor->state.mode = W0_MODE_ALERT;
		w0.woken_from_sleep++;
	}
	return TRUE;
}

static void w0_reset(void)
{
	long k;

	memset(w0.forced, 0, sizeof(w0.forced));
	memset(w0.forced_actor, 0, sizeof(w0.forced_actor));
	for (k = 0; k < MAXIMUM_ACTORS; k++)
	{
		w0.last_vitality[k] = -1.0f;
		w0.actor_of[k] = NONE;
	}
}

/* (step 0 on, each tick) */
static void w0_update(long tick)
{
	struct scenario *scenario = global_scenario_get();
	long player = local_player_get_player_index(0), player_unit;
	struct object_datum *player_object;
	struct data_iterator iterator;
	struct actor_datum *actor;
	real_point3d at;
	static float nearest[W0_ENCOUNTERS];
	static long waker_enemy[W0_ENCOUNTERS];
	static unsigned char fighting_near[W0_ENCOUNTERS];
	static real_point3d fights[64];
	long fight_count = 0;
	long i;

	if (w0.scenario != (void const *)scenario)
	{
		w0.scenario = scenario;
		w0_reset();
	}
	if (!scenario || !encounter_data || player == NONE || (player_unit = player_get(player)->unit_index) == NONE ||
		!(player_object = object_try_and_get(player_unit)))
	{
		return;
	}
	object_get_origin(player_object->object.parent_object_index != NONE ? player_object->object.parent_object_index : player_unit, &at);
	for (i = 0; i < W0_ENCOUNTERS; i++)
	{
		nearest[i] = 1e9f;
		waker_enemy[i] = NONE;
		fighting_near[i] = 0;
	}
	/* the squads' wakers: a member that perceives an enemy or was hit this update; the fights */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
		struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
		real_point3d origin;
		long enemy;
		float vitality;

		if (!unit || actor->meta.swarm || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (w0.actor_of[absolute] != iterator.datum_index)
		{
			w0.actor_of[absolute] = iterator.datum_index;
			w0.last_vitality[absolute] = -1.0f;
		}
		object_get_origin(actor->meta.unit_index, &origin);
		if (e >= 0 && e < W0_ENCOUNTERS)
		{
			float d = (float)sqrt(distance_squared3d(&origin, &at));

			if (d < nearest[e])
				nearest[e] = d;
		}
		enemy = w0_perceived_enemy(actor);
		if (enemy != NONE && fight_count < (long)NUMBEROF(fights))
			fights[fight_count++] = origin;
		/* (a hit: its shield + body fell since the last update; the damage's owner, if a unit, is the enemy) */
		vitality = unit->object.shield_vitality + unit->object.body_vitality;
		if (enemy == NONE && w0.last_vitality[absolute] >= 0.0f && vitality < w0.last_vitality[absolute] - 1e-4f)
		{
			struct unit_datum *u = (struct unit_datum *)unit;
			long owner = NONE, k;
			unsigned long newest = 0;

			/* (the attacker the unit keeps with the newest time) */
			for (k = 0; k < MAXIMUM_ATTACKERS_PER_UNIT; k++)
			{
				if (u->unit.attackers[k].object_index != NONE && u->unit.attackers[k].game_time_stamp >= newest)
				{
					newest = u->unit.attackers[k].game_time_stamp;
					owner = u->unit.attackers[k].object_index;
				}
			}

			if (owner != NONE && object_try_and_get(owner) &&
				game_team_is_enemy(unit->object.owner_team_index, object_get(owner)->object.owner_team_index))
			{
				enemy = owner;
			}
		}
		w0.last_vitality[absolute] = vitality;
		if (e >= 0 && e < W0_ENCOUNTERS && enemy != NONE && waker_enemy[e] == NONE)
			waker_enemy[e] = enemy;
	}
	/* fights within hearing of an encounter's actors */
	if (fight_count)
	{
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
			real_point3d origin;
			long f;

			if (e < 0 || e >= W0_ENCOUNTERS || fighting_near[e] || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
				continue;
			object_get_origin(actor->meta.unit_index, &origin);
			for (f = 0; f < fight_count; f++)
			{
				if (distance_squared3d(&origin, &fights[f]) < W0_NEAR * W0_NEAR)
				{
					fighting_near[e] = 1;
					break;
				}
			}
		}
	}
	/* kept active: the player's side's squads wherever they are; an enemy one within hearing of him or of a fight */
	w0.kept_now = 0;
	for (i = 0; i < scenario->ai_encounters.count && i < W0_ENCOUNTERS; i++)
	{
		struct encounter_datum *encounter = encounter_get(i);
		boolean ally = !game_team_is_enemy(encounter->team_index, player_object->object.owner_team_index);
		boolean want = encounter->current_count > 0 && (ally || nearest[i] < W0_NEAR || fighting_near[i]);
		boolean release = encounter->current_count <= 0 || (!ally && nearest[i] > W0_FAR && !fighting_near[i]);

		if (want && !encounter->force_active)
		{
			encounter->force_active = TRUE;
			w0.forced[i] = 1;
		}
		else if (w0.forced[i] && encounter->force_active && release)
		{
			encounter->force_active = FALSE;
			w0.forced[i] = 0;
		}
		w0.kept_now += w0.forced[i];
	}
	/* (encounterless actors of the player's side: their own flag) */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (!actor->meta.encounterless || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || absolute < 0 ||
			absolute >= MAXIMUM_ACTORS || game_team_is_enemy(actor->meta.team_index, player_object->object.owner_team_index))
		{
			continue;
		}
		if (!actor->meta.force_active)
		{
			actor->meta.force_active = TRUE;
			w0.forced_actor[absolute] = 1;
		}
	}
	/* the squads woken as a whole */
	for (i = 0; i < scenario->ai_encounters.count && i < W0_ENCOUNTERS; i++)
	{
		struct encounter_datum *encounter;
		long actor_index, told = 0;

		if (waker_enemy[i] == NONE)
			continue;
		encounter = encounter_get(i);
		for (actor_index = encounter->first_actor_index; actor_index != NONE; actor_index = actor->meta.next_actor_index)
		{
			struct object_datum *unit;

			actor = actor_get(actor_index);
			unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
			if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || actor->meta.swarm)
				continue;
			if ((actor->state.combat_status == 0 || actor->state.mode == W0_MODE_ASLEEP) && w0_tell(actor_index, waker_enemy[i]))
				told++;
		}
		if (told)
		{
			w0.squads_woken++;
			w0.actors_woken += told;
			if (a1.log)
				platform_log("h3 ai1: wake %ld: squad %s: %ld members told of %lx (%s)", tick,
					TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, i, struct encounter_definition)->name, told,
					(unsigned long)waker_enemy[i], m1_short_name(object_get(waker_enemy[i])->definition_index));
		}
	}
	if (tick - w0.last_logged >= 1800 || tick < w0.last_logged)
	{
		w0.last_logged = tick;
		platform_log("h3 ai1: wake: %ld squads woken (%ld members), %ld from sleep; %ld squads kept active now", w0.squads_woken,
			w0.actors_woken, w0.woken_from_sleep, w0.kept_now);
	}
}

/* (h3_ai.c h3a_allies_awake_update) step 0 keeps the squads active itself */
H2_ALIGN boolean h3_ai1_keeps_awake(void)
{
	return h3_ai1_step(0);
}


/* every update: a grenade throw begun by an actor's unit (the metrics) */
static void a1_throws(long tick)
{
	FILE *file = m1_file();
	long player_unit;
	real_point3d at;
	short team = NONE;
	struct data_iterator iterator;
	struct actor_datum *actor;
	boolean have_player = m1_player(&player_unit, &at, &team);

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		boolean throwing = unit && unit->unit.animation.state == _unit_state_throw_grenade;

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (throwing && !m1.throwing[absolute])
		{
			if (file && have_player)
				fprintf(file, "G %ld %lx %d\n", tick, (unsigned long)iterator.datum_index, (int)m1_actor_ally(actor, team));
		}
		m1.throwing[absolute] = (unsigned char)throwing;
	}
}

/* ---------- each tick (h3_ai.c h3_ai_update) */

H2_ALIGN void h3_ai1_update(void)
{
	long tick;

	if (!h3_level_direct_loaded() || !actor_data)
		return;
	tick = (long)game_time_get();
	if (tick != m1.throws_tick)
	{
		m1.throws_tick = tick;
		a1_throws(tick);
	}
	if (h3_ai1_step(0))
		w0_update(tick);
	m1_sample(tick);
	if (m1.file && tick % 300 == 0)
		fflush(m1.file);
}

#else

void h3_ai1_update(void) {}
void h3_ai1_metric_shot(long actor_index) { (void)actor_index; }
void h3_ai1_metric_hit(long object_index, long owner_object_index) { (void)object_index; (void)owner_object_index; }
boolean h3_ai1_step(int step) { (void)step; return FALSE; }
boolean h3_ai1_keeps_awake(void) { return FALSE; }

#endif
