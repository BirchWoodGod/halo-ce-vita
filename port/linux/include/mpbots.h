/* mpbots.h: computer players for multiplayer games (port/linux/game/mpbots.c)

A bot is a player whose controls come from code instead of a controller: it
is in the lobby, the scores and the game's rules as any player is, spawns
and respawns, and scores. Each bot is the one player of a virtual machine of
the game's server (network_server_manager.c: a machine slot with no
connection), in a split screen game's lobby or a game this machine hosts
for others (mpbots_lobby.c adds and removes them); this machine alone runs
them, and its clients drive their copies of them by the input it relays, as
they drive any player's. A bot has no view: nothing is drawn for it.

The desktop builds and Android only (HALO_MPBOTS, halo_port_features.h). */
#ifndef HALO_MPBOTS_H
#define HALO_MPBOTS_H

struct player_action;
struct network_player;

/* the most bots in one game */
#define MPBOTS_MAXIMUM 15

enum
{
	/* mpbots.teams: in a team game, the bots on both teams (evening them
	with the players), or all on the team the players are not on */
	_mpbots_teams_even = 0,
	_mpbots_teams_against,
};

/* the settings, read each time they are asked for: mpbots.count (a split
screen game's), mpbots.skill, mpbots.teams */
long mpbots_wanted_count(void);
short mpbots_skill(void);
short mpbots_teams(void);

/* the virtual machine bot number `bot_index` (0 up) plays on, NONE when it
is in no game; set by whoever adds it (mpbots_lobby.c) */
void mpbots_set_machine(long bot_index, long machine_index);
long mpbots_machine(long bot_index);
/* the bot of a machine, NONE for none */
long mpbots_bot_of_machine(long machine_index);
/* a machine (or a player of one) is a bot (this machine's answer alone) */
int mpbots_machine_is_bot(long machine_index);
int mpbots_player_is_bot(long player_index);
/* bots are never players of the statistics: whether bots are in this game
or were since its map loaded (Delta Stats and the game list report leave
such a game out: game_events.c, game_engine.c) */
int mpbots_game_has_bots(void);
/* the network player for bot number `bot_index`: its name, its machine
(mpbots_machine), controller 0, no team or colour yet */
void mpbots_network_player(long bot_index, struct network_player *player);

/* damage one player's unit deals another's (damage.c): a bot's to an enemy
player and a player's to an enemy bot scaled by the bots' skill (Halo CE's
enemy damage and vitality) */
void mpbots_damage_dealt(long owner_player_index, long victim_player_index, float *damage);

/* the game tick (players_update_before_game): every bot's controls this
tick, into the actions of the players by their index */
void mpbots_update_actions(struct player_action *actions);

/* a map's start and end (players.c) */
void mpbots_initialize_for_new_map(void);
void mpbots_dispose_from_old_map(void);

/* (mpbots_lobby.c) every frame (main.c): the bots join and leave a split
screen game's lobby, and a hosted game's (system link) lobby and game, as
the settings ask and as people come and go */
void mpbots_lobby_update(void);
/* why the game this machine hosts takes no bots ("public game", "co-op",
...), or NULL when it takes them (mpbots.count of them, as far as it has
room); the lobby's BOTS row says it */
char const *mpbots_lobby_refusal(void);
/* the players of the game this machine hosts who are bots (0: none, or no
game hosted): a dedicated server's game list and director count people
without them (browser.c, dedicated.c) */
long mpbots_lobby_bot_players(void);

/* (mpbots_playlist.inc, builds with HALO_MPBOTS_PLAYLIST: the Vita's Halo
CE program) a local game with bots goes on to its next map and game type by
itself after the scores (mpbots.playlist); every frame, from
mpbots_lobby_update */
#ifdef HALO_MPBOTS_PLAYLIST
void mpbots_playlist_update(void);
#define MPBOTS_PLAYLIST_UPDATE() mpbots_playlist_update()
#else
#define MPBOTS_PLAYLIST_UPDATE() ((void)0)
#endif

#endif
