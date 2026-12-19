/*
H3_GRENADES.H

port: what Halo 3's spike (claymore_grenade) and firebomb grenades do as
they detonate on a Halo 3 multiplayer level, past what their made
projectiles do (h2_weapons.c's extra grenades, h3_weapons.c's values): the
spike's shrapnel, the firebomb's fire that burns on the ground, and the
spike sticking to every surface (h3_grenades.c says what is Halo 3's and
what is not).

Switch: HALO_H3_GRENADE_FX=0 (none of it: the grenades as round 13 made
them). HALO_H3_GRENADE_LOG=1 logs each detonation.

Desktop only (PC, not the Vita, not the null renderer build).
*/

#ifndef __H3_GRENADES_H
#define __H3_GRENADES_H

#include "cseries.h"

struct h3_cache;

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

#endif
