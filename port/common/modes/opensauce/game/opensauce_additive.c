/*
OPENSAUCE_ADDITIVE.C

OpenSauce's extras for its players (opensauce_additive.h), on while an
OpenSauce map is loaded, each with a player setting:

- the weapon position: OpenSauce's game (Kornner Studios, GPL-3.0-or-later:
  Halo1_CE/Objects/Objects.WeaponSettings.inl and its in-game menu's
  weapon sliders) moves the first-person weapon along the camera, forward,
  right and up, by up to a world unit each way, before it is drawn. Here
  the same, from display.opensauce_weapon_forward, _right and _up, one
  position for every weapon. Only what is drawn moves: where shots come
  from, and anything the game keeps, is the unit's, as before.
- the motion blur: OpenSauce's post-processing's own (its MotionBlur
  system and PP_MotionBlur.fx), off unless the player turns it on, with its
  blur amount, 0 to 5, 1 at first. The scene is blurred along the camera's
  motion since the last frame before anything alpha blended or the weapon
  is drawn, its middle kept sharper while the player has control on foot
  (opensauce_postprocess.c, and both renderers' passes). Only what is drawn
  changes.

The code is this game's; OpenSauce's is read for what it does.
*/

#include "cseries.h"
#include "opensauce_additive.h"

#ifdef OPENSAUCE_ADDITIVE

#include "opensauce.h"
#include "render/render_cameras.h"
#include "../../../../linux/src/port_config.h"

/* ---------- constants */

/* (OpenSauce's sliders' range, a world unit each way) */
#define OPENSAUCE_ADDITIVE_MAXIMUM_WEAPON_OFFSET 1.0f
/* (its motion blur's slider: 0 to 5) */
#define OPENSAUCE_ADDITIVE_MAXIMUM_BLUR_AMOUNT 5.0f

/* ---------- private code */

static real opensauce_additive_weapon_setting(
	char const *name)
{
	return (real)PIN(config_real(name), -OPENSAUCE_ADDITIVE_MAXIMUM_WEAPON_OFFSET,
		OPENSAUCE_ADDITIVE_MAXIMUM_WEAPON_OFFSET);
}

/* ---------- public code */

void opensauce_additive_first_person_offset(
	struct real_matrix4x3 *node_matrices,
	short node_count,
	struct render_camera const *camera)
{
	real forward;
	real right;
	real up;
	real_vector3d left;
	real_vector3d offset;
	short node_index;

	if (!opensauce_map_active() || !node_matrices || node_count <= 0)
		return;
	forward = opensauce_additive_weapon_setting("display.opensauce_weapon_forward");
	right = opensauce_additive_weapon_setting("display.opensauce_weapon_right");
	up = opensauce_additive_weapon_setting("display.opensauce_weapon_up");
	if (forward == 0.0f && right == 0.0f && up == 0.0f)
		return;
	/* (left, as the game's matrices have it: up across forward) */
	left.i = camera->up.j * camera->forward.k - camera->up.k * camera->forward.j;
	left.j = camera->up.k * camera->forward.i - camera->up.i * camera->forward.k;
	left.k = camera->up.i * camera->forward.j - camera->up.j * camera->forward.i;
	offset.i = camera->forward.i * forward - left.i * right + camera->up.i * up;
	offset.j = camera->forward.j * forward - left.j * right + camera->up.j * up;
	offset.k = camera->forward.k * forward - left.k * right + camera->up.k * up;
	for (node_index = 0; node_index < node_count; node_index++)
	{
		node_matrices[node_index].position.x += offset.i;
		node_matrices[node_index].position.y += offset.j;
		node_matrices[node_index].position.z += offset.k;
	}
}

real opensauce_additive_motion_blur_amount(
	void)
{
	if (!opensauce_map_active() || !config_boolean("display.opensauce_motion_blur"))
		return 0.0f;
	return (real)PIN(config_real("display.opensauce_motion_blur_amount"), 0.0f, OPENSAUCE_ADDITIVE_MAXIMUM_BLUR_AMOUNT);
}

#endif
