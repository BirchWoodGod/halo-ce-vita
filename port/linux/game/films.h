/*
FILMS.H

Films of your last games (films.record in config.toml, off by default): a
game's start and each tick's player actions written to
<save root>/films/, the newest films.keep kept. The file's form is
film_rules.h's.

Recorded: a game this machine runs alone (split screen, bots: a network
game hosted for its own players, network_game_port_hosting_local), Halo 1's
or Halo 2 mode's (on its Xbox or MCC files, which a film keeps: it plays
only on the same). Not yet: a game hosted for others (what the host takes
from its clients goes in the film too), the campaign (its reverts). Not
Halo 3 mode (its own saved films). Never: a joined game
(the host's film is the game's) or a Legacy session.

The recorder only reads: the actions after the queue, and once a second a
hash of the game's state (determinism_check.c's). Nothing it does reaches
the simulation, the network or the saves; off, every call returns at its
first test. Not on the consoles (HALO_CONSOLE_NO_NETWORK_TEST, as
determinism_check.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef FILMS_H
#define FILMS_H

struct network_game;
struct player_action;

/* network_game_create_game_objects: the game's objects made from game; a
film begins if this game is one films record */
void film_record_game_start(struct network_game const *game);
/* determinism_check_actions (players_update_before_game): the tick's
actions as the players get them, and whether the queue had an update */
void film_record_actions(int dequeued, struct player_action const *actions);
/* determinism_check_tick_end: the tick has run */
void film_record_tick_end(void);
/* game_dispose_from_old_map, and before a determinism check quits: the
film ends and is kept */
void film_record_game_end(void);

/* ---------- playback */

/* whether the file at path (a host path) is a film */
int film_file_is_film(char const *path);
/* a film opened to play: TRUE with its seed and its host rules
(_film_rule_*), or FALSE (not a film, or not this build's) */
int film_reader_open(char const *path, unsigned long *seed, long *rules);
/* the film's next tick: its time, whether the queue had an update, the
players' absolute indices and actions (count of them), and the state hash
after it when has_hash. FALSE at the film's end */
int film_reader_next(long *tick, int *dequeued, long *count, long *players, struct player_action *actions,
	int *has_hash, unsigned long long *hash);
void film_reader_close(void);

/* INFO's host rules */
enum
{
	_film_rule_air_turn_aim_bit = 0,
};

#endif
