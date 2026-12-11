/*
H3_SPEC_WEAPONS.C

port: Halo 3's player weapon and damage rules from the written Halo 3
behaviour specs' disc-data round ("spec h3/data-weapons.md DW-n",
data-characters.md DC-n; one function a rule, each citing its rule), built
in the clean-room builder round 6. On a Halo 3 level only (h3_spec_rules:
HALO_H3_SPEC_RULES=0 turns every rule here off too); each rule group has
its own switch, HALO_H3_SPEC_<GROUP>=0 off / =1 on, its default below.

- RELEASE (DW-13): an automatic weapon's round that falls due in the update
  the trigger is first seen released still fires, when the trigger was
  down in every update since the last round (12-update hold = 5 assault
  rifle rounds, 45 = 16; taps every 2 updates stay at every 4, W-3b);
- PELLETS (DW-4, DW-14): the shotgun fires pellets, each its own hit;
- FALLOFF (DW-3, DW-4): a round does its full damage at any distance up to
  its projectile's maximum range (the engine already stops it there); only a
  projectile whose damage range starts past 0 (the shotgun's 2..4, the
  mauler's 2.5..5) falls off, from the damage's upper bound at the near end
  to its lower bound at the far end, by the distance the pellet flew;
- PRESS (DW-5, W-3b): a new press of an automatic weapon fires 3 updates
  after the last round, whatever its rate (taps every 2 -> every 4);
- LASER (DW-18): the Spartan laser's charge let go 76 updates into a hold;
- SHELLS (DW-8): the shotgun's shells go in at 26, then every 16;
- SEMI (DW-6, DW-16): see h3_spec_rules.c (the semi-automatic intervals);
- DAMAGE_TABLE (DW-2, DC-2): the damage table on Halo 3 characters' bodies.

HALO_H3_SPEC_LOG=1: every round (its weapon, tick, magazine, projectiles) and
every hit on a biped (its damage effect, material, shield and body before
and after, in points) logged - the probes of this round.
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
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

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
	/* (Milestone B.1: OFF by default - the h3-build6 audit's class check (M-2) on 040_voi
	found the Hunter's back (skin, soft_organic_flesh_hunter) given armor class 4, not 13;
	its armour is 12, right. =1 turns it on) */
	{ "HALO_H3_SPEC_DAMAGE_TABLE", 0 },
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
	long shell_due[SW_MAXIMUM_WEAPONS];     /* (DW-8) the update its shell timer set last runs out, NONE none */
	long discharged[SW_MAXIMUM_WEAPONS];    /* (DW-18) the hold whose charge was let go (its down_since), NONE none */
	long last_down[SW_MAXIMUM_WEAPONS];     /* the last update it was seen down */
	long last_round[SW_MAXIMUM_WEAPONS];    /* the update of its last round */
	long next;
	unsigned long generation;
	long last_tick;
} sw_weapons;

static void sw_weapons_validate(void)
{
	long now = (long)game_time_get();

	if (sw_weapons.generation != halo_map_generation || now < sw_weapons.last_tick)
	{
		memset(sw_weapons.weapon, 0, sizeof(sw_weapons.weapon));
		sw_weapons.generation = halo_map_generation;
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
	sw_weapons.discharged[i] = NONE;
	sw_weapons.shell_due[i] = NONE;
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

/* (weapons.c, each update, before a trigger's state is run) the trigger's
state this update, for DW-13 */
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
	}
}

/* spec h3/data-weapons.md DW-13: "an automatic hold of N updates fires
floor(N / 3) + 1 assault-rifle rounds: the first in the update the trigger
is first down, then every 3 updates, the last one possibly in the release
update". The round due in the first update the trigger is seen up fires if
the trigger was down in every update from the last round's to the one
before (taps every 2 updates break the hold between rounds: W-3b's every 4
stays). Automatic (not latched) triggers of a player's Halo 3 weapon only.
TRUE: treat the trigger as down this update */
boolean h3_spec_weapon_release_round(long weapon_index, short trigger_index, boolean latched)
{
	long i, now;

	if (trigger_index != 0 || latched || !sw_on(_sw_release) || !sw_player_h3_weapon(weapon_index))
		return FALSE;
	now = (long)game_time_get();
	i = sw_weapon_find(weapon_index, FALSE);
	if (i == NONE || sw_weapons.last_down[i] != now - 1 || sw_weapons.last_round[i] == NONE ||
		sw_weapons.down_since[i] == NONE || sw_weapons.down_since[i] > sw_weapons.last_round[i])
	{
		return FALSE;
	}
	return TRUE;
}

/* spec h3/data-weapons.md DW-5 / weapons.md W-3b, the range table's "taps
every 2" column: tapped every 2nd update, every automatic weapon fires every
4 updates - the SMG (2 updates held), the needler and plasma rifle (4, 5 at
the start of a hold), the spike rifle, the turrets (6 at the start) alike.
A new press (the trigger let go since the last round) fires once 3 updates
have passed since the last round, whatever the weapon's rate (3 or 4: on the
2-update grid both give 4; 3 = the assault rifle's own interval - inferred);
a hold keeps the weapon's own rate and spin-up (DW-10, the engine's). -1:
no rule (the engine's answer), else whether the trigger may fire */
int h3_spec_weapon_press_rule(long weapon_index, short trigger_index, boolean latched)
{
	long i, now;

	if (trigger_index != 0 || latched || !sw_on(_sw_press) || !sw_player_h3_weapon(weapon_index))
		return -1;
	now = (long)game_time_get();
	i = sw_weapon_find(weapon_index, FALSE);
	if (i == NONE || sw_weapons.last_round[i] == NONE || now < sw_weapons.last_round[i] || sw_weapons.last_down[i] != now ||
		sw_weapons.down_since[i] == NONE || sw_weapons.down_since[i] <= sw_weapons.last_round[i])
	{
		return -1;
	}
	return now - sw_weapons.last_round[i] >= 3;
}

/* spec h3/data-weapons.md DW-18: "Spartan laser charge = the trigger's
charging time + 1 update: data 2.5 s (75 updates); the beam leaves 76
updates after the trigger goes down" (weapons.md: 76, held). This engine's
made laser fires on the release (its charge's overcharged action is not
run); here the charge is let go - the trigger seen up - in the 76th update
of the hold (data charging time x 30 + 1), once a hold: held on, the trigger
stays up for this engine until it is let go. TRUE: the trigger up this
update */
boolean h3_spec_weapon_discharge(long weapon_index, short trigger_index, boolean down, boolean charging)
{
	struct object_datum *weapon;
	char const *name;
	long i, now;

	if (trigger_index != 0 || !down || !sw_on(_sw_laser) || !sw_player_h3_weapon(weapon_index) ||
		!(weapon = object_try_and_get(weapon_index)) || !(name = tag_get_name(weapon->definition_index)) ||
		strcmp(name, "h2\\weapons\\h3_spartan_laser") || (i = sw_weapon_find(weapon_index, FALSE)) == NONE ||
		sw_weapons.down_since[i] == NONE)
	{
		return FALSE;
	}
	now = (long)game_time_get();
	if (sw_weapons.discharged[i] == sw_weapons.down_since[i])
		return TRUE;
	if (charging && now - sw_weapons.down_since[i] >= 76)
	{
		sw_weapons.discharged[i] = sw_weapons.down_since[i];
		if (sw_log())
			platform_log("h3 spec: laser let go at %ld (held from %ld)", now, sw_weapons.down_since[i]);
		return TRUE;
	}
	return FALSE;
}

/* spec h3/data-weapons.md DW-8 + weapons.md section 2: the shotgun's reload
"one shell per cycle: first shell 26 ticks after the reload starts, then one
every 16 ticks (4 shells: 26, 42, 58, 74)" - not the data's 0.4 s a shell
(this engine's timer put the first shell in at 12). weapons.c's reload start
(each shell's): the timer for this shell - the first of a reload 28 (set in
the RB update, the reload's first being the next - W-9 -, it lands 26 after
that first update), one that follows the last shell 17 (set in that shell's
update, it lands 16 later). Measured on this engine: d5-shells (28 / 16:
26 / 15), c2 (29: 27). Other weapons: ticks as they were */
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

/* ---------- the shotgun's pellets: spec h3/data-weapons.md DW-4, DW-14
("each pellet a separate hit"; 13 pellets landed at 2 wu, 7 at 3 wu, 6 at
5 wu). The disc's barrel reads 1 projectile a shot (DW-T1, its field name
inferred) and the spec gives no pellet count or cone: STAND-IN (builder
round 6, a question to the spec writer): 15 pellets, each in its own
random direction up to 6 deg off the aim (a uniform angle), fitted on
this engine: ~13 of 15 on the dummy at 2 wu, ~7 at 5 wu. The magazine still
loses one shell a shot (rounds per shot 1). */

enum
{
	SW_SHOTGUN_PELLETS = 15,
};
#define SW_SHOTGUN_CONE_DEGREES 6.0f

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

		if (!name || strcmp(name, "h2\\weapons\\h3_shotgun"))
			continue;
		definition = (struct weapon_definition *)tag_get('weap', tag_index);
		if (!definition || definition->weapon.triggers.count < 1)
			continue;
		trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
		trigger->projectiles_per_shot = SW_SHOTGUN_PELLETS;
		trigger->projectile_error_inner_cone_angle = 0.0f;
		trigger->projectile_error_angle_lower_bound = SW_SHOTGUN_CONE_DEGREES * 0.0174533f;
		trigger->projectile_error_angle_upper_bound = SW_SHOTGUN_CONE_DEGREES * 0.0174533f;
		trigger->projectile_distribution_angle = 0.0f;
		SET_FLAG(trigger->flags, _weapon_trigger_projectiles_have_identical_error_bit, FALSE);
		platform_log("h3 spec weapons: %s: %d pellets a shot, each up to %.1f deg off the aim (DW-4/DW-14 stand-in)", name,
			(int)SW_SHOTGUN_PELLETS, SW_SHOTGUN_CONE_DEGREES);
	}
}

/* ---------- a round's damage by the distance it flew: spec
h3/data-weapons.md DW-3, DW-4. The projectile's damage range (the disc's
"damage range", full..lower: DW-T3) - only the shotgun's and the mauler's
start past 0 - from the made projectile, else the table below */

static struct
{
	char const *name;
	real full, lower;   /* wu: full damage to `full`, the lower bound from `lower` */
} const sw_falloff[] =
{
	{ "h3_shotgun", 2.0f, 4.0f },           /* shotgun_bullet 2..4 (DW-T3), 10 -> 3 (DW-T4) */
	{ "h3_excavator", 2.5f, 5.0f },         /* (the mauler) excavator_shard 2.5..5, 7 -> 1.5 (data only) */
};

/* (projectiles.c projectile_collision) the impact damage's scale for a
round that hit at point: 1 at or before its damage range's near end, 0 (the
damage effect's minimum = the disc's lower bound) at or past its far end,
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

	if (!sw_on(_sw_falloff) || !(projectile = (struct projectile_datum *)object_try_and_get(projectile_index)))
		return scale;
	/* (the weapon that fired it: its owner's weapon in hand is not known
	here; the projectile's own name - h2\weapons\h3_<weapon> <part> - is) */
	name = tag_get_name(projectile->definition_index);
	if (!name || strncmp(name, "h2\\weapons\\h3_", 14))
		return scale;
	for (i = 0; i < (long)NUMBEROF(sw_falloff); i++)
	{
		size_t length = strlen(sw_falloff[i].name);

		if (!strncmp(name + 11, sw_falloff[i].name, length) && (name[11 + length] == ' ' || name[11 + length] == 0))
			break;
	}
	/* (DW-3: every other Halo 3 round full - this engine scales an impact by
	the projectile's speed between its initial and final velocity, which took
	the spike rifle's slowing spike from 9 to 7.8 at 2 wu and 5.2 at 5 wu) */
	if (i == (long)NUMBEROF(sw_falloff))
		return strstr(name, "h3_flamethrower") ? scale : 1.0f;   /* (the flamethrower: not in the spec's tables - the engine's) */
	flown = projectile->projectile.odometer + distance3d(&projectile->object.position, point);
	s = 1.0f - (flown - sw_falloff[i].full) / (sw_falloff[i].lower - sw_falloff[i].full);
	s = PIN(s, 0.0f, 1.0f);
	owner = object_try_and_get(projectile->object.owner_object_index);
	if (sw_log())
		platform_log("h3 spec falloff: %ld %s flew %.3f: scale %.3f%s", (long)game_time_get(), name, flown, s, owner ? "" : " (no owner)");
	return s;
}

/* (h3_spec_rules.c h3_spec_level_update, each update of a Halo 3 level) */
void h3_spec_weapons_update(void)
{
	if (sw_on(_sw_pellets))
		sw_pellets_apply();
}

/* ---------- the damage table on a Halo 3 character's body: spec
h3/data-weapons.md DW-2, data-characters.md DC-2 (h3_weapons.c writes each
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
