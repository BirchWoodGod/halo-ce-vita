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

/* the join asked for (its serial: the backend's; 0 none) */
static int join_serial;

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
		social_friend_status_in(buddy, title, out->status, (int)sizeof(out->status));
		out->online = buddy->online;
		out->playing = buddy->playing;
		out->joinable = buddy->joinable;
		out->title = buddy->title;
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

int delta_social_join(int title, const char *handle, char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	const struct social_friend *buddy = NULL;
	int index, serial;
	char spare[2];

	if (!line || size <= 0)
		line = spare, size = (int)sizeof(spare);
	line[0] = 0;
	if (read_state() == DELTA_SERVICE_OFFLINE)
	{
		delta_services_copy(line, size, "Sign in to Delta to join your friends.");
		return DELTA_SERVICE_OFFLINE;
	}
	if (!kept.read)
	{
		delta_services_copy(line, size, "Your Delta friends list is on its way.");
		return DELTA_SERVICE_REFUSED;
	}
	for (index = 0; handle && handle[0] && index < kept.state.friend_count; index++)
	{
		if (!strcmp(kept.state.friends[index].handle, handle))
			buddy = &kept.state.friends[index];
	}
	if (!buddy)
	{
		delta_services_copy(line, size, social_join_refusal("unknown"));
		return DELTA_SERVICE_REFUSED;
	}
	if (social_friend_join_check(buddy, titles_known(title), line, size) != SOCIAL_FRIEND_JOIN_ASK)
		return DELTA_SERVICE_REFUSED;
	line[0] = 0;
	if (!backend->social_join || !backend->social_join_answer)
	{
		delta_services_copy(line, size, "Can't join right now.");
		return DELTA_SERVICE_REFUSED;
	}
	serial = backend->social_join(handle);
	if (serial <= 0)
	{
		delta_services_copy(line, size, "Still sending. Try again in a moment.");
		return DELTA_SERVICE_REFUSED;
	}
	join_serial = serial;
	return DELTA_SERVICE_WAITING;
}

int delta_social_join_answer(char *link, int size, char *line, int line_size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int answer;

	if (link && size > 0)
		link[0] = 0;
	if (line && line_size > 0)
		line[0] = 0;
	if (!join_serial || !backend->social_join_answer)
		return DELTA_SERVICE_BAD;
	answer = backend->social_join_answer(join_serial, link, size, line, line_size);
	if (answer != DELTA_SERVICE_WAITING)
		join_serial = 0;
	if (answer == DELTA_SERVICE_REFUSED && line && line_size > 0 && !line[0])
		delta_services_copy(line, line_size, "Can't join right now.");
	return answer;
}

int delta_social_messages(int title)
{
	(void)title;
	return DELTA_SERVICE_NOT_YET;
}
