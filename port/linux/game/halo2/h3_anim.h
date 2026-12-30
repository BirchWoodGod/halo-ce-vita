/*
H3_ANIM.H

port: Halo 3's animation rules that change play (h3_anim.c: the rules, the
switch HALO_H3_ANIM_SPEC and the animation trace HALO_H3_ANIM_TRACE).
*/

#ifndef __H3_ANIM_H
#define __H3_ANIM_H

/* the rules are on: a Halo 3 level, HALO_H3_ANIM_SPEC not 0 */
boolean h3_anim_spec(void);

/* each tick (h3_equipment_update): the rules' bookkeeping, the trace */
void h3_anim_update(void);

/* "@equip an ...": TRUE if it was one */
boolean h3_anim_test_command(char const *command);

#endif
