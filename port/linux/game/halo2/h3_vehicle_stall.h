/*
H3_VEHICLE_STALL.H

port: Halo 3's stalled vehicles (h3_vehicle_stall.c): a vehicle reached by
a damage effect whose side effect is EMP - the plasma pistol's overcharged
bolt, the power drainer's field - has no power for a while.
*/

#ifndef __H3_VEHICLE_STALL_H
#define __H3_VEHICLE_STALL_H

#include "cseries.h"

struct h3_cache;
struct damage_data;

/* (the level's make) nothing stalled, nothing read; then what the player's
map says of it */
void h3_vehicle_stall_clear(void);
void h3_vehicle_stall_gather(
	struct h3_cache *cache);
/* (the level's make: h3_effects.inc) the Halo 3 effects this file plays,
made named: the cache's tag of the k-th, NONE past the last */
long h3_vehicle_stall_effect(
	long k);

/* (damage.c, where an object takes damage on the machine that deals it and
where a client plays the host's damage) a vehicle a damage effect with the
EMP side effect reaches is stalled */
void h3_vehicle_stall_damage(
	long object_index,
	struct damage_data const *damage);
/* a vehicle stalled from now (again: its time begins again); FALSE if it
is not one that stalls (h3_equipment.c: a vehicle in the power drainer's
field, each tick) */
boolean h3_vehicle_stall_begin(
	long vehicle_index);
/* (units.c: a vehicle's power and its driver's controls; the vehicle
physics) whether it is stalled now */
boolean h3_vehicle_stalled(
	long vehicle_index);
/* (the vehicle physics) TRUE while it is stalled, with what its speed over
the ground loses this second (world units a second, each second; 0 while it
still rolls on) */
boolean h3_vehicle_stall_slowing(
	long vehicle_index,
	real *deceleration);
/* TRUE: that is the whole of its slowing, its own coasting given back (the Prowler) */
boolean h3_vehicle_stall_slowing_whole(
	long vehicle_index);

/* each tick, on every machine (halo2_mode.c) */
void h3_vehicle_stall_update(void);

/* a test's "@equip stall ..." (h3_equipment.c hands them on): TRUE if it
was one */
boolean h3_vehicle_stall_test_command(
	char const *command);

#endif
