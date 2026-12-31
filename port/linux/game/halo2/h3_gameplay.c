/*
H3_GAMEPLAY.C

port: Halo 3's gameplay rules where this engine's differ (as
measured on the retail game in Xenia against this engine), and their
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
  @equip gp put X Y Z YAW  the player put at X Y Z exactly, facing YAW degrees
  @equip gp line           one line now
  @equip gp script FILE    FILE's "TICKS COMMAND" lines, each that many ticks on
  @equip gp armed FILE     the same, once the player holds a weapon in a game
  @equip gp hold B N       the pad's buttons B ("@aim pad"'s) held N game ticks
  @equip gp die            the player killed
  @equip gp killai         every living biped not a player's killed (a test's way through a Firefight wave)
  @equip gp pkillai        the same, each kill the player's (Firefight's score)
*/

#include "cseries.h"
#include "h3_gameplay.h"
#include "h3_level.h"

#include "game/game_globals.h"
#include "objects/damage.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_model_definitions.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "models/models.h"
#include "models/model_definitions.h"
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

#include "physics/collisions.h"
#include "render/render.h"
#include <stdlib.h>

/* a Halo 3 character's held weapon drawn in its hand. A Halo 3 character's markers are written on "every
permutation" (h2_weapons.c h2w_model_write) and models.c matches an object's permutation exactly: its "right hand" is
found by no lookup, and the weapon it takes in hand is attached at its first node, its pelvis - every Brute's spiker,
every Grunt's pistol drawn inside the body (in the original game the Ark camp's Brutes hold their spikers).
HALO_H3_HELD_WEAPON_HAND: 1 (default) the weapon DRAWN at the hand marker - the simulation untouched (it stays
attached at the first node, as before, so the AI's shots start where they did until the gameplay rules
start them on the eye line, as Halo 3 does); 2 the marker written where models.c finds it (a GAMEPLAY change:
the weapon attached at the hand, its shots move); 0 neither, as before */
int h3_held_weapon_hand_on(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_HELD_WEAPON_HAND") ? atoi(getenv("HALO_H3_HELD_WEAPON_HAND")) : 1;
	return on;
}

/* (render_particles.c, drawing only) a piece of a beam fired in first person,
placed on the line from the muzzle to what the crosshair is on. The gun in
hand does not point there itself: along the muzzle's own forward the beam ran
up and to the left of the crosshair. The camera is turned up over the aim
(h3_first_person_view_pitch), and the piece is drawn in the first-person
weapon's projection, scaled about the middle of the view: the target is taken
back into it. HALO_H3_FX_BEAM_AIM=0: as before */
void h3_beam_first_person_aim(void const *definition, long object_index, real_point3d const *eye, real_vector3d const *forward,
	real_vector3d const *up, real_point3d *position, real_vector3d *direction)
{
	int h2_particle_style_beam(void const *particle, float *along);
	float h3_first_person_view_pitch(short local_player_index);
	real first_person_weapon_projection_scale(void);
	struct object_datum *object;
	struct collision_result collision;
	real_vector3d look, left, reach, seen, aim;
	real_point3d muzzle;
	float along, c, s, scale, ahead, across, above;

	if (!h2_particle_style_beam(definition, &along) || (getenv("HALO_H3_FX_BEAM_AIM") && !atoi(getenv("HALO_H3_FX_BEAM_AIM"))) ||
		!(object = object_try_and_get(object_index)))
	{
		return;
	}
	if (object->object.type == _object_type_weapon && object->object.parent_object_index != NONE)
		object_index = object->object.parent_object_index;
	muzzle.x = position->x - direction->i * along;
	muzzle.y = position->y - direction->j * along;
	muzzle.z = position->z - direction->k * along;
	c = cosf(h3_first_person_view_pitch(render.local_player_index));
	s = sinf(h3_first_person_view_pitch(render.local_player_index));
	look.i = forward->i * c - up->i * s;
	look.j = forward->j * c - up->j * s;
	look.k = forward->k * c - up->k * s;
	reach.i = look.i * 100.0f, reach.j = look.j * 100.0f, reach.k = look.k * 100.0f;
	seen = reach;
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_bipeds_bit) | _collision_test_objects_sight_blocking_flags,
		eye, &reach, object_index, &collision))
	{
		seen.i = collision.point.x - eye->x, seen.j = collision.point.y - eye->y, seen.k = collision.point.z - eye->z;
	}
	scale = first_person_weapon_projection_scale();
	if (scale <= 0.0f)
		scale = 1.0f;
	cross_product3d(up, forward, &left);
	ahead = seen.i * forward->i + seen.j * forward->j + seen.k * forward->k;
	across = (seen.i * left.i + seen.j * left.j + seen.k * left.k) / scale;
	above = (seen.i * up->i + seen.j * up->j + seen.k * up->k) / scale;
	aim.i = eye->x + forward->i * ahead + left.i * across + up->i * above - muzzle.x;
	aim.j = eye->y + forward->j * ahead + left.j * across + up->j * above - muzzle.y;
	aim.k = eye->z + forward->k * ahead + left.k * across + up->k * above - muzzle.z;
	/* (against a wall, the muzzle in it: the way the player looks) */
	if (aim.i * look.i + aim.j * look.j + aim.k * look.k < 0.05f || normalize3d(&aim) <= 0.0f)
		aim = look;
	*direction = aim;
	position->x = muzzle.x + aim.i * along;
	position->y = muzzle.y + aim.j * along;
	position->z = muzzle.z + aim.k * along;
}

/* (render_objects.c, the matrices an object is drawn with) a weapon held at a Halo 3 character's first node: its
matrices moved by (the holder's hand marker) x (the holder's first node) inverse - as object_attach_to_marker would
have put it with an empty grip marker */
real_matrix4x3 *h3_held_weapon_drawn(long object_index, real_matrix4x3 *matrices)
{
	boolean halo3_mode_active(void);
	static real_matrix4x3 moved[MAXIMUM_NODES_PER_MODEL];
	struct object_datum *o, *holder;
	struct object_definition *d, *hd;
	struct model *model, *holder_model;
	struct model_marker *marker;
	struct model_marker_instance *instance;
	real_matrix4x3 const *holder_nodes;
	real_matrix4x3 hand, local, inverse, delta;
	char const *name;
	short mi, n, count;

	if (!matrices || h3_held_weapon_hand_on() != 1 || !halo3_mode_active())
		return matrices;
	o = object_try_and_get(object_index);
	if (!o || o->object.parent_object_index == NONE || o->object.parent_node_index != 0 || !(holder = object_try_and_get(o->object.parent_object_index)))
		return matrices;
	name = tag_get_name(holder->definition_index);
	if (!name || strncmp(name, "h3\\characters\\", 14))
		return matrices;
	d = (struct object_definition *)tag_get('obje', o->definition_index);
	hd = (struct object_definition *)tag_get('obje', holder->definition_index);
	if (!d || !hd || d->object.model.index == NONE || hd->object.model.index == NONE)
		return matrices;
	mi = model_find_marker(hd->object.model.index, "right hand");
	if (mi == NONE)
		return matrices;
	holder_model = (struct model *)tag_get('mode', hd->object.model.index);
	model = (struct model *)tag_get('mode', d->object.model.index);
	marker = TAG_BLOCK_GET_ELEMENT(&holder_model->markers, mi, struct model_marker);
	if (marker->instances.count < 1)
		return matrices;
	instance = TAG_BLOCK_GET_ELEMENT(&marker->instances, 0, struct model_marker_instance);
	holder_nodes = object_get_node_matrices(o->object.parent_object_index);
	if (!holder_nodes || instance->node_index >= MIN(holder_model->nodes.count, MAXIMUM_NODES_PER_MODEL))
		return matrices;
	matrix4x3_from_point_and_quaternion(&local, &instance->translation, &instance->rotation);
	matrix4x3_multiply(&holder_nodes[instance->node_index], &local, &hand);
	matrix4x3_inverse(&holder_nodes[0], &inverse);
	matrix4x3_multiply(&hand, &inverse, &delta);
	count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);
	for (n = 0; n < count; n++)
		matrix4x3_multiply(&delta, &matrices[n], &moved[n]);
	return moved;
}

/* ---------- gravity */

#include "physics/physics.h"
#include "physics/collisions.h"
#include <stdlib.h>

/* ---------- boarding */

/* whether the level is a made Halo 3 level (its scenario named h3\...), on
which units.c's boarding rules - Halo 2's, h2_boarding_rules - run: the
made vehicles carry h2_vehicles.c's boarding seats, and without the rules
a player could sit in one (the Warthog gunner's: no way out). Halo 3
boards enemies' vehicles as Halo 2 does: the game's own prompts, "Hold RB
to board enemy Ghost / Banshee / Scorpion / Prowler" (riverworld.map's
strings). HALO_H3_BOARDING=0: not, as before */
static boolean h3_gameplay_boarding_level_any(void)
{
	extern unsigned long halo_map_generation;
	extern long global_scenario_index;
	static unsigned long seen_generation = ~0UL;
	static long seen_scenario = -2;
	static boolean answer;

	if (seen_generation != halo_map_generation || seen_scenario != global_scenario_index)
	{
		char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

		seen_generation = halo_map_generation;
		seen_scenario = global_scenario_index;
		answer = name && !strncmp(name, "h3\\", 3);
	}
	return answer;
}

/* (the two below) a Halo 2 level's seat the same: Halo 2 offers the seat
whose entrance is nearest, within its entry radius, as Halo 3 does - this
engine's nearer of the entrance and the seat itself, and its liking for
the driver's seat, gave the Warthog's driver's seat at the turret's
entrance, so its gunner's could not be had. HALO_H2_SEAT_BY_ENTRANCE=0:
as before */
static boolean h2_gameplay_seat_by_entrance(void)
{
	boolean h2_rules_level(void);
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H2_SEAT_BY_ENTRANCE") && !atoi(getenv("HALO_H2_SEAT_BY_ENTRANCE"));
	return !off && h2_rules_level();
}

boolean h3_gameplay_boarding_level(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_BOARDING") && !atoi(getenv("HALO_H3_BOARDING"));
	return !off && h3_gameplay_boarding_level_any();
}

/* (units.c's unit_find_nearby_seat) a Halo 3
level's boarding seats are never offered as seats of their own, even with
HALO_H3_BOARDING=0 (without the rules a player sat in the Warthog's
boarding seat and could not get out). HALO_H3_BOARDING_SEATS=0 together
with HALO_H3_BOARDING=0: offered, exactly as before the boarding rules */
boolean h3_gameplay_boarding_seats_skipped(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_BOARDING_SEATS") && !atoi(getenv("HALO_H3_BOARDING_SEATS"));
	return !off && h3_gameplay_boarding_level_any();
}

/* (players.c's player_examine_nearby_objects) a Halo 3
level's vehicles looked at 1 world unit past the bounding spheres' touch:
the retail game offers a seat within the seat's own entry radius of its entrance
(the Banshee's boarding 2.5), and a Banshee's rear boarding entrance lay
outside the spheres' touch. HALO_H3_VEHICLE_REACH=0: as before */
boolean h3_gameplay_vehicle_reach(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_VEHICLE_REACH") && !atoi(getenv("HALO_H3_VEHICLE_REACH"));
	return !off && h3_gameplay_boarding_level_any();
}

/* (units.c's unit_find_nearby_seat) a Halo 3 level's seat
measured by its entrance alone (this engine takes the nearer of the
entrance and the seat itself: at the Warthog's back the driver's seat in the
middle came nearer than the turret's entrance - the round's boarding runs
gave the driver's seat from the gunner's stand-off on 7 of 10 Warthogs; the
retail game offers the turret from behind). HALO_H3_SEAT_BY_ENTRANCE=0: as before */
boolean h3_gameplay_seat_by_entrance(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SEAT_BY_ENTRANCE") && !atoi(getenv("HALO_H3_SEAT_BY_ENTRANCE"));
	return !off && (h3_gameplay_boarding_level_any() || h2_gameplay_seat_by_entrance());
}

/* (units.c's unit_find_nearby_seat) a Halo 3 level's nearest seat offered,
the driver's no nearer than it is (Xenia: at a Warthog's passenger door the
retail game offers "Hold RB to ride in Warthog"). HALO_H3_NEAREST_SEAT=0: the
engine's own preference for the driver's seat, as before */
boolean h3_gameplay_nearest_seat(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_NEAREST_SEAT") && !atoi(getenv("HALO_H3_NEAREST_SEAT"));
	return !off && (h3_gameplay_boarding_level_any() || h2_gameplay_seat_by_entrance());
}

/* (units.c's unit_find_nearby_seat) on a Halo 3 level a
driver's seat in reach wins over a passenger's seat in reach however near
that one is: in the original game, at a landed Hornet's front-left and
front-right 45 degrees, 1.6 wu, both the pilot's entry marker (0.79 ahead,
centre) and a passenger's (0.60 ahead, 0.11 aside) are within their 1.25,
the passenger's nearer, and the pilot's seat was entered (2 of 2). The
nearest-seat rule above gave the passenger's (the campaign playtests' "Hornet
boarded as a passenger"). Where only a passenger's seat is in reach (a
Warthog's passenger door, a Hornet's side at 1.0) nothing changes. The
other Halo 3 vehicles' pairs were not measured: the Hornet's rule taken for
all (inferred; see the near-tie limit below). distance_scale: the engine's; 0 takes this seat, a huge one
never. HALO_H3_SEAT_DRIVER_FIRST=0: as before */
/* (only on a NEAR-TIE - the two entries' distances within 0.25 wu - and only between seats in the same
state (free against free; an occupied driver's seat whose marine would be evicted does not beat a free passenger seat),
until that is measured: the Hornet's corner placements differ by 0.03 wu. Elsewhere the nearer seat wins, as before.
HALO_H3_SEAT_DRIVER_TIE=n: the tie width, 0 the driver whenever in reach as n1/n2) */
real h3_gameplay_seat_scale(real distance_scale, boolean seat_is_driver, boolean best_is_driver, real distance, real best_distance,
	boolean same_state)
{
	static int off = -1;
	static float tie = -1.0f;

	if (off < 0)
	{
		off = getenv("HALO_H3_SEAT_DRIVER_FIRST") && !atoi(getenv("HALO_H3_SEAT_DRIVER_FIRST"));
		/* (as measured since: among the candidates - radius and cone, h3_gameplay_seat_candidate - the driver's seat
		wins, no tie width. HALO_H3_SEAT_DRIVER_TIE=n: the earlier near-tie stand-in) */
		tie = getenv("HALO_H3_SEAT_DRIVER_TIE") ? (float)atof(getenv("HALO_H3_SEAT_DRIVER_TIE")) : 0.0f;
	}
	if (off || !h3_gameplay_boarding_level_any() || seat_is_driver == best_is_driver || !same_state)
		return distance_scale;
	if (tie > 0.0f && fabsf(distance - best_distance) > tie)
		return distance_scale;
	return seat_is_driver ? 0.0f : 1.0e30f;
}

/* (game_engine.c's starting equipment) a Halo 3 level's starting weapon made where its player
stands: the engine made it at the world's origin, then gave it only if that place is in the map (unit_add_weapon_to_inventory's
"connected to the map" test). Guardian's origin is outside its map: the weapon was never given and was deleted a tick later -
the player spawned with no weapon. HALO_H3_START_WEAPON_AT_PLAYER=0: at the origin, as before */
void h3_gameplay_starting_weapon_place(long unit_index, struct object_placement_data *placement)
{
	struct object_datum *unit;

	if ((getenv("HALO_H3_START_WEAPON_AT_PLAYER") && !atoi(getenv("HALO_H3_START_WEAPON_AT_PLAYER"))) || !h3_gameplay_boarding_level_any() ||
		unit_index == NONE || !(unit = object_try_and_get(unit_index)))
		return;
	placement->position = unit->object.bounding_sphere_center;
}

#include "h3_cache.h"
#include "scenario/scenario.h"
#include "game/game.h"

void platform_log(char const *format, ...);

/* the level's own Halo 3 file, opened by the level's name as loaded: a cache of its own (h3_level_map_open opens a new
one each call), which the caller closes with h3_cache_close */
static struct h3_cache *gp_level_cache(char const *map_name)
{
	char why[H3_CACHE_WHY_SIZE];
	struct h3_cache *cache;

	why[0] = 0;
	cache = map_name && map_name[0] ? h3_level_map_open(map_name, why, sizeof(why)) : NULL;
	if (!cache)
		platform_log("h3 gameplay: the level's file not open (%s: %s)", map_name ? map_name : "no name", why);
	return cache;
}

/* the level's own globals (matg, MCC's layout - a 360 file's is translated as it is read, h3_cache.c -), its first element of
a block at offset (element_size each): its address, 0 none */
static unsigned long gp_globals_element(struct h3_cache *cache, unsigned long offset, unsigned long element_size)
{
	long tag = cache ? h3_cache_find_tag(cache, 'matg', NULL) : NONE, count = 0;
	struct h3_cache_tag t;
	unsigned long elements = 0;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + offset, element_size, &count, &elements) ||
		count < 1)
	{
		return 0;
	}
	return elements;
}

/* Halo 3's magnetism, from the level's globals. Halo 3: player_control_get_controller_input
(tu/blamlibxbox/player_control.cpp:1188-1203, Aaron Summers' Halo 3 decomp at f0728e3) slows the look by
1 - PIN(magnetism_scale, 0, 1) * the target's score and adds the target's turn rate times PIN(magnetism_limit, 0, 1) *
that score, the rate held to +-pi a second (yaw) and +-pi/2 (pitch): player_control.c's magnetism term for term (its
6 and 3 degrees a tick are the same limits at 30 ticks a second), so only the numbers were this engine's own. They are
the globals' player control block's first three floats (s_player_control_constants magnetism_scale, magnetism_limit and
aim_assist_scale, include/game/player_control_constants.h: MCC's block at 0x404, 0x6C each, the 360's 0x84), written
here over the kit's (the Halo CE globals the level is played with). Kept as this engine has it: no magnetism with the
mouse (player_control.c; the original game had none) */
static void gp_magnetism_apply(struct h3_cache *cache, struct game_globals *globals)
{
	struct game_globals_player_control *control;
	unsigned long element = gp_globals_element(cache, 0x404, 0x6C);
	float scale, limit, target_scale;

	if (!element || !globals || globals->player_control.count < 1 ||
		!(control = TAG_BLOCK_GET_ELEMENT(&globals->player_control, 0, struct game_globals_player_control)))
	{
		platform_log("h3 player control: no globals read (%s), the kit's magnetism kept", !cache ? "no level file" : !element ? "no block" : "no kit block");
		return;
	}
	scale = h3_cache_readf(cache, element + 0x0);
	limit = h3_cache_readf(cache, element + 0x4);
	target_scale = h3_cache_readf(cache, element + 0x8);
	platform_log("h3 player control: the kit's magnetism friction %.3f adhesion %.3f inconsequential %.3f; the level's %.3f %.3f %.3f",
		control->magnetism_friction, control->magnetism_adhesion, control->magnetism_inconsequential_target_scale, scale, limit,
		target_scale);
	if (!(scale >= 0.0f && scale <= 1.0f && limit >= 0.0f && limit <= 1.0f && target_scale >= 0.0f && target_scale <= 1.0f))
		return;
	control->magnetism_friction = scale;
	control->magnetism_adhesion = limit;
	control->magnetism_inconsequential_target_scale = target_scale;
}

/* the level's own globals' player information (MCC's block at 0x434, 0xC0 each; the 360's 0x158, 0x184 each), as
read at its load: its sneak forward speed (world units a second; 0 not read) */
static struct { real sneak_forward; } gp_information;

static void gp_player_information_read(struct h3_cache *cache)
{
	unsigned long element = gp_globals_element(cache, 0x434, 0xC0);

	gp_information.sneak_forward = element ? h3_cache_readf(cache, element + 0x14) : 0.0f;
	if (!(gp_information.sneak_forward > 0.0f && gp_information.sneak_forward < 10.0f))
		gp_information.sneak_forward = 0.0f;
}

real h3_gameplay_sneak_forward(void)
{
	return gp_information.sneak_forward;
}

void h3_gameplay_map_loaded(char const *map_name)
{
	struct h3_cache *cache = gp_level_cache(map_name);
	/* (the kit's globals, as loaded: scenario.c sets global_game_globals only after this) */
	long globals_index = tag_loaded(GAME_GLOBALS_TAG, "globals\\globals");
	struct game_globals *globals = globals_index != NONE ? game_globals_definition_get(globals_index) : NULL;

	/* (the grenades' damage table multipliers on the
	Spartan, h3_weapons.c) */
	void h3_weapons_grenade_damage_apply(void);
	void h3_placement_rules_map_loaded(void);

	h3_weapons_grenade_damage_apply();
	gp_magnetism_apply(cache, globals);
	gp_player_information_read(cache);
	if (getenv("HALO_H3_GLOBALS_LOG"))
	{
		unsigned long e = gp_globals_element(cache, 0x434, 0xC0);
		struct game_globals *g = globals;

		if (e)
			platform_log("h3 player information: walk %.3f run %.3f %.3f %.3f accel %.3f sneak %.3f %.3f %.3f accel %.3f air %.3f stun %.3f %.3f %.3f",
				h3_cache_readf(cache, e), h3_cache_readf(cache, e + 4), h3_cache_readf(cache, e + 8), h3_cache_readf(cache, e + 12),
				h3_cache_readf(cache, e + 16), h3_cache_readf(cache, e + 20), h3_cache_readf(cache, e + 24), h3_cache_readf(cache, e + 28),
				h3_cache_readf(cache, e + 32), h3_cache_readf(cache, e + 36), h3_cache_readf(cache, e + 0x34), h3_cache_readf(cache, e + 0x38),
				h3_cache_readf(cache, e + 0x3C));
		if (g && g->player_information.count > 0)
		{
			struct game_globals_player_information const *p =
				TAG_BLOCK_GET_ELEMENT(&g->player_information, 0, struct game_globals_player_information);

			platform_log("h3 player information: the kit's walk %.3f run %.3f %.3f %.3f accel %.3f sneak %.3f %.3f %.3f accel %.3f air %.3f mp %.3f",
				p->walking_speed, p->run_forward_speed, p->run_backward_speed, p->run_sideways_speed, p->run_acceleration,
				p->sneak_forward_speed, p->sneak_backward_speed, p->sneak_sideways_speed, p->sneak_acceleration, p->airborne_acceleration,
				p->multiplayer_only_speed_muliplier);
		}
	}
	/* (closed here, its numbers read: left open it held the shared 360 tag translation for good, h3_cache.c) */
	h3_cache_close(cache);
	/* (the map's scenery and crates placed for the other kind of game: h3_placement_rules.c) */
	h3_placement_rules_map_loaded();
	if (getenv("HALO_H3_GRAVITY") && !atoi(getenv("HALO_H3_GRAVITY")))
		return;
	global_gravity = 4.1712594f / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND);
}

#include "game/game.h"

/* (network_distributed.c, the host taking a client's word for where its player's unit is on foot) how far from the
host's copy it is taken, and how near it is blended rather than moved: Halo 3's simulation_evaluate_position_update
(tu/networkinglibxbox/simulation_game_internal.cpp:541, Aaron Summers' Halo 3 decomp at f0728e3), in its client
prediction context: a prediction further than position_update_distance_remote (2.5 wu, network_configuration.cpp:425-428)
is not taken, 2.5 times that within a second of the unit being in a phantom (a man cannon or a lift); one further than
0.2 wu is moved to (a warp), one nearer has its velocity adjusted - blended here, as before. Halo CE's (ACCEPT 3.5, BLEND
0.25) on anything but a Halo 3 game. The client's own correction, 3.0 wu, is already retail's
position_update_distance for a biped in the predicted context, so it stays */
boolean halo3_mode_active(void);
boolean h2_phantoms_riding(long object_index);

real h3_gameplay_position_accept(short player_index, long unit_index, real accept)
{
	/* (each player's last tick in a phantom, plus one: 0 never) */
	static long phantom_tick[64];
	long now = game_time_get();

	if (!halo3_mode_active())
		return accept;
	accept = 2.5f;
	if (player_index >= 0 && player_index < (short)NUMBEROF(phantom_tick))
	{
		long *last = &phantom_tick[player_index];

		if (h2_phantoms_riding(unit_index))
			*last = now + 1;
		else if (*last > now + 1)
			*last = 0;
		if (*last > 0 && now - (*last - 1) < TICKS_PER_SECOND)
			accept *= 2.5f;
	}
	return accept;
}

real h3_gameplay_position_blend(real blend)
{
	return halo3_mode_active() ? 0.2f : blend;
}

#if defined(HALO_LINUX) && !defined(HALO_GXM_NULL)

#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "items/equipment_definitions.h"
#include "items/item_definitions.h"
#include "items/equipment.h"
#include "effects/effect_definitions.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "camera/observer.h"
#include "physics/collisions.h"
#include "physics/bsp3d.h"
#include "h3_level.h"
#include "../halo3/h3_placement_rules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void platform_log(char const *format, ...);

/* (units.c's unit_find_nearby_seat) whether a Halo 3 seat's entrance is
within its facing angle (the retail game's seat field, h2_vehicles.c wrote its
cosine) of the unit's facing, on the level - a player beside two vehicles
is offered the one he faces, as the retail game does; TRUE for a seat with none */
boolean h3_gameplay_seat_faced(long unit_index, struct unit_seat const *seat, real_point3d const *entrance)
{
	struct unit_datum *unit;
	real dx, dy, d, fx, fy, f, c;

	if ((unsigned long)seat->unused[5] != UNIT_SEAT_FACING_MAGIC || !h3_gameplay_boarding_level_any())
		return TRUE;
	unit = unit_get(unit_index);
	if (unit->unit.player_index == NONE)
		return TRUE;
	memcpy(&c, &seat->unused[4], sizeof(c));
	dx = entrance->x - unit->object.position.x;
	dy = entrance->y - unit->object.position.y;
	d = sqrtf(dx * dx + dy * dy);
	fx = unit->unit.aiming_vector.i;
	fy = unit->unit.aiming_vector.j;
	f = sqrtf(fx * fx + fy * fy);
	/* (standing on the entrance, or facing nowhere: faced) */
	if (d < 0.15f || f < 0.01f)
		return TRUE;
	return (dx * fx + dy * fy) / (d * f) >= c;
}

/* (units.c's unit_find_nearby_seat, as Halo 3 does it) a Halo 3 seat is a candidate only when the unit's middle is
within its entry radius of its entry marker AND inside that marker's cone (the angle between the marker's forward and the line from
the marker to the unit, at most the cone). Warthog: each side its own door, the bonnet nothing, the rear the gunner; Mongoose: the
driver from all round. The marker is the vehicle's own (its name as the made model keeps it - '_' as ' ' too); a seat whose marker
is not found: -1 (the engine's entrance, as before). The answer: the distance to its entry marker when a candidate (it then stands
for the engine's entrance distance: the made model's enter animation puts that elsewhere), a huge one when not. HALO_H3_SEAT_CONE=0:
not tested */
#define UNIT_SEAT_H3_ENTRY_MAGIC 0x48334545UL   /* (also in h2_vehicles.c) */
boolean h3_seat_entry_get(long index, char const **marker, float *cone, float *radius, float *place, float *forward);

/* (for the Elephant, whose entries were missed) a place and a direction in the made model's frame - where h3_vehicles.c reads the
entry markers (h2v_marker_place) - into the world by the vehicle OBJECT's own frame (its position, forward, up). An earlier version took
the root node's matrix, which carries that node's default place and turn on top: the Elephant's root sits far from the
model's origin, so its entries came out ~4.5 wu off (the player at its driver's door 4.5 wu from the entry, radius 1.5: no
seat); the Warthog's root is near its origin, so it passed. HALO_H3_SEAT_ROOT_NODE=1: the root node's (tests) */
static void h3_seat_model_to_world(long vehicle_index, float const *place, float const *forward, real_point3d *at, real_vector3d *facing)
{
	static int root_node = -1;

	if (root_node < 0)
		root_node = getenv("HALO_H3_SEAT_ROOT_NODE") && atoi(getenv("HALO_H3_SEAT_ROOT_NODE"));
	if (root_node)
	{
		real_matrix4x3 const *root = object_get_node_matrix(vehicle_index, 0);

		at->x = root->position.x + root->forward.i * place[0] + root->left.i * place[1] + root->up.i * place[2];
		at->y = root->position.y + root->forward.j * place[0] + root->left.j * place[1] + root->up.j * place[2];
		at->z = root->position.z + root->forward.k * place[0] + root->left.k * place[1] + root->up.k * place[2];
		facing->i = root->forward.i * forward[0] + root->left.i * forward[1] + root->up.i * forward[2];
		facing->j = root->forward.j * forward[0] + root->left.j * forward[1] + root->up.j * forward[2];
		facing->k = root->forward.k * forward[0] + root->left.k * forward[1] + root->up.k * forward[2];
		return;
	}
	/* (the object's WORLD matrix - its position/forward/up are its parent's node's frame when it is
	attached to one, a turret carried by a dropship) */
	{
		real_matrix4x3 m;

		object_get_world_matrix(vehicle_index, &m);
		at->x = m.position.x + m.forward.i * place[0] + m.left.i * place[1] + m.up.i * place[2];
		at->y = m.position.y + m.forward.j * place[0] + m.left.j * place[1] + m.up.j * place[2];
		at->z = m.position.z + m.forward.k * place[0] + m.left.k * place[1] + m.up.k * place[2];
		facing->i = m.forward.i * forward[0] + m.left.i * forward[1] + m.up.i * forward[2];
		facing->j = m.forward.j * forward[0] + m.left.j * forward[1] + m.up.j * forward[2];
		facing->k = m.forward.k * forward[0] + m.left.k * forward[1] + m.up.k * forward[2];
	}
}

/* (players.c, a player's look at a vehicle near him) Halo 3 offers a seat whatever the player's own speed and the
vehicle's spin: each seat is held to its own maximum speed of the player against the vehicle instead (below). The
engine's rule - no seat while the player moves at 3 wu/s or more, or while the vehicle turns at 0.1 rad a tick or
more - dropped a parked Banshee's seat on the ticks it rocked, and the action button held for it picked up the weapon
at the player's feet. HALO_H3_SEAT_SPEED=0: the engine's rule, as before */
boolean h3_gameplay_seat_speed_rules(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SEAT_SPEED") && !atoi(getenv("HALO_H3_SEAT_SPEED"));
	return !off && h3_gameplay_boarding_level_any();
}

/* (the seat's maximum speed of the unit against the vehicle, h2_vehicles.c's h3v_seat_speed_write: TRUE within it,
or a seat with none) */
static boolean h3_gameplay_seat_speed_within(struct object_datum const *unit, long vehicle_index, struct unit_seat const *seat)
{
	struct object_datum const *vehicle = object_try_and_get(vehicle_index);
	real maximum;
	real_vector3d relative;

	if (!vehicle || (unsigned long)seat->unused2[1] != UNIT_SEAT_BOARDING_SPEED_MAGIC)
		return TRUE;
	memcpy(&maximum, &seat->unused2[0], sizeof(maximum));
	relative.i = unit->object.translational_velocity.i - vehicle->object.translational_velocity.i;
	relative.j = unit->object.translational_velocity.j - vehicle->object.translational_velocity.j;
	relative.k = unit->object.translational_velocity.k - vehicle->object.translational_velocity.k;
	return magnitude3d(&relative) <= maximum;
}

real h3_gameplay_seat_candidate(long unit_index, long vehicle_index, struct unit_seat const *seat)
{
	static int off = -1;
	char const *marker;
	float cone, radius, place[3], forward[3];
	struct object_datum *unit;
	real_point3d at;
	real_vector3d to, facing;
	real d, f, c;

	if (off < 0)
		off = getenv("HALO_H3_SEAT_CONE") && !atoi(getenv("HALO_H3_SEAT_CONE"));
	/* (a seat held to its speed - h3_gameplay_seat_speed_rules -: none offered past it, with an entry marker or not) */
	if (h3_gameplay_seat_speed_rules() && (unit = object_try_and_get(unit_index)) != NULL &&
		!h3_gameplay_seat_speed_within(unit, vehicle_index, seat))
	{
		return 1.0e30f;
	}
	if (off || (unsigned long)seat->unused[7] != UNIT_SEAT_H3_ENTRY_MAGIC || !h3_gameplay_boarding_level_any() ||
		!h3_seat_entry_get(seat->unused[6], &marker, &cone, &radius, place, forward) || !(unit = object_try_and_get(unit_index)) ||
		!object_try_and_get(vehicle_index))
		return -1.0f;
	/* (the marker in the world: the vehicle object's frame on its place and forward in the made model's frame) */
	h3_seat_model_to_world(vehicle_index, place, forward, &at, &facing);
	to.i = unit->object.bounding_sphere_center.x - at.x;
	to.j = unit->object.bounding_sphere_center.y - at.y;
	to.k = unit->object.bounding_sphere_center.z - at.z;
	d = magnitude3d(&to);
	if (!(cone > 0.0f) || cone >= 3.14f || d < 0.05f)
		return radius > 0.0f && d > radius ? 1.0e30f : d;
	/* (the cone on the level: the unit's middle stands ~0.7 above its feet,
	so above an entry marker at the feet's height - the Elephant's driver
	entry on its deck - the line to it was tipped ~35 deg up and outside the
	25-deg cone from every spot within the radius. The radius stays the
	distance in space. HALO_H3_SEAT_CONE_LEVEL=0: in space, as before) */
	{
		static int level = -1;

		if (level < 0)
			level = !(getenv("HALO_H3_SEAT_CONE_LEVEL") && !atoi(getenv("HALO_H3_SEAT_CONE_LEVEL")));
		if (level)
		{
			real flat = sqrtf(to.i * to.i + to.j * to.j), facing_flat = sqrtf(facing.i * facing.i + facing.j * facing.j);

			c = flat < 0.05f || facing_flat < 0.01f ? 1.0f : (to.i * facing.i + to.j * facing.j) / (flat * facing_flat);
		}
		else
		{
			f = magnitude3d(&facing);
			c = f > 0.0f ? (to.i * facing.i + to.j * facing.j + to.k * facing.k) / (d * f) : 1.0f;
		}
	}
	{
		/* (HALO_H3_SEAT_LOG=2: a player's tests, once a second a seat) */
		static long last[64];
		long e = seat->unused[6];

		if (HALO_ENV_TICK("HALO_H3_SEAT_LOG") && atoi(HALO_ENV_TICK("HALO_H3_SEAT_LOG")) >= 2 && e >= 0 && e < 64 &&
			game_time_get() - last[e] >= 30 && ((struct unit_datum *)unit)->unit.player_index != NONE)
		{
			last[e] = game_time_get();
			platform_log("h3 seats: the player %.2f from %s's entry (radius %.2f), %.0f deg off its forward (cone %.0f): %s", d, seat->label,
				radius, acosf(c < -1.0f ? -1.0f : c > 1.0f ? 1.0f : c) * 57.29578f, cone * 57.29578f, c >= cosf(cone) && !(radius > 0.0f && d > radius) ? "a candidate" : "not");
		}
	}
	return c >= cosf(cone) && !(radius > 0.0f && d > radius) ? d : 1.0e30f;
}

/* Halo 3's score of an object a player could act on: the squared distance from the player's camera to the object's
bounding centre; within 1 wu, an object inside 20 degrees of the aim scores less, down to nothing dead on the aim */
static real h3_action_aim_score(long unit_index, long object_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_datum *object = object_get(object_index);
	real_point3d camera;
	real_vector3d to;
	real distance, score, facing;

	unit_get_camera_position(unit_index, &camera);
	to.i = object->object.bounding_sphere_center.x - camera.x;
	to.j = object->object.bounding_sphere_center.y - camera.y;
	to.k = object->object.bounding_sphere_center.z - camera.z;
	distance = magnitude3d(&to);
	score = distance * distance;
	if (distance > 0.0f && distance < 1.0f)
	{
		facing = (to.i * unit->unit.aiming_vector.i + to.j * unit->unit.aiming_vector.j + to.k * unit->unit.aiming_vector.k) / distance;
		if (facing > 0.93969262f)
			score *= 1.0f - (facing - 0.93969262f) * 16.5817184f;
	}
	return score;
}

/* (players.c's player_set_action_result) two vehicles each offer a player a seat of the same kind - two Warthogs parked
door to door: on a Halo 3 level the one with the lower score above wins; the engine's own rule (the vehicle whose origin is
nearer the player's feet) elsewhere. *nearer: whether the new vehicle takes the place of the current one. FALSE: not a
Halo 3 level, *nearer untouched. HALO_H3_SEAT_AIM_SCORE=0: the engine's rule */
boolean h3_gameplay_seat_vehicle_nearer(long unit_index, long new_vehicle_index, long current_vehicle_index, boolean *nearer)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SEAT_AIM_SCORE") && !atoi(getenv("HALO_H3_SEAT_AIM_SCORE"));
	if (off || !h3_gameplay_boarding_level_any() || !object_try_and_get(unit_index) || !object_try_and_get(new_vehicle_index) ||
		!object_try_and_get(current_vehicle_index))
		return FALSE;
	*nearer = h3_action_aim_score(unit_index, new_vehicle_index) < h3_action_aim_score(unit_index, current_vehicle_index);
	{
		/* (HALO_H3_SEAT_LOG=2: the two scores, once a second) */
		static long last = -1000;

		if (HALO_ENV_TICK("HALO_H3_SEAT_LOG") && atoi(HALO_ENV_TICK("HALO_H3_SEAT_LOG")) >= 2 && game_time_get() - last >= 30)
		{
			struct unit_datum *unit = unit_get(unit_index);
			real_point3d camera;

			last = game_time_get();
			unit_get_camera_position(unit_index, &camera);
			platform_log("h3 seats: two vehicles offer a seat: %lx scores %.3f (%.2f from the camera), %lx scores %.3f (%.2f); aim %.2f %.2f %.2f: %s",
				(unsigned long)new_vehicle_index, h3_action_aim_score(unit_index, new_vehicle_index),
				distance3d(&camera, &object_get(new_vehicle_index)->object.bounding_sphere_center), (unsigned long)current_vehicle_index,
				h3_action_aim_score(unit_index, current_vehicle_index),
				distance3d(&camera, &object_get(current_vehicle_index)->object.bounding_sphere_center), unit->unit.aiming_vector.i,
				unit->unit.aiming_vector.j, unit->unit.aiming_vector.k, *nearer ? "the first" : "the second");
		}
	}
	return TRUE;
}

/* (the play harness) where a walker stands to take a Halo 3 seat: its entry marker moved half its entry radius
along the marker's forward - inside its radius and its cone. FALSE: not a Halo 3 seat with its marker (the engine's entrance) */
boolean h3_gameplay_seat_entry_point(long vehicle_index, struct unit_seat const *seat, real_point3d *at)
{
	char const *marker;
	float cone, radius, place[3], forward[3], f;
	real_vector3d facing;

	if ((HALO_ENV_TICK("HALO_H3_SEAT_CONE") && !atoi(HALO_ENV_TICK("HALO_H3_SEAT_CONE"))) || (unsigned long)seat->unused[7] != UNIT_SEAT_H3_ENTRY_MAGIC ||
		!h3_seat_entry_get(seat->unused[6], &marker, &cone, &radius, place, forward) || !object_try_and_get(vehicle_index))
		return FALSE;
	h3_seat_model_to_world(vehicle_index, place, forward, at, &facing);
	facing.k = 0.0f;
	f = magnitude3d(&facing);
	if (f > 0.01f)
		facing.i /= f, facing.j /= f;
	at->x += facing.i * 0.5f * radius;
	at->y += facing.j * 0.5f * radius;
	return TRUE;
}

/* ---------- the body's recharge (Halo 3's: h2_damage.c's rule for Halo 2) */

static struct
{
	long scenario;
	unsigned long generation;
	long object[MAXIMUM_OBJECTS_PER_MAP];
	short stun_ticks[MAXIMUM_OBJECTS_PER_MAP];
	real last_body[MAXIMUM_OBJECTS_PER_MAP];
} gr = { NONE, ~0UL };

/* Halo 3's body recharge, campaign and multiplayer alike: object_damage_update (tu/objectslibxbox/damage.cpp:4194, 0xdd9e0,
Aaron Summers' Halo 3 decomp at f0728e3) runs the body on its own timer. A body hit of more than the model's minimum stun
damage sets body_stun_ticks to its stun time (object_damage_body, damage.cpp:2816-2829); the timer runs down, and then
the body refills at its recharge rate a second up to its recharge fraction. A shield hit alone does not touch it. (An
earlier rule here waited, in multiplayer, for the shield to be full for 90 ticks: it was fitted to one measured blast -
shield full at +210, body rising from +300 - which the body's own 10 s stun gives as well; it also paused the body for
a shield-only hit, which Halo 3 does not.) Not ported: the difficulty's team scale on the rate (campaign) */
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
	if (HALO_ENV_TICK("HALO_H3_BODY_RECHARGE") && !atoi(HALO_ENV_TICK("HALO_H3_BODY_RECHARGE")))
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

/* ---------- a reload's rounds in and its end */

#include "models/model_animation_definitions.h"
#include "game/cheats.h"
#include "mcc_campaign.h"

boolean halo3_mode_active(void);
long (dual_wield_left_weapon)(long unit_index);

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
a shotgun (a round a reload) or the rule is off (HALO_H3_RELOAD_KEY=0). The
frames are the holder's own: an Elite reloads by its arms' graph, its battle
rifle ready at 40, not the Spartan's 51. A weapon held by a unit with a weapon
in each hand reloads by its graph's dual wielded set ("first_person:dual:"),
where the graph has one - the files' longer reload (INFERRED from the single
weapon's rule: a dual wielded reload is not measured yet). *single: the held
alone set's length, the one weapons.c timed the reload by */
static boolean rl_frames(long weapon_index, short *frames, short *key, short *fire, short *end, short *single)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *h3_first_person_definition(struct weapon_datum const *weapon);
	struct weapon_definition *definition = h3_first_person_definition(weapon);
	struct animation_graph *graph;
	struct animation_graph_first_person_weapon_animations *set;
	struct animation *animation;
	short index;

	if (!halo3_mode_active() || (HALO_ENV_TICK("HALO_H3_RELOAD_KEY") && !atoi(HALO_ENV_TICK("HALO_H3_RELOAD_KEY"))))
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
	*single = animation->frame_count;
	if (graph->first_person_weapon_animations.count > 1 && weapon->object.parent_object_index != NONE &&
		(dual_wield_left_weapon)(weapon->object.parent_object_index) != NONE)
	{
		struct animation_graph_first_person_weapon_animations *dual =
			TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations, 1, struct animation_graph_first_person_weapon_animations);
		short dual_index = dual && dual->animations.count > _first_person_weapon_animation_reload_while_empty ?
			animation_graph_animation_index_get(&dual->animations)[_first_person_weapon_animation_reload_while_empty].animation_index : NONE;

		if (dual_index != NONE && dual_index < graph->animations.count)
			animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, dual_index, struct animation);
	}
	*frames = animation->frame_count;
	*key = animation->private_key_frame_index;
	*fire = animation->private_second_key_frame_index;
	if (*fire == NONE && definition != weapon_definition_get(weapon->definition_index))
	{
		/* (no frame to fire from: not before the reload ends, however short
		the holder's own reload is; the rounds still go in at the key frame -
		the Elite's SMG, ready at 49 of 50) */
		*fire = (short)(*frames - 1);
	}
	else
	{
		/* (usable at the
		first-person allow-interrupt frame or the third-person reload's
		end, the earlier - AR/BR 51 -; h3_anim.c) */
		short h3_anim_reload_ready_cap(long weapon_index, short fire);

		*fire = h3_anim_reload_ready_cap(weapon_index, *fire);
	}
	*end = (short)(*fire - rl_chamber_ticks(definition));
	return *key > 0 && *end > *key && *fire < *frames;
}

/* Halo 3 (Xenia, the game's own magazine timers read each tick: AR, BR,
magnum, carbine) puts the rounds in at the reload
animation's key frame (AR 34 of 58) and lets the weapon fire again at its
type 4 event (AR 52), the animation's rest cut short by the shot; this
engine put the rounds in and let it fire at the animation's end. The reload
(the magazine's reloading state) now ends so that the next round leaves on
the type 4 frame's tick, as the retail game's did (ticks after the reload began:
needler 34, SMG 40, spiker 45, magnum 47, carbine 63 - each its type 4 frame
-; AR and BR 51, a tick before theirs, 52): this engine's reload end takes
the tick it ends on to chamber, and the weapon's own chamber animation's
ticks (the magnum 4), before it fires again. */
short h3_gameplay_reload_ticks(long weapon_index, short magazine_index, short ticks)
{
	short frames, key, fire, end, single;

	(void)magazine_index;
	if (!rl_frames(weapon_index, &frames, &key, &fire, &end, &single) || ticks != single)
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
	short frames, key, fire, end, single, rounds_to_load, rounds_loaded;

	if (!magazine || !rl_frames(weapon_index, &frames, &key, &fire, &end, &single) || magazine->original_time != end ||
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

#if !defined(HALO_RELEASE) || defined(HALO_CONSOLE_TEST_RUNS)

/* ---------- the probe */

static struct
{
	long every;
	long last_tick;
	real last_shield, last_body;
	long last_unit;
	char armed[256];            /* ("armed FILE": a script run once the player holds a weapon in a game) */
	long hold_buttons, hold_ticks; /* ("hold BUTTONS TICKS": the pad's buttons held that many game ticks) */
	long watch_ticks;           /* ("board"/"flip": the player's action and seat logged each tick) */
	long watch_last_parent;
	short watch_last_result, watch_last_seat;
	real board_out;             /* ("board"'s stand-off from the entrance: "boardout D") */
	boolean board_entry;        /* ("boardentry 1": "board" stands at a Halo 3 seat's entry point, as the play
	                            walker does - inside its entry radius and cone - instead of the engine's entrance) */
	float hold_sticks[4];       /* ("hold B N LX LY RX RY": the sticks held with the buttons) */
	long rider;                 /* ("hijack"'s rider, for "riderlog") */
	boolean board_direct;       /* ("hijack": gp_board's hold started by the caller) */
	long hold_delay;            /* ("hijack": ticks before its hold of hold_buttons, 45 ticks) */
	long freeze_vehicle, freeze_ticks;  /* ("hijack": the boarded vehicle held where it was while its bot rider sits) */
	real_point3d freeze_position;
	real_vector3d freeze_forward, freeze_up;
	/* ("dummy D": a Spartan biped with no player D in front;
	its vitality logged on every change; "nades": every projectile logged each tick) */
	long dummy;
	real dummy_shield, dummy_body;
	boolean nades;
	real shield_value;          /* ("shield F N": the player's shield held at F for N ticks - the shield trials) */
	long shield_ticks;
} gp =
{
	.last_tick = -1, .last_shield = -1.0f, .last_body = -1.0f, .last_unit = NONE,
	.watch_last_parent = NONE, .watch_last_result = -1, .watch_last_seat = -1,
	.rider = NONE, .freeze_vehicle = NONE,
	.dummy = NONE, .dummy_shield = 1.0f, .dummy_body = 1.0f,
};

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);

/* a script's "@equip gp" lines run by the game tick, here:
main.c's test commands run in passes ~30 ticks apart, too coarse for a
press and a hold some ticks later. HALO_GP_SCRIPT_COARSE=1: as before */
#define GP_QUEUE_SIZE 256
static struct
{
	long count;
	long tick[GP_QUEUE_SIZE];
	char command[GP_QUEUE_SIZE][160];
} gp_queue;

static boolean gp_test_command(char const *command);

/* ("act FLAGS TICKS [TRIGGER]") the first local player's
action's control flags (units.h: 7 melee, 10 reload, 11 primary trigger,
13 grenade, 14 swap) set for TICKS game ticks from the next, in place of
the pad's (determinism_check.c's hook, players_update_before_game): a
press on a known tick */
static struct
{
	unsigned long flags;
	long ticks;
	long first_tick;
} gp_act;

void h3_gameplay_test_actions(boolean dequeued, struct player_action *actions)
{
	long player_index;

	if (!dequeued || gp_act.ticks <= 0 || !actions)
		return;
	player_index = local_player_get_player_index(0);
	if (player_index == NONE)
		return;
	actions[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)].control_flags |= gp_act.flags;
	if (TEST_FLAG(gp_act.flags, _unit_control_weapon_primary_trigger_bit))
		actions[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)].primary_trigger = 1.0f;
	if (TEST_FLAG(gp_act.flags, _unit_control_swap_weapons_bit) && gp_act.first_tick == NONE)
	{
		/* (the swap asked as the pad's rotate asks it: the local player's
		control state's desired weapon - the other of the first two -, which
		the next actions carry) */
		struct player_datum *player = player_get(player_index);
		struct unit_datum *u = player->unit_index != NONE ? (struct unit_datum *)object_try_and_get(player->unit_index) : NULL;

		if (u && u->unit.weapon_object_indices[1] != NONE)
		{
			struct player_control *player_control_get(short local_player_index);
			short other = (short)(u->unit.current_weapon_index == 0 ? 1 : 0);

			player_control_get(0)->desired_weapon_index = other;
		}
	}
	if (gp_act.first_tick == NONE)
	{
		struct player_datum *player = player_get(player_index);
		struct biped_datum *biped = player->unit_index != NONE ? (struct biped_datum *)object_try_and_get(player->unit_index) : NULL;

		gp_act.first_tick = (long)game_time_get();
		platform_log("gp %ld: act %lx down (melee ticks %d, zoom %d, weapon %d)", gp_act.first_tick, gp_act.flags,
			biped && biped->object.type == _object_type_biped ? (int)biped->biped.player_melee_ticks : -1,
			biped ? (int)biped->unit.current_zoom_level : -9, biped ? (int)biped->unit.current_weapon_index : -9);
	}
	if (--gp_act.ticks == 0)
		platform_log("gp %ld: act %lx last tick", (long)game_time_get(), gp_act.flags);
}

static void gp_queue_run(long now)
{
	long i, j;

	for (i = 0; i < gp_queue.count;)
	{
		if (gp_queue.tick[i] <= now)
		{
			char command[160];

			strcpy(command, gp_queue.command[i]);
			for (j = i + 1; j < gp_queue.count; j++)
			{
				gp_queue.tick[j - 1] = gp_queue.tick[j];
				strcpy(gp_queue.command[j - 1], gp_queue.command[j]);
			}
			gp_queue.count--;
			gp_test_command(command);
		}
		else
			i++;
	}
}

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
		if (!strncmp(line + used, "@equip gp ", 10) && gp_queue.count < GP_QUEUE_SIZE && !getenv("HALO_GP_SCRIPT_COARSE"))
		{
			/* (kept in order: equal ticks run as written) */
			gp_queue.tick[gp_queue.count] = (long)game_time_get() + delay;
			snprintf(gp_queue.command[gp_queue.count], sizeof(gp_queue.command[0]), "%s", line + used);
			gp_queue.count++;
		}
		else
			h2_range_inject(line + used, delay);
		count++;
	}
	if (file)
		fclose(file);
	platform_log("gp: script %s: %ld commands", path, count);
}

/* (tests, "@equip gp player N": the local player the probe's commands act on, 0 the first - a split screen's second
looked at by its first) */
static short gp_local_player;

static struct unit_datum *gp_unit(long *unit_index)
{
	long player_index = local_player_get_player_index(gp_local_player);
	struct player_datum *p = player_index != NONE ? player_try_and_get(player_index) : NULL;

	/* (a copy with no such local player - a dedicated server: the game's player of that place) */
	if (!p && player_data)
	{
		struct data_iterator iterator;
		struct player_datum *each;

		data_iterator_new(&iterator, player_data);
		while (!p && (each = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (each->local_player_index == NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == gp_local_player)
				p = each;
		}
	}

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
	/* (the weapon in his left hand, h2_dual_wield.c) */
	{
		long left = (dual_wield_left_weapon)(unit_index);
		struct weapon_datum *l = left != NONE ? weapon_try_and_get(left) : NULL;

		if (l)
		{
			char const *name = tag_get_name(l->definition_index), *slash = name ? strrchr(name, '\\') : NULL;

			platform_log("gp %ld%s%s: left %s ld %d tot %d mag %d/%d st %d/%d trig %d/%d heat %.3f age %.3f", (long)game_time_get(),
				why[0] ? " " : "", why, slash ? slash + 1 : name, (int)l->weapon.magazines[0].rounds_loaded,
				(int)l->weapon.magazines[0].rounds_total, (int)l->weapon.magazines[0].state, (int)l->weapon.magazines[0].state_timer,
				(int)l->weapon.state, (int)l->weapon.state_timer, (int)l->weapon.triggers[0].state,
				(int)l->weapon.triggers[0].state_timer, l->weapon.heat, l->weapon.age);
		}
	}
	/* (the vehicle he sits in - its position and speed) */
	if (unit->object.parent_object_index != NONE)
	{
		struct object_datum *vehicle = object_try_and_get(unit->object.parent_object_index);

		if (vehicle)
		{
			char const *name = tag_get_name(vehicle->definition_index), *slash = name ? strrchr(name, '\\') : NULL;
			real_vector3d const *v = &vehicle->object.translational_velocity;

			/* (the driver's desired facing and
			aiming yaw beside the vehicle's, and its pitch / roll) */
			platform_log("gp %ld veh %s: pos %.3f %.3f %.3f speed %.3f xy %.3f yaw %.2f | dfacing %.2f daim %.2f pitch %.2f upz %.3f thr %.2f %.2f",
				(long)game_time_get(), slash ? slash + 1 : name,
				vehicle->object.position.x, vehicle->object.position.y, vehicle->object.position.z,
				sqrtf(v->i * v->i + v->j * v->j + v->k * v->k) * TICKS_PER_SECOND, sqrtf(v->i * v->i + v->j * v->j) * TICKS_PER_SECOND,
				(double)atan2f(vehicle->object.forward.j, vehicle->object.forward.i) * 57.29578,
				(double)atan2f(unit->unit.desired_facing_vector.j, unit->unit.desired_facing_vector.i) * 57.29578,
				(double)atan2f(unit->unit.desired_aiming_vector.j, unit->unit.desired_aiming_vector.i) * 57.29578,
				(double)asinf(PIN(vehicle->object.forward.k, -1.0f, 1.0f)) * 57.29578, vehicle->object.up.k,
				((struct unit_datum *)vehicle)->unit.throttle.i, ((struct unit_datum *)vehicle)->unit.throttle.j);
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

static void gp_watch(long tick);

/* "camtrace N" / "vehtrace N": the first local player's camera
against the vehicle he sits in, and that vehicle's motion from its own
displacement (not any rule's output), every N ticks */
static char const *gp_short_name(long definition_index);

enum { GP3_PARK_KINDS = 16 };

static struct
{
	long cam_every, veh_every;
	long veh_last_tick;
	real_point3d veh_last;
	long veh_last_index;
	long park_vehicle;
	real park_body;
	/* ("parkhold": where the parked vehicle is held every tick) */
	boolean park_held;
	long park_kinds[GP3_PARK_KINDS];     /* (definitions; 0 none yet) */
	real park_rises[GP3_PARK_KINDS];
	real_point3d park_at;
	real_vector3d park_forward, park_up;
} gp3 = { 0, 0, -1, { 0.0f, 0.0f, 0.0f }, NONE, NONE, -1.0f };

static void gp3_trace(long tick)
{
	long unit_index;
	struct unit_datum *unit = gp_unit(&unit_index);
	struct object_datum *vehicle;

	if (gp3.park_held && gp3.park_vehicle != NONE && (vehicle = object_try_and_get(gp3.park_vehicle)) != NULL)
	{
		object_set_position(gp3.park_vehicle, &gp3.park_at, &gp3.park_forward, &gp3.park_up);
		memset(&vehicle->object.translational_velocity, 0, sizeof(vehicle->object.translational_velocity));
		memset(&vehicle->object.angular_velocity, 0, sizeof(vehicle->object.angular_velocity));
	}
	/* (the parked vehicle's body on every change, in points of its made maximum) */
	if (gp3.park_vehicle != NONE && (vehicle = object_try_and_get(gp3.park_vehicle)) != NULL &&
		fabsf(vehicle->object.body_vitality - gp3.park_body) > 1e-7f)
	{
		if (gp3.park_body >= 0.0f)
			platform_log("gp %ld vehbody: %s body %.5f (-%.5f of it = %.3f of %.0f made points) dead %d", tick,
				gp_short_name(vehicle->definition_index), vehicle->object.body_vitality, gp3.park_body - vehicle->object.body_vitality,
				(gp3.park_body - vehicle->object.body_vitality) * vehicle->object.maximum_body_vitality, vehicle->object.maximum_body_vitality,
				TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? 1 : 0);
		gp3.park_body = vehicle->object.body_vitality;
	}

	if (!unit || unit->object.parent_object_index == NONE)
	{
		gp3.veh_last_index = NONE;
		/* (on foot with vehtrace on, the nearest vehicle's up and riders - the righting trials) */
		if (unit && gp3.veh_every > 0 && tick % gp3.veh_every == 0)
		{
			struct object_iterator iterator;
			struct object_datum *object, *nearest = NULL;
			real best = 30.0f;

			object_iterator_new(&iterator, _object_mask_vehicle, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				real distance = distance3d(&object->object.position, &unit->object.position);

				if (distance < best && object->object.parent_object_index == NONE)
					best = distance, nearest = object;
			}
			if (nearest)
				platform_log("gp %ld near: %s body %.4f up %.3f at %.2f wu, player %.2f %.2f %.2f action %d", tick,
					gp_short_name(nearest->definition_index), nearest->object.body_vitality, nearest->object.up.k, best, unit->object.position.x, unit->object.position.y, unit->object.position.z,
					(int)player_get(unit->unit.player_index)->action_result);
		}
		if (gp3.cam_every > 0 && tick % gp3.cam_every == 0 && unit)
		{
			struct observer_result const *camera = observer_get_camera(0);

			platform_log("gp %ld cam: on foot cam %.3f %.3f %.3f yaw %.1f pitch %.1f unit %.3f %.3f %.3f", tick, camera->position.x,
				camera->position.y, camera->position.z, atan2f(camera->forward.j, camera->forward.i) * 57.29578f,
				asinf(PIN(camera->forward.k, -1.0f, 1.0f)) * 57.29578f, unit->object.position.x, unit->object.position.y,
				unit->object.position.z);
		}
		return;
	}
	vehicle = object_get(unit->object.parent_object_index);
	if (gp3.cam_every > 0 && tick % gp3.cam_every == 0)
	{
		struct observer_result const *camera = observer_get_camera(0);
		real_vector3d d, h = vehicle->object.forward;
		real behind, side, yaw_cam = atan2f(camera->forward.j, camera->forward.i), yaw_veh;

		h.k = 0.0f;
		normalize3d(&h);
		yaw_veh = atan2f(h.j, h.i);
		d.i = camera->position.x - vehicle->object.position.x;
		d.j = camera->position.y - vehicle->object.position.y;
		d.k = camera->position.z - vehicle->object.position.z;
		/* (behind along the camera's own heading, as measured in the original game) */
		behind = -(d.i * cosf(yaw_cam) + d.j * sinf(yaw_cam));
		side = -d.i * sinf(yaw_cam) + d.j * cosf(yaw_cam);
		{
			/* (is the line from the vehicle to the camera blocked: the camera behind a wall) */
			struct collision_result collision;
			real_point3d from = vehicle->object.position;
			boolean blocked;

			from.z += 1.0f;
			d.k -= 1.0f;
			blocked = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &d,
				NONE, &collision);
			/* (and both faces: 2 = only a surface's back is in the way) */
			if (!blocked && collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
				FLAG(_collision_test_front_facing_surfaces_bit), &from, &d, NONE, &collision))
			{
				blocked = 2;
			}
			d.k += 1.0f;
			struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&unit_definition_get(vehicle->definition_index)->unit.seats,
				unit->unit.parent_seat_index, struct unit_seat);

			platform_log("gp %ld cam: %s seat %d flags %lx state %d cam %.3f %.3f %.3f yaw %.1f pitch %.1f | veh %.3f %.3f %.3f yaw %.1f | dist %.3f behind %.3f side %.3f above %.3f yawdiff %.1f %s",
				tick, gp_short_name(vehicle->definition_index), (int)unit->unit.parent_seat_index, (unsigned long)seat->flags,
				(int)unit->unit.animation.state, camera->position.x, camera->position.y, camera->position.z, yaw_cam * 57.29578f,
				asinf(PIN(camera->forward.k, -1.0f, 1.0f)) * 57.29578f, vehicle->object.position.x, vehicle->object.position.y,
				vehicle->object.position.z, yaw_veh * 57.29578f, magnitude3d(&d), behind, side, d.k,
				(real)remainderf(yaw_cam - yaw_veh, 2.0f * 3.14159265f) * 57.29578f, blocked == 1 ? "BLOCKED" : blocked ? "BACKFACE" : "clear");
		}
	}
	if (gp3.veh_every > 0)
	{
		if (gp3.veh_last_index == unit->object.parent_object_index && gp3.veh_last_tick == tick - 1 && tick % gp3.veh_every == 0)
		{
			real_vector3d move, h = vehicle->object.forward;

			move.i = (vehicle->object.position.x - gp3.veh_last.x) * TICKS_PER_SECOND;
			move.j = (vehicle->object.position.y - gp3.veh_last.y) * TICKS_PER_SECOND;
			move.k = (vehicle->object.position.z - gp3.veh_last.z) * TICKS_PER_SECOND;
			h.k = 0.0f;
			normalize3d(&h);
			/* (the body's whole orientation - pitch (nose up +), roll (left side up +: the left vector's
			height over the up vector's), both vectors, the yaw rate and the camera's yaw - so slip, body roll and pitch
			can be read; appended, the older fields as they were) */
			real_vector3d const *fv = &vehicle->object.forward, *uv = &vehicle->object.up;
			real_vector3d lv;
			struct player_control *player_control_get(short local_player_index);
			struct player_control *pc = player_control_get(0);
			long h2_vehicle_physics_contacts(long vehicle_index);

			cross_product3d(uv, fv, &lv);
			platform_log("gp %ld veh: %s pos %.3f %.3f %.3f yaw %.2f up %.3f | moved %.3f fwd %.3f side %.3f up %.3f wu/s | stick %.2f %.2f | body %.4f | driver flags %lx"
				" | pitch %.2f roll %.2f wz %.1f cam %.2f | f %.4f %.4f %.4f u %.4f %.4f %.4f | contacts %ld",
				tick, gp_short_name(vehicle->definition_index), vehicle->object.position.x, vehicle->object.position.y,
				vehicle->object.position.z, atan2f(h.j, h.i) * 57.29578f, vehicle->object.up.k, magnitude3d(&move),
				move.i * h.i + move.j * h.j, -move.i * h.j + move.j * h.i, move.k, ((struct unit_datum *)vehicle)->unit.throttle.i,
				((struct unit_datum *)vehicle)->unit.throttle.j, vehicle->object.body_vitality, (unsigned long)unit->unit.control_flags,
				asinf(PIN(fv->k, -1.0f, 1.0f)) * 57.29578f, atan2f(lv.k, uv->k) * 57.29578f,
				vehicle->object.angular_velocity.k * TICKS_PER_SECOND * 57.29578f, pc ? pc->desired_angles.yaw * 57.29578f : 0.0f,
				fv->i, fv->j, fv->k, uv->i, uv->j, uv->k, h2_vehicle_physics_contacts(unit->object.parent_object_index));
		}
		gp3.veh_last_index = unit->object.parent_object_index;
		gp3.veh_last_tick = tick;
		gp3.veh_last = vehicle->object.position;
	}
}

/* "wallpark NAME YAW": a vehicle NAME made at rest with its
back to the nearest wall behind the player's position along YAW + 180 (its
nose along YAW), and the player stood beside its driver's seat looking at
the wall - Halo 3's boarding next to an obstacle */
static void gp3_wallpark(long unit_index, struct unit_datum *unit, char const *name, float yaw_degrees)
{
	struct tag_iterator tags;
	long tag_index, found = NONE, vehicle_index;
	real yaw = (yaw_degrees < -900.0f ? atan2f(unit->unit.aiming_vector.j, unit->unit.aiming_vector.i) * 57.29578f : yaw_degrees) * 0.017453292f;
	real_vector3d back = { -cosf(yaw), -sinf(yaw), 0.0f }, ray, forward = { cosf(yaw), sinf(yaw), 0.0f };
	real_point3d from = unit->object.position, at;
	struct collision_result collision;
	real wall = 20.0f, radius;
	struct object_placement_data data;

	tag_iterator_new(&tags, 'vehi');
	while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
	{
		char const *n = tag_get_name(tag_index), *slash = n ? strrchr(n, '\\') : NULL;

		if (slash && !strcmp(slash + 1, name))
			found = tag_index;
	}
	if (found == NONE)
	{
		platform_log("gp wallpark: no vehicle %s", name);
		return;
	}
	from.z += 0.8f;
	scale_vector3d(&back, 20.0f, &ray);
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit), &from, &ray, unit_index, &collision))
	{
		wall = 20.0f * collision.t;
	}
	radius = object_definition_get(found)->object.bounding_radius;
	/* (its centre half its bounding radius plus a little off the wall: its back touching) */
	at = unit->object.position;
	at.x += back.i * MAX(wall - radius * 0.55f, 0.0f);
	at.y += back.j * MAX(wall - radius * 0.55f, 0.0f);
	at.z += 0.3f;
	object_placement_data_new(&data, found, NONE);
	data.position = at;
	data.forward = forward;
	vehicle_index = object_new(&data);
	gp3.park_vehicle = vehicle_index;
	platform_log("gp %ld wallpark: %s made %lx at %.2f %.2f %.2f yaw %.1f, wall %.2f behind the start, radius %.2f", (long)game_time_get(),
		tag_get_name(found), (unsigned long)vehicle_index, at.x, at.y, at.z, yaw_degrees, wall, radius);
}

/* the dummy's vitality on every change, every projectile a tick */
static void gp_spec_watch(long tick)
{
	struct object_datum *dummy = gp.dummy != NONE && gp.dummy != 0 ? object_try_and_get(gp.dummy) : NULL;

	if (dummy && (fabsf(dummy->object.shield_vitality - gp.dummy_shield) > 1e-6f || fabsf(dummy->object.body_vitality - gp.dummy_body) > 1e-6f))
	{
		platform_log("gp %ld dummy: shield %.4f (-%.3f) body %.4f (-%.3f) dead %d pos %.3f %.3f %.3f", tick,
			dummy->object.shield_vitality, (gp.dummy_shield - dummy->object.shield_vitality) * dummy->object.maximum_shield_vitality,
			dummy->object.body_vitality, (gp.dummy_body - dummy->object.body_vitality) * dummy->object.maximum_body_vitality,
			TEST_FLAG(dummy->object.damage_flags, _object_dead_bit) ? 1 : 0,
			dummy->object.position.x, dummy->object.position.y, dummy->object.position.z);
		gp.dummy_shield = dummy->object.shield_vitality;
		gp.dummy_body = dummy->object.body_vitality;
	}
	{
		/* (the player's melee: its start and end) */
		static int last_melee = 0;
		long unit_index;
		struct unit_datum *unit = gp_unit(&unit_index);
		int melee = unit && unit->object.type == _object_type_biped ? (int)((struct biped_datum *)unit)->biped.player_melee_ticks : 0;

		if ((melee != 0) != (last_melee != 0))
			platform_log("gp %ld melee: ticks %d (attack tick %d) pos %.3f %.3f %.3f", tick, melee,
				unit ? (int)((struct biped_datum *)unit)->biped.player_melee_attack_tick : -1,
				unit ? unit->object.position.x : 0.0f, unit ? unit->object.position.y : 0.0f, unit ? unit->object.position.z : 0.0f);
		last_melee = melee;
	}
	if (gp.nades)
	{
		struct object_iterator iterator;
		struct object_datum *object;

		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			char const *name = tag_get_name(object->definition_index), *slash = name ? strrchr(name, '\\') : NULL;

			platform_log("gp %ld proj %lx %s: pos %.3f %.3f %.3f vel %.3f %.3f %.3f parent %lx", tick, (unsigned long)iterator.index,
				slash ? slash + 1 : name, object->object.position.x, object->object.position.y, object->object.position.z,
				object->object.translational_velocity.i * TICKS_PER_SECOND, object->object.translational_velocity.j * TICKS_PER_SECOND,
				object->object.translational_velocity.k * TICKS_PER_SECOND, (unsigned long)object->object.parent_object_index);
		}
	}
}

/* (a hold kept up a game tick at a time: the pad's own hold counts its
reads, several a tick and fewer when the frame rate falls) */
static void gp_hold_update(long tick)
{
	if (gp.hold_delay > 0 && --gp.hold_delay == 0)
	{
		gp.hold_ticks = 45;
		gp.hold_sticks[0] = gp.hold_sticks[1] = gp.hold_sticks[2] = gp.hold_sticks[3] = 0.0f;
		platform_log("gp %ld: hold %ld for 45 ticks", tick, gp.hold_buttons);
	}
	if (gp.hold_ticks > 0)
	{
		gp.hold_ticks--;
		test_input_hold_pad(gp.hold_sticks[0], gp.hold_sticks[1], gp.hold_sticks[2], gp.hold_sticks[3], (int)gp.hold_buttons,
			gp.hold_ticks > 0 ? 1000 : 0);
		if (!gp.hold_ticks)
			platform_log("gp %ld: hold %ld ends", tick, gp.hold_buttons);
	}
}

static void gp_update(void)
{
	long unit_index, tick = (long)game_time_get();
	struct unit_datum *unit;
	boolean changed;

	gp_hold_update(tick);
	if (gp.shield_ticks > 0)
	{
		long held_unit;
		struct unit_datum *held = gp_unit(&held_unit);

		gp.shield_ticks--;
		if (held)
			held->object.shield_vitality = gp.shield_value;
	}
	gp_watch(tick);
	gp3_trace(tick);
	if (gp.freeze_ticks > 0)
	{
		struct object_datum *vehicle = gp.freeze_vehicle != NONE ? object_try_and_get(gp.freeze_vehicle) : NULL;

		gp.freeze_ticks--;
		if (vehicle)
		{
			object_set_position(gp.freeze_vehicle, &gp.freeze_position, &gp.freeze_forward, &gp.freeze_up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
		}
	}
	gp_queue_run(tick);
	gp_spec_watch(tick);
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

/* ---------- vehicles: the seats as the engine would let
the player into them, and a boarding by the real button */

real unit_seat_entry_radius_h2(struct unit_seat const *seat);
long unit_seat_occupant(long vehicle_index, short seat_index);
short unit_seat_boarding_target(long vehicle_index, short seat_index);

static long gp_vehicle_nth(long n)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long i = 0;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		if (i++ == n)
			return iterator.index;
	}
	return NONE;
}

static char const *gp_short_name(long definition_index)
{
	char const *name = tag_get_name(definition_index), *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : (name ? name : "?");
}

/* "seats": every vehicle on the level (its index for "board"), each seat's
label, flags, entry radius, its entrance point (NONE: the player's biped
has no enter animation for the seat's label - he cannot get in) and whether
it is free */
static void gp_seats(long unit_index)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long n = 0;

	/* (the player's graph's seats: those a seat's label must name, with an enter animation) */
	{
		struct unit_datum *unit = unit_get(unit_index);
		struct unit_definition *unit_definition = unit_definition_get(unit->definition_index);
		struct animation_graph *graph = unit_definition->object.animation_graph.index != NONE ?
			animation_graph_definition_get(unit_definition->object.animation_graph.index) : NULL;
		short k;
		char text[1024];
		int used = 0;

		text[0] = 0;
		for (k = 0; graph && k < graph->unit_seats.count; k++)
		{
			struct animation_graph_unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, k, struct animation_graph_unit_seat);
			short enter = seat->animations.count > _unit_seat_animation_seat_enter ?
				animation_graph_animation_index_get(&seat->animations)[_unit_seat_animation_seat_enter].animation_index : NONE;

			if (used < (int)sizeof(text) - 48)
				used += snprintf(text + used, sizeof(text) - used, " %s%s", seat->label, VALID_INDEX(enter, graph->animations.count) ? "" : "(no enter)");
		}
		platform_log("gp seats: the player's graph %s: %d seats:%s", unit_definition->object.animation_graph.index != NONE ?
			tag_get_name(unit_definition->object.animation_graph.index) : "none", graph ? (int)graph->unit_seats.count : 0, text);
	}
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long vehicle_index = iterator.index;
		struct unit_definition *definition = unit_definition_get(object->definition_index);
		short seat_index;

		platform_log("gp seats: %ld %s at %.2f %.2f %.2f parent %lx forward %.2f %.2f %.2f up %.2f: %d seats", n++, tag_get_name(object->definition_index),
			object->object.position.x, object->object.position.y, object->object.position.z, (unsigned long)object->object.parent_object_index,
			object->object.forward.i, object->object.forward.j, object->object.forward.k, object->object.up.k,
			(int)definition->unit.seats.count);
		for (seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
		{
			struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
			real_point3d entry, exit_point;
			boolean have = unit_get_seat_entrance_point(unit_index, vehicle_index, seat_index, &entry, &exit_point, NULL);
			long occupant = NONE;
			boolean free_seat = unit_can_enter_seat(unit_index, vehicle_index, seat_index, &occupant);

			platform_log("gp seats:   %d %-24s flags %08lx radius %.2f entrance %s %.2f %.2f %.2f (%.2f from the centre) %s",
				(int)seat_index, seat->label, (unsigned long)seat->flags, unit_seat_entry_radius_h2(seat),
				have ? "at" : "NONE", have ? entry.x : 0.0f, have ? entry.y : 0.0f, have ? entry.z : 0.0f,
				have ? distance3d(&entry, &object->object.position) : 0.0f, free_seat ? "free" : (occupant != NONE ? "taken" : "not enterable"));
		}
	}
}

/* "board N SEAT [BUTTONS]": the player stood at vehicle N's seat SEAT's
entrance point (on his feet, facing the vehicle, still), then the pad's
BUTTONS (default 128: X, this engine's action button) held 45 ticks by the
real input path; the player's action, its object and seat, and the seat he
sits in logged each tick for 90 ticks. SEAT -1: beside the vehicle's
centre, 1.5 units to its left. */
static void gp_board(long unit_index, struct unit_datum *unit, long n, short seat_index, long buttons)
{
	long vehicle_index = gp_vehicle_nth(n);
	struct object_datum *vehicle = vehicle_index != NONE ? object_get(vehicle_index) : NULL;
	real_point3d entry, exit_point, at;
	real_vector3d forward;
	void h2_range_inject(char const *command, long delay);
	char hold[64];

	if (!vehicle)
	{
		platform_log("gp board: no vehicle %ld", n);
		return;
	}
	if (gp.board_entry && seat_index >= 0 && seat_index < unit_definition_get(vehicle->definition_index)->unit.seats.count &&
		h3_gameplay_seat_entry_point(vehicle_index, TAG_BLOCK_GET_ELEMENT(&unit_definition_get(vehicle->definition_index)->unit.seats,
			seat_index, struct unit_seat), &at))
	{
		platform_log("gp board: %ld seat %d: at its Halo 3 entry point", n, (int)seat_index);
	}
	else if (seat_index >= 0 && unit_get_seat_entrance_point(unit_index, vehicle_index, seat_index, &entry, &exit_point, NULL))
	{
		/* (standing outside it: the entrance point moved OUT units away from
		the vehicle's centre, on the level - the player walked up to it) */
		real dx = entry.x - vehicle->object.position.x, dy = entry.y - vehicle->object.position.y, d = sqrtf(dx * dx + dy * dy);

		at = entry;
		if (d > 0.01f)
		{
			at.x += dx / d * gp.board_out;
			at.y += dy / d * gp.board_out;
		}
	}
	else
	{
		/* (left of its forward) */
		at = vehicle->object.position;
		at.x += -vehicle->object.forward.j * 1.5f;
		at.y += vehicle->object.forward.i * 1.5f;
	}
	at.z += 0.05f;
	forward.i = vehicle->object.position.x - at.x;
	forward.j = vehicle->object.position.y - at.y;
	forward.k = 0.0f;
	if (normalize3d(&forward) < 0.01f)
		forward = vehicle->object.forward;
	{
		real_vector3d up = { 0.0f, 0.0f, 1.0f };

		object_set_position(unit_index, &at, &forward, &up);
	}
	unit->object.translational_velocity.i = unit->object.translational_velocity.j = unit->object.translational_velocity.k = 0.0f;
	unit->unit.desired_facing_vector = forward;
	unit->unit.desired_aiming_vector = forward;
	unit->unit.desired_looking_vector = forward;
	platform_log("gp board: %ld %s seat %d: the player put at %.2f %.2f %.2f (%.2f from its centre), holding %ld", n,
		tag_get_name(vehicle->definition_index), (int)seat_index, at.x, at.y, at.z, distance3d(&at, &vehicle->object.position), buttons);
	snprintf(hold, sizeof(hold), "@equip gp hold %ld 45", buttons);
	if (!gp.board_direct)
		h2_range_inject(hold, 3);
	gp.watch_ticks = 90;
	gp.watch_last_parent = -2;
}

/* "flip N": vehicle N turned over (on its back, where it is), for "board N -1" to right it */
static void gp_flip(long n)
{
	long vehicle_index = gp_vehicle_nth(n);
	struct object_datum *vehicle = vehicle_index != NONE ? object_get(vehicle_index) : NULL;
	real_point3d at;
	real_vector3d up = { 0.0f, 0.0f, -1.0f }, forward;

	if (!vehicle)
	{
		platform_log("gp flip: no vehicle %ld", n);
		return;
	}
	at = vehicle->object.position;
	at.z += 1.0f;
	forward = vehicle->object.forward;
	forward.k = 0.0f;
	normalize3d(&forward);
	object_set_position(vehicle_index, &at, &forward, &up);
	platform_log("gp flip: %ld %s turned over at %.2f %.2f %.2f", n, tag_get_name(vehicle->definition_index), at.x, at.y, at.z);
}

static void gp_watch(long tick)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	struct object_datum *action_object;

	if (gp.watch_ticks <= 0 || !player || !unit)
		return;
	gp.watch_ticks--;
	action_object = player->action_object_index != NONE ? object_try_and_get(player->action_object_index) : NULL;
	if (unit->object.parent_object_index != gp.watch_last_parent || player->action_result != gp.watch_last_result ||
		player->action_seat_index != gp.watch_last_seat || !gp.watch_ticks)
	{
		struct object_datum *parent = unit->object.parent_object_index != NONE ? object_try_and_get(unit->object.parent_object_index) : NULL;

		platform_log("gp %ld board: action %d (%s seat %d) | in %s seat %d | pos %.2f %.2f %.2f%s", tick, (int)player->action_result,
			action_object ? gp_short_name(action_object->definition_index) : "-", (int)player->action_seat_index,
			parent ? gp_short_name(parent->definition_index) : "-", (int)unit->unit.parent_seat_index,
			unit->object.position.x, unit->object.position.y, unit->object.position.z, gp.watch_ticks ? "" : " (watch ends)");
		gp.watch_last_parent = unit->object.parent_object_index;
		gp.watch_last_result = player->action_result;
		gp.watch_last_seat = player->action_seat_index;
	}
	if (action_object && player->action_object_index != NONE && player->action_result == _player_action_result_flip_vehicle)
		platform_log("gp %ld board: %s up %.2f", tick, gp_short_name(action_object->definition_index), action_object->object.up.k);
}

/* (dblast's blast) the damage effect damage_index exploding BEHIND
world units behind the dummy's origin and UP above it, the dummy's loss
logged: FALSE when no dummy or no effect */
static boolean gp_dblast(long found, float behind, float up)
{
	struct object_datum *dummy = gp.dummy != NONE ? object_try_and_get(gp.dummy) : NULL;

	if (!dummy || found == NONE)
		return FALSE;
	{
		struct damage_data data;
		real_point3d at = dummy->object.position;
		real fi = dummy->object.forward.i, fj = dummy->object.forward.j, f = sqrtf(fi * fi + fj * fj);

		if (f < 0.01f)
			fi = 1.0f, fj = 0.0f, f = 1.0f;
		at.x -= fi / f * behind;
		at.y -= fj / f * behind;
		at.z += up;
		damage_data_new(&data, found);
		data.origin = data.epicenter = at;
		data.location = dummy->object.location;
		data.direction.i = data.direction.j = 0.0f;
		data.direction.k = -1.0f;
		gp.dummy_shield = dummy->object.shield_vitality;
		gp.dummy_body = dummy->object.body_vitality;
		area_of_effect_cause_damage(&data, NONE);
		platform_log("gp: dblast %s %.3f behind %.3f up: dummy shield %.4f body %.4f points %.3f dead %d", tag_get_name(found), behind, up,
			dummy->object.shield_vitality, dummy->object.body_vitality,
			(gp.dummy_shield - dummy->object.shield_vitality) * dummy->object.maximum_shield_vitality +
			(gp.dummy_body - dummy->object.body_vitality) * dummy->object.maximum_body_vitality,
			TEST_FLAG(dummy->object.damage_flags, _object_dead_bit) ? 1 : 0);
		gp.dummy_shield = dummy->object.shield_vitality;
		gp.dummy_body = dummy->object.body_vitality;
	}
	return TRUE;
}

static boolean gp_test_command(char const *command)
{
	long unit_index, n = 0;
	struct unit_datum *unit;
	float points;

	if (strncmp(command, "@equip gp ", 10))
		return FALSE;
	command += 10;
	if (sscanf(command, "player %ld", &n) == 1)
	{
		gp_local_player = (short)(n >= 0 && n < MAXIMUM_LOCAL_PLAYERS ? n : 0);
		return TRUE;
	}
	unit = gp_unit(&unit_index);
	if (sscanf(command, "trace %ld", &n) == 1)
	{
		gp.every = n;
		gp.last_tick = -1;
		platform_log("gp: trace every %ld ticks", n);
	}
	else if (!strncmp(command, "script ", 7))
		gp_script(command + 7);
	else if (!strcmp(command, "revert"))
	{
		/* (tests: the pause menu's REVERT TO LAST SAVE) */
		void main_revert_map(void);

		main_revert_map();
	}
	else if (sscanf(command, "hold %ld %ld", &gp.hold_buttons, &n) == 2)
	{
		/* (buttons as "@aim pad"'s: 1 RT, 2 LT, 8 A, 16 B, 64 Y, 128 X, 256 white/LB, 512 black/RB;
		then, if given, the sticks LX LY RX RY, -1..1) */
		gp.hold_ticks = n;
		gp.hold_sticks[0] = gp.hold_sticks[1] = gp.hold_sticks[2] = gp.hold_sticks[3] = 0.0f;
		sscanf(command, "hold %*ld %*ld %f %f %f %f", &gp.hold_sticks[0], &gp.hold_sticks[1], &gp.hold_sticks[2], &gp.hold_sticks[3]);
		test_input_hold_pad(gp.hold_sticks[0], gp.hold_sticks[1], gp.hold_sticks[2], gp.hold_sticks[3], (int)gp.hold_buttons, n > 0 ? 1000 : 0);
		platform_log("gp %ld: press %ld for %ld ticks", (long)game_time_get(), gp.hold_buttons, n);
	}
	else if (!strncmp(command, "armed ", 6))
	{
		snprintf(gp.armed, sizeof(gp.armed), "%s", command + 6);
		platform_log("gp: armed %s (run once the player holds a weapon)", gp.armed);
	}
	else if (!strncmp(command, "marker ", 7))
	{
		/* ("marker NAME MARKER": every object whose tag name holds NAME - how many of its marker MARKER are found
		on it as it is, and where the first is) */
		char name[96] = "", marker[64] = "";
		struct object_iterator it;
		struct object_datum *o;

		sscanf(command + 7, "%95s %63[^\n]", name, marker);
		object_iterator_new(&it, _object_mask_all, 0);
		while ((o = object_iterator_next(&it)) != NULL)
		{
			char const *tag = tag_get_name(o->definition_index);
			struct object_marker m;
			short found;

			if (!tag || !strstr(tag, name))
				continue;
			found = object_get_marker_by_name(it.index, marker, &m, 1);
			platform_log("gp %ld: marker %s '%s': %d found, node %d at %.2f %.2f %.2f forward %.3f %.3f %.3f up %.3f %.3f %.3f", (long)game_time_get(), tag,
				marker, (int)found, (int)m.node_index, m.matrix.position.x, m.matrix.position.y, m.matrix.position.z, m.matrix.forward.i,
				m.matrix.forward.j, m.matrix.forward.k, m.matrix.up.i, m.matrix.up.j, m.matrix.up.k);
		}
	}
	else if (!strncmp(command, "nodes ", 6))
	{
		/* ("nodes NAME": every object whose tag name holds NAME - its position, its parent, its first node's
		origin in the world and the parent's - the held-weapon check: where a unit's weapon is drawn) */
		struct object_iterator it;
		struct object_datum *o;

		object_iterator_new(&it, _object_mask_all, 0);
		while ((o = object_iterator_next(&it)) != NULL)
		{
			char const *name = tag_get_name(o->definition_index);
			real_matrix4x3 const *m = object_get_node_matrix(it.index, 0);
			real_matrix4x3 const *pm = o->object.parent_object_index != NONE ? object_get_node_matrix(o->object.parent_object_index, 0) : NULL;

			if (!name || !strstr(name, command + 6))
				continue;
			if (o->object.parent_object_index != NONE)
			{
				struct object_marker hand;
				short found = object_get_marker_by_name(o->object.parent_object_index, "right hand", &hand, 1);

				platform_log("gp %ld: nodes: its holder's \"right hand\": %d found, node %d", (long)game_time_get(), (int)found, (int)hand.node_index);
				{
					struct object_datum *holder = object_get(o->object.parent_object_index);
					struct object_definition *hd = (struct object_definition *)tag_get('obje', holder->definition_index);
					short mi = model_find_marker(hd->object.model.index, "right hand");
					short rc;
					byte const *perms = object_get_region_permutations(o->object.parent_object_index, &rc);

					if (mi != NONE)
					{
						struct model *model = (struct model *)tag_get('mode', hd->object.model.index);
						struct model_marker *mk = TAG_BLOCK_GET_ELEMENT(&model->markers, mi, struct model_marker);
						struct model_marker_instance *in = mk->instances.count ? TAG_BLOCK_GET_ELEMENT(&mk->instances, 0, struct model_marker_instance) : NULL;

						platform_log("gp: nodes: holder's model marker %d '%s': %ld instances, first region %d permutation %d node %d; the holder's region 0 permutation %d, %d nodes",
							(int)mi, mk->name, (long)mk->instances.count, in ? (int)in->region_index : -1, in ? (int)in->permutation_index : -1,
							in ? (int)in->node_index : -1, perms ? (int)perms[0] : -1, (int)model->nodes.count);
					}
					else
						platform_log("gp: nodes: holder's model has no \"right hand\" marker by name");
				}
			}
			platform_log("gp %ld: nodes %s %08lx: position %.2f %.2f %.2f parent %08lx node 0 at %.2f %.2f %.2f scale %.2f (parent's %.2f %.2f %.2f)",
				(long)game_time_get(), name, (unsigned long)it.index, o->object.position.x, o->object.position.y, o->object.position.z,
				(unsigned long)o->object.parent_object_index, m ? m->position.x : 0.0f, m ? m->position.y : 0.0f,
				m ? m->position.z : 0.0f, m ? m->scale : 0.0f, pm ? pm->position.x : 0.0f, pm ? pm->position.y : 0.0f,
				pm ? pm->position.z : 0.0f);
		}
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
	else if (sscanf(command, "stun %ld", &n) == 1)
	{
		/* ("stun N": the shield kept from recharging N ticks, as after a hit - the HUD's empty-shield flash) */
		unit->object.shield_stun_ticks = (short)n;
		platform_log("gp %ld: shield stunned %ld ticks", (long)game_time_get(), n);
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
			/* ("blast NAME DISTANCE own": the player's own blast, as his grenade's would be - a suicide) */
			if (strstr(command + 6, " own"))
			{
				data.owner_player_index = unit->unit.player_index;
				data.owner_object_index = unit_index;
				data.owner_team_index = player_get(unit->unit.player_index)->team_index;
			}
			area_of_effect_cause_damage(&data, NONE);
			{
				/* (and from the body capsule, as Halo 3 measures it) */
				real h3_spec_explosion_capsule(long object_index, real_point3d const *epicenter, real_point3d *point);
				real_point3d point;
				real radius = h3_spec_explosion_capsule(unit_index, &at, &point);

				platform_log("gp: blast %s %.2f from the feet (%.2f from the centre, %.3f from the body capsule): shield %.4f body %.4f points %.3f",
					tag_get_name(found), distance,
					(real)sqrt(distance3d(&at, &unit->object.bounding_sphere_center) * distance3d(&at, &unit->object.bounding_sphere_center)),
					MAX(0.0f, (real)distance3d(&at, &point) - radius), unit->object.shield_vitality, unit->object.body_vitality,
					(1.0f - unit->object.shield_vitality) * unit->object.maximum_shield_vitality + (1.0f - unit->object.body_vitality) * unit->object.maximum_body_vitality);
			}
		}
	}
	else if (!strncmp(command, "killai ", 7))
	{
		/* ("killai NAME": every living actor whose variant's
		name holds NAME killed - the leader-death test) */
		struct object_iterator iterator;
		struct object_datum *other;
		long killed = 0;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((other = object_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *u = (struct unit_datum *)other;
			char const *name = tag_get_name(other->definition_index);

			if (iterator.index == unit_index || u->unit.actor_index == NONE || !name || !strstr(name, command + 7) ||
				TEST_FLAG(other->object.damage_flags, _object_dead_bit))
			{
				continue;
			}
			unit_kill(iterator.index);
			killed++;
		}
		platform_log("gp %ld: killai %s: %ld killed", (long)game_time_get(), command + 7, killed);
	}
	else if (!strncmp(command, "vol ", 4))
	{
		/* ("vol NAME YAW": the player put on the ground at the middle of the mission's trigger volume NAME - the original game's
		tests' teleports into tv_jw_01..08 -, as "tp") */
		boolean h3_campaign_volume_middle(char const *name, real_point3d *middle);
		char name[64] = "", again[160];
		float yaw = 0.0f;
		real_point3d middle;

		sscanf(command + 4, "%63s %f", name, &yaw);
		if (h3_campaign_volume_middle(name, &middle))
		{
			char x[24], y[24], z[24];
			float const v[3] = { middle.x, middle.y, middle.z };
			char *out[3] = { x, y, z };
			int k;

			/* (fixed point by hand: this build's -malign-double passes doubles to the C library's printf where it does not look) */
			for (k = 0; k < 3; k++)
			{
				long c = (long)floorf(fabsf(v[k]) * 100.0f + 0.5f);

				snprintf(out[k], 24, "%s%ld.%02ld", v[k] < 0.0f ? "-" : "", c / 100, c % 100);
			}
			snprintf(again, sizeof(again), "@equip gp tp %s %s %ld %s", x, y, (long)yaw, z);
			platform_log("gp %ld: vol %s: middle at %ld %ld %ld", (long)game_time_get(), name, (long)middle.x, (long)middle.y, (long)middle.z);
			gp_test_command(again);
		}
		else
			platform_log("gp: vol %s: no such trigger volume", name);
	}
	else if (!strncmp(command, "surfaces", 8))
	{
		/* ("surfaces", with HALO_H3_COLLISION_LOG=1: the game's collision
		tested across every collision surface the map gave the level -
		h3_level_collision_samples: from just in front of each one's middle to
		just behind it, against the level, scenery and machines, as a walking
		player meets them. A surface nothing is hit at is one the made level
		lost: counted for the level's own and for each placement of instanced
		geometry, the worst placements named) */
		struct h3_level_collision_sample const *samples;
		long count = h3_level_collision_samples(&samples);
		long i, tested = 0, missed = 0, level_tested = 0, level_missed = 0, breakable = 0, breakable_missed = 0, outside = 0, farther = 0, missed_cut = 0, own_solid = 0;
		long missed_wide = 0, piece_missed_wide = 0, level_missed_wide = 0, pieces_wide = 0;
		long piece = NONE - 1, piece_tested = 0, piece_missed = 0, pieces = 0, pieces_missing = 0, pieces_partly = 0;
		float piece_at[3] = { 0.0f, 0.0f, 0.0f };
		unsigned long flags = FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
			FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit);

		for (i = 0; i <= count; i++)
		{
			struct h3_level_collision_sample const *sample = i < count ? &samples[i] : NULL;

			if (!sample || sample->piece != piece)
			{
				if (piece >= 0 && piece_tested)
				{
					pieces++;
					if (piece_missed == piece_tested)
						pieces_missing++;
					else if (piece_missed * 10 > piece_tested)
						pieces_partly++;
					if (piece_missed_wide)
						pieces_wide++;
					if (piece_missed * 10 > piece_tested || piece_missed_wide)
						platform_log("gp surfaces: placement %ld about %.2f %.2f %.2f: %ld of its %ld surfaces have no collision (%ld of them "
							"a quarter unit or more across)", piece, piece_at[0], piece_at[1], piece_at[2], piece_missed, piece_tested,
							piece_missed_wide);
				}
				piece_tested = piece_missed = piece_missed_wide = 0;
				if (sample)
				{
					piece = sample->piece;
					memcpy(piece_at, sample->point, sizeof(piece_at));
				}
			}
			if (sample)
			{
				real_point3d from;
				real_vector3d along;
				struct collision_result hit;
				boolean met;

				/* (the map's flag 0x10: a surface marked not valid, left out) */
				if (sample->flags & 0x10)
					continue;
				/* (and one whose front is solid in the map's own collision BSP:
				nothing reaches it there either) */
				if (sample->front_solid)
				{
					own_solid++;
					continue;
				}
				from.x = sample->point[0] + 0.05f * sample->normal[0];
				from.y = sample->point[1] + 0.05f * sample->normal[1];
				from.z = sample->point[2] + 0.05f * sample->normal[2];
				along.i = -0.1f * sample->normal[0];
				along.j = -0.1f * sample->normal[1];
				along.k = -0.1f * sample->normal[2];
				/* (a surface whose front is not in the level's leaves - a piece's
				part sunk in the ground or in a wall - is not one a player meets,
				and no test from there finds anything: counted apart) */
				if (bsp3d_test_point(global_bsp3d_get(), 0, &from) == NONE)
				{
					outside++;
					continue;
				}
				met = collision_test_vector(flags, &from, &along, NONE, &hit);
				/* (nothing met from so near: from farther in front - the near
				point may lie in a neighbouring piece's solid, where a test finds
				nothing - and met only if what is hit is at the surface) */
				{
					static float const fronts[3] = { 0.2f, 0.5f, 1.0f };
					int f;

					for (f = 0; !met && f < 3; f++)
					{
						real_point3d far_from;
						real_vector3d far_along;
						struct collision_result far_hit;

						far_from.x = sample->point[0] + fronts[f] * sample->normal[0];
						far_from.y = sample->point[1] + fronts[f] * sample->normal[1];
						far_from.z = sample->point[2] + fronts[f] * sample->normal[2];
						far_along.i = -(fronts[f] + 0.05f) * sample->normal[0];
						far_along.j = -(fronts[f] + 0.05f) * sample->normal[1];
						far_along.k = -(fronts[f] + 0.05f) * sample->normal[2];
						if (bsp3d_test_point(global_bsp3d_get(), 0, &far_from) != NONE &&
							collision_test_vector(flags, &far_from, &far_along, NONE, &far_hit) &&
							fabsf(far_hit.t * (fronts[f] + 0.05f) - fronts[f]) < 0.03f)
						{
							met = TRUE;
							hit = far_hit;
							farther++;
						}
					}
				}
				tested++, piece_tested++;
				if (sample->piece < 0)
					level_tested++;
				if (sample->flags & 8)
				{
					if (breakable++ < 12)
						platform_log("gp surfaces: breakable surface at %.2f %.2f %.2f (normal %.2f %.2f %.2f, material %d, placement %ld): %s",
							sample->point[0], sample->point[1], sample->point[2], sample->normal[0], sample->normal[1], sample->normal[2],
							(int)sample->material, sample->piece, met ? "collision" : "no collision");
				}
				if (!met)
				{
					missed++, piece_missed++;
					if (sample->corners > 8)
						missed_cut++;
					/* (one a player could fit through: a quarter unit or more from the point to its farthest corner) */
					if (sample->across >= 0.25f)
					{
						missed_wide++, piece_missed_wide++;
						if (sample->piece < 0)
							level_missed_wide++;
					}
					if (sample->piece < 0)
					{
						if (level_missed++ < 40)
							platform_log("gp surfaces: the level's own surface at %.2f %.2f %.2f (normal %.2f %.2f %.2f, flags %x, material %d) "
								"has no collision", sample->point[0], sample->point[1], sample->point[2], sample->normal[0], sample->normal[1],
								sample->normal[2], (unsigned)sample->flags, (int)sample->material);
					}
					else if (sample->across >= 0.25f ? piece_missed_wide <= 6 : piece_missed <= 2)
						platform_log("gp surfaces: placement %ld: its surface at %.2f %.2f %.2f (normal %.2f %.2f %.2f, flags %x, %d corners, "
							"%.2f across) has no collision", sample->piece, sample->point[0], sample->point[1], sample->point[2],
							sample->normal[0], sample->normal[1], sample->normal[2], (unsigned)sample->flags, (int)sample->corners,
							sample->across);
					if (sample->flags & 8)
						breakable_missed++;
				}
			}
		}
		platform_log("gp %ld: surfaces: %ld tested, %ld without collision; the level's own %ld, %ld without; %ld placements, %ld with none "
			"of their collision, %ld more missing over a tenth; breakable %ld, %ld without; %ld more surfaces face no leaf of the level "
			"(not tested), %ld more lie behind another face of their own BSP (not tested); %ld of those met were met only from farther "
			"in front; %ld of those without have more than 8 corners; WIDE (a quarter unit or more across) without collision: %ld, the "
			"level's own %ld, in %ld placements", (long)game_time_get(), tested, missed, level_tested, level_missed,
			pieces, pieces_missing, pieces_partly, breakable, breakable_missed, outside, own_solid, farther, missed_cut, missed_wide,
			level_missed_wide, pieces_wide);
	}
	else if (!strncmp(command, "near ", 5))
	{
		/* ("near X Y Z R": the scenery, machines and light fixtures whose
		bounding sphere's centre is within R of the point - each one's kind,
		origin, sphere, cluster and whether the engine counts it outside the
		map; and what a test straight down from the point meets) */
		real_point3d at, from;
		real_vector3d down = { 0.0f, 0.0f, -3.0f };
		struct object_iterator iterator;
		struct object_datum *object;
		struct collision_result hit;
		float r = 1.0f;
		long count = 0;

		if (sscanf(command + 5, "%f %f %f %f", &at.x, &at.y, &at.z, &r) >= 3)
		{
			object_iterator_new(&iterator, FLAG(_object_type_scenery) | FLAG(_object_type_machine) | FLAG(_object_type_light_fixture), 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				real_point3d const *c = &object->object.bounding_sphere_center;
				float d = sqrtf((c->x - at.x) * (c->x - at.x) + (c->y - at.y) * (c->y - at.y) + (c->z - at.z) * (c->z - at.z));

				if (d > r)
					continue;
				count++;
				platform_log("gp near: %s type %d origin %.2f %.2f %.2f sphere %.2f %.2f %.2f radius %.2f (%.2f away) cluster %d leaf %ld%s",
					tag_get_name(object->definition_index), (int)object->object.type, object->object.position.x, object->object.position.y,
					object->object.position.z, c->x, c->y, c->z, object->object.bounding_sphere_radius, d,
					(int)object->object.location.cluster_index, (long)object->object.location.leaf_index,
					TEST_FLAG(object->object.flags, _object_outside_of_map_bit) ? ", OUTSIDE THE MAP" : "");
			}
			from = at;
			from.z += 1.5f;
			if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
				&from, &down, NONE, &hit))
			{
				object = hit.type == _collision_result_object && hit.object_index != NONE ? (struct object_datum *)object_try_and_get(hit.object_index) : NULL;
				platform_log("gp near: down from %.2f over it: met %s at z %.2f", 1.5f, object ? tag_get_name(object->definition_index) : "the level",
					hit.point.z);
			}
			else
				platform_log("gp near: down from 1.50 over it: nothing within 3");
			platform_log("gp %ld: near %.2f %.2f %.2f: %ld objects within %.2f, the point's leaf %ld", (long)game_time_get(), at.x, at.y, at.z,
				count, r, (long)bsp3d_test_point(global_bsp3d_get(), 0, &at));
		}
	}
	else if (!strncmp(command, "rays ", 5))
	{
		/* ("rays FILE": each line of FILE "X Y Z DX DY DZ LABEL" a collision
		test from X Y Z along DX DY DZ against what stops a living biped -
		the level, scenery, machines -, its first hit logged: a level's walls
		and floors checked at many places in one run) */
		FILE *file = fopen(command + 5, "r");
		char text[256];
		long count = 0, hits = 0;

		while (file && fgets(text, sizeof(text), file))
		{
			real_point3d from;
			real_vector3d along;
			char label[64] = "";
			struct collision_result hit;

			if (sscanf(text, "%f %f %f %f %f %f %63s", &from.x, &from.y, &from.z, &along.i, &along.j, &along.k, label) < 6)
				continue;
			count++;
			if (collision_test_vector(_collision_test_for_bipeds_living_flags, &from, &along, unit_index, &hit))
			{
				struct object_datum *object = hit.type == _collision_result_object && hit.object_index != NONE ? (struct object_datum *)object_try_and_get(hit.object_index) : NULL;

				hits++;
				platform_log("gp ray %s: hit at %.3f %.3f %.3f (t %.4f) type %d surface %ld flags %x breakable %d %s", label, hit.point.x,
					hit.point.y, hit.point.z, hit.t, (int)hit.type, hit.surface_index, (unsigned)hit.flags, (int)hit.breakable_surface_index,
					object ? tag_get_name(object->definition_index) : "level");
			}
			else
				platform_log("gp ray %s: miss", label);
		}
		if (file)
			fclose(file);
		platform_log("gp %ld: rays %s: %ld tests, %ld hits", (long)game_time_get(), command + 5, count, hits);
	}
	else if (!strncmp(command, "put ", 4))
	{
		/* ("put X Y Z YAW": the player put at X Y Z as given, facing YAW
		degrees - "tp" puts him on the level's own ground under the point,
		which is not where a floor made of an object is) */
		float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f;
		real_point3d at;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

		if (sscanf(command + 4, "%f %f %f %f", &x, &y, &z, &yaw) >= 3)
		{
			struct player_control *player_control_get(short local_player_index);
			struct player_control *control = player_control_get(gp_local_player);
			float turned = fmodf(yaw * 0.017453292f, 2.0f * (float)_pi);

			if (!(turned >= 0.0f))
				turned += 2.0f * (float)_pi;
			if (!(turned >= 0.0f && turned < 2.0f * (float)_pi))
				turned = 0.0f;
			at.x = x, at.y = y, at.z = z;
			forward.i = (real)cos(turned);
			forward.j = (real)sin(turned);
			forward.k = 0.0f;
			object_set_position(unit_index, &at, &forward, &up);
			if (control)
				control->desired_angles.yaw = turned, control->desired_angles.pitch = 0.0f;
			platform_log("gp %ld: put %.2f %.2f %.2f yaw %.1f", (long)game_time_get(), x, y, z, yaw);
		}
	}
	else if (!strncmp(command, "tp ", 3))
	{
		/* ("tp X Y YAW": the player put on the ground at X Y,
		facing YAW degrees: the vehicle lane) */
		float x = 0.0f, y = 0.0f, yaw = 0.0f;
		real_point3d top, at;
		real_vector3d down = { 0.0f, 0.0f, -300.0f }, forward, up = { 0.0f, 0.0f, 1.0f };
		struct collision_result collision;

		float z = 0.0f;
		int given = sscanf(command + 3, "%f %f %f %f", &x, &y, &yaw, &z);

		/* ("tp X Y YAW Z", fix1: the ground under X Y Z+2 - a floor under a
		roof - rather than the highest one) */
		/* (a player in a seat - The Storm starts him in a Warthog - gets out first: the factory's
		first-person views are on foot) */
		if (unit->object.parent_object_index != NONE)
		{
			void unit_exit_seat_end(long unit_index);

			unit_exit_seat_end(unit_index);
		}
		top.x = at.x = x;
		top.y = at.y = y;
		top.z = given >= 4 ? z + 2.0f : 150.0f;
		at.z = unit->object.position.z;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down,
			NONE, &collision))
		{
			at.z = collision.point.z + 0.1f;
		}
		forward.i = (real)cos(yaw * 0.017453292f);
		forward.j = (real)sin(yaw * 0.017453292f);
		forward.k = 0.0f;
		object_set_position(unit_index, &at, &forward, &up);
		{
			struct player_control *player_control_get(short local_player_index);
			struct player_control *control = player_control_get(gp_local_player);

			/* (the yaw in 0..2 pi, as the engine's angles are - a negative one (the graphics factory's -1.9, -90,
			-180) failed player_control_modify_desired_angles' valid_euler_angles2d the next update and the game
			halted on its halt screen: the "freeze after a test teleport") */
			float turned = fmodf(yaw * 0.017453292f, 2.0f * (float)_pi);

			if (turned < 0.0f)
				turned += 2.0f * (float)_pi;
			if (!(turned >= 0.0f && turned < 2.0f * (float)_pi))
				turned = 0.0f;
			if (control)
				control->desired_angles.yaw = turned, control->desired_angles.pitch = 0.0f;
		}
		unit->unit.aiming_vector = forward;
		platform_log("gp %ld: tp %.2f %.2f %.2f yaw %.1f", (long)game_time_get(), at.x, at.y, at.z, yaw);
	}
	else if (!strncmp(command, "give ", 5))
	{
		/* ("give NAME": the weapon whose tag name ends in NAME
		added to the player's weapons, the one in hand kept: a second weapon
		for the switch test) */
		struct tag_iterator tags;
		long tag_index, found = NONE;

		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;

			if (slash && !strcmp(slash + 1, command + 5))
				found = tag_index;
		}
		if (found == NONE)
			platform_log("gp: give %s: none", command + 5);
		else
		{
			struct object_placement_data data;
			long weapon_index;

			object_placement_data_new(&data, found, NONE);
			data.position = unit->object.position;
			weapon_index = object_new(&data);
			if (weapon_index != NONE)
				platform_log("gp %ld: give %s: %s", (long)game_time_get(), tag_get_name(found),
					unit_add_weapon_to_inventory(unit_index, weapon_index, FALSE) ? "given" : "not taken");
		}
	}
	else if (!strncmp(command, "ground ", 7))
	{
		/* ("ground NAME": the weapon whose tag name holds NAME made at the
		player's feet, a little before him and above the ground (it falls), not given: for a pickup by
		the action button - the controls' test) */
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
			platform_log("gp: ground %s: none", command + 7);
		else
		{
			struct object_placement_data data;
			long weapon_index;

			object_placement_data_new(&data, found, NONE);
			data.position = unit->object.position;
			data.position.x += unit->object.forward.i * 0.3f;
			data.position.y += unit->object.forward.j * 0.3f;
			data.position.z += 0.3f;
			weapon_index = object_new(&data);
			platform_log("gp: ground %s: %s at %.2f %.2f %.2f", tag_get_name(found), weapon_index != NONE ? "made" : "not made",
				data.position.x, data.position.y, data.position.z);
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
	else if (!strncmp(command, "item ", 5))
	{
		/* ("item NAME X Y Z": the equipment of that whole tag name made at a place, at rest there as a placed powerup is) */
		char name[128];
		float place[3];
		long found = NONE;

		size_t length = strlen(command + 5);
		int numbers = 0;

		/* (a tag's name may hold spaces: the place is the last three words) */
		while (length > 0 && numbers < 3)
			if (command[5 + --length] == ' ')
				numbers++;
		snprintf(name, sizeof(name), "%.*s", (int)length, command + 5);
		if (numbers == 3 && sscanf(command + 5 + length, "%f %f %f", &place[0], &place[1], &place[2]) == 3)
			found = tag_loaded('eqip', name);
		if (found != NONE)
		{
			struct object_placement_data data;
			long item_index;

			object_placement_data_new(&data, found, NONE);
			data.position.x = place[0];
			data.position.y = place[1];
			data.position.z = place[2];
			item_index = object_new(&data);
			if (item_index != NONE)
				SET_FLAG(object_get(item_index)->object.flags, _object_at_rest_bit, TRUE);
			platform_log("gp: item %s: object %lx", name, item_index);
		}
		else
			platform_log("gp: item %s: none", command + 5);
	}
	else if (!strncmp(command, "vehicle ", 8))
	{
		/* ("vehicle NAME": the vehicle whose tag name ends in NAME made 3 world
		units in front of the player and he put in its driver's seat - the
		first seat unit_find_nearby_seat gives him) */
		struct tag_iterator tags;
		long tag_index, found = NONE;

		tag_iterator_new(&tags, 'vehi');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;
			size_t length = strcspn(command + 8, " ");

			/* ("vehicle NAME SEAT" - that seat, not the driver's) */
			/* (the level's made Halo 3 vehicle, h2\vehicles\NAME, before the kit's stand-in of the same name -
			"vehicle warthog" made the kit's vehicles\warthog\warthog, which a Halo 3 level never places; and the
			first h2\ match, not the last) */
			if (slash && strlen(slash + 1) == length && !strncmp(slash + 1, command + 8, length) &&
				(found == NONE || (!strncmp(name, "h2\\", 3) && strncmp(tag_get_name(found), "h2\\", 3))))
			{
				found = tag_index;
			}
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
			if (vehicle_index != NONE && (unit_find_nearby_seat(unit_index, vehicle_index, &seat) == NONE || seat == NONE))
			{
				/* (out of the seats' entry radius: the driver's seat taken directly) */
				struct unit_definition *vd = unit_definition_get(found);
				short k;

				seat = NONE;
				for (k = 0; k < vd->unit.seats.count && seat == NONE; k++)
				{
					if (TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&vd->unit.seats, k, struct unit_seat)->flags, _unit_seat_driver_bit))
						seat = k;
				}
			}
			if (vehicle_index != NONE && strchr(command + 8, ' '))
				seat = (short)atoi(strchr(command + 8, ' ') + 1);
			if (vehicle_index != NONE && seat != NONE)
				platform_log("gp: vehicle %s: seat %d: %s", tag_get_name(found), (int)seat,
					unit_enter_seat(unit_index, vehicle_index, seat) ? "in" : "not in");
			else
				platform_log("gp: vehicle %s: made %lx, no seat (%d)", tag_get_name(found), (unsigned long)vehicle_index, (int)seat);
		}
	}
	else if (sscanf(command, "camtrace %ld", &n) == 1)
		gp3.cam_every = n;
	else if (sscanf(command, "vehtrace %ld", &n) == 1)
		gp3.veh_every = n;
	else if (!strncmp(command, "wallpark ", 9))
	{
		char name[64];
		float yaw = 0.0f;

		if (sscanf(command + 9, "%63s %f", name, &yaw) == 2)
			gp3_wallpark(unit_index, unit, name, yaw);
	}
	else if (!strncmp(command, "parkfront ", 10))
	{
		/* ("parkfront NAME D": the vehicle NAME made D wu in front of the player, broadside, at rest, empty - a target;
		its body logged on every change: "gp T vehbody") */
		char name[64];
		float d = 3.0f;
		struct tag_iterator tags;
		long tag_index, found = NONE;

		if (sscanf(command + 10, "%63s %f", name, &d) >= 1)
		{
			tag_iterator_new(&tags, 'vehi');
			/* (the level's made Halo 3 vehicle, h2\vehicles\NAME, before the kit's stand-in of the same name, as "vehicle NAME") */
			while ((tag_index = tag_iterator_next(&tags)) != NONE)
			{
				char const *n = tag_get_name(tag_index), *slash = n ? strrchr(n, '\\') : NULL;

				if (slash && !strcmp(slash + 1, name) && (found == NONE || (!strncmp(n, "h2\\", 3) && strncmp(tag_get_name(found), "h2\\", 3))))
					found = tag_index;
			}
			if (found != NONE)
			{
				struct object_placement_data data;

				object_placement_data_new(&data, found, NONE);
				data.position = unit->object.position;
				data.position.x += unit->unit.aiming_vector.i * d;
				data.position.y += unit->unit.aiming_vector.j * d;
				data.position.z += 0.3f;
				data.forward.i = -unit->unit.aiming_vector.j;
				data.forward.j = unit->unit.aiming_vector.i;
				data.forward.k = 0.0f;
				gp3.park_vehicle = object_new(&data);
				gp3.park_body = -1.0f;
				platform_log("gp %ld parkfront: %s %lx at %.2f %.2f %.2f", (long)game_time_get(), tag_get_name(found),
					(unsigned long)gp3.park_vehicle, data.position.x, data.position.y, data.position.z);
			}
			else
				platform_log("gp parkfront: no vehicle %s", name);
		}
	}
	else if (!strncmp(command, "parkseat ", 9) || !strncmp(command, "parkrider ", 10))
	{
		/* ("parkseat SEAT": the player put in the seat of the vehicle parkfront made, getting in as from outside;
		"parkrider SEAT": the dummy. SEAT a seat's label, or "driver": its first driver's seat) */
		boolean rider = command[4] == 'r';
		long who = rider ? gp.dummy : unit_index;
		char const *label = command + (rider ? 10 : 9);
		struct object_datum *vehicle = gp3.park_vehicle != NONE ? object_try_and_get(gp3.park_vehicle) : NULL;
		short seat = NONE, k;

		for (k = 0; vehicle && seat == NONE && k < unit_definition_get(vehicle->definition_index)->unit.seats.count; k++)
		{
			struct unit_seat const *s = TAG_BLOCK_GET_ELEMENT(&unit_definition_get(vehicle->definition_index)->unit.seats, k, struct unit_seat);

			if (!strcmp(label, "driver") ? TEST_FLAG(s->flags, _unit_seat_driver_bit) != 0 : !strcmp(label, s->label))
				seat = k;
		}
		if (vehicle && seat != NONE && who != NONE && who != 0 && object_try_and_get(who))
			platform_log("gp %ld %s: seat %d: %s", (long)game_time_get(), rider ? "parkrider" : "parkseat", (int)seat,
				unit_enter_seat(who, gp3.park_vehicle, seat) ? "in" : "not in");
	}
	else if (!strncmp(command, "parkhome ", 9))
	{
		/* ("parkhome X Y Z YAW": the vehicle parkfront made put there, at rest, and no longer held) */
		struct object_datum *vehicle = gp3.park_vehicle != NONE ? object_try_and_get(gp3.park_vehicle) : NULL;
		float x, y, z, yaw;

		gp3.park_held = FALSE;
		if (vehicle && sscanf(command + 9, "%f %f %f %f", &x, &y, &z, &yaw) == 4)
		{
			real_point3d at = { x, y, z };
			real_vector3d forward = { cosf(yaw / 57.29578f), sinf(yaw / 57.29578f), 0.0f }, up = { 0.0f, 0.0f, 1.0f };

			object_set_position(gp3.park_vehicle, &at, &forward, &up);
			memset(&vehicle->object.translational_velocity, 0, sizeof(vehicle->object.translational_velocity));
			memset(&vehicle->object.angular_velocity, 0, sizeof(vehicle->object.angular_velocity));
		}
	}
	else if (!strncmp(command, "parkhold ", 9))
	{
		/* ("parkhold X Y Z FI FJ FK UI UJ UK": the vehicle parkfront made held there every tick, facing so - a
		measured place and facing, for a picture from a measured camera; "parkhold off": let go.
		"parkhold rest X Y Z ...": first, while it rests there by itself, how much higher its own origin rests than
		the measured one is kept for its kind (its model's origin need not be the measured vehicle's), and every hold
		of that kind is raised by it; a vehicle resting elsewhere or overturned keeps what its kind had) */
		struct object_datum *vehicle = gp3.park_vehicle != NONE ? object_try_and_get(gp3.park_vehicle) : NULL;
		boolean rest = !strncmp(command + 9, "rest ", 5);
		float v[9];
		long k, slot = NONE;

		gp3.park_held = vehicle && sscanf(command + (rest ? 14 : 9), "%f %f %f %f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
			&v[7], &v[8]) == 9;
		for (k = 0; gp3.park_held && k < GP3_PARK_KINDS; k++)
		{
			if (slot == NONE && (gp3.park_kinds[k] == vehicle->definition_index || gp3.park_kinds[k] == 0))
				slot = k;
		}
		if (gp3.park_held)
		{
			if (rest && slot != NONE)
			{
				real dx = vehicle->object.position.x - v[0], dy = vehicle->object.position.y - v[1];
				real upright = vehicle->object.up.i * v[6] + vehicle->object.up.j * v[7] + vehicle->object.up.k * v[8];
				boolean there = dx * dx + dy * dy < 1.5f * 1.5f && upright > 0.8f;

				if (there || gp3.park_kinds[slot] == 0)
					gp3.park_rises[slot] = there ? vehicle->object.position.z - v[2] : 0.0f;
				gp3.park_kinds[slot] = vehicle->definition_index;
				platform_log("gp %ld parkhold: %s rests at %.3f %.3f %.3f up %.3f %.3f %.3f (measured %.3f %.3f %.3f): %s, held %.3f higher",
					(long)game_time_get(), gp_short_name(vehicle->definition_index), vehicle->object.position.x, vehicle->object.position.y,
					vehicle->object.position.z, vehicle->object.up.i, vehicle->object.up.j, vehicle->object.up.k, v[0], v[1], v[2],
					there ? "there" : "not there", gp3.park_rises[slot]);
			}
			gp3.park_at.x = v[0], gp3.park_at.y = v[1];
			gp3.park_at.z = v[2] + (slot != NONE && gp3.park_kinds[slot] == vehicle->definition_index ? gp3.park_rises[slot] : 0.0f);
			gp3.park_forward.i = v[3], gp3.park_forward.j = v[4], gp3.park_forward.k = v[5];
			gp3.park_up.i = v[6], gp3.park_up.j = v[7], gp3.park_up.k = v[8];
		}
	}
	else if (!strcmp(command, "parkleave"))
	{
		/* ("parkleave": the player gets out of his seat, as by his button) */
		platform_log("gp %ld parkleave: %s", (long)game_time_get(), unit_try_and_exit_seat(unit_index) ? "getting out" : "not out");
	}
	else if (!strcmp(command, "dummykill"))
	{
		/* ("dummykill": the dummy killed where it is - in a seat too) */
		if (gp.dummy != NONE && gp.dummy != 0 && object_try_and_get(gp.dummy))
			unit_kill(gp.dummy);
	}
	else if (!strncmp(command, "lookdummy", 9))
	{
		/* (the audit's B6: the look turned to the dummy's middle - the earlier points run missed it;
		"lookdummy H": to the point H over its feet) */
		struct object_datum *dummy = gp.dummy != NONE && gp.dummy != 0 ? object_try_and_get(gp.dummy) : NULL;

		if (dummy)
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real_point3d eye;
			real_vector3d to;
			float over = 0.0f;

			unit_get_camera_position(unit_index, &eye);
			to.i = dummy->object.bounding_sphere_center.x - eye.x;
			to.j = dummy->object.bounding_sphere_center.y - eye.y;
			to.k = dummy->object.bounding_sphere_center.z - eye.z;
			if (sscanf(command + 9, "%f", &over) == 1)
			{
				to.i = dummy->object.position.x - eye.x;
				to.j = dummy->object.position.y - eye.y;
				to.k = dummy->object.position.z + over - eye.z;
			}
			normalize3d(&to);
			player_control_set_facing(0, &to);
			platform_log("gp %ld lookdummy: pitch %.1f", (long)game_time_get(), asinf(PIN(to.k, -1.0f, 1.0f)) * 57.29578f);
		}
	}
	else if (!strncmp(command, "aimdummy ", 9))
	{
		/* ("aimdummy H": the look turned to the point H above the dummy's feet, from the player's eye - where a shot
		aimed at a height lands, and which part of the body it meets) */
		struct object_datum *dummy = gp.dummy != NONE && gp.dummy != 0 ? object_try_and_get(gp.dummy) : NULL;
		float height = 0.62f;

		sscanf(command + 9, "%f", &height);
		if (dummy)
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real_point3d eye;
			real_vector3d to;

			unit_get_camera_position(unit_index, &eye);
			to.i = dummy->object.position.x - eye.x;
			to.j = dummy->object.position.y - eye.y;
			to.k = dummy->object.position.z + height - eye.z;
			normalize3d(&to);
			player_control_set_facing(0, &to);
			platform_log("gp %ld aimdummy %.2f: eye %.3f %.3f %.3f (%.3f above the feet), pitch %.2f, the dummy's feet at %.3f", (long)game_time_get(),
				height, eye.x, eye.y, eye.z, eye.z - unit->object.position.z, asinf(PIN(to.k, -1.0f, 1.0f)) * 57.29578f, dummy->object.position.z);
		}
	}
	else if (!strncmp(command, "aigive ", 7))
	{
		/* ("aigive WEAPON [NAME]": the nearest living AI biped (its name holding NAME) loses its weapons and is
		given WEAPON as its only one - a Brute with a gravity hammer for the blow's hammer limit; a probe) */
		char weapon_name[64] = "", who[32] = "";
		struct object_iterator iterator;
		struct object_datum *object, *target = NULL;
		long target_index = NONE, found = NONE, tag_index;
		real best = 1e9f;
		struct tag_iterator tags;

		sscanf(command + 7, "%63s %31s", weapon_name, who);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance3d(&object->object.position, &unit->object.position);
			char const *tag = tag_get_name(object->definition_index);

			if (iterator.index == unit_index || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				((struct unit_datum *)object)->unit.player_index != NONE || (who[0] && (!tag || !strstr(tag, who))))
				continue;
			if (distance < best)
				best = distance, target = object, target_index = iterator.index;
		}
		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;

			if (slash && !strcmp(slash + 1, weapon_name))
				found = tag_index;
		}
		if (target && found != NONE)
		{
			struct object_placement_data data;
			long weapon_index;

			unit_delete_all_weapons(target_index);
			object_placement_data_new(&data, found, NONE);
			data.position = target->object.position;
			weapon_index = object_new(&data);
			platform_log("gp %ld: aigive %s to %s %lx: %s", (long)game_time_get(), tag_get_name(found), tag_get_name(target->definition_index),
				(unsigned long)target_index, weapon_index != NONE && unit_add_weapon_to_inventory(target_index, weapon_index, 1) ? "given" : "not taken");
		}
		else
			platform_log("gp %ld: aigive %s: no AI or no weapon", (long)game_time_get(), weapon_name);
	}
	else if (!strncmp(command, "look ", 5))
	{
		/* ("look YAW PITCH": the look turned to these angles, degrees) */
		void player_control_set_facing(short local_player_index, real_vector3d const *facing);
		float yaw = 0.0f, pitch = 0.0f;
		real_vector3d to;

		sscanf(command + 5, "%f %f", &yaw, &pitch);
		yaw *= 0.017453292f;
		pitch *= 0.017453292f;
		to.i = cosf(yaw) * cosf(pitch);
		to.j = sinf(yaw) * cosf(pitch);
		to.k = sinf(pitch);
		player_control_set_facing(0, &to);
	}
	else if (!strcmp(command, "surface"))
	{
		/* ("surface": what a round along the look would land on - the point, the surface's collision material and its material type) */
		real_point3d eye;
		real_vector3d along;
		struct collision_result hit;

		unit_get_camera_position(unit_index, &eye);
		scale_vector3d(&((struct unit_datum *)unit)->unit.looking_vector, 100.0f, &along);
		if (collision_test_vector(_collision_test_for_projectiles_flags, &eye, &along, unit_index, &hit))
		{
			struct object_datum *object = hit.type == _collision_result_object ? object_try_and_get(hit.object_index) : NULL;

			platform_log("gp %ld surface: %.2f %.2f %.2f, %s, collision material %d, type %d", (long)game_time_get(), hit.point.x, hit.point.y,
				hit.point.z, object ? tag_get_name(object->definition_index) : "the level", (int)hit.material_index, (int)hit.material_type);
		}
	}
	else if (!strcmp(command, "lookpark"))
	{
		/* ("lookpark": the look turned to the middle of the vehicle parkfront made - the laser on vehicles) */
		struct object_datum *vehicle = gp3.park_vehicle != NONE && gp3.park_vehicle != 0 ? object_try_and_get(gp3.park_vehicle) : NULL;

		if (vehicle)
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real_point3d eye;
			real_vector3d to;

			unit_get_camera_position(unit_index, &eye);
			to.i = vehicle->object.bounding_sphere_center.x - eye.x;
			to.j = vehicle->object.bounding_sphere_center.y - eye.y;
			to.k = vehicle->object.bounding_sphere_center.z - eye.z;
			normalize3d(&to);
			player_control_set_facing(0, &to);
			platform_log("gp %ld lookpark: pitch %.1f", (long)game_time_get(), asinf(PIN(to.k, -1.0f, 1.0f)) * 57.29578f);
		}
	}
	else if (!strncmp(command, "behindai ", 9))
	{
		/* ("behindai D [NAME]": the player, on foot, stood D wu behind the nearest living biped of no player
		(its name holding NAME, if given), facing its middle: a Hunter's back) */
		struct object_iterator iterator;
		struct object_datum *object, *target = NULL;
		real best = 1e9f;
		float d = 1.5f;
		char name[32] = "";

		sscanf(command + 9, "%f %31s", &d, name);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance3d(&object->object.position, &unit->object.position);
			char const *tag = tag_get_name(object->definition_index);

			if (iterator.index == unit_index || object->object.parent_object_index != NONE || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				((struct unit_datum *)object)->unit.player_index != NONE || (name[0] && (!tag || !strstr(tag, name))))
			{
				continue;
			}
			if (distance < best)
				best = distance, target = object;
		}
		if (target && unit->object.parent_object_index == NONE)
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real fx = target->object.forward.i, fy = target->object.forward.j, fl = sqrtf(fx * fx + fy * fy);
			real_point3d at;
			real_vector3d forward, up = { 0.0f, 0.0f, 1.0f }, to;
			real_point3d eye;

			if (fl < 1e-4f)
				fx = 1.0f, fy = 0.0f, fl = 1.0f;
			fx /= fl;
			fy /= fl;
			at.x = target->object.position.x - fx * d;
			at.y = target->object.position.y - fy * d;
			at.z = target->object.position.z + 0.1f;
			forward.i = fx;
			forward.j = fy;
			forward.k = 0.0f;
			object_set_position(unit_index, &at, &forward, &up);
			unit_get_camera_position(unit_index, &eye);
			to.i = target->object.bounding_sphere_center.x - eye.x;
			to.j = target->object.bounding_sphere_center.y - eye.y;
			to.k = target->object.bounding_sphere_center.z - eye.z;
			normalize3d(&to);
			player_control_set_facing(0, &to);
			unit->unit.aiming_vector = to;
			platform_log("gp %ld: behindai %.2f: behind %s at %.2f %.2f %.2f (its facing %.2f %.2f)", (long)game_time_get(), d,
				tag_get_name(target->definition_index), target->object.position.x, target->object.position.y, target->object.position.z, fx, fy);
		}
		else
			platform_log("gp %ld: behindai: no biped", (long)game_time_get());
	}
	else if (!strncmp(command, "tilt ", 5))
	{
		/* ("tilt DEG": the vehicle the player sits in rolled DEG about its length, at rest, 1 wu up - the ejection trials) */
		long vehicle_index = unit->object.parent_object_index;
		float roll = (float)atof(command + 5) * 0.0174533f;

		if (vehicle_index != NONE)
		{
			struct object_datum *vehicle = object_get(vehicle_index);
			real_point3d at = vehicle->object.position;
			real_vector3d forward = vehicle->object.forward, left, up;

			forward.k = 0.0f;
			normalize3d(&forward);
			left.i = -forward.j, left.j = forward.i, left.k = 0.0f;
			up.i = left.i * -sinf(roll), up.j = left.j * -sinf(roll), up.k = cosf(roll);
			at.z += 1.0f;
			object_set_position(vehicle_index, &at, &forward, &up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			SET_FLAG(vehicle->object.flags, _object_at_rest_bit, FALSE);
			platform_log("gp %ld tilt: %s rolled %.0f deg", (long)game_time_get(), tag_get_name(vehicle->definition_index), roll * 57.29578f);
		}
	}
	else if (sscanf(command, "shield %f %ld", &gp.shield_value, &gp.shield_ticks) == 2)
		platform_log("gp %ld: shield held at %.3f for %ld ticks", (long)game_time_get(), gp.shield_value, gp.shield_ticks);
	else if (!strncmp(command, "beside ", 7))
	{
		/* ("beside SIDE D": the player, on foot, stood D wu from the nearest vehicle's centre on its SIDE -
		under (the side its underside faces), over, front, back -, facing it: the righting trials) */
		struct object_iterator iterator;
		struct object_datum *object, *vehicle = NULL;
		real best = 1e9f, d = 2.0f;
		char side[16] = "under";

		sscanf(command + 7, "%15s %f", side, &d);
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance3d(&object->object.position, &unit->object.position);

			if (distance < best && object->object.parent_object_index == NONE)
				best = distance, vehicle = object;
		}
		if (vehicle && unit->object.parent_object_index == NONE)
		{
			real_vector3d direction;
			real_point3d at;
			real f;

			if (!strcmp(side, "front") || !strcmp(side, "back"))
				direction = vehicle->object.forward;
			else if (!strcmp(side, "left") || !strcmp(side, "right"))
			{
				/* (its left / right, for entering by side) */
				direction.i = -vehicle->object.forward.j;
				direction.j = vehicle->object.forward.i;
				direction.k = 0.0f;
				if (!strcmp(side, "right"))
					scale_vector3d(&direction, -1.0f, &direction);
			}
			else
				direction = vehicle->object.up;
			if (!strcmp(side, "back") || !strcmp(side, "under"))
				scale_vector3d(&direction, -1.0f, &direction);
			direction.k = 0.0f;
			f = normalize3d(&direction);
			if (f < 0.05f)
			{
				/* (on its roof or wheels: "under"/"over" have no side - its left / right) */
				direction.i = -vehicle->object.forward.j, direction.j = vehicle->object.forward.i, direction.k = 0.0f;
				normalize3d(&direction);
			}
			at = vehicle->object.bounding_sphere_center;
			at.x += direction.i * d;
			at.y += direction.j * d;
			at.z += 0.3f;
			object_set_position(iterator.index == NONE ? unit_index : unit_index, &at, NULL, NULL);
			{
				real_vector3d facing;
				void player_control_set_facing(short local_player_index, real_vector3d const *facing);

				scale_vector3d(&direction, -1.0f, &facing);
				player_control_set_facing(0, &facing);
			}
			platform_log("gp %ld beside: %s (up %.2f) side %s %.1f wu: player at %.2f %.2f %.2f", (long)game_time_get(),
				tag_get_name(vehicle->definition_index), vehicle->object.up.k, side, d, at.x, at.y, at.z);
		}
		else
			platform_log("gp beside: no vehicle or the player is seated");
	}
	else if (!strncmp(command, "wallboard ", 10))
	{
		/* ("wallboard SEAT BUTTONS": "board" the vehicle "wallpark" made) */
		struct object_iterator iterator;
		long i = 0, buttons = 512, k = NONE;
		int seat = 0;

		sscanf(command + 10, "%d %ld", &seat, &buttons);
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while (object_iterator_next(&iterator) != NULL && k == NONE)
		{
			if (iterator.index == gp3.park_vehicle)
				k = i;
			i++;
		}
		if (k != NONE)
			gp_board(unit_index, unit, k, (short)seat, buttons);
		else
			platform_log("gp wallboard: no parked vehicle");
	}
	else if (!strcmp(command, "shot"))
	{
		void halo_test_screenshot(void);

		halo_test_screenshot();
		platform_log("gp %ld shot", (long)game_time_get());
	}
	else if (!strcmp(command, "seats"))
		gp_seats(unit_index);
	else if (!strncmp(command, "board ", 6))
	{
		long buttons = 128;
		int seat = -1;

		if (sscanf(command + 6, "%ld %d %ld", &n, &seat, &buttons) >= 2)
			gp_board(unit_index, unit, n, (short)seat, buttons);
	}
	else if (sscanf(command, "flip %ld", &n) == 1)
		gp_flip(n);
	else if (!strncmp(command, "phase ", 6))
		platform_log("gp %ld phase %s", (long)game_time_get(), command + 6);
	else if (sscanf(command, "boardout %f", &points) == 1)
		gp.board_out = points;
	else if (sscanf(command, "boardentry %ld", &n) == 1)
		gp.board_entry = n != 0;
	else if (!strncmp(command, "boardall", 8))
	{
		/* ("boardall [BUTTONS]": "board" every vehicle's every seat - not
		its boarding seats - in turn, 230 ticks each: in, then the same
		button held again to get out) */
		void h2_range_inject(char const *command, long delay);
		struct object_iterator iterator;
		struct object_datum *object;
		long buttons = 128, i = 0, delay = 5, from = 0, to = 1000;
		char line[96];

		/* ("boardall BUTTONS FROM TO": vehicles FROM..TO alone - to split
		the long levels' runs) */
		sscanf(command + 8, "%ld %ld %ld", &buttons, &from, &to);
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			struct unit_definition *definition = unit_definition_get(object->definition_index);
			short seat_index;

			for (seat_index = 0; seat_index < definition->unit.seats.count && i >= from && i <= to; seat_index++)
			{
				if (unit_seat_boarding_target(iterator.index, seat_index) != NONE)
					continue;
				snprintf(line, sizeof(line), "@equip gp board %ld %d %ld", i, (int)seat_index, buttons);
				h2_range_inject(line, delay);
				h2_range_inject("@equip gp watch 100", delay + 110);
				snprintf(line, sizeof(line), "@equip gp hold %ld 45", buttons);
				h2_range_inject(line, delay + 112);
				delay += 230;
			}
			i++;
		}
		platform_log("gp boardall: %ld vehicles, %ld ticks", i, delay);
	}
	else if (!strncmp(command, "rider ", 6))
	{
		/* ("rider N SEAT": another living biped - a bot - put in vehicle
		N's seat SEAT, for a boarding by the player) */
		struct object_iterator iterator;
		struct object_datum *object;
		long vehicle_index, rider = NONE;
		int seat = 0;

		sscanf(command + 6, "%ld %d", &n, &seat);
		vehicle_index = gp_vehicle_nth(n);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && rider == NONE)
		{
			if (iterator.index != unit_index && object->object.parent_object_index == NONE &&
				!TEST_FLAG(object->object.damage_flags, _object_dead_bit))
				rider = iterator.index;
		}
		if (vehicle_index == NONE || rider == NONE)
			platform_log("gp rider: vehicle %ld %lx, rider %lx: none", n, (unsigned long)vehicle_index, (unsigned long)rider);
		else
			platform_log("gp rider: %s put in %s seat %d: %s", tag_get_name(object_get(rider)->definition_index),
				tag_get_name(object_get(vehicle_index)->definition_index), seat,
				unit_enter_seat(rider, vehicle_index, (short)seat) ? "in" : "not in");
	}
	else if (!strncmp(command, "hijack ", 7))
	{
		/* ("hijack N SEAT [BUTTONS]": another living biped - a bot on
		foot - put in vehicle N's seat SEAT, then the player stood at the
		entrance of the boarding seat that boards it and BUTTONS (X) held:
		"boarding: ... thrown out" and the player in SEAT expected; the rider
		logged every 10 ticks for 300 ("riderlog")) */
		struct object_iterator iterator;
		struct object_datum *object;
		void h2_range_inject(char const *command, long delay);
		long vehicle_index, rider = NONE, buttons = 128;
		int seat = 0;
		short k, boarding = NONE;
		char line[96];

		sscanf(command + 7, "%ld %d %ld", &n, &seat, &buttons);
		vehicle_index = gp_vehicle_nth(n);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && rider == NONE)
		{
			if (iterator.index != unit_index && object->object.parent_object_index == NONE &&
				!TEST_FLAG(object->object.damage_flags, _object_dead_bit))
				rider = iterator.index;
		}
		if (vehicle_index != NONE)
		{
			struct unit_definition *definition = unit_definition_get(object_get(vehicle_index)->definition_index);

			for (k = 0; k < definition->unit.seats.count && boarding == NONE; k++)
			{
				if (unit_seat_boarding_target(vehicle_index, k) == seat)
					boarding = k;
			}
		}
		if (vehicle_index == NONE || rider == NONE || boarding == NONE)
			platform_log("gp hijack: vehicle %ld %lx, rider %lx, boarding seat %d: none", n, (unsigned long)vehicle_index,
				(unsigned long)rider, (int)boarding);
		else
		{
			long t;

			gp.rider = rider;
			/* (held where it stands 150 ticks: the bot drove or flew it off
			before the board - a parked enemy, as a test) */
			gp.freeze_vehicle = vehicle_index;
			gp.freeze_ticks = getenv("HALO_GP_HIJACK_FREEZE") ? atol(getenv("HALO_GP_HIJACK_FREEZE")) : 150;
			gp.freeze_position = object_get(vehicle_index)->object.position;
			gp.freeze_forward = object_get(vehicle_index)->object.forward;
			gp.freeze_up = object_get(vehicle_index)->object.up;
			platform_log("gp hijack: %s (unit %08lx) put in %s seat %d: %s; boarding seat %d", tag_get_name(object_get(rider)->definition_index),
				(unsigned long)rider, tag_get_name(object_get(vehicle_index)->definition_index), seat,
				unit_enter_seat(rider, vehicle_index, (short)seat) ? "in" : "not in", (int)boarding);
			/* (a bot in that seat already: he is the one boarded) */
			if (unit_seat_occupant(vehicle_index, (short)seat) != NONE && unit_seat_occupant(vehicle_index, (short)seat) != rider)
			{
				gp.rider = unit_seat_occupant(vehicle_index, (short)seat);
				platform_log("gp hijack: the seat's rider is unit %08lx", (unsigned long)gp.rider);
			}
			/* (the player stood at the boarding seat's entrance and the button
			held in this same tick: an injected command waits for the queue's
			next pass, ~30 ticks, and a bot had flown the Banshee off by then) */
			(void)line;
			gp.board_direct = TRUE;
			gp_board(unit_index, unit, n, boarding, buttons);
			gp.board_direct = FALSE;
			/* (the button pressed 3 ticks after he stands there: pressed in
			the same tick, before his action was found, it was not taken) */
			gp.hold_buttons = buttons;
			gp.hold_delay = 3;
			for (t = 0; t <= 300; t += 10)
				h2_range_inject("@equip gp riderlog", 4 + t);
			h2_range_inject("@equip gp boardwhy", 2);
		}
	}
	else if (!strcmp(command, "vehsave") || !strcmp(command, "vehload"))
	{
		/* ("vehsave" / "vehload": the vehicle the
		player sits in kept where it is, then put back there at rest, for
		the same drive repeated from the same start) */
		static real_point3d saved_position;
		static real_vector3d saved_forward, saved_up;
		static boolean saved;
		static long saved_vehicle = NONE;
		long vehicle_index = unit->object.parent_object_index;

		/* (thrown out by a flip, the player is put back in the saved vehicle's driver's seat first, righted) */
		if (vehicle_index == NONE && saved && !strcmp(command, "vehload") && saved_vehicle != NONE && object_try_and_get(saved_vehicle))
		{
			object_set_position(saved_vehicle, &saved_position, &saved_forward, &saved_up);
			if (unit_enter_seat(unit_index, saved_vehicle, 0))
				vehicle_index = saved_vehicle;
			platform_log("gp %ld vehload: back in %lx: %s", (long)game_time_get(), (unsigned long)saved_vehicle, vehicle_index != NONE ? "yes" : "no");
		}
		if (vehicle_index != NONE && !strcmp(command, "vehsave"))
		{
			saved_vehicle = vehicle_index;
			struct object_datum *vehicle = object_get(vehicle_index);

			saved_position = vehicle->object.position;
			saved_forward = vehicle->object.forward;
			saved_up = vehicle->object.up;
			saved = TRUE;
		}
		else if (vehicle_index != NONE && saved)
		{
			struct object_datum *vehicle = object_get(vehicle_index);

			void h2_vehicle_physics_forget(long vehicle_index);

			object_set_position(vehicle_index, &saved_position, &saved_forward, &saved_up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			/* (its force model's own state - engine, gear, steering, wheels - as a vehicle just boarded, so every
			phase starts the same; the original game's test phases left the vehicle and boarded it again) */
			h2_vehicle_physics_forget(vehicle_index);
			vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
		}
		platform_log("gp %ld %s: %s", (long)game_time_get(), command, vehicle_index != NONE ? "done" : "not in a vehicle");
	}
	else if (!strncmp(command, "vehlift ", 8))
	{
		/* ("vehlift DZ": the vehicle the player sits in lifted DZ wu straight up, level, at rest, its force
		model's state forgotten - the original game's drop tests (lifted 1 / 2 / 4 wu above rest and let go)) */
		long vehicle_index = unit->object.parent_object_index;

		if (vehicle_index != NONE)
		{
			void h2_vehicle_physics_forget(long vehicle_index);
			struct object_datum *vehicle = object_get(vehicle_index);
			real_point3d at = vehicle->object.position;
			real_vector3d forward = vehicle->object.forward, up = { 0.0f, 0.0f, 1.0f };

			forward.k = 0.0f;
			normalize3d(&forward);
			at.z += (real)atof(command + 8);
			object_set_position(vehicle_index, &at, &forward, &up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			h2_vehicle_physics_forget(vehicle_index);
			vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
			platform_log("gp %ld vehlift: %.2f to z %.3f", (long)game_time_get(), (double)atof(command + 8), at.z);
		}
	}
	else if (!strncmp(command, "vehdrop ", 8))
	{
		/* ("vehdrop DZ [PITCH]", mp-gaps: the vehicle the player left last put DZ wu over where he stands, at rest, its
		nose PITCH degrees up, and let go - an empty vehicle coming down on a standing player) */
		long vehicle_index = unit->object.parent_object_index == NONE ? unit->unit.last_vehicle_index : NONE;
		struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;
		float dz = 0.0f, pitch = 0.0f;

		sscanf(command + 8, "%f %f", &dz, &pitch);
		if (vehicle && vehicle->object.parent_object_index == NONE)
		{
			void h2_vehicle_physics_forget(long vehicle_index);
			real_point3d at = unit->object.position;
			real_vector3d forward = vehicle->object.forward, up;
			float c = cosf(pitch * 0.0174533f), s = sinf(pitch * 0.0174533f);

			forward.k = 0.0f;
			if (normalize3d(&forward) < 0.01f)
				forward.i = 1.0f, forward.j = 0.0f;
			up.i = -forward.i * s, up.j = -forward.j * s, up.k = c;
			forward.i *= c, forward.j *= c, forward.k = s;
			at.z += dz;
			object_set_position(vehicle_index, &at, &forward, &up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			h2_vehicle_physics_forget(vehicle_index);
			vehicle->object.flags &= ~FLAG(_object_at_rest_bit);
			platform_log("gp %ld vehdrop: %s %.2f over the player (z %.3f), pitch %.1f, %ld ticks after he left it", (long)game_time_get(),
				tag_get_name(vehicle->definition_index), (double)dz, at.z, (double)pitch,
				(long)game_time_get() - (long)unit->unit.game_time_at_last_vehicle_exit);
		}
		else
			platform_log("gp %ld vehdrop: no vehicle left", (long)game_time_get());
	}
	else if (!strncmp(command, "vehyaw ", 7))
	{
		/* ("vehyaw DEGREES": the vehicle the player sits in turned to
		that heading, level, at rest where it is - the retail runs' start R,
		the middle Mongoose turned to -92) */
		long vehicle_index = unit->object.parent_object_index;
		float yaw = (float)atof(command + 7) * 0.0174533f;

		if (vehicle_index != NONE)
		{
			struct object_datum *vehicle = object_get(vehicle_index);
			real_point3d at = vehicle->object.position;
			real_vector3d forward, up;

			forward.i = cosf(yaw), forward.j = sinf(yaw), forward.k = 0.0f;
			up.i = 0.0f, up.j = 0.0f, up.k = 1.0f;
			at.z += 0.05f;
			object_set_position(vehicle_index, &at, &forward, &up);
			vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
			vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
			platform_log("gp %ld vehyaw: %.1f", (long)game_time_get(), (double)yaw * 57.29578);
		}
	}
	else if (!strcmp(command, "lookveh"))
	{
		/* ("lookveh": the player's look turned to
		the heading of the vehicle he sits in, so a drive starts with the
		camera and the vehicle the same way, as the retail game's did) */
		if (unit->object.parent_object_index != NONE)
		{
			void player_control_set_facing(short local_player_index, real_vector3d const *facing);
			real_vector3d facing = object_get(unit->object.parent_object_index)->object.forward;

			facing.k = 0.0f;
			if (normalize3d(&facing) > 0.01f)
			{
				player_control_set_facing(0, &facing);
				platform_log("gp %ld lookveh: %.2f", (long)game_time_get(), (double)atan2f(facing.j, facing.i) * 57.29578);
			}
		}
	}
	else if (!strcmp(command, "boardwhy"))
	{
		/* ("boardwhy": the hijack's target - unit_find_nearby_seat's
		boarding tests one by one, and what it offers) */
		boolean unit_boarding_allowed(long unit_index, long occupant_index);
		boolean unit_has_animation_to_enter_seat(long unit_index, long target_unit_index, short seat_index);
		boolean unit_can_enter_seat(long unit_index, long target_unit_index, short seat_index, long *occupant_unit_index);
		short unit_seat_boarding_seat_nearest(long unit_index, long vehicle_index, short seat_index);
		long occupant = gp.rider != NONE && unit_try_and_get(gp.rider) ? gp.rider : NONE;
		long vehicle_index = occupant != NONE ? object_get(occupant)->object.parent_object_index : NONE;

		if (vehicle_index == NONE)
			platform_log("gp %ld boardwhy: no rider in a vehicle", (long)game_time_get());
		else
		{
			short target = unit_get(occupant)->unit.parent_seat_index, b = unit_seat_boarding_seat_nearest(unit_index, vehicle_index, target), found = NONE;
			real_point3d entrance, seat_point;
			long blocker = NONE;
			boolean has_entrance = b != NONE && unit_get_seat_entrance_point(unit_index, vehicle_index, b, &entrance, &seat_point, NULL);
			boolean can = b != NONE && unit_can_enter_seat(unit_index, vehicle_index, b, &blocker);

			unit_find_nearby_seat(unit_index, vehicle_index, &found);
			{
				struct object_datum *vo = object_get(vehicle_index);

				platform_log("gp %ld boardwhy: spheres: player %.2f at %.2f %.2f %.2f, vehicle %.2f at %.2f %.2f %.2f: %.2f apart; player speed %.3f, vehicle turn %.4f, up %.2f",
					(long)game_time_get(), unit->object.bounding_sphere_radius, unit->object.bounding_sphere_center.x,
					unit->object.bounding_sphere_center.y, unit->object.bounding_sphere_center.z, vo->object.bounding_sphere_radius,
					vo->object.bounding_sphere_center.x, vo->object.bounding_sphere_center.y, vo->object.bounding_sphere_center.z,
					distance3d(&unit->object.bounding_sphere_center, &vo->object.bounding_sphere_center),
					magnitude3d(&unit->object.translational_velocity), magnitude3d(&vo->object.angular_velocity), vo->object.up.k);
			}
			platform_log("gp %ld boardwhy: target seat %d, boarding seat %d, entrance %s (%.2f away), allowed %d (vehicle %.3f wu/tick), animation %d, can enter %d (blocker %08lx), radius %.2f; nearby seat offered %d",
				(long)game_time_get(), (int)target, (int)b, has_entrance ? "yes" : "no",
				has_entrance ? distance3d(&entrance, &unit->object.bounding_sphere_center) : -1.0f,
				(int)unit_boarding_allowed(unit_index, occupant), magnitude3d(&object_get(vehicle_index)->object.translational_velocity),
				b != NONE ? (int)unit_has_animation_to_enter_seat(unit_index, vehicle_index, b) : -1, (int)can, (unsigned long)blocker,
				b != NONE ? unit_seat_entry_radius_h2(TAG_BLOCK_GET_ELEMENT(&unit_definition_get(object_get(vehicle_index)->definition_index)->unit.seats, b, struct unit_seat)) : 0.0f,
				(int)found);
		}
	}
	else if (!strcmp(command, "riderlog"))
	{
		struct unit_datum *rider = gp.rider != NONE ? unit_try_and_get(gp.rider) : NULL;

		if (rider)
			platform_log("gp %ld rider %08lx: body %.3f shield %.3f in %s seat %d (at %.2f %.2f %.2f, %.2f wu/s); player in %s seat %d", (long)game_time_get(),
				(unsigned long)gp.rider, rider->object.body_vitality, rider->object.shield_vitality,
				rider->object.parent_object_index != NONE ? gp_short_name(object_get(rider->object.parent_object_index)->definition_index) : "-",
				(int)rider->unit.parent_seat_index,
				rider->object.parent_object_index != NONE ? object_get(rider->object.parent_object_index)->object.position.x : rider->object.position.x,
				rider->object.parent_object_index != NONE ? object_get(rider->object.parent_object_index)->object.position.y : rider->object.position.y,
				rider->object.parent_object_index != NONE ? object_get(rider->object.parent_object_index)->object.position.z : rider->object.position.z,
				rider->object.parent_object_index != NONE ?
					magnitude3d(&object_get(rider->object.parent_object_index)->object.translational_velocity) * TICKS_PER_SECOND : 0.0f,
				unit->object.parent_object_index != NONE ? gp_short_name(object_get(unit->object.parent_object_index)->definition_index) : "-",
				(int)unit->unit.parent_seat_index);
		else
			platform_log("gp %ld rider %08lx: gone", (long)game_time_get(), (unsigned long)gp.rider);
	}
	else if (sscanf(command, "watch %ld", &n) == 1)
	{
		gp.watch_ticks = n;
		gp.watch_last_parent = -2;
	}
	else if (!strncmp(command, "botdummy", 8))
	{
		/* ("botdummy [D]": the nearest living biped of another player - a bot - put D wu (6) in front of the player,
		facing him, and taken as the dummy: its hits logged as the dummy's, the target of lookdummy) */
		struct object_iterator iterator;
		struct object_datum *object;
		long found = NONE;
		real best = 1e9f;
		float d = 6.0f;

		sscanf(command + 8, "%f", &d);
		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance3d(&object->object.position, &unit->object.position);

			if (iterator.index != unit_index && object->object.parent_object_index == NONE && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
				((struct unit_datum *)object)->unit.player_index != NONE && distance < best)
			{
				best = distance;
				found = iterator.index;
			}
		}
		if (found == NONE)
			platform_log("gp botdummy: no bot");
		else
		{
			real fi = unit->unit.aiming_vector.i, fj = unit->unit.aiming_vector.j, f = sqrtf(fi * fi + fj * fj);
			real_point3d at = unit->object.position;
			real_vector3d facing, up = { 0.0f, 0.0f, 1.0f };

			if (f < 0.01f)
				fi = 1.0f, fj = 0.0f, f = 1.0f;
			fi /= f, fj /= f;
			at.x += fi * d;
			at.y += fj * d;
			at.z += 0.3f;
			facing.i = -fi, facing.j = -fj, facing.k = 0.0f;
			object_set_position(found, &at, &facing, &up);
			object_get(found)->object.translational_velocity.i = object_get(found)->object.translational_velocity.j = 0.0f;
			gp.dummy = found;
			gp.dummy_shield = object_get(found)->object.shield_vitality;
			gp.dummy_body = object_get(found)->object.body_vitality;
			platform_log("gp %ld botdummy: %lx (player %lx) put %.2f in front", (long)game_time_get(), (unsigned long)found,
				(unsigned long)((struct unit_datum *)object_get(found))->unit.player_index, d);
		}
	}
	else if (!strcmp(command, "seatpose"))
	{
		/* ("seatpose": the seated player's seat - label, marker -, whether he is drawn, and in the vehicle's
		frame (forward, left, up from its origin) where his unit, his root node, the seat's marker and the camera are) */
		struct object_datum *vehicle = unit->object.parent_object_index != NONE ? object_try_and_get(unit->object.parent_object_index) : NULL;

		if (!vehicle)
			platform_log("gp %ld seatpose: not seated", (long)game_time_get());
		else
		{
			struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&unit_definition_get(vehicle->definition_index)->unit.seats,
				unit->unit.parent_seat_index, struct unit_seat);
			struct object_marker marker;
			struct observer_result const *camera = observer_get_camera(0);
			real_matrix4x3 const *root = object_get_node_matrix(unit_index, 0);
			real_vector3d left;
			real_point3d const *points[4];
			real local[4][3];
			boolean have_marker = object_get_marker_by_name(unit->object.parent_object_index, seat->marker_name, &marker, 1) > 0;
			int k;

			cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
			points[0] = &unit->object.position;
			points[1] = &root->position;
			points[2] = have_marker ? &marker.matrix.position : &vehicle->object.position;
			points[3] = &camera->position;
			for (k = 0; k < 4; k++)
			{
				real_vector3d d;

				vector_from_points3d(&vehicle->object.position, points[k], &d);
				local[k][0] = dot_product3d(&d, &vehicle->object.forward);
				local[k][1] = dot_product3d(&d, &left);
				local[k][2] = dot_product3d(&d, &vehicle->object.up);
			}
			{
				/* (its body's highest and lowest node, up from the vehicle's origin, and how many nodes it has) */
				short node_count = model_definition_get(object_definition_get(unit->definition_index)->object.model.index)->nodes.count, q;
				real top = -1e9f, bottom = 1e9f;

				for (q = 0; q < node_count; q++)
				{
					real_vector3d d;
					real up;

					vector_from_points3d(&vehicle->object.position, &object_get_node_matrix(unit_index, q)->position, &d);
					up = dot_product3d(&d, &vehicle->object.up);
					if (up > top)
						top = up;
					if (up < bottom)
						bottom = up;
				}
				platform_log("gp %ld seatpose: body nodes %d up %.2f..%.2f", (long)game_time_get(), (int)node_count, bottom, top);
			}
			platform_log("gp %ld seatpose: %s seat %d '%s' marker '%s'%s flags %lx state %d drawn %d | unit %.2f %.2f %.2f root %.2f %.2f %.2f "
				"marker %.2f %.2f %.2f camera %.2f %.2f %.2f (forward, left, up)", (long)game_time_get(), gp_short_name(vehicle->definition_index),
				(int)unit->unit.parent_seat_index, seat->label, seat->marker_name, have_marker ? "" : " (not on the model)",
				(unsigned long)seat->flags, (int)unit->unit.animation.state, !TEST_FLAG(unit->object.flags, _object_invisible_bit),
				local[0][0], local[0][1], local[0][2], local[1][0], local[1][1], local[1][2], local[2][0], local[2][1], local[2][2],
				local[3][0], local[3][1], local[3][2]);
		}
	}
	else if (!strncmp(command, "dummy ", 6))
	{
		/* ("dummy D [YAW] [look]": a biped of the player's kind D in
		front of him, facing him (YAW degrees more), no player: a target;
		"look": wearing the player's armour and colours, as they are now) */
		struct object_placement_data data;
		real d = 4.0f, yaw = 0.0f, fi = unit->unit.aiming_vector.i, fj = unit->unit.aiming_vector.j, f;

		sscanf(command + 6, "%f %f", &d, &yaw);
		f = sqrtf(fi * fi + fj * fj);
		if (f < 0.01f)
			fi = 1.0f, fj = 0.0f, f = 1.0f;
		fi /= f, fj /= f;
		object_placement_data_new(&data, unit->definition_index, NONE);
		data.position = unit->object.position;
		data.position.x += fi * d;
		data.position.y += fj * d;
		data.position.z += 0.05f;
		{
			/* (put on the ground there, not at the player's height) */
			real_point3d top = data.position;
			real_vector3d down = { 0.0f, 0.0f, -300.0f };
			struct collision_result collision;

			/* (from 2 wu above the player's feet down 10: under any roof) */
			top.z = unit->object.position.z + 2.0f;
			down.k = -10.0f;
			if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &top, &down,
				NONE, &collision))
			{
				data.position.z = collision.point.z + 0.05f;
			}
		}
		{
			real c = cosf(yaw / 57.29578f), sn = sinf(yaw / 57.29578f);

			data.forward.i = -fi * c + fj * sn;
			data.forward.j = -fj * c - fi * sn;
			data.forward.k = 0.0f;
		}
		data.up.i = data.up.j = 0.0f;
		data.up.k = 1.0f;
		if (gp.dummy != NONE && gp.dummy != 0 && object_try_and_get(gp.dummy))
			object_delete(gp.dummy);
		gp.dummy = object_new(&data);
		gp.dummy_shield = gp.dummy_body = 1.0f;
		if (strstr(command + 6, "look") && gp.dummy != NONE)
		{
			struct object_datum *dummy = (struct object_datum *)object_try_and_get(gp.dummy);

			if (dummy)
			{
				memcpy(dummy->object.region_permutations, unit->object.region_permutations, sizeof(dummy->object.region_permutations));
				memcpy(dummy->object.base_change_colors, unit->object.base_change_colors, sizeof(dummy->object.base_change_colors));
				memcpy(dummy->object.outgoing_change_colors, unit->object.outgoing_change_colors, sizeof(dummy->object.outgoing_change_colors));
			}
		}
		platform_log("gp: dummy %lx %s %.2f in front (yaw %.0f)", (unsigned long)gp.dummy, tag_get_name(unit->definition_index), d, yaw);
	}
	else if (!strncmp(command, "dblast ", 7))
	{
		/* ("dblast NAME BEHIND UP": the damage effect so named
		exploding BEHIND world units behind the dummy's origin (along its
		facing, negative: in front) and UP above it) */
		char name[96] = "";
		float behind = 0.0f, up = 0.35f;
		struct tag_iterator tags;
		long tag_index, found = NONE;
		char *c;

		sscanf(command + 7, "%95s %f %f", name, &behind, &up);
		for (c = name; *c; c++)
		{
			if (*c == '+')
				*c = ' ';
		}
		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			if (strstr(tag_get_name(tag_index), name))
				found = tag_index;
		}
		if (!gp_dblast(found, behind, up))
			platform_log("gp: dblast %s: dummy %d effect %lx", name, gp.dummy != NONE && object_try_and_get(gp.dummy), (unsigned long)found);
	}
	else if (!strncmp(command, "tags ", 5))
	{
		/* ("tags PATTERN": every loaded tag whose name holds PATTERN ('+' a space) logged with its group) */
		struct tag_iterator tags;
		long tag_index;
		char pattern[96] = "", *c;

		sscanf(command + 5, "%95s", pattern);
		for (c = pattern; *c; c++)
		{
			if (*c == '+')
				*c = ' ';
		}
		{
			static unsigned long const groups[] = { 'snd!', 'lsnd', 'effe', 'jpt!', 'proj', 'eqip', 'mode', 'foot', 'ligh', 'lens', 'cont', 'part', 'pctl', 'deca', 'grhi' };
			long g;

			for (g = 0; g < (long)NUMBEROF(groups); g++)
			{
				tag_iterator_new(&tags, groups[g]);
				while ((tag_index = tag_iterator_next(&tags)) != NONE)
				{
					if (tag_get_name(tag_index) && strstr(tag_get_name(tag_index), pattern))
						platform_log("gp tags: %c%c%c%c %s", (int)(groups[g] >> 24), (int)(groups[g] >> 16 & 0xFF), (int)(groups[g] >> 8 & 0xFF),
							(int)(groups[g] & 0xFF), tag_get_name(tag_index));
				}
			}
		}
	}
	else if (!strncmp(command, "nadeat ", 7))
	{
		/* ("nadeat K D [V]": a grenade of the globals' type K made D world
		units in front of the player at his chest, flying at him at V wu/s (6), thrown
		by the dummy when there is one (an enemy's grenade), else by no one: a
		grenade stuck to the player) */
		struct game_globals *globals = scenario_get_game_globals();
		int k = 1;
		float d = 1.5f, v = 6.0f;
		struct object_datum *thrower = gp.dummy != NONE ? object_try_and_get(gp.dummy) : NULL;
		long grenade = NONE, projectile = NONE;

		sscanf(command + 7, "%d %f %f", &k, &d, &v);
		if (globals && k >= 0 && k < globals->grenades.count)
		{
			struct game_globals_grenade *g = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);

			projectile = g ? g->projectile.index : NONE;
		}
		if (projectile != NONE)
		{
			struct object_placement_data data;
			real fi = unit->object.forward.i, fj = unit->object.forward.j, f = sqrtf(fi * fi + fj * fj);

			if (f < 0.01f)
				fi = 1.0f, fj = 0.0f, f = 1.0f;
			fi /= f, fj /= f;
			object_placement_data_new(&data, projectile, thrower ? gp.dummy : NONE);
			data.position = unit->object.position;
			data.position.x += fi * d;
			data.position.y += fj * d;
			data.position.z += 0.4f;
			data.forward.i = -fi, data.forward.j = -fj, data.forward.k = 0.0f;
			data.up.i = data.up.j = 0.0f, data.up.k = 1.0f;
			grenade = object_new(&data);
			if (grenade != NONE)
			{
				struct object_datum *made = object_get(grenade);

				made->object.translational_velocity.i = -fi * v / TICKS_PER_SECOND;
				made->object.translational_velocity.j = -fj * v / TICKS_PER_SECOND;
				made->object.translational_velocity.k = 0.0f;
				if (thrower)
				{
					made->object.owner_object_index = gp.dummy;
					made->object.owner_team_index = thrower->object.owner_team_index;
				}
			}
		}
		platform_log("gp %ld: nadeat %d (%s) %.2f wu at %.1f wu/s: %lx, thrower %lx", (long)game_time_get(), k,
			projectile != NONE ? tag_get_name(projectile) : "none", d, v, (unsigned long)grenade, thrower ? (unsigned long)gp.dummy : 0xFFFFFFFFUL);
	}
	else if (!strncmp(command, "dblastg ", 8))
	{
		/* ("dblastg K BEHIND UP [A]": as dblast, the damage of the
		globals' grenade type K's projectile - its detonation effect's first
		damage part, or with A its attached detonation damage: the thrown
		grenade's own, whatever its tag's name) */
		struct game_globals *globals = scenario_get_game_globals();
		int k = 0, attached = 0;
		float behind = 0.0f, up = 0.35f;
		long found = NONE;

		sscanf(command + 8, "%d %f %f %d", &k, &behind, &up, &attached);
		if (globals && k >= 0 && k < globals->grenades.count)
		{
			struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);
			struct projectile_definition *projectile = grenade && grenade->projectile.index != NONE ?
				(struct projectile_definition *)tag_get('proj', grenade->projectile.index) : NULL;

			if (projectile && attached)
				found = projectile->projectile.attached_detonation_damage.index;
			else if (projectile && projectile->projectile.effect.index != NONE)
			{
				struct effect_definition *effect = (struct effect_definition *)tag_get('effe', projectile->projectile.effect.index);
				long e, q;

				for (e = 0; effect && e < effect->events.count && found == NONE; e++)
				{
					struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(&effect->events, e, struct effect_event_definition);

					for (q = 0; q < event->parts.count && found == NONE; q++)
					{
						struct effect_part_definition *part = TAG_BLOCK_GET_ELEMENT(&event->parts, q, struct effect_part_definition);

						if (part->reference.group_tag == 'jpt!' && part->reference.index != NONE)
							found = part->reference.index;
					}
				}
			}
		}
		if (!gp_dblast(found, behind, up))
			platform_log("gp: dblastg %d: dummy %d effect %lx", k, gp.dummy != NONE && object_try_and_get(gp.dummy), (unsigned long)found);
	}
	else if (!strncmp(command, "dummyset ", 9))
	{
		/* ("dummyset S B": the dummy's shield and body fractions set - the shield-0 trials) */
		struct object_datum *dummy = gp.dummy != NONE ? object_try_and_get(gp.dummy) : NULL;
		float sh = 1.0f, bo = 1.0f;

		sscanf(command + 9, "%f %f", &sh, &bo);
		if (dummy)
		{
			dummy->object.shield_vitality = gp.dummy_shield = sh;
			dummy->object.body_vitality = gp.dummy_body = bo;
			/* (a set shield starts no recharge delay -: held at the set value for 5 s) */
			dummy->object.shield_stun_ticks = 150;
		}
	}
	else if (!strcmp(command, "dummyenemy"))
	{
		/* ("dummyenemy": the dummy put on a team that is not the player's - a made dummy is on none, and a sword's or a
		hammer's lunge goes only at an enemy) */
		struct object_datum *dummy = gp.dummy != NONE ? object_try_and_get(gp.dummy) : NULL;

		if (dummy)
			dummy->object.owner_team_index = (short)(unit->object.owner_team_index == 1 ? 0 : 1);
		platform_log("gp %ld dummyenemy: %s (the player's team %d)", (long)game_time_get(), dummy ? "on the other team" : "no dummy",
			(int)unit->object.owner_team_index);
	}
	else if (!strncmp(command, "dummycamo ", 10))
	{
		/* ("dummycamo A": the dummy's active camouflage set to A and held there - 0 lets it go) */
		struct unit_datum *dummy = gp.dummy != NONE ? (struct unit_datum *)object_try_and_get(gp.dummy) : NULL;
		float a = 1.0f;

		sscanf(command + 10, "%f", &a);
		if (dummy && TEST_FLAG(_object_mask_unit, dummy->object.type))
		{
			dummy->unit.active_camouflage = a;
			SET_FLAG(dummy->unit.flags, _unit_active_camouflaged_bit, a > 0.0f);
		}
		platform_log("gp %ld dummycamo %.3f: %s", (long)game_time_get(), a, dummy ? "set" : "no dummy");
	}
	else if (!strcmp(command, "dummyheal"))
	{
		struct object_datum *dummy = gp.dummy != NONE ? object_try_and_get(gp.dummy) : NULL;

		if (dummy)
			dummy->object.shield_vitality = dummy->object.body_vitality = 1.0f, gp.dummy_shield = gp.dummy_body = 1.0f;
	}
	else if (!strncmp(command, "drop ", 5))
	{
		/* ("drop H": the player put H world units higher, still) */
		real h = 0.0f;
		real_point3d at = unit->object.position;

		sscanf(command + 5, "%f", &h);
		at.z += h;
		object_set_position(unit_index, &at, NULL, NULL);
		unit->object.translational_velocity.i = unit->object.translational_velocity.j = unit->object.translational_velocity.k = 0.0f;
		platform_log("gp: drop %.2f from z %.3f", h, unit->object.position.z - h);
	}
	else if (!strncmp(command, "flagdrop", 8))
	{
		/* ("flagdrop D": the player's team's flag put D world units in front of the player as a flag dropped away from
		its stand - a capture the flag game's touch return and reset can then be timed; "flagdrop" alone: where it is) */
		struct object_iterator weapons;
		struct weapon_datum *weapon;
		float d = -1.0f;

		sscanf(command + 8, "%f", &d);
		object_iterator_new(&weapons, _object_mask_weapon, 0);
		while ((weapon = (struct weapon_datum *)object_iterator_next(&weapons)) != NULL)
		{
			if (!weapon_is_flag(weapons.index) || weapon->object.owner_team_index != unit->object.owner_team_index)
				continue;
			if (d >= 0.0f && weapon->object.parent_object_index == NONE)
			{
				real_point3d at = unit->object.position;

				at.x += unit->object.forward.i * d;
				at.y += unit->object.forward.j * d;
				at.z += 0.3f;
				object_set_position(weapons.index, &at, NULL, NULL);
				/* (game_engine_ctf.c's "handled" bit: away from its stand) */
				SET_FLAG(weapon->weapon.flags, 6, TRUE);
				weapon->item.last_owned_time = game_time_get();
			}
			platform_log("gp %ld flag: team %d's at %.2f %.2f %.2f, %s, %.2f from the player", (long)game_time_get(),
				(int)weapon->object.owner_team_index, weapon->object.position.x, weapon->object.position.y, weapon->object.position.z,
				TEST_FLAG(weapon->weapon.flags, 6) ? "away" : "home", (real)sqrt(distance_squared3d(&weapon->object.position, &unit->object.position)));
		}
	}
	else if (!strncmp(command, "act ", 4))
	{
		gp_act.flags = 0;
		gp_act.ticks = 0;
		sscanf(command + 4, "%lx %ld", &gp_act.flags, &gp_act.ticks);
		gp_act.first_tick = NONE;
	}
	else if (!strcmp(command, "ball"))
	{
		/* ("ball": the player put on the nearest oddball lying in the level, to pick it up - the carrier's speed and score
		can then be read) */
		struct object_iterator weapons;
		struct weapon_datum *weapon;
		long nearest = NONE;
		real best = 1e12f;

		object_iterator_new(&weapons, _object_mask_weapon, 0);
		while ((weapon = (struct weapon_datum *)object_iterator_next(&weapons)) != NULL)
		{
			real d = distance_squared3d(&weapon->object.position, &unit->object.position);

			if (weapon_is_flag(weapons.index) && weapon->object.parent_object_index == NONE && d < best)
				best = d, nearest = weapons.index;
		}
		if (nearest != NONE)
		{
			real_point3d at = object_get(nearest)->object.position;

			at.z += 0.1f;
			object_set_position(unit_index, &at, NULL, NULL);
		}
		platform_log("gp %ld ball: %s", (long)game_time_get(), nearest != NONE ? "the player put on it" : "none lying in the level");
	}
	else if (!strcmp(command, "ballwhere"))
	{
		/* ("ballwhere": each ball, flag or bomb of the level logged - where it is, who holds it and how long since it
		was last held: the time a ball nobody holds takes to go back) */
		struct object_iterator weapons;
		struct weapon_datum *weapon;

		object_iterator_new(&weapons, _object_mask_weapon, 0);
		while ((weapon = (struct weapon_datum *)object_iterator_next(&weapons)) != NULL)
		{
			if (weapon_is_flag(weapons.index))
				platform_log("gp %ld ballwhere: %08lx at %.2f %.2f %.2f, %s, last held %ld ticks ago", (long)game_time_get(),
					(unsigned long)weapons.index, weapon->object.position.x, weapon->object.position.y, weapon->object.position.z,
					weapon->object.parent_object_index != NONE ? "held" : "lying", (long)(game_time_get() - weapon->item.last_owned_time));
		}
	}
	else if (!strcmp(command, "balldrop"))
	{
		/* ("balldrop": the weapon in the player's hands dropped where he stands - the ball let go) */
		unit_drop_current_weapon(unit_index, TRUE);
		platform_log("gp %ld balldrop", (long)game_time_get());
	}
	else if (!strcmp(command, "seatsallowed"))
	{
		/* ("seatsallowed": for the vehicle nearest the player, which of its seats he could take now - a carrier's or a
		role's refused seats) */
		struct object_iterator vehicles;
		struct object_datum *vehicle;
		long nearest = NONE;
		real best = 1e12f;

		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while ((vehicle = (struct object_datum *)object_iterator_next(&vehicles)) != NULL)
		{
			real d = distance_squared3d(&vehicle->object.position, &unit->object.position);

			if (d < best)
				best = d, nearest = vehicles.index;
		}
		if (nearest != NONE)
		{
			struct unit_definition *definition = unit_definition_get(object_get(nearest)->definition_index);
			short k;

			for (k = 0; k < definition->unit.seats.count; k++)
			{
				long occupant = NONE;
				boolean can = unit_can_enter_seat(unit_index, nearest, k, &occupant);

				platform_log("gp %ld seatsallowed: %s seat %d (%s): %s", (long)game_time_get(), tag_get_name(object_get(nearest)->definition_index),
					(int)k, unit_seat_is_driver(nearest, k) ? "driver" : unit_seat_is_gunner(nearest, k) ? "gunner" : "passenger",
					can ? "may enter" : "refused");
			}
		}
		else
			platform_log("gp %ld seatsallowed: no vehicle", (long)game_time_get());
	}
	else if (!strncmp(command, "grenades ", 9))
	{
		/* ("grenades F P S B CURRENT": the player's grenade
		counts - frag, plasma, spike, firebomb - and the kind in hand) */
		struct biped_datum *biped = (struct biped_datum *)unit;
		int f = 0, pl = 0, sp = 0, fb = 0, cur = 0;

		sscanf(command + 9, "%d %d %d %d %d", &f, &pl, &sp, &fb, &cur);
		unit->unit.grenade_counts[0] = (char)f;
		unit->unit.grenade_counts[1] = (char)pl;
		if (unit->object.type == _object_type_biped)
		{
			biped->biped.opensauce_grenade_counts[0] = (char)sp;
			biped->biped.opensauce_grenade_counts[1] = (char)fb;
		}
		unit->unit.current_grenade_index = (char)cur;
		/* (the desired one too - else the unit's update turns it back to the desired kind) */
		unit->unit.desired_grenade_index = (char)cur;
		struct player_control *player_control_get(short local_player_index);

		if (unit->unit.player_index != NONE && player_control_get(0))
			player_control_get(0)->desired_grenade_index = (short)cur;
		platform_log("gp: grenades %d %d %d %d, current %d", f, pl, sp, fb, cur);
	}
	else if (!strcmp(command, "die"))
		unit_kill(unit_index);
	else if (!strcmp(command, "killai") || !strcmp(command, "pkillai"))
	{
		/* ("killai": every unit not a player's killed - a test's way through a wave; "pkillai": each kill the
		player's, as his last hit on it - Firefight's score) */
		struct object_iterator iterator;
		struct object_datum *other;
		long killed = 0;
		boolean as_player = command[0] == 'p';

		object_iterator_new(&iterator, _object_mask_unit, 0);
		while ((other = object_iterator_next(&iterator)) != NULL)
		{
			struct unit_datum *u = (struct unit_datum *)other;

			if (iterator.index != unit_index && u->unit.player_index == NONE && !TEST_FLAG(other->object.flags, _object_dead_bit) &&
				other->object.body_vitality > 0.0f && other->object.type == _object_type_biped)
			{
				if (as_player)
				{
					u->unit.attackers[0].game_time_stamp = (unsigned long)game_time_get();
					u->unit.attackers[0].damage_inflicted = 1.0f;
					u->unit.attackers[0].object_index = unit_index;
					u->unit.attackers[0].player_index = unit->unit.player_index;
				}
				unit_kill(iterator.index);
				killed++;
			}
		}
		platform_log("gp %ld killai: %ld killed", (long)game_time_get(), killed);
	}
	else if (!strcmp(command, "nades"))
		gp.nades = !gp.nades;
	else if (!strcmp(command, "heal"))
	{
		unit->object.shield_vitality = 1.0f;
		unit->object.body_vitality = 1.0f;
	}
	else if (!strcmp(command, "camo") || !strncmp(command, "camo ", 5))
	{
		/* ("camo [X Y Z]": the player's active camouflage logged - whether he has it and how much of it is on; with a
		point, he is put there first, on a powerup say) */
		float x, y, z;

		if (sscanf(command + 4, "%f %f %f", &x, &y, &z) == 3)
		{
			real_point3d at;

			at.x = x, at.y = y, at.z = z;
			object_set_position(unit_index, &at, NULL, NULL);
		}
		platform_log("gp %ld camo: %s, %.3f", (long)game_time_get(), TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) ? "on" : "off",
			unit->unit.active_camouflage);
	}
	else if (!strcmp(command, "line"))
		gp_line(unit_index, unit, "now");
	else if (__extension__ ({ boolean h3_phys_test_command(char const *, long, struct unit_datum *); /* (h3_spec_physics.c's probes) */ h3_phys_test_command(command, unit_index, unit); }))
		;
	else if (__extension__ ({ boolean h3_objphys_test_command(char const *, long, struct unit_datum *); /* (h3_objphys.c's probes) */ h3_objphys_test_command(command, unit_index, unit); }))
	{
	}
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

/* ---------- parked hover vehicles */

/* A Halo 3 Banshee placed tilted - Valhalla's two, 29 degrees nose up on
their folded wings (the placement's turn; Xenia: both stand so, the
origin 0.125 over the pad) - rests there in the retail game on its hull. Here it
runs on its stand-in's hover physics (the Ghost's: alien scout), which
lifts it level the moment the level starts. So a hover vehicle (scout or
fighter) placed more than 15 degrees off level is held where it was
placed until anyone gets in or it is hurt (a STAND-IN for the retail game's hull
resting: its resting pose is the placement's; a push by another vehicle
does not move it). HALO_H3_PARKED_HOLD=0: not held, as before */
enum { PK_MAXIMUM = 32 };

static struct
{
	unsigned long generation;
	long scenario;
	long count;
	struct
	{
		long vehicle;
		real_point3d position;
		real_vector3d forward, up;
		real body, shield;
	} held[PK_MAXIMUM];
	boolean looked;
} pk = { ~0UL, NONE, 0 };

/* a hover vehicle's placement as the level's scenario has it (the made
scenario's vehicles: position, then yaw, pitch and roll as placed), for a
level loaded without the make that keeps h3_level.c's list (one bound from
the PC's made files, as on the Vita): the same place and turn the make's
list gives */
static boolean pk_scenario_placement(real_point3d const *found, real_point3d *position, real_vector3d *forward, real_vector3d *up)
{
	struct scenario *scenario = global_scenario_index != NONE ? global_scenario_get() : NULL;
	long k;

	if (!scenario)
		return FALSE;
	for (k = 0; k < scenario->vehicles.count; k++)
	{
		unsigned char const *placed = (unsigned char const *)tag_block_get_element_with_size(&scenario->vehicles, k, 120);
		real_point3d point;
		real_euler_angles3d angles;
		real dx, dy;

		if (!placed)
			continue;
		memcpy(&point, placed + 0x08, sizeof(point));
		memcpy(&angles, placed + 0x14, sizeof(angles));
		dx = point.x - found->x, dy = point.y - found->y;
		if (dx * dx + dy * dy >= 1.0f || (fabsf(angles.pitch) < 0.001f && fabsf(angles.roll) < 0.001f))
			continue;
		*position = point;
		vectors3d_from_euler_angles3d(forward, up, &angles);
		return TRUE;
	}
	return FALSE;
}

static void pk_update(void)
{
	extern unsigned long halo_map_generation;
	long i;

	if (HALO_ENV_TICK("HALO_H3_PARKED_HOLD") && !atoi(HALO_ENV_TICK("HALO_H3_PARKED_HOLD")))
		return;
	if (pk.generation != halo_map_generation || pk.scenario != global_scenario_index)
	{
		pk.generation = halo_map_generation;
		pk.scenario = global_scenario_index;
		pk.count = 0;
		pk.looked = FALSE;
	}
	if (!pk.looked)
	{
		struct object_iterator iterator;
		struct object_datum *object;
		char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

		pk.looked = TRUE;
		if (!name || strncmp(name, "h3\\", 3))
			return;
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && pk.count < PK_MAXIMUM)
		{
			void *definition = tag_get('vehi', object->definition_index);
			short type = definition ? *(short const *)((char const *)definition + 0x2F4) : -1;

			if ((type != 4 && type != 5) || object->object.up.k > 0.966f || object->object.parent_object_index != NONE)
				continue;
			pk.held[pk.count].vehicle = iterator.index;
			pk.held[pk.count].position = object->object.position;
			pk.held[pk.count].forward = object->object.forward;
			pk.held[pk.count].up = object->object.up;
			/* (its placement's own place and turn, h3_level.c's: the stand-in's
			hover had lifted it 0.7 off the pad by the first tick seen) */
			{
				extern long h3_level_tilted_placements(float const (**placements)[9]) __attribute__((weak));
				float const (*placed)[9] = NULL;
				long k, n = h3_level_tilted_placements ? h3_level_tilted_placements(&placed) : 0;

				for (k = 0; k < n; k++)
				{
					real dx = placed[k][0] - object->object.position.x, dy = placed[k][1] - object->object.position.y;

					if (dx * dx + dy * dy < 1.0f)
					{
						pk.held[pk.count].position.x = placed[k][0], pk.held[pk.count].position.y = placed[k][1];
						pk.held[pk.count].position.z = placed[k][2];
						pk.held[pk.count].forward.i = placed[k][3], pk.held[pk.count].forward.j = placed[k][4], pk.held[pk.count].forward.k = placed[k][5];
						pk.held[pk.count].up.i = placed[k][6], pk.held[pk.count].up.j = placed[k][7], pk.held[pk.count].up.k = placed[k][8];
						break;
					}
				}
				/* (no list - a level bound from made files -: the scenario's own placement) */
				if (!n)
					pk_scenario_placement(&object->object.position, &pk.held[pk.count].position, &pk.held[pk.count].forward,
						&pk.held[pk.count].up);
			}
			pk.held[pk.count].body = object->object.body_vitality;
			pk.held[pk.count].shield = object->object.shield_vitality;
			platform_log("h3 gameplay: %s held parked at %.2f %.2f %.2f (found at %.2f), %.1f degrees off level", tag_get_name(object->definition_index),
				pk.held[pk.count].position.x, pk.held[pk.count].position.y, pk.held[pk.count].position.z, object->object.position.z,
				(double)acosf(PIN(pk.held[pk.count].up.k, -1.0f, 1.0f)) * 57.29578);
			pk.count++;
		}
	}
	for (i = 0; i < pk.count; i++)
	{
		long vehicle_index = pk.held[i].vehicle;
		struct object_datum *object = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;

		if (!object)
		{
			pk.held[i].vehicle = NONE;
			continue;
		}
		boolean ridden = FALSE;
		long child;

		for (child = object->object.first_child_object_index; child != NONE && !ridden; child = object_get(child)->object.next_object_index)
			ridden = TEST_FLAG(_object_mask_unit, object_get(child)->object.type);
		if (ridden || object->object.body_vitality < pk.held[i].body || object->object.shield_vitality < pk.held[i].shield)
		{
			platform_log("h3 gameplay: %s let go at tick %ld (%s)", tag_get_name(object->definition_index), (long)game_time_get(),
				ridden ? "entered" : "hurt");
			pk.held[i].vehicle = NONE;
			continue;
		}
		object_set_position(vehicle_index, &pk.held[i].position, &pk.held[i].forward, &pk.held[i].up);
		object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
		object->object.angular_velocity.i = object->object.angular_velocity.j = object->object.angular_velocity.k = 0.0f;
	}
}

static volatile long gp_tick_now;

/* ---------- loose items */

/* (players.c, each item in a player's reach each tick) Halo 3 takes a loose
weapon away 30 seconds after a player last held it or stood at it: one a
player stands over stays, and its 30 seconds start as they leave. This engine
counts from when it was last held (game_engine.c's game_engine_update_purge).
At it: 0.75 world units kept a gun on the disc and 0.82 did not, whichever
gun. A flag, a ball or a bomb keeps its own time: its return counts from it.
A weapon the map itself made and nobody has held yet is left alone: this engine
takes it away as it makes the next one in its place, so one kept would lie
under the new one */
#define ITEM_KEPT_REACH 0.78f
#define ITEM_SPAWNS_KNOWN 512

static struct
{
	long item_index;
	/* (its time as it was made: another one, and it has been held since) */
	long owned_time;
} item_spawns[ITEM_SPAWNS_KNOWN];
static long item_spawn_next;

/* ---------- the player's shield */

/* the colour and strength a unit's shield shader is drawn with on a Halo 3 level (h3_level.c's player_shield_write
marked the shader): a hit's colour by the object's own functions, the overshield's while the shield is over whole - on
all the while, gone over its last quarter. FALSE: another shader, drawn as it is */
boolean h3_gameplay_shield_look(void const *shader, real vitality, long ticks_since_hit, real const *functions, real colour[3], real values[4])
{
	unsigned char const *tag = shader;
	unsigned long mark = 0;
	real over = (vitality - 1.0f) * 4.0f;
	/* (a hit's arcs are over in a fifth of a second in Halo 3: whole two ticks, gone at the sixth. The object's own functions
	take two seconds. HALO_H3_SHIELD_HIT_TICKS=0: as long as they do) */
	static real gone = -1.0f, bright;
	real left;
	int i;

	memcpy(&mark, tag + 0x40, 4);
	if (mark != H3_SHIELD_LOOK_MARK)
		return FALSE;
	if (gone < 0.0f)
	{
		char const *ticks = getenv("HALO_H3_SHIELD_HIT_TICKS"), *share = getenv("HALO_H3_SHIELD_BRIGHT");

		bright = share ? (real)atof(share) : 0.6f;
		gone = ticks && atof(ticks) >= 0.0 ? (real)atof(ticks) : 6.0f;
	}
	left = ticks_since_hit == NONE ? 0.0f : gone > 2.0f ? (gone - (real)ticks_since_hit) / (gone - 2.0f) : 1.0f;
	left = left > 1.0f ? 1.0f : left < 0.0f ? 0.0f : left;
	over = over > 1.0f ? 1.0f : over < 0.0f ? 0.0f : over;
	memcpy(colour, tag + (over > 0.0f ? 0x50 : 0x44), 3 * sizeof(real));
	for (i = 0; i < 3; i++)
		colour[i] *= bright;
	for (i = 0; i < 4; i++)
		values[i] = functions && functions[i] * left > over ? functions[i] * left : over;
	return TRUE;
}

/* the shield over the player's own hands in first person, as Halo 3's hands have it (globals' first-person shield look):
the unit's own shield shader with a hit's or the overshield's look, NULL while neither is on. HALO_H3_SHIELD_HANDS=0:
never */
void const *h3_gameplay_shield_hands(long unit_index, real const **colours, real const **values)
{
	static real hand_colours[4][3], hand_values[4];
	static int off = -1;
	struct object_datum const *object;
	struct object_definition const *definition;
	void const *shader;

	if (off < 0)
		off = getenv("HALO_H3_SHIELD_HANDS") && !atoi(getenv("HALO_H3_SHIELD_HANDS"));
	if (off || unit_index == NONE || !h3_level_direct_loaded())
		return NULL;
	object = object_get(unit_index);
	definition = object_definition_get(object->definition_index);
	if (definition->object.modifier_shader.index == NONE)
		return NULL;
	shader = tag_get('shdr', definition->object.modifier_shader.index);
	if (!h3_gameplay_shield_look(shader, object->object.shield_vitality, object->object.shield_damage_decay_timer,
			(real const *)object_get_function_values(unit_index), hand_colours[0], hand_values) ||
		(hand_values[0] <= 0.0f && hand_values[1] <= 0.0f && hand_values[2] <= 0.0f && hand_values[3] <= 0.0f))
	{
		return NULL;
	}
	*colours = hand_colours[0];
	*values = hand_values;
	return shader;
}

/* ---------- the custom powerup (the yellow one) */

/* (its default traits, as Halo 3's game types set them: 150% speed for 10 seconds) */
enum { CUSTOM_POWERUP_PLAYERS = 128 };
static struct { long unit_index, until; } custom_powerups[CUSTOM_POWERUP_PLAYERS];

boolean h3_gameplay_powerup_take(long player_index, long unit_index, long definition_index)
{
	long slot = player_index & 0xFFFF;

	if (!h3_level_direct_loaded() || slot >= CUSTOM_POWERUP_PLAYERS || strcmp(tag_get_name(definition_index), "h3\\powerups\\custom"))
		return FALSE;
	custom_powerups[slot].unit_index = unit_index;
	custom_powerups[slot].until = game_time_get() + 10 * TICKS_PER_SECOND;
	return TRUE;
}

real h3_gametypes_speed_scale(long player_index);

real h3_gameplay_powerup_speed(long player_index, long unit_index)
{
	long slot = player_index & 0xFFFF;

	/* (a Halo 3 level's alone: the table is not cleared between maps, so a
	Halo 1 game after a Halo 3 one could meet its entry) */
	if (!h3_level_direct_loaded())
		return 1.0f;
	/* (and the share of a built-in variant's trait sets: every player's, the carrier's - h3_gametypes.c) */
	return (slot < CUSTOM_POWERUP_PLAYERS && custom_powerups[slot].until > game_time_get() &&
		custom_powerups[slot].until <= game_time_get() + 10 * TICKS_PER_SECOND && custom_powerups[slot].unit_index == unit_index ? 1.5f : 1.0f) *
		h3_gametypes_speed_scale(player_index);
}

/* ---------- the powerups' return

Halo 3's powerup comes back its placement's own time (Guardian's two: 180 seconds) after it was taken, on the next
whole second: taken in updates 152 and 262, the original's were back in 5581 and 5672. This engine makes every item
of a placement anew each time the game's clock passes a multiple of its period, taken or not. Here, on a Halo 3
level, a placement whose collection is a powerup's makes one at the start and then again only once the last one is
gone and its time has passed since; while it hangs there it does not age. HALO_H3_POWERUP_RESPAWN=0: this engine's */
enum { POWERUP_SPAWNS = 256 };
static struct
{
	long item_index;   /* the one it made, NONE none or gone */
	long gone_tick;    /* the update that one was found gone, NONE never made */
} powerup_spawns[POWERUP_SPAWNS];
static unsigned long powerup_spawns_generation;
static long powerup_spawns_tick = NONE;

static boolean powerup_spawns_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_POWERUP_RESPAWN");

		on = !(setting && *setting && !atoi(setting));
	}
	return on;
}

static boolean powerup_collection(long collection_index)
{
	struct item_collection_definition *collection;
	struct item_permutation_definition *permutation;
	struct object_definition *definition;
	short type;

	if (collection_index == NONE)
		return FALSE;
	collection = (struct item_collection_definition *)tag_get('itmc', collection_index);
	if (collection->permutations.count < 1)
		return FALSE;
	permutation = TAG_BLOCK_GET_ELEMENT(&collection->permutations, 0, struct item_permutation_definition);
	if (permutation->item.index == NONE)
		return FALSE;
	definition = object_definition_get(permutation->item.index);
	if (definition->object.type != _object_type_equipment)
		return FALSE;
	type = equipment_definition_get(permutation->item.index)->equipment.powerup_type;
	return type != _equipment_powerup_none && type != _equipment_powerup_grenade;
}

/* (game_engine.c's item spawns, each update, each placement of the game's type) -1: not a Halo 3 level's powerup, the
engine's own rule; else whether to make one now */
int h3_gameplay_powerup_spawn_due(long equipment_index, long collection_index, long period)
{
	extern unsigned long halo_map_generation;
	long now = (long)game_time_get();

	/* (a placement for games of the other symmetry makes nothing in this one: h3_placement_rules.c) */
	if (h3_level_direct_loaded() && equipment_index >= 0 && equipment_index < global_scenario_get()->netgame_equipment.count &&
		h3_placement_rules_withheld(&TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->netgame_equipment, equipment_index,
			struct scenario_netgame_equipment)->position.x))
	{
		return 0;
	}
	if (!h3_level_direct_loaded() || !powerup_spawns_on() || equipment_index < 0 || equipment_index >= POWERUP_SPAWNS ||
		!powerup_collection(collection_index))
	{
		return -1;
	}
	/* (a new level, or time going back) */
	if (powerup_spawns_generation != halo_map_generation || now < powerup_spawns_tick)
	{
		long i;

		for (i = 0; i < POWERUP_SPAWNS; i++)
			powerup_spawns[i].item_index = powerup_spawns[i].gone_tick = NONE;
		powerup_spawns_generation = halo_map_generation;
	}
	powerup_spawns_tick = now;
	if (powerup_spawns[equipment_index].item_index != NONE)
	{
		struct item_datum *item = (struct item_datum *)object_try_and_get(powerup_spawns[equipment_index].item_index);

		if (item && item->object.parent_object_index == NONE)
		{
			item->item.last_owned_time = now;
			return 0;
		}
		powerup_spawns[equipment_index].item_index = NONE;
		powerup_spawns[equipment_index].gone_tick = now;
		if (getenv("HALO_H3_SPEC_LOG"))
			platform_log("h3 gameplay: %ld: powerup placement %ld taken, back after %ld updates", now, equipment_index, period);
	}
	/* (one try a time: were none made, the next is this time on) */
	if (powerup_spawns[equipment_index].gone_tick == NONE ||
		(now % TICKS_PER_SECOND == 1 && now - powerup_spawns[equipment_index].gone_tick >= period))
	{
		powerup_spawns[equipment_index].gone_tick = now;
		return 1;
	}
	return 0;
}

void h3_gameplay_powerup_spawned(long equipment_index, long item_index)
{
	/* (a map variant's weapon: its rounds as its spare clips say, h3_placement_rules.c) */
	if (h3_level_direct_loaded() && equipment_index >= 0 && equipment_index < global_scenario_get()->netgame_equipment.count)
	{
		h3_placement_rules_item_made(&TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->netgame_equipment, equipment_index,
			struct scenario_netgame_equipment)->position.x, item_index);
	}
	if (!h3_level_direct_loaded() || !powerup_spawns_on() || equipment_index < 0 || equipment_index >= POWERUP_SPAWNS ||
		powerup_spawns[equipment_index].item_index != NONE || powerup_spawns_tick != (long)game_time_get())
	{
		return;
	}
	if (item_index != NONE && object_get(item_index)->object.type == _object_type_equipment &&
		equipment_definition_get(object_get(item_index)->definition_index)->equipment.powerup_type != _equipment_powerup_none &&
		equipment_definition_get(object_get(item_index)->definition_index)->equipment.powerup_type != _equipment_powerup_grenade)
	{
		powerup_spawns[equipment_index].item_index = item_index;
		powerup_spawns[equipment_index].gone_tick = (long)game_time_get();
		if (getenv("HALO_H3_SPEC_LOG"))
			platform_log("h3 gameplay: %ld: powerup placement %ld made (%s)", (long)game_time_get(), equipment_index,
				tag_get_name(object_get(item_index)->definition_index));
	}
}

/* (game_engine.c, each item the map's own placements make) */
void h3_gameplay_item_spawned(long item_index)
{
	item_spawns[item_spawn_next].item_index = item_index;
	item_spawns[item_spawn_next].owned_time = item_get(item_index)->item.last_owned_time;
	item_spawn_next = (item_spawn_next + 1) % ITEM_SPAWNS_KNOWN;
	/* (one made at rest - a powerup, hung where the map places it - stays there: a blast doesn't knock it down) */
	if (h3_level_direct_loaded() && TEST_FLAG(item_get(item_index)->object.flags, _object_at_rest_bit))
		SET_FLAG(item_get(item_index)->item.flags, _item_does_not_accelerate_bit, TRUE);
}

/* (h3_campaign.c's recycling) whether an item is one the map made that nobody has held yet: not garbage */
boolean h3_gameplay_item_unheld_spawn(long item_index)
{
	struct item_datum *item = item_get(item_index);
	long spawn;

	for (spawn = 0; spawn < ITEM_SPAWNS_KNOWN; spawn++)
	{
		if (item_spawns[spawn].item_index == item_index && item_spawns[spawn].owned_time == item->item.last_owned_time)
			return TRUE;
	}
	return FALSE;
}

void h3_gameplay_item_reached(long unit_index, long item_index)
{
	struct item_datum *item;
	struct object_datum *unit;
	real dx, dy;
	long spawn;

	if (!h3_level_direct_loaded() || !game_engine_running())
		return;
	item = item_get(item_index);
	if (item->object.parent_object_index != NONE || (weapon_try_and_get(item_index) && weapon_is_flag(item_index)))
		return;
	for (spawn = 0; spawn < ITEM_SPAWNS_KNOWN; spawn++)
	{
		if (item_spawns[spawn].item_index == item_index && item_spawns[spawn].owned_time == item->item.last_owned_time)
			return;
	}
	unit = object_get(unit_index);
	dx = item->object.position.x - unit->object.position.x;
	dy = item->object.position.y - unit->object.position.y;
	if (dx * dx + dy * dy <= ITEM_KEPT_REACH * ITEM_KEPT_REACH)
		item->item.last_owned_time = game_time_get();
}

/* ---------- a powerup's reach

Halo 3 gives a player on foot a powerup in the update after a point POWERUP_REACH_HEIGHT over his feet comes within
POWERUP_REACH of the powerup's place. Measured on the original, walking slowly into powerups hung at set heights over
a flat floor, the distance along the floor at which each was taken, by its height over the floor: 0.05: 0.80,
0.2: 0.85, 0.33 (where the maps hang them): 0.87, 0.6: 0.84, 0.75: 0.80, 0.9: 0.71, 1.1 and 1.3: not taken; the
camouflage and the overshield alike. This engine gave it as their two bounding spheres touched: 0.58 away from one
side and 0.40 from the other at 0.33, and nothing 0.7 to its side. HALO_H3_POWERUP_REACH=0: as before */
#define POWERUP_REACH 0.875f
#define POWERUP_REACH_HEIGHT 0.39f

enum { POWERUP_REACHES = 64 };
static struct
{
	long unit_index, item_index;
	long first_tick, last_tick;   /* in reach in every update from the first to the last */
} powerup_reaches[POWERUP_REACHES];
static unsigned long powerup_reaches_generation;
static long powerup_reaches_tick = NONE;

static boolean powerup_reach_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_POWERUP_REACH");

		on = !(setting && *setting && !atoi(setting));
	}
	return on;
}

/* (players.c, each item in the player's sphere) TRUE: a Halo 3 level's powerup, taken by the rule here alone */
boolean h3_gameplay_powerup_reach_rules(long item_index)
{
	struct item_datum *item;
	short type;

	if (!h3_level_direct_loaded() || !powerup_reach_on() || !(item = equipment_try_and_get(item_index)))
		return FALSE;
	type = equipment_definition_get(item->definition_index)->equipment.powerup_type;
	return type != _equipment_powerup_none && type != _equipment_powerup_grenade;
}

/* (players.c, each update, each player on foot) the powerups in his reach, one a call: the n-th, NONE no more */
long h3_gameplay_powerup_in_reach(long unit_index, short n)
{
	extern unsigned long halo_map_generation;
	struct object_iterator iterator;
	struct object_datum *unit;
	long now = (long)game_time_get(), i;

	if (!h3_level_direct_loaded() || !powerup_reach_on() || !(unit = object_try_and_get(unit_index)))
		return NONE;
	if (powerup_reaches_generation != halo_map_generation || now < powerup_reaches_tick)
	{
		for (i = 0; i < POWERUP_REACHES; i++)
			powerup_reaches[i].unit_index = powerup_reaches[i].item_index = powerup_reaches[i].first_tick = powerup_reaches[i].last_tick = NONE;
		powerup_reaches_generation = halo_map_generation;
	}
	powerup_reaches_tick = now;
	object_iterator_new(&iterator, _object_mask_equipment, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum *item = object_get(iterator.index);
		real dx, dy, dz;
		long found = NONE, oldest = 0;

		if (item->object.parent_object_index != NONE || !h3_gameplay_powerup_reach_rules(iterator.index))
			continue;
		dx = item->object.position.x - unit->object.position.x;
		dy = item->object.position.y - unit->object.position.y;
		dz = item->object.position.z - (unit->object.position.z + POWERUP_REACH_HEIGHT);
		if (dx * dx + dy * dy + dz * dz > POWERUP_REACH * POWERUP_REACH)
			continue;
		for (i = 0; i < POWERUP_REACHES && found == NONE; i++)
		{
			if (powerup_reaches[i].unit_index == unit_index && powerup_reaches[i].item_index == iterator.index)
				found = i;
			else if (powerup_reaches[i].last_tick == NONE || powerup_reaches[i].last_tick < powerup_reaches[oldest].last_tick)
				oldest = i;
		}
		if (found == NONE)
		{
			found = oldest;
			powerup_reaches[found].unit_index = unit_index;
			powerup_reaches[found].item_index = iterator.index;
			powerup_reaches[found].last_tick = NONE;
		}
		if (powerup_reaches[found].last_tick != now && powerup_reaches[found].last_tick != now - 1)
			powerup_reaches[found].first_tick = now;
		powerup_reaches[found].last_tick = now;
		if (now - powerup_reaches[found].first_tick >= 1 && n-- == 0)
			return iterator.index;
	}
	return NONE;
}

void h3_gameplay_update(void)
{
	h3_placement_rules_update();
	/* (TEST, HALO_H3_SPAWN_LOG=1: every second, the local player's unit, its weapons and the object pool's use - for
	Guardian's player spawning with no weapon) */
	/* (and each tick of the first 60, the unit's first weapon: where, whose, whether it is still there) */
	if (HALO_ENV_TICK("HALO_H3_SPAWN_LOG") && game_time_get() < 60)
	{
		static long watched = NONE;
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct unit_datum *u = unit != NONE ? (struct unit_datum *)object_try_and_get(unit) : NULL;

		if (u && watched == NONE && u->unit.weapon_object_indices[0] != NONE)
			watched = u->unit.weapon_object_indices[0];
		if (watched != NONE)
		{
			struct object_datum *w = object_try_and_get(watched);

			platform_log("h3 spawn: tick %ld weapon %08lx %s parent %08lx at %.2f %.2f %.2f; unit at %.2f %.2f %.2f", (long)game_time_get(),
				(unsigned long)watched, w ? "there" : "GONE", w ? (unsigned long)w->object.parent_object_index : 0UL, w ? w->object.position.x : 0.0f,
				w ? w->object.position.y : 0.0f, w ? w->object.position.z : 0.0f, u ? u->object.position.x : 0.0f, u ? u->object.position.y : 0.0f,
				u ? u->object.position.z : 0.0f);
			if (!w)
				watched = NONE;
		}
	}
	if (HALO_ENV_TICK("HALO_H3_SPAWN_LOG") && game_time_get() % 30 == 0)
	{
		struct objects_information info;
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct unit_datum *u = unit != NONE ? (struct unit_datum *)object_try_and_get(unit) : NULL;
		int k, weapons = 0;

		objects_information_get(&info);
		for (k = 0; u && k < MAXIMUM_WEAPONS_PER_UNIT; k++)
			weapons += u->unit.weapon_object_indices[k] != NONE;
		platform_log("h3 spawn: tick %ld unit %08lx weapons %d; objects %d (%d active), object memory %.3f used",
			(long)game_time_get(), (unsigned long)unit, weapons, (int)info.object_count, (int)info.active_object_count,
			(double)info.used_memory);
	}
	/* (the grenades' damage table multipliers on the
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
	{
		/* (Halo 3's grenade rules) */
		void h3_spec_grenades_update(void);
		void h3_spec_level_update(void);
		void h3_spec_ai_update(void);
		void h3_spec_vehicles_update(void);

		h3_spec_grenades_update();
		h3_spec_level_update();
		{
			/* (the vehicles' canopies and hatches, h2_vehicle_boost.c) */
			void h2_vehicle_hatches_update_halo3(void);

			h2_vehicle_hatches_update_halo3();
		}
		/* (spec h3/ai-*.md, vehicles.md) */
		h3_spec_ai_update();
		{
			/* (more of Halo 3's AI rules, h3_spec_ai3.c) */
			void h3_ai3_update(void);

			h3_ai3_update();
		}
		h3_spec_vehicles_update();
		{
			void h3_spec_player_update(void);

			h3_spec_player_update();
		}
		{
			/* (a player inside the level dies, as in Halo 3: h3_spec_physics.c) */
			void h3_phys_illegal_positions(void);

			h3_phys_illegal_positions();
		}
	}
	pk_update();
	gp_update();
	{
		/* (h3_spec_physics.c's probe trace) */
		void h3_phys_probe_update(void);

		h3_phys_probe_update();
	}
	gp_tick_now = (long)game_time_get();
}

boolean h3_gameplay_test_command(char const *command)
{
	boolean h3_vehicle_stall_test_command(char const *command);
	boolean h3_recycling_test_command(char const *command);

	return gp_test_command(command) || h3_vehicle_stall_test_command(command) || h3_recycling_test_command(command);
}

/* (tests only: Halo 2 mode's tick - "gp hold"'s count and the virtual
pad's "waittick" tick. h3_gameplay_update runs only on a Halo 3 level, so in
Halo 2 mode a "gp hold 32 6" never let go: the right stick stayed down for
the pad's 1000 reads and every later hold kept it down, so the zoom took its
first press and no other. The game's own
zoom is not changed) */
void h3_gameplay_h2_tick(void)
{
#if !defined(HALO_RELEASE) || defined(HALO_CONSOLE_TEST_RUNS)
	/* (the test commands' holds: not in a release build, which has no harness) */
	gp_hold_update((long)game_time_get());
#endif
	gp_tick_now = (long)game_time_get();
}

/* (test_virtual_pad.c's "waittick", tests only - the pad's own thread) the game's tick as the game thread last set it,
-1 before a Halo 3 level's first tick (the game's globals are not read from that thread) */
static volatile long gp_tick_now = -1;

long test_virtual_pad_game_tick(void)
{
	return gp_tick_now;
}

/* ---------- a team game's starts */

/* most of a Halo 3 map's respawn points are no team's. In a game whose teams
have their own starts (CTF, Bomb) either team may use them, and one inside
the team's own respawn zone goes before the rest: Halo 3's zones add far more
to a point than anything else that weighs on it, so a team comes back in its
base until enemies hold it. */
#define NEUTRAL_START_OUTSIDE_ZONE 0.001f

boolean h3_gameplay_neutral_start(struct player_starting_location const *location)
{
	return location->team_index == H3_NEUTRAL_TEAM && h3_level_direct_loaded();
}

real h3_gameplay_neutral_start_rating(struct player_starting_location const *location, long team_index)
{
	byte zones = ((byte const *)location)[H3_START_ZONES_OFFSET];

	if (!h3_gameplay_neutral_start(location))
		return 0.0f;
	return VALID_INDEX(team_index, 2) && TEST_FLAG(zones, team_index) ? 1.0f : NEUTRAL_START_OUTSIDE_ZONE;
}

#include "game/game_engine_playlist.h"
#include "h3_variants.h"

/* King of the Hill's and Oddball's scores to win are minutes in this engine and points - seconds in the hill or with the
ball - in Halo 3. A stock King or Oddball started outside Halo 3's lobby (a dedicated server's playlist, the network
test) on a Halo 3 level plays to the points of the level's own settings: the variant is marked - a byte this engine's
King and Oddball leave unused - and its score to win counted in seconds (h3_net_score_seconds asks), on every machine. */
enum
{
	H3_SCORE_SECONDS_OFFSET = 2,
	H3_SCORE_SECONDS_MARK = 0x53,
};

boolean h3_gameplay_score_in_seconds(void)
{
	struct game_variant const *variant = game_engine_get_variant();

	return h3_level_direct_loaded() && variant &&
		(variant->game_engine_index == game_engine_king || variant->game_engine_index == game_engine_oddball) &&
		((byte const *)&variant->game_engine_variant)[H3_SCORE_SECONDS_OFFSET] == H3_SCORE_SECONDS_MARK;
}

/* (h3_gametypes.c, a built-in variant of King or Oddball starting on a Halo 3 level, every machine) its score to win
is the settings' points, counted in seconds */
void h3_gameplay_score_seconds_set(struct game_variant *variant, long points)
{
	if (!variant || points <= 0 || (variant->game_engine_index != game_engine_king && variant->game_engine_index != game_engine_oddball))
		return;
	variant->universal_variant.score_to_win = points;
	((byte *)&variant->game_engine_variant)[H3_SCORE_SECONDS_OFFSET] = H3_SCORE_SECONDS_MARK;
}

/* A Halo 3 level's stock game types play by Halo 3's own default variants of
them, on every machine alike: how long a killed player waits, the wait a
suicide adds, and the kills that win a Slayer game. This engine's stock
variants carry Halo CE's (a Slayer player back at once, a Team Slayer player
after 10 s, a King player after 5, King's hill never moved). The values are the defaults of Halo 3's
built-in variants: Slayer 25 kills and 5 s, Team Slayer 50 and 5 s, Oddball 5 s
(Team Oddball 10), Multi Flag and Assault 10 s, King of the Hill 3 s and a hill that moves; a
suicide adds 10 s in all of them. A stock type is known by its game engine, teams and
settings, not by its name: a dedicated server's game type file that starts from one and
only names it or sets its score limit plays Halo 3's too, and a wait the file sets itself
stays. A variant with other settings (a saved game type's weapons, say) or a game mode's is
left as it is, and so is a score to win the lobby has set. King's and Oddball's scores to win count in seconds from
Halo 3's lobby; a stock one started elsewhere takes the level's points and counts them in seconds too (above); one a game
type file gave its own score stays in this engine's minutes. The values themselves are read from the level's game engine
settings (h3_variants.c); the table's are for a level without them. */
/* (h3_gameplay_variant_named) a variant being built by its name in Halo 3 mode, no level loaded yet */
static boolean h3_variant_defaults_named;

void h3_gameplay_variant_defaults(struct game_variant *variant)
{
	static struct
	{
		struct game_variant *(*build)(struct game_variant *variant);
		char const *name;
		long score_to_win;   /* (0: left alone) */
		long respawn_seconds;
		long suicide_seconds;
		/* (the built-in variant it is in the level's game engine settings: its type and name there) */
		short settings_type;
		char const *settings_name;
	} const stock[] =
	{
		{ build_game_variant_slayer, "Slayer", 25, 5, 10, _h3_variant_slayer, "slayer" },
		{ build_game_variant_team_slayer, "Team Slayer", 50, 5, 10, _h3_variant_slayer, "team_slayer" },
		{ build_game_variant_oddball, "Oddball", 0, 5, 10, _h3_variant_oddball, "oddball" },
		{ build_game_variant_team_oddball, "Team Oddball", 0, 10, 10, _h3_variant_oddball, "team_oddball" },
		{ build_game_variant_ctf, "Multi Flag", 3, 10, 10, _h3_variant_ctf, "multi_flag" },
		{ build_game_variant_king, "King of the Hill", 0, 3, 10, _h3_variant_king, "king" },
		{ build_game_variant_team_king, "Team King", 0, 3, 10, _h3_variant_king, "team_king" },
#ifdef HALO_GAME_BROWSER
		{ build_game_variant_bomb, "Assault", 3, 10, 10, _h3_variant_assault, "assault" },
#endif
	};
	int h3_net_score_seconds(void);
	boolean h3_gametypes_builtin_apply(struct game_variant *variant);
	long k;

	if (!variant || (!h3_level_direct_loaded() && !h3_variant_defaults_named))
		return;
	/* (one of Halo 3's built-in variants played by name: the level's own settings for it - h3_gametypes.c) */
	/* (not while a variant is only being named: that would forget which built-in variant the running game is) */
	if (!h3_variant_defaults_named && h3_gametypes_builtin_apply(variant))
		return;
	/* (a game mode's variant - Headhunter is King's under another name - is left as it is) */
	if (__extension__ ({ long game_mode_active(void); game_mode_active(); }))
		return;
	/* (a game mode's variant - Headhunter is King's under another name - is left as it is) */
	if (__extension__ ({ long game_mode_active(void); game_mode_active(); }))
		return;
	for (k = 0; k < (long)NUMBEROF(stock); k++)
	{
		struct game_variant built;
		long stock_score, stock_respawn, stock_suicide;
		boolean king = stock[k].build == build_game_variant_king;
		boolean timed = stock[k].settings_type == _h3_variant_king || stock[k].settings_type == _h3_variant_oddball;
		struct h3_variant_settings const *settings;
		long score_to_win = stock[k].score_to_win, respawn_seconds = stock[k].respawn_seconds, suicide_seconds = stock[k].suicide_seconds;

		stock[k].build(&built);
		stock_score = built.universal_variant.score_to_win;
		stock_respawn = built.universal_variant.respawn_time;
		stock_suicide = built.universal_variant.suicide_penalty;
		/* (the stock type is known by its type and settings: its game engine, teams and everything else it sets -
		whatever it is called, whatever vehicles it places, and whatever it has for the values given here: the score
		to win as the lobby or a game type file set it, the two waits, King's moving hill. A dedicated server's game
		type file that starts from a stock type and gives it a name or a score limit is still that type; under
		another name it used to be left with Halo CE's waits and a hill that never moves) */
		csmemcpy(built.human_readable_game_description, variant->human_readable_game_description,
			sizeof(built.human_readable_game_description));
		built.universal_variant.vehicle_set = variant->universal_variant.vehicle_set;
		built.universal_variant.score_to_win = variant->universal_variant.score_to_win;
		built.universal_variant.respawn_time = variant->universal_variant.respawn_time;
		built.universal_variant.suicide_penalty = variant->universal_variant.suicide_penalty;
		if (king)
			built.game_engine_variant.king.moving_hill = variant->game_engine_variant.king.moving_hill;
		if (timed)
			((byte *)&built.game_engine_variant)[H3_SCORE_SECONDS_OFFSET] = ((byte const *)&variant->game_engine_variant)[H3_SCORE_SECONDS_OFFSET];
		if (memcmp(variant, &built, sizeof(built)))
			continue;
		/* (the values are the level's own, read from its game engine settings - h3_variants.c -; the table's where a
		level has none) */
		settings = h3_variants_find(stock[k].settings_type, stock[k].settings_name);
		if (settings)
		{
			if (score_to_win > 0 && settings->score_to_win > 0)
				score_to_win = settings->score_to_win;
			respawn_seconds = settings->respawn_seconds;
			suicide_seconds = settings->suicide_seconds;
		}
		/* (a game of Halo 3's lobby has its score to win from the lobby, whatever it is) */
		if (score_to_win > 0 && variant->universal_variant.score_to_win == stock_score && !h3_net_score_seconds())
			variant->universal_variant.score_to_win = score_to_win;
		/* (King's and Oddball's: the level's points, counted in seconds from here - unless the lobby counts them so
		already, or a game type file gave the game its own minutes) */
		if (timed && settings && settings->score_to_win > 0 && variant->universal_variant.score_to_win == stock_score && !h3_net_score_seconds() &&
			!(getenv("HALO_H3_SCORE_SECONDS") && !atoi(getenv("HALO_H3_SCORE_SECONDS"))))
		{
			variant->universal_variant.score_to_win = settings->score_to_win;
			((byte *)&variant->game_engine_variant)[H3_SCORE_SECONDS_OFFSET] = H3_SCORE_SECONDS_MARK;
		}
		/* (a wait that is not the stock type's own was set on purpose - a game type file's - and stays) */
		if (variant->universal_variant.respawn_time == stock_respawn)
			variant->universal_variant.respawn_time = respawn_seconds * TICKS_PER_SECOND;
		if (variant->universal_variant.suicide_penalty == stock_suicide)
			variant->universal_variant.suicide_penalty = suicide_seconds * TICKS_PER_SECOND;
		/* (Halo 3's King of the Hill moves its hill, every 30 s: h3_gameplay_hill_move_ticks) */
		if (king)
			variant->game_engine_variant.king.moving_hill = TRUE;
		if (!h3_variant_defaults_named)
			platform_log("h3 gameplay: the stock game type as Halo 3's %s: score to win %ld, %ld s respawn, %ld s suicide penalty (%s)",
				stock[k].name, (long)variant->universal_variant.score_to_win,
				(long)(variant->universal_variant.respawn_time / TICKS_PER_SECOND),
				(long)(variant->universal_variant.suicide_penalty / TICKS_PER_SECOND),
				settings ? "the level's settings" : "the level has no settings for it");
		return;
	}
}

/* (h3_gametypes.c, a game type asked for by its name in Halo 3 mode) the stock game types are Halo 3's variants of them
from the moment they are named, not only once the game engine starts on the level: the network game's variant is what
the game list, the lobby's card and a joining machine show before the game, and it said Halo CE's Slayer to 15 for a
game played to 25. The same values as at the level's start, which leaves a variant that has them alone */
void h3_gameplay_variant_named(struct game_variant *variant)
{
	if (!variant || !halo3_mode_active())
		return;
	h3_variant_defaults_named = TRUE;
	h3_gameplay_variant_defaults(variant);
	h3_variant_defaults_named = FALSE;
}

/* (game_engine_king.c) how long a Halo 3 level's hill stays before it moves to
another, picked at random: 30 s in King of the Hill, a minute in Team King
(this engine's time) */
long h3_gameplay_hill_move_ticks(long ticks)
{
	struct h3_variant_settings const *settings;
	long seconds = 30;

	if (!h3_level_direct_loaded() || !game_engine_running() || game_engine_get_variant()->universal_variant.teams)
		return ticks;
	/* (the level's own time for its King of the Hill, where its game engine settings were read) */
	settings = h3_variants_find(_h3_variant_king, "king");
	if (settings && settings->king_hill_seconds > 0)
		seconds = settings->king_hill_seconds;
	if (game_engine_get_variant()->game_engine_variant.king.moving_hill)
		platform_log("h3 gameplay: King of the Hill at %ld: the hill stays %ld s", (long)game_time_get(), seconds);
	return seconds * TICKS_PER_SECOND;
}

/* (game_engine_ctf.c, through h2_rules.c) a dropped flag nobody touches goes
home after Halo 3's flag reset time, 30 s, on a Halo 3 level */
boolean h3_gameplay_ctf_flag_reset(long *ticks)
{
	struct h3_variant_settings const *settings;

	if (!h3_level_direct_loaded())
		return FALSE;
	/* (the level's own time for Multi Flag, where its game engine settings were read) */
	settings = h3_variants_find(_h3_variant_ctf, "multi_flag");
	*ticks = (settings && settings->ctf_flag_reset_seconds > 0 ? settings->ctf_flag_reset_seconds : 30) * TICKS_PER_SECOND;
	return TRUE;
}

/* (units.c's melee and grenade throw) on a Halo 3 level a camouflaged player's melee costs him 0.6 of his camouflage and a
grenade thrown all of it down to the least, 0.05 - as a round fired costs its weapon's own amount (game_engine_weapon_fired) -,
and it grows back as after a shot, a 120th an update. kind 0: a melee begun, 1: a grenade let go. HALO_H3_CAMO_DING=0: none */
void h3_gameplay_camo_ding(long unit_index, int kind)
{
	struct unit_datum *unit;
	char const *off = getenv("HALO_H3_CAMO_DING");

	if ((off && !atoi(off)) || !h3_level_direct_loaded() || !game_engine_running() || unit_index == NONE)
		return;
	unit = unit_get(unit_index);
	if (unit->unit.player_index == NONE || !TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) || unit->unit.active_camouflage < 0.05f)
		return;
	unit->unit.active_camouflage = MAX(0.05f, unit->unit.active_camouflage - (kind ? 1.0f : 0.6f));
	unit->unit.cause_for_camo_regrowth = cause_for_camo_regrowth_default;
	if (getenv("HALO_H3_SPEC_LOG"))
		platform_log("h3 gameplay: %ld: camouflage after a %s: %.3f", (long)game_time_get(), kind ? "grenade" : "melee", unit->unit.active_camouflage);
}


/* (players.c's powerup pick-up) on a Halo 3 level the blue powerup's camouflage lasts 900 updates (30 s) from the pick-up, then
fades out in 120 as this engine's does; the engine's own powerup lasted its tag's time. HALO_H3_CAMO_DING=0: the tag's */
short h3_gameplay_powerup_ticks(short powerup_type, short ticks)
{
	char const *off = HALO_ENV_TICK("HALO_H3_CAMO_DING");

	if ((off && !atoi(off)) || !h3_level_direct_loaded() || powerup_type != _equipment_powerup_active_camouflage || ticks <= 0)
		return ticks;
	if (HALO_ENV_TICK("HALO_H3_SPEC_LOG"))
		platform_log("h3 gameplay: %ld: camouflage for %d updates (the powerup's own %d)", (long)game_time_get(), 30 * TICKS_PER_SECOND, (int)ticks);
	return 30 * TICKS_PER_SECOND;
}

/* (game_statistics.c, a kill being counted) whether a player's death that nobody is credited with is his own - a suicide.
On a Halo 3 level, as in Halo 3: a player who falls out of the level, into a kill volume or below the world, is killed by
damage of his own. Slayer takes a point from him (0 to -1), as it does when his own grenade kills him, and he waits the
suicide penalty. A blast that nobody owns stays nobody's: the score does not change. A death an enemy's recent damage is
credited with stays that enemy's kill. HALO_H3_FALL_SUICIDE=0: nobody's, as before */
boolean h3_gameplay_death_is_own(long dead_unit_index)
{
	char const *off = getenv("HALO_H3_FALL_SUICIDE");
	struct object_datum *unit;

	if ((off && !atoi(off)) || !h3_level_direct_loaded() || !(unit = object_try_and_get(dead_unit_index)))
		return FALSE;
	return TEST_FLAG(unit->object.damage_flags, _object_die_act_of_god_bit) ||
		TEST_FLAG(unit->object.damage_flags, _object_die_act_of_god_silent_bit);
}

/* (game_engine.c's player_killed) whether a death that was not a kill by another player adds the game type's suicide penalty.
On a Halo 3 level, as in Halo 3 (Slayer, 5 s respawn and a 10 s penalty): a player killed by a blast that nobody owns waits
the plain respawn time (5 s); one who killed himself, or who fell to his death or into a kill volume (the level's own
death), waits the penalty on top (15 s). HALO_H3_DEATH_PENALTY=0: every such death penalized, as before */
boolean h3_gameplay_death_penalized(long killing_player_index, long dead_player_index)
{
	char const *off = getenv("HALO_H3_DEATH_PENALTY");
	struct player_datum *player;
	struct object_datum *unit;

	if ((off && !atoi(off)) || !h3_level_direct_loaded() || killing_player_index != NONE || dead_player_index == NONE)
		return TRUE;
	player = player_get(dead_player_index);
	unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
	/* (a fall, a kill volume, the world's floor: the engine's act of god) */
	return !unit || TEST_FLAG(unit->object.damage_flags, _object_die_act_of_god_bit) ||
		TEST_FLAG(unit->object.damage_flags, _object_die_act_of_god_silent_bit) ||
		TEST_FLAG(unit->object.damage_flags, _object_die_act_of_god_no_statistics_bit);
}

#else

boolean h3_gameplay_neutral_start(struct player_starting_location const *location)
{
	(void)location;
	return FALSE;
}

boolean h3_gameplay_score_in_seconds(void)
{
	return FALSE;
}

void h3_gameplay_variant_defaults(struct game_variant *variant)
{
	(void)variant;
}

void h3_gameplay_variant_named(struct game_variant *variant)
{
	(void)variant;
}

boolean h3_gameplay_ctf_flag_reset(long *ticks)
{
	(void)ticks;
	return FALSE;
}

long h3_gameplay_hill_move_ticks(long ticks)
{
	return ticks;
}

real h3_gameplay_neutral_start_rating(struct player_starting_location const *location, long team_index)
{
	(void)location;
	(void)team_index;
	return 0.0f;
}

void h3_gameplay_update(void)
{
}

void h3_gameplay_h2_tick(void)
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

void h3_gameplay_item_spawned(long item_index)
{
	(void)item_index;
}

int h3_gameplay_powerup_spawn_due(long equipment_index, long collection_index, long period)
{
	(void)equipment_index;
	(void)collection_index;
	(void)period;
	return -1;
}

void h3_gameplay_powerup_spawned(long equipment_index, long item_index)
{
	(void)equipment_index;
	(void)item_index;
}

boolean h3_gameplay_item_unheld_spawn(long item_index)
{
	(void)item_index;
	return FALSE;
}

void const *h3_gameplay_shield_hands(long unit_index, real const **colours, real const **values)
{
	(void)unit_index;
	(void)colours;
	(void)values;
	return NULL;
}

boolean h3_gameplay_shield_look(void const *shader, real vitality, long ticks_since_hit, real const *functions, real colour[3], real values[4])
{
	(void)shader;
	(void)vitality;
	(void)ticks_since_hit;
	(void)functions;
	(void)colour;
	(void)values;
	return FALSE;
}

boolean h3_gameplay_powerup_take(long player_index, long unit_index, long definition_index)
{
	(void)player_index;
	(void)unit_index;
	(void)definition_index;
	return FALSE;
}

real h3_gameplay_powerup_speed(long player_index, long unit_index)
{
	(void)player_index;
	(void)unit_index;
	return 1.0f;
}

void h3_gameplay_item_reached(long unit_index, long item_index)
{
	(void)unit_index;
	(void)item_index;
}

boolean h3_gameplay_powerup_reach_rules(long item_index)
{
	(void)item_index;
	return FALSE;
}

long h3_gameplay_powerup_in_reach(long unit_index, short n)
{
	(void)unit_index;
	(void)n;
	return NONE;
}

boolean h3_gameplay_death_is_own(long dead_unit_index)
{
	(void)dead_unit_index;
	return FALSE;
}

boolean h3_gameplay_seat_speed_rules(void)
{
	return FALSE;
}

/* (test_virtual_pad.c links without the desktop branch too) */
long test_virtual_pad_game_tick(void)
{
	return -1;
}


#endif
