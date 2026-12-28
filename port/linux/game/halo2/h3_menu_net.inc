/*
H3_MENU_NET.INC (included by h3_menu.c)

The custom games lobby's network and options, as Halo 3's (Xenia, the retail disc, 12-09):

- SELECT NETWORK MODE: XBOX LIVE (on the 360 the party's network; here this port's network: its second column HOST
  GAME - the lobby hosted for the internet and announced on the game list, as this engine's own menus announce a game
  they host -, FIND GAME... - XBOX LIVE GAMES, the game list's games - and DIRECT IP... - a game joined by its host's
  address, as this engine's own DIRECT IP joins one), SYSTEM LINK - its second column HOST GAME ("Host a game on System Link.
  Only players on your local area network may join.") and FIND GAME... ("Find games that are being hosted on System
  Link."), which opens SYSTEM LINK GAMES (Party Leader, Mode, Game, Map, Players; A Join Game, B Cancel) -, LOCAL.
- The lobby's NETWORK row says which; its status "This party is open to system link." / "...local to this Xbox 360
  console."; the roster lists the lobby's players (this engine's network game's: other machines', the bots).
- X, Edit Game Options: OPTIONS ("Change the options for the game.") - the game's SCORE TO WIN (CAPTURES TO WIN for
  Capture the Flag, DETONATIONS TO WIN for Assault), TEAM SLAYER / TEAM ODDBALL / TEAM KING OF THE HILL, TIME LIMIT
  (General Settings' on the 360), and this port's bots: BOTS and BOT SKILL - the settings Halo CE's menus and the
  Guide name SPLIT SCREEN BOTS and BOT SKILL (mpbots.count, mpbots.skill), the same settings. Halo 3 has no bots; the
  360's OPTIONS has more categories (respawn, traits, weapons) not offered here.
- Halo 3's built-in variants' defaults as Xenia's OPTIONS shows them: Slayer 25 to win, Team Slayer 50, Oddball 50
  points, Team Oddball 100, Crazy King 100 points, Team King 150 (points are seconds held), Multi Flag 3 captures,
  Assault 3 detonations; one round, no time limit. TEAM <TYPE> turned on or off in OPTIONS keeps the score to win.

The lobby's game is this engine's network game (h3_net.c): LOCAL a split screen game of this machine (hosted at START
GAME, kept after it), SYSTEM LINK hosted at HOST GAME, or joined.
*/

/* the games this front end offers (h3m_games' rows): each one's score choices (points: Slayer kills, Oddball and King
seconds, CTF captures, Assault detonations), its default (Halo 3's: the free for all variant's, then the team one's) */
enum { H3O_GAMES = 9, H3O_SCORES = 14 };
static long const h3o_scores[H3O_GAMES][H3O_SCORES] =
{
	{ 5, 10, 15, 20, 25, 30, 40, 50, 75, 100, 150, 200, 250, 0 },
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 },
	{ 25, 50, 75, 100, 150, 200, 250, 300, 500, 0 },
	{ 25, 50, 75, 100, 150, 200, 250, 300, 500, 0 },
	{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 },
	/* (Territories: minutes of territory held; Juggernaut: kills; Infection: none, its rounds end it; VIP: VIPs killed) */
	{ 1, 2, 3, 4, 5, 8, 10, 15, 0 },
	{ 5, 10, 15, 20, 25, 0 },
	{ 0 },
	{ 5, 10, 15, 20, 25, 0 },
};
/* (Xenia, the disc's built-in variants, 12-09: Slayer 25 / Team Slayer 50, Multi Flag 3, Oddball 50 / TEAM ODDBALL 100,
Crazy King 100 / TEAM KING 150 - "Hold the Hill as a team ... 150 points to win." -, Assault 3) */
static long const h3o_default_scores[H3O_GAMES][2] = { { 25, 50 }, { 3, 3 }, { 50, 100 }, { 100, 150 }, { 3, 3 },
	{ 5, 5 }, { 10, 10 }, { 0, 0 }, { 10, 10 } };
/* (TIME LIMIT's: minutes, 0 No Limit) */
static short const h3o_time_limits[] = { 0, 1, 2, 3, 4, 5, 8, 10, 15, 20, 25, 30, 45, 60 };
static char const *const h3o_skills[] = { "easy", "normal", "heroic", "legendary" };

/* OPTIONS' rows, in pages as Halo 3's: the first SCORE TO WIN, TEAM <TYPE> and its categories (GENERAL SETTINGS, and
this port's BOTS); GENERAL SETTINGS' NUMBER OF ROUNDS (one round here, this engine plays no more), TIME LIMIT, FRIENDLY
FIRE (Xenia's page also has BASE PLAYER TRAITS, RESPAWN SETTINGS, TEAM CHANGING and BETRAYAL BOOTING: not offered); BOTS'
BOTS and BOT SKILL. (<TYPE> SETTINGS and WEAPONS AND VEHICLES: not offered) */
enum
{
	_h3o_score,
	_h3o_teams,
	_h3o_general,
	_h3o_bots_page,
	_h3o_rounds,
	_h3o_time_limit,
	_h3o_friendly_fire,
	_h3o_bots,
	_h3o_bot_skill,
	/* (the Forge lobby's: the saved layout the Forge game starts from) */
	_h3o_layout,
	NUMBER_OF_H3O_ROWS
};
enum { _h3o_page_main, _h3o_page_general, _h3o_page_bots };

/* XBOX LIVE's rows: the game list's Halo 3 games, as the basic front end's ONLINE GAMES lists them (h3_menu_basic.c) -
Delta, this port's network, under the 360's Xbox LIVE */
enum { H3O_ONLINE_GAMES = 16 };
struct h3o_online
{
	char invite[80];
	short bots;
	boolean closed;
	/* (it has a password: joined once the password line's opens its invite) */
	boolean locked;
	/* (its files when not this copy's: the line saying so; or, with those files here too under their own pick, that
	pick and its line - browser.h's browser_files_differ, browser_files_switch) */
	char files_differ[200];
	char files_pick[16];
	char files_switch[48];
};

static struct
{
	boolean set;
	/* (the lobby's game is a match's - joined by the Guide from a search -: headed MATCHMAKING LOBBY, and the
	matchmaking lobby again if it is gone) */
	boolean matched;
	/* the lobby's network as chosen (its NETWORK row): H3_NET_LOCAL or H3_NET_SYSTEM_LINK */
	short network;
	/* SELECT NETWORK MODE's and SELECT GAME TYPE's second column: its focused row, NONE while the first is */
	short sub;
	long score[H3O_GAMES];
	boolean teams[H3O_GAMES];
	/* the type's built-in variant picked, where it is one the level's own settings say how to play (h3_gametypes.c):
	its place in the type's list - Slayer's ROCKETS 2 and ELIMINATION 3, Capture the Flag's ONE FLAG 1; 0: none */
	short built_in[H3O_GAMES];
	short time_limit;
	boolean no_friendly_fire;
	/* OPTIONS' rows for the game: its page's */
	short rows[NUMBER_OF_H3O_ROWS];
	short row_count;
	short page;
	boolean forge;
	/* SYSTEM LINK GAMES' rows (XBOX LIVE's: the game list's games, the same rows made of them) */
	struct h3_net_listed listed[H3O_ONLINE_GAMES];
	long listed_count;
	/* XBOX LIVE: the list opened from SELECT NETWORK MODE's XBOX LIVE (its rows the game list's); the lobby's game joined
	there or by an invite (NETWORK: XBOX LIVE); the line its row's description says after a join that failed */
	boolean live_list, live;
	struct h3o_online online[H3O_ONLINE_GAMES];
	unsigned long online_at;
	char live_note[200];
	short live_note_row;    /* (the row it is said on; NONE: every row's) */
	/* (the list was opened again to say why a lobby's game is gone: h3o_live_gone) */
	boolean live_gone_said;
	/* (XBOX LIVE GAMES: a locked row's password being typed, in its description) */
	struct h3_net_password password;
	/* DIRECT IP: the browser's screen with the address row and the addresses kept; the address being typed (wiped as it
	is entered); whether its host was being looked for last frame; the lobby's game joined by its address */
	boolean direct_list, direct_looking, direct;
	struct h3_net_password address;
	/* a refused join's reason, in the dialog's screen until it is read */
	boolean refusal_on;
	char refusal[400];
	boolean live_reached;   /* (the joined game's lobby heard: its map) */
	unsigned long live_join_asked;
	/* LOCAL's START GAME: the game hosted, its start asked for once this machine's player and the bots are in */
	boolean start_pending;
	unsigned long start_asked;
} h3o;

static void h3o_defaults(void)
{
	short g;

	if (h3o.set)
		return;
	h3o.set = TRUE;
	h3o.network = H3_NET_LOCAL;
	h3o.sub = NONE;
	for (g = 0; g < H3O_GAMES; g++)
		h3o.score[g] = h3o_default_scores[g][0];
}

/* the game's variant, this engine's name (the team games where the type has one) */
static char const *h3o_variant(short game)
{
	switch (game)
	{
	case 0: return h3o.built_in[0] == 2 ? "rockets" : h3o.built_in[0] == 3 ? "elimination" : h3o.teams[0] ? "team_slayer" : "slayer";
	case 1: return h3o.built_in[1] == 1 ? "one_flag" : "ctf";
	case 2: return h3o.teams[2] ? "team_oddball" : "oddball";
	case 3: return h3o.teams[3] ? "team_king" : "king";
	case 4: return "bomb";
	case 5: return "territories";
	case 6: return "juggernaut";
	case 7: return "infection";
	case 8: return "vip";
	}
	return "slayer";
}

static boolean h3o_team_game(short game)
{
	if (game == 0 && h3o.built_in[0])
		return h3o.built_in[0] == 3;
	return game == 1 || game == 4 || game == 5 || game == 7 || game == 8 || (game >= 0 && game < H3O_GAMES && h3o.teams[game]);
}

/* the lobby's game as h3_net.c sets it on the server */
static void h3o_game(struct h3_net_game *out)
{
	short game = (short)(h3m.game >= 0 && h3m.game < H3O_GAMES ? h3m.game : 0);

	h3o_defaults();
	memset(out, 0, sizeof(*out));
	snprintf(out->map, sizeof(out->map), "levels\\multi\\%s\\%s", h3m_maps[h3m.map], h3m_maps[h3m.map]);
	snprintf(out->variant, sizeof(out->variant), "%s", h3o_variant(game));
	out->score_to_win = h3o.score[game];
	out->time_limit = h3o.time_limit;
	out->teams = h3o_team_game(game);
	out->no_friendly_fire = h3o.no_friendly_fire;
}

/* the campaign lobby's mission as h3_net.c hosts it: network co-op on that level at the chosen difficulty */
static void h3o_campaign_game(struct h3_net_game *out)
{
	short mission = (short)(h3m.mission >= 0 && h3m.mission < (short)NUMBEROF(h3m_missions) ? h3m.mission : 0);

	h3o_defaults();
	memset(out, 0, sizeof(*out));
	snprintf(out->map, sizeof(out->map), "levels\\solo\\%s\\%s", h3m_missions[mission], h3m_missions[mission]);
	snprintf(out->variant, sizeof(out->variant), "coop");
	out->coop = TRUE;
	out->difficulty = h3m.difficulty;
}

/* (the host's lobby: its game set again as it is chosen) */
static void h3o_sync(void)
{
	struct h3_net_game game;

	if (!h3_net_is_host())
		return;
	h3o_game(&game);
	h3_net_set_game(&game);
}

/* the Forge lobby's LAYOUT: the map's saved layouts (forge_store.h), listed again when the map is another or two
seconds on; the one chosen's place in them (NONE: the map as it is) */
enum { H3O_LAYOUTS = 32 };
static struct
{
	char map[64];
	unsigned long at;
	boolean listed;
	struct forge_store_entry entries[H3O_LAYOUTS];
	int count;
} h3o_layouts;

static char const *h3o_layout_map(void)
{
	char level[128];
	short map_index;

	snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", h3m_maps[h3m.map], h3m_maps[h3m.map]);
	map_index = h3m_forge_map_index(level);
	return map_index == NONE ? NULL : forge_map_short(map_index);
}

static int h3o_layouts_list(void)
{
	char const *map = h3o_layout_map();
	int k, count;

	if (!map)
		return 0;
	if (h3o_layouts.listed && !strcmp(h3o_layouts.map, map) && system_milliseconds() - h3o_layouts.at < 2000)
		return h3o_layouts.count;
	snprintf(h3o_layouts.map, sizeof(h3o_layouts.map), "%s", map);
	h3o_layouts.at = system_milliseconds();
	h3o_layouts.listed = TRUE;
	count = forge_store_list(map, h3o_layouts.entries, H3O_LAYOUTS);
	/* (a damaged file is not offered) */
	for (k = 0, h3o_layouts.count = 0; k < count; k++)
	{
		if (!h3o_layouts.entries[k].damaged)
			h3o_layouts.entries[h3o_layouts.count++] = h3o_layouts.entries[k];
	}
	return h3o_layouts.count;
}

static int h3o_layout_chosen(void)
{
	char const *map = h3o_layout_map();
	int k, count = h3o_layouts_list();

	if (!map || !h3m_forge_layout.file[0] || strcmp(h3m_forge_layout.map, map))
		return NONE;
	for (k = 0; k < count; k++)
	{
		if (!strcmp(h3o_layouts.entries[k].file_name, h3m_forge_layout.file))
			return k;
	}
	return NONE;
}

/* (the Forge lobby's: the bots and the layout - Forge's game is free for all, played to no score) */
static void h3o_rows_make(boolean forge)
{
	short game = (short)(h3m.game >= 0 && h3m.game < H3O_GAMES ? h3m.game : 0);

	h3o.row_count = 0;
	h3o.forge = forge;
	if (forge || h3o.page == _h3o_page_bots)
	{
		h3o.rows[h3o.row_count++] = _h3o_bots;
		h3o.rows[h3o.row_count++] = _h3o_bot_skill;
		if (forge)
			h3o.rows[h3o.row_count++] = _h3o_layout;
		return;
	}
	if (h3o.page == _h3o_page_general)
	{
		h3o.rows[h3o.row_count++] = _h3o_rounds;
		h3o.rows[h3o.row_count++] = _h3o_time_limit;
		h3o.rows[h3o.row_count++] = _h3o_friendly_fire;
		return;
	}
	if (game != 7)
		h3o.rows[h3o.row_count++] = _h3o_score;
	if (game == 0 || game == 2 || game == 3)
		h3o.rows[h3o.row_count++] = _h3o_teams;
	h3o.rows[h3o.row_count++] = _h3o_general;
	h3o.rows[h3o.row_count++] = _h3o_bots_page;
}

/* whether a row's value is changed with left and right (its arrows drawn): not a category's, not NUMBER OF ROUNDS */
static boolean h3o_row_changes(short row)
{
	short which = row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE;

	return which != NONE && which != _h3o_general && which != _h3o_bots_page && which != _h3o_rounds;
}

/* OPTIONS' A on a row: a category's page opened (TRUE), else the row's value one on */
static boolean h3o_open_page(short row)
{
	short which = row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE;

	if (which != _h3o_general && which != _h3o_bots_page)
		return FALSE;
	h3o.page = which == _h3o_general ? _h3o_page_general : _h3o_page_bots;
	h3o_rows_make(FALSE);
	platform_log("h3 menu: options: %s", which == _h3o_general ? "GENERAL SETTINGS" : "BOTS");
	return TRUE;
}

/* OPTIONS' B on a category's page: the first page again, its row focused (the row's index; NONE: OPTIONS closed) */
static short h3o_close_page(void)
{
	short from = h3o.page, k;

	if (h3o.forge || from == _h3o_page_main)
		return NONE;
	h3o.page = _h3o_page_main;
	h3o_rows_make(FALSE);
	for (k = 0; k < h3o.row_count; k++)
		if (h3o.rows[k] == (from == _h3o_page_general ? _h3o_general : _h3o_bots_page))
			return k;
	return 0;
}

static short h3o_skill(void)
{
	char const *skill = config_string("mpbots.skill");
	short k;

	for (k = 0; skill && k < (short)NUMBEROF(h3o_skills); k++)
		if (!strcmp(skill, h3o_skills[k]))
			return k;
	return 1;
}

static void h3o_row_name(short row, wchar_t *out, long size)
{
	short game = h3m.game;
	char const *name = "";

	switch (row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE)
	{
	case _h3o_score: name = game == 1 ? "CAPTURES TO WIN" : game == 4 ? "DETONATIONS TO WIN" : game == 5 ? "MINUTES TO WIN" : "SCORE TO WIN"; break;
	case _h3o_teams: name = game == 2 ? "TEAM ODDBALL" : game == 3 ? "TEAM KING OF THE HILL" : "TEAM SLAYER"; break;
	case _h3o_general: name = "GENERAL SETTINGS"; break;
	case _h3o_bots_page: name = "BOTS"; break;
	case _h3o_rounds: name = "NUMBER OF ROUNDS"; break;
	case _h3o_friendly_fire: name = "FRIENDLY FIRE"; break;
	case _h3o_time_limit: name = "TIME LIMIT"; break;
	case _h3o_bots: name = "BOTS"; break;
	case _h3o_bot_skill: name = "BOT SKILL"; break;
	case _h3o_layout: name = "LAYOUT"; break;
	}
	wide_from_ascii(out, size, name);
}

static void h3o_row_value(short row, wchar_t *out, long size)
{
	char made[32];
	short game = (short)(h3m.game >= 0 && h3m.game < H3O_GAMES ? h3m.game : 0);

	made[0] = 0;
	switch (row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE)
	{
	case _h3o_score: snprintf(made, sizeof(made), "%ld", h3o.score[game]); break;
	case _h3o_teams: snprintf(made, sizeof(made), "%s", h3o.teams[game] ? "ENABLED" : "DISABLED"); break;
	case _h3o_rounds: snprintf(made, sizeof(made), "1"); break;
	/* (a category: Xenia's triangle, drawn as ">") */
	case _h3o_general: case _h3o_bots_page: snprintf(made, sizeof(made), ">"); break;
	case _h3o_friendly_fire: snprintf(made, sizeof(made), "%s", h3o.no_friendly_fire ? "DISABLED" : "ENABLED"); break;
	case _h3o_time_limit:
		if (h3o.time_limit)
			snprintf(made, sizeof(made), "%d MINUTE%s", (int)h3o.time_limit, h3o.time_limit == 1 ? "" : "S");
		else
			snprintf(made, sizeof(made), "NO LIMIT");
		break;
	case _h3o_bots:
		if (mpbots_wanted_count() > 0)
			snprintf(made, sizeof(made), "%ld", mpbots_wanted_count());
		else
			snprintf(made, sizeof(made), "OFF");
		break;
	case _h3o_bot_skill:
	{
		char const *skill = h3o_skills[h3o_skill()];
		long c;

		for (c = 0; skill[c] && c < (long)sizeof(made) - 1; c++)
			made[c] = (char)(skill[c] >= 'a' && skill[c] <= 'z' ? skill[c] - 32 : skill[c]);
		made[c] = 0;
		break;
	}
	case _h3o_layout:
	{
		int chosen = h3o_layout_chosen();
		char const *title = chosen == NONE ? "NONE" : h3o_layouts.entries[chosen].title[0] ? h3o_layouts.entries[chosen].title :
			h3o_layouts.entries[chosen].file_name;
		long c;

		for (c = 0; title[c] && c < (long)sizeof(made) - 1; c++)
			made[c] = (char)(title[c] >= 'a' && title[c] <= 'z' ? title[c] - 32 : title[c]);
		made[c] = 0;
		break;
	}
	}
	wide_from_ascii(out, size, made);
}

static void h3o_row_description(short row, wchar_t *out, long size)
{
	char const *text = "";

	switch (row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE)
	{
	case _h3o_score:
		/* (each game type's own, as Xenia's OPTIONS shows them: Slayer's "player or team", the rest "team") */
		switch (h3m.game)
		{
		case 1: text = "The first team to capture this many flags wins the round."; break;
		case 2: case 3: text = "The first team to earn this many points wins the round."; break;
		case 4: text = "The first team to plant and detonate this many bombs wins the round."; break;
		default: text = "The first player or team to earn this many points wins the round."; break;
		}
		if (string_by_text(text, out, size))
			return;
		break;
	case _h3o_teams: text = "Play the game in teams: red against blue."; break;
	case _h3o_general: text = "Time limit and friendly fire."; break;
	case _h3o_bots_page: text = "Bot count and skill."; break;
	case _h3o_rounds: text = "The number of rounds in the game."; break;
	case _h3o_friendly_fire: text = "Teammates can damage each other."; break;
	case _h3o_time_limit: text = "The length of each round. With no limit a round lasts until someone wins it."; break;
	case _h3o_bots:
		text = "Computer players who join your game.";
		break;
	case _h3o_bot_skill: text = "How well the bots play."; break;
	case _h3o_layout: text = "A layout saved in Forge to start from. With its lobby camera set, the lobby shows that view of the map."; break;
	}
	wide_from_ascii(out, size, text);
}

/* a row's value one choice on (delta 1) or back (-1) */
static void h3o_change(short row, short delta)
{
	short game = (short)(h3m.game >= 0 && h3m.game < H3O_GAMES ? h3m.game : 0);
	short k, count;

	switch (row >= 0 && row < h3o.row_count ? h3o.rows[row] : NONE)
	{
	case _h3o_score:
		for (count = 0; count < H3O_SCORES && h3o_scores[game][count]; count++)
			;
		for (k = 0; k < count && h3o_scores[game][k] != h3o.score[game]; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		h3o.score[game] = h3o_scores[game][k];
		break;
	case _h3o_friendly_fire:
		h3o.no_friendly_fire = (boolean)!h3o.no_friendly_fire;
		break;
	case _h3o_teams:
		/* (as Halo 3's OPTIONS: the score to win kept - Xenia's TEAM KING OF THE HILL turned DISABLED keeps 150; the
		variant picked in SELECT GAME TYPE sets the default, h3_menu.c) */
		h3o.teams[game] = (boolean)!h3o.teams[game];
		/* (a built-in variant's teams are its own: the plain game type from here) */
		h3o.built_in[game] = 0;
		break;
	case _h3o_time_limit:
		count = (short)NUMBEROF(h3o_time_limits);
		for (k = 0; k < count && h3o_time_limits[k] != h3o.time_limit; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		h3o.time_limit = h3o_time_limits[k];
		break;
	case _h3o_bots:
	{
		long bots = (mpbots_wanted_count() + delta + MPBOTS_MAXIMUM + 1) % (MPBOTS_MAXIMUM + 1);
		char text[8];

		snprintf(text, sizeof(text), "%ld", bots);
		platform_log("h3 menu: options: bots %ld (%s)", bots, config_write_string("mpbots.count", text) ? "written" : "not written");
		break;
	}
	case _h3o_bot_skill:
		k = (short)((h3o_skill() + delta + (short)NUMBEROF(h3o_skills)) % (short)NUMBEROF(h3o_skills));
		platform_log("h3 menu: options: bot skill %s (%s)", h3o_skills[k], config_write_string("mpbots.skill", h3o_skills[k]) ?
			"written" : "not written");
		break;
	case _h3o_layout:
	{
		char const *map = h3o_layout_map();
		int layouts = h3o_layouts_list(), chosen = h3o_layout_chosen();

		/* (none, then each of the map's layouts) */
		chosen = (chosen + 1 + delta + layouts + 1) % (layouts + 1) - 1;
		memset(&h3m_forge_layout, 0, sizeof(h3m_forge_layout));
		if (map)
			snprintf(h3m_forge_layout.map, sizeof(h3m_forge_layout.map), "%s", map);
		if (chosen >= 0)
		{
			snprintf(h3m_forge_layout.file, sizeof(h3m_forge_layout.file), "%s", h3o_layouts.entries[chosen].file_name);
			snprintf(h3m_forge_layout.title, sizeof(h3m_forge_layout.title), "%s", h3o_layouts.entries[chosen].title);
		}
		platform_log("h3 menu: options: layout %s (%s, %d of the map's)", chosen >= 0 ? h3m_forge_layout.file : "none",
			map ? map : "no Forge map", layouts);
		return;
	}
	}
	platform_log("h3 menu: options: %s, score to win %ld, %s, time limit %d", h3o_variant(game), h3o.score[game],
		h3o_team_game(game) ? "teams" : "free for all", (int)h3o.time_limit);
	h3o_sync();
}

/* SYSTEM LINK GAMES' rows: the games heard, again each frame */
static void h3o_online_fill(void);

/* while XBOX LIVE GAMES is up the hosts' public listings are followed, as this engine's own game list follows them
(browser.h): a game with a password is heard there alone - the list never has it - and listed locked */
static void h3o_online_follow(boolean on)
{
#if defined(HALO_GAME_BROWSER)
	static boolean following;

	if (following != on)
	{
		following = on;
		browser_follow_listings(on);
	}
#else
	(void)on;
#endif
}

static void h3o_browser_fill(void)
{
	if (h3o.direct_list)
	{
		/* (DIRECT IP's rows: the address to type, then the addresses kept, each by its name - never the address) */
		long k, count = 1 + h3_net_saved_count();

		if (count > (long)NUMBEROF(h3o.listed))
			count = (long)NUMBEROF(h3o.listed);
		memset(h3o.listed, 0, sizeof(h3o.listed[0]) * (size_t)count);
		for (k = 0; k < count; k++)
		{
			h3o.listed[k].open = h3o.listed[k].compatible = TRUE;
			if (!k || !h3_net_saved_name((short)(k - 1), h3o.listed[k].leader, (int)sizeof(h3o.listed[k].leader)))
				snprintf(h3o.listed[k].leader, sizeof(h3o.listed[k].leader), "%s", k ? "" : "ENTER ADDRESS");
		}
		h3o.listed_count = count;
	}
	else if (h3o.live_list)
		h3o_online_fill();
	else
		h3o.listed_count = h3_net_games(h3o.listed, (long)NUMBEROF(h3o.listed));
}

/* DIRECT IP's description: the address as it is typed and how to type it, else what the join by address last said */
static void h3o_direct_description(wchar_t *out, long size)
{
	char made[H3_NET_ADDRESS_LENGTH + 200];

	if (h3o.address.on)
	{
		char shown[H3_NET_ADDRESS_LENGTH + 8];

		h3_net_password_shown(&h3o.address, shown, sizeof(shown));
		snprintf(made, sizeof(made), "Address: %s\nType the host's address or name, with :port if it has one.\n"
			"Up and down change a character.", shown);
	}
	else
		snprintf(made, sizeof(made), "%s", h3_net_address_status()[0] ? h3_net_address_status() :
			"Join a game by its host's address.\nAn address is hidden once it is entered.");
	wide_from_ascii(out, size, made);
}

/* XBOX LIVE's rows, each second: the game list's games this copy plays as its own title - those on a Halo 3
multiplayer map of its files -, as the basic front end's ONLINE GAMES (the same games, the same lines); the players
counted without the bots, which the description says apart */
static void h3o_online_fill(void)
{
#if defined(HALO_GAME_BROWSER)
	static struct browser_game games[BROWSER_MAXIMUM_GAMES];
	unsigned long now = system_milliseconds();
	int count, k;

	if (h3o.online_at && now - h3o.online_at < 1000)
		return;
	h3o.online_at = now | 1;
	h3o.listed_count = 0;
	count = browser_get_games(games, BROWSER_MAXIMUM_GAMES);
	for (k = 0; k < count && h3o.listed_count < H3O_ONLINE_GAMES; k++)
	{
		struct h3_net_listed *row = &h3o.listed[h3o.listed_count];
		struct h3o_online *online = &h3o.online[h3o.listed_count];
		char const *file = strrchr(games[k].map, '\\'), *pick;
		long c;

		if ((games[k].version & TITLES_CLOSED_VERSION) || !browser_game_shown(&games[k]) ||
			!halo2_mode_multiplayer_map(games[k].map))
			continue;
		memset(row, 0, sizeof(*row));
		memset(online, 0, sizeof(*online));
		snprintf(online->invite, sizeof(online->invite), "%s", games[k].invite);
		for (c = 0; c < (long)sizeof(row->leader) - 1 && c < BROWSER_NAME_LENGTH && games[k].name[c]; c++)
			row->leader[c] = games[k].name[c] >= 32 && games[k].name[c] < 127 ? (char)games[k].name[c] : '?';
		if (!row->leader[0])
			snprintf(row->leader, sizeof(row->leader), "Halo 3");
		snprintf(row->map, sizeof(row->map), "%s", file ? file + 1 : games[k].map);
		row->engine = games[k].engine;
		/* (a host's public listing says its bots among its players; the game list counts people alone - a server
		waiting with its bots is "0" there - and its roster names the bots too) */
		online->bots = (short)(games[k].bots > 0 && games[k].bots <= games[k].players ? games[k].bots : 0);
		row->players = (short)(games[k].players - online->bots);
		if (!online->bots && games[k].roster_count > games[k].players)
			online->bots = (short)(games[k].roster_count - games[k].players);
		/* (Halo 3's games hold 16 players: this engine advertises its own most) */
		row->maximum = (short)(games[k].maximum_players > 16 ? 16 : games[k].maximum_players);
		online->closed = games[k].joins_locked;
		online->locked = games[k].locked;
		browser_files_differ(&games[k], TITLE_HALO3, online->files_differ, (int)sizeof(online->files_differ));
		pick = browser_files_switch(&games[k], TITLE_HALO3, online->files_switch, (int)sizeof(online->files_switch));
		snprintf(online->files_pick, sizeof(online->files_pick), "%s", pick ? pick : "");
		row->open = !online->closed;
		row->compatible = !online->files_differ[0];
		h3o.listed_count++;
	}
#else
	h3o.listed_count = 0;
#endif
}

#if defined(HALO_GAME_BROWSER)
/* a row's game joined by its invite - the row's own, or the one its password opened */
static boolean h3o_online_join_invite(short row, char const *invite)
{
	struct h3o_online const *online = &h3o.online[row];
	boolean halo2_mode_join_invite(char const *link, int open);

	/* (on the other set of Halo 3's files, which this copy has too: started again in that set's pick, which joins it) */
	if (online->files_pick[0])
	{
		platform_log("h3 menu: xbox live: joining the listed game \"%s\" with the %s pick", h3o.listed[row].leader, online->files_pick);
		snprintf(h3o.live_note, sizeof(h3o.live_note), "%s", online->files_switch);
		if (halo2_mode_switch_to_files(online->files_pick, invite, 0))
			return TRUE;
		snprintf(h3o.live_note, sizeof(h3o.live_note), "That game could not be joined.");
		return FALSE;
	}
	platform_log("h3 menu: xbox live: joining the listed game \"%s\"", h3o.listed[row].leader);
	if (!halo2_mode_join_invite(invite, 0))
	{
		snprintf(h3o.live_note, sizeof(h3o.live_note), "That game could not be joined.");
		return FALSE;
	}
	snprintf(h3o.live_note, sizeof(h3o.live_note), "Joining the game...");
	h3o.live_join_asked = system_milliseconds() | 1;
	return TRUE;
}
#endif

/* XBOX LIVE's A on a row: its game joined by its invite, as the basic front end's ONLINE GAMES joins one (the same
refusals, the same lines); a game with a password asks for it first, in its description (A again tries it); the custom
games lobby opens once the join has begun (h3_net_outside_join_take) */
static boolean h3o_online_join(short row)
{
#if defined(HALO_GAME_BROWSER)
	struct h3o_online const *online = row >= 0 && row < h3o.listed_count ? &h3o.online[row] : NULL;

	h3o.live_gone_said = FALSE;
	/* (the password typed: tried; it opens the game's invite, which joins it) */
	if (h3o.password.on)
	{
		char code[80];
		short locked;
		int opened;
		boolean joined = FALSE;

		for (locked = 0; locked < h3o.listed_count && strcmp(h3o.online[locked].invite, h3o.password.invite); locked++)
			;
		opened = locked < h3o.listed_count ? h3_net_password_try(&h3o.password, code, sizeof(code)) : -1;
		h3o.live_note_row = locked < h3o.listed_count ? locked : NONE;
		h3o.live_note[0] = 0;
		if (opened > 0)
		{
			joined = h3o_online_join_invite(locked, code);
			memset(code, 0, sizeof(code));
		}
		else if (opened < 0)
		{
			h3_net_password_close(&h3o.password);
			snprintf(h3o.live_note, sizeof(h3o.live_note), "That game is no longer listed.");
			h3o.live_note_row = NONE;
		}
		return joined;
	}
	if (!online)
		return FALSE;
	h3o.live_note_row = row;
	if (online->closed)
	{
		snprintf(h3o.live_note, sizeof(h3o.live_note), "That game takes no new players now.");
		return FALSE;
	}
	if (online->files_differ[0])
	{
		snprintf(h3o.live_note, sizeof(h3o.live_note), "%s", online->files_differ);
		return FALSE;
	}
	if (online->locked)
	{
		h3o.live_note[0] = 0;
		h3_net_password_open(&h3o.password, online->invite);
		platform_log("h3 menu: xbox live: the listed game \"%s\" has a password: asked for", h3o.listed[row].leader);
		return TRUE;
	}
	return h3o_online_join_invite(row, online->invite);
#else
	(void)row;
	return FALSE;
#endif
}

/* whether SELECT NETWORK MODE offers XBOX LIVE: a build with the game list, from the custom games lobby (as System
Link) */
static boolean h3o_live_offered(void)
{
#if defined(HALO_GAME_BROWSER)
	return h3m.depth >= 2 && (h3m.stack[h3m.depth - 2] == _h3m_screen_lobby || h3m.stack[h3m.depth - 2] == _h3m_screen_lobby_matchmaking);
#else
	return FALSE;
#endif
}

/* XBOX LIVE's description: Delta's line for the profile (who plays, their friends, the playlist), as Halo 2's XBOX LIVE
says it (ark_halo3.c); not offered: why */
static void h3o_live_description(wchar_t *out, long size)
{
#if defined(HALO_GAME_BROWSER)
	if (h3o_live_offered())
	{
		struct ark_menu_live live;
		char line[256];

		/* (Halo 2's line's parts, one a line) */
		ark_halo3_menu_live(player_models_first_profile(), &live);
		snprintf(line, sizeof(line), "%s %s\n%s\n%s", live.player.delta ? "Signed in to Delta as" : "Playing as", live.player.name,
			live.friends, live.playlist);
		wide_from_ascii(out, size, line);
		return;
	}
	wide_from_ascii(out, size, "Xbox LIVE is offered in Custom Games.");
#else
	wide_from_ascii(out, size, "Xbox LIVE is not offered here: play on System Link or Local.");
#endif
}

static char const *h3o_engine_name(short engine);

/* XBOX LIVE GAMES' description: the focused game's (its party leader - the server's name -, game, map, players and
bots apart), its line when it can't be joined, or the line of a join just tried */
static void h3o_online_description(short focus, wchar_t *out, long size)
{
	char made[384];

	if (focus >= 0 && focus < h3o.listed_count)
	{
		struct h3_net_listed const *g = &h3o.listed[focus];
		struct h3o_online const *online = &h3o.online[focus];
		char password[3 * H3_NET_PASSWORD_LENGTH + 96];
		char const *line = h3o.live_note[0] && (h3o.live_note_row == NONE || h3o.live_note_row == focus) ? h3o.live_note : online->closed ? "That game takes no new players now." :
			online->files_differ[0] ? online->files_differ : online->files_switch[0] ? online->files_switch :
			online->locked ? "This game has a password." : "";

		/* (its password being typed: the line, and how - or that the last one was wrong) */
		if (h3o.password.on && !strcmp(h3o.password.invite, online->invite))
		{
			char shown[3 * H3_NET_PASSWORD_LENGTH + 8];

			h3_net_password_shown(&h3o.password, shown, sizeof(shown));
			snprintf(password, sizeof(password), "Password: %s\n%s", shown, h3o.password.wrong ? "Wrong password. Try again." :
				"Type it, or change each character with up and down.");
			line = password;
		}

		snprintf(made, sizeof(made), "Party Leader: %s\nMode: Custom Game\nGame: %s\nPlayers: %d/%d", g->leader,
			h3o_engine_name(g->engine), (int)g->players, (int)g->maximum);
		if (online->bots > 0)
			snprintf(made + strlen(made), sizeof(made) - strlen(made), "\nBots: %d", (int)online->bots);
		if (line[0])
			snprintf(made + strlen(made), sizeof(made) - strlen(made), "\n%s", line);
	}
	else
		snprintf(made, sizeof(made), "%s", h3o.live_note[0] ? h3o.live_note : "No Halo 3 games on the game list.");
	wide_from_ascii(out, size, made);
}

static char const *h3o_engine_name(short engine)
{
	switch (engine)
	{
	case 1: return "Capture the Flag";
	case 2: return "Slayer";
	case 3: return "Oddball";
	case 4: return "King of the Hill";
	case 6: return "Assault";
	}
	return "Unknown";
}

/* a map's name as the disc names it (maps\info), from its file name */
static void h3o_map_name(char const *file, wchar_t *out, long size)
{
	short k;

	for (k = 0; k < (short)NUMBEROF(h3m_maps); k++)
	{
		if (!_stricmp(h3m_maps[k], file))
		{
			memcpy(out, h3m.map_names[k], sizeof(wchar_t) * (size_t)MIN(size, 48));
			out[size - 1] = 0;
			return;
		}
	}
	wide_from_ascii(out, size, file);
}

/* the roster's rows: the lobby's players (its network game's), else this machine's and - LOCAL, before its game is
hosted - the bots that will join */
static long h3o_roster(struct h3_net_player *players, long maximum)
{
	long count = h3_net_players(players, maximum), k;

	if (count > 0 || maximum < 1)
		return count;
	memset(&players[0], 0, sizeof(players[0]));
	local_profile_name(players[0].name, NUMBEROF(players[0].name));
	players[0].local = players[0].host = TRUE;
	players[0].machine = players[0].controller = NONE;
	players[0].team = h3m.stack[h3m.depth - 1] == _h3m_screen_lobby_forge ? (char)NONE : h3o_team_game(h3m.game) ? 0 : (char)NONE;
	count = 1;
	if (h3o.network == H3_NET_LOCAL)
	{
		for (k = 0; k < mpbots_wanted_count() && count < maximum; k++)
		{
			struct network_player bot;
			long c;

			mpbots_network_player(k, &bot);
			memset(&players[count], 0, sizeof(players[count]));
			for (c = 0; c < 12 && bot.name[c]; c++)
				players[count].name[c] = bot.name[c];
			players[count].bot = TRUE;
			players[count].machine = players[count].controller = NONE;
			players[count].team = players[0].team == NONE ? (char)NONE : (char)(count & 1);
			count++;
		}
	}
	return count;
}

/* the lobby's game as Halo 3 names its built-in variants (GAME: TEAM SLAYER, MULTI FLAG...): a joined machine's the
host's */
static char const *h3o_game_label(void)
{
	struct h3_net_game joined;
	char const *variant;

	h3o_defaults();
	if (h3_net_mode() == H3_NET_JOINED && h3_net_game_get(&joined))
		variant = !strcmp(joined.variant, "slayer") && joined.teams ? "team_slayer" : !strcmp(joined.variant, "oddball") && joined.teams ?
			"team_oddball" : !strcmp(joined.variant, "king") && joined.teams ? "team_king" : joined.variant;
	else
		variant = h3o_variant(h3m.game);
	if (!strcmp(variant, "rockets") || !strcmp(variant, "elimination") || !strcmp(variant, "one_flag"))
		return !strcmp(variant, "rockets") ? "Rockets" : !strcmp(variant, "elimination") ? "Elimination" : "One Flag";
	return !strcmp(variant, "slayer") ? "Slayer" : !strcmp(variant, "team_slayer") ? "Team Slayer" : !strcmp(variant, "oddball") ? "Oddball" :
		!strcmp(variant, "team_oddball") ? "Team Oddball" : !strcmp(variant, "king") ? "Crazy King" : !strcmp(variant, "team_king") ?
		"Team King" : !strcmp(variant, "ctf") ? "Multi Flag" : !strcmp(variant, "bomb") ? "Assault" : !strcmp(variant, "territories") ?
		"Territories" : !strcmp(variant, "juggernaut") ? "Juggernaut" : !strcmp(variant, "infection") ? "Infection" : !strcmp(variant, "vip") ?
		"VIP" : "Unknown";
}

/* the lobby's map's name: a joined machine's the host's */
static void h3o_lobby_map_name(wchar_t *out, long size)
{
	struct h3_net_game joined;

	if (h3_net_mode() == H3_NET_JOINED && h3_net_game_get(&joined) && joined.map[0])
	{
		char const *file = strrchr(joined.map, '\\');

		h3o_map_name(file ? file + 1 : joined.map, out, size);
		return;
	}
	memcpy(out, h3m.map_names[h3m.map], sizeof(wchar_t) * (size_t)MIN(size, 48));
	out[size - 1] = 0;
}

/* the lobby's NETWORK: SYSTEM LINK where its game is the LAN's (hosted, joined), else LOCAL */
static boolean h3o_system_link(void)
{
	h3o_defaults();
	return h3_net_mode() == H3_NET_SYSTEM_LINK || h3_net_mode() == H3_NET_JOINED || h3o.network == H3_NET_SYSTEM_LINK;
}

/* SELECT GAME TYPE's second column: whether this engine plays the type's built-in variant (its index) - the free for all
and team ones of Slayer, Oddball, King of the Hill (CRAZY KING, TEAM KING), Multi Flag, Assault; and Slayer's ROCKETS and
ELIMINATION and Capture the Flag's ONE FLAG, played by the level's own settings for them */
static boolean h3o_variant_offered(short type, short variant)
{
	if (type < 0 || type >= (short)NUMBEROF(h3m_types) || h3m_types[type].game < 0)
		return FALSE;
	switch (h3m_types[type].game)
	{
	case 0: return variant >= 0 && variant <= 3;
	case 1: return variant == 0 || variant == 1;
	case 2: case 3: return variant == 0 || variant == 1;
	case 4: case 5: case 6: case 7: case 8: return variant == 0;
	}
	return FALSE;
}

/* whether the lobby's game is a team game (a joined machine's: the host's) */
static boolean h3o_lobby_teams(void)
{
	struct h3_net_game joined;

	if (h3_net_mode() == H3_NET_JOINED && h3_net_game_get(&joined))
		return joined.teams;
	return h3o_team_game(h3m.game);
}

/* ---------- MATCHMAKING (h3_match.c): Delta's Halo 3 playlists in the 360's matchmaking lobby

The lobby's rows as a 360's on Xbox LIVE: SWITCH LOBBY, NETWORK (Xbox LIVE: Delta), PLAYLIST - SELECT MATCHMAKING
PLAYLIST, the selection screen's playlists with each one's line in the description (MCC's: its size, how many
search it) - and START MATCHMAKING, which searches the picked one and opens the 360's searching screen
(ui\halox\matchmaking\matchmaking_searching) over the lobby: the playlist and its population, the search's stage and
time; B stops the search. The game found is joined by the Guide (its ticket, Halo 3's invite join) and the custom
games lobby opens on it, headed MATCHMAKING LOBBY. Where it can't search the status says why and A on PLAYLIST or
START MATCHMAKING opens the Guide where that is fixed (internet play's setting, PARTY); a guest's NETWORK signs in */

static void screen_open(short screen, short focus);
static void screen_close(void);

/* (the last state seen: the searching screen opened once a search begins, closed once it ends) */
static short h3o_match_state = NONE;

static boolean h3o_match_searching(short state)
{
	return state == _h3_match_searching || state == _h3_match_found;
}

static void h3o_match_row(short row, wchar_t *out, long size)
{
	struct h3_match_view view;
	char line[128];

	h3_match_view(&view);
	if (row == 0)
		snprintf(line, sizeof(line), "Switch Lobby");
	else if (row == 1)
		snprintf(line, sizeof(line), "Network: %s%s", view.state <= _h3_match_offline ? "Local" : "Xbox LIVE",
			view.state > _h3_match_offline && view.guest ? " (Guest)" : "");
	else if (row == 2)
		snprintf(line, sizeof(line), "Playlist: %s", view.chosen != NONE && view.state >= _h3_match_member ? view.playlist : "(Not Available)");
	else
		snprintf(line, sizeof(line), "Start Matchmaking");
	wide_from_utf8(out, size, line);
}

/* whether a row is offered (drawn bright): PLAYLIST and START MATCHMAKING where it can search, or a search is on */
static boolean h3o_match_offered(short row)
{
	struct h3_match_view view;

	if (row < 2)
		return TRUE;
	h3_match_view(&view);
	/* (no playlist for these files: START MATCHMAKING opens the server list) */
	return view.state == _h3_match_ready || h3o_match_searching(view.state) || (row == 3 && view.state == _h3_match_no_playlists);
}

static boolean h3o_playlist_offered(short row)
{
	char name[H3_MATCH_NAME], line[H3_MATCH_LINE];

	return h3_match_playlist(row, name, sizeof(name), line, sizeof(line)) != 0;
}

static void h3o_playlist_text(short row, boolean description, wchar_t *out, long size)
{
	char name[H3_MATCH_NAME], line[H3_MATCH_LINE];

	h3_match_playlist(row, name, sizeof(name), line, sizeof(line));
	wide_from_utf8(out, size, description ? line : name);
}

/* the lobby's status: the view's line; dim where it can't search */
static boolean h3o_match_status(wchar_t *out, long size)
{
	struct h3_match_view view;

	h3_match_view(&view);
	wide_from_utf8(out, size, view.status);
	return view.state >= _h3_match_ready;
}

/* the searching screen's texts, by name: FALSE for one not drawn */
static boolean h3o_searching_text(char const *name, wchar_t *out, long size)
{
	struct h3_match_view view;
	char line[H3_MATCH_LINE + 32];

	h3_match_view(&view);
	line[0] = 0;
	if (!strcmp(name, "title"))
	{
		if (string_by_text("SEARCHING FOR MATCH", out, size))
			return TRUE;
		snprintf(line, sizeof(line), "SEARCHING FOR MATCH");
	}
	else if (!strcmp(name, "hopper_with_population"))
		snprintf(line, sizeof(line), "%s, Population: %d", view.playlist, view.searching);
	else if (!strcmp(name, "status_search_stage"))
		snprintf(line, sizeof(line), "%s", view.state == _h3_match_found ? (view.joined ? "Joined" : "Connecting") :
			view.looking ? "Looking for a Server" : "Looking for Players");
	else if (!strcmp(name, "status"))
		snprintf(line, sizeof(line), "%s", view.status);
	else if (!strcmp(name, "tips"))
		snprintf(line, sizeof(line), "%s", view.playlist_line);
	else if (!strcmp(name, "party_leader"))
	{
		char names[8][32];
		int leader, count = h3_match_party(names, 8, &leader);

		if (count > 0 && leader >= 0)
			snprintf(line, sizeof(line), "Party Leader: %s", names[leader]);
		else
			return FALSE;
	}
	else if (!strcmp(name, "players_in_game"))
	{
		char names[8][32];
		int leader, count = h3_match_party(names, 8, &leader);

		count = count > 0 ? count : 1;
		snprintf(line, sizeof(line), "%d Player%s", count, count == 1 ? "" : "s");
	}
	else
		return FALSE;
	wide_from_utf8(out, size, line);
	return line[0] != 0;
}

/* the matchmaking lobby's roster: the party's members (its leader first, as the 360's), else this machine's player */
static long h3o_match_roster(struct h3_net_player *players, long maximum)
{
	char names[8][32];
	int leader, count = h3_match_party(names, 8, &leader), k;
	long made = 0;

	if (maximum < 1)
		return 0;
	if (count <= 0)
	{
		memset(&players[0], 0, sizeof(players[0]));
		local_profile_name(players[0].name, NUMBEROF(players[0].name));
		players[0].local = players[0].host = TRUE;
		players[0].team = (char)NONE;
		return 1;
	}
	for (k = 0; k < count && made < maximum; k++)
	{
		long c;

		memset(&players[made], 0, sizeof(players[made]));
		for (c = 0; c < 15 && names[k][c]; c++)
			players[made].name[c] = (wchar_t)(unsigned char)names[k][c];
		players[made].host = k == leader;
		players[made].team = (char)NONE;
		made++;
	}
	return made;
}

/* (each frame) the searching screen opened as a search begins - here, or from the Guide's PARTY -, closed as it ends */
static void h3o_match_update(short screen)
{
	struct h3_match_view view;
	short was = h3o_match_state;

	if (screen != _h3m_screen_lobby_matchmaking && screen != _h3m_screen_searching && screen != _h3m_screen_playlists)
	{
		h3o_match_state = NONE;
		return;
	}
	/* (the lobby come to: the playlists asked for again) */
	if (was == NONE)
		h3_match_open();
	h3_match_view(&view);
	h3o_match_state = view.state;
	if (screen == _h3m_screen_lobby_matchmaking && h3o_match_searching(view.state) && !h3o_match_searching(was))
		screen_open(_h3m_screen_searching, 0);
	else if (screen == _h3m_screen_searching && !h3o_match_searching(view.state))
	{
		platform_log("h3 menu: matchmaking: the search ended (%s)", view.status);
		screen_close();
	}
}
