/*
SHADOWRUN_BUY_MENU.H

The Shadowrun prototype's buy menu (port/common/modes/shadowrun/game/shadowrun_buy_menu.c)
and its HUD (the selected magic, essence), in Shadowrun mode's game type
only, and the game type's money it spends
(source/game/game_engine_shadowrun.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_BUY_MENU_H
#define SHADOWRUN_BUY_MENU_H

/* ---------- the game type's (game_engine_shadowrun.c) */

/* whether the ShadowRun game type is being played */
boolean game_engine_shadowrun_running(void);
/* port: Halo's Slayer or Team Slayer in Shadowrun mode, with the shop (ours) */
boolean game_engine_shadowrun_slayer_shop(void);
/* whether the money, the shop and the HUD are played: the ShadowRun game
type, or Slayer's shop */
boolean game_engine_shadowrun_shop(void);
/* (game_engine.c) Slayer's shop: a new map's, a new player's ($0), and a
death's money (the host's) */
void game_engine_shadowrun_slayer_new_map(void);
/* (game_engine_update) its network state and spells each tick */
void game_engine_shadowrun_slayer_update(void);
void game_engine_shadowrun_slayer_player_added(long player_index);
void game_engine_shadowrun_slayer_killed(long killing_player_index, long dead_player_index, boolean friendly_fire);
/* the 2005 build's Assault rules, not the 2004 build's ShadowRun */
boolean game_engine_shadowrun_assault(void);
/* port: Shadowrun, the reversed game (HCH's 2005 menus): Assault's rules, the ends swapped */
boolean game_engine_shadowrun_reversed(void);
/* a player's money (its player's 0x178), and set */
long game_engine_shadowrun_money(long player_index);
void game_engine_shadowrun_set_money(long player_index, long money);
/* a player's magic kills (its player's 0xA8: its creatures' kills) */
long game_engine_shadowrun_magic_kills(long player_index);
/* whether its menus stay open (its 0x95840: the buy phase, or between
rounds) */
boolean game_engine_shadowrun_menus_held(void);

/* what its game type's HUD (its engine's 0x95C60) shows a player: the
phase's time left (0 the round, 1 the buy phase, 2 between rounds), whether
the artifact is out (sudden death at the round's time), a capture's count,
whether the player is the last defender near the artifact, the team's
lives (its 0x2A2444 + 1) and whether the player is a zombie */
struct shadowrun_hud_state
{
	long phase;
	long ticks_left;
	boolean artifact_taken;
	boolean capturing;
	long capture_ticks;
	boolean last_survivor;
	long lives;
	boolean zombie;   /* its player's 0x3F: "Z O M B I E" */
	boolean overtime; /* the 2005 build's Assault: "Sudden Death: m:ss" (0xA0D00) */
	/* port: the objective markers (ours, after HCH's Team HUD 2): a
	carried artifact on its carrier, a loose one, and while the player
	carries one, the delivery points */
	long objective_count;
	struct
	{
		real_point3d position;
		long kind;
	} objectives[8];
};
enum
{
	_shadowrun_objective_carrier,
	_shadowrun_objective_loose,
	_shadowrun_objective_delivery,
};
boolean game_engine_shadowrun_hud_state(long player_index, struct shadowrun_hud_state *state);

/* a dead player brought back where its body lay (Resurrection: its
player's 0x1A0 place and 0x1AC flag, spawned at once): FALSE when its
game type is not running */
boolean game_engine_shadowrun_resurrect(long player_index, real_point3d const *position);

/* ---------- the buy menu's (shadowrun_buy_menu.c) */

/* a local player's menu opened (its 0x86B00), closed (0x86BF0), and
whether it is open */
void shadowrun_buy_menu_open(short local_player_index);
void shadowrun_buy_menu_close(short local_player_index);
boolean shadowrun_buy_menu_is_open(short local_player_index);
/* (its game type, each tick of the buy phase) a local player's menu
opened, unless the player shut it in this phase */
void shadowrun_buy_menu_open_for_phase(short local_player_index);
/* whether the keyboard's key for an item slot (1 LB, 2 RB) is the slot's
now, not a stock action's: Shadowrun mode's 2005 slots with an item there */
boolean shadowrun_buy_menu_slot_key_taken(short slot);
/* whether a local player's menu or item wheel is up: the d-pad and the
chat's keys are theirs (chat.c) */
boolean shadowrun_buy_menu_takes_input(short local_player_index);
/* port: a bot's shopping, the host's (mpbots.c, each of its ticks): a
second gun it can pay for, then grenades */
void shadowrun_buy_menu_bot_update(long player_index);
/* every local player's, a new map */
void shadowrun_buy_menu_reset(void);

/* a local player's input this update (its 0x9B810's part): its menu's
buttons and stick, the magic selection, and the grenade button made a
cast with a magic selected. The stick and buttons the menu takes are
taken from the player (throttle and unit control flags) */
void shadowrun_buy_menu_player_input(short local_player_index, real *throttle_forward, real *throttle_left,
	unsigned long *unit_control_flags, boolean accept, boolean back);

/* a local player's HUD (its 0x90230): the selected magic's name, the
essence meter and the open menu */
void shadowrun_buy_menu_rasterize(short local_player_index);

#endif
