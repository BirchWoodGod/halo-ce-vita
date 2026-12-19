/*
SHADOWRUN_MODE.C

The Shadowrun prototype (FASA's, built on Halo's engine; build
02.03.22.0274) played as a map pack whose folder is maps_s with
game.pack_menus = "s". Bring your own copy: none of its files ship.

Its Xbox maps are Xbox cache files (version 5) whose tags are linked 0xA000
above Halo's, for a 0x197D000 byte tag cache: content_map_header.h knows
the build, and with this mode on the tag cache is placed there
(physical_memory_map.c). Its game type is game_engine_shadowrun
(source/game/game_engine_shadowrun.c).

Everything here is a first look, and only with the s pack's own menus:
stock Halo, Custom Edition and the other packs never take these paths.

The 16 player lobby roster (shadowrun_lobby_roster_update) is Halo Classic
Hub's: their patch to the prototype's executable (its .hch16 section, the
function at 0x404300 its pregame screen's table entry 0x28F0E0 points to)
fills the roster their ui.map adds to the pregame screen. Ported to our
engine with their permission; thanks to Halo Classic Hub (Punny88).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_map_packs.h"
#include "map_kind.h"
#include "content_map_header.h"
#include "shadowrun_mode.h"
#include "interface/ui_widget.h"
#include "interface/ui_widget_instance.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "shadowrun_buy_menu.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_GAME_BROWSER
#include "bungie_net/network/transport.h"
#include "memory/byte_swapping.h"
#include "network_rules.h"
#include "../src/p2p.h"
#endif

boolean shadowrun_mode_active(
	void)
{
#if !defined(HALO_MAP_LIST) || defined(HALO_CONSOLE_NO_STUBBS)
	/* (the consoles leave the other games' modes out: Stubbs' gate) */
	return FALSE;
#else
	static int active = -1;

	if (active < 0)
	{
		char const *pack = map_pack_menus();

		active = pack && !_stricmp(pack, SHADOWRUN_MODE_PACK_ID);
	}
	return active ? TRUE : FALSE;
#endif
}

boolean shadowrun_mode_map_file(
	char const *map,
	char *file,
	long size)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	const char *platform_game_assets_alias_file(const char *pack, const char *alias);
	char const *real;

	if (!map || !shadowrun_mode_active())
		return FALSE;
	real = platform_game_assets_alias_file(SHADOWRUN_MODE_PACK_ID, map);
	if (!real)
		return FALSE;
	if (file && size > 0)
		snprintf(file, (size_t)size, "%s", real);
	return TRUE;
#else
	(void)map;
	(void)file;
	(void)size;
	return FALSE;
#endif
}

void shadowrun_mode_initialize_saves(
	void)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	void platform_save_drive_folder(char const *folder);

	if (!shadowrun_mode_active())
		return;
	platform_save_drive_folder(SHADOWRUN_MODE_SAVE_FOLDER);
#endif
}

void shadowrun_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!shadowrun_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "shadowrun: %s", text);
}

/* ---------- its hooks in the map code (map_kind.h) */

/* whether the s pack has its menus in a folder of its own,
assets_shadowrun/maps (port/linux/src/xbox_files.c), where no maps_s has */
static boolean shadowrun_mode_pack_present(
	char const *pack)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	int platform_game_assets_present(const char *pack, char *game, unsigned long game_size);
	char game[64];

	return pack && !_stricmp(pack, SHADOWRUN_MODE_PACK_ID) &&
		platform_game_assets_present(pack, game, sizeof(game)) ? TRUE : FALSE;
#else
	(void)pack;
	return FALSE;
#endif
}

boolean shadowrun_mode_build(
	char const *build,
	unsigned long size)
{
	int kind = content_map_build_of(build, size);

	return kind == CONTENT_MAP_BUILD_SHADOWRUN || kind == CONTENT_MAP_BUILD_SHADOWRUN_2005 ? TRUE : FALSE;
}

boolean shadowrun_mode_open_map_2005(
	void)
{
	extern char const *cache_files_open_build(void);
	char const *build = cache_files_open_build();

	return build && content_map_build_of(build, 0x20) == CONTENT_MAP_BUILD_SHADOWRUN_2005 ? TRUE : FALSE;
}

/* ---------- which Shadowrun (shadowrun.version) */

static char const *const shadowrun_version_names[NUMBER_OF_SHADOWRUN_VERSIONS] =
{
	"complete", "2004", "2005", "r6",
};

/* (a client's: the host's, NONE none) */
static short shadowrun_host_version = NONE;

char const *shadowrun_mode_version_name(
	short version)
{
	return version >= 0 && version < NUMBER_OF_SHADOWRUN_VERSIONS ? shadowrun_version_names[version] : "complete";
}

void shadowrun_mode_set_host_version(
	short version)
{
	shadowrun_host_version = version >= 0 && version < NUMBER_OF_SHADOWRUN_VERSIONS ? version : NONE;
}

/* this machine's own version, whoever hosts */
short shadowrun_mode_own_version(
	void)
{
	char const *config_string(char const *name);
	char const *value = getenv("HALO_SHADOWRUN_TEST_VERSION");
	char const *content;
	short version;

	/* (HALO_SHADOWRUN_TEST_VERSION: another version, for tests of a host
	and a client on different ones; then config.toml's [shadowrun] version,
	or HALO_SHADOWRUN_VERSION; the older HALO_SHADOWRUN_CONTENT=2004 or
	2005 the same) */
	if (!value || !*value)
	{
		value = config_string("shadowrun.version");
		content = getenv("HALO_SHADOWRUN_CONTENT");
		if ((!value || !*value || !strcmp(value, "complete")) && content && *content)
			value = content;
	}
	for (version = 0; value && version < NUMBER_OF_SHADOWRUN_VERSIONS; version++)
	{
		if (!_stricmp(value, shadowrun_version_names[version]))
			return version;
	}
	return _shadowrun_version_complete;
}

/* the version played: a client's host's, once heard, else its own */
short shadowrun_mode_version(
	void)
{
	return shadowrun_host_version != NONE ? shadowrun_host_version : shadowrun_mode_own_version();
}

/* each feature's default style: the better build's on every map (2005's
slot HUD: every item on a button and the weapon's box, no label over the
ammunition; the wheel stays 2004's until 2005's pentagon is drawn; the
buy menu is the same text menu in both, 2005's race page included) */
static short const shadowrun_style_defaults[NUMBER_OF_SHADOWRUN_FEATURES] =
{
	_shadowrun_style_2005,
	_shadowrun_style_2004,
	_shadowrun_style_2005,
};

short shadowrun_mode_style(
	short feature)
{
	static char const *const names[NUMBER_OF_SHADOWRUN_FEATURES] =
	{
		"HALO_SHADOWRUN_STYLE_HUD",
		"HALO_SHADOWRUN_STYLE_WHEEL",
		"HALO_SHADOWRUN_STYLE_BUY_MENU",
	};
	char const *value;

	if (feature < 0 || feature >= NUMBER_OF_SHADOWRUN_FEATURES)
		return _shadowrun_style_2004;
	/* (config.toml's [shadowrun], its environment variables the same:
	the Guide's SHADOWRUN page) */
	{
		static char const *const keys[NUMBER_OF_SHADOWRUN_FEATURES] =
		{
			"shadowrun.hud", "shadowrun.wheel", "shadowrun.buy_menu",
		};
		char const *config_string(char const *name);

		value = shadowrun_mode_option_string(keys[feature]);
		if (!value || !*value)
			value = getenv(names[feature]);
	}
	if (value && !strcmp(value, "2004"))
		return _shadowrun_style_2004;
	/* (the wheel's "2005-<n>": the 2005 build's with its assignment
	scheme n) */
	if (value && (!strcmp(value, "2005") || !strncmp(value, "2005-", 5)))
		return _shadowrun_style_2005;
	if (value && !strcmp(value, "map"))
		return shadowrun_mode_open_map_2005() ? _shadowrun_style_2005 : _shadowrun_style_2004;
	return shadowrun_style_defaults[feature];
}

/* the 2005 build's magic and tech assignment scheme (its
game_set_assignment_scheme, 0xB1AC0 to 0xA4830, its globals' SR element
0x90; its own documentation names 0 to 5, its maps ship 6): the wheel
setting's "2005-<n>", 6 for "2005" */
short shadowrun_mode_wheel_scheme(
	void)
{
	char const *config_string(char const *name);
	char const *value = shadowrun_mode_option_string("shadowrun.wheel");

	(void)config_string;
	if (!value || !*value)
		value = getenv("HALO_SHADOWRUN_STYLE_WHEEL");
	if (value && !strncmp(value, "2005-", 5) && value[5] >= '0' && value[5] <= '6' && !value[6])
		return (short)(value[5] - '0');
	return 6;
}

static wchar_t shadowrun_map_message[128];

void shadowrun_mode_map_cannot_hold(
	long game_type)
{
	static char const *const names[] = { "None", "Capture the Flag", "Slayer", "Oddball", "King of the Hill", "Race", "ShadowRun" };
	char const *name = game_type == game_engine_shadowrun ? (game_engine_shadowrun_assault() ? "Assault" : "ShadowRun") :
		game_type >= 0 && game_type < (long)NUMBEROF(names) - 1 ? names[game_type] : "This game type";
	char text[128];
	long index;

	snprintf(text, sizeof(text), "%s can't run on this map: it has no %s.", name,
		game_type == 1 ? "flags" : game_type == 3 ? "ball" : game_type == 4 ? "hills" : game_type == 5 ? "checkpoints" : "spawn points for it");
	shadowrun_mode_log("%s", text);
	for (index = 0; text[index] && index < (long)NUMBEROF(shadowrun_map_message) - 1; index++)
		shadowrun_map_message[index] = (wchar_t)text[index];
	shadowrun_map_message[index] = 0;
}

/* a line for the first local player once it is in a game (the HUD's
messages, shadowrun_buy_menu.c) */
void shadowrun_mode_say(
	char const *text)
{
	long index;

	shadowrun_mode_log("%s", text);
	for (index = 0; text[index] && index < (long)NUMBEROF(shadowrun_map_message) - 1; index++)
		shadowrun_map_message[index] = (wchar_t)text[index];
	shadowrun_map_message[index] = 0;
}

/* a version's name as the menus show it */
char const *shadowrun_mode_version_label(
	char const *value)
{
	if (!strcmp(value, "complete"))
		return "Complete";
	if (!strcmp(value, "r6"))
		return "R6";
	return value;
}

boolean shadowrun_mode_take_map_message(
	wchar_t *message,
	long size)
{
	long index;

	if (!shadowrun_map_message[0])
		return FALSE;
	for (index = 0; shadowrun_map_message[index] && index < size - 1; index++)
		message[index] = shadowrun_map_message[index];
	message[index] = 0;
	shadowrun_map_message[0] = 0;
	return TRUE;
}

boolean shadowrun_mode_hud_replaces_stock(
	void)
{
	/* (where it draws: its game type, or a campaign; Halo's game types keep
	Halo's HUD) */
	return shadowrun_mode_active() && shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005 &&
		(game_engine_shadowrun_shop() || !game_engine_running());
}

short shadowrun_mode_hud_messages_top(
	short top)
{
	/* (where its HUD draws, as shadowrun_mode_hud_replaces_stock says, in
	either style: 2005's left slot boxes reach about 130 down in a full
	height view, 2004's selected slot name sits at 118 under Halo's meters;
	Halo's messages, its "Checkpoint... done" among them, start about 100
	down at the left, on them) */
	if (shadowrun_mode_active() && (game_engine_shadowrun_shop() || !game_engine_running()) &&
		top < SHADOWRUN_MODE_HUD_MESSAGES_TOP)
	{
		return SHADOWRUN_MODE_HUD_MESSAGES_TOP;
	}
	return top;
}

unsigned long shadowrun_mode_tag_cache_offset(
	void)
{
	return shadowrun_mode_open_map_2005() ?
		CONTENT_MAP_TAG_BASE_SHADOWRUN_2005 - CONTENT_MAP_TAG_BASE_SHADOWRUN : 0;
}

/* the menus' build (shadowrun.menus: "2004", "2005" or "r6"), as the menus
were read: the Xbox's from its folder (port/xbox/src/xbox_shadowrun.c) */
static char const *shadowrun_mode_menus_build(
	void)
{
#ifdef HALO_SHADOWRUN_XBOX
	extern char const *xbox_shadowrun_menus(void);

	return xbox_shadowrun_menus();
#else
	char const *config_string(char const *name);
	char const *menus = config_string("shadowrun.menus");

	return menus && menus[0] ? menus : "r6";
#endif
}

/* the level LOAD CAMPAIGN plays (FASA's menus have no level list), worked
out before the level is loaded: config.toml's shadowrun.campaign where it
is given (the desktop's: the Guide's SHADOWRUN page's CAMPAIGN); else the
version's own, sp2 (2004, on Longest) for the 2004 build as shipped, The
Artifact (2005) for the 2005 build's; else the menus' build's, sp2 with the
2004 menus and The Artifact with the others. The other where that build's
map is missing. Each change of the choice is logged with what it came from */
char const *shadowrun_mode_campaign_level(
	void)
{
	extern boolean forge_ai_tags_map_readable(char const *map);
	static char logged[160];
	char line[160];
	char const *menus = shadowrun_mode_menus_build();
	short version = shadowrun_mode_own_version();
	char const *from;
	char const *map;
	char path[128];
	boolean sp2;
	boolean readable;

#ifndef HALO_SHADOWRUN_XBOX
	char const *config_string(char const *name);
	int config_chosen(const char *name);
	char const *wanted = config_chosen("shadowrun.campaign") ? config_string("shadowrun.campaign") : NULL;

	if (wanted && wanted[0])
	{
		sp2 = !strcmp(wanted, "sp2");
		from = "shadowrun.campaign";
	}
	else
#endif
	if (version == _shadowrun_version_2004 || version == _shadowrun_version_2005)
	{
		sp2 = version == _shadowrun_version_2004;
		from = "the version";
	}
	else
	{
		sp2 = !_stricmp(menus, "2004");
		from = "the menus";
	}
	if (sp2 && !forge_ai_tags_map_readable("sp2") && forge_ai_tags_map_readable("missionlet"))
	{
		sp2 = FALSE;
		from = "no sp2.map";
	}
	else if (!sp2 && !forge_ai_tags_map_readable("missionlet") && forge_ai_tags_map_readable("sp2"))
	{
		sp2 = TRUE;
		from = "no missionlet.map";
	}
	map = sp2 ? "sp2" : "missionlet";
	readable = forge_ai_tags_map_readable(map);
#ifdef HALO_SHADOWRUN_XBOX
	{
		extern char const *xbox_shadowrun_map_path(char const *map, char *path, unsigned int size);

		xbox_shadowrun_map_path(map, path, sizeof(path));
	}
#else
	snprintf(path, sizeof(path), "maps_s\\%s.map", map);
#endif
	snprintf(line, sizeof(line), "%s %s %s %s", menus, shadowrun_mode_version_name(version), map, from);
	if (strcmp(line, logged))
	{
		snprintf(logged, sizeof(logged), "%s", line);
		shadowrun_mode_log("campaign: menus %s, version %s: %s (%s), %s%s", menus,
			shadowrun_mode_version_name(version), sp2 ? "levels\\test\\longest\\sp2" :
			"levels\\test\\hangemhigh\\missionlet", from, path, readable ? "" : " (missing)");
	}
	return sp2 ? "levels\\test\\longest\\sp2" : "levels\\test\\hangemhigh\\missionlet";
}

/* the campaign's rows in the menus' solo level list: FASA's 2005 list names
The Artifact, then "Test Map (SP3)", "Test Map (AAA)" and Dragon Gulch,
whose maps no build has; a row is shown only while its map is there (the
first, the level LOAD CAMPAIGN plays, always) */
static char const *const shadowrun_campaign_rows[][2] =
{
	{ "sp3", "levels\\test\\longest\\sp3" },
	{ "aaa", "levels\\test\\aaa\\aaa" },
	{ "dragongulch", "levels\\test\\bloodgulch\\dragongulch" },
};

short shadowrun_mode_campaign_rows(
	void)
{
	extern boolean forge_ai_tags_map_readable(char const *map);
	short rows = 1;

	while (rows - 1 < (short)(sizeof(shadowrun_campaign_rows) / sizeof(shadowrun_campaign_rows[0])) &&
		forge_ai_tags_map_readable(shadowrun_campaign_rows[rows - 1][0]))
		rows++;
	return rows;
}

char const *shadowrun_mode_campaign_row_level(
	long row)
{
	if (row >= 1 && row < shadowrun_mode_campaign_rows())
		return shadowrun_campaign_rows[row - 1][1];
	return shadowrun_mode_campaign_level();
}

void shadowrun_mode_register(
	void)
{
	static struct map_kind_mode mode;

	mode.kind = MAP_KIND_SHADOWRUN;
	mode.active = shadowrun_mode_active;
	mode.pack_present = shadowrun_mode_pack_present;
	/* (its levels, sp2 and the multiplayer maps, are its own game's, never
	in Halo's list of the packs' campaigns) */
	mode.own_campaign_pack = SHADOWRUN_MODE_PACK_ID;
	map_kind_mode_register(&mode);
}

/* ---------- Halo Classic Hub's 16 player lobby (their 0x404300) */

/* text a roster line, as their 0x4045C1 (ASCII) and 0x4045CE (a number up
to 19) write it */
static void shadowrun_roster_append(
	wchar_t *text,
	long *length,
	long size,
	char const *ascii)
{
	for (; *ascii && *length < size - 1; ascii++)
		text[(*length)++] = (wchar_t)(unsigned char)*ascii;
	text[*length] = 0;
}

static void shadowrun_roster_number(
	wchar_t *text,
	long *length,
	long size,
	long number)
{
	char digits[8];

	/* (theirs writes "1" then the units for 10 to 19, as here) */
	snprintf(digits, sizeof(digits), "%ld", number);
	shadowrun_roster_append(text, length, size, digits);
}

/* a line's text (their 0x4045AE: 0x80 bytes, 64 characters) */
static wchar_t *shadowrun_roster_text(
	struct widget_instance *line)
{
	line->parameters.text_box.text = (wchar_t *)ui_widget_realloc(line->parameters.text_box.text, 0x80,
		__FILE__, __LINE__);
	return line->parameters.text_box.text;
}

#define SHADOWRUN_ROSTER_PANEL "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\sr16_panel"
#define SHADOWRUN_ROSTER_LINE "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\sr16_"

void shadowrun_lobby_roster_update(
	struct widget_instance *screen)
{
	enum { ROSTER_LINES = 18, ROSTER_PLAYERS = 16, LINE_CHARACTERS = 0x40 };
	struct widget_instance *roster = screen->child;
	struct widget_instance *line;
	struct widget_instance *header;
	struct network_game *game;
	char const *name;
	long index, players = 0, red = 0, blue = 0, rows = 0;
	short local_machine_index;
	long neutral, red_line, blue_line;
	wchar_t *text;
	long length;

	if (!shadowrun_mode_active())
		return;
	/* (their checks: the seventh part is the sr16_panel, named
	SR16ROSTERv1, with 18 text lines and no more) */
	for (index = 0; index < 6 && roster; index++)
		roster = roster->next;
	if (!roster)
		return;
	name = tag_get_name(roster->definition_tag_index);
	if (!name || csstrcasecmp(name, SHADOWRUN_ROSTER_PANEL) || !roster->name ||
		strncmp(roster->name, "SR16ROSTERv1", 12))
	{
		return;
	}
	for (index = 0, line = roster->child; index < ROSTER_LINES; index++, line = line->next)
	{
		if (!line || line->type != 1 /* a text box */)
			return;
	}
	if (line)
		return;
	game = network_game_get_game();
	if (!game)
	{
		roster->visible = FALSE;
		return;
	}
	/* (it stands in for the four machines' panels: hidden) */
	roster->visible = TRUE;
	for (index = 0, line = screen->child; index < 4 && line; index++, line = line->next)
		line->visible = FALSE;
	local_machine_index = global_network_game_client_get() ?
		network_game_client_get_machine_index(global_network_game_client_get()) : NONE;
	neutral = tag_loaded('DeLa', SHADOWRUN_ROSTER_LINE "neutral");
	red_line = tag_loaded('DeLa', SHADOWRUN_ROSTER_LINE "red");
	blue_line = tag_loaded('DeLa', SHADOWRUN_ROSTER_LINE "blue");

	/* a line each of the first 16 players (machine and controller in
	range): "*" for this Xbox's, "R: " / "B: " / "?: " by team in a team
	game, the name; its look the neutral, red or blue line's */
	header = roster->child;
	line = header->next;
	for (index = 0; index < ROSTER_PLAYERS && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = &game->players[index];
		long character;

		if ((unsigned char)player->machine_index >= 0x10 || (unsigned char)player->controller_index >= 4)
			continue;
		players++;
		line->visible = TRUE;
		if (neutral != NONE)
			line->definition_tag_index = neutral;
		if (game->variant.universal_variant.teams)
		{
			if (player->team_index == 0)
			{
				red++;
				if (red_line != NONE)
					line->definition_tag_index = red_line;
			}
			else if (player->team_index == 1)
			{
				blue++;
				if (blue_line != NONE)
					line->definition_tag_index = blue_line;
			}
		}
		if ((text = shadowrun_roster_text(line)) != NULL)
		{
			length = 0;
			text[0] = 0;
			if (player->machine_index == local_machine_index)
				shadowrun_roster_append(text, &length, LINE_CHARACTERS, "*");
			if (game->variant.universal_variant.teams)
			{
				shadowrun_roster_append(text, &length, LINE_CHARACTERS,
					player->team_index == 0 ? "R" : player->team_index == 1 ? "B" : "?");
				shadowrun_roster_append(text, &length, LINE_CHARACTERS, ": ");
			}
			for (character = 0; character < 12 && player->name[character] && length < LINE_CHARACTERS - 1;
				character++)
			{
				text[length++] = player->name[character];
			}
			text[length] = 0;
		}
		rows++;
		line = line->next;
	}
	/* the rest hidden and emptied */
	for (index = rows; index < ROSTER_PLAYERS && line; index++, line = line->next)
	{
		line->visible = FALSE;
		if (line->parameters.text_box.text)
			line->parameters.text_box.text[0] = 0;
	}
	/* the last line: the keys */
	if (line && (text = shadowrun_roster_text(line)) != NULL)
	{
		length = 0;
		text[0] = 0;
		shadowrun_roster_append(text, &length, LINE_CHARACTERS, game->variant.universal_variant.teams ?
			"LEFT / RIGHT: CHANGE TEAM    * = THIS XBOX" : "* = THIS XBOX");
	}
	/* the first line: the counts */
	if ((text = shadowrun_roster_text(header)) != NULL)
	{
		length = 0;
		text[0] = 0;
		shadowrun_roster_append(text, &length, LINE_CHARACTERS, "PLAYERS: ");
		shadowrun_roster_number(text, &length, LINE_CHARACTERS, players);
		if (game->variant.universal_variant.teams)
		{
			shadowrun_roster_append(text, &length, LINE_CHARACTERS, "   RED: ");
			shadowrun_roster_number(text, &length, LINE_CHARACTERS, red);
			shadowrun_roster_append(text, &length, LINE_CHARACTERS, "   BLUE: ");
			shadowrun_roster_number(text, &length, LINE_CHARACTERS, blue);
			if (players - red - blue)
			{
				shadowrun_roster_append(text, &length, LINE_CHARACTERS, "   OTHER: ");
				shadowrun_roster_number(text, &length, LINE_CHARACTERS, players - red - blue);
			}
		}
		else
		{
			shadowrun_roster_append(text, &length, LINE_CHARACTERS, "   FREE-FOR-ALL");
		}
	}
}

/* ---------- online games: no cheats there

Whether this machine is in an online game: hosting one the internet may
join (Online Games, a dedicated server), or joined to a host on the
internet (a public address, or a peer reached through the tunnel), as
OpenSauce's maps tell them apart (opensauce_session.c). System link, LAN
and offline play are not. A dedicated server always is: it never applies
a cheat. The prototype's cheats (the EXTRAS, the console's spawns,
recordings, loadouts, teleports) are refused in one, here and on the
server (hs.c, shadowrun_abilities.c). HALO_SHADOWRUN_TEST_ONLINE=1 makes
every game one, for tests that can't go online. */
boolean shadowrun_mode_online_game(
	void)
{
	char const *test = getenv("HALO_SHADOWRUN_TEST_ONLINE");
	char const *dedicated = getenv("HALO_DEDICATED");

	if (test && test[0] == '1')
		return TRUE;
	if (dedicated && dedicated[0])
		return TRUE;
#ifdef HALO_GAME_BROWSER
	/* (this machine's own game: online while the internet may join it,
	through its invite; split screen, or System Link with internet play
	off, is not) */
	if (global_network_game_server_get())
	{
		char invite[64];

		if (network_game_is_splitscreen_local())
			return FALSE;
		return p2p_hosting_internet() && p2p_hosting_invite(invite, sizeof(invite)) ? TRUE : FALSE;
	}
	{
		struct network_game_client *client = global_network_game_client_get();

		/* (a client still searching, System Link's list: no host yet) */
		if (client)
		{
			struct transport_address host;
			unsigned long address;

			memset(&host, 0, sizeof(host));
			network_game_client_get_remote_server_address(client, &host);
			address = host.address.ipv4_address;
			if (!address)
				return FALSE;
			return network_rules_address_joins_as_lan((uint32_t)address) &&
				!p2p_peer_public_address(NETWORK_SWAP4(address)) ? FALSE : TRUE;
		}
	}
#endif
	return FALSE;
}

/* a cheat asked for (its name for the log): TRUE if it is refused here */
boolean shadowrun_mode_cheat_refused(
	char const *what)
{
	if (!shadowrun_mode_online_game())
		return FALSE;
	shadowrun_mode_log("%s: refused in an online game", what);
	return TRUE;
}

/* ---------- the host's options

In a network game the prototype's options are the host's: its version
(the content: a client on another one would load different tags), HUD,
wheel and buy menu, objective marker, dynamic difficulty, unused enemies,
Summon Elemental, Tree of Life and AI drops. The menus stay each player's
own. The host puts them after its state in a game, and alone each second
in the lobby (shadowrun_network.c: a client without them leaves them
alone); a client joined to it uses them while it hears them (the last
within OPTIONS_FRESH), else its own config.toml's, and the next map it
loads is the host's version (said once in its game). Bytes: 'S', 'O',
version 1, the HUD's, wheel's and buy menu's values (8 bytes each, zero
padded), flags (objective marker 0x01, dynamic difficulty 0x02, unused
enemies 0x04), Summon Elemental, Tree of Life, AI drops (u8 each), the
version's value (8 bytes, "complete" where the host has none). Added
later, past those (a reader from before reads the first 39 and passes the
rest over): the weapon slots (u8, 1 to 4; none from a host before them:
2). */

enum
{
	/* (the first version's bytes, as a host from before the weapon
	slots sends them) */
	SHADOWRUN_OPTIONS_FIRST_SIZE = 39,
	SHADOWRUN_OPTIONS_SIZE = 40,
	SHADOWRUN_OPTIONS_FRESH = 5000,
	SHADOWRUN_WEAPON_SLOTS_DEFAULT = 2,
	MAXIMUM_SHADOWRUN_WEAPON_SLOTS = 4,
};

static struct
{
	unsigned long heard_time;
	boolean heard;
	char hud[9], wheel[9], buy_menu[9], version[9];
	unsigned char flags, summon, tree, drops;
	/* (0 from a host from before them) */
	unsigned char weapon_slots;
	/* the version logged last */
	char version_said[9];
} shadowrun_host_options;

/* this machine's version's name ("complete" without the setting) */
static char const *shadowrun_own_version(
	void)
{
	return shadowrun_mode_version_name(shadowrun_mode_own_version());
}

/* joined to a host (in its lobby or its game) that said its options lately */
static boolean shadowrun_host_options_used(
	void)
{
	unsigned long system_milliseconds(void);

	if (!shadowrun_host_options.heard || global_network_game_server_get() ||
		system_milliseconds() - shadowrun_host_options.heard_time >= SHADOWRUN_OPTIONS_FRESH)
	{
		return FALSE;
	}
	{
		boolean network_game_distributed_client(void);

		return global_network_game_client_get() != NULL || network_game_distributed_client();
	}
}

int shadowrun_mode_host_options_size(
	void)
{
	return SHADOWRUN_OPTIONS_SIZE;
}

int shadowrun_mode_host_options_write(
	unsigned char *bytes)
{
	char const *config_string(char const *name);
	long config_integer(char const *name);
	boolean config_boolean(char const *name);

	memset(bytes, 0, SHADOWRUN_OPTIONS_SIZE);
	bytes[0] = 'S';
	bytes[1] = 'O';
	bytes[2] = 1;
	strncpy((char *)bytes + 3, config_string("shadowrun.hud"), 8);
	strncpy((char *)bytes + 11, config_string("shadowrun.wheel"), 8);
	strncpy((char *)bytes + 19, config_string("shadowrun.buy_menu"), 8);
	bytes[27] = (unsigned char)((config_boolean("shadowrun.objective_marker") ? 0x01 : 0) |
		(config_boolean("shadowrun.dynamic_difficulty") ? 0x02 : 0) | (config_boolean("shadowrun.unused_enemies") ? 0x04 : 0) |
		(config_boolean("shadowrun.gun_melee") ? 0 : 0x08));
	bytes[28] = (unsigned char)config_integer("shadowrun.summon_elemental");
	bytes[29] = (unsigned char)config_integer("shadowrun.tree_of_life");
	bytes[30] = (unsigned char)config_integer("shadowrun.ai_drops");
	strncpy((char *)bytes + 31, shadowrun_own_version(), 8);
	bytes[39] = (unsigned char)PIN(config_integer("shadowrun.weapon_slots"), 1, MAXIMUM_SHADOWRUN_WEAPON_SLOTS);
	return SHADOWRUN_OPTIONS_SIZE;
}

void shadowrun_mode_host_options_read(
	unsigned char const *bytes,
	int size)
{
	unsigned long system_milliseconds(void);
	boolean changed;

	if (size < SHADOWRUN_OPTIONS_FIRST_SIZE || bytes[0] != 'S' || bytes[1] != 'O' || bytes[2] != 1)
		return;
	changed = !shadowrun_host_options.heard || strncmp(shadowrun_host_options.hud, (char const *)bytes + 3, 8) ||
		strncmp(shadowrun_host_options.wheel, (char const *)bytes + 11, 8) ||
		strncmp(shadowrun_host_options.buy_menu, (char const *)bytes + 19, 8) || shadowrun_host_options.flags != bytes[27];
	memcpy(shadowrun_host_options.hud, bytes + 3, 8);
	memcpy(shadowrun_host_options.wheel, bytes + 11, 8);
	memcpy(shadowrun_host_options.buy_menu, bytes + 19, 8);
	shadowrun_host_options.hud[8] = shadowrun_host_options.wheel[8] = shadowrun_host_options.buy_menu[8] = 0;
	shadowrun_host_options.flags = bytes[27];
	shadowrun_host_options.summon = bytes[28];
	shadowrun_host_options.tree = bytes[29];
	shadowrun_host_options.drops = bytes[30];
	memcpy(shadowrun_host_options.version, bytes + 31, 8);
	shadowrun_host_options.version[8] = 0;
	changed |= shadowrun_host_options.weapon_slots != (size > 39 ? bytes[39] : 0);
	shadowrun_host_options.weapon_slots = size > 39 ? bytes[39] : 0;
	shadowrun_host_options.heard = TRUE;
	shadowrun_host_options.heard_time = system_milliseconds();
	if (changed || strcmp(shadowrun_host_options.version_said, shadowrun_host_options.version))
	{
		shadowrun_mode_log("network: the host's options: version %s, HUD %s, wheel %s, buy menu %s, flags %u, "
			"weapon slots %u", shadowrun_host_options.version, shadowrun_host_options.hud, shadowrun_host_options.wheel,
			shadowrun_host_options.buy_menu, (unsigned)shadowrun_host_options.flags,
			(unsigned)shadowrun_host_options.weapon_slots);
	}
	/* (the version is played from the next map, and said on the HUD once
	the round is in play: shadowrun_network.c) */
	strcpy(shadowrun_host_options.version_said, shadowrun_host_options.version);
}

short shadowrun_mode_host_options_version(
	void)
{
	short version;

	if (!shadowrun_host_options.heard || !shadowrun_host_options.version[0])
		return NONE;
	for (version = 0; version < NUMBER_OF_SHADOWRUN_VERSIONS; version++)
	{
		if (!_stricmp(shadowrun_host_options.version, shadowrun_version_names[version]))
			return version;
	}
	return _shadowrun_version_complete;
}

char const *shadowrun_mode_option_string(
	char const *key)
{
	char const *config_string(char const *name);

	if (shadowrun_host_options_used())
	{
		if (!strcmp(key, "shadowrun.hud") && shadowrun_host_options.hud[0])
			return shadowrun_host_options.hud;
		if (!strcmp(key, "shadowrun.wheel") && shadowrun_host_options.wheel[0])
			return shadowrun_host_options.wheel;
		if (!strcmp(key, "shadowrun.buy_menu") && shadowrun_host_options.buy_menu[0])
			return shadowrun_host_options.buy_menu;
		if (!strcmp(key, "shadowrun.version") && shadowrun_host_options.version[0])
			return shadowrun_host_options.version;
	}
	return config_string(key);
}

long shadowrun_mode_option_integer(
	char const *key)
{
	long config_integer(char const *name);

	if (shadowrun_host_options_used())
	{
		if (!strcmp(key, "shadowrun.summon_elemental"))
			return shadowrun_host_options.summon;
		if (!strcmp(key, "shadowrun.tree_of_life"))
			return shadowrun_host_options.tree;
		if (!strcmp(key, "shadowrun.ai_drops"))
			return shadowrun_host_options.drops;
		if (!strcmp(key, "shadowrun.weapon_slots"))
			return shadowrun_host_options.weapon_slots ? shadowrun_host_options.weapon_slots : SHADOWRUN_WEAPON_SLOTS_DEFAULT;
	}
	return config_integer(key);
}

/* port: ours: how many weapons a player carries in a game, 1 to 4 (the
host's shadowrun.weapon_slots); Halo's two outside Shadowrun mode, and in
a campaign */
short shadowrun_mode_weapon_slots(
	void)
{
	boolean game_engine_running(void);

	if (!shadowrun_mode_active() || !game_engine_running())
		return SHADOWRUN_WEAPON_SLOTS_DEFAULT;
	return (short)PIN(shadowrun_mode_option_integer("shadowrun.weapon_slots"), 1, MAXIMUM_SHADOWRUN_WEAPON_SLOTS);
}

boolean shadowrun_mode_option_boolean(
	char const *key)
{
	boolean config_boolean(char const *name);

	if (shadowrun_host_options_used())
	{
		if (!strcmp(key, "shadowrun.objective_marker"))
			return (shadowrun_host_options.flags & 0x01) != 0;
		if (!strcmp(key, "shadowrun.dynamic_difficulty"))
			return (shadowrun_host_options.flags & 0x02) != 0;
		if (!strcmp(key, "shadowrun.unused_enemies"))
			return (shadowrun_host_options.flags & 0x04) != 0;
		/* (set when it is off, so a host from before it plays it on) */
		if (!strcmp(key, "shadowrun.gun_melee"))
			return (shadowrun_host_options.flags & 0x08) == 0;
	}
	return config_boolean(key);
}

/* ---------- the arenas' names

In Shadowrun mode the FASA arenas are named as Halo Classic Hub names them
(its map cards): carousel Dig Site, longest Warehouse, beavercreek Beaver
Creek. NULL for another map, or outside the mode. */
char const *shadowrun_mode_map_name(
	char const *map)
{
	static char const *const names[][2] =
	{
		{ "carousel", "Dig Site" },
		{ "longest", "Warehouse" },
		{ "beavercreek", "Beaver Creek" },
	};
	char const *file = map;
	short index;

	if (!map || !shadowrun_mode_active())
		return NULL;
	while (strpbrk(file, "\\/"))
		file = strpbrk(file, "\\/") + 1;
	for (index = 0; index < (short)NUMBEROF(names); index++)
	{
		size_t length = strlen(names[index][0]);

		/* (a pack's or family's mark after it: "carousel@s") */
		if (!_strnicmp(file, names[index][0], length) && (!file[length] || file[length] == '@' || file[length] == '.'))
			return names[index][1];
	}
	return NULL;
}
