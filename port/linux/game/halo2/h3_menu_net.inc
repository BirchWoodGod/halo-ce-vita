/*
H3_MENU_NET.INC (included by h3_menu.c)

The custom games lobby's network and options, as Halo 3's (Xenia, the retail disc, 12-09):

- SELECT NETWORK MODE: XBOX LIVE (not offered), SYSTEM LINK - its second column HOST GAME ("Host a game on System Link.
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
	/* (its files when not this copy's: the line saying so; or, with those files here too under their own pick, that
	pick and its line - browser.h's browser_files_differ, browser_files_switch) */
	char files_differ[96];
	char files_pick[16];
	char files_switch[48];
};

static struct
{
	boolean set;
	/* the lobby's network as chosen (its NETWORK row): H3_NET_LOCAL or H3_NET_SYSTEM_LINK */
	short network;
	/* SELECT NETWORK MODE's and SELECT GAME TYPE's second column: its focused row, NONE while the first is */
	short sub;
	long score[H3O_GAMES];
	boolean teams[H3O_GAMES];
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
	char live_note[96];
	short live_note_row;    /* (the row it is said on; NONE: every row's) */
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
	case 0: return h3o.teams[0] ? "team_slayer" : "slayer";
	case 1: return "ctf";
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

/* (the host's lobby: its game set again as it is chosen) */
static void h3o_sync(void)
{
	struct h3_net_game game;

	if (!h3_net_is_host())
		return;
	h3o_game(&game);
	h3_net_set_game(&game);
}

/* (the Forge lobby's: the bots alone - Forge's game is free for all, played to no score) */
static void h3o_rows_make(boolean forge)
{
	short game = (short)(h3m.game >= 0 && h3m.game < H3O_GAMES ? h3m.game : 0);

	h3o.row_count = 0;
	h3o.forge = forge;
	if (forge || h3o.page == _h3o_page_bots)
	{
		h3o.rows[h3o.row_count++] = _h3o_bots;
		h3o.rows[h3o.row_count++] = _h3o_bot_skill;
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
	}
	platform_log("h3 menu: options: %s, score to win %ld, %s, time limit %d", h3o_variant(game), h3o.score[game],
		h3o_team_game(game) ? "teams" : "free for all", (int)h3o.time_limit);
	h3o_sync();
}

/* SYSTEM LINK GAMES' rows: the games heard, again each frame */
static void h3o_online_fill(void);

static void h3o_browser_fill(void)
{
	if (h3o.live_list)
		h3o_online_fill();
	else
		h3o.listed_count = h3_net_games(h3o.listed, (long)NUMBEROF(h3o.listed));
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
		online->bots = (short)(games[k].bots > 0 && games[k].bots <= games[k].players ? games[k].bots : 0);
		row->players = (short)(games[k].players - online->bots);
		/* (Halo 3's games hold 16 players: this engine advertises its own most) */
		row->maximum = (short)(games[k].maximum_players > 16 ? 16 : games[k].maximum_players);
		online->closed = games[k].joins_locked || games[k].locked;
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

/* XBOX LIVE's A on a row: its game joined by its invite, as the basic front end's ONLINE GAMES joins one (the same
refusals, the same lines); the custom games lobby opens once the join has begun (h3_net_outside_join_take) */
static boolean h3o_online_join(short row)
{
#if defined(HALO_GAME_BROWSER)
	struct h3o_online const *online = row >= 0 && row < h3o.listed_count ? &h3o.online[row] : NULL;
	boolean halo2_mode_join_invite(char const *link, int open);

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
	/* (on the other set of Halo 3's files, which this copy has too: started again in that set's pick, which joins it) */
	if (online->files_pick[0])
	{
		platform_log("h3 menu: xbox live: joining the listed game \"%s\" with the %s pick", h3o.listed[row].leader, online->files_pick);
		snprintf(h3o.live_note, sizeof(h3o.live_note), "%s", online->files_switch);
		if (halo2_mode_switch_to_files(online->files_pick, online->invite, 0))
			return TRUE;
		snprintf(h3o.live_note, sizeof(h3o.live_note), "That game could not be joined.");
		return FALSE;
	}
	platform_log("h3 menu: xbox live: joining the listed game \"%s\"", h3o.listed[row].leader);
	if (!halo2_mode_join_invite(online->invite, 0))
	{
		snprintf(h3o.live_note, sizeof(h3o.live_note), "That game could not be joined.");
		return FALSE;
	}
	snprintf(h3o.live_note, sizeof(h3o.live_note), "Joining the game...");
	h3o.live_join_asked = system_milliseconds() | 1;
	return TRUE;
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
	return h3m.depth >= 2 && h3m.stack[h3m.depth - 2] == _h3m_screen_lobby;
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
		char const *line = h3o.live_note[0] && (h3o.live_note_row == NONE || h3o.live_note_row == focus) ? h3o.live_note : online->closed ? "That game takes no new players now." :
			online->files_differ[0] ? online->files_differ : online->files_switch;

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
and team ones of Slayer, Oddball, King of the Hill (CRAZY KING, TEAM KING), Multi Flag, Assault */
static boolean h3o_variant_offered(short type, short variant)
{
	if (type < 0 || type >= (short)NUMBEROF(h3m_types) || h3m_types[type].game < 0)
		return FALSE;
	switch (h3m_types[type].game)
	{
	case 0: case 2: case 3: return variant == 0 || variant == 1;
	case 1: case 4: case 5: case 6: case 7: case 8: return variant == 0;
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
