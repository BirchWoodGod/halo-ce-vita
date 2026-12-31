/*
H3_DAMAGE_RESPONSE.H

What a hit shows the player it lands on, on a Halo 3 level: the screen flash
of the hit's damage response (Aaron Summers' Halo 3 decomp,
summers-aaron/halo-3-xbox-360, commit f0728e3: tu/blamlibxbox/player_effects.cpp
player_effect_start, player_effect_start_response,
player_effect_update_screen_flash, player_effect_get_screen_flash and
player_effect_render).

A Halo 3 damage effect names its damage response (a drdf); one that names
none takes the globals' player information's. A response is a list of
classes - 0 for a shielded player, 1 for an unshielded one, 2 for either -
and the hit takes the first class that fits the player's shields, each with
its own screen flash. The stock maps' responses (globals\damage_responses\*,
the 360's and MCC's alike) give a hit no screen flash at all: their classes'
flash intensities are 0, and what they colour - blue on the shields, red on
the body - is the HUD's arc toward where the hit came from (the class's
directional flash), not the view. A damage effect's own player responses
block carries Halo 2's flashes still, but Halo 3 plays only their sounds
(game_sound_player_effects_update).

This engine's Halo 3 weapons are made on Halo 2 stand-ins, whose damage
effects carry Halo 2's flashes. So the make (h3_weapons.c) leaves here, for
each damage effect it writes from a Halo 3 one, that one's response, and the
globals' player response for every other hit; and the hit's flash is Halo 3's
from these instead of the stand-in's (h2_damage.c). The table is the make's,
plain data: a kept level puts it back (h2_make_state.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_DAMAGE_RESPONSE_H
#define __H3_DAMAGE_RESPONSE_H

/* ---------- structures */

/* a response class's screen flash (s_damage_response_screen_flash_definition): its
type (Halo 3's: 0 additive, 1 multiply, 2 alpha blend, 3 double multiply, 4
maximum, 5 multiply-add, 6 inverse alpha blend), priority, duration (seconds),
transition function, intensity and colour (alpha, red, green, blue) */
struct h3_damage_flash
{
	short type;
	short priority;
	float duration;
	short transition;
	float intensity;
	float color[4];
};

/* the classes of a response a hit picks: [0] for a shielded player, [1] for an
unshielded one */
struct h3_damage_response
{
	unsigned char read;
	unsigned char found[2];
	unsigned short flags[2];
	struct h3_damage_flash flash[2];
};

struct h3_cache;
struct render_screen_flash;

/* ---------- prototypes/H3_DAMAGE_RESPONSE.C */

/* (the make) the response of a Halo 3 damage effect (a tag of cache; NONE: the
globals' player response alone) into response - its own, else the globals'
player information's. FALSE: none read */
unsigned char h3_damage_response_read(struct h3_cache *cache, long damage_tag, struct h3_damage_response *response);

/* (the make, before a level's weapons are made) no responses; the globals'
player response read from cache (NULL: none) */
void h3_damage_response_clear(struct h3_cache *cache);
/* (the make) the damage effect made at name (this engine's tag name) responds
with response. FALSE: no room, the stand-in's left */
unsigned char h3_damage_response_add(char const *name, struct h3_damage_response const *response);

/* (h2_damage.c: player_effect_start, on a Halo 3 level) a hit on a player by
the damage effect definition_index, scale its strength, total_damage what it
dealt: kept for the tick's end, when the shields' state is the hit's. FALSE:
Halo 3's responses are not shown (HALO_H3_DAMAGE_RESPONSE=0), the stand-in's
flash as before */
unsigned char h3_damage_response_hit(long player_index, long definition_index, float scale, float total_damage);
/* (h2_damage.c: player_effect_update, the tick's end) the local player's hit
this tick, if any, flashes his screen */
void h3_damage_response_update(short local_player_index);

/* (player_effects.c: player_effect_get_screen_flash, on a Halo 3 level) the
screen flash a local player's view shows: TRUE when it is Halo 3's (flash set,
its intensity 0 for none); FALSE: none of these, the engine's own */
unsigned char h3_damage_response_screen_flash(short local_player_index, struct render_screen_flash *flash);

#endif
