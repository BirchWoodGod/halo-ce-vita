/*
Delta Stats' tracks (port/linux/src/event_log.c, docs/delta/stats.md,
"The batch"): tools/test_event_log_tracks.py runs it.

	event_log_tracks_test <milliseconds> <players> <rows each>
		a game with that many players, each given that many rows at the
		interval event_log_track_ticks says, then the batch on stdout

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "event_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int count, char **arguments)
{
	static unsigned char const id[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	struct event_log_game game;
	struct event_log_end end;
	int players, rows, player, row, tick = 0;
	size_t length = 0;
	char *json;

	if (count != 4)
		return 2;
	players = atoi(arguments[2]);
	rows = atoi(arguments[3]);
	event_log_set_tracks(atoi(arguments[1]));
	memset(&game, 0, sizeof(game));
	snprintf(game.map, sizeof(game.map), "%s", "levels\\test\\bloodgulch\\bloodgulch");
	snprintf(game.gametype, sizeof(game.gametype), "%s", "slayer");
	event_log_begin(&game, id);
	for (player = 0; player < players; player++)
	{
		struct event_log_player_identity identity;

		memset(&identity, 0, sizeof(identity));
		snprintf(identity.name, sizeof(identity.name), "player %d", player);
		identity.client = EVENT_LOG_CLIENT_CHUPATHINGYCE;
		identity.color = -1;
		event_log_player(0, &identity);
	}
	for (row = 0; row < rows; row++)
	{
		int ticks = event_log_track_ticks();

		for (player = 0; player < players; player++)
		{
			float position[3] = { (float)row, (float)player, 1.0f };

			/* (-90 is 270; 450 is 90) */
			event_log_track(player, tick, position, player & 1 ? -90.0f : 450.0f);
		}
		tick += ticks > 0 ? ticks : 15;
	}
	memset(&end, 0, sizeof(end));
	end.tick = tick;
	json = event_log_finish(&end, NULL, 1, &length);
	if (!json)
		return 1;
	fwrite(json, 1, length, stdout);
	event_log_free(json);
	return 0;
}
