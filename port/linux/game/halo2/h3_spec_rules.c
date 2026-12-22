/*
H3_SPEC_RULES.C

port: Halo 3's gameplay rules from the written Halo 3 behaviour specs
("spec h3/<file> <rule>": plain rules and numbers measured on the retail game; the spec files are not in this repository this round), one
function a rule, each citing its rule; built in the clean-room builder round
1.

On a Halo 3 level only (h3_spec_rules); HALO_H3_SPEC_RULES=0 turns every
rule here off (the level plays as before this round).

The rules here:
- damage that breaks the shield goes on to the body 1:1, at the body's own
  rate (spec h3/damage.md D-2, D-4; grenades.md X-3), except a rifle or
  pistol melee and the Banshee bomb, which stop at the shield (spec
  h3/animation-gameplay.md A-5; grenades.md X-3);
- an explosion's distance to a biped is measured to its body capsule's
  surface, from outside or inside (spec h3/grenades.md X-2c, round 3: a
  Spartan's axis 0.16-0.55 above its feet, radius 0.175);
- an explosion's damage on that distance: the high value to the inner
  radius, linear down to the low value at the outer radius, nothing beyond
  (spec h3/grenades.md section 1, X-1: this engine's own rule given the
  disc's values: damage minimum = low, both bounds = high, radii);
- six explosives add a fixed extra within 0.15 of the body's surface (the
  spike zone, spec h3/grenades.md X-4c, round 3: on a Spartan missile pod
  and Banshee bomb +75, Gauss and rocket +100, Scorpion shell +200, Hornet
  missile +50);
- a campaign landing's shield hit shrinks with the shield (spec
  h3/damage.md D-17d, round 3);
- multiplayer body regeneration: 90 ticks after the shield is full again,
  1/150 of the body a tick (spec h3/damage.md D-11); no falling damage in
  multiplayer (spec h3/damage.md D-16).
*/

#include "cseries.h"

#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

boolean halo3_mode_active(void);
boolean h3_level_direct_loaded(void);

/* (build round 4: X-4c's spike zone is being dealt: the Banshee bomb's stop at the shield off) */
static boolean sr_spike_on;
void platform_log(char const *format, ...);

static unsigned long sr_load_epoch;

void h3_spec_game_state_loaded(void)
{
	sr_load_epoch++;
}

boolean h3_spec_round9(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *v = getenv("HALO_H3_SPEC_ROUND9");

		on = v ? atoi(v) != 0 : 1;
		platform_log("h3 spec: HALO_H3_SPEC_ROUND9 %s", on ? "on" : "off (Milestone B.1's weapon rules)");
	}
	return on;
}

unsigned long h3_spec_load_epoch(void)
{
	return h3_spec_round9() ? sr_load_epoch : 0;
}

boolean h3_spec_rules(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_RULES") && !atoi(getenv("HALO_H3_SPEC_RULES"));
	return !off && halo3_mode_active() && h3_level_direct_loaded();
}

/* (build round 5, the Fable Milestone B audit's section 4) the explosion and landing corrections of build rounds 3/4 -
X-2/X-2c's capsule distance, X-4c's spike zone, D-17d's landing share - on their own switch: HALO_H3_SPEC_EXPLOSIONS=0
the engine's distance to the bounding centre, no spike, the full landing hit (the rest of the rules stay) */
boolean h3_spec_explosions(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_EXPLOSIONS") && !atoi(getenv("HALO_H3_SPEC_EXPLOSIONS"));
	return !off && h3_spec_rules();
}

boolean h3_spec_multiplayer(void)
{
	return h3_spec_rules() && game_engine_running();
}

/* ---------- damage kinds, by the made damage effect's name */

/* (h3_weapons.c names a weapon's made effects "h2\weapons\h3_<weapon> <part>") */
static boolean sr_named(long definition_index, char const *part)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	return name && strstr(name, part) != NULL;
}

/* spec h3/animation-gameplay.md A-5: a rifle-class (AR, BR, SMG, sniper,
shotgun, spike rifle ...) or pistol-class (magnum, plasma pistol, needler)
melee takes the whole shield and nothing more; the heavy ones (Spartan
laser, rocket launcher, gravity hammer) and the sword spill */
boolean h3_spec_damage_stops_at_shield(long definition_index)
{
	char const *name;
	size_t length;

	if (definition_index == NONE || !h3_spec_rules())
		return FALSE;
	name = tag_get_name(definition_index);
	if (!name)
		return FALSE;
	/* spec h3/grenades.md X-3: the Banshee bomb, no spill-over outside the body (X-4c: its spike zone kills) */
	if (strstr(name, "banshee") && strstr(name, "bomb"))
		return !sr_spike_on;
	length = strlen(name);
	if (strncmp(name, "h2\\weapons\\h3_", 14) || length < 6 || strcmp(name + length - 6, " melee"))
		return FALSE;
	return !strstr(name, "rocket_launcher") && !strstr(name, "spartan_laser") && !strstr(name, "gravity_hammer") &&
		!strstr(name, "energy_blade") && !strstr(name, "missile_pod") && !strstr(name, "brute_shot");
}

/* ---------- explosions */

/* spec h3/grenades.md X-2 (round 2, replacing round 1's point 0.22 behind):
an explosion's distance is to the surface of an upright capsule centred on
the biped's origin - (distance to the nearest point of its axis) - radius,
0 inside; facing does not matter. Spartan standing: radius 0.222, axis 0.235
.. 0.520 above the feet; crouched 0.214, 0.210 .. 0.295; Brute 0.245, 0.2
(the spec's "use 0.2") .. 0.52; Grunt 0.19, 0.00 .. 0.38. Other objects and
other bipeds: their bounding centre, as before (radius 0). Returns the
radius; point = the axis's nearest point to the epicenter. */
/* (build round 4: spec h3/grenades.md X-2c replaces X-2's sizes - those are the shape the hit point is reported on, not
the one the damage uses: Spartan standing radius 0.175, axis 0.16 .. 0.55; crouched 0.176, 0.175 .. 0.325; Brute 0.220,
0.22 .. 0.53; Grunt 0.148, "at or below 0.10" .. 0.40 (0.10 taken). And the distance from inside is to the surface too,
not 0: damage.c takes |axis distance - radius|) */
struct sr_capsule { char const *name; real radius, bottom, top; };
static struct sr_capsule const sr_capsules[] =
{
	{ "cyborg", 0.175f, 0.16f, 0.55f },
	/* (the multiplayer Elite, by 55 blasts around him standing and 22 crouched: the Spartan's shape, to 0.01) */
	{ "mp_elite", 0.175f, 0.16f, 0.55f },
	{ "brute", 0.220f, 0.22f, 0.53f },
	{ "grunt", 0.148f, 0.10f, 0.40f },
};
static struct sr_capsule const sr_capsule_crouched = { "cyborg", 0.176f, 0.175f, 0.325f };

real h3_spec_explosion_capsule(long object_index, real_point3d const *epicenter, real_point3d *point)
{
	struct object_datum *object = object_get(object_index);
	char const *name;
	struct sr_capsule const *c = NULL;
	long k;
	real z;

	*point = object->object.bounding_sphere_center;
	if (!h3_spec_explosions() || object->object.type != _object_type_biped || object->object.parent_object_index != NONE ||
		!(name = tag_get_name(object->definition_index)))
	{
		return 0.0f;
	}
	for (k = 0; k < (long)NUMBEROF(sr_capsules) && !c; k++)
	{
		if (strstr(name, sr_capsules[k].name))
			c = &sr_capsules[k];
	}
	if (!c)
		return 0.0f;
	if ((c == &sr_capsules[0] || c == &sr_capsules[1]) && ((struct biped_datum *)object)->biped.crouch > 0.5f)
		c = &sr_capsule_crouched;
	z = PIN(epicenter->z, object->object.position.z + c->bottom, object->object.position.z + c->top);
	point->x = object->object.position.x;
	point->y = object->object.position.y;
	point->z = z;
	return c->radius;
}

/* spec h3/grenades.md X-4c (build round 4, replacing X-4's "inside the body kills"): a "direct hit" is the spike zone -
the blast centre within 0.15 wu of the body's surface, from either side (a blast at the body's centre, 0.17 from the
surface, gets none). Six explosives add a fixed extra there; on a Spartan (the only body it was measured on): missile
pod +75 (of 52.5), Banshee bomb +75 (of 70), Gauss +100 (of 20), rocket +100 (of 120), Scorpion shell +200 (of 140),
Hornet missile +50 (of 30: 80, not a kill). Given as the blast's multiplier on the high value (every one of the six is
inside its inner radius there). The rest have no spike. Returns 1 when none */
#define SR_SPIKE_RADIUS 0.15f


static real sr_spike_scale(long definition_index, real distance)
{
	static struct { char const *part, *also; float high, extra; } const spikes[] =
	{
		{ "missile_pod", NULL, 52.5f, 75.0f }, { "banshee", "bomb", 70.0f, 75.0f }, { "gauss", NULL, 20.0f, 100.0f },
		{ "hornet", NULL, 30.0f, 50.0f }, { "scorpion", NULL, 140.0f, 200.0f }, { "tank_shell", NULL, 140.0f, 200.0f },
		{ "rocket", NULL, 120.0f, 100.0f },
	};
	char const *name;
	long k;

	if (distance > SR_SPIKE_RADIUS || definition_index == NONE || !h3_spec_explosions() || !(name = tag_get_name(definition_index)))
		return 1.0f;
	for (k = 0; k < (long)NUMBEROF(spikes); k++)
	{
		if (strstr(name, spikes[k].part) && (!spikes[k].also || strstr(name, spikes[k].also)))
			return 1.0f + spikes[k].extra / spikes[k].high;
	}
	return 1.0f;
}

/* (damage.c) the multiplier for one object's share of a blast at DISTANCE from its surface - the combined build's F6
kept: only a Spartan biped (masterchief / spartan / the MP cyborg in its tag's name); others as the blast. While it is
not 1, the Banshee bomb's "stops at the shield" is off (X-4c: its spike kills). HALO_H3_INSIDE_KILL_ALL=1: anyone */
real h3_spec_explosion_spike_object(long object_index, long definition_index, real distance)
{
	struct object_datum *object;
	char const *name;
	real scale = sr_spike_scale(definition_index, distance);

	sr_spike_on = FALSE;
	if (scale == 1.0f)
		return 1.0f;
	if (!(getenv("HALO_H3_INSIDE_KILL_ALL") && atoi(getenv("HALO_H3_INSIDE_KILL_ALL"))))
	{
		if (object_index == NONE || !(object = object_try_and_get(object_index)) || object->object.type != _object_type_biped)
			return 1.0f;
		name = tag_get_name(object->definition_index);
		if (!name || !(strstr(name, "masterchief") || strstr(name, "spartan") || strstr(name, "cyborg")))
			return 1.0f;
	}
	sr_spike_on = TRUE;
	if (getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG")))
		platform_log("h3 spec: explosion %s on %lx at %.3f from the surface: the spike zone, x%.3f", tag_get_name(definition_index),
			(unsigned long)object_index, distance, scale);
	return scale;
}

void h3_spec_explosion_spike_done(void)
{
	sr_spike_on = FALSE;
}

/* ---------- oddball: the ball carrier's speed */

/* (game_engine_oddball.c, the stock game type's slowed carrier) Halo 3's
Oddball variants give the player with the ball 90 % of the running speed
(its "oddball carrier" traits); this engine's stock Oddball is Halo CE's,
75 %. On a Halo 3 level the carrier runs at Halo 3's. A game type that sets
the carrier's speed to normal or faster keeps its own.
HALO_H3_ODDBALL_CARRIER_SPEED=0: as Halo CE */
real h3_spec_oddball_carrier_speed(real speed)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_ODDBALL_CARRIER_SPEED") && !atoi(getenv("HALO_H3_ODDBALL_CARRIER_SPEED"));
	return !off && h3_spec_multiplayer() ? 0.9f : speed;
}

/* (game_engine_oddball.c) a time of the oddball game: Halo 3's on a Halo 3
level - the ball appears 3 s into the game (Halo CE: 15) and one nobody
holds goes back to its place after 30 s (Halo CE: 40), as Halo 3's Oddball
variants have them. HALO_H3_ODDBALL_TIMES=0: Halo CE's */
long h3_spec_oddball_ticks(long ticks, long halo3_seconds)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_ODDBALL_TIMES") && !atoi(getenv("HALO_H3_ODDBALL_TIMES"));
	return !off && h3_spec_rules() ? halo3_seconds * TICKS_PER_SECOND : ticks;
}

/* ---------- the carrier's seats */

/* (units.c, a unit asking for a seat) Halo 3's carrier traits - the ball's,
the flag's and the bomb's alike - have "vehicle usage: passenger only": on a
Halo 3 multiplayer level a player with the game's ball, flag or bomb in hand
takes no driver's seat and no gunner's. He may ride as a passenger.
HALO_H3_CARRIER_SEATS=0: any seat, as Halo CE */
boolean h3_spec_carrier_refuses_seat(long unit_index, long target_unit_index, short seat_index)
{
	extern boolean weapon_is_flag(long weapon_index);
	static int off = -1;
	struct unit_datum *unit;
	long weapon_index;

	if (off < 0)
		off = getenv("HALO_H3_CARRIER_SEATS") && !atoi(getenv("HALO_H3_CARRIER_SEATS"));
	if (off || !h3_spec_multiplayer() || !(unit = unit_try_and_get(unit_index)) || unit->unit.player_index == NONE ||
		!VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT) ||
		(weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index]) == NONE || !object_try_and_get(weapon_index) ||
		!weapon_is_flag(weapon_index))
	{
		return FALSE;
	}
	return unit_seat_is_driver(target_unit_index, seat_index) || unit_seat_is_gunner(target_unit_index, seat_index);
}

/* ---------- falls */

/* spec h3/damage.md D-16: multiplayer (Slayer defaults) takes no falling
damage (landings up to 11.4 wu/s did nothing) */
boolean h3_spec_no_falling_damage(void)
{
	return h3_spec_multiplayer();
}

/* (tests: HALO_H3_SPEC_LOG=1) an explosion's distance to an object, as measured */
void h3_spec_log_explosion(long object_index, long definition_index, real distance, real scale)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	if (log)
	{
		struct object_datum *object = object_get(object_index);

		platform_log("h3 spec: explosion %s on %lx: distance %.3f scale %.3f (forward %.2f %.2f, pos %.3f %.3f %.3f, centre %.3f %.3f %.3f)",
			tag_get_name(definition_index), (unsigned long)object_index, distance, scale, object->object.forward.i, object->object.forward.j,
			object->object.position.x, object->object.position.y, object->object.position.z, object->object.bounding_sphere_center.x,
			object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z);
	}
}

/* ---------- king of the hill: a contested hill in Team King */

/* (game_engine_king.c) Halo 3's Team King scores by its "uncontested hill
bonus" alone, a point a second for the one team in the hill: with players of
both teams in it nobody's time runs. This engine's King is Halo CE's, where
every team in the hill is paid. On a Halo 3 level a team game's hill counts
for nobody while two teams stand in it. Free for all (Crazy King: a point a
second for everyone inside) is left as it is.
HALO_H3_TEAM_KING_UNCONTESTED=0: as Halo CE */
boolean h3_spec_king_uncontested(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_TEAM_KING_UNCONTESTED") && !atoi(getenv("HALO_H3_TEAM_KING_UNCONTESTED"));
	return !off && h3_spec_multiplayer() && game_engine_get_variant()->universal_variant.teams;
}

/* (tests: HALO_H3_SPEC_LOG=1) a player in a hill two sides stand in, once a second */
void h3_spec_king_contested(long player_index)
{
	long game_time_get(void);

	if ((long)game_time_get() % TICKS_PER_SECOND == 0 && getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG")))
		platform_log("h3 spec king %ld: the hill is contested: no time for player %ld", (long)game_time_get(),
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));
}

/* ---------- grenade fuses */

#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "game/game.h"
#include "game/cheats.h"
#include "units/biped_definitions.h"
#include "items/projectiles.h"
#include "items/weapons.h"
#include "items/projectile_definitions.h"
#include "memory/data.h"

extern struct game_globals *global_game_globals;

/* (projectiles.c's own flag bits) */
#define SR_PROJECTILE_COLLIDED_ONCE_BIT 2
#define SR_PROJECTILE_ATTACHED_BIT 3
#define SR_PROJECTILE_COUNTING_DOWN_BIT 5

/* spec h3/grenades.md X-8: a frag detonates 14 ticks after it first touches
anything, however long it flew; X-9: a plasma grenade 27 ticks after it
sticks to a unit, 31 after it first touches the ground (1 sample); the
spike grenade (X-10, 19-23 ticks after sticking) keeps its own timer (0.65
s, 20 ticks) */
#define SR_FRAG_FUSE 14
#define SR_PLASMA_UNIT_FUSE 27
#define SR_PLASMA_GROUND_FUSE 31
#define SR_MAXIMUM_GRENADES 64

static struct
{
	long object[SR_MAXIMUM_GRENADES];
	long contact_tick[SR_MAXIMUM_GRENADES];
	long detonate_tick[SR_MAXIMUM_GRENADES];
	short kind[SR_MAXIMUM_GRENADES];
} sr_nades;

static short sr_grenade_kind(long definition_index)
{
	struct game_globals *globals = global_game_globals;
	long k;

	if (!globals)
		return NONE;
	/* (build round 7: the third, the spike grenade, for spec h3/physics.md P-23's rest rule only) */
	for (k = 0; k < globals->grenades.count && k < 3; k++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);

		if (grenade && grenade->projectile.index == definition_index)
			return (short)k;
	}
	return NONE;
}

static int sr_fuse_log = -1;

/* spec h3/grenades.md X-7: a thrown grenade falls under 3.64 wu/s per
second (vertical speed -0.18 -> -4.43 over 35 ticks); written into each
grenade kind's projectile once a level (its own scale times this engine's
gravity was 0.9 x 4.17 = 3.75) */
#define SR_GRENADE_GRAVITY 3.64f

real h3_phys_grenade_gravity(real fallback);
boolean h3_phys_grenade_at_rest(long projectile_index, short kind, long *detonate_tick);
void h3_phys_grenade_contact(long projectile_index, boolean attached);

static void sr_grenade_gravity(void)
{
	extern unsigned long halo_map_generation;
	extern real global_gravity;
	static unsigned long done = ~0UL;
	struct game_globals *globals = global_game_globals;
	long k;

	if (done == halo_map_generation || !globals || global_gravity <= 0.0f)
		return;
	done = halo_map_generation;
	for (k = 0; k < globals->grenades.count && k < 4; k++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);
		struct projectile_definition *definition;

		if (!grenade || grenade->projectile.index == NONE)
			continue;
		definition = (struct projectile_definition *)tag_get('proj', grenade->projectile.index);
		/* (build round 7: spec h3/physics.md P-20's 3.754, h3_spec_physics.c) */
		definition->projectile.air_gravity_scale = h3_phys_grenade_gravity(SR_GRENADE_GRAVITY) / (TICKS_PER_SECOND * TICKS_PER_SECOND) / global_gravity;
		if (sr_fuse_log)
			platform_log("h3 spec: grenade %ld (%s) gravity scale %.4f", k, tag_get_name(grenade->projectile.index),
				definition->projectile.air_gravity_scale);
	}
}

void h3_spec_grenades_update(void)
{
	struct object_iterator iterator;
	struct projectile_datum *projectile;
	long tick = (long)game_time_get(), i;
	boolean seen[SR_MAXIMUM_GRENADES];

	if (!h3_spec_rules())
		return;
	if (sr_fuse_log < 0)
		sr_fuse_log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	sr_grenade_gravity();
	/* (review B5: a revert - time going back - or a new level forgets the
	fuses; a grenade restored by a checkpoint counts from its next contact) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL, epoch = 0;
		static long last_tick = -1;

		/* (build round 9: and any game state load, h3_spec_load_epoch) */
		if (generation != halo_map_generation || tick < last_tick || epoch != h3_spec_load_epoch())
			memset(&sr_nades, 0, sizeof(sr_nades));
		generation = halo_map_generation;
		epoch = h3_spec_load_epoch();
		last_tick = tick;
	}
	for (i = 0; i < SR_MAXIMUM_GRENADES; i++)
		seen[i] = FALSE;
	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((projectile = (struct projectile_datum *)object_iterator_next(&iterator)) != NULL)
	{
		short kind = sr_grenade_kind(projectile->definition_index);
		long slot = NONE, free_slot = NONE;
		boolean attached, collided;

		if (kind == NONE)
			continue;
		for (i = 0; i < SR_MAXIMUM_GRENADES && slot == NONE; i++)
		{
			if (sr_nades.object[i] == iterator.index)
				slot = i;
			else if (free_slot == NONE && sr_nades.object[i] == 0)
				free_slot = i;
		}
		if (slot == NONE)
		{
			if (free_slot == NONE)
				continue;
			slot = free_slot;
			sr_nades.object[slot] = iterator.index;
			sr_nades.contact_tick[slot] = NONE;
			sr_nades.detonate_tick[slot] = NONE;
			sr_nades.kind[slot] = kind;
		}
		seen[slot] = TRUE;
		attached = TEST_FLAG(projectile->projectile.flags, SR_PROJECTILE_ATTACHED_BIT);
		collided = TEST_FLAG(projectile->projectile.flags, SR_PROJECTILE_COLLIDED_ONCE_BIT);
		/* (build round 7, spec h3/physics.md P-23: contacts keep 35-50 % along the surface - h3_spec_physics.c) */
		if (kind == 0 || kind == 1)
			h3_phys_grenade_contact(iterator.index, attached);
		/* (build round 7, spec h3/physics.md P-23: the plasma grenade on the ground and the spike grenade count from
		rest, 27 / 20 updates - h3_spec_physics.c; a plasma stuck to a unit keeps X-9's 27 from the stick) */
		if ((kind == 2 || (kind == 1 && !(attached && projectile->object.parent_object_index != NONE &&
			object_try_and_get(projectile->object.parent_object_index) &&
			TEST_FLAG(_object_mask_unit, object_get(projectile->object.parent_object_index)->object.type)))) &&
			collided && h3_phys_grenade_at_rest(iterator.index, kind, &sr_nades.detonate_tick[slot]))
		{
			if (sr_nades.contact_tick[slot] == NONE)
				sr_nades.contact_tick[slot] = tick;
			/* (physics round 8, the Fable h3-build7 audit's L-1: P-23's grenades are at rest 1-12 updates after their
			first contact - one still moving then, on a moving floor or a slope, counts from there) */
			if (sr_nades.detonate_tick[slot] == NONE && tick - sr_nades.contact_tick[slot] >= 12)
			{
				sr_nades.detonate_tick[slot] = tick - 1 + (kind == 1 ? 27 : 20);
				if (sr_fuse_log)
					platform_log("h3 spec: grenade %lx kind %d not at rest 12 updates after its first contact: detonates at %ld",
						(unsigned long)iterator.index, (int)kind, sr_nades.detonate_tick[slot]);
			}
			if (sr_nades.detonate_tick[slot] == NONE)
			{
				/* (its own timer held back until it rests) */
				projectile->projectile.detonation_timer = 0.0f;
				continue;
			}
		}
		else if (kind == 2)
			continue;
		/* (held in the thrower's hand: its parent is the thrower, not yet thrown) */
		if (sr_nades.contact_tick[slot] == NONE && (collided || (attached && projectile->object.parent_object_index != NONE)))
		{
			struct object_datum *parent = projectile->object.parent_object_index != NONE ?
				object_try_and_get(projectile->object.parent_object_index) : NULL;
			boolean on_unit = attached && parent && TEST_FLAG(_object_mask_unit, parent->object.type);

			sr_nades.contact_tick[slot] = tick;
			/* (this runs after the tick's projectile updates: the timer filled
			on tick D-1 detonates it in its update on tick D) */
			sr_nades.detonate_tick[slot] = tick - 1 + (kind == 0 ? SR_FRAG_FUSE : on_unit ? SR_PLASMA_UNIT_FUSE : SR_PLASMA_GROUND_FUSE);
			if (sr_fuse_log)
				platform_log("h3 spec: grenade %lx kind %d first contact at %ld (%s): detonates at %ld", (unsigned long)iterator.index,
					(int)kind, tick, on_unit ? "stuck to a unit" : attached ? "stuck" : "touched", sr_nades.detonate_tick[slot]);
		}
		if (sr_nades.detonate_tick[slot] == NONE)
			continue;
		if (tick >= sr_nades.detonate_tick[slot])
		{
			/* (its own timer full and armed: it detonates in its own update) */
			projectile->projectile.detonation_timer = 1.0f;
			projectile->projectile.arming_time = 1.0f;
			SET_FLAG(projectile->projectile.flags, SR_PROJECTILE_COUNTING_DOWN_BIT, TRUE);
		}
		else
		{
			/* (its own timer held back until then) */
			projectile->projectile.detonation_timer = 0.0f;
		}
	}
	for (i = 0; i < SR_MAXIMUM_GRENADES; i++)
	{
		if (!seen[i] && sr_nades.object[i] != 0)
		{
			if (sr_fuse_log && sr_nades.contact_tick[i] != NONE)
				platform_log("h3 spec: grenade %lx gone at %ld (%ld after its first contact)", (unsigned long)sr_nades.object[i], tick,
					tick - sr_nades.contact_tick[i]);
			sr_nades.object[i] = 0;
		}
	}
}

/* ---------- seats: the button held */

/* (player_control.c, a local player's action button as its control is made:
the updates it has been down, 0 none) Halo 3 takes a seat - an empty one, or
a rider's it boards - once the button has been held: the original asks for
the seat 13 to 14 updates after the button goes down and has the player in
it an update later, and a button let go before that takes no seat (held 14
updates: none; 15: seated). Halo CE takes the seat at the press. On a Halo 3
level, while a seat is what the button would take, the control carries no
action until the button's 14th update down; the press itself reloads, as a
press away from a vehicle does, unless the key only acts. Made where the
control is made, so every machine sees the player's action when the seat is
taken, and a bot, whose press is one update long, takes its seat at once.
Measured here: the player is in the seat 14 updates after the button goes
down; a button held 13 updates takes none, one held 14 does (the original's
first is 15).
HALO_H3_SEAT_HOLD=0: at the press, as Halo CE */
enum
{
	H3_SEAT_HOLD_TICKS = 14,
};

void h3_spec_seat_hold(long unit_index, long held_ticks, boolean action_only, unsigned long *unit_control_flags)
{
	static int off = -1;
	struct unit_datum *unit;
	struct player_datum *player;

	if (off < 0)
		off = getenv("HALO_H3_SEAT_HOLD") && !atoi(getenv("HALO_H3_SEAT_HOLD"));
	if (off || held_ticks <= 0 || held_ticks >= H3_SEAT_HOLD_TICKS || !h3_spec_rules() || unit_index == NONE ||
		!(unit = unit_try_and_get(unit_index)) || unit->object.parent_object_index != NONE || unit->unit.player_index == NONE ||
		!(player = player_try_and_get(unit->unit.player_index)) ||
		(player->action_result != _player_action_result_enter_vehicle && player->action_result != _player_action_result_evict_from_vehicle))
	{
		return;
	}
	SET_FLAG(*unit_control_flags, _unit_control_action_bit, FALSE);
	if (held_ticks == 1 && !action_only)
		SET_FLAG(*unit_control_flags, _unit_control_weapon_reload_bit, TRUE);
}

/* ---------- semi-automatic and burst weapons: the fastest a shot follows
the last (spec h3/weapons.md section 1, W-2, W-3: the player tapping as
fast as the game takes it; automatic weapons keep their own rate) */

static struct sr_weapon_interval
{
	char const *name;
	short ticks;
	short burst;
} const sr_weapon_intervals[] =
{
	{ "h3_battle_rifle", 15, 3 },   /* W-3 (round 2): a pull in update U fires U, U+2, U+4; a single pull is ignored (not stored) to U+14, accepted from U+15 */
	{ "h3_magnum", 14, 1 },
	{ "h3_sniper_rifle", 24, 1 },
	{ "h3_shotgun", 32, 1 },
	{ "h3_brute_shot", 12, 1 },
	{ "h3_rocket_launcher", 34, 1 },
	{ "h3_missile_pod", 16, 1 },
	{ "h3_plasma_pistol", 4, 1 },
};

/* (build round 6) spec h3/data-weapons.md DW-6: "semi-automatic weapons:
the next pull is accepted fire recovery time + 2 updates after the last
round" (magnum 14, shotgun 32, sniper 23 -> 24 on the 2-update grid,
missile pod 15.5 -> 16, brute shot 11 -> 12); DW-16: the carbine's 5.1 + 2
fired every 7 updates with one 8 in ten (7 x9, 8, 7 x3) - the fraction
carries: a shot fired in the update its wait ran out in (now + 1 > due)
starts the next wait from the due time, a later one from its own update.
The recovery times are the disc's (DW-T1). The battle rifle keeps W-3's
U+15 (DW-7) above. HALO_H3_SPEC_SEMI=0: the table above, as round 2 */
static struct sr_semi
{
	char const *name;
	real recovery;      /* s, DW-T1 "fire recovery" */
} const sr_semi[] =
{
	{ "h3_magnum", 0.4f },
	{ "h3_sniper_rifle", 0.7f },
	{ "h3_shotgun", 1.0f },
	{ "h3_missile_pod", 0.45f },
	{ "h3_brute_shot", 0.3f },
	{ "h3_covenant_carbine", 0.17f },
	{ "h3_flak_cannon", 0.4f },
	{ "h3_beam_rifle", 0.4f },
	{ "h3_rocket_launcher", 0.8f },
	{ "h3_plasma_pistol", 0.05f },
	{ "h3_excavator", 0.75f },
};

#define SR_MAXIMUM_WEAPONS 64

static struct
{
	long weapon[SR_MAXIMUM_WEAPONS];
	long last_start[SR_MAXIMUM_WEAPONS];
	short pending[SR_MAXIMUM_WEAPONS];
	long holder[SR_MAXIMUM_WEAPONS];        /* (build round 2: the unit that pulled; a burst ends with it) */
	long pending_tick[SR_MAXIMUM_WEAPONS];  /* (the last round of the burst) */
	real due[SR_MAXIMUM_WEAPONS];           /* (build round 6, DW-6: the update a semi-automatic weapon's next pull is due, fraction kept) */
	boolean kept[SR_MAXIMUM_WEAPONS];       /* (build round 9, DW-13b: an early press kept, fired in the due update) */
	long next;
	unsigned long generation;
	unsigned long epoch;
	long last_tick;
} sr_weapons;

/* (build round 2, review B3/B5: a new level or a revert - time going back -
forgets every weapon's pace and pending burst: nothing carried into a
checkpoint's past or another game) */
static void sr_weapons_validate(void)
{
	extern unsigned long halo_map_generation;
	long now = (long)game_time_get();

	/* (build round 9: and any game state load, h3_spec_load_epoch) */
	if (sr_weapons.generation != halo_map_generation || now < sr_weapons.last_tick || sr_weapons.epoch != h3_spec_load_epoch())
	{
		memset(sr_weapons.weapon, 0, sizeof(sr_weapons.weapon));
		memset(sr_weapons.pending, 0, sizeof(sr_weapons.pending));
		memset(sr_weapons.kept, 0, sizeof(sr_weapons.kept));
		sr_weapons.generation = halo_map_generation;
		sr_weapons.epoch = h3_spec_load_epoch();
	}
	sr_weapons.last_tick = now;
}

/* (review B4: these intervals and bursts are the player's - spec
h3/weapons.md measures the player; the AI fires by spec h3/ai-model.md
AM-7, h3_spec_ai.c) the weapon's holder when a player's unit holds it */
static long sr_player_holder(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	struct unit_datum *unit;

	if (!weapon || weapon->object.parent_object_index == NONE ||
		!(unit = (struct unit_datum *)object_try_and_get(weapon->object.parent_object_index)) ||
		!TEST_FLAG(_object_mask_unit, unit->object.type) || unit->unit.player_index == NONE)
	{
		return NONE;
	}
	return weapon->object.parent_object_index;
}

/* (build round 3, the audit's B8: spec h3/ai-model.md section 8 - "an AI battle rifle pull is a 3-round burst", the
weapon's own fire rule) the holder whose fire the weapon table rules: a player's, or any unit's battle rifle.
HALO_H3_AI_BR_BURST=0: the player's alone, as round 2 */
static long sr_rule_holder(long weapon_index)
{
	static int ai_burst = -1;
	long holder = sr_player_holder(weapon_index);
	struct object_datum *weapon;
	char const *name;

	if (holder != NONE)
		return holder;
	if (ai_burst < 0)
		ai_burst = !(getenv("HALO_H3_AI_BR_BURST") && !atoi(getenv("HALO_H3_AI_BR_BURST")));
	if (!ai_burst || !(weapon = object_try_and_get(weapon_index)) || weapon->object.parent_object_index == NONE ||
		!(name = tag_get_name(weapon->definition_index)) || !strstr(name, "h3_battle_rifle"))
	{
		return NONE;
	}
	return TEST_FLAG(_object_mask_unit, object_get(weapon->object.parent_object_index)->object.type) ? weapon->object.parent_object_index : NONE;
}

/* (review B3) a pending burst ends when its weapon changes holder or is
dropped, reloads or runs dry, or no round followed for 6 ticks */
static void sr_burst_check(long i, long weapon_index)
{
	struct weapon_datum *weapon = (struct weapon_datum *)object_try_and_get(weapon_index);
	long now = (long)game_time_get();

	if (sr_weapons.pending[i] <= 0)
		return;
	if (!weapon || sr_rule_holder(weapon_index) != sr_weapons.holder[i] || weapon->weapon.magazines[0].state != 0 ||
		weapon->weapon.magazines[0].rounds_loaded <= 0 || now - sr_weapons.pending_tick[i] > 6 || now < sr_weapons.pending_tick[i])
	{
		sr_weapons.pending[i] = 0;
		return;
	}
	{
		/* (a switch asked - the press, or the unit's desired weapon -, or the
		holder holds another) */
		boolean h3_spec_player_switch_asked_since(long unit_index, long tick);
		struct unit_datum *unit = (struct unit_datum *)object_get(sr_weapons.holder[i]);
		short slot = unit->unit.current_weapon_index;

		if (h3_spec_player_switch_asked_since(sr_weapons.holder[i], sr_weapons.pending_tick[i]) ||
			unit->unit.desired_weapon_index != slot || slot < 0 || slot >= MAXIMUM_WEAPONS_PER_UNIT ||
			unit->unit.weapon_object_indices[slot] != weapon_index)
		{
			sr_weapons.pending[i] = 0;
		}
	}
}

/* (build round 9, spec h3/data-weapons.md DW-13b) how many updates before its due update an early press of a
semi-automatic weapon is kept: magnum 2 (presses 12-13 after the last round fire at 14), carbine 4 (3-6 -> 7); the
battle rifle and shotgun lose every early press (0). HALO_H3_SPEC_ROUND9=0: none kept */
static long sr_semi_keep_window(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;

	if (!name || !h3_spec_round9())
		return 0;
	if (!strcmp(name, "h2\\weapons\\h3_magnum"))
		return 2;
	if (!strcmp(name, "h2\\weapons\\h3_covenant_carbine"))
		return 4;
	return 0;
}

/* the first update a semi-automatic weapon whose next pull is due at DUE fires in (now + 1 > due) */
static long sr_semi_fire_update(real due)
{
	return (long)floorf(due - 1.0f) + 1;
}

/* (h3_spec_weapons.c's trigger note, every update the trigger of a player's weapon is down in a press begun after
its last round - whatever the trigger's state: this engine's trigger is still recovering a few updates after a round,
so its idle test never sees an early press) DW-13b's keeping */
static short sr_weapon_interval(long weapon_index);
static real sr_weapon_semi;

void h3_spec_semi_press(long weapon_index)
{
	long i, now = (long)game_time_get(), window;

	if (!h3_spec_rules() || !h3_spec_round9() || (window = sr_semi_keep_window(weapon_index)) <= 0 ||
		sr_rule_holder(weapon_index) == NONE || sr_weapon_interval(weapon_index) <= 0 || sr_weapon_semi <= 0.0f)
	{
		return;
	}
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] != weapon_index)
			continue;
		if (!sr_weapons.kept[i] && sr_weapons.due[i] > 0.0f && (real)now + 1.0f <= sr_weapons.due[i] &&
			sr_semi_fire_update(sr_weapons.due[i]) - now <= window)
		{
			sr_weapons.kept[i] = TRUE;
			if (sr_fuse_log > 0)
				platform_log("h3 spec: %s press at %ld kept for %ld (DW-13b)", tag_get_name(object_get(weapon_index)->definition_index), now,
					sr_semi_fire_update(sr_weapons.due[i]));
		}
		return;
	}
}

/* (weapons.c's idle trigger, through h3_spec_weapons.c) a kept early press fires now: TRUE treat the trigger as down */
boolean h3_spec_semi_kept_press(long weapon_index)
{
	long i, now = (long)game_time_get();

	if (!h3_spec_rules() || !h3_spec_round9())
		return FALSE;
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
			return sr_weapons.kept[i] && sr_weapons.due[i] > 0.0f && now >= sr_semi_fire_update(sr_weapons.due[i]) &&
				now <= sr_semi_fire_update(sr_weapons.due[i]) + 1;
	}
	return FALSE;
}

static short sr_weapon_burst = 1;
static real sr_weapon_semi = 0.0f;   /* (DW-6's wait in updates, 0 none: set by sr_weapon_interval) */

static short sr_weapon_interval(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;
	long i;

	sr_weapon_semi = 0.0f;
	if (!name || strncmp(name, "h2\\weapons\\h3_", 14))
		return 0;
	{
		boolean h3_spec_weapons_semi(void);

		if (h3_spec_weapons_semi())
		{
			for (i = 0; i < (long)NUMBEROF(sr_semi); i++)
			{
				if (!strcmp(name + 11, sr_semi[i].name))
				{
					sr_weapon_burst = 1;
					sr_weapon_semi = sr_semi[i].recovery * 30.0f + 2.0f;
					return (short)ceilf(sr_weapon_semi);
				}
			}
		}
	}
	for (i = 0; i < (long)NUMBEROF(sr_weapon_intervals); i++)
	{
		if (!strcmp(name + 11, sr_weapon_intervals[i].name))
		{
			sr_weapon_burst = sr_weapon_intervals[i].burst;
			return sr_weapon_intervals[i].ticks;
		}
	}
	return 0;
}

boolean h3_spec_player_may_fire(long weapon_index);

boolean h3_spec_weapon_may_fire(long weapon_index)
{
	short interval;
	long i, now;

	/* (build round 2, h3_spec_player.c: after a throw or a switch) */
	if (h3_spec_rules() && !h3_spec_player_may_fire(weapon_index))
		return FALSE;
	if (!h3_spec_rules() || (interval = sr_weapon_interval(weapon_index)) <= 0)
		return TRUE;
	if (sr_rule_holder(weapon_index) == NONE)
	{
		/* (review B4: an AI's weapon keeps the AI's rules, h3_spec_ai.c) */
		static long logged[8];
		struct object_datum *w = object_try_and_get(weapon_index);
		long k;

		if (sr_fuse_log > 0 && w && w->object.parent_object_index != NONE)
		{
			for (k = 0; k < 8 && logged[k] && logged[k] != w->definition_index + 1; k++)
				;
			if (k < 8 && !logged[k])
			{
				logged[k] = w->definition_index + 1;
				platform_log("h3 spec: %s held by a non-player unit fires: the player's interval/burst rules not applied",
					tag_get_name(w->definition_index));
			}
		}
		return TRUE;
	}
	sr_weapons_validate();
	now = (long)game_time_get();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
		{
			sr_burst_check(i, weapon_index);
			/* (DW-6: in the update its wait runs out in) */
			if (sr_weapon_semi > 0.0f && sr_weapons.due[i] > 0.0f && now >= sr_weapons.last_start[i])
			{
				boolean may = (real)now + 1.0f > sr_weapons.due[i];
				long window = sr_semi_keep_window(weapon_index);

				/* (build round 9, spec h3/data-weapons.md DW-13b: a press that comes early is kept and fires in the
				due update when it came at most WINDOW updates before it - magnum 2, carbine 4 -, else lost) */
				(void)window;
				return may;
			}
			return sr_weapons.pending[i] > 0 || now - sr_weapons.last_start[i] >= interval || now < sr_weapons.last_start[i];
		}
	}
	return TRUE;
}

boolean h3_spec_weapon_burst_pending(long weapon_index)
{
	long i;

	if (!h3_spec_rules())
		return FALSE;
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
		{
			sr_burst_check(i, weapon_index);
			return sr_weapons.pending[i] > 0;
		}
	}
	return FALSE;
}

void h3_spec_weapon_fired(long weapon_index)
{
	long i, now = (long)game_time_get();

	if (!h3_spec_rules() || sr_rule_holder(weapon_index) == NONE || sr_weapon_interval(weapon_index) <= 0)
		return;
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
			break;
	}
	if (i == SR_MAXIMUM_WEAPONS)
	{
		i = sr_weapons.next++ % SR_MAXIMUM_WEAPONS;
		sr_weapons.weapon[i] = weapon_index;
		sr_weapons.pending[i] = 0;
		sr_weapons.due[i] = 0.0f;
	}
	sr_burst_check(i, weapon_index);
	sr_weapons.kept[i] = FALSE;
	if (sr_weapons.pending[i] > 0)
		sr_weapons.pending[i]--;
	else
	{
		/* (a new shot or burst: its first round) */
		if (sr_weapon_semi > 0.0f)
		{
			/* (DW-6: on time - the update its wait ran out in - the next wait
			from the due time; late, from this update) */
			real basis = sr_weapons.due[i] > 0.0f && (real)now <= sr_weapons.due[i] && now >= sr_weapons.last_start[i] ? sr_weapons.due[i] : (real)now;

			sr_weapons.due[i] = basis + sr_weapon_semi;
			if (sr_fuse_log > 0)
				platform_log("h3 spec: %s pull at %ld, next due %.2f", tag_get_name(object_get(weapon_index)->definition_index), now, sr_weapons.due[i]);
		}
		else
			sr_weapons.due[i] = 0.0f;
		sr_weapons.last_start[i] = now;
		sr_weapons.pending[i] = (short)(sr_weapon_burst - 1);
		sr_weapons.holder[i] = sr_rule_holder(weapon_index);
	}
	sr_weapons.pending_tick[i] = now;
}

/* ---------- campaign falls: spec h3/damage.md D-17 / D-17b (round 2,
replacing round 1's D-17 and this port's round-1 fit and round-2 first try).

D-17: a player's landing at downward speed v (the last tick before the touch)
takes 115 x s, s = 0.4546 x (v - 8.648), to the SHIELD ONLY (never spilling
into the body), applied only once s reaches the 9.00 wu/s value (0.16; 8.86's
0.097 was not applied: the cut here at s = 0.13, between them - INFERRED);
a second touch within 2 ticks takes nothing. D-17b: the tick a falling
player's downward speed would pass 9.479 wu/s (the disc's maximum falling
velocity) he dies in the air by the globals' "distance" effect (h3_spec_
player.c's per-tick check calls h3_spec_player_fall_in_air). The AI keeps
the level's block as before (kept out: AI falls not measured here). Done
through the globals' falling damage effect made 115 points for the one hit
(shield modifier 1, body modifier 0) and put back. */
#define SR_FALL_VITALITY 115.0f
#define SR_FALL_SLOPE 0.4546f
#define SR_FALL_ZERO 8.648f
#define SR_FALL_APPLIED 0.13f
#define SR_FALL_DEADLY 9.479f
#define SR_FALL_GRAVITY_TICK 0.13904f

struct sr_falling_damage
{
	long unused0[2];
	real distance_lower, distance_upper;
	struct tag_reference falling_damage;
	long unused1[2];
	real maximum_distance;
	struct tag_reference distance_damage;
	struct tag_reference references[4];
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

static struct
{
	long biped[8];
	long tick[8];
	long next;
} sr_landings;

static void sr_falls(void)
{
	extern unsigned long halo_map_generation;
	static unsigned long done = ~0UL;

	if (done == halo_map_generation)
		return;
	done = halo_map_generation;
	memset(&sr_landings, 0, sizeof(sr_landings));
	if (sr_fuse_log > 0 && !h3_spec_multiplayer())
		platform_log("h3 spec: campaign falls: a player's landing hurts the shield from %.2f wu/s (115 x 0.4546 x (v - 8.648)), "
			"death in the air past %.3f", SR_FALL_ZERO + SR_FALL_APPLIED / SR_FALL_SLOPE, SR_FALL_DEADLY);
}

static struct sr_falling_damage *sr_falling_block(void)
{
	struct game_globals *globals = global_game_globals;

	if (!globals || globals->falling_damage.count < 1)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, struct sr_falling_damage);
}

/* (bipeds.c biped_falling_damage: TRUE when the landing was handled here) */
boolean h3_spec_player_fall(long biped_index, real collision_velocity, boolean immune)
{
	struct unit_datum *unit = (struct unit_datum *)object_get(biped_index);
	struct sr_falling_damage *f;
	struct damage_effect_definition *d;
	struct damage_definition saved;
	struct damage_data damage;
	/* (this engine's collision speed is the touching tick's - one tick of
	gravity past the spec's "last tick before the touch": measured, the
	trace's last downward speed 8.85 against 8.99 here; INFERRED offset) */
	real v = collision_velocity * TICKS_PER_SECOND - SR_FALL_GRAVITY_TICK, s;
	long tick = (long)game_time_get(), k;

	if (!h3_spec_rules() || h3_spec_multiplayer() || unit->unit.player_index == NONE || !(f = sr_falling_block()))
		return FALSE;
	s = SR_FALL_SLOPE * (v - SR_FALL_ZERO);
	/* (combined build, the Fable h3-build2 audit's F5: an immune unit - no-falling-damage, a biped immune to it,
	the deathless harness - goes the engine's own way, which honours it) */
	if (immune)
		return FALSE;
	if (s < SR_FALL_APPLIED || f->falling_damage.index == NONE)
		return TRUE;
	/* (a second touch within 2 ticks: nothing) */
	for (k = 0; k < 8; k++)
	{
		if (sr_landings.biped[k] == biped_index && tick - sr_landings.tick[k] <= 2 && tick >= sr_landings.tick[k])
			return TRUE;
	}
	k = sr_landings.next++ % 8;
	sr_landings.biped[k] = biped_index;
	sr_landings.tick[k] = tick;
	/* (build round 4) spec h3/damage.md D-17d: the hit shrinks with the shield the unit lands with - the share of the
	full-shield hit 1 at 1.0, 0.467 at 0.75, 0.183 at 0.5, nothing at 0.3 or below (and so never the body): straight
	lines between the measured points (INFERRED between them; the spec: "close to shield^2.5, not a straight line") */
	{
		static float const points[4][2] = { { 0.3f, 0.0f }, { 0.5f, 0.183f }, { 0.75f, 0.467f }, { 1.0f, 1.0f } };
		real shield = unit->object.shield_vitality, share = 0.0f;
		int q;

		if (shield >= 1.0f || !h3_spec_explosions())
			share = 1.0f;
		for (q = 1; q < 4 && shield < 1.0f; q++)
		{
			if (shield > points[q - 1][0] && shield <= points[q][0])
				share = points[q - 1][1] + (points[q][1] - points[q - 1][1]) * (shield - points[q - 1][0]) / (points[q][0] - points[q - 1][0]);
		}
		if (sr_fuse_log > 0)
			platform_log("h3 spec: player fall %lx: shield %.3f, the landing's share %.3f", (unsigned long)biped_index, shield, share);
		if (share <= 0.0f)
			return TRUE;
		s = MIN(s, 1.0f) * share;
	}
	d = damage_effect_definition_get(f->falling_damage.index);
	saved = d->damage;
	d->damage.damage_minimum = 0.0f;
	d->damage.damage_lower_bound = d->damage.damage_upper_bound = SR_FALL_VITALITY;
	d->damage.material_modifiers[_material_cyborg_energy_shield] = 1.0f;
	d->damage.material_modifiers[_material_cyborg] = 0.0f;
	damage_data_new(&damage, f->falling_damage.index);
	damage.scale = MIN(s, 1.0f);
	object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
	d->damage = saved;
	if (sr_fuse_log > 0)
		platform_log("h3 spec: player fall %lx landing at %.3f wu/s: %.2f points to the shield", (unsigned long)biped_index, v,
			SR_FALL_VITALITY * MIN(s, 1.0f));
	return TRUE;
}

/* (h3_spec_player.c, each tick before the objects move: D-17b) */
void h3_spec_player_fall_in_air(long biped_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(biped_index);
	struct sr_falling_damage *f;
	struct damage_data damage;
	real down;

	if (!unit || unit->object.type != _object_type_biped || !h3_spec_rules() || h3_spec_multiplayer() ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE ||
		((struct biped_datum *)unit)->biped.airborne_ticks <= 0 || !(f = sr_falling_block()) || f->distance_damage.index == NONE)
	{
		return;
	}
	/* (checked before the objects move: a unit at 9.41 that touches down in
	this tick's move lands - the 11-wu drop -, one still in the air past
	9.479 dies - the 11.5-wu drop, ~0.4 wu up) */
	down = -unit->object.translational_velocity.k * TICKS_PER_SECOND;
	if (down <= SR_FALL_DEADLY)
		return;
	/* (combined build, the Fable h3-build2 audit's F5: what the engine's own falling kill honours - the unit's
	no-falling-damage flag, a biped immune to falling damage, the deathless cheat (the campaign harness) -, and
	the death only through the damage system: the "distance" effect, made deadly for this one hit as the landing's
	effect is above, not a bare unit_kill. HALO_H3_FALL_KILL_OLD=1: as round 2) */
	if (!(getenv("HALO_H3_FALL_KILL_OLD") && atoi(getenv("HALO_H3_FALL_KILL_OLD"))))
	{
		struct biped_definition *biped_definition = biped_definition_get(unit->definition_index);
		struct damage_effect_definition *d;
		struct damage_definition saved;

		if (TEST_FLAG(unit->unit.flags, _unit_no_falling_damage_bit) ||
			TEST_FLAG(biped_definition->biped.flags, _biped_immune_to_falling_damage_bit) || cheat.deathless_player)
		{
			return;
		}
		d = damage_effect_definition_get(f->distance_damage.index);
		saved = d->damage;
		d->damage.damage_minimum = 0.0f;
		d->damage.damage_lower_bound = d->damage.damage_upper_bound = 1000.0f;
		damage_data_new(&damage, f->distance_damage.index);
		object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
		d->damage = saved;
		if (sr_fuse_log > 0)
			platform_log("h3 spec: player %lx: deadly fall in the air at %.3f wu/s down", (unsigned long)biped_index, down);
		return;
	}
	damage_data_new(&damage, f->distance_damage.index);
	object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
	/* (the spec's effect: 70 + 170, far past the vitality - this kit's
	"distance" effect is less: the unit killed outright when it lives) */
	if (!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		unit_kill(biped_index);
	if (sr_fuse_log > 0)
		platform_log("h3 spec: player %lx killed in the air at %.3f wu/s down", (unsigned long)biped_index, down);
}

void h3_spec_level_update(void)
{
	if (!h3_spec_rules())
		return;
	sr_falls();
	{
		/* (build round 6: spec h3/data-weapons.md, h3_spec_weapons.c) */
		void h3_spec_weapons_update(void);

		h3_spec_weapons_update();
	}
	{
		/* (the energy sword's and the gravity hammer's dash at the one they lunge at: h2_sword.c) */
		void h2_sword_update(void);

		h2_sword_update();
	}
}

/* ---------- capture the flag: the touch return */

#include "game/players.h"
#include "items/weapons.h"
#include "memory/data.h"

/* Halo 3's flag variants (Multi Flag, One Flag, Tank Flag, Attrition CTF) all
carry a touch return time of 15 seconds: a dropped flag does not go home at
its team's first touch. A team mate has to stand at it for that long; the
count starts again when nobody of the team is at it. The reset time (nobody
near it at all) runs beside it as before. How near "at it" is, and that the
count starts again rather than pausing, are not measured: the flag's scoring
distance and a fresh start are used. HALO_H3_CTF_TOUCH_RETURN=0: a touch sends
it home at once, as Halo CE */
#define SR_CTF_TOUCH_RETURN_TICKS (15 * TICKS_PER_SECOND)
#define SR_CTF_TOUCH_RADIUS 1.0f
/* (game_engine_ctf.c's own bit: the flag is away from its stand) */
#define SR_CTF_WEAPON_HANDLED_BIT 6

static struct
{
	long weapon_index;
	long ticks;
	long last_tick;
} sr_ctf_touch[2];

boolean h3_spec_ctf_touch_return_timed(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_CTF_TOUCH_RETURN") && !atoi(getenv("HALO_H3_CTF_TOUCH_RETURN"));
	return !off && h3_spec_multiplayer();
}

/* (game_engine_ctf.c, the host's update of a flag) the player whose stand at
the dropped flag has just lasted the touch return time, NONE otherwise */
long h3_spec_ctf_touch_return(long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	long team = weapon->object.owner_team_index, now = (long)game_time_get(), toucher = NONE;
	struct data_iterator iterator;
	struct player_datum *player;
	real nearest = SR_CTF_TOUCH_RADIUS * SR_CTF_TOUCH_RADIUS;

	if (!h3_spec_ctf_touch_return_timed() || team < 0 || team >= (long)NUMBEROF(sr_ctf_touch))
		return NONE;
	if (sr_ctf_touch[team].weapon_index != weapon_index || sr_ctf_touch[team].last_tick != now - 1)
		sr_ctf_touch[team].ticks = 0;
	sr_ctf_touch[team].weapon_index = weapon_index;
	sr_ctf_touch[team].last_tick = now;
	if (!TEST_FLAG(weapon->weapon.flags, SR_CTF_WEAPON_HANDLED_BIT) || weapon->object.parent_object_index != NONE)
	{
		sr_ctf_touch[team].ticks = 0;
		return NONE;
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;
		real distance;

		if (player->team_index != team || player->unit_index == NONE || !(unit = unit_try_and_get(player->unit_index)) ||
			TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE)
		{
			continue;
		}
		distance = distance_squared3d(&unit->object.position, &weapon->object.position);
		if (distance <= nearest)
		{
			nearest = distance;
			toucher = iterator.datum_index;
		}
	}
	if (toucher == NONE)
	{
		sr_ctf_touch[team].ticks = 0;
		return NONE;
	}
	if (++sr_ctf_touch[team].ticks == 1 || sr_ctf_touch[team].ticks % TICKS_PER_SECOND == 0)
	{
		if (getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG")))
			platform_log("h3 spec ctf %ld: team %ld's flag touched for %ld of %ld updates", now, team, sr_ctf_touch[team].ticks,
				(long)SR_CTF_TOUCH_RETURN_TICKS);
	}
	if (sr_ctf_touch[team].ticks < SR_CTF_TOUCH_RETURN_TICKS)
		return NONE;
	sr_ctf_touch[team].ticks = 0;
	return toucher;
}
