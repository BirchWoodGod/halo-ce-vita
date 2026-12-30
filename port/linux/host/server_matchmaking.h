/*
SERVER_MATCHMAKING.H

A dedicated server in matchmaking mode (server_matchmaking.c; docs/delta/
control.md, Matchmaking): with HALO_DEDICATED_MATCHMAKING naming the
playlists it plays ("team_slayer,ffa"), the server is on no list and plays
only the site's matches. The site reserves it for a match over the control
link; it hosts the match's map and game type with a fresh private invite,
lets in only machines that show a good ticket for that match (Delta Peer's
match_ticket), puts them on their tickets' teams, starts once they are all
in (or enough of them after a while), and tells the site who came and how
the game ended.
*/

#ifndef SERVER_MATCHMAKING_H
#define SERVER_MATCHMAKING_H

struct network_game;

/* whether the server is in matchmaking mode (HALO_DEDICATED_MATCHMAKING set,
in the server program) */
boolean server_matchmaking_active(void);
/* its playlists, as set ("team_slayer,ffa"; "" when not in the mode) */
char const *server_matchmaking_playlists(void);

/* (dedicated.c, each frame) the site's word taken, machines let in or
dropped, the match started or ended */
void server_matchmaking_update(void);

/* (mpbots_lobby.c) the bots the match takes now: one the site started short
of its playlist's least, once it started, at most 3 for each of its people
in the game and none in a reserved player's place (0: none, not in the
mode, or HALO_DEDICATED_MATCHMAKING_BOTS=false) */
long server_matchmaking_bots(void);

/* (network_server_manager.c, the lobby's) each admitted machine's players on
their ticket's team: TRUE if any moved (the lobby is sent again) */
boolean server_matchmaking_pregame(struct network_game *game);

/* (server_commands.c) the "match" member of the status the server tells the
site (and a donated server's "donate" member after it), into text (size
bytes): its length, 0 when not in the mode */
long server_matchmaking_status_json(char *text, long size);
/* whether the status changed since the site was last told (and forgotten) */
boolean server_matchmaking_status_changed(void);

/* whether the server is donated to a network's matchmaking (HALO_DEDICATED_
DONATE, with matchmaking mode): it takes matches only once the network's
staff approved it, its welcome is the network's line alone, and its files
keep players' addresses masked */
boolean server_matchmaking_donated(void);
/* a player's address as text, masked in place on a donated server (its last
part "x": server_link_mask_address), left as it is otherwise */
void server_matchmaking_mask_address(char *text);

#endif
