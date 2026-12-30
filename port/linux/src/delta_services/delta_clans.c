/*
DELTA_CLANS.C

Service 12, clans (delta_clans.h): the clan the backend read with the
friends state, for a title's menus, and its changes asked of the site.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_clans.h"
#include "delta_identity.h"
#include "delta_titles.h"
#include "../social.h"
#include "titles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int delta_clans_rank(const char *word)
{
	if (!word)
		return DELTA_CLANS_NO_RANK;
	if (!strcmp(word, "leader"))
		return DELTA_CLANS_LEADER;
	if (!strcmp(word, "officer"))
		return DELTA_CLANS_OFFICER;
	if (!strcmp(word, "member"))
		return DELTA_CLANS_MEMBER;
	return DELTA_CLANS_NO_RANK;
}

const char *delta_clans_rank_name(int rank)
{
	switch (rank)
	{
	case DELTA_CLANS_LEADER:
		return "Leader";
	case DELTA_CLANS_OFFICER:
		return "Officer";
	case DELTA_CLANS_MEMBER:
		return "Member";
	default:
		return "";
	}
}

int delta_clans_can(int rank, int act, int their_rank)
{
	switch (act)
	{
	case DELTA_CLANS_ACT_CREATE:
	case DELTA_CLANS_ACT_ACCEPT:
	case DELTA_CLANS_ACT_DECLINE:
		return rank == DELTA_CLANS_NO_RANK;
	case DELTA_CLANS_ACT_RECRUIT:
	case DELTA_CLANS_ACT_UNRECRUIT:
		return rank >= DELTA_CLANS_OFFICER;
	case DELTA_CLANS_ACT_KICK:
		return their_rank > DELTA_CLANS_NO_RANK && their_rank < DELTA_CLANS_LEADER &&
			(rank == DELTA_CLANS_LEADER || (rank == DELTA_CLANS_OFFICER && their_rank == DELTA_CLANS_MEMBER));
	case DELTA_CLANS_ACT_PROMOTE:
		return rank == DELTA_CLANS_LEADER && their_rank == DELTA_CLANS_MEMBER;
	case DELTA_CLANS_ACT_DEMOTE:
		return rank == DELTA_CLANS_LEADER && their_rank == DELTA_CLANS_OFFICER;
	case DELTA_CLANS_ACT_TRANSFER:
		return rank == DELTA_CLANS_LEADER && their_rank > DELTA_CLANS_NO_RANK && their_rank < DELTA_CLANS_LEADER;
	case DELTA_CLANS_ACT_LEAVE:
		return rank > DELTA_CLANS_NO_RANK;
	default:
		return 0;
	}
}

int delta_clans_roster(int title, struct delta_clans_roster *roster)
{
	const struct delta_services_backend *backend = delta_services_backend();
	const struct delta_title *row = delta_title(titles_known(title));
	int length = row && row->name_length > 0 ? row->name_length : 15;
	int answer, index;

	if (!roster)
		return DELTA_SERVICE_BAD;
	memset(roster, 0, sizeof(*roster));
	if (!backend->clan_roster)
		return DELTA_SERVICE_OFFLINE;
	answer = backend->clan_roster(roster);
	if (answer != DELTA_SERVICE_OK)
	{
		memset(roster, 0, sizeof(*roster));
		return answer;
	}
	if (roster->member_count < 0 || roster->member_count > DELTA_CLANS_MEMBERS)
		roster->member_count = roster->member_count < 0 ? 0 : DELTA_CLANS_MEMBERS;
	if (roster->invite_count < 0 || roster->invite_count > DELTA_CLANS_INVITES)
		roster->invite_count = roster->invite_count < 0 ? 0 : DELTA_CLANS_INVITES;
	if (roster->recruited_count < 0 || roster->recruited_count > DELTA_CLANS_MEMBERS)
		roster->recruited_count = roster->recruited_count < 0 ? 0 : DELTA_CLANS_MEMBERS;
	/* (each member's name as the title's menus fit it, and their line in
	plain letters a title's font has: "Officer - Online", "You - Leader") */
	for (index = 0; index < roster->member_count; index++)
	{
		struct delta_clans_member *member = &roster->members[index];
		const char *rank = delta_clans_rank_name(member->rank);

		delta_identity_menu_name(social_name(member->display, member->handle), length, member->name, (int)sizeof(member->name));
		if (member->you)
			snprintf(member->status, sizeof(member->status), "You - %s", rank[0] ? rank : "Member");
		else
			snprintf(member->status, sizeof(member->status), "%s - %s", rank[0] ? rank : "Member",
				member->playing ? "In a game" : member->online ? "Online" : "Offline");
	}
	return DELTA_SERVICE_OK;
}

/* (the last act asked, for its answer) */
static int act_out = -1;

int delta_clans_act(int act, const char *who, const char *text, char *line, int size)
{
	static const char *const actions[NUMBER_OF_DELTA_CLANS_ACTS] =
	{
		"create", "invite", "uninvite", "kick", "rank", "rank", "transfer", "leave", "accept", "decline",
	};
	const struct delta_services_backend *backend = delta_services_backend();
	const char *handle = who ? who : "", *value = "";
	char spare[2];
	int clan = 0;

	if (!line || size <= 0)
		line = spare, size = (int)sizeof(spare);
	line[0] = 0;
	if (act < 0 || act >= NUMBER_OF_DELTA_CLANS_ACTS)
	{
		delta_services_copy(line, size, "Can't do that.");
		return DELTA_SERVICE_BAD;
	}
	switch (act)
	{
	case DELTA_CLANS_ACT_CREATE:
		/* (the site's own rules, said before asking it) */
		if (!social_clan_name_valid(text))
		{
			delta_services_copy(line, size, "Clan names are 2 to 32 letters, digits and spaces.");
			return DELTA_SERVICE_BAD;
		}
		if (!social_clan_tag_valid(who))
		{
			delta_services_copy(line, size, "Tags are 2 to 8 letters and digits.");
			return DELTA_SERVICE_BAD;
		}
		value = text;
		break;
	case DELTA_CLANS_ACT_LEAVE:
		handle = "";
		break;
	case DELTA_CLANS_ACT_ACCEPT:
	case DELTA_CLANS_ACT_DECLINE:
		clan = who ? atoi(who) : 0;
		if (clan <= 0)
		{
			delta_services_copy(line, size, "Can't do that.");
			return DELTA_SERVICE_BAD;
		}
		handle = "";
		break;
	default:
		if (!social_handle_valid(handle))
		{
			delta_services_copy(line, size, "Can't do that.");
			return DELTA_SERVICE_BAD;
		}
		value = act == DELTA_CLANS_ACT_PROMOTE ? "officer" : act == DELTA_CLANS_ACT_DEMOTE ? "member" : "";
		break;
	}
	if (!backend->clan_act)
	{
		delta_services_copy(line, size, "Sign in to Delta first.");
		return DELTA_SERVICE_OFFLINE;
	}
	if (act_out >= 0 && backend->clan_act_answer && backend->clan_act_answer(NULL, 0) == DELTA_SERVICE_WAITING)
	{
		delta_services_copy(line, size, "Still working on the last one.");
		return DELTA_SERVICE_REFUSED;
	}
	if (!backend->clan_act(actions[act], handle, value, clan))
	{
		delta_services_copy(line, size, "Can't do that.");
		return DELTA_SERVICE_BAD;
	}
	act_out = act;
	return DELTA_SERVICE_WAITING;
}

int delta_clans_act_answer(char *line, int size)
{
	const struct delta_services_backend *backend = delta_services_backend();

	if (line && size > 0)
		line[0] = 0;
	if (act_out < 0 || !backend->clan_act_answer)
		return DELTA_SERVICE_REFUSED;
	return backend->clan_act_answer(line, size);
}
