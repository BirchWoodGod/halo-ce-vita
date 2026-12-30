/*
H3_GRENADES.H

port: what Halo 3's spike (claymore_grenade) and firebomb grenades do as
they detonate on a Halo 3 multiplayer level, past what their made
projectiles do (h2_weapons.c's extra grenades, h3_weapons.c's values): the
spike's shrapnel, the firebomb's fire that burns on the ground, and the
spike sticking to every surface (h3_grenades.c says what is Halo 3's and
what is not).

Switch: HALO_H3_GRENADE_FX=0 (none of it: the grenades as the earlier code made
them). HALO_H3_GRENADE_NET=0: each machine throws its own, from its own
random numbers, and deals their damage as before (not the host's word on
every machine). HALO_H3_GRENADE_LOG=1 logs each detonation and each thing
thrown.

Desktop only (PC, not the Vita, not the null renderer build).
*/

#ifndef __H3_GRENADES_H
#define __H3_GRENADES_H

#include "cseries.h"

struct h3_cache;

/* a Halo 3 damage effect's blast: full damage (upper) to radius[0], down to
the lower at radius[1] */
struct h3g_damage
{
	boolean valid;
	float radius[2], core, lower, upper, acceleration;
};

/* ---------- prototypes/H3_GRENADES.C */

/* (the level's make: h3_equipment_clear) forget the last level's */
void h3_grenades_clear(void);

/* (the level's make: h3_weapons.c) an extra grenade type made - type 0 the
spike, 1 the firebomb by what it does: name its made name ("claymore_
grenade"), projectile its Halo 3 projectile's tag; object_shift the map's
(ODST's 0x10) */
void h3_grenades_gather(
	struct h3_cache *cache,
	char const *name,
	long projectile,
	unsigned long object_shift);

/* (the level's make: h3_effects.inc) the Halo 3 effects this file plays,
made named ("h3\\<the tag's name>"): the cache's tag of the k-th, NONE past
the last */
long h3_grenades_effect(
	long k);

/* (a test: h3_equipment.c's "@equip throw <spike|firebomb> [speed]") the
made grenade thrown from a unit along its facing */
boolean h3_grenades_test_throw(
	long unit_index,
	char const *which,
	float speed);

/* (each tick: h3_equipment_update) */
void h3_grenades_update(void);

/* (a network client: h3_equipment.c's message, its entry of kind 5) a
detonation of the host's, its 44 bytes, thrown here at the next tick */
void h3_grenades_net_told(void const *entry);

/* a Halo 3 damage effect read, and its blast at a point, nobody's own, the
rest of it (its multipliers, its look) a loaded damage effect's
(h3_auto_turret.c's mines) */
void h3_grenades_damage_read(struct h3_cache *cache, long tag, struct h3g_damage *damage);
void h3_grenades_blast(struct h3g_damage const *damage, long base_damage_tag, union real_point3d const *at);

#endif
