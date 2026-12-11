/*
H3_SPEC_RULES.H

port: Halo 3's gameplay rules from the written Halo 3 behaviour specs
("spec h3/<file> <rule>"), h3_spec_rules.c says each; on a Halo 3 level only.
*/

#ifndef __H3_SPEC_RULES_H
#define __H3_SPEC_RULES_H

/* a Halo 3 level is played and HALO_H3_SPEC_RULES is not 0 */
boolean h3_spec_rules(void);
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

#endif
