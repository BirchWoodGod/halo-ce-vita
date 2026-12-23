/*
ARK_MENU.H

(Halo 2 mode) Project Ark's menu data providers for either of its titles
(ark_halo2.c): delta_adapters.h's Halo 2 and Halo 3 ones are these with
their title.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef ARK_MENU_H
#define ARK_MENU_H

struct ark_menu_player;
struct ark_menu_live;
struct delta_social_friend;

void ark_menu_player_for(int title, long profile_index, struct ark_menu_player *player);
int ark_menu_friends_for(int title, struct delta_social_friend *rows, int most);
int ark_menu_playlist_for(int title, char *text, int size);
int ark_menu_rank_for(int title, char *text, int size);
void ark_menu_live_for(int title, long profile_index, struct ark_menu_live *live);
int ark_menu_join_for(int title, const char *handle, char *line, int size);

#endif
