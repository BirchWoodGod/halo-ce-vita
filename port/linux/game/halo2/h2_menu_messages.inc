/*
H2_MENU_MESSAGES.INC

Halo 2's message list on its XBOX LIVE screen, backed by Delta's messages
(delta_inbox.h): friend requests, game invites, party invites and clan
recruits, newest first, the unread ones marked, the count on the screen's
MESSAGES row. A message opened is read (on Delta, so every copy agrees);
its options answer it: accept or decline (a decline is never told to its
sender), block its sender, and an accepted game invite joins the game as
any invite does.

As Halo 2 has it (the XBOX LIVE screen's message list, the game's
XOnlineMessage* calls - delta_services/adapters/halo2_core_stubs.c - read
as a behavior map: a list of messages by kind and sender, each with its
details and a read flag, and a selected message's answers), in this
engine's dialog: the shared choice dialog (CAMPAIGN OPTIONS) the friends
list and a player's options use. Text only: no voice mail. The original's
send screen offers Record Voice only to a player who may use voice
(xbox_live_message_send_screen.cpp's list); no row here records or plays
one.

Included by h2_menu.c, after the friends list's dialogs (h2_menu_social_*):
it uses their statics, and keeps the messages in their own file.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../src/delta_services/delta_inbox.h"

enum
{
	H2_MENU_MESSAGES_MOST = 24,
};

/* the list as last made (row k's message: rows[k]) and the one opened */
static struct
{
	struct delta_inbox_message rows[H2_MENU_MESSAGES_MOST];
	int count;
	struct delta_inbox_message open;
	/* the unread count the XBOX LIVE row last said */
	int said;
	/* an answer chosen while the read mark was out: sent after it */
	int queued;
} h2_menu_messages = { .said = -100 };

/* a message's row ID: "msg:<kind>:<sender>" (the path's tests name it
so), the same as long as it is the same message */
static void h2_menu_messages_row_id(struct delta_inbox_message const *message, char *id, int size)
{
	static char const *const kinds[] = { "message", "friend_request", "game_invite", "party_invite", "clan_invite" };
	int kind = message->kind > 0 && message->kind < (int)NUMBEROF(kinds) ? message->kind : 0;

	snprintf(id, (size_t)size, "msg:%s:%s", kinds[kind], message->from);
}

/* (h2_menu_hide_unavailable's lists made) XBOX LIVE's MESSAGES row, after
CUSTOM GAME (its line: the unread count, h2_menu_messages_live_update) */
static void h2_menu_messages_live_addition(struct h2_menu_file_screen *screen)
{
	long at, k;

	if (screen->item_count <= 0 || screen->item_count >= H2_MENU_MAXIMUM_ITEMS)
		return;
	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], "ark_messages"))
			return;
	}
	for (at = 0; at < screen->item_count && strcmp(screen->item_ids[at], "custom_game"); at++)
		;
	at = at < screen->item_count ? at + 1 : screen->item_count;
	for (k = screen->item_count; k > at; k--)
	{
		memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
		memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
		memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
	}
	/* (in the case of the rows beside it: "Messages", or "MESSAGES" where
	they are capitals) */
	{
		char const *beside = screen->items[at > 0 ? at - 1 : 0];
		boolean capitals = beside[0] != 0;

		for (k = 0; beside[k]; k++)
		{
			if (beside[k] >= 'a' && beside[k] <= 'z')
				capitals = FALSE;
		}
		snprintf(screen->items[at], H2_MENU_WORDS, "%s", h2_menu_words(capitals ? N_("MESSAGES") : N_("Messages")));
	}
	snprintf(screen->item_ids[at], sizeof(screen->item_ids[0]), "%s", "ark_messages");
	snprintf(screen->descriptions[at], sizeof(screen->descriptions[0]), "%s",
		h2_menu_words(N_("Friend requests, game invites and recruits.")));
	screen->item_count++;
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

/* (XBOX LIVE, a few times a second) the MESSAGES row's line: how many are
new */
static void h2_menu_messages_live_update(struct h2_menu_file_screen *screen)
{
	int unread = delta_inbox_unread(TITLE_HALO2);
	long k;

	if (unread == h2_menu_messages.said)
		return;
	h2_menu_messages.said = unread;
	for (k = 0; k < screen->item_count; k++)
	{
		if (strcmp(screen->item_ids[k], "ark_messages"))
			continue;
		if (unread > 0)
			snprintf(screen->descriptions[k], sizeof(screen->descriptions[0]), unread == 1 ? "%d new message." :
				"%d new messages.", unread);
		else if (unread == DELTA_SERVICE_OFFLINE)
			snprintf(screen->descriptions[k], sizeof(screen->descriptions[0]), "%s",
				h2_menu_words(N_("Sign in to Delta to get messages.")));
		else
			snprintf(screen->descriptions[k], sizeof(screen->descriptions[0]), "%s",
				h2_menu_words(N_("Friend requests, game invites and recruits.")));
		platform_log("h2 menu: xbox live: messages: %d unread", unread);
	}
}

/* the message list opened (XBOX LIVE's MESSAGES) */
static void h2_menu_messages_open(void)
{
	h2_menu_social.over_lobby = FALSE;
	h2_menu_dialog = _h2_menu_dialog_messages;
	h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	platform_log("h2 menu: messages opened");
}

/* (h2_menu_social_fill) the list's or a message's rows: FALSE for another
dialog */
static boolean h2_menu_messages_fill(struct h2_menu_file_screen *shown)
{
	long count = 0;
	char id[96], line[H2_MENU_DESCRIPTION];
	int k;

	if (h2_menu_dialog == _h2_menu_dialog_messages)
	{
		int found = delta_inbox_messages(TITLE_HALO2, h2_menu_messages.rows, H2_MENU_MESSAGES_MOST), unread = 0;

		h2_menu_messages.count = found > 0 ? found : 0;
		for (k = 0; k < h2_menu_messages.count; k++)
			unread += h2_menu_messages.rows[k].unread != 0;
		if (unread)
			snprintf(shown->header, sizeof(shown->header), "%s (%d %s)", h2_menu_words("MESSAGES"), unread, h2_menu_words("NEW"));
		else
			snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("MESSAGES"));
		for (k = 0; k < h2_menu_messages.count; k++)
		{
			struct delta_inbox_message const *message = &h2_menu_messages.rows[k];

			h2_menu_messages_row_id(message, id, (int)sizeof(id));
			snprintf(line, sizeof(line), "%s%s: %s", message->unread ? "New " : "",
				h2_menu_words(delta_inbox_kind_name(message->kind)), message->text);
			h2_menu_social_row(shown, &count, id, message->name, line);
		}
		if (found <= 0)
		{
			h2_menu_social_row(shown, &count, "msg:", h2_menu_words(found == DELTA_SERVICE_WAITING ? "LOADING" :
				found == DELTA_SERVICE_OFFLINE ? "NOT SIGNED IN" : "NO MESSAGES"),
				h2_menu_words(found == DELTA_SERVICE_WAITING ? "Your messages are on their way." :
				found == DELTA_SERVICE_OFFLINE ? "Sign in to Delta to get messages." :
				"Friend requests, game invites and recruits show up here."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_message)
	{
		struct delta_inbox_message const *message = &h2_menu_messages.open;

		snprintf(shown->header, sizeof(shown->header), "%s", message->name);
		switch (message->kind)
		{
		case DELTA_INBOX_FRIEND_REQUEST:
			h2_menu_social_row(shown, &count, "msgact:accept", h2_menu_words("Accept Friend Request"),
				h2_menu_words("Add them to your friends list."));
			h2_menu_social_row(shown, &count, "msgact:decline", h2_menu_words("Decline Friend Request"),
				h2_menu_words("Say no. They aren't told."));
			break;
		case DELTA_INBOX_GAME_INVITE:
			h2_menu_social_row(shown, &count, "msgact:accept", h2_menu_words("Accept Game Invite"), message->text);
			h2_menu_social_row(shown, &count, "msgact:decline", h2_menu_words("Decline Game Invite"),
				h2_menu_words("Say no to this invite."));
			break;
		case DELTA_INBOX_PARTY_INVITE:
			h2_menu_social_row(shown, &count, "msgact:accept", h2_menu_words("Join Party"),
				h2_menu_words("Join their party and follow them into games."));
			h2_menu_social_row(shown, &count, "msgact:decline", h2_menu_words("Decline Party Invite"),
				h2_menu_words("Say no to this invite."));
			break;
		case DELTA_INBOX_CLAN_INVITE:
			h2_menu_social_row(shown, &count, "msgact:accept", h2_menu_words("Join Clan"), message->text);
			h2_menu_social_row(shown, &count, "msgact:decline", h2_menu_words("Decline Clan Invite"),
				h2_menu_words("Say no to this invite."));
			break;
		default:
			break;
		}
		h2_menu_social_row(shown, &count, "msgact:block", h2_menu_words("Block"),
			h2_menu_words("No more requests or invites from them."));
	}
	else
		return FALSE;
	shown->item_count = count;
	return TRUE;
}

/* (h2_menu_social_choose) a row of the list or of a message chosen: TRUE
when it was one */
static boolean h2_menu_messages_choose(char const *id)
{
	char row[96];
	int k;

	if (h2_menu_dialog == _h2_menu_dialog_messages)
	{
		for (k = 0; k < h2_menu_messages.count; k++)
		{
			h2_menu_messages_row_id(&h2_menu_messages.rows[k], row, (int)sizeof(row));
			if (strcmp(row, id))
				continue;
			h2_menu_messages.open = h2_menu_messages.rows[k];
			platform_log("h2 menu: messages: %s opened (%s)", row, h2_menu_messages.open.unread ? "unread" : "read");
			/* (opened: read, on Delta) */
			if (h2_menu_messages.open.unread)
				h2_menu_social_act(DELTA_SOCIAL_ACT_MESSAGE_READ, h2_menu_messages.open.id);
			h2_menu_social_switch(_h2_menu_dialog_message);
			return TRUE;
		}
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_message)
	{
		if (!strcmp(id, "msgact:block"))
		{
			snprintf(h2_menu_social.handle, sizeof(h2_menu_social.handle), "%s", h2_menu_messages.open.from);
			h2_menu_social_act(DELTA_SOCIAL_ACT_BLOCK, h2_menu_messages.open.from);
		}
		else if (!strcmp(id, "msgact:accept") || !strcmp(id, "msgact:decline"))
		{
			int act = id[7] == 'a' ? DELTA_SOCIAL_ACT_MESSAGE_ACCEPT : DELTA_SOCIAL_ACT_MESSAGE_DECLINE;

			h2_menu_social.invite_title = h2_menu_messages.open.title;
			/* (the read mark still out: the answer goes right after it) */
			if (h2_menu_social.busy && h2_menu_social.act == DELTA_SOCIAL_ACT_MESSAGE_READ)
				h2_menu_messages.queued = act;
			else
				h2_menu_social_act(act, h2_menu_messages.open.id);
		}
		else
			h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	return FALSE;
}

/* (h2_menu_social_act_update, its answer in) a message's action done:
TRUE when it was one. Reading is quiet; an answer goes back to the list,
an accepted game invite joins its game */
static boolean h2_menu_messages_act_done(int act, int answer, char const *link, char const *line)
{
	boolean messages = h2_menu_screen() == H2_MENU_SCREEN_CAMPAIGN_OPTIONS &&
		(h2_menu_dialog == _h2_menu_dialog_messages || h2_menu_dialog == _h2_menu_dialog_message);

	if (act == DELTA_SOCIAL_ACT_MESSAGE_READ)
	{
		if (h2_menu_messages.queued)
			h2_menu_social_act(h2_menu_messages.queued, h2_menu_messages.open.id);
		h2_menu_messages.queued = 0;
		return TRUE;
	}
	if (act != DELTA_SOCIAL_ACT_MESSAGE_ACCEPT && act != DELTA_SOCIAL_ACT_MESSAGE_DECLINE &&
		!(act == DELTA_SOCIAL_ACT_BLOCK && messages))
		return FALSE;
	if (answer != DELTA_SERVICE_OK)
	{
		h2_menu_error_open(answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
		return TRUE;
	}
	h2_menu_sound(_h2_menu_sound_forward);
	platform_log("h2 menu: messages: %s %s", h2_menu_messages.open.id, act == DELTA_SOCIAL_ACT_MESSAGE_ACCEPT ? "accepted" :
		act == DELTA_SOCIAL_ACT_MESSAGE_DECLINE ? "declined" : "sender blocked");
	if (act == DELTA_SOCIAL_ACT_MESSAGE_ACCEPT && h2_menu_messages.open.kind == DELTA_INBOX_GAME_INVITE && link[0])
	{
		h2_menu_social_join_link(link, h2_menu_messages.open.title ? h2_menu_messages.open.title : TITLE_HALO1);
		return TRUE;
	}
	if (messages)
		h2_menu_social_switch(_h2_menu_dialog_messages);
	return TRUE;
}

/* (h2_menu_update, before B's own) B on a message: back to the list.
TRUE when taken */
static boolean h2_menu_messages_back(short screen, unsigned long now)
{
	if (screen != H2_MENU_SCREEN_CAMPAIGN_OPTIONS || h2_menu_dialog != _h2_menu_dialog_message ||
		!h2_menu_pressed(_h2_menu_back, now))
		return FALSE;
	h2_menu_sound(_h2_menu_sound_back);
	h2_menu_social_switch(_h2_menu_dialog_messages);
	return TRUE;
}
