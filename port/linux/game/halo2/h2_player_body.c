/*
H2_PLAYER_BODY.C

port: a Halo 2 level's players as bodies in the physics world, for measuring.
Off unless HALO_H2_PLAYER_BODY is set: nothing is made and nothing changes.

Halo 2 keeps a living player as a moving body, a pill, in the same world as
the level and the props, and takes the body's speed after each step as the
player's. This engine moves players with its own sweep. Before the two can
be swapped the Xbox game's answer to an overlap has to be measured (the
physics module's Docs/BEHAVIOR-H2.md, section 4), so this is the groundwork:
each living player gets a pill of the biped's own radius and height (the
crouch between the two heights), beside the game's player and never moving
it. Each tick the pill is put where the game has the player, with the
player's speed, the world steps, and what the level did to it is read back:
how deep it was in the level, the normals it was given, how far it was
pushed and what speed that left. The level's polygons each have their own
vertices, so the seams between them are real edges to the pill.

HALO_H2_PLAYER_BODY=1 the pill feels the seams; 2 they are removed for it as
for the props (to compare). HALO_H2_PLAYER_BODY_LOG=1 a line a tick the
level touched the pill other than a floor it stands on, 2 every tick; a
summary every ten seconds either way.
*/

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "game/game.h"
#include "game/players.h"
#include "tag_files/tag_groups.h"
#include "h2_physics_jolt.h"
#include "h2_player_body.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

#ifdef HALO_JOLT

boolean ragdolls_props_jolt_world(void);
void ragdolls_props_jolt_step(void);

/* ---------- constants */

#define METRES 3.048f
/* (the pill's mass: nothing it meets moves) */
#define PILL_MASS 125.f
/* two normals this far apart (1 - their dot) are two surfaces */
#define TWO_NORMALS 0.02f
#define SUMMARY_TICKS 300

/* ---------- structures */

struct player_body
{
	long unit_index;
	int body;
	real radius, height;
	/* (before the step, world units and world units a second) */
	real_point3d centre;
	real_vector3d velocity;
	boolean airborne;
	real crouch;
};

/* ---------- globals */

static struct
{
	int mode, log;
	unsigned int generation;
	struct player_body bodies[H2_PHYSICS_JOLT_PLAYER_SLOTS];
	/* (since the last summary) */
	long ticks, touched, seams, pushed;
	real deepest, fastest;
} player_bodies = { -1, 0 };

/* ---------- private code */

static int player_bodies_mode(
	void)
{
	if (player_bodies.mode < 0)
	{
		char const *setting = getenv("HALO_H2_PLAYER_BODY"), *log = getenv("HALO_H2_PLAYER_BODY_LOG");
		short slot;

		player_bodies.mode = setting ? atoi(setting) : 0;
		player_bodies.log = log ? atoi(log) : 0;
		for (slot = 0; slot < H2_PHYSICS_JOLT_PLAYER_SLOTS; slot++)
		{
			player_bodies.bodies[slot].unit_index = NONE;
			player_bodies.bodies[slot].body = -1;
		}
	}
	return player_bodies.mode;
}

static void player_body_let_go(
	struct player_body *pill)
{
	if (pill->body >= 0)
		h2_physics_jolt_remove_body(pill->body);
	pill->body = -1;
	pill->unit_index = NONE;
}

/* ---------- public code */

void h2_player_bodies_before_step(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	short slot = 0, k;

	if (player_bodies_mode() <= 0 || !ragdolls_props_jolt_world())
		return;
	/* (a new world: the old one's bodies went with it) */
	if (player_bodies.generation != h2_physics_jolt_generation())
	{
		player_bodies.generation = h2_physics_jolt_generation();
		for (k = 0; k < H2_PHYSICS_JOLT_PLAYER_SLOTS; k++)
		{
			player_bodies.bodies[k].body = -1;
			player_bodies.bodies[k].unit_index = NONE;
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && slot < H2_PHYSICS_JOLT_PLAYER_SLOTS)
	{
		struct player_body *pill = &player_bodies.bodies[slot++];
		struct biped_datum *biped = player->unit_index != NONE ? biped_try_and_get(player->unit_index) : NULL;
		struct biped_definition const *definition;
		real radius, height;
		float centre[3], velocity[3], still[3] = { 0.f, 0.f, 0.f }, upright[4] = { 0.f, 0.f, 0.f, 1.f };

		/* (a living player on foot) */
		if (!biped || biped->object.parent_object_index != NONE || TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
		{
			player_body_let_go(pill);
			continue;
		}
		definition = biped_definition_get(biped->definition_index);
		radius = definition->biped.collision_radius;
		height = definition->biped.collision_height_standing + (definition->biped.collision_height_crouching -
			definition->biped.collision_height_standing) * PIN(biped->biped.crouch, 0.f, 1.f);
		if (radius <= 0.f || height < 2.f * radius)
			height = 2.f * radius;
		if (radius <= 0.f)
		{
			player_body_let_go(pill);
			continue;
		}
		pill->centre.x = biped->object.position.x;
		pill->centre.y = biped->object.position.y;
		pill->centre.z = biped->object.position.z + 0.5f * height;
		pill->velocity.i = biped->object.translational_velocity.i * TICKS_PER_SECOND;
		pill->velocity.j = biped->object.translational_velocity.j * TICKS_PER_SECOND;
		pill->velocity.k = biped->object.translational_velocity.k * TICKS_PER_SECOND;
		pill->airborne = TEST_FLAG(biped->biped.flags, _biped_airborne_bit);
		pill->crouch = biped->biped.crouch;
		centre[0] = pill->centre.x * METRES;
		centre[1] = pill->centre.y * METRES;
		centre[2] = pill->centre.z * METRES;
		velocity[0] = pill->velocity.i * METRES;
		velocity[1] = pill->velocity.j * METRES;
		velocity[2] = pill->velocity.k * METRES;
		/* (another player's, or the crouch changed its height: the body is
		taken out and made again, as Halo 2 does) */
		if (pill->body >= 0 && (pill->unit_index != player->unit_index || fabsf(pill->height - height) > 1e-4f ||
			fabsf(pill->radius - radius) > 1e-4f))
		{
			player_body_let_go(pill);
		}
		if (pill->body < 0)
		{
			pill->body = h2_physics_jolt_add_player_body(slot - 1, radius * METRES, (0.5f * height - radius) * METRES, PILL_MASS,
				centre, player_bodies.mode == 1);
			pill->unit_index = pill->body >= 0 ? player->unit_index : NONE;
			pill->radius = radius;
			pill->height = height;
			if (pill->body >= 0 && player_bodies.log)
			{
				platform_log("h2 player body: slot %d unit %08lx: a pill of radius %.3f, %.3f tall%s", slot - 1,
					(unsigned long)player->unit_index, (double)radius, (double)height,
					player_bodies.mode == 1 ? ", the level's seams real to it" : ", the level's seams removed for it");
			}
		}
		if (pill->body < 0)
			continue;
		h2_physics_jolt_set_transform(pill->body, centre, upright, 1);
		h2_physics_jolt_set_velocity(pill->body, velocity, still);
		/* (the last step's, were it never read) */
		{
			struct h2_physics_jolt_player_contacts stale;

			h2_physics_jolt_take_player_contacts(slot - 1, &stale);
		}
	}
	for (; slot < H2_PHYSICS_JOLT_PLAYER_SLOTS; slot++)
		player_body_let_go(&player_bodies.bodies[slot]);
}

void h2_player_bodies_after_step(
	void)
{
	short slot;

	if (player_bodies_mode() <= 0 || !ragdolls_props_jolt_world())
		return;
	for (slot = 0; slot < H2_PHYSICS_JOLT_PLAYER_SLOTS; slot++)
	{
		struct player_body const *pill = &player_bodies.bodies[slot];
		struct h2_physics_jolt_player_contacts contacts;
		float position[3], rotation[4], linear[3], angular[3];
		real_vector3d pushed, speed;
		real deepest = -1.f, apart = 0.f, push, change;
		short kept, a, b, deepest_at = 0;

		if (pill->body < 0)
			continue;
		h2_physics_jolt_get_transform(pill->body, position, rotation);
		h2_physics_jolt_get_velocity(pill->body, linear, angular);
		h2_physics_jolt_take_player_contacts(slot, &contacts);
		/* (how far from where its own speed alone would have taken it, and the
		speed it was left with less the speed it had: world units, and a second) */
		pushed.i = position[0] / METRES - (pill->centre.x + pill->velocity.i / TICKS_PER_SECOND);
		pushed.j = position[1] / METRES - (pill->centre.y + pill->velocity.j / TICKS_PER_SECOND);
		pushed.k = position[2] / METRES - (pill->centre.z + pill->velocity.k / TICKS_PER_SECOND);
		speed.i = linear[0] / METRES - pill->velocity.i;
		speed.j = linear[1] / METRES - pill->velocity.j;
		speed.k = linear[2] / METRES - pill->velocity.k;
		push = sqrtf(pushed.i * pushed.i + pushed.j * pushed.j + pushed.k * pushed.k);
		change = sqrtf(speed.i * speed.i + speed.j * speed.j + speed.k * speed.k);
		kept = (short)MIN(contacts.count, H2_PHYSICS_JOLT_PLAYER_CONTACTS);
		for (a = 0; a < kept; a++)
		{
			if (contacts.depth[a] > deepest)
			{
				deepest = contacts.depth[a];
				deepest_at = a;
			}
			for (b = (short)(a + 1); b < kept; b++)
			{
				real dot = contacts.normal[a][0] * contacts.normal[b][0] + contacts.normal[a][1] * contacts.normal[b][1] +
					contacts.normal[a][2] * contacts.normal[b][2];

				apart = MAX(apart, 1.f - dot);
			}
		}
		player_bodies.ticks++;
		if (kept > 0)
		{
			player_bodies.touched++;
			player_bodies.deepest = MAX(player_bodies.deepest, deepest / METRES);
		}
		if (apart > TWO_NORMALS)
			player_bodies.seams++;
		if (push > 0.001f)
			player_bodies.pushed++;
		player_bodies.fastest = MAX(player_bodies.fastest, change);
		if (player_bodies.log >= 2 || (player_bodies.log == 1 && kept > 0 && (apart > TWO_NORMALS || push > 0.001f)))
		{
			platform_log("h2 player body: tick %ld slot %d at %.3f %.3f %.3f speed %.3f %.3f %.3f%s crouch %.2f | %d contacts, "
				"deepest %.4f, normal %.3f %.3f %.3f, normals apart %.3f | pushed %.4f %.4f %.4f, speed change %.3f %.3f %.3f",
				(long)game_time_get(), (int)slot, (double)pill->centre.x, (double)pill->centre.y,
				(double)(pill->centre.z - 0.5f * pill->height), (double)pill->velocity.i, (double)pill->velocity.j,
				(double)pill->velocity.k, pill->airborne ? " in the air" : "", (double)pill->crouch, contacts.count,
				(double)(kept > 0 ? deepest / METRES : 0.f), (double)(kept > 0 ? contacts.normal[deepest_at][0] : 0.f),
				(double)(kept > 0 ? contacts.normal[deepest_at][1] : 0.f), (double)(kept > 0 ? contacts.normal[deepest_at][2] : 0.f),
				(double)apart, (double)pushed.i, (double)pushed.j, (double)pushed.k, (double)speed.i, (double)speed.j,
				(double)speed.k);
		}
	}
	if (player_bodies.ticks >= SUMMARY_TICKS)
	{
		platform_log("h2 player body: %ld pill ticks: %ld touching the level, %ld given two normals (a seam or a corner), "
			"%ld pushed, deepest %.4f, largest speed change %.3f", player_bodies.ticks, player_bodies.touched,
			player_bodies.seams, player_bodies.pushed, (double)player_bodies.deepest, (double)player_bodies.fastest);
		player_bodies.ticks = player_bodies.touched = player_bodies.seams = player_bodies.pushed = 0;
		player_bodies.deepest = player_bodies.fastest = 0.f;
	}
}

void h2_player_bodies_tick(
	void)
{
	/* (the world steps only while something in it is awake: with pills in
	it, every tick) */
	if (player_bodies_mode() > 0 && ragdolls_props_jolt_world())
		ragdolls_props_jolt_step();
}

#else // HALO_JOLT

void h2_player_bodies_before_step(
	void)
{
}

void h2_player_bodies_after_step(
	void)
{
}

void h2_player_bodies_tick(
	void)
{
}

#endif
