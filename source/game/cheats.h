/*
CHEATS.H

header included in hcex build.
*/

#ifndef __CHEATS_H
#define __CHEATS_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct cheat_globals
{
	boolean deathless_player;
	boolean jetpack;
	boolean infinite_ammo;
	boolean bump_possession;
	boolean super_jump;
	boolean reflexive_damage_effects;
	boolean medusa;
	boolean omnipotent;
	boolean controller_enabled;
	boolean bottomless_clip;
};

/* ---------- prototypes/CHEATS.C */

void cheats_initialize(
	void);
void cheats_initialize_for_new_map(
	void);
void cheat_teleport_to_camera(
	void);
void cheat_active_camouflage(
	void);
void cheat_all_weapons(
	void);
void cheat_all_powerups(
	void);
void cheat_all_vehicles(
	void);
#ifdef HALO_CUSTOM_EDITION
/* port: Halo PC's cheat_spawn_warthog */
void cheat_spawn_warthog(
	void);
#endif
void cheats_dispose(
	void);
void cheats_dispose_from_old_map(
	void);
void cheats_update(
	void);
void cheats_network_client_enforce(
	void);
/* port: a network game's host's objects from its console (the cheats,
hs_object_create): whether one more may be made, and the one made (NONE
for none), which is deleted again if an original Xbox could not keep it;
FALSE then */
boolean cheats_console_object_allowed(
	void);
boolean cheats_console_object_made(
	long object_index);
void cheats_load(
	void);
/* port: whether the map played takes no cheats: SPV3's (SPV3 mode, or an
OpenSauce campaign level), whose scripts keep state a cheat breaks */
boolean cheats_refused_on_map(
	void);
/* port: the one line a refused cheat answers with */
#define CHEATS_REFUSED_ON_MAP_TEXT "Cheats are off on SPV3 maps."

void cheat_active_camouflage_local_player(
	short player_index);

/* ---------- globals */

extern struct cheat_globals cheat;

/* ---------- public code */

#endif // __CHEATS_H
