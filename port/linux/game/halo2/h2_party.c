/*
H2_PARTY.C

(Halo 2 mode) Halo 2's squad as a Delta party (h2_party.h, delta_party.h).

- PARTY, the first row under the player in Xbox Live's FRIENDS, opens the
  party in the same dialog: its members (the leader marked), INVITE
  FRIENDS, WHO CAN JOIN (the leader's: Open to Public, Friends Only, Invite
  Only - the party's anyone, friends, invite), LEAVE PARTY; with no party,
  START PARTY and the invites waiting. The leader on a member: MAKE LEADER
  and KICK.
- An invite to a party comes up in Halo 2's own question at the main menu
  or XBOX LIVE, once each.
- A friend's row says "In your party" or "In a party (2/8)"; A on a friend
  who is in no game but in a party that takes this player joins it.
- The squad leader's lobby is the party's session: the leader's copy tells
  the party each game it hosts or joins (its invite); a member's copy in
  Halo 2's menus follows it through Halo 2's own invite join, with no
  question (as the squad did), unless FOLLOW LEADER is NEVER. The Guide is
  told Halo 2 follows, so it doesn't offer the same game again.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "../../src/p2p.h"
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_social.h"
#include "../../src/delta_services/delta_party.h"
#include "titles.h"
#include "h2_party.h"

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);
const char *config_string(const char *name);
boolean halo2_mode_join_invite(char const *link, int open);
void ark_halo2_services_start(void);

/* (the dialog's page: the party, INVITE FRIENDS' friends, a member's
options) */
enum
{
	_h2_party_page_party,
	_h2_party_page_invite,
	_h2_party_page_member,
};

static struct
{
	struct delta_party party;
	short page;
	char member[DELTA_PARTY_MEMBER_ID_SIZE];
	/* the action out, and what it was (for its log line) */
	boolean acting;
	char action[24];
	unsigned long since;
	/* the leader's game told (its invite), the go a member last acted on */
	char told[160];
	long long seen;
	char party_id[DELTA_PARTY_ID_SIZE];
	/* the invites offered this run (by party ID), and the one asked about */
	char offered[8][DELTA_PARTY_ID_SIZE];
	int offered_next;
	struct delta_party_invite asked;
	/* a follow under way (Halo 2's join started) */
	unsigned long followed;
} h2_party;

#define H2_PARTY_ANSWER_WAIT 15000

static char const *h2_party_rule_words(int rule)
{
	return rule == DELTA_PARTY_ANYONE ? "Open to Public" : rule == DELTA_PARTY_INVITE_ONLY ? "Invite Only" :
		"Friends Only";
}

static void h2_party_asked(int answer, char const *action)
{
	if (answer == DELTA_SERVICE_WAITING)
	{
		h2_party.acting = TRUE;
		h2_party.since = system_milliseconds();
		snprintf(h2_party.action, sizeof(h2_party.action), "%s", action);
		platform_log("h2 party: %s asked", action);
		return;
	}
	platform_log("h2 party: %s not asked (%s)", action, delta_service_result_text(answer));
	h2_menu_party_error(answer == DELTA_SERVICE_OFFLINE ? "Sign in to Delta to play in a party." :
		answer == DELTA_SERVICE_REFUSED ? "Wait a moment, then try again." : "Can't do that right now.");
}

/* ---------- the invites offered */

static void h2_party_accept_asked(void)
{
	h2_party_asked(delta_party_accept(h2_party.asked.party), "accept");
}

static void h2_party_decline_asked(void)
{
	h2_party_asked(delta_party_decline(h2_party.asked.party), "decline");
}

static boolean h2_party_was_offered(char const *party_id)
{
	int k;

	for (k = 0; k < (int)NUMBEROF(h2_party.offered); k++)
	{
		if (!strcmp(h2_party.offered[k], party_id))
			return TRUE;
	}
	return FALSE;
}

static void h2_party_offer(void)
{
	int k;

	for (k = 0; k < h2_party.party.invite_count; k++)
	{
		struct delta_party_invite const *invite = &h2_party.party.invites[k];
		char message[256];

		if (h2_party_was_offered(invite->party))
			continue;
		snprintf(h2_party.offered[h2_party.offered_next], sizeof(h2_party.offered[0]), "%s", invite->party);
		h2_party.offered_next = (h2_party.offered_next + 1) % (int)NUMBEROF(h2_party.offered);
		h2_party.asked = *invite;
		snprintf(message, sizeof(message), "%s invited you to join their party%s.", invite->name,
			invite->title != TITLE_HALO2 ? " in another game" : "");
		if (h2_menu_party_ask("PARTY INVITE", message, "Join Party", "Decline", h2_party_accept_asked,
			h2_party_decline_asked))
		{
			platform_log("h2 party: an invite from %s offered", invite->from);
		}
		return;
	}
}

/* ---------- the leader's game, and following it */

static void h2_party_where(unsigned long now)
{
	struct network_game const *game = network_game_get_game();
	char invite[160], link[DELTA_PARTY_LINK_SIZE], line[DELTA_PARTY_LINE_SIZE];
	int decision, hosting;

	/* (the game this copy hosts on the internet or joined: its lobby too,
	before its game starts) */
	if (!p2p_hosting_invite(invite, sizeof(invite)) && !p2p_joined_invite(invite, sizeof(invite)))
		invite[0] = 0;
	if (!h2_party.party.has)
	{
		h2_party.told[0] = 0;
		return;
	}
	/* (a party joined: its leader's lobby followed, as joining a squad was;
	the site keeps a go only a couple of minutes) */
	if (strcmp(h2_party.party_id, h2_party.party.id))
	{
		snprintf(h2_party.party_id, sizeof(h2_party.party_id), "%s", h2_party.party.id);
		h2_party.seen = 0;
		h2_party.told[0] = 0;
	}
	if (h2_party.party.leader)
	{
		/* (the squad leader's lobby: the party's game, told once a game) */
		if (invite[0] && strcmp(invite, h2_party.told))
		{
			snprintf(h2_party.told, sizeof(h2_party.told), "%s", invite);
			delta_party_go(invite);
			platform_log("h2 party: the party is told the leader's lobby");
		}
		else if (!invite[0])
			h2_party.told[0] = 0;
		return;
	}
	if (h2_party.followed && now - h2_party.followed < 10000)
		return;
	h2_party.followed = 0;
	if (!strcmp(config_string("delta.follow_leader"), "never"))
		return;
	hosting = global_network_game_server_get() && game && game->machine_count > 1;
	(void)now;
	decision = delta_party_follow(&h2_party.party, TITLE_HALO2, h2_party.seen, invite, hosting, link, sizeof(link),
		line, sizeof(line));
	if (decision == DELTA_PARTY_FOLLOW_NONE)
		return;
	h2_party.seen = h2_party.party.go_serial;
	if (decision == DELTA_PARTY_FOLLOW_THERE)
		return;
	if (decision != DELTA_PARTY_FOLLOW_GO)
	{
		platform_log("h2 party: can't follow the leader: %s", line);
		h2_menu_party_error(line);
		return;
	}
	if (!halo2_mode_join_invite(link, 0))
	{
		platform_log("h2 party: following the leader: the join didn't start");
		h2_menu_party_error("Can't follow right now.");
		return;
	}
	h2_party.followed = now ? now : 1;
	platform_log("h2 party: following the leader into their lobby");
}

/* ---------- each frame */

void h2_party_update(unsigned long now, int asking)
{
	static unsigned long read;
	static char logged[160];
	char said[160];

	/* (the services on the live backend, as the menus' Delta rows start
	them; Halo 2's menus follow the leader: the Guide doesn't offer it) */
	ark_halo2_services_start();
	delta_party_title_follows(1);
	if (!read || now - read >= 250)
	{
		read = now | 1;
		if (delta_party_get(&h2_party.party) != DELTA_SERVICE_OK)
			memset(&h2_party.party, 0, sizeof(h2_party.party));
		snprintf(said, sizeof(said), "%s %s, %d members, %s, go %lld", h2_party.party.has ? "in a party" : "no party",
			h2_party.party.leader ? "(leader)" : "", h2_party.party.count, delta_party_rule_key(h2_party.party.rule),
			h2_party.party.go_serial);
		if (strcmp(said, logged))
		{
			snprintf(logged, sizeof(logged), "%s", said);
			platform_log("h2 party: %s", said);
		}
		h2_party_where(now);
		if (asking && !h2_party.acting)
			h2_party_offer();
	}
	if (h2_party.acting)
	{
		char line[DELTA_PARTY_LINE_SIZE];
		int answer = delta_party_answer(line, sizeof(line));

		if (answer == DELTA_SERVICE_WAITING && now - h2_party.since < H2_PARTY_ANSWER_WAIT)
			return;
		h2_party.acting = FALSE;
		if (answer == DELTA_SERVICE_OK)
			platform_log("h2 party: %s done", h2_party.action);
		else
		{
			platform_log("h2 party: %s refused: %s", h2_party.action, line[0] ? line : "no answer");
			if (strcmp(h2_party.action, "decline"))
				h2_menu_party_error(answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
		}
		/* (a kick or a lead passed: back to the party) */
		h2_party.page = _h2_party_page_party;
	}
}

/* ---------- FRIENDS' rows */

void h2_party_friends_row(char *words, int words_size, char *line, int line_size)
{
	struct delta_party const *party = &h2_party.party;

	snprintf(words, (size_t)words_size, "%s", "PARTY");
	if (party->has)
		snprintf(line, (size_t)line_size, "%d of %d in your party%s", party->count, party->largest,
			party->leader ? ", Party Leader" : "");
	else if (party->invite_count)
		snprintf(line, (size_t)line_size, "%s invited you to their party", party->invites[0].name);
	else
		snprintf(line, (size_t)line_size, "%s", "Start a party and bring your friends along.");
}

void h2_party_friend_line(char const *handle, char *line, int size)
{
	struct delta_party_presence presence;
	size_t used = strlen(line);

	if (!delta_party_of_friend(handle, &presence) || used + 4 >= (size_t)size)
		return;
	if (presence.with_you)
		snprintf(line + used, (size_t)size - used, "%sIn your party", used ? ", " : "");
	else
		snprintf(line + used, (size_t)size - used, "%sIn a party (%d/%d)", used ? ", " : "", presence.size,
			presence.largest);
}

int h2_party_friend_chosen(char const *handle, int playing)
{
	struct delta_party_presence presence;

	if (playing || !delta_party_of_friend(handle, &presence) || presence.with_you || !presence.joinable)
		return 0;
	platform_log("h2 party: joining %s's party", handle);
	h2_party_asked(delta_party_join_friend(handle), "join");
	return 1;
}

/* ---------- the PARTY dialog */

static long h2_party_row(struct h2_menu_file_screen *shown, long count, char const *words, char const *id,
	char const *line)
{
	if (count >= H2_MENU_MAXIMUM_ITEMS)
		return count;
	snprintf(shown->items[count], sizeof(shown->items[0]), "%s", words);
	snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", id);
	snprintf(shown->descriptions[count], sizeof(shown->descriptions[0]), "%s", line);
	return count + 1;
}

static struct delta_party_member const *h2_party_member(char const *id)
{
	int k;

	for (k = 0; k < h2_party.party.count; k++)
	{
		if (!strcmp(h2_party.party.members[k].id, id))
			return &h2_party.party.members[k];
	}
	return NULL;
}

void h2_party_fill(struct h2_menu_file_screen *shown)
{
	struct delta_party const *party = &h2_party.party;
	char id[96], line[H2_MENU_DESCRIPTION];
	long count = 0;
	int k;

	/* (a member gone, or the lead passed: back to the party) */
	if ((h2_party.page == _h2_party_page_member && (!party->leader || !h2_party_member(h2_party.member))) ||
		(h2_party.page != _h2_party_page_party && !party->has))
	{
		h2_party.page = _h2_party_page_party;
	}
	if (h2_party.page == _h2_party_page_invite)
	{
		struct delta_social_friend friends[32];
		int found = delta_social_friends(TITLE_HALO2, friends, 32);

		snprintf(shown->header, sizeof(shown->header), "%s", "INVITE FRIENDS");
		for (k = 0; k < found; k++)
		{
			struct delta_party_presence presence;

			if (delta_party_of_friend(friends[k].handle, &presence) && presence.with_you)
				continue;
			snprintf(id, sizeof(id), "pinvite:%s", friends[k].handle);
			count = h2_party_row(shown, count, friends[k].name, id, friends[k].status);
		}
		if (!count)
			count = h2_party_row(shown, count, "NO FRIENDS TO INVITE", "pnone",
				found < 0 ? "Sign in to Delta to see your friends." : "Your friends are all here, or none are on.");
		count = h2_party_row(shown, count, "BACK", "pback", "");
		shown->item_count = count;
		return;
	}
	if (h2_party.page == _h2_party_page_member)
	{
		struct delta_party_member const *member = h2_party_member(h2_party.member);

		snprintf(shown->header, sizeof(shown->header), "%s", member ? member->name : "PARTY");
		snprintf(id, sizeof(id), "plead:%s", h2_party.member);
		count = h2_party_row(shown, count, "MAKE PARTY LEADER", id, "They lead the party and pick its games.");
		snprintf(id, sizeof(id), "pkick:%s", h2_party.member);
		count = h2_party_row(shown, count, "KICK FROM PARTY", id, "They leave the party.");
		count = h2_party_row(shown, count, "BACK", "pback", "");
		shown->item_count = count;
		return;
	}
	snprintf(shown->header, sizeof(shown->header), "%s", "PARTY");
	if (!party->has)
	{
		count = h2_party_row(shown, count, "START PARTY", "pcreate", "Your friends join you, and follow you into games.");
		for (k = 0; k < party->invite_count; k++)
		{
			snprintf(id, sizeof(id), "paccept:%s", party->invites[k].party);
			snprintf(line, sizeof(line), "%d in the party%s", party->invites[k].size,
				party->invites[k].title != TITLE_HALO2 ? ", in another game" : "");
			{
				char words[H2_MENU_WORDS];

				snprintf(words, sizeof(words), "JOIN %s'S PARTY", party->invites[k].name);
				count = h2_party_row(shown, count, words, id, line);
			}
		}
		shown->item_count = count;
		return;
	}
	for (k = 0; k < party->count; k++)
	{
		struct delta_party_member const *member = &party->members[k];

		snprintf(id, sizeof(id), "pmember:%s", member->id);
		snprintf(line, sizeof(line), "%s%s%s", member->leader ? "Party Leader" : "In the party",
			member->you ? ", You" : "", member->handle[0] ? "" : ", No Delta profile");
		count = h2_party_row(shown, count, member->name, id, line);
	}
	count = h2_party_row(shown, count, "INVITE FRIENDS", "pinvites", "Ask a friend into your party.");
	snprintf(line, sizeof(line), "%s%s", h2_party_rule_words(party->rule),
		party->leader ? "" : ", The leader sets it");
	count = h2_party_row(shown, count, "WHO CAN JOIN", "prule", line);
	count = h2_party_row(shown, count, "LEAVE PARTY", "pleave",
		party->leader && party->count > 1 ? "The party picks a new leader." : "");
	shown->item_count = count;
}

int h2_party_choose(char const *id)
{
	struct delta_party const *party = &h2_party.party;

	if (strncmp(id, "p", 1))
		return 0;
	if (!strcmp(id, "pback"))
		h2_party.page = _h2_party_page_party;
	else if (!strcmp(id, "pnone"))
		;
	else if (!strcmp(id, "pcreate"))
		h2_party_asked(delta_party_create(), "create");
	else if (!strncmp(id, "paccept:", 8))
		h2_party_asked(delta_party_accept(id + 8), "accept");
	else if (!strcmp(id, "pinvites"))
		h2_party.page = _h2_party_page_invite;
	else if (!strncmp(id, "pinvite:", 8))
	{
		h2_party_asked(delta_party_invite(id + 8), "invite");
		h2_party.page = _h2_party_page_party;
	}
	else if (!strcmp(id, "prule"))
	{
		if (!party->leader)
		{
			h2_menu_party_error("Only the party leader can change who can join.");
			return 1;
		}
		/* (Open to Public, Friends Only, Invite Only, round) */
		h2_party_asked(delta_party_set_rule(party->rule == DELTA_PARTY_FRIENDS ? DELTA_PARTY_INVITE_ONLY :
			party->rule == DELTA_PARTY_INVITE_ONLY ? DELTA_PARTY_ANYONE : DELTA_PARTY_FRIENDS), "rule");
	}
	else if (!strcmp(id, "pleave"))
		h2_party_asked(delta_party_leave(), "leave");
	else if (!strncmp(id, "pmember:", 8))
	{
		struct delta_party_member const *member = h2_party_member(id + 8);

		/* (the leader on another member: their options) */
		if (!party->leader || !member || member->you)
			return 1;
		snprintf(h2_party.member, sizeof(h2_party.member), "%s", id + 8);
		h2_party.page = _h2_party_page_member;
	}
	else if (!strncmp(id, "plead:", 6))
		h2_party_asked(delta_party_lead(id + 6), "lead");
	else if (!strncmp(id, "pkick:", 6))
		h2_party_asked(delta_party_kick(id + 6), "kick");
	else
		return 0;
	return 1;
}
