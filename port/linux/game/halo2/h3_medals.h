/*
H3_MEDALS.H

A Halo 3 multiplayer level's events, medals and announcer (h3_medals.c):
the kill lines, the medals a kill earns and the announcer's lines, all read
from the player's own map - the multiplayer globals' event lists, the HUD
globals' medal names and medal sheet, the map's English strings and its
sounds. Nothing of Halo 3's is kept in the program.
*/

#ifndef __H3_MEDALS_H
#define __H3_MEDALS_H

#include "cseries.h"

enum
{
	/* the most medals a map's list may name (MCC's has 114, the disc's 56) */
	H3_MEDALS_MAXIMUM = 160,
	/* the medals shown at once on a player's HUD */
	H3_MEDALS_SHOWN = 6,
};

/* whether the level is a Halo 3 level with a multiplayer game on it */
boolean h3_medals_level(void);

/* (statistics, a game begins) the counts cleared */
void h3_medals_game_start(void);
/* (game_engine.c, each tick) the announcer's queue, the players' sprees */
void h3_medals_update(void);

/* (damage.c, a unit's body depleted) the damage's marks for the kill's
kind: the category in the low byte, bit 8 a stuck grenade's detonation, bit
9 a melee from behind (h2_medals.c's, the same bits) */
struct damage_data;
short h3_medals_damage_marks(long unit_index, struct damage_data const *damage, short category);

/* (h2_hud.c h2_hud_kill_told) a player's death on a Halo 3 level told as
Halo 3 tells it: TRUE when it was (the engine says nothing more) */
boolean h3_medals_kill_told(long killing_player_index, long killing_object_index, long dead_player_index, boolean friendly_fire);

/* the objectives' (game_engine_ctf.c; h2_assault.c) */
void h3_medals_flag_captured(long player_index);
void h3_medals_bomb_planted(long player_index);

/* the map's medals: how many, a medal's name (its string id's, "medal_..."),
a player's count of one and of all */
long h3_medals_count(void);
char const *h3_medals_name(long medal);
/* a medal's name in words, the level map's own ("Beat Down"; "" when the map has none) */
char const *h3_medals_words(long medal);
/* the string id of a medal's name, by kind (0 .. H3_MEDALS_NAME_KINDS - 1): "medal_bash_kill" -> "bash_kill",
"medal_multikill_2" -> "multiple_kill_2", ...; "" none of that kind */
enum { H3_MEDALS_NAME_KINDS = 5 };
void h3_medals_name_id(char const *medal_id, int kind, char *out, size_t size);
long h3_medals_player_count(long player_index, long medal);
long h3_medals_player_total(long player_index);

/* (h3_hud.c) the medals a local player's HUD shows now, newest first: each
medal and how long it has shown (seconds); the number of them */
long h3_medals_shown(short local_player_index, long *medals, float *seconds, long room);
/* a medal's picture (RGBA, its sprite of the map's medal sheet); FALSE: none */
boolean h3_medals_sprite(long medal, unsigned char const **rgba, long *width, long *height);
/* the HUD globals' medal scale and width (FALSE: none read) */
boolean h3_medals_layout(float *scale, float *width);

/* (h3_hud_messages.c) the event lists an entry at a time, in the order read
(FALSE past the last), and a sound's name put on the announcer's queue */
boolean h3_medals_event_entry(long index, int *kind, int *event, int *audience, wchar_t const **text, char const **sound);
void h3_medals_announce(char const *sound);

#endif
