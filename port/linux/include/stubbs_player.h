/*
STUBBS_PLAYER.H

Stubbs mode's player: the camera behind Stubbs and his HUD
(port/common/modes/stubbs/game/stubbs_player.c), and the image effects of the scripts'
image_effect_* functions (port/common/modes/stubbs/game/stubbs_image_effects.c). Each
hook is called only in Stubbs mode (stubbs_mode_active); until a body is
written, each does nothing.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef STUBBS_PLAYER_H
#define STUBBS_PLAYER_H

/* (HALO_CONSOLE_NO_STUBBS: which build has Stubbs mode, read here so
every unit sees the same side of the switch) */
#include "halo_console_features.h"

/* ---------- stubbs_player.c */

#ifndef HALO_CONSOLE_NO_STUBBS
/* the perspective a unit is seen from (director.c's
director_desired_perspective, beside MCC's weapon cameras): TRUE when it is
Stubbs's own, *perspective set (a director_perspective) and the camera
following; FALSE for now, the perspective left as Halo chose it. The same
answer serves drawing and aiming (aiming is simulated) */
boolean stubbs_player_camera_following(long unit_index, short *perspective);

/* the player's melee button pressed when Halo would not swing (bipeds.c):
TRUE when Stubbs's blow started, *ticks the blow's length and *attack_tick
the tick (counted down) its damage is done; FALSE leaves it to Halo (no
melee) */
boolean stubbs_player_melee_begin(long biped_index, short *ticks, short *attack_tick);

/* a Stubbs player's melee button each tick of his blow (bipeds.c), and
whether the blow has landed: pressed again once it has, the combo's next
blow follows it. stubbs_player_melee_queued answers once whether one is
to follow (bipeds.c, the blow over) */
void stubbs_player_melee_during_blow(long biped_index, boolean pressed, boolean landed);
boolean stubbs_player_melee_queued(long biped_index);

/* the damage effect of a Stubbs player's blow (units.c's
unit_cause_player_melee_damage): his combo's blow's own, else his unit's
melee damage (NONE for none) */
long stubbs_player_melee_damage(long unit_index);

/* a unit definition as Stubbs mode rewrites a map's tags, still in
Stubbs's layout (stubbs_mode.c): his combo's blows' damage noted */
void stubbs_player_note_unit_definition(void const *tag_instance, void const *definition,
	void const *tag_cache, unsigned long tag_data_size);

/* a player's biped about to move (bipeds.c, *state_desired its move
state): TRUE with *state_desired his sprint state while the player holds
the crouch button and the unit has a sprint animation */
boolean stubbs_player_sprint(long biped_index, short *state_desired);

/* whether a biped's crouch button never crouches it (bipeds.c): a Stubbs
player's is his sprint */
boolean stubbs_player_never_crouches(long biped_index);

/* the Halo icon type to draw for a Stubbs map's HUD message icon
(hud_messaging.c): his flatulence, hand and head buttons in place of the
three Halo icons his maps use for them */
short stubbs_player_hud_message_icon(short icon);

/* Controls Setup's name for one of Halo's actions (controls_screen.c): in
Stubbs mode, what the button does for Stubbs where that is something else
(JUMP is his FLATULENCE); the same name otherwise */
char const *stubbs_player_control_title(char const *title);

/* draws a living player's Stubbs HUD over Halo's (hud.c's hud_draw_screen,
inside the HUD's begin and end): nothing for now */
void stubbs_player_hud_draw(short local_player_index, long unit_index);

/* the script function (hud_show_special_attack <short> <boolean>)
(stubbs_functions.c): nothing for now */
void stubbs_player_hud_show_special_attack(short special_attack, boolean show);

/* which attacks are shown lives in the game state (game.c: game_initialize
makes the room, Stubbs mode only; each new map starts it over) */
void stubbs_player_hud_state_initialize(void);
void stubbs_player_hud_state_initialize_for_new_map(void);

/* a new map's tags (stubbs_mode_convert_tags): no special attack shown
until its scripts show one */
void stubbs_player_tags_new_map(void);

/* ---------- stubbs_image_effects.c */

/* the script functions (image_effect_set <name>), (image_effect_start_blend
<name> <seconds>) and (image_effect_end) (stubbs_functions.c): nothing for
now */
void stubbs_image_effect_set(char const *name);
void stubbs_image_effect_start_blend(char const *name, real seconds);
void stubbs_image_effect_end(void);

/* draws the image effect over a player's 3D view (render.c, after the lens
flares, before the antialiasing and the HUD): nothing for now */
void stubbs_image_effects_render(short local_player_index);

#else
/* (a console leaves Stubbs mode out, HALO_CONSOLE_NO_STUBBS in
halo_console_features.h, and may not build this part's file: each hook
is an empty one here) */
static __inline boolean stubbs_player_camera_following(long unit_index, short *perspective) { (void)unit_index; (void)perspective; return FALSE; }
static __inline boolean stubbs_player_melee_begin(long biped_index, short *ticks, short *attack_tick) { (void)biped_index; (void)ticks; (void)attack_tick; return FALSE; }
static __inline void stubbs_player_melee_during_blow(long biped_index, boolean pressed, boolean landed)
{ (void)biped_index; (void)pressed; (void)landed; }
static __inline boolean stubbs_player_melee_queued(long biped_index) { (void)biped_index; return FALSE; }
static __inline long stubbs_player_melee_damage(long unit_index) { (void)unit_index; return -1; }
static __inline void stubbs_player_note_unit_definition(void const *tag_instance, void const *definition,
	void const *tag_cache, unsigned long tag_data_size)
{ (void)tag_instance; (void)definition; (void)tag_cache; (void)tag_data_size; }
static __inline boolean stubbs_player_sprint(long biped_index, short *state_desired) { (void)biped_index; (void)state_desired; return FALSE; }
static __inline boolean stubbs_player_never_crouches(long biped_index) { (void)biped_index; return FALSE; }
static __inline short stubbs_player_hud_message_icon(short icon) { return icon; }
static __inline char const *stubbs_player_control_title(char const *title) { return title; }
static __inline void stubbs_player_hud_draw(short local_player_index, long unit_index) { (void)local_player_index; (void)unit_index; }
static __inline void stubbs_player_hud_show_special_attack(short special_attack, boolean show) { (void)special_attack; (void)show; }
static __inline void stubbs_player_tags_new_map(void) { }
static __inline void stubbs_player_hud_state_initialize(void) { }
static __inline void stubbs_player_hud_state_initialize_for_new_map(void) { }
static __inline void stubbs_image_effect_set(char const *name) { (void)name; }
static __inline void stubbs_image_effect_start_blend(char const *name, real seconds) { (void)name; (void)seconds; }
static __inline void stubbs_image_effect_end(void) { }
static __inline void stubbs_image_effects_render(short local_player_index) { (void)local_player_index; }
#endif

#endif
