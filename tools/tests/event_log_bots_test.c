/*
EVENT_LOG_BOTS_TEST.C

Delta Stats' log (port/linux/src/event_log.c) with bots in the game (game
issue #4423): a game a person played in is sent, each bot's line marked
"bot" and in full; a game of bots alone is not sent; a line marked a bot's
after it began (event_log_player_bot) is a bot's. Run by
tools/test_stats_bot_games.py, which reads what it prints:

	event_log_bots_test people   one person, an OpenCE player and two bots
	event_log_bots_test bots     two bots alone (final, and a part)
	event_log_bots_test late     a bot marked after its line began
*/

#include "event_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void game_begins(void)
{
	struct event_log_game game;
	unsigned char id[16];

	memset(&game, 0, sizeof(game));
	memset(id, 7, sizeof(id));
	snprintf(game.map, sizeof(game.map), "levels\\test\\bloodgulch\\bloodgulch");
	snprintf(game.gametype, sizeof(game.gametype), "CTF");
	snprintf(game.server_name, sizeof(game.server_name), "Test");
	snprintf(game.build, sizeof(game.build), "0.9.3a");
	snprintf(game.platform, sizeof(game.platform), "linux-server");
	game.teams = 1;
	game.start_time = 1000;
	event_log_set_capacity(1000);
	event_log_begin(&game, id);
}

static int player(char const *name, int client, int bot, int team)
{
	struct event_log_player_identity identity;

	memset(&identity, 0, sizeof(identity));
	snprintf(identity.name, sizeof(identity.name), "%s", name);
	identity.client = client;
	identity.team = team;
	identity.bot = bot;
	identity.color = 1;
	return event_log_player(0, &identity);
}

static void kill(int killer, int victim, int tick)
{
	struct event_log_record record;

	memset(&record, 0, sizeof(record));
	record.type = EVENT_LOG_KILL;
	record.tick = tick;
	record.player = (short)killer;
	record.other = (short)victim;
	record.tag[0] = record.tag[1] = record.tag[2] = EVENT_LOG_NONE;
	event_log_add(&record);
}

static void finish(int final)
{
	struct event_log_end end;
	size_t length;
	char *json;

	memset(&end, 0, sizeof(end));
	end.tick = 30 * 120;
	end.reason = EVENT_LOG_END_SCORE;
	end.end_time = 1120;
	json = event_log_finish(&end, "", final, &length);
	printf("%s\n", json ? json : "(none)");
	printf("recording %d\n", event_log_recording());
	event_log_free(json);
}

int main(int argc, char **argv)
{
	char const *which = argc > 1 ? argv[1] : "";

	game_begins();
	if (!strcmp(which, "people"))
	{
		int person = player("Walter", EVENT_LOG_CLIENT_CHUPATHINGYCE, 0, 0);
		int opence = player("Guven", EVENT_LOG_CLIENT_OTHER, 0, 1);
		int sarge = player("Sarge", EVENT_LOG_CLIENT_OTHER, 1, 0);
		int church = player("Church", EVENT_LOG_CLIENT_OTHER, 1, 1);

		kill(person, church, 300);
		kill(church, person, 600);
		kill(sarge, opence, 900);
		finish(1);
	}
	else if (!strcmp(which, "bots"))
	{
		int sarge = player("Sarge", EVENT_LOG_CLIENT_OTHER, 1, 0);
		int church = player("Church", EVENT_LOG_CLIENT_OTHER, 1, 1);

		kill(sarge, church, 300);
		finish(0);
		finish(1);
	}
	else if (!strcmp(which, "late"))
	{
		int person = player("Walter", EVENT_LOG_CLIENT_CHUPATHINGYCE, 0, 0);
		int tucker = player("Tucker", EVENT_LOG_CLIENT_OTHER, 0, 1);

		kill(person, tucker, 300);
		event_log_player_bot(tucker);
		finish(1);
	}
	else
		return 2;
	return 0;
}
