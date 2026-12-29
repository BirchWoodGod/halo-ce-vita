/*
STUBBS_LOOKS.H

Stubbs mode's looks (port/common/modes/stubbs/game/stubbs_looks.c): what its maps' tags
need, beyond their layouts, to be drawn as the retail game drew them. Called
only in Stubbs mode.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef STUBBS_LOOKS_H
#define STUBBS_LOOKS_H

/* (HALO_CONSOLE_NO_STUBBS: which build has Stubbs mode, read here so
every unit sees the same side of the switch) */
#include "halo_console_features.h"

struct render_camera;
struct shader;

#ifndef HALO_CONSOLE_NO_STUBBS
/* Stubbs's tags just read and converted (cache_files.c, after
stubbs_mode_convert_tags): what the looks need noted or rewritten; nothing
outside Stubbs mode */
void stubbs_looks_convert_tags(void *tag_cache, unsigned long tag_data_size);

/* the image effect (imef tag index) a unit's (bipd or vehi tag index) HUD
interface names, read before any conversion: NONE for none */
long stubbs_looks_unit_image_effect(long unit_definition_index);

/* a scenery definition (scen tag index) that names a vegetation (vege tag
index), noted as the tags load (stubbs_vegetation.c); and none, for a new
map */
void stubbs_vegetation_note(long scenery_index, long vegetation_index);
void stubbs_vegetation_reset(void);

/* draws the vegetation (b10's corn) around each placed scenery that names
one (render_objects.c, with the objects): nothing outside Stubbs mode */
void stubbs_vegetation_render(void);

/* whether an object is lit where its body is (a unit: at its first node,
the pelvis) rather than at its origin, and refreshed as it moves
(object_lights.c, render_objects.c); and that point */
boolean stubbs_looks_object_lit_at_body(long object_index);
void stubbs_looks_object_body_point(long object_index, union real_point3d *point);

/* a new map's tags: the image effect the scripts left is cleared
(stubbs_image_effects.c) */
void stubbs_image_effects_reset(void);

/* the scripts' video camera, a TV's feed: (camera_video_set <point>) puts
it at a cutscene camera point and turns it on, (camera_video_enable
<boolean>) turns it on or off (stubbs_functions.c). While it is on, a
surface of the map's that is a mirror with a transparent generic shader is
a TV: the view from the camera is drawn for it (render.c) where a mirror's
would be, and its shader's maps marked as video's show that view
(rasterizer_xbox_transparent_geometry.c) */
void stubbs_looks_video_set(short camera_point_index);
void stubbs_looks_video_enable(boolean enabled);
boolean stubbs_looks_video_enabled(void);
/* a camera given the video camera's position, facing and field of view */
void stubbs_looks_video_camera(struct render_camera *camera);
/* the detail level (0 super low to 4 super high) of the model models.c
draws next, NONE once it is drawn; and a model shader's draw
(rasterizer_xbox_models.c), with its bump map lit for each pixel where the
retail game draws it so, until the end (the bgfx renderer's) */
void stubbs_looks_model_detail_level(short detail_level);
void stubbs_looks_model_shader_begin(struct shader const *shader, short shader_permutation_index);
void stubbs_looks_model_shader_end(void);

/* Stubbs's vector palette, its paletted bump maps' (256 colors), which the
renderer gives every texture stage in Stubbs mode (rasterizer_xbox.c) */
unsigned long const *stubbs_looks_vector_palette(void);
#else
static __inline void stubbs_looks_convert_tags(void *tag_cache, unsigned long tag_data_size) { (void)tag_cache; (void)tag_data_size; }
static __inline long stubbs_looks_unit_image_effect(long unit_definition_index) { (void)unit_definition_index; return -1; }
static __inline void stubbs_image_effects_reset(void) { }
static __inline void stubbs_looks_video_set(short camera_point_index) { (void)camera_point_index; }
static __inline void stubbs_looks_video_enable(boolean enabled) { (void)enabled; }
static __inline boolean stubbs_looks_video_enabled(void) { return FALSE; }
static __inline void stubbs_looks_video_camera(struct render_camera *camera) { (void)camera; }
static __inline unsigned long const *stubbs_looks_vector_palette(void) { return NULL; }
static __inline void stubbs_vegetation_note(long scenery_index, long vegetation_index) { (void)scenery_index; (void)vegetation_index; }
static __inline void stubbs_vegetation_reset(void) { }
static __inline void stubbs_vegetation_render(void) { }
static __inline boolean stubbs_looks_object_lit_at_body(long object_index) { (void)object_index; return FALSE; }
static __inline void stubbs_looks_object_body_point(long object_index, union real_point3d *point) { (void)object_index; (void)point; }
static __inline void stubbs_looks_model_detail_level(short detail_level) { (void)detail_level; }
static __inline void stubbs_looks_model_shader_begin(struct shader const *shader, short shader_permutation_index)
{
	(void)shader;
	(void)shader_permutation_index;
}
static __inline void stubbs_looks_model_shader_end(void) { }
#endif

#endif
