/*
SERVER_CONFIG.C

The dedicated server's files as text (server_config.h). Everything here is
read as a stranger's: a file in the data folder someone wrote by hand, or
text the control API was sent.
*/

#include "server_config.h"
#include "command_line.h"
#include "../game/game_assets.h"

#include <stdio.h>
#include <string.h>

/* ---------- the built-in game types */

const struct server_builtin server_builtins[] =
{
	{ "slayer", SERVER_ENGINE_SLAYER },
	{ "team_slayer", SERVER_ENGINE_SLAYER },
	{ "elimination", SERVER_ENGINE_SLAYER },
	{ "ctf", SERVER_ENGINE_CTF },
	{ "ironctf", SERVER_ENGINE_CTF },
	{ "king", SERVER_ENGINE_KING },
	{ "team_king", SERVER_ENGINE_KING },
	{ "oddball", SERVER_ENGINE_ODDBALL },
	{ "team_oddball", SERVER_ENGINE_ODDBALL },
	{ "stalker", SERVER_ENGINE_ODDBALL },
	{ "accumulation", SERVER_ENGINE_ODDBALL },
	{ "race", SERVER_ENGINE_RACE },
	{ "team_race", SERVER_ENGINE_RACE },
	{ "rally", SERVER_ENGINE_RACE },
	{ "bomb", SERVER_ENGINE_BOMB },
	{ "grifball", SERVER_ENGINE_BOMB },
	{ "grifball_open_pitch", SERVER_ENGINE_BOMB },
	/* (the game modes layer's: docs/modes.md) */
	{ "swat", SERVER_ENGINE_SLAYER },
	{ "hardcore", SERVER_ENGINE_SLAYER },
	{ "hc_ctf", SERVER_ENGINE_CTF },
	{ "hc_oddball", SERVER_ENGINE_ODDBALL },
	{ "hc_king", SERVER_ENGINE_KING },
	{ "headhunter", SERVER_ENGINE_KING },
	{ "team_headhunter", SERVER_ENGINE_KING },
#ifdef HALO_HALO2
	/* (Halo 2 mode: its Territories, a King variant, Juggernaut and Assault) */
	{ "territories", SERVER_ENGINE_KING },
	{ "ffa_territories", SERVER_ENGINE_KING },
	{ "juggernaut", SERVER_ENGINE_ODDBALL },
	/* (its Assault, a CTF variant: h2_assault.c) */
	{ "assault", SERVER_ENGINE_CTF },
	{ "single_bomb", SERVER_ENGINE_CTF },
	{ "neutral_bomb", SERVER_ENGINE_CTF },
	/* (Halo 3 mode: its Infection and VIP, Team Slayer variants: h3_gametypes.c) */
	{ "infection", SERVER_ENGINE_SLAYER },
	{ "vip", SERVER_ENGINE_SLAYER },
#endif
};

const int server_builtin_count = (int)(sizeof(server_builtins) / sizeof(server_builtins[0]));

/* ---------- the game type settings' choices */

#define CHOICES(array) array, (int)(sizeof(array) / sizeof(array[0]))
#define NO_CHOICES NULL, 0

static const struct server_choice base_choices[] =
{
	{ "slayer", 0 }, { "team_slayer", 1 }, { "elimination", 2 }, { "ctf", 3 }, { "ironctf", 4 }, { "king", 5 },
	{ "team_king", 6 }, { "oddball", 7 }, { "team_oddball", 8 }, { "stalker", 9 }, { "accumulation", 10 },
	{ "race", 11 }, { "team_race", 12 }, { "rally", 13 }, { "bomb", 14 }, { "grifball", 15 },
	{ "grifball_open_pitch", 16 }, { "swat", 17 }, { "hardcore", 18 }, { "hc_ctf", 19 }, { "hc_oddball", 20 },
	{ "hc_king", 21 }, { "headhunter", 22 }, { "team_headhunter", 23 },
#ifdef HALO_HALO2
	{ "territories", 24 }, { "ffa_territories", 25 }, { "juggernaut", 26 },
	{ "assault", 27 }, { "single_bomb", 28 }, { "neutral_bomb", 29 },
	{ "infection", 30 }, { "vip", 31 },
#endif
};

/* (the game modes layer's modes: network_rules.h's mode byte; those this
build plays, docs/modes.md) */
static const struct server_choice mode_choices[] = { { "none", 0 }, { "swat", 1 } };

/* (game_engine.c's game_engine_weapons) */
static const struct server_choice weapon_set_choices[] =
{
	{ "normal", 0 }, { "pistols", 1 }, { "assault_rifles", 2 }, { "plasma", 3 }, { "sniping", 4 },
	{ "no_sniping", 5 }, { "rocket_launchers", 6 }, { "shotguns", 7 }, { "short_range", 8 }, { "human", 9 },
	{ "no_grenades", 10 }, { "covenant", 11 }, { "classic", 12 }, { "heavy", 13 },
};

/* (the further options' starting grenades: the game's own count, else the
count plus one; game_engine.h's _starting_grenades_game) */
static const struct server_choice starting_grenades_choices[] =
{
	{ "default", 0 }, { "0", 1 }, { "1", 2 }, { "2", 3 }, { "3", 4 }, { "4", 5 },
};

static const struct server_choice starting_equipment_choices[] = { { "map", 0 }, { "generic", 1 } };

/* (game_engine.h's loadouts and their weapons) */
static const struct server_choice loadout_choices[] = { { "weapon_set", 0 }, { "custom", 1 } };

static const struct server_choice weapon_choices[] =
{
	{ "none", 0 }, { "random", 1 }, { "assault_rifle", 2 }, { "pistol", 3 }, { "shotgun", 4 },
	{ "sniper_rifle", 5 }, { "rocket_launcher", 6 }, { "plasma_pistol", 7 }, { "plasma_rifle", 8 },
	{ "needler", 9 },
};

/* (game_engine.c's goal_radar; nav_points_in_view, Headhunter's, shows
none on a build without it) */
static const struct server_choice objectives_choices[] =
{
	{ "motion_tracker", 0 }, { "nav_points", 1 }, { "none", 2 }, { "nav_points_in_view", 3 },
};

static const struct server_choice radar_choices[] = { { "all", 0 }, { "friends", 1 }, { "none", 2 } };

static const struct server_choice friendly_fire_choices[] =
{
	{ "on", 0 }, { "off", 1 }, { "shields_only", 2 }, { "explosives_only", 3 },
};

/* (the vehicle sets: game_engine.c's, then a vehicle alone each, as the
gametype editor's presets; pc: every one the map places, as Halo PC places
them; custom: the counts) */
static const struct server_choice vehicle_choices[] =
{
	{ "default", 0 }, { "none", 1 }, { "warthog", 2 }, { "ghost", 3 }, { "scorpion", 4 },
	{ "rocket_warthog", 5 }, { "banshee", 6 }, { "gun_turret", 7 }, { "pc", SERVER_VEHICLES_PC },
	{ "custom", SERVER_VEHICLES_CUSTOM },
};

/* (game_engine_oddball.c's) */
static const struct server_choice speed_choices[] = { { "slow", 0 }, { "normal", 1 }, { "fast", 2 } };

static const struct server_choice trait_choices[] =
{
	{ "none", 0 }, { "invisible", 1 }, { "extra_damage", 2 }, { "damage_resistant", 3 },
};

static const struct server_choice ball_type_choices[] =
{
	{ "normal", 0 }, { "reverse_tag", 1 }, { "juggernaut", 2 },
};

/* (game_engine_race.c's) */
static const struct server_choice race_type_choices[] = { { "normal", 0 }, { "any_order", 1 }, { "rally", 2 } };

static const struct server_choice team_scoring_choices[] = { { "minimum", 0 }, { "maximum", 1 }, { "sum", 2 } };

/* (game_engine.h's Bomb traits presets: the player traits a game starts
with) */
static const struct server_choice bomb_traits_choices[] = { { "none", 0 }, { "grifball", 1 }, { "open_pitch", 2 } };

#define SECONDS(maximum) SERVER_FIELD_INTEGER, 0, (maximum), NO_CHOICES
#define BOOLEAN SERVER_FIELD_BOOLEAN, 0, 1, NO_CHOICES
#define CHOICE(array) SERVER_FIELD_CHOICE, 0, 0, CHOICES(array)
#define VEHICLE_COUNT SERVER_FIELD_INTEGER, 0, SERVER_VEHICLES_MAXIMUM, NO_CHOICES

const struct server_gametype_field server_gametype_fields[SERVER_GAMETYPE_FIELDS] =
{
	{ "name", SERVER_FIELD_STRING, 0, SERVER_GAMETYPE_TITLE_SIZE - 1, NO_CHOICES, 0, "Name in the game", "11 characters" },
	{ "base", CHOICE(base_choices), 0, "Built-in game type it starts from", NULL },
	{ "score_limit", SERVER_FIELD_INTEGER, 1, SERVER_SCORE_LIMIT_MAXIMUM, NO_CHOICES, 0, "Score limit",
		"kills, captures, laps; minutes for Oddball and King" },
	{ "time_limit", SERVER_FIELD_INTEGER, 0, 1440, NO_CHOICES, 0, "Time limit", "minutes; 0: none" },
	{ "teams", BOOLEAN, 0, "Teams", NULL },

	{ "players.lives", SERVER_FIELD_INTEGER, 0, 99, NO_CHOICES, 0, "Lives", "0: unlimited" },
	{ "players.health", SERVER_FIELD_INTEGER, 25, 400, NO_CHOICES, 0, "Health", "percent" },
	{ "players.shields", BOOLEAN, 0, "Shields", NULL },
	{ "players.respawn_time", SECONDS(300), 0, "Respawn time", "seconds" },
	{ "players.respawn_growth", SECONDS(300), 0, "Respawn time growth", "seconds" },
	{ "players.suicide_penalty", SECONDS(300), 0, "Suicide penalty", "seconds" },
	{ "players.odd_man_out", BOOLEAN, 0, "Odd man out", NULL },
	{ "players.invisible", BOOLEAN, 0, "Invisible players", NULL },

	{ "items.weapon_set", CHOICE(weapon_set_choices), 0, "Weapon set", NULL },
	{ "items.starting_equipment", CHOICE(starting_equipment_choices), 0, "Starting equipment", NULL },
	{ "items.map_weapons", BOOLEAN, 0, "Weapons on the map", NULL },
	{ "items.infinite_grenades", BOOLEAN, 0, "Infinite grenades", NULL },
	{ "items.loadout", CHOICE(loadout_choices), 0, "Starting weapons", "the weapon set's, or custom" },
	{ "items.primary_weapon", CHOICE(weapon_choices), 0, "Primary weapon", "custom starting weapons" },
	{ "items.secondary_weapon", CHOICE(weapon_choices), 0, "Secondary weapon", "custom starting weapons" },

	{ "indicators.objectives", CHOICE(objectives_choices), 0, "Objectives indicator", NULL },
	{ "indicators.players_on_radar", CHOICE(radar_choices), 0, "Players on the motion tracker", NULL },
	{ "indicators.friends_on_screen", BOOLEAN, 0, "Friends on screen", NULL },

	{ "team_play.friendly_fire", CHOICE(friendly_fire_choices), 0, "Friendly fire", NULL },
	{ "team_play.friendly_fire_penalty", SECONDS(300), 0, "Friendly fire penalty", "seconds" },
	{ "team_play.auto_balance", BOOLEAN, 0, "Auto team balance", NULL },

	{ "vehicles.respawn_time", SECONDS(3600), 0, "Vehicle respawn", "seconds; 0: never" },
	{ "vehicles.red", CHOICE(vehicle_choices), 0, "Red's vehicles", "free for all: everyone's" },
	{ "vehicles.blue", CHOICE(vehicle_choices), 0, "Blue's vehicles", NULL },
	{ "vehicles.red_warthog", VEHICLE_COUNT, 0, "Red's warthogs", "with custom" },
	{ "vehicles.red_ghost", VEHICLE_COUNT, 0, "Red's ghosts", "with custom" },
	{ "vehicles.red_scorpion", VEHICLE_COUNT, 0, "Red's scorpions", "with custom" },
	{ "vehicles.red_rocket_warthog", VEHICLE_COUNT, 0, "Red's rocket warthogs", "with custom" },
	{ "vehicles.red_banshee", VEHICLE_COUNT, 0, "Red's banshees", "with custom" },
	{ "vehicles.red_gun_turret", VEHICLE_COUNT, 0, "Red's gun turrets", "with custom" },
	{ "vehicles.blue_warthog", VEHICLE_COUNT, 0, "Blue's warthogs", "with custom" },
	{ "vehicles.blue_ghost", VEHICLE_COUNT, 0, "Blue's ghosts", "with custom" },
	{ "vehicles.blue_scorpion", VEHICLE_COUNT, 0, "Blue's scorpions", "with custom" },
	{ "vehicles.blue_rocket_warthog", VEHICLE_COUNT, 0, "Blue's rocket warthogs", "with custom" },
	{ "vehicles.blue_banshee", VEHICLE_COUNT, 0, "Blue's banshees", "with custom" },
	{ "vehicles.blue_gun_turret", VEHICLE_COUNT, 0, "Blue's gun turrets", "with custom" },

	{ "ctf.assault", BOOLEAN, SERVER_ENGINE_CTF, "Assault", NULL },
	{ "ctf.single_flag_time", SECONDS(3600), SERVER_ENGINE_CTF, "Single flag", "seconds a side; 0: off" },
	{ "ctf.flag_must_reset", BOOLEAN, SERVER_ENGINE_CTF, "Flag must reset", NULL },
	{ "ctf.flag_at_home_to_score", BOOLEAN, SERVER_ENGINE_CTF, "Flag at home to score", NULL },
	{ "ctf.reset_on_capture", BOOLEAN, SERVER_ENGINE_CTF, "Reset on capture", NULL },

	{ "slayer.death_bonus", BOOLEAN, SERVER_ENGINE_SLAYER, "Death bonus", NULL },
	{ "slayer.kill_penalty", BOOLEAN, SERVER_ENGINE_SLAYER, "Kill penalty", NULL },
	{ "slayer.kill_in_order", BOOLEAN, SERVER_ENGINE_SLAYER, "Kill in order", NULL },

	{ "king.moving_hill", BOOLEAN, SERVER_ENGINE_KING, "Moving hill", NULL },

	{ "oddball.random_start", BOOLEAN, SERVER_ENGINE_ODDBALL, "Random start", NULL },
	{ "oddball.spawn_delay", BOOLEAN, SERVER_ENGINE_ODDBALL, "Ball spawn delay", NULL },
	{ "oddball.speed_with_ball", CHOICE(speed_choices), SERVER_ENGINE_ODDBALL, "Speed with ball", NULL },
	{ "oddball.trait_with_ball", CHOICE(trait_choices), SERVER_ENGINE_ODDBALL, "Trait with ball", NULL },
	{ "oddball.trait_without_ball", CHOICE(trait_choices), SERVER_ENGINE_ODDBALL, "Trait without ball", NULL },
	{ "oddball.ball_type", CHOICE(ball_type_choices), SERVER_ENGINE_ODDBALL, "Ball type", NULL },
	{ "oddball.balls", SERVER_FIELD_INTEGER, 1, 16, NO_CHOICES, SERVER_ENGINE_ODDBALL, "Balls", NULL },

	{ "race.type", CHOICE(race_type_choices), SERVER_ENGINE_RACE, "Race type", NULL },
	{ "race.team_scoring", CHOICE(team_scoring_choices), SERVER_ENGINE_RACE, "Team scoring", NULL },

	{ "bomb.arm_time", SECONDS(60), SERVER_ENGINE_BOMB, "Arm time", "seconds in the goal to score; 0: on contact" },
	{ "bomb.reset_time", SECONDS(600), SERVER_ENGINE_BOMB, "Bomb reset", "seconds a dropped bomb lies; 0: never" },
	{ "bomb.round_time", SECONDS(3600), SERVER_ENGINE_BOMB, "Round time", "seconds; 0: no limit" },
	{ "bomb.new_round_on_score", BOOLEAN, SERVER_ENGINE_BOMB, "A goal starts a new round", NULL },
	{ "bomb.melee_only", BOOLEAN, SERVER_ENGINE_BOMB, "Melee only",
		"no weapons, grenades or powerups; the map's energy sword if it has one" },
	{ "bomb.traits", CHOICE(bomb_traits_choices), SERVER_ENGINE_BOMB, "Player traits",
		"grifball: one hit kills, the carrier fast and overshielded" },

	{ "mode", CHOICE(mode_choices), SERVER_ENGINE_SLAYER, "Mode", "swat: no shields, a headshot kills" },
	{ "hardcore", BOOLEAN, 0, "Hardcore", "no motion tracker, no aim assist, a kill restores the killer" },
	{ "vehicles.enemy_vehicle_entry", BOOLEAN, 0, "Enemy vehicle entry",
		"an empty seat of a vehicle an opponent rides in may be taken (OpenCE 1.0.9's rule)" },
	{ "king.headhunter", BOOLEAN, SERVER_ENGINE_KING, "Headhunter",
		"the dead drop skulls; bring them to the hill to score" },
	{ "items.frag_grenades", CHOICE(starting_grenades_choices), 0, "Frag grenades",
		"each player spawns with; default: the game's own count" },
	{ "items.plasma_grenades", CHOICE(starting_grenades_choices), 0, "Plasma grenades",
		"each player spawns with; default: the game's own count" },
};

/* ---------- the settings file's */

const struct server_setting server_settings_table[SERVER_SETTINGS] =
{
	{ "name", SERVER_FIELD_STRING, 1, 15, "HALO_DEDICATED_NAME", "Server name" },
	{ "maximum_players", SERVER_FIELD_INTEGER, 1, SERVER_SETTINGS_MAXIMUM_PLAYERS, "HALO_DEDICATED_MAXIMUM_PLAYERS",
		"Most players" },
	{ "minimum_players", SERVER_FIELD_INTEGER, 1, SERVER_SETTINGS_MAXIMUM_PLAYERS, "HALO_DEDICATED_MINIMUM_PLAYERS",
		"Players a game waits for" },
	{ "idle_limit", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_IDLE_LIMIT, "HALO_DEDICATED_IDLE_LIMIT",
		"Minutes without a score that end a game (0: never)" },
	{ "public", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_PUBLIC", "Listed in the in-game Server Browser" },
	{ "name_filter", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_NAME_FILTER",
		"Players with a blocked name kicked (blocked_names.txt)" },
	{ "playlist", SERVER_FIELD_STRING, 0, SERVER_SETTINGS_PATH_SIZE - 1, NULL, "The playlist sv_playlist_use chose" },
	{ "playlist_environment", SERVER_FIELD_STRING, 0, SERVER_SETTINGS_PATH_SIZE - 1, NULL,
		"HALO_DEDICATED when sv_playlist_use chose it" },
	{ "chat", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_CHAT", "Text chat: 0 off, 1 team only, 2 on (sv_chat)" },
	{ "chat_filter", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_CHAT_FILTER",
		"Chat lines with blocked words not passed on (blocked_names.txt's words)" },
	{ "welcome", SERVER_FIELD_STRING, 0, SERVER_SETTINGS_WELCOME_SIZE - 1, "HALO_DEDICATED_WELCOME",
		"Welcome message each Chupathingy player gets as they join (empty: none)" },
	{ "postgame_seconds", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS,
		"HALO_DEDICATED_POSTGAME_SECONDS", "Seconds the carnage report shows before the next game" },
	{ "skip_lobby", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_SKIP_LOBBY",
		"The next game starts right after the carnage report when enough players stayed" },
	{ "chat_cooldown", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_CHAT_COOLDOWN, "HALO_DEDICATED_CHAT_COOLDOWN",
		"Seconds a player's chat pauses after they say too much too fast (0: no pause)" },
	{ "team_change", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_TEAM_CHANGE",
		"Players changing teams during a game: 0 off, 1 balanced, 2 allow" },
	{ "team_change_margin", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_TEAM_CHANGE_MARGIN,
		"HALO_DEDICATED_TEAM_CHANGE_MARGIN", "Most players one team may have over the other after a change (balanced)" },
	{ "playlist_shuffle", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_PLAYLIST_SHUFFLE",
		"The playlist's order shuffled each time it starts over" },
	{ "chat_legacy", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_CHAT_LEGACY",
		"OpenCE players chat too (their own text chat, bridged), while the chat is on" },
	{ "gamespy_listing", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_GAMESPY_LISTING",
		"Answer GameSpy status queries and send heartbeats to GameSpy masters" },
	{ "gamespy_port", SERVER_FIELD_INTEGER, 1, 65535, "HALO_DEDICATED_GAMESPY_PORT",
		"The UDP port of the GameSpy status queries" },
	{ "ce_joins", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_CE_JOINS",
		"Answer Halo Custom Edition 1.0.10 join attempts on the GameSpy port (gamespy_listing must be on)" },
	{ "allow_player_names", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_ALLOW_PLAYER_NAMES",
		"Chupathingy players may show names above heads (off: only the player aimed at, as on the Xbox)" },
	{ "allow_follow_camera", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_ALLOW_FOLLOW_CAMERA",
		"Chupathingy players may watch a follow camera while they wait to respawn (off: as on the Xbox)" },
	{ "max_machines_per_address", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_MACHINES_PER_ADDRESS,
		"HALO_DEDICATED_MAX_MACHINES_PER_ADDRESS",
		"Most machines that may join from one internet address (0: no limit; local network addresses never limited)" },
	{ "betrayal_kick", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_BETRAYAL_KICK, "HALO_DEDICATED_BETRAYAL_KICK",
		"Betrayals in a game that kick a player, warned one short of it; a second kick in a day bans for 30 "
		"minutes (0: off)" },
	{ "afk_kick_minutes", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_AFK_KICK_MINUTES,
		"HALO_DEDICATED_AFK_KICK_MINUTES", "Minutes without input in a game that kick a player, moderators never "
		"(0: off)" },
	{ "ce_welcome", SERVER_FIELD_STRING, 0, SERVER_SETTINGS_CE_WELCOME_SIZE - 1, "HALO_DEDICATED_CE_WELCOME",
		"Chat line each Custom Edition player gets once, a minute into their first game (empty: none)" },
	{ "keep_parties_together", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_KEEP_PARTIES_TOGETHER",
		"Put a Chupathingy party's players on one team where the teams stay within one player of each other" },
	{ "late_join_hold", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_LATE_JOIN_HOLD",
		"Players who join a game in progress watch until the next game starts (off: they spawn at once)" },
	{ "ban_share", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_BAN_SHARE",
		"Bans that name a Delta account or device go to your shared ban list on the site (while linked)" },
	{ "voice", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE",
		"Relay voice chat between Chupathingy players who turned it on (the server never decodes or keeps it)" },
	{ "voice_team", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE_TEAM", "Players may talk to their team" },
	{ "voice_proximity", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE_PROXIMITY",
		"Players may talk to anyone near them" },
	{ "voice_everyone", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE_EVERYONE",
		"Players may talk to everyone in the game" },
	{ "voice_party", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE_PARTY", "Players may talk to their party" },
	{ "voice_lobby", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_VOICE_LOBBY",
		"Everyone hears everyone in the lobby and after a game" },
	{ "voice_range", SERVER_FIELD_INTEGER, 5, 100, "HALO_DEDICATED_VOICE_RANGE",
		"How near is near for proximity voice, in world units" },
	{ "voice_kbps", SERVER_FIELD_INTEGER, 8, 64, "HALO_DEDICATED_VOICE_KBPS",
		"Voice quality in kbps (higher costs the server more upload)" },
	{ "opence_welcome", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_OPENCE_WELCOME",
		"Tell each OpenCE player once, in their chat, that this is a Chupathingy server" },
	{ "opence_welcome_text", SERVER_FIELD_STRING, 0, SERVER_SETTINGS_OPENCE_WELCOME_SIZE - 1,
		"HALO_DEDICATED_OPENCE_WELCOME_TEXT", "The line OpenCE players get (63 characters at most; empty: the built-in one)" },
	{ "air_turn_aim", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_AIR_TURN_AIM",
		"A shot fired while turned around in mid-air goes where the player aims (off: as on the Xbox)" },
	{ "opensauce_maps", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_OPENSAUCE_MAPS",
		"Host OpenSauce multiplayer maps (" GAME_ASSETS_SHOWN_OS "), for Chupathingy players with the server's copy only" },
	{ "enemy_vehicle_entry", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_ENEMY_VEHICLE_ENTRY",
		"Enemy vehicle entry, when enemy_vehicle_entry_override_gametype is on: players may take an empty seat of a "
		"vehicle an opponent rides in" },
	{ "enemy_vehicle_entry_override_gametype", SERVER_FIELD_BOOLEAN, 0, 1,
		"HALO_DEDICATED_ENEMY_VEHICLE_ENTRY_OVERRIDE_GAMETYPE",
		"enemy_vehicle_entry takes the place of the game type's rule, from the next map" },
	{ "welcome_everyone", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_WELCOME_EVERYONE",
		"The welcome reaches every player: Custom Edition and OpenCE players too (ce_welcome and "
		"opence_welcome_text take its place for theirs when set)" },
	{ "chat_announcer", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_CHAT_ANNOUNCER",
		"The chat repeats the announcer's multi-kills and sprees (\"Player1 got a Double Kill!\")" },
	{ "join_history", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_JOIN_HISTORY",
		"Keep each join (name, hardware id, address, client) in join_history.txt, for sv_history" },
	{ "join_history_days", SERVER_FIELD_INTEGER, 1, 365, "HALO_DEDICATED_JOIN_HISTORY_DAYS",
		"Days a join is kept in join_history.txt" },
	{ "combat_log", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_COMBAT_LOG",
		"Write logs/combat.log: each kill, each player's minute, the server's refusals (private: it keeps addresses)" },
	{ "combat_log_days", SERVER_FIELD_INTEGER, 0, 3650, "HALO_DEDICATED_COMBAT_LOG_DAYS",
		"Days the combat log's files are kept (0: kept for ever)" },
	{ "combat_flags", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_COMBAT_FLAGS",
		"Flag kills and fire no weapon could make, in combat.log and cheaters.txt (the combat log must be on)" },
	{ "flag_fire_rate", SERVER_FIELD_INTEGER, 0, 1000, "HALO_DEDICATED_FLAG_FIRE_RATE",
		"Percent of a weapon's rate of fire (or of the projectiles fired, for hits) past which a second's fire is "
		"flagged (0: off)" },
	{ "flag_damage", SERVER_FIELD_INTEGER, 0, 1000, "HALO_DEDICATED_FLAG_DAMAGE",
		"Percent of the most a hit's damage can do past which a hit is flagged (0: off)" },
	{ "flag_no_shots", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_FLAG_NO_SHOTS",
		"Flag a kill by a shot when no shot of the killer's was seen" },
	{ "flag_distance", SERVER_FIELD_INTEGER, 0, 1000, "HALO_DEDICATED_FLAG_DISTANCE",
		"Percent of a weapon's projectile range past which a kill is flagged (0: off)" },
	{ "flag_fast_kills", SERVER_FIELD_INTEGER, 0, 100, "HALO_DEDICATED_FLAG_FAST_KILLS",
		"Percent of the time a weapon needs for a kill's hits under which a kill is fast (0: off)" },
	{ "flag_fast_kills_count", SERVER_FIELD_INTEGER, 1, 32, "HALO_DEDICATED_FLAG_FAST_KILLS_COUNT",
		"Fast kills within flag_fast_kills_minutes that are flagged" },
	{ "flag_fast_kills_minutes", SERVER_FIELD_INTEGER, 1, 60, "HALO_DEDICATED_FLAG_FAST_KILLS_MINUTES",
		"Minutes the fast kills are counted over" },
	{ "flag_aim_snap", SERVER_FIELD_INTEGER, 0, 180, "HALO_DEDICATED_FLAG_AIM_SNAP",
		"Degrees the aim turns in one tick, onto the target, just before a headshot kill, that are flagged (0: off)" },
	{ "flag_fire_rate_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_FIRE_RATE_ACTION",
		"What a fire_rate flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_damage_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_DAMAGE_ACTION",
		"What a damage flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_no_shots_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_NO_SHOTS_ACTION",
		"What a no_shots flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_distance_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_DISTANCE_ACTION",
		"What a distance flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_fast_kills_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_FAST_KILLS_ACTION",
		"What a fast_kills flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_aim_snap_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_AIM_SNAP_ACTION",
		"What an aim_snap flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_headshot_share", SERVER_FIELD_INTEGER, 0, 100, "HALO_DEDICATED_FLAG_HEADSHOT_SHARE",
		"Percent of a machine's reported hits in a minute that are headshots past which it is flagged (0: off)" },
	{ "flag_headshot_share_hits", SERVER_FIELD_INTEGER, 1, 1000, "HALO_DEDICATED_FLAG_HEADSHOT_SHARE_HITS",
		"Reported hits in a minute flag_headshot_share needs" },
	{ "flag_refused_share", SERVER_FIELD_INTEGER, 0, 100, "HALO_DEDICATED_FLAG_REFUSED_SHARE",
		"Percent of a machine's hit reports refused within 20 seconds (at least 10) past which it is flagged (0: off)" },
	{ "flag_no_sight", SERVER_FIELD_INTEGER, 0, 1000, "HALO_DEDICATED_FLAG_NO_SIGHT",
		"World units past which a reported hit with no line of sight is flagged (0: off)" },
	{ "flag_kills_per_minute", SERVER_FIELD_INTEGER, 0, 200, "HALO_DEDICATED_FLAG_KILLS_PER_MINUTE",
		"Kills in the last minute past which a player is flagged (0: off)" },
	{ "flag_headshot_share_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_HEADSHOT_SHARE_ACTION",
		"What a headshot_share flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_refused_share_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_REFUSED_SHARE_ACTION",
		"What a refused_share flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_no_sight_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_NO_SIGHT_ACTION",
		"What a no_sight flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_kills_per_minute_action", SERVER_FIELD_INTEGER, 0, 2, "HALO_DEDICATED_FLAG_KILLS_PER_MINUTE_ACTION",
		"What a kills_per_minute flag does: 0 nothing, 1 kick, 2 ban" },
	{ "flag_ban_minutes", SERVER_FIELD_INTEGER, 0, 525600, "HALO_DEDICATED_FLAG_BAN_MINUTES",
		"How long a flag's ban lasts, in minutes (0: for ever)" },
	{ "hit_region_check", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_HIT_REGION_CHECK",
		"Check a reported headshot against the server's own copy of the target (a body shot where it isn't one)" },
	{ "hit_shot_check", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_HIT_SHOT_CHECK",
		"Refuse a reported shot's hit unless the server saw that player fire a shot for it" },
	{ "hit_report_rate_percent", SERVER_FIELD_INTEGER, 100, 400, "HALO_DEDICATED_HIT_REPORT_RATE_PERCENT",
		"Percent of a weapon's fastest rate of fire a player's reported hits may come at (200: Halo's own)" },
	{ "hit_report_burst_ms", SERVER_FIELD_INTEGER, 250, 3000, "HALO_DEDICATED_HIT_REPORT_BURST_MS",
		"Milliseconds of fire a player's reported hits may come in one burst (3000: Halo's own)" },
	{ "hit_aim_cone", SERVER_FIELD_INTEGER, 0, 90, "HALO_DEDICATED_HIT_AIM_CONE",
		"Degrees off the shooter's aim, as the server had it, past which a reported shot's hit is refused (0: off)" },
	{ "hit_explosion_check", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_HIT_EXPLOSION_CHECK",
		"Refuse a reported explosion's hit unless it went off on the path of that player's projectile" },
	{ "hit_melee_check", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_HIT_MELEE_CHECK",
		"Judge a melee blow from behind by where the server has the striker, not where the client says" },
	{ "team_damage_kick", SERVER_FIELD_INTEGER, 0, SERVER_SETTINGS_MAXIMUM_TEAM_DAMAGE_KICK,
		"HALO_DEDICATED_TEAM_DAMAGE_KICK", "Hits on teammates in a game that kick a player, warned one short of it; "
		"a second kick in a day bans for 30 minutes (0: off)" },
	{ "reserved_names", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_RESERVED_NAMES",
		"Refuse names that pass for the server's: BOT or SERVER as a word, its bots' names, its own name, "
		"reserved_names.txt's" },
	{ "delta_only", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_DELTA_ONLY",
		"Delta players only: a game without Delta (OpenCE's) is told how to get it, then dropped" },
};

/* ---------- private code */

static void set_error(char *error, int error_size, int line, const char *format, const char *a, const char *b)
{
	char text[SERVER_CONFIG_ERROR_SIZE];

	if (!error || error_size <= 0)
		return;
	snprintf(text, sizeof(text), format, a ? a : "", b ? b : "");
	if (line > 0)
		snprintf(error, (size_t)error_size, "line %d: %s", line, text);
	else
		snprintf(error, (size_t)error_size, "%s", text);
}

/* whether text (length bytes) is what a file of the server's may hold:
printable ASCII, tabs, and lines ended by LF or CR LF; 0 and why if not */
static int text_valid(const char *text, size_t length, size_t maximum, char *error, int error_size)
{
	size_t index;
	int line = 1;

	if (length > maximum)
	{
		char size[24];

		snprintf(size, sizeof(size), "%d", (int)maximum);
		set_error(error, error_size, 0, "the text is longer than %s bytes", size, NULL);
		return 0;
	}
	for (index = 0; index < length; index++)
	{
		unsigned char character = (unsigned char)text[index];

		if (character == '\n')
			line++;
		else if (character == '\r' && index + 1 < length && text[index + 1] == '\n')
			continue;
		else if ((character < 0x20 && character != '\t') || character > 0x7e)
		{
			set_error(error, error_size, line, "a character that is not printable ASCII%s", NULL, NULL);
			return 0;
		}
	}
	return 1;
}

static int is_space(char character)
{
	return character == ' ' || character == '\t';
}

/* the next line of text (from *offset): its start and length without its
end; 0 when there is none */
static int next_line(const char *text, size_t length, size_t *offset, const char **line, size_t *line_length)
{
	size_t start = *offset;
	size_t end = start;

	if (start >= length)
		return 0;
	while (end < length && text[end] != '\n')
		end++;
	*offset = end < length ? end + 1 : end;
	if (end > start && text[end - 1] == '\r')
		end--;
	*line = text + start;
	*line_length = end - start;
	return 1;
}

/* ---------- TOML's part the files are (server_config.h) */

enum
{
	TOML_INTEGER,
	TOML_BOOLEAN,
	TOML_STRING,
	TOML_KEY_SIZE = 64,
	TOML_STRING_SIZE = SERVER_SETTINGS_CE_WELCOME_SIZE,
	TOML_TABLES = 16,
};

struct toml_value
{
	int kind;
	int integer;
	char string[TOML_STRING_SIZE];
};

typedef int (*toml_callback)(void *context, int line, const char *key, const struct toml_value *value, char *error,
	int error_size);

static int bare_key_character(char character)
{
	return (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') || character == '_';
}

/* a value at text (up to end): into value, and where it ends in *after;
0 and why if it is none the files take */
static int toml_value(const char *text, const char *end, struct toml_value *value, const char **after, int line,
	char *error, int error_size)
{
	memset(value, 0, sizeof(*value));
	if (text < end && (*text == '"' || *text == '\''))
	{
		char quote = *text++;
		size_t length = 0;

		value->kind = TOML_STRING;
		for (;;)
		{
			char character;

			if (text >= end)
			{
				set_error(error, error_size, line, "a string is not closed%s", NULL, NULL);
				return 0;
			}
			character = *text++;
			if (character == quote)
				break;
			if (character == '\t')
			{
				set_error(error, error_size, line, "a tab in a string%s", NULL, NULL);
				return 0;
			}
			if (character == '\\' && quote == '"')
			{
				if (text >= end || (*text != '"' && *text != '\\'))
				{
					set_error(error, error_size, line, "a string's only escapes are \\\" and \\\\%s", NULL, NULL);
					return 0;
				}
				character = *text++;
			}
			if (length + 1 >= sizeof(value->string))
			{
				set_error(error, error_size, line, "a string is too long%s", NULL, NULL);
				return 0;
			}
			value->string[length++] = character;
		}
		value->string[length] = 0;
	}
	else if (end - text >= 4 && !memcmp(text, "true", 4) && (end - text == 4 || !bare_key_character(text[4])))
	{
		value->kind = TOML_BOOLEAN;
		value->integer = 1;
		text += 4;
	}
	else if (end - text >= 5 && !memcmp(text, "false", 5) && (end - text == 5 || !bare_key_character(text[5])))
	{
		value->kind = TOML_BOOLEAN;
		text += 5;
	}
	else
	{
		int negative = 0;
		int digits = 0;
		int number = 0;

		value->kind = TOML_INTEGER;
		if (text < end && (*text == '-' || *text == '+'))
			negative = *text++ == '-';
		while (text < end && *text >= '0' && *text <= '9')
		{
			if (++digits > 9)
			{
				set_error(error, error_size, line, "a number is too large%s", NULL, NULL);
				return 0;
			}
			if (digits == 2 && number == 0)
			{
				set_error(error, error_size, line, "a number begins with 0%s", NULL, NULL);
				return 0;
			}
			number = number * 10 + (*text++ - '0');
		}
		if (!digits || (text < end && !is_space(*text) && *text != '#'))
		{
			set_error(error, error_size, line,
				"a value is a whole number, true, false, or a string in quotes%s", NULL, NULL);
			return 0;
		}
		value->integer = negative ? -number : number;
	}
	*after = text;
	return 1;
}

/* each key of the text, in order, to the callback, with its table's name
before it ("players.lives"): 1, else 0 and why */
static int toml_each(const char *text, size_t length, size_t maximum, toml_callback callback, void *context,
	char *error, int error_size)
{
	char tables[TOML_TABLES][TOML_KEY_SIZE];
	int table_count = 0;
	char table[TOML_KEY_SIZE] = "";
	size_t offset = 0;
	const char *line_text;
	size_t line_length;
	int line = 0;

	if (error && error_size > 0)
		error[0] = 0;
	if (!text_valid(text, length, maximum, error, error_size))
		return 0;
	while (next_line(text, length, &offset, &line_text, &line_length))
	{
		const char *cursor = line_text;
		const char *end = line_text + line_length;

		line++;
		while (cursor < end && is_space(*cursor))
			cursor++;
		if (cursor >= end || *cursor == '#')
			continue;
		if (*cursor == '[')
		{
			size_t name_length = 0;
			int index;

			cursor++;
			while (cursor < end && bare_key_character(*cursor) && name_length + 1 < sizeof(table))
				table[name_length++] = *cursor++;
			table[name_length] = 0;
			if (!name_length || cursor >= end || *cursor != ']')
			{
				set_error(error, error_size, line, "a table's name is letters, digits and _ in [ ]%s", NULL, NULL);
				return 0;
			}
			cursor++;
			while (cursor < end && is_space(*cursor))
				cursor++;
			if (cursor < end && *cursor != '#')
			{
				set_error(error, error_size, line, "more after [%s]%s", table, NULL);
				return 0;
			}
			for (index = 0; index < table_count; index++)
			{
				if (!strcmp(tables[index], table))
				{
					set_error(error, error_size, line, "a second [%s]%s", table, NULL);
					return 0;
				}
			}
			if (table_count >= TOML_TABLES)
			{
				set_error(error, error_size, line, "too many tables%s", NULL, NULL);
				return 0;
			}
			snprintf(tables[table_count++], sizeof(tables[0]), "%s", table);
			continue;
		}
		{
			char key[TOML_KEY_SIZE * 2];
			size_t key_length = 0;
			struct toml_value value;

			if (table[0])
				key_length = (size_t)snprintf(key, sizeof(key), "%s.", table);
			if (cursor >= end || !bare_key_character(*cursor))
			{
				set_error(error, error_size, line, "a key is letters, digits and _%s", NULL, NULL);
				return 0;
			}
			while (cursor < end && bare_key_character(*cursor))
			{
				if (key_length + 1 >= sizeof(key))
				{
					set_error(error, error_size, line, "a key is too long%s", NULL, NULL);
					return 0;
				}
				key[key_length++] = *cursor++;
			}
			key[key_length] = 0;
			while (cursor < end && is_space(*cursor))
				cursor++;
			if (cursor >= end || *cursor != '=')
			{
				set_error(error, error_size, line, "%s needs = and a value%s", key, NULL);
				return 0;
			}
			cursor++;
			while (cursor < end && is_space(*cursor))
				cursor++;
			if (!toml_value(cursor, end, &value, &cursor, line, error, error_size))
				return 0;
			while (cursor < end && is_space(*cursor))
				cursor++;
			if (cursor < end && *cursor != '#')
			{
				set_error(error, error_size, line, "more after %s's value%s", key, NULL);
				return 0;
			}
			if (!callback(context, line, key, &value, error, error_size))
				return 0;
		}
	}
	return 1;
}

/* text in quotes, as a TOML basic string (the text is printable ASCII) */
static int quoted(const char *text, char *out, size_t size)
{
	size_t length = 0;

	if (size < 3)
		return 0;
	out[length++] = '"';
	for (; *text; text++)
	{
		if (length + 4 >= size)
			return 0;
		if (*text == '"' || *text == '\\')
			out[length++] = '\\';
		out[length++] = *text;
	}
	out[length++] = '"';
	out[length] = 0;
	return 1;
}

/* text appended to out (size bytes, *length used): 0 if it does not fit */
static int append(char *out, size_t size, size_t *length, const char *format, const char *a, const char *b)
{
	int written = snprintf(out + *length, size - *length, format, a ? a : "", b ? b : "");

	if (written < 0 || (size_t)written >= size - *length)
		return 0;
	*length += (size_t)written;
	return 1;
}

/* ---------- public code */

int server_config_name_valid(const char *text)
{
	int length;

	if (!text || !((text[0] >= 'a' && text[0] <= 'z') || (text[0] >= '0' && text[0] <= '9')))
		return 0;
	for (length = 0; text[length]; length++)
	{
		char character = text[length];

		if (length >= SERVER_CONFIG_NAME_SIZE - 1 ||
			!((character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') || character == '_' ||
				character == '-'))
		{
			return 0;
		}
	}
	return 1;
}

int server_builtin_find(const char *name)
{
	int index;

	for (index = 0; name && index < server_builtin_count; index++)
	{
		if (!strcmp(server_builtins[index].name, name))
			return index;
	}
	return -1;
}

const char *server_engine_name(int engine)
{
	switch (engine)
	{
	case SERVER_ENGINE_CTF: return "ctf";
	case SERVER_ENGINE_SLAYER: return "slayer";
	case SERVER_ENGINE_ODDBALL: return "oddball";
	case SERVER_ENGINE_KING: return "king";
	case SERVER_ENGINE_RACE: return "race";
	case SERVER_ENGINE_BOMB: return "bomb";
	}
	return "none";
}

/* ---------- playlists */

int server_playlist_parse(const char *text, size_t length, int strict, struct server_playlist *playlist, char *error,
	int error_size)
{
	size_t offset = 0;
	const char *line_text;
	size_t line_length;
	int line = 0;

	memset(playlist, 0, sizeof(*playlist));
	if (error && error_size > 0)
		error[0] = 0;
	if (strict && !text_valid(text, length, SERVER_PLAYLIST_TEXT_SIZE, error, error_size))
		return 0;
	while (next_line(text, length, &offset, &line_text, &line_length))
	{
		char words[3][SERVER_PLAYLIST_MAP_SIZE];
		size_t sizes[3] = { SERVER_PLAYLIST_MAP_SIZE, SERVER_PLAYLIST_TYPE_SIZE, SERVER_PLAYLIST_MAP_SIZE };
		const char *cursor = line_text;
		const char *end = line_text + line_length;
		int count = 0;

		line++;
		/* (a word may be in double quotes: a map's name with a space or a #
		in it, "skedar v2@ce"; outside them a # starts a comment) */
		while (count < 3)
		{
			size_t word_length = 0;
			int quoted = 0;

			while (cursor < end && (is_space(*cursor) || *cursor == '\r' || (!strict && (unsigned char)*cursor < 0x20)))
				cursor++;
			if (cursor >= end || *cursor == '#')
				break;
			if (*cursor == '"')
			{
				quoted = 1;
				cursor++;
			}
			while (cursor < end && (quoted ? *cursor != '"' : !is_space(*cursor) && *cursor != '#') &&
				!(!strict && (unsigned char)*cursor < 0x20))
			{
				if (word_length + 1 >= sizes[count])
				{
					if (strict)
					{
						set_error(error, error_size, line, "a word is too long%s", NULL, NULL);
						return 0;
					}
					/* (as the server's reading has it: the rest is the next
					word; a quoted word's rest is left out) */
					while (quoted && cursor < end && *cursor != '"')
						cursor++;
					break;
				}
				words[count][word_length++] = *cursor++;
			}
			if (quoted)
			{
				if (cursor < end && *cursor == '"')
					cursor++;
				else if (strict)
				{
					set_error(error, error_size, line, "a quote is not closed%s", NULL, NULL);
					return 0;
				}
				/* (a closing quote ends the word: "a"b is not one) */
				if (strict && cursor < end && !is_space(*cursor) && *cursor != '#')
				{
					set_error(error, error_size, line, "a quote is followed by more of its word%s", NULL, NULL);
					return 0;
				}
			}
			words[count][word_length] = 0;
			if (word_length)
				count++;
		}
		if (!count)
			continue;
		if (count < 2)
		{
			if (strict)
			{
				set_error(error, error_size, line, "a map and a game type are needed%s", NULL, NULL);
				return 0;
			}
			continue;
		}
		if (strict)
		{
			if (count > 2)
			{
				set_error(error, error_size, line, "more than a map and a game type%s", NULL, NULL);
				return 0;
			}
			if (!command_line_map_name_valid(words[0]))
			{
				set_error(error, error_size, line, "%s is not a map's name (bloodgulch, name@ce, name@md, name@cex)", words[0],
					NULL);
				return 0;
			}
			if (server_builtin_find(words[1]) < 0 && !server_config_name_valid(words[1]))
			{
				set_error(error, error_size, line, "%s is not a game type's name%s", words[1], NULL);
				return 0;
			}
		}
		if (playlist->count >= SERVER_PLAYLIST_ENTRIES)
		{
			if (strict)
			{
				char most[16];

				snprintf(most, sizeof(most), "%d", (int)SERVER_PLAYLIST_ENTRIES);
				set_error(error, error_size, line, "a playlist has %s games at most%s", most, NULL);
				return 0;
			}
			break;
		}
		snprintf(playlist->entries[playlist->count].map, sizeof(playlist->entries[0].map), "%s", words[0]);
		snprintf(playlist->entries[playlist->count].game_type, sizeof(playlist->entries[0].game_type), "%s", words[1]);
		playlist->count++;
	}
	return 1;
}

int server_playlist_format(const struct server_playlist *playlist, const char *name, char *out, size_t size)
{
	size_t length = 0;
	int index;

	if (!size)
		return -1;
	out[0] = 0;
	if (!append(out, size, &length, "# %s: a playlist (server/docs/playlists.md), written by the server.\n", name, NULL) ||
		!append(out, size, &length, "# map                  game type\n", NULL, NULL))
	{
		return -1;
	}
	for (index = 0; index < playlist->count; index++)
	{
		const char *map = playlist->entries[index].map;
		char quoted[SERVER_PLAYLIST_MAP_SIZE + 2];
		int written;

		/* (a name with a space or a # in it, in quotes) */
		if (strpbrk(map, " \t#"))
		{
			snprintf(quoted, sizeof(quoted), "\"%s\"", map);
			map = quoted;
		}
		written = snprintf(out + length, size - length, "%-22s %s\n", map, playlist->entries[index].game_type);

		if (written < 0 || (size_t)written >= size - length)
			return -1;
		length += (size_t)written;
	}
	return (int)length;
}

/* ---------- game types */

struct gametype_context
{
	struct server_gametype *gametype;
	int lines[SERVER_GAMETYPE_FIELDS];
};

int server_gametype_field_find(const char *key)
{
	int index;

	for (index = 0; key && index < SERVER_GAMETYPE_FIELDS; index++)
	{
		if (!strcmp(server_gametype_fields[index].key, key))
			return index;
	}
	return -1;
}

static int choice_find(const struct server_gametype_field *field, const char *name, int *value)
{
	int index;

	for (index = 0; index < field->choice_count; index++)
	{
		if (!strcmp(field->choices[index].name, name))
		{
			*value = field->choices[index].value;
			return 1;
		}
	}
	return 0;
}

static const char *choice_name(const struct server_gametype_field *field, int value)
{
	int index;

	for (index = 0; index < field->choice_count; index++)
	{
		if (field->choices[index].value == value)
			return field->choices[index].name;
	}
	return NULL;
}

/* a value of a setting's kind and range: into *result, else 0 and why */
static int field_value(int field_index, const struct toml_value *value, int line, int *result, char *error,
	int error_size)
{
	const struct server_gametype_field *field = &server_gametype_fields[field_index];
	char range[48];

	switch (field->kind)
	{
	case SERVER_FIELD_INTEGER:
		snprintf(range, sizeof(range), "%d to %d", field->minimum, field->maximum);
		if (value->kind != TOML_INTEGER || value->integer < field->minimum || value->integer > field->maximum)
		{
			set_error(error, error_size, line, "%s is a whole number from %s", field->key, range);
			return 0;
		}
		*result = value->integer;
		return 1;
	case SERVER_FIELD_BOOLEAN:
		if (value->kind != TOML_BOOLEAN)
		{
			set_error(error, error_size, line, "%s is true or false%s", field->key, NULL);
			return 0;
		}
		*result = value->integer;
		return 1;
	case SERVER_FIELD_CHOICE:
		/* (a choice named by a number may be given as it: frag_grenades = 2) */
		if (value->kind == TOML_INTEGER)
		{
			char number[24];

			snprintf(number, sizeof(number), "%d", value->integer);
			if (choice_find(field, number, result))
				return 1;
		}
		if (value->kind != TOML_STRING || !choice_find(field, value->string, result))
		{
			char names[SERVER_CONFIG_ERROR_SIZE];
			size_t length = 0;
			int index;

			names[0] = 0;
			for (index = 0; index < field->choice_count && length + 24 < sizeof(names); index++)
			{
				length += (size_t)snprintf(names + length, sizeof(names) - length, "%s\"%s\"", index ? ", " : "",
					field->choices[index].name);
			}
			if (index < field->choice_count)
				snprintf(names + length, sizeof(names) - length, ", ...");
			set_error(error, error_size, line, "%s is one of %s", field->key, names);
			return 0;
		}
		return 1;
	}
	return 0;
}

static int gametype_key(void *context, int line, const char *key, const struct toml_value *value, char *error,
	int error_size)
{
	struct gametype_context *parse = (struct gametype_context *)context;
	struct server_gametype *gametype = parse->gametype;
	int field = server_gametype_field_find(key);

	if (field < 0)
	{
		set_error(error, error_size, line, "no setting %s (server/docs/playlists.md)%s", key, NULL);
		return 0;
	}
	if (gametype->set[field])
	{
		set_error(error, error_size, line, "%s a second time%s", key, NULL);
		return 0;
	}
	if (field == SERVER_GAMETYPE_NAME)
	{
		size_t index;

		if (value->kind != TOML_STRING || strlen(value->string) >= sizeof(gametype->title))
		{
			set_error(error, error_size, line, "name is a string of 11 characters at most%s", NULL, NULL);
			return 0;
		}
		for (index = 0; value->string[index]; index++)
		{
			if (value->string[index] < 0x20 || value->string[index] > 0x7e)
			{
				set_error(error, error_size, line, "name is printable ASCII%s", NULL, NULL);
				return 0;
			}
		}
		snprintf(gametype->title, sizeof(gametype->title), "%s", value->string);
	}
	else if (!field_value(field, value, line, &gametype->values[field], error, error_size))
		return 0;
	gametype->set[field] = 1;
	parse->lines[field] = line;
	return 1;
}

int server_gametype_parse(const char *text, size_t length, struct server_gametype *gametype, char *error,
	int error_size)
{
	struct gametype_context context;
	int engine;
	int field;

	memset(gametype, 0, sizeof(*gametype));
	memset(&context, 0, sizeof(context));
	context.gametype = gametype;
	if (!toml_each(text, length, SERVER_GAMETYPE_TEXT_SIZE, gametype_key, &context, error, error_size))
	{
		memset(gametype, 0, sizeof(*gametype));
		return 0;
	}
	if (!gametype->set[SERVER_GAMETYPE_BASE])
	{
		set_error(error, error_size, 0, "no base: the built-in game type it starts from (base = \"slayer\")%s", NULL,
			NULL);
		memset(gametype, 0, sizeof(*gametype));
		return 0;
	}
	engine = server_builtins[gametype->values[SERVER_GAMETYPE_BASE]].engine;
	for (field = 0; field < SERVER_GAMETYPE_FIELDS; field++)
	{
		if (gametype->set[field] && server_gametype_fields[field].engine &&
			server_gametype_fields[field].engine != engine)
		{
			char why[96];

			snprintf(why, sizeof(why), "a %s game type's, and base %s is %s", server_engine_name(
				server_gametype_fields[field].engine), server_builtins[gametype->values[SERVER_GAMETYPE_BASE]].name,
				server_engine_name(engine));
			set_error(error, error_size, context.lines[field], "%s is %s", server_gametype_fields[field].key, why);
			memset(gametype, 0, sizeof(*gametype));
			return 0;
		}
	}
	if (engine == SERVER_ENGINE_CTF && gametype->set[SERVER_GAMETYPE_TEAMS] && !gametype->values[SERVER_GAMETYPE_TEAMS])
	{
		set_error(error, error_size, context.lines[SERVER_GAMETYPE_TEAMS], "capture the flag is played in teams%s",
			NULL, NULL);
		memset(gametype, 0, sizeof(*gametype));
		return 0;
	}
	return 1;
}

void server_gametype_value_text(int field, int value, char *text, size_t size)
{
	const struct server_gametype_field *description;

	if (!size)
		return;
	text[0] = 0;
	if (field < 0 || field >= SERVER_GAMETYPE_FIELDS)
		return;
	description = &server_gametype_fields[field];
	if (description->kind == SERVER_FIELD_BOOLEAN)
		snprintf(text, size, "%s", value ? "true" : "false");
	else if (description->kind == SERVER_FIELD_CHOICE)
	{
		const char *name = choice_name(description, value);

		/* (one named by a number as that number) */
		if (name && name[0] >= '0' && name[0] <= '9')
			snprintf(text, size, "%s", name);
		else
			snprintf(text, size, "\"%s\"", name ? name : "?");
	}
	else
		snprintf(text, size, "%d", value);
}

int server_gametype_value_parse(int field, const char *text, int *value, char *error, int error_size)
{
	struct toml_value parsed;
	const char *end;
	char quoted_text[TOML_STRING_SIZE + 4];
	const struct server_gametype_field *description;

	if (field < 0 || field >= SERVER_GAMETYPE_FIELDS || field == SERVER_GAMETYPE_NAME || !text)
		return 0;
	description = &server_gametype_fields[field];
	/* (a choice may be given bare, as a command's word: oddball) */
	if (description->kind == SERVER_FIELD_CHOICE && text[0] != '"')
	{
		if (strlen(text) >= TOML_STRING_SIZE)
		{
			set_error(error, error_size, 0, "%s is too long%s", text, NULL);
			return 0;
		}
		snprintf(quoted_text, sizeof(quoted_text), "\"%s\"", text);
		text = quoted_text;
	}
	if (!toml_value(text, text + strlen(text), &parsed, &end, 0, error, error_size))
		return 0;
	if (*end)
	{
		set_error(error, error_size, 0, "more after %s's value%s", description->key, NULL);
		return 0;
	}
	return field_value(field, &parsed, 0, value, error, error_size);
}

/* whether a game type setting's key is in table (its part before the dot) */
static int key_in_table(const char *key, const char *table)
{
	const char *dot = strchr(key, '.');

	return dot && (size_t)(dot - key) == strlen(table) && !strncmp(key, table, (size_t)(dot - key));
}

/* a game type setting's line ("key = value", key past its table's dot) */
static int append_gametype_field(const struct server_gametype *gametype, int field, char *out, size_t size,
	size_t *length)
{
	const char *key = server_gametype_fields[field].key;
	const char *dot = strchr(key, '.');
	char value[TOML_STRING_SIZE + 8];

	if (field == SERVER_GAMETYPE_NAME)
	{
		if (!quoted(gametype->title, value, sizeof(value)))
			return 0;
	}
	else
		server_gametype_value_text(field, gametype->values[field], value, sizeof(value));
	return append(out, size, length, "%s = %s\n", dot ? dot + 1 : key, value);
}

int server_gametype_format(const struct server_gametype *gametype, const char *name, char *out, size_t size)
{
	size_t length = 0;
	char table[TOML_KEY_SIZE];
	int first, field;

	if (!size)
		return -1;
	out[0] = 0;
	if (!append(out, size, &length, "# %s: a game type (server/docs/playlists.md, Game type files).\n", name,
		NULL))
	{
		return -1;
	}
	/* (the top-level settings first, then each table's: a top-level one
listed after a table's, as mode and hardcore are, would read as the table's.
Each table is written once, where its first setting is listed, with all of
its settings: one listed after another table's, as
vehicles.enemy_vehicle_entry is, would open the table a second time) */
	for (field = 0; field < SERVER_GAMETYPE_FIELDS; field++)
	{
		if (gametype->set[field] && !strchr(server_gametype_fields[field].key, '.') &&
			!append_gametype_field(gametype, field, out, size, &length))
		{
			return -1;
		}
	}
	for (first = 0; first < SERVER_GAMETYPE_FIELDS; first++)
	{
		const char *key = server_gametype_fields[first].key;
		const char *dot = strchr(key, '.');
		int earlier, written = 0;

		if (!dot)
			continue;
		snprintf(table, sizeof(table), "%.*s", (int)(dot - key), key);
		for (earlier = 0; earlier < first && !key_in_table(server_gametype_fields[earlier].key, table); earlier++)
			;
		if (earlier < first)
			continue;
		for (field = first; field < SERVER_GAMETYPE_FIELDS; field++)
		{
			if (!gametype->set[field] || !key_in_table(server_gametype_fields[field].key, table))
				continue;
			if (!written && !append(out, size, &length, "\n[%s]\n", table, NULL))
				return -1;
			written = 1;
			if (!append_gametype_field(gametype, field, out, size, &length))
				return -1;
		}
	}
	return (int)length;
}

/* ---------- the settings file */

int server_settings_find(const char *key)
{
	int index;

	for (index = 0; key && index < SERVER_SETTINGS; index++)
	{
		if (!strcmp(server_settings_table[index].key, key))
			return index;
	}
	return -1;
}

int server_settings_path_valid(const char *text)
{
	int length;
	int part = 0;

	if (!text || !text[0] || text[0] == '/')
		return 0;
	for (length = 0; text[length]; length++)
	{
		char character = text[length];

		if (length >= SERVER_SETTINGS_PATH_SIZE - 1 || character < 0x20 || character > 0x7e || character == '"' ||
			character == '\\' || character == ':')
		{
			return 0;
		}
		if (character == '/')
		{
			if (length - part == 0 || (length - part == 2 && text[part] == '.' && text[part + 1] == '.'))
				return 0;
			part = length + 1;
		}
	}
	if (length - part == 0 || (length - part == 2 && text[part] == '.' && text[part + 1] == '.') ||
		(length - part == 1 && text[part] == '.'))
	{
		return 0;
	}
	return 1;
}

/* a setting's value from a TOML value, into settings: 1, else 0 and why */
static int setting_value(int setting, const struct toml_value *value, int line, struct server_settings *settings,
	char *error, int error_size)
{
	const struct server_setting *description = &server_settings_table[setting];
	char range[48];

	switch (description->kind)
	{
	case SERVER_FIELD_INTEGER:
		snprintf(range, sizeof(range), "%d to %d", description->minimum, description->maximum);
		if (value->kind != TOML_INTEGER || value->integer < description->minimum ||
			value->integer > description->maximum)
		{
			set_error(error, error_size, line, "%s is a whole number from %s", description->key, range);
			return 0;
		}
		settings->values[setting] = value->integer;
		break;
	case SERVER_FIELD_BOOLEAN:
		if (value->kind != TOML_BOOLEAN)
		{
			set_error(error, error_size, line, "%s is true or false%s", description->key, NULL);
			return 0;
		}
		settings->values[setting] = value->integer;
		break;
	default:
		if (value->kind != TOML_STRING)
		{
			set_error(error, error_size, line, "%s is a string in quotes%s", description->key, NULL);
			return 0;
		}
		if (setting == SERVER_SETTING_NAME)
		{
			if (!command_line_server_name_valid(value->string))
			{
				set_error(error, error_size, line, "name is 1 to 15 printable ASCII characters%s", NULL, NULL);
				return 0;
			}
			snprintf(settings->name, sizeof(settings->name), "%s", value->string);
		}
		else if (setting == SERVER_SETTING_WELCOME || setting == SERVER_SETTING_CE_WELCOME ||
			setting == SERVER_SETTING_OPENCE_WELCOME_TEXT)
		{
			char *welcome = setting == SERVER_SETTING_WELCOME ? settings->welcome :
				setting == SERVER_SETTING_CE_WELCOME ? settings->ce_welcome : settings->opence_welcome_text;
			size_t size = setting == SERVER_SETTING_WELCOME ? sizeof(settings->welcome) :
				setting == SERVER_SETTING_CE_WELCOME ? sizeof(settings->ce_welcome) :
				sizeof(settings->opence_welcome_text);
			size_t index, length = strlen(value->string);

			if (length >= size)
			{
				set_error(error, error_size, line, setting == SERVER_SETTING_WELCOME ?
					"welcome is 127 characters at most%s" : setting == SERVER_SETTING_CE_WELCOME ?
					"ce_welcome is 255 characters at most%s" :
					"opence_welcome_text is 63 characters at most (one line of OpenCE's chat)%s", NULL, NULL);
				return 0;
			}
			for (index = 0; index < length; index++)
			{
				/* (OpenCE's chat takes no '|') */
				if ((unsigned char)value->string[index] < 0x20 || (unsigned char)value->string[index] > 0x7e ||
					(setting == SERVER_SETTING_OPENCE_WELCOME_TEXT && value->string[index] == '|'))
				{
					set_error(error, error_size, line, setting == SERVER_SETTING_OPENCE_WELCOME_TEXT ?
						"%s is printable ASCII without |%s" : "%s is printable ASCII%s", description->key, NULL);
					return 0;
				}
			}
			snprintf(welcome, size, "%s", value->string);
		}
		else
		{
			char *path = setting == SERVER_SETTING_PLAYLIST ? settings->playlist : settings->playlist_environment;

			/* (HALO_DEDICATED may have been anything, even nothing) */
			if (setting == SERVER_SETTING_PLAYLIST ? !server_settings_path_valid(value->string) :
				strlen(value->string) >= SERVER_SETTINGS_PATH_SIZE)
			{
				set_error(error, error_size, line, "%s is not a path in the data folder%s", description->key, NULL);
				return 0;
			}
			snprintf(path, SERVER_SETTINGS_PATH_SIZE, "%s", value->string);
		}
		break;
	}
	settings->set[setting] = 1;
	return 1;
}

static int settings_key(void *context, int line, const char *key, const struct toml_value *value, char *error,
	int error_size)
{
	struct server_settings *settings = (struct server_settings *)context;
	int setting = server_settings_find(key);

	if (setting < 0)
	{
		set_error(error, error_size, line, "no setting %s (server/docs/settings.md)%s", key, NULL);
		return 0;
	}
	if (settings->set[setting])
	{
		set_error(error, error_size, line, "%s a second time%s", key, NULL);
		return 0;
	}
	return setting_value(setting, value, line, settings, error, error_size);
}

int server_settings_parse(const char *text, size_t length, struct server_settings *settings, char *error,
	int error_size)
{
	memset(settings, 0, sizeof(*settings));
	if (!toml_each(text, length, SERVER_SETTINGS_TEXT_SIZE, settings_key, settings, error, error_size))
	{
		memset(settings, 0, sizeof(*settings));
		return 0;
	}
	return 1;
}

int server_settings_value_parse(int setting, const char *text, struct server_settings *settings, char *error,
	int error_size)
{
	struct toml_value value;
	const struct server_setting *description;

	if (setting < 0 || setting >= SERVER_SETTINGS || !text)
		return 0;
	description = &server_settings_table[setting];
	memset(&value, 0, sizeof(value));
	if (description->kind == SERVER_FIELD_STRING)
	{
		/* (a command's word is the string itself) */
		if (strlen(text) >= sizeof(value.string))
		{
			set_error(error, error_size, 0, "%s is too long%s", description->key, NULL);
			return 0;
		}
		value.kind = TOML_STRING;
		snprintf(value.string, sizeof(value.string), "%s", text);
	}
	else
	{
		const char *end;

		if (!strcmp(text, "on") || !strcmp(text, "yes"))
			text = "true";
		else if (!strcmp(text, "off") || !strcmp(text, "no"))
			text = "false";
		if (!toml_value(text, text + strlen(text), &value, &end, 0, error, error_size))
			return 0;
		if (*end || value.kind == TOML_STRING)
		{
			set_error(error, error_size, 0, "%s is %s", description->key, description->kind == SERVER_FIELD_BOOLEAN ?
				"true or false" : "a whole number");
			return 0;
		}
	}
	return setting_value(setting, &value, 0, settings, error, error_size);
}

int server_settings_format(const struct server_settings *settings, char *out, size_t size)
{
	size_t length = 0;
	int setting;

	if (!size)
		return -1;
	out[0] = 0;
	if (!append(out, size, &length,
		"# The dedicated server's settings (server/docs/settings.md), written by the server: the\n"
		"# web admin page's and sv_set's. A setting in the server's environment wins over this file.\n", NULL, NULL))
	{
		return -1;
	}
	for (setting = 0; setting < SERVER_SETTINGS; setting++)
	{
		const struct server_setting *description = &server_settings_table[setting];
		/* (a string's every character may be escaped) */
		char value[2 * SERVER_SETTINGS_CE_WELCOME_SIZE + 8];

		if (!settings->set[setting])
			continue;
		if (description->kind == SERVER_FIELD_INTEGER)
			snprintf(value, sizeof(value), "%d", settings->values[setting]);
		else if (description->kind == SERVER_FIELD_BOOLEAN)
			snprintf(value, sizeof(value), "%s", settings->values[setting] ? "true" : "false");
		else if (!quoted(setting == SERVER_SETTING_NAME ? settings->name : setting == SERVER_SETTING_PLAYLIST ?
			settings->playlist : setting == SERVER_SETTING_WELCOME ? settings->welcome :
			setting == SERVER_SETTING_CE_WELCOME ? settings->ce_welcome :
			setting == SERVER_SETTING_OPENCE_WELCOME_TEXT ? settings->opence_welcome_text : settings->playlist_environment,
			value, sizeof(value)))
		{
			return -1;
		}
		if (!append(out, size, &length, "%s = %s\n", description->key, value))
			return -1;
	}
	return (int)length;
}
