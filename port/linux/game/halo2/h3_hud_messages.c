/*
H3_HUD_MESSAGES.C

A Halo 3 multiplayer game's event lines: the game type's own messages -
the game's start, the lead gained, lost and tied, the time left, the flag
taken, dropped, returned and captured, the ball picked up, dropped and
reset, the game's end - told as the map's event lists have them
(h3_medals.c reads the lists: each entry's audience, words and announcer's
line), and every event line of the level - a kill's as well - drawn where
Halo 3 draws them, in Halo 3's font.

What is read here, from the player's own map (h3_cache.c; the lists'
layout as h3_medals.c has it): for each entry of the event lists the
audience it leaves out (a short at 8, an audience's number: the cause
player's is 0, so most entries leave him out; an entry is never left out
of its own audience) and its display context (a short at 0xC: self, friendly, enemy,
neutral), which picks the line's colour; and the teams' names, the string
list multiplayer\team_names in the teams' order, for "#cause_team" and
"#effect_team".

Who is told what: an event has a cause player or team and an effect player
or team. Each local player gets the line of the most particular audience
he is in - the cause player's, the effect player's, the cause team's, the
effect team's, everyone's - less the entries that leave his audience out
(picking up the ball tells the one who did nothing).
The names stand for "#cause_player", "#effect_player", "#cause_team" and
"#effect_team". The entry's sound goes to the announcer's queue once.

What raises them:
- the engine's own game types, through hooks where they show their lines
  (game_engine_ctf.c, game_engine_oddball.c): a capture, a return, a
  reset. A hooked line is Halo 3's alone: this engine's line and its
  announcer's are left out for it.
- each tick here (the host's and a joiner's alike, from what both have):
  the start of the game, the time left, the standings' lead, who carries
  the flag or the ball, the game over.

Where they are drawn: lines one below the other, the newest on top, left
justified above the motion tracker. A line arrives spread out to the right
and in its display context's flash colour, settles into place and into the
HUD's blue over six ticks, stays for a little over three seconds and fades
to nothing over 22 ticks, each line on its own time; a newer line pushes
the older ones down a line. The place, colours, step and times are as
measured; how many lines may show at once is this engine's (six).

HALO_H3_HUD_MESSAGES=0: none of it (the lines as before).
HALO_H3_HUD_MESSAGES_LOG=1: each event and line in the log.
*/

/* ---------- headers */

#include "cseries.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/object_definitions.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include "h3_cache.h"
#include "h3_campaign.h"
#include "h3_font.h"
#include "h3_hud_parts.h"
#include "h3_level.h"
#include "h3_medals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* ---------- constants */

enum
{
	H3HM_EVENTS = 384,
	H3HM_TEXT = 128,
	H3HM_LINES = 6,
	H3HM_LOCAL_PLAYERS = 4,
	H3HM_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3HM_TEAMS = 8,

	/* the event lists, in the multiplayer globals' order (h3_medals.c's) */
	H3HM_LIST_GENERAL = 0,
	H3HM_LIST_FLAVOR,
	H3HM_LIST_SLAYER,
	H3HM_LIST_CTF,
	H3HM_LIST_ODDBALL,

	H3HM_AUDIENCE_CAUSE_PLAYER = 0,
	H3HM_AUDIENCE_CAUSE_TEAM,
	H3HM_AUDIENCE_EFFECT_PLAYER,
	H3HM_AUDIENCE_EFFECT_TEAM,
	H3HM_AUDIENCE_ALL,
	H3HM_AUDIENCES,

	H3HM_CONTEXT_SELF = 0,
	H3HM_CONTEXT_FRIENDLY,
	H3HM_CONTEXT_ENEMY,
	H3HM_CONTEXT_NEUTRAL,
	H3HM_CONTEXTS,

	/* the general events told here (the list's own numbers: each entry's
	display string id names it) */
	H3HM_GENERAL_MINUTES_30_LEFT = 14,
	H3HM_GENERAL_MINUTES_15_LEFT = 15,
	H3HM_GENERAL_MINUTES_5_LEFT = 16,
	H3HM_GENERAL_MINUTE_1_LEFT = 17,
	H3HM_GENERAL_GAME_OVER = 19,
	H3HM_GENERAL_GAINED_LEAD = 26,
	H3HM_GENERAL_GAINED_TEAM_LEAD = 27,
	H3HM_GENERAL_LOST_LEAD = 28,
	H3HM_GENERAL_LOST_TEAM_LEAD = 29,
	H3HM_GENERAL_TIED_LEADER = 30,
	H3HM_GENERAL_TIED_TEAM_LEADER = 31,
	H3HM_GENERAL_SECONDS_30_LEFT = 33,
	H3HM_GENERAL_SECONDS_10_LEFT = 34,

	/* each game type's list starts with its game's start */
	H3HM_GAME_START = 0,

	/* (a flag taken from its stand, picked up where it was dropped) */
	H3HM_CTF_FLAG_GRABBED = 1,
	H3HM_CTF_FLAG_PICKED_UP = 2,
	H3HM_CTF_FLAG_DROPPED = 3,
	H3HM_CTF_FLAG_RECOVERED = 4,
	H3HM_CTF_FLAG_RESET = 5,
	H3HM_CTF_FLAG_CAPTURED = 6,

	H3HM_ODDBALL_BALL_SPAWNED = 1,
	H3HM_ODDBALL_BALL_PICKED_UP = 2,
	H3HM_ODDBALL_BALL_DROPPED = 3,
	H3HM_ODDBALL_BALL_RESET = 4,

	/* a line's life, in ticks, as measured on the game's start line: when
	the start is told; its arrival (drawn spread out and in its flash
	colour, settling into place and into the HUD's blue); the age its fade
	starts at, and the fade's length (straight down to nothing) */
	H3HM_START_TICK = 14,
	H3HM_ARRIVAL_TICKS = 6,
	H3HM_STEADY_TICKS = 97,
	H3HM_FADE_TICKS = 22,
	H3HM_BALL_TICK = 100,

	/* a player's standing among the scores */
	H3HM_STANDING_UNKNOWN = 0,
	H3HM_STANDING_BEHIND,
	H3HM_STANDING_TIED,
	H3HM_STANDING_AHEAD,

	/* Halo 3's fonts (h3_font.h's numbers): the body's, whose letters are
	nearest the measured lines' size, the full screen HUD's where it lacks
	a letter */
	H3HM_FONT = 1,
	H3HM_FONT_OTHER = 6,
};

/* where the newest line is, on a 1280 x 720 screen: its left edge, its
baseline (the measured line's capitals' tops are at 493, its descenders'
bottoms at 508), and the step down to an older line */
#define H3HM_LINE_LEFT 109.0f
#define H3HM_LINE_BASELINE 504.0f
/* while the player is dead (no motion tracker) the lines sit lower left */
#define H3HM_DEAD_LEFT (-21.0f)
#define H3HM_DEAD_DOWN 11.0f
#define H3HM_LINE_STEP 20.0f
/* the stroke text's capital height where Halo 3's fonts are not installed */
#define H3HM_STROKE_HEIGHT 12.0f

/* ---------- structures */

struct h3hm_line
{
	wchar_t text[H3HM_TEXT];
	unsigned char context;
	long start;                     /* (the game's tick it was told at) */
};

/* ---------- globals */

static struct
{
	boolean tried, loaded;
	unsigned long serial;
	long scenario_index;

	/* (by the place in h3_medals.c's table) */
	unsigned char excluded[H3HM_EVENTS];    /* (the audience left out plus one; 0 none) */
	unsigned char context[H3HM_EVENTS];
	wchar_t team_names[H3HM_TEAMS][32];

	struct
	{
		long count;
		struct h3hm_line lines[H3HM_LINES];
	} shown[H3HM_LOCAL_PLAYERS];

	/* what was so at the last tick */
	long tick;
	boolean over;
	long ticks_left;
	unsigned char standing[H3HM_PLAYERS];
	unsigned char team_standing[H3HM_TEAMS];
	long carried[H3HM_PLAYERS];             /* (the flag or ball weapon carried; NONE) */
	long carried_team[H3HM_PLAYERS];        /* (a flag's team) */
	long quiet_until[H3HM_PLAYERS];         /* (no "dropped" before this tick: it was scored or sent home) */
	boolean away[H3HM_TEAMS];               /* (a team's flag was dropped and is not home yet) */

	/* (tests: the lines in another of Halo 3's fonts and at another size, 0 as measured) */
	short test_font;
	float test_scale;
} h3hm;

extern struct game_variant global_variant;   /* (game_engine.c) */
void platform_log(char const *format, ...);

/* a settled line's colour (the HUD's blue, as the screen shows it), and
the flash colour a line arrives in by its display context (the HUD
globals' message flash colours: self, friendly, enemy, neutral) */
static unsigned char const h3hm_color[3] = { 136, 189, 238 };
static unsigned char const h3hm_flash[H3HM_CONTEXTS][3] =
{
	{ 0, 255, 34 },
	{ 0, 255, 9 },
	{ 255, 0, 0 },
	{ 255, 255, 255 },
};

/* an arriving line's share of the settled colour each tick of its arrival */
static float const h3hm_settle[H3HM_ARRIVAL_TICKS + 1] = { 0.0f, 0.4f, 0.8f, 0.87f, 0.91f, 0.95f, 1.0f };
/* how far an arriving line is spread on its first tick: right (pixels of a
720-high screen) and down (times its height); none once settled */
#define H3HM_ARRIVAL_SPREAD 200.0f
#define H3HM_ARRIVAL_TALL 1.2f
/* how much of that spread is left each tick of the arrival (most of it
gone after the first) */
static float const h3hm_spread[H3HM_ARRIVAL_TICKS] = { 1.0f, 0.35f, 0.12f, 0.04f, 0.0f, 0.0f };
/* the lines' letters drawn this much wider than the font's (the measured
lines are wider than the body font's at their height) */
#define H3HM_WIDE 1.1f

/* ---------- private code */

static boolean h3hm_log(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_HUD_MESSAGES_LOG") && atoi(getenv("HALO_H3_HUD_MESSAGES_LOG")) ? 1 : 0;
	return wanted > 0;
}

static boolean h3hm_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_HUD_MESSAGES") && !atoi(getenv("HALO_H3_HUD_MESSAGES")) ? 0 : 1;
	return wanted > 0;
}

static void h3hm_forget(void)
{
	long k;

	memset(h3hm.shown, 0, sizeof(h3hm.shown));
	memset(h3hm.standing, 0, sizeof(h3hm.standing));
	memset(h3hm.team_standing, 0, sizeof(h3hm.team_standing));
	memset(h3hm.quiet_until, 0, sizeof(h3hm.quiet_until));
	memset(h3hm.away, 0, sizeof(h3hm.away));
	for (k = 0; k < H3HM_PLAYERS; k++)
		h3hm.carried[k] = h3hm.carried_team[k] = NONE;
	h3hm.tick = NONE;
	h3hm.over = FALSE;
	h3hm.ticks_left = NONE;
}

/* UTF-8 to wide characters (the map's text; letters past the first plane
left out) */
static void h3hm_wide(wchar_t *out, long size, char const *in)
{
	unsigned char const *p = (unsigned char const *)in;
	long n = 0;

	while (p && *p && n < size - 1)
	{
		unsigned long c = *p++;

		if (c >= 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80 && c < 0xF0)
			c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
		else if (c >= 0xC0 && c < 0xE0 && (p[0] & 0xC0) == 0x80)
			c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
		else if (c >= 0x80)
			continue;
		out[n++] = (wchar_t)c;
	}
	out[n] = 0;
}

/* the teams' names: the multiplayer team names string list's, one a team
in the teams' order */
static void h3hm_read_team_names(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'unic', "multiplayer\\team_names"), first = 0, count = 0, k;

	memset(h3hm.team_names, 0, sizeof(h3hm.team_names));
	if (tag == NONE || !h3_cache_unic_range(cache, tag, &first, &count))
	{
		platform_log("h3 messages: %s: no team names", h3_cache_name(cache));
		return;
	}
	for (k = 0; k < count && k < H3HM_TEAMS; k++)
	{
		unsigned long id = 0;
		char const *text = h3_cache_locale_text_at(cache, first + k, &id);

		if (text)
			h3hm_wide(h3hm.team_names[k], NUMBEROF(h3hm.team_names[k]), text);
		if (h3hm_log())
			platform_log("h3 messages: team %ld: [%s] \"%s\"", k, h3_cache_string(cache, id), text ? text : "");
	}
}

/* each entry's left-out audience and display context, by its place in
h3_medals.c's table: the lists walked in the same order, each entry checked
against the table's */
static void h3hm_read(struct h3_cache *cache)
{
	static unsigned short const lists[] = { 0x88, 0x94, 0xA0, 0xAC, 0xB8, 0xC4, 0xD0, 0xDC, 0xE8, 0xF4, 0x100 };
	long globals = h3_cache_find_tag(cache, 'mulg', NULL), count, list, k, index = 0, first = 0, range = 0;
	struct h3_cache_tag t;
	unsigned long runtime, elements;

	if (globals == NONE || !h3_cache_tag_get(cache, globals, &t) || !h3_cache_block(cache, t.address + 0xC, 0x228, &count, &runtime) || count < 1)
		return;
	h3_cache_unic_range(cache, h3_cache_reference(cache, runtime + 0x60), &first, &range);
	for (list = 0; list < (long)NUMBEROF(lists); list++)
	{
		if (!h3_cache_block(cache, runtime + lists[list], 0x104, &count, &elements))
			continue;
		for (k = 0; k < count && index < H3HM_EVENTS; k++, index++)
		{
			unsigned char const *e = h3_cache_at(cache, elements + 0x104 * (unsigned long)k, 0x40);
			int kind, event, audience;

			if (!e || !h3_medals_event_entry(index, &kind, &event, &audience, NULL, NULL) || kind != list ||
				event != (short)(e[4] | (e[5] << 8)) || audience != e[6])
			{
				platform_log("h3 messages: %s: the event lists are not the ones read for the medals: no lines", h3_cache_name(cache));
				return;
			}
			h3hm.excluded[index] = e[8] < H3HM_AUDIENCES && !e[9] ? (unsigned char)(e[8] + 1) : 0;
			h3hm.context[index] = e[0xC] < H3HM_CONTEXTS ? e[0xC] : H3HM_CONTEXT_NEUTRAL;
			if (h3hm_log())
			{
				unsigned long display = (unsigned long)e[0x10] | (unsigned long)e[0x11] << 8 | (unsigned long)e[0x12] << 16 | (unsigned long)e[0x13] << 24;
				char const *text = h3_cache_locale_text(cache, display, first, range);
				char bytes[2 * 0x40 + 1];
				long b;

				for (b = 0; b < 0x40; b++)
					snprintf(bytes + 2 * b, 3, "%02x", e[b]);
				platform_log("h3 messages: list %ld entry %ld: event %d audience %d without %d context %d [%s] \"%s\" %s", list, k, event, audience,
					(int)h3hm.excluded[index] - 1, (int)h3hm.context[index], h3_cache_string(cache, display), text ? text : "", bytes);
			}
		}
	}
	h3hm.loaded = index > 0;
	h3hm_read_team_names(cache);
}

static boolean h3hm_level(void)
{
	if (!game_engine || !h3hm_wanted() || !h3_medals_level() || !h3_hud_parts_ready())
		return FALSE;
	if (!h3hm.tried || h3hm.serial != h3_hud_parts_serial() || h3hm.scenario_index != global_scenario_index)
	{
		struct h3_cache *cache = h3_hud_parts_cache();

		h3hm.tried = TRUE;
		h3hm.loaded = FALSE;
		h3hm.serial = h3_hud_parts_serial();
		h3hm.scenario_index = global_scenario_index;
		memset(h3hm.excluded, 0, sizeof(h3hm.excluded));
		memset(h3hm.context, H3HM_CONTEXT_NEUTRAL, sizeof(h3hm.context));
		h3hm_forget();
		if (cache)
		{
			h3hm_read(cache);
			h3_cache_close(cache);
		}
	}
	return h3hm.loaded;
}

static long h3hm_absolute(long player_index)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute >= 0 && absolute < H3HM_PLAYERS ? absolute : NONE;
}

/* a line onto a local player's list: the newest first */
static void h3hm_show(short local_player_index, wchar_t const *text, int context)
{
	long k;

	if (local_player_index < 0 || local_player_index >= H3HM_LOCAL_PLAYERS || !text || !text[0])
		return;
	/* (the same words again while they still show - a flag dropped and
	taken back and forth - keep the one line, made the newest, without a
	second arrival) */
	for (k = 0; k < h3hm.shown[local_player_index].count; k++)
	{
		struct h3hm_line *line = &h3hm.shown[local_player_index].lines[k];

		if (game_time_get() - line->start < H3HM_STEADY_TICKS && !wcsncmp(line->text, text, H3HM_TEXT - 1))
		{
			struct h3hm_line again = *line;

			for (; k > 0; k--)
				h3hm.shown[local_player_index].lines[k] = h3hm.shown[local_player_index].lines[k - 1];
			again.start = game_time_get() - H3HM_ARRIVAL_TICKS;
			h3hm.shown[local_player_index].lines[0] = again;
			return;
		}
	}
	if (h3hm.shown[local_player_index].count >= H3HM_LINES)
		h3hm.shown[local_player_index].count = H3HM_LINES - 1;
	for (k = h3hm.shown[local_player_index].count; k > 0; k--)
		h3hm.shown[local_player_index].lines[k] = h3hm.shown[local_player_index].lines[k - 1];
	wcsncpy(h3hm.shown[local_player_index].lines[0].text, text, H3HM_TEXT - 1);
	h3hm.shown[local_player_index].lines[0].text[H3HM_TEXT - 1] = 0;
	h3hm.shown[local_player_index].lines[0].context = (unsigned char)(context >= 0 && context < H3HM_CONTEXTS ? context : H3HM_CONTEXT_NEUTRAL);
	h3hm.shown[local_player_index].lines[0].start = game_time_get();
	h3hm.shown[local_player_index].count++;
	if (h3hm_log())
	{
		char plain[H3HM_TEXT];

		for (k = 0; k < H3HM_TEXT - 1 && text[k]; k++)
			plain[k] = text[k] < 0x7F ? (char)text[k] : '?';
		plain[k] = 0;
		platform_log("h3 messages: tick %ld local player %d context %d: \"%s\"", (long)game_time_get(), (int)local_player_index, context, plain);
	}
}

static wchar_t const *h3hm_team_name(long team_index)
{
	return team_index >= 0 && team_index < H3HM_TEAMS ? h3hm.team_names[team_index] : L"";
}

static void h3hm_append(wchar_t *out, long out_count, long *length, wchar_t const *text)
{
	while (text && *text && *length < out_count - 1)
		out[(*length)++] = *text++;
	out[*length] = 0;
}

/* an entry's words with the names put in */
static void h3hm_words(wchar_t const *text, long cause_player_index, long effect_player_index, long cause_team, long effect_team, wchar_t *out,
	long out_count)
{
	struct player_datum *cause = cause_player_index != NONE ? player_try_and_get(cause_player_index) : NULL;
	struct player_datum *effect = effect_player_index != NONE ? player_try_and_get(effect_player_index) : NULL;
	long length = 0;

	out[0] = 0;
	while (*text && length < out_count - 1)
	{
		wchar_t const *name = NULL;
		long skip = 0;

		if (!wcsncmp(text, L"#cause_player", 13))
			name = cause ? cause->name : L"", skip = 13;
		else if (!wcsncmp(text, L"#effect_player", 14))
			name = effect ? effect->name : L"", skip = 14;
		else if (!wcsncmp(text, L"#cause_team", 11))
			name = h3hm_team_name(cause_team), skip = 11;
		else if (!wcsncmp(text, L"#effect_team", 12))
			name = h3hm_team_name(effect_team), skip = 12;
		if (name)
		{
			h3hm_append(out, out_count, &length, name);
			text += skip;
		}
		else
			out[length++] = *text++;
	}
	out[length] = 0;
}

/* whether the map's lists have an entry of an event */
static boolean h3hm_known(int list, int event)
{
	int kind, number, audience;
	long k;

	for (k = 0; h3_medals_event_entry(k, &kind, &number, &audience, NULL, NULL); k++)
	{
		if (kind == list && number == event)
			return TRUE;
	}
	return FALSE;
}

/* an event told: each local player the line of the most particular
audience he is in, the announcer that entry's sound once. FALSE: the map
has no such event */
static boolean h3hm_tell(int list, int event, long cause_player_index, long effect_player_index, long cause_team, long effect_team)
{
	boolean teams = game_engine_has_teams();
	struct player_datum *cause = cause_player_index != NONE ? player_try_and_get(cause_player_index) : NULL;
	struct player_datum *effect = effect_player_index != NONE ? player_try_and_get(effect_player_index) : NULL;
	char const *announced = NULL;
	short local;

	if (!h3hm_known(list, event))
		return FALSE;
	if (teams && cause && cause_team == NONE)
		cause_team = cause->team_index;
	if (teams && effect && effect_team == NONE)
		effect_team = effect->team_index;
	if (h3hm_log())
		platform_log("h3 messages: tick %ld list %d event %d: cause player %ld team %ld, effect player %ld team %ld", (long)game_time_get(), list, event,
			h3hm_absolute(cause_player_index), cause_team, h3hm_absolute(effect_player_index), effect_team);
	for (local = 0; local < H3HM_LOCAL_PLAYERS; local++)
	{
		long player_index = local_player_get_player_index(local), a, k;
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		boolean in[H3HM_AUDIENCES];
		static unsigned char const order[H3HM_AUDIENCES] = { H3HM_AUDIENCE_CAUSE_PLAYER, H3HM_AUDIENCE_EFFECT_PLAYER, H3HM_AUDIENCE_CAUSE_TEAM,
			H3HM_AUDIENCE_EFFECT_TEAM, H3HM_AUDIENCE_ALL };
		wchar_t const *text = NULL;
		char const *sound = NULL;
		long found = NONE;

		if (!player)
			continue;
		in[H3HM_AUDIENCE_CAUSE_PLAYER] = cause && player_index == cause_player_index;
		in[H3HM_AUDIENCE_EFFECT_PLAYER] = effect && player_index == effect_player_index;
		in[H3HM_AUDIENCE_CAUSE_TEAM] = teams && cause_team != NONE && player->team_index == cause_team;
		in[H3HM_AUDIENCE_EFFECT_TEAM] = teams && effect_team != NONE && player->team_index == effect_team;
		in[H3HM_AUDIENCE_ALL] = TRUE;
		for (a = 0; a < H3HM_AUDIENCES && found == NONE; a++)
		{
			int kind, number, audience;

			if (!in[order[a]])
				continue;
			for (k = 0; k < H3HM_EVENTS && h3_medals_event_entry(k, &kind, &number, &audience, &text, &sound); k++)
			{
				if (kind == list && number == event && audience == order[a] &&
					!(h3hm.excluded[k] && h3hm.excluded[k] - 1 != audience && in[h3hm.excluded[k] - 1]))
				{
					found = k;
					break;
				}
			}
		}
		if (found == NONE)
			continue;
		if (text && text[0])
		{
			wchar_t line[H3HM_TEXT];

			h3hm_words(text, cause_player_index, effect_player_index, cause_team, effect_team, line, NUMBEROF(line));
			h3hm_show(local, line, h3hm.context[found]);
		}
		if (sound && sound[0] && !announced)
			announced = sound;
	}
	if (announced)
		h3_medals_announce(announced);
	return TRUE;
}

/* ---------- what each tick raises */

/* the flag or the ball a player's unit carries (NONE: none), a flag's team */
static long h3hm_carried(struct player_datum const *player, long *team)
{
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	long k;

	*team = NONE;
	if (!unit)
		return NONE;
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		long weapon_index = unit->unit.weapon_object_indices[k];
		struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;

		if (weapon && weapon_is_flag(weapon_index))
		{
			*team = weapon->object.owner_team_index;
			return weapon_index;
		}
	}
	return NONE;
}

/* who carries the flag or the ball: taken when a player has it who had
none, dropped when he has it no more - unless he scored with it or it was
sent home, which have lines of their own */
static void h3hm_update_carriers(void)
{
	int list = global_variant.game_engine_index == game_engine_ctf ? H3HM_LIST_CTF :
		global_variant.game_engine_index == game_engine_oddball ? H3HM_LIST_ODDBALL : NONE;
	struct data_iterator iterator;
	struct player_datum *player;
	long now = game_time_get();

	if (list == NONE)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = h3hm_absolute(iterator.datum_index), team = NONE, weapon_index, flag_team, other;

		if (absolute == NONE)
			continue;
		weapon_index = h3hm_carried(player, &team);
		if (weapon_index == h3hm.carried[absolute])
			continue;
		flag_team = weapon_index != NONE ? team : h3hm.carried_team[absolute];
		/* (a flag's effect team is its own; a ball has none) */
		other = list == H3HM_LIST_CTF && game_engine_has_teams() ? flag_team : NONE;
		if (weapon_index != NONE)
		{
			boolean away = flag_team >= 0 && flag_team < H3HM_TEAMS && h3hm.away[flag_team];

			h3hm_tell(list, list != H3HM_LIST_CTF ? H3HM_ODDBALL_BALL_PICKED_UP : away ? H3HM_CTF_FLAG_PICKED_UP : H3HM_CTF_FLAG_GRABBED,
				iterator.datum_index, NONE, NONE, other);
		}
		else if (now >= h3hm.quiet_until[absolute])
		{
			if (flag_team >= 0 && flag_team < H3HM_TEAMS)
				h3hm.away[flag_team] = TRUE;
			h3hm_tell(list, list == H3HM_LIST_CTF ? H3HM_CTF_FLAG_DROPPED : H3HM_ODDBALL_BALL_DROPPED, iterator.datum_index, NONE, NONE, other);
		}
		h3hm.carried[absolute] = weapon_index;
		h3hm.carried_team[absolute] = team;
	}
}

/* the time left: each of the lists' marks as it is passed */
static void h3hm_update_time(void)
{
	static struct { long seconds; short event; } const marks[] =
	{
		{ 30 * 60, H3HM_GENERAL_MINUTES_30_LEFT }, { 15 * 60, H3HM_GENERAL_MINUTES_15_LEFT }, { 5 * 60, H3HM_GENERAL_MINUTES_5_LEFT },
		{ 60, H3HM_GENERAL_MINUTE_1_LEFT }, { 30, H3HM_GENERAL_SECONDS_30_LEFT }, { 10, H3HM_GENERAL_SECONDS_10_LEFT },
	};
	long limit = game_variant_options_get()->time_limit, left, k;

	if (limit <= 0 || h3hm.over)
	{
		h3hm.ticks_left = NONE;
		return;
	}
	left = limit * 60L * TICKS_PER_SECOND - game_time_get();
	for (k = 0; k < (long)NUMBEROF(marks) && h3hm.ticks_left != NONE; k++)
	{
		long mark = marks[k].seconds * TICKS_PER_SECOND;

		if (h3hm.ticks_left > mark && left <= mark)
			h3hm_tell(H3HM_LIST_GENERAL, marks[k].event, NONE, NONE, NONE, NONE);
	}
	h3hm.ticks_left = left;
}

/* a Slayer game's standings: a player (a team, in a team game) who comes
to lead alone has gained the lead, one who led alone and is behind has lost
it, and one who comes level with the best has tied the leader. Nothing is
told before a first standing is known */
static void h3hm_update_lead(void)
{
	boolean teams = game_engine_has_teams();
	long scores[H3HM_PLAYERS], best = 0, at_best = 0, count = 0, k;
	long members[H3HM_PLAYERS];
	struct data_iterator iterator;
	struct player_datum *player;

	if (global_variant.game_engine_index != game_engine_slayer || !game_engine->get_player_score)
		return;
	/* the scores: a team game's by team (its first player's team score) */
	for (k = 0; k < H3HM_PLAYERS; k++)
		members[k] = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long slot = teams ? player->team_index : h3hm_absolute(iterator.datum_index);

		if (player->quit_out_of_game || slot < 0 || slot >= (teams ? H3HM_TEAMS : H3HM_PLAYERS) || members[slot] != NONE)
			continue;
		members[slot] = iterator.datum_index;
		scores[slot] = game_engine->get_player_score(iterator.datum_index, teams ? _get_score_team : _get_score_individual);
		if (!count || scores[slot] > best)
			best = scores[slot], at_best = 1;
		else if (scores[slot] == best)
			at_best++;
		count++;
	}
	for (k = 0; k < (teams ? H3HM_TEAMS : H3HM_PLAYERS); k++)
	{
		unsigned char *standing = teams ? &h3hm.team_standing[k] : &h3hm.standing[k];
		unsigned char now = members[k] == NONE ? H3HM_STANDING_UNKNOWN : scores[k] < best ? H3HM_STANDING_BEHIND :
			at_best > 1 ? H3HM_STANDING_TIED : H3HM_STANDING_AHEAD;
		long cause_player = teams ? NONE : members[k], cause_team = teams ? k : NONE;

		/* (alone in the game there is no lead to speak of) */
		if (count < 2)
			now = H3HM_STANDING_UNKNOWN;
		if (now != *standing && *standing != H3HM_STANDING_UNKNOWN && now != H3HM_STANDING_UNKNOWN)
		{
			if (now == H3HM_STANDING_AHEAD)
				h3hm_tell(H3HM_LIST_GENERAL, teams ? H3HM_GENERAL_GAINED_TEAM_LEAD : H3HM_GENERAL_GAINED_LEAD, cause_player, NONE, cause_team, NONE);
			else if (now == H3HM_STANDING_TIED && *standing == H3HM_STANDING_BEHIND)
				h3hm_tell(H3HM_LIST_GENERAL, teams ? H3HM_GENERAL_TIED_TEAM_LEADER : H3HM_GENERAL_TIED_LEADER, cause_player, NONE, cause_team, NONE);
			else if (*standing == H3HM_STANDING_AHEAD)
				h3hm_tell(H3HM_LIST_GENERAL, teams ? H3HM_GENERAL_LOST_TEAM_LEAD : H3HM_GENERAL_LOST_LEAD, cause_player, NONE, cause_team, NONE);
		}
		*standing = now;
	}
}

/* ---------- public code */

/* (game_engine.c, each tick) what the tick raises */
void h3_hud_messages_update(void)
{
	long now, list;
	boolean over;

	if (!h3hm_level() || !player_data)
		return;
	now = game_time_get();
	/* (a new game: the game's time went back) */
	if (h3hm.tick == NONE || now < h3hm.tick)
		h3hm_forget();
	over = game_engine_postgame_mode() != 0;
	list = global_variant.game_engine_index == game_engine_slayer ? H3HM_LIST_SLAYER :
		global_variant.game_engine_index == game_engine_ctf ? H3HM_LIST_CTF :
		global_variant.game_engine_index == game_engine_oddball ? H3HM_LIST_ODDBALL : NONE;
	if (list != NONE && now >= H3HM_START_TICK && (h3hm.tick == NONE || h3hm.tick < H3HM_START_TICK))
		h3hm_tell((int)list, H3HM_GAME_START, NONE, NONE, NONE, NONE);
	/* (an Oddball game's "play ball", told a little after its start) */
	if (list == H3HM_LIST_ODDBALL && now >= H3HM_BALL_TICK && (h3hm.tick == NONE || h3hm.tick < H3HM_BALL_TICK))
		h3hm_tell((int)list, H3HM_ODDBALL_BALL_SPAWNED, NONE, NONE, NONE, NONE);
	if (over && !h3hm.over && h3hm.tick != NONE)
		h3hm_tell(H3HM_LIST_GENERAL, H3HM_GENERAL_GAME_OVER, NONE, NONE, NONE, NONE);
	h3hm_update_time();
	h3hm.over = over;
	if (!over)
	{
		h3hm_update_lead();
		h3hm_update_carriers();
	}
	h3hm.tick = now;
}

/* (the game types' hooks) whether the level's events are told here, so the
engine's own line and announcer are left out */
boolean h3_hud_messages_level(void)
{
	return h3hm_level();
}

/* (game_engine_ctf.c) a flag scored with, a flag returned by a player's
touch, a flag gone home by itself. TRUE: told here */
boolean h3_hud_messages_flag_captured(long player_index, long team_index)
{
	long absolute = h3hm_absolute(player_index);

	if (!h3hm_level())
		return FALSE;
	if (absolute != NONE)
		h3hm.quiet_until[absolute] = game_time_get() + 3;
	/* (the effect team: the flag's, the other of two) */
	if (team_index >= 0 && team_index < 2)
		h3hm.away[(team_index + 1) % 2] = FALSE;
	return h3hm_tell(H3HM_LIST_CTF, H3HM_CTF_FLAG_CAPTURED, player_index, NONE, team_index, team_index >= 0 && team_index < 2 ? (team_index + 1) % 2 : NONE);
}

/* (team_index: the flag's) */
boolean h3_hud_messages_flag_returned(long player_index, long team_index)
{
	if (!h3hm_level())
		return FALSE;
	if (team_index >= 0 && team_index < H3HM_TEAMS)
		h3hm.away[team_index] = FALSE;
	return h3hm_tell(H3HM_LIST_CTF, player_index != NONE ? H3HM_CTF_FLAG_RECOVERED : H3HM_CTF_FLAG_RESET, player_index, NONE, NONE, team_index);
}

/* (game_engine_oddball.c) a ball put back where it starts */
boolean h3_hud_messages_ball_reset(void)
{
	if (!h3hm_level())
		return FALSE;
	return h3hm_tell(H3HM_LIST_ODDBALL, H3HM_ODDBALL_BALL_RESET, NONE, NONE, NONE, NONE);
}

/* (h3_medals.c) a line of the level's events for a local player, drawn
here: its entry's place in the table gives its colour. FALSE: not here
(the engine's own message list then) */
boolean h3_hud_messages_line(short local_player_index, wchar_t const *text, long entry)
{
	if (!h3hm_level())
		return FALSE;
	h3hm_show(local_player_index, text, entry >= 0 && entry < H3HM_EVENTS ? h3hm.context[entry] : H3HM_CONTEXT_NEUTRAL);
	return TRUE;
}

/* the helmet's curve where a living player's lines are drawn: the canvas
point (cx, cy) that lands on the screen's (x, y), found by a few steps of
Newton's method (FALSE: no curve here, the lines flat;
HALO_H3_HUD_MESSAGES_FLAT=1 too) */
static boolean h3hm_curve_at(float x, float y, float *cx, float *cy)
{
	float unit = h3_hud_parts_scale();
	int step;

	if (unit <= 0.0f || (HALO_ENV_TICK("HALO_H3_HUD_MESSAGES_FLAT") && atoi(HALO_ENV_TICK("HALO_H3_HUD_MESSAGES_FLAT"))))
		return FALSE;
	*cx = x / unit, *cy = y / unit;
	for (step = 0; step < 6; step++)
	{
		float px, py, ax, ay, bx, by, a, b, c, d, det;

		h3_hud_parts_point(*cx, *cy, TRUE, &px, &py);
		h3_hud_parts_point(*cx + 1.0f, *cy, TRUE, &ax, &ay);
		h3_hud_parts_point(*cx, *cy + 1.0f, TRUE, &bx, &by);
		a = ax - px, c = ay - py, b = bx - px, d = by - py;
		det = a * d - b * c;
		if (fabsf(det) < 1.0e-6f)
			return FALSE;
		*cx += (d * (x - px) - b * (y - py)) / det;
		*cy += (a * (y - py) - c * (x - px)) / det;
	}
	return TRUE;
}

/* a canvas point on the screen (px, py) and the curve's directions there -
across (ax, ay) and down (dx, dy), each one pixel long -, and the canvas
step down a screen pixel */
static void h3hm_curve_frame(float cx, float cy, float *px, float *py, float *ax, float *ay, float *dx, float *dy, float *down)
{
	float x1, y1, x2, y2, length;

	h3_hud_parts_point(cx, cy, TRUE, px, py);
	h3_hud_parts_point(cx + 1.0f, cy, TRUE, &x1, &y1);
	h3_hud_parts_point(cx, cy + 1.0f, TRUE, &x2, &y2);
	length = sqrtf((x1 - *px) * (x1 - *px) + (y1 - *py) * (y1 - *py));
	*ax = length > 0.0f ? (x1 - *px) / length : 1.0f, *ay = length > 0.0f ? (y1 - *py) / length : 0.0f;
	length = sqrtf((x2 - *px) * (x2 - *px) + (y2 - *py) * (y2 - *py));
	*dx = length > 0.0f ? (x2 - *px) / length : 0.0f, *dy = length > 0.0f ? (y2 - *py) / length : 1.0f;
	*down = length > 0.0f ? 1.0f / length : 1.0f;
}

/* (hud.c, with the HUD's messages) a local player's lines drawn: the newest at the measured
place, the older ones each a line lower */
void h3_hud_messages_draw(short local_player_index)
{
	float height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0), scale = height / 720.0f;
	long now = game_time_get(), k, row = 0, player_index;
	struct player_datum *player;
	boolean dead, curved;
	float canvas_x = 0.0f, canvas_y = 0.0f;

	/* (a mission's chapter title and objective line: h3_campaign_text.c) */
	h3_campaign_text_draw(local_player_index);
	if (local_player_index < 0 || local_player_index >= H3HM_LOCAL_PLAYERS || !h3hm_level() || height < 16.0f)
		return;
	player_index = local_player_get_player_index(local_player_index);
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	dead = player && player->unit_index == NONE;
	/* (a living player's lines lie on the helmet's curve: the newest's
	baseline starts at the measured place, the older ones a line further
	down the canvas, and each leans as the curve does there; a dead
	player's are flat) */
	curved = !dead && (h3_font_ready() || h3_font_has(H3_FONT_OURS, L'A')) && h3hm_curve_at(H3HM_LINE_LEFT * scale, H3HM_LINE_BASELINE * scale, &canvas_x, &canvas_y);
	if (h3hm.shown[local_player_index].count > 0 && h3hm.shown[local_player_index].lines[0].start > now)
		h3hm.shown[local_player_index].count = 0;
	for (k = 0; k < h3hm.shown[local_player_index].count; k++)
	{
		struct h3hm_line const *line = &h3hm.shown[local_player_index].lines[k];
		long age = now - line->start, fading = age - H3HM_STEADY_TICKS, length = (long)wcslen(line->text), c;
		unsigned char const *flash = h3hm_flash[line->context < H3HM_CONTEXTS ? line->context : H3HM_CONTEXT_NEUTRAL];
		unsigned char rgb[3];
		float alpha = 1.0f, x = (H3HM_LINE_LEFT + (dead ? H3HM_DEAD_LEFT : 0.0f)) * scale;
		float baseline = (H3HM_LINE_BASELINE + (dead ? H3HM_DEAD_DOWN : 0.0f) + H3HM_LINE_STEP * (float)row) * scale;
		float settled = age < H3HM_ARRIVAL_TICKS ? h3hm_settle[age < 0 ? 0 : age] : 1.0f;
		float spread = age >= 0 && age < H3HM_ARRIVAL_TICKS ? h3hm_spread[age] : 0.0f;
		short font = NONE;

		if (age < 0 || fading >= H3HM_FADE_TICKS)
			continue;
		if (fading > 0)
			alpha = 1.0f - (float)fading / (float)H3HM_FADE_TICKS;
		for (c = 0; c < 3; c++)
			rgb[c] = (unsigned char)((float)flash[c] + ((float)h3hm_color[c] - (float)flash[c]) * settled + 0.5f);
		row++;
		/* (Halo 3's own font where it is installed and has the line's letters) */
		if (h3_font_ready() && h3hm.test_font > 0)
			font = h3hm.test_font - 1;
		else if (h3_font_ready())
		{
			static short const fonts[2] = { H3HM_FONT, H3HM_FONT_OTHER };
			short f;

			for (f = 0; f < 2 && font == NONE; f++)
			{
				for (c = 0; c < length; c++)
				{
					if (line->text[c] != ' ' && !h3_font_has(fonts[f], line->text[c]))
						break;
				}
				if (c == length)
					font = fonts[f];
			}
		}
		/* (else our own small-text face, in mixed case as Halo 3's lines are - MCC's files have no Halo 3 font -;
		the stroke text's capitals only where it lacks a letter. HALO_H3_FONT_OURS=0: the stroke text) */
		if (font == NONE && h3_font_has(H3_FONT_OURS, L'A'))
		{
			for (c = 0; c < length; c++)
			{
				if (line->text[c] != ' ' && !h3_font_has(H3_FONT_OURS, line->text[c]))
					break;
			}
			if (c == length)
				font = H3_FONT_OURS;
		}
		if (font != NONE)
		{
			pixel32 color = ((pixel32)(255.0f * alpha + 0.5f) << 24) | ((pixel32)rgb[0] << 16) | ((pixel32)rgb[1] << 8) | (pixel32)rgb[2];
			float size = h3hm.test_scale > 0.0f ? h3hm.test_scale * scale : scale;

			/* (the letters a little wider than the font's, and arriving
			stretched right from the left edge and down from the top - S -,
			then onto the curve about the pen - C; drawn through C S) */
			float wide = H3HM_WIDE, tall = 1.0f, top = baseline;
			float ax = 1.0f, ay = 0.0f, dx = 0.0f, dy = 1.0f;

			if (curved)
			{
				float down, px, py;

				h3hm_curve_frame(canvas_x, canvas_y, &px, &py, &ax, &ay, &dx, &dy, &down);
				h3hm_curve_frame(canvas_x, canvas_y + (baseline - H3HM_LINE_BASELINE * scale) * down, &x, &baseline, &ax, &ay, &dx, &dy, &down);
				(void)px, (void)py;
			}
			if (spread > 0.0f)
			{
				float width = h3_font_measure(font, line->text, length) * size * H3HM_WIDE;

				top = baseline - (float)h3_font_ascent(font) * size;
				wide = H3HM_WIDE * (width > 1.0f ? 1.0f + spread * H3HM_ARRIVAL_SPREAD * scale / width : 1.0f);
				tall = 1.0f + spread * H3HM_ARRIVAL_TALL;
			}
			{
				/* (S: (u, v) -> (x + wide (u - x), top + tall (v - top)); C: (u, v) -> (x, baseline) + (u - x) across + (v - baseline) down) */
				float sx0 = x * (1.0f - wide), sy0 = top * (1.0f - tall);
				float const matrix[6] =
				{
					ax * wide, dx * tall, ax * (sx0 - x) + dx * (sy0 - baseline) + x,
					ay * wide, dy * tall, ay * (sx0 - x) + dy * (sy0 - baseline) + baseline,
				};

				h3_font_transform(matrix);
			}
			h3_font_draw(font, line->text, length, x, baseline, size, color, 0);
			h3_font_transform(NULL);
		}
		else
		{
			/* (the HUD's stroke text: plain letters only, on the HUD's canvas) */
			char plain[H3HM_TEXT];
			float color[3], unit = h3_hud_parts_scale();

			for (c = 0; c < length && c < H3HM_TEXT - 1; c++)
				plain[c] = line->text[c] < 0x7F ? (char)line->text[c] : '?';
			plain[c] = 0;
			color[0] = (float)rgb[0] / 255.0f;
			color[1] = (float)rgb[1] / 255.0f;
			color[2] = (float)rgb[2] / 255.0f;
			if (unit > 0.0f)
				h3_hud_parts_text(plain, x / unit, (baseline - H3HM_STROKE_HEIGHT * scale) / unit, H3HM_STROKE_HEIGHT * scale / unit, color, alpha);
		}
	}
}

/* (tests' "@equip msgfont <font> [scale]": the lines in that font, -1 as
measured; "@equip msg <list> <event> [cause player] [effect player] [cause
team] [effect team]": an event told as if it had happened - players by
their place in the game, -1 none) */
boolean h3_hud_messages_test_command(char const *command)
{
	int list = 0, event = 0, cause = -1, effect = -1, cause_team = -1, effect_team = -1;
	long cause_player_index = NONE, effect_player_index = NONE;
	struct data_iterator iterator;

	if (!strncmp(command, "@equip msgfont ", 15))
	{
		int font = -1;
		float size = 0.0f;
		short f;

		sscanf(command + 15, "%d %f", &font, &size);
		h3hm.test_font = (short)(font + 1);
		h3hm.test_scale = size;
		for (f = 0; f <= 10 && h3_font_ready(); f++)
			platform_log("h3 messages: font %d: ascent %d descent %d, \"Slayer\" %.1f wide", (int)f, (int)h3_font_ascent(f), (int)h3_font_descent(f),
				h3_font_measure(f, L"Slayer", 6));
		return TRUE;
	}
	/* ("@equip msg prompts": every Halo 3 weapon of the level - its stand-in's HUD interface, whose picture its prompt
	drew, and Halo 3's own picture) */
	if (!strcmp(command, "@equip msg prompts"))
	{
		unsigned short h3_forge_ui_weapon_picture(char const *weapon);
		struct tag_iterator tags;
		long tag_index;

		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *name = tag_get_name(tag_index);
			struct weapon_definition *definition;
			struct h3_font_glyph glyph;
			unsigned short picture;
			long interface_index;

			if (!name || strncmp(name, "h2\\weapons\\h3_", 14))
				continue;
			definition = (struct weapon_definition *)tag_get('weap', tag_index);
			interface_index = definition->weapon.interface_definition.hud_interface.index;
			picture = h3_forge_ui_weapon_picture(name + 14);
			if (picture && h3_font_picture((wchar_t)picture, &glyph))
				platform_log("h3 prompts: %s: interface %s; Halo 3's picture U+%04X %dx%d", name + 14,
					interface_index != NONE ? tag_get_name(interface_index) : "none", (unsigned)picture, (int)glyph.width, (int)glyph.height);
			else
				platform_log("h3 prompts: %s: interface %s; Halo 3's picture %s: the interface's is drawn", name + 14,
					interface_index != NONE ? tag_get_name(interface_index) : "none", picture ? "not in the font" : "none in its prompt");
		}
		return TRUE;
	}
	if (strncmp(command, "@equip msg ", 11))
		return FALSE;
	if (sscanf(command + 11, "%d %d %d %d %d %d", &list, &event, &cause, &effect, &cause_team, &effect_team) < 2 || !h3hm_level() || !player_data)
	{
		platform_log("test command: %s: not told", command);
		return TRUE;
	}
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		if (h3hm_absolute(iterator.datum_index) == cause)
			cause_player_index = iterator.datum_index;
		if (h3hm_absolute(iterator.datum_index) == effect)
			effect_player_index = iterator.datum_index;
	}
	if (!h3hm_tell(list, event, cause_player_index, effect_player_index, cause_team, effect_team))
		platform_log("test command: %s: the map has no such event", command);
	return TRUE;
}

/* ---------- a weapon's picture in its prompt

Halo 3 posts a weapon's own prompt: chud_post_action_response (Aaron Summers' Halo 3 decomp,
tu/interfacelibxbox/chud_messaging.cpp) sets the HUD's state text from the item definition's pickup_message or
swap_message string, and that string is the words, a line break, and the weapon's picture - a character of the HUD's
font ("Hold <button> to pick up\r\n" and U+E116, the Brute Shot's; h3_forge_ui.c reads it, h3_font.c has the
character). This engine's prompt has the same words but draws the picture of the weapon's HUD interface, which on a
Halo 3 level is the kit stand-in's: the Brute Shot, the Spartan Laser and the Fuel Rod Gun showed the rocket launcher,
the Battle Rifle the pistol. Here a Halo 3 weapon's prompt draws the picture its own string names, on the line under
the words as that string lays it out, where the stand-in's would go.
HALO_H3_PROMPT_PICTURES=0: the stand-in's, as before */

static struct
{
	void const *icon;
	long definition_index;
	long tick;
} h3hm_prompt[MAXIMUM_LOCAL_PLAYERS];

/* (hud.c, as it sets a prompt's weapon picture) the weapon that picture stands for */
void h3_hud_prompt_weapon_note(short local_player_index, void const *icon, long definition_index)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return;
	h3hm_prompt[local_player_index].icon = icon;
	h3hm_prompt[local_player_index].definition_index = definition_index;
	h3hm_prompt[local_player_index].tick = (long)game_time_get();
}

/* the HUD font's pixels (Halo 3's, of a 720-line screen) in the prompt's units (a 480-line screen) */
#define H3HM_PROMPT_PICTURE_SCALE (480.0f / 720.0f)

/* (hud_messaging.c, in place of the prompt's picture) Halo 3's picture of the noted weapon, drawn at the cursor in
the message's colour under the line; FALSE: not a Halo 3 weapon's, or no picture read - the caller's own */
boolean h3_hud_prompt_weapon_draw(short local_player_index, void const *icon, rectangle2d const *line_bounds, rectangle2d *cursor_bounds, pixel32 color)
{
	unsigned short h3_forge_ui_weapon_picture(char const *weapon);
	static signed char wanted = -1;
	static char const prefix[] = "h2\\weapons\\h3_";
	struct h3_font_glyph glyph;
	char const *name;
	unsigned short picture;
	point2d point;
	real scale;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_PROMPT_PICTURES") && !atoi(getenv("HALO_H3_PROMPT_PICTURES")));
	if (!wanted || !h3_level_direct_loaded() || local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS ||
		h3hm_prompt[local_player_index].icon != icon || h3hm_prompt[local_player_index].definition_index == NONE ||
		(long)game_time_get() - h3hm_prompt[local_player_index].tick > 30)
	{
		return FALSE;
	}
	name = tag_get_name(h3hm_prompt[local_player_index].definition_index);
	if (!name || strncmp(name, prefix, sizeof(prefix) - 1) || !(picture = h3_forge_ui_weapon_picture(name + sizeof(prefix) - 1)) ||
		!h3_font_picture((wchar_t)picture, &glyph) || !glyph.texture || glyph.width <= 0 || glyph.height <= 0)
	{
		return FALSE;
	}
	scale = H3HM_PROMPT_PICTURE_SCALE * (local_player_count() > 1 ? 0.75f : 1.0f);
	/* (under the words, from the line's left: the string's second line) */
	point.x = line_bounds->x0;
	point.y = (short)(cursor_bounds->y1 + 3 + (short)(scale * (real)glyph.height));
	h3_font_picture_draw(&glyph, (float)point.x, (float)point.y, scale, color);
	return TRUE;
}
