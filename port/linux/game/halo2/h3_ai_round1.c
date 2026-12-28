/*
H3_AI_ROUND1.C

port: Halo 3's AI behaviours (objectives and tasks, waking, sharing,
grenades), from written Halo 3 behaviour notes measured on the retail game
(the notes are not in this repository), with the allies' and the AI model's
rules. On a Halo 3 campaign level only.

Steps, each with its own switch (1 = on, the default):
- step 0 HALO_H3_AI1_WAKE: nobody stays asleep - allies awake and
  kept updated from placement; an enemy squad wakes as a whole in the update
  any member perceives an enemy, hears combat within its hearing distance or
  is damaged;
- step 1 HALO_H3_AI1_OBJECTIVES: the mission's AI objectives'
  task trees read whole (the earlier reader read the same block - MCC's layout
  0x6D8 = the 360's 0x71C - for its tasks' areas' places only);
- step 2 HALO_H3_AI1_TASKS: each objective's task tree
  run - activation conditions through the mission's own script evaluator,
  priority, gates, filters, latch, exhaustion, hand-over;
- step 3 HALO_H3_AI1_AREAS: an actor takes firing positions
  only in its task's areas; follow tasks nearest the player;
- step 4 HALO_H3_AI1_SHARE: a squad shares what one member
  knows of its target;
- step 5 HALO_H3_AI1_GRENADES: the mission's ai_grenades switch.
HALO_H3_AI_ROUND1=0: none of it (the campaign AI as it was before these).

Measuring (tests only, changes nothing): HALO_H3_AI1_METRICS=FILE writes
every actor every 2nd update (its side, status, action, distance to the
player) and the AI's rounds, hits on the player and grenades, for
an offline metrics script. HALO_H3_AI1_LOG=1: events logged.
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
#include "ai/ai_globals.h"
#include "memory/data.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "h3_cache.h"
#include "h3_survival.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef fopen
#undef malloc
#undef free
#undef calloc
#undef realloc
#ifdef HALO_64BIT
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
#endif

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
	a1.round = !(HALO_ENV_TICK("HALO_H3_AI_ROUND1") && !atoi(HALO_ENV_TICK("HALO_H3_AI_ROUND1")));
	for (k = 0; k < 6; k++)
		a1.steps[k] = a1.round && !(getenv(names[k]) && !atoi(getenv(names[k])));
	a1.log = HALO_ENV_TICK("HALO_H3_AI1_LOG") ? atoi(HALO_ENV_TICK("HALO_H3_AI1_LOG")) : 0;
}

/* a Halo 3 campaign level, these behaviours on and the step's switch on */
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

static char const *m1_task_name(long actor_index);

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
		fprintf(file, "A %ld %lx %d %s %ld %d %d %d %d %d %d %ld %ld %ld %ld %d %s\n", tick, (unsigned long)iterator.datum_index,
			(int)m1_actor_ally(actor, team), variant, encounter != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(encounter) : -1L,
			(int)actor->state.mode, (int)actor->state.combat_status, (int)actor->state.action, (int)h3_spec_ai_status(iterator.datum_index),
			(int)actor->meta.dormant, (int)active, M1_CENTI(sqrt(distance_squared3d(&origin, &at))), M1_CENTI(origin.x), M1_CENTI(origin.y),
			M1_CENTI(origin.z), (int)target_player, m1_task_name(iterator.datum_index));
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


/* ---------- step 0: nobody stays asleep

This engine lets an encounter none of whose actors a player can see go
dormant (encounters.c: no update, no perception, no hearing), and an actor
knows of an enemy only by its own perception. Halo 3's allies are never
asleep, and an enemy squad wakes as a whole in the update any member
perceives an enemy, hears combat within its hearing distance or is damaged
(measured). Here:
- every squad of the player's side with a living actor is kept active
  wherever it is (the earlier campaign AI kept them so only within 40 wu of the player,
  h3_ai.c h3a_allies_awake_update, which stands down while this is on);
- an enemy squad with a living actor within the hearing distance (40 wu,
  the AI model's hearing distance) of the player, or of a fight (an actor of any side
  with an enemy in sight), is kept active, so it perceives and hears as the
  engine's actors do; let go past 50 wu (inferred margin, as h3_ai.c's);
- the squad wakes as a whole: in the update one member perceives an enemy
  (its target an enemy it has seen, the engine's "definite" or better) or is
  damaged, every member that knows of no enemy (combat status 0) is given
  that enemy (the engine's magic sight on it, as ai_magically_see_unit:
  its prop made and seen for 150 updates - the member's own perception
  carries on from there); one in the engine's sleeping mode is woken.
HALO_H3_AI1_WAKE=0: none of it (the earlier kept-awake ring stands again). */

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
	long last_logged, last_tick;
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

/* the enemy unit an actor sees NOW (its target, seen within the last second - a member only told of
the enemy is no source, so a squad's knowledge does not feed itself and search / give-up can happen), NONE none */
static long w0_perceived_enemy(struct actor_datum const *actor)
{
	struct prop_datum *prop;

	if (actor->target.target_prop_index == NONE || actor->state.combat_status < W0_STATUS_DEFINITE)
		return NONE;
	prop = prop_get(actor->target.target_prop_index);
	if (!prop->enemy || prop->unit_index == NONE || !object_try_and_get(prop->unit_index) ||
		prop->last_visible_time == NONE || prop->last_visible_time < (long)game_time_get() - TICKS_PER_SECOND)
	{
		return NONE;
	}
	return prop->unit_index;
}

/* the group a wake / a share reaches: the squads under one objective (measured: five actors of three squads reacted in one
update), else the actor's own encounter; within W0_NEAR of the source (inferred). Defined with the tasks, below */
static long a1_share_group(struct actor_datum const *actor);
#define A1_SHARE_GROUPS (W0_ENCOUNTERS + 256)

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
	static long waker_enemy[A1_SHARE_GROUPS];
	static real_point3d waker_at[A1_SHARE_GROUPS];
	static unsigned char fighting_near[W0_ENCOUNTERS];
	static real_point3d fights[64];
	long fight_count = 0;
	long i;

	/* (a new level, or time gone back - a revert -: the flags this file set are not known to be its any more) */
	if (w0.scenario != (void const *)scenario || tick < w0.last_tick)
	{
		w0.scenario = scenario;
		w0_reset();
	}
	w0.last_tick = tick;
	if (!scenario || !encounter_data || player == NONE || (player_unit = player_get(player)->unit_index) == NONE ||
		!(player_object = object_try_and_get(player_unit)))
	{
		return;
	}
	object_get_origin(player_object->object.parent_object_index != NONE ? player_object->object.parent_object_index : player_unit, &at);
	for (i = 0; i < W0_ENCOUNTERS; i++)
	{
		nearest[i] = 1e9f;
		fighting_near[i] = 0;
	}
	for (i = 0; i < A1_SHARE_GROUPS; i++)
		waker_enemy[i] = NONE;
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
		{
			long g = a1_share_group(actor);

			if (g >= 0 && g < A1_SHARE_GROUPS && enemy != NONE && waker_enemy[g] == NONE)
			{
				waker_enemy[g] = enemy;
				waker_at[g] = origin;
			}
		}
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
	/* the squads woken as a whole (every squad of the source's objective, within W0_NEAR of the source; with
	h3_ai_round2.c's alarm by distance on, not) */
	data_iterator_new(&iterator, actor_data);
	while (!__extension__ ({ boolean h3_ai2_alarm_by_distance(void); h3_ai2_alarm_by_distance(); }) &&
		(actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
		long g = a1_share_group(actor);
		real_point3d origin;

		if (g < 0 || g >= A1_SHARE_GROUPS || waker_enemy[g] == NONE || !unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			actor->meta.swarm || !(actor->state.combat_status == 0 || actor->state.mode == W0_MODE_ASLEEP))
		{
			continue;
		}
		object_get_origin(actor->meta.unit_index, &origin);
		if (distance_squared3d(&origin, &waker_at[g]) > W0_NEAR * W0_NEAR)
			continue;
		if (w0_tell(iterator.datum_index, waker_enemy[g]))
		{
			w0.actors_woken++;
			if (a1.log)
				platform_log("h3 ai1: wake %ld: actor %lx (%s) told of %lx (%s)", tick, (unsigned long)iterator.datum_index,
					m1_short_name(actor->meta.variant_definition_index), (unsigned long)waker_enemy[g],
					m1_short_name(object_get(waker_enemy[g])->definition_index));
		}
	}
	if (tick - w0.last_logged >= 1800 || tick < w0.last_logged)
	{
		w0.last_logged = tick;
		platform_log("h3 ai1: wake: %ld members woken (%ld from sleep); %ld squads kept active now", w0.actors_woken, w0.woken_from_sleep,
			w0.kept_now);
	}
}

/* (h3_ai.c h3a_allies_awake_update) step 0 keeps the squads active itself */
H2_ALIGN boolean h3_ai1_keeps_awake(void)
{
	return h3_ai1_step(0);
}


/* ---------- steps 1-3: the objectives

Step 1: the scenario's AI objectives (the 360's 0x71C, 0x6D8 of
this reader's translated scenario - the earlier reader read the same block, for
its tasks' areas' places only), their tasks' fields, the zones' areas and firing positions (an area's positions:
the zone's whose area index is it) and the squad groups' initial
objectives, read once a level is made; counts logged per mission.

Step 2: the task tree run. Every T1_PERIOD updates, for each objective with
a living actor: a task is active while it is not disabled, not inhibited on
this difficulty, its parent active (roots always), its condition true (the
mission's own script evaluator, h3_campaign.c; a condition it cannot answer
is taken as false - inferred) or none, and not exhausted; latch on keeps it
active whatever its condition does later, latch off keeps it off once it
went off. Each living actor of the objective's squads (a squad's own
objective as the scripts last set it, else its group's) is put in the best
task: among active siblings the highest priority first, a task's children
before itself (inferred: a child is a narrower case of its parent), a gate
holding no actors itself; the task must take it (filter and its exclusive
flag, squad group filter, capacity max - 0 unlimited -, lifetime, single
use). Re-done each period: hand-over to a better task, a drop to the best
remaining one. A task is exhausted for good once "maximum body count" of
its actors died in it, or its actors' summed strength fell below
"minimum strength" of the actors it held (inferred reading). ai_task_count
and the other AI counts of a task value answer its whole subtree's living
actors (h3_campaign.c asks h3_ai1_task_value). Not done: capacity min, the
pureform distribution, entry/exhaustion scripts (command scripts: the
Brute berserk stand-in, below).

Step 3: an actor takes firing positions only in its task's areas. Each
squad's encounter firing positions are written from the areas its actors'
tasks hold (a group letter per area, at most 26 areas a squad; the room the
level made for the encounter spread over them), and the engine's group mask
of an actor (actor_firing_position.c actor_get_firing_position_group) is its
task's areas' letters - search areas only while searching (inferred, as
Halo 2's). A follow-the-player task keeps only its areas nearest
the player (an area's mean within the nearest area's distance + 2 x the
task's radius + 4 wu, inferred); a "lead the player" task the same. An actor
whose position left its mask is sent to choose again. Allies with a task
are no longer moved by h3_ai.c's follow ring (the original game's
AI never puts them beside the player). */

enum
{
	T1_MAXIMUM_OBJECTIVES = 256,
	T1_MAXIMUM_TASKS = 2048,
	T1_MAXIMUM_TASK_AREAS = 8192,
	T1_MAXIMUM_AREAS = 4096,
	T1_MAXIMUM_POSITIONS = 32768,
	T1_MAXIMUM_ZONES = 256,
	T1_MAXIMUM_GROUPS = 256,
	T1_PERIOD = 5,
	T1_SLOTS = 26,
	T1_ENCOUNTERS = 1024,
	T1_MAXIMUM_SQUADS = 512,

	/* (this reader's scenario: the 360 tag translated into MCC's layout by h3_x360.c (h3_x360_tags.inc) - squad groups
	0x378, zones 0x390, AI objectives 0x6D8 (the 360's 0x380, 0x398, 0x71C); the objective, task,
	area and zone structures keep the 360's layout inside) */
	T1_SCNR_GROUPS = 0x378,
	T1_SCNR_ZONES = 0x390,
	T1_SCNR_OBJECTIVES = 0x6D8,

	/* task flags (0x00) */
	T1_LATCH_ON = 1 << 0,
	T1_LATCH_OFF = 1 << 1,
	T1_GATE = 1 << 2,
	T1_SINGLE_USE = 1 << 3,
	T1_SUPPRESS_COMBAT = 1 << 4,
	T1_BLIND = 1 << 6,
	T1_DEAF = 1 << 7,
	T1_BRAINDEAD = 1 << 8,
	T1_MAGIC_SIGHT = 1 << 9,
	T1_DISABLED = 1 << 10,
	/* inhibit (0x02) */
	T1_INHIBIT_VEHICLES = 1 << 2,
	T1_INHIBIT_GRENADES = 1 << 3,
	T1_INHIBIT_BERSERK = 1 << 4,
	/* area types */
	T1_AREA_SEARCH = 1,
	T1_AREA_CORE = 2,
};

struct t1_task
{
	char name[32];
	short objective;
	unsigned short flags, inhibit, inhibit_difficulty;
	short movement, follow, follow_squad;
	float follow_radius;
	short entry_script, command_script, exhaustion_script, group_filter;
	short priority, first_child, next_sibling, parent;      /* (this file's task indices, NONE none) */
	short condition;
	short lifetime, filter_flags, filter, capacity_min, capacity_max, maximum_bodies, style;
	float minimum_strength;
	long area_first;
	short area_count;
	/* (the run) */
	boolean berserk_script;     /* (its command script makes its actor berserk) */
	boolean active, was_active, went_off, exhausted, used, condition_unknown_logged;
	short count, subtree, bodies, entered, most;
	float strength, subtree_strength;
	long active_since;
	/* (Firefight, ODST's tasks: the seconds a task stays on once it turns on - sc100's hold_task holds a new wave three
	seconds; 0 none - and whether that time is over, until the scripts reset the objective) */
	float duration;
	boolean timed_out;
	boolean zone_follow;        /* (Firefight: a follow task given its objective's zone's areas, step 1) */
};

struct t1_task_area
{
	short type, flags;
	long area;              /* (this file's area index, NONE: not found) */
};

struct t1_area
{
	char name[32];
	short zone;
	float mean[3];
	long first_position, position_count;    /* (into t1.positions, by area) */
};

struct t1_objective
{
	char name[32];
	short zone;
	long first_task, task_count;
	short roots[64];
	short root_count;
};

static struct
{
	boolean loaded;
	void const *made_for;   /* (the scenario the data was read for) */
	long objective_count, task_count, task_area_count, area_count, position_count, zone_count;
	char mission[128];
	struct t1_objective *objectives;
	struct t1_task *tasks;
	struct t1_task_area *task_areas;
	struct t1_area *areas;
	float (*positions)[3];
	long zone_first_area[T1_MAXIMUM_ZONES];
	short group_objective[T1_MAXIMUM_GROUPS];
	short group_parent[T1_MAXIMUM_GROUPS];
	long group_count;
	/* (the run) */
	long last_tick;
	short actor_task[MAXIMUM_ACTORS];        /* NONE none */
	long actor_of[MAXIMUM_ACTORS];
	short actor_squad[MAXIMUM_ACTORS];
	unsigned long actor_mask[MAXIMUM_ACTORS];        /* (step 3: its areas' letters, searching and not) */
	unsigned long actor_search_mask[MAXIMUM_ACTORS];
	long actor_entered[MAXIMUM_ACTORS];
	long actor_sent[MAXIMUM_ACTORS];         /* (step 3: when it was last sent to its task's positions) */
	long actor_unit[MAXIMUM_ACTORS];         /* (its unit, for the body count) */
	short encounter_objective[T1_ENCOUNTERS];
	long erased_not_bodies;
	/* (step 3: an encounter's letters - the area each holds - and what was last written) */
	long slot_area[T1_ENCOUNTERS][T1_SLOTS];
	unsigned char slots_written[T1_ENCOUNTERS];
	unsigned long written_serial[T1_ENCOUNTERS];
	long handovers, assignments, evaluations, unknown_conditions, writes, cleared, walked, exhausted, berserks;
	long last_logged;
} t1;

boolean h3_campaign_script_value(long script, float *value);
boolean h3_campaign_script_mentions(long script, char const *word);
extern void actor_berserk(long actor_index, boolean berserk);
char const *h3_campaign_script_name(long script);
long h3_campaign_squad_count(void);
boolean h3_campaign_squad_get(long squad, char const **name, short *encounter, short *objective, short *group, boolean *placed);
short game_difficulty_level_get(void);

static boolean a1_switch(int step)
{
	a1_switches();
	return step >= 0 && step < 6 && a1.steps[step];
}

/* (h3_campaign.c squad_migrate) step 3 writes a squad's firing positions itself */
H2_ALIGN boolean h3_ai1_writes_positions(void)
{
	return a1_switch(3) && a1_switch(2) && t1.loaded;
}

static void t1_free(void)
{
	free(t1.objectives);
	free(t1.tasks);
	free(t1.task_areas);
	free(t1.areas);
	free(t1.positions);
	t1.objectives = NULL;
	t1.tasks = NULL;
	t1.task_areas = NULL;
	t1.areas = NULL;
	t1.positions = NULL;
	t1.loaded = FALSE;
	t1.objective_count = t1.task_count = t1.task_area_count = t1.area_count = t1.position_count = t1.zone_count = 0;
}

static void t1_text(struct h3_cache *cache, unsigned long address, char *out, size_t size)
{
	char text[33];

	if (!h3_cache_read(cache, address, 32, text))
		text[0] = 0;
	text[32] = 0;
	snprintf(out, size, "%s", text);
}

/* ---------- the tasks' run state kept: with the mission's checkpoint (h3_campaign.c, beside
giants_checkpoint) and across a level made again for another BSP of the same mission - latches, bodies, exhaustion,
lifetime, single use, the actor-to-task map and the encounters' letters (their positions are the checkpoint's) */

struct t1_run_state
{
	boolean active, was_active, went_off, exhausted, used;
	short bodies, entered, most;
	long active_since;
};

struct t1_keep
{
	boolean taken;
	char mission[128];
	long task_count;
	struct t1_run_state tasks[T1_MAXIMUM_TASKS];
	short actor_task[MAXIMUM_ACTORS];
	long actor_of[MAXIMUM_ACTORS], actor_entered[MAXIMUM_ACTORS], actor_unit[MAXIMUM_ACTORS];
	long slot_area[T1_ENCOUNTERS][T1_SLOTS];
	unsigned char slots_written[T1_ENCOUNTERS];
	long saved, restored;
};
static struct t1_keep t1c, t1keep;

static void t1_state_copy(boolean restore, struct t1_keep *keep)
{
	long k;

	if (!restore)
	{
		snprintf(keep->mission, sizeof(keep->mission), "%s", t1.mission);
		keep->task_count = t1.task_count;
		for (k = 0; k < t1.task_count; k++)
		{
			struct t1_task const *task = &t1.tasks[k];
			struct t1_run_state *r = &keep->tasks[k];

			r->active = task->active, r->was_active = task->was_active, r->went_off = task->went_off;
			r->exhausted = task->exhausted, r->used = task->used;
			r->bodies = task->bodies, r->entered = task->entered, r->most = task->most, r->active_since = task->active_since;
		}
		memcpy(keep->actor_task, t1.actor_task, sizeof(keep->actor_task));
		memcpy(keep->actor_of, t1.actor_of, sizeof(keep->actor_of));
		memcpy(keep->actor_entered, t1.actor_entered, sizeof(keep->actor_entered));
		memcpy(keep->actor_unit, t1.actor_unit, sizeof(keep->actor_unit));
		memcpy(keep->slot_area, t1.slot_area, sizeof(keep->slot_area));
		memcpy(keep->slots_written, t1.slots_written, sizeof(keep->slots_written));
		keep->taken = TRUE;
		keep->saved++;
		return;
	}
	if (!keep->taken || keep->task_count != t1.task_count || strcmp(keep->mission, t1.mission))
		return;
	for (k = 0; k < t1.task_count; k++)
	{
		struct t1_task *task = &t1.tasks[k];
		struct t1_run_state const *r = &keep->tasks[k];

		task->active = r->active, task->was_active = r->was_active, task->went_off = r->went_off;
		task->exhausted = r->exhausted, task->used = r->used;
		task->bodies = r->bodies, task->entered = r->entered, task->most = r->most, task->active_since = r->active_since;
	}
	memcpy(t1.actor_task, keep->actor_task, sizeof(t1.actor_task));
	memcpy(t1.actor_of, keep->actor_of, sizeof(t1.actor_of));
	memcpy(t1.actor_entered, keep->actor_entered, sizeof(t1.actor_entered));
	memcpy(t1.actor_unit, keep->actor_unit, sizeof(t1.actor_unit));
	memcpy(t1.slot_area, keep->slot_area, sizeof(t1.slot_area));
	memcpy(t1.slots_written, keep->slots_written, sizeof(t1.slots_written));
	keep->restored++;
}

/* (h3_campaign.c, beside giants_checkpoint) the mission's checkpoint saved (FALSE) / gone back to (TRUE) */
H2_ALIGN void h3_ai1_checkpoint(boolean restore)
{
	if (!t1.loaded)
		return;
	t1_state_copy(restore, &t1c);
	if (restore)
		platform_log("h3 ai1: checkpoint: the tasks' run state restored (%ld saves, %ld restores)", t1c.saved, t1c.restored);
}

/* (h3_campaign.c, the level's make) step 1 */
boolean h3_level_odst(void);

/* ODST's task filter numbers to Halo 3's (ODST adds in combat 5, disengaged 8, has an engineer 10, engineer 36 and
rifle 38 and moves the rest up - summers-aaron/halo-3-odst ee05873bf1df2ee67cb3359e6e5786027aa913dd
include/ai/objective_task_filters.h against summers-aaron/halo-3-xbox-360 f0728e3's): ODST's own filters map to
T1_FILTER_ODST_* past Halo 3's last (46); sighted player is Halo 3's 5, sighted enemy its 6 */
#define T1_FILTER_ODST_IN_COMBAT 100
#define T1_FILTER_ODST_DISENGAGED 101
#define T1_FILTER_ODST_ENGINEER 102
#define T1_FILTER_ODST_RIFLE 103
static short t1_odst_filter(short filter)
{
	if (filter <= 4)
		return filter;
	switch (filter)
	{
	case 5: return T1_FILTER_ODST_IN_COMBAT;
	case 6: return 5;
	case 7: return 6;
	case 8: return T1_FILTER_ODST_DISENGAGED;
	case 9: return 7;
	case 10: case 36: return T1_FILTER_ODST_ENGINEER;
	case 37: return 33;
	case 38: return T1_FILTER_ODST_RIFLE;
	}
	if (filter >= 11 && filter <= 35)
		return (short)(filter - 3);
	if (filter >= 39 && filter <= 51)
		return (short)(filter - 5);
	return filter;
}
boolean h3_survival_asked(void);
H2_ALIGN void h3_ai1_objectives_load(struct h3_cache *cache, unsigned long scenario)
{
	long zone_count = 0, objective_count = 0, group_count = 0, z, o, t, k;
	unsigned long zones = 0, objectives = 0, groups = 0;
	static int stood;
	/* (Halo 3: ODST, Firefight only - its campaign is left as it was: the same blocks at ODST's places, each offset checked in
	sc100.map. Zones 0x3C4, 0x3C each, firing positions 0x24, areas 0x30 (0xA8 each); squad groups 0x3AC, the objective at 0x26;
	objectives 0x718, 0x24 each: zone 0x12, first task 0x14, tasks 0x18; a task 0xE8: movement to radius 8 higher, the scripts
	and group filter 0x18 higher, its name on 0x1C higher) */
	boolean odst = h3_level_odst() && h3_survival_asked();
	unsigned long zone_size = odst ? 0x3CUL : 0x40UL, zone_positions = odst ? 0x24UL : 0x28UL, zone_areas = odst ? 0x30UL : 0x34UL;
	unsigned long area_size = odst ? 0xA8UL : 0x6CUL, objective_size = odst ? 0x24UL : 0x14UL, task_size = odst ? 0xE8UL : 0xCCUL;
	unsigned long task_early = odst ? 8UL : 0UL, task_scripts = odst ? 0x18UL : 0UL, task_late = odst ? 0x1CUL : 0UL;
	long counts[5] = { 0, 0, 0, 0, 0 };    /* (tasks with a follow, with a condition, gates, exclusive, a berserk command script) */

	/* (a level made again for another BSP of the same mission keeps the run; its encounters' letters are the new
	level's to write) */
	if (t1.loaded)
		t1_state_copy(FALSE, &t1keep);
	t1_free();
	memset(t1.slots_written, 0, sizeof(t1.slots_written));
	t1.made_for = NULL;
	if (!a1_switch(1))
		return;
	snprintf(t1.mission, sizeof(t1.mission), "%s", h3_cache_scenario_path(cache));
	if (!stood)
		stood = 1;
	/* the zones: their areas and firing positions */
	if (!h3_cache_block(cache, scenario + (odst ? 0x3C4UL : (unsigned long)T1_SCNR_ZONES), zone_size, &zone_count, &zones) || zone_count < 1 || zone_count > T1_MAXIMUM_ZONES ||
		!h3_cache_block(cache, scenario + (odst ? 0x718UL : (unsigned long)T1_SCNR_OBJECTIVES), objective_size, &objective_count, &objectives) || objective_count < 1 ||
		objective_count > T1_MAXIMUM_OBJECTIVES)
	{
		platform_log("h3 ai1: objectives: none read (zones %ld, objectives %ld)", zone_count, objective_count);
		return;
	}
	t1.areas = calloc(T1_MAXIMUM_AREAS, sizeof(*t1.areas));
	t1.positions = malloc(sizeof(*t1.positions) * T1_MAXIMUM_POSITIONS);
	t1.objectives = calloc((size_t)objective_count, sizeof(*t1.objectives));
	t1.tasks = calloc(T1_MAXIMUM_TASKS, sizeof(*t1.tasks));
	t1.task_areas = calloc(T1_MAXIMUM_TASK_AREAS, sizeof(*t1.task_areas));
	if (!t1.areas || !t1.positions || !t1.objectives || !t1.tasks || !t1.task_areas)
	{
		t1_free();
		return;
	}
	t1.zone_count = zone_count;
	for (z = 0; z < zone_count; z++)
	{
		unsigned long zone = zones + zone_size * (unsigned long)z, positions = 0, areas = 0;
		long position_count = 0, area_count = 0, a, f;

		t1.zone_first_area[z] = t1.area_count;
		if (!h3_cache_block(cache, zone + zone_areas, area_size, &area_count, &areas))
			area_count = 0;
		if (!h3_cache_block(cache, zone + zone_positions, 0x28, &position_count, &positions))
			position_count = 0;
		for (a = 0; a < area_count && t1.area_count < T1_MAXIMUM_AREAS; a++)
		{
			struct t1_area *area = &t1.areas[t1.area_count++];
			unsigned long at = areas + area_size * (unsigned long)a;

			t1_text(cache, at, area->name, sizeof(area->name));
			area->zone = (short)z;
			for (k = 0; k < 3; k++)
				area->mean[k] = h3_cache_readf(cache, at + 0x24 + 4 * (unsigned long)k);
			area->first_position = t1.position_count;
			for (f = 0; f < position_count && t1.position_count < T1_MAXIMUM_POSITIONS; f++)
			{
				unsigned long position = positions + 0x28UL * (unsigned long)f;

				if (h3_cache_read16(cache, position + 0x14) == a && h3_cache_read(cache, position, 12, t1.positions[t1.position_count]))
					t1.position_count++;
			}
			area->position_count = t1.position_count - area->first_position;
		}
	}
	/* the squad groups' initial objectives */
	if (h3_cache_block(cache, scenario + (odst ? 0x3ACUL : (unsigned long)T1_SCNR_GROUPS), 0x28, &group_count, &groups) && group_count > 0)
	{
		t1.group_count = group_count < T1_MAXIMUM_GROUPS ? group_count : T1_MAXIMUM_GROUPS;
		for (k = 0; k < t1.group_count; k++)
		{
			t1.group_parent[k] = h3_cache_read16(cache, groups + 0x28UL * (unsigned long)k + 0x20);
			t1.group_objective[k] = h3_cache_read16(cache, groups + 0x28UL * (unsigned long)k + (odst ? 0x26UL : 0x24UL));
		}
	}
	/* the objectives and their tasks */
	t1.objective_count = objective_count;
	for (o = 0; o < objective_count; o++)
	{
		struct t1_objective *objective = &t1.objectives[o];
		unsigned long at = objectives + objective_size * (unsigned long)o, tasks = 0;
		long task_count = 0;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, at));

		snprintf(objective->name, sizeof(objective->name), "%s", name ? name : "?");
		objective->zone = h3_cache_read16(cache, at + (odst ? 0x12UL : 4UL));
		objective->first_task = t1.task_count;
		if (!h3_cache_block(cache, at + (odst ? 0x18UL : 8UL), task_size, &task_count, &tasks))
			task_count = 0;
		for (t = 0; t < task_count && t1.task_count < T1_MAXIMUM_TASKS; t++)
		{
			struct t1_task *task = &t1.tasks[t1.task_count];
			unsigned long e = tasks + task_size * (unsigned long)t, areas = 0;
			long area_count = 0, a;
			short relative;

			memset(task, 0, sizeof(*task));
			task->objective = (short)o;
			task->flags = (unsigned short)h3_cache_read16(cache, e + 0x00);
			task->inhibit = (unsigned short)h3_cache_read16(cache, e + 0x02);
			task->inhibit_difficulty = (unsigned short)h3_cache_read16(cache, e + 0x04);
			task->movement = h3_cache_read16(cache, e + task_early + 0x06);
			task->follow = h3_cache_read16(cache, e + task_early + 0x08);
			task->follow_squad = h3_cache_read16(cache, e + task_early + 0x0A);
			task->follow_radius = h3_cache_readf(cache, e + task_early + 0x0C);
			task->duration = odst ? h3_cache_readf(cache, e + 0x20) : 0.0f;
			task->entry_script = h3_cache_read16(cache, e + task_scripts + 0x70);
			task->command_script = h3_cache_read16(cache, e + task_scripts + 0x72);
			task->exhaustion_script = h3_cache_read16(cache, e + task_scripts + 0x74);
			task->group_filter = h3_cache_read16(cache, e + task_scripts + 0x76);
			name = h3_cache_string(cache, h3_cache_read32(cache, e + task_late + 0x88));
			snprintf(task->name, sizeof(task->name), "%s", name ? name : "?");
			task->priority = h3_cache_read16(cache, e + task_late + 0x8C);
			relative = h3_cache_read16(cache, e + task_late + 0x8E);
			task->first_child = relative >= 0 && relative < task_count ? (short)(objective->first_task + relative) : (short)NONE;
			relative = h3_cache_read16(cache, e + task_late + 0x90);
			task->next_sibling = relative >= 0 && relative < task_count ? (short)(objective->first_task + relative) : (short)NONE;
			relative = h3_cache_read16(cache, e + task_late + 0x92);
			task->parent = relative >= 0 && relative < task_count ? (short)(objective->first_task + relative) : (short)NONE;
			task->condition = h3_cache_read16(cache, e + task_late + 0xA0);
			task->lifetime = h3_cache_read16(cache, e + task_late + 0xA2);
			task->filter_flags = h3_cache_read16(cache, e + task_late + 0xA4);
			task->filter = h3_cache_read16(cache, e + task_late + 0xA6);
			if (odst)
				task->filter = t1_odst_filter(task->filter);
			task->capacity_min = h3_cache_read16(cache, e + task_late + 0xA8);
			task->capacity_max = h3_cache_read16(cache, e + task_late + 0xAA);
			task->maximum_bodies = h3_cache_read16(cache, e + task_late + 0xAC);
			task->style = h3_cache_read16(cache, e + task_late + 0xAE);
			task->minimum_strength = h3_cache_readf(cache, e + task_late + 0xB0);
			task->area_first = t1.task_area_count;
			if (!h3_cache_block(cache, e + task_late + 0xB4, 0x0A, &area_count, &areas))
				area_count = 0;
			for (a = 0; a < area_count && t1.task_area_count < T1_MAXIMUM_TASK_AREAS; a++)
			{
				struct t1_task_area *ta = &t1.task_areas[t1.task_area_count++];
				unsigned long at2 = areas + 0x0AUL * (unsigned long)a;
				short zone = h3_cache_read16(cache, at2 + 6), area = h3_cache_read16(cache, at2 + 8);

				ta->type = h3_cache_read16(cache, at2);
				ta->flags = h3_cache_read16(cache, at2 + 2);
				ta->area = zone >= 0 && zone < zone_count && area >= 0 &&
					t1.zone_first_area[zone] + area < (zone + 1 < zone_count ? t1.zone_first_area[zone + 1] : t1.area_count) ?
					t1.zone_first_area[zone] + area : NONE;
			}
			/* (Firefight, ODST only: a follow task with no areas of its own - obj_survival's infantry_follow, hero_follow,
			remaining_task, bonus_follow - follows the player through its objective's zone: every area of that zone is its, and
			step 3 keeps the ones nearest the player, as for any follow task. Without them its actors had no places but their
			spawn's and never came. HALO_ODST_FOLLOW_AREAS=0: as before) */
			if (odst && t1.task_area_count == task->area_first && (task->follow == 1 || task->follow == 3) && objective->zone >= 0 &&
				objective->zone < zone_count && !(HALO_ENV_TICK("HALO_ODST_FOLLOW_AREAS") && !atoi(HALO_ENV_TICK("HALO_ODST_FOLLOW_AREAS"))))
			{
				long first = t1.zone_first_area[objective->zone];
				long last = objective->zone + 1 < zone_count ? t1.zone_first_area[objective->zone + 1] : t1.area_count;

				for (a = first; a < last && t1.task_area_count < T1_MAXIMUM_TASK_AREAS; a++)
				{
					struct t1_task_area *ta = &t1.task_areas[t1.task_area_count++];

					ta->type = 0;
					ta->flags = 0;
					ta->area = a;
				}
				task->zone_follow = TRUE;
			}
			task->area_count = (short)(t1.task_area_count - task->area_first);
			task->berserk_script = task->command_script >= 0 && h3_campaign_script_mentions(task->command_script, "berserk");
			counts[3 + 1] += task->berserk_script;
			counts[0] += task->follow == 1 || task->follow == 3;
			counts[1] += task->condition >= 0;
			counts[2] += (task->flags & T1_GATE) != 0;
			counts[3] += (task->filter_flags & 1) != 0;
			t1.task_count++;
		}
		objective->task_count = t1.task_count - objective->first_task;
		/* (the roots in the objective's own order - its first task, then the next-sibling links; by index when
		that chain is not whole) */
		{
			short first = h3_cache_read16(cache, at + (odst ? 0x14UL : 6UL)), r;
			int guard = 0;

			if (first >= 0 && first < objective->task_count)
			{
				for (r = (short)(objective->first_task + first); r != NONE && guard++ < 512 && objective->root_count < (short)NUMBEROF(objective->roots);
					r = t1.tasks[r].next_sibling)
				{
					if (t1.tasks[r].parent != NONE)
						break;
					objective->roots[objective->root_count++] = r;
				}
			}
			{
				long roots = 0;

				for (t = objective->first_task; t < t1.task_count; t++)
					roots += t1.tasks[t].parent == NONE;
				if (roots != objective->root_count)
				{
					objective->root_count = 0;
					for (t = objective->first_task; t < t1.task_count && objective->root_count < (short)NUMBEROF(objective->roots); t++)
						if (t1.tasks[t].parent == NONE)
							objective->roots[objective->root_count++] = (short)t;
				}
				if (roots > (long)NUMBEROF(objective->roots))
					platform_log("h3 ai1: objectives: %s has %ld root tasks, %d kept (L5)", objective->name, roots, (int)NUMBEROF(objective->roots));
			}
		}
	}
	if (t1.task_count >= T1_MAXIMUM_TASKS || t1.task_area_count >= T1_MAXIMUM_TASK_AREAS || t1.area_count >= T1_MAXIMUM_AREAS ||
		t1.position_count >= T1_MAXIMUM_POSITIONS)
	{
		platform_log("h3 ai1: objectives: a limit was reached (L5): tasks %ld/%d, task areas %ld/%d, areas %ld/%d, positions %ld/%d",
			t1.task_count, (int)T1_MAXIMUM_TASKS, t1.task_area_count, (int)T1_MAXIMUM_TASK_AREAS, t1.area_count, (int)T1_MAXIMUM_AREAS,
			t1.position_count, (int)T1_MAXIMUM_POSITIONS);
	}
	t1.loaded = TRUE;
	if (t1keep.taken && !strcmp(t1keep.mission, t1.mission) && t1keep.task_count == t1.task_count)
	{
		t1_state_copy(TRUE, &t1keep);
		memset(t1.slots_written, 0, sizeof(t1.slots_written));
		platform_log("h3 ai1: objectives: the same mission made again - the tasks' run state kept");
	}
	t1keep.taken = FALSE;
	platform_log("h3 ai1: objectives read (step 1, section 1b): %ld objectives, %ld tasks (%ld with a condition, %ld gates, %ld follow or "
		"lead the player, %ld exclusive, %ld with a berserk command script), %ld task areas, %ld zones with %ld areas and %ld firing positions, "
		"%ld squad groups", t1.objective_count, t1.task_count, counts[1], counts[2], counts[0], counts[3], counts[4], t1.task_area_count,
		t1.zone_count, t1.area_count,
		t1.position_count, t1.group_count);
	{
		char const *dump = getenv("HALO_H3_AI1_DUMP");
		FILE *file = dump && *dump ? fopen(dump, "w") : NULL;

		if (file)
		{
			for (o = 0; o < t1.objective_count; o++)
			{
				struct t1_objective const *objective = &t1.objectives[o];

				fprintf(file, "objective %ld %s zone %d tasks %ld\n", o, objective->name, (int)objective->zone, objective->task_count);
				for (t = objective->first_task; t < objective->first_task + objective->task_count; t++)
				{
					struct t1_task const *task = &t1.tasks[t];

					fprintf(file, "  task %ld %s pri %d parent %d child %d next %d flags %x inhibit %x diff %x filter %d/%x group %d cap %d..%d "
						"bodies %d style %d move %d follow %d r%ld cond %d areas %d cmd %d\n", t - objective->first_task, task->name,
						(int)task->priority, task->parent != NONE ? (int)(task->parent - objective->first_task) : -1,
						task->first_child != NONE ? (int)(task->first_child - objective->first_task) : -1,
						task->next_sibling != NONE ? (int)(task->next_sibling - objective->first_task) : -1, (unsigned)task->flags,
						(unsigned)task->inhibit, (unsigned)task->inhibit_difficulty, (int)task->filter, (unsigned)task->filter_flags,
						(int)task->group_filter, (int)task->capacity_min, (int)task->capacity_max, (int)task->maximum_bodies, (int)task->style,
						(int)task->movement, (int)task->follow, (long)(task->follow_radius * 10.0f), (int)task->condition,
						(int)task->area_count, (int)task->command_script);
				}
			}
			fclose(file);
		}
	}
}

/* ---------- step 2: the run */

/* an actor's character's name (its variant's, the first word: "grunt", "brute_captain", "marine") */
static void t1_character(struct actor_datum const *actor, char *out, size_t size)
{
	char const *name = m1_short_name(actor->meta.variant_definition_index);
	size_t k;

	snprintf(out, size, "%s", name);
	for (k = 0; out[k]; k++)
	{
		if (out[k] == ' ')
		{
			out[k] = 0;
			break;
		}
	}
}

static boolean t1_named(char const *character, char const *start)
{
	return !strncmp(character, start, strlen(start));
}

/* (inferred) a squad's leader: a Brute, an Elite or a captain/chieftain/sergeant - the kinds that lead packs */
static boolean t1_leader_kind(char const *character)
{
	return t1_named(character, "brute") || t1_named(character, "elite") || strstr(character, "captain") || strstr(character, "chieftain") ||
		strstr(character, "sgt") || strstr(character, "sergeant") || strstr(character, "johnson");
}

static float t1_strength(struct actor_datum const *actor)
{
	struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;

	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return 0.0f;
	if (unit->object.maximum_shield_vitality > 0.0f)
		return 0.5f * (unit->object.shield_vitality + unit->object.body_vitality);
	return unit->object.body_vitality;
}

static char const *t1_vehicle_name(struct actor_datum const *actor)
{
	struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
	long parent = unit ? object_get_ultimate_parent(actor->meta.unit_index) : NONE;

	if (!unit || parent == NONE || parent == actor->meta.unit_index || !object_try_and_get(parent))
		return NULL;
	return m1_short_name(object_get(parent)->definition_index);
}

/* (ODST's rifle filter) whether the actor holds a weapon named rifle (else none) */
static boolean t1_weapon_rifle(struct actor_datum const *actor)
{
	struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
	long weapon = unit ? unit_inventory_get_weapon(actor->meta.unit_index, unit->unit.current_weapon_index) : NONE;

	return weapon != NONE && object_try_and_get(weapon) && strstr(m1_short_name(object_get(weapon)->definition_index), "rifle") != NULL;
}

/* (t1_filter) the character of the actor being placed (computed once an actor) */
static char t1_char_now[48];

static boolean t1_filter_member(struct t1_task const *task, struct actor_datum const *actor, boolean squad_has_leader, long player_unit);
/* each squad's race filters that one of its living members fails, and the squad of the actor filtered now */
static unsigned long t1_squad_race_fail[T1_MAXIMUM_SQUADS];
static short t1_squad_now = NONE;

/* whether an actor passes a task's filter (the race filters inferred from the task counts):
a race filter (20-33) admits a squad as a whole - only when every living member is of that race */
static boolean t1_filter(struct t1_task const *task, struct actor_datum const *actor, boolean squad_has_leader, long player_unit)
{
	boolean h3_ai2_step(int step);

	if (task->filter >= 20 && task->filter <= 33 && t1_squad_now != NONE && h3_ai2_step(15))
		return !(t1_squad_race_fail[t1_squad_now] & (1UL << (task->filter - 20)));
	return t1_filter_member(task, actor, squad_has_leader, player_unit);
}

static boolean t1_filter_member(struct t1_task const *task, struct actor_datum const *actor, boolean squad_has_leader, long player_unit)
{
	char const *character = t1_char_now;
	char const *vehicle;
	float strength;
	/* (STAND-IN: "sighted" = the engine's status "visible" (7) or better) */
	boolean seen = actor->state.combat_status >= 7;

	if (task->filter == 0)
		return TRUE;
	vehicle = t1_vehicle_name(actor);
	switch (task->filter)
	{
	/* ("leader" = its squad has a living leader (The Ark's front_pack, capacity 5, a pack
	with its leader); "no leader" = its squad has none) */
	case 1: return squad_has_leader;
	case 2: return !squad_has_leader;
	case 3: return t1_named(character, "dervish") || t1_named(character, "arbiter");
	case 4:
	{
		struct object_datum *player = player_unit != NONE ? object_try_and_get(player_unit) : NULL;

		return vehicle && player && player->object.parent_object_index != NONE &&
			object_get_ultimate_parent(player_unit) == object_get_ultimate_parent(actor->meta.unit_index);
	}
	case 5:
		if (actor->target.target_prop_index == NONE || !seen)
			return FALSE;
		return prop_get(actor->target.target_prop_index)->unit_index == player_unit;
	case 6: return seen;
	case 7: return vehicle == NULL;
	case 8: case 9: case 10:
		strength = t1_strength(actor);
		return strength > (task->filter == 8 ? 0.25f : task->filter == 9 ? 0.5f : 0.75f);
	case 11: case 12: case 13:
		strength = t1_strength(actor);
		return strength < (task->filter == 11 ? 0.25f : task->filter == 12 ? 0.5f : 0.75f);
	/* (STAND-IN: the team filters 14-19 by the character's name, not the actor's team) */
	case 14: return t1_named(character, "marine") || t1_named(character, "odst") || t1_named(character, "miranda") || strstr(character, "johnson");
	case 15: return t1_named(character, "grunt") || t1_named(character, "jackal") || t1_named(character, "brute") || t1_named(character, "elite") ||
		t1_named(character, "hunter") || t1_named(character, "bugger") || t1_named(character, "dervish");
	case 16: return t1_named(character, "flood");
	case 17: return t1_named(character, "sentinel") || t1_named(character, "monitor");
	case 18: return strstr(character, "heretic") != NULL;
	case 19: return t1_named(character, "prophet");
	case 20: return t1_named(character, "elite");
	case 21: return t1_named(character, "jackal");
	case 22: return t1_named(character, "grunt");
	case 23: return t1_named(character, "hunter");
	case 24: return t1_named(character, "marine") || t1_named(character, "odst");
	case 25: return t1_named(character, "flood") && strstr(character, "combat");
	case 26: return t1_named(character, "flood") && strstr(character, "carrier");
	case 27: return t1_named(character, "sentinel");
	case 28: return t1_named(character, "brute");
	case 29: return t1_named(character, "prophet");
	case 30: return t1_named(character, "bugger");
	case 31: return t1_named(character, "flood") && strstr(character, "pureform");
	case 32: return t1_named(character, "guardian");
	case 33: return strstr(character, "sniper") != NULL;
	case 34: return vehicle != NULL;
	/* (ODST's own; STAND-INs: "in combat" = the engine's status "definite" (5) or better, "disengaged" never,
	"rifle" = a weapon named rifle (the decomp's ai type name not resolved)) */
	case T1_FILTER_ODST_IN_COMBAT: return actor->state.combat_status >= 5;
	case T1_FILTER_ODST_DISENGAGED: return FALSE;
	case T1_FILTER_ODST_ENGINEER: return t1_named(character, "engineer");
	case T1_FILTER_ODST_RIFLE: return t1_weapon_rifle(actor);
	default:
	{
		static char const *const kinds[] = { "scorpion", "ghost", "warthog", "spectre", "wraith", "phantom", "pelican", "banshee", "hornet",
			"chopper", "mauler", "mongoose" };

		if (task->filter >= 35 && task->filter <= 46)
			return vehicle && strstr(vehicle, kinds[task->filter - 35]) != NULL;
		return TRUE;
	}
	}
}

static boolean t1_group_in(short group, short filter)
{
	int depth;

	for (depth = 0; group != NONE && group >= 0 && group < t1.group_count && depth < 32; depth++)
	{
		if (group == filter)
			return TRUE;
		group = t1.group_parent[group];
	}
	return FALSE;
}

/* a squad's objective: its own as the scripts last set it, else its group's */
static short t1_squad_objective(short objective, short group)
{
	int depth;

	if (objective >= 0 && objective < t1.objective_count)
		return objective;
	for (depth = 0; group >= 0 && group < t1.group_count && depth < 32; depth++)
	{
		if (t1.group_objective[group] >= 0 && t1.group_objective[group] < t1.objective_count)
			return t1.group_objective[group];
		group = t1.group_parent[group];
	}
	return NONE;
}

/* a task's activation now */
static void t1_activate(short task_index, boolean parent_active, short difficulty)
{
	struct t1_task *task = &t1.tasks[task_index];
	boolean on = parent_active && !(task->flags & T1_DISABLED) && !(task->inhibit_difficulty & (1 << difficulty)) && !task->exhausted;
	short child;

	if (on && !(task->flags & T1_LATCH_ON && task->was_active) && task->condition >= 0)
	{
		float value;

		if (!h3_campaign_script_value(task->condition, &value))
		{
			value = 0.0f;
			t1.unknown_conditions++;
			/* (each such task named once in every run) */
			if (!task->condition_unknown_logged)
				platform_log("h3 ai1: task %s/%s: its condition %s not known here: off", t1.objectives[task->objective].name, task->name,
					h3_campaign_script_name(task->condition));
			task->condition_unknown_logged = TRUE;
		}
		on = value != 0.0f;
	}
	if (on && task->active && task->duration > 0.0f && (float)((long)game_time_get() - task->active_since) >= 30.0f * task->duration)
		task->timed_out = TRUE;
	if (task->timed_out)
		on = FALSE;
	if (task->flags & T1_LATCH_OFF && task->went_off)
		on = FALSE;
	if (task->was_active && !on)
		task->went_off = TRUE;
	if (on && !task->active)
		task->active_since = (long)game_time_get();
	task->active = on;
	if (on)
		task->was_active = TRUE;
	for (child = task->first_child; child != NONE; child = t1.tasks[child].next_sibling)
		t1_activate(child, on, difficulty);
}

/* the best task among a list of siblings for an actor, NONE none */
static short t1_best(short const *list, short n, struct actor_datum const *actor, short current, short squad_group, boolean squad_has_leader,
	long player_unit, short const *counts, int depth)
{
	short order[64], k, i, best = NONE;
	boolean exclusive = FALSE;

	if (depth > 16)
		return NONE;
	if (n > (short)NUMBEROF(order))
		n = (short)NUMBEROF(order);
	for (i = 0; i < n; i++)
		order[i] = list[i];
	/* (by priority, highest first; ties in their order) */
	for (i = 1; i < n; i++)
	{
		short v = order[i];

		for (k = i; k > 0 && t1.tasks[order[k - 1]].priority < t1.tasks[v].priority; k--)
			order[k] = order[k - 1];
		order[k] = v;
	}
	/* (an exclusive task among the siblings that takes it: only those - inferred) */
	for (i = 0; i < n; i++)
	{
		struct t1_task const *task = &t1.tasks[order[i]];

		if (task->active && (task->filter_flags & 1) && task->filter != 0 && t1_filter(task, actor, squad_has_leader, player_unit))
			exclusive = TRUE;
	}
	for (i = 0; i < n && best == NONE; i++)
	{
		struct t1_task const *task = &t1.tasks[order[i]];
		short children[64], child_count = 0, child, c;

		if (!task->active || (exclusive && !(task->filter_flags & 1)))
			continue;
		if (!t1_filter(task, actor, squad_has_leader, player_unit) || (task->group_filter >= 0 && !t1_group_in(squad_group, task->group_filter)))
			continue;
		for (child = task->first_child; child != NONE && child_count < (short)NUMBEROF(children); child = t1.tasks[child].next_sibling)
			children[child_count++] = child;
		if (child_count && (c = t1_best(children, child_count, actor, current, squad_group, squad_has_leader, player_unit, counts, depth + 1)) != NONE)
		{
			best = c;
			break;
		}
		if (task->flags & T1_GATE)
			continue;
		/* (the caller's counts leave this actor's own seat out, so the room is tested for everyone) */
		if (task->capacity_max > 0 && counts[order[i]] >= task->capacity_max)
			continue;
		if (order[i] != current)
		{
			if (task->lifetime > 0 && task->entered >= task->lifetime)
				continue;
			if ((task->flags & T1_SINGLE_USE) && task->used && task->count == 0)
				continue;
		}
		best = order[i];
	}
	return best;
}

static long t1_player_unit(void)
{
	long player = local_player_get_player_index(0);

	return player != NONE ? player_get(player)->unit_index : NONE;
}

/* a body: the actor in the slot died - its unit dead, or gone with a dead body left; one erased alive is none.
Counted in its task and every task above it */
static void t1_body(long absolute, long tick)
{
	long unit_index = t1.actor_unit[absolute];
	struct object_datum *unit = unit_index != NONE ? object_try_and_get(unit_index) : NULL;
	short up = t1.actor_task[absolute];
	int depth = 0;

	(void)tick;
	t1.actor_task[absolute] = NONE;
	if (!unit || !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		t1.erased_not_bodies++;
		return;
	}
	for (; up != NONE && depth < 32; up = t1.tasks[up].parent, depth++)
		t1.tasks[up].bodies++;
}

/* (steps 0 and 4) the sharing group of an actor: its squad's objective's, else its encounter's */
static long a1_share_group(struct actor_datum const *actor)
{
	long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;

	if (e < 0 || e >= W0_ENCOUNTERS)
		return NONE;
	if (h3_ai1_step(2) && t1.loaded && e < T1_ENCOUNTERS && t1.encounter_objective[e] >= 0 && t1.encounter_objective[e] < 256)
		return W0_ENCOUNTERS + t1.encounter_objective[e];
	return e;
}

/* step 2, every T1_PERIOD updates */
static void t1_run(long tick)
{
	static short counts[T1_MAXIMUM_TASKS];
	static short squad_objective[T1_MAXIMUM_SQUADS], squad_group[T1_MAXIMUM_SQUADS];
	static short encounter_squad[T1_ENCOUNTERS];
	static unsigned char squad_leader[T1_MAXIMUM_SQUADS], objective_used[T1_MAXIMUM_OBJECTIVES];
	long squad_count = h3_campaign_squad_count(), s, o, t;
	short difficulty = game_difficulty_level_get();
	long player_unit = t1_player_unit();
	struct data_iterator iterator;
	struct actor_datum *actor;

	if (difficulty < 0 || difficulty > 3)
		difficulty = 1;
	for (s = 0; s < T1_ENCOUNTERS; s++)
		encounter_squad[s] = NONE;
	memset(objective_used, 0, sizeof(objective_used));
	for (s = 0; s < squad_count && s < T1_MAXIMUM_SQUADS; s++)
	{
		char const *name;
		short encounter, objective, group;
		boolean placed;

		squad_objective[s] = NONE;
		squad_group[s] = NONE;
		squad_leader[s] = 0;
		t1_squad_race_fail[s] = 0;
		if (!h3_campaign_squad_get(s, &name, &encounter, &objective, &group, &placed) || !placed || encounter < 0 || encounter >= T1_ENCOUNTERS)
			continue;
		squad_objective[s] = t1_squad_objective(objective, group);
		squad_group[s] = group;
		encounter_squad[encounter] = (short)s;
		if (a1.log >= 2 && tick % 900 == 0)
			platform_log("h3 ai1: squad %ld %s: encounter %d, objective %d (its own %d, group %d) %s", tick, name, (int)encounter,
				(int)squad_objective[s], (int)objective, (int)group, squad_objective[s] != NONE ? t1.objectives[squad_objective[s]].name : "-");
		if (squad_objective[s] != NONE)
			objective_used[squad_objective[s]] = 1;
	}
	/* the actors: their squads; the squads with a living leader; their objectives (for the sharing) */
	for (s = 0; s < T1_ENCOUNTERS; s++)
		t1.encounter_objective[s] = encounter_squad[s] != NONE ? squad_objective[encounter_squad[s]] : (short)NONE;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
		char character[48];

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (t1.actor_of[absolute] != iterator.datum_index)
		{
			/* (another actor in the slot: the one before, if it held a task, is settled below by its unit) */
			if (t1.actor_of[absolute] != NONE && t1.actor_task[absolute] != NONE)
				t1_body(absolute, tick);
			t1.actor_of[absolute] = iterator.datum_index;
			t1.actor_task[absolute] = NONE;
			t1.actor_mask[absolute] = t1.actor_search_mask[absolute] = 0;
			t1.actor_sent[absolute] = -1000;
		}
		t1.actor_unit[absolute] = actor->meta.unit_index;
		t1.actor_squad[absolute] = e >= 0 && e < T1_ENCOUNTERS ? encounter_squad[e] : (short)NONE;
		if (t1.actor_squad[absolute] != NONE && t1_strength(actor) > 0.0f)
		{
			t1_character(actor, character, sizeof(character));
			if (t1_leader_kind(character))
				squad_leader[t1.actor_squad[absolute]] = 1;
			/* (the race filters 20-33 a member does not pass - a squad passes as a whole) */
			{
				struct t1_task probe;
				short f;
				char was[sizeof(t1_char_now)];

				memcpy(was, t1_char_now, sizeof(was));
				memset(&probe, 0, sizeof(probe));
				snprintf(t1_char_now, sizeof(t1_char_now), "%s", character);
				for (f = 20; f <= 33; f++)
				{
					probe.filter = f;
					if (!t1_filter_member(&probe, actor, FALSE, player_unit))
						t1_squad_race_fail[t1.actor_squad[absolute]] |= 1UL << (f - 20);
				}
				memcpy(t1_char_now, was, sizeof(was));
			}
		}
	}
	/* (the dead: a body in their task and every task above it; an actor erased or gone with no dead unit is no
	body) */
	for (s = 0; s < MAXIMUM_ACTORS; s++)
	{
		struct actor_datum *a = t1.actor_of[s] != NONE ? actor_try_and_get(t1.actor_of[s]) : NULL;

		if (t1.actor_task[s] != NONE && (!a || t1_strength(a) <= 0.0f))
			t1_body(s, tick);
		if (!a)
			t1.actor_of[s] = NONE;
	}
	/* activation */
	for (o = 0; o < t1.objective_count; o++)
	{
		short r;

		if (!objective_used[o])
			continue;
		for (r = 0; r < t1.objectives[o].root_count; r++)
			t1_activate(t1.objectives[o].roots[r], TRUE, difficulty);
	}
	/* the assignment (capacity holds whatever the actors' order): pass 0 seats each actor that keeps a task it may still
	hold (active, its filters, the task's room in the order the holders come); pass 1 gives every actor its best task with
	those seats counted - its own seat left while it looks, so a newcomer never overfills a task its holders fill */
	memset(counts, 0, sizeof(short) * (size_t)t1.task_count);
	for (t = 0; t < t1.task_count; t++)
		t1.tasks[t].strength = 0.0f;
	{
		static short seat[MAXIMUM_ACTORS];
		int pass;

		for (s = 0; s < MAXIMUM_ACTORS; s++)
			seat[s] = NONE;
		for (pass = 0; pass < 2; pass++)
		{
			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
				short squad = absolute >= 0 && absolute < MAXIMUM_ACTORS ? t1.actor_squad[absolute] : (short)NONE;
				short objective = squad != NONE ? squad_objective[squad] : (short)NONE;
				short best = NONE, was;

				if (absolute < 0 || absolute >= MAXIMUM_ACTORS || actor->meta.swarm)
					continue;
				was = t1.actor_task[absolute];
				t1_squad_now = squad;
				if (pass == 0)
				{
					struct t1_task const *task = was != NONE ? &t1.tasks[was] : NULL;

					t1_character(actor, t1_char_now, sizeof(t1_char_now));
					if (task && objective == task->objective && t1_strength(actor) > 0.0f && task->active && !(task->flags & T1_GATE) &&
						t1_filter(task, actor, squad_leader[squad] != 0, player_unit) &&
						(task->group_filter < 0 || t1_group_in(squad_group[squad], task->group_filter)) &&
						(task->capacity_max <= 0 || counts[was] < task->capacity_max))
					{
						seat[absolute] = was;
						counts[was]++;
					}
					continue;
				}
				if (seat[absolute] != NONE)
					counts[seat[absolute]]--;
				t1_character(actor, t1_char_now, sizeof(t1_char_now));
				if (objective != NONE && t1_strength(actor) > 0.0f)
				{
					struct t1_objective const *ob = &t1.objectives[objective];

					best = t1_best(ob->roots, ob->root_count, actor, was, squad_group[squad], squad_leader[squad] != 0, player_unit, counts, 0);
				}
				if (best != NONE)
				{
					struct t1_task *task = &t1.tasks[best];

					counts[best]++;
					task->strength += t1_strength(actor);
					task->used = TRUE;
					if (best != was)
					{
						task->entered++;
						t1.actor_entered[absolute] = tick;
					}
				}
				if (best != was)
				{
					if (was != NONE)
						t1.handovers++;
					t1.assignments++;
					if (a1.log && objective != NONE)
						platform_log("h3 ai1: task %ld: actor %lx (%s) %s -> %s/%s", tick, (unsigned long)iterator.datum_index,
							m1_short_name(actor->meta.variant_definition_index), was != NONE ? t1.tasks[was].name : "-",
							t1.objectives[objective].name, best != NONE ? t1.tasks[best].name : "-");
				}
				t1.actor_task[absolute] = best;
				/* (the task's command script run for the actor entering it - h3_ai_round2.c) */
				if (best != NONE && best != was && t1.tasks[best].command_script >= 0)
				{
					boolean h3_ai2_task_entered(long actor_index, short script, boolean inhibit_berserk);

					h3_ai2_task_entered(iterator.datum_index, t1.tasks[best].command_script, (t1.tasks[best].inhibit & T1_INHIBIT_BERSERK) != 0);
				}
				/* (a STAND-IN for the task's command script: a task whose command script calls a berserk function makes the
				actor entering it berserk 1.5 s on - the measured "waits 1-2 s, makes the Brute berserk"; not with "inhibit
				berserk"; the call's argument not read (a Flood "berserk off" script counts too)) */
				if (best != NONE && t1.tasks[best].berserk_script && !(t1.tasks[best].inhibit & T1_INHIBIT_BERSERK) &&
					!__extension__ ({ boolean h3_ai2_runs_task_scripts(void); h3_ai2_runs_task_scripts(); }) &&
					tick - t1.actor_entered[absolute] >= 45 && tick - t1.actor_entered[absolute] < 45 + T1_PERIOD && !actor->emotions.berserk)
				{
					actor_berserk(iterator.datum_index, TRUE);
					t1.berserks++;
					if (a1.log)
						platform_log("h3 ai1: task %ld: actor %lx (%s) in %s: berserk (its command script)", tick,
							(unsigned long)iterator.datum_index, m1_short_name(actor->meta.variant_definition_index), t1.tasks[best].name);
				}
			}
		}
	}
	/* counts and subtrees (a task's subtree: itself and everything under it - a gate's actors are its children's) */
	for (t = 0; t < t1.task_count; t++)
	{
		t1.tasks[t].count = counts[t];
		t1.tasks[t].subtree = 0;
		t1.tasks[t].subtree_strength = 0.0f;
	}
	for (t = 0; t < t1.task_count; t++)
	{
		short up;
		int depth = 0;

		for (up = (short)t; up != NONE && depth < 32; up = t1.tasks[up].parent, depth++)
		{
			t1.tasks[up].subtree += counts[t];
			t1.tasks[up].subtree_strength += t1.tasks[t].strength;
		}
	}
	/* exhaustion (bodies counted up the tree, a gate's or parent's strength over its subtree; strength against
	the actors it holds now plus its bodies, so a hand-over does not exhaust it) */
	for (t = 0; t < t1.task_count; t++)
	{
		struct t1_task *task = &t1.tasks[t];
		float holds = (float)(task->subtree + task->bodies);

		if (task->subtree > task->most)
			task->most = task->subtree;
		if (!task->exhausted && ((task->maximum_bodies > 0 && task->bodies >= task->maximum_bodies) ||
			(task->minimum_strength > 0.0f && task->bodies > 0 && holds > 0.0f && task->subtree_strength < task->minimum_strength * holds)))
		{
			task->exhausted = TRUE;
			t1.exhausted++;
			platform_log("h3 ai1: task %ld: %s/%s exhausted (%d bodies of %d; strength %ld%% of %ld)", tick, t1.objectives[task->objective].name,
				task->name, (int)task->bodies, (int)task->maximum_bodies, (long)(holds > 0.0f ? 100.0f * task->subtree_strength / holds : 0.0f),
				(long)(100.0f * task->minimum_strength));
		}
	}
	t1.evaluations++;
}

/* (h3_campaign.c, Firefight's ai_reset_objective: each wave's start) an objective's tasks - a task's own and those under it
when one is named, NONE all - as they were before any actor came: off until their conditions turn them on again, none
exhausted, used or timed out, no bodies counted. The actors keep their tasks until the next evaluation chooses again */
H2_ALIGN void h3_ai1_objective_reset(long objective, long task)
{
	long t, first, count = 0;

	if (!t1.loaded || objective < 0 || objective >= t1.objective_count || task >= t1.objectives[objective].task_count)
		return;
	first = t1.objectives[objective].first_task;
	for (t = first; t < first + t1.objectives[objective].task_count; t++)
	{
		struct t1_task *k = &t1.tasks[t];
		short up = (short)t;
		int depth = 0;

		for (; task != NONE && up != NONE && up != (short)(first + task) && depth < 32; depth++)
			up = t1.tasks[up].parent;
		if (task != NONE && up != (short)(first + task))
			continue;
		k->active = k->was_active = k->went_off = k->exhausted = k->used = k->timed_out = FALSE;
		k->bodies = k->entered = k->most = 0;
		count++;
	}
	if (a1.log)
		platform_log("h3 ai1: objective %s reset by the scripts: %ld tasks", t1.objectives[objective].name, count);
}

/* (h3_campaign.c, an AI count of a task value: objective in the low 16 bits, the task in bits 16..28) its whole subtree's
living actors (what 0), the actors it ever took (1), their mean strength (2); FALSE not this file's */
H2_ALIGN boolean h3_ai1_task_value(unsigned long ai_value, int what, float *value)
{
	long objective = (long)(ai_value & 0xFFFF), task = (long)((ai_value >> 16) & 0x1FFF);
	struct t1_task const *t;

	if (!h3_ai1_step(2) || !t1.loaded || objective < 0 || objective >= t1.objective_count || task < 0 ||
		task >= t1.objectives[objective].task_count)
	{
		return FALSE;
	}
	t = &t1.tasks[t1.objectives[objective].first_task + task];
	if (what == 3)
	{
		boolean h3_ai2_task_status_numbering(void);

		/* (as the original game reports it: 0 never active, 1 occupied - active, holding actors (its subtree) -, 2 empty,
		3 inactive, 4 exhausted; the earlier inferred 0 inactive, 1 active, 3 exhausted with HALO_H3_AI2_TASK_STATUS=0) */
		if (h3_ai2_task_status_numbering())
			*value = t->exhausted ? 4.0f : t->active ? (t->subtree > 0 ? 1.0f : 2.0f) : t->was_active ? 3.0f : 0.0f;
		else
			*value = t->exhausted ? 3.0f : t->active ? 1.0f : 0.0f;
	}
	else if (what == 1)
		*value = (float)t->entered;
	else if (what == 2)
	{
		/* (the subtree's actors' mean strength) */
		long k, n = 0;
		float sum = 0.0f;

		for (k = 0; k < MAXIMUM_ACTORS; k++)
		{
			short up = t1.actor_task[k];
			int depth = 0;

			while (up != NONE && up != (short)(t1.objectives[objective].first_task + task) && depth++ < 32)
				up = t1.tasks[up].parent;
			if (up != NONE && t1.actor_of[k] != NONE && actor_try_and_get(t1.actor_of[k]))
			{
				sum += t1_strength(actor_get(t1.actor_of[k]));
				n++;
			}
		}
		*value = n ? sum / (float)n : 0.0f;
	}
	else
		*value = (float)t->subtree;
	return TRUE;
}

/* (h3_ai_round2.c) the mean point of the held task's area nearest a point (FALSE: no task with areas) */
H2_ALIGN boolean h3_ai1_actor_area_point(long actor_index, real_point3d const *near, real_point3d *point)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), k;
	struct t1_task const *task;
	float best = 1e30f;

	if (!h3_ai1_step(2) || !t1.loaded || absolute < 0 || absolute >= MAXIMUM_ACTORS || t1.actor_of[absolute] != actor_index ||
		t1.actor_task[absolute] == NONE)
	{
		return FALSE;
	}
	task = &t1.tasks[t1.actor_task[absolute]];
	for (k = 0; k < task->area_count; k++)
	{
		struct t1_task_area const *ta = &t1.task_areas[task->area_first + k];
		struct t1_area const *area;
		float dx, dy, dz, d;

		if (ta->area == NONE)
			continue;
		area = &t1.areas[ta->area];
		dx = area->mean[0] - near->x;
		dy = area->mean[1] - near->y;
		dz = area->mean[2] - near->z;
		d = dx * dx + dy * dy + dz * dz;
		if (d < best)
		{
			best = d;
			point->x = area->mean[0];
			point->y = area->mean[1];
			point->z = area->mean[2];
		}
	}
	return best < 1e29f;
}

/* (h3_campaign.c) whether the mission's objectives loaded */
H2_ALIGN boolean h3_ai1_objectives_loaded(void)
{
	return t1.loaded;
}

/* (h3_ai_round2.c) the flags of the task that holds an actor (0x10 suppress combat); FALSE none */
H2_ALIGN boolean h3_ai1_actor_task_flags(long actor_index, unsigned short *flags)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (!h3_ai1_step(2) || !t1.loaded || absolute < 0 || absolute >= MAXIMUM_ACTORS || t1.actor_of[absolute] != actor_index ||
		t1.actor_task[absolute] == NONE)
	{
		return FALSE;
	}
	*flags = t1.tasks[t1.actor_task[absolute]].flags;
	return TRUE;
}

/* (h3_ai.c h3_ai_actor_orders) an actor held by a task: the follow ring leaves it alone */
H2_ALIGN boolean h3_ai1_actor_tasked(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	/* (only with step 3's areas on - else the ring keeps it) */
	return h3_ai1_step(2) && h3_ai1_step(3) && t1.loaded && absolute >= 0 && absolute < MAXIMUM_ACTORS && t1.actor_of[absolute] == actor_index &&
		t1.actor_task[absolute] != NONE && t1.tasks[t1.actor_task[absolute]].area_count > 0;
}

/* (the metrics) an actor's task as "objective/task", "-" none */
static char const *m1_task_name(long actor_index)
{
	static char text[72];
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (!t1.loaded || absolute < 0 || absolute >= MAXIMUM_ACTORS || t1.actor_of[absolute] != actor_index || t1.actor_task[absolute] == NONE)
		return "-";
	snprintf(text, sizeof(text), "%s/%s", t1.objectives[t1.tasks[t1.actor_task[absolute]].objective].name, t1.tasks[t1.actor_task[absolute]].name);
	return text;
}

/* ---------- step 3: the task's areas */

extern void h3_ai1_point_resolve(real_point3d const *point, short *cluster_index, long *surface_index);

/* an area's slot (group letter) in an encounter, NONE none */
static short t3_slot(long encounter, long area)
{
	short k;

	for (k = 0; k < t1.slots_written[encounter]; k++)
		if (t1.slot_area[encounter][k] == area)
			return k;
	return NONE;
}

/* (Firefight's zone follow, below: this engine's actor takes firing positions within 15 wu of where it stands - actor_firing_position.c's
maximum_allowable_range -, so a follow task's areas by the player alone leave an actor farther off where it is. Its areas are the
nearest the player of those within 9 wu (HALO_ODST_FOLLOW_REACH) of the actor: a step toward the player each time it chooses, until it is
there. t3_from: the actor whose areas are asked, NULL none) */
enum { T3_ZONE_FOLLOW_AREAS = 4 };
static real_point3d const *t3_from;

static boolean t3_reachable(struct t1_area const *area)
{
	static float reach = -1.0f;
	float dx, dy, dz;

	if (reach < 0.0f)
		reach = getenv("HALO_ODST_FOLLOW_REACH") ? (float)atof(getenv("HALO_ODST_FOLLOW_REACH")) : 9.0f;
	if (!t3_from)
		return TRUE;
	dx = area->mean[0] - t3_from->x, dy = area->mean[1] - t3_from->y, dz = area->mean[2] - t3_from->z;
	return dx * dx + dy * dy + dz * dz <= reach * reach;
}

/* the areas a task lets its actor use now: a follow / lead task only its areas nearest the player */
static boolean t3_area_wanted(struct t1_task const *task, struct t1_task_area const *ta, real_point3d const *player, float nearest)
{
	struct t1_area const *area;
	float d;

	if (ta->area == NONE)
		return FALSE;
	if (!(task->follow == 1 || task->follow == 3) || !player)
		return TRUE;
	area = &t1.areas[ta->area];
	d = sqrtf((area->mean[0] - player->x) * (area->mean[0] - player->x) + (area->mean[1] - player->y) * (area->mean[1] - player->y) +
		(area->mean[2] - player->z) * (area->mean[2] - player->z));
	/* (a zone's follow: its nearest few areas alone - nearest is the farthest of them, t3_nearest_area) */
	if (task->zone_follow)
		return area->position_count > 0 && d <= nearest && t3_reachable(area);
	return d <= nearest + 2.0f * MAX(task->follow_radius, 1.5f) + 4.0f;
}

static float t3_nearest_area(struct t1_task const *task, real_point3d const *player)
{
	float nearest = 1e9f;
	long k;

	/* (a zone's follow - Firefight -: the distance of its T3_ZONE_FOLLOW_AREAS-th nearest area with places) */
	if (task->zone_follow)
	{
		float best[T3_ZONE_FOLLOW_AREAS];
		int n = 0, j;

		for (k = 0; k < task->area_count; k++)
		{
			struct t1_area const *area;
			float d;

			if (t1.task_areas[task->area_first + k].area == NONE)
				continue;
			area = &t1.areas[t1.task_areas[task->area_first + k].area];
			if (area->position_count < 1 || !t3_reachable(area))
				continue;
			d = sqrtf((area->mean[0] - player->x) * (area->mean[0] - player->x) + (area->mean[1] - player->y) * (area->mean[1] - player->y) +
				(area->mean[2] - player->z) * (area->mean[2] - player->z));
			if (n == T3_ZONE_FOLLOW_AREAS && d >= best[n - 1])
				continue;
			if (n < T3_ZONE_FOLLOW_AREAS)
				n++;
			for (j = n - 1; j > 0 && best[j - 1] > d; j--)
				best[j] = best[j - 1];
			best[j] = d;
		}
		return n ? best[n - 1] : nearest;
	}

	for (k = 0; k < task->area_count; k++)
	{
		struct t1_task_area const *ta = &t1.task_areas[task->area_first + k];
		struct t1_area const *area;
		float d;

		if (ta->area == NONE)
			continue;
		area = &t1.areas[ta->area];
		d = sqrtf((area->mean[0] - player->x) * (area->mean[0] - player->x) + (area->mean[1] - player->y) * (area->mean[1] - player->y) +
			(area->mean[2] - player->z) * (area->mean[2] - player->z));
		if (d < nearest)
			nearest = d;
	}
	return nearest;
}

/* an encounter's firing positions written from the areas its actors' tasks hold */
static void t3_write(long encounter, long const *areas, short area_count)
{
	struct scenario *scenario = global_scenario_get();
	struct encounter_definition *definition;
	long room, written = 0, k, per, extra;
	short a;

	if (!scenario || encounter < 0 || encounter >= scenario->ai_encounters.count)
		return;
	definition = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter, struct encounter_definition);
	room = definition->firing_positions.count;
	if (room < 1 || area_count < 1)
		return;
	/* (each area its share of the room; an area with fewer gives the rest to the others, in order) */
	per = room / area_count;
	extra = room - per * area_count;
	for (a = 0; a < area_count && written < room; a++)
	{
		struct t1_area const *area = &t1.areas[areas[a]];
		long take = per + (a < extra ? 1 : 0), step, n = 0;

		if (a == area_count - 1)
			take = room - written;
		if (take > area->position_count)
			take = area->position_count;
		step = take > 0 && area->position_count > take ? area->position_count / take : 1;
		for (k = 0; k < area->position_count && n < take && written < room; k += step)
		{
			struct firing_position_definition *fp = TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, written,
				struct firing_position_definition);
			float const *p = t1.positions[area->first_position + k];

			fp->position.x = p[0], fp->position.y = p[1], fp->position.z = p[2];
			fp->group_index = a;
			fp->unresolved[0] = 0xA3;
			fp->unresolved[1] = (byte)(areas[a] & 0xFF);
			fp->unresolved[2] = (byte)((areas[a] >> 8) & 0xFF);
			h3_ai1_point_resolve(&fp->position, &fp->cluster_index, &fp->surface_index);
			written++;
			n++;
		}
		t1.slot_area[encounter][a] = areas[a];
	}
	t1.slots_written[encounter] = (unsigned char)area_count;
	/* (the encounter's actors' held position indices point at other places now: they choose again) */
	{
		struct data_iterator iterator;
		struct actor_datum *actor;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (actor->meta.encounter_index == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != encounter)
				continue;
			actor->firing_positions.current_position_index = NONE;
			if (actor->state.action == _actor_action_guard && actor->state.action_data.guard.guard_location_type == 3)
			{
				actor->state.action_data.guard.guard_location_type = 0;
				actor->state.action_data.guard.find_new_guard_position = TRUE;
			}
		}
	}
	if (a1.log >= 2)
	{
		long off = 0;

		for (k = 0; k < written; k++)
			off += TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, k, struct firing_position_definition)->cluster_index == NONE;
		platform_log("h3 ai1: areas: %s: %ld positions written in %d areas (%ld off this BSP's ground), first at %ld %ld %ld", definition->name,
			written, (int)area_count, off, written ? (long)TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, 0, struct firing_position_definition)->position.x : 0L,
			written ? (long)TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, 0, struct firing_position_definition)->position.y : 0L,
			written ? (long)TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, 0, struct firing_position_definition)->position.z : 0L);
	}
	/* (the rest of the room: the first ones again) */
	for (k = written; k < room && written > 0; k++)
		*TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, k, struct firing_position_definition) =
			*TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, k % written, struct firing_position_definition);
	t1.writes++;
}

/* an actor sent to choose its position again when the one it has is not in its mask (as h2_ai.c's follow check) */
static void t3_position_check(long actor_index, long absolute)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct encounter_definition *definition;
	boolean guard_position;
	short index;

	if (actor->meta.encounter_index == NONE)
		return;
	guard_position = actor->state.action == _actor_action_guard && actor->state.action_data.guard.guard_location_type == 3;
	index = guard_position ? actor->state.action_data.guard.guard_firing_position_index : actor->firing_positions.current_position_index;
	definition = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->ai_encounters, DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index),
		struct encounter_definition);
	if (index != NONE && index >= 0 && index < definition->firing_positions.count)
	{
		struct firing_position_definition const *p = TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, index, struct firing_position_definition);

		if (TEST_FLAG(t1.actor_mask[absolute] | t1.actor_search_mask[absolute], p->group_index))
			return;
	}
	else if (actor->state.action == _actor_action_guard && !guard_position && actor->meta.unit_index != NONE &&
		object_try_and_get(actor->meta.unit_index))
	{
		/* (guarding where it stands - the squads' starting guard, h3_characters.c -: if that is not by one of its task's
		positions (3 wu), it goes to choose one - the way a new task moves an actor that holds no firing position) */
		real_point3d origin;
		long k, nearest = NONE, tick = (long)game_time_get();
		real best = 1e9f;

		object_get_origin(actor->meta.unit_index, &origin);
		for (k = 0; k < definition->firing_positions.count; k++)
		{
			struct firing_position_definition const *p = TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, k, struct firing_position_definition);
			real d;

			if (!TEST_FLAG(t1.actor_mask[absolute], p->group_index))
				continue;
			d = distance_squared3d(&origin, &p->position);
			if (d < 9.0f)
				return;
			if (d < best && p->surface_index != NONE)
			{
				best = d;
				nearest = k;
			}
		}
		/* (once a second at most; the engine's guard choice first, then - it chose nothing: the actor still guards where it
		stands - walked to its task's nearest position, as an order) */
		if (tick >= t1.actor_sent[absolute] && tick - t1.actor_sent[absolute] < 30)
			return;
		if (tick - t1.actor_sent[absolute] < 90 && nearest != NONE)
		{
			struct firing_position_definition const *p = TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, nearest, struct firing_position_definition);

			boolean moved = actor_move_to_point(actor_index, &p->position, p->surface_index, NONE);

			if (a1.log >= 2 && t1.tasks[t1.actor_task[absolute]].zone_follow)
				platform_log("h3 ai1: zone follow %lx walked to %.1f %.1f %.1f (surface %ld) from surface %ld: %d", (unsigned long)actor_index, p->position.x,
					p->position.y, p->position.z, (long)p->surface_index, (long)actor->input.pathfinding_surface_index, (int)moved);
			t1.walked++;
		}
		else
		{
			actor->state.action_data.guard.guard_location_type = 0;
			actor->state.action_data.guard.find_new_guard_position = TRUE;
			t1.cleared++;
		}
		t1.actor_sent[absolute] = tick;
		return;
	}
	else
		return;
	t1.cleared++;
	actor->firing_positions.current_position_index = NONE;
	if (actor->state.action == _actor_action_guard)
		actor->state.action_data.guard.find_new_guard_position = TRUE;
}

/* step 3, after each run */
static void t3_update(long tick)
{
	static long areas[T1_ENCOUNTERS][T1_SLOTS];
	static short area_counts[T1_ENCOUNTERS];
	static unsigned char missing[T1_ENCOUNTERS];
	int pass;
	struct scenario *scenario = global_scenario_get();
	struct data_iterator iterator;
	struct actor_datum *actor;
	long player_unit = t1_player_unit(), e;
	real_point3d player;
	boolean have_player = player_unit != NONE && object_try_and_get(player_unit);

	(void)tick;
	if (!scenario)
		return;
	if (have_player)
		object_get_origin(object_get_ultimate_parent(player_unit), &player);
	memset(area_counts, 0, sizeof(area_counts));
	/* each encounter's areas: its actors' tasks' - the wanted ones (a follow task's nearest the player) first, then the
	rest of the tasks' areas -, at most T1_SLOTS. Written again only when a wanted area is not among the letters written, or
	none of the letters written is any of its tasks' (the set of tasks changed): a follow task's moving choice does not
	write them again while its areas are in */
	for (pass = 0; pass < 2; pass++)
	{
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
			struct t1_task const *task;
			float nearest;
			long k;

			e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
			if (absolute < 0 || absolute >= MAXIMUM_ACTORS || e < 0 || e >= T1_ENCOUNTERS || t1.actor_task[absolute] == NONE)
				continue;
			task = &t1.tasks[t1.actor_task[absolute]];
			t3_from = &actor->input.position.body_position;
			nearest = have_player ? t3_nearest_area(task, &player) : 0.0f;
			for (k = 0; k < task->area_count; k++)
			{
				struct t1_task_area const *ta = &t1.task_areas[task->area_first + k];
				boolean wanted;
				short j;

				if (ta->area == NONE || t1.areas[ta->area].position_count < 1)
					continue;
				wanted = t3_area_wanted(task, ta, have_player ? &player : NULL, nearest);
				if (pass == 0 && wanted && t3_slot(e, ta->area) == NONE)
					missing[e] = 1;
				if ((pass == 0) != wanted)
					continue;
				for (j = 0; j < area_counts[e] && areas[e][j] != ta->area; j++)
					;
				if (j == area_counts[e] && area_counts[e] < T1_SLOTS)
					areas[e][area_counts[e]++] = ta->area;
			}
		}
	}
	/* written again when a wanted area is missing */
	for (e = 0; e < scenario->ai_encounters.count && e < T1_ENCOUNTERS; e++)
	{
		if (!area_counts[e] || !missing[e])
			continue;
		missing[e] = 0;
		t3_write(e, areas[e], area_counts[e]);
		if (a1.log)
			platform_log("h3 ai1: areas %ld: %s: %d areas written", tick,
				TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, e, struct encounter_definition)->name, (int)area_counts[e]);
	}
	/* the actors' masks */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct t1_task const *task;
		unsigned long mask = 0, search = 0;
		float nearest;
		long k;

		e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
		if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
			continue;
		if (e < 0 || e >= T1_ENCOUNTERS || t1.actor_task[absolute] == NONE || !t1.slots_written[e])
		{
			t1.actor_mask[absolute] = t1.actor_search_mask[absolute] = 0;
			continue;
		}
		task = &t1.tasks[t1.actor_task[absolute]];
		t3_from = &actor->input.position.body_position;
		nearest = have_player ? t3_nearest_area(task, &player) : 0.0f;
		for (k = 0; k < task->area_count; k++)
		{
			struct t1_task_area const *ta = &t1.task_areas[task->area_first + k];
			short slot;

			if (!t3_area_wanted(task, ta, have_player ? &player : NULL, nearest) || (slot = t3_slot(e, ta->area)) == NONE)
				continue;
			if (ta->type == T1_AREA_SEARCH)
				search |= 1UL << slot;
			else
				mask |= 1UL << slot;
		}
		/* (a task of search areas only: they are its areas) */
		if (!mask)
			mask = search;
		t1.actor_mask[absolute] = mask;
		t1.actor_search_mask[absolute] = search;
		if (task->zone_follow && a1.log >= 2 && tick % 150 == 0)
			platform_log("h3 ai1: zone follow %lx at %.1f %.1f %.1f: nearest %.1f mask %lx slots %d action %d position %d guard %d/%d",
				(unsigned long)iterator.datum_index, t3_from->x, t3_from->y, t3_from->z, nearest, mask, (int)t1.slots_written[e],
				(int)actor->state.action, (int)actor->firing_positions.current_position_index,
				(int)actor->state.action_data.guard.guard_location_type, (int)actor->state.action_data.guard.guard_firing_position_index);
		if (mask)
			t3_position_check(iterator.datum_index, absolute);
	}
	t3_from = NULL;
}

/* (actor_firing_position.c actor_get_firing_position_group) an actor's firing position letters: its task's areas'
(search areas while it searches); the engine's own when it has no task here */
H2_ALIGN long h3_ai1_position_groups(long actor_index, boolean searching, long engine_groups)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (!h3_ai1_writes_positions() || absolute < 0 || absolute >= MAXIMUM_ACTORS || t1.actor_of[absolute] != actor_index ||
		!t1.actor_mask[absolute] || !h3_level_direct_loaded())
	{
		return engine_groups;
	}
	return (long)(t1.actor_mask[absolute] | (searching ? t1.actor_search_mask[absolute] : 0));
}

static void t1_update(long tick)
{
	if (!t1.loaded)
		return;
	if (t1.made_for != (void const *)global_scenario_get())
	{
		long k;

		/* (a new level - a mission, or the same made again for another BSP -: its actors are new; the tasks' run is kept
		(objectives_load); time going back - a revert - is h3_ai1_checkpoint's) */
		t1.made_for = global_scenario_get();
		for (k = 0; k < MAXIMUM_ACTORS; k++)
		{
			if (t1.actor_of[k] != NONE && !actor_try_and_get(t1.actor_of[k]))
			{
				t1.actor_task[k] = NONE;
				t1.actor_of[k] = NONE;
			}
			t1.actor_mask[k] = t1.actor_search_mask[k] = 0;
		}
		memset(t1.slots_written, 0, sizeof(t1.slots_written));
	}
	t1.last_tick = tick;
	if (tick % T1_PERIOD)
		return;
	t1_run(tick);
	if (h3_ai1_step(3))
		t3_update(tick);
	if (tick - t1.last_logged >= 1800 || tick < t1.last_logged)
	{
		long k, active = 0, held = 0;

		t1.last_logged = tick;
		for (k = 0; k < t1.task_count; k++)
		{
			active += t1.tasks[k].active;
			held += t1.tasks[k].count > 0;
		}
		platform_log("h3 ai1: tasks: %ld active, %ld holding actors; %ld assignments, %ld hand-overs, %ld exhausted, %ld conditions not known "
			"(evaluations), positions written %ld times, %ld actors sent to choose again (%ld walked there), %ld berserk by task", active, held,
			t1.assignments, t1.handovers, t1.exhausted, t1.unknown_conditions, t1.writes, t1.cleared, t1.walked, t1.berserks);
	}
}


/* ---------- step 4: what a squad knows

The squad shares what one member knows in the same update: every member of
the squads under the source's objective (within 40 wu of the source,
inferred) that knows of no enemy for certain (the engine's status below
"certain") is given the enemy a member SEES now (seen within the last
second; a member only told is no source), again every 5 s while that holds.
STAND-IN: the giving is the engine's magic sight on the enemy (as
ai_magically_see_unit) - its own perception carries on from there; the engine's own combat (search, uncover, its
firing positions) then keeps an actor that knows where the enemy is but
cannot see him moving and looking, not standing idle. An actor in a
task flagged "magic sight" always knows where the player is. The
same for the player's side: a Marine squad shares its target as an enemy
squad does. HALO_H3_AI1_SHARE=0: none of it. */

enum
{
	S4_STATUS_CERTAIN = 4,
	S4_RETELL = 150,
};

static struct
{
	void const *scenario;
	long told_at[MAXIMUM_ACTORS];
	long actor_of[MAXIMUM_ACTORS];
	long shared, magic;
	long last_logged;
} s4;

static void s4_update(long tick)
{
	static long squad_enemy[A1_SHARE_GROUPS];
	static short squad_best[A1_SHARE_GROUPS];
	static real_point3d source_at[A1_SHARE_GROUPS];
	struct scenario *scenario = global_scenario_get();
	struct data_iterator iterator;
	struct actor_datum *actor;
	long player_unit = t1_player_unit(), i;

	if (s4.scenario != (void const *)scenario)
	{
		s4.scenario = scenario;
		for (i = 0; i < MAXIMUM_ACTORS; i++)
			s4.actor_of[i] = NONE;
	}
	if (!scenario)
		return;
	for (i = 0; i < A1_SHARE_GROUPS; i++)
	{
		squad_enemy[i] = NONE;
		squad_best[i] = -1;
	}
	/* each group's enemy: the target of its member that SEES one now most surely (the objective's squads) */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long e = a1_share_group(actor);
		long enemy;

		if (e < 0 || e >= A1_SHARE_GROUPS || actor->meta.swarm || t1_strength(actor) <= 0.0f)
			continue;
		enemy = w0_perceived_enemy(actor);
		if (enemy != NONE && actor->state.combat_status > squad_best[e])
		{
			squad_best[e] = actor->state.combat_status;
			squad_enemy[e] = enemy;
			object_get_origin(actor->meta.unit_index, &source_at[e]);
		}
	}
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long e = a1_share_group(actor);

		if (absolute < 0 || absolute >= MAXIMUM_ACTORS || actor->meta.swarm || t1_strength(actor) <= 0.0f)
			continue;
		if (s4.actor_of[absolute] != iterator.datum_index)
		{
			s4.actor_of[absolute] = iterator.datum_index;
			s4.told_at[absolute] = NONE;
		}
		if (s4.told_at[absolute] != NONE && (tick < s4.told_at[absolute] || tick - s4.told_at[absolute] < S4_RETELL))
			continue;
		/* (a magic sight task: the player always known) */
		if (h3_ai1_step(2) && t1.loaded && t1.actor_of[absolute] == iterator.datum_index && t1.actor_task[absolute] != NONE &&
			(t1.tasks[t1.actor_task[absolute]].flags & T1_MAGIC_SIGHT) && player_unit != NONE && object_try_and_get(player_unit) &&
			game_team_is_enemy(actor->meta.team_index, object_get(player_unit)->object.owner_team_index))
		{
			if (w0_tell(iterator.datum_index, player_unit))
			{
				s4.told_at[absolute] = tick;
				s4.magic++;
			}
			continue;
		}
		if (e < 0 || e >= A1_SHARE_GROUPS || squad_enemy[e] == NONE || actor->state.combat_status >= S4_STATUS_CERTAIN)
			continue;
		/* (h3_ai_round2.c's alarm by distance: no squad or objective share - the magic sight tasks above stay) */
		if (__extension__ ({ boolean h3_ai2_alarm_by_distance(void); h3_ai2_alarm_by_distance(); }))
			continue;
		{
			real_point3d origin;

			object_get_origin(actor->meta.unit_index, &origin);
			if (distance_squared3d(&origin, &source_at[e]) > W0_NEAR * W0_NEAR)
				continue;
		}
		if (w0_tell(iterator.datum_index, squad_enemy[e]))
		{
			s4.told_at[absolute] = tick;
			s4.shared++;
		}
	}
	if (tick - s4.last_logged >= 1800 || tick < s4.last_logged)
	{
		s4.last_logged = tick;
		platform_log("h3 ai1: shared: %ld times a squad's enemy given to a member, %ld magic sight tasks' players", s4.shared, s4.magic);
	}
}

/* ---------- step 5: grenades

- the mission's switch: ai_grenades as the mission's scripts last set
  it (h3_campaign.c walks it, h3_ai1_grenades_set), held every update - a
  level made again for another structure BSP begins the engine's AI with
  grenades on (ai.c ai_initialize_for_new_map) while the mission had them
  off; a new mission starts on;
- a task that inhibits grenades: none from its actors;
- the throw decision as measured (h3_ai1_grenades_allowed):
  fighting a seen target in range, no friend within 2 wu of it, its own
  delay x the difficulty's timer, a chance per second.
HALO_H3_AI1_GRENADES=0: none of it. */

static struct
{
	void const *scenario;
	int mission;            /* -1 not set by the mission, 0 off, 1 on */
	long last_throw[MAXIMUM_ACTORS];
	long actor_of[MAXIMUM_ACTORS];
	long refused_task, refused_timer, refused_collateral, refused_test, decided, started, not_ready, held;
} g5 = { .mission = -1 };

/* (h3_campaign.c, ai_grenades walked) */
H2_ALIGN void h3_ai1_grenades_set(boolean on)
{
	g5.mission = on ? 1 : 0;
}

static void g5_update(long tick)
{
	static char mission[128];

	if (g5.scenario != (void const *)global_scenario_get())
	{
		long k;
		char const *name = global_scenario_get() ? tag_get_name(global_scenario_index) : "";

		/* (a level made again for a BSP of the same mission keeps the mission's switch; a new mission's begins unset) */
		if (strcmp(mission, name ? name : ""))
			g5.mission = -1;
		snprintf(mission, sizeof(mission), "%s", name ? name : "");
		g5.scenario = global_scenario_get();
		for (k = 0; k < MAXIMUM_ACTORS; k++)
			g5.actor_of[k] = NONE;
	}
	if (tick % 1800 == 0 && tick > 0)
		platform_log("h3 ai1: grenades: %ld throws decided (%ld started at once); refused: %ld by task, %ld by delay, %ld friend near "
			"the target, %ld no trajectory, %ld updates not ready (busy, hurt, not facing); the mission's switch %d (held %ld times)",
			g5.decided, g5.started, g5.refused_task, g5.refused_timer, g5.refused_collateral, g5.refused_test, g5.not_ready, g5.mission,
			g5.held);
	if (g5.mission >= 0 && ai_globals && ai_globals->grenades_enabled != (g5.mission != 0))
	{
		ai_globals->grenades_enabled = g5.mission != 0;
		g5.held++;
	}
}

/* (actions.c actor_action_consider_grenade, after the mission's switch) the measured
decision, made here in place of the engine's (its own check runs once per delay with the chance per check):
- only an actor fighting a target it sees (the engine's status "visible" or better, its target an enemy);
- the target within the character's grenade range (its variant's lower..upper bounds, from the game data's block);
- no friend of the actor within 2 wu of the target (the collateral radius; inferred from the stop);
- its own last throw at least delay x the difficulty's grenade timer ago (Normal 12 s x 1.25 = 15 s);
- then a chance per SECOND = the character's chance x the difficulty's grenade chance scale (Normal 0.25 x 0.5),
  rolled each update as 1 - (1 - c)^(1/30); the throw is the engine's (actor_action_test_grenade's trajectory and its
  enemy count - the target counts - , then actor_action_try_to_throw_grenade);
- a task that inhibits grenades: none; the grenades carried (1..2) do not limit throws (the engine gives the actor its
  grenade to throw).
Returns FALSE when it decided (thrown or not); TRUE (the engine's own check) only with step 5 off. */
extern boolean actor_action_test_grenade(long actor_index);
extern boolean actor_action_try_to_throw_grenade(long actor_index, boolean known_trajectory);

H2_ALIGN boolean h3_ai1_grenades_allowed(long actor_index, boolean *started)
{
	static float const timer_scale[4] = { 3.0f, 1.25f, 1.1f, 0.5f };
	static float const chance_scale[4] = { 0.0f, 0.5f, 0.85f, 1.5f };
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	struct actor_datum *actor;
	struct actor_variant_definition const *variant;
	struct prop_datum *prop;
	real_point3d target_at;
	long tick, target;
	short difficulty;
	real distance, chance, per_update, collateral = 2.0f, delay;
	struct data_iterator iterator;
	struct actor_datum *other;

	if (!h3_ai1_step(5) || absolute < 0 || absolute >= MAXIMUM_ACTORS || !(actor = actor_try_and_get(actor_index)))
		return TRUE;
	if (actor->meta.variant_definition_index == NONE)
		return FALSE;
	variant = actor_variant_definition_get(actor->meta.variant_definition_index);
	if (variant->grenade_combat.grenade_type == NONE || variant->grenade_combat.trajectory_type == NONE)
		return FALSE;
	if (h3_ai1_step(2) && t1.loaded && t1.actor_of[absolute] == actor_index && t1.actor_task[absolute] != NONE &&
		(t1.tasks[t1.actor_task[absolute]].inhibit & T1_INHIBIT_GRENADES))
	{
		g5.refused_task++;
		return FALSE;
	}
	/* (fighting a target it sees: Halo 3's status 8-9 as h3_spec_ai.c reports it; retail threw at 8-9 only) */
	if (actor->state.combat_status < 7 || h3_spec_ai_status(actor_index) < 8 || actor->target.target_prop_index == NONE)
		return FALSE;
	prop = prop_get(actor->target.target_prop_index);
	target = prop->unit_index;
	if (!prop->enemy || target == NONE || !object_try_and_get(target) || actor->meta.unit_index == NONE ||
		!object_try_and_get(actor->meta.unit_index))
	{
		return FALSE;
	}
	object_get_origin(target, &target_at);
	{
		real_point3d origin;

		object_get_origin(actor->meta.unit_index, &origin);
		distance = (real)sqrt(distance_squared3d(&origin, &target_at));
	}
	if (distance < variant->grenade_combat.grenade_range_lower_bound || distance > variant->grenade_combat.grenade_range_upper_bound)
		return FALSE;
	/* (its own delay) */
	tick = (long)game_time_get();
	if (g5.actor_of[absolute] != actor_index)
	{
		g5.actor_of[absolute] = actor_index;
		g5.last_throw[absolute] = NONE;
	}
	difficulty = game_difficulty_level_get();
	if (difficulty < 0 || difficulty > 3)
		difficulty = 1;
	/* (a Firefight game's Catch: no delay; its Tough Luck: 4 seconds - summers-aaron/halo-3-xbox-360 f0728e3 behavior.cpp,
	actor_grenade_get_throw_delay) */
	if (h3_survival_skull_on(_h3_skull_catch))
		delay = 0.0f;
	else if (h3_survival_skull_on(_h3_skull_tough_luck))
		delay = 4.0f;
	else
		delay = variant->grenade_combat.throw_grenade_delay * timer_scale[difficulty];
	if (g5.last_throw[absolute] != NONE && tick >= g5.last_throw[absolute] && (real)(tick - g5.last_throw[absolute]) < delay * (real)TICKS_PER_SECOND)
	{
		g5.refused_timer++;
		return FALSE;
	}
	/* (no friend within the collateral radius of the target: the character's own, the game data's grenade block as h3_characters.c
	writes it (measured: 2 wu, grunt_ultra 0; the rule itself inferred); players of its side count too) */
	{
		real radius = variant->grenade_combat.collateral_damage_radius;
		struct player_datum *player;
		struct data_iterator players;

		collateral = radius;
		data_iterator_new(&players, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&players)) != NULL)
		{
			real_point3d at;

			if (player->unit_index == NONE || !object_try_and_get(player->unit_index) || player->unit_index == target ||
				game_team_is_enemy(actor->meta.team_index, object_get(player->unit_index)->object.owner_team_index))
			{
				continue;
			}
			object_get_origin(player->unit_index, &at);
			if (distance_squared3d(&at, &target_at) < radius * radius)
			{
				g5.refused_collateral++;
				return FALSE;
			}
		}
	}
	data_iterator_new(&iterator, actor_data);
	while ((other = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		real_point3d at;

		if (iterator.datum_index == actor_index || other->meta.unit_index == NONE || !object_try_and_get(other->meta.unit_index) ||
			game_team_is_enemy(actor->meta.team_index, other->meta.team_index) ||
			TEST_FLAG(object_get(other->meta.unit_index)->object.damage_flags, _object_dead_bit))
		{
			continue;
		}
		object_get_origin(other->meta.unit_index, &at);
		if (distance_squared3d(&at, &target_at) < collateral * collateral)
		{
			g5.refused_collateral++;
			return FALSE;
		}
	}
	/* (the chance a second) */
	chance = variant->grenade_combat.throw_grenade_chance * chance_scale[difficulty];
	if (chance <= 0.0f)
		return FALSE;
	if (chance >= 1.0f)
		chance = 0.999f;
	per_update = 1.0f - (real)pow(1.0 - (double)chance, 1.0 / (double)TICKS_PER_SECOND);
	/* (rolled only while the throw can start now - the unit not busy, not just hurt, facing the target within 30 deg, as
	actor_action_try_to_throw_grenade wants - so a chance taken is a throw, not an attempt lost) */
	{
		real_vector2d to;
		real length;

		if (unit_is_busy(actor->meta.unit_index) || object_get(actor->meta.unit_index)->object.current_body_damage > 0.0f)
		{
			g5.not_ready++;
			return FALSE;
		}
		to.i = target_at.x - actor->input.position.body_position.x;
		to.j = target_at.y - actor->input.position.body_position.y;
		length = (real)sqrt(to.i * to.i + to.j * to.j);
		if (length > 0.0f && (to.i * actor->input.facing_vector.i + to.j * actor->input.facing_vector.j) / length < 0.86602539f)
		{
			g5.not_ready++;
			return FALSE;
		}
	}
	if (real_seed_random(get_global_random_seed_address()) >= per_update)
		return FALSE;
	if (!actor_action_test_grenade(actor_index))
	{
		g5.refused_test++;
		return FALSE;
	}
	actor->control.grenade_trying_to_throw = TRUE;
	actor->control.grenade_last_check_time = tick;
	if (actor_action_try_to_throw_grenade(actor_index, TRUE))
		g5.started++;
	g5.decided++;
	/* (the update the throw starts is reported as the engine's own decision would be) */
	if (started)
		*started = TRUE;
	return FALSE;
}

/* (units.c through m1: a throw begun) */
static void g5_thrown(long absolute, long actor_index, long tick)
{
	if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
		return;
	g5.actor_of[absolute] = actor_index;
	g5.last_throw[absolute] = tick;
}

/* every update: a grenade throw begun by an actor's unit (step 5's timer, the metrics) */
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
			g5_thrown(absolute, iterator.datum_index, tick);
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
	if (h3_ai1_step(2))
		t1_update(tick);
	if (h3_ai1_step(4))
		s4_update(tick);
	if (h3_ai1_step(5))
		g5_update(tick);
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
struct h3_cache;
void h3_ai1_checkpoint(boolean restore) { (void)restore; }
void h3_ai1_objectives_load(struct h3_cache *cache, unsigned long scenario) { (void)cache; (void)scenario; }
void h3_ai1_objective_reset(long objective, long task) { (void)objective; (void)task; }
boolean h3_ai1_writes_positions(void) { return FALSE; }
boolean h3_ai1_task_value(unsigned long ai_value, int what, float *value) { (void)ai_value; (void)what; (void)value; return FALSE; }
struct real_point3d;
boolean h3_ai1_actor_area_point(long actor_index, void const *near, void *point) { (void)actor_index; (void)near; (void)point; return FALSE; }
boolean h3_ai1_objectives_loaded(void) { return FALSE; }
boolean h3_ai1_actor_task_flags(long actor_index, unsigned short *flags) { (void)actor_index; (void)flags; return FALSE; }
boolean h3_ai1_actor_tasked(long actor_index) { (void)actor_index; return FALSE; }
long h3_ai1_position_groups(long actor_index, boolean searching, long engine_groups) { (void)actor_index; (void)searching; return engine_groups; }
void h3_ai1_grenades_set(boolean on) { (void)on; }
boolean h3_ai1_grenades_allowed(long actor_index, boolean *started) { (void)actor_index; (void)started; return TRUE; }

#endif
