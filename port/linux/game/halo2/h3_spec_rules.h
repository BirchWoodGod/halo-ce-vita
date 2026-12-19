/*
H3_SPEC_RULES.H

port: Halo 3's gameplay rules from the written Halo 3 behaviour specs
("spec h3/<file> <rule>"), h3_spec_rules.c says each; on a Halo 3 level only.
*/

#ifndef __H3_SPEC_RULES_H
#define __H3_SPEC_RULES_H

/* a Halo 3 level is played and HALO_H3_SPEC_RULES is not 0 */
boolean h3_spec_rules(void);
/* (build round 9, the h3-build6 audit's L-6) a number that changes with every
game state load - a checkpoint revert, a core load (saved games/game_state.c's
after-load procs call h3_spec_game_state_loaded): the spec rules' own tables
(weapons, semi-automatic pace, grenade fuses, AI rule state) are outside the
saved game and are forgotten when it changes */
unsigned long h3_spec_load_epoch(void);
/* (build round 9) HALO_H3_SPEC_ROUND9=0: every change of the weapons round 9
undone - Milestone B.1's rules (with HALO_H3_SPEC_DAMAGE_TABLE=0, B.1's
default, its game exactly): the armor class from the general armor only,
the shotgun's 2..4 falloff (and PELLETS without it), the laser counted from
the press, a tap firing, its made beam's damage, RELEASE for every automatic
weapon, PRESS 3, the Brute blow on bipeds on foot whatever the Brute holds,
the rule tables kept through a load. Default 1 */
boolean h3_spec_round9(void);
void h3_spec_game_state_loaded(void);
/* ... and it is a multiplayer game */
boolean h3_spec_multiplayer(void);
boolean h3_spec_explosions(void);
/* the damage effect stops at the shield: no spill-over into the body */
boolean h3_spec_damage_stops_at_shield(long definition_index);
/* the point of the object an explosion's distance is measured to */
real h3_spec_explosion_capsule(long object_index, real_point3d const *epicenter, real_point3d *point);
/* an explosion's multiplier on an object whose body surface is this near (the spike zone), 1 none */
real h3_spec_explosion_spike_object(long object_index, long definition_index, real distance);
void h3_spec_explosion_spike_done(void);
/* no falling damage */
boolean h3_spec_no_falling_damage(void);

/* (build round 6, spec h3/data-weapons.md DW-2, data-characters.md DC-2) a
made Halo 3 damage effect's multipliers on the damage table's armor classes
(struct h2_class_modifiers' layout at H2_CLASS_MODIFIERS_OFFSET, this magic),
and a Halo 3 character's body material's class (damage_resistance_material:
body_unused[0] this magic, body_unused[1] the class) */
#define H3_CLASS_MODIFIERS_MAGIC 0x68336D63UL   /* 'h3mc' */
#define H3_ARMOR_CLASS_MAGIC 0x68336163UL       /* 'h3ac' */

#endif
