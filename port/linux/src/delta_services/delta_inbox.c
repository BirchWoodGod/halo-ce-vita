/*
DELTA_INBOX.C

Service 12, inbox (delta_inbox.h): the messages of the friends state as
last read (delta_social.c's), for a title's menus.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_inbox.h"
#include "delta_social.h"
#include "delta_identity.h"
#include "delta_titles.h"
#include "../social.h"

#include <stdio.h>
#include <string.h>

int delta_inbox_messages(int title, struct delta_inbox_message *rows, int most)
{
	const struct delta_title *row = delta_title(titles_known(title));
	int length = row && row->name_length > 0 ? row->name_length : 15;
	int answer = DELTA_SERVICE_OFFLINE, index, count = 0;
	const struct social_state *state = delta_social_state(&answer);

	if (!state)
		return answer;
	for (index = 0; rows && index < state->message_count && count < most; index++)
	{
		const struct social_message *message = &state->messages[index];
		struct delta_inbox_message *out = &rows[count++];

		memset(out, 0, sizeof(*out));
		delta_services_copy(out->id, (int)sizeof(out->id), message->id);
		out->kind = message->kind;
		delta_services_copy(out->from, (int)sizeof(out->from), message->from);
		delta_identity_menu_name(social_name(message->display, message->from), length, out->name, (int)sizeof(out->name));
		out->time = message->time;
		out->expires = message->expires;
		out->unread = message->unread;
		delta_services_copy(out->text, (int)sizeof(out->text), message->text[0] ? message->text :
			delta_inbox_kind_name(message->kind));
		delta_services_copy(out->invite, (int)sizeof(out->invite), message->invite);
		out->title = message->title > 0 ? titles_known(message->title) : 0;
	}
	return count;
}

int delta_inbox_unread(int title)
{
	return delta_social_messages(title);
}

const char *delta_inbox_kind_name(int kind)
{
	switch (kind)
	{
	case DELTA_INBOX_FRIEND_REQUEST:
		return "Friend Request";
	case DELTA_INBOX_GAME_INVITE:
		return "Game Invite";
	case DELTA_INBOX_PARTY_INVITE:
		return "Party Invite";
	case DELTA_INBOX_CLAN_INVITE:
		return "Clan Invite";
	default:
		return "Message";
	}
}

int delta_inbox_clan(int title, char *clan, int size, int *level)
{
	(void)title;
	if (clan && size > 0)
		clan[0] = 0;
	if (level)
		*level = 0;
	return DELTA_SERVICE_NOT_YET;
}
