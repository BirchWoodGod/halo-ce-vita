/*
SHADOWRUN_ABILITIES.H

The Shadowrun prototype's magic and tech on its units
(port/common/modes/shadowrun/game/shadowrun_abilities.c), in Shadowrun mode only: what a
player's unit owns (its executable's unit object 0x490 on), the magic or
grenade it has selected (0x534), its essence (0xA74) and the casts.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_ABILITIES_H
#define SHADOWRUN_ABILITIES_H

/* its abilities (its unit object's 0x490 int[18], by these), its selected
slot being one more (0: the grenade) */
enum
{
	_shadowrun_magic_teleport = 0,
	_shadowrun_magic_gust,
	_shadowrun_magic_tree_of_life,
	_shadowrun_magic_resurrection,
	_shadowrun_magic_strangle,
	_shadowrun_magic_summon_elemental,
	_shadowrun_magic_spirit_animal,
	_shadowrun_magic_pillar_of_salt,
	_shadowrun_magic_ghost,
	NUMBER_OF_SHADOWRUN_ABILITIES = 18,

	/* its tech's levels (its unit object's 0x4D8 int[16], by its tech
	numbers: enhanced vision 1, smartlink 2, gecko 4, glider 6, zoom 11,
	hologram 12, hearing 13, 14) */
	NUMBER_OF_SHADOWRUN_TECH = 16,
	/* (its tech numbers, 0x162DA0's switch) */
	SHADOWRUN_TECH_ENHANCED_VISION = 1,
	SHADOWRUN_TECH_SMARTLINK = 2,
	SHADOWRUN_TECH_GECKO = 4,
	SHADOWRUN_TECH_GRAPPLE = 5,
	SHADOWRUN_TECH_GLIDER = 6,
	SHADOWRUN_TECH_ZOOM = 11,
	SHADOWRUN_TECH_HOLOGRAM = 12,
	SHADOWRUN_TECH_HEARING = 13,
};

/* a unit's abilities for this tick, at the end of unit_update (its own
executable's unit update casts and moves them there, 0x169A87 on): nothing
outside Shadowrun mode */
void shadowrun_abilities_unit_update(long unit_index);

/* the player whose magic made a creature (a summoned or raised unit: its
kills are that player's magic kills), NONE for none */
long shadowrun_abilities_creature_caster(long object_index);

/* a buy menu item's essence (its row's bar): a magic's cast cost, a
tech's held essence (its 0x87190, 0x870B0), 0 for the rest */
long shadowrun_abilities_item_essence(long player_index, long item_id);

/* the unit's melee damage effect while its Spirit Animal lasts (its
0x163B6F: the magic3 tag's 0x84), NONE otherwise */
long shadowrun_abilities_spirit_animal_melee(long unit_index);

/* a biped's physics in Shadowrun mode (its biped physics 0x152A70):
before, whether it climbs (Halo's climb-anything: its Gecko's wall walk,
off while a stun lasts); after, the ground it stood on before the tick
(its normal's up), whether it was in the air, and whether its new ground
has no material (NONE: not decided this tick) */
void shadowrun_abilities_biped_physics(long biped_index, boolean airborne, boolean *climbs);
void shadowrun_abilities_biped_physics_done(long biped_index, real last_ground_k, boolean airborne, long no_material);

/* a biped's gravity's scale in the air (its object's 0x1A4: Glider's;
1 otherwise) */
real shadowrun_abilities_gravity_scale(long biped_index);

/* a biped's eye over its feet, scaled (both builds' biped sight, 2004
0x14FF20, 2005 0x15D0E0): its camera height times its size (its race's)
times 0.8; 1 outside Shadowrun mode */
real shadowrun_abilities_camera_height_scale(long biped_index);

/* a biped's jump (its 0x1528A0): TRUE, with the direction it jumps, from
steep ground (off the wall) */
boolean shadowrun_abilities_biped_jump(long biped_index, real_plane3d const *ground_plane, real_vector3d *up);

/* once a tick, after the units (Enhanced Vision's nav points) */
void shadowrun_abilities_update(void);

/* (a local player's HUD) its elemental's name and where it stands, while
Summon Elemental is its selected slot (its 0xC99E7: summon from 0 to 4);
FALSE when that one has none */
boolean shadowrun_abilities_summon_label(short local_player_index, long summon, real_point3d *position,
	wchar_t *name, long name_size);

/* an actor's unit casts a magic (its slot: an ability's index + 1) at a
point (NULL: where it aims), as the 2005 build's AI asks its units to
(0x167570 for Strangle, 0x170900 for Teleport; shadowrun_enemies.c): made
in its next unit update (Strangle and Summon at its animation's next key
frame or end), free of essence; FALSE, nothing asked, while its
last cast lasts or cools down. And whether one does */
boolean shadowrun_abilities_actor_cast(long unit_index, long slot, real_point3d const *target);
boolean shadowrun_abilities_actor_busy(long unit_index);
/* an actor's unit that casts is counted from now (its essence comes back
from its start, as its own executable's every unit's does) */
void shadowrun_abilities_actor_prepare(long unit_index);
/* an actor's unit dashes to a point with its tech (its t1ed's dash, the
2005 build's 0x1676D0): FALSE when it has none or one lasts */
boolean shadowrun_abilities_actor_dash(long unit_index, real_point3d const *target);

/* a unit's animation reached a key frame or its end: an actor's held
Strangle or Summon is cast (its 0x1793D0) */
void shadowrun_abilities_unit_animation_event(long unit_index);

/* every unit's abilities forgotten (a new map) */
void shadowrun_abilities_reset(void);
/* a new round: summoned elementals killed (both builds' new round) */
void shadowrun_abilities_new_round(void);

/* the player's unit's: how many of an ability it has; its selected slot
(0 the grenade, an ability's index + 1); the next it has after the
selected one, as its 0x15D050 picks it (0 when none); its tech's level */
long shadowrun_abilities_count(long player_index, long ability);
long shadowrun_abilities_selected(long player_index);
long shadowrun_abilities_next(long player_index);
void shadowrun_abilities_select(long player_index, long slot);
long shadowrun_abilities_tech_level(long player_index, long tech);

/* the unit is given an ability (its 0x15CF70: one) or a tech level (its
0x162DA0 adds one, 0x162BD0 takes one): FALSE when it has the ability */
boolean shadowrun_abilities_give(long player_index, long ability);
void shadowrun_abilities_give_tech(long player_index, long tech, boolean add);

/* its anti-magic grenades (its unit object's 0x2E4, a third grenade Halo's
units have no room for) */
long shadowrun_abilities_antimagic_grenades(long player_index);
void shadowrun_abilities_add_antimagic_grenade(long player_index);

/* the player's cast button this tick (the grenade button with a magic
selected: its 0x9B810 turns it from a throw into a cast) */
void shadowrun_abilities_request_cast(long player_index);

/* its essence (its unit object's 0xA74) and its level's most (its srud's
level block, 0x400): FALSE when the player has no unit */
boolean shadowrun_abilities_essence(long player_index, real *essence, long *maximum);

/* the HUD's name of a slot (its table at 0x28F3CC + 0x18) */
char const *shadowrun_abilities_slot_name(long slot);

/* its races (the srud's 0x160 block): how many the player may pick, a
race's name, the player's, its pick (FALSE refused) */
long shadowrun_abilities_race_count(long player_index);
char const *shadowrun_abilities_race_name(long race);
long shadowrun_abilities_race(long player_index);
void shadowrun_abilities_network_set_race(long player_index, long race);
/* the spells' scenery (Strangle's thorns, Tree of Life's trees), which
the netcode does not send: the host's, each in a numbered place, and a
network client's copies of them, made, moved, sized and deleted to match
the host's word on a range of places (scenery NULL: none there) */
enum { MAXIMUM_SHADOWRUN_SPELL_SCENERY = 192 };
struct shadowrun_spell_scenery
{
	long definition_index;
	real_point3d position;
	real forward_i, forward_j;
	real scale;
};
boolean shadowrun_abilities_spell_scenery(long index, struct shadowrun_spell_scenery *scenery);
void shadowrun_abilities_network_set_spell_scenery(long index, struct shadowrun_spell_scenery const *scenery);
/* (a test plan's heads:<ticks>: each tick measured, then logged) */
void shadowrun_abilities_test_heads(boolean report);
boolean shadowrun_abilities_set_race(long player_index, long race);
/* the 2005 build's loadouts (its matg's 0x600 block): their count, a name,
one given to a player, the console's cheats_loadout */
long shadowrun_abilities_loadout_count(void);
/* the slots' tech (2005): on and not turned off, a slot's press, its name */
boolean shadowrun_abilities_tech_on(long player_index, long tech);
/* Smartlink's: the player's weapon's spread scale (1 without) */
real shadowrun_abilities_weapon_error_scale(long player_index, long weapon_index);
/* a magic or tech pickup touched: given and gone (TRUE: it was one) */
boolean shadowrun_abilities_touch_item(long player_index, long item_index);
/* "ai_drop_equipment_when_dead <ai> <5 health | 7 teleport>" */
boolean shadowrun_abilities_drop_command(char const *arguments);
/* the 2005 campaign's dynamic difficulty: a globals' difficulty value
scaled (its levels' values below and at the difficulty), and the console's
game_difficulty_set_ratio / game_difficulty_get_ratio */
real shadowrun_abilities_difficulty_scale(real value, real lower, real upper);
boolean shadowrun_abilities_difficulty_command(char const *command, char const *arguments);
void shadowrun_abilities_use_tech(long player_index, long tech);
char const *shadowrun_abilities_tech_name(long tech);
char const *shadowrun_abilities_loadout_name(long loadout);
boolean shadowrun_abilities_apply_loadout(long player_index, long loadout);
boolean shadowrun_abilities_loadout_command(char const *arguments);
long shadowrun_abilities_loadout_count(void);
boolean shadowrun_abilities_spawn_command(char const *arguments);
boolean shadowrun_abilities_recording_command(char const *arguments);

/* the Guide's SHADOWRUN page's EXTRAS: the unused content's console
commands as rows, a pick and a press (0 rows outside Shadowrun mode) */
enum
{
	_shadowrun_extra_loadout,
	_shadowrun_extra_enemies,
	_shadowrun_extra_recording,
	_shadowrun_extra_item,
	_shadowrun_extra_teleport,
	NUMBER_OF_SHADOWRUN_EXTRAS
};

short shadowrun_extras_count(void);
/* its page key ("@sr_loadout"), label, A's word */
char const *shadowrun_extras_key(short extra);
char const *shadowrun_extras_label(short extra);
char const *shadowrun_extras_word(short extra);
/* the pick shown; why it can't be used now (NULL: it can) */
void shadowrun_extras_value(short extra, char *text, int size);
char const *shadowrun_extras_note(short extra);
/* the pick stepped (left -1, right 1); A: done, a word to show (or NULL) */
void shadowrun_extras_step(short extra, short direction);
char const *shadowrun_extras_do(short extra);

#endif
