/*
H3_FRONT_SCREENS.INC

Chupathingy's own Halo 3 front end, for Halo 3 files with no mainmenu.map
(MCC's; the Xbox 360's without it; any with [halo3] front_end =
"chupathingy"). Included by halo2/h3_menu_basic.c, whose logic it shares:
the custom games lobby and its options, the LAN and online lists, DIRECT IP,
matchmaking, the profile and its look. What is ours here: the screens' flow
- Halo 3's front end's: the main menu's CAMPAIGN, MATCHMAKING, CUSTOM GAMES,
FORGE, THEATER and SETTINGS, and the lobbies they open - and how all of it
is drawn: the Online menu style of the owner's Halo CE Vita (navy panels,
orange bars, Saira Semi Condensed: the pieces below) over a level of the
player's files as the live background (h3_front_scene.inc). The words are
ours; the names, descriptions, emblems, colours and armour choices are the
player's files' own.

[halo3] front_end: "auto" (Halo 3's own front end where the files have
mainmenu.map, else this one), "chupathingy" (this one, whatever the files),
"basic" (the earlier stand-in: h3_menu_basic.c's own screens). Halo 3: ODST
has its own rows: CAMPAIGN, FIREFIGHT, SETTINGS, QUIT.

Screens (each a _basic_screen_* of h3_menu_basic.c's):
- the main menu: CAMPAIGN, MATCHMAKING, CUSTOM GAMES, JOIN GAME, FORGE,
  THEATER, FRIENDS and CLAN (where Delta is on: h3_social.h's screens),
  SETTINGS, QUIT;
- the campaign lobby (MISSION, DIFFICULTY, CO-OP PLAYERS, PLAY ON: This PC
  or Local Network - h3_coop.c's split screen, h3_net.c's network co-op -,
  START GAME) and its SELECT MISSION and SELECT DIFFICULTY; the missions are
  those of the files, named and described by maps\info, in Halo 3's order;
  the difficulty icons are a campaign level's own (difficulty_large_ui's
  sprites), our own marks where none is read;
- the custom games lobby: PLAY ON (This PC, Local Network, Online), then the
  basic lobby's rows, GAME TYPE opening SELECT GAME TYPE;
- JOIN GAME: LAN GAMES, ONLINE GAMES, JOIN BY ADDRESS (the basic screens);
- the Forge lobby: MAP, START FORGE (forge.c's Halo 3 Forge on the map, as
  the full front end's START FORGE; else the map as a local game);
- the Theater lobby: FILM, PLAY FILM - no film list in this build yet;
- SETTINGS, three tabs (LB / RB, Q / E): CONTROLS (this engine's controls
  page on Halo 3's keys; MORE SETTINGS, the Guide's), APPEARANCE (the basic
  profile screen: profile, name, species, armour, colours, emblem), DISPLAY
  (brightness, the front end's style and background).
The presses play Halo 3's own front end sounds (h3_front_scene.inc).
*/

#if defined(HALO_GAME_BROWSER)

#if defined(HALO_GUIDE)
#include "guide.h"
#endif

void platform_request_quit(void);
long halo_screen_width(void);
/* (the build's version and commit, as the other titles' menus show it: build_identity.c) */
char const *build_identity_watermark(void);
short forge_map_count(void);
boolean forge_map_available(short map_index);
char const *forge_map_path(short map_index);
boolean forge_game_start(short map_index, char const *variant_file, char *why, int why_size);
int config_boolean(char const *name);
int config_set(const char *name, const char *value);
void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);
void h3_bitmap_free(unsigned char *pixels);

/* the type's sizes. The layout's 480 lines fill the window's height (ui_overlay.c), so the words grow with the window.
A row's words are set as large as Halo 3's own main menu's rows: their capitals are 15 px high at 720 lines on the
Xbox 360 files' front end (16 at 2:3 of 1080), about 0.44 of the size given (FRONT_CAP). The other words are a third
larger than before (FRONT_TYPE), the titles as they were */
#define FRONT_TYPE 1.3f
#define FT(size) ((size) * FRONT_TYPE)
#define FRONT_ROW_TYPE 22.0f
#define FRONT_CAP 0.444f
#define FRONT_CAP_TOP 0.278f
/* (a row's words with their capitals in the middle of its bar) */
#define FRONT_ROW_TEXT_Y (0.5f * ((float)FRONT_ROW_HEIGHT - FRONT_CAP * FRONT_ROW_TYPE) - FRONT_CAP_TOP * FRONT_ROW_TYPE)

enum
{
	FRONT_MISSIONS = 11,
	FRONT_ROW_HEIGHT = 19,
	FRONT_ROW_STEP = 21,
	FRONT_LIST_SHOWN = 12,
	FRONT_ART_KEY = 0x48334600,
	/* (the settings tabs) */
	_front_tab_controls = 0,
	_front_tab_appearance,
	_front_tab_display,
	NUMBER_OF_FRONT_TABS,
	/* (PLAY ON's choices) */
	_front_on_this_pc = 0,
	_front_on_network,
	_front_on_online,
	/* (the campaign lobby's rows) */
	_front_campaign_mission = 0,
	_front_campaign_difficulty,
	_front_campaign_players,
	_front_campaign_play_on,
	_front_campaign_start,
	NUMBER_OF_FRONT_CAMPAIGN_ROWS,
	/* (JOIN GAME's) */
	_front_join_lan = 0,
	_front_join_online,
	_front_join_address,
	NUMBER_OF_FRONT_JOIN_ROWS,
	/* (the Forge lobby's) */
	_front_forge_map = 0,
	_front_forge_start,
	NUMBER_OF_FRONT_FORGE_ROWS,
	/* (CONTROLS' and DISPLAY's) */
	_front_controls_page = 0,
	_front_controls_more,
	NUMBER_OF_FRONT_CONTROLS_ROWS,
	_front_display_brightness = 0,
	_front_display_style,
	_front_display_background,
	NUMBER_OF_FRONT_DISPLAY_ROWS,
};

/* Halo 3's campaign, in its order (the files' maps\info names and describes each) */
static char const *const front_mission_files[FRONT_MISSIONS] =
{
	"005_intro", "010_jungle", "020_base", "030_outskirts", "040_voi", "050_floodvoi", "070_waste", "100_citadel", "110_hc",
	"120_halo", "130_epilogue",
};
static char const *const front_difficulties[4] = { "Easy", "Normal", "Heroic", "Legendary" };
static char const *const front_difficulty_lines[4] =
{
	"Your foes go down quickly and hit softly. For a first time through the story.",
	"The fight as it was meant to be played. A fair challenge.",
	"Tougher, smarter enemies that work together. For players who know the game.",
	"The enemies at their deadliest. Every encounter is a fight to survive.",
};

static struct
{
	boolean missions_read;
	short mission_count;
	struct basic_map missions[FRONT_MISSIONS];
	short mission, difficulty;
	short play_on;              /* the custom games lobby's PLAY ON */
	short campaign_on;          /* the campaign lobby's: This PC or Local Network */
	boolean lobby_top;          /* the custom games lobby's focus on PLAY ON, above the basic lobby's rows */
	short tab;
	short forge_map;            /* a basic.maps index */
	boolean maps_for_forge;     /* SELECT MAP opened from the Forge lobby */
	boolean quit_asked;
	boolean clan_from_main;     /* CLAN opened from the main menu, not FRIENDS' clan row */
	/* (ODST: its levels' descriptions, maps\info's, by basic_odst_levels' order; read once) */
	boolean odst_read;
	char odst_descriptions[BASIC_ODST_LEVELS][400];
	/* the difficulty icons' sheet read (a campaign level's difficulty_large_ui), and whether that was tried */
	boolean icons_tried;
	unsigned char *icons;
	unsigned long icons_width, icons_height;
	float icon_cells[4][4];     /* (each difficulty's sprite: left, right, top, bottom, 0..1 of the sheet) */
	unsigned long started_at;
} front = { FALSE, 0, { { "" } }, 1, 1, _front_on_network, _front_on_this_pc, FALSE, _front_tab_appearance };

/* ---------- which front end */

/* [halo3] front_end's value: "auto" (or none), "chupathingy", "basic" */
static char const *front_end_setting(void)
{
	char const *value = config_string("halo3.front_end");

#if defined(HALO_VITA)
	/* (the Vita: the basic front end unless HALO_H3_FRONT_END asks for this one - it draws through the overlay, which
	is not proven on the Vita yet. The Vita's settings have no [halo3] front_end: the environment, env.txt, is read) */
	if (!value || !value[0])
		value = getenv("HALO_H3_FRONT_END");
	return value && value[0] && strcmp(value, "auto") ? value : "basic";
#else
	return value && value[0] ? value : "auto";
#endif
}

/* whether this front end is the one up, not the basic one's own screens: Halo 3 mode's front end without mainmenu.map
(h3_menu_basic_active) - Halo 3: ODST's too, its own rows -, [halo3] front_end not "basic" */
boolean h3_front_ours(void)
{
	return h3_menu_basic_active() && strcmp(front_end_setting(), "basic") != 0;
}

/* ---------- the missions */

static void front_missions_read(void)
{
	short k;

	if (front.missions_read)
		return;
	front.missions_read = TRUE;
	front.mission_count = 0;
	for (k = 0; k < FRONT_MISSIONS; k++)
	{
		struct basic_map *mission = &front.missions[front.mission_count];
		char path[300];
		unsigned char data[0x444];
		FILE *file;

		if (!halo2_mode_map_installed(front_mission_files[k]))
			continue;
		memset(mission, 0, sizeof(*mission));
		snprintf(mission->file, sizeof(mission->file), "%s", front_mission_files[k]);
		snprintf(mission->title, sizeof(mission->title), "%s", front_mission_files[k]);
		snprintf(path, sizeof(path), "%sinfo\\%s.mapinfo", H3_MAPS_FOLDER, mission->file);
		if ((file = fopen(path, "rb")) != NULL)
		{
			if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4) &&
				(data[0x44] || data[0x45]) && !(data[0x44] == 0 && data[0x45] == '$'))
			{
				utf8_of_be16(data + 0x44, 0x20, mission->title, sizeof(mission->title));
				utf8_of_be16(data + 0x344, 0x80, mission->description, sizeof(mission->description));
			}
			fclose(file);
		}
		front.mission_count++;
	}
	/* (the first mission chosen: Sierra 117, the first played, where it is there) */
	front.mission = 0;
	for (k = 0; k < front.mission_count; k++)
		if (!strcmp(front.missions[k].file, "010_jungle"))
			front.mission = k;
	platform_log("h3 front: %d campaign missions in the files", (int)front.mission_count);
}

/* (ODST) its levels' descriptions, from maps\info as Halo 3's missions' (none where the file is not there) */
static void front_odst_read(void)
{
	short k;

	if (front.odst_read)
		return;
	front.odst_read = TRUE;
	for (k = 0; k < BASIC_ODST_LEVELS; k++)
	{
		char path[300];
		unsigned char data[0x444];
		FILE *file;

		front.odst_descriptions[k][0] = 0;
		snprintf(path, sizeof(path), "%sinfo\\%s.mapinfo", H3_MAPS_FOLDER, basic_odst_levels[k].file);
		if ((file = fopen(path, "rb")) != NULL)
		{
			if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4))
				utf8_of_be16(data + 0x344, 0x80, front.odst_descriptions[k], sizeof(front.odst_descriptions[k]));
			fclose(file);
		}
	}
}

/* the difficulty icons: the files' own, a campaign level's difficulty_large_ui, each its sheet's sprite as the tag's
first sequence places it (Easy, Normal, Heroic, Legendary: its sprites in order, as Halo 3's own front end draws the
sheet - h3_menu.c). Where the tag has no such sequence our own marks are drawn */
static void front_icons_read(void)
{
	short k;

	if (front.icons_tried)
		return;
	front.icons_tried = TRUE;
	for (k = 0; k < front.mission_count && !front.icons; k++)
	{
		char why[H3_CACHE_WHY_SIZE];
		struct h3_cache *cache = h3_cache_open(h3_maps_directory_of(front.missions[k].file), front.missions[k].file, why, sizeof(why));
		long tag;

		if (!cache)
			continue;
		if ((tag = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\pregame_lobby\\difficulty_large_ui")) != NONE)
		{
			struct h3fxt_sprite sprites[8];
			long sequences = h3fxt_sequence_count(cache, tag), count = sequences > 0 ? h3fxt_sprites(cache, tag, 0, 0, sprites, 8) : 0, j;
			unsigned char *pixels = NULL;
			unsigned long width = 0, height = 0;

			for (j = 0; j < count && j < 8; j++)
				platform_log("h3 front: %s's difficulty icons: sequence 0's sprite %ld at %.4f..%.4f across, %.4f..%.4f down", front.missions[k].file,
					j, sprites[j].bounds[0], sprites[j].bounds[1], sprites[j].bounds[2], sprites[j].bounds[3]);
			if (count >= 4)
				h3_bitmap_image_read_rgba(cache, tag, 0, &pixels, &width, &height);
			if (pixels && width && height && (front.icons = malloc(width * height * 4)) != NULL)
			{
				memcpy(front.icons, pixels, width * height * 4);
				front.icons_width = width;
				front.icons_height = height;
				for (j = 0; j < 4; j++)
					memcpy(front.icon_cells[j], sprites[j].bounds, sizeof(front.icon_cells[j]));
			}
			else if (count < 4)
				platform_log("h3 front: %s's difficulty icons: %ld sequences, %ld sprites in the first: our own marks", front.missions[k].file,
					sequences, count);
			if (pixels)
				h3_bitmap_free(pixels);
		}
		h3_cache_close(cache);
		platform_log("h3 front: difficulty icons from %s: %s", front.missions[k].file, front.icons ? "read" : "none");
	}
}

/* ---------- the rows of each of this front end's screens */

/* whether Delta is on (network.online): FRIENDS and CLAN shown */
static boolean front_delta_on(void)
{
	return config_boolean("network.online") != 0;
}

static short front_main_rows(short *rows)
{
	short count = 0;

	/* (Halo 3: ODST, offline: its campaign and Firefight - the basic front end's lists -, SETTINGS and QUIT) */
	if (halo3odst_mode_active())
	{
		rows[count++] = _basic_main_campaign;
		rows[count++] = _basic_main_firefight;
		rows[count++] = _basic_main_settings;
		rows[count++] = _basic_main_quit;
		return count;
	}
#if BASIC_GAME_PICKER
	/* (a console's picker: its CAMPAIGN dimmed, the port's words under it - the basic front end's row) */
	rows[count++] = _basic_main_console_campaign;
#else
	rows[count++] = _basic_main_campaign;
#endif
#if defined(HALO_GUIDE)
	rows[count++] = _basic_main_matchmaking;
#endif
	rows[count++] = _basic_main_custom;
	rows[count++] = _basic_main_join;
#if !defined(HALO_VITA)
	/* (no Forge on the Vita: its Halo 3 plays custom games alone) */
	rows[count++] = _basic_main_forge;
#endif
	rows[count++] = _basic_main_theater;
	/* (Delta's friends and clan - h3_social.h -, where Delta is on) */
	if (front_delta_on())
	{
		rows[count++] = _basic_main_friends;
		rows[count++] = _basic_main_clan;
	}
	rows[count++] = _basic_main_settings;
	rows[count++] = _basic_main_quit;
	return count;
}

static short front_row_count(void)
{
	switch (basic.screen)
	{
	case _basic_screen_main:
	{
		short rows[NUMBER_OF_BASIC_MAIN_ROWS];

		return front_main_rows(rows);
	}
	case _basic_screen_campaign3: return NUMBER_OF_FRONT_CAMPAIGN_ROWS;
	case _basic_screen_missions: return front.mission_count;
	case _basic_screen_difficulty: return 4;
	case _basic_screen_join: return NUMBER_OF_FRONT_JOIN_ROWS;
	case _basic_screen_forge: return NUMBER_OF_FRONT_FORGE_ROWS;
	case _basic_screen_controls: return NUMBER_OF_FRONT_CONTROLS_ROWS;
	case _basic_screen_display: return NUMBER_OF_FRONT_DISPLAY_ROWS;
	case _basic_screen_games: return BASIC_GAMES;
	/* (APPEARANCE: the profile's rows less SCREEN BRIGHTNESS, which is DISPLAY's here) */
	case _basic_screen_profile: return NUMBER_OF_BASIC_PROFILE_ROWS - 1;
	}
	return NONE;
}

/* ---------- what the rows do */

/* the custom games lobby hosted on PLAY ON's network (a lobby up on another one left first) */
static boolean front_lobby_host(short on)
{
	struct h3_net_game game;
	short mode = on == _front_on_this_pc ? H3_NET_LOCAL : on == _front_on_online ? H3_NET_LISTED : H3_NET_SYSTEM_LINK;

	if (!basic.map_count)
	{
		note("No Halo 3 multiplayer maps were found in your files.");
		return FALSE;
	}
	if (h3_net_mode() != H3_NET_NONE)
		h3_net_leave("the lobby's PLAY ON changed");
	lobby_game(&game);
	if (!h3_net_host(mode, &game))
	{
		note(on == _front_on_online ? "Couldn't host online. Check that internet play is on in the Guide." :
			"Couldn't host the game.");
		return FALSE;
	}
	/* (no network on this machine: h3_net_host made the lobby this PC's alone, and PLAY ON says so) */
	if (on != _front_on_this_pc && h3_net_mode() == H3_NET_LOCAL)
	{
		on = _front_on_this_pc;
		note("No network was found, so the game is on this PC.");
	}
	front.play_on = on;
	platform_log("h3 front: CUSTOM GAMES: hosted on %s: %s on %s", on == _front_on_this_pc ? "this PC" :
		on == _front_on_online ? "online" : "the local network", game.variant, game.map);
	return TRUE;
}

/* the campaign's mission as a network game (System Link co-op: every machine in the lobby loads it) */
static void front_campaign_game(struct h3_net_game *out)
{
	memset(out, 0, sizeof(*out));
	if (front.mission >= 0 && front.mission < front.mission_count)
		snprintf(out->map, sizeof(out->map), "levels\\solo\\%s\\%s", front.missions[front.mission].file, front.missions[front.mission].file);
	snprintf(out->variant, sizeof(out->variant), "coop");
	out->coop = TRUE;
	out->difficulty = front.difficulty;
}

static void front_campaign_play_on(short on)
{
	struct h3_net_game game;

	if (on == front.campaign_on)
		return;
	if (h3_net_mode() != H3_NET_NONE)
		h3_net_leave("the campaign lobby's PLAY ON changed");
	front.campaign_on = _front_on_this_pc;
	if (on == _front_on_network)
	{
		front_campaign_game(&game);
		if (!h3_net_host(H3_NET_SYSTEM_LINK, &game))
		{
			note("Couldn't open the game to your network.");
			return;
		}
		/* (no network on this machine: the mission stays this PC's) */
		if (h3_net_mode() == H3_NET_LOCAL)
		{
			h3_net_leave("no network for the campaign lobby");
			note("No network was found, so the mission is played on this PC.");
			platform_log("h3 front: CAMPAIGN: PLAY ON this PC (no network)");
			return;
		}
		front.campaign_on = _front_on_network;
	}
	platform_log("h3 front: CAMPAIGN: PLAY ON %s", front.campaign_on == _front_on_network ? "the local network" : "this PC");
}

static void front_campaign_start(void)
{
	char level[128];
	struct basic_map const *mission = front.mission >= 0 && front.mission < front.mission_count ? &front.missions[front.mission] : NULL;

	if (!mission)
	{
		note("No campaign missions were found in your files.");
		return;
	}
	if (h3_net_mode() == H3_NET_JOINED)
	{
		note("The host starts the mission.");
		return;
	}
	snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", mission->file, mission->file);
	platform_log("h3 front: CAMPAIGN: %s on %s%s", level, front_difficulties[front.difficulty],
		front.campaign_on == _front_on_network ? " (network co-op)" : "");
	if (front.campaign_on == _front_on_network && h3_net_is_host())
	{
		struct h3_net_game game;

		front_campaign_game(&game);
		h3_net_set_game(&game);
		if (!h3_net_start())
			note("The mission couldn't start.");
		return;
	}
	main_set_difficulty(front.difficulty);
	/* (the first controller's player and one for each controller joined on this screen: split screen co-op) */
	h3_coop_lobby_start();
	main_set_map_name(level);
}

/* a multiplayer map's place in Forge's table of maps (forge.c: those Halo 3 Forge edits), NONE: not one of them */
static short front_forge_index(short map)
{
	char level[128];
	short k;

	if (map < 0 || map >= basic.map_count)
		return NONE;
	snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", basic.maps[map].file, basic.maps[map].file);
	for (k = 0; k < forge_map_count(); k++)
		if (forge_map_path(k) && !_stricmp(forge_map_path(k), level) && forge_map_available(k))
			return k;
	return NONE;
}

/* the next map Forge edits from map on, delta 1 or -1 (map itself when it is one and delta 0) */
static short front_forge_step(short map, short delta)
{
	short k, at;

	for (k = 0; k <= basic.map_count; k++)
	{
		at = (short)(((map + delta * (k + (delta ? 1 : 0))) % basic.map_count + basic.map_count) % basic.map_count);
		if (front_forge_index(at) != NONE)
			return at;
	}
	return map;
}

/* START FORGE: Halo 3's Forge on the map (forge.c's table of maps has Halo 3's levels), on for this run; else the map as
a local game */
static void front_forge_start(void)
{
	char level[128], why[160];
	short map_index;
	struct basic_map const *map = front.forge_map >= 0 && front.forge_map < basic.map_count ? &basic.maps[front.forge_map] : NULL;

	if (!map)
	{
		note("No Halo 3 multiplayer maps were found in your files.");
		return;
	}
	snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", map->file, map->file);
	for (map_index = 0; map_index < forge_map_count(); map_index++)
	{
		char const *path = forge_map_path(map_index);

		if (!path || _stricmp(path, level))
			continue;
		why[0] = 0;
		if (!config_boolean("game.forge") && config_set("game.forge", "true"))
			platform_log("h3 front: FORGE: Forge turned on for this run (game.forge)");
		if (forge_game_start(map_index, NULL, why, sizeof(why)))
		{
			platform_log("h3 front: FORGE: %s started as Halo 3's Forge", level);
			return;
		}
		platform_log("h3 front: FORGE: %s did not start as Forge (%s)", level, why[0] ? why : "no reason given");
		break;
	}
	platform_log("h3 front: FORGE: %s as a local game (no Forge for it in this build)", level);
	game_set_game_variant_from_name("slayer");
	main_set_map_name(level);
}

/* the DISPLAY tab's style and background rows: their values in turn */
static void front_setting_step(char const *key, char const *const *values, short count, short delta)
{
	char const *now = config_string(key);
	short k;

#if defined(HALO_VITA)
	/* (the Vita's background is always plain: h3fs_background) */
	if (!strcmp(key, "halo3.menu_background"))
		return;
#endif
	for (k = 0; k < count && !(now && !strcmp(now, values[k])); k++)
		;
	k = (short)(k >= count ? 0 : (k + delta + count) % count);
	platform_log("h3 front: %s = \"%s\" (%s)", key, values[k], config_write_string(key, values[k]) ? "written" : "not written");
}

static char const *const front_style_values[] = { "auto", "chupathingy", "basic" };
static char const *const front_style_names[] = { "Automatic", "Chupathingy", "Basic" };
static char const *const front_background_values[] = { "level", "live", "still", "plain" };
static char const *const front_background_names[] = { "Live Level", "Live Every Time", "Still View", "Plain" };

static short front_value_index(char const *key, char const *const *values, short count)
{
	char const *now = config_string(key);
	short k;

#if defined(HALO_VITA)
	/* (the Vita's background is always plain: h3fs_background) */
	if (!strcmp(key, "halo3.menu_background"))
		return 3;
#endif
	for (k = 0; k < count; k++)
		if (now && !strcmp(now, values[k]))
			return k;
	return 0;
}

static void front_tab_open(short tab)
{
	front.tab = (short)((tab + NUMBER_OF_FRONT_TABS) % NUMBER_OF_FRONT_TABS);
	screen_open(front.tab == _front_tab_controls ? _basic_screen_controls : front.tab == _front_tab_display ? _basic_screen_display :
		_basic_screen_profile);
}

static boolean front_maps_for_forge(void)
{
	return front.maps_for_forge;
}

/* (h3_coop.c's controllers 2 to 4 join and leave) the campaign lobby up, on this PC */
static boolean front_campaign_here(void)
{
	return basic.screen == _basic_screen_campaign3 && front.campaign_on == _front_on_this_pc;
}

/* (back from a game) the lobby kept is the campaign's, a network co-op game's */
static boolean front_lobby_kept_campaign(void)
{
	struct h3_net_game game;

	if (!h3_net_game_get(&game) || !game.coop)
		return FALSE;
	front.campaign_on = _front_on_network;
	return TRUE;
}

static void front_tab_step(short delta)
{
	front_tab_open((short)(front.tab + delta));
}

/* A on one of this front end's screens; FALSE: the basic front end's own handling */
static boolean front_accept(void)
{
	short focus = basic.focus[basic.screen];

	switch (basic.screen)
	{
	case _basic_screen_main:
	{
		short rows[NUMBER_OF_BASIC_MAIN_ROWS], count = front_main_rows(rows), row = focus >= 0 && focus < count ? rows[focus] : NONE;

		switch (row)
		{
		case _basic_main_campaign:
		case _basic_main_firefight:
			if (halo3odst_mode_active())
			{
				front_odst_read();
				screen_open(row == _basic_main_campaign ? _basic_screen_campaign : _basic_screen_firefight);
				platform_log("h3 front: ODST: %s", row == _basic_main_campaign ? "CAMPAIGN" : "FIREFIGHT");
				return TRUE;
			}
			front_missions_read();
			front_icons_read();
			front.campaign_on = _front_on_this_pc;
			screen_open(_basic_screen_campaign3);
			basic.focus[_basic_screen_campaign3] = _front_campaign_start;
			platform_log("h3 front: CAMPAIGN");
			return TRUE;
		case _basic_main_console_campaign:
			note(campaign_refused());
			return TRUE;
		case _basic_main_custom:
			if (front_lobby_host(front.play_on == _front_on_online && !online_offered() ? _front_on_network : front.play_on))
			{
				front.lobby_top = FALSE;
				screen_open(_basic_screen_lobby);
			}
			return TRUE;
		case _basic_main_join:
			screen_open(_basic_screen_join);
			return TRUE;
		case _basic_main_forge:
			if (front_forge_index(front.forge_map) == NONE)
				front.forge_map = front_forge_step(basic.map, 0);
			screen_open(_basic_screen_forge);
			basic.focus[_basic_screen_forge] = _front_forge_start;
			platform_log("h3 front: FORGE");
			return TRUE;
		/* (THEATER: the basic front end's Theater lobby and SELECT FILM - the films this engine records, h3_film.h -,
		drawn and pressed by it: front_draw leaves them to it) */
		case _basic_main_theater:
			screen_open(_basic_screen_theater);
			platform_log("h3 front: THEATER");
			return TRUE;
		case _basic_main_friends:
		case _basic_main_clan:
			h3_social_screen(1);
			basic_social_read();
			front.clan_from_main = row == _basic_main_clan;
			screen_open(row == _basic_main_clan ? _basic_screen_clan : _basic_screen_friends);
			basic.focus[basic.screen] = 0;
			platform_log("h3 front: %s (%d rows)", row == _basic_main_clan ? "CLAN" : "FRIENDS",
				row == _basic_main_clan ? basic_social.clan_count : basic_social.count);
			return TRUE;
		case _basic_main_settings:
			front_tab_open(front.tab);
			platform_log("h3 front: SETTINGS");
			return TRUE;
		case _basic_main_quit:
			front.quit_asked = TRUE;
			return TRUE;
		case _basic_main_matchmaking:
			platform_log("h3 front: MATCHMAKING");
			h3_match_open();
			screen_open(_basic_screen_matchmaking);
			return TRUE;
		}
		return TRUE;
	}
	case _basic_screen_campaign3:
		switch (focus)
		{
		case _front_campaign_mission:
			screen_open(_basic_screen_missions);
			basic.focus[_basic_screen_missions] = front.mission;
			break;
		case _front_campaign_difficulty:
			screen_open(_basic_screen_difficulty);
			basic.focus[_basic_screen_difficulty] = front.difficulty;
			break;
		case _front_campaign_play_on:
			front_campaign_play_on(front.campaign_on == _front_on_this_pc ? _front_on_network : _front_on_this_pc);
			break;
		case _front_campaign_start:
			front_campaign_start();
			break;
		}
		return TRUE;
	case _basic_screen_missions:
		if (focus >= 0 && focus < front.mission_count)
			front.mission = focus;
		basic.screen = _basic_screen_campaign3;
		return TRUE;
	case _basic_screen_difficulty:
		if (focus >= 0 && focus < 4)
			front.difficulty = focus;
		basic.screen = _basic_screen_campaign3;
		return TRUE;
	case _basic_screen_lobby:
		if (front.lobby_top)
		{
			if (h3_net_mode() != H3_NET_JOINED)
				front_lobby_host((short)((front.play_on + 1) % (online_offered() ? 3 : 2)));
			return TRUE;
		}
		if (h3_net_mode() != H3_NET_JOINED && focus == _basic_lobby_game)
		{
			screen_open(_basic_screen_games);
			basic.focus[_basic_screen_games] = basic.game;
			return TRUE;
		}
		front.maps_for_forge = FALSE;
		return FALSE;
	case _basic_screen_games:
		if (focus >= 0 && focus < BASIC_GAMES)
		{
			struct h3_net_game game;

			basic.game = focus;
			lobby_game(&game);
			h3_net_set_game(&game);
			platform_log("h3 front: GAME TYPE %s", basic_games[basic.game].variant);
		}
		basic.screen = _basic_screen_lobby;
		return TRUE;
	case _basic_screen_maps:
		if (front.maps_for_forge)
		{
			if (front_forge_index(focus) == NONE)
			{
				note("Forge doesn't edit this map yet.");
				return TRUE;
			}
			front.forge_map = focus;
			basic.screen = _basic_screen_forge;
			return TRUE;
		}
		return FALSE;
	case _basic_screen_join:
		if (focus == _front_join_lan)
		{
			h3_net_search(TRUE);
			screen_open(_basic_screen_browser);
		}
		else if (focus == _front_join_online)
		{
			if (!online_offered())
			{
				note("Online games aren't in this build.");
				return TRUE;
			}
			basic.online_at = 0;
			screen_open(_basic_screen_online);
		}
		else
			screen_open(_basic_screen_direct);
		return TRUE;
	case _basic_screen_forge:
		if (focus == _front_forge_map)
		{
			front.maps_for_forge = TRUE;
			screen_open(_basic_screen_maps);
			basic.focus[_basic_screen_maps] = front.forge_map;
		}
		else
			front_forge_start();
		return TRUE;
	case _basic_screen_friends:
		front.clan_from_main = FALSE;
		return FALSE;
	case _basic_screen_controls:
#if BASIC_CONTROLS_PAGE
		if (focus == _front_controls_page)
		{
			platform_log("h3 front: CONTROLS: the controls page, Halo 3's (%s)", menu_controls_open(3, -1, FALSE) ? "opened" : "not available");
			return TRUE;
		}
#endif
#if defined(HALO_GUIDE)
		if (focus == _front_controls_more)
		{
			guide_open_setting("display.field_of_view");
			platform_log("h3 front: MORE SETTINGS: the Guide's settings");
			return TRUE;
		}
#endif
		note("Not in this build.");
		return TRUE;
	case _basic_screen_display:
		if (focus == _front_display_brightness)
			look_change(_basic_profile_brightness, 1);
		else if (focus == _front_display_style)
			front_setting_step("halo3.front_end", front_style_values, 3, 1);
		else
			front_setting_step("halo3.menu_background", front_background_values, 4, 1);
		return TRUE;
	}
	return FALSE;
}

/* QUIT's question: up, and answered */
static boolean front_quit_asked(void)
{
	return front.quit_asked;
}

static void front_quit_answer(boolean quit)
{
	front.quit_asked = FALSE;
	if (quit)
	{
		platform_log("h3 front: QUIT");
		platform_request_quit();
	}
}

/* B on one of this front end's screens; FALSE: the basic front end's own */
static boolean front_back(void)
{
	switch (basic.screen)
	{
	case _basic_screen_main:
		front.quit_asked = FALSE;
		return TRUE;
	case _basic_screen_campaign3:
		if (h3_net_mode() != H3_NET_NONE)
			h3_net_leave("B in the campaign lobby");
		front.campaign_on = _front_on_this_pc;
		screen_open(_basic_screen_main);
		return TRUE;
	case _basic_screen_missions:
	case _basic_screen_difficulty:
		basic.screen = _basic_screen_campaign3;
		return TRUE;
	case _basic_screen_games:
		basic.screen = _basic_screen_lobby;
		return TRUE;
	case _basic_screen_maps:
		if (front.maps_for_forge)
		{
			basic.screen = _basic_screen_forge;
			return TRUE;
		}
		return FALSE;
	case _basic_screen_join:
	case _basic_screen_forge:
	case _basic_screen_controls:
	case _basic_screen_display:
		screen_open(_basic_screen_main);
		return TRUE;
	/* (CLAN opened from the main menu: back to it) */
	case _basic_screen_clan:
		if (!front.clan_from_main)
			return FALSE;
		h3_social_screen(0);
		front.clan_from_main = FALSE;
		screen_open(_basic_screen_main);
		return TRUE;
	case _basic_screen_profile:
		if (basic.naming)
			return FALSE;
		halo2_mode_profile_remember();
		screen_open(_basic_screen_main);
		return TRUE;
	/* (JOIN GAME's lists: back to JOIN GAME, not the main menu) */
	case _basic_screen_browser:
		h3_net_search(FALSE);
		screen_open(_basic_screen_join);
		return TRUE;
	case _basic_screen_online:
		if (basic.password.on)
			return FALSE;
		basic.online_join_asked = 0;
		screen_open(_basic_screen_join);
		return TRUE;
	case _basic_screen_direct:
		if (basic.address.on || h3_net_address_looking())
			return FALSE;
		screen_open(_basic_screen_join);
		return TRUE;
	}
	return FALSE;
}

/* up, down, left, right on one of this front end's screens (or its own parts of the basic ones'); FALSE: the basic
front end's handling */
static boolean front_move(short input, short rows)
{
	short *focus = &basic.focus[basic.screen];

	/* (the custom games lobby: PLAY ON above the basic lobby's rows) */
	if (basic.screen == _basic_screen_lobby && h3_net_mode() != H3_NET_JOINED)
	{
		if (front.lobby_top)
		{
			if (input == _basic_down)
				front.lobby_top = FALSE, *focus = 0;
			else if (input == _basic_up)
				front.lobby_top = FALSE, *focus = (short)(rows - 1);
			else
				front_lobby_host((short)((front.play_on + (input == _basic_left ? -1 : 1) + (online_offered() ? 3 : 2)) % (online_offered() ? 3 : 2)));
			return TRUE;
		}
		if ((input == _basic_up && *focus == 0) || (input == _basic_down && *focus == rows - 1))
		{
			front.lobby_top = TRUE;
			return TRUE;
		}
		return FALSE;
	}
	if (input != _basic_left && input != _basic_right)
		return FALSE;
	switch (basic.screen)
	{
	case _basic_screen_campaign3:
		if (*focus == _front_campaign_difficulty)
			front.difficulty = (short)((front.difficulty + (input == _basic_left ? 3 : 1)) % 4);
		else if (*focus == _front_campaign_mission && front.mission_count > 0)
			front.mission = (short)((front.mission + (input == _basic_left ? front.mission_count - 1 : 1)) % front.mission_count);
		else if (*focus == _front_campaign_play_on)
			front_campaign_play_on(front.campaign_on == _front_on_this_pc ? _front_on_network : _front_on_this_pc);
		return TRUE;
	case _basic_screen_forge:
		if (*focus == _front_forge_map && basic.map_count > 0)
			front.forge_map = front_forge_step(front.forge_map, (short)(input == _basic_left ? -1 : 1));
		return TRUE;
	case _basic_screen_display:
		if (*focus == _front_display_brightness)
			look_change(_basic_profile_brightness, (short)(input == _basic_left ? -1 : 1));
		else if (*focus == _front_display_style)
			front_setting_step("halo3.front_end", front_style_values, 3, (short)(input == _basic_left ? -1 : 1));
		else
			front_setting_step("halo3.menu_background", front_background_values, 4, (short)(input == _basic_left ? -1 : 1));
		return TRUE;
	}
	return FALSE;
}

/* ---------- the sounds (h3_front_scene.inc's: Halo 3's front end's own)

(each frame, after the press of the frame, if any) the sound of what it did: the cursor's for a move up or down (the
focus or the screen changed), the sideways one for a value or a choice changed with left or right, the bumpers' for
SETTINGS' tabs, the error's for a press answered with a note (a row that refuses, something not in this build), else
A's and B's; and the party's when the lobby has a player more than this machine's own */
static void front_press_sound(struct front_press const *before)
{
	static long lobby_players = -1;
	boolean moved = basic.screen != before->screen || basic.focus[basic.screen] != before->focus;

	if (basic.screen == _basic_screen_lobby || basic.screen == _basic_screen_campaign3)
	{
		struct h3_net_player players[H3_NET_LOBBY_MOST];
		long count = h3_net_mode() != H3_NET_NONE ? h3_net_players(players, NUMBEROF(players)) : 0;

		if (lobby_players >= 1 && count > lobby_players)
			h3fs_sound(_h3fs_sound_party_up);
		lobby_players = count;
	}
	else
		lobby_players = -1;
	if (before->input == NONE)
		return;
	if (basic.note_at != before->note_at && (before->input == _basic_accept || before->input == _basic_left ||
		before->input == _basic_right))
	{
		h3fs_sound(_h3fs_sound_error);
		return;
	}
	switch (before->input)
	{
	case _basic_up:
	case _basic_down:
		if (moved || before->side)
			h3fs_sound(_h3fs_sound_cursor);
		break;
	case _basic_left:
	case _basic_right:
		if (before->side || moved)
			h3fs_sound(_h3fs_sound_cursor_side);
		break;
	case _basic_tab_left:
	case _basic_tab_right:
		if (moved)
			h3fs_sound(before->input == _basic_tab_left ? _h3fs_sound_left_bumper : _h3fs_sound_right_bumper);
		break;
	case _basic_accept:
		h3fs_sound(_h3fs_sound_accept);
		break;
	case _basic_back:
		if (moved || before->dialog || before->quit)
			h3fs_sound(_h3fs_sound_back);
		break;
	}
}

/* ---------- drawn: the pieces

The Online menu style of the owner's Halo CE Vita (its tools/online_menu_art.py: deep navy see-through panels, orange
selection bars with a light edge on top and a dark one under, a header band with slanted tabs, thin rules, nameplates
in the player's colour, a dark footer strip with the buttons; Saira Semi Condensed), drawn here from the same
rectangles, gradients and lines, its colours and alphas taken as that script has them. Halo Online's menus were its
design reference; nothing of theirs is used. */

#define FRONT_TEXT 0xF0F4F8FFu
#define FRONT_SOFT 0xC5D0DDFFu
#define FRONT_DIM 0xA6B6CAFFu
#define FRONT_ICE 0x9FB6CCFFu
#define FRONT_WARN 0xFFD27FFFu
/* (the script's palette: navy, its lighter top, the bars' orange and its darker end, the rules' line) */
#define ONLINE_NAVY 0x0E1B34u
#define ONLINE_NAVY_TOP 0x182C50u
#define ONLINE_PANEL 0x101E3Au
#define ONLINE_ORANGE 0xC4703Au
#define ONLINE_ORANGE_MID 0xB06234u
#define ONLINE_ORANGE_DARK 0x96522Cu
#define ONLINE_LINE 0x96B2D6u

/* a colour 0xRRGGBB at an alpha of 0 to 1 */
static unsigned int online_rgba(unsigned int rgb, float alpha)
{
	return (rgb << 8) | (unsigned int)(255.0f * (alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha) + 0.5f);
}

/* a colour between two (0xRRGGBB), share of the way */
static unsigned int online_mix(unsigned int a, unsigned int b, float share)
{
	unsigned int out = 0;
	int shift;

	for (shift = 16; shift >= 0; shift -= 8)
	{
		float from = (float)((a >> shift) & 0xFF), to = (float)((b >> shift) & 0xFF);

		out |= (unsigned int)(from + (to - from) * share + 0.5f) << shift;
	}
	return out;
}

/* a gradient across, from left to right (the overlay's go down): strips of one colour each, alpha a0 to a1 over the
middle at am */
static void online_across(float x, float y, float width, float height, unsigned int rgb, float a0, float am, float a1)
{
	int k, strips = 24;

	for (k = 0; k < strips; k++)
	{
		float share = ((float)k + 0.5f) / (float)strips;
		float a = share < 0.5f ? a0 + (am - a0) * share * 2.0f : am + (a1 - am) * (share - 0.5f) * 2.0f;

		ui_overlay_rect(x + width * (float)k / (float)strips, y, width / (float)strips, height, 0.0f, online_rgba(rgb, a));
	}
}

/* the script's flat_panel: one flat navy, a short lighter gradient at its top */
static void online_panel(float x, float y, float width, float height, float opacity)
{
	float lip = height * 0.05f > 6.0f ? 6.0f : height * 0.05f;

	ui_overlay_rect(x, y + lip, width, height - lip, 0.0f, online_rgba(ONLINE_PANEL, opacity));
	ui_overlay_gradient(x, y, width, lip, 0.0f, online_rgba(ONLINE_NAVY_TOP, opacity), online_rgba(ONLINE_PANEL, opacity));
}

/* the selection: an orange bar with hard ends, a little deeper toward its right, a light edge on top and a dark one
under it */
static void online_bar(float x, float y, float width, float height, float alpha)
{
	int k, strips = 4;

	/* (the orange, then its deeper last quarter laid over it in steps: one bar, no seams) */
	ui_overlay_rect(x, y, width, height, 0.0f, online_rgba(ONLINE_ORANGE, alpha));
	ui_overlay_rect(x + 0.4f * width, y, 0.6f * width, height, 0.0f, online_rgba(ONLINE_ORANGE_MID, 0.5f * alpha));
	for (k = 0; k < strips; k++)
		ui_overlay_rect(x + width * (0.75f + 0.25f * (float)k / (float)strips), y, width * 0.25f * (float)(strips - k) / (float)strips, height, 0.0f,
			online_rgba(ONLINE_ORANGE_DARK, 0.22f * alpha));
	ui_overlay_rect(x, y, width, 0.75f, 0.0f, online_rgba(0xFFD2A0u, 0.55f * alpha));
	ui_overlay_rect(x, y + height - 0.75f, width, 0.75f, 0.0f, online_rgba(0x3C1A0Au, 0.55f * alpha));
}

static void online_rule(float x, float y, float width)
{
	ui_overlay_rect(x, y, width, 1.0f, 0.0f, online_rgba(ONLINE_LINE, 0.42f));
}

/* a player's nameplate colour (the script's plate: kept dark enough under a white name) */
static unsigned int online_plate_rgb(unsigned int rgb)
{
	float r = (float)((rgb >> 16) & 0xFF) / 255.0f, g = (float)((rgb >> 8) & 0xFF) / 255.0f, b = (float)(rgb & 0xFF) / 255.0f;
	float most = r > g ? (r > b ? r : b) : (g > b ? g : b), least = r < g ? (r < b ? r : b) : (g < b ? g : b);
	float saturation = most > 0.0f ? (most - least) / most : 0.0f, value = most, scale;

	if (saturation > 0.78f)
	{
		/* (less saturated: towards the brightest channel) */
		float keep = 0.78f / saturation;

		r = most - (most - r) * keep, g = most - (most - g) * keep, b = most - (most - b) * keep;
	}
	value = value < 0.2f ? 0.30f : saturation < 0.1f ? 0.56f : value > 0.66f ? 0.66f : value;
	scale = most > 0.0f ? value / most : 0.0f;
	return ((unsigned int)(r * scale * 255.0f + 0.5f) << 16) | ((unsigned int)(g * scale * 255.0f + 0.5f) << 8) |
		(unsigned int)(b * scale * 255.0f + 0.5f);
}

static void online_plate(float x, float y, float width, float height, unsigned int rgb)
{
	unsigned int plate = online_plate_rgb(rgb);

	ui_overlay_rect(x, y, width, height, 0.0f, online_rgba(plate, 0.92f));
	ui_overlay_rect(x, y, width, 0.75f, 0.0f, online_rgba(online_mix(plate, 0xFFFFFFu, 0.18f), 0.95f));
	ui_overlay_rect(x, y + height - 0.75f, width, 0.75f, 0.0f, online_rgba(online_mix(plate, 0x000000u, 0.28f), 0.95f));
}

/* the layout's edges: a centred 16:9 area of the window (the overlay's 640 x 480 its middle), 4:3 the whole */
static void front_edges(float *left, float *right)
{
	long width = halo_screen_width();
	float half = width > 640 && width < 4000 ? 0.5f * (float)width : 320.0f;

	if (half > 0.5f * 480.0f * 16.0f / 9.0f)
		half = 0.5f * 480.0f * 16.0f / 9.0f;
	*left = 320.0f - half;
	*right = 320.0f + half;
}

static void front_window(float *left, float *right)
{
	long width = halo_screen_width();
	float half = width > 640 && width < 4000 ? 0.5f * (float)width : 320.0f;

	*left = 320.0f - half;
	*right = 320.0f + half;
}

/* behind everything: the level (or its stills) under a deep blue haze, darker on the left where the rows are (the
script's haze_light: the scene stays bright on the right), or, with neither, a plain navy */
static void front_backdrop(boolean scene)
{
	float left, right;

	front_window(&left, &right);
	/* (no level up: its stills, where they were taken - h3_front_scene.inc -, else a plain navy) */
	if (!scene && !h3fs_stills_draw(left, right, system_milliseconds()))
	{
		ui_overlay_gradient(left, 0.0f, right - left, 480.0f, 0.0f, online_rgba(0x08122Cu, 1.0f), online_rgba(0x02060Fu, 1.0f));
		return;
	}
	/* (the fades between the background's shots: black over the scene, under the screens) */
	if (h3fs_fade_now() > 0.0f)
		ui_overlay_rect(left, 0.0f, right - left, 480.0f, 0.0f, (unsigned int)(255.0f * (h3fs_fade_now() > 1.0f ? 1.0f : h3fs_fade_now())));
	online_across(left, 0.0f, right - left, 480.0f, 0x060E22u, 0.80f, 0.50f, 0.30f);
	ui_overlay_gradient(left, 0.0f, right - left, 90.0f, 0.0f, online_rgba(0x02060Fu, 0.45f), online_rgba(0x02060Fu, 0.0f));
	ui_overlay_gradient(left, 300.0f, right - left, 180.0f, 0.0f, online_rgba(0x02060Fu, 0.0f), online_rgba(0x02060Fu, 0.55f));
}

/* the header band (a screen's title, and its tabs' strip under it), across the whole window */
static void front_head(float left, char const *screen)
{
	float window_left, window_right;

	if (!screen || !screen[0])
		return;
	front_window(&window_left, &window_right);
	ui_overlay_rect(window_left, 0.0f, window_right - window_left, 50.0f, 0.0f, online_rgba(0x040914u, 0.84f));
	ui_overlay_gradient(window_left, 50.0f, window_right - window_left, 30.0f, 0.0f, online_rgba(0x162848u, 0.88f),
		online_rgba(0x12223Eu, 0.88f));
	ui_overlay_text(UI_FONT_ONLINE_TITLE, 30.0f, left + 36.0f, 12.0f, UI_ALIGN_LEFT, FRONT_TEXT, screen);
}

/* the tabs in the header's strip: each a slanted block, the chosen one a lighter navy with an orange line under it */
static void front_tabs(float x, char const *const *names, int count, int chosen)
{
	int k;

	for (k = 0; k < count; k++)
	{
		float at = x + 118.0f * (float)k, step;
		int s;

		if (k == chosen)
		{
			/* (the slant: the block's right end in steps) */
			for (s = 0; s < 6; s++)
			{
				step = (float)s * 26.0f / 6.0f;
				ui_overlay_rect(at, 52.0f + (float)s * 4.0f, 108.0f + step, 4.0f, 0.0f, online_rgba(0x2C4670u, 0.95f));
			}
			ui_overlay_rect(at, 74.0f, 134.0f, 2.0f, 0.0f, online_rgba(ONLINE_ORANGE, 1.0f));
		}
		for (s = 0; s < 6; s++)
			ui_overlay_rect(at + 108.0f + (float)s * 26.0f / 6.0f, 52.0f + (float)s * 4.0f, 1.0f, 4.0f, 0.0f, online_rgba(ONLINE_LINE, 0.6f));
		ui_overlay_text(UI_FONT_ONLINE, FT(14.0f), at + 10.0f, 56.0f, UI_ALIGN_LEFT, k == chosen ? FRONT_TEXT : FRONT_SOFT, names[k]);
	}
	/* (the bumpers that change them: LB / RB, or Q / E) */
	if (ui_overlay_keyboard())
	{
		ui_overlay_key("Q", FT(12.0f), x - 22.0f, 58.0f, FRONT_TEXT);
		ui_overlay_key("E", FT(12.0f), x + 118.0f * (float)count + 30.0f, 58.0f, FRONT_TEXT);
	}
	else
	{
		ui_overlay_button(UI_BUTTON_LEFT_SHOULDER, FT(14.0f), x - 26.0f, 57.0f, FRONT_TEXT);
		ui_overlay_button(UI_BUTTON_RIGHT_SHOULDER, FT(14.0f), x + 118.0f * (float)count + 30.0f, 57.0f, FRONT_TEXT);
	}
}

/* the player's nameplate at the top right: "1 PLAYER" over a plate in the profile's colour, the name on it */
static void front_card(float right)
{
	char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];
	struct h3_appearance a;
	long index = profile_now(FALSE);
	unsigned int rgb;

	profile_name_of(index, name, sizeof(name));
	h3_appearance_profile_get(index, &a);
	rgb = ((unsigned int)a.colors[0][0] << 16) | ((unsigned int)a.colors[0][1] << 8) | a.colors[0][2];
	online_across(right - 290.0f, 14.0f, 290.0f, 20.0f, 0x040916u, 0.0f, 0.55f, 0.65f);
	ui_overlay_text(UI_FONT_ONLINE, FT(13.0f), right - 278.0f, 16.0f, UI_ALIGN_LEFT, FRONT_TEXT, "1 PLAYER");
	online_plate(right - 260.0f, 38.0f, 220.0f, 18.0f, rgb);
	ui_overlay_text(UI_FONT_ONLINE, FT(13.0f), right - 250.0f, 39.0f, UI_ALIGN_LEFT, 0xF4F6F8FFu, name[0] ? name : "No profile yet");
	if (!halo3odst_mode_active())
		ui_overlay_text(UI_FONT_ONLINE, FT(11.0f), right - 48.0f, 41.0f, UI_ALIGN_RIGHT, 0xF4F6F8C0u, a.model ? "ELITE" : "SPARTAN");
}

/* a row: the orange bar when chosen, its text (and value at its right in ice blue), dimmed when it can't be chosen */
static void front_row(float x, float y, float width, boolean focused, boolean enabled, char const *text, char const *value)
{
	char shown[160], fitted[160];
	float value_width = value && value[0] ? ui_overlay_text_width(UI_FONT_ONLINE, FRONT_ROW_TYPE, value) + 14.0f : 0.0f;

	if (focused)
		online_bar(x, y, width, (float)FRONT_ROW_HEIGHT, enabled ? 1.0f : 0.45f);
	ui_overlay_text_shown(UI_FONT_ONLINE, text, shown, sizeof(shown));
	text_fit(FRONT_ROW_TYPE, width - 18.0f - value_width, shown, fitted, sizeof(fitted));
	ui_overlay_text(UI_FONT_ONLINE, FRONT_ROW_TYPE, x + 8.0f, y + FRONT_ROW_TEXT_Y, UI_ALIGN_LEFT, focused ? 0xFFFFFFFFu : enabled ? FRONT_TEXT : FRONT_DIM, fitted);
	if (value && value[0])
		ui_overlay_text(UI_FONT_ONLINE, FRONT_ROW_TYPE, x + width - 8.0f, y + FRONT_ROW_TEXT_Y, UI_ALIGN_RIGHT, focused ? 0xFFFFFFFFu : enabled ? FRONT_ICE : FRONT_DIM,
			value);
}

/* a setting's row: its label, its value between the arrows that change it */
static void front_setting(float x, float y, float width, boolean focused, char const *label, char const *value)
{
	char shown[96];

	if (focused)
		online_bar(x, y, width, (float)FRONT_ROW_HEIGHT, 1.0f);
	ui_overlay_text(UI_FONT_ONLINE, FRONT_ROW_TYPE, x + 8.0f, y + FRONT_ROW_TEXT_Y, UI_ALIGN_LEFT, focused ? 0xFFFFFFFFu : FRONT_TEXT, label);
	snprintf(shown, sizeof(shown), "\xE2\x80\xB9  %s  \xE2\x80\xBA", value ? value : "");
	ui_overlay_text(UI_FONT_ONLINE, FRONT_ROW_TYPE, x + width - 8.0f, y + FRONT_ROW_TEXT_Y, UI_ALIGN_RIGHT, focused ? 0xFFFFFFFFu : FRONT_ICE, shown);
}

/* the line over the footer: what the row in focus does, or a note */
static void front_line(float left, float right, char const *text, boolean warning)
{
	if (!text || !text[0])
		return;
	ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), left + 44.0f, 426.0f, UI_ALIGN_LEFT, warning ? FRONT_WARN : 0xF0F4F8D0u, text);
	(void)right;
}

/* a wrapped block in a pane */
static void front_wrapped(float x, float y, float width, long lines, char const *text, unsigned int rgba)
{
	char line[BASIC_NOTE + 4];
	long at = 0, length = text ? (long)strlen(text) : 0, n;

	for (n = 0; n < lines && at < length; n++)
	{
		long take = length - at, k, fits = 0;

		snprintf(line, sizeof(line), "%s", text + at);
		if (ui_overlay_text_width(UI_FONT_ONLINE, FT(12.0f), line) > width)
		{
			for (k = 1; k <= take; k++)
			{
				if (text[at + k] != ' ' && text[at + k])
					continue;
				snprintf(line, sizeof(line), "%.*s", (int)k, text + at);
				if (ui_overlay_text_width(UI_FONT_ONLINE, FT(12.0f), line) > width)
					break;
				fits = k;
			}
			if (fits)
				take = fits;
			snprintf(line, sizeof(line), "%.*s", (int)take, text + at);
		}
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x, y + FT(15.0f) * (float)n, UI_ALIGN_LEFT, rgba, line);
		at += take;
		while (text[at] == ' ')
			at++;
	}
}

/* a card at the right (the script's card: a lighter navy fading out at its foot), a heading and its lines */
static void front_pane(float x, float y, float width, float height, char const *heading, char const *text)
{
	ui_overlay_gradient(x, y, width, 0.04f * height, 0.0f, online_rgba(0x284068u, 0.72f), online_rgba(0x1C3054u, 0.64f));
	ui_overlay_gradient(x, y + 0.04f * height, width, 0.76f * height, 0.0f, online_rgba(0x1C3054u, 0.64f), online_rgba(0x1C3054u, 0.58f));
	ui_overlay_gradient(x, y + 0.8f * height, width, 0.2f * height, 0.0f, online_rgba(0x1C3054u, 0.58f), online_rgba(0x1C3054u, 0.0f));
	if (heading && heading[0])
		ui_overlay_text(UI_FONT_ONLINE_TITLE, 22.0f, x + 12.0f, y + 8.0f, UI_ALIGN_LEFT, 0xF2F6FAFFu, heading);
	front_wrapped(x + 12.0f, y + 38.0f, width - 24.0f, (long)((height - 48.0f) / FT(15.0f)), text, FRONT_SOFT);
}

/* the footer strip across the window, its rule over it, and the buttons from the left: the tabs' when tabs, A's word,
B's (NULL: none) */
static void front_legend(float right, char const *a_word, char const *b_word, boolean tabs)
{
	float window_left, window_right, left, x;
	int k;
	struct { int button; char const *key, *word; } prompts[3];
	int count = 0;

	front_window(&window_left, &window_right);
	front_edges(&left, &right);
	ui_overlay_rect(window_left, 446.0f, window_right - window_left, 26.0f, 0.0f, online_rgba(0x040916u, 0.86f));
	online_rule(window_left, 446.0f, window_right - window_left);
	if (a_word)
		prompts[count].button = UI_BUTTON_A, prompts[count].key = "ENTER", prompts[count].word = a_word, count++;
	if (b_word)
		prompts[count].button = UI_BUTTON_B, prompts[count].key = "ESC", prompts[count].word = b_word, count++;
	if (tabs)
		prompts[count].button = UI_BUTTON_LEFT_SHOULDER, prompts[count].key = "Q/E", prompts[count].word = "Tabs", count++;
	x = left + 44.0f;
	for (k = 0; k < count; k++)
	{
		x += (ui_overlay_keyboard() ? ui_overlay_key(prompts[k].key, FT(12.0f), x, 452.0f, FRONT_TEXT) :
			ui_overlay_button(prompts[k].button, FT(16.0f), x, 451.0f, FRONT_TEXT)) + 5.0f;
		x += ui_overlay_text(UI_FONT_ONLINE, FT(15.0f), x, 451.0f, UI_ALIGN_LEFT, FRONT_TEXT, prompts[k].word) + 20.0f;
	}
}

/* a list's rows from first, those that fit */
static void front_list(float x, float y, float width, short count, short focus, void (*row)(short k, char *text, long size, char *value, long value_size))
{
	short first = 0, k;

	if (focus >= FRONT_LIST_SHOWN)
		first = (short)(focus - FRONT_LIST_SHOWN + 1);
	for (k = first; k < count && k < first + FRONT_LIST_SHOWN; k++)
	{
		char text[128], value[64];

		text[0] = value[0] = 0;
		row(k, text, sizeof(text), value, sizeof(value));
		front_row(x, y + (float)FRONT_ROW_STEP * (float)(k - first), width, k == focus, TRUE, text, value[0] ? value : NULL);
	}
	if (first > 0)
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + width + 6.0f, y + 2.0f, UI_ALIGN_LEFT, FRONT_ICE, "\xE2\x96\xB2");
	if (count > first + FRONT_LIST_SHOWN)
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + width + 6.0f, y + (float)FRONT_ROW_STEP * (FRONT_LIST_SHOWN - 1) + 2.0f,
			UI_ALIGN_LEFT, FRONT_ICE, "\xE2\x96\xBC");
}

static void front_mission_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", front.missions[k].title);
}

static void front_game_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", basic_games[k].label);
}

/* the roster at the right of a lobby: its count and its most (co-op's: the campaign lobby's) over the party's
nameplates (the team's colour, else the host's own) */
static void front_roster(float x, float y, float width, boolean coop)
{
	struct h3_net_player players[H3_NET_LOBBY_MOST];
	long count = h3_net_players(players, NUMBEROF(players)), k;
	char line[64];

	online_across(x - 24.0f, y - 2.0f, width + 24.0f, 20.0f, 0x040916u, 0.0f, 0.55f, 0.65f);
	snprintf(line, sizeof(line), "%ld %s (%d MAX)", count, count == 1 ? "PLAYER" : "PLAYERS", (int)h3_net_lobby_most(coop));
	ui_overlay_text(UI_FONT_ONLINE, FT(13.0f), x - 12.0f, y, UI_ALIGN_LEFT, FRONT_TEXT, line);
	for (k = 0; k < count; k++)
	{
		char name[64];
		float top = y + 24.0f + 18.0f * (float)k;

		utf8_of_wide(players[k].name, 12, name, sizeof(name));
		online_plate(x, top, width, 17.0f, players[k].team == 0 ? 0xB0302Cu : players[k].team == 1 ? 0x2C54B0u : 0x68743Au);
		ui_overlay_text(UI_FONT_ONLINE, FT(13.0f), x + 10.0f, top + 1.0f, UI_ALIGN_LEFT, 0xF4F6F8FFu, name[0] ? name : "Player");
		if (players[k].host || players[k].bot)
			ui_overlay_text(UI_FONT_ONLINE, FT(11.0f), x + width - 8.0f, top + 2.0f, UI_ALIGN_RIGHT, 0xF4F6F8C0u, players[k].host ? "HOST" : "BOT");
	}
	if (!count)
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x, y + 26.0f, UI_ALIGN_LEFT, FRONT_ICE, "Just you, for now.");
}

/* a difficulty's mark: the files' own icon (its sprite, kept at its shape in a square of size), else ours (one to four
bars) */
static void front_difficulty_mark(short difficulty, float x, float y, float size)
{
	if (difficulty >= 0 && difficulty < 4 && front.icons)
	{
		float const *cell = front.icon_cells[difficulty];
		float across = (cell[1] - cell[0]) * (float)front.icons_width, down = (cell[3] - cell[2]) * (float)front.icons_height;
		float ratio = down > 0.0f ? across / down : 1.0f, w = ratio <= 1.0f ? size * ratio : size, h = ratio <= 1.0f ? size : size / ratio;

		ui_overlay_art_part(FRONT_ART_KEY, front.icons, (int)front.icons_width, (int)front.icons_height, cell[0], cell[2], cell[1],
			cell[3], x + 0.5f * (size - w), y + 0.5f * (size - h), w, h, 0xFFFFFFFFu);
		return;
	}
	{
		short k;

		ui_overlay_rect(x, y, size, size, 6.0f, 0x0A1830C0u);
		for (k = 0; k <= difficulty && k < 4; k++)
			ui_overlay_rect(x + 0.18f * size, y + size * (0.72f - 0.16f * (float)k), size * 0.64f, size * 0.1f, 2.0f,
				k == 3 ? 0xFFB04AFFu : 0x9AD0FFFFu);
	}
}

/* ---------- drawn: the screens */

static void front_quit_draw(void)
{
	float left, right;

	front_window(&left, &right);
	ui_overlay_rect(left, 0.0f, right - left, 480.0f, 0.0f, 0x000000A0u);
	online_panel(150.0f, 170.0f, 340.0f, 130.0f, 0.92f);
	online_rule(150.0f, 170.0f, 340.0f);
	ui_overlay_text(UI_FONT_ONLINE_TITLE, 18.0f, 320.0f, 192.0f, UI_ALIGN_CENTER, FRONT_TEXT, "QUIT HALO 3?");
	ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), 320.0f, 226.0f, UI_ALIGN_CENTER, FRONT_SOFT, "The game will close.");
	{
		struct ui_style_prompt prompts[2] = { { UI_BUTTON_A, "ENTER", "Quit" }, { UI_BUTTON_B, "ESC", "Cancel" } };

		ui_style_prompts(470.0f, 266.0f, 14.0f, prompts, 2, NULL, NULL);
	}
}

static void front_dialog_draw(void)
{
	char const *at = basic.dialog;
	float top = 196.0f;
	long lines = 0;
	float left, right;

	front_window(&left, &right);
	ui_overlay_rect(left, 0.0f, right - left, 480.0f, 0.0f, 0x000000A0u);
	online_panel(110.0f, 150.0f, 420.0f, 180.0f, 0.92f);
	online_rule(110.0f, 150.0f, 420.0f);
	ui_overlay_text(UI_FONT_ONLINE_TITLE, 16.0f, 130.0f, 166.0f, UI_ALIGN_LEFT, FRONT_TEXT, JOIN_FAILED_TITLE);
	while (*at && lines < 7)
	{
		char part[BASIC_NOTE];
		long length = (long)strcspn(at, "\n");

		snprintf(part, sizeof(part), "%.*s", (int)length, at);
		if (part[0])
		{
			front_wrapped(130.0f, top + 15.0f * (float)lines, 380.0f, 7 - lines, part, FRONT_SOFT);
			lines += 1 + (long)(ui_overlay_text_width(UI_FONT_ONLINE, FT(11.0f), part) / 380.0f);
		}
		at += length;
		if (*at == '\n')
		{
			at++;
			if (*at == '\n')
				lines++;
		}
	}
	{
		struct ui_style_prompt prompts[1] = { { UI_BUTTON_A, "ENTER", "OK" } };

		ui_style_prompts(510.0f, 304.0f, 14.0f, prompts, 1, NULL, NULL);
	}
}

/* the main menu's rows' names and what each does */
static void front_main_row_text(short row, char const **name, char const **line)
{
	struct h3_match_view view;

	switch (row)
	{
	case _basic_main_campaign:
		*name = "CAMPAIGN";
		*line = halo3odst_mode_active() ? "Find your squad in the city, alone or with up to three friends." :
			"Play the story alone or with up to three friends.";
		return;
	case _basic_main_firefight: *name = "FIREFIGHT"; *line = "Hold out against wave after wave of the Covenant."; return;
	case _basic_main_console_campaign: *name = "CAMPAIGN"; *line = campaign_refused(); return;
	case _basic_main_matchmaking:
		h3_match_view(&view);
		*name = "MATCHMAKING";
		*line = view.state == _h3_match_no_playlists ? "No playlists are available for these game files. Browse online games instead." :
			"Search for an online match from a playlist.";
		return;
	case _basic_main_custom: *name = "CUSTOM GAMES"; *line = "Host your own match: your map, your rules, your guests."; return;
	case _basic_main_join: *name = "JOIN GAME"; *line = "Join a friend on your network, online, or by address."; return;
	case _basic_main_forge: *name = "FORGE"; *line = "Edit a map: place, move and remove objects."; return;
	case _basic_main_theater: *name = "THEATER"; *line = "Watch your films: the games you played, recorded."; return;
	case _basic_main_friends: *name = "FRIENDS"; *line = "Your Delta friends: where they are, invites and requests."; return;
	case _basic_main_clan: *name = "CLAN"; *line = "Your Delta clan: its members, ranks and recruits."; return;
	case _basic_main_settings: *name = "SETTINGS"; *line = "Controls, appearance and display."; return;
	case _basic_main_quit: *name = "QUIT"; *line = "Close the game."; return;
	}
	*name = "";
	*line = "";
}

/* a game type's name as a value shows it ("CAPTURE THE FLAG" Capture The Flag; VIP stays) */
static char const *front_title_case(char const *text)
{
	static char out[64];
	size_t k;
	boolean start = TRUE;

	for (k = 0; text && text[k] && k + 1 < sizeof(out); k++)
	{
		char c = text[k];

		out[k] = !start && c >= 'A' && c <= 'Z' && strcmp(text, "VIP") ? (char)(c + 32) : c;
		start = c == ' ';
	}
	out[k] = 0;
	return out;
}

static char const *front_play_on_name(short on)
{
	return on == _front_on_this_pc ? "This PC" : on == _front_on_online ? "Online" : "Local Network";
}

/* the screens drawn over the level (scene) or the plain backdrop; TRUE: drawn */
static int front_draw(boolean scene)
{
	float left, right, x, y = 100.0f, width = 300.0f, pane_x, pane_width;
	short focus = basic.focus[basic.screen], k;
	char const *line = NULL, *a_word = "Select", *b_word = "Back";
	boolean warning = FALSE, tabs = FALSE;
	char value[96], text[BASIC_NOTE];

	/* (the Theater's screens: the basic front end's, h3_menu_basic.c) */
	if (basic.screen == _basic_screen_theater || basic.screen == _basic_screen_films)
		return FALSE;
	if (!front.started_at)
		front.started_at = system_milliseconds() | 1;
	ui_style_clock((unsigned int)system_milliseconds());
	front_edges(&left, &right);
	x = left + 40.0f;
	pane_x = right - 268.0f;
	pane_width = 228.0f;
	if (pane_x < x + width + 16.0f)
	{
		/* (4:3: the pane narrower, the rows too) */
		width = 250.0f;
		pane_x = x + width + 16.0f;
		pane_width = right - 24.0f - pane_x;
	}
	front_backdrop(scene);
	/* (the screens but the main menu: their rows on a navy panel, the header band over them) */
	if (basic.screen != _basic_screen_main)
	{
		boolean wide = basic.screen == _basic_screen_browser || basic.screen == _basic_screen_online || basic.screen == _basic_screen_direct ||
			basic.screen == _basic_screen_playlists;
		boolean settings = basic.screen == _basic_screen_controls || basic.screen == _basic_screen_display || basic.screen == _basic_screen_profile;
		short shown = row_count() + (basic.screen == _basic_screen_lobby || basic.screen == _basic_screen_campaign3 ? 2 : 0);
		float height;

		if (shown > FRONT_LIST_SHOWN)
			shown = FRONT_LIST_SHOWN;
		if (shown < 3)
			shown = 3;
		height = 40.0f + (float)FRONT_ROW_STEP * (float)shown;
		online_panel(x - 8.0f, 88.0f, (wide ? right - left - 80.0f : settings ? 420.0f : width) + 16.0f, height, 0.82f);
	}
	switch (basic.screen)
	{
	case _basic_screen_main:
	{
		short rows[NUMBER_OF_BASIC_MAIN_ROWS], count = front_main_rows(rows);
		float column_top = 440.0f - 12.0f - (float)FRONT_ROW_STEP * (float)count - 12.0f, column_width = 236.0f, panel_width = column_width;

		/* (Halo 3's main menu column, lower left, on its navy panel - as wide as the rows' longest help line under them
		(front_line's, at left + 44) needs -; the title at the right; the nameplate at the top right) */
		for (k = 0; k < count; k++)
		{
			char const *name, *what;
			float needed;

			front_main_row_text(rows[k], &name, &what);
			needed = left + 44.0f + ui_overlay_text_width(UI_FONT_ONLINE, FT(12.0f), what) + 10.0f - (x - 4.0f);
			if (needed > panel_width)
				panel_width = needed;
		}
		online_panel(x - 4.0f, column_top, panel_width, 446.0f - column_top, 0.80f);
		for (k = 0; k < count; k++)
		{
			char const *name, *what;

			front_main_row_text(rows[k], &name, &what);
			if (rows[k] == _basic_main_settings)
				online_rule(x + 4.0f, column_top + 8.0f + (float)FRONT_ROW_STEP * (float)k - 2.0f, column_width - 16.0f);
			front_row(x, column_top + 8.0f + (float)FRONT_ROW_STEP * (float)k, column_width - 8.0f, k == focus,
				rows[k] != _basic_main_console_campaign, name, NULL);
			if (k == focus)
				line = what;
		}
		ui_overlay_text_glow(UI_FONT_ONLINE_TITLE, 92.0f, right - 56.0f, 286.0f, UI_ALIGN_RIGHT, 0xF2F6FAFFu, 0x6EAAF040u,
			halo3odst_mode_active() ? "ODST" : "HALO 3");
		if (halo3odst_mode_active())
			ui_overlay_text(UI_FONT_ONLINE_TITLE, 26.0f, right - 60.0f, 258.0f, UI_ALIGN_RIGHT, FRONT_SOFT, "HALO 3");
		ui_overlay_text(UI_FONT_ONLINE, FT(16.0f), right - 60.0f, 384.0f, UI_ALIGN_RIGHT, FRONT_TEXT, "C H U P A T H I N G Y");
		snprintf(text, sizeof(text), "%s", build_identity_watermark());
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), right - 60.0f, 404.0f, UI_ALIGN_RIGHT, FRONT_SOFT, text);
		front_card(right);
		b_word = NULL;
		break;
	}
	case _basic_screen_campaign3:
	{
		struct basic_map const *mission = front.mission >= 0 && front.mission < front.mission_count ? &front.missions[front.mission] : NULL;
		short players = h3_coop_lobby_count();
		static char const *const lines[NUMBER_OF_FRONT_CAMPAIGN_ROWS] =
		{
			"Choose where to start. Every mission is open.", "Choose how tough the fight is.",
			"Press A on another controller to join on this screen; B to leave.", "Keep it on this PC, or open it to your network.",
			"Begin the mission.",
		};

		front_head(left, "CAMPAIGN");
		front_card(right);
		front_row(x, y, width, focus == _front_campaign_mission, TRUE, "MISSION", mission ? mission->title : "None");
		front_row(x, y + FRONT_ROW_STEP, width, focus == _front_campaign_difficulty, TRUE, "DIFFICULTY", front_difficulties[front.difficulty]);
		snprintf(value, sizeof(value), "%d", (int)players);
		front_row(x, y + 2 * FRONT_ROW_STEP, width, focus == _front_campaign_players, TRUE, "CO-OP PLAYERS",
			front.campaign_on == _front_on_network ? NULL : value);
		front_row(x, y + 3 * FRONT_ROW_STEP, width, focus == _front_campaign_play_on, TRUE, "PLAY ON", front_play_on_name(front.campaign_on));
		front_row(x, y + 4 * FRONT_ROW_STEP + 10.0f, width, focus == _front_campaign_start, h3_net_mode() != H3_NET_JOINED, "START GAME", NULL);
		if (front.campaign_on == _front_on_network)
			front_roster(pane_x, y, pane_width, TRUE);
		else if (mission)
		{
			front_pane(pane_x, y, pane_width, 110.0f, mission->title, mission->description);
			/* (the difficulty under it, on glass of its own) */
			online_panel(pane_x, y + 116.0f, pane_width, 60.0f, 0.82f);
			front_difficulty_mark(front.difficulty, pane_x + 8.0f, y + 122.0f, 48.0f);
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), pane_x + 66.0f, y + 138.0f, UI_ALIGN_LEFT, FRONT_TEXT, front_difficulties[front.difficulty]);
		}
		line = focus >= 0 && focus < NUMBER_OF_FRONT_CAMPAIGN_ROWS ? lines[focus] : NULL;
		break;
	}
	case _basic_screen_missions:
		front_head(left, "SELECT MISSION");
		if (!front.mission_count)
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "No campaign missions are in your Halo 3 files.");
		front_list(x, y, width, front.mission_count, focus, front_mission_row);
		if (focus >= 0 && focus < front.mission_count)
			front_pane(pane_x, y, pane_width, 130.0f, front.missions[focus].title, front.missions[focus].description);
		b_word = "Cancel";
		break;
	case _basic_screen_difficulty:
		front_head(left, "SELECT DIFFICULTY");
		for (k = 0; k < 4; k++)
		{
			front_row(x, y + (float)FRONT_ROW_STEP * (float)k, width, k == focus, TRUE, front_difficulties[k], NULL);
		}
		if (focus >= 0 && focus < 4)
		{
			online_panel(pane_x, y, pane_width, 190.0f, 0.82f);
			front_difficulty_mark(focus, pane_x + 14.0f, y + 14.0f, 64.0f);
			ui_overlay_text(UI_FONT_ONLINE_TITLE, 16.0f, pane_x + 90.0f, y + 34.0f, UI_ALIGN_LEFT, FRONT_TEXT, front_difficulties[focus]);
			front_wrapped(pane_x + 14.0f, y + 92.0f, pane_width - 28.0f, 5, front_difficulty_lines[focus], FRONT_SOFT);
		}
		b_word = "Cancel";
		break;
	case _basic_screen_lobby:
	{
		boolean joined = h3_net_mode() == H3_NET_JOINED;
		struct h3_net_game game;
		struct basic_map const *map = basic.map >= 0 && basic.map < basic.map_count ? &basic.maps[basic.map] : NULL;
		short seconds = h3_net_seconds_to_start(), row = 0;
		static char const *const lines[NUMBER_OF_BASIC_LOBBY_ROWS] =
		{
			"Choose the rules.", "Choose where to play.", "How the game is won.", "How long the game lasts.",
			"Whether shots hurt teammates.", "Players the game adds to fill the match.", "How well the bots play.",
			"Begin with everyone in the lobby.",
		};

		memset(&game, 0, sizeof(game));
		if (joined)
			h3_net_game_get(&game);
		else
			lobby_game(&game);
		front_head(left, basic.matched ? "MATCHMAKING LOBBY" : "CUSTOM GAMES");
		front_row(x, y, width, !joined && front.lobby_top, !joined, "PLAY ON", joined ? "Joined" : front_play_on_name(front.play_on));
		row = 1;
		front_row(x, y + FRONT_ROW_STEP * row++, width, !joined && !front.lobby_top && focus == _basic_lobby_game, !joined, "GAME TYPE",
			front_title_case(joined ? (game.map[0] ? host_game_label(&game) : "") : basic_games[basic.game].label));
		front_row(x, y + FRONT_ROW_STEP * row++, width, !joined && !front.lobby_top && focus == _basic_lobby_map, !joined, "MAP",
			joined && !game.map[0] ? "" : map ? map->title : "");
		snprintf(value, sizeof(value), "%ld", game.score_to_win);
		{
			char const *score_label = "SCORE TO WIN";
			short g;

			for (g = 0; g < BASIC_GAMES; g++)
				if (!strcmp(basic_games[g].variant, game.variant))
					score_label = basic_games[g].score_label;
			front_row(x, y + FRONT_ROW_STEP * row++, width, !joined && !front.lobby_top && focus == _basic_lobby_score, !joined, score_label,
				joined && !game.map[0] ? "" : value);
		}
		if (game.time_limit)
			snprintf(value, sizeof(value), "%d min", (int)game.time_limit);
		else
			snprintf(value, sizeof(value), "No limit");
		front_row(x, y + FRONT_ROW_STEP * row++, width, !joined && !front.lobby_top && focus == _basic_lobby_time_limit, !joined, "TIME LIMIT",
			joined && !game.map[0] ? "" : value);
		front_row(x, y + FRONT_ROW_STEP * row++, width, !joined && !front.lobby_top && focus == _basic_lobby_friendly_fire, !joined,
			"FRIENDLY FIRE", joined && !game.map[0] ? "" : game.no_friendly_fire ? "Off" : "On");
		if (!joined)
		{
			char const *skill = basic_skills[skill_index()];

			if (mpbots_wanted_count() > 0)
				snprintf(value, sizeof(value), "%ld", mpbots_wanted_count());
			else
				snprintf(value, sizeof(value), "Off");
			front_row(x, y + FRONT_ROW_STEP * row++, width, !front.lobby_top && focus == _basic_lobby_bots, TRUE, "BOTS", value);
			snprintf(value, sizeof(value), "%c%s", skill[0] >= 'a' && skill[0] <= 'z' ? skill[0] - 32 : skill[0], skill + 1);
			front_row(x, y + FRONT_ROW_STEP * row++, width, !front.lobby_top && focus == _basic_lobby_bot_skill, TRUE, "BOT SKILL", value);
		}
		front_row(x, y + FRONT_ROW_STEP * row + 10.0f, width, !joined && !front.lobby_top && focus == _basic_lobby_start, !joined, "START GAME", NULL);
		/* (the party's nameplates at the top right, in the player's own one's place; under them, the controllers joined
		here for split screen - h3_coop.c -, who come in at START GAME) */
		front_roster(right - 260.0f, 16.0f, 220.0f, FALSE);
		if (!joined)
		{
			short here = h3_coop_lobby_count();

			snprintf(text, sizeof(text), here > 1 ? "%d PLAYERS ON THIS PC  (CONTROLLERS 2-4: A JOIN, B LEAVE)" :
				"CONTROLLERS 2-4: A TO JOIN ON THIS PC", (int)here);
			ui_overlay_text(UI_FONT_ONLINE, FT(11.0f), right - 40.0f, 446.0f - 18.0f, UI_ALIGN_RIGHT, FRONT_SOFT, text);
		}
		if (seconds > 0)
			snprintf(text, sizeof(text), "Game starting in %d", (int)seconds), line = text;
		else if (joined)
			line = game.map[0] ? "Only the host can change this. The host starts the game." : "Joining the game...";
		else if (h3_net_hosting_listed() && front.lobby_top)
			line = h3_net_listing_line();
		else if (front.lobby_top)
			line = "This PC, your local network, or online. Left and right to change.";
		else if (focus == _basic_lobby_map && map && map->description[0])
			line = map->description;
		else
			line = focus >= 0 && focus < NUMBER_OF_BASIC_LOBBY_ROWS ? lines[focus] : NULL;
		a_word = joined ? NULL : "Select";
		b_word = "Leave";
		break;
	}
	case _basic_screen_games:
		front_head(left, "SELECT GAME TYPE");
		front_list(x, y, width, BASIC_GAMES, focus, front_game_row);
		b_word = "Cancel";
		break;
	case _basic_screen_maps:
		front_head(left, front.maps_for_forge ? "FORGE: SELECT MAP" : "SELECT MAP");
		front_list(x, y, width, basic.map_count, focus, map_row);
		if (focus >= 0 && focus < basic.map_count)
			front_pane(pane_x, y, pane_width, 130.0f, basic.maps[focus].title, basic.maps[focus].description);
		b_word = "Cancel";
		break;
	case _basic_screen_join:
	{
		static char const *const names[NUMBER_OF_FRONT_JOIN_ROWS] = { "LAN GAMES", "ONLINE GAMES", "JOIN BY ADDRESS" };
		static char const *const lines[NUMBER_OF_FRONT_JOIN_ROWS] =
		{
			"Games found on your local network.", "Games hosted on the online game list.", "Type a host's IP address or name.",
		};

		front_head(left, "JOIN GAME");
		front_card(right);
		for (k = 0; k < NUMBER_OF_FRONT_JOIN_ROWS; k++)
			front_row(x, y + (float)FRONT_ROW_STEP * (float)k, width, k == focus, k != _front_join_online || online_offered(), names[k], NULL);
		line = focus >= 0 && focus < NUMBER_OF_FRONT_JOIN_ROWS ? lines[focus] : NULL;
		break;
	}
	case _basic_screen_browser:
		front_head(left, "LAN GAMES");
		if (!basic.listed_count)
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "Looking for games on your local network...");
		front_list(x, y, right - left - 80.0f, (short)basic.listed_count, focus, game_row);
		a_word = basic.listed_count ? "Join Game" : NULL;
		break;
	case _basic_screen_online:
		front_head(left, "ONLINE GAMES");
		if (!basic.online_count)
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "No Halo 3 games are on the game list right now.");
		front_list(x, y, right - left - 80.0f, (short)basic.online_count, focus, online_row);
		if (basic.password.on)
		{
			char shown[3 * H3_NET_PASSWORD_LENGTH + 8];

			h3_net_password_shown(&basic.password, shown, sizeof(shown));
			snprintf(text, sizeof(text), "PASSWORD  %s   %s", shown, basic.password.wrong ? "Wrong password. Try again." :
				"Type it, or change each character with up and down.");
			line = text;
			warning = basic.password.wrong;
			b_word = "Cancel";
		}
		else
			line = online_line(focus, text, sizeof(text));
		a_word = basic.online_count ? "Join Game" : NULL;
		break;
	case _basic_screen_direct:
	{
		char const *status = h3_net_address_status();

		front_head(left, "JOIN BY ADDRESS");
		front_list(x, y, right - left - 80.0f, row_count(), focus, direct_row);
		if (basic.address.on)
			line = "Type the host's address or name, with :port if it has one. Up and down change a character.", b_word = "Cancel";
		else
			line = status[0] ? status : "Join a game by its host's address. An address is hidden once it is entered.";
		a_word = basic.address.on || focus > 0 ? "Join Game" : "Select";
		if (h3_net_address_looking())
			b_word = "Cancel";
		break;
	}
	case _basic_screen_matchmaking:
	{
		struct h3_match_view view;
		char names[8][32];
		int leader = -1, members, m;
		boolean on;
		boolean no_playlists;

		h3_match_view(&view);
		on = view.state == _h3_match_searching || view.state == _h3_match_found;
		no_playlists = view.state == _h3_match_no_playlists;
		front_head(left, "MATCHMAKING");
		front_card(right);
		snprintf(value, sizeof(value), "%s", view.state <= _h3_match_offline ? "This PC" : view.guest ? "Online (guest)" : "Online");
		front_row(x, y, width, focus == _basic_match_network, TRUE, "PLAY ON", value);
		snprintf(value, sizeof(value), "%s", view.chosen != NONE && view.state >= _h3_match_member ? view.playlist : no_playlists ? "None" : "Not available");
		front_row(x, y + FRONT_ROW_STEP, width, focus == _basic_match_playlist, view.state == _h3_match_ready, "PLAYLIST", value);
		front_row(x, y + 2 * FRONT_ROW_STEP + 10.0f, width, focus == _basic_match_start,
			view.state == _h3_match_ready || no_playlists || (on && view.can_cancel),
			on ? "STOP SEARCHING" : no_playlists || (h3_match_server_list() && view.state != _h3_match_ready) ? "BROWSE ONLINE GAMES" : "START SEARCH",
			on && view.time[0] ? view.time : NULL);
		/* (the party, as a lobby's roster) */
		online_panel(pane_x, y, pane_width, 40.0f + 22.0f * 4.0f, 0.82f);
		ui_overlay_text(UI_FONT_ONLINE, FT(10.0f), pane_x + 12.0f, y + 10.0f, UI_ALIGN_LEFT, FRONT_DIM, "PARTY");
		members = h3_match_party(names, 8, &leader);
		if (members <= 0)
		{
			profile_name_of(profile_now(FALSE), names[0], sizeof(names[0]));
			if (!names[0][0])
				snprintf(names[0], sizeof(names[0]), "Player 1");
			members = 1;
			leader = 0;
		}
		for (m = 0; m < members && m < 8; m++)
		{
			snprintf(text, sizeof(text), "%s%s", names[m], m == leader && members > 1 ? "  (Leader)" : "");
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), pane_x + 16.0f, y + 30.0f + 20.0f * (float)m, UI_ALIGN_LEFT, FRONT_TEXT, text);
		}
		if (no_playlists)
			line = "No playlists are available for these game files. Browse online games instead.";
		else
			line = view.status[0] ? view.status : view.playlist_line;
		if (on && view.can_cancel)
			b_word = "Stop Searching";
		break;
	}
	case _basic_screen_playlists:
		front_head(left, "SELECT PLAYLIST");
		if (!h3_match_playlist_count())
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "No Halo 3 playlists are on now.");
		front_list(x, y, right - left - 80.0f, h3_match_playlist_count(), focus, playlist_row);
		{
			char name[H3_MATCH_NAME];

			h3_match_playlist(focus, name, sizeof(name), text, sizeof(text));
			line = text;
		}
		b_word = "Cancel";
		break;
	case _basic_screen_forge:
	{
		struct basic_map const *map = front.forge_map >= 0 && front.forge_map < basic.map_count ? &basic.maps[front.forge_map] : NULL;

		front_head(left, "FORGE");
		front_card(right);
		front_row(x, y, width, focus == _front_forge_map, TRUE, "MAP", map ? map->title : "None");
		front_row(x, y + FRONT_ROW_STEP + 10.0f, width, focus == _front_forge_start, map != NULL, "START FORGE", NULL);
		if (map)
			front_pane(pane_x, y, pane_width, 130.0f, map->title, map->description);
		line = focus == _front_forge_map ? "Choose a map to edit." : "Open the map in the editor.";
		break;
	}
	/* (ODST's CAMPAIGN and FIREFIGHT: the basic front end's lists - its levels and arenas in the files -, in this front
	end's look; A starts one, on Normal) */
	case _basic_screen_campaign:
	{
		short players = h3_coop_lobby_count();

		front_head(left, "CAMPAIGN");
		front_card(right);
		if (!basic.odst_level_count)
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "No campaign levels are in your ODST files.");
		front_list(x, y, width, basic.odst_level_count, focus, odst_level_row);
		if (focus >= 0 && focus < basic.odst_level_count)
		{
			short level = basic.odst_levels[focus];

			front_pane(pane_x, y, pane_width, 170.0f, basic_odst_levels[level].title,
				front.odst_descriptions[level][0] ? front.odst_descriptions[level] : "");
			/* (who plays, inside the card, under the level's description) */
			snprintf(text, sizeof(text), players > 1 ? "%d players, split screen. Controllers 2 to 4: A to join, B to leave." :
				"1 player. Controllers 2 to 4: A to join, B to leave.", (int)players);
			front_wrapped(pane_x + 12.0f, y + 100.0f, pane_width - 24.0f, 3, text, FRONT_ICE);
		}
		line = "Each level starts from its beginning, on Normal.";
		a_word = "Start";
		break;
	}
	case _basic_screen_firefight:
		front_head(left, "FIREFIGHT");
		front_card(right);
		if (!basic.odst_arena_count)
			ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), x + 10.0f, y + 6.0f, UI_ALIGN_LEFT, FRONT_DIM, "No Firefight maps are in your ODST files.");
		front_list(x, y, width, basic.odst_arena_count, focus, odst_arena_row);
		if (focus >= 0 && focus < basic.odst_arena_count)
			front_pane(pane_x, y, pane_width, 90.0f, basic_odst_arenas[basic.odst_arenas[focus]].title, "Solo, on Normal.");
		line = "Hold out as long as you can.";
		a_word = "Start";
		break;
	/* (FRIENDS, CLAN and a player's card: the friends service's lists - h3_social.h -, in this front end's look) */
	case _basic_screen_friends:
	case _basic_screen_clan:
	{
		boolean clan = basic.screen == _basic_screen_clan;
		struct h3_social_row const *rows = clan ? basic_social.clan_rows : basic_social.rows;
		short count = (short)(clan ? basic_social.clan_count : basic_social.count);
		char title[64], detail[H3_SOCIAL_LINE + 96];

		if (clan)
			h3_social_clan_title(title, (int)sizeof(title));
		front_head(left, clan ? (title[0] ? title : "CLAN") : "FRIENDS");
		front_card(right);
		front_list(x, y, width, count, focus, clan ? clan_row : friend_row);
		if (focus >= 0 && focus < count)
		{
			if (clan)
				h3_social_clan_line(&rows[focus], detail, (int)sizeof(detail));
			else
				h3_social_row_line(&rows[focus], detail, (int)sizeof(detail));
			front_pane(pane_x, y, pane_width, 150.0f, rows[focus].name, detail);
		}
		line = clan ? "A on a member for their card." : "A on a friend for their card; the first row is your clan.";
		break;
	}
	case _basic_screen_player:
	{
		char name[H3_SOCIAL_NAME], status[96];

		h3_social_card(name, (int)sizeof(name), status, (int)sizeof(status));
		front_head(left, "PLAYER DETAILS");
		front_card(right);
		front_list(x, y, width, (short)basic_social.action_count, focus, action_row);
		front_pane(pane_x, y, pane_width, 140.0f, name, focus >= 0 && focus < basic_social.action_count ?
			h3_social_action_line(basic_social.actions[focus]) : "");
		/* (where they are, inside the card, under what the action does) */
		ui_overlay_text(UI_FONT_ONLINE, FT(12.0f), pane_x + 12.0f, y + 92.0f, UI_ALIGN_LEFT, FRONT_ICE, status);
		line = focus >= 0 && focus < basic_social.action_count ? h3_social_action_name(basic_social.actions[focus]) : NULL;
		break;
	}
	case _basic_screen_controls:
	{
		static char const *const names[NUMBER_OF_FRONT_CONTROLS_ROWS] = { "BUTTONS AND KEYS", "MORE SETTINGS" };
		static char const *const lines[NUMBER_OF_FRONT_CONTROLS_ROWS] =
		{
			"Change Halo 3's buttons, keys, look sensitivity and inversion.", "Sound, video and the rest, in the Guide.",
		};
		static char const *const tab_names[NUMBER_OF_FRONT_TABS] = { "CONTROLS", "APPEARANCE", "DISPLAY" };

		front_head(left, "SETTINGS");
		front_tabs(x, tab_names, NUMBER_OF_FRONT_TABS, front.tab);
		for (k = 0; k < NUMBER_OF_FRONT_CONTROLS_ROWS; k++)
			front_row(x, y + 14.0f + (float)FRONT_ROW_STEP * (float)k, width, k == focus, TRUE, names[k], NULL);
		line = focus >= 0 && focus < NUMBER_OF_FRONT_CONTROLS_ROWS ? lines[focus] : NULL;
		tabs = TRUE;
		break;
	}
	case _basic_screen_display:
	{
		static char const *const tab_names[NUMBER_OF_FRONT_TABS] = { "CONTROLS", "APPEARANCE", "DISPLAY" };
		static char const *const brightness_steps[5] = { "-2", "-1", "Normal", "+1", "+2" };
		static char const *const lines[NUMBER_OF_FRONT_DISPLAY_ROWS] =
		{
			"How bright Halo 3's picture is.",
			"Automatic: Halo 3's own menus when your files have them, else these. Takes effect at the next start.",
			"What is behind the menus: a live level from your files (its views after a game, so the menus are back at once), live every time, held still, or plain.",
		};
		int brightness = h3_menu_brightness_step(0);

		front_head(left, "SETTINGS");
		front_tabs(x, tab_names, NUMBER_OF_FRONT_TABS, front.tab);
		front_setting(x, y + 14.0f, 420.0f, focus == _front_display_brightness, "BRIGHTNESS",
			brightness >= 0 && brightness <= 4 ? brightness_steps[brightness] : "Normal");
		front_setting(x, y + 14.0f + FRONT_ROW_STEP, 420.0f, focus == _front_display_style, "MENU STYLE",
			front_style_names[front_value_index("halo3.front_end", front_style_values, 3)]);
		front_setting(x, y + 14.0f + 2 * FRONT_ROW_STEP, 420.0f, focus == _front_display_background, "MENU BACKGROUND",
			front_background_names[front_value_index("halo3.menu_background", front_background_values, 4)]);
		line = focus >= 0 && focus < NUMBER_OF_FRONT_DISPLAY_ROWS ? lines[focus] : NULL;
		a_word = "Change";
		tabs = TRUE;
		break;
	}
	case _basic_screen_profile:
	{
		static char const *const tab_names[NUMBER_OF_FRONT_TABS] = { "CONTROLS", "APPEARANCE", "DISPLAY" };
		static char const *const labels[NUMBER_OF_BASIC_PROFILE_ROWS] = { "PROFILE", "NEW PROFILE", "NAME", "SPECIES", "HELMET",
			"LEFT SHOULDER", "RIGHT SHOULDER", "BODY", "PRIMARY COLOR", "SECONDARY COLOR", "DETAIL COLOR", "EMBLEM", "EMBLEM BACKGROUND", "" };
		long index = profile_now(FALSE);
		struct h3_appearance a;
		char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];
		short rows = NUMBER_OF_BASIC_PROFILE_ROWS - 1, first = 0;

		profile_name_of(index, name, sizeof(name));
		h3_appearance_profile_get(index, &a);
		front_head(left, "SETTINGS");
		front_tabs(x, tab_names, NUMBER_OF_FRONT_TABS, front.tab);
		if (focus >= 9)
			first = (short)(focus - 8);
		for (k = first; k < rows && k < first + 9; k++)
		{
			float top = y + 14.0f + (float)FRONT_ROW_STEP * (float)(k - first);

			value[0] = 0;
			switch (k)
			{
			case _basic_profile_which: snprintf(value, sizeof(value), "%s", name[0] ? name : "None"); break;
			case _basic_profile_name:
				if (basic.naming)
					snprintf(value, sizeof(value), "%.*s[%c]%s", (int)basic.name_at, basic.name,
						basic.name[basic.name_at] ? basic.name[basic.name_at] : ' ', basic.name[basic.name_at] ? basic.name + basic.name_at + 1 : "");
				else
					snprintf(value, sizeof(value), "%s", name);
				break;
			case _basic_profile_model: snprintf(value, sizeof(value), "%s", a.model ? "Elite" : "Spartan"); break;
			case _basic_profile_helmet: case _basic_profile_left: case _basic_profile_right: case _basic_profile_chest:
				armor_value(&a, (short)(k - _basic_profile_helmet), value, sizeof(value));
				break;
			case _basic_profile_emblem: snprintf(value, sizeof(value), "Icon %d", (int)a.emblem[0] + 1); break;
			case _basic_profile_emblem_background: snprintf(value, sizeof(value), "Background %d", (int)a.emblem[1] + 1); break;
			}
			if (k == _basic_profile_new)
				front_row(x, top, 420.0f, k == focus, index != NONE, labels[k], NULL);
			else
				front_setting(x, top, k >= _basic_profile_primary && k <= _basic_profile_detail ? 380.0f : 420.0f, k == focus, labels[k], value);
			if (k >= _basic_profile_primary && k <= _basic_profile_detail)
			{
				uint8_t const *c = a.colors[k - _basic_profile_primary];

				ui_overlay_rect(x + 388.0f, top + 3.0f, 28.0f, (float)FRONT_ROW_HEIGHT - 6.0f, 0.0f,
					((unsigned int)c[0] << 24) | ((unsigned int)c[1] << 16) | ((unsigned int)c[2] << 8) | 0xFFu);
			}
		}
		/* (the look as a card beside the rows: the emblem in the armour's colours) */
		if (pane_x > x + 440.0f)
		{
			online_panel(pane_x, y + 14.0f, pane_width, 120.0f, 0.82f);
			if (h3_menu_basic_look_on())
				h3_menu_basic_look_card(pane_x + 14.0f, y + 26.0f, 64.0f);
			ui_overlay_text(UI_FONT_ONLINE, FT(15.0f), pane_x + 92.0f, y + 30.0f, UI_ALIGN_LEFT, FRONT_TEXT, name[0] ? name : "No profile");
			ui_overlay_text(UI_FONT_ONLINE, FT(10.0f), pane_x + 92.0f, y + 52.0f, UI_ALIGN_LEFT, FRONT_DIM, a.model ? "Elite" : "Spartan");
		}
		line = basic.naming ? "Type the name, or change each letter with up and down." :
			focus >= _basic_profile_helmet && focus <= _basic_profile_chest ? "Armor from your files. Locked pieces show as Locked." :
			"Kept with your profile.";
		if (basic.naming)
			a_word = "Done", b_word = "Cancel";
		tabs = !basic.naming;
		break;
	}
	}
	if (note_shown() && !basic.password.on)
		line = basic.note, warning = TRUE;
	front_line(left, right, line, warning);
	front_legend(right, a_word, b_word, tabs);
	if (basic.dialog_on)
		front_dialog_draw();
	else if (front.quit_asked)
		front_quit_draw();
	return TRUE;
}

#else

boolean h3_front_ours(void) { return FALSE; }
static boolean front_accept(void) { return FALSE; }
static boolean front_back(void) { return FALSE; }
static boolean front_move(short input, short rows) { (void)input; (void)rows; return FALSE; }
static short front_row_count(void) { return NONE; }
static short front_main_rows(short *rows) { (void)rows; return 0; }
static int front_draw(boolean scene) { (void)scene; (void)h3fs_fade_now; (void)h3fs_stills_draw; return FALSE; }
static boolean front_quit_asked(void) { return FALSE; }
static void front_quit_answer(boolean quit) { (void)quit; }
static void front_tab_step(short delta) { (void)delta; }
static boolean front_maps_for_forge(void) { return FALSE; }
static boolean front_campaign_here(void) { return FALSE; }
static boolean front_lobby_kept_campaign(void) { return FALSE; }
static void front_press_sound(struct front_press const *before) { (void)before; (void)h3fs_sound; }

#endif
