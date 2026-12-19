/*
SERVER_CONDUCT.H

A dedicated server's betrayal, team damage and AFK limits (server/docs/
moderation.md), all off unless set: a player who betrays a teammate the
limit's number of times in one game, or hits teammates the team damage
limit's number of times, is warned one short of it and kicked at it, and a
second such kick within a day keeps them out for 30 minutes (bans.txt, as
sv_ban does); a player who sends no input for the AFK limit's minutes while a game
is played is warned 30 seconds before and kicked (moderators never). Each
warning, kick and ban is in the log and the audit file. The rules
themselves are port/linux/game/conduct_rules.c's.
*/

#ifndef SERVER_CONDUCT_H
#define SERVER_CONDUCT_H

/* each frame (server_commands.c): the players looked at */
void server_conduct_update(void);

/* the limits: betrayals in a game (0: off), idle minutes (0: off), hits on
teammates in a game (0: off) */
void server_conduct_set_betrayal_limit(int betrayals);
void server_conduct_set_afk_minutes(int minutes);
void server_conduct_set_team_damage_limit(int hits);
int server_conduct_betrayal_limit(void);
int server_conduct_afk_minutes(void);
int server_conduct_team_damage_limit(void);

/* (game_events.c, as damage.c deals damage) a hit by a player on a unit:
counted against the team damage limit when the unit is a teammate's, in
a team game. Off (nothing counted) unless the limit is set */
void server_conduct_team_damage(long owner_player_index, long victim_object_index);

#endif
