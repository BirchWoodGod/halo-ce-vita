/*
H3_EQUIPMENT.H

port: Halo 3's equipment on a Halo 3 level (h3_level.c's direct levels):
picked up, carried one at a time, deployed, and what each deployed object
does for as long as its tag says (h3_equipment.c says what is the tags' and
what is not done).

h3_level.c makes each equipment pickup the map places a scenery kind (a
thing to see) and, with this, the object that pickup deploys a
second scenery kind placed nowhere. Everything else happens here, while the
level is played: the pickups are this file's objects (taken, made again
when their spawn time is up), the carried one is a player's state here, and
a deployed object is a scenery object this file makes, moves and deletes.

Switches: HALO_H3_EQUIPMENT=0 (no equipment at all),
HALO_H3_EQUIPMENT_USE=0 (pickups seen only, never used), HALO_H3_EQUIPMENT_BUTTON=0 (the
flashlight's button does not deploy), HALO_H3_EQUIPMENT_FLARE=1 (the flare's
stand-in flash, off by default), HALO_H3_EQUIPMENT_LOG=1.

Desktop only (PC, not the Vita, not the null renderer build): elsewhere the
calls do nothing.
*/

#ifndef __H3_EQUIPMENT_H
#define __H3_EQUIPMENT_H

#include "cseries.h"

struct h3_cache;
union real_point3d;

/* (the level's make) no equipment known: a new level */
void h3_equipment_clear(void);

/* (the level's make) the effects the level itself has running - its lifts' beams, its man cannons' streams: none known;
one more, its made effect's name, where it is and which way it goes (HALO_H3_LEVEL_FX=0: none are played) */
void h3_level_effects_clear(void);
void h3_level_effect_add(char const *effect, float const point[3], float const forward[3]);
/* (one of an effect scenery a script makes: its object name's index and its editor folder, NONE none - not played until
h3_level_effects_scripted says it is made) */
void h3_level_effect_add_scripted(char const *effect, float const point[3], float const forward[3], long object_name, long folder);
/* a script's object_create (made) or object_destroy of a named object or of an editor folder (NONE: not by that): the
level's effect scenery of that name or folder plays from now, or no longer */
void h3_level_effects_scripted(long object_name, long folder, boolean made);
/* the forward of the level's own effect nearest a point, within distance (one playing: not one that waits for a script);
FALSE none (h2_particle_draw.c: a free particle's self acceleration given in its effect's coordinates) */
boolean h3_level_effect_forward_near(float const point[3], float distance, float forward[3]);

/* (the level's make) an equipment pickup the map places, its eqip tag in the
cache: its values and its deployed object's read; the kind it is here (NONE:
not usable) and the cache tag of what it deploys (NONE: nothing to make) */
short h3_equipment_gather(
	struct h3_cache *cache,
	long pickup_tag,
	long *deployed_tag);

/* (the level's make) the small explosion a deployed device of this model (hlmt) ends in, its effe tag in the cache; NONE */
long h3_equipment_blast(struct h3_cache *cache, long model_tag);

/* (the level's make) whether a pickup of this name ("bubbleshield_equipment")
was gathered: the level makes it to carry and deploy */
boolean h3_equipment_pickup_known(
	char const *pickup_name);

/* (the level's make) whether what a kind deploys is made with its own
collision model (the deployable cover: it stops units and shots) */
boolean h3_equipment_deployed_collides(
	short kind);

/* (the level's make) a kind's made object: role 0 the pickup, 1 what it
deploys; the made tag's group and name, the kind's radius */
void h3_equipment_made(
	short kind,
	short role,
	unsigned long group,
	char const *name,
	float radius);

/* a tick of the game (hs_runtime.c) */
void h3_equipment_update(void);

/* the equipment a local player's unit carries: its pickup tag's last name
("bubbleshield_equipment": the HUD's key), NULL none */
char const *h3_equipment_carried(
	short local_player_index);

/* a radar jammer's false contacts for a local player's motion sensor: up to
maximum points in the sensor's disc (-1..1 each way), their count */
short h3_equipment_sensor_noise(
	short local_player_index,
	float (*points)[2],
	short maximum);

struct collision_result;

/* (projectiles.c) a projectile's line this tick against the deployed bubble
shields: hit says collision already holds what the line meets in the level;
TRUE: a bubble's surface is met first, and collision is that */
boolean h3_equipment_projectile_line(
	union real_point3d const *from,
	union real_point3d const *to,
	boolean hit,
	struct collision_result *collision);

/* (damage.c) whether a deployed bubble shield stands between an explosion
and an object: one of them inside it, the other outside */
boolean h3_equipment_shields(
	union real_point3d const *epicenter,
	long object_index);

/* (main.c) "@equip ...": give P name | deploy [P] | drop name [distance] | state | status;
FALSE: not one of this file's commands */
boolean h3_equipment_test_command(
	char const *command);

/* (main.c's "@equip cam distance yaw pitch") where the object deployed last is; FALSE none */
boolean h3_equipment_last_deployed(
	float *position);

/* (a network game: h3_equipment.c, "the network") the host's word on the level's equipment, to its clients
(_distributed_message_h3_equipment): its entries' size; the host's tick; all of it to a machine that has loaded; a
message of the kind (the host's, on a client: machine_index NONE) */
unsigned short h3_equipment_net_entry_size(void);
void h3_equipment_net_host_tick(void);
void h3_equipment_net_send_all(long machine_index);
void h3_equipment_net_handle(void const *entries, short count, long machine_index);

/* (the host, network_damage.c) whether one of the host's bubble shields stands between a client's reported hit and
its shooter (a shot: at is where it hit) or its explosion (at its epicenter, target the target's middle) */
boolean h3_equipment_net_refuses_hit(long shooter_unit_index, boolean explosion, union real_point3d const *at,
	union real_point3d const *target);

#endif
