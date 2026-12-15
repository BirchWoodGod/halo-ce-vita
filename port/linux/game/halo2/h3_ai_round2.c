/*
H3_AI_ROUND2.C

port: Halo 3's AI, builder round "h3-ai2" (perception and accuracy), from
the written Halo 3 specs h3/ai-behaviours.md section 12, ai-perception.md
(P-1..P-8), ai-accuracy.md (ACC-1..ACC-9), ai-model.md and the answered
questions Q-AI1-9/10/11 (the spec files are not in this repository). On a
Halo 3 campaign level only, on top of round 1 (h3_ai_round1.c).

Steps (spec section 12's order), each with its own switch (1 = on, the
default); HALO_H3_AI_ROUND2=0: none of it (round 1, h3-ai1, exactly):
- step 1 HALO_H3_AI2_SCRIPTS (P-6, AIB-5): each actor's command script run
  as a thread bound to it - its fire team's (or its starting location's)
  at placement, a task's when it enters the task - honouring
  cs_abort_on_alert / cs_abort_on_damage, cs_enable_moving / looking /
  targeting, cs_force_combat_status and cs_shoot; while a script holds an
  actor it does not move unless enabled and does not shoot unless told to;
- step 2 HALO_H3_AI2_ALARM (P-5, answers Q-AI1-10): round 1's
  objective-wide wake and share are off; an actor that goes into combat
  alerts (no target) every awake actor of its side within ~10 wu on the
  next update; the engine's own friend-to-friend knowledge (a friend's
  shot, its combat call, its target) is not passed on;
- step 3 HALO_H3_AI2_PERCEPTION (P-1..P-4): asleep actors blind; idle sight
  narrow and slow (the rates below); searching actors take a moving player
  in ~0.3 s, a still one in seconds; gunfire heard to ~22 wu awake (search
  toward it two updates later), ~10 wu asleep; footsteps not heard; the
  engine's knowledge-scaled sight distance (idle 12 / guard 18 wu), its
  hard +30/-45 deg pitch window and its fixed notice times not used;
- step 4 HALO_H3_AI2_ACCURACY (ACC-2..ACC-5): the actor's accuracy rises
  from the difficulty's low to its high bound over its time on one target,
  again from the low bound on every new target; the two disc patterns
  interpolated at it (rate, burst, pause - h3_spec_ai.c -, tracking,
  leading, origin and return, projectile error capped by the maximum
  error); the engine's first burst / surprise delays and wild fire as read;
- step 5 HALO_H3_AI2_TARGETS (ACC-9): an enemy that has fired outranks one
  that has not (the player's own +3 "is a player" bonus only for an
  attacking player); the missions' ai_disregard of AI (h3_campaign.c);
  HALO_H3_AI2_UNLOAD (Q-AI1-11): the ODST unit made on Halo 3 maps, so the
  LZ squads ride the Pelicans and the exit scripts set them down;
- step 6 HALO_H3_AI2_TASK_STATUS (Q-AI1-9): ai_task_status 0 never, 1
  occupied, 2 empty, 3 inactive, 4 exhausted, -1 a bad task reference.

Tests (change nothing): HALO_H3_AI2_LOG=1 events logged.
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
#include "ai/ai_globals.h"
#include "memory/data.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "h3_cache.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef malloc
#undef free

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
short h3_spec_ai_status(long actor_index);
short game_difficulty_level_get(void);

/* (h3_campaign.c, round 2's exports: the scripts' expressions) */
long h3_campaign_script_count(void);
short h3_campaign_script_type(long script);
unsigned long h3_campaign_script_root(long script);
char const *h3_campaign_script_name(long script);
boolean h3_campaign_call(unsigned long datum, char *name, size_t size, unsigned long *first_argument);
unsigned long h3_campaign_next(unsigned long datum);
char const *h3_campaign_text(unsigned long datum);
boolean h3_campaign_value_as(unsigned long datum, long squad, float *value);
boolean h3_campaign_set_global(unsigned long global_datum, unsigned long value_datum, long squad);
long h3_campaign_squad_count(void);
boolean h3_campaign_squad_get(long squad, char const **name, short *encounter, short *objective, short *group, boolean *placed);

/* (the engine's) */
extern void actor_berserk(long actor_index, boolean berserk);
extern boolean actor_move_halt(long actor_index);
extern void actor_stimulus_suspicion(long actor_index, short suspicion_combat_status, long suspicion_timer);

enum
{
	A2_SCRIPTS = 0,
	A2_ALARM,
	A2_PERCEPTION,
	A2_ACCURACY,
	A2_TARGETS,
	A2_UNLOAD,
	A2_TASK_STATUS,
	NUMBER_OF_A2_STEPS,

	A2_MODE_ASLEEP = 1,
	A2_MODE_ALERT = 2,
	A2_MODE_COMBAT = 3,
	A2_STATUS_WARY = 1,             /* (the engine's combat status: wary - Halo 3's 3, alert, no target) */
	A2_STATUS_INVESTIGATE = 2,      /* (investigate - Halo 3's 4, searching) */
	A2_STATUS_DEFINITE = 3,
	A2_CS_DEPTH = 8,
	A2_CS_STEPS_A_TICK = 16,
	A2_LOCATIONS = 8192,
	A2_UNITS = 2048,
};

/* ---------- switches */

static struct
{
	int round;
	int steps[NUMBER_OF_A2_STEPS];
	int log;
} a2 = { .round = -1 };

static void a2_switches(void)
{
	static char const *const names[NUMBER_OF_A2_STEPS] = { "HALO_H3_AI2_SCRIPTS", "HALO_H3_AI2_ALARM", "HALO_H3_AI2_PERCEPTION",
		"HALO_H3_AI2_ACCURACY", "HALO_H3_AI2_TARGETS", "HALO_H3_AI2_UNLOAD", "HALO_H3_AI2_TASK_STATUS" };
	int k;

	if (a2.round >= 0)
		return;
	a2.round = !(getenv("HALO_H3_AI_ROUND2") && !atoi(getenv("HALO_H3_AI_ROUND2")));
	for (k = 0; k < NUMBER_OF_A2_STEPS; k++)
		a2.steps[k] = a2.round && !(getenv(names[k]) && !atoi(getenv(names[k])));
	a2.log = getenv("HALO_H3_AI2_LOG") ? atoi(getenv("HALO_H3_AI2_LOG")) : 0;
	platform_log("h3 ai2: round 2 %s: scripts %d, alarm %d, perception %d, accuracy %d, targets %d, unload %d, task status %d",
		a2.round ? "on" : "off (h3-ai1)", a2.steps[0], a2.steps[1], a2.steps[2], a2.steps[3], a2.steps[4], a2.steps[5], a2.steps[6]);
}

/* the step's switch alone (the level's make: no level loaded yet) */
H2_ALIGN boolean h3_ai2_switch(int step)
{
	a2_switches();
	return step >= 0 && step < NUMBER_OF_A2_STEPS && a2.steps[step];
}

/* a Halo 3 campaign level, the round on and the step's switch on */
H2_ALIGN boolean h3_ai2_step(int step)
{
	return h3_ai2_switch(step) && h3_level_direct_loaded() && !game_engine_running();
}

/* ---------- each actor's state */

struct a2_actor
{
	long actor_index;           /* NONE: free */
	boolean seen;               /* (its placement looked at: its starting command script found or not) */
	/* (step 1) its command script's thread */
	boolean running;
	short script;
	unsigned long stack[A2_CS_DEPTH];
	unsigned char single[A2_CS_DEPTH];
	short depth;
	long wake_tick;
	unsigned long wait;         /* (sleep_until's condition, 0 none) */
	long wait_period, wait_deadline;
	boolean forever;
	boolean moving, looking, targeting, shoot, abort_alert, abort_damage, no_berserk;
	short force_status;         /* (cs_force_combat_status: NONE none, else Halo 3's value) */
	long squad;                 /* (Halo 3's squad: ai_current_actor's) */
	float vitality;             /* (its shield + body when the script began or last looked: a hit aborts) */
	/* (step 2) */
	boolean was_fighting;
	long alarm_tick, wake_tick_alarm;
	/* (step 3) */
	long hear_tick;             /* (searching from this tick, NONE none) */
	long search_until;          /* (a heard shot's search: looking toward it until this tick) */
	long notice_unit;           /* (the enemy it is becoming aware of: its awareness kept across glimpses) */
	float notice;
	long notice_tick;
	real_point3d heard_at;
	/* (step 4) */
	long accuracy_target, accuracy_since;
};

static struct
{
	struct a2_actor actors[MAXIMUM_ACTORS];
	long last_tick;
	void const *scenario;
	/* (counts, the log) */
	long scripts_started, scripts_aborted, scripts_ended, task_scripts, statements_skipped, berserks, forced;
	long alarms, alarmed, heard_search, heard_wake, footsteps;
	long last_logged;
} a2s;

static struct a2_actor a2_keep[MAXIMUM_ACTORS];
static long a2_keep_tick = NONE;

/* the fire team's and starting locations' command scripts (the level's make) */
static struct
{
	short squad;
	short script;
	float position[3];
} *a2_locations;
static long a2_location_count;

/* a unit's last shot (step 5's attackers) */
static struct
{
	long unit_index;
	long fired_tick;
} a2_units[A2_UNITS];

static void a2_actors_reset(void)
{
	long k;

	memset(a2s.actors, 0, sizeof(a2s.actors));
	for (k = 0; k < MAXIMUM_ACTORS; k++)
	{
		a2s.actors[k].actor_index = NONE;
		a2s.actors[k].hear_tick = NONE;
		a2s.actors[k].alarm_tick = NONE;
		a2s.actors[k].wake_tick_alarm = NONE;
		a2s.actors[k].accuracy_target = NONE;
		a2s.actors[k].notice_unit = NONE;
	}
}

static struct a2_actor *a2_actor(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	struct a2_actor *a;

	if (absolute < 0 || absolute >= MAXIMUM_ACTORS)
		return NULL;
	a = &a2s.actors[absolute];
	if (a->actor_index != actor_index)
	{
		memset(a, 0, sizeof(*a));
		a->actor_index = actor_index;
		a->script = NONE;
		a->squad = NONE;
		a->force_status = NONE;
		a->hear_tick = NONE;
		a->alarm_tick = NONE;
		a->wake_tick_alarm = NONE;
		a->accuracy_target = NONE;
		a->notice_unit = NONE;
		a->vitality = -1.0f;
	}
	return a;
}

static char const *a2_short_name(struct actor_datum const *actor)
{
	char const *name = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "-";
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "-";
}

static float a2_vitality(struct actor_datum const *actor)
{
	struct object_datum *unit = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;

	return unit ? unit->object.shield_vitality + unit->object.body_vitality : 0.0f;
}

/* Halo 3's squad of an actor (by its encounter), NONE */
static long a2_squad_of(struct actor_datum const *actor)
{
	long squads = h3_campaign_squad_count(), s;
	short encounter_index = actor->meta.encounter_index != NONE ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : (short)NONE;

	for (s = 0; s < squads && encounter_index != NONE; s++)
	{
		char const *name;
		short encounter, objective, group;
		boolean placed;

		if (h3_campaign_squad_get(s, &name, &encounter, &objective, &group, &placed) && placed && encounter == encounter_index)
			return s;
	}
	return NONE;
}

/* ---------- the level's make: the command scripts of the fire teams and starting locations

(Our reader's translated layout of the 360 scenario - h3_x360.c -; squads 0x384, 0x40 each; fire teams 0x30, 0x60 each; starting
locations at the fire team's 0x54, 0x88 each, position 8.) INFERRED field meanings, read off The Ark against the
names the spec gives (P-6): a fire team's command script index at +0x38 (cov_b1_ini and cov_b1_ini_brutes_0:
cs_b1_wait_and_wake; the Jackal squads and cov_b1_grunts_reinf: cs_b1_reinf), a starting location's own at +0x6C
(cov_b1_turrets: cs_b1_get_in_turret_0/1), the location's own winning; -1 none (Q-AI2-1). */
H2_ALIGN void h3_ai2_load(struct h3_cache *cache, unsigned long scenario)
{
	long count = 0, i, with = 0, scripts = h3_campaign_script_count();
	unsigned long squads = 0;

	free(a2_locations);
	a2_locations = NULL;
	a2_location_count = 0;
	if (!h3_ai2_switch(A2_SCRIPTS) || !h3_cache_block(cache, scenario + 0x384, 0x40, &count, &squads) || count < 1 ||
		!(a2_locations = malloc(sizeof(*a2_locations) * A2_LOCATIONS)))
	{
		return;
	}
	for (i = 0; i < count; i++)
	{
		long cell_count = 0, c;
		unsigned long cells = 0;

		if (!h3_cache_block(cache, squads + 0x40UL * (unsigned long)i + 0x30, 0x60, &cell_count, &cells))
			continue;
		for (c = 0; c < cell_count; c++)
		{
			long location_count = 0, l;
			unsigned long locations = 0;
			short cell_script = h3_cache_read16(cache, cells + 0x60UL * (unsigned long)c + 0x38);

			if (!h3_cache_block(cache, cells + 0x60UL * (unsigned long)c + 0x54, 0x88, &location_count, &locations))
				continue;
			for (l = 0; l < location_count && a2_location_count < A2_LOCATIONS; l++)
			{
				unsigned long at = locations + 0x88UL * (unsigned long)l;
				short script = h3_cache_read16(cache, at + 0x6C);
				long k;

				if (script < 0 || script >= scripts || h3_campaign_script_type(script) != 4)
					script = cell_script;
				if (script < 0 || script >= scripts || h3_campaign_script_type(script) != 4)
					script = NONE;
				a2_locations[a2_location_count].squad = (short)i;
				a2_locations[a2_location_count].script = script;
				for (k = 0; k < 3; k++)
					a2_locations[a2_location_count].position[k] = h3_cache_readf(cache, at + 8 + 4 * (unsigned long)k);
				with += script != NONE;
				a2_location_count++;
			}
		}
	}
	platform_log("h3 ai2: %ld starting locations read, %ld with a command script (theirs or their fire team's)", a2_location_count, with);
}

/* ---------- step 1: command scripts (P-6, AIB-5)

The thread walks the script's statements (its root's begin), the actor its
ai_current_actor (conditions read as its squad's, h3_campaign.c). Built:
begin, if, sleep, sleep_until (its period and timeout; an unanswerable
condition holds), sleep_forever, set (a global), cs_enable_moving /
looking / targeting, cs_abort_on_alert, cs_abort_on_damage,
cs_force_combat_status, cs_shoot, a berserk call or action. Every other
statement is passed over at once (cs_go_to, cs_action and the like:
INFERRED - their moves are not made here). The thread ends at its last
statement, or aborts: on alert (Halo 3's status 3 or more - a heard shot,
an alarm, damage, a target) with cs_abort_on_alert, on damage with
cs_abort_on_damage. Its hold: no move of its own unless moving is enabled,
no shot unless cs_shoot is true (the Jackal snipers under cs_b1_reinf held
the player as their target and never fired, P-6). */

static void a2_cs_log(struct actor_datum const *actor, long actor_index, char const *what, long tick)
{
	struct a2_actor const *a = &a2s.actors[DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index)];

	if (a2.log)
		platform_log("h3 ai2: script %ld: actor %lx (%s) %s %s", tick, (unsigned long)actor_index, a2_short_name(actor), what,
			a->script != NONE ? h3_campaign_script_name(a->script) : "-");
}

static void a2_cs_start(long actor_index, short script, long squad, boolean no_berserk, long tick)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct a2_actor *a = a2_actor(actor_index);
	unsigned long root = h3_campaign_script_root(script), first;
	char name[32];

	if (!a || script == NONE || !h3_campaign_call(root, name, sizeof(name), &first))
		return;
	a->running = TRUE;
	a->script = script;
	a->depth = 1;
	/* (its root a begin: its statements; else the root a statement of its own) */
	if (!strcmp(name, "begin") || !strcmp(name, "begin_random"))
	{
		a->stack[0] = first;
		a->single[0] = FALSE;
	}
	else
	{
		a->stack[0] = root;
		a->single[0] = TRUE;
	}
	a->wake_tick = tick;
	a->wait = 0;
	a->forever = FALSE;
	/* (Halo 3's command script begins with the actor's own behaviour off - moving, looking, targeting -, the script's
	cs_enable_* turning each on: INFERRED from the missions' scripts, which open with them) */
	a->moving = a->looking = a->targeting = a->shoot = FALSE;
	a->abort_alert = a->abort_damage = FALSE;
	a->no_berserk = no_berserk;
	a->force_status = NONE;
	a->squad = squad;
	a->vitality = a2_vitality(actor);
	a2s.scripts_started++;
	a2_cs_log(actor, actor_index, "begins", tick);
}

static void a2_cs_end(long actor_index, char const *why, long tick)
{
	struct a2_actor *a = a2_actor(actor_index);

	if (!a || !a->running)
		return;
	a2_cs_log(actor_get(actor_index), actor_index, why, tick);
	a->running = FALSE;
	if (!strcmp(why, "ends"))
		a2s.scripts_ended++;
	else
		a2s.scripts_aborted++;
}

/* (round 1, a task's command script for an actor entering it - AIB-5) */
H2_ALIGN boolean h3_ai2_task_entered(long actor_index, short script, boolean inhibit_berserk)
{
	struct actor_datum *actor;

	if (!h3_ai2_step(A2_SCRIPTS) || script == NONE || script >= h3_campaign_script_count() || h3_campaign_script_type(script) != 4 ||
		!(actor = actor_try_and_get(actor_index)))
	{
		return FALSE;
	}
	a2_cs_start(actor_index, script, a2_squad_of(actor), inhibit_berserk, (long)game_time_get());
	a2s.task_scripts++;
	return TRUE;
}

/* (round 1) whether this round runs the tasks' command scripts (its berserk stand-in off) */
H2_ALIGN boolean h3_ai2_runs_task_scripts(void)
{
	return h3_ai2_step(A2_SCRIPTS);
}

static boolean a2_value(struct a2_actor const *a, unsigned long datum, float *value)
{
	return h3_campaign_value_as(datum, a->squad, value);
}

static boolean a2_boolean_argument(struct a2_actor const *a, unsigned long datum, boolean fallback)
{
	float value;

	if (datum == 0xFFFFFFFFUL)
		return fallback;
	return a2_value(a, datum, &value) ? value != 0.0f : fallback;
}

/* a statement; FALSE: the thread waits (its wake tick or its condition) */
static boolean a2_cs_statement(long actor_index, struct a2_actor *a, unsigned long datum, long tick)
{
	struct actor_datum *actor = actor_get(actor_index);
	char name[48];
	unsigned long argument;
	float value;

	if (!h3_campaign_call(datum, name, sizeof(name), &argument))
		return TRUE;
	if (!strcmp(name, "begin") || !strcmp(name, "begin_random"))
	{
		if (a->depth < A2_CS_DEPTH && argument != 0xFFFFFFFFUL)
		{
			a->stack[a->depth] = argument;
			a->single[a->depth] = FALSE;
			a->depth++;
		}
		return TRUE;
	}
	if (!strcmp(name, "if"))
	{
		unsigned long then_branch = h3_campaign_next(argument);
		unsigned long else_branch = then_branch != 0xFFFFFFFFUL ? h3_campaign_next(then_branch) : 0xFFFFFFFFUL;
		unsigned long chosen = a2_value(a, argument, &value) && value != 0.0f ? then_branch : else_branch;

		if (chosen != 0xFFFFFFFFUL && a->depth < A2_CS_DEPTH)
		{
			a->stack[a->depth] = chosen;
			a->single[a->depth] = TRUE;
			a->depth++;
		}
		return TRUE;
	}
	if (!strcmp(name, "sleep"))
	{
		a->wake_tick = tick + (a2_value(a, argument, &value) ? (long)MAX(1.0f, value) : 1L);
		return FALSE;
	}
	if (!strcmp(name, "sleep_forever"))
	{
		/* (another script's sleep_forever: passed over) */
		if (argument != 0xFFFFFFFFUL)
			return TRUE;
		a->forever = TRUE;
		return FALSE;
	}
	if (!strcmp(name, "sleep_until"))
	{
		unsigned long period = h3_campaign_next(argument);
		unsigned long timeout = period != 0xFFFFFFFFUL ? h3_campaign_next(period) : 0xFFFFFFFFUL;

		a->wait = argument;
		a->wait_period = period != 0xFFFFFFFFUL && a2_value(a, period, &value) ? (long)MAX(1.0f, value) : 1L;
		a->wait_deadline = timeout != 0xFFFFFFFFUL && a2_value(a, timeout, &value) && value > 0.0f ? tick + (long)value : NONE;
		a->wake_tick = tick;
		return FALSE;
	}
	if (!strcmp(name, "set"))
	{
		h3_campaign_set_global(argument, h3_campaign_next(argument), a->squad);
		return TRUE;
	}
	if (!strcmp(name, "cs_enable_moving"))
		a->moving = a2_boolean_argument(a, argument, TRUE);
	else if (!strcmp(name, "cs_enable_looking"))
		a->looking = a2_boolean_argument(a, argument, TRUE);
	else if (!strcmp(name, "cs_enable_targeting"))
	{
		a->targeting = a2_boolean_argument(a, argument, TRUE);
		if (a->targeting)
			a->looking = TRUE;
	}
	else if (!strcmp(name, "cs_abort_on_alert"))
		a->abort_alert = a2_boolean_argument(a, argument, TRUE);
	else if (!strcmp(name, "cs_abort_on_damage"))
		a->abort_damage = a2_boolean_argument(a, argument, TRUE);
	else if (!strcmp(name, "cs_shoot") || !strcmp(name, "cs_shoot_point"))
		a->shoot = a2_boolean_argument(a, argument, TRUE);
	else if (!strcmp(name, "cs_force_combat_status"))
	{
		if (a2_value(a, argument, &value))
		{
			a->force_status = (short)value;
			a2s.forced++;
		}
	}
	else if (strstr(name, "berserk") || ((!strcmp(name, "cs_action") || !strcmp(name, "cs_action_at_player") ||
		!strcmp(name, "cs_action_at_object") || !strcmp(name, "cs_action_at_ai")) && __extension__ ({
			unsigned long k;
			boolean found = FALSE;

			for (k = argument; k != 0xFFFFFFFFUL && !found; k = h3_campaign_next(k))
				found = !strcmp(h3_campaign_text(k), "ai_action_berserk");
			found; })))
	{
		/* (a berserk function - its boolean argument, if any, read: the audit's L2 -, or a berserk action) */
		unsigned long k, last = 0xFFFFFFFFUL;
		boolean on = TRUE;

		for (k = argument; k != 0xFFFFFFFFUL; k = h3_campaign_next(k))
			last = k;
		if (strstr(name, "berserk") && last != 0xFFFFFFFFUL && a2_value(a, last, &value))
			on = value != 0.0f;
		if (on && !a->no_berserk && !actor->emotions.berserk)
		{
			actor_berserk(actor_index, TRUE);
			a2s.berserks++;
			a2_cs_log(actor, actor_index, "berserks by", tick);
		}
	}
	else
		a2s.statements_skipped++;
	return TRUE;
}

/* the actor's alert: Halo 3's status 3 or more (a heard shot, an alarm, a target) */
static boolean a2_alerted(struct actor_datum const *actor)
{
	return actor->state.combat_status >= A2_STATUS_WARY || actor->state.suspicion_combat_status >= A2_STATUS_WARY ||
		actor->target.target_prop_index != NONE;
}

static void a2_cs_update(long actor_index, struct actor_datum *actor, struct a2_actor *a, long tick)
{
	long steps = A2_CS_STEPS_A_TICK;
	float vitality = a2_vitality(actor);

	/* (aborts) */
	if (a->abort_alert && (a2_alerted(actor) || vitality < a->vitality - 1e-4f))
	{
		a2_cs_end(actor_index, "ends on alert", tick);
		return;
	}
	if (a->abort_damage && vitality < a->vitality - 1e-4f)
	{
		a2_cs_end(actor_index, "ends on damage", tick);
		return;
	}
	a->vitality = vitality;
	if (a->forever)
		return;
	if (a->wait)
	{
		float value;

		if (a->wait_deadline != NONE && tick >= a->wait_deadline)
			a->wait = 0;
		else if (tick < a->wake_tick)
			return;
		else if (a2_value(a, a->wait, &value) && value != 0.0f)
			a->wait = 0;
		else
		{
			a->wake_tick = tick + a->wait_period;
			return;
		}
	}
	else if (tick < a->wake_tick)
		return;
	while (steps-- > 0 && a->running)
	{
		unsigned long datum;
		short level;

		if (a->depth <= 0)
		{
			a2_cs_end(actor_index, "ends", tick);
			return;
		}
		level = (short)(a->depth - 1);
		datum = a->stack[level];
		if (datum == 0xFFFFFFFFUL)
		{
			a->depth--;
			continue;
		}
		/* (the level moves on before the statement runs - a begin or an if pushes above it) */
		if (a->single[level])
			a->stack[level] = 0xFFFFFFFFUL;
		else
			a->stack[level] = h3_campaign_next(datum);
		if (!a2_cs_statement(actor_index, a, datum, tick))
			return;
	}
}

/* (h3_ai.c h3_ai_actor_orders, each actor's update before its moves) a command script's hold on its actor */
H2_ALIGN void h3_ai2_actor_orders(long actor_index)
{
	struct actor_datum *actor;
	struct a2_actor *a;
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	if (absolute < 0 || absolute >= MAXIMUM_ACTORS || a2s.actors[absolute].actor_index != actor_index || !(actor = actor_try_and_get(actor_index)))
		return;
	a = &a2s.actors[absolute];
	/* (step 3, P-3/P-4: a heard shot's search looks toward the sound - the engine's own search walks off it - while the
	actor has no target; INFERRED: 15 s) */
	if (a->search_until != 0 && (long)game_time_get() < a->search_until && actor->target.target_prop_index == NONE &&
		h3_ai2_step(A2_PERCEPTION))
	{
		actor->orders.look.primary_priority = _primary_priority_aiming;
		actor->orders.look.primary_direction.type = _direction_specification_point;
		actor->orders.look.primary_direction.point = a->heard_at;
	}
	if (!a->running || !h3_ai2_step(A2_SCRIPTS))
		return;
	if (!a->moving && actor->state.action != _actor_action_vehicle)
		actor_move_halt(actor_index);
	if (!a->shoot)
	{
		actor->orders.combat.shoot_at_target = FALSE;
		actor->orders.combat.throw_grenade = FALSE;
		actor->orders.combat.bombard_target = FALSE;
	}
	/* (cs_force_combat_status: alert or more - Halo 3's 3 "active": this engine's wary status, no target) */
	if (a->force_status >= 2 && actor->state.mode == A2_MODE_COMBAT && actor->state.combat_status < A2_STATUS_WARY)
		actor_stimulus_suspicion(actor_index, a->force_status >= 4 ? A2_STATUS_INVESTIGATE : A2_STATUS_WARY, 300);
}

/* ---------- step 2: the alarm (P-5, answers Q-AI1-10)

When an actor goes into combat (Halo 3's 7-9: a target it sees), every
awake actor of its side within A2_ALARM_NEAR becomes alert (status 3, no
target: this engine's wary suspicion) on the next update; asleep ones
within A2_ALARM_WAKE are woken (idle) a few updates later. It reaches no
one 18 wu or more away by itself (retail: 3.8-8.9 wu alerted, 18-21 wu
not; a squad-mate 20 wu behind not). Each alerted actor acquires the enemy
itself (P-4). */
#define A2_ALARM_NEAR 10.0f
#define A2_ALARM_WAKE 8.0f
#define A2_ALARM_WAKE_DELAY 8
#define A2_WARY_TICKS 600

static boolean a2_fighting(struct actor_datum const *actor)
{
	struct prop_datum *prop;

	if (actor->target.target_prop_index == NONE || actor->state.combat_status < A2_STATUS_DEFINITE)
		return FALSE;
	prop = prop_get(actor->target.target_prop_index);
	return prop->enemy && prop->last_visible_time != NONE && prop->last_visible_time >= (long)game_time_get() - TICKS_PER_SECOND;
}

static void a2_alarm_update(long tick)
{
	static real_point3d sources[64];
	static short source_teams[64];
	long source_count = 0, s;
	struct data_iterator iterator;
	struct actor_datum *actor;

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct a2_actor *a = a2_actor(iterator.datum_index);
		boolean fighting;

		if (!a || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || actor->meta.swarm)
			continue;
		/* (an alarm given: due now) */
		if (a->alarm_tick != NONE && tick >= a->alarm_tick)
		{
			a->alarm_tick = NONE;
			if (actor->state.mode != A2_MODE_ASLEEP && actor->state.combat_status < A2_STATUS_WARY)
			{
				if (actor->state.mode < A2_MODE_COMBAT)
					actor->state.mode = A2_MODE_COMBAT;
				actor_stimulus_suspicion(iterator.datum_index, A2_STATUS_WARY, A2_WARY_TICKS);
				a2s.alarmed++;
			}
		}
		if (a->wake_tick_alarm != NONE && tick >= a->wake_tick_alarm)
		{
			a->wake_tick_alarm = NONE;
			if (actor->state.mode == A2_MODE_ASLEEP)
				actor->state.mode = A2_MODE_ALERT;
		}
		fighting = a2_fighting(actor);
		if (fighting && !a->was_fighting && source_count < (long)NUMBEROF(sources))
		{
			object_get_origin(actor->meta.unit_index, &sources[source_count]);
			source_teams[source_count++] = actor->meta.team_index;
			a2s.alarms++;
			if (a2.log)
				platform_log("h3 ai2: alarm %ld: actor %lx (%s) goes into combat", tick, (unsigned long)iterator.datum_index, a2_short_name(actor));
		}
		a->was_fighting = fighting;
	}
	if (!source_count)
		return;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct a2_actor *a = a2_actor(iterator.datum_index);
		real_point3d origin;

		if (!a || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || actor->meta.swarm || a->was_fighting)
			continue;
		object_get_origin(actor->meta.unit_index, &origin);
		for (s = 0; s < source_count; s++)
		{
			float d2 = distance_squared3d(&origin, &sources[s]);

			if (game_team_is_enemy(actor->meta.team_index, source_teams[s]))
				continue;
			if (actor->state.mode == A2_MODE_ASLEEP)
			{
				if (d2 < A2_ALARM_WAKE * A2_ALARM_WAKE && a->wake_tick_alarm == NONE)
					a->wake_tick_alarm = tick + A2_ALARM_WAKE_DELAY;
			}
			else if (d2 < A2_ALARM_NEAR * A2_ALARM_NEAR && a->alarm_tick == NONE)
				a->alarm_tick = tick + 1;
		}
	}
}

/* (round 1 h3_ai_round1.c: its objective-wide wake and share stand down) */
H2_ALIGN boolean h3_ai2_alarm_by_distance(void)
{
	return h3_ai2_step(A2_ALARM);
}

/* (h2_ai_spec.inc h2_ai_spec_no_friend_knowledge on a Halo 3 level: a friend in combat, a target's place from a friend,
a friend's combat call) P-5: no target or knowledge from a friend - the alarm above alone. TRUE: refused */
H2_ALIGN boolean h3_ai2_no_friend_knowledge(long actor_index, long source_actor_index)
{
	(void)actor_index;
	(void)source_actor_index;
	return h3_ai2_step(A2_ALARM);
}

/* ---------- step 3: perception (P-1..P-4)

Sight (the engine's own visibility - its cone from the disc's angles, its
line of sight - with its knowledge-scaled distance and its hard pitch
window off: h3_ai2_full_sight), the time to notice set here
(h3_ai2_awareness) by what the actor is doing:
- asleep (the engine's sleeping mode): never by sight (P-1);
- idle (no knowledge, no suspicion): P-2's table - within 4 wu and
  52.5 deg of where it looks (the peripheral cone) ~1 s; else inside
  25 deg: ~1 s (29 updates) inside 10 deg at up to 8 wu, slower off the
  centre (x ((25 - a) / 15)^4: 15.5 deg ~6 s) and with distance
  (x ((14 - d) / 6)^1.34: 12.2 wu ~5 s), none from 14 wu (INFERRED fit of
  the measured Jackal trials);
- searching (a heard shot, an alarm, a suspicion: the engine's knowledge
  "searching" or its status investigate/wary): a moving target (over
  1 wu/s) ~0.3 s (9 updates; x ((25 - d) / 15)^2 past 10 wu), a still one
  as the search sweeps it - Brutes ~6.5 s, Jackals ~6 s, Grunts ~12.5 s,
  others 8 s (P-4's medians), each actor its own x0.6-1.4 (INFERRED);
- fighting (definite knowledge): the disc's perception time (0.5 s), the
  engine's.
Hearing (h3_ai2_deaf_to): a shot's sound reaches an awake actor within
A2_HEAR_AWAKE, an asleep one within A2_HEAR_ASLEEP; it searches toward
it two updates later (status 4) - no knowledge of the shooter; an asleep
one wakes first. A shooter it has already acknowledged is heard as the
engine hears it. Footsteps (a unit's constant sound) not heard. */
#define A2_HEAR_AWAKE 22.0f
#define A2_HEAR_ASLEEP 10.0f
#define A2_SEARCH_TICKS 900
#define A2_SEARCH_LOOK_TICKS (15 * TICKS_PER_SECOND)

H2_ALIGN boolean h3_ai2_full_sight(long actor_index)
{
	(void)actor_index;
	return h3_ai2_step(A2_PERCEPTION);
}

H2_ALIGN boolean h3_ai2_footsteps_silent(void)
{
	return h3_ai2_step(A2_PERCEPTION);
}

static float a2_jitter(long actor_index)
{
	unsigned long h = (unsigned long)actor_index * 2654435761UL;

	return 0.6f + 0.8f * (float)((h >> 16) & 0xFFFF) / 65535.0f;
}

static float a2_search_seconds(struct actor_datum const *actor)
{
	char const *name = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "";

	/* (P-4's medians from the shot: the actor looks toward the shot while it searches, h3_ai2_actor_orders) */
	if (strstr(name, "brute"))
		return 6.5f;
	if (strstr(name, "jackal"))
		return 6.0f;
	if (strstr(name, "grunt"))
		return 12.5f;
	return 8.0f;
}

/* the awareness of one enemy kept across glimpses (INFERRED): the engine starts a prop's awareness from 0 each time it
comes back into view, while P-2's idle actors look around (+-60 deg) and P-4's search sweeps - the measured times are the
whole time to notice. It falls back by 1 every 60 s it is not seen; another enemy's begins once the last has not been
seen for 3 s */
static void a2_notice_keep(long actor_index, struct prop_datum const *prop, real *delta)
{
	struct a2_actor *a = a2_actor(actor_index);
	long tick = (long)game_time_get();

	if (!a || prop->unit_index == NONE)
		return;
	if (a->notice_unit != prop->unit_index)
	{
		if (a->notice_unit != NONE && tick - a->notice_tick <= 90 && tick >= a->notice_tick)
			return;
		a->notice_unit = prop->unit_index;
		a->notice = 0.0f;
		a->notice_tick = tick;
	}
	if (tick > a->notice_tick + 1)
		a->notice = MAX(0.0f, a->notice - (float)(tick - a->notice_tick - 1) / (60.0f * TICKS_PER_SECOND));
	a->notice += *delta;
	a->notice_tick = tick;
	if (a2.log >= 2 && prop->player && tick % 15 == 0)
		platform_log("h3 ai2: notice %ld: actor %lx: +%.4f -> %.2f (awareness %.2f, visibility %d, status %d, suspicion %d)", tick,
			(unsigned long)actor_index, *delta, a->notice, prop->awareness, (int)prop->visibility, (int)actor_get(actor_index)->state.combat_status,
			(int)actor_get(actor_index)->state.suspicion_combat_status);
	*delta = a->notice - prop->awareness;
}

/* (actor_perception.c, an acknowledging prop's awareness each update) the delta to add; FALSE the engine's */
H2_ALIGN boolean h3_ai2_awareness(long actor_index, long prop_index, short knowledge_type, real *delta)
{
	struct actor_datum *actor;
	struct prop_datum *prop;
	real_vector3d to;
	float d, angle, length, look;

	if (!h3_ai2_step(A2_PERCEPTION) || !(actor = actor_try_and_get(actor_index)) || actor->meta.swarm)
		return FALSE;
	prop = prop_get(prop_index);
	/* (a bump, or a hit from it: the engine's at once. Not its "instant" for a full sight while searching - P-4's
	seconds) */
	if (!prop->enemy || prop->ineffability > 0 || prop->currently_damaging_me)
		return FALSE;
	/* P-1: asleep, blind */
	if (actor->state.mode == A2_MODE_ASLEEP)
	{
		*delta = 0.0f;
		return TRUE;
	}
	/* (fighting: the engine's, the disc's perception time. The engine's "definite" knowledge of a prop that is only
	shooting - heard - is a search here, P-3/P-4) */
	if (actor->state.combat_status >= A2_STATUS_DEFINITE)
		return FALSE;
	if (prop->visibility <= 0)
	{
		if (a2.log >= 2 && prop->player && (long)game_time_get() % 15 == 0)
			platform_log("h3 ai2: notice %ld: actor %lx: not visible (perception %d, state %d)", (long)game_time_get(), (unsigned long)actor_index,
				(int)prop->perception, (int)prop->state);
		*delta = 0.0f;
		return TRUE;
	}
	to.i = prop->center_of_mass.x - actor->input.position.head_position.x;
	to.j = prop->center_of_mass.y - actor->input.position.head_position.y;
	to.k = prop->center_of_mass.z - actor->input.position.head_position.z;
	length = (float)sqrt(to.i * to.i + to.j * to.j + to.k * to.k);
	d = length;
	look = length > 0.001f ? (to.i * actor->input.looking_vector.i + to.j * actor->input.looking_vector.j + to.k * actor->input.looking_vector.k) /
		length : 1.0f;
	angle = (float)acos(PIN(look, -1.0f, 1.0f)) * 57.29578f;
	/* P-4: searching */
	if (knowledge_type == 2 || actor->state.combat_status >= A2_STATUS_WARY || actor->state.suspicion_combat_status >= A2_STATUS_WARY)
	{
		float speed = (float)sqrt(prop->velocity.i * prop->velocity.i + prop->velocity.j * prop->velocity.j) * TICKS_PER_SECOND;

		if (speed > 1.0f)
		{
			float f = d <= 10.0f ? 1.0f : d >= 25.0f ? 0.0f : (25.0f - d) / 15.0f;

			*delta = (1.0f / 9.0f) * f * f;
		}
		else
			*delta = d >= 30.0f ? 0.0f : 1.0f / (a2_search_seconds(actor) * a2_jitter(actor_index) * TICKS_PER_SECOND);
	}
	/* P-2: idle */
	else if (d <= 4.0f && angle <= 52.5f)
		*delta = 1.0f / 30.0f;
	else if (angle <= 25.0f && d < 14.0f)
	{
		float fa = angle <= 10.0f ? 1.0f : (float)pow((25.0f - angle) / 15.0f, 4.0);
		float fd = d <= 8.0f ? 1.0f : (float)pow((14.0f - d) / 6.0f, 1.34);

		*delta = fa * fd / 29.0f;
	}
	else
		*delta = 0.0f;
	a2_notice_keep(actor_index, prop, delta);
	return TRUE;
}

/* the tick a unit last fired (NONE) */
static long a2_fired_tick(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (A2_UNITS - 1);

	return a2_units[slot].unit_index == unit_index ? a2_units[slot].fired_tick : NONE;
}

/* (h2_ai_spec.inc h2_ai_spec_deaf_to on a Halo 3 level: a unit's effect on an actor) TRUE: deaf to it - this file's
hearing (P-3) takes it instead */
H2_ALIGN boolean h3_ai2_deaf_to(long actor_index, long prop_index, short effect_type)
{
	struct actor_datum *actor;
	struct prop_datum *prop;
	struct a2_actor *a;
	long tick = (long)game_time_get();
	float d;

	if (effect_type != 1 /* (_ai_unit_effect_shooting) */ || !(actor = actor_try_and_get(actor_index)))
		return FALSE;
	prop = prop_get(prop_index);
	if (prop->unit_index != NONE)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(prop->unit_index) & (A2_UNITS - 1);

		a2_units[slot].unit_index = prop->unit_index;
		a2_units[slot].fired_tick = tick;
	}
	if (!h3_ai2_step(A2_PERCEPTION) || actor->meta.swarm)
		return FALSE;
	if (a2.log >= 2)
		platform_log("h3 ai2: hear %ld: actor %lx (%s) a shot of %lx: prop state %d enemy %d, status %d mode %d, %.1f wu", tick,
			(unsigned long)actor_index, a2_short_name(actor), (unsigned long)prop->unit_index, (int)prop->state, (int)prop->enemy,
			(int)actor->state.combat_status, (int)actor->state.mode, (float)sqrt(distance_squared3d(&actor->input.position.head_position, &prop->body_position)));
	/* (a shooter it fights already: the engine's own) */
	if (prop->enemy && prop->state >= _prop_state_becoming_unacknowledged && prop->state <= _prop_state_acknowledged &&
		actor->state.combat_status >= A2_STATUS_DEFINITE)
	{
		return FALSE;
	}
	if (!(a = a2_actor(actor_index)) || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
		return TRUE;
	d = (float)sqrt(distance_squared3d(&actor->input.position.head_position, &prop->body_position));
	if (actor->state.mode == A2_MODE_ASLEEP ? d <= A2_HEAR_ASLEEP : d <= A2_HEAR_AWAKE)
	{
		if (a->hear_tick == NONE || a->hear_tick < tick)
		{
			a->hear_tick = tick + 2;
			a->heard_at = prop->body_position;
		}
	}
	return TRUE;
}

static void a2_hearing_update(long tick)
{
	struct data_iterator iterator;
	struct actor_datum *actor;

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct a2_actor *a = a2_actor(iterator.datum_index);

		if (!a || a->hear_tick == NONE || tick < a->hear_tick)
			continue;
		a->hear_tick = NONE;
		if (actor->state.mode == A2_MODE_ASLEEP)
		{
			actor->state.mode = A2_MODE_ALERT;
			a2s.heard_wake++;
			/* (1 at +2, 4 at +3) */
			a->hear_tick = tick + 1;
			continue;
		}
		if (actor->state.mode < A2_MODE_COMBAT)
			actor->state.mode = A2_MODE_COMBAT;
		if (actor->state.combat_status < A2_STATUS_DEFINITE)
		{
			extern boolean actor_look_secondary(long actor_index, short type, short priority, struct direction_specification const *direction);
			struct direction_specification direction;

			actor_stimulus_suspicion(iterator.datum_index, A2_STATUS_INVESTIGATE, A2_SEARCH_TICKS);
			a2s.heard_search++;
			a->search_until = tick + A2_SEARCH_LOOK_TICKS;
			/* (its head toward the sound, as the engine's own hearing turns it) */
			memset(&direction, 0, sizeof(direction));
			direction.type = _direction_specification_point;
			direction.point = a->heard_at;
			actor_look_secondary(iterator.datum_index, _secondary_look_detonation, _secondary_look_priority_default, &direction);
		}
		if (a2.log)
			platform_log("h3 ai2: heard %ld: actor %lx (%s) searches toward a shot", tick, (unsigned long)iterator.datum_index, a2_short_name(actor));
	}
}

/* ---------- step 4: accuracy (ACC-2..ACC-5)

The actor's accuracy a = low + (high - low) x min(1, time on this target /
time), by difficulty (ai-accuracy.md section 2: Normal 0 -> 0.5 over 9 s,
Heroic 0.25 -> 0.75 over 6 s, Legendary 0.5 -> 1 over 3 s; ODSTs Normal
0.25 -> 0.75 over 6 s, Heroic 0.5 -> 1, Legendary 0.75 -> 1 over 3 s;
Easy as Normal - INFERRED); its target a new unit: from the low bound
again. The two disc patterns (h3_ai.c's sources: what the character reads
for its weapon) interpolated at a: rate, burst and pause (h3_spec_ai.c,
h3_ai.c), tracking and leading (h3_ai2_tracking), the burst's origin and
return and the projectile error, capped by the maximum error angle
(h3_ai2_burst_begin). */

static float const a2_bounds[4][3] = { { 0.0f, 0.5f, 9.0f }, { 0.0f, 0.5f, 9.0f }, { 0.25f, 0.75f, 6.0f }, { 0.5f, 1.0f, 3.0f } };
static float const a2_bounds_odst[4][3] = { { 0.25f, 0.75f, 6.0f }, { 0.25f, 0.75f, 6.0f }, { 0.5f, 1.0f, 3.0f }, { 0.75f, 1.0f, 3.0f } };

H2_ALIGN boolean h3_ai2_accuracy_on(void)
{
	return h3_ai2_step(A2_ACCURACY);
}

/* the actor's accuracy now (0..1); FALSE: not this round's */
H2_ALIGN boolean h3_ai2_accuracy(long actor_index, real *accuracy)
{
	struct actor_datum *actor;
	struct a2_actor *a;
	long tick = (long)game_time_get(), target = NONE;
	short difficulty = (short)PIN(game_difficulty_level_get(), 0, 3);
	char const *variant;
	float const *bounds;
	float t;

	if (!h3_ai2_step(A2_ACCURACY) || !(actor = actor_try_and_get(actor_index)) || !(a = a2_actor(actor_index)))
		return FALSE;
	variant = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : NULL;
	bounds = variant && strstr(variant, "odst") ? a2_bounds_odst[difficulty] : a2_bounds[difficulty];
	if (actor->control.current_fire_target_type == 1 /* (_actor_fire_target_prop) */ && actor->control.current_fire_target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_try_and_get(actor->control.current_fire_target_prop_index);

		target = prop ? prop->unit_index : NONE;
	}
	else if (actor->target.target_prop_index != NONE)
		target = prop_get(actor->target.target_prop_index)->unit_index;
	if (target != a->accuracy_target || tick < a->accuracy_since)
	{
		a->accuracy_target = target;
		a->accuracy_since = tick;
	}
	t = target == NONE ? 0.0f : PIN((float)(tick - a->accuracy_since) / (bounds[2] * TICKS_PER_SECOND), 0.0f, 1.0f);
	*accuracy = bounds[0] + (bounds[1] - bounds[0]) * t;
	return TRUE;
}

/* (h3_ai.c) the actor's two disc patterns (16 fields each, the tag's order: rate, tracking, leading, origin radius and
angle, return length bounds and angle, burst duration and separation bounds, damage modifier, projectile error, angular
velocity, maximum error angle); FALSE none */
boolean h3_ai_fire_patterns_of(long actor_index, float const **pattern0, float const **pattern1);

static float a2_lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

/* (actor_combat.c, each update of a burst, before its aim: tracking and leading at the actor's accuracy - written into
its firing variant, which its actors share; each writes its own before its aim) */
H2_ALIGN void h3_ai2_tracking(long actor_index, struct actor_variant_definition *variant)
{
	float const *p0, *p1;
	real accuracy;

	if (!variant || !h3_ai2_accuracy(actor_index, &accuracy) || !h3_ai_fire_patterns_of(actor_index, &p0, &p1))
		return;
	variant->ranged_combat.target_track_fraction = a2_lerp(p0[1], p1[1], accuracy);
	variant->ranged_combat.target_lead_fraction = a2_lerp(p0[2], p1[2], accuracy);
}

/* (actor_combat.c actor_start_burst, the burst set: its error and geometry at the actor's accuracy) */
H2_ALIGN void h3_ai2_burst_begin(long actor_index, real variant_origin_radius, real variant_error)
{
	struct actor_datum *actor;
	float const *p0, *p1;
	real accuracy;
	float error, maximum, origin, scale;

	if (!h3_ai2_accuracy(actor_index, &accuracy) || !h3_ai_fire_patterns_of(actor_index, &p0, &p1) || !(actor = actor_try_and_get(actor_index)))
		return;
	/* (the engine's error from the variant: its difficulty and its pattern modifiers kept as a ratio) */
	scale = variant_error > 1e-6f ? actor->control.burst_error / variant_error : 1.0f;
	/* (INFERRED, Q-AI2-2: each round's spread the projectile error plus the maximum error angle - the aim's own wander -
	at the accuracy; the projectile error alone (0.88 deg for a plasma pistol at Normal's settled 0.5) hit 0.45-0.65 per
	round at the bowl edge against retail's 0.08-0.33) */
	error = a2_lerp(p0[13], p1[13], accuracy) * scale;
	maximum = a2_lerp(p0[15], p1[15], accuracy);
	if (!(getenv("HALO_H3_AI2_ERROR_CAP") && atoi(getenv("HALO_H3_AI2_ERROR_CAP"))))
	{
		/* (and x3: this engine draws a round's angle uniformly in [0, error] - most rounds near the centre -; fitted to the
		bowl edge's retail hits per round, Brute 0.33, Grunt 0.17, Jackal 0.08 (ai-accuracy.md section 1) - INFERRED, Q-AI2-2.
		HALO_H3_AI2_ERROR_SCALE=x another factor) */
		static float factor = -1.0f;

		if (factor < 0.0f)
			factor = getenv("HALO_H3_AI2_ERROR_SCALE") ? (float)atof(getenv("HALO_H3_AI2_ERROR_SCALE")) : 3.0f;
		error = (error + maximum) * factor;
	}
	else if (maximum > 1e-6f && error > maximum)
		error = maximum;
	actor->control.burst_error = error;
	/* (the burst's origin and return: the variant's (pattern 0's) scaled to the interpolated) */
	origin = a2_lerp(p0[3], p1[3], accuracy);
	if (variant_origin_radius > 1e-6f)
	{
		float k = origin / variant_origin_radius;
		float r0 = 0.5f * (p0[5] + p0[6]), r = 0.5f * (a2_lerp(p0[5], p1[5], accuracy) + a2_lerp(p0[6], p1[6], accuracy));
		float kr = r0 > 1e-6f ? r / r0 : 1.0f;

		actor->control.burst_relative_position.i *= k;
		actor->control.burst_relative_position.j *= k;
		actor->control.burst_relative_position.k *= k;
		actor->control.burst_adjustment.i *= kr;
		actor->control.burst_adjustment.j *= kr;
		actor->control.burst_adjustment.k *= kr;
		add_vectors3d(&actor->control.burst_initial_position, &actor->control.burst_relative_position, &actor->control.burst_target);
	}
	if (a2.log)
		platform_log("h3 ai2: burst %ld: actor %lx (%s) accuracy %.2f error %.2f deg (engine scale %.2f) origin %.2f", (long)game_time_get(),
			(unsigned long)actor_index, a2_short_name(actor), accuracy, error * 57.29578f, scale, origin);
}

/* ---------- step 5: target choice (ACC-9)

An enemy that has fired in the last A2_ATTACKER_TICKS outranks one that
has not (+2 knowledge levels - INFERRED size); the engine's own +3 for a
player when the actor has no target goes to a player only when he has
fired (a passive player is not preferred over fighting allies). */
#define A2_ATTACKER_TICKS (10 * TICKS_PER_SECOND)

/* (actor_perception.c actor_compute_prop_target_weight, its sum made) */
H2_ALIGN void h3_ai2_target_weight(long actor_index, long prop_index, long *weight, real *bonus)
{
	struct prop_datum *prop;
	long fired;

	(void)actor_index;
	if (!h3_ai2_step(A2_TARGETS) || !(prop = prop_try_and_get(prop_index)) || prop->unit_index == NONE)
		return;
	fired = a2_fired_tick(prop->unit_index);
	if (fired != NONE && fired <= (long)game_time_get() && (long)game_time_get() - fired < A2_ATTACKER_TICKS)
		*weight += 2;
	else if (prop->player)
		*bonus = 0.0f;
}

/* (h3_characters.c, the level's make) whether the ODST unit is made on a Halo 3 map (Q-AI1-11: the LZ's ODSTs) */
H2_ALIGN boolean h3_ai2_make_odsts(void)
{
	return h3_ai2_switch(A2_UNLOAD);
}

/* ---------- step 6: ai_task_status (Q-AI1-9) */

H2_ALIGN boolean h3_ai2_task_status_numbering(void)
{
	return h3_ai2_step(A2_TASK_STATUS);
}

/* ---------- checkpoints */

H2_ALIGN void h3_ai2_checkpoint(boolean restore)
{
	if (!restore)
	{
		memcpy(a2_keep, a2s.actors, sizeof(a2_keep));
		a2_keep_tick = (long)game_time_get();
		return;
	}
	if (a2_keep_tick == NONE)
		a2_actors_reset();
	else
		memcpy(a2s.actors, a2_keep, sizeof(a2_keep));
	a2s.last_tick = (long)game_time_get();
}

/* ---------- each tick (h3_ai.c h3_ai_update) */

H2_ALIGN void h3_ai2_update(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long tick;

	if (!h3_level_direct_loaded() || !actor_data || game_engine_running())
		return;
	a2_switches();
	if (!a2.round)
		return;
	tick = (long)game_time_get();
	if (a2s.scenario != (void const *)global_scenario_get())
	{
		a2s.scenario = global_scenario_get();
		a2_actors_reset();
		a2_keep_tick = NONE;
		a2s.last_tick = tick;
	}
	/* (time gone back with no checkpoint of ours: every actor new) */
	if (tick < a2s.last_tick)
		a2_actors_reset();
	a2s.last_tick = tick;
	if (h3_ai2_step(A2_SCRIPTS))
	{
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct a2_actor *a = a2_actor(iterator.datum_index);

			if (!a || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index) || actor->meta.swarm)
				continue;
			if (!a->seen)
			{
				/* (its placement: its starting location's command script, by the nearest location of its squad) */
				long squad = a2_squad_of(actor), k, best = NONE;
				float best_d2 = 9.0f;
				real_point3d origin;

				a->seen = TRUE;
				object_get_origin(actor->meta.unit_index, &origin);
				for (k = 0; k < a2_location_count && squad != NONE; k++)
				{
					float dx, dy, dz, d2;

					if (a2_locations[k].squad != squad)
						continue;
					dx = a2_locations[k].position[0] - origin.x;
					dy = a2_locations[k].position[1] - origin.y;
					dz = a2_locations[k].position[2] - origin.z;
					d2 = dx * dx + dy * dy + dz * dz;
					if (d2 < best_d2)
					{
						best_d2 = d2;
						best = k;
					}
				}
				if (best != NONE && a2_locations[best].script != NONE)
					a2_cs_start(iterator.datum_index, a2_locations[best].script, squad, FALSE, tick);
			}
			if (a->running)
				a2_cs_update(iterator.datum_index, actor, a, tick);
		}
	}
	if (h3_ai2_step(A2_PERCEPTION))
		a2_hearing_update(tick);
	if (h3_ai2_step(A2_ALARM))
		a2_alarm_update(tick);
	if (tick - a2s.last_logged >= 1800 || tick < a2s.last_logged)
	{
		a2s.last_logged = tick;
		platform_log("h3 ai2: scripts: %ld begun (%ld by tasks), %ld ended, %ld cut short (alert, damage), %ld statements passed over, %ld berserk, %ld forced; "
			"alarms: %ld actors into combat alerted %ld; hearing: %ld searched, %ld woken", a2s.scripts_started, a2s.task_scripts, a2s.scripts_ended,
			a2s.scripts_aborted, a2s.statements_skipped, a2s.berserks, a2s.forced, a2s.alarms, a2s.alarmed, a2s.heard_search, a2s.heard_wake);
	}
}

/* (tests, the metrics) whether a command script holds an actor */
H2_ALIGN boolean h3_ai2_scripted(long actor_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);

	return absolute >= 0 && absolute < MAXIMUM_ACTORS && a2s.actors[absolute].actor_index == actor_index && a2s.actors[absolute].running;
}

#else

struct h3_cache;
struct actor_variant_definition;
void h3_ai2_load(struct h3_cache *cache, unsigned long scenario) { (void)cache; (void)scenario; }
boolean h3_ai2_switch(int step) { (void)step; return FALSE; }
boolean h3_ai2_step(int step) { (void)step; return FALSE; }
boolean h3_ai2_task_entered(long actor_index, short script, boolean inhibit_berserk) { (void)actor_index; (void)script; (void)inhibit_berserk; return FALSE; }
boolean h3_ai2_runs_task_scripts(void) { return FALSE; }
void h3_ai2_actor_orders(long actor_index) { (void)actor_index; }
boolean h3_ai2_alarm_by_distance(void) { return FALSE; }
boolean h3_ai2_no_friend_knowledge(long actor_index, long source_actor_index) { (void)actor_index; (void)source_actor_index; return FALSE; }
boolean h3_ai2_full_sight(long actor_index) { (void)actor_index; return FALSE; }
boolean h3_ai2_footsteps_silent(void) { return FALSE; }
boolean h3_ai2_awareness(long actor_index, long prop_index, short knowledge_type, real *delta) { (void)actor_index; (void)prop_index; (void)knowledge_type; (void)delta; return FALSE; }
boolean h3_ai2_deaf_to(long actor_index, long prop_index, short effect_type) { (void)actor_index; (void)prop_index; (void)effect_type; return FALSE; }
boolean h3_ai2_accuracy_on(void) { return FALSE; }
boolean h3_ai2_accuracy(long actor_index, real *accuracy) { (void)actor_index; (void)accuracy; return FALSE; }
void h3_ai2_tracking(long actor_index, struct actor_variant_definition *variant) { (void)actor_index; (void)variant; }
void h3_ai2_burst_begin(long actor_index, real variant_origin_radius, real variant_error) { (void)actor_index; (void)variant_origin_radius; (void)variant_error; }
void h3_ai2_target_weight(long actor_index, long prop_index, long *weight, real *bonus) { (void)actor_index; (void)prop_index; (void)weight; (void)bonus; }
boolean h3_ai2_make_odsts(void) { return FALSE; }
boolean h3_ai2_task_status_numbering(void) { return FALSE; }
void h3_ai2_checkpoint(boolean restore) { (void)restore; }
void h3_ai2_update(void) {}
boolean h3_ai2_scripted(long actor_index) { (void)actor_index; return FALSE; }

#endif
