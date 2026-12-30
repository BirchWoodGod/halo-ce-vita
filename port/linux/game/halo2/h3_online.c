/*
H3_ONLINE.C

(Halo 3 mode) Presence, the message of the day and the search screen's tips
from Delta (h3_online.h; the rules in h3_online_rules.h).

Presence: once a second, what the player is doing goes to Delta's presence
(browser_presence_activity, which sends it on a change at most once every
10 s and once a minute, under the player's privacy switches) - Halo 3's
title, the activity (the menus, a campaign, a custom game, matchmaking,
split screen, Forge, Theater), for a custom game hosted here for the game
list that its lobby is open, and the rest Halo 3 said as presence detail
(browser_presence_detail): the stage (a lobby, the search, a game), the
campaign's difficulty and co-op, the game type, Forge's map.
HALO_H3_PRESENCE_LOG=1 logs each change.

The message of the day and the tips are the Halo 3 set of Delta's game
files (delta_config_motd, delta_config_tip): nothing when the site has
none, and the screens show what they show today.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "h3_online_rules.h"
#include "h3_coop.h"
#include "h3_net.h"
#include "h3_match.h"
#include "halo2_mode.h"
#include "titles.h"
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_config_files.h"

#include <stdlib.h>
#include <time.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
void browser_presence_activity(int title, int activity, int lobby);
void browser_presence_detail(int title, const char *members);
boolean main_menu_is_active(void);
boolean game_in_progress(void);
boolean h3_menu_scene(void);
boolean h3_menu_basic_active(void);
char const *h3_gametypes_presence_key(void);
boolean network_game_distributed_client(void);
struct network_game *network_game_get_game(void);

static struct
{
	unsigned long looked;
	/* the last matchmaking state seen, and whether the game now up is one the search found */
	short match_state;
	boolean matchmade;
	struct h3_online_presence said;
	boolean logged;
	/* HALO_H3_PRESENCE_LOG, read once (-1 not yet) */
	int log;
} h3on = { 0, 0, FALSE, { 0 }, FALSE, -1 };

/* the level's file name: the scenario's ("h3\\guardian" as h3_level.c names it) after its last separator */
static char const *level_name(void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL, *last;

	if (!name)
		return "";
	last = strrchr(name, '\\');
	return last ? last + 1 : name;
}

static void look(struct h3_online_inputs *in)
{
	struct h3_match_view view;
	boolean forge = FALSE;

	memset(in, 0, sizeof(*in));
	in->in_game = game_in_progress() && !main_menu_is_active() && !h3_menu_scene();
	in->where = h3_menu_basic_active() ? h3_menu_basic_online_where() : h3_menu_online_where();
	in->listed = h3_net_hosting_listed();
	h3_match_view(&view);
	/* (a game the search found and joined: matchmaking's until the front end is back) */
	if (!in->in_game)
		h3on.matchmade = FALSE;
	else if (h3on.match_state == _h3_match_found || view.state == _h3_match_found)
		h3on.matchmade = TRUE;
	h3on.match_state = view.state;
	if (!in->in_game)
		return;
	in->campaign = !game_engine_running();
	in->difficulty = in->campaign ? game_difficulty_level_get() : -1;
	in->players = in->campaign ? (h3_coop_active() ? h3_coop_player_count() : 1) : 0;
	in->forge = h3_net_lobby_kept(&forge) && forge;
	in->matchmade = h3on.matchmade;
	in->split_screen = !network_game_get_game() && local_player_count() > 1;
	in->game_type = in->campaign ? "" : h3_gametypes_presence_key();
	in->map = level_name();
}

void h3_online_update(void)
{
	unsigned long now = system_milliseconds();
	struct h3_online_inputs in;
	struct h3_online_presence presence;

	if (!halo3_mode_active() || title_current() != TITLE_HALO3 || (h3on.looked && now - h3on.looked < 1000))
		return;
	h3on.looked = now | 1;
	look(&in);
	h3_online_presence_make(&in, &presence);
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_GUIDE)
	{
		struct delta_presence_detail detail;
		char members[DELTA_PRESENCE_DETAIL_SIZE];

		h3_online_presence_detail(&presence, &detail);
		if (delta_presence_detail_fields(members, (int)sizeof(members), TITLE_HALO3, &detail) < 0)
			members[0] = 0;
		browser_presence_detail(TITLE_HALO3, members);
		browser_presence_activity(TITLE_HALO3, presence.activity, presence.lobby);
	}
#endif
	if (h3on.log < 0)
		h3on.log = getenv("HALO_H3_PRESENCE_LOG") && atoi(getenv("HALO_H3_PRESENCE_LOG"));
	if (h3on.log && (!h3on.logged || memcmp(&presence, &h3on.said, sizeof(presence))))
	{
		char said[160];

		h3_online_presence_said(&presence, said, (int)sizeof(said));
		platform_log("h3 presence: %s", said);
	}
	h3on.said = presence;
	h3on.logged = TRUE;
}

int h3_online_motd(char *heading, int heading_size, char *text, int text_size)
{
	unsigned int serial;

	heading[0] = text[0] = 0;
	return delta_config_motd(TITLE_HALO3, heading, heading_size, text, text_size, &serial) == DELTA_SERVICE_OK &&
		(heading[0] || text[0]);
}

int h3_online_tip(int cycle_seconds, char *text, int size)
{
	text[0] = 0;
	return delta_config_tip(TITLE_HALO3, h3_online_tip_pick((unsigned long long)time(NULL), (unsigned)cycle_seconds), text,
		size) == DELTA_SERVICE_OK && text[0];
}
