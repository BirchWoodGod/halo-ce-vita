/*
H3_SPEC_WEAPONS.C

port: Halo 3's player weapon and damage rules, as measured on the original
game and read from its weapon and character data (one function a rule),
written clean-room; the aim assist's magnetism that waits for the zoom is
from Aaron Summers' Halo 3 decomp (f0728e3), cited where it is.
On a Halo 3 level only (h3_spec_rules:
HALO_H3_SPEC_RULES=0 turns every rule here off too); each rule group has
its own switch, HALO_H3_SPEC_<GROUP>=0 off / =1 on, its default below.

- RELEASE: the assault rifle's round that falls due in the update
  the trigger is first seen released still fires, when the trigger was
  down in every update since the last round (12-update hold = 5 assault
  rifle rounds, 45 = 16; taps every 2 updates stay at every 4) -
  the assault rifle's alone, the only weapon this was measured on;
- PELLETS: the shotgun fires pellets, each its own hit (and
  always with the shotgun's falloff below, whatever FALLOFF);
- FALLOFF: a round does its full damage at any distance up to
  its projectile's maximum range (the engine already stops it there),
  whoever holds the weapon (the AI's spike and bolt: a
  Brute's spike 6.975 = 9 x 0.775 every one of 140+ hits); the shotgun's
  pellets fall off on a line fitted to measurements (below), the
  mauler over its data's 2.5..5 by the distance the round flew;
- PRESS: a new press of an automatic weapon fires 3 updates
  after the last round, or the weapon's own top rate's interval where that
  is longer (taps every 2 -> every 4; inferred);
- LASER: the Spartan laser's charge let go 76
  updates after the charge began; a release before then fires nothing; its
  beam does 57 points to a Spartan in each of three consecutive updates;
- SHELLS: the shotgun's shells go in at 26, then every 16;
- SEMI: see h3_spec_rules.c (the semi-automatic intervals);
- DAMAGE_TABLE: the damage table on Halo 3 characters' bodies.

HALO_H3_SPEC_LOG=1: every round (its weapon, tick, magazine, projectiles) and
every hit on a biped (its damage effect, material, shield and body before
and after, in points) logged - for probing these rules.
*/

#include "cseries.h"

#include "cache/cache_files.h"

#include "game/game.h"
#include "items/projectiles.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "objects/damage_resistances.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "physics/collision_model_definitions.h"
#include "units/biped_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "h3_spec_rules.h"
#include "game/aim_assist.h"
#include "h2_make_state.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "made_bind.h"

void platform_log(char const *format, ...);
extern unsigned long halo_map_generation;

/* ---------- switches */

enum
{
	_sw_release,
	_sw_pellets,
	_sw_falloff,
	_sw_semi,
	_sw_table,
	_sw_press,
	_sw_laser,
	_sw_shells,
	NUMBER_OF_SW
};

static struct
{
	char const *name;
	int on_by_default;
} const sw_names[NUMBER_OF_SW] =
{
	{ "HALO_H3_SPEC_RELEASE", 1 },
	{ "HALO_H3_SPEC_PELLETS", 1 },
	{ "HALO_H3_SPEC_FALLOFF", 1 },
	{ "HALO_H3_SPEC_SEMI", 1 },
	/* (Was off for a time: a class check on 040_voi
	found the Hunter's back (skin, soft_organic_flesh_hunter) given armor class 4, not 13;
	its armour is 12, right. Now the class is the material's specific armor
	first (h3_weapons.c h3w_material_armor_class_armors) - the back 13; ON again) */
	{ "HALO_H3_SPEC_DAMAGE_TABLE", 1 },
	{ "HALO_H3_SPEC_PRESS", 1 },
	{ "HALO_H3_SPEC_LASER", 1 },
	{ "HALO_H3_SPEC_SHELLS", 1 },
};

static boolean sw_on(int which)
{
	static int value[NUMBER_OF_SW] = { -1, -1, -1, -1, -1, -1, -1, -1 };

	if (value[which] < 0)
	{
		char const *v = getenv(sw_names[which].name);

		value[which] = v ? atoi(v) != 0 : sw_names[which].on_by_default;
		platform_log("h3 spec weapons: %s %s", sw_names[which].name, value[which] ? "on" : "off");
	}
	return value[which] && h3_spec_rules();
}

boolean h3_spec_weapons_semi(void)
{
	return sw_on(_sw_semi);
}

boolean h3_spec_weapons_damage_table(void)
{
	return sw_on(_sw_table);
}

static int sw_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	return log;
}

static char const *sw_short(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "(none)";
}

/* ---------- each weapon's trigger and rounds (players' weapons) */

#define SW_MAXIMUM_WEAPONS 32

static struct
{
	long weapon[SW_MAXIMUM_WEAPONS];
	long down_since[SW_MAXIMUM_WEAPONS];    /* first update of the trigger's current hold, NONE up */
	long shell_due[SW_MAXIMUM_WEAPONS];     /* the update its shell timer set last runs out, NONE none */
	long discharged[SW_MAXIMUM_WEAPONS];    /* the hold whose charge was let go (its down_since), NONE none */
	long last_down[SW_MAXIMUM_WEAPONS];     /* the last update it was seen down */
	long last_round[SW_MAXIMUM_WEAPONS];    /* the update of its last round */
	long next_round_set[SW_MAXIMUM_WEAPONS]; /* the round (its update) the trigger was down in the update after, NONE none */
	long charge_since[SW_MAXIMUM_WEAPONS];  /* the update its trigger's charge began, NONE not charging */
	long next;
	unsigned long generation;
	unsigned long epoch;
	long last_tick;
} sw_weapons;

static void sw_laser_forget(void);

static void sw_weapons_validate(void)
{
	long now = (long)game_time_get();

	/* (a new level, time going back, or
	any game state load: a revert or a core load) */
	if (sw_weapons.generation != halo_map_generation || now < sw_weapons.last_tick || sw_weapons.epoch != h3_spec_load_epoch())
	{
		memset(sw_weapons.weapon, 0, sizeof(sw_weapons.weapon));
		sw_weapons.generation = halo_map_generation;
		sw_weapons.epoch = h3_spec_load_epoch();
		sw_laser_forget();
	}
	sw_weapons.last_tick = now;
}

static long sw_weapon_find(long weapon_index, boolean create)
{
	long i;

	sw_weapons_validate();
	for (i = 0; i < SW_MAXIMUM_WEAPONS; i++)
	{
		if (sw_weapons.weapon[i] == weapon_index)
			return i;
	}
	if (!create)
		return NONE;
	i = sw_weapons.next++ % SW_MAXIMUM_WEAPONS;
	sw_weapons.weapon[i] = weapon_index;
	sw_weapons.down_since[i] = NONE;
	sw_weapons.last_down[i] = NONE;
	sw_weapons.last_round[i] = NONE;
	sw_weapons.next_round_set[i] = NONE;
	sw_weapons.discharged[i] = NONE;
	sw_weapons.shell_due[i] = NONE;
	sw_weapons.charge_since[i] = NONE;
	return i;
}

/* a Halo 3 weapon (made by h3_weapons.c) a player's unit holds */
static boolean sw_player_h3_weapon(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	struct unit_datum *unit;
	char const *name;

	if (!weapon || weapon->object.parent_object_index == NONE ||
		!(name = tag_get_name(weapon->definition_index)) || strncmp(name, "h2\\weapons\\h3_", 14) ||
		!(unit = (struct unit_datum *)object_try_and_get(weapon->object.parent_object_index)) ||
		!TEST_FLAG(_object_mask_unit, unit->object.type))
	{
		return FALSE;
	}
	return unit->unit.player_index != NONE;
}

/* whether the weapon is the Halo 3 weapon h2\weapons\h3_<NAME> */
static boolean sw_weapon_is(long weapon_index, char const *h3_name)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;

	return name && !strncmp(name, "h2\\weapons\\", 11) && !strcmp(name + 11, h3_name);
}

/* (weapons.c, each update, before a trigger's state is run) the trigger's
state this update, for the release rule below */
void h3_spec_weapon_trigger_note(long weapon_index, short trigger_index, boolean down)
{
	long i, now;

	if (trigger_index != 0 || !(sw_on(_sw_release) || sw_on(_sw_press) || sw_on(_sw_laser)) || !sw_player_h3_weapon(weapon_index))
		return;
	now = (long)game_time_get();
	i = sw_weapon_find(weapon_index, down);
	if (i == NONE)
		return;
	if (down)
	{
		if (sw_weapons.down_since[i] == NONE || sw_weapons.last_down[i] != now - 1)
		{
			if (sw_weapons.last_down[i] != now)
				sw_weapons.down_since[i] = now;
		}
		sw_weapons.last_down[i] = now;
		/* (the trigger down in the update after a round: the next round is set - h3_spec_weapon_release_round) */
		if (sw_weapons.last_round[i] != NONE && sw_weapons.last_round[i] == now - 1)
			sw_weapons.next_round_set[i] = sw_weapons.last_round[i];
		/* (a semi-automatic weapon's early press kept - h3_spec_rules.c) */
		if (sw_weapons.last_round[i] != NONE && sw_weapons.down_since[i] != NONE && sw_weapons.down_since[i] > sw_weapons.last_round[i])
		{
			void h3_spec_semi_press(long weapon_index);

			h3_spec_semi_press(weapon_index);
		}
	}
}

/* (the longest wait for a round that was set: the slowest of these weapons fires every 5 updates) */
enum { SW_NEXT_ROUND_UPDATES = 6 };

static boolean sw_next_round_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_NEXT_ROUND");

		on = !(setting && *setting && !atoi(setting));
	}
	return on;
}

/* whether the weapon's next round is set (the trigger was down in the update after its last round) and still to come */
static boolean sw_next_round_pending(long weapon_index, long i, long now)
{
	return i != NONE && sw_weapons.last_round[i] != NONE && sw_weapons.next_round_set[i] == sw_weapons.last_round[i] &&
		now > sw_weapons.last_round[i] && now - sw_weapons.last_round[i] <= SW_NEXT_ROUND_UPDATES && sw_next_round_on() &&
		(sw_weapon_is(weapon_index, "h3_assault_rifle") || sw_weapon_is(weapon_index, "h3_smg") || sw_weapon_is(weapon_index, "h3_spike_rifle") ||
			sw_weapon_is(weapon_index, "h3_needler") || sw_weapon_is(weapon_index, "h3_plasma_rifle"));
}

/* (weapons.c, each update, the trigger's rate of fire rising or falling) TRUE: the rate rises as with the trigger
down - a round that is set comes when a held trigger's would (the needler's second 4 updates after its first, not 5) */
boolean h3_spec_weapon_next_round_set(long weapon_index, short trigger_index)
{
	long i;

	if (trigger_index != 0 || !sw_on(_sw_release) || !sw_player_h3_weapon(weapon_index))
		return FALSE;
	i = sw_weapon_find(weapon_index, FALSE);
	return sw_next_round_pending(weapon_index, i, (long)game_time_get());
}

/* Measured on the original game: "an automatic hold of N updates fires
floor(N / 3) + 1 assault-rifle rounds: the first in the update the trigger
is first down, then every 3 updates, the last one possibly in the release
update". The round due in the first update the trigger is seen up fires if
the trigger was down in every update from the last round's to the one
before (taps every 2 updates break the hold between rounds: their every 4
stays). Automatic (not latched) triggers of a player's Halo 3 weapon only.
(the assault rifle's alone - the measurement
counts "assault-rifle rounds" and no other weapon's release was measured;
giving it to every automatic weapon made the needler's 45-update hold 15
rounds instead of the engine's 14.) TRUE: treat the trigger as down this
update */
boolean h3_spec_weapon_release_round(long weapon_index, short trigger_index, boolean latched)
{
	long i, now;

	/* (a semi-automatic weapon's kept early press - h3_spec_rules.c) */
	{
		boolean h3_spec_semi_kept_press(long weapon_index);

		if (trigger_index == 0 && h3_spec_semi_kept_press(weapon_index))
			return TRUE;
	}

	if (trigger_index != 0 || latched || !sw_on(_sw_release) || !sw_player_h3_weapon(weapon_index))
		return FALSE;
	now = (long)game_time_get();
	i = sw_weapon_find(weapon_index, FALSE);
	/* Halo 3's automatic weapons decide their next round in the update after a round: with the trigger down then, the
	next round fires when it falls due whether or not the trigger is still down. Measured on the original, rounds by
	the updates the trigger was held: assault rifle (a round every 3) 1: 1, 2 to 4: 2, 5 to 7: 3, 8: 4; SMG (every 2)
	1: 1, 2 and 3: 2, 4 and 5: 3, 6: 4; spike rifle and needler (every 4) 1: 1, 2 to 5: 2, 6: 3; plasma rifle (5 at the
	start) 1: 1, 2 to 6: 2. A 1-update press 2 updates after an assault rifle round fires nothing.
	HALO_H3_NEXT_ROUND=0: the rule before */
	if (sw_next_round_pending(weapon_index, i, now))
		return TRUE;
	if (h3_spec_round9() && !sw_weapon_is(weapon_index, "h3_assault_rifle"))
		return FALSE;
	/* (below: the rule before, the assault rifle's alone) */
	if (i == NONE || sw_weapons.last_down[i] != now - 1 || sw_weapons.last_round[i] == NONE ||
		sw_weapons.down_since[i] == NONE || sw_weapons.down_since[i] > sw_weapons.last_round[i])
	{
		return FALSE;
	}
	return TRUE;
}

/* Measured on the original game, the range table's "taps
every 2" column: tapped every 2nd update, every automatic weapon fires every
4 updates - the SMG (2 updates held), the needler and plasma rifle (4, 5 at
the start of a hold), the spike rifle, the turrets (6 at the start) alike.
A new press (the trigger let go since the last round) fires once 3 updates
have passed since the last round, whatever the weapon's rate (3 or 4: on the
2-update grid both give 4; 3 = the assault rifle's own interval - inferred);
a hold keeps the weapon's own rate and spin-up (the engine's).
(the 3 is not measured; with 3
alone a tap every third update fired the spike rifle at 10 a second, faster
than its hold's 7.5 - the weapon's top rate - which no measured row shows.
Now: 3, or the update count of the weapon's top rate rounded up
where that is longer - spike rifle and plasma rifle 4, the others 3: every
measured row is kept (taps every 2 -> every 4, the turrets' and needler's
taps beating their spin-up), and a tap never fires faster than the weapon's
top rate. Inferred, not yet confirmed: taps every 3.) -1: no
rule (the engine's answer), else whether the trigger may fire */
static long sw_press_wait(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	struct weapon_definition *definition = weapon ? (struct weapon_definition *)tag_get('weap', weapon->definition_index) : NULL;
	struct weapon_trigger_definition *trigger;
	real rate;
	long wait = 3;

	/* (measured on the original game: "a new press fires as soon as 3 updates have passed since the last
	round, whatever the weapon's held rate" - measured; the spike rifle tapped every 3 fires every 3. The earlier
	inference max(3, top-rate interval) is gone; HALO_H3_SPEC_PRESS_TOP_RATE=1 brings it back) */
	if (!(HALO_ENV_TICK("HALO_H3_SPEC_PRESS_TOP_RATE") && atoi(HALO_ENV_TICK("HALO_H3_SPEC_PRESS_TOP_RATE"))))
		return wait;
	if (!h3_spec_round9() || !definition || definition->weapon.triggers.count < 1)
		return wait;
	trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
	rate = MAX(trigger->initial_rate_of_fire, trigger->final_rate_of_fire);
	if (rate > 0.0f)
	{
		long top = (long)ceilf(30.0f / rate - 0.001f);

		wait = MAX(wait, top);
	}
	{
		static long logged = NONE;

		if (sw_log() && logged != weapon->definition_index)
		{
			logged = weapon->definition_index;
			platform_log("h3 spec: press %s: rate %.2f..%.2f a second: a new press waits %ld", sw_short(weapon->definition_index),
				trigger->initial_rate_of_fire, trigger->final_rate_of_fire, wait);
		}
	}
	return wait;
}

int h3_spec_weapon_press_rule(long weapon_index, short trigger_index, boolean latched)
{
	long i, now, wait;

	if (trigger_index != 0 || latched || !sw_on(_sw_press) || !sw_player_h3_weapon(weapon_index))
		return -1;
	now = (long)game_time_get();
	i = sw_weapon_find(weapon_index, FALSE);
	if (i == NONE || sw_weapons.last_round[i] == NONE || now < sw_weapons.last_round[i] || sw_weapons.last_down[i] != now ||
		sw_weapons.down_since[i] == NONE || sw_weapons.down_since[i] <= sw_weapons.last_round[i])
	{
		return -1;
	}
	wait = sw_press_wait(weapon_index);
	if (sw_log() && now - sw_weapons.last_round[i] == wait)
		platform_log("h3 spec: press %s: a new press fires %ld updates after the last round", sw_short(object_get(weapon_index)->definition_index), wait);
	return now - sw_weapons.last_round[i] >= wait;
}

/* Measured on the original game: "Spartan laser charge = the trigger's
charging time + 1 update: data 2.5 s (75 updates); the beam leaves 76
updates after the trigger goes down" (76 measured, held). This engine's
made laser fires on the release (its charge's overcharged action is not
run); here the charge is let go - the trigger seen up - 76 updates after the
charge began, once a hold: held on, the trigger stays up for this engine
until it is let go. (Counted from
the update the trigger's charge began - the update this engine's trigger
went to charging, one before it is first seen charging here -, not from the
press: a trigger held through a switch to the laser charges from the
weapon's ready, as measured: "the charge starts when the weapon is ready";
for a press on a ready laser the two are the same update, the measured 76.)
TRUE: the trigger up this update */
boolean h3_spec_weapon_discharge(long weapon_index, short trigger_index, boolean down, boolean charging)
{
	long i, now;

	if (trigger_index != 0 || !sw_on(_sw_laser) || !sw_player_h3_weapon(weapon_index) || !sw_weapon_is(weapon_index, "h3_spartan_laser") ||
		(i = sw_weapon_find(weapon_index, charging && h3_spec_round9())) == NONE)
	{
		return FALSE;
	}
	now = (long)game_time_get();
	if (!charging)
		sw_weapons.charge_since[i] = NONE;
	else if (sw_weapons.charge_since[i] == NONE)
	{
		sw_weapons.charge_since[i] = now - 1;
		if (sw_log())
			platform_log("h3 spec: laser charge began at %ld (trigger down from %ld)", now - 1, sw_weapons.down_since[i]);
	}
	if (!down || sw_weapons.down_since[i] == NONE)
		return FALSE;
	if (sw_weapons.discharged[i] == sw_weapons.down_since[i])
		return TRUE;
	/* (HALO_H3_SPEC_ROUND9=0: the older rule, from the first update of the hold) */
	if (!h3_spec_round9() && charging && now - sw_weapons.down_since[i] >= 76)
	{
		sw_weapons.discharged[i] = sw_weapons.down_since[i];
		return TRUE;
	}
	if (h3_spec_round9() && charging && sw_weapons.charge_since[i] != NONE && now - sw_weapons.charge_since[i] >= 76)
	{
		sw_weapons.discharged[i] = sw_weapons.down_since[i];
		if (sw_log())
			platform_log("h3 spec: laser let go at %ld (charge from %ld, held from %ld)", now, sw_weapons.charge_since[i], sw_weapons.down_since[i]);
		return TRUE;
	}
	return FALSE;
}

/* (this engine's made laser fired on a short tap; the original game does not)
Measured on the original game: the laser's beam
needs the whole charge - a release before it fires nothing. weapons.c, a
charging (or this engine's charged: the stand-in trigger's own charge is
shorter than the 76) trigger let go before the 76 updates from the charge's
start: TRUE = it goes idle (nothing fired, no battery used), not this
engine's first-trigger shot of the plasma pistol's kind (the laser's first
barrel, its aiming tracer, fires no projectile but took 0.04 battery a tap)
nor its charged shot (a first probe: a 30-update hold fired the
beam on the release); h3_spec_weapon_discharge's own let-go at 76 fires */
boolean h3_spec_weapon_charge_only(long weapon_index)
{
	long i, now = (long)game_time_get();

	if (!sw_on(_sw_laser) || !h3_spec_round9() || !sw_player_h3_weapon(weapon_index) || !sw_weapon_is(weapon_index, "h3_spartan_laser"))
		return FALSE;
	i = sw_weapon_find(weapon_index, FALSE);
	if (i != NONE && sw_weapons.charge_since[i] != NONE && now - sw_weapons.charge_since[i] >= 76)
		return FALSE;
	if (sw_log())
		platform_log("h3 spec: laser let go at %ld before its charge (from %ld): nothing fired", now,
			i != NONE ? sw_weapons.charge_since[i] : NONE);
	return TRUE;
}

/* ---------- the laser's beam, as measured on the original game: "57 per tick
of beam, the beam hits on consecutive ticks (shield 57, then 13+44, then the
rest: kills in 3 ticks)" (the made
beam did about 9.5 once - its detonation, spartan_laser_beam, 20 points of
the laser group over 0..0.6 wu, x0.5 on the Spartan). Here every object the
beam's detonation reaches takes the damage of 114 points of the laser group
(57 on the Spartan's x0.5 - the damage table's laser row; 114 an update on every
vehicle, measured; a Brute 114, a Hunter's
armour 57, inferred), and the same in each of the next four
updates (measured: "a Spartan laser shot is 5 consecutive updates of beam
damage, whatever the hold"). Near the beam's end, not on it: see below */

#define SW_LASER_POINTS 114.0f   /* (the effect's raw points an update: 57 / 0.5) */
#define SW_LASER_UPDATES 5   /* (measured: 5 consecutive beam updates a shot) */
#define SW_LASER_MAXIMUM 16   /* (was 8, too few) */

static struct
{
	long object_index;
	long next_tick;
	short left;
	struct damage_data damage;
} sw_laser[SW_LASER_MAXIMUM];

static void sw_laser_forget(void)
{
	long k;

	for (k = 0; k < SW_LASER_MAXIMUM; k++)
		sw_laser[k].left = 0;
}

static boolean sw_laser_effect(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	return name && !strncmp(name, "h2\\weapons\\h3_spartan_laser", strlen("h2\\weapons\\h3_spartan_laser")) && strstr(name, "detonation");
}

/* the object a Halo 3 laser's beam struck, and the update (NONE none):
projectiles.c's line test, as the beam meets it */
static long sw_laser_struck = NONE, sw_laser_struck_tick = NONE;

void h3_spec_projectile_struck(long projectile_definition_index, long object_index)
{
	char const *name = projectile_definition_index != NONE ? tag_get_name(projectile_definition_index) : NULL;

	if (!h3_spec_rules() || !name || strncmp(name, "h2\\weapons\\h3_spartan_laser", strlen("h2\\weapons\\h3_spartan_laser")))
		return;
	sw_laser_struck = object_index;
	sw_laser_struck_tick = (long)game_time_get();
}

/* (damage.c area damage, an object in the area, before its damage: scale > 0)
the multiplier on the effect's damage (1 none) */
real h3_spec_laser_beam(long object_index, struct damage_data const *damage)
{
	struct damage_effect_definition *definition;
	real most, multiplier;
	long k, free_slot = NONE;

	if (!sw_on(_sw_laser) || !h3_spec_round9() || !damage || !sw_laser_effect(damage->definition_index) || damage->scale <= 0.0f ||
		!(definition = (struct damage_effect_definition *)tag_get('jpt!', damage->definition_index)))
	{
		return 1.0f;
	}
	/* (the engine's (1 - scale) x minimum + scale x upper: the 114 at any scale) */
	most = (1.0f - damage->scale) * definition->damage.damage_minimum + damage->scale * definition->damage.damage_upper_bound;
	if (most <= 0.0f)
		return 1.0f;
	multiplier = SW_LASER_POINTS / most;
	/* (measured on the original game: "the beam's end also hurts whoever is near it, the shooter included":
	10 x s an update on a Spartan's shield, s = (0.6 - d) / 0.6 by the distance from the beam's end - the made
	detonation's own 20 laser points over its 0..0.6 wu, x0.5 -, and at 0.10 wu or nearer the beam hits him as a
	target (55.4 an update). So a biped near the end takes the engine's own area damage (multiplier 1), one within
	0.1 wu of it (scale 0.83 and more) the beam's 114; a vehicle the beam reaches is its target (measured).
	An earlier fix that spared the shooter is withdrawn: the original game hurts him) */
	/* (and the object the beam itself struck this update - Halo 3 passes the
	struck object to its area damage: it is the beam's target wherever on it
	the beam met it, as the beam's radius reaches its side) */
	if (object_get(object_index)->object.type != _object_type_vehicle && damage->scale < 0.83f &&
		!(object_index == sw_laser_struck && sw_laser_struck_tick == (long)game_time_get()))
	{
		multiplier = 1.0f;
	}
	/* (the next two updates: the same object, the same damage) */
	for (k = 0; k < SW_LASER_MAXIMUM; k++)
	{
		if (sw_laser[k].left > 0 && sw_laser[k].object_index == object_index && sw_laser[k].damage.definition_index == damage->definition_index)
			break;
		if (sw_laser[k].left <= 0 && free_slot == NONE)
			free_slot = k;
	}
	if (k == SW_LASER_MAXIMUM && free_slot != NONE)
	{
		sw_laser[free_slot].object_index = object_index;
		sw_laser[free_slot].next_tick = (long)game_time_get() + 1;
		sw_laser[free_slot].left = SW_LASER_UPDATES - 1;
		sw_laser[free_slot].damage = *damage;
		sw_laser[free_slot].damage.multiplier = damage->multiplier * multiplier;
	}
	if (sw_log())
		platform_log("h3 spec: laser beam on %lx at %ld: x%.3f (%.1f raw points, update 1 of %d)", (unsigned long)object_index,
			(long)game_time_get(), multiplier, SW_LASER_POINTS, SW_LASER_UPDATES);
	return multiplier;
}

/* (each update) the beam's later updates on what it hit */
static void sw_laser_update(void)
{
	long now = (long)game_time_get(), k;

	for (k = 0; k < SW_LASER_MAXIMUM; k++)
	{
		struct damage_data damage;

		if (sw_laser[k].left <= 0 || sw_laser[k].next_tick > now)
			continue;
		if (!object_try_and_get(sw_laser[k].object_index) || sw_laser[k].next_tick < now)
		{
			sw_laser[k].left = 0;
			continue;
		}
		damage = sw_laser[k].damage;
		sw_laser[k].left--;
		sw_laser[k].next_tick = now + 1;
		if (sw_log())
			platform_log("h3 spec: laser beam on %lx at %ld: update %d of %d", (unsigned long)sw_laser[k].object_index, now,
				(int)(SW_LASER_UPDATES - sw_laser[k].left), SW_LASER_UPDATES);
		object_cause_damage(&damage, sw_laser[k].object_index, NONE, NONE, NONE, NULL);
	}
}

/* Measured on the original game: the shotgun's reload
"one shell per cycle: first shell 26 ticks after the reload starts, then one
every 16 ticks (4 shells: 26, 42, 58, 74)" - not the data's 0.4 s a shell
(this engine's timer put the first shell in at 12). weapons.c's reload start
(each shell's): the timer for this shell - the first of a reload 28 (set in
the RB update, the reload's first being the next, it lands 26 after
that first update), one that follows the last shell 17 (set in that shell's
update, it lands 16 later). Measured on this engine: one run (28 / 16:
26 / 15), another (29: 27). Other weapons: ticks as they were */
short h3_spec_weapon_shell_ticks(long weapon_index, short magazine_index, short ticks)
{
	struct object_datum *weapon;
	char const *name;
	long i, now;
	boolean follows;

	if (magazine_index != 0 || !sw_on(_sw_shells) || !sw_player_h3_weapon(weapon_index) || !(weapon = object_try_and_get(weapon_index)) ||
		!(name = tag_get_name(weapon->definition_index)) || strcmp(name, "h2\\weapons\\h3_shotgun") ||
		(i = sw_weapon_find(weapon_index, TRUE)) == NONE)
	{
		return ticks;
	}
	now = (long)game_time_get();
	follows = sw_weapons.shell_due[i] != NONE && now >= sw_weapons.shell_due[i] - 1 && now <= sw_weapons.shell_due[i] + 1;
	ticks = follows ? 17 : 28;
	sw_weapons.shell_due[i] = now + ticks - (follows ? 1 : 2);
	if (sw_log())
		platform_log("h3 spec: shotgun shell timer %d at %ld (%s)", (int)ticks, now, follows ? "next shell" : "first shell");
	return ticks;
}

/* (weapons.c weapon_trigger_fire, after its projectiles) a round fired */
void h3_spec_weapon_round(long weapon_index, short trigger_index, short projectiles, boolean fired)
{
	struct weapon_datum *weapon;
	long i, now = (long)game_time_get();

	if (!fired || !h3_spec_rules() || !(weapon = (struct weapon_datum *)object_try_and_get(weapon_index)))
		return;
	if (trigger_index == 0 && sw_player_h3_weapon(weapon_index) && (i = sw_weapon_find(weapon_index, TRUE)) != NONE)
		sw_weapons.last_round[i] = now;
	if (sw_log() && sw_player_h3_weapon(weapon_index))
	{
		platform_log("h3 spec round: %ld %s trigger %d mag %d/%d projectiles %d", now, sw_short(weapon->definition_index), (int)trigger_index,
			(int)weapon->weapon.magazines[0].rounds_loaded, (int)weapon->weapon.magazines[0].rounds_total, (int)projectiles);
	}
}

/* (damage.c, each object's damage done) a hit on a biped logged */
void h3_spec_hit_log(long object_index, long definition_index, real shield_before, real body_before, short material_index)
{
	struct object_datum *object;

	if (!sw_log() || !h3_spec_rules() || !(object = object_try_and_get(object_index)) || object->object.type != _object_type_biped)
		return;
	platform_log("h3 spec hit: %ld %08lx %s by %s material %d: shield %.3f -> %.3f (-%.3f) body %.3f -> %.3f (-%.3f)%s",
		(long)game_time_get(), (unsigned long)object_index, sw_short(object->definition_index), sw_short(definition_index), (int)material_index,
		shield_before * object->object.maximum_shield_vitality, object->object.shield_vitality * object->object.maximum_shield_vitality,
		(shield_before - object->object.shield_vitality) * object->object.maximum_shield_vitality,
		body_before * object->object.maximum_body_vitality, object->object.body_vitality * object->object.maximum_body_vitality,
		(body_before - object->object.body_vitality) * object->object.maximum_body_vitality,
		TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? " dead" : "");
}

/* ---------- the Spartan's head */

/* The multiplayer Spartan here wears the kit cyborg's collision model, whose
head begins higher than Halo 3's: shot from the front, the original's
Spartan takes a hit as the head's from 0.55 to 0.67 world units above his
feet, the cyborg's from 0.61 to 0.65, with his collar - a part of his body -
in front of the rest. A level shot from another Spartan's eye, 0.62 up,
landed on the edge and was the body's as often as the head's; the original's
is the head's every time.
So a hit on a multiplayer Spartan that lands within the head's reach of his
head bone is the head's, whichever part of the cyborg's model it met first.
HALO_H3_HEAD=0: the cyborg's own parts. HALO_H3_HEAD_RADIUS, _UP, _FORWARD:
the reach and where its middle is from the bone (world units) */
#define H3_HEAD_RADIUS 0.085f
#define H3_HEAD_UP 0.02f
#define H3_HEAD_FORWARD 0.0f

static struct
{
	int read;
	boolean off;
	real radius, up, forward;
} sw_head;

static void sw_head_read(void)
{
	if (sw_head.read)
		return;
	sw_head.read = 1;
	sw_head.off = getenv("HALO_H3_HEAD") && !atoi(getenv("HALO_H3_HEAD"));
	sw_head.radius = getenv("HALO_H3_HEAD_RADIUS") ? (real)atof(getenv("HALO_H3_HEAD_RADIUS")) : H3_HEAD_RADIUS;
	sw_head.up = getenv("HALO_H3_HEAD_UP") ? (real)atof(getenv("HALO_H3_HEAD_UP")) : H3_HEAD_UP;
	sw_head.forward = getenv("HALO_H3_HEAD_FORWARD") ? (real)atof(getenv("HALO_H3_HEAD_FORWARD")) : H3_HEAD_FORWARD;
}

/* the middle of the head's reach of a multiplayer Spartan (FALSE: the object is none) */
static boolean sw_head_centre(long object_index, real_point3d *centre)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct biped_definition *definition;
	char const *name;
	real_matrix4x3 *matrix;
	short node;

	if (!object || object->object.type != _object_type_biped || !(name = tag_get_name(object->definition_index)) || !strstr(name, "cyborg_mp"))
		return FALSE;
	definition = biped_definition_get(object->definition_index);
	node = definition->biped.runtime_head_node_index;
	if (node == NONE || !(matrix = object_get_node_matrix(object_index, node)))
		return FALSE;
	sw_head_read();
	*centre = matrix->position;
	centre->x += object->object.forward.i * sw_head.forward;
	centre->y += object->object.forward.j * sw_head.forward;
	centre->z += sw_head.up;
	return TRUE;
}

/* (damage.c, a hit about to be dealt: the material it met) the head's, where it landed within the head's reach */
short h3_spec_head_material(struct damage_data const *damage, long object_index, short node_index, short material_index)
{
	struct object_datum *object;
	struct object_definition *definition;
	struct collision_model *model;
	real_point3d centre;
	short k;

	sw_head_read();
	if (sw_head.off || !damage || node_index == NONE || material_index == NONE || !h3_spec_rules() || !sw_head_centre(object_index, &centre) ||
		distance_squared3d(&centre, &damage->epicenter) > sw_head.radius * sw_head.radius)
	{
		return material_index;
	}
	object = object_get(object_index);
	definition = object_definition_get(object->definition_index);
	if (definition->object.collision_model.index == NONE)
		return material_index;
	model = collision_model_definition_get(definition->object.collision_model.index);
	for (k = 0; k < model->resistance.materials.count; k++)
	{
		struct damage_resistance_material *material = TAG_BLOCK_GET_ELEMENT(&model->resistance.materials, k, struct damage_resistance_material);

		if (TEST_FLAG(material->flags, 0))
			return k;
	}
	return material_index;
}

/* (damage.c, with the hit's log) where a hit on a biped landed: the point,
how far above the body's feet, and the node, region and material it met */
void h3_spec_hit_point_log(long object_index, struct damage_data const *damage, short node_index, short region_index, short material_index)
{
	struct object_datum *object;

	if (!sw_log() || !h3_spec_rules() || !damage || !(object = object_try_and_get(object_index)) || object->object.type != _object_type_biped)
		return;
	platform_log("h3 spec hit point: %ld %08lx at %.3f %.3f %.3f (%.3f above the feet), direction %.3f %.3f %.3f, node %d region %d material %d",
		(long)game_time_get(), (unsigned long)object_index, damage->epicenter.x, damage->epicenter.y, damage->epicenter.z,
		damage->epicenter.z - object->object.position.z, damage->direction.i, damage->direction.j, damage->direction.k, (int)node_index,
		(int)region_index, (int)material_index);
	{
		real_point3d centre;

		if (sw_head_centre(object_index, &centre))
			platform_log("h3 spec hit point: %ld %08lx the head's middle %.3f above the feet, %.3f in front of them; the hit %.3f from it",
				(long)game_time_get(), (unsigned long)object_index, centre.z - object->object.position.z,
				(centre.x - object->object.position.x) * object->object.forward.i + (centre.y - object->object.position.y) * object->object.forward.j,
				distance3d(&centre, &damage->epicenter));
	}
}

/* ---------- the shotgun's and the mauler's pellets

Each fires 15 pellets a shot, every pellet its own hit, and the magazine
loses one round. The disc's barrels read 1 projectile a shot, so the count
is the one counted in the original: 15 hits of 15 on a Spartan 1 world unit
away, three shots of each weapon. Their directions lay up to 7.5 degrees off
the shot's middle, 3.7 on average - an even spread of the angle, the same
for both weapons.

The shotgun keeps the 6 degrees it had: with them this engine lands as many
of its pellets on a standing Spartan at 2 and 5 world units as the original
does. The mauler gets the measured 7.5. Before, the mauler fired one pellet. */

static struct
{
	char const *name;
	short pellets;
	float cone_degrees;
} const sw_pellet_weapons[] =
{
	{ "h2\\weapons\\h3_shotgun", 15, 6.0f },
	{ "h2\\weapons\\h3_excavator", 15, 7.5f },
};

static void sw_pellets_apply(void)
{
	static unsigned long applied = ~0UL;
	struct tag_iterator tags;
	long tag_index;

	if (applied == halo_map_generation)
		return;
	applied = halo_map_generation;
	tag_iterator_new(&tags, 'weap');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct weapon_definition *definition;
		struct weapon_trigger_definition *trigger;
		long k;

		for (k = 0; name && k < (long)NUMBEROF(sw_pellet_weapons) && strcmp(name, sw_pellet_weapons[k].name); k++)
			;
		if (!name || k == (long)NUMBEROF(sw_pellet_weapons))
			continue;
		/* (HALO_H3_MAULER_PELLETS=0: the mauler's one pellet, as before) */
		if (k > 0 && getenv("HALO_H3_MAULER_PELLETS") && !atoi(getenv("HALO_H3_MAULER_PELLETS")))
			continue;
		definition = (struct weapon_definition *)tag_get('weap', tag_index);
		if (!definition || definition->weapon.triggers.count < 1)
			continue;
		trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
		trigger->projectiles_per_shot = sw_pellet_weapons[k].pellets;
		trigger->projectile_error_inner_cone_angle = 0.0f;
		trigger->projectile_error_angle_lower_bound = sw_pellet_weapons[k].cone_degrees * 0.0174533f;
		trigger->projectile_error_angle_upper_bound = sw_pellet_weapons[k].cone_degrees * 0.0174533f;
		trigger->projectile_distribution_angle = 0.0f;
		SET_FLAG(trigger->flags, _weapon_trigger_projectiles_have_identical_error_bit, FALSE);
		platform_log("h3 spec weapons: %s: %d pellets a shot, each up to %.1f deg off the aim", name, (int)sw_pellet_weapons[k].pellets,
			sw_pellet_weapons[k].cone_degrees);
	}
}

/* ---------- a round's damage by the distance it flew, as measured on
the original game. The projectile's damage range (the game data's
"damage range", full..lower) - only the shotgun's and the mauler's
start past 0 - from the made projectile, else the table below */

static struct
{
	char const *name;
	real full, lower;   /* wu: full damage to `full`, the lower bound from `lower` */
} const sw_falloff[] =
{
	/* (the data's 2..4 by the distance flown gave 10.0 a pellet at 2 wu and ~7.0 at 3 wu. The original game's
	measured pellets, by the distance from the eye to the dummy: 2 wu 7.27
	(13 pellets), 3 wu 5.48-5.55, 4 wu 3.6-3.9 (
	scale 0.09-0.13), 5 wu 3.0 (the lower bound) - one straight line,
	1.76 points a wu, from 10 at 0.45 wu to 3 at 4.43 wu of eye-to-dummy
	distance. This engine's pellets fly 0.16 wu less than that distance
	(earlier runs: 1.77-1.91 wu to a dummy 2 wu away, 2.77-2.91 at 3), so
	the line by the distance flown is 0.29 .. 4.27. FITTED to the original game's
	measurements, not the data's 2..4; not yet confirmed: where
	the distance is counted from) */
	{ "h3_shotgun", 0.29f, 4.27f },
	/* (the mauler: a pellet's 7 points fall to 1.5 in a straight line over the first 5 wu it flies, as counted in the
	original - 6.30 a pellet on a Spartan 1 wu from the eye, 5.2 at 2, 3.5 at 3.5, 1.9 at 5, 1.5 at 8. The disc's
	"damage range" 2.5..5 read as full damage out to 2.5 wu gave 7.0 at 2) */
	{ "h3_excavator", 0.0f, 5.0f },
	{ "h3_shotgun", 2.0f, 4.0f },           /* (HALO_H3_SPEC_ROUND9=0: the earlier, the data's 2..4) */
};

/* (projectiles.c projectile_collision) the speed a material response's bounds are for: Halo 3's the round's whole speed, this
engine's its part into the surface. A spike (24.5 units a second, a bounce between 20 and 30) aimed 8 to 50 degrees down at
The Pit's floor bounces every time in the game; by the part into the surface, 3 to 19, none did. The speed it had as the
update began: one that slows below its bound within the update of the hit bounces still */
static struct
{
	long projectile_index;
	real speed, update_speed;    /* (at the surface; as the update began) */
} sw_impact = { NONE, 0.0f, 0.0f };

real h3_spec_impact_velocity(long projectile_index, real_vector3d const *velocity, real impact_velocity)
{
	struct object_datum *projectile;
	real speed;

	if (!h3_spec_rules() || !(projectile = object_try_and_get(projectile_index)))
		return impact_velocity;
	speed = magnitude3d(velocity);
	sw_impact.projectile_index = projectile_index;
	sw_impact.speed = speed;
	sw_impact.update_speed = MAX(speed, magnitude3d(&projectile->object.translational_velocity));
	return sw_impact.update_speed;
}

/* (projectiles.c projectile_collision, a test's: HALO_H3_IMPACT_LOG=1) each hit a round makes in Halo 3 mode - the round,
what it hit (the collision's kind), the surface's material type, the response taken (its potential one or not), the
effect it plays (none under the impact speed's floor), where it hit */
void h3_spec_impact_log(long projectile_index, short collision_type, short material_type, short response, boolean potential,
	long effect_index, real impact_velocity, real_point3d const *point)
{
	extern boolean halo3_mode_active(void);
	static int on = -1;
	struct object_datum *projectile;

	if (on < 0)
		on = getenv("HALO_H3_IMPACT_LOG") && atoi(getenv("HALO_H3_IMPACT_LOG")) ? 1 : 0;
	if (!on || !halo3_mode_active() || !(projectile = object_try_and_get(projectile_index)))
		return;
	platform_log("h3 impact: %s hit kind %d material %d: response %d%s, effect %s, speed %.3f at %.2f %.2f %.2f",
		tag_get_name(projectile->definition_index), (int)collision_type, (int)material_type, (int)response, potential ? " (potential)" : "",
		effect_index != NONE ? tag_get_name(effect_index) : "none", impact_velocity, point->x, point->y, point->z);
}

/* (projectiles.c projectile_collision) whether a round a bounce left under its minimum speed flies on all the same. Halo 3
reckons the bounced speed from the speed the round had as the update began, and lets it be a little under the minimum:
spikes (25 units a second at the muzzle, 12 at the least, a floor that keeps 0.65 of the speed along it and 0.3 of the speed
into it) fired from the hip at The Pit's floor bounce 12 times of 12 aimed 50 and 51 degrees down, 9 of 12 at 52, 3 of 12
at 53 and never at 54: bounced speeds of 11.9, 11.8, 11.6, 11.5 and 11.3. Fired from 1.5 units higher they bounce at 38
degrees (12.0) and not at 46 (11.0). So a bounce goes on from 0.96 of the minimum. By this engine's rule, the speed at
the floor against the whole minimum, none bounced past 42 degrees. HALO_H3_BOUNCE_SPEED=0: as before */
boolean h3_spec_bounce_goes_on(long projectile_index, real_vector3d const *bounced_velocity, real minimum_velocity)
{
	static int off = -1;
	real bounced;

	if (off < 0)
		off = getenv("HALO_H3_BOUNCE_SPEED") && !atoi(getenv("HALO_H3_BOUNCE_SPEED"));
	if (off || !h3_spec_rules() || sw_impact.projectile_index != projectile_index || sw_impact.speed <= 0.0f)
		return FALSE;
	/* (an update's flight slows a round by a twentieth at the most: more is a second surface met in the same update, whose
	speed at the surface is the first bounce's) */
	bounced = magnitude3d(bounced_velocity) * MIN(sw_impact.update_speed / sw_impact.speed, 1.05f);
	return bounced >= 0.96f * minimum_velocity;
}

/* (projectiles.c projectile_collision) a round a bounce left slower than its minimum speed, on a surface it vanishes on where
it does not bounce: it vanishes. The engine sets it off, once it is armed: a needle (9 units a second at the least, armed after
5 seconds) aimed 50 degrees down flew on. The game's bounce up to 35 degrees and are gone at 50 */
boolean h3_spec_slow_bounce_ends(boolean reflects, boolean vanishes)
{
	return reflects && vanishes && h3_spec_rules();
}

/* (projectiles.c projectile_collision) the impact damage's scale for a
round that hit at point: 1 at or before its damage range's near end, 0 (the
damage effect's minimum = the game data's lower bound) at or past its far end,
linear between, by the distance it flew from where it left (its odometer
plus this update's part). Other rounds: scale as it was (their speed is
constant: 1) */
real h3_spec_projectile_scale(long projectile_index, real_point3d const *point, real scale)
{
	struct projectile_datum *projectile;
	struct object_datum *owner;
	char const *name;
	real flown, s;
	long i;
	void h3_hitreg_note_impact(long projectile_index, real_point3d const *point);

	/* (each impact's projectile, for the host's part of hit registration:
	h3_hitreg.c) */
	h3_hitreg_note_impact(projectile_index, point);
	if (!(sw_on(_sw_falloff) || sw_on(_sw_pellets)) || !(projectile = (struct projectile_datum *)object_try_and_get(projectile_index)))
		return scale;
	/* (the weapon that fired it: its owner's weapon in hand is not known
	here; the projectile's own name - h2\weapons\h3_<weapon> <part> - is) */
	name = tag_get_name(projectile->definition_index);
	if (!name || strncmp(name, "h2\\weapons\\h3_", 14))
		return scale;
	for (i = 0; i < 2; i++)
	{
		size_t length = strlen(sw_falloff[i].name);

		if (!strncmp(name + 11, sw_falloff[i].name, length) && (name[11 + length] == ' ' || name[11 + length] == 0))
			break;
	}
	/* (measured: every other Halo 3 round full - this engine scales an impact by
	the projectile's speed between its initial and final velocity, which took
	the spike rifle's slowing spike from 9 to 7.8 at 2 wu and 5.2 at 5 wu. The
	flamethrower's stream too: it slows from 12 to 2 wu/s within 2 units, so the
	engine's scale left its 7 points at 0.8 a hit from there on. Halo 3 scales
	an impact by the distance flown where the projectile's flag asks it - the
	shotgun's and the Mauler's - and by nothing else) */
	if (i == 2)
		return sw_on(_sw_falloff) ? 1.0f : scale;
	/* (PELLETS without FALLOFF did
	15 pellets of 10 at any range - the shotgun's falloff goes with its
	pellets; the mauler's with FALLOFF alone) */
	if (!sw_on(_sw_falloff) && !(i == 0 && sw_on(_sw_pellets) && h3_spec_round9()))
		return scale;
	if (i == 0 && !h3_spec_round9())
		i = 2;
	flown = projectile->projectile.odometer + distance3d(&projectile->object.position, point);
	s = 1.0f - (flown - sw_falloff[i].full) / (sw_falloff[i].lower - sw_falloff[i].full);
	s = PIN(s, 0.0f, 1.0f);
	owner = object_try_and_get(projectile->object.owner_object_index);
	if (sw_log())
		platform_log("h3 spec falloff: %ld %s flew %.3f: scale %.3f%s", (long)game_time_get(), name, flown, s, owner ? "" : " (no owner)");
	return s;
}

/* ---------- aim assist: the distances Halo 3's falls off from

A Halo 3 weapon gives its autoaim and its magnetism each two distances: it
is at full strength out to the shorter and gone at the longer. This engine
has one distance each and falls off from half of it. The level's make notes
each made weapon's shorter distances (h3_weapons.c), aim_assist.c says which
weapon it is taking the aim assist of, and the strengths it then works out
are worked out again with Halo 3's distances - by angle as the engine does
(full inside half the angle, none at it), which is Halo 3's too: measured in
the game with the plasma pistol (autoaim 5 degrees), a bolt went to the
target's head from aims up to 2.7 degrees off it, turned 2.6 of the 2.9 it
needed at 3.2 degrees, 1.5 of 4.3 at 4.6, and not at all at 6.5.
HALO_H3_SPEC_AIM=0: the engine's half distances, as before */

enum
{
	SW_AIM_WEAPONS = 64,
};

static struct
{
	long count;
	struct
	{
		char name[48];
		real autoaim_start, magnetism_start;
		unsigned long secondary_flags;
	} weapons[SW_AIM_WEAPONS];
	/* (the weapon whose parameters aim_assist.c last took: those parameters, and its distances scaled as they are) */
	boolean current;
	struct aim_assist_parameters parameters;
	real autoaim_start, magnetism_start;
	/* (that weapon magnetizes only zoomed and is not zoomed: no magnetism) */
	boolean no_magnetism;
} sw_aim;
/* (the make's: each weapon's falloff, noted as it is made - a kept level brings them back, h2_make_state.h) */
H2_MAKE_STATE_FIELDS(sw_aim, count, weapons);

static boolean sw_aim_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_SPEC_AIM");

		on = !(setting && !atoi(setting));
	}
	return on && h3_spec_rules();
}

void h3_spec_aim_falloff_note(char const *made_name, real autoaim_start, real magnetism_start, unsigned long secondary_flags)
{
	long i;

	if (!made_name || !made_name[0])
		return;
	for (i = 0; i < sw_aim.count && strcmp(sw_aim.weapons[i].name, made_name); i++)
		;
	if (i >= SW_AIM_WEAPONS)
		return;
	if (i == sw_aim.count)
		sw_aim.count++;
	snprintf(sw_aim.weapons[i].name, sizeof(sw_aim.weapons[i].name), "%s", made_name);
	sw_aim.weapons[i].autoaim_start = autoaim_start;
	sw_aim.weapons[i].magnetism_start = magnetism_start;
	sw_aim.weapons[i].secondary_flags = secondary_flags;
}

void h3_spec_aim_weapon(long weapon_definition_index, real magnification, struct aim_assist_parameters const *parameters)
{
	char const *name = weapon_definition_index != NONE ? tag_get_name(weapon_definition_index) : NULL;
	char const *last = name ? strrchr(name, '\\') : NULL;
	long i;

	sw_aim.current = FALSE;
	sw_aim.no_magnetism = FALSE;
	if (!sw_aim_on() || !name || !parameters)
		return;
	sw_aim.parameters = *parameters;
	last = last ? last + 1 : name;
	for (i = 0; i < sw_aim.count && strcmp(sw_aim.weapons[i].name, last); i++)
		;
	if (i >= sw_aim.count)
		return;
	/* (Halo 3's unit_get_aim_assist_parameters, tu/blamlibxbox/aim_assist.cpp, Aaron Summers' Halo 3 decomp at f0728e3:
	a weapon whose secondary flags' bit 0, "magnetizes only when zoomed", is set has no magnetism unzoomed) */
	if (magnification <= 1.0f && (sw_aim.weapons[i].secondary_flags & 1))
		sw_aim.no_magnetism = TRUE;
	sw_aim.current = TRUE;
	/* (a zoom's magnification stretches the distances, as the engine's own) */
	sw_aim.autoaim_start = sw_aim.weapons[i].autoaim_start * magnification;
	sw_aim.magnetism_start = sw_aim.weapons[i].magnetism_start * magnification;
}

/* full to start, none from end */
static real sw_aim_by_distance(real distance, real start, real end)
{
	if (distance >= end)
		return 0.0f;
	if (distance <= start || !(end > start))
		return 1.0f;
	return (end - distance) / (end - start);
}

/* (the engine's own, by angle: full inside half the angle, none at it) */
static real sw_aim_by_angle(real angle, real maximum)
{
	if (angle >= maximum)
		return 0.0f;
	if (angle <= 0.5f * maximum)
		return 1.0f;
	return (maximum - angle) / (0.5f * maximum);
}

void h3_spec_aim_levels(struct aim_assist_parameters const *parameters, real distance, real angle, real *autoaim_level, real *magnetism_level)
{
	/* (the parameters those of the weapon last told of: no other's) */
	if (!parameters || !sw_aim_on() || parameters->autoaim_angle != sw_aim.parameters.autoaim_angle ||
		parameters->autoaim_distance != sw_aim.parameters.autoaim_distance || parameters->magnetism_angle != sw_aim.parameters.magnetism_angle ||
		parameters->magnetism_distance != sw_aim.parameters.magnetism_distance)
	{
		return;
	}
	if (sw_aim.no_magnetism)
		*magnetism_level = 0.0f;
	if (!sw_aim.current)
		return;
	if (sw_aim.autoaim_start > 0.0f && sw_aim.autoaim_start <= parameters->autoaim_distance)
		*autoaim_level = sw_aim_by_distance(distance, sw_aim.autoaim_start, parameters->autoaim_distance) *
			sw_aim_by_angle(angle, parameters->autoaim_angle);
	if (!sw_aim.no_magnetism && sw_aim.magnetism_start > 0.0f && sw_aim.magnetism_start <= parameters->magnetism_distance)
		*magnetism_level = sw_aim_by_distance(distance, sw_aim.magnetism_start, parameters->magnetism_distance) *
			sw_aim_by_angle(angle, parameters->magnetism_angle);
}

/* (the point nearest an aim's line within radius of center) */
static void sw_aim_pull(real_point3d const *center, real radius, real_point3d const *from, real_vector3d const *direction, real_point3d *point)
{
	real_vector3d offset;

	vector_from_points3d(from, center, &offset);
	point_from_line3d((real_point3d const *)&offset, direction, -dot_product3d(&offset, direction), (real_point3d *)&offset);
	limit3d(&offset, radius);
	point_from_line3d(center, &offset, -1.0f, point);
}

/* (aim_assist.c player_aim_projectile) where a Halo 3 weapon's autoaim pulls a round to on a Spartan or an Elite, and how hard.
The engine's target is all of the line from the pelvis to the head; Halo 3's are two small spots on its two ends. Measured in
the game with the spike rifle (autoaim 5 degrees) at a Spartan 6 and 3 units away: from aims 0.4 and more over his feet a spike
goes to 0.59 to 0.66 over them, from 0.3 and less to 0.33, and its pull falls from all of it 3.3 degrees above the head to
none at 5.9 (6 units), 4 to 6.3 (3 units): by the weapon's angle, from a point a little over the spot. Of the two the one
that pulls harder, the head's where they are equal. FITTED: the spots' sizes and places. HALO_H3_SPEC_AIM=0: the engine's */
#define SW_AIM_SPOT 0.035f       /* (the radius of the spot a round is pulled into) */
#define SW_AIM_REACH 0.045f      /* (that of the one the angle is taken to) */
#define SW_AIM_REACH_OVER 0.07f  /* (and how far it is over the first) */
/* (the head's spot over the head's node, 0.586 over the feet: 0.03 under the game's, as this engine's Spartan stands with his
head that much lower, and a bolt pulled to the game's height went by it) */
#define SW_AIM_HEAD 0.01f
#define SW_AIM_PELVIS (-0.02f)   /* (the other over the pelvis's, 0.38) */

void h3_spec_aim_point(long unit_index, long target_object_index, real_point3d const *from, real_vector3d const *direction,
	real_point3d *point, real *autoaim_level)
{
	boolean aim_assist_clear_line_of_sight(real_point3d const *point0, real_point3d const *point1, long ignore_object_index,
		long target_object_index);
	struct object_datum *object = object_try_and_get(target_object_index);
	char const *name = object && object->object.type == _object_type_biped ? tag_get_name(object->definition_index) : NULL;
	real_point3d base;
	real_vector3d height, up;
	real width, best = 0.0f;
	short i;

	if (!sw_aim.current || !sw_aim_on() || sw_aim.autoaim_start <= 0.0f || sw_aim.autoaim_start > sw_aim.parameters.autoaim_distance ||
		!name || !(strstr(name, "cyborg") || strstr(name, "masterchief") || strstr(name, "spartan") || strstr(name, "elite")))
	{
		return;
	}
	biped_get_autoaim_pill(target_object_index, &base, &height, &width);
	up = height;
	if (normalize3d(&up) == 0.0f)
		return;
	for (i = 0; i < 2; i++)
	{
		real_point3d center = base, reach;
		real_vector3d to;
		real distance, level;

		if (i == 0)
			point_from_line3d(&base, &height, 1.0f, &center);
		point_from_line3d(&center, &up, i == 0 ? SW_AIM_HEAD : SW_AIM_PELVIS, &center);
		point_from_line3d(&center, &up, SW_AIM_REACH_OVER, &reach);
		sw_aim_pull(&reach, SW_AIM_REACH, from, direction, &reach);
		vector_from_points3d(from, &reach, &to);
		distance = normalize3d(&to);
		level = sw_aim_by_distance(distance, sw_aim.autoaim_start, sw_aim.parameters.autoaim_distance) *
			sw_aim_by_angle(arccosine(PIN(dot_product3d(direction, &to), -1.0f, 1.0f)), sw_aim.parameters.autoaim_angle);
		if (HALO_ENV_TICK("HALO_H3_AIM_LOG"))
			platform_log("h3 spec aim: spot %d at %.3f over the feet, distance %.2f, level %.2f (the engine's %.2f)", (int)i,
				center.z - object->object.position.z, distance, level, *autoaim_level);
		if (level > best && aim_assist_clear_line_of_sight(from, &center, unit_index, target_object_index))
		{
			best = level;
			sw_aim_pull(&center, SW_AIM_SPOT, from, direction, point);
		}
	}
	*autoaim_level = best;
}

/* (aim_assist.c player_aim_projectile) what a player's round is guided to: the target, where the weapon's autoaim reaches it.
The engine's is any target inside the wider magnetism angle, whose needles turned back to a Spartan they were aimed clear
over; Halo 3's, aimed 4.7 degrees up past an autoaim of 4, fly dead straight */
long h3_spec_aim_target(long target_object_index, real autoaim_level)
{
	return sw_aim.current && sw_aim_on() && autoaim_level <= 0.0f ? NONE : target_object_index;
}

/* (h3_spec_rules.c h3_spec_level_update, each update of a Halo 3 level) */
void h3_spec_weapons_update(void)
{
	if (sw_on(_sw_pellets))
		sw_pellets_apply();
	if (sw_on(_sw_laser))
	{
		sw_weapons_validate();
		sw_laser_update();
	}
}

/* ---------- the damage table on a Halo 3 character's body, from the
game's weapon and character data (h3_weapons.c writes each
made damage effect's multiplier for every armor class, h3_characters.c each
character body material's class). damage.c, a body material's modifier:
TRUE, scaled here by the class's multiplier in place of the material type's
(which is the Spartan's body's) */
boolean h3_spec_damage_class_scale(void const *definition, struct damage_resistance_material const *material, real *damage)
{
	struct h2_class_modifiers const *modifiers;
	long armor_class;

	if (!material || !definition || material->body_unused[0] != (long)H3_ARMOR_CLASS_MAGIC || !sw_on(_sw_table))
		return FALSE;
	armor_class = material->body_unused[1];
	if (armor_class < 0 || armor_class >= H2_MAXIMUM_ARMOR_CLASSES)
		return FALSE;
	modifiers = (struct h2_class_modifiers const *)((char const *)definition -
		offsetof(struct damage_effect_definition, damage) + H2_CLASS_MODIFIERS_OFFSET);
	if (modifiers->magic != H3_CLASS_MODIFIERS_MAGIC)
		return FALSE;
	*damage *= (real)modifiers->multiplier[armor_class] * (1.0f / 1024.0f);
	return TRUE;
}

/* (the bind, made_bind.h: a level loaded with no make) the made weapons' aim falloff starts as the make noted them,
the aim's state the make left */
void h3_spec_weapons_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, sw_aim);
}
