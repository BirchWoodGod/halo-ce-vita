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
#include "physics/collisions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef malloc
#undef free
#ifdef HALO_64BIT
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
#endif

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

/* (h3_ai.c, round 3) the actor's ramps for its weapon: normal, heroic, legendary - each start, end, seconds; FALSE none */
boolean h3_ai_fire_ramps_of(long actor_index, float const **ramps);

boolean h3_ai1_actor_task_flags(long actor_index, unsigned short *flags);
boolean h3_ai1_actor_area_point(long actor_index, real_point3d const *near, real_point3d *point);
boolean h3_campaign_point_of(long set, long point, float *position);
extern void h3_ai1_point_resolve(real_point3d const *point, short *cluster_index, long *surface_index);
struct a2_actor;
static boolean a3_patrol_target(struct a2_actor const *a, real_point3d *point);
static long a3_attention_pick(struct actor_datum const *actor);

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
	/* (round 3, h3-ai3: HALO_H3_AI_ROUND3=0 - none of these, and round 2's fixes off - is h3-ai2 exactly) */
	A3_MOVES,               /* audit H1/H2: a script's skipped move ends its thread */
	A3_SIGHT,               /* audit M1-M3, P-9: sight by character and state, friends' shots, search >= idle */
	A3_AIM,                 /* ACC-10/11: aim point, burst point in wu, per-round cone, the weapon's spread */
	A3_PATROL,              /* AIB-14b: patrol points and their scripts */
	A3_ASLEEP,              /* AIB-15: asleep by activity name */
	A3_EXIT,                /* AL-14, P-9: ai_vehicle_exit of one actor, ai_migrate */
	A3_SUPPRESS,            /* AL-15/P-9: a suppress-combat task holds fire until a shot is fired */
	A3_FORCE,               /* AIB-16: cs_force_combat_status active: 3 one update, then 2, released */
	A3_FILTERS,             /* AIB-17: race filters by the squad as a whole */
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
	int round, round3;
	int steps[NUMBER_OF_A2_STEPS];
	int log;
} a2 = { .round = -1 };

static void a2_switches(void)
{
	static char const *const names[NUMBER_OF_A2_STEPS] = { "HALO_H3_AI2_SCRIPTS", "HALO_H3_AI2_ALARM", "HALO_H3_AI2_PERCEPTION",
		"HALO_H3_AI2_ACCURACY", "HALO_H3_AI2_TARGETS", "HALO_H3_AI2_UNLOAD", "HALO_H3_AI2_TASK_STATUS", "HALO_H3_AI3_MOVES",
		"HALO_H3_AI3_SIGHT", "HALO_H3_AI3_AIM", "HALO_H3_AI3_PATROL", "HALO_H3_AI3_ASLEEP", "HALO_H3_AI3_EXIT", "HALO_H3_AI3_SUPPRESS",
		"HALO_H3_AI3_FORCE", "HALO_H3_AI3_FILTERS" };
	int k;

	if (a2.round >= 0)
		return;
	a2.round = !(getenv("HALO_H3_AI_ROUND2") && !atoi(getenv("HALO_H3_AI_ROUND2")));
	a2.round3 = a2.round && !(getenv("HALO_H3_AI_ROUND3") && !atoi(getenv("HALO_H3_AI_ROUND3")));
	for (k = 0; k < NUMBER_OF_A2_STEPS; k++)
		a2.steps[k] = (k < A3_MOVES ? a2.round : a2.round3) && !(getenv(names[k]) && !atoi(getenv(names[k])));
	a2.log = getenv("HALO_H3_AI2_LOG") ? atoi(getenv("HALO_H3_AI2_LOG")) : 0;
	platform_log("h3 ai3: round 3 %s: moves %d, sight %d, aim %d, patrol %d, asleep %d, exit %d, suppress %d, force %d, filters %d",
		a2.round3 ? "on" : "off (h3-ai2)", a2.steps[A3_MOVES], a2.steps[A3_SIGHT], a2.steps[A3_AIM], a2.steps[A3_PATROL], a2.steps[A3_ASLEEP],
		a2.steps[A3_EXIT], a2.steps[A3_SUPPRESS], a2.steps[A3_FORCE], a2.steps[A3_FILTERS]);
	platform_log("h3 ai2: round 2 %s: scripts %d, alarm %d, perception %d, accuracy %d, targets %d, unload %d, task status %d",
		a2.round ? "on" : "off (h3-ai1)", a2.steps[0], a2.steps[1], a2.steps[2], a2.steps[3], a2.steps[4], a2.steps[5], a2.steps[6]);
}

/* round 3 on (its fixes to round 2's steps: the audit's M4, M7, L1, L3, L4, L6, L8) */
static boolean a3_on(void)
{
	a2_switches();
	return a2.round3 != 0;
}

/* (h3_campaign.c) round 3's fixes on */
H2_ALIGN boolean h3_ai_round3_on(void)
{
	return a3_on();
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
	boolean heard_enemy;        /* (round 3, M2: the heard shot an enemy's) */
	long shot_heard_tick;       /* (round 3, AL-15: the last shot it heard - any side's -, 0 none) */
	boolean asleep_set;         /* (round 3, AIB-15) */
	short patrol_location;      /* (round 3, AIB-14b: its starting location's index in a2_locations, NONE none) */
	short patrol_point;
	long patrol_wait_until;     /* (0 walking to the point) */
	boolean patrol_done;
	boolean unloaded;           /* (round 3, AL-14: set down from a dropship) */
	long attention_unit;        /* (round 3, P-7: the enemy unit it looks at, NONE none, 0 not chosen yet) */
	real_point3d stuck_at;      /* (round 3, P-9: an ally's walk to its task's area that does not get there) */
	long stuck_since;
	long notice_unit;           /* (the enemy it is becoming aware of: its awareness kept across glimpses) */
	float notice;
	long notice_tick;
	real_point3d heard_at;
	/* (step 4) */
	long accuracy_target, accuracy_since, accuracy_seen;
};

static struct
{
	struct a2_actor actors[MAXIMUM_ACTORS];
	long last_tick;
	void const *scenario;
	/* (counts, the log) */
	long scripts_started, scripts_aborted, scripts_ended, task_scripts, statements_skipped, berserks, forced, moves_ended, suppressed, placed_asleep, patrol_arrivals, allies_placed;
	long alarms, alarmed, heard_search, heard_wake, footsteps;
	long last_logged;
} a2s;

static struct a2_actor a2_keep[MAXIMUM_ACTORS];
static long a2_keep_tick = NONE;

/* the fire team's and starting locations' command scripts (the level's make) */
enum { A3_PATROL_POINTS = 8, A3_ACTIVITY_NONE = 0, A3_ACTIVITY_ASLEEP, A3_ACTIVITY_PATROL };
static struct
{
	short squad;
	short script;
	float position[3];
	/* (round 3: AIB-15's activity - the location's name, else its fire team's -, AIB-14b's patrol points) */
	short activity;
	short point_set;
	short patrol_count;
	struct { short point; short script; float delay; } patrol[A3_PATROL_POINTS];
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
		a2s.actors[k].patrol_location = NONE;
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
		a->patrol_location = NONE;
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
	long count = 0, i, with = 0, scripts = h3_campaign_script_count(), asleep = 0, patrols = 0;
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
				/* (round 3, AIB-15 / AIB-14b, MEASURED fields: the activity name, a string id - the location's +0x70, else the
				fire team's +0x3C; patrol points - the location's +0x7C, else the fire team's +0x48, 0x38 each: point 0, delay
				4 (s), command script 0x34 -, of the location's point set +0x78) */
				{
					unsigned long cell = cells + 0x60UL * (unsigned long)c, block = 0;
					unsigned long activity = h3_cache_read32(cache, at + 0x70);
					char const *name;
					long point_count = 0, k2;

					if (!activity || !*h3_cache_string(cache, activity))
						activity = h3_cache_read32(cache, cell + 0x3C);
					name = activity ? h3_cache_string(cache, activity) : "";
					a2_locations[a2_location_count].activity = !strcmp(name, "asleep") || !strcmp(name, "sleep") ? A3_ACTIVITY_ASLEEP :
						!strcmp(name, "patrol") ? A3_ACTIVITY_PATROL : A3_ACTIVITY_NONE;
					a2_locations[a2_location_count].point_set = h3_cache_read16(cache, at + 0x78);
					a2_locations[a2_location_count].patrol_count = 0;
					if (!h3_cache_block(cache, at + 0x7C, 0x38, &point_count, &block) || point_count < 1)
					{
						point_count = 0;
						if (!h3_cache_block(cache, cell + 0x48, 0x38, &point_count, &block))
							point_count = 0;
					}
					for (k2 = 0; k2 < point_count && k2 < A3_PATROL_POINTS; k2++)
					{
						unsigned long pa = block + 0x38UL * (unsigned long)k2;
						short pscript = h3_cache_read16(cache, pa + 0x34);

						a2_locations[a2_location_count].patrol[k2].point = h3_cache_read16(cache, pa);
						a2_locations[a2_location_count].patrol[k2].delay = h3_cache_readf(cache, pa + 4);
						a2_locations[a2_location_count].patrol[k2].script = pscript >= 0 && pscript < scripts &&
							h3_campaign_script_type(pscript) == 4 ? pscript : (short)NONE;
						a2_locations[a2_location_count].patrol_count++;
					}
					asleep += a2_locations[a2_location_count].activity == A3_ACTIVITY_ASLEEP;
					patrols += a2_locations[a2_location_count].patrol_count > 0;
				}
				for (k = 0; k < 3; k++)
					a2_locations[a2_location_count].position[k] = h3_cache_readf(cache, at + 8 + 4 * (unsigned long)k);
				with += script != NONE;
				a2_location_count++;
			}
		}
	}
	platform_log("h3 ai2: %ld starting locations read, %ld with a command script (theirs or their fire team's); %ld asleep, %ld with patrol "
		"points", a2_location_count, with, asleep, patrols);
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

/* (round 3) a statement that moves its actor or its vehicle */
static boolean a2_is_move(char const *name)
{
	static char const *const starts[] = { "cs_go_", "cs_fly_", "cs_move_", "cs_jump", "cs_teleport", "cs_land", "cs_approach",
		"cs_custom_animation", "cs_follow", "cs_swarm", "cs_vehicle_speed", "cs_vehicle_boost", "cs_set_behavior", "ai_vehicle_enter",
		"cs_posture_set", "cs_action", "unit_enter_vehicle", "vehicle_load", "cs_crouch", "cs_walk", "cs_deploy" };
	unsigned long k;

	for (k = 0; k < NUMBEROF(starts); k++)
	{
		if (!strncmp(name, starts[k], strlen(starts[k])))
			return TRUE;
	}
	return FALSE;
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
			/* (round 3, AIB-16: status 3 in the next update - an asleep actor straight from 0 -, 2 (alert, no target, no
			search) the update after; the actor is its task's again. Here: woken, this engine's wary for one update, "been
			in combat" so that it reports 2 after) */
			if (h3_ai2_step(A3_FORCE) && value >= 2.0f)
			{
				if (actor->state.mode < A2_MODE_COMBAT)
					actor->state.mode = A2_MODE_COMBAT;
				actor_stimulus_suspicion(actor_index, A2_STATUS_WARY, 2);
				actor->state.been_in_combat = TRUE;
			}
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
	else if (h3_ai2_step(A3_MOVES) && a2_is_move(name))
	{
		/* (round 3, the audit's H1/H2: a move this thread cannot make - cs_go_to, cs_fly_to, ai_vehicle_enter, a custom
		animation ... - ends it here: the actor is released to its task and fights; no later wait holds it for good, no
		later set flags early what the move was for. INFERRED stand-in for running the moves) */
		a2s.moves_ended++;
		a2_cs_end(actor_index, "ends at a move it does not make", tick);
		return FALSE;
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
	if ((a->abort_damage || h3_ai2_step(A3_MOVES)) && vitality < a->vitality - 1e-4f)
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
	/* (round 3, spec P-7: attention - an awake actor with no target turns its look to the nearest enemy within ~25 wu, re-chosen
	every 3 updates; attention is not awareness: the sight rules still decide the notice, but with the look on him. The Ark's
	first contact (P-9) is such a notice: a woken Grunt 10.4 wu below an ODST at the bowl edge - outside a level look's cone,
	inside its look's) */
	if (h3_ai2_step(A3_SIGHT) && actor->target.target_prop_index == NONE && actor->state.mode != A2_MODE_ASLEEP && !actor->meta.swarm &&
		actor->input.vehicle_index == NONE && actor->orders.look.primary_priority < _primary_priority_aiming &&
		!(a->search_until != 0 && (long)game_time_get() < a->search_until) && actor->state.combat_status < A2_STATUS_INVESTIGATE)
	{
		if ((long)game_time_get() % 3 == 0 || a->attention_unit == 0)
			a->attention_unit = a3_attention_pick(actor);
		if (a->attention_unit != NONE && a->attention_unit != 0 && object_try_and_get(a->attention_unit))
		{
			real_point3d at;

			object_get_origin(a->attention_unit, &at);
			at.z += 0.6f;
			actor->orders.look.primary_priority = _primary_priority_aiming;
			actor->orders.look.primary_direction.type = _direction_specification_point;
			actor->orders.look.primary_direction.point = at;
		}
	}
	/* (round 3, AIB-14b: walking to its patrol point - not while a script holds it still) */
	if (a->patrol_location != NONE && !a->patrol_done && !a->patrol_wait_until && (!a->running || a->moving) && h3_ai2_step(A3_PATROL))
	{
		real_point3d point;
		short cluster;
		long surface;

		if (a3_patrol_target(a, &point))
		{
			extern boolean actor_move_to_point(long actor_index, real_point3d const *destination, long surface_index, long ignore_target_object_index);

			h3_ai1_point_resolve(&point, &cluster, &surface);
			actor_move_to_point(actor_index, &point, surface, NONE);
		}
	}
	/* (round 3, AL-15 / P-9: a task flagged "suppress combat" - every ally task at The Ark's bowl and on Sierra 117 - lets
	its actor see and attend enemies but not fire until a shot has been fired in the encounter: here, until it has heard
	any shot, its side's or the enemy's (INFERRED from the three measured fights)) */
	if (h3_ai2_step(A3_SUPPRESS) && !a->shot_heard_tick)
	{
		unsigned short flags;

		if (h3_ai1_actor_task_flags(actor_index, &flags) && (flags & 0x10))
		{
			actor->orders.combat.shoot_at_target = FALSE;
			actor->orders.combat.throw_grenade = FALSE;
			actor->orders.combat.bombard_target = FALSE;
			a2s.suppressed++;
		}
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
	if (a->force_status >= 2 && !h3_ai2_step(A3_FORCE) && actor->state.mode == A2_MODE_COMBAT && actor->state.combat_status < A2_STATUS_WARY)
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

/* P-2's idle rate (per update) at a distance and an angle off the look */
static float a2_idle_rate(float d, float angle)
{
	if (d <= 4.0f && angle <= 52.5f)
		return 1.0f / 30.0f;
	if (angle <= 25.0f && d < 14.0f)
	{
		float fa = angle <= 10.0f ? 1.0f : (float)pow((25.0f - angle) / 15.0f, 4.0);
		float fd = d <= 8.0f ? 1.0f : (float)pow((14.0f - d) / 6.0f, 1.34);

		return fa * fd / 29.0f;
	}
	return 0.0f;
}

/* (round 3, M3) P-4's measured range of a still target's notice for the character, each actor its own place in it */
static float a2_search_seconds_measured(struct actor_datum const *actor, long actor_index)
{
	char const *name = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "";
	float u = (a2_jitter(actor_index) - 0.6f) / 0.8f;

	if (strstr(name, "brute"))
		return 5.1f + 3.2f * u;
	if (strstr(name, "jackal"))
		return 3.6f + 5.5f * u;
	if (strstr(name, "grunt"))
		return 11.8f + 1.8f * u;
	return 6.0f + 4.0f * u;
}

/* the player's team (NONE) */
static short a2_player_team(void)
{
	long player = local_player_get_player_index(0);
	struct object_datum *unit;

	if (player == NONE || player_get(player)->unit_index == NONE || !(unit = object_try_and_get(player_get(player)->unit_index)))
		return NONE;
	return unit->object.owner_team_index;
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
	/* (round 3, the audit's L8: used up when it notices - a lost target is noticed again from the start) */
	if (a->notice >= 1.0f && a3_on())
	{
		*delta = 1.0f - prop->awareness + 0.001f;
		a->notice = 0.0f;
		return;
	}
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
	if (h3_ai2_step(A3_SIGHT))
	{
		/* (round 3, the audit's M1-M3, P-9) */
		char const *variant = actor->meta.variant_definition_index != NONE ? tag_get_name(actor->meta.variant_definition_index) : "";
		float scale = strstr(variant, "sniper") ? 1.5f : 1.0f;     /* (a sniper's sight block 45 wu, the others' 30: INFERRED) */
		float idle = a2_idle_rate(d / scale, angle);
		short player_team = a2_player_team();
		boolean ally = player_team != NONE && !game_team_is_enemy(actor->meta.team_index, player_team);
		boolean searching = knowledge_type == 2 || actor->state.combat_status >= A2_STATUS_INVESTIGATE ||
			actor->state.suspicion_combat_status >= A2_STATUS_INVESTIGATE;
		/* (enemies woken without a target - AIB-16's status 2 - notice "by ordinary sight" (AIB-16, P-9's 3310 notice): the
		idle rule; the alert sight is the allies' - INFERRED split of P-9's "allies and woken enemies") */
		boolean alert = ally;

		/* (in a vehicle or on a turret: the engine's own - the perception block for it was not measured) */
		if (actor->input.vehicle_index != NONE)
			return FALSE;
		if (searching)
		{
			float speed = (float)sqrt(prop->velocity.i * prop->velocity.i + prop->velocity.j * prop->velocity.j) * TICKS_PER_SECOND;
			float search;

			if (speed > 1.0f)
			{
				float f = d <= 10.0f ? 1.0f : d >= 25.0f ? 0.0f : (25.0f - d) / 15.0f;

				search = (1.0f / 9.0f) * f * f;
			}
			else
				search = d >= 30.0f ? 0.0f : 1.0f / (a2_search_seconds_measured(actor, actor_index) * TICKS_PER_SECOND);
			/* (M3: never slower than the idle sight - P-4: 1 s at 5 wu) */
			*delta = MAX(search, idle);
		}
		else if (alert)
		{
			/* (P-9: an alert actor - status 2-3: allies from their dropship on, woken enemies - sees an enemy in its view out to
			at least 43 wu within a few seconds: 2 s here, INFERRED; the engine's cone and its 30 wu sight block bound it) */
			*delta = MAX(idle, 1.0f / (2.0f * TICKS_PER_SECOND));
		}
		else
			*delta = idle;
	}
	/* P-4: searching */
	else if (knowledge_type == 2 || actor->state.combat_status >= A2_STATUS_WARY || actor->state.suspicion_combat_status >= A2_STATUS_WARY)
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
	if (h3_ai2_step(A3_SUPPRESS) && (a = a2_actor(actor_index)) != NULL)
		a->shot_heard_tick = tick;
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
			a->heard_enemy = prop->enemy;
		}
		else if (prop->enemy && !a->heard_enemy)
		{
			a->heard_at = prop->body_position;
			a->heard_enemy = TRUE;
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
		/* (round 3, the audit's M2: a friend's shot alerts - no search toward it, no stare at the friend) */
		if (!a->heard_enemy && h3_ai2_step(A3_SIGHT))
		{
			if (actor->state.combat_status < A2_STATUS_WARY)
				actor_stimulus_suspicion(iterator.datum_index, A2_STATUS_WARY, A2_WARY_TICKS);
			continue;
		}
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
	/* (round 3, the audit's M4: the character's own ramp for this weapon, as the disc gives it - Normal (Easy too), Heroic,
	Legendary) */
	if (a3_on())
	{
		float const *ramps;

		if (h3_ai_fire_ramps_of(actor_index, &ramps) && ramps[3 * (difficulty <= 1 ? 0 : difficulty - 1) + 2] > 0.0f)
			bounds = ramps + 3 * (difficulty <= 1 ? 0 : difficulty - 1);
	}
	if (actor->control.current_fire_target_type == 1 /* (_actor_fire_target_prop) */ && actor->control.current_fire_target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_try_and_get(actor->control.current_fire_target_prop_index);

		target = prop ? prop->unit_index : NONE;
	}
	else if (actor->target.target_prop_index != NONE)
		target = prop_get(actor->target.target_prop_index)->unit_index;
	/* (round 3, L3: a target gone NONE for under 1.5 s - the 8 <-> 6 flicker - keeps its time) */
	if (a3_on() && target == NONE && a->accuracy_target != NONE && tick - a->accuracy_seen <= 45 && tick >= a->accuracy_seen)
		target = a->accuracy_target;
	else if (target != NONE)
		a->accuracy_seen = tick;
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

/* (round 3) the held weapon's own spread (deg, its trigger's error bounds' middle; 0 none) and its projectile's guidance */
static float a3_weapon_spread(struct actor_datum const *actor, float *guided)
{
	struct unit_datum *unit = actor->meta.unit_index != NONE ? (struct unit_datum *)object_try_and_get(actor->meta.unit_index) : NULL;
	short slot = unit ? unit->unit.current_weapon_index : NONE;
	long weapon = unit && slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : NONE;
	struct weapon_definition const *definition;
	struct weapon_trigger_definition const *trigger;

	*guided = 0.0f;
	if (weapon == NONE || !object_try_and_get(weapon))
		return 0.0f;
	definition = (struct weapon_definition const *)tag_get('weap', object_get(weapon)->definition_index);
	if (!definition || definition->weapon.triggers.count < 1)
		return 0.0f;
	trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
	if (a2.log >= 1)
	{
		static long logged[8];
		long k;

		for (k = 0; k < 8 && logged[k] && logged[k] != object_get(weapon)->definition_index + 1; k++)
			;
		if (k < 8 && !logged[k])
		{
			logged[k] = object_get(weapon)->definition_index + 1;
			platform_log("h3 ai3: weapon %s: trigger flags %lx, error %.2f..%.2f deg, inner cone %.2f deg, projectiles a shot %d, control flags %lx",
				tag_get_name(object_get(weapon)->definition_index), (unsigned long)trigger->flags, trigger->projectile_error_angle_lower_bound * 57.29578f,
				trigger->projectile_error_angle_upper_bound * 57.29578f, trigger->projectile_error_inner_cone_angle * 57.29578f,
				(int)trigger->projectiles_per_shot, (unsigned long)((struct weapon_datum *)object_get(weapon))->weapon.control_flags);
		}
	}
	if (trigger->projectile.index != NONE)
	{
		struct projectile_definition const *projectile = (struct projectile_definition const *)tag_get('proj', trigger->projectile.index);

		*guided = projectile ? projectile->projectile.guided_angular_velocity : 0.0f;
	}
	return 0.5f * (trigger->projectile_error_angle_lower_bound + trigger->projectile_error_angle_upper_bound);
}

/* (round 3) spec h3/ai-accuracy.md ACC-10 (answers Q-AI2-2): the burst's point in world units at the target - the
pattern's origin radius at the accuracy, held to the maximum error angle at short range (INFERRED cap), walking the
return length over the burst (this engine's burst geometry is already this: radius and walk in world units, within the
origin / return angles of horizontal); each round's own turn inside a cone of the projectile error at the accuracy,
even over the cone's area - this engine draws a round's angle evenly in [0, e], whose per-axis spread matches an
even-area cone of half-angle c at e = 1.22 c (INFERRED equivalence) -; then the weapon's own spread (the spike rifle's)
added the same way. No difficulty factor on these (the accuracy's bounds carry the difficulty). Aim: the engine's
centre of mass (ACC-10a's body point ~0.45 wu up: not moved - its gap) */
static void a3_burst_aim(long actor_index, struct actor_datum *actor, float const *p0, float const *p1, real accuracy)
{
	float cone = a2_lerp(p0[13], p1[13], accuracy), maximum = a2_lerp(p0[15], p1[15], accuracy);
	float origin = a2_lerp(p0[3], p1[3], accuracy), back_low = a2_lerp(p0[5], p1[5], accuracy), back_high = a2_lerp(p0[6], p1[6], accuracy);
	float guided, spread = a3_weapon_spread(actor, &guided), error, magnitude, distance, back, ticks;
	real_vector3d *relative = &actor->control.burst_relative_position, *walk = &actor->control.burst_adjustment;
	unsigned long h = (unsigned long)actor_index * 2654435761UL + (unsigned long)game_time_get() * 40503UL;

	error = 1.2247f * (float)sqrt(cone * cone + spread * spread);
	/* (tests: HALO_H3_AI3_ERROR_X=x scales the drawn error - to see what the error does to the hits) */
	{
		static float x = -1.0f;

		if (x < 0.0f)
			x = getenv("HALO_H3_AI3_ERROR_X") ? (float)atof(getenv("HALO_H3_AI3_ERROR_X")) : 1.0f;
		error *= x;
	}
	actor->control.burst_error = error;
	distance = (float)sqrt(distance_squared3d(&actor->input.position.head_position, &actor->control.burst_initial_position));
	if (maximum > 1e-6f && distance > 0.1f && origin > distance * (float)tan(maximum))
		origin = distance * (float)tan(maximum);
	magnitude = (float)sqrt(relative->i * relative->i + relative->j * relative->j + relative->k * relative->k);
	if (magnitude > 1e-6f)
	{
		relative->i *= origin / magnitude;
		relative->j *= origin / magnitude;
		relative->k *= origin / magnitude;
	}
	back = back_low + (back_high - back_low) * (float)((h >> 16) & 0xFFFF) / 65535.0f;
	ticks = actor->control.fire_state_timer > 0 ? (float)actor->control.fire_state_timer : 1.0f;
	magnitude = (float)sqrt(walk->i * walk->i + walk->j * walk->j + walk->k * walk->k) * ticks;
	if (magnitude > 1e-6f)
	{
		walk->i *= back / magnitude;
		walk->j *= back / magnitude;
		walk->k *= back / magnitude;
	}
	/* (ACC-10a: the aim at the body point ~0.45 wu above the target's feet, not its centre of mass - the burst's offset
	carries the difference, so the engine's tracking toward the centre of mass keeps it. Feet: the lowest point of the
	unit's bounding sphere, INFERRED) */
	if (actor->control.current_fire_target_type == 1 /* (_actor_fire_target_prop) */ && actor->control.current_fire_target_prop_index != NONE)
	{
		struct prop_datum *prop = prop_try_and_get(actor->control.current_fire_target_prop_index);
		struct object_datum *target = prop && prop->unit_index != NONE ? object_try_and_get(prop->unit_index) : NULL;

		if (target && TEST_FLAG(_object_mask_unit, target->object.type) && target->object.parent_object_index == NONE)
		{
			float feet = target->object.bounding_sphere_center.z - target->object.bounding_sphere_radius;
			float drop = actor->control.burst_initial_position.z - (feet + 0.45f);

			if (drop > 0.0f && drop < 1.5f)
				relative->k -= drop;
			if (a2.log >= 2)
				platform_log("h3 ai3: aim: centre of mass %.2f, feet %.2f, origin %.2f", actor->control.burst_initial_position.z, feet,
					target->object.position.z);
		}
	}
	add_vectors3d(&actor->control.burst_initial_position, relative, &actor->control.burst_target);
	if (a2.log)
		platform_log("h3 ai3: burst %ld: actor %lx (%s) accuracy %.2f at %.1f wu: origin %.2f wu, walk %.2f wu, round cone %.2f deg, weapon %.2f deg, "
			"error drawn %.2f deg, its rounds' guidance %.2f deg/s", (long)game_time_get(), (unsigned long)actor_index, a2_short_name(actor), accuracy,
			distance, origin, back, cone * 57.29578f, spread * 57.29578f, error * 57.29578f, guided * 57.29578f);
}

/* (weapons.c, an AI's round made) round 3: whether the round flies without homing on its target. The traced rounds of
ACC-10/ACC-11 leave on their aim and miss a strafing player by the lead they lack; ours were all made guided at
0.5 rad/s (x0.5 against the player on Normal) - the plasma bolt and the spike alike - which put them on the player
whatever their aim error (the h3-ai2 finding: Brute hits 0.57-0.77 per round at 2-8 deg). INFERRED: the read
guidance field is not retail's (Q-AI3-1) */
H2_ALIGN boolean h3_ai3_round_unguided(long actor_index)
{
	return h3_ai2_step(A3_AIM) && actor_try_and_get(actor_index) != NULL;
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
	if (h3_ai2_step(A3_AIM))
	{
		a3_burst_aim(actor_index, actor, p0, p1, accuracy);
		return;
	}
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
	else if (prop->player && !(a3_on() && prop->preferred_target))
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

/* ---------- round 3: patrol points (AIB-14b)

An actor placed with patrol points walks them in order (again from the first after the last - INFERRED), waits each
point's delay there and runs its command script on arriving (The Ark: the Brute captain's point 20 runs
cs_b1_chieftain_point, which sets b_b1_wake and so releases the wait-and-wake camp). It stops patrolling for good once
alerted (a target, a suspicion, damage). The walk is the engine's move to the point (h3_ai2_actor_orders). */

static boolean a3_patrol_target(struct a2_actor const *a, real_point3d *point)
{
	float xyz[3];

	if (a->patrol_location == NONE || a->patrol_point < 0 || a->patrol_point >= a2_locations[a->patrol_location].patrol_count ||
		!h3_campaign_point_of(a2_locations[a->patrol_location].point_set, a2_locations[a->patrol_location].patrol[a->patrol_point].point, xyz))
	{
		return FALSE;
	}
	point->x = xyz[0];
	point->y = xyz[1];
	point->z = xyz[2];
	return TRUE;
}

static void a3_patrol_update(long actor_index, struct actor_datum *actor, struct a2_actor *a, long tick)
{
	real_point3d point, origin;
	float dx, dy;

	if (a2_alerted(actor) || actor->state.mode == A2_MODE_ASLEEP || !a3_patrol_target(a, &point))
	{
		a->patrol_done = TRUE;
		return;
	}
	if (a->patrol_wait_until)
	{
		if (tick >= a->patrol_wait_until)
		{
			a->patrol_wait_until = 0;
			a->patrol_point = (short)((a->patrol_point + 1) % a2_locations[a->patrol_location].patrol_count);
		}
		return;
	}
	object_get_origin(actor->meta.unit_index, &origin);
	dx = point.x - origin.x;
	dy = point.y - origin.y;
	if (dx * dx + dy * dy > 1.2f * 1.2f)
		return;
	/* arrived: the point's script, its delay */
	{
		short script = a2_locations[a->patrol_location].patrol[a->patrol_point].script;

		a->patrol_wait_until = tick + MAX(1L, (long)(a2_locations[a->patrol_location].patrol[a->patrol_point].delay * TICKS_PER_SECOND));
		a2s.patrol_arrivals++;
		if (script != NONE && !a->running)
			a2_cs_start(actor_index, script, a->squad, FALSE, tick);
		if (a2.log)
			platform_log("h3 ai3: patrol %ld: actor %lx (%s) at its point %d (%s)", tick, (unsigned long)actor_index, a2_short_name(actor),
				(int)a->patrol_point, script != NONE ? h3_campaign_script_name(script) : "no script");
	}
}

/* (h3_campaign_vehicles.inc, AL-14) an actor set down from a dropship */
H2_ALIGN void h3_ai3_mark_unloaded(long actor_index)
{
	struct a2_actor *a = actor_try_and_get(actor_index) ? a2_actor(actor_index) : NULL;

	if (a)
		a->unloaded = TRUE;
}

/* (round 3, P-7) the nearest living enemy unit within 25 wu of an actor (players and actors), NONE none */
static long a3_attention_pick(struct actor_datum const *actor)
{
	struct data_iterator iterator;
	struct actor_datum *other;
	real_point3d origin, at;
	float best = 25.0f * 25.0f;
	long result = NONE, player = local_player_get_player_index(0);

	if (actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
		return NONE;
	object_get_origin(actor->meta.unit_index, &origin);
	if (player != NONE && player_get(player)->unit_index != NONE && object_try_and_get(player_get(player)->unit_index))
	{
		struct object_datum *unit = object_get(player_get(player)->unit_index);

		if (game_team_is_enemy(actor->meta.team_index, unit->object.owner_team_index) && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		{
			object_get_origin(player_get(player)->unit_index, &at);
			if (distance_squared3d(&origin, &at) < best)
			{
				best = distance_squared3d(&origin, &at);
				result = player_get(player)->unit_index;
			}
		}
	}
	data_iterator_new(&iterator, actor_data);
	while ((other = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = other->meta.unit_index != NONE ? object_try_and_get(other->meta.unit_index) : NULL;

		if (!unit || other == actor || other->meta.swarm || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			!game_team_is_enemy(actor->meta.team_index, other->meta.team_index))
			continue;
		object_get_origin(other->meta.unit_index, &at);
		if (distance_squared3d(&origin, &at) < best)
		{
			best = distance_squared3d(&origin, &at);
			result = other->meta.unit_index;
		}
	}
	return result;
}

/* (round 3, P-9 / AL-15: The Ark's LZ ODSTs walk with their tasks to the bowl edge by ~2100. Ours are sent there but
their walk does not get there (the engine's path from the landing zone); an ally of the player's side, with no enemy
known, that has stayed within 2 wu of one spot for 20 s while 8 wu or more from its task's nearest area is put at that
area's centre (on the ground under it) - INFERRED stand-in for the walk; only actors set down from a dropship by
ai_vehicle_exit (AL-14) or moved to another objective by ai_migrate (The Ark: into obj_b1_allies), not every ally) */
static void a3_ally_place(long actor_index, struct actor_datum *actor, struct a2_actor *a, long tick)
{
	short team = a2_player_team();
	real_point3d origin, area, player_at;
	long player = local_player_get_player_index(0);
	float dx, dy, dz;

	if (!a->unloaded || team == NONE || game_team_is_enemy(actor->meta.team_index, team) || actor->target.target_prop_index != NONE ||
		actor->input.vehicle_index != NONE || actor->meta.unit_index == NONE || object_get(actor->meta.unit_index)->object.parent_object_index != NONE)
	{
		a->stuck_since = 0;
		return;
	}
	object_get_origin(actor->meta.unit_index, &origin);
	if (!h3_ai1_actor_area_point(actor_index, &origin, &area))
	{
		a->stuck_since = 0;
		return;
	}
	dx = area.x - origin.x;
	dy = area.y - origin.y;
	dz = area.z - origin.z;
	if (dx * dx + dy * dy + dz * dz < 8.0f * 8.0f)
	{
		a->stuck_since = 0;
		return;
	}
	if (!a->stuck_since || distance_squared3d(&origin, &a->stuck_at) > 2.0f * 2.0f)
	{
		a->stuck_since = tick;
		a->stuck_at = origin;
		return;
	}
	if (tick - a->stuck_since < 20 * TICKS_PER_SECOND || player == NONE || player_get(player)->unit_index == NONE)
		return;
	object_get_origin(player_get(player)->unit_index, &player_at);
	{
		struct collision_result collision;
		real_point3d start = area;
		real_vector3d down = { 0.0f, 0.0f, -6.0f };

		start.z += 1.0f;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &start, &down, NONE, &collision))
		{
			area = collision.point;
			area.z += 0.2f;
		}
	}
	object_set_position(actor->meta.unit_index, &area, NULL, NULL);
	a->stuck_since = 0;
	a2s.allies_placed++;
	platform_log("h3 ai3: tick %ld: ally %lx (%s) put in its task's area at %.1f %.1f %.1f (its walk from %.1f %.1f %.1f did not get there)", tick,
		(unsigned long)actor_index, a2_short_name(actor), area.x, area.y, area.z, origin.x, origin.y, origin.z);
	(void)player_at;
}

/* (tests, round 3) HALO_H3_AI3_HIT_WIDTH=TICK: at that tick, rays from 10 wu in front of the player (along -x then +y, level)
at heights 0.45, 0.9 and 1.4 above his feet, offset sideways 0..0.8 wu in 0.02 steps: which hit his unit - the width a round
(collision radius 0) can hit him at. Logged; changes nothing */
static void a3_hit_width_probe(long tick)
{
	static long when = -2;
	long player = local_player_get_player_index(0), unit;
	struct object_datum *object;
	float heights[3] = { 0.45f, 0.9f, 1.4f };
	long h, dir;

	if (when == -2)
		when = getenv("HALO_H3_AI3_HIT_WIDTH") ? atol(getenv("HALO_H3_AI3_HIT_WIDTH")) : -1;
	if (when < 0 || tick != when || player == NONE || (unit = player_get(player)->unit_index) == NONE || !(object = object_try_and_get(unit)))
		return;
	for (dir = 0; dir < 2; dir++)
	{
		for (h = 0; h < 3; h++)
		{
			char row[64];
			float feet = object->object.bounding_sphere_center.z - object->object.bounding_sphere_radius, first = -1.0f, last = -1.0f, off;
			int k = 0;

			for (off = -0.8f; off <= 0.801f && k < 63; off += 0.02f)
			{
				struct collision_result collision;
				real_point3d start;
				real_vector3d along;
				boolean hit;

				start = object->object.bounding_sphere_center;
				start.z = feet + heights[h];
				if (dir == 0)
				{
					start.x -= 10.0f;
					start.y += off;
					along.i = 20.0f, along.j = 0.0f, along.k = 0.0f;
				}
				else
				{
					start.y -= 10.0f;
					start.x += off;
					along.i = 0.0f, along.j = 20.0f, along.k = 0.0f;
				}
				hit = collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
					FLAG(_collision_test_objects_bipeds_bit), &start, &along, NONE, &collision) && collision.object_index == unit;
				if (hit)
				{
					if (first < -0.9f)
						first = off;
					last = off;
				}
				if ((k & 3) == 0)
					row[k / 4] = hit ? '#' : '.';
				k++;
			}
			row[MIN(k / 4 + 1, 63)] = 0;
			platform_log("h3 ai3: hit width %s at %.2f wu above the feet: hit from %.2f to %.2f wu sideways (%.2f wide) %s",
				dir == 0 ? "along x" : "along y", heights[h], first, last, first > -0.9f ? last - first + 0.02f : 0.0f, row);
		}
	}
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
				/* (round 3, AIB-15: placed "asleep"/"sleep" - asleep from its first update) */
				if (best != NONE && a2_locations[best].activity == A3_ACTIVITY_ASLEEP && h3_ai2_step(A3_ASLEEP) && !a2_alerted(actor))
				{
					actor->state.mode = A2_MODE_ASLEEP;
					a2s.placed_asleep++;
				}
				/* (round 3, AIB-14b: its patrol points) */
				a->patrol_location = best != NONE && a2_locations[best].patrol_count > 0 && h3_ai2_step(A3_PATROL) ? (short)best : (short)NONE;
				a->patrol_point = 0;
				a->patrol_wait_until = 0;
				a->squad = squad;
			}
			if (a->running)
				a2_cs_update(iterator.datum_index, actor, a, tick);
			if (a->patrol_location != NONE && !a->patrol_done)
				a3_patrol_update(iterator.datum_index, actor, a, tick);
			if (h3_ai2_step(A3_EXIT) && tick % 30 == 0)
				a3_ally_place(iterator.datum_index, actor, a, tick);
			/* (round 3, P-9 / AL-15: the LZ ODSTs sit at status 3 - alert, no target - from the dropship on: this engine's wary
			suspicion, renewed; only the actors set down or migrated by the scripts (INFERRED scope)) */
			if (a->unloaded && h3_ai2_step(A3_SIGHT) && tick % 30 == 0 && actor->target.target_prop_index == NONE &&
				actor->state.combat_status < A2_STATUS_WARY)
			{
				if (actor->state.mode < A2_MODE_COMBAT)
					actor->state.mode = A2_MODE_COMBAT;
				actor_stimulus_suspicion(iterator.datum_index, A2_STATUS_WARY, 60);
			}
		}
	}
	a3_hit_width_probe(tick);
	if (h3_ai2_step(A2_PERCEPTION))
		a2_hearing_update(tick);
	if (h3_ai2_step(A2_ALARM))
		a2_alarm_update(tick);
	if (tick - a2s.last_logged >= 1800 || tick < a2s.last_logged)
	{
		a2s.last_logged = tick;
		platform_log("h3 ai3: %ld threads ended at a move, %ld updates held by suppress combat, %ld placed asleep, %ld patrol point arrivals",
			a2s.moves_ended, a2s.suppressed, a2s.placed_asleep, a2s.patrol_arrivals);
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
boolean h3_ai3_round_unguided(long actor_index) { (void)actor_index; return FALSE; }
void h3_ai3_mark_unloaded(long actor_index) { (void)actor_index; }
boolean h3_ai_round3_on(void) { return FALSE; }
boolean h3_ai2_scripted(long actor_index) { (void)actor_index; return FALSE; }

#endif
