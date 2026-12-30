/*
DELTA_INBOX.H

Service 12, inbox and clans in menus. Messages: everything waiting for
the player's answer - friend requests, game invites, party invites and
clan recruits - as one list, newest first, as Halo 2's message list on its
XBOX LIVE screen shows it. They come with the friends state (the site's
"messages", social.h's struct social_message): made of what Delta keeps
for each (a request answered on the site is gone here too), with what the
player has read kept on Delta, so the unread count is the same on every
copy. Read, accepted and declined through delta_social_act
(DELTA_SOCIAL_ACT_MESSAGE_*). Text only, never voice mail. Free text, mutes
on the profile and a player's clan name and level for Halo 2's menu fields
come later.

Privacy is the site's: a blocked player's request or invite never reaches
the list, an invite needs a friend, and a decline is never told to its
sender. A message names its sender by handle and Delta Tag only.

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
	DELTA_INBOX_ID_SIZE = 64,
	DELTA_INBOX_HANDLE_SIZE = 24,
	DELTA_INBOX_NAME_SIZE = 32,
	DELTA_INBOX_INVITE_ID_SIZE = 40,
};

/* a message's kind */
enum
{
	DELTA_INBOX_OTHER = 0,
	DELTA_INBOX_FRIEND_REQUEST,
	DELTA_INBOX_GAME_INVITE,
	DELTA_INBOX_PARTY_INVITE,
	DELTA_INBOX_CLAN_INVITE,
};

struct delta_inbox_message
{
	/* its ID (DELTA_SOCIAL_ACT_MESSAGE_* name it by this) */
	char id[DELTA_INBOX_ID_SIZE];
	int kind;
	/* the sender's handle, and their Delta Tag as the title's menus show it */
	char from[DELTA_INBOX_HANDLE_SIZE];
	char name[DELTA_INBOX_NAME_SIZE];
	long long time;
	long long expires;
	int unread;
	/* one plain line ("Invited you to play Halo 2: Lockout.") */
	char text[DELTA_INBOX_TEXT_SIZE];
	/* a game invite's: its pending invite's ID and the title it leads to
	(titles.h's; 0 Halo 1's) */
	char invite[DELTA_INBOX_INVITE_ID_SIZE];
	int title;
};

/* the player's messages as title's menus list them, newest first, up to
most: the count, or DELTA_SERVICE_OFFLINE (no profile here) / _WAITING
(not loaded yet). 0 from a site that sends none */
int delta_inbox_messages(int title, struct delta_inbox_message *rows, int most);
/* how many are unread: as delta_social_messages */
int delta_inbox_unread(int title);
/* a kind's plain name ("Friend Request", "Game Invite", "Party Invite",
"Clan Invite") */
const char *delta_inbox_kind_name(int kind);
/* a player's clan name and level as a title's menus show them: NOT_YET
(clan "" and level 0) */
int delta_inbox_clan(int title, char *clan, int size, int *level);

#endif
