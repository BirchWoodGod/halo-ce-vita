/*
SERVER_CONFIG.H

The dedicated server's files as text (server/docs/playlists.md,
gametypes.md, settings.md): playlists, game types and the settings file,
read strictly and written back in one form. Plain C, with no game types and
no files, so the same unit is built into the game and into the tests
(server/tests/control_test.c), which fuzz it.

Game types and settings are TOML: what the parsers take is a small part of
it (top-level keys and [tables] of keys, each value a whole number, true or
false, or a string in quotes, and # comments), and anything else is
refused with the line it is on. A playlist is the server's own form: a
game a line, a map and a game type.
*/

#ifndef SERVER_CONFIG_H
#define SERVER_CONFIG_H

#include <stddef.h>

enum
{
	/* a playlist's or a game type's name, with its end: 1 to 31 of a-z, 0-9,
	_ and -, the first a letter or digit */
	SERVER_CONFIG_NAME_SIZE = 32,
	/* a playlist's entries, at most (dedicated.h's) */
	SERVER_PLAYLIST_ENTRIES = 64,
	/* an entry's map (as a playlist names it) and game type, with their ends */
	SERVER_PLAYLIST_MAP_SIZE = 128,
	SERVER_PLAYLIST_TYPE_SIZE = 32,
	/* the files, at most */
	SERVER_PLAYLIST_TEXT_SIZE = 8192,
	SERVER_GAMETYPE_TEXT_SIZE = 4096,
	SERVER_SETTINGS_TEXT_SIZE = 8192,
	/* a game type's title (its name in the game, 11 characters) with its end */
	SERVER_GAMETYPE_TITLE_SIZE = 12,
	/* a path in the data folder the settings name, with its end */
	SERVER_SETTINGS_PATH_SIZE = 128,
	/* a parser's error, with its end */
	SERVER_CONFIG_ERROR_SIZE = 160,
};

/* whether text is a playlist's or game type's name */
int server_config_name_valid(const char *text);

/* ---------- the built-in game types (game_engine_get_variant_by_name's) */

enum
{
	SERVER_ENGINE_CTF = 1,
	SERVER_ENGINE_SLAYER,
	SERVER_ENGINE_ODDBALL,
	SERVER_ENGINE_KING,
	SERVER_ENGINE_RACE,
	/* Bomb and Grifball (game_engine_bomb.c): played only with clients that
	have Delta Peer's bomb capability; the server drops any other */
	SERVER_ENGINE_BOMB,
};

struct server_builtin
{
	const char *name;
	/* its game engine (game_engine.h's index) */
	int engine;
};

extern const struct server_builtin server_builtins[];

/* an example custom game type: its file's name (no .toml) and text */
extern const char server_gametype_example_name[];
extern const char server_gametype_example_text[];
extern const int server_builtin_count;

/* the built-in game type named so (its index), or -1 */
int server_builtin_find(const char *name);
/* an engine's name ("ctf", "slayer", ...) */
const char *server_engine_name(int engine);

/* ---------- playlists */

struct server_playlist_entry
{
	char map[SERVER_PLAYLIST_MAP_SIZE];
	char game_type[SERVER_PLAYLIST_TYPE_SIZE];
};

struct server_playlist
{
	int count;
	struct server_playlist_entry entries[SERVER_PLAYLIST_ENTRIES];
};

/* a playlist's text (length bytes). Strict, as the server takes a playlist
it is given to save: printable ASCII, tabs and line ends; each line that is
not blank or a # comment is exactly a map's name (command_line.h's) and a
game type's (a built-in's or a game type file's); at most
SERVER_PLAYLIST_ENTRIES. Not strict, as the server has always read a
playlist file: each line's first two words, the rest ignored, the lines
after the most it takes ignored. 1, else 0 and why ("line 3: ...") in
error */
int server_playlist_parse(const char *text, size_t length, int strict, struct server_playlist *playlist, char *error,
	int error_size);

/* a playlist as its file's text, with a heading naming it: its length, or
-1 if it does not fit in size bytes */
int server_playlist_format(const struct server_playlist *playlist, const char *name, char *out, size_t size);

/* ---------- game types */

enum
{
	SERVER_FIELD_INTEGER,
	SERVER_FIELD_BOOLEAN,
	SERVER_FIELD_CHOICE,
	SERVER_FIELD_STRING,
};

/* a game type's settings, in the order a file has them */
enum
{
	/* (the title, a string kept in the game type's title) */
	SERVER_GAMETYPE_NAME,
	/* (a choice of server_builtins, by index) */
	SERVER_GAMETYPE_BASE,
	SERVER_GAMETYPE_SCORE_LIMIT,
	SERVER_GAMETYPE_TIME_LIMIT,
	SERVER_GAMETYPE_TEAMS,

	SERVER_GAMETYPE_LIVES,
	SERVER_GAMETYPE_HEALTH,
	SERVER_GAMETYPE_SHIELDS,
	SERVER_GAMETYPE_RESPAWN_TIME,
	SERVER_GAMETYPE_RESPAWN_GROWTH,
	SERVER_GAMETYPE_SUICIDE_PENALTY,
	SERVER_GAMETYPE_ODD_MAN_OUT,
	SERVER_GAMETYPE_INVISIBLE,

	SERVER_GAMETYPE_WEAPON_SET,
	SERVER_GAMETYPE_STARTING_EQUIPMENT,
	SERVER_GAMETYPE_MAP_WEAPONS,
	SERVER_GAMETYPE_INFINITE_GRENADES,
	SERVER_GAMETYPE_LOADOUT,
	SERVER_GAMETYPE_PRIMARY_WEAPON,
	SERVER_GAMETYPE_SECONDARY_WEAPON,

	SERVER_GAMETYPE_OBJECTIVES,
	SERVER_GAMETYPE_PLAYERS_ON_RADAR,
	SERVER_GAMETYPE_FRIENDS_ON_SCREEN,

	SERVER_GAMETYPE_FRIENDLY_FIRE,
	SERVER_GAMETYPE_FRIENDLY_FIRE_PENALTY,
	SERVER_GAMETYPE_AUTO_BALANCE,

	SERVER_GAMETYPE_VEHICLE_RESPAWN,
	SERVER_GAMETYPE_RED_VEHICLES,
	SERVER_GAMETYPE_BLUE_VEHICLES,
	/* (a side's counts with "custom": warthog, ghost, scorpion, rocket
	warthog, banshee, gun turret, game_engine.h's order) */
	SERVER_GAMETYPE_RED_WARTHOG,
	SERVER_GAMETYPE_RED_GHOST,
	SERVER_GAMETYPE_RED_SCORPION,
	SERVER_GAMETYPE_RED_ROCKET_WARTHOG,
	SERVER_GAMETYPE_RED_BANSHEE,
	SERVER_GAMETYPE_RED_GUN_TURRET,
	SERVER_GAMETYPE_BLUE_WARTHOG,
	SERVER_GAMETYPE_BLUE_GHOST,
	SERVER_GAMETYPE_BLUE_SCORPION,
	SERVER_GAMETYPE_BLUE_ROCKET_WARTHOG,
	SERVER_GAMETYPE_BLUE_BANSHEE,
	SERVER_GAMETYPE_BLUE_GUN_TURRET,

	SERVER_GAMETYPE_CTF_ASSAULT,
	SERVER_GAMETYPE_CTF_SINGLE_FLAG_TIME,
	SERVER_GAMETYPE_CTF_FLAG_MUST_RESET,
	SERVER_GAMETYPE_CTF_FLAG_AT_HOME_TO_SCORE,
	SERVER_GAMETYPE_CTF_RESET_ON_CAPTURE,

	SERVER_GAMETYPE_SLAYER_DEATH_BONUS,
	SERVER_GAMETYPE_SLAYER_KILL_PENALTY,
	SERVER_GAMETYPE_SLAYER_KILL_IN_ORDER,

	SERVER_GAMETYPE_KING_MOVING_HILL,

	SERVER_GAMETYPE_ODDBALL_RANDOM_START,
	SERVER_GAMETYPE_ODDBALL_SPAWN_DELAY,
	SERVER_GAMETYPE_ODDBALL_SPEED_WITH_BALL,
	SERVER_GAMETYPE_ODDBALL_TRAIT_WITH_BALL,
	SERVER_GAMETYPE_ODDBALL_TRAIT_WITHOUT_BALL,
	SERVER_GAMETYPE_ODDBALL_BALL_TYPE,
	SERVER_GAMETYPE_ODDBALL_BALLS,

	SERVER_GAMETYPE_RACE_TYPE,
	SERVER_GAMETYPE_RACE_TEAM_SCORING,

	SERVER_GAMETYPE_BOMB_ARM_TIME,
	SERVER_GAMETYPE_BOMB_RESET_TIME,
	SERVER_GAMETYPE_BOMB_ROUND_TIME,
	SERVER_GAMETYPE_BOMB_NEW_ROUND_ON_SCORE,
	SERVER_GAMETYPE_BOMB_MELEE_ONLY,
	SERVER_GAMETYPE_BOMB_TRAITS,

	/* the game modes layer's (docs/modes.md): the mode (Slayer's only) and
	Hardcore (any engine but Bomb); their values are the gametype's further
	options' bytes (server_gametype_mode_options) */
	SERVER_GAMETYPE_MODE,
	SERVER_GAMETYPE_HARDCORE,
	/* OpenCE's enemy vehicle entry (the gametype's universal flag bit 7;
	source/networking/opence_wire.h): an empty seat of a vehicle an
	opponent rides in may be taken. A gametype with it on is what turns the
	server's hosting of the rule on (docs/opence-compat.md) */
	SERVER_GAMETYPE_ENEMY_VEHICLE_ENTRY,
	/* Headhunter (King's): the mode byte 4 of the further options, as
	OpenCE has it (docs/modes.md) */
	SERVER_GAMETYPE_HEADHUNTER,
	/* the grenades of each kind every player spawns with: "default" (the
	game's own count) or "0" to "4"; their values are the further options'
	bytes, the count plus one (server_gametype_mode_options) */
	SERVER_GAMETYPE_FRAG_GRENADES,
	SERVER_GAMETYPE_PLASMA_GRENADES,
	/* Gun Game's own (docs/modes.md): the further options' weapon order
	and melee demotion bytes (server_gametype_mode_options) */
	SERVER_GAMETYPE_GUN_GAME_WEAPON_ORDER,
	SERVER_GAMETYPE_GUN_GAME_MELEE_DEMOTES,
	/* Infection's own (docs/modes.md): the further options' bytes 2 to 7,
	in their order */
	SERVER_GAMETYPE_INFECTION_FIRST_ZOMBIES,
	SERVER_GAMETYPE_INFECTION_ZOMBIE_SPEED,
	SERVER_GAMETYPE_INFECTION_SKULL_DAMAGE,
	SERVER_GAMETYPE_INFECTION_ZOMBIE_RESPAWN,
	SERVER_GAMETYPE_INFECTION_COUNTDOWN,
	SERVER_GAMETYPE_INFECTION_ZOMBIE_SHIELDS,

	SERVER_GAMETYPE_FIELDS,
	/* a side's vehicles, "pc": every one the map places, as Halo PC places
	them (game_engine.h's VARIANT_VEHICLE_SET_PC); "custom": their counts */
	SERVER_VEHICLES_PC = 0xFE,
	SERVER_VEHICLES_CUSTOM = 0xFF,
	/* a vehicle's count on a side, at most (game_engine.h's) */
	SERVER_VEHICLES_MAXIMUM = 4,
	/* a score limit, at most: any the game's variant holds, but the game's
	advertisement carries it as a 16-bit number, and its lobby shows it in
	a box of a few digits */
	SERVER_SCORE_LIMIT_MAXIMUM = 9999,
};

struct server_choice
{
	const char *name;
	int value;
};

struct server_gametype_field
{
	/* "score_limit", "players.lives": its table, a dot, its key */
	const char *key;
	int kind;
	int minimum;
	int maximum;
	const struct server_choice *choices;
	int choice_count;
	/* a game engine's only (SERVER_ENGINE_*), else 0 */
	int engine;
	/* for the web page: what it is, and its unit */
	const char *label;
	const char *unit;
};

extern const struct server_gametype_field server_gametype_fields[SERVER_GAMETYPE_FIELDS];

struct server_gametype
{
	char title[SERVER_GAMETYPE_TITLE_SIZE];
	int values[SERVER_GAMETYPE_FIELDS];
	/* the settings the file gives (the others are its base's) */
	unsigned char set[SERVER_GAMETYPE_FIELDS];
};

/* a game type file's text (length bytes, at most SERVER_GAMETYPE_TEXT_SIZE):
every key one of server_gametype_fields, once, with a value of its kind
in its range, a game engine's settings only for that engine's base, base
given. 1, else 0 and why ("line 4: ...") in error */
int server_gametype_parse(const char *text, size_t length, struct server_gametype *gametype, char *error,
	int error_size);

/* a game type as its file's text: the settings it gives, base first: its
length, or -1 if it does not fit */
int server_gametype_format(const struct server_gametype *gametype, const char *name, char *out, size_t size);

/* a setting's value as a file has it (a choice's name, true, a number) into
text; and a value given as text (as a command gives one) for a setting:
1, else 0 and why */
void server_gametype_value_text(int field, int value, char *text, size_t size);
int server_gametype_value_parse(int field, const char *text, int *value, char *error, int error_size);

/* the setting a key is ("players.lives"), or -1 */
int server_gametype_field_find(const char *key);

/* a Halo PC, Custom Edition or Mac game type file's bytes (its blam.lst,
size bytes) as a game type: its name (as much as fits), the base its game
and teams make, and every setting it has. 1, with what was cut or
brought in range in notes ("; " between them, empty if nothing was), else
0 and why in error. The file is only read */
int server_gametype_from_blam(const unsigned char *bytes, size_t size, struct server_gametype *gametype, char *notes,
	int notes_size, char *error, int error_size);

/* ---------- the settings file */

enum
{
	SERVER_SETTING_NAME,
	SERVER_SETTING_MAXIMUM_PLAYERS,
	SERVER_SETTING_MINIMUM_PLAYERS,
	SERVER_SETTING_IDLE_LIMIT,
	SERVER_SETTING_PUBLIC,
	SERVER_SETTING_NAME_FILTER,
	/* the playlist sv_playlist_use chose, and HALO_DEDICATED's value then
	(once it is another, HALO_DEDICATED's is played) */
	SERVER_SETTING_PLAYLIST,
	SERVER_SETTING_PLAYLIST_ENVIRONMENT,
	/* text chat (docs/delta/peer.md, Chat): 0 off, 1 team lines alone, 2 on; and
	whether lines with blocked words are passed on */
	SERVER_SETTING_CHAT,
	SERVER_SETTING_CHAT_FILTER,
	/* a server message each Chupathingy player is sent as they join (empty:
	none), the carnage report's seconds, whether the next game starts without
	waiting in the lobby, and the seconds a player's chat pauses once they
	say too much too fast */
	SERVER_SETTING_WELCOME,
	SERVER_SETTING_POSTGAME_SECONDS,
	SERVER_SETTING_SKIP_LOBBY,
	SERVER_SETTING_CHAT_COOLDOWN,
	/* each pause twice the last for a player who keeps on, from the
	cooldown again after a quiet stretch (delta_chat_strikes.h) */
	SERVER_SETTING_CHAT_COOLDOWN_GROWS,
	/* changing teams during a game (port/linux/game/team_change.h): 0 off, 1
	balanced, 2 allow; and the most one team may have over the other after
	a change, while balanced */
	SERVER_SETTING_TEAM_CHANGE,
	SERVER_SETTING_TEAM_CHANGE_MARGIN,
	/* the playlist's order shuffled each time it starts over */
	SERVER_SETTING_PLAYLIST_SHUFFLE,
	/* whether OpenCE players chat too (their own text chat, bridged), while
	the chat is on */
	SERVER_SETTING_CHAT_LEGACY,
	/* GameSpy-style status queries and master heartbeats (server/platform/
	gamespy_listing.h), and the UDP port they use */
	SERVER_SETTING_GAMESPY_LISTING,
	SERVER_SETTING_GAMESPY_PORT,
	/* Halo Custom Edition 1.0.10's join wire answered on that port
	(port/linux/host/ce_transport.h) */
	SERVER_SETTING_CE_JOINS,
	/* the host's rules for its players' extras (port/linux/game/host_rules.h):
	whether players may show names above heads, and watch a follow camera
	while they wait to respawn */
	SERVER_SETTING_ALLOW_PLAYER_NAMES,
	SERVER_SETTING_ALLOW_FOLLOW_CAMERA,
	/* the most machines of one internet address a game takes (port/linux/
	game/network_distributed.c's limit) */
	SERVER_SETTING_MAX_MACHINES_PER_ADDRESS,
	/* a player kicked after this many betrayals in a game (warned one short
	of it), and after this many minutes without input in a game in
	progress (server_conduct.h); 0 off */
	SERVER_SETTING_BETRAYAL_KICK,
	SERVER_SETTING_AFK_KICK_MINUTES,
	/* the line each Custom Edition player gets in their chat as they join
	(port/common/server/host/server_ce.c; empty: none) */
	SERVER_SETTING_CE_WELCOME,
	/* a party's players kept on one team where the teams stay even
	(port/linux/game/party_teams.h; Delta Peer's party teams) */
	SERVER_SETTING_KEEP_PARTIES_TOGETHER,
	/* a player who joins a game in progress waits for the next game
	(port/linux/game/late_join.h) */
	SERVER_SETTING_LATE_JOIN_HOLD,
	/* the bans that name a Delta account or device sent to the site's shared
	ban lists while linked (server_bans.h) */
	SERVER_SETTING_BAN_SHARE,
	/* voice chat (port/linux/game/voice_game.h): relayed at all, its
	channels (team, proximity, everyone, party), everyone heard in the
	lobby, how near is near (world units) and its quality (kbps). The server
	relays voice without decoding it */
	SERVER_SETTING_VOICE,
	SERVER_SETTING_VOICE_TEAM,
	SERVER_SETTING_VOICE_PROXIMITY,
	SERVER_SETTING_VOICE_EVERYONE,
	SERVER_SETTING_VOICE_PARTY,
	SERVER_SETTING_VOICE_LOBBY,
	SERVER_SETTING_VOICE_RANGE,
	SERVER_SETTING_VOICE_KBPS,
	/* the line each OpenCE player (no Delta session) gets once a join, that
	this is a Chupathingy server (port/linux/game/opence_welcome.h): on or
	off (off unless set), and its text (the built-in one unless set) */
	SERVER_SETTING_OPENCE_WELCOME,
	SERVER_SETTING_OPENCE_WELCOME_TEXT,
	/* a shot fired while turned in mid-air goes where the player aims (the
	180 glitch fixed; port/linux/game/host_rules.h): off unless set */
	SERVER_SETTING_AIR_TURN_AIM,
	/* OpenSauce's multiplayer maps hosted online, in games of Chupathingy
	players with the server's file alone (port/linux/include/
	opensauce_maps.h): off unless set */
	SERVER_SETTING_OPENSAUCE_MAPS,
	/* OpenCE's enemy vehicle entry on this server (source/networking/
	opence_wire.h): its value, and whether it takes the place of the
	gametype's from the next map; both off unless set */
	SERVER_SETTING_ENEMY_VEHICLE_ENTRY,
	SERVER_SETTING_ENEMY_VEHICLE_ENTRY_OVERRIDE_GAMETYPE,
	/* the welcome reaches every player, Custom Edition's and OpenCE's too,
	ce_welcome and opence_welcome_text in its place for theirs when set
	(port/linux/game/chat.h): off unless set */
	SERVER_SETTING_WELCOME_EVERYONE,
	/* the chat repeats the announcer's multi-kills and sprees
	(port/linux/game/chat.h): off unless set, as retail had none */
	SERVER_SETTING_CHAT_ANNOUNCER,
	/* players may draw the Enhanced shield look (display.shield_look; OpenCE's
	message 113 tells their clients, network_distributed.c): off unless set,
	the Classic look for everyone as on the Xbox */
	SERVER_SETTING_ALLOW_SHIELD_LOOK,
	/* players may have the kill feed (display.kill_feed; OpenCE's message
	114 tells their clients, network_distributed.c): on unless set off */
	SERVER_SETTING_KILL_FEED,
	/* each join kept in join_history.txt, with the machine's hardware id
	and address (server_joins.h): off unless set; and how many days a line
	is kept */
	SERVER_SETTING_JOIN_HISTORY,
	SERVER_SETTING_JOIN_HISTORY_DAYS,
	/* the combat log (server_combat.h, server/docs/combat.md): written at
	all (on unless set off), and the days its files are kept */
	SERVER_SETTING_COMBAT_LOG,
	SERVER_SETTING_COMBAT_LOG_DAYS,
	/* its suspicion flags: looked for at all, each rule's threshold (0 off)
	and action (0 none, 1 kick, 2 ban), and a ban's minutes (0: for ever) */
	SERVER_SETTING_COMBAT_FLAGS,
	SERVER_SETTING_FLAG_FIRE_RATE,
	SERVER_SETTING_FLAG_DAMAGE,
	SERVER_SETTING_FLAG_NO_SHOTS,
	SERVER_SETTING_FLAG_DISTANCE,
	SERVER_SETTING_FLAG_FAST_KILLS,
	SERVER_SETTING_FLAG_FAST_KILLS_COUNT,
	SERVER_SETTING_FLAG_FAST_KILLS_MINUTES,
	SERVER_SETTING_FLAG_AIM_SNAP,
	SERVER_SETTING_FLAG_FIRE_RATE_ACTION,
	SERVER_SETTING_FLAG_DAMAGE_ACTION,
	SERVER_SETTING_FLAG_NO_SHOTS_ACTION,
	SERVER_SETTING_FLAG_DISTANCE_ACTION,
	SERVER_SETTING_FLAG_FAST_KILLS_ACTION,
	SERVER_SETTING_FLAG_AIM_SNAP_ACTION,
	SERVER_SETTING_FLAG_HEADSHOT_SHARE,
	SERVER_SETTING_FLAG_HEADSHOT_SHARE_HITS,
	SERVER_SETTING_FLAG_REFUSED_SHARE,
	SERVER_SETTING_FLAG_NO_SIGHT,
	SERVER_SETTING_FLAG_KILLS_PER_MINUTE,
	SERVER_SETTING_FLAG_HEADSHOT_SHARE_ACTION,
	SERVER_SETTING_FLAG_REFUSED_SHARE_ACTION,
	SERVER_SETTING_FLAG_NO_SIGHT_ACTION,
	SERVER_SETTING_FLAG_KILLS_PER_MINUTE_ACTION,
	SERVER_SETTING_FLAG_BAN_MINUTES,
	/* the host's stricter checks of its clients' hit reports
	(network_damage_checks.h): each off unless set; the rate margin and
	burst Halo's own unless set */
	SERVER_SETTING_HIT_REGION_CHECK,
	SERVER_SETTING_HIT_SHOT_CHECK,
	SERVER_SETTING_HIT_REPORT_RATE_PERCENT,
	SERVER_SETTING_HIT_REPORT_BURST_MS,
	SERVER_SETTING_HIT_AIM_CONE,
	SERVER_SETTING_HIT_EXPLOSION_CHECK,
	SERVER_SETTING_HIT_MELEE_CHECK,
	/* hits on teammates in a game that kick a player (server_conduct.h):
	off unless set */
	SERVER_SETTING_TEAM_DAMAGE_KICK,
	/* names that are the server's refused at join (server_commands.c's
	reserved names): on unless set off */
	SERVER_SETTING_RESERVED_NAMES,
	/* a machine with no Delta session (an OpenCE game) told how to get
	Delta, then dropped (server_delta_only.h): off unless set */
	SERVER_SETTING_DELTA_ONLY,
	/* the chat votes (server_votes.h): !kick, !shuffle and !endgame each
	off unless set; how long a vote lasts, the share that passes it, the
	fewest players, the seconds before a player starts another, and the
	minutes a player voted out is kept out */
	SERVER_SETTING_VOTE_KICK,
	SERVER_SETTING_VOTE_SHUFFLE,
	SERVER_SETTING_VOTE_END_GAME,
	SERVER_SETTING_VOTE_SECONDS,
	SERVER_SETTING_VOTE_PERCENT,
	SERVER_SETTING_VOTE_MINIMUM_PLAYERS,
	SERVER_SETTING_VOTE_COOLDOWN,
	SERVER_SETTING_VOTE_KICK_BAN_MINUTES,
	/* the vote on the next game, as the carnage report shows
	(server_votes.h): off unless set; its choices, seconds and revotes */
	SERVER_SETTING_MAP_VOTE,
	SERVER_SETTING_MAP_VOTE_CHOICES,
	SERVER_SETTING_MAP_VOTE_SECONDS,
	SERVER_SETTING_MAP_VOTE_REVOTES,
	SERVER_SETTINGS,
	/* a game's players, at most (halo_port_limits.h's) */
	SERVER_SETTINGS_MAXIMUM_PLAYERS = 128,
	SERVER_SETTINGS_MAXIMUM_IDLE_LIMIT = 1440,
	SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS = 300,
	SERVER_SETTINGS_MAXIMUM_CHAT_COOLDOWN = 600,
	SERVER_SETTINGS_MAXIMUM_TEAM_CHANGE_MARGIN = 16,
	SERVER_SETTINGS_MAXIMUM_MACHINES_PER_ADDRESS = 16,
	SERVER_SETTINGS_DEFAULT_MACHINES_PER_ADDRESS = 8,
	/* (conduct_rules.h's CONDUCT_MAXIMUM_BETRAYALS, CONDUCT_MAXIMUM_AFK_MINUTES) */
	SERVER_SETTINGS_MAXIMUM_BETRAYAL_KICK = 100,
	SERVER_SETTINGS_MAXIMUM_AFK_KICK_MINUTES = 120,
	/* (conduct_rules.h's CONDUCT_MAXIMUM_TEAM_HITS) */
	SERVER_SETTINGS_MAXIMUM_TEAM_DAMAGE_KICK = 1000,
	/* a welcome's characters, at most (a reason's: command_line.h) */
	SERVER_SETTINGS_WELCOME_SIZE = 128,
	/* a Custom Edition welcome's characters, at most (its chat line's) */
	SERVER_SETTINGS_CE_WELCOME_SIZE = 256,
	/* an OpenCE welcome's characters, at most, and their end (one line of
	OpenCE's chat: opence_welcome.h's OPENCE_WELCOME_TEXT_SIZE) */
	SERVER_SETTINGS_OPENCE_WELCOME_SIZE = 64,
};

struct server_setting
{
	const char *key;
	int kind;
	int minimum;
	int maximum;
	/* the environment variable that wins over it, if any */
	const char *environment;
	const char *label;
};

extern const struct server_setting server_settings_table[SERVER_SETTINGS];

struct server_settings
{
	unsigned char set[SERVER_SETTINGS];
	int values[SERVER_SETTINGS];
	char name[16];
	char playlist[SERVER_SETTINGS_PATH_SIZE];
	char playlist_environment[SERVER_SETTINGS_PATH_SIZE];
	char welcome[SERVER_SETTINGS_WELCOME_SIZE];
	char ce_welcome[SERVER_SETTINGS_CE_WELCOME_SIZE];
	char opence_welcome_text[SERVER_SETTINGS_OPENCE_WELCOME_SIZE];
};

/* whether text is a path a setting may name: a file in the data folder,
"playlists/x.txt" (printable ASCII but quotes and backslashes, no part
"..", not absolute) */
int server_settings_path_valid(const char *text);

/* the settings file's text: 1, else 0 and why */
int server_settings_parse(const char *text, size_t length, struct server_settings *settings, char *error,
	int error_size);
/* the settings as its file's text: its length, or -1 */
int server_settings_format(const struct server_settings *settings, char *out, size_t size);
/* the setting a key is, or -1 */
int server_settings_find(const char *key);
/* a value given as text for a setting (a command's): 1, else 0 and why */
int server_settings_value_parse(int setting, const char *text, struct server_settings *settings, char *error,
	int error_size);

#endif
