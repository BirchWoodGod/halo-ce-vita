/*
STUBBS_HORDE.H

Stubbs mode's brains and horde (port/common/modes/stubbs/game/stubbs_horde.c): Stubbs eats
a human's brains and heals, and a human he or his zombies kill rises as a
zombie on his side that follows him and fights for him. Each hook does
nothing outside Stubbs mode (stubbs_mode_active).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef STUBBS_HORDE_H
#define STUBBS_HORDE_H

/* (HALO_CONSOLE_NO_STUBBS: which build has Stubbs mode, read here so
every unit sees the same side of the switch) */
#include "halo_console_features.h"

struct damage_data;
struct damage_definition;

#ifndef HALO_CONSOLE_NO_STUBBS

/* a tick of the horde (game.c's game_tick, after the actors): the eats in
progress, the corpses that rise, the zombies that follow */
void stubbs_horde_update(void);

/* a player's action key (players.c, before Halo's own uses of it): TRUE
when it ate, or is eating, a human's brains, or tears off his limb, and
Halo's action is skipped */
boolean stubbs_horde_player_action(long player_index);

/* the action key again, once Halo has had no use for it either (players.c):
Stubbs in his own body whistles, and the zombies in earshot come to him.
TRUE when he did (or is still at the last one) */
boolean stubbs_horde_player_whistle(long player_index);

/* a unit's lethal damage (units.c's unit_damage_aftermath): a human killed
by Stubbs or a zombie is marked to rise */
void stubbs_horde_unit_damaged_to_death(long unit_index, struct damage_data const *damage_data);

/* the script function (unit_finishing_move <unit>): the unit eats the
brains of a human in reach if it can; TRUE when it started */
boolean stubbs_horde_unit_finishing_move(long unit_index);

/* the script function (ai_set_resurrection_group <ai>): where new zombies
go (an encounter, or a squad of one); NONE for the map's own choice */
void stubbs_horde_set_resurrection_group(long ai_reference);

/* the script function (ai_place <ai>) (ai_script.c, after Halo's placing):
the player's zombies brought to an encounter of his horde whose squad has
no actors of its own but starting locations (a10's plaza) */
void stubbs_horde_encounter_placed(long ai_reference);

/* the map's actor variant for a unit of this kind (the palette entry whose
variant is of the unit's definition): NONE for none. ai_attach uses it
for a Stubbs squad that names no variant of its own */
long stubbs_horde_palette_variant_for_unit(long unit_index);

/* knocked out (stubbs_horde.c): the retail game's stun on an object, its
kind, the ticks left and who caused it, in the game state */
void stubbs_horde_knockout_initialize(void);
void stubbs_horde_knockout_initialize_for_new_map(void);

/* an object's body damage that would kill it (damage.c's object_damage_body,
the object not yet dead): TRUE when it is knocked out instead, and Halo's
death is skipped */
boolean stubbs_horde_knock_out(long object_index, struct damage_definition const *damage_definition,
	struct damage_data const *damage, unsigned long being_damaged_flags, real damage_amount);

/* an object's region destroyed (damage.c's object_destroy_region): the
region's stun, if its collision region has one */
void stubbs_horde_region_destroyed(long object_index, short region_index, long attacker_object_index);

/* a region destroyed by damage while a region's stun has under a second
left (damage.c's object_damage_body): TRUE when the object dies of it */
boolean stubbs_horde_region_destroyed_kills(long object_index);

/* whether a unit is knocked out now */
boolean stubbs_horde_knocked_out(long object_index);

/* a region torn off by the limb tear (damage.c): destroyed as damage
destroys one, its stun from the attacker */
void stubbs_object_destroy_region(long object_index, short region_index, long attacker_object_index);

#else
static __inline void stubbs_horde_knockout_initialize(void) { }
static __inline void stubbs_horde_knockout_initialize_for_new_map(void) { }
static __inline boolean stubbs_horde_knock_out(long object_index, struct damage_definition const *damage_definition,
	struct damage_data const *damage, unsigned long being_damaged_flags, real damage_amount)
{ (void)object_index; (void)damage_definition; (void)damage; (void)being_damaged_flags; (void)damage_amount; return FALSE; }
static __inline void stubbs_horde_region_destroyed(long object_index, short region_index, long attacker_object_index)
{ (void)object_index; (void)region_index; (void)attacker_object_index; }
static __inline boolean stubbs_horde_region_destroyed_kills(long object_index) { (void)object_index; return FALSE; }
static __inline boolean stubbs_horde_knocked_out(long object_index) { (void)object_index; return FALSE; }
static __inline void stubbs_horde_update(void) { }
static __inline boolean stubbs_horde_player_action(long player_index) { (void)player_index; return FALSE; }
static __inline boolean stubbs_horde_player_whistle(long player_index) { (void)player_index; return FALSE; }
static __inline void stubbs_horde_unit_damaged_to_death(long unit_index, struct damage_data const *damage_data) { (void)unit_index; (void)damage_data; }
static __inline boolean stubbs_horde_unit_finishing_move(long unit_index) { (void)unit_index; return FALSE; }
static __inline void stubbs_horde_set_resurrection_group(long ai_reference) { (void)ai_reference; }
static __inline void stubbs_horde_encounter_placed(long ai_reference) { (void)ai_reference; }
static __inline long stubbs_horde_palette_variant_for_unit(long unit_index) { (void)unit_index; return NONE; }
#endif

#endif
