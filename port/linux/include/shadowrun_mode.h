/*
SHADOWRUN_MODE.H

The Shadowrun prototype's maps as a mode (port/linux/game/shadowrun_mode.c):
whether it is on, its saves' folder, and the numbers its maps mark its game
type with. Every Shadowrun difference elsewhere is behind
shadowrun_mode_active(); without the s pack none of it runs.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_MODE_H
#define SHADOWRUN_MODE_H

/* the pack id: maps_s, game.pack_menus = "s" */
#define SHADOWRUN_MODE_PACK_ID "s"

/* the save root's folder its profiles, gametypes and saved games are in */
#define SHADOWRUN_MODE_SAVE_FOLDER "shadowrun"
/* the one line a host in the mode tells a machine without it as it drops
it (network_server_manager.c, network_game_server_delta_refusals) */
#define SHADOWRUN_MODE_NEEDS_SHADOWTHINGY "This server needs Shadowthingy"
/* the line the game list gives a Shadowrun game outside the mode, where its
JOIN is greyed (browser_screen.c, game_type_blocker) */
#define SHADOWRUN_MODE_NEEDS_MODE "Needs Shadowrun mode."
/* ... and the line a 64 MB Xbox is told when the 2005 content is merged */
#define SHADOWRUN_MODE_NEEDS_128_MB_XBOX "This server needs a 128 MB Xbox"

/* its two builds' memory (content_map_header.h): one tag cache from the
2004 build's tags (0x803B0000) to the top of the 2005 build's structure
bsps (0x8201B000), each map's 0x197D000 bytes of it at its own build's
address; and the game state above it (Halo's, 0x81E00000 here, is inside
it). Only in this mode */
#define SHADOWRUN_MODE_TAG_CACHE_REGION_SIZE 0x1C6B000UL
#define SHADOWRUN_MODE_GAME_STATE_BASE 0x82100000UL

/* the game types its maps' starting locations and equipment name: its own
game type (6, the slot of Bungie's cut terminator game type; ours is
game_engine_shadowrun), and every game type but it (15, past Halo's 12 to
14) */
enum
{
	SHADOWRUN_TAG_GAME_TYPE = 6,
	SHADOWRUN_TAG_GAME_TYPE_ALL_BUT_SHADOWRUN = 15,
};

/* whether Shadowrun mode is on: with the s pack's menus */
boolean shadowrun_mode_active(void);

/* whether a header's build (size bytes of it at most) is one of the
prototype's: 2004's 02.03.22.0274 or 2005's 01.12.07.0132 */
boolean shadowrun_mode_build(char const *build, unsigned long size);

/* the file a map of the mode is read from when its name is another's
(carousel_r6: RNA Yard R6's carousel.map, port/linux/src/xbox_files.c),
written to file; FALSE for any other map or outside the mode */
boolean shadowrun_mode_map_file(char const *map, char *file, long size);
/* the open map is the 2005 build's (its layouts and rules) */
boolean shadowrun_mode_open_map_2005(void);

/* which Shadowrun is played (shadowrun.version): the complete game (the
builds' content combined, the most finished version of each clash:
shadowrun_content.c), or one build as it shipped: the 2004 build's maps
alone, or the 2005 build's or RNA Yard R6's version of every tag both have.
A client plays the host's (shadowrun_network.c) */
enum
{
	_shadowrun_version_complete = 0,
	_shadowrun_version_2004,
	_shadowrun_version_2005,
	_shadowrun_version_r6,
	NUMBER_OF_SHADOWRUN_VERSIONS
};
short shadowrun_mode_version(void);
/* its name, as the setting has it ("complete", "2004", "2005", "r6") */
char const *shadowrun_mode_version_name(short version);
/* (a client) the host's version, played in place of the setting until a
game this machine hosts or plays alone (NONE: the setting's) */
void shadowrun_mode_set_host_version(short version);
/* this machine's own version (its setting), whoever hosts */
short shadowrun_mode_own_version(void);
/* the version a host said in its options (shadowrun_network.c reads
them), NONE none heard */
short shadowrun_mode_host_options_version(void);

/* where its two builds draw or play a feature differently, both are kept
as styles, one picked per feature (shadowrun_mode_style): its default
the better one on every map (or the open map's own build, "map"); a
switch per feature, HALO_SHADOWRUN_STYLE_<FEATURE> = 2004, 2005, map or
best, until a settings page has them */
enum
{
	_shadowrun_style_2004 = 0,
	_shadowrun_style_2005,
	NUMBER_OF_SHADOWRUN_STYLES
};
enum
{
	_shadowrun_feature_hud = 0,  /* 2004's slot name and pips; 2005's slot boxes */
	_shadowrun_feature_wheel,    /* 2004's eight place wheel; 2005's pentagon */
	_shadowrun_feature_buy_menu, /* the text menu (both); 2005's race page first */
	NUMBER_OF_SHADOWRUN_FEATURES
};
short shadowrun_mode_style(short feature);
/* the 2005 wheel's assignment scheme, 0 to 6 (6 its maps' own) */
short shadowrun_mode_wheel_scheme(void);
/* 2005's HUD style draws Halo's own weapon and unit HUD (ammunition,
shields and health, motion sensor) and "Hold BACK for score" in none of
their places: its slot boxes and columns take them (Punny88's frames of
it; its own 0xD1D90 calls them, the maps' wphi and unhi drawn) */
boolean shadowrun_mode_hud_replaces_stock(void);
/* (hud_messaging.c) where Halo's HUD messages start in a full height view:
in the mode, under its HUD's top left (its slot boxes, or 2004's slot name),
which they would cover; elsewhere the top given */
#define SHADOWRUN_MODE_HUD_MESSAGES_TOP 142
short shadowrun_mode_hud_messages_top(short top);
/* a game type the map can't hold (its flags, hills or starts missing):
logged, and said on screen to each local player once they spawn */
void shadowrun_mode_map_cannot_hold(long game_type);
/* that line, once: TRUE and the text while one waits */
boolean shadowrun_mode_take_map_message(wchar_t *message, long size);

/* the open map's tag cache past the mode's (stubbs_mode_tag_cache_offset):
0x2EE000 for a 2005 map, else 0 */
unsigned long shadowrun_mode_tag_cache_offset(void);

/* the campaign level the menus' LOAD CAMPAIGN plays: its ui.map's build's
one (2005: The Artifact, levels\test\hangemhigh\missionlet; 2004: sp2) */
char const *shadowrun_mode_campaign_level(void);

/* its hooks in the map code (map_kind.h: its kind, its menus in
assets_shadowrun/maps, its levels its own campaign's), registered at the
start (shell_xbox.c) */
void shadowrun_mode_register(void);

/* at the start, in Shadowrun mode: its saves in <save root>/shadowrun/,
apart from Halo's, before the game opens any of its files there */
void shadowrun_mode_initialize_saves(void);

/* a line in debug.txt, "shadowrun: ...", in Shadowrun mode only */
void shadowrun_mode_log(char const *format, ...);
/* whether this machine is in an online game (hosting for the internet, a
dedicated server, or joined to an internet host; not system link or LAN),
and a cheat refused there (TRUE: refused, logged) */
boolean shadowrun_mode_online_game(void);
boolean shadowrun_mode_cheat_refused(char const *what);
/* the prototype's options in a network game: the host's (it sends them
after its state, shadowrun_network.c), else config.toml's */
int shadowrun_mode_host_options_size(void);
int shadowrun_mode_host_options_write(unsigned char *bytes);
void shadowrun_mode_host_options_read(unsigned char const *bytes, int size);
char const *shadowrun_mode_option_string(char const *key);
long shadowrun_mode_option_integer(char const *key);
boolean shadowrun_mode_option_boolean(char const *key);
/* port: how many weapons a player carries in a game (the host's
shadowrun.weapon_slots, 1 to 4); 2, Halo's, outside the mode */
short shadowrun_mode_weapon_slots(void);
/* a line for the first local player in its game; a version's name */
void shadowrun_mode_say(char const *text);
char const *shadowrun_mode_version_label(char const *value);
short shadowrun_mode_campaign_rows(void);
char const *shadowrun_mode_campaign_row_level(long row);
/* a FASA arena's name as Halo Classic Hub names it in the mode (Dig Site),
else NULL */
char const *shadowrun_mode_map_name(char const *map);

/* (game_engine_shadowrun.c) the rounds a team needs to win, 0 without
Shadowrun's game type */
long game_engine_shadowrun_rounds_to_win(void);
/* ... and as its listing says it, in its lobby too (the prototypes' 7) */
long game_engine_shadowrun_listed_rounds_to_win(void);

/* (the pregame screen, after Halo's filler) Halo Classic Hub's 16 player
roster in its seventh part, from the network game's players (their
0x404300; thanks to Halo Classic Hub, Punny88) */
struct widget_instance;
void shadowrun_lobby_roster_update(struct widget_instance *screen);

#endif
