/*
TITLE_PROFILE.H

A player's profile for each Halo game beyond the profile itself: one store
in the player's one profile folder (titles.txt, under their one Delta
identity), kept on this machine whether online or not. Each game is its
Delta title number (1 Halo 1, 2 Halo 2, 3 Halo 3) and keeps its own fields
- a field a line of text, "<title> <field> <value>" - so a game adds what
it customizes (Halo 2's appearance; Halo 3's armor; Halo 1's appearance
sync, appearance_sync.c) without a new file.

A game's first field set also keeps the name the profile had then
("<title> name ..."), the profile's own.
*/

#ifndef __TITLE_PROFILE_H
#define __TITLE_PROFILE_H

#include <stddef.h>

enum
{
	TITLE_PROFILE_HALO1 = 1,
	TITLE_PROFILE_HALO2 = 2,
	TITLE_PROFILE_HALO3 = 3,
	/* (the longest value a field keeps) */
	TITLE_PROFILE_VALUE_LENGTH = 192
};

/* a game's field's value (TRUE), or none kept (FALSE) */
boolean title_profile_get(long player_profile_index, int title, char const *field, char *value, size_t size);
/* a game's field kept (TRUE); FALSE with no profile or nowhere to write */
boolean title_profile_set(long player_profile_index, int title, char const *field, char const *value);
/* whether the profile keeps anything for the game yet */
boolean title_profile_exists(long player_profile_index, int title);
/* the name the profile plays under in a game: the game's own name when it
keeps one, else the profile's; FALSE with neither (no profile) */
boolean title_profile_name_get(long player_profile_index, int title, char *name, size_t size);

#endif
