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
#include "delta_presence.h"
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

/* the action asked for (its serial: the backend's; 0 none), and the
invites this player sent lately (DELTA_FRIEND_INVITE_SENT) by handle */
static struct
{
	int serial;
	int act;
	char handle[64];
} act_out;

/* (an invite counts as sent lately for the next SENT_ACTIONS actions) */
enum
{
	SENT_KEPT = 8,
	SENT_ACTIONS = 64,
};
static struct
{
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
	unsigned long count;
} sent[SENT_KEPT];
static unsigned long act_count;

/* Appear Offline as just chosen (-1 none), and the states read since */
enum
{
	APPEAR_OFFLINE_STATES = 3,
};
static struct
{
	int chosen;
	int serial;
	int states;
} appear = { -1, -1, 0 };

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

/* ---------- Halo 2's friends list

(a friend's line where Halo 2's own record says more than social.c's: a
friend in this title's menus or a game without a listed one, by what their
copy says it is doing - "Custom game", "Matchmaking · Invite only") */
static void friend_line(const struct social_friend *buddy, int title, char *text, int size)
{
	int activity = delta_presence_activity_of(buddy->activity), lobby = delta_presence_lobby_of(buddy->lobby);
	char line[DELTA_SOCIAL_STATUS_SIZE], more[64];

	social_friend_status_in(buddy, title, text, size);
	if (!buddy->online || activity == DELTA_ACTIVITY_NONE || (buddy->title && titles_known(buddy->title) !=
		titles_known(title)) || (buddy->playing && buddy->game.listed))
		return;
	/* (with what more their copy said, its keys' words: "Campaign, Co-op,
	Heroic", "Custom game, Slayer"; a key not known says nothing) */
	{
		const char *difficulty = delta_presence_difficulty_words(buddy->difficulty);
		const char *game_type = delta_presence_game_type_words(buddy->game_type);

		snprintf(more, sizeof(more), "%s%s%s%s%s", difficulty[0] && buddy->coop ? ", Co-op" : "",
			difficulty[0] ? ", " : "", difficulty, game_type[0] ? ", " : "", game_type);
	}
	snprintf(line, sizeof(line), "%s%s%s", delta_presence_activity_words(activity), more,
		lobby == DELTA_LOBBY_INVITE ? " \xC2\xB7 Invite only" : lobby == DELTA_LOBBY_FRIENDS ? " \xC2\xB7 Friends only" :
		lobby == DELTA_LOBBY_CLOSED ? " \xC2\xB7 Closed" : "");
	delta_services_copy(text, size, line);
}

/* (the newest invite from a handle: pending first, else short-lived) */
static const struct social_invite *invite_from(const char *handle)
{
	int index;

	for (index = 0; index < kept.state.pending_count; index++)
	{
		if (!strcmp(kept.state.pending[index].from, handle))
			return &kept.state.pending[index];
	}
	/* (a site from before pending invites: the short-lived ones) */
	for (index = 0; !kept.state.pending_count && index < kept.state.invite_count; index++)
	{
		if (!strcmp(kept.state.invites[index].from, handle))
			return &kept.state.invites[index];
	}
	return NULL;
}

static int sent_lately(const char *handle)
{
	int index;

	for (index = 0; index < SENT_KEPT; index++)
	{
		if (sent[index].handle[0] && !strcmp(sent[index].handle, handle) && act_count - sent[index].count < SENT_ACTIONS)
			return 1;
	}
	return 0;
}

static unsigned friend_flags(const struct social_friend *buddy, int title, const struct social_invite **invite)
{
	unsigned flags = 0;
	const struct social_invite *found = invite_from(buddy->handle);

	if (buddy->online)
		flags |= DELTA_FRIEND_ONLINE;
	if (buddy->playing || (buddy->online && delta_presence_activity_of(buddy->activity) > DELTA_ACTIVITY_MENUS))
		flags |= DELTA_FRIEND_PLAYING;
	if (buddy->joinable)
		flags |= DELTA_FRIEND_JOINABLE;
	/* (Halo 2's voice flag: online, with their voice chat on) */
	if (buddy->online && buddy->voice)
		flags |= DELTA_FRIEND_VOICE;
	if (found)
		flags |= titles_known(found->title ? found->title : TITLE_HALO1) == titles_known(title) ? DELTA_FRIEND_INVITE_HERE :
			DELTA_FRIEND_INVITE_OTHER;
	if (sent_lately(buddy->handle))
		flags |= DELTA_FRIEND_INVITE_SENT;
	if (invite)
		*invite = found;
	return flags;
}

static void person(struct delta_social_friend *out, const char *handle, const char *display, int length)
{
	memset(out, 0, sizeof(*out));
	delta_services_copy(out->handle, (int)sizeof(out->handle), handle);
	delta_identity_menu_name(social_name(display, handle), length, out->name, (int)sizeof(out->name));
}

int delta_social_people(int title, struct delta_social_friend *rows, int most)
{
	const struct delta_title *row = delta_title(titles_known(title));
	int length = row && row->name_length > 0 ? row->name_length : 15;
	int state = read_state(), pass, index, count = 0;

	if (state != DELTA_SERVICE_OK)
		return state;
	/* (passes: invites, requests in, friends online, offline, requests out) */
	for (pass = 0; rows && pass < 5; pass++)
	{
		if (pass == 1 || pass == 4)
		{
			int requests = pass == 1 ? kept.state.request_count : kept.state.outgoing_count;

			for (index = 0; index < requests && count < most; index++)
			{
				const struct social_request *request = pass == 1 ? &kept.state.requests[index] : &kept.state.outgoing[index];
				struct delta_social_friend *out = &rows[count++];

				person(out, request->handle, request->display, length);
				out->flags = pass == 1 ? DELTA_FRIEND_REQUEST_IN : DELTA_FRIEND_REQUEST_OUT;
				delta_services_copy(out->status, (int)sizeof(out->status), pass == 1 ? "Wants to be your friend" :
					"Friend request sent");
			}
			continue;
		}
		for (index = 0; index < kept.state.friend_count && count < most; index++)
		{
			const struct social_friend *buddy = &kept.state.friends[index];
			const struct social_invite *invite;
			unsigned flags = friend_flags(buddy, title, &invite);
			struct delta_social_friend *out;
			int wanted = pass == 0 ? (invite != NULL) : !invite && (pass == 2 ? buddy->online : !buddy->online);

			if (!wanted)
				continue;
			out = &rows[count++];
			person(out, buddy->handle, buddy->display, length);
			friend_line(buddy, title, out->status, (int)sizeof(out->status));
			out->online = buddy->online;
			out->playing = buddy->playing;
			out->joinable = buddy->joinable;
			out->title = buddy->title;
			out->flags = flags;
			if (invite)
			{
				char line[DELTA_SOCIAL_STATUS_SIZE];
				int other = invite->title ? titles_known(invite->title) : TITLE_HALO1;

				delta_services_copy(out->invite, (int)sizeof(out->invite), invite->id);
				out->invite_title = invite->title;
				if (other != titles_known(title) && titles_plain_name(other)[0])
					snprintf(line, sizeof(line), "Invited you to %s", titles_plain_name(other));
				else
					snprintf(line, sizeof(line), "%s", "Invited you to their game");
				delta_services_copy(out->status, (int)sizeof(out->status), line);
			}
		}
	}
	return count;
}

unsigned delta_social_flags(int title, const char *handle)
{
	struct delta_social_friend rows[64];
	int count = handle && handle[0] ? delta_social_people(title, rows, 64) : 0, index;

	for (index = 0; index < count; index++)
	{
		if (!strcmp(rows[index].handle, handle))
			return rows[index].flags;
	}
	return 0;
}

int delta_social_pending(int title, struct delta_social_invite *rows, int most)
{
	const struct delta_title *row = delta_title(titles_known(title));
	int length = row && row->name_length > 0 ? row->name_length : 15;
	int state = read_state(), index, count = 0, from_pending = kept.state.pending_count > 0;
	int total = from_pending ? kept.state.pending_count : kept.state.invite_count;

	if (state != DELTA_SERVICE_OK)
		return state;
	for (index = 0; rows && index < total && count < most; index++)
	{
		const struct social_invite *invite = from_pending ? &kept.state.pending[index] : &kept.state.invites[index];
		struct delta_social_invite *out = &rows[count++];

		memset(out, 0, sizeof(*out));
		delta_services_copy(out->id, (int)sizeof(out->id), invite->id);
		delta_services_copy(out->handle, (int)sizeof(out->handle), invite->from);
		delta_identity_menu_name(social_name(invite->display, invite->from), length, out->name, (int)sizeof(out->name));
		if (invite->game.listed)
			social_game_line(&invite->game, out->game, (int)sizeof(out->game));
		out->title = invite->title;
		out->expires = invite->expires;
	}
	return count;
}

int delta_social_recent(struct delta_social_recent *rows, int most)
{
	int state = read_state(), index, count = 0;

	if (state != DELTA_SERVICE_OK)
		return state;
	for (index = 0; rows && index < kept.state.recent_count && count < most; index++)
	{
		const struct social_recent *player = &kept.state.recent[index];
		struct delta_social_recent *out = &rows[count++];

		memset(out, 0, sizeof(*out));
		delta_services_copy(out->handle, (int)sizeof(out->handle), player->handle);
		delta_identity_menu_name(social_name(player->display, player->handle), 15, out->name, (int)sizeof(out->name));
		delta_services_copy(out->status, (int)sizeof(out->status), player->is_friend ? "Friend" : player->requested ?
			"Friend request sent" : player->map[0] ? player->map : "Played with you lately");
		out->is_friend = player->is_friend;
		out->requested = player->requested;
		if (delta_social_halo2_look(player->halo2_look, NULL, NULL))
			delta_services_copy(out->halo2_look, (int)sizeof(out->halo2_look), player->halo2_look);
	}
	return count;
}

int delta_social_halo2_look(const char *look, int *model, int *color)
{
	unsigned int v[8];
	char end;
	int k;

	if (!look || sscanf(look, "%u %u %u %u %u %u %u %u%c", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7],
		&end) != 8)
	{
		return 0;
	}
	for (k = 0; k < 8; k++)
	{
		if (v[k] > 255)
			return 0;
	}
	/* (h2_emblem.c's order: four colors, the foreground, the background,
	the flags, the model) */
	if (model)
		*model = v[7] ? 1 : 0;
	if (color)
		*color = (int)v[0];
	return 1;
}

int delta_social_join_recent(const char *handle, char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int state = read_state(), index, found = 0, serial;

	if (line && size > 0)
		line[0] = 0;
	if (state == DELTA_SERVICE_OFFLINE)
	{
		delta_services_copy(line, size, "Sign in to Delta to join your friends.");
		return DELTA_SERVICE_OFFLINE;
	}
	if (state != DELTA_SERVICE_OK)
	{
		delta_services_copy(line, size, "Your recent players are on their way.");
		return DELTA_SERVICE_REFUSED;
	}
	for (index = 0; handle && handle[0] && index < kept.state.recent_count; index++)
		found |= !strcmp(kept.state.recent[index].handle, handle);
	if (!found)
	{
		delta_services_copy(line, size, "They aren't on your recent players.");
		return DELTA_SERVICE_REFUSED;
	}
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

int delta_social_act(int act, const char *handle, char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int serial, invite_answer = act == DELTA_SOCIAL_ACT_INVITE_ACCEPT || act == DELTA_SOCIAL_ACT_INVITE_DECLINE;
	int message = act == DELTA_SOCIAL_ACT_MESSAGE_READ || act == DELTA_SOCIAL_ACT_MESSAGE_ACCEPT ||
		act == DELTA_SOCIAL_ACT_MESSAGE_DECLINE;
	char spare[2];

	if (!line || size <= 0)
		line = spare, size = (int)sizeof(spare);
	line[0] = 0;
	if (act < 0 || act >= NUMBER_OF_DELTA_SOCIAL_ACTS || !handle ||
		!(message ? social_message_id_valid(handle) : invite_answer ? social_invite_id_valid(handle) : social_handle_valid(handle)))
	{
		delta_services_copy(line, size, "Can't do that.");
		return DELTA_SERVICE_BAD;
	}
	if (read_state() == DELTA_SERVICE_OFFLINE)
	{
		delta_services_copy(line, size, "Sign in to Delta first.");
		return DELTA_SERVICE_OFFLINE;
	}
	if (!backend->social_act || !backend->social_act_answer)
	{
		delta_services_copy(line, size, "Can't do that right now.");
		return DELTA_SERVICE_REFUSED;
	}
	serial = backend->social_act(act, handle);
	if (serial <= 0)
	{
		delta_services_copy(line, size, "Still sending. Try again in a moment.");
		return DELTA_SERVICE_REFUSED;
	}
	act_out.serial = serial;
	act_out.act = act;
	delta_services_copy(act_out.handle, (int)sizeof(act_out.handle), handle);
	return DELTA_SERVICE_WAITING;
}

int delta_social_act_answer(char *link, int size, char *line, int line_size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int answer;

	if (link && size > 0)
		link[0] = 0;
	if (line && line_size > 0)
		line[0] = 0;
	if (!act_out.serial || !backend->social_act_answer)
		return DELTA_SERVICE_BAD;
	answer = backend->social_act_answer(act_out.serial, link, size, line, line_size);
	if (answer == DELTA_SERVICE_WAITING)
		return answer;
	act_out.serial = 0;
	act_count++;
	if (answer == DELTA_SERVICE_OK && act_out.act == DELTA_SOCIAL_ACT_INVITE)
	{
		int index, oldest = 0;

		for (index = 0; index < SENT_KEPT; index++)
		{
			if (!sent[index].handle[0] || !strcmp(sent[index].handle, act_out.handle))
			{
				oldest = index;
				break;
			}
			if (sent[index].count < sent[oldest].count)
				oldest = index;
		}
		delta_services_copy(sent[oldest].handle, (int)sizeof(sent[oldest].handle), act_out.handle);
		sent[oldest].count = act_count;
	}
	if (answer == DELTA_SERVICE_REFUSED && line && line_size > 0 && !line[0])
		delta_services_copy(line, line_size, "Can't do that right now.");
	return answer;
}

int delta_social_join_any(int title, const char *handle, int *other, char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int index, serial;
	char spare[2];

	if (other)
		*other = 0;
	if (!line || size <= 0)
		line = spare, size = (int)sizeof(spare);
	line[0] = 0;
	if (read_state() == DELTA_SERVICE_OFFLINE)
	{
		delta_services_copy(line, size, "Sign in to Delta to join your friends.");
		return DELTA_SERVICE_OFFLINE;
	}
	for (index = 0; handle && handle[0] && kept.read && index < kept.state.friend_count; index++)
	{
		const struct social_friend *buddy = &kept.state.friends[index];

		if (strcmp(buddy->handle, handle))
			continue;
		if (social_friend_join_check(buddy, titles_known(title), line, size) == SOCIAL_FRIEND_JOIN_NO)
			return DELTA_SERVICE_REFUSED;
		/* (offline or not playing said; another title's game asked for) */
		if (!buddy->playing && !buddy->joinable)
		{
			delta_services_copy(line, size, social_join_refusal("not_playing"));
			return DELTA_SERVICE_REFUSED;
		}
		if (other)
			*other = buddy->title > 0 ? titles_known(buddy->title) : 0;
		line[0] = 0;
		if (!backend->social_join || (serial = backend->social_join(handle)) <= 0)
		{
			delta_services_copy(line, size, "Still sending. Try again in a moment.");
			return DELTA_SERVICE_REFUSED;
		}
		join_serial = serial;
		return DELTA_SERVICE_WAITING;
	}
	delta_services_copy(line, size, social_join_refusal("unknown"));
	return DELTA_SERVICE_REFUSED;
}

int delta_social_messages(int title)
{
	int state = read_state();

	(void)title;
	if (state != DELTA_SERVICE_OK)
		return state;
	return kept.state.messages_unread > 0 ? kept.state.messages_unread : 0;
}

int delta_social_appear_offline(void)
{
	int state = read_state();

	if (state != DELTA_SERVICE_OK)
		return state;
	if (appear.chosen >= 0)
	{
		/* (each new state read counts; the choice gives way when the state
		says it, or after a few that don't: the site said no) */
		if (kept.serial != appear.serial)
		{
			appear.serial = kept.serial;
			appear.states++;
		}
		if ((kept.state.appear_offline != 0) == appear.chosen || appear.states > APPEAR_OFFLINE_STATES)
			appear.chosen = -1;
		else
			return appear.chosen;
	}
	return kept.state.appear_offline != 0;
}

int delta_social_set_appear_offline(int on)
{
	const struct delta_services_backend *backend = delta_services_backend();
	char handle[DELTA_SOCIAL_HANDLE_SIZE];

	if (!backend->profile_linked || !backend->profile_linked(handle, (int)sizeof(handle)) || !backend->privacy_set ||
		!backend->privacy_set("appear_offline", on != 0))
	{
		return DELTA_SERVICE_OFFLINE;
	}
	appear.chosen = on != 0;
	appear.serial = kept.serial;
	appear.states = 0;
	return DELTA_SERVICE_WAITING;
}

const struct social_state *delta_social_state(int *answer)
{
	int state = read_state();

	if (answer)
		*answer = state;
	return state == DELTA_SERVICE_OK ? &kept.state : NULL;
}
