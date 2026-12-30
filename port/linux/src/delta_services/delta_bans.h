/*
DELTA_BANS.H

Service 11, matchmaking bans: the network's own (a profile's and a
machine's), with the reason's text a title shows when it keeps a player
out of matchmaking. Custom games and servers keep their own bans (Delta
Control's, per server), unchanged. Planned after New Year: until then no
one is banned network-wide.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_BANS_H
#define DELTA_BANS_H

enum
{
	DELTA_BAN_REASON_SIZE = 160,
};

struct delta_ban
{
	int banned;
	/* Unix time it ends (0: not banned, or never ends) */
	long long until;
	char reason[DELTA_BAN_REASON_SIZE];
};

/* whether the player is kept out of a title's matchmaking: NOT_YET (ban
says not banned) */
int delta_bans_matchmaking(int title, unsigned long long player, struct delta_ban *ban);

#endif
