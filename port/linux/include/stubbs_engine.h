/*
STUBBS_ENGINE.H

Stubbs the Zombie's engine systems (port/common/modes/stubbs/game/stubbs_engine.c): his
special attacks (the hand first) and the two units a Stubbs player has, his
own body (the origin) and the one he drives now (his hand, or a human the
hand has taken). Called only in Stubbs mode (stubbs_mode_active), so Halo
never reaches any of it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef STUBBS_ENGINE_H
#define STUBBS_ENGINE_H

/* (HALO_CONSOLE_NO_STUBBS: which build has Stubbs mode, read here so
every unit sees the same side of the switch) */
#include "halo_console_features.h"

/* (a stick's throttle: real_math.h) */
union real_vector2d;

/* Stubbs's special attacks, as his unit definition lists them */
enum
{
	_stubbs_special_attack_flatulence = 0,
	_stubbs_special_attack_gut_grenade,
	_stubbs_special_attack_hand,
	_stubbs_special_attack_head,
};

/* the most special attacks a unit definition has read here (Stubbs: 4) */
#define STUBBS_MAXIMUM_SPECIAL_ATTACKS 8

/* a special attack as a unit definition has it (Stubbs's layout: 0x170
bytes each, its block at 0x33C): the object it throws (NONE for none: the
flatulence), that object's group ('bipd' the hand, 'vehi' the head, 'proj'
the gut grenade), its ready and throw effects, its speed in world units a
second, how many of the unit's count one use takes, and the count a new
unit starts with (Stubbs's hand 1, his head 0: the scripts set the rest
with unit_special_attack_set_count) */
struct stubbs_special_attack
{
	long object_definition_index;
	unsigned long object_group;
	long ready_effect_index;
	long throw_effect_index;
	/* the effect as the part the attack took grows back (NONE for none) */
	long regrow_effect_index;
	real speed;
	short cost;
	short initial_count;
	/* the most a unit can hold (0: the unit never has this attack, and
	its HUD never shows it) */
	short maximum_count;
	/* seconds of brains credit for one more (0: none this way) */
	real regeneration_period;
	/* the region of the thrower's model the attack takes away while its
	object is out ("armleft" the hand, "head" the head; empty: none), and
	the marker the object leaves from ("melee" the gut grenade) */
	char region_name[32];
	char marker_name[32];
};

#ifndef HALO_CONSOLE_NO_STUBBS

/* a local player's thrown hand (NONE when it is on Stubbs's arm) */
long stubbs_engine_hand_unit(short local_player_index);

/* whether a unit is one of the thrown bipeds a player drives (the hand):
it has no mouth to eat with, only a head to take (stubbs_horde.c) */
boolean stubbs_engine_unit_is_thrown(long unit_index);

/* possession (its own file) tells the hand system the hand now rides
unit_index, the body the player was given: it is his until it dies or
black is pressed, and then the hand comes home and the player is back in
Stubbs (what becomes of the body is possession's own business) */
void stubbs_engine_hand_rides(short local_player_index, long unit_index);

/* a Stubbs unit definition (bipd or vehi) about to be rewritten in Halo's
layout (stubbs_mode.c): its special attacks noted first, since Halo's
layout has no room for them. The first one of a map forgets the last map's
hands and bodies */
void stubbs_engine_note_unit_definition(void const *tag_instance, void const *definition,
	void const *tag_cache, unsigned long tag_data_size);

/* a map's tags about to be converted (stubbs_mode_convert_tags): its first
unit definition starts the lists afresh. Each map's, even with no player's
input between them (the menus' map, then a level) */
void stubbs_engine_tags_new_map(void);

/* the special attack counts and each local player's body, hand and throw
live in the game state, so a checkpoint put back or a saved game loaded has
them as they were (game.c: game_initialize makes the room, Stubbs mode
only; each new map starts them over) */
void stubbs_engine_state_initialize(void);
void stubbs_engine_state_initialize_for_new_map(void);

/* a local player's input of a frame (player_control.c's
handle_one_player_input) is only noted; stubbs_engine_update, once a game
tick (game.c), acts on what was pressed since the last one: the hand
thrown, recalled or put on a human's head, a throw leaving at its key frame
and the head steered. So none of it depends on the frame rate. hand_button is the hand's bit among the player control flags (Halo's
switch grenades: black by default) and flatulence_button his flatulence's
(Halo's switch weapon: B by default), both taken out of them (the second
only in a body with flatulence: a possessed human's is still Halo's). The
gut grenade and the head come from the unit control flags: the grenade
(left trigger; again sets it off) and the flashlight (white; again while
rolling it blows it up). His jump is Halo's (A). The head rolls by the
stick (throttle) the way the camera faces */
void stubbs_engine_player_input(short local_player_index, unsigned long *player_control_flags,
	unsigned long hand_button, unsigned long flatulence_button, unsigned long *unit_control_flags,
	union real_vector2d const *throttle);
void stubbs_engine_update(void);

/* one of a unit's animations by its weapon class slot, played over its legs
(stubbs_mode.c puts Stubbs's own moves in slots Halo's bipeds have but never
play on their own): the ticks to its key frame, or NONE when the unit has
no such animation (stubbs_horde.c's whistle and shove) */
short stubbs_engine_unit_play_class_animation(long unit_index, short slot);

/* a player's unit died (units.c): TRUE when it was the hand or a body the
hand rides, and the player is back in Stubbs's body (the player doesn't
die) */
boolean stubbs_engine_player_unit_died(long unit_index, long player_index);

/* for the script functions (stubbs_functions.c): a player's body
(player_origin), (unit_special_attack <unit> <index>), the special
attack counts and (player_move_origin <from> <to>). A script's special
attack is any of the four: at once, or animated (unit_special_attack_animated:
the unit's own animation plays and a thrown one leaves at its key frame, as
when the player presses the button). The count does not hold it back */
long stubbs_engine_player_origin_unit(long player_index);
boolean stubbs_engine_special_attack(long unit_index, short special_attack, boolean animated);
short stubbs_engine_special_attack_get_count(long unit_index, short special_attack);

/* the most of one a unit can hold (0 for an attack it never has) */
short stubbs_engine_special_attack_get_maximum(long unit_index, short special_attack);

/* brains eaten (stubbs_horde.c): the victim's credit goes toward every
attack that regenerates, one more each time it adds up to the attack's
period */
void stubbs_engine_special_attack_credit(long unit_index, real credit);
void stubbs_engine_special_attack_set_count(long unit_index, short special_attack, short count);
void stubbs_engine_player_move_origin(long from_unit_index, long to_unit_index);
/* an animation's effect where Halo would play its sound, this frame (state:
before it advances; units.c): Stubbs's graphs name effects there
(stubbs_mode.c keeps them) */
struct animation_state;
void stubbs_engine_animation_effect(long object_index, long animation_graph_index, struct animation_state const *state);

#else
/* (a console leaves Stubbs mode out: each hook is an empty one here) */
static __inline long stubbs_engine_hand_unit(short local_player_index) { (void)local_player_index; return NONE; }
static __inline boolean stubbs_engine_unit_is_thrown(long unit_index) { (void)unit_index; return FALSE; }
static __inline void stubbs_engine_special_attack_credit(long unit_index, real credit) { (void)unit_index; (void)credit; }
static __inline void stubbs_engine_hand_rides(short local_player_index, long unit_index)
{ (void)local_player_index; (void)unit_index; }
static __inline void stubbs_engine_note_unit_definition(void const *tag_instance, void const *definition,
	void const *tag_cache, unsigned long tag_data_size)
{ (void)tag_instance; (void)definition; (void)tag_cache; (void)tag_data_size; }
static __inline void stubbs_engine_tags_new_map(void) { }
static __inline void stubbs_engine_state_initialize(void) { }
static __inline void stubbs_engine_state_initialize_for_new_map(void) { }
static __inline void stubbs_engine_player_input(short local_player_index, unsigned long *player_control_flags,
	unsigned long hand_button, unsigned long flatulence_button, unsigned long *unit_control_flags,
	union real_vector2d const *throttle)
{ (void)local_player_index; (void)player_control_flags; (void)hand_button; (void)flatulence_button; (void)unit_control_flags; (void)throttle; }
static __inline void stubbs_engine_update(void) { }
static __inline short stubbs_engine_unit_play_class_animation(long unit_index, short slot)
{ (void)unit_index; (void)slot; return NONE; }
static __inline boolean stubbs_engine_player_unit_died(long unit_index, long player_index)
{ (void)unit_index; (void)player_index; return FALSE; }
static __inline boolean stubbs_engine_special_attack(long unit_index, short special_attack, boolean animated)
{ (void)unit_index; (void)special_attack; (void)animated; return FALSE; }
static __inline short stubbs_engine_special_attack_get_count(long unit_index, short special_attack)
{ (void)unit_index; (void)special_attack; return 0; }
static __inline void stubbs_engine_special_attack_set_count(long unit_index, short special_attack, short count)
{ (void)unit_index; (void)special_attack; (void)count; }
static __inline void stubbs_engine_player_move_origin(long from_unit_index, long to_unit_index)
{ (void)from_unit_index; (void)to_unit_index; }
static __inline long stubbs_engine_player_origin_unit(long player_index) { (void)player_index; return NONE; }
struct animation_state;
static __inline void stubbs_engine_animation_effect(long object_index, long animation_graph_index,
	struct animation_state const *state)
{ (void)object_index; (void)animation_graph_index; (void)state; }
#endif

#endif
