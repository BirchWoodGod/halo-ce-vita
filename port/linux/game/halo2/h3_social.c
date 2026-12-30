/*
H3_SOCIAL.C

(Halo 3 mode) Friends and the player card in Halo 3's menus (h3_social.h),
on Delta's friends service with the title this copy plays (title_current:
Halo 3, or ODST).

The card's actions are the original's where it has them. Its player select
screen offered a Live player Service Record, File Share and their
gamercard, Send Friend Request to one not a friend yet; its gamercard's
own actions were Service Record, File Share and Join Game. Delta's friends
service adds the rest Halo 2's screens already offer: an invite's answer,
a request's, Send Game Invite and Remove Friend. Reference: Halo 3's
player select actions (gui_player_select_screen_widget.cpp) and gamercard
actions (online_guide_xenon.cpp) in summers-aaron/halo-3 at fd0106503.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef H3_SOCIAL_TEST
/* (the unit test's: tools/test_h3_social.py) */
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#else
#include "halo_console_features.h"
#include "cseries.h"
#endif
#include "h3_social.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

static char const *const h3_social_names[NUMBER_OF_H3_SOCIAL_ACTIONS][2] =
{
	{ "Join Game", "Join the game they're in." },
	{ "Accept Game Invite", "Join the game they invited you to." },
	{ "Decline Game Invite", "Say no to this invite." },
	{ "Service Record", "Their Halo 3 Service Record." },
	{ "File Share", "Their Halo 3 File Share." },
	{ "Send Game Invite", "Invite them to the game you're in." },
	{ "Send Friend Request", "Ask them to be your friend." },
	{ "Accept Friend Request", "Add them to your friends list." },
	{ "Decline Friend Request", "Say no. They aren't told." },
	{ "Cancel Friend Request", "Take back your friend request." },
	{ "Remove Friend", "Take them off your friends list." },
	{ "Recruit to Clan", "Ask them to join your clan. They get a message." },
	{ "Take Back Recruit", "They won't be able to join." },
	{ "Promote to Officer", "Officers recruit players and kick members." },
	{ "Demote to Member", "Back to a member." },
	{ "Make Leader", "Hand them the clan. You become an officer." },
	{ "Kick From Clan", "Take them off the roster." },
	{ "Leave Clan", "Leave your clan. If you're its only member, it ends." },
	{ "Join Clan", "Join them. You can be in one clan." },
	{ "Decline", "Say no. They aren't told." },
};

char const *h3_social_action_name(short action)
{
	return action >= 0 && action < NUMBER_OF_H3_SOCIAL_ACTIONS ? h3_social_names[action][0] : "";
}

char const *h3_social_action_line(short action)
{
	return action >= 0 && action < NUMBER_OF_H3_SOCIAL_ACTIONS ? h3_social_names[action][1] : "";
}

#if !defined(HALO_GAME_BROWSER)

/* (a build without Delta: no friends here) */
void h3_social_screen(int open) { (void)open; }
int h3_social_rows(struct h3_social_row *rows, int most)
{
	if (most <= 0)
		return 0;
	memset(&rows[0], 0, sizeof(rows[0]));
	snprintf(rows[0].name, sizeof(rows[0].name), "%s", "NOT AVAILABLE");
	snprintf(rows[0].status, sizeof(rows[0].status), "%s", "Friends aren't in this version.");
	return 1;
}
void h3_social_row_line(struct h3_social_row const *row, char *text, int size) { snprintf(text, (size_t)size, "%s", row->status); }
int h3_social_clan_rows(struct h3_social_row *rows, int most) { return h3_social_rows(rows, most); }
void h3_social_clan_title(char *text, int size) { snprintf(text, (size_t)size, "%s", "CLAN"); }
void h3_social_clan_line(struct h3_social_row const *row, char *text, int size) { snprintf(text, (size_t)size, "%s", row->status); }
int h3_social_card_open(struct h3_social_row const *row) { (void)row; return 0; }
void h3_social_card(char *name, int name_size, char *status, int status_size)
{
	if (name_size > 0)
		name[0] = 0;
	if (status_size > 0)
		status[0] = 0;
}
int h3_social_actions(short *actions, int most) { (void)actions; (void)most; return 0; }
int h3_social_act(short action) { (void)action; return 0; }
int h3_social_busy(void) { return 0; }
void h3_social_update(void) {}
int h3_social_said(char *title, int title_size, char *text, int text_size) { (void)title; (void)title_size; (void)text; (void)text_size; return 0; }
int h3_social_done(void) { return 0; }

#else

#include "titles.h"
#include "../../src/p2p.h"
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_social.h"
#include "../../src/delta_services/delta_clans.h"
#include "../../src/delta_services/delta_stats.h"
#include "../../src/delta_services/delta_file_share.h"
#include "../../src/delta_services/adapters/delta_adapters.h"

boolean halo2_mode_join_invite(char const *link, int open);
/* (h3_match.c) a multiplayer map's name in Halo 3 ("Valhalla" for riverworld), the ID itself for one it doesn't know */
char const *h3_match_map_name(char const *id);

enum
{
	/* (an answer not come in this long: said as not done) */
	H3_SOCIAL_WAIT_MS = 15000,
};

static struct
{
	/* the card's player, as their row was when it opened */
	struct h3_social_row card;
	char invite[DELTA_SOCIAL_INVITE_ID_SIZE];
	/* the clan as last read, and its answer */
	struct delta_clans_roster roster;
	int roster_answer;
	/* an action or a join out (a clan's act apart): which, since when */
	boolean acting, joining, clan_acting;
	short action;
	unsigned long since;
	/* a line for the dialog, an action done */
	boolean said;
	char said_title[32];
	char said_text[H3_SOCIAL_LINE];
	boolean done;
} h3_social;

static void h3_social_test_start(void);

static void h3_social_start(void)
{
	/* (the services on their backend, as Halo 3's Live rows start them) */
	ark_halo2_services_start();
#if !defined(HALO_RELEASE)
	h3_social_test_start();
#endif
}

static void h3_social_say(char const *title, char const *text)
{
	delta_services_copy(h3_social.said_title, (int)sizeof(h3_social.said_title), title);
	delta_services_copy(h3_social.said_text, (int)sizeof(h3_social.said_text), text && text[0] ? text : "Can't do that right now.");
	h3_social.said = TRUE;
	platform_log("h3 social: said: %s: %s", h3_social.said_title, h3_social.said_text);
}

void h3_social_screen(int open)
{
	static int was = -1;

	h3_social_start();
	if (was != (open != 0))
	{
		was = open != 0;
		delta_social_screen(open);
		platform_log("h3 social: friends screen %s", open ? "opened" : "closed");
	}
}

/* a status line with each part that is a map's file name ("guardian") as Halo 3 names it: "Slayer · Guardian · 5/16" */
static void h3_social_map_names(char *status, int size)
{
	static char const dot[] = " \xC2\xB7 ";
	char made[96], part[64];
	char const *at = status;
	int length;

	made[0] = 0;
	while (*at)
	{
		char const *end = strstr(at, dot);

		length = end ? (int)(end - at) : (int)strlen(at);
		snprintf(part, sizeof(part), "%.*s", length, at);
		snprintf(made + strlen(made), sizeof(made) - strlen(made), "%s%s", made[0] ? dot : "", h3_match_map_name(part));
		at = end ? end + strlen(dot) : at + length;
	}
	delta_services_copy(status, size, made);
}

/* the clan read (a frame's) */
static void h3_social_roster_read(void)
{
	memset(&h3_social.roster, 0, sizeof(h3_social.roster));
	h3_social.roster_answer = delta_clans_roster(title_current(), &h3_social.roster);
}

/* (the list's second column for a row) */
static void h3_social_column(struct delta_social_friend const *person, char *text, int size)
{
	unsigned flags = person->flags;
	char const *dot;

	if (flags & (DELTA_FRIEND_INVITE_HERE | DELTA_FRIEND_INVITE_OTHER))
		snprintf(text, (size_t)size, "%s", "Game Invite");
	else if (flags & DELTA_FRIEND_REQUEST_IN)
		snprintf(text, (size_t)size, "%s", "Friend Request");
	else if (flags & DELTA_FRIEND_REQUEST_OUT)
		snprintf(text, (size_t)size, "%s", "Request Sent");
	else
	{
		/* (where they are: its first part - "Slayer" of "Slayer · Guardian · 3/16", "Playing Halo 2", "Online") */
		dot = strstr(person->status, " \xC2\xB7 ");
		snprintf(text, (size_t)size, "%.*s", dot ? (int)(dot - person->status) : (int)strlen(person->status), person->status);
	}
}

int h3_social_rows(struct h3_social_row *rows, int most)
{
	struct delta_social_friend people[H3_SOCIAL_ROWS];
	struct delta_social_recent recent[24];
	int found, count = 0, k, j;

	if (!rows || most <= 0)
		return 0;
	h3_social_start();
	found = delta_social_people(title_current(), people, most < H3_SOCIAL_ROWS ? most : H3_SOCIAL_ROWS);
	/* (first, the clan: its own screen) */
	h3_social_roster_read();
	if (found >= 0 && h3_social.roster_answer == DELTA_SERVICE_OK)
	{
		struct h3_social_row *row = &rows[count++];

		memset(row, 0, sizeof(*row));
		delta_services_copy(row->handle, (int)sizeof(row->handle), "clan");
		delta_services_copy(row->name, (int)sizeof(row->name), "Clan");
		if (h3_social.roster.in_clan)
			snprintf(row->column, sizeof(row->column), "[%s]", h3_social.roster.tag);
		else if (h3_social.roster.invite_count)
			snprintf(row->column, sizeof(row->column), "%d Clan Invite%s", h3_social.roster.invite_count,
				h3_social.roster.invite_count == 1 ? "" : "s");
		else
			delta_services_copy(row->column, (int)sizeof(row->column), "None");
		h3_social_clan_line(row, row->status, (int)sizeof(row->status));
		row->flags = H3_SOCIAL_CLAN_ROW;
	}
	for (k = 0; k < found && count < most; k++)
	{
		struct h3_social_row *row = &rows[count++];

		memset(row, 0, sizeof(*row));
		delta_services_copy(row->handle, (int)sizeof(row->handle), people[k].handle);
		delta_services_copy(row->name, (int)sizeof(row->name), people[k].name);
		delta_services_copy(row->status, (int)sizeof(row->status), people[k].status);
		h3_social_map_names(row->status, (int)sizeof(row->status));
		h3_social_column(&people[k], row->column, (int)sizeof(row->column));
		row->flags = people[k].flags;
	}
	/* (the players played with lately and not on the list yet, after it: Send Friend Request) */
	if (found >= 0)
	{
		int recents = delta_social_recent(recent, (int)NUMBEROF(recent));

		for (k = 0; k < recents && count < most; k++)
		{
			if (recent[k].is_friend || recent[k].requested)
				continue;
			for (j = 0; j < count && strcmp(rows[j].handle, recent[k].handle); j++)
				;
			if (j < count)
				continue;
			memset(&rows[count], 0, sizeof(rows[count]));
			delta_services_copy(rows[count].handle, (int)sizeof(rows[count].handle), recent[k].handle);
			delta_services_copy(rows[count].name, (int)sizeof(rows[count].name), recent[k].name);
			delta_services_copy(rows[count].status, (int)sizeof(rows[count].status), recent[k].status);
			h3_social_map_names(rows[count].status, (int)sizeof(rows[count].status));
			delta_services_copy(rows[count].column, (int)sizeof(rows[count].column), "Recent Player");
			rows[count].flags = H3_SOCIAL_RECENT;
			count++;
		}
	}
	if (count > 1 || (count == 1 && !(rows[0].flags & H3_SOCIAL_CLAN_ROW)))
		return count;
	/* (none: one row saying why, after the clan's) */
	if (count == 1 && found == 0 && count < most)
	{
		memset(&rows[1], 0, sizeof(rows[1]));
		delta_services_copy(rows[1].name, (int)sizeof(rows[1].name), "NO FRIENDS YET");
		delta_services_copy(rows[1].status, (int)sizeof(rows[1].status), "Add a friend by their Delta handle, then play together here.");
		return 2;
	}
	/* (none: one row saying why) */
	memset(&rows[0], 0, sizeof(rows[0]));
	delta_services_copy(rows[0].name, (int)sizeof(rows[0].name), found == 0 ? "NO FRIENDS YET" : found == DELTA_SERVICE_WAITING ?
		"ACCESSING FRIENDS LIST" : "NOT SIGNED IN");
	delta_services_copy(rows[0].status, (int)sizeof(rows[0].status), found == 0 ?
		"Add a friend by their Delta handle, then play together here." : found == DELTA_SERVICE_WAITING ?
		"Please wait while we retrieve your friends list..." : "Sign in to Delta from the Guide to see your friends here.");
	return 1;
}

void h3_social_row_line(struct h3_social_row const *row, char *text, int size)
{
	if (!row->handle[0])
	{
		snprintf(text, (size_t)size, "%s", row->status);
		return;
	}
	/* (their status says an invite or a request already; a recent player's is where they played) */
	if (row->flags & H3_SOCIAL_RECENT)
		snprintf(text, (size_t)size, "You played with them lately.\n%s", row->status);
	else
		snprintf(text, (size_t)size, "%s", row->status);
}

int h3_social_clan_rows(struct h3_social_row *rows, int most)
{
	struct delta_clans_roster const *roster = &h3_social.roster;
	int count = 0, k;

	if (!rows || most <= 0)
		return 0;
	h3_social_start();
	h3_social_roster_read();
	if (h3_social.roster_answer == DELTA_SERVICE_OK && roster->in_clan)
	{
		/* (this player's own row first, then the roster in the site's order) */
		int pass;

		for (pass = 0; pass < 2; pass++)
		{
			for (k = 0; k < roster->member_count && count < most; k++)
			{
				struct delta_clans_member const *member = &roster->members[k];
				struct h3_social_row *row;

				if ((pass == 0) != (member->you != 0))
					continue;
				row = &rows[count++];
				memset(row, 0, sizeof(*row));
				delta_services_copy(row->handle, (int)sizeof(row->handle), member->handle);
				delta_services_copy(row->name, (int)sizeof(row->name), member->name);
				delta_services_copy(row->status, (int)sizeof(row->status), member->status);
				delta_services_copy(row->column, (int)sizeof(row->column), delta_clans_rank_name(member->rank));
				row->flags = H3_SOCIAL_MEMBER | (member->you ? H3_SOCIAL_YOU : 0u) |
					(member->online ? (unsigned)DELTA_FRIEND_ONLINE : 0u) | (member->playing ? (unsigned)DELTA_FRIEND_PLAYING : 0u);
				row->rank = (short)member->rank;
			}
		}
		for (k = 0; k < roster->recruited_count && count < most; k++)
		{
			struct h3_social_row *row = &rows[count++];

			memset(row, 0, sizeof(*row));
			delta_services_copy(row->handle, (int)sizeof(row->handle), roster->recruited[k]);
			delta_services_copy(row->name, (int)sizeof(row->name), roster->recruited[k]);
			delta_services_copy(row->status, (int)sizeof(row->status), "Recruited. Waiting for an answer.");
			delta_services_copy(row->column, (int)sizeof(row->column), "Recruit Sent");
			row->flags = H3_SOCIAL_RECRUITED;
		}
		return count;
	}
	if (h3_social.roster_answer == DELTA_SERVICE_OK)
	{
		for (k = 0; k < roster->invite_count && count < most; k++)
		{
			struct delta_clans_invite const *invite = &roster->invites[k];
			struct h3_social_row *row = &rows[count++];

			memset(row, 0, sizeof(*row));
			snprintf(row->handle, sizeof(row->handle), "%d", invite->id);
			snprintf(row->name, sizeof(row->name), "[%s] %s", invite->tag, invite->name);
			snprintf(row->status, sizeof(row->status), "%d member%s. They recruited you.", invite->count,
				invite->count == 1 ? "" : "s");
			delta_services_copy(row->column, (int)sizeof(row->column), "Clan Invite");
			row->flags = H3_SOCIAL_CLAN_INVITE;
			row->clan = invite->id;
		}
		if (count)
			return count;
	}
	/* (none: one row saying why) */
	memset(&rows[0], 0, sizeof(rows[0]));
	delta_services_copy(rows[0].name, (int)sizeof(rows[0].name), h3_social.roster_answer == DELTA_SERVICE_OK ? "NO CLAN" :
		h3_social.roster_answer == DELTA_SERVICE_WAITING ? "LOADING" : "NOT SIGNED IN");
	delta_services_copy(rows[0].status, (int)sizeof(rows[0].status), h3_social.roster_answer == DELTA_SERVICE_OK ?
		"You're in no clan. Join one that recruits you, or make one on the Delta site or in Halo 2." :
		h3_social.roster_answer == DELTA_SERVICE_WAITING ? "Your clan is on its way." : "Sign in to Delta to join a clan.");
	return 1;
}

void h3_social_clan_title(char *text, int size)
{
	if (h3_social.roster_answer == DELTA_SERVICE_OK && h3_social.roster.in_clan)
		snprintf(text, (size_t)size, "[%s] %s", h3_social.roster.tag, h3_social.roster.name);
	else
		snprintf(text, (size_t)size, "%s", "CLAN");
}

void h3_social_clan_line(struct h3_social_row const *row, char *text, int size)
{
	struct delta_clans_roster const *roster = &h3_social.roster;

	/* (a member's, a recruit's, a recruiting clan's: their own line; the clan's row and the roster's header: the
	clan) */
	if (row && !(row->flags & H3_SOCIAL_CLAN_ROW) && row->handle[0])
	{
		snprintf(text, (size_t)size, "%s", row->status);
		return;
	}
	if (h3_social.roster_answer != DELTA_SERVICE_OK)
		snprintf(text, (size_t)size, "%s", h3_social.roster_answer == DELTA_SERVICE_WAITING ? "Your clan is on its way." :
			"Sign in to Delta to join a clan.");
	else if (roster->in_clan)
		snprintf(text, (size_t)size, "[%s] %s\nYou: %s. %d member%s.%s%s", roster->tag, roster->name,
			delta_clans_rank_name(roster->rank), roster->count, roster->count == 1 ? "" : "s", roster->motto[0] ? "\n" : "",
			roster->motto);
	else if (roster->invite_count)
		snprintf(text, (size_t)size, roster->invite_count == 1 ? "%d clan recruited you." : "%d clans recruited you.",
			roster->invite_count);
	else
		snprintf(text, (size_t)size, "%s", "You're in no clan. Join one that recruits you, or make one on the Delta site or in Halo 2.");
}

int h3_social_card_open(struct h3_social_row const *row)
{
	struct delta_social_friend people[H3_SOCIAL_ROWS];
	int found, k;

	if (!row || !row->handle[0] || (row->flags & H3_SOCIAL_CLAN_ROW))
		return 0;
	h3_social.card = *row;
	h3_social.invite[0] = 0;
	/* (the invite's ID, which the row doesn't keep) */
	found = delta_social_people(title_current(), people, H3_SOCIAL_ROWS);
	for (k = 0; k < found; k++)
	{
		if (!strcmp(people[k].handle, row->handle))
			delta_services_copy(h3_social.invite, (int)sizeof(h3_social.invite), people[k].invite);
	}
	platform_log("h3 social: %s's card (flags 0x%x)", row->handle, row->flags);
	return 1;
}

void h3_social_card(char *name, int name_size, char *status, int status_size)
{
	unsigned flags = (h3_social.card.flags & (H3_SOCIAL_RECENT | H3_SOCIAL_MEMBER | H3_SOCIAL_RECRUITED | H3_SOCIAL_CLAN_INVITE)) ? 0 :
		delta_social_flags(title_current(), h3_social.card.handle);

	/* (as the state comes: their flags now - an invite answered, a request taken -; kept when they've left the list) */
	if (flags)
		h3_social.card.flags = flags;
	snprintf(name, (size_t)name_size, "%s", h3_social.card.name);
	snprintf(status, (size_t)status_size, "%s", h3_social.card.status);
}

static int h3_social_can_invite(void)
{
	char invite[192];

	return p2p_hosting_invite(invite, sizeof(invite)) || p2p_joined_invite(invite, sizeof(invite));
}

int h3_social_actions(short *actions, int most)
{
	unsigned flags = h3_social.card.flags;
	int count = 0;

#define ADD(action) do { if (count < most) actions[count++] = (short)(action); } while (0)
	if (!h3_social.card.handle[0])
		return 0;
	/* (the clan's rows: what this player's rank may do to theirs) */
	if (flags & (H3_SOCIAL_MEMBER | H3_SOCIAL_RECRUITED | H3_SOCIAL_CLAN_INVITE))
	{
		int rank = h3_social.roster.rank, theirs = h3_social.card.rank;

		if (flags & H3_SOCIAL_CLAN_INVITE)
		{
			ADD(_h3_social_clan_join);
			ADD(_h3_social_clan_decline);
		}
		else if (flags & H3_SOCIAL_RECRUITED)
		{
			if (delta_clans_can(rank, DELTA_CLANS_ACT_UNRECRUIT, 0))
				ADD(_h3_social_unrecruit);
		}
		else if (flags & H3_SOCIAL_YOU)
			ADD(_h3_social_leave);
		else
		{
			if (delta_clans_can(rank, DELTA_CLANS_ACT_PROMOTE, theirs))
				ADD(_h3_social_promote);
			if (delta_clans_can(rank, DELTA_CLANS_ACT_DEMOTE, theirs))
				ADD(_h3_social_demote);
			if (delta_clans_can(rank, DELTA_CLANS_ACT_TRANSFER, theirs))
				ADD(_h3_social_transfer);
			if (delta_clans_can(rank, DELTA_CLANS_ACT_KICK, theirs))
				ADD(_h3_social_kick);
			/* (a member not on the friends list yet) */
			if (!delta_social_flags(title_current(), h3_social.card.handle))
				ADD(_h3_social_add);
		}
		if (flags & H3_SOCIAL_MEMBER)
		{
			ADD(_h3_social_service_record);
			ADD(_h3_social_file_share);
		}
		return count;
	}
	if (flags & H3_SOCIAL_RECENT)
		ADD(_h3_social_add);
	else if (flags & (DELTA_FRIEND_INVITE_HERE | DELTA_FRIEND_INVITE_OTHER))
	{
		/* (an invite to another title's game: answered there, or declined here) */
		if ((flags & DELTA_FRIEND_INVITE_HERE) && h3_social.invite[0])
			ADD(_h3_social_invite_accept);
		if (h3_social.invite[0])
			ADD(_h3_social_invite_decline);
	}
	if (flags & DELTA_FRIEND_REQUEST_IN)
	{
		ADD(_h3_social_accept);
		ADD(_h3_social_decline);
	}
	else if (flags & DELTA_FRIEND_REQUEST_OUT)
		ADD(_h3_social_cancel);
	else if (!(flags & H3_SOCIAL_RECENT))
	{
		if ((flags & DELTA_FRIEND_ONLINE) && (flags & (DELTA_FRIEND_PLAYING | DELTA_FRIEND_JOINABLE)) &&
			!(flags & (DELTA_FRIEND_INVITE_HERE | DELTA_FRIEND_INVITE_OTHER)))
			ADD(_h3_social_join);
		if (h3_social_can_invite())
			ADD(_h3_social_invite);
	}
	/* (a friend not in this player's clan, nor recruited, where this player's rank recruits) */
	if (!(flags & (DELTA_FRIEND_REQUEST_IN | DELTA_FRIEND_REQUEST_OUT | H3_SOCIAL_RECENT)) &&
		h3_social.roster_answer == DELTA_SERVICE_OK && h3_social.roster.in_clan &&
		delta_clans_can(h3_social.roster.rank, DELTA_CLANS_ACT_RECRUIT, 0))
	{
		int k, in = 0;

		for (k = 0; k < h3_social.roster.member_count; k++)
			in |= !strcmp(h3_social.roster.members[k].handle, h3_social.card.handle);
		for (k = 0; k < h3_social.roster.recruited_count; k++)
			in |= !strcmp(h3_social.roster.recruited[k], h3_social.card.handle);
		if (!in)
			ADD(_h3_social_recruit);
	}
	ADD(_h3_social_service_record);
	ADD(_h3_social_file_share);
	if (!(flags & (DELTA_FRIEND_REQUEST_IN | DELTA_FRIEND_REQUEST_OUT | H3_SOCIAL_RECENT)))
		ADD(_h3_social_remove);
#undef ADD
	return count;
}

int h3_social_busy(void)
{
	return h3_social.acting || h3_social.joining || h3_social.clan_acting;
}

int h3_social_act(short action)
{
	static int const acts[NUMBER_OF_H3_SOCIAL_ACTIONS] =
	{
		-1, DELTA_SOCIAL_ACT_INVITE_ACCEPT, DELTA_SOCIAL_ACT_INVITE_DECLINE, -1, -1, DELTA_SOCIAL_ACT_INVITE,
		DELTA_SOCIAL_ACT_ADD, DELTA_SOCIAL_ACT_ACCEPT, DELTA_SOCIAL_ACT_DECLINE, DELTA_SOCIAL_ACT_CANCEL,
		DELTA_SOCIAL_ACT_REMOVE,
		/* (clans: delta_clans_act's) */
		DELTA_CLANS_ACT_RECRUIT, DELTA_CLANS_ACT_UNRECRUIT, DELTA_CLANS_ACT_PROMOTE, DELTA_CLANS_ACT_DEMOTE,
		DELTA_CLANS_ACT_TRANSFER, DELTA_CLANS_ACT_KICK, DELTA_CLANS_ACT_LEAVE, DELTA_CLANS_ACT_ACCEPT,
		DELTA_CLANS_ACT_DECLINE,
	};
	char line[H3_SOCIAL_LINE];
	char const *who = h3_social.card.handle;
	int answer;

	if (action < 0 || action >= NUMBER_OF_H3_SOCIAL_ACTIONS || !h3_social.card.handle[0])
		return 0;
	if (h3_social_busy())
	{
		h3_social_say("FRIENDS", "Still sending. Try again in a moment.");
		return 0;
	}
	line[0] = 0;
	platform_log("h3 social: %s: %s", h3_social.card.handle, h3_social_action_name(action));
	/* (Service Record and File Share: Delta's, once those services are here; until then their line) */
	if (action == _h3_social_service_record)
	{
		if (delta_stats_record(title_current(), "", 0) == DELTA_SERVICE_NOT_YET)
			h3_social_say("SERVICE RECORD", delta_service_not_yet(DELTA_SERVICE_STATS));
		return 0;
	}
	if (action == _h3_social_file_share)
	{
		struct delta_file_share share;

		if (delta_file_share_get(title_current(), 0, &share) == DELTA_SERVICE_NOT_YET)
			h3_social_say("FILE SHARE", delta_service_not_yet(DELTA_SERVICE_FILE_SHARE));
		return 0;
	}
	if (action == _h3_social_join)
	{
		answer = delta_social_join(title_current(), who, line, (int)sizeof(line));
		if (answer != DELTA_SERVICE_WAITING)
		{
			h3_social_say("JOIN GAME", line);
			return 0;
		}
		h3_social.joining = TRUE;
	}
	else if (action >= _h3_social_recruit)
	{
		/* (a clan's act: a member's handle, none to leave, a recruiting clan's ID) */
		char clan[16];

		if (action == _h3_social_leave)
			who = "";
		else if (action == _h3_social_clan_join || action == _h3_social_clan_decline)
		{
			snprintf(clan, sizeof(clan), "%d", h3_social.card.clan);
			who = clan;
		}
		answer = delta_clans_act(acts[action], who, "", line, (int)sizeof(line));
		if (answer != DELTA_SERVICE_WAITING)
		{
			h3_social_say("CLAN", answer == DELTA_SERVICE_REFUSED && !line[0] ? "Still sending. Try again in a moment." : line);
			return 0;
		}
		h3_social.clan_acting = TRUE;
	}
	else
	{
		/* (an invite's answers name the invite) */
		if (action == _h3_social_invite_accept || action == _h3_social_invite_decline)
			who = h3_social.invite;
		answer = delta_social_act(acts[action], who, line, (int)sizeof(line));
		if (answer != DELTA_SERVICE_WAITING)
		{
			h3_social_say("FRIENDS", line);
			return 0;
		}
		h3_social.acting = TRUE;
	}
	h3_social.action = action;
	h3_social.since = system_milliseconds();
	return 1;
}

/* a link a Delta answer gave (a friend's game, an accepted invite) joined through Halo 3's invite join */
static void h3_social_join_link(char const *link)
{
	if (!link[0] || !halo2_mode_join_invite(link, 0))
	{
		platform_log("h3 social: the invite join didn't start");
		h3_social_say("JOIN GAME", "Can't join right now.");
		return;
	}
	platform_log("h3 social: joining %s's game", h3_social.card.handle);
	h3_social.done = TRUE;
}

void h3_social_update(void)
{
	char link[192], line[H3_SOCIAL_LINE];
	int answer;
	boolean late;

	if (h3_social.clan_acting)
	{
		line[0] = 0;
		answer = delta_clans_act_answer(line, (int)sizeof(line));
		if (answer == DELTA_SERVICE_WAITING && system_milliseconds() - h3_social.since < H3_SOCIAL_WAIT_MS)
			return;
		h3_social.clan_acting = FALSE;
		platform_log("h3 social: %s %s: %s%s%s", h3_social.card.handle, h3_social_action_name(h3_social.action),
			delta_service_result_text(answer), line[0] ? ": " : "", line);
		if (answer != DELTA_SERVICE_OK)
		{
			h3_social_say("CLAN", answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
			return;
		}
		if (h3_social.action == _h3_social_recruit)
			h3_social_say("CLAN", "Recruited. They get a message.");
		h3_social.done = TRUE;
		return;
	}
	if (!h3_social.acting && !h3_social.joining)
		return;
	link[0] = line[0] = 0;
	answer = h3_social.joining ? delta_social_join_answer(link, (int)sizeof(link), line, (int)sizeof(line)) :
		delta_social_act_answer(link, (int)sizeof(link), line, (int)sizeof(line));
	late = system_milliseconds() - h3_social.since >= H3_SOCIAL_WAIT_MS;
	if (answer == DELTA_SERVICE_WAITING && !late)
		return;
	platform_log("h3 social: %s %s: %s%s%s", h3_social.card.handle, h3_social_action_name(h3_social.action),
		delta_service_result_text(answer), line[0] ? ": " : "", line);
	if (h3_social.joining)
	{
		h3_social.joining = FALSE;
		if (answer == DELTA_SERVICE_OK)
			h3_social_join_link(link);
		else
			h3_social_say("JOIN GAME", answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't join right now." : line);
		return;
	}
	h3_social.acting = FALSE;
	if (answer != DELTA_SERVICE_OK)
	{
		h3_social_say("FRIENDS", answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
		return;
	}
	if (h3_social.action == _h3_social_invite_accept && link[0])
	{
		h3_social_join_link(link);
		return;
	}
	if (h3_social.action == _h3_social_invite || h3_social.action == _h3_social_add)
		h3_social_say("FRIENDS", h3_social.action == _h3_social_invite ? "Game invite sent." : "Friend request sent.");
	h3_social.done = TRUE;
}

int h3_social_said(char *title, int title_size, char *text, int text_size)
{
	if (!h3_social.said)
		return 0;
	h3_social.said = FALSE;
	snprintf(title, (size_t)title_size, "%s", h3_social.said_title);
	snprintf(text, (size_t)text_size, "%s", h3_social.said_text);
	return 1;
}

int h3_social_done(void)
{
	boolean done = h3_social.done;

	h3_social.done = FALSE;
	return done;
}

/* ---------- tests (outside release builds)

A loopback game has no Delta site. HALO_TEST_H3_SOCIAL names a file holding an answer of the site's friends state
(POST /v1/social/state, as the site sends it), which this copy reads with the game's own parser and keeps, through
the services' backend seam (delta_services_use), so every call above runs as it does on the site. The actions
change it as the site would: a request sent is one this player sent, one accepted a friend, a friend removed is
gone, an invite answered gone. HALO_TEST_H3_SOCIAL_JOIN: the answer to a join or an accepted invite - a halo://join
link, or "!" and the site's reason. Nothing leaves this machine. */

#if !defined(HALO_RELEASE)
#include "../../src/social.h"
#include "../../src/delta_profile.h"

static struct
{
	boolean on;
	struct delta_services_backend backend;
	struct social_state state;
	int serial, asked, answered, act;
	char handle[SOCIAL_HANDLE_SIZE];
	struct delta_clans_roster roster;
} h3_social_test;

static int h3_social_test_linked(char *handle, int size)
{
	snprintf(handle, (size_t)size, "%s", h3_social_test.state.handle);
	return 1;
}

static int h3_social_test_logon(void) { return DELTA_LOGON_SIGNED_IN; }

static int h3_social_test_state(struct social_state *state, int *serial)
{
	if (*serial != h3_social_test.serial)
	{
		*state = h3_social_test.state;
		*serial = h3_social_test.serial;
	}
	return DELTA_SERVICE_OK;
}

static void h3_social_test_where(int in_game, int screen_open) { (void)in_game; (void)screen_open; }
static void h3_social_test_keep(void) {}

static int h3_social_test_join(char const *handle)
{
	delta_services_copy(h3_social_test.handle, (int)sizeof(h3_social_test.handle), handle);
	return ++h3_social_test.asked;
}

/* (the canned answer to a join, an accepted invite) */
static int h3_social_test_link(char *link, int size, char *line, int line_size)
{
	char const *answer = getenv("HALO_TEST_H3_SOCIAL_JOIN");

	if (answer && answer[0] == '!')
	{
		snprintf(line, (size_t)line_size, "%s", answer + 1);
		return DELTA_SERVICE_REFUSED;
	}
	snprintf(link, (size_t)size, "%s", answer ? answer : "");
	return answer && answer[0] ? DELTA_SERVICE_OK : DELTA_SERVICE_REFUSED;
}

static int h3_social_test_join_answer(int serial, char *link, int size, char *line, int line_size)
{
	(void)serial;
	platform_log("h3 social: test: join %s asked", h3_social_test.handle);
	return h3_social_test_link(link, size, line, line_size);
}

static void h3_social_test_drop_request(struct social_request *requests, int *count, char const *handle)
{
	int k;

	for (k = 0; k < *count; k++)
	{
		if (!strcmp(requests[k].handle, handle))
		{
			memmove(&requests[k], &requests[k + 1], sizeof(requests[0]) * (size_t)(*count - k - 1));
			(*count)--;
			return;
		}
	}
}

static int h3_social_test_act(int act, char const *handle)
{
	struct social_state *state = &h3_social_test.state;
	int k;

	h3_social_test.act = act;
	delta_services_copy(h3_social_test.handle, (int)sizeof(h3_social_test.handle), handle);
	platform_log("h3 social: test: act %d on %s", act, handle);
	switch (act)
	{
	case DELTA_SOCIAL_ACT_ADD:
		if (state->outgoing_count < SOCIAL_MAXIMUM_REQUESTS)
		{
			memset(&state->outgoing[state->outgoing_count], 0, sizeof(state->outgoing[0]));
			snprintf(state->outgoing[state->outgoing_count].handle, SOCIAL_HANDLE_SIZE, "%s", handle);
			for (k = 0; k < state->recent_count; k++)
			{
				if (!strcmp(state->recent[k].handle, handle))
				{
					state->recent[k].requested = 1;
					snprintf(state->outgoing[state->outgoing_count].display, SOCIAL_TAG_SIZE, "%s", state->recent[k].display);
				}
			}
			state->outgoing_count++;
		}
		break;
	case DELTA_SOCIAL_ACT_ACCEPT:
		for (k = 0; k < state->request_count && state->friend_count < SOCIAL_MAXIMUM_FRIENDS; k++)
		{
			if (strcmp(state->requests[k].handle, handle))
				continue;
			memset(&state->friends[state->friend_count], 0, sizeof(state->friends[0]));
			snprintf(state->friends[state->friend_count].handle, SOCIAL_HANDLE_SIZE, "%s", handle);
			snprintf(state->friends[state->friend_count].display, SOCIAL_TAG_SIZE, "%s", state->requests[k].display);
			state->friend_count++;
			break;
		}
		h3_social_test_drop_request(state->requests, &state->request_count, handle);
		break;
	case DELTA_SOCIAL_ACT_DECLINE:
		h3_social_test_drop_request(state->requests, &state->request_count, handle);
		break;
	case DELTA_SOCIAL_ACT_CANCEL:
		h3_social_test_drop_request(state->outgoing, &state->outgoing_count, handle);
		break;
	case DELTA_SOCIAL_ACT_REMOVE:
		for (k = 0; k < state->friend_count; k++)
		{
			if (!strcmp(state->friends[k].handle, handle))
			{
				memmove(&state->friends[k], &state->friends[k + 1], sizeof(state->friends[0]) * (size_t)(state->friend_count - k - 1));
				state->friend_count--;
				break;
			}
		}
		break;
	case DELTA_SOCIAL_ACT_INVITE_ACCEPT:
	case DELTA_SOCIAL_ACT_INVITE_DECLINE:
		for (k = 0; k < state->pending_count; k++)
		{
			if (!strcmp(state->pending[k].id, handle))
			{
				memmove(&state->pending[k], &state->pending[k + 1], sizeof(state->pending[0]) * (size_t)(state->pending_count - k - 1));
				state->pending_count--;
				break;
			}
		}
		for (k = 0; k < state->invite_count; k++)
		{
			if (!strcmp(state->invites[k].id, handle))
			{
				memmove(&state->invites[k], &state->invites[k + 1], sizeof(state->invites[0]) * (size_t)(state->invite_count - k - 1));
				state->invite_count--;
				break;
			}
		}
		break;
	}
	h3_social_test.serial++;
	return ++h3_social_test.asked;
}

static int h3_social_test_act_answer(int serial, char *link, int size, char *line, int line_size)
{
	(void)serial;
	if (h3_social_test.act == DELTA_SOCIAL_ACT_INVITE_ACCEPT)
		return h3_social_test_link(link, size, line, line_size);
	link[0] = 0;
	return DELTA_SERVICE_OK;
}

/* (a test file's text, malloc'd: NULL when it can't be read) */
static char *h3_social_test_read(char const *path)
{
	FILE *file;
	char *text;
	long length;

	/* (a file by its path on this machine, not through the Xbox drives' translation) */
#pragma push_macro("fopen")
#undef fopen
	file = fopen(path, "rb");
#pragma pop_macro("fopen")

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	length = ftell(file);
	fseek(file, 0, SEEK_SET);
	text = length > 0 && length < 1 << 20 ? (char *)malloc((size_t)length + 1) : NULL;
	if (text && fread(text, 1, (size_t)length, file) != (size_t)length)
	{
		free(text);
		text = NULL;
	}
	fclose(file);
	if (text)
		text[length] = 0;
	return text;
}

/* ---- the clan (HALO_TEST_H3_CLAN: an answer of the site's /v1/game/clan, read by the game's own parser) */

static int h3_social_test_clan(struct delta_clans_roster *roster)
{
	*roster = h3_social_test.roster;
	return DELTA_SERVICE_OK;
}

static int h3_social_test_member(char const *handle)
{
	int k;

	for (k = 0; k < h3_social_test.roster.member_count; k++)
		if (!strcmp(h3_social_test.roster.members[k].handle, handle))
			return k;
	return -1;
}

static int h3_social_test_clan_act(char const *action, char const *handle, char const *value, int clan)
{
	struct delta_clans_roster *roster = &h3_social_test.roster;
	int k = h3_social_test_member(handle), j;

	platform_log("h3 social: test: clan %s %s %s %d", action, handle, value, clan);
	if (!strcmp(action, "rank") && k >= 0)
		roster->members[k].rank = delta_clans_rank(value);
	else if (!strcmp(action, "transfer") && k >= 0)
	{
		for (j = 0; j < roster->member_count; j++)
			if (roster->members[j].you)
				roster->members[j].rank = DELTA_CLANS_OFFICER;
		roster->members[k].rank = DELTA_CLANS_LEADER;
		roster->rank = DELTA_CLANS_OFFICER;
	}
	else if (!strcmp(action, "kick") && k >= 0)
	{
		memmove(&roster->members[k], &roster->members[k + 1], sizeof(roster->members[0]) * (size_t)(roster->member_count - k - 1));
		roster->member_count--;
		roster->count--;
	}
	else if (!strcmp(action, "invite") && roster->recruited_count < DELTA_CLANS_MEMBERS)
		snprintf(roster->recruited[roster->recruited_count++], DELTA_CLANS_HANDLE_SIZE, "%s", handle);
	else if (!strcmp(action, "uninvite"))
	{
		for (j = 0; j < roster->recruited_count; j++)
		{
			if (!strcmp(roster->recruited[j], handle))
			{
				memmove(roster->recruited[j], roster->recruited[j + 1], DELTA_CLANS_HANDLE_SIZE * (size_t)(roster->recruited_count - j - 1));
				roster->recruited_count--;
				break;
			}
		}
	}
	else if (!strcmp(action, "leave"))
	{
		roster->in_clan = 0;
		roster->member_count = roster->recruited_count = 0;
		roster->rank = DELTA_CLANS_NO_RANK;
	}
	else if (!strcmp(action, "accept") || !strcmp(action, "decline"))
	{
		for (j = 0; j < roster->invite_count && roster->invites[j].id != clan; j++)
			;
		if (j < roster->invite_count && !strcmp(action, "accept"))
		{
			/* (in that clan now, a member: its roster this player alone, as a test can know it) */
			struct delta_clans_invite invite = roster->invites[j];

			roster->in_clan = 1;
			roster->id = invite.id;
			delta_services_copy(roster->name, (int)sizeof(roster->name), invite.name);
			delta_services_copy(roster->tag, (int)sizeof(roster->tag), invite.tag);
			roster->rank = DELTA_CLANS_MEMBER;
			roster->count = invite.count + 1;
			roster->member_count = 1;
			memset(&roster->members[0], 0, sizeof(roster->members[0]));
			delta_services_copy(roster->members[0].handle, (int)sizeof(roster->members[0].handle), h3_social_test.state.handle);
			delta_services_copy(roster->members[0].display, (int)sizeof(roster->members[0].display), h3_social_test.state.display);
			roster->members[0].rank = DELTA_CLANS_MEMBER;
			roster->members[0].you = roster->members[0].online = 1;
			roster->invite_count = 0;
		}
		else if (j < roster->invite_count)
		{
			memmove(&roster->invites[j], &roster->invites[j + 1], sizeof(roster->invites[0]) * (size_t)(roster->invite_count - j - 1));
			roster->invite_count--;
		}
	}
	return 1;
}

static int h3_social_test_clan_answer(char *line, int line_size)
{
	(void)line;
	(void)line_size;
	return DELTA_SERVICE_OK;
}

/* (the clan file read into the roster, as the services' live backend makes it of the profile) */
static boolean h3_social_test_clan_read(char const *path)
{
	static struct delta_profile profile;
	struct delta_clans_roster *roster = &h3_social_test.roster;
	char *text = h3_social_test_read(path);
	int k;

	memset(&profile, 0, sizeof(profile));
	if (!text || !delta_profile_parse_clan(text, &profile))
	{
		free(text);
		platform_log("h3 social: test: %s is not a clan answer the site would send", path);
		return FALSE;
	}
	free(text);
	memset(roster, 0, sizeof(*roster));
	roster->in_clan = profile.has_clan && profile.clan.id > 0;
	if (roster->in_clan)
	{
		roster->id = profile.clan.id;
		delta_services_copy(roster->name, (int)sizeof(roster->name), profile.clan.name);
		delta_services_copy(roster->tag, (int)sizeof(roster->tag), profile.clan.tag);
		delta_services_copy(roster->motto, (int)sizeof(roster->motto), profile.clan.motto);
		roster->rank = delta_clans_rank(profile.clan.rank);
		roster->count = profile.clan.count;
		for (k = 0; k < profile.clan.member_count && k < DELTA_CLANS_MEMBERS; k++)
		{
			struct delta_clans_member *out = &roster->members[roster->member_count++];

			delta_services_copy(out->handle, (int)sizeof(out->handle), profile.clan.members[k].handle);
			delta_services_copy(out->display, (int)sizeof(out->display), profile.clan.members[k].display);
			out->rank = delta_clans_rank(profile.clan.members[k].rank);
			out->you = profile.clan.members[k].you;
			out->online = profile.clan.members[k].online;
			out->playing = profile.clan.members[k].playing;
		}
		for (k = 0; k < profile.clan_invited_count && k < DELTA_CLANS_MEMBERS; k++)
			snprintf(roster->recruited[roster->recruited_count++], DELTA_CLANS_HANDLE_SIZE, "%s", profile.clan_invited[k]);
	}
	for (k = 0; k < profile.invite_count && k < DELTA_CLANS_INVITES; k++)
	{
		struct delta_clans_invite *out = &roster->invites[roster->invite_count++];

		out->id = profile.invites[k].id;
		delta_services_copy(out->name, (int)sizeof(out->name), profile.invites[k].name);
		delta_services_copy(out->tag, (int)sizeof(out->tag), profile.invites[k].tag);
		out->count = profile.invites[k].count;
	}
	return TRUE;
}

static void h3_social_test_start(void)
{
	static boolean tried;
	char const *path = getenv("HALO_TEST_H3_SOCIAL"), *clan = getenv("HALO_TEST_H3_CLAN");
	char *text;

	if (tried)
		return;
	tried = TRUE;
	if (!path || !path[0])
		return;
	text = h3_social_test_read(path);
	memset(&h3_social_test.state, 0, sizeof(h3_social_test.state));
	if (!text || !delta_profile_parse_social(text, &h3_social_test.state))
	{
		free(text);
		platform_log("h3 social: test: %s is not a friends state the site would send", path);
		return;
	}
	free(text);
	/* (the backend in use for the rest - the party's, the playlists' -, the friends state this copy's) */
	h3_social_test.backend = *delta_services_backend();
	h3_social_test.backend.profile_linked = h3_social_test_linked;
	h3_social_test.backend.logon = h3_social_test_logon;
	h3_social_test.backend.social_state = h3_social_test_state;
	h3_social_test.backend.social_where = h3_social_test_where;
	h3_social_test.backend.social_keep = h3_social_test_keep;
	h3_social_test.backend.social_join = h3_social_test_join;
	h3_social_test.backend.social_join_answer = h3_social_test_join_answer;
	h3_social_test.backend.social_act = h3_social_test_act;
	h3_social_test.backend.social_act_answer = h3_social_test_act_answer;
	if (clan && clan[0] && h3_social_test_clan_read(clan))
	{
		h3_social_test.backend.clan_roster = h3_social_test_clan;
		h3_social_test.backend.clan_act = h3_social_test_clan_act;
		h3_social_test.backend.clan_act_answer = h3_social_test_clan_answer;
	}
	h3_social_test.serial = 1;
	delta_services_use(&h3_social_test.backend);
	h3_social_test.on = TRUE;
	platform_log("h3 social: test: a friends state of %d friends, %d requests, %d invites kept here (HALO_TEST_H3_SOCIAL)%s",
		h3_social_test.state.friend_count, h3_social_test.state.request_count,
		h3_social_test.state.invite_count + h3_social_test.state.pending_count,
		h3_social_test.backend.clan_roster == h3_social_test_clan ? ", and a clan (HALO_TEST_H3_CLAN)" : "");
}
#endif

#endif
