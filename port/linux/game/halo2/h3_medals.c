/*
H3_MEDALS.C

A Halo 3 multiplayer level's events, medals and announcer (h3_medals.h).

What is read, from the player's own map with h3_cache.c (MCC's layout; an
Xbox 360 map's the same once translated; offsets as the public Assembly
plugins give them, checked on both sets of files):

- the multiplayer globals (mulg): its runtime block (0xC, 0x228 an element)
  holds the event lists - general 0x88, flavor 0x94, slayer 0xA0, capture
  the flag 0xAC, oddball 0xB8, king of the hill 0xC4, vip 0xD0, juggernaut
  0xDC, territories 0xE8, assault 0xF4, infection 0x100 - 0x104 an event:
  flags at 0 (bit 1: no text), the event's number at 4, its audience at 6
  (cause player, cause team, effect player, effect team, all), its display
  string id at 0x10, the medal it awards (a string id) at 0x14, the
  English sound's reference at 0x34. The strings are the runtime block's
  "in game text" list's (0x60), English, from the map's localization
  section (h3_cache_locale_text); the players' and teams' names are put in
  for #cause_player, #effect_player, #cause_team and #effect_team.
- the HUD globals (chgd): its first skin's medal sheet (a bitmap, 0x15C)
  and medal names (0x16C, a string id each; each one's words the map's
  English strings', h3_medals_words). A medal's number is its place
  in that list, its picture the sheet's sequence of that number. The medal
  scale and width are the skin's first attributes' (0x74: 0x4C, 0x50).

A map lists its own medals (MCC's files 114, the Xbox 360's 56), so the set
is the map's: an event names its medal by string id and the count is kept
under that medal's place in the map's list.

Which events a kill raises is this engine's reading of Halo 3's published
medal rules (the game's manual and Bungie's medal list), not a
decompilation's:
- the kill's line by its kind: a stuck grenade, a melee (from behind: an
  assassination), a vehicle's (a splatter), a sniper's, a laser's, a
  flamethrower's, a fall, no one's, a suicide, a betrayal;
- the kind's medal; the chain's (kills each within four seconds of the
  last: this engine's multiple_kills) from 2 to 10; the spree's (kills
  without dying) at 5, 10, 15, 20, 25 and 30; the weapon sprees' at 5 and
  10 kills without dying with a sniper rifle, a shotgun, the sword, or by
  splatter; a spree of 5 or more ended (the dead player's); a kill made
  while dead; in a team game, four or more in a chain that leave the other
  team with no one alive; the flag's and the ball's carrier kills.
Not raised (stated): Perfection, Bulltrue, Hijack and Skyjack, Wheelman,
the juggernaut's, VIP's and infection's, and the hill's.

The announcer's line is the event's sound, played from the level's map
(h3_sound1.c): one after another, five waiting at most. MCC's maps keep
their sounds outside the map, which h3_sound1.c does not read: the lines
are silent there.

Counted on every machine from the kills it is told (a joiner is told the
host's killer of each death, network_distributed.c); the host's counts are
not sent, so a joiner's can differ where it missed a kill.

HALO_H3_MEDALS=0: none of it (Halo CE's lines, as before).
HALO_H3_MEDAL_LOG=1: each event and medal in the log.
*/

/* ---------- headers */

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "interface/hud_messaging.h"
#include "items/weapons.h"
#include "memory/data.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include "h3_cache.h"
#include "h3_level.h"
#include "h3_medals.h"
#include "h3_results.h"
#include "h3_sound1.h"
#include "h3_spartan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	H3M_EVENTS = 384,
	H3M_TEXT = 96,
	H3M_SOUND = 96,
	H3M_NAME = 48,
	H3M_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3M_LOCAL_PLAYERS = 4,
	H3M_ANNOUNCER_LINES = 5,
	/* how long a medal shows on the HUD, in ticks (this engine's choice) */
	H3M_SHOWN_TICKS = 4 * 30,

	/* the event lists, in the runtime block's order */
	H3M_KIND_GENERAL = 0,
	H3M_KIND_FLAVOR,
	H3M_KIND_SLAYER,
	H3M_KIND_CTF,
	H3M_KIND_ODDBALL,
	H3M_KIND_KING,
	H3M_KIND_VIP,
	H3M_KIND_JUGGERNAUT,
	H3M_KIND_TERRITORIES,
	H3M_KIND_ASSAULT,
	H3M_KIND_INFECTION,
	H3M_KINDS,

	H3M_AUDIENCE_CAUSE_PLAYER = 0,
	H3M_AUDIENCE_CAUSE_TEAM,
	H3M_AUDIENCE_EFFECT_PLAYER,
	H3M_AUDIENCE_EFFECT_TEAM,
	H3M_AUDIENCE_ALL,

	/* the general events used here (the list's own numbers: each entry's
	display string id names it) */
	H3M_GENERAL_KILL = 0,
	H3M_GENERAL_SUICIDE = 1,
	H3M_GENERAL_KILL_TEAMMATE = 2,
	H3M_GENERAL_KILLED_BY_UNKNOWN = 13,
	H3M_GENERAL_KILL_FALLING = 35,
	H3M_GENERAL_KILL_COLLISION = 36,
	H3M_GENERAL_KILL_MELEE = 37,
	H3M_GENERAL_KILL_FLAG_CARRIER = 40,
	H3M_GENERAL_KILL_BOMB_CARRIER = 41,
	H3M_GENERAL_KILL_STICKY = 42,
	H3M_GENERAL_KILL_SNIPER = 43,
	H3M_GENERAL_KILL_SNEAK_MELEE = 44,
	H3M_GENERAL_KILL_DEAD_PLAYER = 51,
	H3M_GENERAL_KILL_LASER = 54,
	H3M_GENERAL_KILL_FLAME = 55,

	/* the flavor events */
	H3M_FLAVOR_EXTERMINATION = 0,
	H3M_FLAVOR_MULTIKILL_2 = 2,
	H3M_FLAVOR_MULTIKILL_10 = 10,
	H3M_FLAVOR_SPREE_5 = 11,
	H3M_FLAVOR_SNIPER_5 = 17,
	H3M_FLAVOR_SHOTGUN_5 = 19,
	H3M_FLAVOR_SPLATTER_5 = 21,
	H3M_FLAVOR_SWORD_5 = 23,
	H3M_FLAVOR_SPLATTER = 34,
	H3M_FLAVOR_FROM_THE_GRAVE = 37,
	H3M_FLAVOR_BROKE_SPREE = 38,
	H3M_FLAVOR_LASER = 39,
	H3M_FLAVOR_STICKY = 40,
	H3M_FLAVOR_SNIPER = 41,
	H3M_FLAVOR_ASSASSIN = 42,
	H3M_FLAVOR_BEAT_DOWN = 43,
	H3M_FLAVOR_FLAME = 44,
	H3M_FLAVOR_BOMB_PLANTED = 46,
	H3M_FLAVOR_KILLED_BOMB_CARRIER = 47,
	H3M_FLAVOR_ODDBALL_KILL = 50,
	H3M_FLAVOR_FLAG_SCORE = 51,
	H3M_FLAVOR_KILLED_FLAG_CARRIER = 52,
	H3M_FLAVOR_FLAG_KILL = 53,

	/* this engine's damage categories (damage_effect_definitions.h's order) */
	H3M_DAMAGE_FALLING = 1,
	H3M_DAMAGE_SNIPER = 5,
	H3M_DAMAGE_MELEE = 6,
	H3M_DAMAGE_FLAME = 7,
	H3M_DAMAGE_VEHICLE = 9,
	H3M_DAMAGE_SHOTGUN = 12,

	/* a kill's weapon, for the weapon sprees */
	H3M_WEAPON_OTHER = 0,
	H3M_WEAPON_SNIPER,
	H3M_WEAPON_SHOTGUN,
	H3M_WEAPON_SWORD,
	H3M_WEAPON_LASER,
	H3M_WEAPON_FLAME,
	H3M_WEAPON_SPLATTER,
	H3M_WEAPONS,
};

/* ---------- structures */

struct h3m_event
{
	unsigned char kind, audience;
	short event;
	unsigned short flags;
	short medal;                    /* (NONE: none) */
	wchar_t text[H3M_TEXT];         /* ("" none) */
	char sound[H3M_SOUND];          /* (the sound's tag name; "" none) */
};

struct h3m_player
{
	unsigned char counts[H3_MEDALS_MAXIMUM];
	/* the kills since the last death with each weapon kind */
	short weapon_kills[H3M_WEAPONS];
	short spree_last;               /* (kills in a row at the last tick) */
};

/* ---------- globals */

static struct
{
	boolean tried, loaded;
	long scenario_index;
	unsigned long generation;

	long event_count;
	struct h3m_event events[H3M_EVENTS];
	wchar_t team_names[2][32];

	long medal_count;
	char medal_names[H3_MEDALS_MAXIMUM][H3M_NAME];
	/* each medal's name in words, the level map's own English ("Beat Down"; "" none found) */
	char medal_words[H3_MEDALS_MAXIMUM][H3M_NAME];
	unsigned char *sprites[H3_MEDALS_MAXIMUM];
	long sprite_width[H3_MEDALS_MAXIMUM], sprite_height[H3_MEDALS_MAXIMUM];
	boolean layout_known;
	float medal_scale, medal_width;

	struct h3m_player players[H3M_PLAYERS];

	struct
	{
		long count;
		short medals[H3_MEDALS_SHOWN];
		long ticks[H3_MEDALS_SHOWN];
	} shown[H3M_LOCAL_PLAYERS];

	char lines[H3M_ANNOUNCER_LINES][H3M_SOUND];
	long line_count;
	long busy_until;
} h3m;

extern unsigned long halo_map_generation;
void platform_log(char const *format, ...);
boolean h3_hud_messages_line(short local_player_index, wchar_t const *text, long entry);

/* ---------- private code */

static boolean h3m_log(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_MEDAL_LOG") && atoi(getenv("HALO_H3_MEDAL_LOG")) ? 1 : 0;
	return wanted > 0;
}

static void h3m_discard(void)
{
	long k;

	for (k = 0; k < H3_MEDALS_MAXIMUM; k++)
	{
		if (h3m.sprites[k])
			free(h3m.sprites[k]);
		h3m.sprites[k] = NULL;
	}
	h3m.event_count = 0;
	h3m.medal_count = 0;
	memset(h3m.medal_words, 0, sizeof(h3m.medal_words));
	h3m.layout_known = FALSE;
	h3m.loaded = FALSE;
}

/* UTF-8 as the game's characters (Halo 3's private-use glyphs, its font's
pictures, left out: this engine's message font has none of them) */
static void h3m_wide(wchar_t *out, long size, char const *in)
{
	unsigned char const *p = (unsigned char const *)in;
	long n = 0;

	while (p && *p && n < size - 1)
	{
		unsigned long c = *p++;

		if (c >= 0xF0)
		{
			while ((*p & 0xC0) == 0x80)
				p++;
			continue;
		}
		if (c >= 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80)
			c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
		else if (c >= 0xC0 && (p[0] & 0xC0) == 0x80)
			c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
		else if (c >= 0x80)
			continue;
		if (c >= 0xE000 && c < 0xF900)
			continue;
		if (c == '\r' || c == '\n')
			c = ' ';
		if (c == ' ' && n == 0)
			continue;
		out[n++] = (wchar_t)c;
	}
	out[n] = 0;
}

static long h3m_medal_named(char const *name)
{
	long k;

	if (!name || !name[0])
		return NONE;
	for (k = 0; k < h3m.medal_count; k++)
	{
		if (!strcmp(h3m.medal_names[k], name))
			return k;
	}
	return NONE;
}

/* the medal sheet's sprites: sequence k's first sprite's rectangle (a
bitmap's sequences at 0x54, 0x40 each; a sequence's sprites at 0x34, 0x20
each, left right top bottom at 8 - as h3_hud.c's sprites) */
static void h3m_sprites_read(struct h3_cache *cache, long bitmap_tag)
{
	struct h3_cache_tag t;
	unsigned char *pixels = NULL;
	unsigned long width = 0, height = 0, sequences = 0;
	long sequence_count = 0, k, made = 0;

	if (bitmap_tag == NONE || !h3_cache_tag_get(cache, bitmap_tag, &t) || t.group_tag != 'bitm')
		return;
	h3_bitmaps_read_rgba(cache, &bitmap_tag, 1, &pixels, &width, &height);
	if (!pixels)
	{
		platform_log("h3 medals: the medal sheet %s was not read: no pictures", h3_cache_tag_name(cache, bitmap_tag));
		return;
	}
	if (h3_cache_block(cache, t.address + 0x54, 0x40, &sequence_count, &sequences))
	{
		for (k = 0; k < sequence_count && k < h3m.medal_count; k++)
		{
			long sprite_count = 0, x0, x1, y0, y1, y;
			unsigned long sprites = 0;
			float rect[4];
			unsigned char const *p;

			if (!h3_cache_block(cache, sequences + 0x40 * (unsigned long)k + 0x34, 0x20, &sprite_count, &sprites) || sprite_count < 1 ||
				!(p = h3_cache_at(cache, sprites, 0x20)))
			{
				continue;
			}
			memcpy(rect, p + 8, sizeof(rect));
			x0 = (long)(rect[0] * (float)width + 0.5f);
			x1 = (long)(rect[1] * (float)width + 0.5f);
			y0 = (long)(rect[2] * (float)height + 0.5f);
			y1 = (long)(rect[3] * (float)height + 0.5f);
			if (x0 < 0 || y0 < 0 || x1 > (long)width || y1 > (long)height || x1 <= x0 || y1 <= y0 || x1 - x0 > 512 || y1 - y0 > 512)
				continue;
			h3m.sprites[k] = malloc((size_t)(x1 - x0) * (size_t)(y1 - y0) * 4);
			if (!h3m.sprites[k])
				continue;
			h3m.sprite_width[k] = x1 - x0;
			h3m.sprite_height[k] = y1 - y0;
			for (y = 0; y < y1 - y0; y++)
				memcpy(h3m.sprites[k] + 4 * y * (x1 - x0), pixels + 4 * ((y0 + y) * (long)width + x0), (size_t)(x1 - x0) * 4);
			made++;
		}
	}
	h3_bitmap_free(pixels);
	platform_log("h3 medals: %s: %ld of its %ld pictures taken for the %ld medals", h3_cache_tag_name(cache, bitmap_tag), made, sequence_count,
		h3m.medal_count);
}

/* (h3_medals.h) the medal's name's string id, by kind: the medal names - the mainmenu's, a level map's (and their
"..._description" strings) - are under the medal's own id without "medal_" ("medal_bash_kill": "bash_kill") or a
form of it - the multiple kills' word ("multikill_2": "multiple_kill_2"), a spree's count first
("kill_spree_10": "10_kills_in_a_row"), a weapon spree's "kill" ("sniper_5": "sniper_kill_5"),
no "_player" at its end ("deadplayer_kill_player": "deadplayer_kill"). "" none of that kind */
void h3_medals_name_id(char const *medal_id, int kind, char *out, size_t size)
{
	char const *base = strncmp(medal_id, "medal_", 6) ? medal_id : medal_id + 6, *digits;
	size_t length = strlen(base);

	out[0] = 0;
	digits = strrchr(base, '_');
	switch (kind)
	{
	case 0:
		snprintf(out, size, "%s", base);
		break;
	case 1:
		if (!strncmp(base, "multikill_", 10))
			snprintf(out, size, "multiple_kill_%s", base + 10);
		break;
	case 2:
		if (!strncmp(base, "kill_spree_", 11))
			snprintf(out, size, "%s_kills_in_a_row", base + 11);
		break;
	case 3:
		if (digits && digits[1] >= '0' && digits[1] <= '9' && !strstr(base, "kill"))
			snprintf(out, size, "%.*s_kill%s", (int)(digits - base), base, digits);
		break;
	case 4:
		if (length > 7 && !strcmp(base + length - 7, "_player"))
			snprintf(out, size, "%.*s", (int)(length - 7), base);
		break;
	}
}

/* (h3m_read) a medal's name in words from the map's English strings: its string id's own, else a form of it (above:
"medal_bash_kill": "bash_kill", "Beat Down"), on both sets of files */
static void h3m_medal_words_read(struct h3_cache *cache, long medal, unsigned long string_id)
{
	char const *text = h3_cache_locale_text(cache, string_id, 0, 0);
	int kind;

	for (kind = 0; kind < H3_MEDALS_NAME_KINDS && (!text || !text[0]); kind++)
	{
		char id[64];

		h3_medals_name_id(h3m.medal_names[medal], kind, id, sizeof(id));
		string_id = id[0] ? h3_cache_string_id(cache, id) : 0;
		text = string_id ? h3_cache_locale_text(cache, string_id, 0, 0) : NULL;
	}
	if (text && text[0] && strlen(text) < sizeof(h3m.medal_words[medal]))
		snprintf(h3m.medal_words[medal], sizeof(h3m.medal_words[medal]), "%s", text);
}

static void h3m_read(struct h3_cache *cache)
{
	static unsigned short const lists[H3M_KINDS] = { 0x88, 0x94, 0xA0, 0xAC, 0xB8, 0xC4, 0xD0, 0xDC, 0xE8, 0xF4, 0x100 };
	long hud = h3_cache_find_tag(cache, 'chgd', NULL), globals = h3_cache_find_tag(cache, 'mulg', NULL);
	struct h3_cache_tag t;
	long count, kind, k, first = 0, range = 0, with_text = 0, with_sound = 0, with_medal = 0;
	unsigned long skins, names, runtime, elements;

	/* the medals: their names, their sheet */
	if (hud != NONE && h3_cache_tag_get(cache, hud, &t) && h3_cache_block(cache, t.address, 0x1C8, &count, &skins) && count > 0)
	{
		long sheet = h3_cache_reference(cache, skins + 0x15C), attribute_count;
		unsigned long attributes;

		if (h3_cache_block(cache, skins + 0x16C, 4, &count, &names))
		{
			long worded = 0;

			for (k = 0; k < count && k < H3_MEDALS_MAXIMUM; k++)
			{
				unsigned long id = h3_cache_read32(cache, names + 4 * (unsigned long)k);

				snprintf(h3m.medal_names[k], sizeof(h3m.medal_names[k]), "%s", h3_cache_string(cache, id));
				h3m_medal_words_read(cache, k, id);
				worded += h3m.medal_words[k][0] != 0;
			}
			h3m.medal_count = k;
			platform_log("h3 medals: %s: %ld of %ld medals named in the map's own words", h3_cache_name(cache), worded, k);
		}
		if (h3_cache_block(cache, skins + 0x74, 0x60, &attribute_count, &attributes) && attribute_count > 0)
		{
			h3m.medal_scale = h3_cache_readf(cache, attributes + 0x4C);
			h3m.medal_width = h3_cache_readf(cache, attributes + 0x50);
			h3m.layout_known = h3m.medal_scale > 0.05f && h3m.medal_scale < 8.0f && h3m.medal_width > 1.0f && h3m.medal_width < 512.0f;
		}
		h3m_sprites_read(cache, sheet);
	}
	/* the events */
	if (globals == NONE || !h3_cache_tag_get(cache, globals, &t) || !h3_cache_block(cache, t.address + 0xC, 0x228, &count, &runtime) || count < 1)
	{
		platform_log("h3 medals: %s: no multiplayer globals: no events", h3_cache_name(cache));
		return;
	}
	h3_cache_unic_range(cache, h3_cache_reference(cache, runtime + 0x60), &first, &range);
	for (kind = 0; kind < H3M_KINDS; kind++)
	{
		if (!h3_cache_block(cache, runtime + lists[kind], 0x104, &count, &elements))
			continue;
		for (k = 0; k < count && h3m.event_count < H3M_EVENTS; k++)
		{
			unsigned long at = elements + 0x104 * (unsigned long)k;
			unsigned char const *e = h3_cache_at(cache, at, 0x40);
			struct h3m_event *event = &h3m.events[h3m.event_count];
			unsigned long display, medal;
			char const *text;
			long sound;

			if (!e)
				break;
			memset(event, 0, sizeof(*event));
			event->kind = (unsigned char)kind;
			event->flags = (unsigned short)(e[0] | (e[1] << 8));
			event->event = (short)(e[4] | (e[5] << 8));
			event->audience = e[6];
			display = (unsigned long)e[0x10] | (unsigned long)e[0x11] << 8 | (unsigned long)e[0x12] << 16 | (unsigned long)e[0x13] << 24;
			medal = (unsigned long)e[0x14] | (unsigned long)e[0x15] << 8 | (unsigned long)e[0x16] << 16 | (unsigned long)e[0x17] << 24;
			event->medal = (short)h3m_medal_named(medal ? h3_cache_string(cache, medal) : NULL);
			if (!(event->flags & 2) && (text = h3_cache_locale_text(cache, display, first, range)) != NULL)
				h3m_wide(event->text, H3M_TEXT, text);
			sound = h3_cache_reference(cache, at + 0x34);
			if (sound != NONE)
				snprintf(event->sound, sizeof(event->sound), "%s", h3_cache_tag_name(cache, sound));
			with_text += event->text[0] != 0;
			with_sound += event->sound[0] != 0;
			with_medal += event->medal != NONE;
			h3m.event_count++;
		}
	}
	/* (the teams' names: the multiplayer text's, by their string ids' names) */
	h3m.team_names[0][0] = h3m.team_names[1][0] = 0;
	platform_log("h3 medals: %s: %ld events (%ld with text, %ld with a sound, %ld with a medal), %ld medals (scale %.2f, width %.0f%s)",
		h3_cache_name(cache), h3m.event_count, with_text, with_sound, with_medal, h3m.medal_count, h3m.medal_scale, h3m.medal_width,
		h3m.layout_known ? "" : ": not used");
	if (h3m_log())
	{
		for (k = 0; k < h3m.event_count; k++)
		{
			struct h3m_event const *event = &h3m.events[k];

			platform_log("h3 medals: list %d event %d audience %d: %s, medal %s, sound %s", (int)event->kind, (int)event->event, (int)event->audience,
				event->text[0] ? "text" : "no text", event->medal != NONE ? h3m.medal_names[event->medal] : "-", event->sound[0] ? event->sound : "-");
		}
	}
}

static void h3m_load(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *setting = HALO_ENV_TICK("HALO_H3_MEDALS");
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];

	if (h3m.tried && h3m.scenario_index == global_scenario_index && h3m.generation == halo_map_generation)
		return;
	h3m_discard();
	h3m.tried = TRUE;
	h3m.scenario_index = global_scenario_index;
	h3m.generation = halo_map_generation;
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || h3_level_direct_odst() || (setting && !atoi(setting)))
		return;
	why[0] = 0;
	cache = h3_level_map_open(scenario + 3, why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 medals: %s: %s: Halo CE's lines", scenario + 3, why);
		return;
	}
	h3m_read(cache);
	h3_cache_close(cache);
	h3m.loaded = h3m.event_count > 0;
}

static struct h3m_player *h3m_player(long player_index)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute >= 0 && absolute < H3M_PLAYERS ? &h3m.players[absolute] : NULL;
}

static void h3m_announce(char const *sound)
{
	long k;

	if (!sound || !sound[0])
		return;
	/* (a line already waiting is not queued twice) */
	for (k = 0; k < h3m.line_count; k++)
	{
		if (!strcmp(h3m.lines[k], sound))
			return;
	}
	if (h3m.line_count < H3M_ANNOUNCER_LINES)
		snprintf(h3m.lines[h3m.line_count++], sizeof(h3m.lines[0]), "%s", sound);
}

static void h3m_announcer_update(void)
{
	long now = game_time_get();

	/* (a new game or map: the game time went back) */
	if (h3m.busy_until > now + 60 * 30)
		h3m.busy_until = 0;
	while (h3m.line_count > 0 && now >= h3m.busy_until)
	{
		char name[H3M_SOUND];
		long ticks;

		memcpy(name, h3m.lines[0], sizeof(name));
		memmove(h3m.lines[0], h3m.lines[1], sizeof(h3m.lines[0]) * (size_t)(h3m.line_count - 1));
		h3m.line_count--;
		ticks = h3_sound1_play_named(name);
		if (h3m_log())
			platform_log("h3 medals: announcer %s: %s", name, ticks >= 0 ? "played" : "not played (not in the map, or no Halo 3 sound here)");
		if (ticks > 0)
			h3m.busy_until = now + ticks + 5;
	}
}

static void h3m_show(short local_player_index, long medal)
{
	long k;

	if (local_player_index < 0 || local_player_index >= H3M_LOCAL_PLAYERS || medal < 0 || medal >= h3m.medal_count)
		return;
	if (h3m.shown[local_player_index].count >= H3_MEDALS_SHOWN)
		h3m.shown[local_player_index].count = H3_MEDALS_SHOWN - 1;
	for (k = h3m.shown[local_player_index].count; k > 0; k--)
	{
		h3m.shown[local_player_index].medals[k] = h3m.shown[local_player_index].medals[k - 1];
		h3m.shown[local_player_index].ticks[k] = h3m.shown[local_player_index].ticks[k - 1];
	}
	h3m.shown[local_player_index].medals[0] = (short)medal;
	h3m.shown[local_player_index].ticks[0] = game_time_get();
	h3m.shown[local_player_index].count++;
}

static void h3m_append(wchar_t *out, long out_count, long *length, wchar_t const *text)
{
	while (text && *text && *length < out_count - 1)
		out[(*length)++] = *text++;
	out[*length] = 0;
}

/* an event's line with its names put in */
static void h3m_line(struct h3m_event const *event, long cause_player_index, long effect_player_index, wchar_t *out, long out_count)
{
	wchar_t const *text = event->text;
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
			name = cause && cause->team_index >= 0 && cause->team_index < 2 ? h3m.team_names[cause->team_index] : L"", skip = 11;
		else if (!wcsncmp(text, L"#effect_team", 12))
			name = effect && effect->team_index >= 0 && effect->team_index < 2 ? h3m.team_names[effect->team_index] : L"", skip = 12;
		if (name)
		{
			h3m_append(out, out_count, &length, name);
			text += skip;
		}
		else
			out[length++] = *text++;
	}
	out[length] = 0;
}

/* an event told as Halo 3's lists have it: each local player the line of
the most particular audience he is in - his own as the cause or effect
player, else his team's (a team game's), else everyone's -, the announcer's
line of that entry once, and the entry's medal: counted for the cause
player, shown on his HUD if he is here */
static void h3m_event_tell(int kind, int event, long cause_player_index, long effect_player_index)
{
	boolean teams = game_engine_has_teams();
	struct player_datum *cause = cause_player_index != NONE ? player_try_and_get(cause_player_index) : NULL;
	struct player_datum *effect = effect_player_index != NONE ? player_try_and_get(effect_player_index) : NULL;
	char const *sound = NULL;
	short local;
	long k;

	/* (the results' medal slot: a flavor event's number is the slot the original counts it under) */
	if (kind == H3M_KIND_FLAVOR && cause)
		h3_results_medal_slot_add(cause_player_index, event);
	/* the medal: the cause player's entry's */
	for (k = 0; k < h3m.event_count; k++)
	{
		struct h3m_event const *e = &h3m.events[k];
		struct h3m_player *record;

		if (e->kind != kind || e->event != event || e->audience != H3M_AUDIENCE_CAUSE_PLAYER || e->medal == NONE)
			continue;
		if ((record = h3m_player(cause_player_index)) != NULL && record->counts[e->medal] < 255)
			record->counts[e->medal]++;
		if (h3m_log())
			platform_log("h3 medals: player %ld: %s (%d)", cause_player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(cause_player_index) : -1L,
				h3m.medal_names[e->medal], record ? (int)record->counts[e->medal] : 0);
		break;
	}
	for (local = 0; local < H3M_LOCAL_PLAYERS; local++)
	{
		long player_index = local_player_get_player_index(local);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		unsigned char audiences[5];
		long audience_count = 0, a;
		struct h3m_event const *found = NULL;

		if (!player)
			continue;
		if (cause && player_index == cause_player_index)
			audiences[audience_count++] = H3M_AUDIENCE_CAUSE_PLAYER;
		if (effect && player_index == effect_player_index)
			audiences[audience_count++] = H3M_AUDIENCE_EFFECT_PLAYER;
		if (teams && cause && player_index != cause_player_index && player_index != effect_player_index && player->team_index == cause->team_index)
			audiences[audience_count++] = H3M_AUDIENCE_CAUSE_TEAM;
		if (teams && effect && player_index != cause_player_index && player_index != effect_player_index && player->team_index == effect->team_index)
			audiences[audience_count++] = H3M_AUDIENCE_EFFECT_TEAM;
		audiences[audience_count++] = H3M_AUDIENCE_ALL;
		for (a = 0; a < audience_count && !found; a++)
		{
			for (k = 0; k < h3m.event_count && !found; k++)
			{
				struct h3m_event const *e = &h3m.events[k];

				if (e->kind == kind && e->event == event && e->audience == audiences[a])
					found = e;
			}
		}
		if (!found)
			continue;
		if (found->text[0])
		{
			wchar_t line[256];

			h3m_line(found, cause_player_index, effect_player_index, line, NUMBEROF(line));
			/* (drawn as Halo 3 draws its event lines where h3_hud_messages.c does) */
			if (line[0] && !h3_hud_messages_line(local, line, (long)(found - h3m.events)))
				hud_print_message(local, line);
		}
		if (found->medal != NONE && found->audience == H3M_AUDIENCE_CAUSE_PLAYER)
			h3m_show(local, found->medal);
		if (found->sound[0] && !sound)
			sound = found->sound;
		if (h3m_log())
			platform_log("h3 medals: list %d event %d to local player %d (audience %d)%s%s", kind, event, (int)local, (int)found->audience,
				found->sound[0] ? ", sound " : "", found->sound[0] ? found->sound : "");
	}
	if (sound)
		h3m_announce(sound);
}

static boolean h3m_unit_carries_flag(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	long k;

	if (!unit)
		return FALSE;
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		long weapon_index = unit->unit.weapon_object_indices[k];

		if (weapon_index != NONE && object_try_and_get(weapon_index) && weapon_is_flag(weapon_index))
			return TRUE;
	}
	return FALSE;
}

/* the kind of the weapon a unit holds, by its tag's name (the level's
weapons carry Halo 3's names) */
static int h3m_unit_weapon(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	long weapon_index;
	struct object_datum *weapon;
	char const *name;

	if (!unit || unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
		return H3M_WEAPON_OTHER;
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	if (weapon_index == NONE || !(weapon = object_try_and_get(weapon_index)))
		return H3M_WEAPON_OTHER;
	name = tag_get_name(weapon->definition_index);
	if (!name)
		return H3M_WEAPON_OTHER;
	if (strstr(name, "sniper_rifle") || strstr(name, "beam_rifle"))
		return H3M_WEAPON_SNIPER;
	if (strstr(name, "shotgun"))
		return H3M_WEAPON_SHOTGUN;
	if (strstr(name, "energy_sword") || strstr(name, "energy_blade"))
		return H3M_WEAPON_SWORD;
	if (strstr(name, "spartan_laser"))
		return H3M_WEAPON_LASER;
	if (strstr(name, "flamethrower"))
		return H3M_WEAPON_FLAME;
	return H3M_WEAPON_OTHER;
}

/* whether no player of a team has a living unit */
static boolean h3m_team_dead(long team_index, long but_player_index)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long players = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->team_index != team_index || player->quit_out_of_game)
			continue;
		players++;
		if (iterator.datum_index != but_player_index && player->unit_index != NONE && unit_try_and_get(player->unit_index))
			return FALSE;
	}
	return players > 1;
}

/* ---------- public code */

boolean h3_medals_level(void)
{
	if (!game_engine)
		return FALSE;
	h3m_load();
	return h3m.loaded;
}

void h3_medals_game_start(void)
{
	memset(h3m.players, 0, sizeof(h3m.players));
	memset(h3m.shown, 0, sizeof(h3m.shown));
	h3m.line_count = 0;
	h3m.busy_until = 0;
}

void h3_medals_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!h3_medals_level() || !player_data)
		return;
	h3m_announcer_update();
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h3m_player *record = h3m_player(iterator.datum_index);

		if (record)
			record->spree_last = player->statistics.kills_in_a_row;
	}
}

short h3_medals_damage_marks(long unit_index, struct damage_data const *damage, short category)
{
	boolean unit_unsuspecting_h2(long unit_index, real_vector3d const *direction);
	struct damage_effect_definition const *definition;
	short marks = (short)(category & 0xFF);

	if (!damage || damage->definition_index == NONE)
		return category;
	definition = damage_effect_definition_get(damage->definition_index);
	if (definition->damage.flags & (1UL << 20))
		marks |= 0x100;
	if (category == H3M_DAMAGE_MELEE && unit_index != NONE && object_try_and_get(unit_index) && unit_unsuspecting_h2(unit_index, &damage->direction))
		marks |= 0x200;
	return marks;
}

boolean h3_medals_kill_told(long killing_player_index, long killing_object_index, long dead_player_index, boolean friendly_fire)
{
	struct player_datum *killer = killing_player_index != NONE ? player_try_and_get(killing_player_index) : NULL;
	struct player_datum *dead = dead_player_index != NONE ? player_try_and_get(dead_player_index) : NULL;
	struct unit_datum *dead_unit = dead && dead->unit_index != NONE ? unit_try_and_get(dead->unit_index) : NULL;
	struct h3m_player *killer_record = h3m_player(killing_player_index), *dead_record = h3m_player(dead_player_index);
	short marks = dead_unit ? dead_unit->unit.last_damage_category : 0, category = (short)(marks & 0xFF);
	short victim_spree = dead_record ? dead_record->spree_last : 0;
	boolean killer_alive, dead_carried_flag;
	int event = H3M_GENERAL_KILL, kind_flavor = NONE, weapon;
	short chain, spree;

	(void)killing_object_index;
	if (!h3_medals_level() || !dead)
		return FALSE;
	if (dead_record)
	{
		dead_record->spree_last = 0;
		memset(dead_record->weapon_kills, 0, sizeof(dead_record->weapon_kills));
	}
	if (!killer)
	{
		h3m_event_tell(H3M_KIND_GENERAL, category == H3M_DAMAGE_FALLING ? H3M_GENERAL_KILL_FALLING : H3M_GENERAL_KILLED_BY_UNKNOWN, NONE,
			dead_player_index);
		return TRUE;
	}
	if (killing_player_index == dead_player_index)
	{
		h3m_event_tell(H3M_KIND_GENERAL, H3M_GENERAL_SUICIDE, dead_player_index, dead_player_index);
		return TRUE;
	}
	if (friendly_fire)
	{
		h3m_event_tell(H3M_KIND_GENERAL, H3M_GENERAL_KILL_TEAMMATE, killing_player_index, dead_player_index);
		return TRUE;
	}
	killer_alive = killer->unit_index != NONE && unit_try_and_get(killer->unit_index) != NULL;
	dead_carried_flag = dead->unit_index != NONE && h3m_unit_carries_flag(dead->unit_index);
	weapon = killer_alive ? h3m_unit_weapon(killer->unit_index) : H3M_WEAPON_OTHER;
	chain = killer->statistics.multiple_kills;
	spree = killer->statistics.kills_in_a_row;
	/* the kill's kind: its line, its medal */
	if (marks & 0x100)
		event = H3M_GENERAL_KILL_STICKY, kind_flavor = H3M_FLAVOR_STICKY, weapon = H3M_WEAPON_OTHER;
	else if (category == H3M_DAMAGE_MELEE)
	{
		event = (marks & 0x200) ? H3M_GENERAL_KILL_SNEAK_MELEE : H3M_GENERAL_KILL_MELEE;
		kind_flavor = (marks & 0x200) ? H3M_FLAVOR_ASSASSIN : H3M_FLAVOR_BEAT_DOWN;
		/* (the sword's lunge is a melee of the sword's: its spree counts it) */
		if (weapon != H3M_WEAPON_SWORD)
			weapon = H3M_WEAPON_OTHER;
	}
	else if (category == H3M_DAMAGE_VEHICLE)
		event = H3M_GENERAL_KILL_COLLISION, kind_flavor = H3M_FLAVOR_SPLATTER, weapon = H3M_WEAPON_SPLATTER;
	else if (category == H3M_DAMAGE_SNIPER || weapon == H3M_WEAPON_SNIPER)
		event = H3M_GENERAL_KILL_SNIPER, kind_flavor = H3M_FLAVOR_SNIPER, weapon = H3M_WEAPON_SNIPER;
	else if (weapon == H3M_WEAPON_LASER)
		event = H3M_GENERAL_KILL_LASER, kind_flavor = H3M_FLAVOR_LASER;
	else if (category == H3M_DAMAGE_FLAME || weapon == H3M_WEAPON_FLAME)
		event = H3M_GENERAL_KILL_FLAME, kind_flavor = H3M_FLAVOR_FLAME;
	else if (category == H3M_DAMAGE_SHOTGUN)
		weapon = H3M_WEAPON_SHOTGUN;
	else if (weapon == H3M_WEAPON_SWORD)
		weapon = H3M_WEAPON_OTHER;
	if (h3m_log())
		platform_log("h3 medals: kill by %08lx of %08lx: category %d marks %x weapon %d -> event %d, chain %d spree %d, victim's spree %d",
			(unsigned long)killing_player_index, (unsigned long)dead_player_index, (int)category, (unsigned)marks, weapon, event, (int)chain,
			(int)spree, (int)victim_spree);
	h3m_event_tell(H3M_KIND_GENERAL, event, killing_player_index, dead_player_index);
	if (kind_flavor != NONE)
		h3m_event_tell(H3M_KIND_FLAVOR, kind_flavor, killing_player_index, dead_player_index);
	if (!killer_alive)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_FROM_THE_GRAVE, killing_player_index, dead_player_index);
	/* the objectives' carriers */
	if (dead_carried_flag)
	{
		h3m_event_tell(H3M_KIND_GENERAL, H3M_GENERAL_KILL_FLAG_CARRIER, killing_player_index, dead_player_index);
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_KILLED_FLAG_CARRIER, killing_player_index, dead_player_index);
	}
	if (killer_alive && h3m_unit_carries_flag(killer->unit_index))
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_FLAG_KILL, killing_player_index, dead_player_index);
	/* the chain's, the spree's */
	if (chain >= 2)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_MULTIKILL_2 + (MIN(chain, 10) - 2), killing_player_index, dead_player_index);
	if (spree >= 5 && spree <= 30 && spree % 5 == 0)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_SPREE_5 + (spree / 5 - 1), killing_player_index, dead_player_index);
	if (killer_record && weapon != H3M_WEAPON_OTHER)
	{
		static short const first[H3M_WEAPONS] = { NONE, H3M_FLAVOR_SNIPER_5, H3M_FLAVOR_SHOTGUN_5, H3M_FLAVOR_SWORD_5, NONE, NONE, H3M_FLAVOR_SPLATTER_5 };
		short count = ++killer_record->weapon_kills[weapon];

		if (first[weapon] != NONE && (count == 5 || count == 10))
			h3m_event_tell(H3M_KIND_FLAVOR, first[weapon] + (count == 10), killing_player_index, dead_player_index);
	}
	if (victim_spree >= 5)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_BROKE_SPREE, killing_player_index, dead_player_index);
	if (game_engine_has_teams() && chain >= 4 && h3m_team_dead(dead->team_index, dead_player_index))
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_EXTERMINATION, killing_player_index, dead_player_index);
	return TRUE;
}

void h3_medals_flag_captured(long player_index)
{
	if (h3_medals_level() && player_index != NONE)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_FLAG_SCORE, player_index, NONE);
}

void h3_medals_bomb_planted(long player_index)
{
	if (h3_medals_level() && player_index != NONE)
		h3m_event_tell(H3M_KIND_FLAVOR, H3M_FLAVOR_BOMB_PLANTED, player_index, NONE);
}

long h3_medals_count(void)
{
	return h3_medals_level() ? h3m.medal_count : 0;
}

char const *h3_medals_name(long medal)
{
	return medal >= 0 && medal < h3m.medal_count ? h3m.medal_names[medal] : "";
}

char const *h3_medals_words(long medal)
{
	return medal >= 0 && medal < h3m.medal_count ? h3m.medal_words[medal] : "";
}

long h3_medals_player_count(long player_index, long medal)
{
	struct h3m_player const *record = h3m_player(player_index);

	return record && medal >= 0 && medal < h3m.medal_count ? (long)record->counts[medal] : 0;
}

long h3_medals_player_total(long player_index)
{
	struct h3m_player const *record = h3m_player(player_index);
	long total = 0, k;

	for (k = 0; record && k < h3m.medal_count; k++)
		total += record->counts[k];
	return total;
}

long h3_medals_shown(short local_player_index, long *medals, float *seconds, long room)
{
	long now = game_time_get(), count = 0, k;

	if (local_player_index < 0 || local_player_index >= H3M_LOCAL_PLAYERS || !h3m.loaded)
		return 0;
	/* (a new game: the game time went back) */
	if (h3m.shown[local_player_index].count > 0 && h3m.shown[local_player_index].ticks[0] > now)
		h3m.shown[local_player_index].count = 0;
	for (k = 0; k < h3m.shown[local_player_index].count && count < room; k++)
	{
		long age = now - h3m.shown[local_player_index].ticks[k];

		if (age < 0 || age >= H3M_SHOWN_TICKS)
			continue;
		medals[count] = h3m.shown[local_player_index].medals[k];
		seconds[count] = (float)age / 30.0f;
		count++;
	}
	return count;
}

boolean h3_medals_sprite(long medal, unsigned char const **rgba, long *width, long *height)
{
	if (medal < 0 || medal >= h3m.medal_count || !h3m.sprites[medal])
		return FALSE;
	*rgba = h3m.sprites[medal];
	*width = h3m.sprite_width[medal];
	*height = h3m.sprite_height[medal];
	return TRUE;
}

boolean h3_medals_layout(float *scale, float *width)
{
	if (!h3m.layout_known)
		return FALSE;
	*scale = h3m.medal_scale;
	*width = h3m.medal_width;
	return TRUE;
}

/* (h3_hud_messages.c) the event lists an entry at a time, in the order
read: its list, event and audience, its words and its sound's name (either
NULL: not wanted). FALSE past the last */
boolean h3_medals_event_entry(long index, int *kind, int *event, int *audience, wchar_t const **text, char const **sound)
{
	if (!h3m.loaded || index < 0 || index >= h3m.event_count)
		return FALSE;
	*kind = h3m.events[index].kind;
	*event = h3m.events[index].event;
	*audience = h3m.events[index].audience;
	if (text)
		*text = h3m.events[index].text;
	if (sound)
		*sound = h3m.events[index].sound;
	return TRUE;
}

/* a line for the announcer's queue (a sound's name of the level's map) */
void h3_medals_announce(char const *sound)
{
	if (h3m.loaded)
		h3m_announce(sound);
}
