/*
DELTA_PARTY.C

Parties for a title's own screens (delta_party.h): the party and the
friends state read through the backend, made into plain rows; the actions
asked of the site by the backend, one at a time.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_titles.h"
#include "delta_party.h"
#include "../social.h"
#include "titles.h"

#include <stdio.h>
#include <string.h>

/* the party as last read, the friends state for its invites and friends'
rows, and the action out (its serial: the backend's; 0 none) */
static struct
{
	struct social_party party;
	int party_serial;
	struct social_state state;
	int state_serial;
	int state_read;
	int asked;
	int title_follows;
} kept = { .party_serial = -1, .state_serial = -1 };

static int title_of(int title)
{
	/* (a party from a site before titled parties, or Halo 1's: Halo 1) */
	return title > 0 ? title : TITLE_HALO1;
}

static int read_state(void)
{
	const struct delta_services_backend *backend = delta_services_backend();
	char handle[DELTA_PARTY_HANDLE_SIZE];

	if (!backend->profile_linked || !backend->profile_linked(handle, (int)sizeof(handle)) || !backend->social_state)
		return 0;
	if (backend->social_keep)
		backend->social_keep();
	if (backend->social_state(&kept.state, &kept.state_serial) == DELTA_SERVICE_OK)
		kept.state_read = 1;
	return kept.state_read;
}

const char *delta_party_rule_key(int rule)
{
	return rule == DELTA_PARTY_ANYONE ? "anyone" : rule == DELTA_PARTY_INVITE_ONLY ? "invite" : "friends";
}

int delta_party_rule_of_key(const char *key)
{
	if (key && !strcmp(key, "anyone"))
		return DELTA_PARTY_ANYONE;
	if (key && !strcmp(key, "invite"))
		return DELTA_PARTY_INVITE_ONLY;
	return DELTA_PARTY_FRIENDS;
}

int delta_party_get(struct delta_party *party)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int index;

	memset(party, 0, sizeof(*party));
	if (!backend->party_get)
		return DELTA_SERVICE_OFFLINE;
	backend->party_get(&kept.party, &kept.party_serial);
	if (kept.party.has)
	{
		party->has = 1;
		delta_services_copy(party->id, (int)sizeof(party->id), kept.party.id);
		party->leader = kept.party.leader;
		party->rule = delta_party_rule_of_key(kept.party.who_can_join);
		party->title = title_of(kept.party.title);
		party->largest = kept.party.largest > 0 ? kept.party.largest : DELTA_PARTY_LARGEST;
		for (index = 0; index < kept.party.member_count && party->count < DELTA_PARTY_LARGEST; index++)
		{
			struct social_party_member const *from = &kept.party.members[index];
			struct delta_party_member *to = &party->members[party->count++];

			delta_services_copy(to->id, (int)sizeof(to->id), from->id);
			delta_services_copy(to->name, (int)sizeof(to->name), from->name[0] ? from->name : "Player");
			delta_services_copy(to->handle, (int)sizeof(to->handle), from->handle);
			to->leader = from->leader;
			to->you = from->you;
			party->has_leader |= from->leader;
		}
		if (kept.party.go.has && !kept.party.leader)
		{
			party->go_serial = kept.party.go.serial;
			delta_services_copy(party->go_join, (int)sizeof(party->go_join), kept.party.go.join);
			delta_services_copy(party->go_error, (int)sizeof(party->go_error), kept.party.go.error);
			party->go_title = title_of(kept.party.go.title);
		}
	}
	/* (invites to other parties: the friends state's) */
	if (read_state())
	{
		for (index = 0; index < kept.state.party_invite_count && party->invite_count < DELTA_PARTY_MOST_INVITES; index++)
		{
			struct social_party_invite const *from = &kept.state.party_invites[index];
			struct delta_party_invite *to;

			if (!from->party[0] || (party->has && !strcmp(from->party, party->id)))
				continue;
			to = &party->invites[party->invite_count++];
			delta_services_copy(to->party, (int)sizeof(to->party), from->party);
			delta_services_copy(to->from, (int)sizeof(to->from), from->from);
			delta_services_copy(to->name, (int)sizeof(to->name), from->display[0] ? from->display : from->from);
			to->size = from->size;
			to->title = title_of(from->title);
		}
	}
	return DELTA_SERVICE_OK;
}

int delta_party_of_friend(const char *handle, struct delta_party_presence *presence)
{
	int index;

	memset(presence, 0, sizeof(*presence));
	if (!handle || !handle[0] || !read_state())
		return 0;
	for (index = 0; index < kept.state.friend_count; index++)
	{
		struct social_friend const *buddy = &kept.state.friends[index];

		if (strcmp(buddy->handle, handle) || buddy->party_size <= 0)
			continue;
		presence->size = buddy->party_size;
		presence->largest = buddy->party_largest > 0 ? buddy->party_largest : DELTA_PARTY_LARGEST;
		presence->title = title_of(buddy->party_title);
		presence->with_you = buddy->party_with_you;
		presence->joinable = buddy->party_joinable;
		return 1;
	}
	return 0;
}

static int act(const char *action, const char *value)
{
	const struct delta_services_backend *backend = delta_services_backend();
	char fields[320];
	int serial;

	if (!backend->party_act)
		return DELTA_SERVICE_OFFLINE;
	/* (only what the site takes: social_party_fields says) */
	if (social_party_fields(fields, (int)sizeof(fields), action, value, "", "") < 0)
		return DELTA_SERVICE_BAD;
	serial = backend->party_act(action, value);
	if (serial <= 0)
		return DELTA_SERVICE_REFUSED;
	kept.asked = serial;
	return DELTA_SERVICE_WAITING;
}

int delta_party_create(void) { return act("create", ""); }
int delta_party_invite(const char *handle) { return act("invite", handle); }
int delta_party_accept(const char *party_id) { return act("accept", party_id); }
int delta_party_decline(const char *party_id) { return act("decline", party_id); }
int delta_party_join_friend(const char *handle) { return act("join_friend", handle); }
int delta_party_leave(void) { return act("leave", ""); }
int delta_party_kick(const char *member_id) { return act("kick", member_id); }
int delta_party_lead(const char *member_id) { return act("lead", member_id); }
int delta_party_set_rule(int rule) { return act("rule", delta_party_rule_key(rule)); }

int delta_party_answer(char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();
	int answer;

	if (line && size > 0)
		line[0] = 0;
	if (!kept.asked || !backend->party_answer)
		return DELTA_SERVICE_REFUSED;
	answer = backend->party_answer(kept.asked, line, size);
	if (answer == DELTA_SERVICE_REFUSED && line && size > 0 && !line[0])
		delta_services_copy(line, size, "Can't do that right now.");
	return answer;
}

void delta_party_go(const char *invite)
{
	const struct delta_services_backend *backend = delta_services_backend();

	if (backend->party_go && invite && invite[0])
		backend->party_go(invite);
}

static char const *join_code(char const *link)
{
	return !strncmp(link, "halo://join/", 12) ? link + 12 : link;
}

int delta_party_follow(const struct delta_party *party, int title, long long seen, const char *current,
	int hosting, char *link, int link_size, char *line, int line_size)
{
	if (link && link_size > 0)
		link[0] = 0;
	if (line && line_size > 0)
		line[0] = 0;
	if (!party || !party->has || party->leader || party->go_serial <= 0 || party->go_serial <= seen)
		return DELTA_PARTY_FOLLOW_NONE;
	if (party->go_join[0] && current && current[0] && !strcmp(join_code(party->go_join), join_code(current)))
		return DELTA_PARTY_FOLLOW_THERE;
	if (title_of(party->go_title) != title_of(title))
	{
		const struct delta_title *row = delta_title(party->go_title);

		if (line && line_size > 0)
			snprintf(line, (size_t)line_size, "Your party's leader went to a %s game.", row && row->name ? row->name :
				"another");
		return DELTA_PARTY_FOLLOW_OTHER_TITLE;
	}
	if (!party->go_join[0] || hosting)
	{
		if (line && line_size > 0)
			delta_services_copy(line, line_size, hosting && party->go_join[0] ? "Can't follow: you're hosting a game." :
				party->go_error[0] ? party->go_error : "Can't follow right now.");
		return DELTA_PARTY_FOLLOW_CANT;
	}
	if (link && link_size > 0)
		delta_services_copy(link, link_size, party->go_join);
	return DELTA_PARTY_FOLLOW_GO;
}

void delta_party_title_follows(int on)
{
	kept.title_follows = on != 0;
}

int delta_party_title_following(void)
{
	return kept.title_follows;
}
