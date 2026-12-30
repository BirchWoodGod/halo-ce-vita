/*
STUBBS_FUNCTIONS.H

Stubbs the Zombie's script functions, a table of their own after Halo's
(port/common/modes/stubbs/game/stubbs_functions.c; Stubbs mode only). A function whose
body belongs to another part of the mode calls that part's hook
(stubbs_campaign.h, stubbs_player.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef STUBBS_FUNCTIONS_H
#define STUBBS_FUNCTIONS_H

/* (HALO_CONSOLE_NO_STUBBS: which build has Stubbs mode, read here so
every unit sees the same side of the switch) */
#include "halo_console_features.h"

/* how many there are (none outside Stubbs mode), one by its index among
them, and a name's index (NONE) (hs.c) */
struct hs_function_definition;
long stubbs_function_count(void);
struct hs_function_definition *stubbs_function_get(long index);
long stubbs_function_find(char const *name);

/* the player action tests Stubbs's scripts wait on (player_action_test_melee,
the dance-off's, ...): a local player's input of this tick, noted beside
Halo's own tests (player_control.c's get_local_player_input_blob), and the
scripts' (player_action_test_reset), which clears both */
/* what the scripts said an object cannot do (objects_cannot_die and the
rest): asked by units.c, damage.c, stubbs_horde.c and stubbs_possession.c
(the bits on both sides: the callers name them whichever build this is) */
enum
{
	_stubbs_object_cannot_die_bit,
	_stubbs_object_cannot_lose_regions_bit,
	_stubbs_object_cannot_be_finished_bit,
	_stubbs_object_cannot_be_possessed_bit,
};

#ifndef HALO_CONSOLE_NO_STUBBS
void stubbs_functions_action_note(short local_player_index, unsigned long unit_control_flags,
	boolean switch_grenades, boolean switch_weapons, real throttle_forward, real throttle_left);
void stubbs_functions_action_reset(void);
/* a limb tear started (stubbs_horde.c): (player_action_test_limb_tear) is
true until the scripts' next reset */
void stubbs_functions_action_note_limb_tear(void);
/* (his whistle, his shove, and a zombie in front of him to shove:
stubbs_horde.c) */
void stubbs_functions_action_note_whistle(void);
void stubbs_functions_action_note_shove(void);
void stubbs_functions_action_note_shove_offered(void);

boolean stubbs_functions_object_cannot(long object_index, short what);
/* (a named unit a Stubbs map places only when a script first uses its
name: hs_runtime.c, which calls it in every build) */
boolean stubbs_functions_name_placed_on_demand(short object_name_index);
/* the objects' activation (players.c's players_compute_combined_pvs): the
clusters the scripts' object_activation_add_camera and _add_object named,
each one's visible clusters or'd into the PVS given */
void stubbs_functions_activation_pvs(unsigned long *pvs);
/* (game.c: the list's room in the game state, at the game's start in Stubbs
mode only, and emptied for a new map or a reset) */
void stubbs_functions_activation_initialize(void);
void stubbs_functions_activation_initialize_for_new_map(void);
/* (breakable_surfaces.c: a breakable surface of this material type broke,
and the surfaces were all made whole again, for the scripts'
breakable_surfaces_broken) */
void stubbs_functions_breakable_surface_broken(long material_type);
void stubbs_functions_breakable_surfaces_reset(void);
/* (players.c's players_respawn_coop: the scripts have co-op respawns off,
player_enable_respawn) */
boolean stubbs_functions_respawn_disabled(void);
/* (hud_messaging.c: the scripts show the help text to other players only,
show_hud_help_text_for_player) */
boolean stubbs_functions_help_text_hidden_from(short local_player_index);
/* (hud.c: Halo's show_hud_help_text, for every player) */
void stubbs_functions_help_text_shown_to_all(boolean show);
/* the disguises the AI knows (ai_set_disguise_known and the rest): the team
an actor sees a unit on (props.c's prop_new, ai.c's allegiance change: a
body the hand has taken looks like a civilian to one who doesn't know the
"possessed" disguise, and like the possessed it is to one who does), and
ai.c's ai_scripting_try_to_fight_player, which has the actors learn the
disguises of the players they see */
short stubbs_functions_prop_team(long actor_index, long unit_index, short team_index);
void stubbs_functions_disguise_fight_player(long actor_index);
/* (stubbs_possession.c: the hand took a body, or let it go: the actors
that see him see him anew) */
void stubbs_functions_disguise_unit_changed(long unit_index);
#else
/* (a console leaves Stubbs mode out, HALO_CONSOLE_NO_STUBBS in
halo_console_features.h: empty ones here) */
static __inline void stubbs_functions_action_note(short local_player_index, unsigned long unit_control_flags,
	boolean switch_grenades, boolean switch_weapons, real throttle_forward, real throttle_left)
{ (void)local_player_index; (void)unit_control_flags; (void)switch_grenades; (void)switch_weapons; (void)throttle_forward; (void)throttle_left; }
static __inline void stubbs_functions_action_reset(void) { }
static __inline void stubbs_functions_action_note_limb_tear(void) { }
static __inline void stubbs_functions_action_note_whistle(void) { }
static __inline void stubbs_functions_action_note_shove(void) { }
static __inline void stubbs_functions_action_note_shove_offered(void) { }
static __inline boolean stubbs_functions_object_cannot(long object_index, short what) { (void)object_index; (void)what; return FALSE; }
static __inline void stubbs_functions_breakable_surface_broken(long material_type) { (void)material_type; }
static __inline void stubbs_functions_breakable_surfaces_reset(void) { }
static __inline boolean stubbs_functions_respawn_disabled(void) { return FALSE; }
static __inline boolean stubbs_functions_help_text_hidden_from(short local_player_index) { (void)local_player_index; return FALSE; }
static __inline void stubbs_functions_help_text_shown_to_all(boolean show) { (void)show; }
static __inline boolean stubbs_functions_name_placed_on_demand(short object_name_index) { (void)object_name_index; return FALSE; }
static __inline void stubbs_functions_activation_pvs(unsigned long *pvs) { (void)pvs; }
static __inline void stubbs_functions_activation_initialize(void) { }
static __inline void stubbs_functions_activation_initialize_for_new_map(void) { }
static __inline short stubbs_functions_prop_team(long actor_index, long unit_index, short team_index)
{ (void)actor_index; (void)unit_index; return team_index; }
static __inline void stubbs_functions_disguise_fight_player(long actor_index) { (void)actor_index; }
static __inline void stubbs_functions_disguise_unit_changed(long unit_index) { (void)unit_index; }
#endif

#endif
