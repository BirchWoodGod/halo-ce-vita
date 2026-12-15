/*
OPENSAUCE_ADDITIVE.H

OpenSauce's extras for its players (port/linux/game/opensauce_additive.c):
what OpenSauce's game offered beyond a map's own tags, here switched on only
while an OpenSauce map is loaded, each a player setting that can turn it off.
Nothing here is used for any other map.
*/

#ifndef OPENSAUCE_ADDITIVE_H
#define OPENSAUCE_ADDITIVE_H

/* (the builds that play OpenSauce maps: Custom Edition's, not a console's) */
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE)

#define OPENSAUCE_ADDITIVE

struct real_matrix4x3;
struct render_camera;

/* the first-person weapon's nodes moved by the player's weapon position
(display.opensauce_weapon_forward, _right, _up), along the camera, on an
OpenSauce map, as OpenSauce's weapon view did; what is drawn only */
void opensauce_additive_first_person_offset(struct real_matrix4x3 *node_matrices, short node_count,
	struct render_camera const *camera);

#else

#define opensauce_additive_first_person_offset(node_matrices, node_count, camera) \
	((void)(node_matrices), (void)(node_count), (void)(camera))

#endif

#endif
