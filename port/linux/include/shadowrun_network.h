/*
SHADOWRUN_NETWORK.H

The Shadowrun prototype's game type in a network game
(port/common/modes/shadowrun/game/shadowrun_network.c), in Shadowrun mode only. The host
decides everything (its rounds, money, purchases, essence, casts); its
clients are sent its state over Delta Peer (SHADOWRUN_STATE, both ends in
Shadowrun mode with the shadowrun capability) and send it their players'
purchases and magic selections (SHADOWRUN_REQUEST). Halo's messages and
OpenCE's are unchanged; a machine outside Shadowrun mode never offers it.

Its own executable sends purchases and selections in the player's action
(0x9C1D0, applied at 0xA0380) and keeps money client-side (+0x1C); casts
are its unit control 0x8000. Here the host holds the money, a purchase is
a request it checks, and a cast is the grenade button with a magic
selected, which the host turns into a cast for its copy of the player.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_NETWORK_H
#define SHADOWRUN_NETWORK_H

/* ---------- the game type's (game_engine_shadowrun.c) */

/* its round, as the host has it */
struct shadowrun_network_round
{
	long round;
	long team_rounds[2];
	long team_lives[2];
	boolean buy_phase;
	boolean between_rounds;
	boolean buy_menus_closed;
	boolean game_over;
	boolean artifact_taken;
	boolean capturing;
	long phase_start_time;
	long round_start_time;
	long capture_ticks;
};

/* a player's round */
struct shadowrun_network_player
{
	long money;
	long kills;
	long magic_kills;
	long deaths;
	long death_round;
	boolean last_survivor;
	boolean zombie;
};

void game_engine_shadowrun_network_round(struct shadowrun_network_round *round);
void game_engine_shadowrun_network_set_round(struct shadowrun_network_round const *round);
boolean game_engine_shadowrun_network_player(long player_index, struct shadowrun_network_player *player);
void game_engine_shadowrun_network_set_player(long player_index, struct shadowrun_network_player const *player);

/* ---------- the abilities' (shadowrun_abilities.c) */

/* a player's unit's abilities, as the host has them */
struct shadowrun_network_abilities
{
	unsigned long charges;      /* a bit an ability it has */
	byte tech[16];
	long selected_slot;
	real essence;
	long essence_held;
	long cooldown;
	boolean ghost;
	boolean spirit_animal;
	boolean gliding;            /* its Glider (its object's 0x1A4 below 1) */
	long casts;                 /* counted up a cast, its slot below */
	long cast_slot;
};

/* FALSE when the player has no unit */
boolean shadowrun_abilities_network(long player_index, struct shadowrun_network_abilities *abilities);
/* (a client) set from its host's; its own selection kept while a request
for it is on its way */
void shadowrun_abilities_network_set(long player_index, struct shadowrun_network_abilities const *abilities,
	boolean keep_selection);
/* a player's grenade button made a cast with a magic selected (its
0x9B810): the button taken from the unit's controls, the cast asked of the
abilities; on every machine, as the player's action reaches its unit */
void shadowrun_abilities_player_control(long player_index, word *control_flags);

/* ---------- the buy menu's (shadowrun_buy_menu.c) */

/* (the host) a purchase of an item of its table, a gift of 250 to a
teammate, a rack for the weapon held, for any player: checked as its own
menu checks them. TRUE when made */
boolean shadowrun_buy_menu_apply_item(long player_index, long item);
boolean shadowrun_buy_menu_apply_gift(long player_index, long teammate_player_index);
boolean shadowrun_buy_menu_apply_rack(long player_index);

/* ---------- this module's */

enum
{
	_shadowrun_request_buy = 1,
	_shadowrun_request_gift,
	_shadowrun_request_rack,
	_shadowrun_request_select,
	_shadowrun_request_race,
	NUMBER_OF_SHADOWRUN_REQUESTS
};

/* at the start, in Shadowrun mode: its Delta Peer handlers (which make
this machine offer shadowrun) */
void shadowrun_network_register(void);
/* a new map: every request and state forgotten */
void shadowrun_network_reset(void);
/* each tick of its game type (the host sends its state; a client sends
what it asked for and has not seen done) */
void shadowrun_network_update(void);
/* whether this machine is a client of a network game: its game type's
state is its host's */
boolean shadowrun_network_client(void);
/* (a client) a player's purchase or selection asked of the host */
void shadowrun_network_request(long player_index, long kind, long argument);
/* (a client) whether a player's request of that kind waits for its host
to take it */
boolean shadowrun_network_request_pending(long player_index, long kind);

/* the console link's (shadowrun_network.c): a client's while its host is a
console without Delta Peer, and the test of a console host's */
boolean shadowrun_network_console_host(void);
void shadowrun_network_console_link_client_frame(boolean joined, unsigned long host_address, long machine_index);
void shadowrun_network_console_link_host_frame(unsigned char const *machine_indices, unsigned long const *addresses,
	int count);

#endif
