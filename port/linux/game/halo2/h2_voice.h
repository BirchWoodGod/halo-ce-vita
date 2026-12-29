/*
H2_VOICE.H

(Halo 2 mode) Halo 2's voice rows, on Delta voice chat (voice_game.h,
docs/delta/peer.md, Voice): Edit Profile's Voice Output opens VOICE (how
the player talks, who they talk to, and a row for each player in the game
to mute or hear), and each lobby row's speaker says whether its player
talks now, is muted here or has no voice. Who hears whom in a game is Halo
2's own rules, the host's to apply (voice_game.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_VOICE_H
#define H2_VOICE_H

#include "h2_menu.h"

struct network_player;

/* the VOICE dialog's rows, and a row chosen (1 if it was one of them; the
rows are then made again) */
void h2_voice_fill(struct h2_menu_file_screen *shown);
int h2_voice_choose(char const *id);

/* how a lobby row's speaker is drawn: its alpha, and its tint (red, green,
blue, 0 to 1): bright while its player talks, dim while not, red when this
copy mutes them, as it always was while this copy's voice is off; 0: not
drawn */
int h2_voice_lobby_speaker(struct network_player const *player, float *alpha, float tint[3]);

/* each frame (h2_menu.c): the test builds' HALO_TEST_VOICE_MUTE, a game
name muted here once that player is in the game */
void h2_voice_update(void);
/* whether this player's voice chat is on (Halo 2's friend record's voice
flag, which friends see): 0 in a build without voice */
int h2_voice_on(void);

#endif
