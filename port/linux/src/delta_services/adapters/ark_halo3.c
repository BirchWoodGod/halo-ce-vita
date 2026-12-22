/*
ARK_HALO3.C

(Halo 2 mode, its Halo 3) The Project Ark (Halo 3) adapter: the same menu
data providers as Halo 2's (ark_halo2.c), with Halo 3's title, so its
profile name is the Halo 3 one and its records say "halo3". Halo 3's front
end shows them (its own hooks); a Halo 3 core's XUser, XSession and Guide
calls map to the same services (halo3_core_stubs.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../delta_titles.h"
#include "delta_adapters.h"
#include "ark_menu.h"

void ark_halo3_menu_player(long profile_index, struct ark_menu_player *player)
{
	ark_menu_player_for(TITLE_HALO3, profile_index, player);
}

int ark_halo3_menu_friends(struct delta_social_friend *rows, int most)
{
	return ark_menu_friends_for(TITLE_HALO3, rows, most);
}

int ark_halo3_menu_playlist(char *text, int size)
{
	return ark_menu_playlist_for(TITLE_HALO3, text, size);
}

int ark_halo3_menu_rank(char *text, int size)
{
	return ark_menu_rank_for(TITLE_HALO3, text, size);
}

void ark_halo3_menu_live(long profile_index, struct ark_menu_live *live)
{
	ark_menu_live_for(TITLE_HALO3, profile_index, live);
}

int ark_halo3_menu_join(const char *handle, char *line, int size)
{
	return ark_menu_join_for(TITLE_HALO3, handle, line, size);
}
