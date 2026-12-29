/*
SERVER_VOTES.H

A dedicated server's chat votes (server/docs/moderation.md, Chat votes):
players start a vote with `!kick <player>`, `!shuffle` or `!endgame` and
vote with `!yes` and `!no`. The server counts on vote_rules.h's rules, says
each step to everyone as its own line, and does what passed as an OP's
command would (sv_kick, sv_ban, sv_end_game), in the log and the audit
file. Each kind is off unless set. Only Chupathingy players start or vote;
anyone can be voted on (#201).
*/

#ifndef SERVER_VOTES_H
#define SERVER_VOTES_H

#include "cseries.h"

/* the vote kinds a server may turn on, one bit each */
enum
{
	SERVER_VOTES_KICK = 0x01,
	SERVER_VOTES_SHUFFLE = 0x02,
	SERVER_VOTES_END_GAME = 0x04,
	SERVER_VOTES_ALL = 0x07
};

/* (server_commands.c, as the host hears a player's line) whether it was a
vote's: started, voted or answered (said to nobody else) */
boolean server_votes_chat_line(long machine_index, long slot, char const *name, char const *text);

/* each frame (server_commands.c): the time and the players looked at */
void server_votes_update(void);

/* the settings: the kinds on (SERVER_VOTES_*), how long a vote lasts, the
share of the players that passes it (percent), the fewest players a vote
needs, the seconds before a player may start another, and the minutes a
kicked player is kept out (0: a kick alone) */
void server_votes_set_kinds(int kinds);
void server_votes_set_seconds(int seconds);
void server_votes_set_percent(int percent);
void server_votes_set_minimum_players(int players);
void server_votes_set_cooldown(int seconds);
void server_votes_set_kick_ban_minutes(int minutes);
int server_votes_kinds(void);
int server_votes_seconds(void);
int server_votes_percent(void);
int server_votes_minimum_players(void);
int server_votes_cooldown(void);
int server_votes_kick_ban_minutes(void);

#endif
