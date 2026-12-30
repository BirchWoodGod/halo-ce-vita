/*
H2_PLAYER_BODY.H

port: a Halo 2 level's players as bodies in the physics world, for measuring
(h2_player_body.c). Off unless HALO_H2_PLAYER_BODY is set.
*/

#ifndef __H2_PLAYER_BODY_H
#define __H2_PLAYER_BODY_H

/* (ragdolls_props.c, around each step of the props' world) the pills put
where the players are, and what the step did to them read back */
void h2_player_bodies_before_step(void);
void h2_player_bodies_after_step(void);
/* (h2_jolt_hull.c, each tick after the props and hulls) the world stepped
if nothing else stepped it this tick */
void h2_player_bodies_tick(void);

#endif
