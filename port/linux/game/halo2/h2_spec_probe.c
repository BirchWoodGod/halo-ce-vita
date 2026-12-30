/*
H2_SPEC_PROBE.C

port, TESTS ONLY (compiled out of release and Vita builds, as h2_range.c):
a probe of Halo 2's animation and vehicle timings. A script of pad presses
and commands keyed to game ticks, and a per-tick line of the first local
player's state, so a timing measured in the original Halo 2 game (its
animations' and vehicles' behaviour) can be checked in this engine with
a pad held as a player would hold it.

  HALO_H2_PROBE=<file>   lines "TICK COMMAND"; TICK counts from the first
                         tick the first local player has a living unit
                         (a hosted game's spawn, a level's start)
  commands:
    hold B N [LX LY RX RY]   the pad's buttons B (as "@aim pad"'s: 1 RT, 2 LT,
                             4 LS click, 8 A, 16 B, 32 RS click, 64 Y, 128 X,
                             256 white/LB, 512 black/RB) and sticks held N ticks
    trace N                  a "probe" line every tick for N ticks
    cmd TEXT                 a main.c test command now ("@weapon 0 smg" ...)
    spawn NAME [DIST]        the vehicle tag NAME made DIST wu ahead (default 4)
    face DEG                 the player's look turned to DEG (world yaw)
    lookdummy [DEG]          the player's look on the dummy (DEG to its left)
    vhurt POINTS             POINTS off the body of the vehicle he sits in
    vkill                    the vehicle he sits in destroyed (its body to 0)
    say TEXT                 a log line
  more commands:
    dummy NAME [DIST [TURN]] a biped DIST ahead, facing the player turned TURN
                             deg (0 faces him, 180 its back to him, 90 / -90 a side)
    seatdummy SEAT           the last dummy put in the last spawned vehicle's seat
    board [SEAT]             the player put in the last spawned vehicle's seat (0 the driver's)
    vsteer DEG N             for N ticks the look held DEG left of the nose of the vehicle he sits in
    lookveh                  the player's look on the last spawned vehicle
    vehhurt POINTS           POINTS off the last spawned vehicle's body (left above 0)
    vkillby                  the last spawned vehicle killed by damage owned by the player
    killme                   the player's unit killed (an act of god)
    goto X Y Z YAW [PITCH]   the player put at X Y Z facing YAW deg (PITCH up)
    scanhere [LENGTH]        the ground along 16 headings from the player (a flat lane)
    strafe SPEED HALF [V]    the last dummy walked side to side across the view (V 0: placed, no velocity)
    dummyhold [0]            the last dummy kept whole, each hit logged
    stopall                  the pad let go
    pack WHERE NAME [LOADED RESERVE AGE]   a new weapon whose tag's name ends in
                             NAME: R in the right hand in place of all the
                             player's weapons, L in the left hand, H holstered,
                             G on the ground at the player's feet; its rounds
                             and age (-1: as made)
    set WHERE LOADED RESERVE AGE           the same for a weapon held (R, L, H)
    p2 COMMAND               the command for the second player's unit (pack, set, hands; a host's)
    hands TEXT               a line: the weapon in each hand, the holstered ones
                             and the ones "pack" made that are on the ground or gone
  HALO_H2_PROBE_AI_SPEEDS=1 (with or without a probe file): every AI biped's
  speed per update by its base animation, summed per character and animation
  and logged every 600 ticks ("h2 probe ai speed")
*/

#if !defined(HALO_RELEASE) && !defined(HALO_VITA)

#include "cseries.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/players.h"
#include "game/player_control.h"
#include "items/weapons.h"
#include "items/projectile_definitions.h"
#include "physics/physics.h"
#include "units/unit_definitions.h"
#include "items/weapon_datum_flags.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "scenario/scenario.h"
#include "game/game_globals.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/dual_wield.h"
#include "units/bipeds.h"
#include "physics/collisions.h"
#include "models/model_animation_definitions.h"
#include "game/game_allegiance.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef fopen

void platform_log(char const *format, ...);
void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);
void h2_range_inject(char const *command, long delay);
struct player_control *player_control_get(short local_player_index);

enum { PROBE_MAXIMUM_LINES = 512 };

static struct
{
	int loaded;                 /* 0 not read, 1 read, -1 none */
	long start;                 /* the tick TICK 0 is (NONE: not yet) */
	unsigned long generation;
	int line_count, next;
	long tick[PROBE_MAXIMUM_LINES];
	char text[PROBE_MAXIMUM_LINES][160];
	long trace_until;
	long hold_until;
	real last_yaw;
	boolean have_yaw;
	long vehicle;               /* the last one spawned */
	long dummy;                 /* the last biped spawned (a target) */
	long grenade;               /* the player's thrown grenade, followed until it is gone */
	long grenade_since;
	real turn;                  /* (the next dummy's turn from facing the player) */
	real_vector3d dummy_facing; /* (held each update, as a unit's controller holds its facing: a hit's push turns it) */
	real_point3d last_vehicle_position;
	boolean have_vehicle_position;
	long fired;                 /* the last projectile "fire" made */
	real strafe_speed, strafe_half, strafe_at;   /* (strafe: the dummy's speed, how far each way, where it is now) */
	int strafe_way;
	real_point3d strafe_center;
	boolean strafe_velocity;    /* (its velocity set to the step's too; 0: placed only) */
	boolean dummy_hold;         /* (dummyhold: the dummy kept whole, each hit logged) */
	long steer_until;           /* (vsteer: the look held DEG off the vehicle's nose until then) */
	real steer_angle;
} pr = { 0, NONE, 0, 0, 0, { 0 }, { { 0 } }, NONE, NONE, 0.0f, FALSE, NONE, NONE, NONE, NONE, 0.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, FALSE, NONE,
	0.0f, 0.0f, 0.0f, 1, { 0.0f, 0.0f, 0.0f }, TRUE, FALSE, NONE, 0.0f };

static void probe_read(void)
{
	char const *path = getenv("HALO_H2_PROBE");
	FILE *file;
	char line[200];

	pr.loaded = -1;
	if (!path || !*path || !(file = fopen(path, "r")))
		return;
	while (fgets(line, sizeof(line), file) && pr.line_count < PROBE_MAXIMUM_LINES)
	{
		long t;
		int used = 0;

		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '#' || sscanf(line, "%ld %n", &t, &used) < 1 || !line[used])
			continue;
		pr.tick[pr.line_count] = t;
		snprintf(pr.text[pr.line_count], sizeof(pr.text[0]), "%s", line + used);
		pr.line_count++;
	}
	fclose(file);
	pr.loaded = 1;
	platform_log("h2 probe: %s: %d lines", path, pr.line_count);
}

static char const *probe_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "-";
}

static void probe_animation_name(long graph_index, struct animation_state const *state, char *out, size_t size)
{
	struct animation_graph *graph;

	snprintf(out, size, "-");
	if (graph_index == NONE || state->index < 0)
		return;
	graph = animation_graph_definition_get(graph_index);
	if (state->index < graph->animations.count)
		snprintf(out, size, "%s@%d", TAG_BLOCK_GET_ELEMENT(&graph->animations, state->index, struct animation)->name, (int)state->frame_index);
}

static unsigned long halo_map_generation_now(void)
{
	extern unsigned long halo_map_generation;

	return halo_map_generation;
}

static long probe_unit(void)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player ? player->unit_index : NONE;
}

static void probe_line(long tick, long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct weapon_datum *weapon = NULL;
	char base[72], action[72], overlay[72], vtext[600] = "";
	short slot;
	real speed, forward_speed, yaw;
	long graph;

	if (!unit)
		return;
	slot = unit->unit.current_weapon_index;
	if (slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != NONE)
		weapon = weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
	graph = unit->object.animation.animation_graph_index;
	probe_animation_name(graph, &unit->object.animation.state, base, sizeof(base));
	probe_animation_name(graph, &unit->unit.animation.action_animation, action, sizeof(action));
	probe_animation_name(graph, &unit->unit.animation.overlay_action_animation, overlay, sizeof(overlay));
	speed = sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
		unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND;
	forward_speed = (unit->object.translational_velocity.i * unit->object.forward.i +
		unit->object.translational_velocity.j * unit->object.forward.j) * TICKS_PER_SECOND;
	if (unit->object.parent_object_index != NONE)
	{
		struct object_datum *vehicle = object_try_and_get(unit->object.parent_object_index);

		if (vehicle)
		{
			real_vector3d const *v = &vehicle->object.translational_velocity;
			real vforward = (v->i * vehicle->object.forward.i + v->j * vehicle->object.forward.j + v->k * vehicle->object.forward.k) * TICKS_PER_SECOND;
			real rate = 0.0f;

			yaw = atan2f(vehicle->object.forward.j, vehicle->object.forward.i) * 57.29578f;
			if (pr.have_yaw)
			{
				rate = yaw - pr.last_yaw;
				while (rate > 180.0f)
					rate -= 360.0f;
				while (rate < -180.0f)
					rate += 360.0f;
				rate *= TICKS_PER_SECOND;
			}
			pr.last_yaw = yaw;
			pr.have_yaw = TRUE;
			{
				/* (the speed the vehicle really moved this update, from its position - the cap's proof -,
				along its forward and in all) */
				real dfwd = 0.0f, dall = 0.0f;
				real_point3d const *p = &vehicle->object.position;

				if (pr.have_vehicle_position)
				{
					real dx = p->x - pr.last_vehicle_position.x, dy = p->y - pr.last_vehicle_position.y, dz = p->z - pr.last_vehicle_position.z;

					dall = sqrtf(dx * dx + dy * dy + dz * dz) * TICKS_PER_SECOND;
					dfwd = (dx * vehicle->object.forward.i + dy * vehicle->object.forward.j + dz * vehicle->object.forward.k) * TICKS_PER_SECOND;
				}
				pr.last_vehicle_position = *p;
				pr.have_vehicle_position = TRUE;
				/* (the body's whole orientation appended - pitch (nose up +), roll (left side up +), the
				sideways speed, the forward and up vectors - so slip and roll can be read) */
				real_vector3d const *fv = &vehicle->object.forward, *uv = &vehicle->object.up;
				real_vector3d lv;
				long h2_vehicle_physics_contacts(long vehicle_index);

				cross_product3d(uv, fv, &lv);
				snprintf(vtext, sizeof(vtext), " | veh %s seat %d spd %.3f fwd %.3f moved %.3f mfwd %.3f vz %.3f yaw %.2f rate %.1f wz %.1f up %.2f fk %.2f body %.4f dead %d"
					" | pitch %.2f roll %.2f side %.3f f %.4f %.4f %.4f u %.4f %.4f %.4f contacts %ld at %.4f %.4f %.4f",
					probe_short_name(vehicle->definition_index), (int)unit->unit.parent_seat_index,
					sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * TICKS_PER_SECOND, vforward, dall, dfwd, v->k * TICKS_PER_SECOND, yaw, rate,
					vehicle->object.angular_velocity.k * TICKS_PER_SECOND * 57.29578f, vehicle->object.up.k, vehicle->object.forward.k,
					vehicle->object.body_vitality, TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? 1 : 0,
					asinf(fv->k < -1.0f ? -1.0f : fv->k > 1.0f ? 1.0f : fv->k) * 57.29578f, atan2f(lv.k, uv->k) * 57.29578f,
					(v->i * lv.i + v->j * lv.j + v->k * lv.k) * TICKS_PER_SECOND, fv->i, fv->j, fv->k, uv->i, uv->j, uv->k,
					h2_vehicle_physics_contacts(unit->object.parent_object_index), p->x, p->y, p->z);
			}
		}
	}
	else
		pr.have_yaw = FALSE, pr.have_vehicle_position = FALSE;
	{
		struct object_datum *dummy = pr.dummy != NONE ? object_try_and_get(pr.dummy) : NULL;

		if (dummy)
		{
			char danim[72];

			probe_animation_name(dummy->object.animation.animation_graph_index, &dummy->object.animation.state, danim, sizeof(danim));
			snprintf(vtext + strlen(vtext), sizeof(vtext) - strlen(vtext), " | dummy sh %.3f bo %.3f dead %d anim %s fwd %.2f %.2f z %.2f vz %.2f air %d hs %.2f",
				dummy->object.shield_vitality, dummy->object.body_vitality, TEST_FLAG(dummy->object.damage_flags, _object_dead_bit) ? 1 : 0, danim,
				dummy->object.forward.i, dummy->object.forward.j,
				dummy->object.position.z, dummy->object.translational_velocity.k * TICKS_PER_SECOND,
				dummy->object.type == _object_type_biped ? (TEST_FLAG(((struct biped_datum *)dummy)->biped.flags, _biped_airborne_bit) ? 1 : 0) : -1,
				sqrtf(dummy->object.translational_velocity.i * dummy->object.translational_velocity.i + dummy->object.translational_velocity.j * dummy->object.translational_velocity.j) * TICKS_PER_SECOND);
		}
	}
	if (unit->object.parent_object_index == NONE && pr.vehicle != NONE && object_try_and_get(pr.vehicle))
	{
		struct object_datum *spawned = object_get(pr.vehicle);

		snprintf(vtext + strlen(vtext), sizeof(vtext) - strlen(vtext), " | spawned %s body %.3f dead %d", probe_short_name(spawned->definition_index),
			spawned->object.body_vitality, TEST_FLAG(spawned->object.damage_flags, _object_dead_bit) ? 1 : 0);
	}
	if (unit->unit.grenade_object_index != NONE && unit->unit.grenade_object_index != pr.grenade)
	{
		pr.grenade = unit->unit.grenade_object_index;
		pr.grenade_since = tick;
		platform_log("h2 probe %ld: grenade %lx made", tick, (unsigned long)pr.grenade);
		{
			struct object_datum *grenade = object_try_and_get(pr.grenade);
			struct unit_definition const *thrower = unit_definition_get(unit->definition_index);

			if (grenade && grenade->object.type == _object_type_projectile)
			{
				struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', grenade->definition_index);

				real_point3d eye;

				unit_get_camera_position(unit_index, &eye);
				platform_log("h2 probe %ld: grenade eye %.4f %.4f %.4f thrower v %.4f %.4f %.4f", tick, eye.x, eye.y, eye.z, unit->object.translational_velocity.i,
					unit->object.translational_velocity.j, unit->object.translational_velocity.k);
				platform_log("h2 probe %ld: grenade %s: air gravity scale %.3f initial speed %.3f, world gravity %.5f wu/tick^2, the thrower's grenade velocity %.3f wu/s, aim %.3f %.3f %.3f",
					tick, probe_short_name(grenade->definition_index), definition->projectile.air_gravity_scale, definition->projectile.initial_velocity,
					global_gravity, thrower->unit.grenade_velocity, unit->unit.aiming_vector.i, unit->unit.aiming_vector.j, unit->unit.aiming_vector.k);
			}
		}
	}
	/* (the grenade followed: where it is and how fast, each update - its arc, its first landing) */
	if (pr.grenade != NONE && object_try_and_get(pr.grenade))
	{
		struct object_datum *grenade = object_get(pr.grenade);

		platform_log("h2 probe %ld: grenade at %.4f %.4f %.4f v %.4f %.4f %.4f", tick, grenade->object.position.x, grenade->object.position.y,
			grenade->object.position.z, grenade->object.translational_velocity.i, grenade->object.translational_velocity.j,
			grenade->object.translational_velocity.k);
	}
	if (pr.grenade != NONE && !object_try_and_get(pr.grenade))
	{
		platform_log("h2 probe %ld: grenade %lx gone (%ld ticks after it was made)", tick, (unsigned long)pr.grenade, tick - pr.grenade_since);
		pr.grenade = NONE;
	}
	platform_log("probe %ld: pos %.3f %.3f %.3f spd %.3f fwd %.3f thr %.2f %.2f ctl %lx | base %s act %s ov %s | w%d %s ld %d tot %d st %d/%d ms %d/%d | gr %d %d th %d | sh %.3f bo %.3f dead %d crouch %.2f%s | pvz %.3f | lk %.3f pt %.3f | zoom %d %d %d | heat %.3f oh %d age %.4f",
		tick, unit->object.position.x, unit->object.position.y, unit->object.position.z, speed, forward_speed, unit->unit.throttle.i,
		unit->unit.throttle.j, (unsigned long)unit->unit.control_flags, base, action, overlay, (int)slot,
		weapon ? probe_short_name(weapon->definition_index) : "-", weapon ? (int)weapon->weapon.magazines[0].rounds_loaded : -1,
		weapon ? (int)weapon->weapon.magazines[0].rounds_total : -1, weapon ? (int)weapon->weapon.state : -1,
		weapon ? (int)weapon->weapon.state_timer : -1, weapon ? (int)weapon->weapon.magazines[0].state : -1,
		weapon ? (int)weapon->weapon.magazines[0].state_timer : -1, (int)unit->unit.grenade_counts[0], (int)unit->unit.grenade_counts[1],
		(int)unit->unit.grenade_throw_state, unit->object.shield_vitality, unit->object.body_vitality,
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? 1 : 0,
		unit->object.type == _object_type_biped ? ((struct biped_datum *)unit)->biped.crouch : 0.0f, vtext,
		unit->object.translational_velocity.k * TICKS_PER_SECOND,
		/* (the camera's yaw, degrees - the look rate per update at any frame rate) */
		player_control_get(0)->desired_angles.yaw * 57.29578f,
		/* (the look's pitch, degrees: a weapon's climb a round, h2_recoil.c) */
		player_control_get(0)->desired_angles.pitch * 57.29578f,
		/* (hud1: the zoom - the player's control's level, the unit's desired and current) */
		(int)player_control_get(0)->zoom_level, (int)unit->unit.desired_zoom_level, (int)unit->unit.current_zoom_level,
		/* (the weapon's heat, overheated flag and age - a battery weapon's rounds and its overheat) */
		weapon ? weapon->weapon.heat : -1.0f, weapon ? (TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit) ? 1 : 0) : -1,
		weapon ? weapon->weapon.age : -1.0f);
	/* (the weapon's first trigger's error, 0..1: its spread's growth while
	firing - in a vehicle's seat with none in hand, the vehicle's gun's) */
	{
		struct weapon_datum *gun = weapon;

		if (!gun && unit->object.parent_object_index != NONE && object_try_and_get(unit->object.parent_object_index))
		{
			struct unit_datum *vehicle = unit_get(unit->object.parent_object_index);
			short at = vehicle->unit.current_weapon_index;
			long index = at >= 0 ? vehicle->unit.weapon_object_indices[at] : NONE;

			gun = index != NONE && object_try_and_get(index) ? weapon_get(index) : NULL;
		}
		if (gun)
			platform_log("probe %ld: error %.4f", tick, gun->weapon.triggers[0].error);
	}
	/* (each new projectile of the player's or of his vehicle's: its angle off
	that unit's aim, degrees - a gun's spread as fired) */
	{
		static long seen[64];
		static long seen_next;
		long shooter = unit->object.parent_object_index != NONE && object_try_and_get(unit->object.parent_object_index) ?
			unit->object.parent_object_index : unit_index;
		struct object_iterator projectiles;
		struct object_datum *object;

		object_iterator_new(&projectiles, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&projectiles)) != NULL)
		{
			long k, index = projectiles.index;
			real_vector3d direction = object->object.translational_velocity;
			real_vector3d const *aim = &unit_get(shooter)->unit.aiming_vector;
			real dot;

			if (object->object.owner_object_index != shooter && object->object.owner_object_index != unit_index)
				continue;
			for (k = 0; k < 64 && seen[k] != index; k++)
				;
			if (k < 64 || normalize3d(&direction) == 0.0f)
				continue;
			seen[seen_next++ % 64] = index;
			dot = direction.i * aim->i + direction.j * aim->j + direction.k * aim->k;
			platform_log("probe %ld: shot %s %.3f deg off the aim, direction %.6f %.6f %.6f", tick, probe_short_name(object->definition_index),
				(real)acos(PIN(dot, -1.0f, 1.0f)) * 57.29578f, direction.i, direction.j, direction.k);
		}
	}
}

static void probe_spawn(long unit_index, char const *name, real distance, tag group)
{
	struct tag_iterator tags;
	long tag_index, found = NONE;
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct object_placement_data placement;
	real dx, dy, d;

	tag_iterator_new(&tags, group);
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		if (strstr(tag_get_name(tag_index), name) && (found == NONE || !strncmp(tag_get_name(tag_index), "h2\\", 3)))
			found = tag_index;
	}
	if (found == NONE || !unit)
	{
		platform_log("h2 probe: spawn: no vehicle %s; there are:", name);
		tag_iterator_new(&tags, group);
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
			platform_log("h2 probe:   %s", tag_get_name(tag_index));
		return;
	}
	dx = unit->unit.aiming_vector.i, dy = unit->unit.aiming_vector.j, d = sqrtf(dx * dx + dy * dy);
	if (d < 0.01f)
		dx = 1.0f, dy = 0.0f, d = 1.0f;
	object_placement_data_new(&placement, found, NONE);
	placement.position = unit->object.position;
	placement.position.x += dx / d * distance;
	placement.position.y += dy / d * distance;
	placement.position.z += 0.3f;
	placement.forward.i = dx / d, placement.forward.j = dy / d, placement.forward.k = 0.0f;
	placement.up.i = 0.0f, placement.up.j = 0.0f, placement.up.k = 1.0f;
	if (group == 'vehi')
	{
		/* (it faces the way the player looks) */
		pr.vehicle = object_new(&placement);
	}
	else
	{
		/* (a target facing the player, turned pr.turn deg) */
		real c = cosf(pr.turn * 0.0174532925f), sn = sinf(pr.turn * 0.0174532925f), fi = -placement.forward.i, fj = -placement.forward.j;

		placement.forward.i = fi * c - fj * sn, placement.forward.j = fi * sn + fj * c;
		pr.dummy = object_new(&placement);
		pr.dummy_facing = placement.forward;
		if (pr.dummy != NONE)
		{
			struct unit_datum *made = unit_try_and_get(pr.dummy);

			/* (its facing and aim the same way, so its body stays turned) */
			if (made)
			{
				/* (an enemy of the player's - the lunge takes enemies only) */
				struct unit_datum *me = unit_try_and_get(unit_index);

				if (me && !game_team_is_enemy(me->object.owner_team_index, made->object.owner_team_index))
				{
					short t;

					for (t = 0; t < 10; t++)
					{
						if (game_team_is_enemy(me->object.owner_team_index, t))
						{
							platform_log("h2 probe: dummy team %d -> %d (the player's %d)", (int)made->object.owner_team_index, (int)t,
								(int)me->object.owner_team_index);
							made->object.owner_team_index = t;
							break;
						}
					}
				}
				made->unit.desired_facing_vector = placement.forward;
				made->unit.aiming_vector = placement.forward;
				made->unit.desired_aiming_vector = placement.forward;
				made->unit.looking_vector = placement.forward;
				made->unit.desired_looking_vector = placement.forward;
			}
			platform_log("h2 probe: dummy faces %.3f %.3f (turned %.0f from the player)", placement.forward.i, placement.forward.j, pr.turn);
		}
	}
	{
		struct object_datum *made = object_try_and_get(group == 'vehi' ? pr.vehicle : pr.dummy);

		platform_log("h2 probe: spawned %s: %lx at %.2f %.2f %.2f, vitality body %.1f shield %.1f", tag_get_name(found),
			(unsigned long)(group == 'vehi' ? pr.vehicle : pr.dummy), placement.position.x, placement.position.y, placement.position.z,
			made ? made->object.maximum_body_vitality : -1.0f, made ? made->object.maximum_shield_vitality : -1.0f);
	}
}

static long probe_packed[16];
static int probe_packed_count;

static void probe_weapon_set(long weapon_index, int loaded, int reserve, float age)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	if (!weapon)
		return;
	if (loaded >= 0)
		weapon->weapon.magazines[0].rounds_loaded = (short)loaded;
	if (reserve >= 0)
		weapon->weapon.magazines[0].rounds_total = (short)reserve;
	if (age >= 0.0f)
		weapon->weapon.age = age;
}

static long probe_weapon_at(long unit_index, char where)
{
	struct unit_datum *unit = unit_get(unit_index);
	short slot;

	if (where == 'R')
		return unit->unit.current_weapon_index != NONE ? unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	if (where == 'L')
		return dual_wield_left_weapon(unit_index);
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		if (slot != unit->unit.current_weapon_index && unit->unit.weapon_object_indices[slot] != NONE)
			return unit->unit.weapon_object_indices[slot];
	return NONE;
}

static void probe_pack(long unit_index, char const *text)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct object_placement_data placement;
	struct tag_iterator tags;
	char where = 0, name[64] = "";
	int loaded = -1, reserve = -1;
	float age = -1.0f;
	long tag_index, found = NONE, weapon;
	boolean done = TRUE;

	if (!unit || sscanf(text, " %c %63s %d %d %f", &where, name, &loaded, &reserve, &age) < 2)
		return;
	tag_iterator_new(&tags, 'weap');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
		if (!strcmp(probe_short_name(tag_index), name))
			found = tag_index;
	if (found == NONE)
	{
		platform_log("h2 probe: pack: no weapon %s", name);
		return;
	}
	object_placement_data_new(&placement, found, NONE);
	placement.position = unit->object.position;
	placement.position.z += 0.1f;
	weapon = object_new(&placement);
	probe_weapon_set(weapon, loaded, reserve, age);
	if (where == 'R')
	{
		/* (the ones made before go, so none is left in reach) */
		if (unit->unit.current_weapon_index != NONE && (tag_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index]) != NONE &&
			unit_drop_weapon(unit_index, tag_index))
		{
			object_delete(tag_index);
		}
		unit_delete_all_weapons(unit_index);
		while (probe_packed_count > 0)
			if (weapon_try_and_get(probe_packed[--probe_packed_count]))
				object_delete(probe_packed[probe_packed_count]);
		done = unit_add_weapon_to_inventory(unit_index, weapon, _unit_add_weapon_replace);
	}
	else if (where == 'L')
		done = dual_wield_give_left(unit_index, weapon);
	else if (where == 'H')
		done = unit_add_weapon_to_inventory(unit_index, weapon, _unit_add_weapon_normal);
	if (weapon != NONE && probe_packed_count < 16)
		probe_packed[probe_packed_count++] = weapon;
	platform_log("h2 probe: pack %c %s: %08lx %s", where, name, (unsigned long)weapon, done ? "done" : "REFUSED");
}

static void probe_hands(long tick, long unit_index, char const *text)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	char line[600];
	size_t n = 0;
	int i;
	short slot;

	if (!unit)
		return;
	line[0] = 0;
	for (i = 0; i < 2 + MAXIMUM_WEAPONS_PER_UNIT + probe_packed_count && n < sizeof(line) - 100; i++)
	{
		long w = NONE;
		char const *place;
		struct weapon_datum *weapon;

		if (i < 2)
			place = i ? "L" : "R", w = probe_weapon_at(unit_index, *place);
		else if (i < 2 + MAXIMUM_WEAPONS_PER_UNIT)
		{
			place = "hol";
			if (i - 2 == unit->unit.current_weapon_index || (w = unit->unit.weapon_object_indices[i - 2]) == NONE)
				continue;
		}
		else
		{
			w = probe_packed[i - 2 - MAXIMUM_WEAPONS_PER_UNIT];
			place = "ground";
			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT && unit->unit.weapon_object_indices[slot] != w; slot++)
				;
			if (slot < MAXIMUM_WEAPONS_PER_UNIT || w == dual_wield_left_weapon(unit_index))
				continue;
		}
		weapon = w != NONE ? weapon_try_and_get(w) : NULL;
		if (weapon)
			n += snprintf(line + n, sizeof(line) - n, "%s%s %s[%03lx] %d/%d a%.2f", n ? " | " : "", place, probe_short_name(weapon->definition_index),
				(unsigned long)w & 0xfff, (int)weapon->weapon.magazines[0].rounds_loaded, (int)weapon->weapon.magazines[0].rounds_total, weapon->weapon.age);
		else
			n += snprintf(line + n, sizeof(line) - n, "%s%s %s", n ? " | " : "", place, w == NONE ? "-" : "gone");
	}
	platform_log("h2 probe %ld: hands %s: %s", tick, text, line);
}

static void probe_command(long tick, long unit_index, char const *text)
{
	char word[16] = "";
	int used = 0;

	sscanf(text, "%15s %n", word, &used);
	platform_log("h2 probe %ld: %s", tick, text);
	if (!strcmp(word, "hold"))
	{
		long buttons = 0, n = 0;
		float s[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		sscanf(text + used, "%ld %ld %f %f %f %f", &buttons, &n, &s[0], &s[1], &s[2], &s[3]);
		test_input_hold_pad(s[0], s[1], s[2], s[3], (int)buttons, n > 0 ? 100000 : 0);
		pr.hold_until = n > 0 ? tick + n : NONE;
	}
	else if (!strcmp(word, "revert"))
	{
		/* (tests, hud1: the pause menu's REVERT TO LAST SAVE) */
		void main_revert_map(void);

		main_revert_map();
	}
	else if (!strcmp(word, "trace"))
		pr.trace_until = tick + atol(text + used);
	else if (!strcmp(word, "cmd"))
		h2_range_inject(text + used, 0);
	else if (!strcmp(word, "explode"))
	{
		/* (breakable glass: "explode NAME X Y Z" - the damage effect named NAME (a Halo 2
		level's own first) set off as area damage at the point, owned by no one) */
		struct tag_iterator tags;
		long tag_index, found = NONE;
		char name[96] = "";
		struct damage_data damage;
		real_point3d at;

		if (sscanf(text + used, "%95s %f %f %f", name, &at.x, &at.y, &at.z) == 4)
		{
			tag_iterator_new(&tags, 'jpt!');
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
			{
				char const *tag_name = tag_get_name(tag_index);

				if (strstr(tag_name, name) && (found == NONE || !strncmp(tag_name, "h2\\", 3)))
					found = tag_index;
			}
		}
		if (found != NONE)
		{
			damage_data_new(&damage, found);
			SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
			damage.epicenter = at;
			damage.origin = at;
			scenario_location_from_point(&damage.location, &at);
			platform_log("h2 probe: explode %s at %.2f %.2f %.2f", tag_get_name(found), at.x, at.y, at.z);
			area_of_effect_cause_damage(&damage, NONE);
		}
		else
		{
			platform_log("h2 probe: explode: no damage effect %s; the level's explosions:", name);
			tag_iterator_new(&tags, 'jpt!');
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
			{
				if (strstr(tag_get_name(tag_index), "xplosion"))
					platform_log("h2 probe:   jpt! %s", tag_get_name(tag_index));
			}
		}
	}
	else if (!strcmp(word, "fire"))
	{
		/* ("fire NAME OWNED": the projectile named NAME made 2 units ahead
		of the player the way it looks, the player's (OWNED 1) or no one's
		(0), and its speed logged, world units a second) */
		struct tag_iterator tags;
		long tag_index, found = NONE, made;
		char name[96] = "";
		long owned = 0;
		struct unit_datum *unit = unit_try_and_get(unit_index);
		struct object_placement_data placement;

		sscanf(text + used, "%95s %ld", name, &owned);
		/* (a '+' in NAME stands for a space) */
		{
			char *c;

			for (c = name; *c; c++)
				if (*c == '+')
					*c = ' ';
		}
		tag_iterator_new(&tags, 'proj');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *tag_name = tag_get_name(tag_index);

			if (strstr(tag_name, name) && (found == NONE || !strncmp(tag_name, "h2\\", 3)))
				found = tag_index;
		}
		if (found != NONE && unit)
		{
			object_placement_data_new(&placement, found, owned ? unit_index : NONE);
			placement.position = unit->object.position;
			placement.position.x += unit->unit.aiming_vector.i * 2.0f;
			placement.position.y += unit->unit.aiming_vector.j * 2.0f;
			placement.position.z += 0.6f + unit->unit.aiming_vector.k * 2.0f;
			placement.forward = unit->unit.aiming_vector;
			placement.up.i = 0.0f, placement.up.j = 0.0f, placement.up.k = 1.0f;
			made = object_new(&placement);
			if (made != NONE)
			{
				real_vector3d const *v = &object_get(made)->object.translational_velocity;

				platform_log("h2 probe: fire %s owned %ld: speed %.3f", tag_get_name(found), owned,
					sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * 30.0f);
				pr.fired = made;
			}
		}
		else
		{
			platform_log("h2 probe: fire: no projectile %s (unit %d); there are:", name, unit != NULL);
			tag_iterator_new(&tags, 'proj');
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
				platform_log("h2 probe:   %s", tag_get_name(tag_index));
		}
	}
	else if (!strcmp(word, "firespeed"))
	{
		/* (the speed of the last projectile "fire" made, now) */
		if (pr.fired != NONE && object_try_and_get(pr.fired))
		{
			real_vector3d const *v = &object_get(pr.fired)->object.translational_velocity;

			platform_log("h2 probe: firespeed %.3f", sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * 30.0f);
		}
		else
			platform_log("h2 probe: firespeed: gone");
	}
	else if (!strcmp(word, "spawn"))
	{
		char name[64] = "";
		float distance = 4.0f;

		sscanf(text + used, "%63s %f", name, &distance);
		probe_spawn(unit_index, name, distance, 'vehi');
	}
	else if (!strcmp(word, "scan"))
	{
		/* "scan X Y HEADING LENGTH STEP": the ground's height along a line (a test lane: a flat one) */
		float x = 0.0f, y = 0.0f, heading = 0.0f, length = 50.0f, step = 2.5f, d;

		sscanf(text + used, "%f %f %f %f %f", &x, &y, &heading, &length, &step);
		for (d = 0.0f; d <= length; d += step)
		{
			real_point3d top = { x + d * cosf(heading * 0.0174532925f), y + d * sinf(heading * 0.0174532925f), 200.0f };
			real_vector3d down = { 0.0f, 0.0f, -400.0f };
			struct collision_result result;

			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &down, NONE, &result))
				platform_log("h2 probe scan: %.1f %.2f %.2f ground %.3f normal z %.3f", d, top.x, top.y, result.point.z, result.plane.n.k);
			else
				platform_log("h2 probe scan: %.1f %.2f %.2f none", d, top.x, top.y);
		}
	}
	else if (!strcmp(word, "lookdummy"))
	{
		struct object_datum *dummy = pr.dummy != NONE ? object_try_and_get(pr.dummy) : NULL;
		struct unit_datum *unit = unit_try_and_get(unit_index);

		if (dummy && unit)
		{
			real_point3d eye = unit->object.position;
			real_vector3d look;

			eye.z += 0.6f;
			look.i = dummy->object.bounding_sphere_center.x - eye.x;
			look.j = dummy->object.bounding_sphere_center.y - eye.y;
			look.k = dummy->object.bounding_sphere_center.z - eye.z;
			/* (lookdummy DEG: that many degrees to the left of him, level) */
			real turn = (real)atof(text + used) * 0.0174532925f;

			if (turn != 0.0f)
			{
				real i = look.i * cosf(turn) - look.j * sinf(turn), j = look.i * sinf(turn) + look.j * cosf(turn);

				look.i = i, look.j = j;
			}
			if (normalize3d(&look) > 0.0f)
				player_control_set_facing(0, &look);
		}
	}
	else if (!strcmp(word, "goto"))
	{
		/* (goto X Y Z YAW: the player put there, facing YAW degrees, level) */
		float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f;
		struct unit_datum *unit = unit_try_and_get(unit_index);

		if (unit && sscanf(text + used, "%f %f %f %f %f", &x, &y, &z, &yaw, &pitch) >= 4)
		{
			real_point3d at = { x, y, z };
			real_vector3d look = { cosf(yaw * 0.0174532925f), sinf(yaw * 0.0174532925f), 0.0f };
			real_vector3d aim = { look.i * cosf(pitch * 0.0174532925f), look.j * cosf(pitch * 0.0174532925f), sinf(pitch * 0.0174532925f) };

			object_set_position(unit_index, &at, &look, NULL);
			unit->object.translational_velocity.i = unit->object.translational_velocity.j = unit->object.translational_velocity.k = 0.0f;
			player_control_set_facing(0, &aim);
		}
	}
	else if (!strcmp(word, "scanhere"))
	{
		/* (scanhere LENGTH: from the player's feet, the ground's highest and lowest along 16 headings, 1 wu apart) */
		struct unit_datum *unit = unit_try_and_get(unit_index);
		float length = 25.0f;
		int h;

		sscanf(text + used, "%f", &length);
		for (h = 0; unit && h < 16; h++)
		{
			real heading = (real)h * 22.5f * 0.0174532925f, d, low = 1000.0f, high = -1000.0f, reach = 0.0f;

			for (d = 1.0f; d <= length; d += 1.0f)
			{
				real_point3d top = { unit->object.position.x + d * cosf(heading), unit->object.position.y + d * sinf(heading), unit->object.position.z + 1.0f };
				real_vector3d down = { 0.0f, 0.0f, -3.0f }, across;
				struct collision_result result;

				/* (a wall on the way ends the lane) */
				vector_from_points3d(&unit->object.position, &top, &across);
				across.k = 0.0f;
				{
					real_point3d eye = unit->object.position;

					eye.z += 0.6f;
					across.i = top.x - eye.x, across.j = top.y - eye.y;
					if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &eye, &across, NONE, &result))
						break;
				}
				if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &top, &down, NONE, &result))
					break;
				low = MIN(low, result.point.z), high = MAX(high, result.point.z), reach = d;
			}
			platform_log("h2 probe scanhere: from %.2f %.2f %.2f heading %.1f clear %.0f wu, ground %.2f to %.2f", unit->object.position.x,
				unit->object.position.y, unit->object.position.z, (real)h * 22.5f, reach, low, high);
		}
	}
	else if (!strcmp(word, "strafe"))
	{
		/* (strafe SPEED HALF: the dummy walked side to side across the player's view, SPEED wu/s, HALF each way) */
		struct object_datum *dummy = pr.dummy != NONE ? object_try_and_get(pr.dummy) : NULL;
		float speed = 2.0f, half = 1.5f, moved = 1.0f;

		sscanf(text + used, "%f %f %f", &speed, &half, &moved);
		pr.strafe_velocity = moved != 0.0f;
		if (dummy)
		{
			pr.strafe_speed = speed;
			pr.strafe_half = half;
			pr.strafe_at = 0.0f;
			pr.strafe_way = 1;
			pr.strafe_center = dummy->object.position;
		}
	}
	else if (!strcmp(word, "dummyhold"))
		pr.dummy_hold = atoi(text + used) != 0 || !text[used];
	else if (!strcmp(word, "dummyv"))
	{
		/* (a vehicle as the target: its body logged as the dummy's) */
		char name[64] = "";
		float distance = 4.0f;
		long vehicle = pr.vehicle;

		sscanf(text + used, "%63s %f", name, &distance);
		probe_spawn(unit_index, name, distance, 'vehi');
		pr.dummy = pr.vehicle;
		pr.vehicle = vehicle;
	}
	else if (!strcmp(word, "dummy"))
	{
		char name[64] = "";
		float distance = 1.1f, turn = 0.0f;

		sscanf(text + used, "%63s %f %f", name, &distance, &turn);
		pr.turn = turn;
		probe_spawn(unit_index, name, distance, 'bipd');
		pr.turn = 0.0f;
	}
	else if (!strcmp(word, "seatdummy"))
	{
		boolean unit_enter_seat_ignoring_enemies(long unit_index, long target_unit_index, short seat_index);
		short seat = (short)atoi(text + used);
		boolean done = pr.dummy != NONE && pr.vehicle != NONE && object_try_and_get(pr.dummy) && object_try_and_get(pr.vehicle) &&
			unit_enter_seat_ignoring_enemies(pr.dummy, pr.vehicle, seat);

		platform_log("h2 probe: seatdummy %lx in %lx seat %d: %s", (unsigned long)pr.dummy, (unsigned long)pr.vehicle, (int)seat, done ? "seated" : "failed");
	}
	else if (!strcmp(word, "vsteer"))
	{
		/* (vsteer DEG N: for N ticks the player's look held DEG to the left of the nose of the vehicle he sits in - a
		steady steer, the wheels at the angle that look gives) */
		float angle = 0.0f;
		long ticks = 0;

		sscanf(text + used, "%f %ld", &angle, &ticks);
		pr.steer_angle = angle;
		pr.steer_until = tick + ticks;
	}
	else if (!strcmp(word, "board"))
	{
		/* (board [SEAT]: the player put in the last spawned vehicle's seat SEAT, 0 the driver's, at once) */
		boolean unit_enter_seat_ignoring_enemies(long unit_index, long target_unit_index, short seat_index);
		short seat = (short)atoi(text + used);
		boolean done = pr.vehicle != NONE && object_try_and_get(pr.vehicle) && unit_try_and_get(unit_index) &&
			unit_enter_seat_ignoring_enemies(unit_index, pr.vehicle, seat);

		platform_log("h2 probe: board %lx seat %d: %s", (unsigned long)pr.vehicle, (int)seat, done ? "seated" : "failed");
	}
	else if (!strcmp(word, "plasmaat"))
	{
		/* (a plasma grenade made 0.6 wu in front of the dummy's (or the spawned vehicle's, with
		"plasmaat veh") middle, flying into it at 6 wu/s, thrown by the player - it sticks) */
		struct tag_iterator tags;
		long tag_index, found = NONE, target = strstr(text + used, "veh") ? pr.vehicle : pr.dummy;
		struct object_datum *object;

		/* ("plasmaat player" - the first other player's unit, a network game's other machine) */
		if (strstr(text + used, "player"))
		{
			struct data_iterator players;
			struct player_datum *other;

			target = NONE;
			data_iterator_new(&players, player_data);
			while ((other = (struct player_datum *)data_iterator_next(&players)) != NULL)
			{
				if (other->unit_index != NONE && other->unit_index != unit_index && target == NONE)
					target = other->unit_index;
			}
		}
		object = target != NONE ? object_try_and_get(target) : NULL;
		struct unit_datum *unit = unit_try_and_get(unit_index);

		tag_iterator_new(&tags, 'proj');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *tag_name = tag_get_name(tag_index);

			if ((strstr(tag_name, "plasma_grenade") || strstr(tag_name, "plasma grenade")) && (found == NONE || !strncmp(tag_name, "h2\\", 3)))
				found = tag_index;
		}
		if (found == NONE)
		{
			tag_iterator_new(&tags, 'proj');
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
				platform_log("h2 probe:   proj %s", tag_get_name(tag_index));
		}
		if (found != NONE && object && unit)
		{
			struct object_placement_data placement;
			real_vector3d way;
			long grenade;

			way.i = object->object.bounding_sphere_center.x - unit->object.position.x;
			way.j = object->object.bounding_sphere_center.y - unit->object.position.y;
			way.k = 0.0f;
			normalize3d(&way);
			object_placement_data_new(&placement, found, unit_index);
			placement.position = object->object.bounding_sphere_center;
			placement.position.x -= way.i * 0.6f;
			placement.position.y -= way.j * 0.6f;
			placement.forward = way;
			placement.up.i = 0.0f, placement.up.j = 0.0f, placement.up.k = 1.0f;
			grenade = object_new(&placement);
			if (grenade != NONE)
			{
				struct object_datum *made = object_get(grenade);

				made->object.translational_velocity.i = way.i * 6.0f / TICKS_PER_SECOND;
				made->object.translational_velocity.j = way.j * 6.0f / TICKS_PER_SECOND;
				made->object.translational_velocity.k = 0.0f;
				made->object.owner_object_index = unit_index;
				made->object.owner_player_index = unit->unit.player_index;
				made->object.owner_team_index = unit->object.owner_team_index;
			}
			platform_log("h2 probe: plasmaat: %s %lx at %lx", tag_get_name(found), (unsigned long)grenade, (unsigned long)target);
		}
		else
			platform_log("h2 probe: plasmaat: no plasma grenade tag (%ld) or no target", found);
	}
	else if (!strcmp(word, "dummyteam"))
	{
		/* ("dummyteam ally" - the last dummy on the player's team, an ally) */
		struct object_datum *dummy = pr.dummy != NONE ? object_try_and_get(pr.dummy) : NULL;
		struct unit_datum *me = unit_try_and_get(unit_index);

		/* ("dummyteam enemy": another team than the player's) */
		if (dummy && me)
			dummy->object.owner_team_index = strstr(text + used, "enemy") ? (short)((me->object.owner_team_index + 1) % 8) : me->object.owner_team_index;
		platform_log("h2 probe %ld: dummy team %d (the player's %d)", tick, dummy ? (int)dummy->object.owner_team_index : -1,
			me ? (int)me->object.owner_team_index : -1);
	}
	else if (!strcmp(word, "dummyshield"))
	{
		/* (the last dummy's shield set to F of its maximum - 3.0 an overshield) */
		struct object_datum *dummy = pr.dummy != NONE ? object_try_and_get(pr.dummy) : NULL;

		if (dummy)
			dummy->object.shield_vitality = (real)atof(text + used);
		platform_log("h2 probe %ld: dummy shield %.2f (%s)", tick, dummy ? dummy->object.shield_vitality : -1.0f, dummy ? "set" : "no dummy");
	}
	else if (!strcmp(word, "vpush"))
	{
		/* (the last spawned vehicle sent along its forward at V wu/s - a vehicle run into a
		standing dummy without a driver's line to hold) */
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;
		real v = (real)atof(text + used);

		if (vehicle)
		{
			vehicle->object.translational_velocity.i = vehicle->object.forward.i * v / TICKS_PER_SECOND;
			vehicle->object.translational_velocity.j = vehicle->object.forward.j * v / TICKS_PER_SECOND;
			SET_FLAG(vehicle->object.flags, _object_at_rest_bit, FALSE);
		}
		platform_log("h2 probe %ld: vpush %.2f (%s)", tick, v, vehicle ? "sent" : "no vehicle");
	}
	else if (!strcmp(word, "overturn"))
	{
		/* (the last spawned vehicle turned over - on its roof, or on its side with "overturn side") */
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;

		if (vehicle)
		{
			real_point3d position = vehicle->object.position;
			real_vector3d up = vehicle->object.up, forward = vehicle->object.forward;

			if (strstr(text + used, "side"))
			{
				real_vector3d side;

				cross_product3d(&forward, &up, &side);
				up = side;
			}
			else
				up.i = -up.i, up.j = -up.j, up.k = -up.k;
			position.z += 1.0f;
			object_set_position(pr.vehicle, &position, &forward, &up);
			platform_log("h2 probe: overturned %lx: up %.2f %.2f %.2f", (unsigned long)pr.vehicle, up.i, up.j, up.k);
		}
	}
	else if (!strcmp(word, "nearveh"))
	{
		/* (the player moved to D wu (level) from the last spawned vehicle's centre, on his side of it) */
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;
		struct unit_datum *unit = unit_try_and_get(unit_index);
		float distance = 3.8f;

		sscanf(text + used, "%f", &distance);
		if (vehicle && unit && unit->object.parent_object_index == NONE)
		{
			real dx = unit->object.position.x - vehicle->object.bounding_sphere_center.x, dy = unit->object.position.y - vehicle->object.bounding_sphere_center.y;
			real d = sqrtf(dx * dx + dy * dy);
			real_point3d position;

			if (d > 0.01f)
			{
				position.x = vehicle->object.bounding_sphere_center.x + dx / d * distance;
				position.y = vehicle->object.bounding_sphere_center.y + dy / d * distance;
				position.z = unit->object.position.z + 0.2f;
				object_set_position(unit_index, &position, NULL, NULL);
				platform_log("h2 probe: nearveh: the player %.2f wu (level) from %lx's centre", distance, (unsigned long)pr.vehicle);
			}
		}
	}
	else if (!strcmp(word, "vsave") || !strcmp(word, "vload") || !strcmp(word, "vlift") || !strcmp(word, "vlook"))
	{
		/* the vehicle the player sits in: "vsave" its place kept, "vload" put back there at rest, "vlift DZ"
		lifted DZ wu straight up, level, at rest (drop tests), each with its force model's state forgotten (a vehicle
		just boarded); "vlook" the player's look turned to its heading (to look along a test lane) */
		static real_point3d saved_position;
		static real_vector3d saved_forward, saved_up;
		static boolean saved;
		static long saved_vehicle = NONE;
		struct unit_datum *unit = unit_try_and_get(unit_index);
		long vehicle_index = unit ? unit->object.parent_object_index : NONE;
		struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
		void h2_vehicle_physics_forget(long vehicle_index);

		/* (thrown out by a flip: back in the saved vehicle's driver's seat, put back first) */
		if (!vehicle && unit && saved && !strcmp(word, "vload") && saved_vehicle != NONE && object_try_and_get(saved_vehicle))
		{
			object_set_position(saved_vehicle, &saved_position, &saved_forward, &saved_up);
			if (unit_enter_seat(unit_index, saved_vehicle, 0))
			{
				vehicle_index = saved_vehicle;
				vehicle = object_get(saved_vehicle);
			}
		}
		if (vehicle && !strcmp(word, "vsave"))
		{
			saved_vehicle = vehicle_index;
			saved_position = vehicle->object.position;
			saved_forward = vehicle->object.forward;
			saved_up = vehicle->object.up;
			saved = TRUE;
		}
		else if (vehicle && !strcmp(word, "vlook"))
		{
			real_vector3d facing = vehicle->object.forward;

			facing.k = 0.0f;
			if (normalize3d(&facing) > 0.01f)
				player_control_set_facing(0, &facing);
		}
		else if (vehicle && (saved || !strcmp(word, "vlift")))
		{
			real_point3d at = vehicle->object.position;
			real_vector3d forward = vehicle->object.forward, up = { 0.0f, 0.0f, 1.0f };

			if (!strcmp(word, "vload"))
				at = saved_position, forward = saved_forward, up = saved_up;
			else
			{
				forward.k = 0.0f;
				normalize3d(&forward);
				at.z += (real)atof(text + used);
			}
			object_set_position(vehicle_index, &at, &forward, &up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			h2_vehicle_physics_forget(vehicle_index);
			vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
		}
		platform_log("h2 probe %ld: %s: %s", tick, word, vehicle ? "done" : "not in a vehicle");
	}
	else if (!strcmp(word, "lookveh"))
	{
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;
		struct unit_datum *unit = unit_try_and_get(unit_index);

		if (vehicle && unit)
		{
			real_point3d eye = unit->object.position;
			real_vector3d look;

			eye.z += 0.6f;
			/* (its body low, under the riders: its origin + 0.4) */
			look.i = vehicle->object.position.x - eye.x;
			look.j = vehicle->object.position.y - eye.y;
			look.k = vehicle->object.position.z + 0.4f - eye.z;
			if (normalize3d(&look) > 0.0f)
				player_control_set_facing(0, &look);
		}
	}
	else if (!strcmp(word, "vehhurt"))
	{
		/* (POINTS off the body of the last spawned vehicle, not to 0: the kill left to real damage) */
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;
		real points = (real)atof(text + used);

		if (vehicle && vehicle->object.maximum_body_vitality > 0.0f)
			vehicle->object.body_vitality = MAX(0.01f, vehicle->object.body_vitality - points / vehicle->object.maximum_body_vitality);
		platform_log("h2 probe: vehhurt: body %.3f", vehicle ? vehicle->object.body_vitality : -1.0f);
	}
	else if (!strcmp(word, "vkillby"))
	{
		/* (the last spawned vehicle destroyed through the damage path, the player its attacker: a kill-instantly damage
		owned by him - the riders rule's credited path, which a script's kill no longer takes) */
		struct object_datum *vehicle = pr.vehicle != NONE ? object_try_and_get(pr.vehicle) : NULL;
		struct unit_datum *unit = unit_try_and_get(unit_index);
		struct spec_falling { long unused0[2]; real lower, upper; struct tag_reference falling_damage; };
		struct spec_falling const *falling = scenario_get_game_globals()->falling_damage.count > 0 ?
			TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->falling_damage, 0, struct spec_falling) : NULL;

		if (vehicle && unit && falling && falling->falling_damage.index != NONE)
		{
			struct damage_data damage;

			damage_data_new(&damage, falling->falling_damage.index);
			damage.scale = 1.0f;
			SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
			damage.owner_object_index = unit_index;
			damage.owner_player_index = unit->unit.player_index;
			damage.owner_team_index = unit->object.owner_team_index;
			object_cause_damage(&damage, pr.vehicle, NONE, NONE, NONE, NULL);
		}
		platform_log("h2 probe: vkillby: %s dead %d", vehicle ? probe_short_name(vehicle->definition_index) : "-",
			vehicle && TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? 1 : 0);
	}
	else if (!strcmp(word, "p2"))
	{
		struct data_iterator iterator;
		struct player_datum *player;
		int n = 0;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			if (++n == 2 && player->unit_index != NONE && strncmp(text + used, "p2", 2))
				probe_command(tick, player->unit_index, text + used);
	}
	else if (!strcmp(word, "pack"))
		probe_pack(unit_index, text + used);
	else if (!strcmp(word, "hands"))
		probe_hands(tick, unit_index, text + used);
	else if (!strcmp(word, "set"))
	{
		char where = 0;
		int loaded = -1, reserve = -1;
		float age = -1.0f;

		if (unit_try_and_get(unit_index) && sscanf(text + used, " %c %d %d %f", &where, &loaded, &reserve, &age) >= 2)
			probe_weapon_set(probe_weapon_at(unit_index, where), loaded, reserve, age);
	}
	else if (!strcmp(word, "killme"))
		unit_kill(unit_index);
	else if (!strcmp(word, "stopall"))
	{
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, 0, 0);
		pr.hold_until = NONE;
	}
	else if (!strcmp(word, "face"))
	{
		real yaw = (real)atof(text + used) * 0.0174532925f;
		real_vector3d look = { cosf(yaw), sinf(yaw), 0.0f };

		player_control_set_facing(0, &look);
	}
	else if (!strcmp(word, "vhurt") || !strcmp(word, "vkill"))
	{
		struct unit_datum *unit = unit_try_and_get(unit_index);
		struct object_datum *vehicle = unit && unit->object.parent_object_index != NONE ? object_try_and_get(unit->object.parent_object_index) : NULL;

		if (!vehicle)
			platform_log("h2 probe: %s: not in a vehicle", word);
		else if (!strcmp(word, "vkill"))
		{
			unit_kill(unit->object.parent_object_index);
			platform_log("h2 probe: vkill: %s body %.3f dead %d", probe_short_name(vehicle->definition_index), vehicle->object.body_vitality,
				TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? 1 : 0);
		}
		else
		{
			real points = (real)atof(text + used);

			if (vehicle->object.maximum_body_vitality > 0.0f)
				vehicle->object.body_vitality = MAX(0.0f, vehicle->object.body_vitality - points / vehicle->object.maximum_body_vitality);
		}
	}
}

void h2_spec_probe_update(void)
{
	long unit_index, tick = (long)game_time_get();
	struct unit_datum *unit;
	extern unsigned long halo_map_generation;

	if (!pr.loaded)
		probe_read();
	if (pr.loaded < 0)
		return;
	if (pr.generation != halo_map_generation)
	{
		pr.generation = halo_map_generation;
		pr.start = NONE;
		pr.next = 0;
		pr.trace_until = NONE;
		pr.hold_until = NONE;
		pr.steer_until = NONE;
	}
	unit_index = probe_unit();
	unit = unit_try_and_get(unit_index);
	if (pr.start == NONE)
	{
		if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			return;
		pr.start = tick;
		platform_log("h2 probe: tick 0 = game tick %ld", tick);
	}
	tick -= pr.start;
	if (pr.steer_until != NONE && tick < pr.steer_until && unit && unit->object.parent_object_index != NONE)
	{
		struct object_datum *vehicle = object_try_and_get(unit->object.parent_object_index);

		if (vehicle)
		{
			real yaw = atan2f(vehicle->object.forward.j, vehicle->object.forward.i) + pr.steer_angle * 0.0174532925f;
			real_vector3d facing = { cosf(yaw), sinf(yaw), 0.0f };

			player_control_set_facing(0, &facing);
		}
	}
	{
		/* (the dummy's facing held - this engine's push turns a biped to face the way it is pushed, and a dummy has
		no controller to turn it back) */
		struct unit_datum *dummy = pr.dummy != NONE ? unit_try_and_get(pr.dummy) : NULL;

		/* (no longer by default - a Halo 2 biped keeps its facing now
		(PUSH), so the probe shows what a living body does; HALO_H2_PROBE_HOLD_DUMMY=1 holds it as before) */
		static int hold = -1;

		if (hold < 0)
			hold = getenv("HALO_H2_PROBE_HOLD_DUMMY") && atoi(getenv("HALO_H2_PROBE_HOLD_DUMMY"));
		if (hold && dummy && dummy->object.type == _object_type_biped && dummy->object.parent_object_index == NONE && !TEST_FLAG(dummy->object.damage_flags, _object_dead_bit) &&
			(pr.dummy_facing.i != 0.0f || pr.dummy_facing.j != 0.0f))
		{
			dummy->object.forward = pr.dummy_facing;
			dummy->unit.desired_facing_vector = pr.dummy_facing;
			dummy->unit.desired_aiming_vector = pr.dummy_facing;
			dummy->unit.aiming_vector = pr.dummy_facing;
		}
	}
	{
		struct unit_datum *dummy = pr.dummy != NONE ? unit_try_and_get(pr.dummy) : NULL;

		/* (strafe: across the view - along the dummy's left, it faces the player - its velocity the step's) */
		if (dummy && pr.strafe_speed > 0.0f && !TEST_FLAG(dummy->object.damage_flags, _object_dead_bit))
		{
			real step = pr.strafe_speed / TICKS_PER_SECOND;
			real_vector3d left;
			real_point3d at;

			if ((pr.strafe_at + step * (real)pr.strafe_way) * (real)pr.strafe_way > pr.strafe_half)
				pr.strafe_way = -pr.strafe_way;
			pr.strafe_at += step * (real)pr.strafe_way;
			cross_product3d(global_up3d, &dummy->object.forward, &left);
			if (normalize3d(&left) > 0.0f)
			{
				at.x = pr.strafe_center.x + left.i * pr.strafe_at;
				at.y = pr.strafe_center.y + left.j * pr.strafe_at;
				at.z = dummy->object.position.z;
				object_set_position(pr.dummy, &at, NULL, NULL);
				dummy->object.translational_velocity.i = pr.strafe_velocity ? left.i * step * (real)pr.strafe_way : 0.0f;
				dummy->object.translational_velocity.j = pr.strafe_velocity ? left.j * step * (real)pr.strafe_way : 0.0f;
			}
		}
		/* (dummyhold: each hit logged, the dummy made whole again) */
		if (dummy && pr.dummy_hold && !TEST_FLAG(dummy->object.damage_flags, _object_dead_bit) &&
			(dummy->object.shield_vitality < 1.0f || dummy->object.body_vitality < 1.0f))
		{
			platform_log("h2 probe %ld: hit shield %.4f body %.4f", tick, 1.0f - dummy->object.shield_vitality, 1.0f - dummy->object.body_vitality);
			dummy->object.shield_vitality = 1.0f;
			dummy->object.body_vitality = 1.0f;
		}
	}
	if (pr.hold_until != NONE && tick >= pr.hold_until)
	{
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, 0, 0);
		pr.hold_until = NONE;
		platform_log("h2 probe %ld: released", tick);
	}
	while (pr.next < pr.line_count && pr.tick[pr.next] <= tick)
		probe_command(tick, unit_index, pr.text[pr.next++]);
}

/* (every biped's death: its animation from the killing update on, 90 updates) */
static struct { long object; long died; char last[72]; } probe_deaths[24];

static void probe_deaths_update(long tick)
{
	struct object_iterator iterator;
	struct object_datum *object;
	int k;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		boolean dead = TEST_FLAG(object->object.damage_flags, _object_dead_bit) != 0;
		int free_slot = -1, found = -1;

		for (k = 0; k < 24; k++)
		{
			if (probe_deaths[k].object == iterator.index)
				found = k;
			else if (free_slot < 0 && (probe_deaths[k].object == 0 || tick - probe_deaths[k].died > 200))
				free_slot = k;
		}
		if (dead && found < 0 && free_slot >= 0 && object->object.animation.state.index >= 0)
		{
			found = free_slot;
			probe_deaths[found].object = iterator.index;
			probe_deaths[found].died = tick;
			probe_deaths[found].last[0] = 0;
		}
		if (found >= 0 && dead && tick - probe_deaths[found].died <= 90)
		{
			char anim[72];
			struct unit_datum *unit = (struct unit_datum *)object;

			probe_animation_name(object->object.animation.animation_graph_index, &object->object.animation.state, anim, sizeof(anim));
			if (strcmp(anim, probe_deaths[found].last) || tick - probe_deaths[found].died == 90)
			{
				platform_log("h2 probe death %ld: %lx %s +%ld %s (state %d) z %.2f vz %.2f", tick, (unsigned long)iterator.index,
					probe_short_name(object->definition_index), tick - probe_deaths[found].died, anim, (int)unit->unit.animation.state,
					object->object.position.z, object->object.translational_velocity.k * TICKS_PER_SECOND);
				snprintf(probe_deaths[found].last, sizeof(probe_deaths[found].last), "%s", anim);
			}
		}
	}
}

/* (HALO_H2_PROBE_AI_SPEEDS=1) every AI biped's horizontal speed per update by its character and base animation
(each AI move cycle has one speed), and how many frames the animation advanced */
static struct { char key[112]; long n, moving, one_frame; double sum, sum2, top; short last_frame; } ai_speeds[256];
static int ai_speed_count;
static struct { long object; short index, frame; } ai_last[64];

static void probe_ai_speeds(long tick)
{
	static int on = -1;
	struct object_iterator iterator;
	struct object_datum *object;
	int k;

	if (on < 0)
		on = getenv("HALO_H2_PROBE_AI_SPEEDS") && atoi(getenv("HALO_H2_PROBE_AI_SPEEDS"));
	if (!on)
		return;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)object;
		char anim[72], key[112];
		real speed;
		int slot = -1, last = -1;
		boolean advanced_one = FALSE;

		if (unit->unit.player_index != NONE || TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.parent_object_index != NONE ||
			object->object.animation.state.index < 0)
		{
			continue;
		}
		probe_animation_name(object->object.animation.animation_graph_index, &object->object.animation.state, anim, sizeof(anim));
		*strrchr(anim, '@') = 0;
		for (k = 0; k < 64; k++)
		{
			if (ai_last[k].object == iterator.index)
				last = k;
		}
		if (last >= 0 && ai_last[last].index == object->object.animation.state.index)
			advanced_one = object->object.animation.state.frame_index == ai_last[last].frame + 1;
		if (last < 0)
		{
			for (k = 0; k < 64 && last < 0; k++)
			{
				if (ai_last[k].object == 0 || !object_try_and_get(ai_last[k].object))
					last = k;
			}
		}
		if (last >= 0)
		{
			ai_last[last].object = iterator.index;
			ai_last[last].index = object->object.animation.state.index;
			ai_last[last].frame = object->object.animation.state.frame_index;
		}
		speed = sqrtf(object->object.translational_velocity.i * object->object.translational_velocity.i +
			object->object.translational_velocity.j * object->object.translational_velocity.j) * TICKS_PER_SECOND;
		snprintf(key, sizeof(key), "%s %s", probe_short_name(object->definition_index), anim);
		for (k = 0; k < ai_speed_count; k++)
		{
			if (!strcmp(ai_speeds[k].key, key))
				slot = k;
		}
		if (slot < 0 && ai_speed_count < 256)
		{
			slot = ai_speed_count++;
			snprintf(ai_speeds[slot].key, sizeof(ai_speeds[slot].key), "%s", key);
		}
		if (slot < 0)
			continue;
		ai_speeds[slot].n++;
		if (speed > 0.05f)
		{
			ai_speeds[slot].moving++;
			ai_speeds[slot].sum += speed;
			ai_speeds[slot].sum2 += (double)speed * speed;
			if (speed > ai_speeds[slot].top)
				ai_speeds[slot].top = speed;
		}
		if (advanced_one)
			ai_speeds[slot].one_frame++;
	}
	if (tick % 600 == 0 && ai_speed_count > 0)
	{
		platform_log("h2 probe ai speed at %ld: %d keys (character animation: updates, moving updates, mean / sd / top wu/s while moving, updates advancing one frame)", tick,
			ai_speed_count);
		for (k = 0; k < ai_speed_count; k++)
		{
			double mean = ai_speeds[k].moving ? ai_speeds[k].sum / ai_speeds[k].moving : 0.0;
			double var = ai_speeds[k].moving ? ai_speeds[k].sum2 / ai_speeds[k].moving - mean * mean : 0.0;

			platform_log("h2 probe ai speed: %s: n %ld moving %ld mean %.3f sd %.3f top %.3f one-frame %ld", ai_speeds[k].key, ai_speeds[k].n,
				ai_speeds[k].moving, mean, var > 0.0 ? sqrt(var) : 0.0, ai_speeds[k].top, ai_speeds[k].one_frame);
		}
	}
}

/* (after the tick's objects moved: the line shows this tick's result) */
void h2_spec_probe_tick_end(void)
{
	long tick = (long)game_time_get();

	probe_ai_speeds(tick);
	if (pr.loaded <= 0 || pr.start == NONE || pr.generation != halo_map_generation_now())
		return;
	tick -= pr.start;
	if (pr.trace_until != NONE && tick <= pr.trace_until)
		probe_line(tick, probe_unit());
	probe_deaths_update(tick);
}

#else

void h2_spec_probe_update(void)
{
}

void h2_spec_probe_tick_end(void)
{
}

#endif
