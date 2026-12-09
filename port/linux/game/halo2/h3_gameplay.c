/*
H3_GAMEPLAY.C

port: Halo 3's gameplay rules where this engine's differ (gameplay round 1,
measured on the owner's disc in Xenia against this engine), and the round's
probe (tests only).

The rules:
- the player's vitality, stun and recharge: Halo 3's own (the player biped's
  hlmt new damage info - mp_masterchief's and masterchief's: body 45, shield
  70; shields stunned 5 s, then back in 2 s, linearly; the body stunned 10 s
  after body damage, then back at 0.2 of itself a second). The level is
  played on the kit's multiplayer cyborg (Halo CE's: 75 and 75, shields
  stunned 6 s and back in 4 s, no body recharge); h3_level.c reads Halo 3's
  values and h3_gameplay_player_rules_apply writes them into the cyborg's
  collision model; the body's recharge runs here (h3_gameplay_update), as
  Halo 2's does in h2_damage.c on a Halo 2 level. Xenia (Guardian, a frag
  at the feet, the game's own shield and body fractions read from its
  memory): shields 0 and body 35/45 at the blast, the shields' recharge from
  5.1 s after it at 1/60 a tick (2.0 s to full), the body's from 10.3 s at
  0.0067 a tick (0.2 a second).
- a multiplayer spawn's grenades: the map's own player starting profile's
  (scnr 0x248 on the 360: 2 frags, no plasma, spike or firebomb on every
  multiplayer map), not the kit globals' frag maximum (4).

The probe (HALO_TEST_COMMANDS, through h3_equipment.c's "@equip"): the first
local player's state each tick (where, how fast, shields and body in points,
stun, crouch, air, the weapon's rounds and state, grenades) and the rules the
level was made with, so a scripted run can be set against the same run in
Xenia:
  @equip gp trace N        a line every N ticks (and on every vitality change); 0 off
  @equip gp stats          the player's rules as made (once)
  @equip gp hurt POINTS    POINTS of plain damage on the player (no effect, no direction)
  @equip gp heal           shields and body full
  @equip gp line           one line now
  @equip gp script FILE    FILE's "TICKS COMMAND" lines, each that many ticks on
  @equip gp armed FILE     the same, once the player holds a weapon in a game
  @equip gp hold B N       the pad's buttons B ("@aim pad"'s) held N game ticks
*/

#include "cseries.h"
#include "h3_gameplay.h"

#include "game/game_globals.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_model_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/unit_definitions.h"
#include "units/biped_definitions.h"

#include <stddef.h>
#include <string.h>

static void gp_write(unsigned char *at, float value)
{
	memcpy(at, &value, sizeof(value));
}

void h3_gameplay_player_rules_apply(
	unsigned char *collision_model,
	unsigned char *biped,
	struct h3_player_rules const *rules)
{
	unsigned char *r = collision_model + offsetof(struct collision_model, resistance);

	if (collision_model && rules->have_damage)
	{
		gp_write(r + offsetof(struct damage_resistance, maximum_body_vitality), rules->body);
		gp_write(r + offsetof(struct damage_resistance, port_body_minimum_stun_damage), rules->body_minimum_stun);
		gp_write(r + offsetof(struct damage_resistance, port_body_stun_time), rules->body_stun);
		/* (of the maximum, a tick: Halo 3's recharge time is the whole body's) */
		gp_write(r + offsetof(struct damage_resistance, port_body_recharge_velocity),
			rules->body_recharge > 0.0f ? 1.0f / (rules->body_recharge * TICKS_PER_SECOND) : 0.0f);
		gp_write(r + offsetof(struct damage_resistance, port_body_recharge_fraction), rules->body_fraction > 0.0f ? rules->body_fraction : 1.0f);
		gp_write(r + offsetof(struct damage_resistance, maximum_shield_vitality), rules->shield);
		gp_write(r + offsetof(struct damage_resistance, minimum_shield_stun_damage), rules->shield_minimum_stun);
		gp_write(r + offsetof(struct damage_resistance, shield_stun_time), rules->shield_stun);
		gp_write(r + offsetof(struct damage_resistance, shield_recharge_time), rules->shield_recharge);
		/* (what the tag's postprocess makes of the recharge time: the level's
		tags are made, not postprocessed) */
		gp_write(r + offsetof(struct damage_resistance, runtime_shield_recharge_velocity),
			rules->shield_recharge > 0.0f ? 1.0f / (rules->shield_recharge * TICKS_PER_SECOND) : 1.0f);
	}
	if (biped && rules->have_biped)
	{
		/* (this engine keeps the jump a tick's; the landings a second's, as Halo 2's are written, h2_biped.c) */
		if (rules->jump > 0.5f && rules->jump < 10.0f)
			gp_write(biped + offsetof(struct biped_definition, biped.jump_velocity), rules->jump / TICKS_PER_SECOND);
		if (rules->soft_landing > 0.0f && rules->hard_landing > rules->soft_landing && rules->hard_landing_maximum >= rules->hard_landing)
		{
			gp_write(biped + offsetof(struct biped_definition, biped.maximum_soft_landing_time), rules->soft_landing_time);
			gp_write(biped + offsetof(struct biped_definition, biped.maximum_hard_landing_time), rules->hard_landing_time);
			gp_write(biped + offsetof(struct biped_definition, biped.minimum_soft_landing_velocity), rules->soft_landing);
			gp_write(biped + offsetof(struct biped_definition, biped.minimum_hard_landing_velocity), rules->hard_landing);
			gp_write(biped + offsetof(struct biped_definition, biped.maximum_hard_landing_velocity), rules->hard_landing_maximum);
			gp_write(biped + offsetof(struct biped_definition, biped.death_hard_landing_velocity), rules->death_landing);
		}
		if (rules->camera_standing > 0.2f && rules->camera_standing < 2.0f && rules->camera_crouching > 0.1f && rules->camera_crouching <= rules->camera_standing)
		{
			gp_write(biped + offsetof(struct biped_definition, biped.standing_camera_height), rules->camera_standing);
			gp_write(biped + offsetof(struct biped_definition, biped.crouching_camera_height), rules->camera_crouching);
		}
		if (rules->height_standing > 0.2f && rules->height_standing < 2.0f && rules->height_crouching > 0.1f && rules->radius > 0.05f && rules->radius < 1.0f)
		{
			gp_write(biped + offsetof(struct biped_definition, biped.collision_height_standing), rules->height_standing);
			gp_write(biped + offsetof(struct biped_definition, biped.collision_height_crouching), rules->height_crouching);
			gp_write(biped + offsetof(struct biped_definition, biped.collision_radius), rules->radius);
		}
	}
}

/* ---------- gravity */

#include "physics/physics.h"
#include <stdlib.h>

void h3_gameplay_map_loaded(void)
{
	/* (gameplay round 2: the grenades' damage table multipliers on the
	Spartan, h3_weapons.c) */
	void h3_weapons_grenade_damage_apply(void);

	h3_weapons_grenade_damage_apply();
	if (getenv("HALO_H3_GRAVITY") && !atoi(getenv("HALO_H3_GRAVITY")))
		return;
	global_gravity = 4.1712594f / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
}

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void platform_log(char const *format, ...);

/* ---------- the body's recharge (Halo 3's: h2_damage.c's rule for Halo 2) */

static struct
{
	long scenario;
	unsigned long generation;
	long object[MAXIMUM_OBJECTS_PER_MAP];
	short stun_ticks[MAXIMUM_OBJECTS_PER_MAP];
	real last_body[MAXIMUM_OBJECTS_PER_MAP];
} gr = { NONE, ~0UL };

static struct damage_resistance const *gr_resistance(struct object_datum const *object)
{
	struct object_definition const *definition = object_definition_get(object->definition_index);

	if (definition->object.collision_model.index == NONE)
		return NULL;
	return &collision_model_definition_get(definition->object.collision_model.index)->resistance;
}

static void gr_update(void)
{
	extern unsigned long halo_map_generation;
	struct object_iterator iterator;
	struct object_datum *object;

	if (getenv("HALO_H3_BODY_RECHARGE") && !atoi(getenv("HALO_H3_BODY_RECHARGE")))
		return;
	if (gr.scenario != global_scenario_index || gr.generation != halo_map_generation)
	{
		long i;

		gr.scenario = global_scenario_index;
		gr.generation = halo_map_generation;
		for (i = 0; i < MAXIMUM_OBJECTS_PER_MAP; i++)
			gr.object[i] = NONE;
	}
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct damage_resistance const *r = gr_resistance(object);
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		real fraction;

		if (!r || r->port_body_recharge_velocity <= 0.0f || slot < 0 || slot >= MAXIMUM_OBJECTS_PER_MAP)
			continue;
		if (gr.object[slot] != iterator.index)
		{
			gr.object[slot] = iterator.index;
			gr.stun_ticks[slot] = 0;
			gr.last_body[slot] = object->object.body_vitality;
		}
		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.body_vitality <= 0.0f)
		{
			gr.last_body[slot] = object->object.body_vitality;
			continue;
		}
		/* (body damage past the minimum stuns it: the stun begins again) */
		if (object->object.body_vitality < gr.last_body[slot] - 1e-6f &&
			(gr.last_body[slot] - object->object.body_vitality) * object->object.maximum_body_vitality > r->port_body_minimum_stun_damage)
		{
			gr.stun_ticks[slot] = (short)(r->port_body_stun_time * TICKS_PER_SECOND + 0.5f);
		}
		fraction = r->port_body_recharge_fraction > 0.0f ? r->port_body_recharge_fraction : 1.0f;
		if (gr.stun_ticks[slot] > 0)
			gr.stun_ticks[slot]--;
		else if (object->object.body_vitality < fraction)
			object->object.body_vitality = MIN(fraction, object->object.body_vitality + r->port_body_recharge_velocity);
		gr.last_body[slot] = object->object.body_vitality;
	}
}

/* ---------- a reload's rounds in and its end (gameplay round 2) */

#include "models/model_animation_definitions.h"
#include "game/cheats.h"
#include "mcc_campaign.h"

boolean halo3_mode_active(void);

/* (weapons.c's own TU-local block element: the graph's first-person set) */
struct animation_graph_first_person_weapon_animations
{
	long unused1[4];
	struct tag_block animations;
};
struct animation_graph_weapon_animations
{
	long unused1[4];
	struct tag_block animations;
};

/* the ticks this engine's weapon spends between a reload's end and its next
round: its own (third-person) graph's primary chamber animation, played as
the magazine is chambered (the magnum's 4; none on the AR) */
static short rl_chamber_ticks(struct weapon_definition *definition)
{
	struct animation_graph *graph;
	struct animation_graph_weapon_animations *set;
	short index;

	if (definition->object.animation_graph.index == NONE)
		return 0;
	graph = animation_graph_definition_get(definition->object.animation_graph.index);
	if (graph->weapon_animations.count < 1)
		return 0;
	set = TAG_BLOCK_GET_ELEMENT(&graph->weapon_animations, 0, struct animation_graph_weapon_animations);
	if (!set || set->animations.count <= 5)
		return 0;
	index = animation_graph_animation_index_get(&set->animations)[5].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return 0;
	return TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation)->frame_count;
}

/* a weapon's Halo 3 reload frames: its first-person reload animation's (the
"reload while empty" one weapons.c times every reload by) length, key frame
(the rounds go in) and second key frame (h3_weapons.c keeps the reload's type
4 event there: the frame the weapon may fire again); FALSE if it has none, is
a shotgun (a round a reload) or the rule is off (HALO_H3_RELOAD_KEY=0) */
static boolean rl_frames(long weapon_index, short *frames, short *key, short *fire, short *end)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
	struct animation_graph *graph;
	struct animation_graph_first_person_weapon_animations *set;
	struct animation *animation;
	short index;

	if (!halo3_mode_active() || (getenv("HALO_H3_RELOAD_KEY") && !atoi(getenv("HALO_H3_RELOAD_KEY"))))
		return FALSE;
	if (definition->weapon.weapon_type == _weapon_type_shotgun ||
		definition->weapon.interface_definition.first_person_animations.index == NONE)
		return FALSE;
	graph = animation_graph_definition_get(definition->weapon.interface_definition.first_person_animations.index);
	if (graph->first_person_weapon_animations.count < 1)
		return FALSE;
	set = TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations, 0, struct animation_graph_first_person_weapon_animations);
	if (!set || set->animations.count <= _first_person_weapon_animation_reload_while_empty)
		return FALSE;
	index = animation_graph_animation_index_get(&set->animations)[_first_person_weapon_animation_reload_while_empty].animation_index;
	if (index == NONE || index >= graph->animations.count)
		return FALSE;
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);
	*frames = animation->frame_count;
	*key = animation->private_key_frame_index;
	*fire = animation->private_second_key_frame_index;
	*end = (short)(*fire - rl_chamber_ticks(definition));
	return *key > 0 && *end > *key && *fire < *frames;
}

/* Halo 3 (Xenia, the disc's own magazine timers read each tick: AR, BR,
magnum, carbine; work/h3-game2/results.md) puts the rounds in at the reload
animation's key frame (AR 34 of 58) and lets the weapon fire again at its
type 4 event (AR 52), the animation's rest cut short by the shot; this
engine put the rounds in and let it fire at the animation's end. The reload
(the magazine's reloading state) now ends so that the next round leaves on
the type 4 frame's tick, as the disc's did (ticks after the reload began:
needler 34, SMG 40, spiker 45, magnum 47, carbine 63 - each its type 4 frame
-; AR and BR 51, a tick before theirs, 52): this engine's reload end takes
the tick it ends on to chamber, and the weapon's own chamber animation's
ticks (the magnum 4), before it fires again. */
short h3_gameplay_reload_ticks(long weapon_index, short magazine_index, short ticks)
{
	short frames, key, fire, end;

	(void)magazine_index;
	if (!rl_frames(weapon_index, &frames, &key, &fire, &end) || ticks != frames)
		return ticks;
	return end;
}

/* each tick of a reload so shortened (weapons.c, the magazine reloading,
before its end is tested): on the tick its key frame is reached, the rounds
go in as weapons.c's reload end puts them (its end then moves none more).
The reload began the tick its timer was set and counted down that tick, so
tick n of it has the timer at original - 1 - n; the rounds go in at
n = key - 1, as Xenia's (AR: 33 ticks in, the timer at 24 of 57) */
void h3_gameplay_reload_update(long weapon_index, short magazine_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
	struct weapon_magazine *magazine = magazine_index >= 0 && magazine_index < 2 && magazine_index < definition->weapon.magazines.count ?
		&weapon->weapon.magazines[magazine_index] : NULL;
	struct weapon_magazine_definition *m;
	short frames, key, fire, end, rounds_to_load, rounds_loaded;

	if (!magazine || !rl_frames(weapon_index, &frames, &key, &fire, &end) || magazine->original_time != end ||
		magazine->state_timer != magazine->original_time - key)
		return;
	m = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, magazine_index, struct weapon_magazine_definition);
	/* (a magazine that wastes its rounds - flag 0 - left to the end: none of
	Halo 3's made weapons has it) */
	if (!m || TEST_FLAG(m->flags, 0))
		return;
	rounds_to_load = m->rounds_reloaded > magazine->rounds_total ? magazine->rounds_total : m->rounds_reloaded;
	rounds_loaded = (short)MIN(magazine->rounds_loaded + rounds_to_load, m->rounds_loaded_maximum);
	if (!(cheat.infinite_ammo || mcc_campaign_unlimited_ammo()) && TEST_FLAG(weapon->item.flags, 1))
		magazine->rounds_total = (short)(magazine->rounds_total - rounds_loaded + magazine->rounds_loaded);
	magazine->rounds_loaded = rounds_loaded;
}

/* ---------- a multiplayer spawn's grenades */

boolean h3_gameplay_starting_grenades(long *fragmentation, long *plasma)
{
	struct scenario *scenario = global_scenario_get();
	struct scenario_starting_profile const *profile;

	if (getenv("HALO_H3_START_GRENADES") && !atoi(getenv("HALO_H3_START_GRENADES")))
		return FALSE;
	if (!scenario || scenario->starting_profiles.count < 1)
		return FALSE;
	profile = TAG_BLOCK_GET_ELEMENT(&scenario->starting_profiles, 0, struct scenario_starting_profile);
	*fragmentation = MIN(*fragmentation, (long)profile->grenade_counts[0]);
	*plasma = MIN(*plasma, (long)profile->grenade_counts[1]);
	return TRUE;
}

#if !defined(HALO_RELEASE)

/* ---------- the probe */

static struct
{
	long every;
	long last_tick;
	real last_shield, last_body;
	long last_unit;
	char armed[256];            /* ("armed FILE": a script run once the player holds a weapon in a game) */
	long hold_buttons, hold_ticks; /* ("hold BUTTONS TICKS": the pad's buttons held that many game ticks) */
} gp = { 0, -1, -1.0f, -1.0f, NONE, "", 0, 0 };

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);

static void gp_script(char const *path)
{
	/* (its lines "TICKS COMMAND" each run that many ticks from now, through
	main.c's test commands) */
	void h2_range_inject(char const *command, long delay);
#undef fopen
	FILE *file = fopen(path, "r");
	char line[160];
	long delay, count = 0;
	int used;

	if (!file)
		platform_log("gp: script %s: not there", path);
	while (file && fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '#' || sscanf(line, "%ld %n", &delay, &used) < 1 || !line[used])
			continue;
		h2_range_inject(line + used, delay);
		count++;
	}
	if (file)
		fclose(file);
	platform_log("gp: script %s: %ld commands", path, count);
}

static struct unit_datum *gp_unit(long *unit_index)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *p = player_index != NONE ? player_try_and_get(player_index) : NULL;

	*unit_index = p ? p->unit_index : NONE;
	return p && p->unit_index != NONE ? unit_try_and_get(p->unit_index) : NULL;
}

static struct damage_resistance const *gp_resistance(long definition_index)
{
	struct object_definition const *definition = object_definition_get(definition_index);
	struct collision_model const *collision;

	if (definition->object.collision_model.index == NONE)
		return NULL;
	collision = (struct collision_model const *)tag_get('coll', definition->object.collision_model.index);
	return &collision->resistance;
}

static void gp_line(long unit_index, struct unit_datum *unit, char const *why)
{
	struct biped_datum *biped = (struct biped_datum *)unit;
	struct weapon_datum *weapon = NULL;
	short slot = unit->unit.current_weapon_index;
	real speed_xy = sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
		unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND;
	char weapon_text[160] = "none";

	if (slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE)
		weapon = weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
	if (weapon)
	{
		char const *name = tag_get_name(weapon->definition_index);
		char const *slash = name ? strrchr(name, '\\') : NULL;

		snprintf(weapon_text, sizeof(weapon_text), "%s ld %d tot %d mag %d/%d st %d/%d trig %d/%d rof %.2f err %.3f heat %.3f age %.3f",
			slash ? slash + 1 : name, (int)weapon->weapon.magazines[0].rounds_loaded, (int)weapon->weapon.magazines[0].rounds_total,
			(int)weapon->weapon.magazines[0].state, (int)weapon->weapon.magazines[0].state_timer, (int)weapon->weapon.state,
			(int)weapon->weapon.state_timer, (int)weapon->weapon.triggers[0].state, (int)weapon->weapon.triggers[0].state_timer,
			weapon->weapon.triggers[0].rate_of_fire, weapon->weapon.triggers[0].error, weapon->weapon.heat, weapon->weapon.age);
	}
	platform_log("gp %ld%s%s: pos %.3f %.3f %.3f vel %.3f %.3f %.3f xy %.3f | sh %.4f (%.2f) bo %.4f (%.2f) sstun %d bstun %d dead %d"
		" | crouch %.2f air %d aimz %.3f | w%d %s | gr %d %d %d %d cur %d", (long)game_time_get(), why[0] ? " " : "", why,
		unit->object.position.x, unit->object.position.y, unit->object.position.z,
		unit->object.translational_velocity.i * TICKS_PER_SECOND, unit->object.translational_velocity.j * TICKS_PER_SECOND,
		unit->object.translational_velocity.k * TICKS_PER_SECOND, speed_xy,
		unit->object.shield_vitality, unit->object.shield_vitality * unit->object.maximum_shield_vitality,
		unit->object.body_vitality, unit->object.body_vitality * unit->object.maximum_body_vitality,
		(int)unit->object.shield_stun_ticks, (int)unit->unit.body_stun_ticks,
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? 1 : 0,
		unit->object.type == _object_type_biped ? biped->biped.crouch : 0.0f,
		unit->object.type == _object_type_biped ? (int)biped->biped.airborne_ticks : -1, unit->unit.aiming_vector.k,
		(int)slot, weapon_text,
		(int)unit->unit.grenade_counts[0], (int)unit->unit.grenade_counts[1],
		unit->object.type == _object_type_biped ? (int)biped->biped.opensauce_grenade_counts[0] : 0,
		unit->object.type == _object_type_biped ? (int)biped->biped.opensauce_grenade_counts[1] : 0,
		(int)unit->unit.current_grenade_index);
	/* (round 2: the vehicle he sits in - its position and speed) */
	if (unit->object.parent_object_index != NONE)
	{
		struct object_datum *vehicle = object_try_and_get(unit->object.parent_object_index);

		if (vehicle)
		{
			char const *name = tag_get_name(vehicle->definition_index), *slash = name ? strrchr(name, '\\') : NULL;
			real_vector3d const *v = &vehicle->object.translational_velocity;

			platform_log("gp %ld veh %s: pos %.3f %.3f %.3f speed %.3f xy %.3f", (long)game_time_get(), slash ? slash + 1 : name,
				vehicle->object.position.x, vehicle->object.position.y, vehicle->object.position.z,
				sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * TICKS_PER_SECOND, sqrtf(v->i * v->i + v->j * v->j) * TICKS_PER_SECOND);
		}
	}
	(void)unit_index;
}

static void gp_stats(long unit_index, struct unit_datum *unit)
{
	struct damage_resistance const *r = gp_resistance(unit->definition_index);
	struct game_globals *globals = scenario_get_game_globals();

	platform_log("gp stats: unit %s: maximum body %.2f shield %.2f", tag_get_name(unit->definition_index),
		unit->object.maximum_body_vitality, unit->object.maximum_shield_vitality);
	if (r)
		platform_log("gp stats: resistance: body %.2f (stun min %.2f time %.2f s, recharge %.5f a tick, fraction %.2f), shield %.2f (stun min %.2f,"
			" time %.2f s, recharge %.2f s, runtime %.5f a tick), friendly %.2f, flags %lx",
			r->maximum_body_vitality, r->port_body_minimum_stun_damage, r->port_body_stun_time, r->port_body_recharge_velocity,
			r->port_body_recharge_fraction, r->maximum_shield_vitality, r->minimum_shield_stun_damage, r->shield_stun_time,
			r->shield_recharge_time, r->runtime_shield_recharge_velocity, r->friendly_damage_resistance, (unsigned long)r->flags);
	if (unit->object.type == _object_type_biped)
	{
		struct biped_definition const *b = biped_definition_get(unit->definition_index);

		platform_log("gp stats: biped: jump %.3f, landing soft %.2f..hard %.2f..%.2f death %.2f (times %.2f %.2f), camera %.3f/%.3f, crouch %.2f s,"
			" height %.3f/%.3f radius %.3f, slope %.1f deg, moving turning %.2f",
			b->biped.jump_velocity, b->biped.minimum_soft_landing_velocity, b->biped.minimum_hard_landing_velocity,
			b->biped.maximum_hard_landing_velocity, b->biped.death_hard_landing_velocity, b->biped.maximum_soft_landing_time,
			b->biped.maximum_hard_landing_time, b->biped.standing_camera_height, b->biped.crouching_camera_height,
			b->biped.crouch_transition_time, b->biped.collision_height_standing, b->biped.collision_height_crouching,
			b->biped.collision_radius, b->biped.maximum_slope_angle * 57.29578f, b->biped.moving_turning_speed);
	}
	if (globals && globals->player_information.count > 0)
	{
		struct game_globals_player_information const *p =
			TAG_BLOCK_GET_ELEMENT(&globals->player_information, 0, struct game_globals_player_information);

		platform_log("gp stats: player information: walk %.3f, run forward %.3f backward %.3f sideways %.3f accel %.2f, sneak %.3f %.3f %.3f accel %.2f,"
			" airborne %.3f, mp multiplier %.3f, stun penalties %.2f %.2f %.2f, stun %.2f..%.2f s",
			p->walking_speed, p->run_forward_speed, p->run_backward_speed, p->run_sideways_speed, p->run_acceleration,
			p->sneak_forward_speed, p->sneak_backward_speed, p->sneak_sideways_speed, p->sneak_acceleration,
			p->airborne_acceleration, p->multiplayer_only_speed_muliplier, p->stun_movement_penalty, p->stun_turning_penalty,
			p->stun_jumping_penalty, p->minimum_stun_time, p->maximum_stun_time);
	}
	if (globals && globals->falling_damage.count > 0)
	{
		real const *f = (real const *)TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, char);

		/* (Halo CE's falling damage: harmful distance at 8 (two reals), runtime velocities at 0x8C) */
		platform_log("gp stats: falling: harmful distance %.2f..%.2f, runtime velocities max %.3f, damage %.3f..%.3f (a tick)",
			f[2], f[3], f[0x8C / 4], f[0x90 / 4], f[0x94 / 4]);
	}
	(void)unit_index;
}

static void gp_update(void)
{
	long unit_index, tick = (long)game_time_get();
	struct unit_datum *unit;
	boolean changed;

	/* (a hold kept up a game tick at a time: the pad's own hold counts its
	reads, several a tick and fewer when the frame rate falls) */
	if (gp.hold_ticks > 0)
	{
		gp.hold_ticks--;
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, (int)gp.hold_buttons, gp.hold_ticks > 0 ? 1000 : 0);
		if (!gp.hold_ticks)
			platform_log("gp %ld: hold %ld ends", tick, gp.hold_buttons);
	}
	if (gp.armed[0] && (unit = gp_unit(&unit_index)) != NULL && unit->unit.current_weapon_index >= 0 && tick > 30)
	{
		platform_log("gp %ld: armed script starts", tick);
		gp_script(gp.armed);
		gp.armed[0] = 0;
	}
	if (!gp.every)
		return;
	unit = gp_unit(&unit_index);
	/* (a unit just killed: the player has none any more, its last vitality is
	still this one's) */
	if (!unit && gp.last_unit != NONE && (unit = unit_try_and_get(gp.last_unit)) != NULL)
		unit_index = gp.last_unit;
	if (!unit)
		return;
	if (unit_index != gp.last_unit)
	{
		gp.last_unit = unit_index;
		gp.last_shield = gp.last_body = -1.0f;
		platform_log("gp %ld: unit %lx (%s)", tick, (unsigned long)unit_index, tag_get_name(unit->definition_index));
	}
	changed = gp.last_shield >= 0.0f && (fabsf(unit->object.shield_vitality - gp.last_shield) > 1e-6f ||
		fabsf(unit->object.body_vitality - gp.last_body) > 1e-6f);
	if (changed && (unit->object.shield_vitality < gp.last_shield - 1e-6f || unit->object.body_vitality < gp.last_body - 1e-6f))
		platform_log("gp %ld hit: shield -%.3f points, body -%.3f points", tick,
			(gp.last_shield - unit->object.shield_vitality) * unit->object.maximum_shield_vitality,
			(gp.last_body - unit->object.body_vitality) * unit->object.maximum_body_vitality);
	if (changed || tick - gp.last_tick >= gp.every || tick < gp.last_tick)
	{
		gp_line(unit_index, unit, changed ? "v" : "");
		gp.last_tick = tick;
	}
	gp.last_shield = unit->object.shield_vitality;
	gp.last_body = unit->object.body_vitality;
}

static boolean gp_test_command(char const *command)
{
	long unit_index, n = 0;
	struct unit_datum *unit;
	float points;

	if (strncmp(command, "@equip gp ", 10))
		return FALSE;
	command += 10;
	unit = gp_unit(&unit_index);
	if (sscanf(command, "trace %ld", &n) == 1)
	{
		gp.every = n;
		gp.last_tick = -1;
		platform_log("gp: trace every %ld ticks", n);
	}
	else if (!strncmp(command, "script ", 7))
		gp_script(command + 7);
	else if (sscanf(command, "hold %ld %ld", &gp.hold_buttons, &n) == 2)
	{
		/* (buttons as "@aim pad"'s: 1 RT, 2 LT, 8 A, 16 B, 64 Y, 128 X, 256 white/LB, 512 black/RB) */
		gp.hold_ticks = n;
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, (int)gp.hold_buttons, n > 0 ? 1000 : 0);
		platform_log("gp: hold %ld for %ld ticks", gp.hold_buttons, n);
	}
	else if (!strncmp(command, "armed ", 6))
	{
		snprintf(gp.armed, sizeof(gp.armed), "%s", command + 6);
		platform_log("gp: armed %s (run once the player holds a weapon)", gp.armed);
	}
	else if (!unit)
		platform_log("gp: %s: no player unit", command);
	else if (!strcmp(command, "stats"))
		gp_stats(unit_index, unit);
	else if (sscanf(command, "hurt %f", &points) == 1)
	{
		/* (plain points: off the shield first, the rest off the body, as a
		bullet of no material response would) */
		real shield = unit->object.shield_vitality * unit->object.maximum_shield_vitality;
		real left = points;

		if (shield > 0.0f)
		{
			real off = left < shield ? left : shield;

			unit->object.shield_vitality = (shield - off) / unit->object.maximum_shield_vitality;
			left -= off;
		}
		if (left > 0.0f && unit->object.maximum_body_vitality > 0.0f)
			unit->object.body_vitality = MAX(0.0f, unit->object.body_vitality - left / unit->object.maximum_body_vitality);
		platform_log("gp: hurt %.2f: shield %.4f body %.4f", points, unit->object.shield_vitality, unit->object.body_vitality);
	}
	else if (!strncmp(command, "blast ", 6))
	{
		/* ("blast NAME DISTANCE": the damage effect so named exploding that
		far in front of the player's feet, as a grenade's would) */
		char name[96] = "";
		float distance = 1.0f;
		struct tag_iterator tags;
		long tag_index, found = NONE;

		sscanf(command + 6, "%95s %f", name, &distance);
		/* ('+' for a space: "weapons\\frag+grenade\\explosion") */
		{
			char *c;

			for (c = name; *c; c++)
			{
				if (*c == '+')
					*c = ' ';
			}
		}
		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (strstr(tag_get_name(tag_index), name))
				found = tag_index;
		}
		if (found == NONE)
		{
			platform_log("gp: blast: no damage effect named %s; there are:", name);
			tag_iterator_new(&tags, 'jpt!');
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
				platform_log("gp: blast:   %s", tag_get_name(tag_index));
		}
		else
		{
			struct damage_data data;
			real_point3d at = unit->object.position;
			real dx = unit->unit.aiming_vector.i, dy = unit->unit.aiming_vector.j, d = sqrtf(dx * dx + dy * dy);

			if (d < 0.01f)
				dx = 1.0f, dy = 0.0f, d = 1.0f;
			at.x += dx / d * distance;
			at.y += dy / d * distance;
			damage_data_new(&data, found);
			data.origin = data.epicenter = at;
			data.location = unit->object.location;
			data.direction.i = data.direction.j = 0.0f;
			data.direction.k = -1.0f;
			area_of_effect_cause_damage(&data, NONE);
			platform_log("gp: blast %s %.2f from the feet (%.2f from the centre): shield %.4f body %.4f", tag_get_name(found), distance,
				(real)sqrt(distance3d(&at, &unit->object.bounding_sphere_center) * distance3d(&at, &unit->object.bounding_sphere_center)),
				unit->object.shield_vitality, unit->object.body_vitality);
		}
	}
	else if (!strncmp(command, "weapon ", 7))
	{
		/* ("weapon NAME": the weapon whose tag name holds NAME made at the
		player and given him in place of the one in hand, as a pickup) */
		boolean unit_drop_current_weapon(long unit_index, boolean force);
		struct tag_iterator tags;
		long tag_index, found = NONE;

		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;

			if (slash && !strcmp(slash + 1, command + 7))
				found = tag_index;
		}
		if (found == NONE)
			platform_log("gp: weapon %s: none", command + 7);
		else
		{
			struct object_placement_data data;
			long weapon_index;

			object_placement_data_new(&data, found, NONE);
			data.position = unit->object.position;
			weapon_index = object_new(&data);
			if (weapon_index != NONE)
			{
				unit_drop_current_weapon(unit_index, TRUE);
				platform_log("gp: weapon %s: %s", tag_get_name(found),
					unit_add_weapon_to_inventory(unit_index, weapon_index, TRUE) ? "given" : "not taken");
			}
		}
	}
	else if (!strncmp(command, "vehicle ", 8))
	{
		/* ("vehicle NAME": the vehicle whose tag name ends in NAME made 3 world
		units in front of the player and he put in its driver's seat - the
		first seat unit_find_nearby_seat gives him) */
		struct tag_iterator tags;
		long tag_index, found = NONE;

		tag_iterator_new(&tags, 'vehi');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;

			if (slash && !strcmp(slash + 1, command + 8))
				found = tag_index;
		}
		if (found == NONE)
			platform_log("gp: vehicle %s: none", command + 8);
		else
		{
			struct object_placement_data data;
			long vehicle_index;
			short seat = NONE;

			object_placement_data_new(&data, found, NONE);
			data.position = unit->object.position;
			data.position.x += unit->unit.aiming_vector.i * 3.0f;
			data.position.y += unit->unit.aiming_vector.j * 3.0f;
			data.position.z += 0.5f;
			data.forward.i = unit->unit.aiming_vector.i;
			data.forward.j = unit->unit.aiming_vector.j;
			data.forward.k = 0.0f;
			vehicle_index = object_new(&data);
			if (vehicle_index != NONE && unit_find_nearby_seat(unit_index, vehicle_index, &seat) != NONE && seat != NONE)
				platform_log("gp: vehicle %s: seat %d: %s", tag_get_name(found), (int)seat,
					unit_enter_seat(unit_index, vehicle_index, seat) ? "in" : "not in");
			else
				platform_log("gp: vehicle %s: made %lx, no seat (%d)", tag_get_name(found), (unsigned long)vehicle_index, (int)seat);
		}
	}
	else if (!strcmp(command, "heal"))
	{
		unit->object.shield_vitality = 1.0f;
		unit->object.body_vitality = 1.0f;
	}
	else if (!strcmp(command, "line"))
		gp_line(unit_index, unit, "now");
	else
		platform_log("gp: unknown \"%s\"", command);
	return TRUE;
}

#else

static void gp_update(void)
{
}

static boolean gp_test_command(char const *command)
{
	(void)command;
	return FALSE;
}

#endif

void h3_gameplay_update(void)
{
	/* (gameplay round 2: the grenades' damage table multipliers on the
	Spartan, h3_weapons.c - once a level, on its first tick, the level made
	and its globals loaded by then) */
	{
		extern unsigned long halo_map_generation;
		extern struct game_globals *global_game_globals;
		void h3_weapons_grenade_damage_apply(void);
		static unsigned long applied = ~0UL;

		if (applied != halo_map_generation && global_game_globals)
		{
			applied = halo_map_generation;
			h3_weapons_grenade_damage_apply();
		}
	}
	gr_update();
	gp_update();
}

boolean h3_gameplay_test_command(char const *command)
{
	return gp_test_command(command);
}

#else

void h3_gameplay_update(void)
{
}

boolean h3_gameplay_test_command(char const *command)
{
	(void)command;
	return FALSE;
}

boolean h3_gameplay_starting_grenades(long *fragmentation, long *plasma)
{
	(void)fragmentation;
	(void)plasma;
	return FALSE;
}

#endif
