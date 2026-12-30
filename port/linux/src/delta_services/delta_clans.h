/*
DELTA_CLANS.H

Service 12 (inbox and clans in menus), clans: the player's clan on Delta
as a title's own clan screens show it - Halo 2's CLAN on its XBOX LIVE
screen first, Halo 3's later. The clan is the site's (puma's clans.py,
docs/delta/link.md's Clans): one clan a profile, a name and a short tag,
ranked members - a leader, officers and members - and recruits by handle.
This service reads the roster the friends state carries (its "clan", with
each member's handle and presence) and asks the site's /v1/game/clan for
each change, so a clan changed on the site, or in another copy, is the
same here.

What each rank may do is the site's to decide; these are only what the
menus offer:

    leader      recruit, take a recruit back, kick anyone, promote a
                member to officer or demote an officer, hand the clan over
                (they lead until then; alone, leaving ends the clan)
    officer     recruit, take a recruit back, kick members, leave
    member      leave

A recruit (an invite) reaches its player as a message (delta_inbox.h's
DELTA_INBOX_CLAN_INVITE), where Join Clan answers it; this service answers
it too, by the clan's ID.

Privacy is the site's: the roster is for its members only (a member
hiding their service record is counted, not named), a member's presence
follows their own clan_presence choice, and the tag other players see is
the public card's, while the player shows it. Names and tags pass the
site's blocked names; this side only keeps to the letters the site takes
(social.h's social_clan_name_valid, _tag_valid). No player ID or address.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_CLANS_H
#define DELTA_CLANS_H

enum
{
	DELTA_CLANS_MEMBERS = 24,
	DELTA_CLANS_INVITES = 20,
	DELTA_CLANS_HANDLE_SIZE = 24,
	DELTA_CLANS_NAME_SIZE = 40,
	DELTA_CLANS_TAG_SIZE = 12,
	DELTA_CLANS_DISPLAY_SIZE = 64,
	DELTA_CLANS_STATUS_SIZE = 96,
	DELTA_CLANS_MOTTO_SIZE = 200,
};

/* a rank, in order */
enum
{
	DELTA_CLANS_NO_RANK = 0,
	DELTA_CLANS_MEMBER,
	DELTA_CLANS_OFFICER,
	DELTA_CLANS_LEADER,
};

/* what a player may ask of their clan */
enum
{
	/* (who: the tag; text: the name) a clan made, its maker its leader */
	DELTA_CLANS_ACT_CREATE,
	/* (who: a handle) a player recruited, and the recruit taken back */
	DELTA_CLANS_ACT_RECRUIT,
	DELTA_CLANS_ACT_UNRECRUIT,
	/* (who: a member's handle) */
	DELTA_CLANS_ACT_KICK,
	DELTA_CLANS_ACT_PROMOTE,
	DELTA_CLANS_ACT_DEMOTE,
	DELTA_CLANS_ACT_TRANSFER,
	/* (who: "") */
	DELTA_CLANS_ACT_LEAVE,
	/* (who: a clan's ID, in digits) a recruit answered */
	DELTA_CLANS_ACT_ACCEPT,
	DELTA_CLANS_ACT_DECLINE,
	NUMBER_OF_DELTA_CLANS_ACTS
};

struct delta_clans_member
{
	char handle[DELTA_CLANS_HANDLE_SIZE];
	/* their name as the title's menus show it, and as the site has it */
	char name[DELTA_CLANS_NAME_SIZE];
	char display[DELTA_CLANS_DISPLAY_SIZE];
	int rank;
	/* this player's own line */
	int you;
	int online;
	int playing;
	/* "Officer · Online", "You · Leader" */
	char status[DELTA_CLANS_STATUS_SIZE];
};

/* a clan that recruited the player */
struct delta_clans_invite
{
	int id;
	char name[DELTA_CLANS_NAME_SIZE];
	char tag[DELTA_CLANS_TAG_SIZE];
	int count;
};

struct delta_clans_roster
{
	/* in a clan: its ID, name, tag, motto, the player's rank in it, and its
	members (all of them: count; hiding their record: hidden; left out to
	fit: more) */
	int in_clan;
	int id;
	char name[DELTA_CLANS_NAME_SIZE];
	char tag[DELTA_CLANS_TAG_SIZE];
	char motto[DELTA_CLANS_MOTTO_SIZE];
	int rank;
	int count;
	int hidden;
	int more;
	int member_count;
	struct delta_clans_member members[DELTA_CLANS_MEMBERS];
	/* the clans that recruited the player */
	int invite_count;
	struct delta_clans_invite invites[DELTA_CLANS_INVITES];
	/* a leader's or officer's: the handles their clan recruited, waiting */
	int recruited_count;
	char recruited[DELTA_CLANS_MEMBERS][DELTA_CLANS_HANDLE_SIZE];
};

/* the player's clan as title's menus show it: DELTA_SERVICE_OK (roster
filled; in_clan 0 for none), _OFFLINE (no profile here) or _WAITING (not
loaded yet) */
int delta_clans_roster(int title, struct delta_clans_roster *roster);

/* a rank by the site's word ("leader", "officer", "member"), and its plain
name ("Leader") */
int delta_clans_rank(const char *word);
const char *delta_clans_rank_name(int rank);

/* whether a player of rank may do act to a member of their_rank (0 for
acts on no one), as the menus offer it: 1 if so */
int delta_clans_can(int rank, int act, int their_rank);

/* an act asked of the site (who and text as the act says): DELTA_SERVICE_
WAITING (sent: its answer is delta_clans_act_answer's), _BAD (line: why -
a name or tag the site would not take), _OFFLINE, or _REFUSED (one is
still out) */
int delta_clans_act(int act, const char *who, const char *text, char *line, int size);
/* the last act's answer: DELTA_SERVICE_OK, _WAITING, or _REFUSED (line:
the site's words, "A clan has that tag.") */
int delta_clans_act_answer(char *line, int size);

#endif
