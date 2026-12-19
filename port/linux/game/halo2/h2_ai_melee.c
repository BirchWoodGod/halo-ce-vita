/*
H2_AI_MELEE.C

port, Halo 2 mode (h2-build10): an AI unit's melee strike as Halo 2's (spec
h2/combat-damage.md section 9, D-M1 .. D-M5; ai-elite.md round 9; answers.md
R9-2 - the owner's "an Elite meleeing me kills me in one hit").

Before (build9 and B.2): the engine's AI strike (units.c, at the made melee
animation's key frame: unit_cause_melee_damage) used the unit's own melee
effect unless its weapon said "non-players use melee damage" - the made
weapons never did, and the made Elite's own effect is the stock Halo CE
cyborg's (characters\cyborg\melee, ~1000 raw): 700 points on Normal, one
strike, as area damage (its own squad's Grunts too).

Here, on a Halo 2 level, for a unit with no player that holds a weapon with
Halo 2's melee (_weapon_h2_melee_bit, h2_weapons.c) - or holds nothing and
has the stock cyborg effect -, the engine's key-frame strike stands down
(h2_ai_melee_owns, the HALO2 hook in units.c beside Halo 3's Brute blow) and:
- D-M1: the effect is the held weapon's melee effect (the made plasma rifle's
  is Halo 2's strike_melee: lower 20 / upper 60, "lethal to the
  unsuspecting"); h2_weapons.c also sets "non-players use melee damage" on
  every made weapon with Halo 2's melee when it is loaded, so any other path
  of this engine's picks the same effect. Unarmed with the stock cyborg's
  effect: that effect scaled to elite_melee's upper value, 35 (INFERRED: an
  unarmed Elite was not measured; data-projectiles-damage.md table 2).
- D-M2: each application is the effect's upper value (scale 1 - the draw
  between the upper pair; the player's own strike keeps D-16's lower value,
  h2_damage.c) times this engine's enemy-damage difficulty factor (damage.c),
  through the normal shield / body rules.
- D-M3: applied at +18, +20 and +22 updates after the swing begins (the
  melee animation's first frame), each time only if the target is still in
  the strike: one target a time, the unit's own target if it is in the box,
  else the nearest enemy unit in it - never its own team (D-M7). The box:
  ahead of the striker's facing 0 .. 1.0 wu between origins (INFERRED: the
  hits came at 0.31-0.38 wu, the swing begins at 0.78), within 0.45 wu to
  either side (INFERRED) and 1.2 wu up or down (INFERRED).
- D-M4: the blow's direction is the striker's facing across the ground, so
  damage.c's Halo 2 "lethal to the unsuspecting" test (unit_unsuspecting_h2:
  the target's look and the blow pointing the same way) kills from behind.
- D-M5: the swing begins at 0.78 wu origin to origin (h2_ai_melee_reach, the
  HALO2 hook in action_charge.c) and the striker lunges: over the swing's
  first 18 updates it is carried toward its target, 0.45 wu in all, stopping
  0.32 wu short of it (h2_ai_melee_update; the made Elite graph's melee
  animation has no forward motion of its own - INFERRED shape, a steady
  0.025 wu a tick).

Audit M2 (2026-12-14): D-M2..D-M5's numbers are an armed Elite's. The weapon's effect (D-M1) is every AI's; the
0.78 wu reach, the lunge and the +18/+20/+22 schedule are the Elite's only (a character whose short name holds
"elite"). Any other AI with a Halo 2 weapon strikes once, at this engine's key frame, with the weapon's effect on the
one target in its strike (INFERRED: not measured). An unarmed Elite with the stock effect strikes as elite_melee
(upper 35, the spec's chain); any other unarmed unit keeps this engine's own strike. Audit L1: no strike or lunge
through anything solid; L2: a held animation frame does not repeat an application; L7: a restart starts afresh.

Campaign levels only: in a multiplayer game (a game engine running) an AI
unit's swing, reach and strike are the engine's own (h2_weapons.c's load-time
flag stays, so an armed one still strikes with its weapon's effect).

HALO_H2_AI_MELEE=0: as before (build9). HALO_H2_AI_MELEE_LOG=1: a line a swing
and a line an application (points to the shield and the body).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/props.h"
#include "ai/actor_definitions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "tag_files/tag_groups.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "physics/collisions.h"
#include "h2_level_fast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
void h3_phys_not_blast(boolean begin);

enum
{
	MELEE_SLOTS = 1024,
	MELEE_LUNGE_UPDATES = 18,
};
static short const melee_applications[3] = { 18, 20, 22 };
#define MELEE_REACH 0.78f
#define MELEE_LUNGE 0.45f
#define MELEE_LUNGE_STOP 0.32f
#define MELEE_BOX_AHEAD 1.0f
#define MELEE_BOX_SIDE 0.45f
#define MELEE_BOX_HEIGHT 1.2f
#define MELEE_UNARMED_UPPER 35.0f

static struct melee_slot
{
	long unit_index;
	unsigned long generation;   /* (audit L7: the scenario's generation - a restart is a new slot) */
	short last_frame;           /* (audit L2: a new swing only when the frame goes back) */
	short applied;              /* (bit k: application k done or passed) */
	real lunged;
} melee[MELEE_SLOTS];

static int melee_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *v = getenv("HALO_H2_AI_MELEE");

		on = !(v && atoi(v) == 0);
	}
	return on;
}

static int melee_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H2_AI_MELEE_LOG") && atoi(getenv("HALO_H2_AI_MELEE_LOG"));
	return log;
}

/* (h2_weapons.c, a made weapon loaded) whether its "non-players use melee damage" flag is set (D-M1) */
H2_ALIGN boolean h2_ai_melee_weapon_flag(void)
{
	return melee_on();
}

/* the held weapon's definition (else the first one carried), NULL for none */
static struct weapon_definition *melee_weapon(long unit_index, struct unit_datum *unit)
{
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	short k;

	/* (no weapon in hand this update - this engine's AI Elite has none current while it readies or swings at times
	(measured: weapon slot -1 at its own strikes) -: the first it carries; armed is armed) */
	for (k = 0; weapon_index == NONE && k < MAXIMUM_WEAPONS_PER_UNIT; k++)
		weapon_index = unit->unit.weapon_object_indices[k];
	return weapon_index != NONE && object_try_and_get(weapon_index) ? weapon_definition_get(weapon_get(weapon_index)->definition_index) : NULL;
}

/* the stock Halo CE cyborg's own melee effect (the made Elite's) */
static boolean melee_stock_effect(long effect)
{
	char const *name = effect != NONE ? tag_get_name(effect) : NULL;

	return name && strstr(name, "cyborg") != NULL;
}

/* (audit M2) the striker the spec measured: an Elite (D-M1..D-M5 are an armed Elite's; other characters keep this
engine's swing timing and reach, with the weapon's effect - D-M1's choice is general) */
static boolean melee_elite(struct unit_datum const *unit)
{
	char const *name = tag_get_name(unit->definition_index);

	return name && strstr(name, "elite") != NULL;
}

/* the effect this unit's strike uses here and the multiplier to it, NONE: not this module's */
static long melee_effect(long unit_index, struct unit_datum *unit, real *multiplier)
{
	struct weapon_definition *weapon = melee_weapon(unit_index, unit);
	struct unit_definition *definition = unit_definition_get(unit->definition_index);

	*multiplier = 1.0f;
	if (weapon)
	{
		if (TEST_FLAG(weapon->weapon.flags, _weapon_h2_melee_bit) && weapon->weapon.melee_attack_damage.index != NONE)
			return weapon->weapon.melee_attack_damage.index;
		return NONE;
	}
	/* (unarmed: the spec's chain names the made Elite's own elite_melee - upper 35, data-projectiles-damage.md table 2 -
	in place of the stock cyborg's; any other unarmed unit keeps this engine's own strike, audit M2) */
	if (melee_elite(unit) && melee_stock_effect(definition->unit.melee_damage.index))
	{
		struct damage_effect_definition *effect = (struct damage_effect_definition *)tag_get('jpt!', definition->unit.melee_damage.index);

		if (effect->damage.damage_upper_bound > 0.0f)
			*multiplier = MELEE_UNARMED_UPPER / effect->damage.damage_upper_bound;
		return definition->unit.melee_damage.index;
	}
	return NONE;
}

static boolean melee_applies(long unit_index, struct unit_datum **unit_out)
{
	struct object_datum *object;
	struct unit_datum *unit;
	real multiplier;

	if (!melee_on() || !h2_rules_level_fast() || game_engine_running())
		return FALSE;
	object = object_try_and_get(unit_index);
	if (!object || !TEST_FLAG(_object_mask_unit, object->object.type))
		return FALSE;
	unit = (struct unit_datum *)object;
	if (unit->unit.player_index != NONE || unit->unit.actor_index == NONE)
		return FALSE;
	if (unit_out)
		*unit_out = unit;
	return melee_effect(unit_index, unit, &multiplier) != NONE;
}

static long melee_find_target(long unit_index, struct unit_datum *unit, struct actor_datum *actor);
static void melee_apply(long unit_index, struct unit_datum *unit, long target_index, short application, long tick);

/* (units.c, the melee animation's key frame) TRUE: the engine's own strike stands down for this unit. An Elite's strike
is applied by h2_ai_melee_update on D-M3's schedule; any other AI with a Halo 2 weapon strikes once here, at this
engine's key frame, with the weapon's effect (D-M1) on the one target in its strike (audit M2: its timing, reach and
lunge were not measured - INFERRED: this engine's) */
H2_ALIGN boolean h2_ai_melee_owns(
	long unit_index)
{
	struct unit_datum *unit;
	long target;

	if (!melee_applies(unit_index, &unit))
		return FALSE;
	if (melee_elite(unit))
		return TRUE;
	target = melee_find_target(unit_index, unit, actor_get(unit->unit.actor_index));
	if (target != NONE)
		melee_apply(unit_index, unit, target, -1, (long)game_time_get());
	else if (melee_log())
		platform_log("h2 ai melee: tick %ld unit %lx (%s) key-frame strike meets no one", (long)game_time_get(),
			(unsigned long)unit_index, tag_get_name(unit->definition_index));
	return TRUE;
}

/* the unit an actor targets, NONE */
static long melee_target_unit(struct actor_datum *actor)
{
	if (actor->target.target_prop_index == NONE)
		return NONE;
	return prop_get(actor->target.target_prop_index)->unit_index;
}

/* (action_charge.c, whether to swing now) D-M5: within 0.78 wu, origin to origin, of the target; ENGINE: the engine's
own answer where this is not the module's */
H2_ALIGN boolean h2_ai_melee_reach(
	long actor_index,
	real distance,
	real engine_range)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct unit_datum *unit;
	struct object_datum *target;
	long target_index;
	real dx, dy, dz;

	if (!melee_applies(actor->meta.unit_index, &unit) || !melee_elite(unit))
		return distance < engine_range;
	target_index = melee_target_unit(actor);
	target = target_index != NONE ? object_try_and_get(target_index) : NULL;
	if (!target)
		return distance < engine_range;
	dx = target->object.position.x - unit->object.position.x;
	dy = target->object.position.y - unit->object.position.y;
	dz = target->object.position.z - unit->object.position.z;
	return dx * dx + dy * dy + dz * dz < MELEE_REACH * MELEE_REACH;
}

/* where OTHER lies in the striker's box: TRUE in it, *AHEAD its distance ahead */
static boolean melee_in_box(struct unit_datum *unit, struct object_datum *other, real *ahead)
{
	real fx = unit->object.forward.i, fy = unit->object.forward.j, fl = sqrtf(fx * fx + fy * fy);
	real dx = other->object.position.x - unit->object.position.x, dy = other->object.position.y - unit->object.position.y;
	real dz = other->object.position.z - unit->object.position.z, side;

	if (fl < 1e-4f)
		return FALSE;
	fx /= fl, fy /= fl;
	*ahead = dx * fx + dy * fy;
	side = -dx * fy + dy * fx;
	return *ahead >= 0.0f && *ahead <= MELEE_BOX_AHEAD && fabsf(side) <= MELEE_BOX_SIDE && fabsf(dz) <= MELEE_BOX_HEIGHT;
}

/* (audit L1) nothing solid between the striker and the target: a line from body centre to body centre that meets no
structure and no other object (a wall, a door, an intact pane) */
static boolean melee_clear(long unit_index, struct unit_datum *unit, long target_index)
{
	struct object_datum *target = object_try_and_get(target_index);
	struct collision_result collision;
	real_vector3d line;

	if (!target)
		return FALSE;
	vector_from_points3d(&unit->object.bounding_sphere_center, &target->object.bounding_sphere_center, &line);
	if (!collision_test_vector(_collision_test_for_projectiles_flags, &unit->object.bounding_sphere_center, &line, unit_index, &collision))
		return TRUE;
	if (collision.type != _collision_result_object)
		return FALSE;
	return collision.object_index == target_index || object_get(collision.object_index)->object.parent_object_index == target_index;
}

/* the one unit the strike meets, NONE */
static long melee_find_target(long unit_index, struct unit_datum *unit, struct actor_datum *actor)
{
	long preferred = melee_target_unit(actor), best = NONE;
	real best_ahead = 0.0f, ahead;
	struct object_iterator iterator;
	struct object_datum *other;

	if (preferred != NONE && (other = object_try_and_get(preferred)) != NULL &&
		!TEST_FLAG(other->object.damage_flags, _object_dead_bit) && melee_in_box(unit, other, &ahead) &&
		melee_clear(unit_index, unit, preferred))
	{
		return preferred;
	}
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((other = object_iterator_next(&iterator)) != NULL)
	{
		if (iterator.index == unit_index || TEST_FLAG(other->object.damage_flags, _object_dead_bit) ||
			other->object.parent_object_index != NONE || other->object.owner_team_index == NONE ||
			!game_team_is_enemy(unit->object.owner_team_index, other->object.owner_team_index) ||
			!melee_in_box(unit, other, &ahead) || !melee_clear(unit_index, unit, iterator.index))
		{
			continue;
		}
		if (best == NONE || ahead < best_ahead)
			best = iterator.index, best_ahead = ahead;
	}
	return best;
}

static void melee_apply(long unit_index, struct unit_datum *unit, long target_index, short application, long tick)
{
	struct object_datum *target = object_get(target_index);
	struct damage_data data;
	real multiplier, fx = unit->object.forward.i, fy = unit->object.forward.j, fl = sqrtf(fx * fx + fy * fy);
	long effect = melee_effect(unit_index, unit, &multiplier);
	real shield = target->object.shield_vitality, body = target->object.body_vitality;
	real most_shield = object_get_maximum_shield_vitality(target_index, FALSE);
	real most_body = object_get_maximum_body_vitality(target_index, FALSE);

	if (effect == NONE || fl < 1e-4f)
		return;
	damage_data_new(&data, effect);
	SET_FLAG(data.flags, _damage_area_of_effect_bit, TRUE);
	data.location = unit->object.location;
	data.owner_object_index = unit_index;
	data.owner_team_index = unit->object.owner_team_index;
	data.owner_player_index = NONE;
	data.origin = target->object.bounding_sphere_center;
	data.epicenter = unit->object.bounding_sphere_center;
	data.direction.i = fx / fl;
	data.direction.j = fy / fl;
	data.direction.k = 0.0f;
	data.scale = 1.0f;
	data.multiplier = multiplier;
	h3_phys_not_blast(TRUE);
	object_cause_damage(&data, target_index, NONE, NONE, NONE, NULL);
	h3_phys_not_blast(FALSE);
	if (melee_log())
	{
		platform_log("h2 ai melee: tick %ld unit %lx application %d (+%d) with %s (weapon slot %d) hits %s %lx at %.2f wu: shield %.3f -> %.3f (%.1f points), "
			"body %.3f -> %.3f (%.1f points)%s; side effect %d, look.blow %.2f", tick, (unsigned long)unit_index, (int)application + 1,
			application >= 0 ? (int)melee_applications[application] : -1, tag_get_name(effect), (int)unit->unit.current_weapon_index,
			tag_get_name(target->definition_index), (unsigned long)target_index,
			sqrtf((target->object.position.x - unit->object.position.x) * (target->object.position.x - unit->object.position.x) +
				(target->object.position.y - unit->object.position.y) * (target->object.position.y - unit->object.position.y)),
			shield, target->object.shield_vitality, (shield - target->object.shield_vitality) * most_shield,
			body, target->object.body_vitality, (body - target->object.body_vitality) * most_body,
			TEST_FLAG(target->object.damage_flags, _object_dead_bit) ? " (dead)" : "",
			(int)((struct damage_effect_definition *)tag_get('jpt!', effect))->damage.side_effect,
			TEST_FLAG(_object_mask_unit, target->object.type) ? ((struct unit_datum *)target)->unit.looking_vector.i * data.direction.i +
				((struct unit_datum *)target)->unit.looking_vector.j * data.direction.j : 0.0f);
	}
}


#if !defined(HALO_RELEASE) && !defined(HALO_VITA)
/* ---------- tests only (audit L3: not in a release or Vita build): HALO_H2_AI_MELEE_TEST=front|back (spec combat-damage.md section 9's set-up, staged): every
HALO_H2_AI_MELEE_TEST_EVERY updates (default 150) the nearest Elite this module drives is put 0.78 wu in front of the
standing player (front: where he looks; back: behind him, facing his back) facing him, and its swing begun
(unit_melee_attack_begin - the strike's rules, not the AI's choice to strike, D-M6); the player refilled before each
swing unless HALO_H2_AI_MELEE_TEST_REFILL=0 (what one strike does to one life) */
long local_player_get_player_index(short local_player_index);

static long melee_test_unit = NONE;

/* (tests) the staged Elite kept where the spec's set-up has it while its strike lands (updates 14-22 of the swing): 0.35 wu
in front of / behind the player's look of that moment (the referee's r9m_n_back turned the look away every tick; the
harness player looks about) */
static void melee_test_hold(long unit_index, struct unit_datum *unit, short frame)
{
	char const *mode = getenv("HALO_H2_AI_MELEE_TEST");
	long player_index = local_player_get_player_index(0);
	long player_unit = player_index != NONE ? player_get(player_index)->unit_index : NONE;
	struct unit_datum *player = player_unit != NONE ? (struct unit_datum *)object_try_and_get(player_unit) : NULL;
	real lx, ly, ll, sign;
	real_point3d at;

	if (!mode || unit_index != melee_test_unit || frame < 14 || frame > 22 || !player)
		return;
	lx = player->unit.looking_vector.i, ly = player->unit.looking_vector.j, ll = sqrtf(lx * lx + ly * ly);
	if (ll < 1e-4f)
		return;
	lx /= ll, ly /= ll;
	sign = !strcmp(mode, "back") ? -1.0f : 1.0f;
	at = player->object.position;
	at.x += sign * lx * 0.35f, at.y += sign * ly * 0.35f, at.z += 0.02f;
	object_set_position(unit_index, &at, NULL, NULL);
	unit->object.forward.i = -sign * lx, unit->object.forward.j = -sign * ly, unit->object.forward.k = 0.0f;
}

static void melee_test(long tick)
{
	static char const *mode = (char const *)-1;
	static long every = 0, last = -100000;
	long player_index, player_unit, best = NONE;
	real best_d = 1e30f;
	struct object_datum *player;
	struct data_iterator iterator;
	struct actor_datum *actor;
	real lx, ly, ll, sign;
	real_point3d at;
	real_vector2d face;

	if (mode == (char const *)-1)
	{
		mode = getenv("HALO_H2_AI_MELEE_TEST");
		every = getenv("HALO_H2_AI_MELEE_TEST_EVERY") ? atol(getenv("HALO_H2_AI_MELEE_TEST_EVERY")) : 150;
	}
	if (!mode || tick < last + every || tick < last)
		return;
	player_index = local_player_get_player_index(0);
	player_unit = player_index != NONE ? player_get(player_index)->unit_index : NONE;
	player = player_unit != NONE ? object_try_and_get(player_unit) : NULL;
	if (!player || TEST_FLAG(player->object.damage_flags, _object_dead_bit))
		return;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;
		real dx, dy, dz, d;

		if (actor->meta.unit_index == NONE || !melee_applies(actor->meta.unit_index, &unit) || unit->object.parent_object_index != NONE ||
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || !strstr(tag_get_name(unit->definition_index), "elite") ||
			!game_team_is_enemy(unit->object.owner_team_index, player->object.owner_team_index))
		{
			continue;
		}
		dx = unit->object.position.x - player->object.position.x;
		dy = unit->object.position.y - player->object.position.y;
		dz = unit->object.position.z - player->object.position.z;
		d = dx * dx + dy * dy + dz * dz;
		if (d < best_d)
			best_d = d, best = actor->meta.unit_index;
	}
	if (best == NONE)
		return;
	last = tick;
	melee_test_unit = best;
	lx = ((struct unit_datum *)player)->unit.looking_vector.i, ly = ((struct unit_datum *)player)->unit.looking_vector.j;
	ll = sqrtf(lx * lx + ly * ly);
	if (ll < 1e-4f)
		return;
	lx /= ll, ly /= ll;
	sign = !strcmp(mode, "back") ? -1.0f : 1.0f;
	at = player->object.position;
	at.x += sign * lx * MELEE_REACH;
	at.y += sign * ly * MELEE_REACH;
	at.z += 0.05f;
	object_set_position(best, &at, NULL, NULL);
	object_get(best)->object.translational_velocity.i = object_get(best)->object.translational_velocity.j = 0.0f;
	face.i = -sign * lx, face.j = -sign * ly;
	if (!getenv("HALO_H2_AI_MELEE_TEST_REFILL") || atoi(getenv("HALO_H2_AI_MELEE_TEST_REFILL")))
	{
		player->object.shield_vitality = 1.0f;
		player->object.body_vitality = 1.0f;
	}
	platform_log("h2 ai melee test: tick %ld %s: unit %lx put %.2f wu %s the player (%.2f %.2f %.2f), swing %s; player shield %.3f body %.3f",
		tick, mode, (unsigned long)best, MELEE_REACH, sign > 0 ? "in front of" : "behind", at.x, at.y, at.z,
		unit_melee_attack_begin(best, FALSE, &face) ? "begun" : "refused", player->object.shield_vitality, player->object.body_vitality);
}

#else
static void melee_test(long tick) { (void)tick; }
static void melee_test_hold(long unit_index, struct unit_datum *unit, short frame) { (void)unit_index; (void)unit; (void)frame; }
#endif

/* (h2_ai.c, h2_ai_update: once an update) every Elite in its melee swing: the lunge and the applications */
H2_ALIGN void h2_ai_melee_update(
	void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long tick;

	if (!melee_on() || !h2_rules_level_fast() || game_engine_running())
		return;
	tick = (long)game_time_get();
	melee_test(tick);
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long unit_index = actor->meta.unit_index, absolute, swing, target_index;
		struct unit_datum *unit;
		struct melee_slot *m;
		short frame, k;

		if (unit_index == NONE || !melee_applies(unit_index, &unit) || !melee_elite(unit) || unit->object.parent_object_index != NONE ||
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			(unit->unit.animation.state != _unit_state_melee_attack && unit->unit.animation.state != _unit_state_melee_airborne &&
			unit->unit.animation.state != _unit_state_leap_melee))
		{
			continue;
		}
		absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index);
		if (absolute < 0 || absolute >= MELEE_SLOTS)
			continue;
		m = &melee[absolute];
		frame = unit->object.animation.state.frame_index;
		swing = tick - frame;
		if (m->unit_index != unit_index || m->generation != halo_scenario_generation || frame < m->last_frame)
		{
			m->unit_index = unit_index;
			m->generation = halo_scenario_generation;
			m->applied = 0;
			m->lunged = 0.0f;
			if (melee_log())
			{
				long t = melee_target_unit(actor);
				struct object_datum *o = t != NONE ? object_try_and_get(t) : NULL;

				platform_log("h2 ai melee: tick %ld unit %lx (%s) swings (frame %d) at %.2f wu", tick, (unsigned long)unit_index,
					tag_get_name(unit->definition_index), (int)frame, o ? sqrtf(
					(o->object.position.x - unit->object.position.x) * (o->object.position.x - unit->object.position.x) +
					(o->object.position.y - unit->object.position.y) * (o->object.position.y - unit->object.position.y)) : -1.0f);
			}
		}
		m->last_frame = frame;
		/* (D-M5: the lunge, toward its target over the first 18 updates; audit L1: not through anything solid) */
		target_index = melee_target_unit(actor);
		if (frame < MELEE_LUNGE_UPDATES && m->lunged < MELEE_LUNGE && target_index != NONE && object_try_and_get(target_index) &&
			melee_clear(unit_index, unit, target_index))
		{
			struct object_datum *target = object_get(target_index);
			real dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
			real d = sqrtf(dx * dx + dy * dy), step = MIN(MELEE_LUNGE / (real)MELEE_LUNGE_UPDATES, MELEE_LUNGE - m->lunged);

			if (d - step < MELEE_LUNGE_STOP)
				step = d - MELEE_LUNGE_STOP;
			if (step > 0.0f && d > 1e-4f)
			{
				real_point3d to = unit->object.position;

				to.x += dx / d * step;
				to.y += dy / d * step;
				object_set_position(unit_index, &to, NULL, NULL);
				m->lunged += step;
			}
		}
		melee_test_hold(unit_index, unit, frame);
		for (k = 0; k < (short)NUMBEROF(melee_applications); k++)
		{
			long hit;

			if ((m->applied >> k) & 1 || frame < melee_applications[k])
				continue;
			m->applied |= (short)(1 << k);
			if (frame > melee_applications[k] + 1)
				continue;
			hit = melee_find_target(unit_index, unit, actor);
			if (hit != NONE)
				melee_apply(unit_index, unit, hit, k, tick);
			else if (melee_log())
				platform_log("h2 ai melee: tick %ld unit %lx application %d (+%d) meets no one", tick, (unsigned long)unit_index,
					(int)k + 1, (int)melee_applications[k]);
		}
	}
}
