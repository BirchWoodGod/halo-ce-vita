/*
H3_SOUND1.H

Halo 3's sound played natively on a Halo 3 level (h3_sound1.c, from the
original game's sound rules): Halo 3's own sound tags
(snd!) and looping sounds (lsnd) read from the player's Xbox 360 map, their
XMA2 decoded at their own rate and channels (FFmpeg, the repo's decoder),
played through the port's DirectSound voices (dsound_sdl.c: 3D, stereo or 5.1,
LFE) at the tags' gains - the level's ambience bed, its sound scenery, the
mission scripts' sounds, music and dialogue, and the weapons' own sounds.

HALO_H3_SOUND1=0: none of it - Halo 3 levels sound as before (h3_sound.c's
stand-in table).
*/

#ifndef __H3_SOUND1_H
#define __H3_SOUND1_H

#include "cseries.h"

struct h3_cache;
struct sound_source;

/* the switch (HALO_H3_SOUND1, default on) */
boolean h3_sound1_wanted(void);
/* (h3_sound.c's decoding thread) the shared map's reads held apart from this one's */
void h3_sound1_cache_lock(
	boolean take);
/* whether it plays now (a Halo 3 level loaded with it on) */
boolean h3_sound1_active(void);

/* a Halo 3 level's map open (h3_sound.c gives its cache; it stays open
until h3_sound1_level_unloaded) */
void h3_sound1_level_loaded(
	struct h3_cache *cache,
	char const *map_name);
void h3_sound1_level_unloaded(void);

/* every frame (game_sound_update's HALO2 hook, through h2_sounds_update) */
void h3_sound1_update(
	real dt);

/* (sound_manager.c's sound_new_impulse, HALO2 hook) a Custom Edition sound
the engine starts on a Halo 3 level: TRUE when Halo 3's own plays for it
here (or none should), the engine's then kept silent */
boolean h3_sound1_ce_impulse(
	long definition_index,
	struct sound_source const *source,
	long source_identifier);

/* (hud_unit.c, HALO2 hook) the states of the player's shield the unit HUD
latches its sounds to (1 recharging, 2 hit, 4 low, 8 empty): the sounds
Halo 3's HUD globals give the unit's biped's HUD for them play; FALSE when
the files tell none (the engine's own HUD sounds play then) */
boolean h3_sound1_hud_sounds(
	long unit_index,
	unsigned long states);

/* (bipeds.c, items.c, projectiles.c, HALO2 hooks) Halo 3's own sounds of a
biped's step (this engine's footstep events 0-5), a weapon landing and a
round hitting, from the objects' material effects and the surface's global
material, as the original picks them; the engine's own stand-ins for these
are kept silent by h3_sound1_ce_impulse */
struct collision_result;
union real_point3d;
void h3_sound1_footstep(
	long biped_index,
	short event_index,
	union real_point3d const *point);
void h3_sound1_item_landed(
	long item_index,
	struct collision_result const *collision,
	float scale);
void h3_sound1_melee_hit(
	long unit_index,
	short material_type);
void h3_sound1_projectile_hit(
	long projectile_index,
	struct collision_result const *collision,
	short response);

/* (vehicles.c, HALO2 hook; h2_vehicle_physics.c) a vehicle's hull hitting
something (its speed change in an update, world units an update), and one
of its points touching this update - a wheel's speed over the ground and
sideways slip past its threshold, or the body's speed and the hull point's
speed along the surface (world units a second) -: Halo 3's collision,
rolling and grinding sounds from the
vehicle's material effects; (particles.c, HALO2 hook) a particle hitting
the structure: its Halo 3 particle's collision attachments, the first time */
union real_vector3d;
void h3_sound1_vehicle_crash(
	long vehicle_index,
	union real_point3d const *point,
	union real_vector3d const *normal,
	float speed);
void h3_sound1_vehicle_contact(
	long vehicle_index,
	union real_point3d const *point,
	long object_index,
	short material_index,
	short material_type,
	float speed,
	float slip,
	boolean wheel);
void h3_sound1_particle_collision(
	long definition_index,
	long particle_index,
	union real_point3d const *point,
	union real_vector3d const *normal,
	union real_vector3d const *velocity,
	short material_type);

/* (weapons.c, HALO2 hook) a weapon's round: kind 0 fired, 1 misfired, 2 empty */
void h3_sound1_weapon_round(
	long weapon_index,
	short trigger_index,
	short kind);

/* (weapons.c's reload, units.c's melee, HALO2 hooks) a weapon's (or a
unit's weapon's) own sound of that class: 6 reload, 11 melee */
void h3_sound1_unit_event(
	long object_index,
	short sound_class);

/* (h3_vehicle_stall.c) a looping sound whose tag's name ends in name begun
on an object: its loop (NONE: no such sound, or nothing plays here); and
that loop stopped (its out played), if it is still that object's */
long h3_sound1_object_loop_start(
	char const *name,
	long object_index);
void h3_sound1_object_loop_stop(
	long loop,
	long object_index);

/* ---------- the mission scripts (h3_campaign.c) */

/* (h3_campaign.c's checkpoint_take / checkpoint_restore / campaign_start)
the scripts' sound kept with the walker's checkpoint and put back with it:
H3_SOUND1_CHECKPOINT_TAKE the sound clock, the scripts' looping sounds
(music, cues) and the classes' script gains kept; _RESTORE those put back
(a loop started since stopped, one stopped since started again), the
mission lines queued or playing dropped, the line clock set to the
checkpoint's tick; _BEGIN the scripts begin again (their loops stopped, the
classes' gains whole) */
enum
{
	H3_SOUND1_CHECKPOINT_TAKE = 0,
	H3_SOUND1_CHECKPOINT_RESTORE,
	H3_SOUND1_CHECKPOINT_BEGIN,
};
void h3_sound1_checkpoint(
	int what);


/* (h3_medals.c) a sound of the level's map by its tag's name
("sound\\dialog\\..."), played unplaced: its length in ticks, -1 when it is
not in the map or nothing played */
long h3_sound1_play_named(
	char const *tag_name);

/* (Halo 3's own front end, h3_front_scene.inc) a sound of the level's map by its
tag's name: its first take's samples (16-bit, its channels interleaved) copied
for the caller, who keeps them past the level, and its level as it would play
unplaced (the class's, the sound's, the take's and the mix's gains): 1 given, 0
asked for (not made yet: ask again later), -1 none (not in the map, nothing
plays here) */
int h3_sound1_named_samples(
	char const *tag_name,
	short **pcm,
	unsigned long *frames,
	int *channels,
	long *rate,
	float *gain);
/* samples so kept played unplaced, on the front pair, at that gain - a Halo 3
level loaded or not: FALSE when no voice is free */
boolean h3_sound1_kept_play(
	short const *pcm,
	unsigned long frames,
	int channels,
	long rate,
	float gain);

/* whether a script function is one of the sound calls played here */
boolean h3_sound1_script_function(
	char const *name);

enum
{
	H3_SOUND1_ARGUMENTS = 6,
	/* an argument's kinds */
	H3_SOUND1_ARGUMENT_NONE = 0,  /* (none, or not known) */
	H3_SOUND1_ARGUMENT_TAG,       /* a tag (its datum) */
	H3_SOUND1_ARGUMENT_NUMBER,
	H3_SOUND1_ARGUMENT_TEXT,      /* a string id's or a string's text */
	H3_SOUND1_ARGUMENT_OBJECT,    /* an object of this engine */
	H3_SOUND1_ARGUMENT_POINT,     /* a place (a named object not made here) */
};

struct h3_sound1_argument
{
	short kind;
	unsigned long datum;
	float number;
	char text[64];
	long object;
	float point[3];
};

/* a call (its function's name, its arguments): played; its length in ticks
(the lines', the impulses'), 0 for one with none, -1 when nothing played */
long h3_sound1_script_call(
	char const *name,
	struct h3_sound1_argument const *arguments,
	long count);

#endif
