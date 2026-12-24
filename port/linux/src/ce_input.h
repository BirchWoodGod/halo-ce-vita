/*
CE_INPUT.H

Our player's input to a Custom Edition 1.0.10 server (ce_input.c): the
client updates (delta 13, client_game_update) the 1.0.10 client sends, as
our captures of it show them:
  - one update a payload, reliable, at most one each game tick (30 a
    second); a slower client sends fewer, each covering the ticks since
    the last (its 5-bit tick count);
  - always partial: only the fields that changed since the last update
    sent (the first one's against all zero);
  - each with the next update number (6 bits); the server's local player
    update (delta 35, 36 in a vehicle) names the last it took, and the
    client stops sending while 63 are untaken.
The update holds the player's wishes, never its position: the server
moves the player. So that a server's checks (SAPP's antiwarp, aimbot_ban)
see what a stock client sends: updates go out steadily, a stall sends one
update covering the ticks missed (never a burst), and the facing sent is
the player's own, never changed by corrections (one that is not a number
sends the last facing again).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_INPUT_H
#define CE_INPUT_H

enum
{
	/* the update number's range (6 bits) */
	CE_INPUT_UPDATE_IDS = 64,
	/* updates sent and not yet taken, at most */
	CE_INPUT_UNTAKEN = 63,
	/* the ticks one update covers, at most (5 bits) */
	CE_INPUT_TICKS = 31,
	/* none (weapon, grenade, zoom) */
	CE_INPUT_NONE = -1,
};

/* the unit control flags (units.h's 15 bits) the wire carries: 10 of them */
#define CE_INPUT_SENT_FLAGS 0x7cd3u

/* our player's wishes this tick */
struct ce_input_action
{
	/* the unit's control flags (15 bits; those not in CE_INPUT_SENT_FLAGS
	are not sent) */
	unsigned int control_flags;
	/* radians: yaw 0 to 2 pi, pitch -pi/2 to pi/2 */
	float yaw;
	float pitch;
	/* -1 to 1: forward (back is negative), left (right is negative) */
	float forward;
	float left;
	int primary_trigger;
	/* the weapon (0 to 3), grenade type (0 or 1) and zoom level wanted, or
	CE_INPUT_NONE */
	int weapon;
	int grenade;
	int zoom;
};

/* the fields of an update, as sent */
struct ce_input_update
{
	unsigned int ticks;
	unsigned int control_bits;
	unsigned int yaw;
	unsigned int pitch;
	unsigned int throttle;
	unsigned int primary_trigger;
	unsigned int weapon;
	unsigned int grenade;
	unsigned int zoom;
};

struct ce_input
{
	/* the next update's number */
	int next_id;
	/* the last update the server took (-1: none yet) */
	int taken;
	/* ticks not yet covered by an update */
	int ticks;
	/* the newest action */
	struct ce_input_action action;
	int have_action;
	/* the last update sent (the next is against it), and the one written
	by ce_input_payload and not yet sent */
	struct ce_input_update last;
	struct ce_input_update pending;
	int have_pending;
	/* updates sent that the server hasn't said it took */
	int untaken;
};

/* a new connection's input (after a join or the next game's reconnect) */
void ce_input_reset(struct ce_input *input);
/* one game tick passed with this action (the newest counts) */
void ce_input_tick(struct ce_input *input, const struct ce_input_action *action);
/* the server took updates up to this number (local player update's
last_completed_update_id, 6 bits) */
void ce_input_taken(struct ce_input *input, int update_id);
/* updates sent and not yet taken */
int ce_input_untaken(const struct ce_input *input);
/* the update for the ticks since the last one, as a payload into out
(reliable): its length, or 0 when there is nothing to send (no tick, or
CE_INPUT_UNTAKEN untaken). Nothing counts as sent until ce_input_sent: a
send that fails (the connection's reliable slots full) leaves the input
as it was, and the next payload covers the ticks since the last update
that went */
int ce_input_payload(struct ce_input *input, unsigned char *out, int size);
/* a payload of one rcon request (delta 55: the password, at most 8
characters, and the command, at most 64; printable ASCII, anything else as
'?'), as the 1.0.10 client's console rcon sends it, reliably: its length,
or 0 when out is too small */
int ce_input_rcon_payload(const char *password, const char *command, unsigned char *out, int size);
/* the payload from ce_input_payload went out (ce_join_send said 1) */
void ce_input_sent(struct ce_input *input);

/* the wire's numbers: the 10 control bits from the unit's flags; the
throttle's 4 bits; a facing's real (one that is not a number, or not
within a turn, is 0; ce_input_payload sends the last facing for those) */
unsigned int ce_input_control_bits(unsigned int control_flags);
unsigned int ce_input_throttle(float forward, float left);
unsigned int ce_input_facing(float angle);

#endif
