/*
H2_MATCH.C

(Halo 2 mode) XBOX LIVE's Quick Match and OptiMatch on Delta matchmaking
(h2_match.h), in CAMPAIGN OPTIONS' look, as FRIENDS and PARTY are.

Halo 2's own (its Xbox Live menu's first two rows): Quick Match searches
the playlist last played at once; OptiMatch lists the playlists and
searches the one picked, each with the player's level in it. The squad's
leader searches for the whole squad; the matchmaking screen shows its
stage (searching, then the game) and B leaves matchmaking. Here:

- A playlist's row says this copy's level in it (Level 12), when the
  ratings service has one (levels: h2_level_rules.h).
- A playlist with a required level above the profile's access level (its
  Delta plate grant's Bungie.net level, 1 without one) is not listed
  unless it is always listed, as Halo 2 hid them; the site refuses a party
  with a member under it (A party member can't play this playlist).
- The beta's XBOX LIVE (AVAILABLE GAMES) has a QUICK MATCH row for the
  same dialog, before FRIENDS, on a site with Halo 2 matchmaking.
- The playlists are the site's Halo 2 ones (/v1/match?title=halo2: each
  title its own list, browser.c), with how many search each and why one
  can't be searched (Party too big; Missing maps - another set of Halo 2's
  files than the playlist's servers play - is not listed at all).
- A on one searches it through the Guide's one search (guide_match_*), so
  PARTY in the Guide shows the same search. Quick Match searches the one
  searched last this run, or lists them when there is none yet.
- While it searches: the playlist, the time and the players searching
  (Looking for a server once the players are found), and CANCEL SEARCH
  for the leader; B cancels too. A member sees the leader's search.
- The game found: its map and game type; the Guide joins it with the
  match's ticket (guide.c's match_join, through Halo 2's own invite join),
  and Halo 2's menu takes the game as its own.
- The site's refusals are its words: Party too big, Missing maps, Only the
  party leader can search, Your party is in another game.
- One profile on two machines: while the other machine searches or plays
  (the site's seat), ANOTHER MACHINE says so in place of the playlists; a
  search refused for it says You're playing on another machine. Neither
  machine is signed out (Halo 2 signed out the older sign-in).
- Two ways there is nothing to search, told apart: the site isn't
  answering (MATCHMAKING IS DOWN), or it answers with no playlist for
  this copy's set of files (NO PLAYLISTS, naming the set). Quick Match
  and OptiMatch open ONLINE GAMES for both (h2_menu.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "../guide.h"
#include "h2_match.h"
#include "h2_level_rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (halo2_files.c: "mcc" or "xbox", NULL for none) */
const char *halo2_files_set(void);

#ifndef HALO_GUIDE

/* (a build with no Guide - the dedicated server, the consoles -: no search,
so the menu does as it did without matchmaking) */
int h2_match_open(int quick)
{
	(void)quick;
	return 0;
}

void h2_match_fill(struct h2_menu_file_screen *shown)
{
	shown->item_count = 0;
}

int h2_match_choose(char const *id)
{
	(void)id;
	return 0;
}

int h2_match_back(void)
{
	return 0;
}

int h2_match_available(void)
{
	return 0;
}

char const *h2_match_line(void)
{
	return "";
}

#else

void platform_log(char const *format, ...);
/* (delta_peer.h's: a local player's checked plate in a title, -1 none) */
int delta_peer_game_local_plate(int local_player, int title);

static struct
{
	/* Quick Match's (1) or OptiMatch's (0) dialog */
	boolean quick;
	/* the playlist last searched this run (Quick Match's) */
	char last[40];
	/* the state last logged */
	short said;
} h2_match = { FALSE, "", -1 };

/* a playlist's size and party limit, as Halo 3's lobby says them (h3_match.c's
h3_match_playlist) but with commas: Halo 2's font has no middle dot. "4 vs
4, parties up to 4", "Free for all, 2-8 players"; "" when the site said none */
static void h2_match_playlist_size(short index, char *line, size_t size)
{
	int teams = 0, minimum = 0, maximum = 0, party = 0;
	size_t used;

	line[0] = 0;
	if (!guide_match_playlist_size(index, &teams, &minimum, &maximum, &party) || maximum <= 0)
		return;
	if (teams >= 2 && maximum >= teams)
		snprintf(line, size, teams == 2 ? "%d vs %d" : "%d teams of %d", teams == 2 ? maximum / 2 : teams, maximum / teams);
	else if (minimum > 0 && maximum > minimum)
		snprintf(line, size, "Free for all, %d-%d players", minimum, maximum);
	else
		snprintf(line, size, "Free for all");
	used = strlen(line);
	if (party > 1 && used < size)
		snprintf(line + used, size - used, ", parties up to %d", party);
}

/* Halo 2's names of its maps and game types, as the site sends their ids */
static char const *h2_match_name(char const *id)
{
	static char const *const names[][2] =
	{
		{ "lockout", "Lockout" }, { "midship", "Midship" }, { "ascension", "Ascension" },
		{ "beavercreek", "Beaver Creek" }, { "warlock", "Warlock" }, { "gemini", "Gemini" }, { "turf", "Turf" },
		{ "cyclotron", "Ivory Tower" }, { "elongation", "Elongation" }, { "coagulation", "Coagulation" },
		{ "zanzibar", "Zanzibar" }, { "headlong", "Headlong" }, { "burial_mounds", "Burial Mounds" },
		{ "foundation", "Foundation" }, { "colossus", "Colossus" }, { "waterworks", "Waterworks" },
		{ "containment", "Containment" }, { "deltatap", "Sanctuary" }, { "dune", "Relic" },
		{ "triplicate", "Terminal" }, { "needle", "Uplift" }, { "street_sweeper", "District" },
		{ "backwash", "Backwash" }, { "derelict", "Desolation" }, { "highplains", "Tombstone" },
		{ "slayer", "Slayer" }, { "team_slayer", "Team Slayer" }, { "ctf", "Capture the Flag" },
		{ "king", "King of the Hill" }, { "oddball", "Oddball" }, { "assault", "Assault" },
		{ "juggernaut", "Juggernaut" }, { "territories", "Territories" },
	};
	short k;

	for (k = 0; k < (short)NUMBEROF(names); k++)
	{
		if (!strcmp(names[k][0], id))
			return names[k][1];
	}
	return id;
}

static long h2_match_row(struct h2_menu_file_screen *shown, long count, char const *words, char const *id,
	char const *line)
{
	if (count >= H2_MENU_MAXIMUM_ITEMS)
		return count;
	snprintf(shown->items[count], sizeof(shown->items[0]), "%s", words);
	snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", id);
	snprintf(shown->descriptions[count], sizeof(shown->descriptions[0]), "%s", line);
	return count + 1;
}

/* the playlists' index of the one of that ID, or NONE */
static short h2_match_find(char const *id)
{
	return guide_match_playlist_find(id);
}

/* whether there is a playlist to search, or to see searched: the site
answers, with a playlist for these files */
static boolean h2_match_any(short access)
{
	return access != _guide_match_not_answering && access != _guide_match_no_playlists;
}

/* the profile's access level, Halo 2's Bungie.net level (0 to 7): its
Delta plate grant's, else 1, the plain one everyone had */
static int h2_match_access_level(void)
{
	int plate = delta_peer_game_local_plate(0, 2);

	return plate >= 0 ? plate : 1;
}

/* whether a playlist is listed to this profile: Halo 2 hid a playlist
above the player's access level unless it was always listed
(settings_and_options_screens.cpp, c_playlist_saved_game_file_list::fill) */
static boolean h2_match_listed(short index)
{
	int level = 0, required = 0;
	boolean always = FALSE;

	if (!guide_match_playlist_levels(index, &level, &required, &always))
		return FALSE;
	/* (no level needed: listed, the plate's grant not checked each frame) */
	if (always || required <= 0)
		return TRUE;
	return h2_playlist_listed(required, always, h2_match_access_level()) != 0;
}

/* these files' set as players read it ("Xbox", "MCC") */
static char const *h2_match_files_name(void)
{
	char const *set = halo2_files_set();

	return set && !strcmp(set, "mcc") ? "MCC" : set && !strcmp(set, "xbox") ? "Xbox" : "Halo 2";
}

static boolean h2_match_search(short index, char const *id)
{
	if (!guide_match_search(index))
	{
		platform_log("h2 match: %s not searched (%s)", id, guide_match_message()[0] ? guide_match_message() : "refused");
		return FALSE;
	}
	snprintf(h2_match.last, sizeof(h2_match.last), "%s", id);
	platform_log("h2 match: searching %s", id);
	return TRUE;
}

int h2_match_open(int quick)
{
	short access = guide_match_access(), index;

	guide_match_refresh();
	if (!h2_match_any(access))
	{
		platform_log("h2 match: no Halo 2 playlist to search (%s)", access == _guide_match_no_playlists ?
			"none for these files" : "the site's matchmaking isn't answering");
		return 0;
	}
	h2_match.quick = quick != 0;
	h2_match.said = -1;
	/* (Quick Match: the playlist last searched, at once) */
	if (quick && access == _guide_match_open && h2_match.last[0] && (index = h2_match_find(h2_match.last)) != NONE &&
		h2_match_listed(index))
		h2_match_search(index, h2_match.last);
	platform_log("h2 match: %s", quick ? "quick match" : "optimatch");
	return 1;
}

int h2_match_available(void)
{
	return guide_match_access() != _guide_match_not_answering;
}

char const *h2_match_line(void)
{
	static char line[H2_MENU_DESCRIPTION];
	short access = guide_match_access();

	if (access == _guide_match_busy)
		return "Searching. Open it to see the search.";
	if (access == _guide_match_no_playlists)
	{
		snprintf(line, sizeof(line), "No Halo 2 playlists for your %s files yet.", h2_match_files_name());
		return line;
	}
	return "Pick a playlist, and play a game on our servers.";
}

void h2_match_fill(struct h2_menu_file_screen *shown)
{
	char lines[GUIDE_MATCH_MAXIMUM_LINES][GUIDE_MATCH_LINE_SIZE], line[H2_MENU_DESCRIPTION];
	char map[48], game_type[48], name[48], value[48], id[96];
	short access = guide_match_access(), k, count_lines;
	boolean joined;
	long count = 0;

	snprintf(shown->header, sizeof(shown->header), "%s", h2_match.quick ? "QUICK MATCH" : "OPTIMATCH");
	if (guide_match_found(map, sizeof(map), game_type, sizeof(game_type), &joined))
	{
		snprintf(line, sizeof(line), "%s on %s%s. %s", h2_match_name(game_type), h2_match_name(map),
			guide_match_battle_rifles() ? ", BR starts" : "", joined ? "Joined." : "Joining the game...");
		count = h2_match_row(shown, count, "MATCH FOUND", "mfound", line);
		if (h2_match.said != 2)
			platform_log("h2 match: found %s on %s", game_type, map), h2_match.said = 2;
	}
	else if (access == _guide_match_busy)
	{
		count_lines = guide_match_status(lines, GUIDE_MATCH_MAXIMUM_LINES);
		line[0] = 0;
		/* (the lines after the heading, one after another) */
		for (k = 1; k < count_lines; k++)
		{
			size_t used = strlen(line);

			snprintf(line + used, sizeof(line) - used, "%s%s", used ? ". " : "", lines[k]);
		}
		/* (the Guide's middle dot, which Halo 2's font hasn't: a comma) */
		{
			char *dot;

			while ((dot = strstr(line, " \xC2\xB7 ")) != NULL)
				memmove(dot, dot + 2, strlen(dot + 2) + 1), dot[0] = ',', dot[1] = ' ';
		}
		count = h2_match_row(shown, count, "SEARCHING...", "msearching", line);
		if (guide_match_can_cancel())
			count = h2_match_row(shown, count, "CANCEL SEARCH", "mcancel", "Leave matchmaking.");
		if (h2_match.said != 1)
			platform_log("h2 match: searching shown"), h2_match.said = 1;
	}
	else if (access == _guide_match_leader_searches)
	{
		count = h2_match_row(shown, count, "PARTY LEADER SEARCHES", "mnone",
			"Your party leader picks the playlist. You go with the party.");
	}
	else if (access == _guide_match_open && guide_match_elsewhere())
	{
		/* (one profile on two machines: the other one is searching or in
		a game; this one stays signed in, as Halo 2's would not) */
		count = h2_match_row(shown, count, "ANOTHER MACHINE", "mnone",
			"You're playing on another machine. Search here when you're done there.");
		if (h2_match.said != 3)
			platform_log("h2 match: the profile is busy on another machine"), h2_match.said = 3;
	}
	else if (access == _guide_match_open)
	{
		/* (No game found, the last search's end) */
		count_lines = guide_match_status(lines, 1);
		for (k = 0; k < guide_match_playlist_count(); k++)
		{
			char words[H2_MENU_WORDS], shape[64];
			size_t n;

			/* (a playlist above this profile's access level: not listed) */
			if (!h2_match_listed(k))
				continue;
			guide_match_playlist(k, name, sizeof(name), value, sizeof(value));
			snprintf(words, sizeof(words), "%s", name);
			for (n = 0; words[n]; n++)
				words[n] = (char)((words[n] >= 'a' && words[n] <= 'z') ? words[n] - 32 : words[n]);
			snprintf(id, sizeof(id), "mplaylist:%d", (int)k);
			/* (how it's played and the biggest party it takes, then how many search it, or why it can't be searched) */
			h2_match_playlist_size(k, shape, sizeof(shape));
			/* (this copy's level in it first, when the site says one:
			Halo 2's 1 to 50) */
			{
				int level = 0, required = 0;
				boolean always = FALSE;
				char level_text[16] = "";

				if (guide_match_playlist_levels(k, &level, &required, &always) && level > 0)
					snprintf(level_text, sizeof(level_text), "Level %d. ", level);
				snprintf(line, sizeof(line), "%s%s%s%s%s", level_text, shape, shape[0] ? ". " : "", value,
					count_lines > 0 && k == 0 ? ". No game found last time: try again." : "");
			}
			count = h2_match_row(shown, count, words, id, line);
		}
		if (!count)
			count = h2_match_row(shown, count, "NO PLAYLISTS", "mnone", "No Halo 2 playlists are on now.");
	}
	else if (access == _guide_match_no_playlists)
	{
		snprintf(line, sizeof(line), "No Halo 2 playlists for your %s files yet. Try a custom game.", h2_match_files_name());
		count = h2_match_row(shown, count, "NO PLAYLISTS", "mnone", line);
	}
	else
		count = h2_match_row(shown, count, "MATCHMAKING IS DOWN", "mnone", "Try a custom game.");
	/* (an action out, or the site's refusal for a few seconds) */
	if (guide_match_message()[0] && count > 0)
	{
		size_t used = strlen(shown->descriptions[0]);

		snprintf(shown->descriptions[0] + used, sizeof(shown->descriptions[0]) - used, "%s%s",
			used ? " " : "", guide_match_message());
	}
	shown->item_count = count;
}

int h2_match_choose(char const *id)
{
	if (!strncmp(id, "mplaylist:", 10))
	{
		short index = (short)atoi(id + 10);
		char name[48] = "", value[48] = "";

		if (!h2_match_listed(index) || !guide_match_playlist(index, name, sizeof(name), value, sizeof(value)))
		{
			platform_log("h2 match: %s can't be searched (%s)", name, value);
			return 0;
		}
		{
			char playlist[40];

			guide_match_playlist_id(index, playlist, sizeof(playlist));
			return h2_match_search(index, playlist);
		}
	}
	if (!strcmp(id, "mcancel"))
	{
		platform_log("h2 match: search cancelled");
		return guide_match_cancel();
	}
	return 0;
}

int h2_match_back(void)
{
	if (!guide_match_can_cancel())
		return 0;
	platform_log("h2 match: B: search cancelled");
	return guide_match_cancel();
}

#endif
