/*
DELTA_INBOX.H

Service 12, inbox and clans in menus: messages between friends (Halo 2's
messages and voice mail, Halo 3's message compose), friend requests and
invites as messages, a player's clan name and level for Halo 2's menu
fields, mutes kept on the profile, and a player review turned into a
report. Planned after New Year: an empty inbox until then.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_INBOX_H
#define DELTA_INBOX_H

enum
{
	DELTA_INBOX_TEXT_SIZE = 256,
	DELTA_INBOX_CLAN_SIZE = 32,
};

struct delta_inbox_message
{
	char from[24];
	long long time;
	int kind;
	char text[DELTA_INBOX_TEXT_SIZE];
};

/* a player's messages: NOT_YET (none) */
int delta_inbox_messages(int title, struct delta_inbox_message *rows, int most);
/* a player's clan name and level as a title's menus show them: NOT_YET
(clan "" and level 0) */
int delta_inbox_clan(int title, char *clan, int size, int *level);

#endif
