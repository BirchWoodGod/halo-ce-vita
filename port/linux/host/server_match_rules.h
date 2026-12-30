/*
SERVER_MATCH_RULES.H

Matchmaking's admission rules (control_link_protocol.c), in plain types
alone (int, unsigned int: the game's units, whose long is 32 bits, call
them through server_link.h, and the tests run them). docs/delta/control.md,
Matchmaking; docs/delta/peer.md, Match tickets.

- control_link_match_ticket_wait: the milliseconds a machine without a
  ticket gets: TICKET_WAIT while the match waits for its players,
  PLAYING_WAIT while it is played, at most FULL_WAIT while the game is full
  with reserved places open, at most REFUSED_WAIT for a machine dropped
  before in this match for no ticket or no proof
- control_link_match_crowded: machines without a ticket push out reserved
  players (no wait at all): the game is full, and they have more players
  than the reserved places still open (a joiner's own place is in both
  counts, never counted against it)
- control_link_match_full: the game is full with reserved places open
- control_link_match_identity_wait: the milliseconds a profile's ticket
  waits for its proof (REFUSED_IDENTITY_WAIT for a machine dropped before
  in this match for no ticket or no proof)
- control_link_match_pending: what to do with a machine holding a
  profile's ticket: wait, admit, or drop
- the room: how long each reserved place stayed open while the game was
  full (and not crowded: those machines are dropped at once). A reserved
  player is kept out, so never a no-show, only when their place was open
  that way for KEPT_OUT in all
- control_link_match_no_show: whether a reserved player who never came is
  a no-show
- control_link_match_grows: whether the site's reservation again for the
  match taken, with more players, adds them (players who searched later,
  filling the match's open places; chupathingyce #4128): while it waits or
  plays, the same playlist, map, game type, loadout and teams, every player taken
  still there as they were, more of them, all within the reservation's
  most, and their players within the game's
*/

#ifndef SERVER_MATCH_RULES_H
#define SERVER_MATCH_RULES_H

enum
{
	CONTROL_LINK_MATCH_TICKET_WAIT = 10000,
	CONTROL_LINK_MATCH_PLAYING_WAIT = 3000,
	CONTROL_LINK_MATCH_FULL_WAIT = 5000,
	CONTROL_LINK_MATCH_REFUSED_WAIT = 2000,
	CONTROL_LINK_MATCH_IDENTITY_WAIT = 30000,
	CONTROL_LINK_MATCH_REFUSED_IDENTITY_WAIT = 12000,
	/* (a third of the 45 s the server waits for the match's players) */
	CONTROL_LINK_MATCH_KEPT_OUT = 15000,
	/* the reserved places the room keeps (the reservation's most) */
	CONTROL_LINK_MATCH_ROOM_SLOTS = 16,
	CONTROL_LINK_MATCH_PENDING_WAIT = 0,
	CONTROL_LINK_MATCH_PENDING_ADMIT,
	CONTROL_LINK_MATCH_PENDING_SLOT_TAKEN,
	CONTROL_LINK_MATCH_PENDING_OTHER_ACCOUNT,
	CONTROL_LINK_MATCH_PENDING_NOT_VERIFIED,
};

struct control_link_match_room
{
	/* the last frame it was noted full (milliseconds; 0: not full then) */
	unsigned int last;
	/* each reserved slot's milliseconds open while the game was full */
	unsigned int held[CONTROL_LINK_MATCH_ROOM_SLOTS];
};

int control_link_match_ticket_wait(int playing, int full, int refused);
int control_link_match_crowded(int maximum_players, int players, int unticketed_players, int open_places);
int control_link_match_full(int maximum_players, int players, int open_places);
int control_link_match_identity_wait(int refused);
int control_link_match_pending(int slot_taken, int verified, int same_account, unsigned int waited, int refused);
/* (each frame the match waits for its players) the room noted at now
(milliseconds): open, each slot's 1 while its reserved place is open (no
machine admitted to it or holding its ticket). Full while crowded counts
for nothing: those machines are dropped at once */
void control_link_match_note_room(struct control_link_match_room *room, int full, int crowded, unsigned int now,
	const int *open, int slot_count);
int control_link_match_kept_out(const struct control_link_match_room *room, int slot);
int control_link_match_no_show(int arrived, int waited_whole, int kept_out);
/* open: waiting or playing; same_setup: the same playlist, map, game type
and teams; kept: how many of the taken players are in the new one as they
were (the same account, slot, team, players and kind); the counts of
places (taken, new), and the new one's players against the game's most */
int control_link_match_grows(int open, int same_setup, int kept, int taken_count, int new_count, int new_players,
	int maximum_players);

#endif
