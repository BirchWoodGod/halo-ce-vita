/*
DELTA_SOCIAL.C

Service 6, social (delta_social.h): today's friends state, read through
the backend.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_social.h"
#include "delta_identity.h"
#include "delta_titles.h"
#include "../social.h"

#include <stdio.h>
#include <string.h>

/* the friends state as last read (its serial: the backend's) */
static struct
{
	struct social_state state;
	int serial;
	int answer;
	int read;
} kept = { .serial = -1 };

/* the state brought up to date: DELTA_SERVICE_OK, _WAITING or _OFFLINE.
A read says the state is still wanted and nothing about where the player
is: a friends screen says that itself, once (delta_social_screen) */
static int read_state(void)
{
	const struct delta_services_backend *backend = delta_services_backend();
	char handle[DELTA_SOCIAL_HANDLE_SIZE];

	if (!backend->profile_linked || !backend->profile_linked(handle, (int)sizeof(handle)) || !backend->social_state)
		return DELTA_SERVICE_OFFLINE;
	if (backend->social_keep)
		backend->social_keep();
	kept.answer = backend->social_state(&kept.state, &kept.serial);
	if (kept.answer == DELTA_SERVICE_OK)
		kept.read = 1;
	/* (a state read before stays shown while the next is asked for) */
	if (kept.read)
		return DELTA_SERVICE_OK;
	return kept.answer == DELTA_SERVICE_OFFLINE ? DELTA_SERVICE_OFFLINE : DELTA_SERVICE_WAITING;
}

int delta_social_friends(int title, struct delta_social_friend *rows, int most)
{
	const struct delta_title *row = delta_title(titles_known(title));
	int length = row && row->name_length > 0 ? row->name_length : 15;
	int state = read_state(), index, count = 0;

	if (state != DELTA_SERVICE_OK)
		return state;
	for (index = 0; rows && index < kept.state.friend_count && count < most; index++)
	{
		const struct social_friend *buddy = &kept.state.friends[index];
		struct delta_social_friend *out = &rows[count++];

		memset(out, 0, sizeof(*out));
		delta_services_copy(out->handle, (int)sizeof(out->handle), buddy->handle);
		delta_identity_menu_name(social_name(buddy->display, buddy->handle), length, out->name, (int)sizeof(out->name));
		social_friend_status(buddy, out->status, (int)sizeof(out->status));
		out->online = buddy->online;
		out->playing = buddy->playing;
		out->joinable = buddy->joinable;
	}
	return count;
}

void delta_social_summarize(struct delta_social_summary *summary)
{
	if (!summary)
		return;
	memset(summary, 0, sizeof(*summary));
	summary->state = read_state();
	if (summary->state != DELTA_SERVICE_OK)
		return;
	summary->friends = kept.state.friend_count;
	summary->online = social_online_count(&kept.state);
	summary->requests = kept.state.request_count;
	summary->invites = kept.state.invite_count;
}

int delta_social_summary_line(const struct delta_social_summary *summary, char *text, int size)
{
	int length;

	if (!text || size <= 0)
		return 0;
	if (!summary || summary->state == DELTA_SERVICE_OFFLINE)
		length = snprintf(text, (size_t)size, "%s", "Not signed in to Delta");
	else if (summary->state != DELTA_SERVICE_OK)
		length = snprintf(text, (size_t)size, "%s", "Friends: loading");
	else if (!summary->friends)
		length = snprintf(text, (size_t)size, "%s", "No friends yet");
	else
		length = snprintf(text, (size_t)size, "%d of %d friend%s online", summary->online, summary->friends,
			summary->friends == 1 ? "" : "s");
	if (length < 0)
		length = 0;
	return length < size ? length : size - 1;
}

void delta_social_screen(int open)
{
	const struct delta_services_backend *backend = delta_services_backend();
	static int said = -1;

	open = open != 0;
	if (open == said)
		return;
	said = open;
	if (backend->social_where)
		backend->social_where(0, open);
}

int delta_social_own_tag(char *tag, int size, char *handle, int handle_size)
{
	const struct delta_services_backend *backend = delta_services_backend();

	if (tag && size > 0)
		tag[0] = 0;
	if (!handle || handle_size <= 0)
		return 0;
	handle[0] = 0;
	if (!backend->profile_linked || !backend->profile_linked(handle, handle_size) || !handle[0])
		return 0;
	read_state();
	delta_services_copy(tag, size, social_name(kept.read ? kept.state.display : "", handle));
	return 1;
}

int delta_social_invite_fields(char *fields, int size, int title, const char *handle, const char *invite)
{
	int length = social_invite_fields(fields, size, handle, invite);

	/* (a title's only with a game to name) */
	if (length < 0 || !invite || !invite[0])
		return length;
	length = delta_title_append_field(fields, size, title);
	if (length < 0)
		fields[0] = 0;
	return length;
}

int delta_social_messages(int title)
{
	(void)title;
	return DELTA_SERVICE_NOT_YET;
}
