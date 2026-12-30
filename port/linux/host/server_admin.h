/*
SERVER_ADMIN.H

The dedicated server's files that its admins make (server_admin.c): the
playlists, game types and settings kept in the data folder's admin/
folder, and their commands (server_commands.c's table). The game's side:
built into the game with dedicated.c.
*/

#ifndef SERVER_ADMIN_H
#define SERVER_ADMIN_H

struct command_line;
struct command_output;
struct game_variant;
struct game_variant_options;
struct server_settings;

/* a game type, by its name in a playlist: a built-in's (slayer, ctf, ...),
else its file's (admin/gametypes/<name>.toml), built on its base. TRUE,
else FALSE and why in problem */
/* (and the gametype's further options, the game modes layer's 16 bytes, of
the game type last resolved: a built-in's or its file's) */
unsigned char const *server_gametype_resolved_modes(void);
boolean server_gametype_resolve(char const *name, struct game_variant *variant, struct game_variant_options *options,
	char *problem, long problem_size);

/* a server's first start in its data folder: admin/gametypes made, with the
example custom game type (server_config.c's) in it */
void server_admin_first_start(void);

/* the settings file (admin/settings.toml): TRUE and its settings (none
set if there is no file), else FALSE (it is there but cannot be read, or is
not a settings file: why logged) */
boolean server_admin_read_settings(struct server_settings *settings);

/* (server_commands.c's: whether the server has a map, as a command names
it, to play; why not in the output) */
boolean server_map_playable(char const *map, struct command_output *output);
/* (server_commands.c's: the text an API's request brought with its command,
NULL if none: a playlist's or game type's file to save) */
char const *server_commands_payload(void);
/* (server_commands.c's: blocked names kicked or not, from now; the list
read again when it is turned on) */
void server_commands_set_name_filter(boolean name_filter);
/* (server_commands.c's: names that pass for the server's refused or not,
from now; reserved_names.txt read again when it is turned on) */
void server_commands_set_reserved_names(boolean on);
boolean server_commands_reserved_names(void);
/* (server_commands.c's: the game the server plays, for sv_status and the
start of its log: its id (halo, halo2, halo3, halo3odst, shadowrun), its
name for people ("Halo 3"), and its set of files (mcc, xbox, xbox360) with
their name ("MCC"), NULL for a game with one set) */
void server_commands_title(char const **id, char const **name, char const **files, char const **files_name);
/* (server_commands.c's: the log's line of what the server plays, once at
its start: the game and its files, the playlist, the players and the bots) */
void server_commands_say_what_it_plays(void);
/* (server_commands.c's: the game's players for the status queries: each
one's name (name_size bytes a name, in names), score, ping (NONE: not
known) and team; how many, at most maximum) */
long server_commands_player_rows(char *names, long name_size, long *scores, long *pings, long *teams, long maximum);

/* (server_gamespy.c's: GameSpy-style status queries and master heartbeats,
server/docs/settings.md; each frame, and as sv_set changes them) */
void server_gamespy_update(void);
void server_gamespy_configure(boolean enabled, long port);
boolean server_gamespy_enabled(void);
long server_gamespy_port(void);
/* (server_ce.c's: Custom Edition players in the game) */
void server_ce_update(void);
/* the line each Custom Edition player gets in their chat as they join
(ce_welcome; NULL: the default, empty: none), and what it is */
void server_ce_set_welcome(char const *text);
char const *server_ce_welcome(void);
/* the line a Custom Edition player gets a minute into their first game:
the welcome when welcome_everyone is on and ce_welcome was not set, else
ce_welcome (empty: none) */
char const *server_ce_line_for_join(void);
/* a server line in every Custom Edition player's chat: how many got it */
int server_ce_say(char const *text);
/* the player of this machine and controller, if a Custom Edition player:
dropped (their client told they were kicked) and TRUE, and their IPv4
address (host byte order) */
boolean server_ce_kick(long machine_index, long controller_index, unsigned long *address);
/* (server_conduct.c's, for the betrayal and AFK limits) whether the player
of this machine and controller is a Custom Edition player, and their
address; a server line in their chat (TRUE: sent); when their actions last
changed (0: not yet, or not a Custom Edition player) */
boolean server_ce_player(long machine_index, long controller_index, unsigned long *address);
boolean server_ce_tell(long machine_index, long controller_index, char const *text);
/* a line in a Custom Edition player's console, as their rcon's response
(their Chimera scripts' "rcon message"; at most 80 characters of it): TRUE
when the player is one (sent once their map loaded) */
boolean server_ce_rcon(long machine_index, long controller_index, char const *text);
unsigned long server_ce_input_time(long machine_index, long controller_index);
/* a Custom Edition player's ping (milliseconds, their client's round trip):
NONE when the player isn't one, or none is known yet */
long server_ce_player_ping(long player_index);
long server_ce_machine_ping(long machine_index);
/* a game type's settings as Custom Edition 1.0.10's servers report them
for its server list's Rules panel (the status keys player_flags and
game_flags), as Custom Edition players are shown the game: a game type they
aren't shown as it is, as Slayer (server_ce.c) */
struct game_variant;
struct game_variant_options;
void server_ce_status_flags(struct game_variant const *variant, struct game_variant_options const *options,
	char *player_flags, int size, unsigned long *game_flags);
/* whether any Custom Edition player has a seat (server_ce.c) */
boolean server_ce_players_present(void);
/* Halo Custom Edition 1.0.10's join wire answered on the same port */
void server_gamespy_set_joins(boolean enabled);
boolean server_gamespy_joins(void);

/* the commands (server/docs/admin.md) */
boolean server_admin_playlists(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_new(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_add(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_remove(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_move(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_delete(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_use(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_playlist_save(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_mapcycle_add(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_mapcycle_del(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametypes(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametype(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametype_new(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametype_set(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametype_delete(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_gametype_save(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_settings(struct command_line const *line, boolean json, struct command_output *output);
boolean server_admin_set(struct command_line const *line, boolean json, struct command_output *output);
/* sv_name and sv_maxplayers: a setting (SERVER_SETTING_NAME or
SERVER_SETTING_MAXIMUM_PLAYERS) saved in the settings file and set, as
sv_set does; FALSE, with nothing done or said, if the environment sets it
(the command then sets it until a restart) */
boolean server_admin_set_saved(short setting, char const *value, struct command_output *output, boolean *done);

#endif
