/*
SERVER_BOTS_HOOKS.H

The shared code's calls into a dedicated server's bots, a server module of
its own (configure.py --server-module, tools/server_build.py): the module
defines HALO_SERVER_BOTS for every unit of the server it is built into, and
brings what these call. Read by halo_port_limits.h, which every build's
prefix header reads.

- SERVER_BOTS(code): the code with HALO_SERVER_BOTS, nothing without it.
- SERVER_BOTS_ELSE(with, without): a value; without the module it is
  `without`, the engine's own.

Each hook sits on a line of the engine's own, so a build without the module
compiles every unit line for line as before (the asserts' line numbers
too). A hook that needs more than a line is the module's own code, called
from one line; what it needs of a unit's private state is a function at the
unit's end, behind HALO_SERVER_BOTS.
*/

#ifndef SERVER_BOTS_HOOKS_H
#define SERVER_BOTS_HOOKS_H

#ifdef HALO_SERVER_BOTS

#define SERVER_BOTS(...) __VA_ARGS__
#define SERVER_BOTS_ELSE(with_bots, without) (with_bots)

struct player_action;

/* (players.c, the host's tick) the bots' controls for this tick, into the
actions of the players by their index, as the multiplayer bots' go */
void server_bots_update_actions(struct player_action *actions);
/* (game.c) a map loaded, every machine's objects placed; and gone */
void server_bots_map_loaded(void);
void server_bots_map_disposed(void);
/* (main.c) every frame: the bots join and leave the lobby and the game */
void server_bots_frame(void);
/* bots are in the server's game now (a lobby may count down with them, as
with a Custom Edition client's virtual machine) */
int server_bots_present(void);
/* bots are in the game, or were since its map loaded: no game of the game
list's reports (mpbots.c's mpbots_game_has_bots); Delta Stats records it with
the bots' lines marked (game_events.c) */
int server_bots_game_has_bots(void);
/* a machine is one of the bots' (Delta's roster marks it) */
int server_bots_machine_is_bot(long machine_index);
/* the bots in the game now (the game list's count of them) */
long server_bots_count(void);
/* the host's console: "bots <n>", "bot_skill <n>" and the rest; TRUE when
it was one of the bots' commands */
int server_bots_console_command(char const *text);

#else

#define SERVER_BOTS(...)
#define SERVER_BOTS_ELSE(with_bots, without) (without)

#endif

#endif
