/*
SERVER_LINK.H

Delta Control's link to stats.chupathingy.org (control_link.c; docs/delta/control.md,
Delta Control): optional, off until the server's owner links it (sv_link),
and never at all with HALO_DEDICATED_LINK=false. The server dials out (no
port to open); the site relays commands of the accounts its owner gave a
role, and the server's own checks decide. Plain types: the game's units
call it.
*/

#ifndef SERVER_LINK_H
#define SERVER_LINK_H

/* the link's thread started, if the server is linked (a credential kept in
the data folder) and the link is not turned off. Once, at start */
void server_link_begin(void);

/* sv_link: a code to enter on the site (in text, text_size bytes, with what
to do with it): 1, else 0 and why */
int server_link_start(const char *server_name, const char *version, char *text, int text_size);
/* sv_unlink: the site told, the credential deleted (the site told first,
when it can be; the credential goes either way): 1, else 0 and why */
int server_link_stop(char *text, int text_size);
/* sv_link_status: whether it is linked, to whom, when it last heard from
the site (JSON when json); the pending code only when show_code (for those
with the roles permission: whoever enters it on the site owns the link) */
void server_link_status(int json, int show_code, char *text, int text_size);

/* (the main thread's, each frame) the site's commands waiting, one at a
time: 1 and the command, its id and the handle it came from, else 0; and
its answer, once run */
int server_link_next_command(char *line, int line_size, char *handle, int handle_size, unsigned int *id);
void server_link_finish_command(unsigned int id, int ok, const char *output);
/* whether the server is linked now: 1, else 0 */
int server_link_linked(void);

/* (the main thread's, now and then) the server's state for the site: a JSON
object */
void server_link_set_status(const char *json);

/* the server's badge (docs/server-badges.md): server_badge.cert in the data
folder (read again when it changes), while the server is linked and the
certificate names the link key. Its bytes (at most size) and their count,
else 0. Checked no further here (server_badge.c reads it) */
int server_link_badge_certificate(unsigned char *certificate, int size);
/* the link key's signature (64 bytes) of message, as a badge's proof: 1,
else 0 (not linked) */
int server_link_badge_sign(const unsigned char *message, int size, unsigned char *signature);
/* what the game made of that certificate (server_badge_check), for
sv_link_status and the panel: enum server_link_badge_check, and the
certificate's tier name ("official"), label and expiry (Unix seconds) */
enum server_link_badge_check
{
	_server_link_badge_unchecked = 0,
	_server_link_badge_good,
	/* not signed by a badge key of this build (or it has none) */
	_server_link_badge_not_signed,
	_server_link_badge_unknown_tier,
	_server_link_badge_expired,
	_server_link_badge_not_yet,
	/* not a certificate at all */
	_server_link_badge_malformed
};
void server_link_set_badge_check(int check, const char *tier, const char *label, unsigned int expires);

/* ---------- matchmaking (server_matchmaking.c; docs/delta/control.md,
Matchmaking): plain types, as everything here */

enum
{
	SERVER_LINK_MATCH_PLAYERS = 16,
	SERVER_LINK_MATCH_ID_SIZE = 33,
	SERVER_LINK_MATCH_TEXT_SIZE = 64,
	/* a veto's next picks, at most */
	SERVER_LINK_MATCH_PICKS = 3,
	SERVER_LINK_TICKET_SIZE = 128,
	/* server_link_take_match's news */
	SERVER_LINK_MATCH_NEW = 1,
	SERVER_LINK_MATCH_CANCEL = 2,
	SERVER_LINK_MATCH_DONE = 4,
};

struct server_link_match_player
{
	unsigned char account[16];
	int slot;
	/* 0 red, 1 blue, -1 none */
	int team;
	int players;
	/* a profile's slot: its machine must be that account, verified */
	int profile;
};

struct server_link_match
{
	char id[SERVER_LINK_MATCH_ID_SIZE];
	char playlist[SERVER_LINK_MATCH_TEXT_SIZE];
	char map[SERVER_LINK_MATCH_TEXT_SIZE];
	char game_type[SERVER_LINK_MATCH_TEXT_SIZE];
	/* the starting weapons over the game type's: "br", "" its own */
	char loadout[SERVER_LINK_MATCH_TEXT_SIZE];
	int teams;
	int minimum_players;
	/* the bots to add to the match's people (0: none) */
	int bots;
	/* (Unix seconds by this server's clock: the site's expiry, less how far
	the site's clock is ahead) */
	unsigned int expires;
	int player_count;
	struct server_link_match_player players[SERVER_LINK_MATCH_PLAYERS];
	/* the playlist's veto (0 vetoes: none), its seconds and share, and the
	picks that replace a vetoed one, in turn */
	int vetoes;
	int veto_seconds;
	int veto_percent;
	int pick_count;
	char pick_maps[SERVER_LINK_MATCH_PICKS][SERVER_LINK_MATCH_TEXT_SIZE];
	char pick_game_types[SERVER_LINK_MATCH_PICKS][SERVER_LINK_MATCH_TEXT_SIZE];
};

/* (the main thread's) what the site said of matchmaking since last asked:
SERVER_LINK_MATCH_* bits; with _NEW, its latest reservation in match; with
_CANCEL and _DONE, the match IDs in cancel and done (SERVER_LINK_MATCH_ID_SIZE
each; "" otherwise). The site sends a reservation again with each answer
until the server's status shows it */
int server_link_take_match(struct server_link_match *match, char *cancel, char *done);
/* the reservation the server took (its ID; "" or NULL: none), whose tickets
server_link_check_ticket checks */
void server_link_use_match(const char *id);
/* a machine's ticket (SERVER_LINK_TICKET_SIZE bytes) checked against that
reservation, this server and now (Unix seconds, this server's: checked by
the site's clock where the reservation said it): 0 and its account (16
bytes), slot, team (-1 none), players and whether the slot is a profile's;
else not 0, and why in words */
int server_link_check_ticket(const unsigned char *ticket, unsigned int now, unsigned char *account, int *slot,
	int *team, int *players, int *profile, const char **why);

/* ---------- donated servers (server_matchmaking.c; docs/delta/control.md,
Donated servers): plain types too */

enum
{
	SERVER_LINK_DONATE_STATE_SIZE = 16,
	SERVER_LINK_DONATE_LINE_SIZE = 128,
	SERVER_LINK_DONATE_WANTED = 64,
	SERVER_LINK_DONATE_MAP_SIZE = 64,
	SERVER_LINK_DONATE_PROBLEMS = 8,
	SERVER_LINK_DONATE_PROBLEM_SIZE = 64,
	SERVER_LINK_DONATE_INVITE_SIZE = 10,
};

struct server_link_donate
{
	/* pending, approved, suspended, rejected, wrong_network, invite, off */
	char state[SERVER_LINK_DONATE_STATE_SIZE];
	/* the line the players are shown ("" until staff approved it) */
	char line[SERVER_LINK_DONATE_LINE_SIZE];
	int wanted_count;
	char wanted[SERVER_LINK_DONATE_WANTED][SERVER_LINK_DONATE_MAP_SIZE];
	int problem_count;
	char problems[SERVER_LINK_DONATE_PROBLEMS][SERVER_LINK_DONATE_PROBLEM_SIZE];
};

/* (the main thread's) the network's latest word on this donated server, if
it said anything since last asked: 1 and it in donate, else 0 */
int server_link_take_donate(struct server_link_donate *donate);
/* (at start, before the link begins) the donate settings checked: the
network's domain, the donor's handle and the invite as the site takes them,
and the link's address the network's (HALO_DEDICATED_LINK_URL, else
https:// and the domain, set here). 1 and the invite as the site writes it
(SERVER_LINK_DONATE_INVITE_SIZE), else 0 and why in words */
int server_link_donate_check(const char *domain, const char *handle, const char *invite, char *clean_invite,
	char *why, int why_size);
/* whether a map's name is one the site may ask a digest of */
int server_link_donate_map_valid(const char *name);
/* a player's address as a donated server's files keep it, in place: its last
part "x" (control_link_mask_address) */
void server_link_mask_address(char *text);

/* matchmaking's admission rules (control_link_protocol.c's): one header for
both sides, plain types */
#include "server_match_rules.h"


#endif
