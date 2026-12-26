/*
H3_CAMPAIGN_TEXT.C

A Halo 3 mission's own words on screen: its chapter titles, the objective
line the HUD shows, and the list of primary objectives - all from the
player's own map (h3_cache.c), raised by the mission's scripts
(h3_campaign.c walks them).

What is read, from the scenario:
- the cutscene titles (a block of 0x28-byte entries): a name (string id),
  the text's bounds (top, left, bottom, right), horizontal and vertical
  justification, Halo 3's font id (h3_font.h), the text and shadow colours
  and the seconds to fade in, stay up and fade out. A title's words are the
  string of its name in the scenario's chapter title strings;
- the objective strings: the primary objectives' lines, in order.

What raises them:
- cinematic_set_title <title>: the title, faded in and out as its times
  say, in its font and colours, where Halo 3 puts a title;
- cinematic_set_chud_objective <title>: the entry's words in the HUD's own
  objective bar (h3_hud.c draws the map's "campaign_objectives" widgets
  while the line is up, for the entry's up time);
- objectives_show_up_to n / objectives_finish_up_to n / objectives_clear:
  which primary objectives are known and which are done (kept with a
  checkpoint, put back by a revert);
- hud_activate_team_nav_point_flag team flag offset /
  hud_deactivate_team_nav_point_flag team flag: a navigation point over a
  cutscene flag's place, drawn as Halo 3's waypoint (h3_hud_waypoints.c),
  kept and put back the same way.

HALO_H3_CAMPAIGN_TEXT=0: none of it drawn (the calls still logged).
HALO_H3_CAMPAIGN_TEXT_LOG=1: what was read, and each call, in the log.
*/

/* ---------- headers */

#include "cseries.h"
#include "game/game.h"
#include "render/render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "h3_cache.h"
#include "h3_campaign.h"
#include "h3_font.h"
#include "h3_hud_parts.h"

/* ---------- constants */

enum
{
	H3CT_SCNR_TITLES = 0x440,
	H3CT_TITLE_SIZE = 0x28,
	H3CT_SCNR_TITLE_STRINGS = 0x45C,
	H3CT_SCNR_OBJECTIVE_STRINGS = 0x62C,
	H3CT_MAXIMUM_TITLES = 96,
	H3CT_MAXIMUM_OBJECTIVES = 32,
	H3CT_TEXT = 256,
	H3CT_NAME = 48,
	H3CT_MAXIMUM_LINES = 6,
	H3CT_MAXIMUM_NAV_POINTS = 16,
};

/* ---------- structures */

struct h3ct_title
{
	char name[H3CT_NAME];
	wchar_t text[H3CT_TEXT];
	short bounds[4];             /* top, left, bottom, right */
	short horizontal, vertical;  /* 0 left, 1 right, 2 centre; 0 default, 1 top, 2 centre, 3 bottom */
	short font;
	unsigned char color[3], shadow[3];
	float fade_in, up, fade_out; /* seconds */
};

struct h3ct_kept
{
	long shown_up_to, finished_up_to;
	/* the navigation points raised: each a cutscene flag (NONE: a free
	place), its place and how far over it the marker sits */
	struct
	{
		long flag;
		float position[3], offset;
	} nav_points[H3CT_MAXIMUM_NAV_POINTS];
};

/* ---------- globals */

static struct
{
	boolean loaded;
	char map[64];
	long title_count;
	struct h3ct_title titles[H3CT_MAXIMUM_TITLES];
	long objective_count;
	wchar_t objectives[H3CT_MAXIMUM_OBJECTIVES][H3CT_TEXT];

	/* what shows: a chapter title and the HUD's objective line, each a
	title's entry and the tick it began (NONE: none) */
	long title, title_start;
	long line, line_start;
	/* the primary objectives known and done: the last index of each (NONE: none) */
	struct h3ct_kept now, checkpoint;
	/* (a co-op joiner) the host's last title and line told, and their starts */
	long told_title, told_title_start, told_line, told_line_start;
} h3ct;

void platform_log(char const *format, ...);
boolean h3_hud_waypoints_point(short local_player_index, real_point3d const *position);

/* ---------- private code */

static boolean h3ct_log(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_CAMPAIGN_TEXT_LOG") && atoi(getenv("HALO_H3_CAMPAIGN_TEXT_LOG")) ? 1 : 0;
	return wanted > 0;
}

static boolean h3ct_drawn(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_CAMPAIGN_TEXT") && !atoi(getenv("HALO_H3_CAMPAIGN_TEXT")) ? 0 : 1;
	return wanted > 0;
}

/* UTF-8 to wide characters (the map's text; letters past the first plane
left out). A line break stays a '\n': the strings' own, or their "|n" */
static void h3ct_wide(wchar_t *out, long size, char const *in)
{
	unsigned char const *p = (unsigned char const *)in;
	long n = 0;

	while (p && *p && n < size - 1)
	{
		unsigned long c = *p++;

		if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80)
			c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
		else if (c >= 0xC0 && c < 0xE0 && (p[0] & 0xC0) == 0x80)
			c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
		else if (c >= 0x80)
			continue;
		if (c == '\r')
			continue;
		if (c == '|' && (*p == 'n' || *p == 'N'))
			c = '\n', p++;
		out[n++] = (wchar_t)c;
	}
	out[n] = 0;
}

static void h3ct_plain(char *out, long size, wchar_t const *in)
{
	long n = 0;

	for (; in && *in && n < size - 1; in++)
		out[n++] = *in == '\n' ? '/' : *in < 0x7F ? (char)*in : '?';
	out[n] = 0;
}

static void h3ct_forget(void)
{
	h3ct.title = h3ct.line = h3ct.told_title = h3ct.told_line = NONE;
	h3ct.title_start = h3ct.line_start = h3ct.told_title_start = h3ct.told_line_start = 0;
	h3ct.now.shown_up_to = h3ct.now.finished_up_to = NONE;
	{
		int k;

		for (k = 0; k < H3CT_MAXIMUM_NAV_POINTS; k++)
			h3ct.now.nav_points[k].flag = NONE;
	}
	h3ct.checkpoint = h3ct.now;
}

/* ---------- public code */

void h3_campaign_text_clear(void)
{
	memset(&h3ct, 0, sizeof(h3ct));
	h3ct_forget();
}

void h3_campaign_text_load(struct h3_cache *cache, unsigned long scenario)
{
	long count = 0, first = 0, range = 0, i, strings;
	unsigned long elements = 0;

	h3_campaign_text_clear();
	if (!cache || !scenario)
		return;
	snprintf(h3ct.map, sizeof(h3ct.map), "%s", h3_cache_name(cache));
	strings = h3_cache_reference(cache, scenario + H3CT_SCNR_TITLE_STRINGS);
	if (strings == NONE || !h3_cache_unic_range(cache, strings, &first, &range))
		first = range = 0;
	if (h3_cache_block(cache, scenario + H3CT_SCNR_TITLES, H3CT_TITLE_SIZE, &count, &elements) && count > 0)
	{
		for (i = 0; i < count && i < H3CT_MAXIMUM_TITLES; i++)
		{
			unsigned long at = elements + H3CT_TITLE_SIZE * (unsigned long)i, name = h3_cache_read32(cache, at), c;
			struct h3ct_title *title = &h3ct.titles[i];
			char const *text = range > 0 ? h3_cache_locale_text(cache, name, first, range) : NULL;
			int k;

			snprintf(title->name, sizeof(title->name), "%s", h3_cache_string(cache, name));
			h3ct_wide(title->text, H3CT_TEXT, text ? text : "");
			for (k = 0; k < 4; k++)
				title->bounds[k] = h3_cache_read16(cache, at + 4 + 2 * (unsigned long)k);
			title->horizontal = h3_cache_read16(cache, at + 0xC);
			title->vertical = h3_cache_read16(cache, at + 0xE);
			title->font = h3_cache_read16(cache, at + 0x10);
			c = h3_cache_read32(cache, at + 0x14);
			title->color[0] = (unsigned char)(c >> 16), title->color[1] = (unsigned char)(c >> 8), title->color[2] = (unsigned char)c;
			c = h3_cache_read32(cache, at + 0x18);
			title->shadow[0] = (unsigned char)(c >> 16), title->shadow[1] = (unsigned char)(c >> 8), title->shadow[2] = (unsigned char)c;
			title->fade_in = h3_cache_readf(cache, at + 0x1C);
			title->up = h3_cache_readf(cache, at + 0x20);
			title->fade_out = h3_cache_readf(cache, at + 0x24);
			/* (times that are not numbers, or not a title's: none) */
			if (!(title->fade_in >= 0.0f && title->fade_in < 120.0f))
				title->fade_in = 0.0f;
			if (!(title->up >= 0.0f && title->up < 600.0f))
				title->up = 0.0f;
			if (!(title->fade_out >= 0.0f && title->fade_out < 120.0f))
				title->fade_out = 0.0f;
			if (h3ct_log())
			{
				char plain[H3CT_TEXT];

				h3ct_plain(plain, sizeof(plain), title->text);
				platform_log("h3 text: title %ld [%s] \"%s\" bounds %d %d %d %d justify %d %d font %d colour %d %d %d shadow %d %d %d times %.2f %.2f %.2f",
					i, title->name, plain, title->bounds[0], title->bounds[1], title->bounds[2], title->bounds[3], title->horizontal, title->vertical,
					title->font, title->color[0], title->color[1], title->color[2], title->shadow[0], title->shadow[1], title->shadow[2],
					(double)title->fade_in, (double)title->up, (double)title->fade_out);
			}
		}
		h3ct.title_count = i;
	}
	strings = h3_cache_reference(cache, scenario + H3CT_SCNR_OBJECTIVE_STRINGS);
	if (strings != NONE && h3_cache_unic_range(cache, strings, &first, &range))
	{
		for (i = 0; i < range && i < H3CT_MAXIMUM_OBJECTIVES; i++)
		{
			unsigned long id = 0;
			char const *text = h3_cache_locale_text_at(cache, first + i, &id);

			h3ct_wide(h3ct.objectives[i], H3CT_TEXT, text ? text : "");
			if (h3ct_log())
			{
				char plain[H3CT_TEXT];

				h3ct_plain(plain, sizeof(plain), h3ct.objectives[i]);
				platform_log("h3 text: objective %ld [%s] \"%s\"", i, h3_cache_string(cache, id), plain);
			}
		}
		h3ct.objective_count = i;
	}
	h3ct.loaded = TRUE;
	platform_log("h3 text: %s: %ld chapter titles, %ld objective lines", h3ct.map, h3ct.title_count, h3ct.objective_count);
}

/* a title by its name (a script's argument's text), or by its index where
the name is none of them; NONE: no such title */
long h3_campaign_text_title_named(char const *name, long index)
{
	long i;

	for (i = 0; name && name[0] && i < h3ct.title_count; i++)
	{
		if (!strcmp(h3ct.titles[i].name, name))
			return i;
	}
	return index >= 0 && index < h3ct.title_count ? index : NONE;
}

boolean h3_campaign_text_title_show(long title)
{
	if (title < 0 || title >= h3ct.title_count)
		return FALSE;
	h3ct.title = title;
	h3ct.title_start = game_time_get();
	return TRUE;
}

boolean h3_campaign_text_line_show(long title)
{
	if (title < 0 || title >= h3ct.title_count)
		return FALSE;
	h3ct.line = title;
	h3ct.line_start = game_time_get();
	return TRUE;
}

/* a title's words as plain text (the log's) */
char const *h3_campaign_text_title_words(long title)
{
	static char plain[H3CT_TEXT];

	plain[0] = 0;
	if (title >= 0 && title < h3ct.title_count)
		h3ct_plain(plain, sizeof(plain), h3ct.titles[title].text);
	return plain;
}

/* the primary objectives: known up to index, done up to index (a call
never takes one back), or all forgotten */
void h3_campaign_text_objectives(int what, long index)
{
	if (what == H3_CAMPAIGN_TEXT_OBJECTIVES_CLEAR)
		h3ct.now.shown_up_to = h3ct.now.finished_up_to = NONE;
	else if (what == H3_CAMPAIGN_TEXT_OBJECTIVES_SHOW && index > h3ct.now.shown_up_to)
		h3ct.now.shown_up_to = index;
	else if (what == H3_CAMPAIGN_TEXT_OBJECTIVES_FINISH && index > h3ct.now.finished_up_to)
		h3ct.now.finished_up_to = index;
}

long h3_campaign_text_objective_count(void)
{
	return h3ct.objective_count;
}

/* a primary objective's line (NULL: none), whether the mission has shown it
and whether it is done */
wchar_t const *h3_campaign_text_objective(long index, boolean *shown, boolean *finished)
{
	if (index < 0 || index >= h3ct.objective_count)
		return NULL;
	if (shown)
		*shown = index <= h3ct.now.shown_up_to;
	if (finished)
		*finished = index <= h3ct.now.finished_up_to;
	return h3ct.objectives[index];
}

char const *h3_campaign_text_objective_words(long index)
{
	static char plain[H3CT_TEXT];

	plain[0] = 0;
	if (index >= 0 && index < h3ct.objective_count)
		h3ct_plain(plain, sizeof(plain), h3ct.objectives[index]);
	return plain;
}

/* a navigation point raised over a cutscene flag (on), or taken down */
void h3_campaign_text_nav_point(boolean on, long flag, float const *position, float offset)
{
	int k, spare = NONE;

	for (k = 0; k < H3CT_MAXIMUM_NAV_POINTS; k++)
	{
		if (h3ct.now.nav_points[k].flag == flag)
			break;
		if (h3ct.now.nav_points[k].flag == NONE && spare == NONE)
			spare = k;
	}
	if (k == H3CT_MAXIMUM_NAV_POINTS)
		k = spare;
	if (k == NONE || flag < 0)
		return;
	if (!on)
	{
		h3ct.now.nav_points[k].flag = NONE;
		return;
	}
	h3ct.now.nav_points[k].flag = flag;
	h3ct.now.nav_points[k].position[0] = position[0];
	h3ct.now.nav_points[k].position[1] = position[1];
	h3ct.now.nav_points[k].position[2] = position[2];
	h3ct.now.nav_points[k].offset = offset;
}

/* a checkpoint keeps which objectives are known and done and the
navigation points raised; a revert puts
them back and takes what was showing off the screen */
void h3_campaign_text_checkpoint(boolean restore)
{
	if (restore)
	{
		h3ct.now = h3ct.checkpoint;
		h3ct.title = h3ct.line = NONE;
	}
	else
		h3ct.checkpoint = h3ct.now;
}

/* ---------- the network: a co-op joiner shows what the host's scripts raised

Only the host runs the mission's scripts, so a joiner's titles, objective
line, objectives and navigation points are the host's word, carried as
entries of the Halo 3 equipment's message (h3_equipment.c), 44 bytes each:
- kind 5, which 0: the state. Byte 2: bit 0 a chapter title is up, bit 1
  the objective line is up. 4: the title's entry, 8: the tick it began
  (the host's game time, which a joiner's follows), 12: the line's entry,
  16: the tick it began, 20: the objectives shown up to, 24: done up to
  (32 bits each, little endian; NONE -1);
- kind 6, which 1 to 16: navigation point which - 1. Byte 2's bit 0: raised.
  4: its cutscene flag, 8: its place (3 floats), 20: how far over it.
A machine with none of a level's text (a multiplayer level) tells none.
HALO_H3_CAMPAIGN_TEXT_NET=0: nothing told or followed. */

enum
{
	H3CT_NET_STATE = 5,
	H3CT_NET_NAV_POINT = 6,
	H3CT_NET_ENTRY_SIZE = 44
};

static boolean h3ct_net_on(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_CAMPAIGN_TEXT_NET") && !atoi(getenv("HALO_H3_CAMPAIGN_TEXT_NET")) ? 0 : 1;
	return wanted > 0;
}

static void h3ct_net_put32(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)value, bytes[1] = (unsigned char)(value >> 8);
	bytes[2] = (unsigned char)(value >> 16), bytes[3] = (unsigned char)(value >> 24);
}

static long h3ct_net_get32(unsigned char const *bytes)
{
	return (long)(int)((unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) | ((unsigned long)bytes[2] << 16) |
		((unsigned long)bytes[3] << 24));
}

static void h3ct_net_put_real(unsigned char *bytes, float value)
{
	unsigned long bits = 0;

	memcpy(&bits, &value, 4);
	h3ct_net_put32(bytes, bits);
}

static float h3ct_net_get_real(unsigned char const *bytes)
{
	unsigned long bits = (unsigned long)h3ct_net_get32(bytes) & 0xFFFFFFFFUL;
	float value;

	memcpy(&value, &bits, 4);
	return value;
}

/* (the host) entry 'which' of the text the scripts raised (0 the state, 1
to H3CT_MAXIMUM_NAV_POINTS a navigation point's place); FALSE: none to tell */
boolean h3_campaign_text_net_entry(int which, unsigned char *entry)
{
	if (!h3ct_net_on() || !h3ct.loaded || (!h3ct.title_count && !h3ct.objective_count) || which < 0 ||
		which > H3CT_MAXIMUM_NAV_POINTS)
	{
		return FALSE;
	}
	memset(entry, 0, H3CT_NET_ENTRY_SIZE);
	entry[1] = (unsigned char)which;
	if (which == 0)
	{
		entry[0] = H3CT_NET_STATE;
		entry[2] = (unsigned char)((h3ct.title != NONE ? 1 : 0) | (h3ct.line != NONE ? 2 : 0));
		h3ct_net_put32(entry + 4, (unsigned long)h3ct.title);
		h3ct_net_put32(entry + 8, (unsigned long)(h3ct.title != NONE ? h3ct.title_start : 0));
		h3ct_net_put32(entry + 12, (unsigned long)h3ct.line);
		h3ct_net_put32(entry + 16, (unsigned long)(h3ct.line != NONE ? h3ct.line_start : 0));
		h3ct_net_put32(entry + 20, (unsigned long)h3ct.now.shown_up_to);
		h3ct_net_put32(entry + 24, (unsigned long)h3ct.now.finished_up_to);
	}
	else
	{
		int k = which - 1;

		entry[0] = H3CT_NET_NAV_POINT;
		entry[2] = h3ct.now.nav_points[k].flag != NONE ? 1 : 0;
		h3ct_net_put32(entry + 4, (unsigned long)h3ct.now.nav_points[k].flag);
		if (h3ct.now.nav_points[k].flag != NONE)
		{
			h3ct_net_put_real(entry + 8, h3ct.now.nav_points[k].position[0]);
			h3ct_net_put_real(entry + 12, h3ct.now.nav_points[k].position[1]);
			h3ct_net_put_real(entry + 16, h3ct.now.nav_points[k].position[2]);
			h3ct_net_put_real(entry + 20, h3ct.now.nav_points[k].offset);
		}
	}
	return TRUE;
}

/* (a joiner) the host's word on the text: this machine shows the same */
void h3_campaign_text_net_told(unsigned char const *entry)
{
	if (!h3ct_net_on() || !h3ct.loaded)
		return;
	if (entry[0] == H3CT_NET_STATE && entry[1] == 0)
	{
		long title = h3ct_net_get32(entry + 4), line = h3ct_net_get32(entry + 12);
		long shown = h3ct_net_get32(entry + 20), finished = h3ct_net_get32(entry + 24);

		/* (a title or line told before, from the same start, goes on fading as it was here, and one over here stays
		over until the host raises another) */
		if ((entry[2] & 1) && title >= 0 && title < h3ct.title_count)
		{
			long start = h3ct_net_get32(entry + 8);

			if (start != h3ct.told_title_start || title != h3ct.told_title)
			{
				h3ct.told_title = title;
				h3ct.told_title_start = start;
				platform_log("h3 text: the host's chapter title %s at tick %ld", h3ct.titles[title].name, start);
				h3ct.title = title;
				h3ct.title_start = start;
			}
		}
		else if (!(entry[2] & 1))
			h3ct.title = h3ct.told_title = NONE;
		if ((entry[2] & 2) && line >= 0 && line < h3ct.title_count)
		{
			long start = h3ct_net_get32(entry + 16);

			if (start != h3ct.told_line_start || line != h3ct.told_line)
			{
				h3ct.told_line = line;
				h3ct.told_line_start = start;
				platform_log("h3 text: the host's objective line %s at tick %ld", h3ct.titles[line].name, start);
				h3ct.line = line;
				h3ct.line_start = start;
			}
		}
		else if (!(entry[2] & 2))
			h3ct.line = h3ct.told_line = NONE;
		if (shown != h3ct.now.shown_up_to || finished != h3ct.now.finished_up_to)
			platform_log("h3 text: the host's objectives: shown up to %ld, done up to %ld", shown, finished);
		h3ct.now.shown_up_to = shown >= NONE && shown < H3CT_MAXIMUM_OBJECTIVES ? shown : NONE;
		h3ct.now.finished_up_to = finished >= NONE && finished < H3CT_MAXIMUM_OBJECTIVES ? finished : NONE;
	}
	else if (entry[0] == H3CT_NET_NAV_POINT && entry[1] >= 1 && entry[1] <= H3CT_MAXIMUM_NAV_POINTS)
	{
		int k = entry[1] - 1;
		long flag = (entry[2] & 1) ? h3ct_net_get32(entry + 4) : NONE;

		if (flag != h3ct.now.nav_points[k].flag)
			platform_log("h3 text: the host's navigation point %d: %s (flag %ld)", k, flag != NONE ? "raised" : "taken down", flag);
		h3ct.now.nav_points[k].flag = flag;
		if (flag != NONE)
		{
			h3ct.now.nav_points[k].position[0] = h3ct_net_get_real(entry + 8);
			h3ct.now.nav_points[k].position[1] = h3ct_net_get_real(entry + 12);
			h3ct.now.nav_points[k].position[2] = h3ct_net_get_real(entry + 16);
			h3ct.now.nav_points[k].offset = h3ct_net_get_real(entry + 20);
		}
	}
}

/* ---------- private code: a chapter title drawn

As measured on a 720-line screen: one line, ending 96 pixels in from the
right edge (92.5% of the width), its baseline 47.6 pixels above the bottom;
the title's font at 1.09 times its size (capitals 22 pixels tall), each pen
step the glyph's advance at that size and 1.3 pixels more. A white title
reads 204 at full strength: its colour is written 0.68 times itself through
the HUD's colour write, and it fades in that written value, not on the
screen's bytes. Nothing shows in the call's own update; from the next the
alpha is the least of the updates since the call over the fade in's, the
updates left over the fade out's, and 1, the title gone its up time and
fade out after the call (retail's 1 s, 4 s, 1 s: 30 updates in, full for
90, 30 out).

The titles' bounds are empty in every retail mission, so the place above is
the default one; a title whose bounds are not empty is drawn in them, on a
1280 by 720 canvas scaled to the screen (INFERRED: nothing to measure).
The shadow: the title's own shadow colour a pixel down and right (INFERRED:
retail's is black on a black bar).
Without Halo 3's fonts (MCC's files have none) this port's small-text face
stands in, sized to capitals as tall: STAND-IN. */

#define H3CT_TITLE_RIGHT 1185.0f
#define H3CT_TITLE_BASELINE 672.4f
#define H3CT_TITLE_SIZE 1.09f
#define H3CT_TITLE_STEP 1.3f
#define H3CT_TITLE_STORED 0.68f

/* a title's alpha n updates after its call (over: it is gone) */
static float h3ct_title_alpha(struct h3ct_title const *title, long n, boolean *over)
{
	float fade_in = title->fade_in * 30.0f, fade_out = title->fade_out * 30.0f, end = (title->up + title->fade_out) * 30.0f;
	float alpha = 1.0f;

	*over = (float)n >= end;
	if (n <= 0 || *over)
		return 0.0f;
	if (fade_in > 0.0f && (float)n / fade_in < alpha)
		alpha = (float)n / fade_in;
	if (fade_out > 0.0f && (end - (float)n) / fade_out < alpha)
		alpha = (end - (float)n) / fade_out;
	return alpha;
}

/* a colour at an alpha as the screen shows it over black - the HUD's colour
write of the stored colour times the alpha - as a colour at full strength
and the alpha that takes it there */
static pixel32 h3ct_title_color(unsigned char const *rgb, float alpha)
{
	float full[3], most = 0.0f, faded;
	int k, top = 0;

	for (k = 0; k < 3; k++)
	{
		full[k] = H3CT_TITLE_STORED * (float)rgb[k] / 255.0f;
		if (full[k] > full[top])
			top = k;
	}
	most = h3_hud_parts_encode(full[top]);
	faded = most > 0.0f ? h3_hud_parts_encode(full[top] * alpha) / most : alpha;
	return ((pixel32)(255.0f * (faded > 1.0f ? 1.0f : faded) + 0.5f) << 24) | ((pixel32)(255.0f * h3_hud_parts_encode(full[0]) + 0.5f) << 16) |
		((pixel32)(255.0f * h3_hud_parts_encode(full[1]) + 0.5f) << 8) | (pixel32)(255.0f * h3_hud_parts_encode(full[2]) + 0.5f);
}

/* a letter's pen advance in its font's pixels; narrow: what the text
drawing's width is to be multiplied by to draw it as wide as the font has
it (the drawing widens Halo 3's fonts; this port's own face is as it is) */
static float h3ct_advance(short font, wchar_t letter, float *narrow)
{
	struct h3_font_glyph glyph;
	float measure = h3_font_measure(font, &letter, 1);

	if (narrow)
		*narrow = 1.0f;
	if (font == H3_FONT_OURS || !h3_font_glyph(font, letter, &glyph) || glyph.advance <= 0 || measure <= 0.0f)
		return measure;
	if (narrow)
		*narrow = (float)glyph.advance / measure;
	return (float)glyph.advance;
}

static void h3ct_title_draw(struct h3ct_title const *title, float alpha)
{
	float height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	float width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float unit = height / 720.0f, size = H3CT_TITLE_SIZE * unit, step = H3CT_TITLE_STEP * unit, line_height;
	float left, right, top, bottom, y;
	boolean bounded = title->bounds[3] > title->bounds[1] && title->bounds[2] > title->bounds[0];
	short font = title->font >= 0 && title->font <= 10 ? title->font : 4;
	wchar_t const *lines[H3CT_MAXIMUM_LINES];
	long lengths[H3CT_MAXIMUM_LINES], line_count = 0, k, c;
	wchar_t const *p = title->text;
	pixel32 color, shadow;

	if (height < 16.0f || alpha <= 0.0f || !title->text[0])
		return;
	/* (the title's own font where the files have Halo 3's fonts and it has the letters) */
	for (c = 0; h3_font_ready() && title->text[c]; c++)
	{
		if (title->text[c] != ' ' && title->text[c] != '\n' && !h3_font_has(font, title->text[c]))
			break;
	}
	if (!h3_font_ready() || title->text[c])
	{
		if (!h3_font_has(H3_FONT_OURS, L'A'))
			return;
		/* (capitals as tall as the title's own would be: conduit-23's are 20 font pixels, this face's 11) */
		size *= 20.0f / 11.0f;
		font = H3_FONT_OURS;
	}
	while (*p && line_count < H3CT_MAXIMUM_LINES)
	{
		wchar_t const *end = wcschr(p, L'\n');

		lines[line_count] = p;
		lengths[line_count++] = end ? (long)(end - p) : (long)wcslen(p);
		if (!end)
			break;
		p = end + 1;
	}
	line_height = (float)(h3_font_ascent(font) + h3_font_descent(font)) * size;
	if (bounded)
	{
		/* (the 16:9 canvas kept about the screen's middle) */
		left = 0.5f * width + ((float)title->bounds[1] - 640.0f) * unit;
		right = 0.5f * width + ((float)title->bounds[3] - 640.0f) * unit;
		top = (float)title->bounds[0] * unit;
		bottom = (float)title->bounds[2] * unit;
		y = title->vertical == 3 ? bottom - line_height * (float)line_count :
			title->vertical == 2 ? 0.5f * (top + bottom - line_height * (float)line_count) : top;
		y += (float)h3_font_ascent(font) * size;
	}
	else
	{
		left = 0.5f * width + (1280.0f - H3CT_TITLE_RIGHT - 640.0f) * unit;
		right = 0.5f * width + (H3CT_TITLE_RIGHT - 640.0f) * unit;
		/* (the last line's baseline at the measured place, the others above it) */
		y = H3CT_TITLE_BASELINE * unit - line_height * (float)(line_count - 1);
	}
	color = h3ct_title_color(title->color, alpha);
	shadow = h3ct_title_color(title->shadow, alpha);
	for (k = 0; k < line_count; k++)
	{
		float measure = 0.0f, x, baseline = y + line_height * (float)k;

		for (c = 0; c < lengths[k]; c++)
			measure += h3ct_advance(font, lines[k][c], NULL) * size + step;
		x = title->horizontal == 1 ? right - measure : title->horizontal == 2 ? 0.5f * (left + right - measure) : left;
		for (c = 0; c < lengths[k]; c++)
		{
			float narrow = 1.0f, advance = h3ct_advance(font, lines[k][c], &narrow);
			/* (the glyph as wide as the font has it: the text drawing's own widening taken back about the pen) */
			float matrix[6] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };

			matrix[0] = narrow;
			matrix[2] = (x + unit) * (1.0f - narrow);
			h3_font_transform(matrix);
			h3_font_draw(font, lines[k] + c, 1, x + unit, baseline + unit, size, shadow, 0);
			matrix[2] = x * (1.0f - narrow);
			h3_font_transform(matrix);
			h3_font_draw(font, lines[k] + c, 1, x, baseline, size, color, 0);
			x += advance * size + step;
		}
		h3_font_transform(NULL);
	}
}

/* ---------- public code: what the HUD draws */

/* (h3_hud.c, the HUD's "campaign_objectives" collection) whether the
objective line is up - from the update after its call for its entry's up
time, as measured: the collection's own animations fade it in then and out
after - and its words, kept while it fades out */
boolean h3_campaign_text_line(wchar_t const **words)
{
	long n;

	if (words)
		*words = NULL;
	if (!h3ct.loaded || h3ct.line == NONE || !h3ct_drawn())
		return FALSE;
	n = game_time_get() - h3ct.line_start;
	/* (the game's time went back, or the line and its fade out are long over) */
	if (n < 0 || (float)n > h3ct.titles[h3ct.line].up * 30.0f + 90.0f)
	{
		h3ct.line = NONE;
		return FALSE;
	}
	if (words)
		*words = h3ct.titles[h3ct.line].text;
	return n >= 1 && (float)n <= h3ct.titles[h3ct.line].up * 30.0f + 1.0f;
}

/* (the HUD's draw, h3_hud_messages.c) the title and the objective line that show */
void h3_campaign_text_draw(short local_player_index)
{
	long now;
	boolean over;

	if (h3ct.loaded && h3ct_drawn())
	{
		int k;

		for (k = 0; k < H3CT_MAXIMUM_NAV_POINTS; k++)
		{
			if (h3ct.now.nav_points[k].flag != NONE)
			{
				real_point3d point;

				point.x = h3ct.now.nav_points[k].position[0];
				point.y = h3ct.now.nav_points[k].position[1];
				point.z = h3ct.now.nav_points[k].position[2] + h3ct.now.nav_points[k].offset;
				h3_hud_waypoints_point(local_player_index, &point);
			}
		}
	}
	if (!h3ct.loaded || h3ct.title == NONE)
		return;
	now = game_time_get();
	/* (the game's time went back - a new game, a revert: nothing shows) */
	if (now < h3ct.title_start)
	{
		h3ct.title = NONE;
		return;
	}
	{
		float alpha = h3ct_title_alpha(&h3ct.titles[h3ct.title], now - h3ct.title_start, &over);

		if (over)
			h3ct.title = NONE;
		else if (h3ct_drawn())
			h3ct_title_draw(&h3ct.titles[h3ct.title], alpha);
	}
}
