/*
H2_MENU_CLANS.INC

Halo 2's CLAN on its XBOX LIVE screen, backed by Delta's clans
(delta_clans.h): the clan's roster, a row a member - their name, their
rank and whether they're on below it -, and what the player's rank may do:

    in no clan     Create Clan (a name, then a tag, on the virtual
                   keyboard) and the clans that recruited them (Join Clan
                   or Decline, as MESSAGES answers a recruit)
    member         Leave Clan
    officer        Recruit Player (a handle typed), a recruit taken back,
                   a member kicked
    leader         the same, and a member promoted to officer, an officer
                   demoted, the clan handed over

As Halo 2 has it (its CLAN screen under XBOX LIVE, its XOnlineTeam* calls
- delta_services/adapters/halo2_core_stubs.c - read as a behavior map: a
team made with a name and a short tag, a roster with ranks, recruits
answered by the recruit, members removed, ranks set), in this engine's
dialog: the shared choice dialog (CAMPAIGN OPTIONS) the friends list and
the messages use. The site keeps the clan and says what a rank may do; a
refusal shows in the game's error dialog, in the site's words.

The tag shows before a player's name in the pregame lobby for a player
whose Delta name is verified (Delta Peer's identity: they share their
profile, SHARE MY PROFILE) and who shows their tag: their public card's,
the same "[TAG] Name" the scoreboard of Halo 1 draws - profile_names.c -
(h2_menu_clans_lobby_name). An unverified name never wears a tag.

Included by h2_menu.c after h2_menu_messages.inc: it uses the friends
list's statics, and keeps the clans in their own file.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../src/delta_services/delta_clans.h"
#include "../../src/social.h"

/* what the virtual keyboard types for CLAN */
enum
{
	_h2_menu_clans_typing_none = 0,
	_h2_menu_clans_typing_name,
	_h2_menu_clans_typing_tag,
	_h2_menu_clans_typing_recruit,
};

static struct
{
	/* the roster as last read */
	struct delta_clans_roster roster;
	int answer;
	/* the member (or recruit, or recruiting clan) the options act on */
	char handle[DELTA_CLANS_HANDLE_SIZE];
	char name[DELTA_CLANS_NAME_SIZE];
	int their_rank;
	int invite;
	/* the keyboard's: what it types, and a new clan's name typed first */
	int typing;
	char new_name[DELTA_CLANS_NAME_SIZE];
	/* an act out, and since when */
	boolean busy;
	int act;
	unsigned long since;
	/* the XBOX LIVE row's line as last said */
	char said[H2_MENU_DESCRIPTION];
} h2_menu_clans;

static void h2_menu_clans_read(void)
{
	h2_menu_clans.answer = delta_clans_roster(TITLE_HALO2, &h2_menu_clans.roster);
}

/* (h2_menu_item_unavailable) XBOX LIVE's own CLAN row: Delta's */

/* (XBOX LIVE, a few times a second) the CLAN row's line: the clan, or
what is waiting */
static void h2_menu_clans_live_update(struct h2_menu_file_screen *screen)
{
	static unsigned long read;
	unsigned long now = system_milliseconds();
	char line[H2_MENU_DESCRIPTION];
	long k;

	if (read && now - read < 1000)
		return;
	read = now | 1;
	h2_menu_clans_read();
	if (h2_menu_clans.answer == DELTA_SERVICE_OFFLINE)
		snprintf(line, sizeof(line), "%s", h2_menu_words(N_("Sign in to Delta to join a clan.")));
	else if (h2_menu_clans.answer != DELTA_SERVICE_OK)
		snprintf(line, sizeof(line), "%s", h2_menu_words(N_("Your clan is on its way.")));
	else if (h2_menu_clans.roster.in_clan)
		snprintf(line, sizeof(line), "[%s] %s: %s, %d member%s.", h2_menu_clans.roster.tag, h2_menu_clans.roster.name,
			delta_clans_rank_name(h2_menu_clans.roster.rank), h2_menu_clans.roster.count,
			h2_menu_clans.roster.count == 1 ? "" : "s");
	else if (h2_menu_clans.roster.invite_count > 0)
		snprintf(line, sizeof(line), h2_menu_clans.roster.invite_count == 1 ? "%d clan recruited you." :
			"%d clans recruited you.", h2_menu_clans.roster.invite_count);
	else
		snprintf(line, sizeof(line), "%s", h2_menu_words(N_("Create a clan, or join one that recruits you.")));
	if (!strcmp(line, h2_menu_clans.said))
		return;
	snprintf(h2_menu_clans.said, sizeof(h2_menu_clans.said), "%s", line);
	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], "clan"))
			snprintf(screen->descriptions[k], sizeof(screen->descriptions[0]), "%s", line);
	}
	platform_log("h2 menu: xbox live: clan: %s", line);
}

/* CLAN opened (XBOX LIVE's own row) */
static void h2_menu_clans_open(void)
{
	h2_menu_social.over_lobby = FALSE;
	h2_menu_clans_read();
	h2_menu_dialog = _h2_menu_dialog_clan;
	h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	platform_log("h2 menu: clan opened (%s)", h2_menu_clans.roster.in_clan ? h2_menu_clans.roster.tag : "no clan");
}

/* (h2_menu_social_fill) CLAN's rows, or a member's options: FALSE for
another dialog */
static boolean h2_menu_clans_fill(struct h2_menu_file_screen *shown)
{
	struct delta_clans_roster const *roster = &h2_menu_clans.roster;
	long count = 0;
	char id[96], words[H2_MENU_WORDS], line[H2_MENU_DESCRIPTION];
	int k;

	if (h2_menu_dialog == _h2_menu_dialog_clan)
	{
		h2_menu_clans_read();
		if (h2_menu_clans.answer != DELTA_SERVICE_OK)
		{
			snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("CLAN"));
			h2_menu_social_row(shown, &count, "clan:", h2_menu_words(h2_menu_clans.answer == DELTA_SERVICE_OFFLINE ?
				"NOT SIGNED IN" : "LOADING"), h2_menu_words(h2_menu_clans.answer == DELTA_SERVICE_OFFLINE ?
				"Sign in to Delta to join a clan." : "Your clan is on its way."));
		}
		else if (!roster->in_clan)
		{
			snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("CLAN"));
			for (k = 0; k < roster->invite_count; k++)
			{
				snprintf(id, sizeof(id), "clanjoin:%d", roster->invites[k].id);
				snprintf(words, sizeof(words), "[%s] %s", roster->invites[k].tag, roster->invites[k].name);
				snprintf(line, sizeof(line), roster->invites[k].count == 1 ? "Recruited you. %d member." :
					"Recruited you. %d members.", roster->invites[k].count);
				h2_menu_social_row(shown, &count, id, words, line);
			}
			h2_menu_social_row(shown, &count, "clan_create", h2_menu_words("Create Clan"),
				h2_menu_words("Name your clan and pick its tag. You lead it."));
		}
		else
		{
			snprintf(shown->header, sizeof(shown->header), "[%s] %s", roster->tag, roster->name);
			for (k = 0; k < roster->member_count; k++)
			{
				snprintf(id, sizeof(id), "clanm:%s", roster->members[k].handle);
				h2_menu_social_row(shown, &count, id, roster->members[k].name, roster->members[k].status);
			}
			if (roster->hidden > 0 || roster->more > 0)
			{
				snprintf(line, sizeof(line), "%d more not shown.", roster->hidden + roster->more);
				h2_menu_social_row(shown, &count, "clan:", h2_menu_words("MORE MEMBERS"), line);
			}
			for (k = 0; k < roster->recruited_count; k++)
			{
				snprintf(id, sizeof(id), "clanr:%s", roster->recruited[k]);
				snprintf(words, sizeof(words), "%s", roster->recruited[k]);
				h2_menu_social_row(shown, &count, id, words, h2_menu_words("Recruited. Waiting for an answer."));
			}
			if (delta_clans_can(roster->rank, DELTA_CLANS_ACT_RECRUIT, 0))
			{
				h2_menu_social_row(shown, &count, "clan_recruit", h2_menu_words("Recruit Player"),
					h2_menu_words("Type their Delta handle. They get a message."));
			}
			h2_menu_social_row(shown, &count, "clan_leave", h2_menu_words("Leave Clan"),
				h2_menu_words(roster->rank == DELTA_CLANS_LEADER && roster->count <= 1 ?
				"You're the last one. The clan ends." : roster->rank == DELTA_CLANS_LEADER ?
				"Hand the clan to another member first." : "Leave the clan."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_clan_member)
	{
		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_clans.name);
		if (h2_menu_clans.invite > 0)
		{
			h2_menu_social_row(shown, &count, "clanact:accept", h2_menu_words("Join Clan"),
				h2_menu_words("Join them. You can be in one clan."));
			h2_menu_social_row(shown, &count, "clanact:decline", h2_menu_words("Decline"),
				h2_menu_words("Say no. They aren't told."));
		}
		else if (h2_menu_clans.their_rank == DELTA_CLANS_NO_RANK)
		{
			h2_menu_social_row(shown, &count, "clanact:unrecruit", h2_menu_words("Take Back Recruit"),
				h2_menu_words("They won't be able to join."));
		}
		else
		{
			int rank = roster->rank, theirs = h2_menu_clans.their_rank;

			if (delta_clans_can(rank, DELTA_CLANS_ACT_PROMOTE, theirs))
				h2_menu_social_row(shown, &count, "clanact:promote", h2_menu_words("Promote to Officer"),
					h2_menu_words("Officers recruit players and kick members."));
			if (delta_clans_can(rank, DELTA_CLANS_ACT_DEMOTE, theirs))
				h2_menu_social_row(shown, &count, "clanact:demote", h2_menu_words("Demote to Member"),
					h2_menu_words("Back to a member."));
			if (delta_clans_can(rank, DELTA_CLANS_ACT_TRANSFER, theirs))
				h2_menu_social_row(shown, &count, "clanact:transfer", h2_menu_words("Make Leader"),
					h2_menu_words("Hand them the clan. You become an officer."));
			if (delta_clans_can(rank, DELTA_CLANS_ACT_KICK, theirs))
				h2_menu_social_row(shown, &count, "clanact:kick", h2_menu_words("Kick From Clan"),
					h2_menu_words("Take them off the roster."));
			if (!count)
				h2_menu_social_row(shown, &count, "clan:", h2_menu_words(delta_clans_rank_name(theirs)),
					h2_menu_words("Nothing your rank can change."));
		}
	}
	else
		return FALSE;
	shown->item_count = count;
	return TRUE;
}

/* an act asked of Delta, its answer watched (h2_menu_clans_update) */
static void h2_menu_clans_act(int act, char const *who, char const *text)
{
	char line[H2_MENU_DESCRIPTION];
	int answer;

	if (h2_menu_clans.busy)
	{
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	answer = delta_clans_act(act, who, text, line, (int)sizeof(line));
	platform_log("h2 menu: clan: act %d on %s: %s%s%s", act, who && who[0] ? who : "-", delta_service_result_text(answer),
		line[0] ? ": " : "", line);
	if (answer != DELTA_SERVICE_WAITING)
	{
		h2_menu_error_open(line[0] ? line : "Can't do that right now.");
		return;
	}
	h2_menu_clans.busy = TRUE;
	h2_menu_clans.act = act;
	h2_menu_clans.since = system_milliseconds();
}

/* the virtual keyboard opened to type for CLAN */
static void h2_menu_clans_keyboard(int typing, char const *hint)
{
	struct key_stroke key;

	h2_menu_keyboard_open();
	h2_menu_keyboard.naming = TRUE;
	h2_menu_clans.typing = typing;
	/* (a tag in capitals, as tags are shown) */
	h2_menu_keyboard.capitals = typing == _h2_menu_clans_typing_tag;
	snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", hint);
	while (input_get_key(&key))
		;
}

/* (h2_menu_keyboard_type) the longest text CLAN's keyboard takes, 0 when
it isn't CLAN's */
static long h2_menu_clans_keyboard_most(void)
{
	if (!h2_menu_keyboard.naming)
		return 0;
	switch (h2_menu_clans.typing)
	{
	case _h2_menu_clans_typing_name:
		return 32;
	case _h2_menu_clans_typing_tag:
		return 8;
	case _h2_menu_clans_typing_recruit:
		return DELTA_CLANS_HANDLE_SIZE - 1;
	default:
		return 0;
	}
}

/* (the keyboard's words under it) CLAN's, NULL when it isn't CLAN's */
static char const *h2_menu_clans_keyboard_hint(void)
{
	if (!h2_menu_keyboard.naming)
		return NULL;
	switch (h2_menu_clans.typing)
	{
	case _h2_menu_clans_typing_name:
		return "Type your clan's name, then DONE";
	case _h2_menu_clans_typing_tag:
		return "Type its tag, 2 to 8 letters, then DONE";
	case _h2_menu_clans_typing_recruit:
		return "Type their Delta handle, then DONE";
	default:
		return NULL;
	}
}

/* (h2_menu_keyboard_done) DONE on CLAN's keyboard: TRUE when it was
CLAN's */
static boolean h2_menu_clans_keyboard_done(void)
{
	char text[sizeof(h2_menu_keyboard.code)];
	size_t length;
	int typing = h2_menu_keyboard.naming ? h2_menu_clans.typing : _h2_menu_clans_typing_none;

	if (typing == _h2_menu_clans_typing_none)
		return FALSE;
	length = strlen(h2_menu_keyboard.code);
	while (length > 0 && h2_menu_keyboard.code[length - 1] == ' ')
		h2_menu_keyboard.code[--length] = 0;
	snprintf(text, sizeof(text), "%s", h2_menu_keyboard.code[0] == '@' ? h2_menu_keyboard.code + 1 : h2_menu_keyboard.code);
	for (length = 0; text[length]; length++)
	{
		if (typing == _h2_menu_clans_typing_recruit)
			text[length] = (char)tolower((unsigned char)text[length]);
		else if (typing == _h2_menu_clans_typing_tag)
			text[length] = (char)toupper((unsigned char)text[length]);
	}
	if ((typing == _h2_menu_clans_typing_name && !social_clan_name_valid(text)) ||
		(typing == _h2_menu_clans_typing_tag && !social_clan_tag_valid(text)) ||
		(typing == _h2_menu_clans_typing_recruit && !text[0]))
	{
		snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", typing == _h2_menu_clans_typing_name ?
			"Names are 2 to 32 letters, digits and spaces" : typing == _h2_menu_clans_typing_tag ?
			"Tags are 2 to 8 letters and digits" : "Enter a handle");
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	h2_menu_keyboard_typing(FALSE);
	h2_menu_clans.typing = _h2_menu_clans_typing_none;
	if (typing == _h2_menu_clans_typing_name)
	{
		/* (then its tag, on the keyboard again) */
		snprintf(h2_menu_clans.new_name, sizeof(h2_menu_clans.new_name), "%s", text);
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_back();
		h2_menu_clans_keyboard(_h2_menu_clans_typing_tag, "Type its tag, 2 to 8 letters, then DONE");
		platform_log("h2 menu: clan: named %s, its tag next", text);
		return TRUE;
	}
	h2_menu_back();
	if (typing == _h2_menu_clans_typing_tag)
	{
		platform_log("h2 menu: clan: creating %s [%s]", h2_menu_clans.new_name, text);
		h2_menu_clans_act(DELTA_CLANS_ACT_CREATE, text, h2_menu_clans.new_name);
	}
	else
	{
		platform_log("h2 menu: clan: recruiting %s", text);
		h2_menu_clans_act(DELTA_CLANS_ACT_RECRUIT, text, "");
	}
	return TRUE;
}

/* (h2_menu_social_choose) a row of CLAN or of a member's options chosen:
TRUE when it was one */
static boolean h2_menu_clans_choose(char const *id)
{
	struct delta_clans_roster const *roster = &h2_menu_clans.roster;
	int k;

	if (h2_menu_dialog == _h2_menu_dialog_clan)
	{
		if (!strcmp(id, "clan_create"))
		{
			h2_menu_clans_keyboard(_h2_menu_clans_typing_name, "Type your clan's name, then DONE");
			return TRUE;
		}
		if (!strcmp(id, "clan_recruit"))
		{
			h2_menu_clans_keyboard(_h2_menu_clans_typing_recruit, "Type their Delta handle, then DONE");
			return TRUE;
		}
		if (!strcmp(id, "clan_leave"))
		{
			h2_menu_clans_act(DELTA_CLANS_ACT_LEAVE, "", "");
			return TRUE;
		}
		h2_menu_clans.invite = 0;
		h2_menu_clans.their_rank = DELTA_CLANS_NO_RANK;
		if (!strncmp(id, "clanjoin:", 9))
		{
			for (k = 0; k < roster->invite_count; k++)
			{
				if (roster->invites[k].id != atoi(id + 9))
					continue;
				h2_menu_clans.invite = roster->invites[k].id;
				snprintf(h2_menu_clans.name, sizeof(h2_menu_clans.name), "[%s] %s", roster->invites[k].tag,
					roster->invites[k].name);
				h2_menu_social_switch(_h2_menu_dialog_clan_member);
				return TRUE;
			}
		}
		else if (!strncmp(id, "clanm:", 6))
		{
			for (k = 0; k < roster->member_count; k++)
			{
				if (strcmp(roster->members[k].handle, id + 6))
					continue;
				/* (the player's own row: nothing to change) */
				if (roster->members[k].you)
					break;
				snprintf(h2_menu_clans.handle, sizeof(h2_menu_clans.handle), "%s", roster->members[k].handle);
				snprintf(h2_menu_clans.name, sizeof(h2_menu_clans.name), "%s", roster->members[k].name);
				h2_menu_clans.their_rank = roster->members[k].rank;
				platform_log("h2 menu: clan: %s's options (%s)", h2_menu_clans.handle, delta_clans_rank_name(h2_menu_clans.their_rank));
				h2_menu_social_switch(_h2_menu_dialog_clan_member);
				return TRUE;
			}
		}
		else if (!strncmp(id, "clanr:", 6) && delta_clans_can(roster->rank, DELTA_CLANS_ACT_UNRECRUIT, 0))
		{
			snprintf(h2_menu_clans.handle, sizeof(h2_menu_clans.handle), "%s", id + 6);
			snprintf(h2_menu_clans.name, sizeof(h2_menu_clans.name), "%s", id + 6);
			h2_menu_social_switch(_h2_menu_dialog_clan_member);
			return TRUE;
		}
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_clan_member)
	{
		static struct
		{
			char const *id;
			int act;
		} const acts[] =
		{
			{ "clanact:promote", DELTA_CLANS_ACT_PROMOTE }, { "clanact:demote", DELTA_CLANS_ACT_DEMOTE },
			{ "clanact:transfer", DELTA_CLANS_ACT_TRANSFER }, { "clanact:kick", DELTA_CLANS_ACT_KICK },
			{ "clanact:unrecruit", DELTA_CLANS_ACT_UNRECRUIT },
		};
		char clan[16];

		if (!strcmp(id, "clanact:accept") || !strcmp(id, "clanact:decline"))
		{
			snprintf(clan, sizeof(clan), "%d", h2_menu_clans.invite);
			h2_menu_clans_act(id[8] == 'a' ? DELTA_CLANS_ACT_ACCEPT : DELTA_CLANS_ACT_DECLINE, clan, "");
			return TRUE;
		}
		for (k = 0; k < (int)NUMBEROF(acts); k++)
		{
			if (!strcmp(id, acts[k].id))
			{
				h2_menu_clans_act(acts[k].act, h2_menu_clans.handle, "");
				return TRUE;
			}
		}
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	return FALSE;
}

/* (each frame) the act's answer: CLAN again with the change, or the site's
words why not */
static void h2_menu_clans_update(void)
{
	char line[H2_MENU_DESCRIPTION];
	int answer;

	if (!h2_menu_clans.busy)
		return;
	answer = delta_clans_act_answer(line, (int)sizeof(line));
	if (answer == DELTA_SERVICE_WAITING && system_milliseconds() - h2_menu_clans.since < H2_MENU_SOCIAL_WAIT)
		return;
	h2_menu_clans.busy = FALSE;
	platform_log("h2 menu: clan: act %d: %s%s%s", h2_menu_clans.act, delta_service_result_text(answer), line[0] ? ": " : "",
		line);
	h2_menu_clans.said[0] = 0;
	if (answer != DELTA_SERVICE_OK)
	{
		h2_menu_error_open(answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
		return;
	}
	h2_menu_sound(_h2_menu_sound_forward);
	h2_menu_clans_read();
	if (h2_menu_screen() == H2_MENU_SCREEN_CAMPAIGN_OPTIONS &&
		(h2_menu_dialog == _h2_menu_dialog_clan || h2_menu_dialog == _h2_menu_dialog_clan_member))
	{
		h2_menu_social_switch(_h2_menu_dialog_clan);
	}
}

/* (h2_menu_update, before B's own) B on a member's options: back to CLAN.
TRUE when taken */
static boolean h2_menu_clans_back(short screen, unsigned long now)
{
	if (screen != H2_MENU_SCREEN_CAMPAIGN_OPTIONS || h2_menu_dialog != _h2_menu_dialog_clan_member ||
		!h2_menu_pressed(_h2_menu_back, now))
		return FALSE;
	h2_menu_sound(_h2_menu_sound_back);
	h2_menu_social_switch(_h2_menu_dialog_clan);
	return TRUE;
}

/* (the pregame lobby) a player's name with their clan tag before it, as
they show it ("[BGB] Tucker"): their public card's tag, by their Delta
profile (profile_names.c's). FALSE - the name left as it is - for a player
with no tag shown */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
boolean profile_names_player(long player_index, wchar_t *name, long size);
#endif

static boolean h2_menu_clans_lobby_name(long player_index, char *name, size_t size)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	static char said[16][32];
	wchar_t shown[32];
	char text[32];
	boolean found;
	size_t k;

	if (size < 8)
		return FALSE;
	found = profile_names_player(player_index, shown, (long)NUMBEROF(shown));
	for (k = 0; found && k < sizeof(text) - 1 && shown[k]; k++)
		text[k] = shown[k] < 0x80 ? (char)shown[k] : '?';
	text[found ? k : 0] = 0;
	/* (told once as it changes: who a row shows as) */
	if (player_index >= 0 && player_index < (long)NUMBEROF(said) && strcmp(said[player_index], found ? text : "-"))
	{
		snprintf(said[player_index], sizeof(said[0]), "%s", found ? text : "-");
		platform_log("h2 lobby: row %ld: %s", player_index, found ? text : "by its game name");
	}
	if (!found || text[0] != '[')
		return FALSE;
	snprintf(name, size, "%s", text);
	return TRUE;
#else
	(void)player_index;
	(void)name;
	(void)size;
	return FALSE;
#endif
}
