/*
H2_NAMEPLATE.H

(Halo 2 and Halo 3 modes) The plate behind each player's name in the
pregame lobby, from Delta grants alone (h2_nameplate.c).
*/

#ifndef __H2_NAMEPLATE_H
#define __H2_NAMEPLATE_H

/* a player's level as Halo 2 had it (its Bungie.net level, 0 to 7; 1 the
plain plate everyone has), or in Halo 3 mode its roster bar (0 plain to 3):
the host's word for that machine's player, plain when it said none or the
game isn't on Delta */
int h2_nameplate_level(long machine_index, short controller);
/* the lobby's nameplates, each frame (halo2_mode.c): a joiner's grants to
the host, the host's checks and its table to every machine */
void h2_nameplate_lobby_tick(void);
/* a machine's stream message in the lobby (h2_emblem_net_lobby_message;
machine_index NONE on a joiner): TRUE if it was kind 58 (taken or dropped) */
boolean h2_nameplate_lobby_message(long machine_index, void const *message, long size);

/* Halo 2's plate image for a level: level > 1 ? level - 1 : 0 (the
pregame lobby's item_background, network_session_screens.cpp) */
static inline int h2_nameplate_image(int level)
{
	return level > 1 && level <= 7 ? level - 1 : 0;
}

/* Halo 3's roster bar for a level (roster_unfocused_ui's four: plain,
Seventh Column, Pro, Bungie): ours, as Halo 3's code is not to hand - a
Halo 3 grant's plate is its bar (0 to 3), anything past it plain */
static inline int h3_nameplate_bar(int level)
{
	return level >= 0 && level <= 3 ? level : 0;
}

#endif
