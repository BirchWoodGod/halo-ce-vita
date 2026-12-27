/*
H3_MENU_SOCIAL.INC

(h3_menu.c) Friends and the player card in the Xbox 360's front end, on
Delta (h3_social.h): what the original's Y showed - the console's friends
list - is the friends list in Halo 3's selection screen (pregame_selection:
a friend a row, where they are beside it, their status under the list),
and a player's card is Halo 3's player select screen (player_select: their
name, where they are, its list of actions in the files' own words where
they have them).

Y opens the list on the main menu, the lobbies and the searching screen,
as the original's Y did there. A on a row opens that player's card, A on
an action does it. A line an action comes back with (a refusal, a service
that's coming, a request sent) is said in Halo 3's dialog, titled for it.

The list's first row is the player's clan (Delta's: Halo 3 had none). A on
it opens the clan's screen, the selection screen again: the roster with
each member's rank, the players it recruited, or the clans that recruited
the player; A on a row, that one's card.

Included by h3_menu.c after h3_menu_net.inc.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "h3_social.h"

static struct
{
	struct h3_social_row rows[H3_SOCIAL_ROWS];
	int count;
	struct h3_social_row clan_rows[H3_SOCIAL_ROWS];
	int clan_count;
	short actions[H3_SOCIAL_ACTIONS];
	int action_count;
	/* the dialog's line (a result), its title; the dialog leaving with it (its transition out still says it) */
	boolean said_on, said_leaving;
	char said_title[32];
	char said[H3_SOCIAL_LINE];
} h3s;

/* whether the dialog says a friends action's line: up, or on its way out */
static boolean h3s_said_shown(void)
{
	return h3s.said_on || (h3s.said_leaving && h3m.leaving == _h3m_screen_dialog);
}

/* an action's words as the files have them, where one of their strings is exactly those words */
static void h3s_words(char const *words, wchar_t *out, long size)
{
	long i;

	for (i = 0; h3m.strings && i < h3m.string_count; i++)
	{
		if (!_stricmp(h3m.string_data + h3m.strings[i].offset, words))
		{
			wide_from_utf8(out, size, h3m.string_data + h3m.strings[i].offset);
			return;
		}
	}
	wide_from_utf8(out, size, words);
}

/* (each frame the friends list or a card is up) the list and the card's actions read */
static void h3s_read(void)
{
	h3s.count = h3_social_rows(h3s.rows, H3_SOCIAL_ROWS);
	h3s.clan_count = h3_social_clan_rows(h3s.clan_rows, H3_SOCIAL_ROWS);
	h3s.action_count = h3_social_actions(h3s.actions, H3_SOCIAL_ACTIONS);
}

static short h3s_row_count(short screen)
{
	return (short)(screen == _h3m_screen_friends ? h3s.count : screen == _h3m_screen_clan ? h3s.clan_count : h3s.action_count);
}

static void h3s_row_text(short screen, short row, wchar_t *out, long size)
{
	out[0] = 0;
	if (screen == _h3m_screen_friends && row >= 0 && row < h3s.count)
		wide_from_utf8(out, size, h3s.rows[row].name);
	else if (screen == _h3m_screen_clan && row >= 0 && row < h3s.clan_count)
		wide_from_utf8(out, size, h3s.clan_rows[row].name);
	else if (screen == _h3m_screen_player && row >= 0 && row < h3s.action_count)
		h3s_words(h3_social_action_name(h3s.actions[row]), out, size);
}

/* the second column for a row: where they are (a friend), their rank (a member) */
static void h3s_column(short screen, short row, wchar_t *out, long size)
{
	struct h3_social_row const *rows = screen == _h3m_screen_clan ? h3s.clan_rows : h3s.rows;
	int count = screen == _h3m_screen_clan ? h3s.clan_count : h3s.count;

	out[0] = 0;
	if (row >= 0 && row < count)
		wide_from_utf8(out, size, rows[row].column);
}

/* a text of the two screens: FALSE when the screen doesn't draw it */
static boolean h3s_text(short which, struct h3m_text const *t, short focus, wchar_t *out, long size)
{
	char made[H3_SOCIAL_LINE + 96], name[H3_SOCIAL_NAME], status[96];

	out[0] = 0;
	if (which == _h3m_screen_clan)
	{
		if (!strcmp(t->name, "title"))
		{
			h3_social_clan_title(made, (int)sizeof(made));
			wide_from_utf8(out, size, made);
			return TRUE;
		}
		if (!strcmp(t->value_name, "description") && focus >= 0 && focus < h3s.clan_count)
		{
			h3_social_clan_line(&h3s.clan_rows[focus], made, (int)sizeof(made));
			wide_from_utf8(out, size, made);
			return TRUE;
		}
		return FALSE;
	}
	if (which == _h3m_screen_friends)
	{
		if (!strcmp(t->name, "title"))
		{
			wide_from_ascii(out, size, "FRIENDS");
			return TRUE;
		}
		if (!strcmp(t->value_name, "description") && focus >= 0 && focus < h3s.count)
		{
			h3_social_row_line(&h3s.rows[focus], made, (int)sizeof(made));
			wide_from_utf8(out, size, made);
			return TRUE;
		}
		return FALSE;
	}
	/* (the card: the player's name over the list, where they are under it; the focused action's line in the third
	column. Their rank, grade, emblem and service record are not Delta's yet: left empty) */
	h3_social_card(name, (int)sizeof(name), status, (int)sizeof(status));
	if (!strcmp(t->name, "title"))
	{
		h3s_words("Player Details", out, size);
		return TRUE;
	}
	if (!strcmp(t->name, "name"))
	{
		wide_from_utf8(out, size, name);
		return TRUE;
	}
	if (!strcmp(t->name, "service_tag"))
	{
		wide_from_utf8(out, size, status);
		return TRUE;
	}
	if (!strcmp(t->name, "campaign_completion") && focus >= 0 && focus < h3s.action_count)
	{
		wide_from_utf8(out, size, h3_social_action_line(h3s.actions[focus]));
		return TRUE;
	}
	return FALSE;
}

/* a text of the card it leaves out: the service record's block (its headings and columns, not Delta's yet) and Next
Player (one card at a time here) */
static boolean h3s_text_skipped(short which, struct h3m_text const *t)
{
	static char const *const skipped[] = { "next_player", "campaign", "xbox_live", "caption_column", "value_column",
		"ranked_matches", "total_xp", "player_rank", "player_grade" };
	short k;

	for (k = 0; which == _h3m_screen_player && k < (short)NUMBEROF(skipped); k++)
		if (!strcmp(t->name, skipped[k]))
			return TRUE;
	return FALSE;
}

/* a bitmap of the card it doesn't draw (the emblem, the rank, the campaign's difficulty: not Delta's yet) */
static boolean h3s_bitmap_skipped(short which, struct h3m_bitmap const *b)
{
	if (which == _h3m_screen_friends || which == _h3m_screen_clan)
		return !strcmp(b->name, "flavor_image");
	return which == _h3m_screen_player && (!strcmp(b->name, "emblem") || !strcmp(b->name, "base_color") ||
		!strcmp(b->name, "difficulty") || !strcmp(b->name, "experience") || strstr(b->name, "_underline") ||
		strstr(b->name, "_overline"));
}

/* the screen an overlay of these is drawn over: past FRIENDS and the clan's screen (the same selection screen, which
would read through), the lobby or the main menu under them */
static short h3s_under(short top)
{
	short under = (short)(top - 1);
	short screen = h3m.stack[top];

	if (screen != _h3m_screen_player && screen != _h3m_screen_clan)
		return under;
	while (under > 0 && (h3m.stack[under] == _h3m_screen_friends || h3m.stack[under] == _h3m_screen_clan))
		under--;
	return under;
}

/* Y: the friends list, where the original's Y showed the console's */
static boolean h3s_open_friends(short screen)
{
	if (screen != _h3m_screen_main && !H3M_IS_LOBBY(screen) && screen != _h3m_screen_searching)
		return FALSE;
	if (h3m.depth >= (short)NUMBEROF(h3m.stack) - 1)
		return FALSE;
	h3_social_screen(1);
	h3s_read();
	platform_log("h3 menu: friends (%d rows)", h3s.count);
	screen_open(_h3m_screen_friends, 0);
	return TRUE;
}

static boolean h3s_accept(short screen, short focus)
{
	if (screen == _h3m_screen_friends && focus >= 0 && focus < h3s.count && (h3s.rows[focus].flags & H3_SOCIAL_CLAN_ROW))
	{
		h3s_read();
		platform_log("h3 menu: clan (%d rows)", h3s.clan_count);
		screen_open(_h3m_screen_clan, 0);
		return TRUE;
	}
	if (screen == _h3m_screen_friends || screen == _h3m_screen_clan)
	{
		struct h3_social_row const *rows = screen == _h3m_screen_clan ? h3s.clan_rows : h3s.rows;
		int count = screen == _h3m_screen_clan ? h3s.clan_count : h3s.count;

		if (focus < 0 || focus >= count || !h3_social_card_open(&rows[focus]))
			return FALSE;
		h3s.action_count = h3_social_actions(h3s.actions, H3_SOCIAL_ACTIONS);
		screen_open(_h3m_screen_player, 0);
		return TRUE;
	}
	if (focus < 0 || focus >= h3s.action_count)
		return FALSE;
	h3_social_act(h3s.actions[focus]);
	return TRUE;
}

/* (each frame) the answers: a line said in the dialog, an action done closes the card */
static void h3s_update(short screen)
{
	char title[32], text[H3_SOCIAL_LINE];

	if (h3s.said_leaving && h3m.leaving != _h3m_screen_dialog)
		h3s.said_leaving = FALSE;
	if (screen == _h3m_screen_friends || screen == _h3m_screen_player || screen == _h3m_screen_clan)
		h3s_read();
	else if (screen != _h3m_screen_dialog)
		h3_social_screen(0);
	h3_social_update();
	if (h3_social_done() && screen == _h3m_screen_player)
	{
		screen_close();
		screen = h3m.stack[h3m.depth - 1];
	}
	if (!h3s.said_on && (screen == _h3m_screen_friends || screen == _h3m_screen_player || screen == _h3m_screen_clan) &&
		h3m.depth < (short)NUMBEROF(h3m.stack) && h3_social_said(title, (int)sizeof(title), text, (int)sizeof(text)))
	{
		snprintf(h3s.said_title, sizeof(h3s.said_title), "%s", title);
		snprintf(h3s.said, sizeof(h3s.said), "%s", text);
		h3s.said_on = TRUE;
		platform_log("h3 menu: dialog: %s: %s", title, text);
		screen_open(_h3m_screen_dialog, 0);
	}
}
