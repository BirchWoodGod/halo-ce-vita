/*
SERVER_COMMANDS.C

The dedicated server's commands (server/docs/admin.md), named after Halo
PC's dedicated server's where it had one: sv_status, sv_players, sv_kick,
sv_ban, sv_unban, sv_banlist, sv_map, sv_maps, sv_mapcycle,
sv_mapcycle_next, sv_end_game, sv_maxplayers, sv_name, and help (and the
console's own sv_admin_* commands, which server_control.c runs: they are
listed here, and refused anywhere else).

They come from three places, and run here, on the game's main thread, each
frame (dedicated.c), whichever thread they came in on:
  - the startup commands (HALO_DEDICATED_COMMANDS: a file in the data
    folder, a command a line), run once the server first hosts, their
    output in the log;
  - the server's console (its standard input) and its control API (HTTP,
    off unless HALO_DEDICATED_CONTROL is set), which the server program's
    control unit reads on a thread of its own and queues
    (server/platform/server_control.c): the server program's alone
    (HALO_SERVER), not the game's own dedicated mode.
Every command from the console or the control API is logged, with where it
came from (which of the API's credentials), before it runs.

They do what the game's own protocol does: a player kicked or banned is
refused (_message_server_machine_rejected) and dropped, as the game drops a
cheater; a ban is a line in bans.txt, which every join is checked against
(network_distributed.c), by the machine's hardware id and its address; a
map is changed by ending the game and setting the next, as the playlist
does. No message of the protocol is new or changed. Nothing here shows a
player's address.

sv_password is not here: a join request (message_client_join_game_request)
has no password a player could type in, its join token is the game's own,
and no build asks a player for one, so a join password would be a protocol
change.
*/

#ifdef HALO_GAME_BROWSER

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_server_manager.h"
#include "halo_map_families.h"
#include "halo_port_features.h" /* HALO_MCC */
#include "mcc_cache.h"
#include "mcc_maps.h"
#ifdef HALO_MAP_LIST
#include "halo_map_packs.h"
#endif
#include "../../../linux/host/command_line.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_matchmaking.h"
#include "delta.h"
#ifdef HALO_SERVER
/* (the server program's control unit, built with the host's ABI: plain
types only) */
#include "../../../linux/host/server_control.h"
#endif
#include "../../../linux/host/server_admin.h"
#include "../../../linux/host/server_conduct.h"
#include "../../../linux/host/server_votes.h"
#include "lua_sapp.h"
#include "../../../linux/host/server_config.h"
#include "../../../linux/host/server_moderation.h"
#include "../../../linux/src/server_names.h"
#include "../../../linux/game/content_map_header.h"
#include "../../../linux/game/game_assets.h"
#include "host_evidence.h"
/* (the Steam link and Workshop downloads: plain types) */
#include "../../../linux/src/steam_client_bridge.h"
#ifdef HALO_SERVER
#include "../../../linux/host/server_bans.h"
#include "../../../linux/host/server_reports.h"
#include "../../../linux/host/server_delta_only.h"
#include "../../../linux/host/server_ban_file.h"
#include "../../../linux/host/server_shared_bans.h"
#include "../../../linux/host/server_identity.h"
#include "../../../linux/host/server_combat.h"
#endif
#include "cache_files.h"
#include "shadowrun_layouts.h" /* port: port/common/modes/shadowrun/game/shadowrun_layouts.c */
#include "shadowrun_mode.h"
#ifdef HALO_HALO2
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c */
#include "../../../linux/src/halo2_files.h"
#endif

#include "../../../linux/game/content_sha256.h"
#include "../../../linux/src/port_config.h"
#include "../../../linux/src/posix.h"
#include "chat.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "halo_port_features.h"
#if HALO_MPBOTS
#include "mpbots.h"
#endif

void platform_log(const char *format, ...);
/* (cseries_windows.c's: the game's clock, in milliseconds) */
unsigned long system_milliseconds(void);
/* (the platform layer's, platform.h: a folder's files by Xbox path) */
void *platform_find_open(const char *xbox_pattern);
int platform_find_next(void *find, char *name, unsigned long size);
void platform_find_close(void *find);

#ifndef HALO_SERVER
/* (the game's own dedicated mode, HALO_DEDICATED in the game: no roles,
audit, link or Delta Control, only the startup commands, the owner's) */
#define server_command_permission(line, changes) ((void)(line), *(changes) = 0, 0u)
#define server_audit(via, actor, role, action, target, reason, ok, detail) ((void)0)
#define server_roles_actor_allowed(actor, retry_after) ((void)(actor), (void)(retry_after), 1)
#define server_role_name(role) ((void)(role), "owner")
#define server_roles_start() ((void)0)
#define server_moderation_update() ((void)0)
#define server_moderation_notice(machine, warning, title, text) ((void)(machine), FALSE)
#define server_moderation_machine_key(machine, key) ((void)(machine), (void)(key), FALSE)
#define server_moderation_machine_profile(machine, local, handle, size, platform, role) \
	((void)(machine), (void)(local), (void)(handle), (void)(size), (void)(platform), (void)(role), FALSE)
#define server_roles_key_role(key, permissions, who, who_size) 0
#endif

/* (text chat's: port/linux/game/chat.h, port/linux/src/delta_chat_game.h) */
#ifdef HALO_GAME_BROWSER
int chat_server_say(char const *text);
void chat_host_set(int mode, int filter);
int chat_host_mode(void);
int chat_host_filter(void);
void chat_host_set_welcome(char const *text);
char const *chat_host_welcome(void);
void delta_peer_game_chat_mute(int machine_index, int mute, int minutes);
int delta_peer_game_chat_muted(int machine_index);
int delta_peer_game_chat_capable(int machine_index, int kind);
int chat_host_notice(int machine_index, char const *text);
#endif


/* ---------- constants */

enum
{
	/* a command's output, at most (a full server's sv_players fits) */
	OUTPUT_SIZE = 64 * 1024,
	/* the startup commands, at most */
	MAXIMUM_STARTUP_COMMANDS = 64,
	/* the bans sv_banlist lists, at most */
	MAXIMUM_LISTED_BANS = 500,
	/* the maps sv_maps lists, at most */
	MAXIMUM_LISTED_MAPS = 512,
	/* the blocked names list file, at most */
	NAMES_FILE_SIZE = 64 * 1024,
	/* how often the players' names are looked at, and how long a player with a
	blocked name has to read the warning before they are kicked */
	NAMES_CHECK_MILLISECONDS = 500,
	NAMES_KICK_DELAY_MILLISECONDS = 3000,
	/* reserved_names.txt's names, at most, and the file */
	RESERVED_NAMES_KEPT = 64,
	RESERVED_NAMES_FILE_SIZE = 4096,
};

/* (network_server_manager_internal.h's) */
word network_game_server_get_state(struct network_game_server *server, short *state_data);
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* (network_distributed.c's: the host's bans, bans.txt) */
long distributed_player_ping(short player_index);
void network_distributed_ban_until(long machine_index, unsigned long address, char const *names, char const *reason,
	unsigned long until);
void network_distributed_ban_games(long machine_index, unsigned long address, char const *names, char const *reason,
	long games);
long network_distributed_ban_entry_games(long index);
boolean network_distributed_ban_entry(long index, char *when, long when_size, char *hardware_id, long hardware_id_size,
	char *players, long players_size, char *reason, long reason_size, unsigned long *until);
boolean network_distributed_unban(long index);
/* (the host's rules': port/linux/game/host_rules.h) */
void host_rules_set_joins_locked(boolean locked);
boolean host_rules_joins_locked(void);
boolean host_rules_lock_has_players(void);
boolean host_rules_host_late_join_hold(void);
/* (network_distributed.c's: an account's ban, docs/delta/control.md "Shared ban
lists") */
boolean network_distributed_ban_account(char const *account, char const *handle, char const *reason,
	unsigned long until);
/* (network_distributed.c's: bans.txt's name rules, and its comments) */
boolean network_distributed_name_banned(unsigned int const *name, int count, char *rule, long rule_size);
boolean network_distributed_ban_comment(char const *text);
#ifdef HALO_GAME_BROWSER
/* (delta_peer_game.c's: MOD_STATE told again, the lock in it) */
void delta_peer_game_moderation_roles_changed(void);
#endif
/* (team changes': port/linux/game/team_change.h) */
int team_change_move(long list_index, short team, char *text, int size);
/* (the version: server_platform.c's, updater.c's in the game) */
const char *updater_version(void);
#ifdef HALO_SERVER
/* whether people can join (server_platform.c) */
int server_platform_reach(char *text, int size, int json);
#endif
char const *cache_files_map_directory(void);
boolean cache_files_map_host_refused(char const *map_name, char *message, long size);

/* ---------- constants */

/* the tasks help lists the commands by, in its order (help_groups[]);
HELP_GROUP_HELP's are in no list (help itself, and the control API's own
commands, which help <command> still explains) */
enum
{
	HELP_GROUP_HELP,
	HELP_GROUP_PLAYERS,
	HELP_GROUP_MODERATION,
	HELP_GROUP_MESSAGES,
	HELP_GROUP_MAPS,
	HELP_GROUP_PLAYLISTS,
	HELP_GROUP_GAMETYPES,
	HELP_GROUP_WORKSHOP,
	HELP_GROUP_SETTINGS,
	HELP_GROUP_ACCESS,
	NUMBER_OF_HELP_GROUPS
};

/* ---------- structures */

struct server_command
{
	char const *name;
	char const *usage;
	char const *help;
	/* its words, with its name */
	short minimum_words;
	short maximum_words;
	/* only while the server hosts a game */
	boolean needs_game;
	boolean (*execute)(struct command_line const *line, boolean json, struct command_output *output);
	/* the task help lists it under, and a line that runs it */
	short help_group;
	char const *example;
};

/* a task of help's: the word that lists it alone (help moderation), and
its heading */
struct help_group
{
	char const *word;
	char const *heading;
};

/* a player of the server's game, as the commands show it */
struct server_player
{
	/* its number in sv_players (from 1: its slot in the game) */
	long number;
	char name[NETWORK_GAME_SERVER_NAME_TEXT_SIZE];
	long machine_index;
	long controller_index;
	long team_index;
	boolean scored;
	long score;
	long ping;
};

/* ---------- prototypes */

static boolean command_help(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_status(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_players(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_evidence(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_kick(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_ban(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_unban(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_banlist(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_map(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_mapcycle(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_mapcycle_next(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_end_game(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_maxplayers(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_name(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_name_filter(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_maps(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_console_only(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_warn(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_say(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_chat(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_welcome(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_mute(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_unmute(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_op(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_deop(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_ops(struct command_line const *line, boolean json, struct command_output *output);
static int server_ops_chat_check(int machine_index, int slot, char const *text, int length);
static void server_ops_update(void);
static boolean command_team(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_lock(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_unlock(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_ban_account(struct command_line const *line, boolean json, struct command_output *output);
#ifdef HALO_SERVER
static boolean command_reports(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_report_close(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_ban_lists(struct command_line const *line, boolean json, struct command_output *output);
#endif
static boolean command_steam_link(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_steam_unlink(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_workshop_get(struct command_line const *line, boolean json, struct command_output *output);
static void steam_update(void);
static void note_target(char const *target, char const *reason);
static void log_output(char const *output);
static char const *actor_display(void);
#ifdef HALO_SERVER
static boolean command_mod_list(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_mod_add(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_mod_remove(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_link(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_unlink(struct command_line const *line, boolean json, struct command_output *output);
static boolean command_link_status(struct command_line const *line, boolean json, struct command_output *output);
#endif

/* ---------- globals */

static struct server_command const server_commands[] =
{
	{ "help", "help [task|command]", "Lists the commands by task, a task's alone (players, moderation, messages, "
		"maps, playlists, gametypes, workshop, settings, access), or what one command does.", 1, 2, FALSE,
		command_help, HELP_GROUP_HELP,
		"help moderation" },
	{ "sv_help", "sv_help [task|command]", "The same as help.", 1, 2, FALSE, command_help, HELP_GROUP_HELP,
		"sv_help sv_kick" },
	{ "sv_steam_link", "sv_steam_link [cancel]", "Links a Steam account for Workshop downloads: prints a QR code to "
		"scan with the Steam app (Steam Guard), and its address. The server never sees a password.", 1, 2, FALSE,
		command_steam_link, HELP_GROUP_WORKSHOP, "sv_steam_link" },
	{ "sv_steam_unlink", "sv_steam_unlink", "Forgets the Steam account here and revokes it at Steam. Maps already "
		"downloaded keep working.", 1, 1, FALSE, command_steam_unlink, HELP_GROUP_WORKSHOP, "sv_steam_unlink" },
	{ "sv_workshop_get", "sv_workshop_get <item id>", "Downloads an MCC Workshop item (its id from its Steam page) "
		"into the server's data folder; its maps then go in sv_mapcycle_add as mcc_maps\\<id>\\<map>.", 2, 2, FALSE,
		command_workshop_get, HELP_GROUP_WORKSHOP, "sv_workshop_get 1234567890" },
	{ "sv_status", "sv_status", "The server: its name, game, version, map and game type, players and uptime.", 1, 1, FALSE,
		command_status, HELP_GROUP_PLAYERS, "sv_status" },
	{ "sv_players", "sv_players", "The players: number, name, team, score, ping and hardware id.", 1, 1, FALSE,
		command_players, HELP_GROUP_PLAYERS, "sv_players" },
	{ "sv_evidence", "sv_evidence [player]", "What the server refused of each player's machine this game: "
		"movement and vehicle predictions out of bounds, hit reports that failed validation, windows its clock ran "
		"fast. Evidence for moderators, never a verdict: a bad connection makes some too.", 1, 2, FALSE,
		command_evidence, HELP_GROUP_MODERATION, "sv_evidence 3" },
	{ "sv_warn", "sv_warn <player> <reason>", "Warns a player: their game shows the reason, if it is a "
		"ChupathingyCE game (Delta Peer); the warning is in the audit file either way.", 3, 3, TRUE, command_warn,
		HELP_GROUP_MODERATION, "sv_warn 3 Please keep it friendly" },
	{ "sv_say", "sv_say <text>", "A server message: a line in the chat of every ChupathingyCE player (in quotes for "
		"more than a word). OpenCE players do not see it.", 2, 2, TRUE, command_say,
		HELP_GROUP_MESSAGES, "sv_say \"Next map in two minutes\"" },
	{ "sv_chat", "sv_chat [on|team|off]", "Shows or sets the players' text chat: on, team lines alone, or off; saved "
		"in admin/settings.toml.", 1, 2, FALSE, command_chat, HELP_GROUP_MESSAGES, "sv_chat team" },
	{ "sv_welcome", "sv_welcome [text|off]", "Shows or sets the welcome: a server message each Chupathingy player "
		"gets in their chat as they join (every player, with sv_set welcome_everyone true); off for none. Saved in "
		"admin/settings.toml.", 1, 2, FALSE, command_welcome,
		HELP_GROUP_MESSAGES, "sv_welcome \"Welcome! Be nice, have fun.\"" },
	{ "sv_mute", "sv_mute <player> [minutes]", "Stops passing on a player's chat lines, until they leave or for a "
		"while; their game is told. Server messages still reach them.", 2, 3, TRUE, command_mute,
		HELP_GROUP_MODERATION, "sv_mute 3 10" },
	{ "sv_unmute", "sv_unmute <player>", "Passes a muted player's chat lines on again.", 2, 2, TRUE, command_unmute,
		HELP_GROUP_MODERATION, "sv_unmute 3" },
	{ "sv_op", "sv_op <player>", "Makes a player an OP, with a code of their own said in the answer (from the "
		"control panel or its API alone). They say !op <code> in the chat after joining; their chat then runs !kick, "
		"!ban, !mute and !unmute with a moderator's role, and their lines show [OP]. Again for an OP: a new code.",
		2, 2, TRUE, command_op, HELP_GROUP_MODERATION, "sv_op 3" },
	{ "sv_deop", "sv_deop <#number|name|player>", "Takes an OP out of ops.txt (#number from sv_ops, their name, or "
		"a player in the game).", 2, 2, FALSE, command_deop, HELP_GROUP_MODERATION, "sv_deop #0" },
	{ "sv_ops", "sv_ops", "The OPs of ops.txt, and who is signed in.", 1, 1, FALSE, command_ops,
		HELP_GROUP_MODERATION, "sv_ops" },
	{ "sv_kick", "sv_kick <player> [reason]", "Drops a player (a number from sv_players, or a name) and every "
		"player of their machine. They may join again.", 2, 3, TRUE, command_kick,
		HELP_GROUP_MODERATION, "sv_kick \"Master Chief\" spawn camping" },
	{ "sv_team", "sv_team <player> <red|blue>", "Moves a player to a team in a team game: they respawn on it at "
		"once, with no penalty (as changing teams does), whatever the team_change setting says.", 3, 3, TRUE,
		command_team, HELP_GROUP_PLAYERS, "sv_team 3 blue" },
	{ "sv_ban", "sv_ban <player> [duration] [reason]", "Drops a player and keeps their machine out (by its "
		"hardware id and address, and the Delta accounts and device its game proved, in bans.txt), for ever, for a "
		"while (30m, 2h, 7d, 1d12h) or for a number of games (3g: the next three; again adds to what's left).", 2, 4,
		TRUE,
		command_ban, HELP_GROUP_MODERATION, "sv_ban 3 2h cheating" },
#ifdef HALO_SERVER
	{ "sv_ban_shared", "sv_ban_shared <player> [duration] [reason]", "Bans as sv_ban does, and in the bans file this "
		"server shares with others (HALO_DEDICATED_SHARED_BANS), so every server reading it keeps the machine out.",
		2, 4, TRUE, command_ban, HELP_GROUP_MODERATION, "sv_ban_shared 3 forever cheating" },
#endif
	{ "sv_unban", "sv_unban <ban>", "Takes a ban (its number in sv_banlist) out of bans.txt; a shared list's ban "
		"(S and its digits in sv_banlist) lets that player in on this server alone; a shared bans file's (G and its "
		"digits) is lifted on every server reading the file.", 2, 2, FALSE, command_unban,
		HELP_GROUP_MODERATION, "sv_unban 1" },
	{ "sv_banlist", "sv_banlist", "The bans in bans.txt: number, when, hardware id, players, how long; then the shared "
		"lists' (S and the first 8 digits of each ref), with their list and the server that banned.", 1, 1, FALSE,
		command_banlist, HELP_GROUP_MODERATION, "sv_banlist" },
	{ "sv_ban_account", "sv_ban_account <account> [duration] [reason]", "Bans a Delta account (32 hex digits, from a "
		"report or sv_players) that need not be in the game, for ever or for a while: a bans.txt line with only its "
		"account.", 2, 4, FALSE, command_ban_account,
		HELP_GROUP_MODERATION, "sv_ban_account 0123456789abcdef0123456789abcdef 7d cheating" },
	{ "sv_lock", "sv_lock", "Locks joins: no new players until sv_unlock (those in the game stay). The game list "
		"shows it. It ends by itself once the server has been empty for 10 seconds, and isn't kept across a restart.",
		1, 1, FALSE, command_lock, HELP_GROUP_PLAYERS, "sv_lock" },
	{ "sv_unlock", "sv_unlock", "Unlocks joins.", 1, 1, FALSE, command_unlock, HELP_GROUP_PLAYERS, "sv_unlock" },
#ifdef HALO_SERVER
	{ "sv_reports", "sv_reports [all]", "Players' reports of other players: the open ones, newest first (all: the "
		"closed ones too), with the server's refusals of the reported player then.", 1, 2, FALSE, command_reports,
		HELP_GROUP_MODERATION, "sv_reports all" },
	{ "sv_report_close", "sv_report_close <number>", "Closes a report (its number in sv_reports).", 2, 2, FALSE,
		command_report_close, HELP_GROUP_MODERATION, "sv_report_close 2" },
	{ "sv_ban_lists", "sv_ban_lists", "The shared ban lists this server takes (picked on the site's My servers) and "
		"whether it shares its own bans (ban_share).", 1, 1, FALSE, command_ban_lists,
		HELP_GROUP_MODERATION, "sv_ban_lists" },
	{ "sv_history", "sv_history <player|name|hwid|addr#tag>", "Every name a machine used here, and every machine a "
		"name was used from, by hardware id or address (join_history.txt, with join_history on). Addresses show as "
		"tags.", 2, 2, FALSE, server_identity_command_history, HELP_GROUP_MODERATION, "sv_history ifty" },
#endif
	{ "sv_map", "sv_map <map> <game type>", "Plays a map (bloodgulch, a Custom Edition map as name@ce, a HaloMD map as "
		"name@md, a Halo PC map as name@pc, an Xbox map pack's as name@pack: wizard@cex) and game type (slayer, ctf, "
		"...) now; then the playlist goes on.", 3, 3, FALSE, command_map, HELP_GROUP_MAPS, "sv_map bloodgulch ctf" },
	{ "sv_maps", "sv_maps", "The maps this server can play (its multiplayer maps: Xbox, name@ce, name@md, name@pc, "
		"the Xbox map packs' name@pack) and "
		"the game types sv_map takes.", 1, 1, FALSE, command_maps, HELP_GROUP_MAPS, "sv_maps" },
	{ "sv_mapcycle", "sv_mapcycle", "The playlist, and which entry is played.", 1, 1, FALSE, command_mapcycle,
		HELP_GROUP_MAPS, "sv_mapcycle" },
	{ "sv_mapcycle_next", "sv_mapcycle_next", "Skips to the playlist's next entry now.", 1, 1, TRUE,
		command_mapcycle_next, HELP_GROUP_MAPS, "sv_mapcycle_next" },
	{ "sv_end_game", "sv_end_game", "Ends the game in progress (its carnage report shows, then the next entry).",
		1, 1, TRUE, command_end_game, HELP_GROUP_MAPS, "sv_end_game" },
	{ "sv_maxplayers", "sv_maxplayers [count]", "Shows or sets the most players a game takes (from the next "
		"lobby, or the lobby now), saved in admin/settings.toml unless the environment sets it.", 1, 2, FALSE,
		command_maxplayers, HELP_GROUP_SETTINGS, "sv_maxplayers 12" },
	{ "sv_name", "sv_name [name]", "Shows or sets the server's name on the lists (15 characters at most), saved in "
		"admin/settings.toml unless the environment sets it.", 1, 2, FALSE,
		command_name, HELP_GROUP_SETTINGS, "sv_name \"My Server\"" },
	{ "sv_name_filter", "sv_name_filter [0|1]", "Shows or sets whether players with a blocked name (blocked_names.txt "
		"in the data folder) are warned and kicked; saved in admin/settings.toml.", 1, 2, FALSE, command_name_filter,
		HELP_GROUP_MODERATION, "sv_name_filter 1" },
	/* (the playlists, game types and settings: server_admin.c) */
	{ "sv_playlists", "sv_playlists", "The playlists: the server's own (playlists/) and those made here "
		"(admin/playlists/), and which is played.", 1, 1, FALSE, server_admin_playlists,
		HELP_GROUP_PLAYLISTS, "sv_playlists" },
	{ "sv_playlist", "sv_playlist <name>", "A playlist's games, and any that cannot be played.", 2, 2, FALSE,
		server_admin_playlist, HELP_GROUP_PLAYLISTS, "sv_playlist free_for_all" },
	{ "sv_playlist_new", "sv_playlist_new <name> [from]", "Makes a playlist, empty or a copy of another.", 2, 3, FALSE,
		server_admin_playlist_new, HELP_GROUP_PLAYLISTS, "sv_playlist_new weekend free_for_all" },
	{ "sv_playlist_add", "sv_playlist_add <name> <map> <game type> [position]", "Adds a game to a playlist (at the "
		"end, or at a position).", 4, 5, FALSE, server_admin_playlist_add,
		HELP_GROUP_PLAYLISTS, "sv_playlist_add weekend sidewinder ctf" },
	{ "sv_playlist_remove", "sv_playlist_remove <name> <number>", "Takes a game out of a playlist.", 3, 3, FALSE,
		server_admin_playlist_remove, HELP_GROUP_PLAYLISTS, "sv_playlist_remove weekend 2" },
	{ "sv_playlist_move", "sv_playlist_move <name> <from> <to>", "Moves a playlist's game to another position.",
		4, 4, FALSE, server_admin_playlist_move, HELP_GROUP_PLAYLISTS, "sv_playlist_move weekend 5 1" },
	{ "sv_playlist_delete", "sv_playlist_delete <name>", "Deletes a playlist made here (never the server's own).",
		2, 2, FALSE, server_admin_playlist_delete, HELP_GROUP_PLAYLISTS, "sv_playlist_delete weekend" },
	{ "sv_playlist_use", "sv_playlist_use <name>", "Plays a playlist from the next game (in the lobby, now), and "
		"keeps it across restarts.", 2, 2, FALSE, server_admin_playlist_use,
		HELP_GROUP_PLAYLISTS, "sv_playlist_use weekend" },
	{ "sv_playlist_save", "sv_playlist_save <name>", "Saves a playlist's whole file (the control API's: POST "
		"/v1/file).", 2, 2, FALSE, server_admin_playlist_save, HELP_GROUP_HELP, "sv_playlist_save weekend" },
	{ "sv_mapcycle_add", "sv_mapcycle_add <map> <game type>", "Adds a game to the end of the playlist played (saved "
		"in admin/playlists).", 3, 3, FALSE, server_admin_mapcycle_add,
		HELP_GROUP_PLAYLISTS, "sv_mapcycle_add hangemhigh slayer" },
	{ "sv_mapcycle_del", "sv_mapcycle_del <number>", "Takes a game out of the playlist played (saved in "
		"admin/playlists).", 2, 2, FALSE, server_admin_mapcycle_del, HELP_GROUP_PLAYLISTS, "sv_mapcycle_del 4" },
	{ "sv_gametypes", "sv_gametypes", "The game types: the built-ins and the files in admin/gametypes.", 1, 1, FALSE,
		server_admin_gametypes, HELP_GROUP_GAMETYPES, "sv_gametypes" },
	{ "sv_gametype", "sv_gametype <name>", "A game type's settings.", 2, 2, FALSE, server_admin_gametype,
		HELP_GROUP_GAMETYPES, "sv_gametype slayer" },
	{ "sv_gametype_new", "sv_gametype_new <name> <base>", "Makes a game type file from a built-in or another.",
		3, 3, FALSE, server_admin_gametype_new, HELP_GROUP_GAMETYPES, "sv_gametype_new snipers slayer" },
	{ "sv_gametype_set", "sv_gametype_set <name> <setting> <value>", "Changes a game type file's setting "
		"(sv_gametype lists them).", 4, 4, FALSE, server_admin_gametype_set,
		HELP_GROUP_GAMETYPES, "sv_gametype_set snipers score_limit 25" },
	{ "sv_gametype_delete", "sv_gametype_delete <name>", "Deletes a game type file no playlist plays.", 2, 2, FALSE,
		server_admin_gametype_delete, HELP_GROUP_GAMETYPES, "sv_gametype_delete snipers" },
	{ "sv_gametype_save", "sv_gametype_save <name>", "Saves a game type's whole file (the control API's: POST "
		"/v1/file).", 2, 2, FALSE, server_admin_gametype_save, HELP_GROUP_HELP, "sv_gametype_save snipers" },
	{ "sv_settings", "sv_settings", "The settings: each one's value, and where it comes from.", 1, 1, FALSE,
		server_admin_settings, HELP_GROUP_SETTINGS, "sv_settings" },
	{ "sv_set", "sv_set <setting> <value>", "Changes a setting and saves it (admin/settings.toml).", 3, 3, FALSE,
		server_admin_set, HELP_GROUP_SETTINGS, "sv_set postgame_seconds 15" },
#ifdef HALO_SERVER
	/* (Delta Control's roles: server/docs/moderation.md) */
	{ "sv_mod_list", "sv_mod_list", "Everyone with a role here and where it comes from: the moderators file, "
		"the control panel's accounts (bound to a game or not) and the site's profiles (capped by "
		"HALO_DEDICATED_LINK_ROLE; cached while the site cannot be reached).", 1, 1, FALSE, command_mod_list,
		HELP_GROUP_ACCESS, "sv_mod_list" },
	{ "sv_mod_add", "sv_mod_add <player|key|account> <role> [name]", "Gives a player (once their game has proved "
		"its moderator key or their Delta profile: sv_players), a moderator key or a Delta account (32 hex digits) a "
		"role: moderator, admin or owner (moderators.txt).", 3, 4, FALSE, command_mod_add,
		HELP_GROUP_ACCESS, "sv_mod_add 3 moderator" },
	{ "sv_mod_remove", "sv_mod_remove <key|name>", "Takes a moderator out of moderators.txt.", 2, 2, FALSE,
		command_mod_remove, HELP_GROUP_ACCESS, "sv_mod_remove grif" },
	{ "sv_link", "sv_link", "Links the server to an account on the Chupathingy site (Delta Control): prints a "
		"link to open there, signed in.", 1, 1, FALSE, command_link, HELP_GROUP_SETTINGS, "sv_link" },
	{ "sv_unlink", "sv_unlink", "Unlinks the server from the Chupathingy site: its credential stops working.", 1, 1,
		FALSE, command_unlink, HELP_GROUP_SETTINGS, "sv_unlink" },
	{ "sv_link_status", "sv_link_status", "Whether the server is linked to the Chupathingy site, and to whom.", 1, 1,
		FALSE, command_link_status, HELP_GROUP_SETTINGS, "sv_link_status" },
#endif
	/* (the console's own: server_control.c runs them before they get here) */
	{ "sv_admin_list", "sv_admin_list", "The control API's credentials (console only).", 1, 1, FALSE,
		command_console_only, HELP_GROUP_ACCESS, "sv_admin_list" },
	{ "sv_admin_add", "sv_admin_add <name>", "Makes another credential, a token of its own for one admin, and "
		"prints its token once (console only).", 2, 2, FALSE, command_console_only,
		HELP_GROUP_ACCESS, "sv_admin_add discord-bot" },
	{ "sv_admin_rotate", "sv_admin_rotate <name>", "Gives a credential a new token, printed once; the old one and its "
		"web sessions stop working (console only).", 2, 2, FALSE, command_console_only,
		HELP_GROUP_ACCESS, "sv_admin_rotate admin" },
	{ "sv_admin_remove", "sv_admin_remove <name>", "Takes a credential out; its token and web sessions stop "
		"working (console only).", 2, 2, FALSE, command_console_only,
		HELP_GROUP_ACCESS, "sv_admin_remove discord-bot" },
	{ "sv_account_list", "sv_account_list", "The control panel's accounts (console only).", 1, 1, FALSE,
		command_console_only, HELP_GROUP_ACCESS, "sv_account_list" },
	{ "sv_account_invite", "sv_account_invite <role>", "An invitation for a new account of a role, printed once "
		"(console only).", 2, 2, FALSE, command_console_only, HELP_GROUP_ACCESS, "sv_account_invite moderator" },
	{ "sv_account_role", "sv_account_role <name> <role>", "Changes an account's role (console only).", 3, 3, FALSE,
		command_console_only, HELP_GROUP_ACCESS, "sv_account_role grif admin" },
	{ "sv_account_remove", "sv_account_remove <name>", "Takes an account out; its sessions end (console only).",
		2, 2, FALSE, command_console_only, HELP_GROUP_ACCESS, "sv_account_remove grif" },
	{ "sv_account_reset", "sv_account_reset <name>", "A code to set an account's password again (and turn off its "
		"second factor), printed once (console only).", 2, 2, FALSE, command_console_only,
		HELP_GROUP_ACCESS, "sv_account_reset grif" },
	{ "sv_account_setup", "sv_account_setup", "A new setup code for the first owner's account, while there is none "
		"(console only).", 1, 1, FALSE, command_console_only, HELP_GROUP_ACCESS, "sv_account_setup" },
	{ "sv_setup_start", "sv_setup_start", "Starts hosting a server that waits for its first-run setup, with the "
		"settings it has (the console, or chupathingyce-server cmd sv_setup_start).", 1, 1, FALSE,
		command_console_only, HELP_GROUP_ACCESS, "sv_setup_start" },
};

static struct help_group const help_groups[NUMBER_OF_HELP_GROUPS] =
{
	{ "help", "Help" },
	{ "players", "Players" },
	{ "moderation", "Moderation" },
	{ "messages", "Messages and chat" },
	{ "maps", "Maps" },
	{ "playlists", "Playlists (the server's own in playlists/, yours in admin/playlists/)" },
	{ "gametypes", "Game types (the built-ins, and yours: a file each in admin/gametypes/)" },
	{ "workshop", "Steam Workshop maps" },
	{ "settings", "Settings and the site link" },
	{ "access", "People who run the server: roles, and the control panel's accounts and tokens" },
};

/* the game types sv_map takes (game_engine_get_variant_by_name's) */
static char const *const server_game_types[] =
{
	"slayer", "team_slayer", "ctf", "ironctf", "king", "team_king", "oddball", "team_oddball", "race",
	"team_race", "rally", "elimination", "stalker", "accumulation", "bomb", "grifball",
	"grifball_open_pitch",
};

static char server_command_output[OUTPUT_SIZE];

/* who runs a command (its source), and the permissions they have */
struct command_actor
{
	/* console, startup, api, web, game, site */
	char const *via;
	/* who: the source's rest ("alice 1a2b3c4d", "Odb718 1a2b3c4d") */
	char const *name;
	int role;
	unsigned int permissions;
};

static struct
{
	struct command_actor const *actor;
	/* the command running's payload (a file's text the API brought) */
	char const *payload;
	/* what it was done to, and why, for the audit (the commands set them) */
	char target[96];
	char reason[COMMAND_LINE_REASON_SIZE];
	/* the answer says a secret (sv_op's code): the audit keeps none of it */
	boolean secret;
} server_command_running;

/* the blocked names (sv_name_filter): each player slot's name as it was
last looked at, and a kick waiting for a player who was warned */
static struct
{
	boolean loaded;
	unsigned long check_time;
	struct
	{
		boolean checked;
		long machine_index;
		unsigned int name[32];
		long name_length;
		/* a kick waiting: when (system_milliseconds), 0 none */
		unsigned long kick_time;
	} slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} server_names_globals;

/* the reserved names (server_commands_set_reserved_names): on unless set
off; reserved_names.txt's names, as read; and each player slot's name as
it was last looked at, and a kick waiting for a player who was warned */
static struct
{
	boolean off;
	boolean loaded;
	unsigned long check_time;
	int count;
	char names[RESERVED_NAMES_KEPT][32];
	struct
	{
		boolean checked;
		long machine_index;
		unsigned int name[32];
		long name_length;
		unsigned long kick_time;
	} slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} server_reserved_names;

/* bans.txt's name rules (name=): each player slot's name as it was last
looked at, and a ban that could not drop its machine yet (tried again) */
static struct
{
	unsigned long check_time;
	struct
	{
		boolean checked;
		long machine_index;
		unsigned int name[32];
		long name_length;
		boolean ban_waiting;
	} slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} server_name_bans_globals;

static struct
{
	boolean started;
	boolean startup_run;
	long startup_count;
	unsigned long link_status_time;
	char startup[MAXIMUM_STARTUP_COMMANDS][COMMAND_LINE_MAXIMUM_LENGTH + 1];
} server_commands_globals;

/* ---------- private code */

/* a map as the commands show it: a playlist's path's last part
(levels\test\bloodgulch\bloodgulch: bloodgulch; timberland@ce as it is) */
static char const *map_display_name(
	char const *map)
{
	char const *base = map;
	char const *cursor;

	for (cursor = map; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/')
			base = cursor + 1;
	}
	return base;
}

static char const *state_name(
	short state,
	boolean json)
{
	switch (state)
	{
	case _dedicated_state_lobby: return "lobby";
	case _dedicated_state_loading: return "loading";
	case _dedicated_state_in_game: return json ? "in_game" : "in game";
	case _dedicated_state_postgame: return json ? "postgame" : "carnage report";
	default: return "starting";
	}
}

static boolean hosting(
	void)
{
	return global_network_game_server_get() != NULL;
}

/* whether the server's game is played in teams */
static boolean game_has_teams(
	struct network_game const *game)
{
	return game && game->variant.universal_variant.teams ? TRUE : FALSE;
}

/* the players of the server's game (other machines' only: the server has
none of its own), at most maximum_count; how many */
static long get_players(
	struct server_player *players,
	long maximum_count)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	boolean in_game;
	long count = 0;
	long index;

	if (!game)
		return 0;
	in_game = network_game_server_get_state(server, NULL) != 0 && game_engine_running() && player_data;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && count < maximum_count; index++)
	{
		struct network_player *network_player = &game->players[index];
		struct server_player *player = &players[count];
		long character;

		if (!network_player_is_valid(network_player))
			continue;
		csmemset(player, 0, sizeof(*player));
		player->number = index + 1;
		for (character = 0; character < (long)NUMBEROF(network_player->name) && network_player->name[character] &&
			character < (long)sizeof(player->name) - 1; character++)
		{
			player->name[character] = player_name_character_ascii(network_player->name[character]);
		}
		player->name[character] = 0;
		player->machine_index = network_player->machine_index;
		player->controller_index = network_player->controller_index;
		player->team_index = network_player->team_index;
		player->ping = NONE;
		/* (in a game: the score and ping of the player it made of them) */
		if (in_game)
		{
			struct data_iterator iterator;
			struct player_datum *datum;

			data_iterator_new(&iterator, player_data);
			while ((datum = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				if (datum->quit_out_of_game ||
					datum->network_player_data.machine_index != network_player->machine_index ||
					datum->network_player_data.controller_index != network_player->controller_index)
				{
					continue;
				}
				if (game_engine && game_engine->get_player_score)
				{
					player->scored = TRUE;
					player->score = game_engine->get_player_score(iterator.datum_index, _get_score_individual);
				}
				player->team_index = datum->team_index;
				player->ping = distributed_player_ping((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index));
#ifdef HALO_SERVER
				/* (a Custom Edition player's: their client's round trip) */
				if (server_ce_player_ping(iterator.datum_index) != NONE)
					player->ping = server_ce_player_ping(iterator.datum_index);
#endif
				break;
			}
		}
		count++;
	}
	return count;
}

long server_commands_player_rows(
	char *names,
	long name_size,
	long *scores,
	long *pings,
	long *teams,
	long maximum)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = get_players(players, maximum < (long)NUMBEROF(players) ? maximum : (long)NUMBEROF(players));
	long index;

	for (index = 0; index < count; index++)
	{
		snprintf(names + index * name_size, (size_t)name_size, "%s", players[index].name);
		scores[index] = players[index].scored ? players[index].score : 0;
		pings[index] = players[index].ping;
		teams[index] = players[index].team_index;
	}
	return count;
}

/* the player a command names: a number from sv_players, else a name (the
whole name, in either case; else the one name beginning with it); FALSE,
with why in the output, if none or more than one */
static boolean find_player(
	char const *text,
	struct server_player *found,
	struct command_output *output)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = get_players(players, NUMBEROF(players));
	long number;
	long index;
	long whole_count = 0, whole_index = NONE;
	long begins_count = 0, begins_index = NONE;

	if (command_line_integer(text, 1, HALO_PORT_MAXIMUM_NETWORK_PLAYERS, &number))
	{
		for (index = 0; index < count; index++)
		{
			if (players[index].number == number)
			{
				*found = players[index];
				return TRUE;
			}
		}
		command_output_printf(output, "no player is number %ld (sv_players)\n", number);
		return FALSE;
	}
	for (index = 0; index < count; index++)
	{
		int match = command_line_name_match(players[index].name, text);

		if (match == 2)
		{
			whole_count++;
			whole_index = index;
		}
		if (match)
		{
			begins_count++;
			begins_index = index;
		}
	}
	if (whole_count == 1)
	{
		*found = players[whole_index];
		return TRUE;
	}
	if (whole_count > 1)
	{
		command_output_printf(output, "%ld players are named \"%s\": give their number (sv_players)\n", whole_count, text);
		return FALSE;
	}
	if (begins_count == 1)
	{
		*found = players[begins_index];
		return TRUE;
	}
	if (begins_count > 1)
	{
		command_output_printf(output, "%ld players' names begin with \"%s\": give more of it, or their number\n",
			begins_count, text);
		return FALSE;
	}
	command_output_printf(output, "no player's name begins with \"%s\" (sv_players lists the players)\n", text);
	return FALSE;
}

/* a machine's first player: their number in sv_players (and their name,
name may be NULL), or 0 if it has none */
long server_commands_machine_player(
	long machine_index,
	char *name,
	long name_size)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = get_players(players, NUMBEROF(players));
	long index;

	for (index = 0; index < count; index++)
	{
		if (players[index].machine_index != machine_index)
			continue;
		if (name && name_size > 0)
			snprintf(name, (size_t)name_size, "%s", players[index].name);
		return players[index].number;
	}
	return 0;
}

/* the machine of the player numbered so in sv_players, or -1 */
long server_commands_player_machine(
	long number)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = get_players(players, NUMBEROF(players));
	long index;

	for (index = 0; index < count; index++)
	{
		if (players[index].number == number)
			return players[index].machine_index;
	}
	return -1;
}

/* the names of every player of a machine, "a, b" */
static void machine_names(
	long machine_index,
	char *names,
	long size)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = get_players(players, NUMBEROF(players));
	long index;
	long length = 0;

	if (size > 0)
		names[0] = 0;
	for (index = 0; index < count; index++)
	{
		if (players[index].machine_index != machine_index || length >= size - 1)
			continue;
		length += snprintf(names + length, (size_t)(size - length), "%s%s", length ? ", " : "", players[index].name);
		if (length > size - 1)
			length = size - 1;
	}
}

/* whether a file is a multiplayer map's (a cache file whose header says so) */
static boolean file_is_multiplayer_map(
	char const *path)
{
	unsigned char header[0x64];
	FILE *file = fopen(path, "rb");
	struct content_map_info map;
	boolean multiplayer = FALSE;

	if (!file)
		return FALSE;
	if (fread(header, 1, sizeof(header), file) == sizeof(header))
	{
		multiplayer = content_map_probe(header, sizeof(header), &map) &&
			map.type == CONTENT_MAP_TYPE_MULTIPLAYER;
	}
	fclose(file);
	return multiplayer;
}

/* whether the server has a map (as a command names it) to play: a
multiplayer map's file, in its family's folders (with Custom Edition's
resource maps for one past the Xbox's), as cache_files_map_installed has it */
boolean server_map_playable(
	char const *map,
	struct command_output *output)
{
	char file[64];
	char path[256];
	short family;

	/* (an MCC map: one of the MCC catalog's multiplayer maps, maps_mcc's or a
	Workshop item's: mcc_maps.c) */
	if (mcc_level_name(map))
	{
#if !defined(HALO_MCC) || !HALO_MCC
		/* (a build without MCC maps: HALO_MCC, halo_port_features.h) */
		command_output_printf(output, "%s is an MCC map; this server has no MCC maps\n", map);
		return FALSE;
#else
		/* (played at the newest MCC-capable OpenCE number, as any host plays
		an MCC map: network_server_manager.c's network_game_server_mcc_version) */
		short index;

		mcc_maps_rescan();
		index = mcc_maps_find(map);
		if (index == NONE)
		{
			command_output_printf(output, "no MCC map %s in " GAME_ASSETS_SHOWN_MCC " (sv_maps lists the maps it can play)\n", map);
			return FALSE;
		}
		if (mcc_maps_campaign(index))
		{
			command_output_printf(output, "%s is an MCC campaign map, not a multiplayer one\n", map);
			return FALSE;
		}
		return TRUE;
#endif
	}
#ifdef HALO_HALO2
	/* (Halo 2 or Halo 3 mode: that game's multiplayer maps alone, the
	server's own files in maps_halo2 or maps_halo3, read in place:
	halo2_mode.c) */
	if (halo2_mode_active())
	{
		if (!halo2_mode_multiplayer_map(map))
		{
			boolean halo3 = halo2_mode_game() == 3;
			char folder[1024];
			char const *shown = halo3 ? HALO3_MODE_FOLDER : HALO2_MODE_FOLDER;

			/* (the folder the files were found in: the data folder's
			maps_halo3_mcc, say, by its name alone, or MCC's own) */
			if (halo3 ? !halo3odst_mode_active() && halo3_files_folder(folder, sizeof(folder)) && !halo3_files_local() :
				halo2_files_folder(folder, sizeof(folder)) && !halo2_files_local())
			{
				shown = halo3 ? "MCC's " HALO3_FILES_MCC_FOLDER " folder" : "MCC's " HALO2_FILES_MCC_FOLDER " folder";
			}
			else if (halo3 ? halo3_files_folder(folder, sizeof(folder)) : halo2_files_folder(folder, sizeof(folder)))
			{
				char *end = folder + strlen(folder);

				while (end > folder && (end[-1] == '/' || end[-1] == '\\'))
					*--end = 0;
				while (end > folder && end[-1] != '/' && end[-1] != '\\')
					end--;
				if (*end)
					shown = end;
			}
			command_output_printf(output, "no Halo %d multiplayer map %s in %s (sv_maps lists the maps it can "
				"play)\n", halo3 ? 3 : 2, map, shown);
			return FALSE;
		}
		return TRUE;
	}
#endif
	family = map_family_parse(map, file, sizeof(file));
	if (family == _map_family_xbox)
	{
		snprintf(path, sizeof(path), "%s%s.map", cache_files_map_directory(), file);
		/* (Shadowrun mode: The Artifact's map, a solo map its layouts make
		an arena of, shadowrun_layouts.c) */
		if (shadowrun_mode_active() && shadowrun_layouts_map(file) && cache_files_map_installed(file))
			return TRUE;
		if (!file_is_multiplayer_map(path))
		{
			command_output_printf(output, "no multiplayer map %s in " GAME_ASSETS_SHOWN_XBOX " (sv_maps lists the maps it can "
				"play)\n", file);
			return FALSE;
		}
		return TRUE;
	}
#ifdef HALO_MAP_LIST
	/* (an Xbox map pack's: maps_<pack>\<file>.map) */
	if (family == _map_family_pack)
	{
		if (!map_family_xbox_path(map, path, sizeof(path)) || !file_is_multiplayer_map(path))
		{
			char pack[MAP_PACK_ID_LENGTH + 1], folder[GAME_ASSETS_NAME_LENGTH + 1];

			map_family_pack_id(map, pack, sizeof(pack));
			command_output_printf(output, "no multiplayer map %s in %s (sv_maps lists the maps it can play)\n", file,
				game_assets_pack_shown(pack, folder, sizeof(folder)));
			return FALSE;
		}
		return TRUE;
	}
#endif
#ifdef HALO_CUSTOM_EDITION
	if (!map_family_find(family, file, path, sizeof(path)) || !file_is_multiplayer_map(path))
	{
		command_output_printf(output, "no multiplayer map %s in %s (sv_maps lists the maps it can play)\n", map,
			map_family_folder(family));
		return FALSE;
	}
	/* (nor without Custom Edition's resource maps, which every map past the
	Xbox's reads as it loads: as cache_files_map_installed, which the host
	asks before it sets a game on the map, #1106) */
	{
		char message[320];

		if (!map_family_resources_ready(message, sizeof(message)))
		{
			command_output_printf(output, "%s\n", message);
			return FALSE;
		}
	}
	/* (nor one on Chupathingy maps' blacklist: a server hosts none of them,
	as no game of ours does: cache_files_map_host_refused) */
	{
		char message[320];

		if (cache_files_map_host_refused(map, message, sizeof(message)))
		{
			command_output_printf(output, "%s\n", message);
			return FALSE;
		}
	}
	return TRUE;
#else
	command_output_printf(output, "this server does not play %s maps\n", map_family_badge(family));
	return FALSE;
#endif
}

/* the game the server plays (server_admin.h) */
void server_commands_title(
	char const **id,
	char const **name,
	char const **files,
	char const **files_name)
{
	char const *set = NULL;

	*id = "halo";
	*name = "Halo";
	if (shadowrun_mode_active())
	{
		*id = "shadowrun";
		*name = "Shadowrun";
	}
#ifdef HALO_HALO2
	else if (halo2_mode_active())
	{
		boolean odst = halo3odst_mode_active();
		boolean halo3 = halo3_mode_active();

		*id = odst ? "halo3odst" : halo3 ? "halo3" : "halo2";
		*name = odst ? "Halo 3: ODST" : halo3 ? "Halo 3" : "Halo 2";
		set = odst ? NULL : halo3 ? halo3_files_set() : halo2_files_set();
	}
#endif
	*files = set;
	*files_name = !set ? NULL : !strcmp(set, "mcc") ? "MCC" : !strcmp(set, "xbox360") ? "Xbox 360" :
		!strcmp(set, "xbox") ? "Xbox" : set;
}

/* the playlist's title for the lobby's card (Halo 2 and Halo 3 modes), or
NULL for none */
static char const *playlist_title(
	void)
{
	char const *title = getenv("HALO_DEDICATED_PLAYLIST_TITLE");

	return title && title[0] ? title : NULL;
}

void server_commands_say_what_it_plays(
	void)
{
	struct dedicated_status status;
	char const *id, *name, *files, *files_name;
	char const *title = playlist_title();
	char game[48], bots[96] = "";

	dedicated_server_get_status(&status);
	server_commands_title(&id, &name, &files, &files_name);
	if (files_name)
		snprintf(game, sizeof(game), "%s (%s files)", name, files_name);
	else
		snprintf(game, sizeof(game), "%s", name);
#if HALO_MPBOTS
	if (config_boolean("mpbots.dedicated") && config_integer("mpbots.count") > 0 && !server_matchmaking_active())
	{
		long count = (long)config_integer("mpbots.count");

		snprintf(bots, sizeof(bots), "; %ld bot%s, one leaving as each person joins (mpbots.dedicated)", count,
			count == 1 ? "" : "s");
	}
#endif
	platform_log("dedicated: plays %s: the playlist %s%s%s%s, %ld game%s; up to %ld players%s", game, status.playlist,
		title ? " (\"" : "", title ? title : "", title ? "\")" : "", status.entry_count, status.entry_count == 1 ? "" : "s",
		status.maximum_players, bots);
}

static void print_status(
	struct command_output *output,
	boolean json)
{
	struct dedicated_status status;
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long players = game ? game->player_count : 0;
	long bots = 0;
	char uptime[32], following[64];
	char const *title_id, *title_name, *files, *files_name;

#if HALO_MPBOTS
	/* (the multiplayer bots apart, mpbots.dedicated: players are people) */
	bots = game ? mpbots_lobby_bot_players() : 0;
	players = players > bots ? players - bots : 0;
#endif
	dedicated_server_get_status(&status);
	server_commands_title(&title_id, &title_name, &files, &files_name);
	if (json)
	{
		command_output_printf(output, "{\"name\": ");
		command_output_json_string(output, status.name);
		command_output_printf(output, ", \"version\": ");
		command_output_json_string(output, updater_version());
		delta_legacy_following(following, (int)sizeof(following));
		command_output_printf(output, ", \"network_version\": %d, \"following\": ", delta_legacy_announce());
		command_output_json_string(output, following);
		command_output_printf(output, ", \"state\": \"%s\", \"map\": ", state_name(status.state, TRUE));
		command_output_json_string(output, map_display_name(status.map));
		command_output_printf(output, ", \"game_type\": ");
		command_output_json_string(output, status.variant);
		command_output_printf(output, ", \"chosen\": %s, \"next_map\": ", status.chosen ? "true" : "false");
		if (status.next_map[0])
		{
			command_output_json_string(output, map_display_name(status.next_map));
			command_output_printf(output, ", \"next_game_type\": ");
			command_output_json_string(output, status.next_variant);
		}
		else
			command_output_printf(output, "null, \"next_game_type\": null");
		command_output_printf(output, ", \"playlist\": ");
		command_output_json_string(output, status.playlist);
		command_output_printf(output, ", \"entry\": %ld, \"entries\": %ld, \"players\": %ld, \"maximum_players\": %ld, "
			"\"minimum_players\": %ld, \"public\": %s, \"idle_limit_minutes\": %ld, \"uptime_seconds\": %lu",
			status.entry + 1, status.entry_count, players, status.maximum_players, status.minimum_players,
			status.public_game ? "true" : "false", status.idle_limit, status.uptime_seconds);
		/* (additive: the game and its set of files, null for a game with
		one; the playlist's title, null for none) */
		command_output_printf(output, ", \"game\": \"%s\", \"files\": ", title_id);
		if (files)
			command_output_printf(output, "\"%s\"", files);
		else
			command_output_printf(output, "null");
		command_output_printf(output, ", \"playlist_title\": ");
		if (playlist_title())
			command_output_json_string(output, playlist_title());
		else
			command_output_printf(output, "null");
		/* (additive: the bots, when there are any) */
		if (bots > 0)
			command_output_printf(output, ", \"bots\": %ld", bots);
		/* (additive: joins locked, late joiners waiting, open reports) */
		command_output_printf(output, ", \"locked\": %s, \"late_join_hold\": %s", host_rules_joins_locked() ? "true" :
			"false", host_rules_host_late_join_hold() ? "true" : "false");
#ifdef HALO_SERVER
		command_output_printf(output, ", \"open_reports\": %d", server_reports_open());
#endif
		/* (additive: the last entry skipped and why, or null) */
		command_output_printf(output, ", \"skipped\": ");
		if (status.skipped[0])
			command_output_json_string(output, status.skipped);
		else
			command_output_printf(output, "null");
#ifdef HALO_SERVER
		/* (additive: whether people can join, server/docs/admin.md) */
		{
			char reach[512];

			if (server_platform_reach(reach, (int)sizeof(reach), TRUE))
				command_output_printf(output, ", \"reach\": {%s}", reach);
		}
#endif
		command_output_printf(output, "}");
		return;
	}
	command_line_duration_text((long)status.uptime_seconds, uptime, sizeof(uptime));
	command_output_printf(output, "name: %s\n", status.name);
	if (files_name)
		command_output_printf(output, "game: %s (%s files)\n", title_name, files_name);
	else
		command_output_printf(output, "game: %s\n", title_name);
	delta_legacy_following(following, (int)sizeof(following));
	command_output_printf(output, "version: %s (network version %d; %s)\n", updater_version(), delta_legacy_announce(),
		following);
	command_output_printf(output, "state: %s\n", state_name(status.state, FALSE));
	command_output_printf(output, "map: %s, game type: %s (%s)\n", map_display_name(status.map), status.variant,
		status.chosen ? "chosen by a command" : "the playlist's");
	if (status.next_map[0])
		command_output_printf(output, "next: %s, %s (chosen by a command)\n", map_display_name(status.next_map),
			status.next_variant);
	command_output_printf(output, "playlist: %s, entry %ld of %ld\n", status.playlist, status.entry + 1,
		status.entry_count);
	if (playlist_title())
		command_output_printf(output, "playlist title: %s\n", playlist_title());
	command_output_printf(output, "players: %ld of %ld (a game starts with %ld)\n", players, status.maximum_players,
		status.minimum_players);
	if (bots > 0)
		command_output_printf(output, "bots: %ld (mpbots.dedicated)\n", bots);
	command_output_printf(output, "public: %s\n", status.public_game ? "yes (in the Server Browser)" : "no");
	if (host_rules_joins_locked())
		command_output_printf(output, "joins: locked (sv_unlock)\n");
#ifdef HALO_SERVER
	if (server_reports_open())
		command_output_printf(output, "reports: %d open (sv_reports)\n", server_reports_open());
#endif
	command_output_printf(output, "uptime: %s\n", status.uptime_seconds < 60 ? "under a minute" : uptime);
	if (status.skipped[0])
		command_output_printf(output, "last skipped: %s\n", status.skipped);
#ifdef HALO_SERVER
	{
		char reach[512];

		if (server_platform_reach(reach, (int)sizeof(reach), FALSE))
			command_output_printf(output, "%s", reach);
	}
#endif
}

/* ---------- the commands */

static boolean command_help(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char const *word = line->count == 2 ? line->words[1] : NULL;
	long group = -1;
	long index;

	(void)json;
	if (word)
	{
		char prefixed[64];
		long pass;

		/* a command (help sv_kick), a task (help moderation), or a
		command without its sv_ (help kick), in that order */
		snprintf(prefixed, sizeof(prefixed), "sv_%s", word);
		for (pass = 0; pass < 3 && group < 0; pass++)
		{
			if (pass == 1)
			{
				char const *task = word;

				for (index = 0; index < NUMBER_OF_HELP_GROUPS; index++)
				{
					if (!strcmp(help_groups[index].word, task))
						group = index;
				}
				continue;
			}
			for (index = 0; index < (long)NUMBEROF(server_commands); index++)
			{
				struct server_command const *command = &server_commands[index];

				if (strcmp(command->name, pass ? prefixed : word))
					continue;
				command_output_printf(output, "%s\n    %s\n", command->usage, command->help);
				if (strcmp(command->example, command->usage))
					command_output_printf(output, "    Example: %s\n", command->example);
				return TRUE;
			}
		}
		if (group < 0)
		{
			command_output_printf(output, "no command or task %s. The tasks: players, moderation, messages, maps, "
				"playlists, gametypes, workshop, settings, access. help alone lists every command.\n", line->words[1]);
			return FALSE;
		}
	}
	else
	{
		command_output_printf(output, "The commands, by task. help <task> lists one task (help moderation, help "
			"playlists, help gametypes), and help <command> tells what one does (help sv_kick).\n");
	}
	for (index = 0; index < NUMBER_OF_HELP_GROUPS; index++)
	{
		long command_index;

		if ((group >= 0 && index != group) || index == HELP_GROUP_HELP)
			continue;
		command_output_printf(output, "\n%s\n", help_groups[index].heading);
		for (command_index = 0; command_index < (long)NUMBEROF(server_commands); command_index++)
		{
			struct server_command const *command = &server_commands[command_index];

			if (command->help_group != index)
				continue;
			/* (a long usage on a line of its own) */
			if (strlen(command->usage) > 28)
				command_output_printf(output, "  %s\n  %-28s %s\n", command->usage, "", command->help);
			else
				command_output_printf(output, "  %-28s %s\n", command->usage, command->help);
			if (strcmp(command->example, command->usage))
				command_output_printf(output, "  %-28s Example: %s\n", "", command->example);
		}
	}
	return TRUE;
}

static boolean command_status(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)line;
	print_status(output, json);
	return TRUE;
}

static boolean command_players(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	boolean teams = game_has_teams(game);
	long count = get_players(players, NUMBEROF(players));
	long index;

	(void)line;
	if (json)
		command_output_printf(output, "{\"players\": [");
	else if (!count)
		command_output_printf(output, "no players\n");
	else
	{
		command_output_printf(output, "%3s  %-11s  %-4s  %5s  %5s  %-32s  %-21s  %s\n", "#", "name", "team", "score",
			"ping", "id", "profile", "moderator key");
	}
	for (index = 0; index < count; index++)
	{
		struct server_player const *player = &players[index];
		char const *hardware_id = network_game_server_machine_hardware_id(player->machine_index);
		char const *team = !teams ? NULL : player->team_index == 0 ? "red" : player->team_index == 1 ? "blue" : NULL;
		unsigned char key[32];
		char key_text[72] = "";
		char handle[32] = "";
		char const *device = NULL;
		int role = 0, account_role = 0;
		boolean verified;

		/* (the moderator key the player's game proved, and its role here) */
		if (server_moderation_machine_key(player->machine_index, key))
		{
			unsigned char const *byte;

			for (byte = key; byte < key + 32; byte++)
				snprintf(key_text + 2 * (byte - key), 3, "%02x", *byte);
			role = server_roles_key_role(key, NULL, NULL, 0);
		}
		/* (the Delta profile their game proved: docs/delta/peer.md, "Verified
		names"; its account's role here counts as theirs) */
		verified = server_moderation_machine_profile(player->machine_index, player->controller_index, handle,
			(int)sizeof(handle), &device, &account_role);
		if (account_role > role)
			role = account_role;

		if (json)
		{
			command_output_printf(output, "%s{\"number\": %ld, \"name\": ", index ? ", " : "", player->number);
			command_output_json_string(output, player->name);
			command_output_printf(output, ", \"machine\": %ld, ", player->machine_index);
#if HALO_MPBOTS
			/* (a multiplayer bot, mpbots.dedicated: no person) */
			if (mpbots_machine_is_bot(player->machine_index))
				command_output_printf(output, "\"bot\": true, ");
#endif
			command_output_printf(output, "\"team\": ");
			if (team)
				command_output_json_string(output, team);
			else
				command_output_printf(output, "null");
			if (player->scored)
				command_output_printf(output, ", \"score\": %ld", player->score);
			else
				command_output_printf(output, ", \"score\": null");
			if (player->ping != NONE)
				command_output_printf(output, ", \"ping\": %ld", player->ping);
			else
				command_output_printf(output, ", \"ping\": null");
			command_output_printf(output, ", \"id\": ");
			if (hardware_id && hardware_id[0])
				command_output_json_string(output, hardware_id);
			else
				command_output_printf(output, "null");
			command_output_printf(output, ", \"moderator_key\": ");
			if (key_text[0])
				command_output_printf(output, "\"%s\"", key_text);
			else
				command_output_printf(output, "null");
			if (key_text[0] || role)
				command_output_printf(output, ", \"role\": \"%s\"", server_role_name(role));
			else
				command_output_printf(output, ", \"role\": null");
			/* (verified: the handle, "" for a copy with no profile; null for
			a player whose game proved no one) */
			command_output_printf(output, ", \"profile\": ");
			if (verified)
			{
				command_output_json_string(output, handle);
				command_output_printf(output, ", \"device\": ");
				command_output_json_string(output, device ? device : "unknown");
			}
			else
				command_output_printf(output, "null, \"device\": null");
#ifdef HALO_GAME_BROWSER
			/* (a ChupathingyCE game's chat: muted or not; null for none) */
			command_output_printf(output, ", \"chat\": %s",
				!delta_peer_game_chat_capable((int)player->machine_index, 0) ? "null" :
				delta_peer_game_chat_muted((int)player->machine_index) ? "\"muted\"" : "\"on\"");
#endif
			command_output_printf(output, "}");
		}
		else
		{
			char score[16], ping[16];

			if (player->scored)
				snprintf(score, sizeof(score), "%ld", player->score);
			else
				snprintf(score, sizeof(score), "-");
			if (player->ping != NONE)
				snprintf(ping, sizeof(ping), "%ld", player->ping);
			else
				snprintf(ping, sizeof(ping), "-");
			{
				char profile[40];

				snprintf(profile, sizeof(profile), "%s%s", verified ? "@" : "-", verified && handle[0] ? handle :
					verified ? "(none)" : "");
				command_output_printf(output, "%3ld  %-11s  %-4s  %5s  %5s  %-32s  %-21s  %s%s%s%s\n", player->number,
					player->name, team ? team : "-", score, ping, hardware_id && hardware_id[0] ? hardware_id : "none",
					profile, key_text[0] ? key_text : "-", role ? " (" : "", role ? server_role_name(role) : "",
					role ? ")" : "");
			}
		}
	}
	if (json)
	{
		command_output_printf(output, "], \"count\": %ld, \"maximum_players\": %ld}", count,
			game ? (long)game->maximum_players : 0);
	}
	return TRUE;
}

/* sv_evidence: the host's refusals of each player's machine this game
(port/linux/game/host_evidence.h); counted by machine, so a machine's
players share theirs. Nothing is kept past the game, nor any address */
static boolean command_evidence(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	struct server_player one;
	struct server_player const *list = players;
	long count;
	long index;
	int kind;

	if (line->count == 2)
	{
		if (!find_player(line->words[1], &one, output))
			return FALSE;
		list = &one;
		count = 1;
	}
	else
		count = get_players(players, NUMBEROF(players));
	if (json)
		command_output_printf(output, "{\"kinds\": [");
	for (kind = 0; json && kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
		command_output_printf(output, "%s\"%s\"", kind ? ", " : "", host_evidence_kind_name(kind));
	if (json)
		command_output_printf(output, "], \"players\": [");
	else if (!count)
		command_output_printf(output, "no players\n");
	else
	{
		command_output_printf(output, "%3s  %-11s", "#", "name");
		for (kind = 0; kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
			command_output_printf(output, "  %s", host_evidence_kind_name(kind));
		command_output_printf(output, "\n");
	}
	for (index = 0; index < count; index++)
	{
		struct server_player const *player = &list[index];

		if (json)
		{
			command_output_printf(output, "%s{\"number\": %ld, \"name\": ", index ? ", " : "", player->number);
			command_output_json_string(output, player->name);
			command_output_printf(output, ", \"machine\": %ld, \"total\": %lu, \"evidence\": {", player->machine_index,
				host_evidence_total(player->machine_index));
			for (kind = 0; kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
			{
				command_output_printf(output, "%s\"%s\": %lu", kind ? ", " : "", host_evidence_kind_name(kind),
					host_evidence_count(player->machine_index, (enum host_evidence_kind)kind));
			}
			command_output_printf(output, "}}");
		}
		else
		{
			command_output_printf(output, "%3ld  %-11s", player->number, player->name);
			for (kind = 0; kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
			{
				command_output_printf(output, "  %*lu", (int)strlen(host_evidence_kind_name(kind)),
					host_evidence_count(player->machine_index, (enum host_evidence_kind)kind));
			}
			command_output_printf(output, "\n");
		}
	}
	if (json)
		command_output_printf(output, "], \"count\": %ld}", count);
	else if (count)
		command_output_printf(output, "(this game only; refusals happen on bad connections too: a pattern, not a "
			"number, is the evidence)\n");
	return TRUE;
}

static boolean command_kick(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char names[96];

	(void)json;
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	machine_names(player.machine_index, names, sizeof(names));
	note_target(names, line->count == 3 ? line->words[2] : NULL);
#ifdef HALO_SERVER
	/* (a Custom Edition player: one of the server's own players, their
	client dropped alone) */
	if (server_ce_kick(player.machine_index, player.controller_index, NULL))
	{
		platform_log("kicked %s (Custom Edition)", player.name);
		command_output_printf(output, "kicked %s\n", player.name);
		return TRUE;
	}
#endif
	/* (a ChupathingyCE game is told why before it goes) */
	if (line->count == 3)
		server_moderation_notice(player.machine_index, TRUE, "Kicked", line->words[2]);
	if (!network_game_server_drop_machine(player.machine_index, _rejection_code_game_is_closed))
	{
		command_output_printf(output, "%s cannot be kicked: their machine has not joined\n", player.name);
		return FALSE;
	}
	platform_log("kicked %s", names);
	command_output_printf(output, "kicked %s\n", names);
	return TRUE;
}

#ifdef HALO_SERVER
static void shared_ban_told(
	boolean written,
	char const *id,
	struct command_output *output)
{
	if (written)
		command_output_printf(output, "and in the shared bans file, for every server reading it (G%.8s)\n", id);
	else
		command_output_printf(output, "the shared bans file could not be written: banned on this server alone\n");
}
#endif

static boolean command_ban(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char names[96];
	char reason[96];
	char duration_text[32];
	long duration = 0;
	long games = 0;
	unsigned long until = 0;
	char const *hardware_id;
#ifdef HALO_SERVER
	/* (sv_ban_shared: in the shared bans file too) */
	boolean shared = !strcmp(line->words[0], "sv_ban_shared");
	char shared_id[SERVER_BAN_FILE_ID_SIZE];

	if (shared && !server_shared_bans_on())
	{
		command_output_printf(output, "no shared bans file here: set HALO_DEDICATED_SHARED_BANS (server/docs/"
			"moderation.md), or ban here alone with sv_ban\n");
		return FALSE;
	}
#endif

	(void)json;
	/* (a number of games, "3g": this server's games that start from now) */
	if (line->count >= 3 && line->words[2][0] >= '1' && line->words[2][0] <= '9' &&
		tolower((unsigned char)line->words[2][strlen(line->words[2]) - 1]) == 'g')
	{
		char *end;

		games = strtol(line->words[2], &end, 10);
		if (games < 1 || games > 1000 || end != line->words[2] + strlen(line->words[2]) - 1)
		{
			command_output_printf(output, "%s is not a number of games: 1g to 1000g\n", line->words[2]);
			return FALSE;
		}
#ifdef HALO_SERVER
		if (shared)
		{
			command_output_printf(output, "a ban for a number of games is this server's alone: sv_ban\n");
			return FALSE;
		}
#endif
	}
	else if (line->count >= 3 && !command_line_duration(line->words[2], &duration))
	{
		command_output_printf(output, "%s is not a duration: 30m, 2h, 7d, 1d12h, 3g (games), or forever\n",
			line->words[2]);
		return FALSE;
	}
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	machine_names(player.machine_index, names, sizeof(names));
	note_target(names, line->count == 4 ? line->words[3] : NULL);
	if (games)
		snprintf(duration_text, sizeof(duration_text), "%ld game%s", games, games == 1 ? "" : "s");
	else
		command_line_duration_text(duration, duration_text, sizeof(duration_text));
	/* (bans.txt's reason: by whom, how long, and why) */
	snprintf(reason, sizeof(reason), "banned by %s%s%s%s%s", actor_display(), duration || games ? " for " : "",
		duration || games ? duration_text : "", line->count == 4 ? ": " : "", line->count == 4 ? line->words[3] : "");
	if (duration)
		until = (unsigned long)time(NULL) + (unsigned long)duration;
#ifdef HALO_SERVER
	/* (a Custom Edition player: banned by their address, which their next
	join is checked against) */
	{
		unsigned long address = 0;

		if (server_ce_kick(player.machine_index, player.controller_index, &address))
		{
			if (games)
				network_distributed_ban_games(NONE, address, player.name, reason, games);
			else
				network_distributed_ban_until(NONE, address, player.name, reason, until);
			platform_log("banned %s (Custom Edition, %s)", player.name, duration_text);
			command_output_printf(output, "banned %s %s%s\n", player.name, duration || games ? "for " : "",
				duration_text);
			if (shared)
				shared_ban_told(server_shared_bans_ban_machine(NONE, address, player.name, reason, until, shared_id,
					sizeof(shared_id)), shared_id, output);
			return TRUE;
		}
	}
#endif
	server_moderation_notice(player.machine_index, TRUE, "Banned", line->count == 4 ? line->words[3] : duration_text);
	hardware_id = network_game_server_machine_hardware_id(player.machine_index);
#ifdef HALO_SERVER
	/* (before the drop: the machine's hardware id and Delta proofs are its
	own while it is in the game) */
	if (shared && network_game_server_machine_address(player.machine_index))
	{
		shared_ban_told(server_shared_bans_ban_machine(player.machine_index,
			network_game_server_machine_address(player.machine_index), names, reason, until, shared_id,
			sizeof(shared_id)), shared_id, output);
	}
#endif
	if (!network_game_server_drop_machine(player.machine_index, _rejection_code_blacklisted_machine))
	{
		command_output_printf(output, "%s cannot be banned: their machine has not joined\n", player.name);
		return FALSE;
	}
	if (games)
		network_distributed_ban_games(player.machine_index, network_game_server_machine_address(player.machine_index),
			names, reason, games);
	else
		network_distributed_ban_until(player.machine_index, network_game_server_machine_address(player.machine_index),
			names, reason, until);
	platform_log("banned %s (%s)", names, duration_text);
	command_output_printf(output, "banned %s %s%s\n", names, duration || games ? "for " : "", duration_text);
	if (!hardware_id || !hardware_id[0])
	{
		command_output_printf(output, "(their machine told no hardware id: the ban is by its address alone)\n");
	}
	return TRUE;
}

static boolean command_unban(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	long number;

	(void)json;
#ifdef HALO_SERVER
	/* (a shared list's, by S and its ref's first digits as sv_banlist shows
	them, never its place in the list, which moves when the site sends the
	lists again: an exception on this server alone) */
	if (line->words[1][0] == 'S' || line->words[1][0] == 's')
	{
		struct server_shared_ban ban;
		char prefix[2 * SERVER_BAN_ID_BYTES + 1];
		long at;

		snprintf(prefix, sizeof(prefix), "%s", line->words[1] + 1);
		for (at = 0; prefix[at]; at++)
			prefix[at] = (char)(prefix[at] >= 'A' && prefix[at] <= 'F' ? prefix[at] - 'A' + 'a' : prefix[at]);
		if (!server_bans_shared_find(prefix, &ban, NULL))
		{
			command_output_printf(output, "no shared ban %s (sv_banlist shows each as S and 8 hex digits)\n",
				line->words[1]);
			return FALSE;
		}
		if (!server_bans_except(ban.ref, TRUE))
		{
			command_output_printf(output, "the exception could not be kept (shared_unbans.txt is full or not "
				"writable)\n");
			return FALSE;
		}
		note_target(ban.handles[0] ? ban.handles : ban.ref, NULL);
		platform_log("shared ban S%.8s (%s) excepted on this server", ban.ref, ban.list_name);
		command_output_printf(output, "shared ban S%.8s (%s) no longer keeps anyone out here; its list keeps it\n",
			ban.ref, ban.list_name);
		return TRUE;
	}
	/* (the shared bans file's, by G and its id's first digits: a lift line
	in the file, for every server reading it) */
	if (line->words[1][0] == 'G' || line->words[1][0] == 'g')
	{
		if (!server_shared_bans_unban(line->words[1], actor_display(), output))
			return FALSE;
		note_target(line->words[1], NULL);
		return TRUE;
	}
#endif
	if (!command_line_integer(line->words[1], 1, 1000000, &number))
	{
		command_output_printf(output, "%s is not a ban's number (sv_banlist)\n", line->words[1]);
		return FALSE;
	}
	if (!network_distributed_unban(number - 1))
	{
		command_output_printf(output, "no ban %ld to take out (sv_banlist)\n", number);
		return FALSE;
	}
	platform_log("ban %ld taken out of bans.txt", number);
	command_output_printf(output, "ban %ld taken out (the others' numbers have moved up)\n", number);
	return TRUE;
}

static boolean command_banlist(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	long index;
	unsigned long now = (unsigned long)time(NULL);

	(void)line;
	if (json)
		command_output_printf(output, "{\"bans\": [");
	for (index = 0; index < MAXIMUM_LISTED_BANS; index++)
	{
		char when[32], hardware_id[40], players[96], reason[96], left[32];
		unsigned long until;
		long games;

		if (!network_distributed_ban_entry(index, when, sizeof(when), hardware_id, sizeof(hardware_id), players,
			sizeof(players), reason, sizeof(reason), &until))
		{
			break;
		}
		/* (a ban for a number of games: those left) */
		games = network_distributed_ban_entry_games(index);
		if (json)
		{
			command_output_printf(output, "%s{\"number\": %ld, \"when\": ", index ? ", " : "", index + 1);
			command_output_json_string(output, when);
			command_output_printf(output, ", \"id\": ");
			if (hardware_id[0])
				command_output_json_string(output, hardware_id);
			else
				command_output_printf(output, "null");
			command_output_printf(output, ", \"players\": ");
			command_output_json_string(output, players);
			command_output_printf(output, ", \"reason\": ");
			command_output_json_string(output, reason);
			if (games)
				command_output_printf(output, ", \"games_left\": %ld", games);
			if (!until)
				command_output_printf(output, ", \"until\": null, \"seconds_left\": null}");
			else
				command_output_printf(output, ", \"until\": %lu, \"seconds_left\": %lu}", until,
					until > now ? until - now : 0UL);
			continue;
		}
		if (games)
			snprintf(left, sizeof(left), "%ld game%s", games, games == 1 ? "" : "s");
		else if (!until)
			snprintf(left, sizeof(left), "forever");
		else if (until <= now)
			snprintf(left, sizeof(left), "over");
		else
		{
			char duration[24];

			command_line_duration_text((long)(until - now), duration, sizeof(duration));
			snprintf(left, sizeof(left), "%s left", duration);
		}
		command_output_printf(output, "%3ld  %-19s  %-32s  %-14s  %s  (%s)\n", index + 1, when[0] ? when : "-",
			hardware_id, left, players[0] ? players : "-", reason[0] ? reason : "-");
	}
#ifdef HALO_SERVER
	/* (the shared lists' entries: S1, S2, ...) */
	{
		long shared = server_bans_shared_count();
		long entry;

		if (json)
			command_output_printf(output, "], \"count\": %ld, \"shared\": [", index);
		else if (!index)
			command_output_printf(output, "no bans in bans.txt\n");
		for (entry = 0; entry < shared; entry++)
		{
			struct server_shared_ban ban;
			int excepted = 0;
			char left[32];

			if (!server_bans_shared_entry((int)entry, &ban, &excepted))
				break;
			if (!ban.until)
				snprintf(left, sizeof(left), "forever");
			else if ((unsigned long)ban.until <= now)
				snprintf(left, sizeof(left), "over");
			else
			{
				char duration[24];

				command_line_duration_text((long)((unsigned long)ban.until - now), duration, sizeof(duration));
				snprintf(left, sizeof(left), "%s left", duration);
			}
			if (json)
			{
				command_output_printf(output, "%s{\"number\": \"S%.8s\", \"ref\": \"%s\", \"list\": ", entry ? ", " :
					"", ban.ref, ban.ref);
				command_output_json_string(output, ban.list_name);
				command_output_printf(output, ", \"source\": ");
				command_output_json_string(output, ban.source);
				command_output_printf(output, ", \"players\": ");
				command_output_json_string(output, ban.handles);
				command_output_printf(output, ", \"reason\": ");
				command_output_json_string(output, ban.reason);
				command_output_printf(output, ", \"when\": %lld, \"until\": ", ban.time);
				if (ban.until)
					command_output_printf(output, "%lld", ban.until);
				else
					command_output_printf(output, "null");
				command_output_printf(output, ", \"excepted\": %s}", excepted ? "true" : "false");
				continue;
			}
			if (!entry)
				command_output_printf(output, "shared lists:\n");
			command_output_printf(output, " S%.8s  %-24s  %-16s  %-14s  %s  (%s)%s\n", ban.ref, ban.list_name,
				ban.source, left, ban.handles[0] ? ban.handles : "-", ban.reason[0] ? ban.reason : "-",
				excepted ? "  excepted here" : "");
		}
		/* (the shared bans file's: G1a2b3c4d, ...) */
		if (json)
			command_output_printf(output, "], \"shared_count\": %ld, \"file\": [", shared);
		server_shared_bans_list(json, output);
		if (json)
			command_output_printf(output, "}");
		return TRUE;
	}
#else
	if (json)
		command_output_printf(output, "], \"count\": %ld}", index);
	else if (!index)
		command_output_printf(output, "no bans\n");
	return TRUE;
#endif
}

/* sv_lock, sv_unlock: the host takes no new machines while locked
(network_server_manager.c), says so in its rules (HOST_RULES) and its
moderators' MOD_STATE, and its announcement (browser.c) */
static void set_locked(
	boolean locked)
{
	host_rules_set_joins_locked(locked);
#ifdef HALO_GAME_BROWSER
	delta_peer_game_moderation_roles_changed();
#endif
	platform_log("joins %s by %s", locked ? "locked" : "unlocked", actor_display());
}

static boolean command_lock(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)line;
	(void)json;
	if (host_rules_joins_locked())
	{
		command_output_printf(output, "joins are locked already\n");
		return TRUE;
	}
	/* (a lock is for the players in the game: it ends once nobody is in,
	host_rules.c) */
	if (!host_rules_lock_has_players())
	{
		command_output_printf(output, "nobody is in the game: joins stay open (a lock ends once the server is empty)\n");
		return FALSE;
	}
	set_locked(TRUE);
	command_output_printf(output, "joins locked: nobody new joins until sv_unlock\n");
	return TRUE;
}

static boolean command_unlock(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)line;
	(void)json;
	if (!host_rules_joins_locked())
	{
		command_output_printf(output, "joins are not locked\n");
		return TRUE;
	}
	set_locked(FALSE);
	command_output_printf(output, "joins unlocked\n");
	return TRUE;
}

static boolean command_ban_account(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char account[40], reason[96], duration_text[32];
	long duration = 0;
	unsigned long until = 0;
	long index;

	(void)json;
	snprintf(account, sizeof(account), "%s", line->words[1]);
	for (index = 0; account[index]; index++)
		account[index] = (char)(account[index] >= 'A' && account[index] <= 'F' ? account[index] - 'A' + 'a' : account[index]);
	if (strlen(account) != 32 || strspn(account, "0123456789abcdef") != 32)
	{
		command_output_printf(output, "%s is not a Delta account (32 hex digits)\n", line->words[1]);
		return FALSE;
	}
	if (line->count >= 3 && !command_line_duration(line->words[2], &duration))
	{
		command_output_printf(output, "%s is not a duration: 30m, 2h, 7d, 1d12h, or forever\n", line->words[2]);
		return FALSE;
	}
	note_target(account, line->count == 4 ? line->words[3] : NULL);
	command_line_duration_text(duration, duration_text, sizeof(duration_text));
	snprintf(reason, sizeof(reason), "banned by %s%s%s%s%s", actor_display(), duration ? " for " : "",
		duration ? duration_text : "", line->count == 4 ? ": " : "", line->count == 4 ? line->words[3] : "");
	if (duration)
		until = (unsigned long)time(NULL) + (unsigned long)duration;
	if (!network_distributed_ban_account(account, NULL, reason, until))
	{
		command_output_printf(output, "the ban could not be written to bans.txt: check that the server can write to its "
			"data folder (the log says more)\n");
		return FALSE;
	}
	platform_log("banned account %.8s... (%s)", account, duration_text);
	command_output_printf(output, "banned account %s %s%s\n", account, duration ? "for " : "", duration_text);
	return TRUE;
}

#ifdef HALO_SERVER
static boolean command_reports(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static char text[96 * 1024];

	if (line->count == 2 && strcmp(line->words[1], "all"))
	{
		command_output_printf(output, "sv_reports [all]\n");
		return FALSE;
	}
	server_reports_text(json, line->count == 2, text, (int)sizeof(text));
	command_output_printf(output, "%s", text);
	return TRUE;
}

static boolean command_report_close(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	long number;

	(void)json;
	if (!command_line_integer(line->words[1], 1, 0x7FFFFFFF, &number))
	{
		command_output_printf(output, "%s is not a report's number (sv_reports)\n", line->words[1]);
		return FALSE;
	}
	if (!server_reports_close((unsigned int)number, actor_display()))
	{
		command_output_printf(output, "no open report #%ld\n", number);
		return FALSE;
	}
	command_output_printf(output, "report #%ld closed\n", number);
	return TRUE;
}

static boolean command_ban_lists(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static char text[8192];

	(void)line;
	server_bans_lists_text(json, text, (int)sizeof(text));
	command_output_printf(output, "%s", text);
	return TRUE;
}
#endif

static boolean command_map(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct game_variant variant;
	struct game_variant empty;

	(void)json;
	if (!command_line_map_name_valid(line->words[1]))
	{
		command_output_printf(output, "%s is not a map's name (bloodgulch, name@ce, name@md, name@pc, name@cex)\n", line->words[1]);
		return FALSE;
	}
	csmemset(&empty, 0, sizeof(empty));
	game_engine_get_variant_by_name(&variant, line->words[2]);
	if (!csmemcmp(&variant, &empty, sizeof(variant)))
	{
		command_output_printf(output, "no game type %s (slayer, team_slayer, ctf, king, oddball, race, ...)\n",
			line->words[2]);
		return FALSE;
	}
	if (!server_map_playable(line->words[1], output))
		return FALSE;
	dedicated_server_play(line->words[1], line->words[2]);
	platform_log("a command plays %s on %s", line->words[2], line->words[1]);
	command_output_printf(output, "%s on %s %s\n", line->words[2], line->words[1],
		hosting() ? "now" : "once the server hosts");
	return TRUE;
}

static boolean command_mapcycle(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;
	long index;

	(void)line;
	dedicated_server_get_status(&status);
	if (json)
	{
		command_output_printf(output, "{\"playlist\": ");
		command_output_json_string(output, status.playlist);
		command_output_printf(output, ", \"entry\": %ld, \"state\": \"%s\", \"entries\": [", status.entry + 1,
			state_name(status.state, TRUE));
		for (index = 0; index < dedicated_playlist_count(); index++)
		{
			command_output_printf(output, "%s{\"number\": %ld, \"map\": ", index ? ", " : "", index + 1);
			command_output_json_string(output, map_display_name(dedicated_playlist_map(index)));
			command_output_printf(output, ", \"game_type\": ");
			command_output_json_string(output, dedicated_playlist_variant(index));
			command_output_printf(output, "}");
		}
		command_output_printf(output, "], \"chosen\": ");
		if (status.chosen)
		{
			command_output_printf(output, "{\"map\": ");
			command_output_json_string(output, map_display_name(status.map));
			command_output_printf(output, ", \"game_type\": ");
			command_output_json_string(output, status.variant);
			command_output_printf(output, "}");
		}
		else
			command_output_printf(output, "null");
		command_output_printf(output, ", \"next\": ");
		if (status.next_map[0])
		{
			command_output_printf(output, "{\"map\": ");
			command_output_json_string(output, map_display_name(status.next_map));
			command_output_printf(output, ", \"game_type\": ");
			command_output_json_string(output, status.next_variant);
			command_output_printf(output, "}");
		}
		else
			command_output_printf(output, "null");
		command_output_printf(output, "}");
		return TRUE;
	}
	command_output_printf(output, "%s:\n", status.playlist);
	for (index = 0; index < dedicated_playlist_count(); index++)
	{
		char const *marker = "";

		if (index == status.entry)
			marker = status.chosen ? "  (next)" : status.state == _dedicated_state_in_game ||
				status.state == _dedicated_state_loading || status.state == _dedicated_state_postgame ? "  (playing)" :
				"  (in the lobby)";
		command_output_printf(output, "%3ld  %-20s  %s%s\n", index + 1, map_display_name(dedicated_playlist_map(index)),
			dedicated_playlist_variant(index), marker);
	}
	if (status.chosen)
		command_output_printf(output, "now: %s on %s (chosen by a command)\n", status.variant,
			map_display_name(status.map));
	if (status.next_map[0])
		command_output_printf(output, "next: %s on %s (chosen by a command), then the playlist\n", status.next_variant,
			map_display_name(status.next_map));
	return TRUE;
}

static boolean command_mapcycle_next(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;

	(void)line;
	(void)json;
	dedicated_server_get_status(&status);
	dedicated_server_skip();
	platform_log("a command skips to the next entry");
	if (status.state == _dedicated_state_lobby)
	{
		dedicated_server_get_status(&status);
		command_output_printf(output, "next: %s on %s\n", status.variant, map_display_name(status.map));
	}
	else
		command_output_printf(output, "the game ends; the next entry's lobby opens\n");
	return TRUE;
}

static boolean command_end_game(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)line;
	(void)json;
	if (!dedicated_server_end_game())
	{
		command_output_printf(output, "no game in progress\n");
		return FALSE;
	}
	command_output_printf(output, "the game ends\n");
	return TRUE;
}

static boolean command_maxplayers(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;
	long maximum;
	boolean done;

	(void)json;
	dedicated_server_get_status(&status);
	if (line->count == 1)
	{
		command_output_printf(output, "%ld\n", status.maximum_players);
		return TRUE;
	}
	if (!command_line_integer(line->words[1], 1, HALO_PORT_MAXIMUM_NETWORK_PLAYERS, &maximum))
	{
		command_output_printf(output, "%s is not a number of players from 1 to %d\n", line->words[1],
			(int)HALO_PORT_MAXIMUM_NETWORK_PLAYERS);
		return FALSE;
	}
	if (maximum < status.minimum_players)
	{
		command_output_printf(output, "a game waits for %ld players (HALO_DEDICATED_MINIMUM_PLAYERS): no fewer\n",
			status.minimum_players);
		return FALSE;
	}
	/* (saved, as sv_set maximum_players does, unless the environment sets
	it: then until a restart) */
	if (server_admin_set_saved(SERVER_SETTING_MAXIMUM_PLAYERS, line->words[1], output, &done))
		return done;
	dedicated_server_set_maximum_players(maximum);
	platform_log("a command sets the most players to %ld", maximum);
	command_output_printf(output, "a game takes %ld players %s, until a restart (HALO_DEDICATED_MAXIMUM_PLAYERS in the "
		"server's environment sets it at start)\n", maximum,
		status.state == _dedicated_state_lobby ? "(now)" : "(from the next lobby)");
	return TRUE;
}

static boolean command_name(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;
	boolean done;

	(void)json;
	dedicated_server_get_status(&status);
	if (line->count == 1)
	{
		command_output_printf(output, "%s\n", status.name);
		return TRUE;
	}
	if (!command_line_server_name_valid(line->words[1]))
	{
		command_output_printf(output, "a name is 1 to 15 printable ASCII characters (in quotes if it has spaces)\n");
		return FALSE;
	}
	/* (saved, as sv_set name does, unless the environment sets it: then
	until a restart) */
	if (server_admin_set_saved(SERVER_SETTING_NAME, line->words[1], output, &done))
		return done;
	dedicated_server_set_name(line->words[1]);
	platform_log("a command names the server %s", line->words[1]);
	command_output_printf(output, "the server is %s %s, until a restart (HALO_DEDICATED_NAME in the server's "
		"environment names it at start)\n", line->words[1],
		status.state == _dedicated_state_lobby ? "(now)" : "(from the next lobby)");
	return TRUE;
}

/* the maps sv_maps lists, as it finds them */
struct map_listing
{
	char names[MAXIMUM_LISTED_MAPS][80];
	long count;
};

static void map_listing_add(
	struct map_listing *listing,
	char const *name)
{
	long index;

	for (index = 0; index < listing->count; index++)
	{
		if (!_stricmp(listing->names[index], name))
			return;
	}
	if (listing->count < MAXIMUM_LISTED_MAPS)
		snprintf(listing->names[listing->count++], sizeof(listing->names[0]), "%s", name);
}

#ifdef HALO_CUSTOM_EDITION
struct map_listing_family
{
	struct map_listing *listing;
	short family;
};

static void map_listing_found(
	char const *file,
	void *context)
{
	struct map_listing_family *family = (struct map_listing_family *)context;
	char name[80];

	snprintf(name, sizeof(name), "%s%s", file, map_family_suffix(family->family));
	if (command_line_map_name_valid(name))
		map_listing_add(family->listing, name);
}
#endif

#ifdef HALO_MAP_LIST
/* an Xbox map pack's multiplayer map found (map_pack_list): <file>@<pack> */
static void map_listing_pack_found(
	char const *pack,
	char const *file,
	void *context)
{
	char name[80];

	if (map_pack_map_name(pack, file, name, sizeof(name)) && command_line_map_name_valid(name))
		map_listing_add((struct map_listing *)context, name);
}
#endif

static int map_listing_compare(
	void const *a,
	void const *b)
{
	return _stricmp((char const *)a, (char const *)b);
}

static boolean command_maps(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static struct map_listing listing;
	char pattern[288];
	char file_name[260];
	void *find;
	long index;

	(void)line;
	listing.count = 0;
	/* the Xbox's: the maps folder's multiplayer maps */
	snprintf(pattern, sizeof(pattern), "%s*.map", cache_files_map_directory());
	find = platform_find_open(pattern);
	if (find)
	{
		while (platform_find_next(find, file_name, sizeof(file_name)))
		{
			char name[80], path[384];
			size_t length = strlen(file_name);

			if (length <= 4 || length - 4 >= sizeof(name) || _stricmp(file_name + length - 4, ".map"))
				continue;
			snprintf(name, sizeof(name), "%.*s", (int)(length - 4), file_name);
			if (map_family_parse(name, NULL, 0) != _map_family_xbox || !command_line_map_name_valid(name))
				continue;
			snprintf(path, sizeof(path), "%s%s", cache_files_map_directory(), file_name);
			if (file_is_multiplayer_map(path))
				map_listing_add(&listing, name);
		}
		platform_find_close(find);
	}
#ifdef HALO_CUSTOM_EDITION
	{
		short family;

		for (family = _map_family_xbox + 1; family < NUMBER_OF_MAP_FAMILIES; family++)
		{
			struct map_listing_family context;

			context.listing = &listing;
			context.family = family;
			map_family_list(family, map_listing_found, &context);
		}
	}
#endif
#ifdef HALO_MAP_LIST
	/* (the Xbox map packs' in their maps_<pack> folders: wizard@cex) */
	map_pack_list(map_listing_pack_found, &listing);
#endif
#if defined(HALO_MCC) && HALO_MCC
	/* (the MCC catalog's multiplayer maps, by level name: mcc_maps\<package>\<map>) */
	mcc_maps_rescan();
	for (index = 0; index < mcc_maps_type_count(FALSE); index++)
	{
		short mcc = mcc_maps_type_index((short)index, FALSE);

		if (mcc != NONE && mcc_maps_level_name(mcc) && command_line_map_name_valid(mcc_maps_level_name(mcc)))
			map_listing_add(&listing, mcc_maps_level_name(mcc));
	}
#endif
	qsort(listing.names, (size_t)listing.count, sizeof(listing.names[0]), map_listing_compare);
	if (json)
	{
		command_output_printf(output, "{\"maps\": [");
		for (index = 0; index < listing.count; index++)
		{
			command_output_printf(output, "%s", index ? ", " : "");
			command_output_json_string(output, listing.names[index]);
		}
		command_output_printf(output, "], \"game_types\": [");
		for (index = 0; index < (long)NUMBEROF(server_game_types); index++)
		{
			command_output_printf(output, "%s", index ? ", " : "");
			command_output_json_string(output, server_game_types[index]);
		}
#ifdef HALO_MAP_LIST
		/* (additive: the Xbox map packs' maps' names and packs, by map:
		{"wizard@cex": {"name": "Gothra", "pack": "Halo CE+", "tag": "CE+"}}) */
		command_output_printf(output, "], \"map_packs\": {");
		{
			boolean first = TRUE;

			for (index = 0; index < listing.count; index++)
			{
				char file[64], pack[MAP_PACK_ID_LENGTH + 1], name[96], title[96], tag[16];

				if (!map_family_pack_id(listing.names[index], pack, sizeof(pack)))
					continue;
				map_family_parse(listing.names[index], file, sizeof(file));
				map_pack_names(pack, file, 0, name, sizeof(name), title, sizeof(title));
				map_pack_tag(pack, tag, sizeof(tag));
				command_output_printf(output, "%s", first ? "" : ", ");
				command_output_json_string(output, listing.names[index]);
				command_output_printf(output, ": {\"name\": ");
				command_output_json_string(output, name);
				command_output_printf(output, ", \"pack\": ");
				command_output_json_string(output, title);
				command_output_printf(output, ", \"tag\": ");
				command_output_json_string(output, tag);
				command_output_printf(output, "}");
				first = FALSE;
			}
		}
		command_output_printf(output, "}}");
		return TRUE;
#endif
		for (index = 0; index < (long)NUMBEROF(server_game_types); index++)
		{
			command_output_printf(output, "%s", index ? ", " : "");
			command_output_json_string(output, server_game_types[index]);
		}
		command_output_printf(output, "]}");
		return TRUE;
	}
	command_output_printf(output, "maps:");
	for (index = 0; index < listing.count; index++)
		command_output_printf(output, strchr(listing.names[index], ' ') ? " \"%s\"" : " %s", listing.names[index]);
	command_output_printf(output, "%s\ngame types:", listing.count ? "" : " none");
	for (index = 0; index < (long)NUMBEROF(server_game_types); index++)
		command_output_printf(output, " %s", server_game_types[index]);
	command_output_printf(output, "\n");
	return TRUE;
}

static boolean command_warn(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char names[96];
	boolean shown;

	(void)json;
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	machine_names(player.machine_index, names, sizeof(names));
	note_target(names, line->words[2]);
	shown = server_moderation_notice(player.machine_index, TRUE, NULL, line->words[2]);
	platform_log("warned %s", names);
	command_output_printf(output, "warned %s%s\n", names, shown ? "" :
		" (their game cannot show it: not a ChupathingyCE game; the warning is in the audit file)");
	return TRUE;
}

/* ---------- text chat (port/linux/game/chat.c; docs/delta/peer.md, Chat) */

static boolean command_say(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)json;
	note_target(NULL, line->words[1]);
#ifdef HALO_GAME_BROWSER
	{
		int sent = chat_server_say(line->words[1]);
#ifdef HALO_SERVER
		int sent_ce = server_ce_say(line->words[1]);

		if (sent_ce)
			command_output_printf(output, "said to %d Custom Edition player%s\n", sent_ce, sent_ce == 1 ? "" : "s");
#endif

		platform_log("a server message to %d machines", sent);
		command_output_printf(output, "said to %d ChupathingyCE machine%s\n", sent, sent == 1 ? "" : "s");
		return TRUE;
	}
#else
	command_output_printf(output, "this build has no text chat\n");
	return FALSE;
#endif
}

static boolean command_chat(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static char const *const modes[] = { "off", "team", "on" };
	struct command_line set_line;
	char problem[96];
	char set_text[64];
	int mode;

	(void)json;
#ifdef HALO_GAME_BROWSER
	if (line->count == 1)
	{
		command_output_printf(output, "%s%s\n", modes[chat_host_mode()],
			chat_host_filter() ? " (blocked words filtered)" : "");
		return TRUE;
	}
#endif
	for (mode = 0; mode < 3 && _stricmp(line->words[1], modes[mode]); mode++)
	{
	}
	if (mode == 3)
	{
		command_output_printf(output, "sv_chat is on, team or off\n");
		return FALSE;
	}
	/* (the environment's wins over the settings file: then until a restart) */
	if (getenv("HALO_DEDICATED_CHAT") && getenv("HALO_DEDICATED_CHAT")[0])
	{
#ifdef HALO_GAME_BROWSER
		chat_host_set(mode, chat_host_filter());
#endif
		command_output_printf(output, "chat is %s until a restart (HALO_DEDICATED_CHAT is set in the server's "
			"environment)\n", modes[mode]);
		return TRUE;
	}
	snprintf(set_text, sizeof(set_text), "sv_set chat %d", mode);
	if (!command_line_parse(set_text, &set_line, problem, sizeof(problem)))
	{
		command_output_printf(output, "%s\n", problem);
		return FALSE;
	}
	return server_admin_set(&set_line, FALSE, output);
}

static boolean command_welcome(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static struct command_line set_line;
	char const *text;

	(void)json;
#ifdef HALO_GAME_BROWSER
	if (line->count == 1)
	{
		command_output_printf(output, "%s\n", chat_host_welcome()[0] ? chat_host_welcome() : "(no welcome)");
		return TRUE;
	}
#endif
	text = !_stricmp(line->words[1], "off") ? "" : line->words[1];
	/* (a donated server's welcome is its network's) */
	if (server_matchmaking_donated())
	{
		command_output_printf(output, "a donated server's welcome is its network's line\n");
		return FALSE;
	}
	/* (the environment's wins over the settings file: then until a restart) */
	if (getenv("HALO_DEDICATED_WELCOME") && getenv("HALO_DEDICATED_WELCOME")[0])
	{
#ifdef HALO_GAME_BROWSER
		chat_host_set_welcome(text);
#endif
		command_output_printf(output, "the welcome is %s until a restart (HALO_DEDICATED_WELCOME is set in the "
			"server's environment)\n", text[0] ? "set" : "off");
		return TRUE;
	}
	csmemset(&set_line, 0, sizeof(set_line));
	set_line.count = 3;
	snprintf(set_line.words[0], sizeof(set_line.words[0]), "sv_set");
	snprintf(set_line.words[1], sizeof(set_line.words[1]), "welcome");
	snprintf(set_line.words[2], sizeof(set_line.words[2]), "%s", text);
	return server_admin_set(&set_line, FALSE, output);
}

static boolean command_mute(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char names[96];
	long minutes = 0;

	(void)json;
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	if (line->count == 3)
	{
		char *end;

		minutes = strtol(line->words[2], &end, 10);
		if (*end == 'm' && !end[1])
			end++;
		if (*end || minutes < 1 || minutes > 24 * 60)
		{
			command_output_printf(output, "minutes are 1 to 1440 (leave them out: until the player leaves)\n");
			return FALSE;
		}
	}
	machine_names(player.machine_index, names, sizeof(names));
	note_target(names, line->count == 3 ? line->words[2] : NULL);
#ifdef HALO_GAME_BROWSER
	delta_peer_game_chat_mute((int)player.machine_index, TRUE, (int)minutes);
	platform_log("muted %s", names);
	command_output_printf(output, "muted %s%s%s\n", names, minutes ? " for a while" : " until they leave",
		delta_peer_game_chat_capable((int)player.machine_index, 0) ? "" :
		" (an OpenCE game: their lines stay out of the chat)");
	return TRUE;
#else
	command_output_printf(output, "this build has no text chat\n");
	return FALSE;
#endif
}

static boolean command_unmute(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char names[96];

	(void)json;
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	machine_names(player.machine_index, names, sizeof(names));
	note_target(names, NULL);
#ifdef HALO_GAME_BROWSER
	if (!delta_peer_game_chat_muted((int)player.machine_index))
	{
		command_output_printf(output, "%s is not muted\n", names);
		return FALSE;
	}
	delta_peer_game_chat_mute((int)player.machine_index, FALSE, 0);
	platform_log("unmuted %s", names);
	command_output_printf(output, "unmuted %s\n", names);
	return TRUE;
#else
	command_output_printf(output, "this build has no text chat\n");
	return FALSE;
#endif
}

/* ---------- OPs: players an admin trusts, each known by a code of their own
(ops.txt in the data folder, a line of "<the code's SHA-256, hex><tab><name>"
each: the codes themselves are kept nowhere). sv_op makes a code and tells it
to the admin who asked, from the web page or the control API alone (the
console's and the site's answers are logged); the player says "!op <code>"
in the chat after joining, which no one else hears, and is an OP until they
leave. An OP's chat runs a few commands with a moderator's role, and their
lines show "[OP] " before the text. The server program's alone (HALO_SERVER:
the game's own dedicated mode has no roles) */

enum
{
	MAXIMUM_OPS = 64,
	/* (a SHA-256 in hex) */
	OP_CODE_HASH_SIZE = 2 * 32 + 1,
	/* (of OP_CODE_LETTERS' 31: about 49 bits) */
	OP_CODE_LENGTH = 10,
	MAXIMUM_OP_LINES_PENDING = 8,
	/* (after a wrong code, before the machine's next is heard) */
	OP_REFUSED_SECONDS = 5,
	OP_MACHINES = 128,
};

#define OPS_FILE "d:\\ops.txt"
#define OPS_FILE_NEW "d:\\ops.txt.new"
#define OP_CODE_LETTERS "abcdefghjkmnpqrstuvwxyz23456789"
#define OP_COMMANDS_TEXT "You are an OP: !kick, !ban, !mute, !unmute"

struct server_op
{
	char code_hash[OP_CODE_HASH_SIZE];
	char name[16];
};

static struct
{
	struct server_op list[MAXIMUM_OPS];
	long count;
	boolean loaded;
	/* each player slot's sign-in: the machine it was made on, and the code's
	hash (empty: none) */
	struct
	{
		long machine_index;
		char code_hash[OP_CODE_HASH_SIZE];
	} logins[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* after a wrong code, when (system_milliseconds), each machine's */
	unsigned long refused_time[OP_MACHINES];
	/* the OPs' commands heard, run on the next frame */
	struct
	{
		long slot;
		char name[32];
		char line[COMMAND_LINE_MAXIMUM_LENGTH + 1];
	} pending[MAXIMUM_OP_LINES_PENDING];
	long pending_count;
} server_ops;

/* an OP's place in a list, by the hash of their code; NONE if not there (no
hash is never an OP's) */
static long op_find(
	struct server_op const *ops,
	long count,
	char const *code_hash)
{
	long index;

	if (!code_hash || !code_hash[0])
		return NONE;
	for (index = 0; index < count; index++)
	{
		if (!strcmp(ops[index].code_hash, code_hash))
			return index;
	}
	return NONE;
}

/* an OP's place in a list, by name in either case; NONE if not there */
static long op_find_name(
	struct server_op const *ops,
	long count,
	char const *name)
{
	long index;

	for (index = 0; name && name[0] && index < count; index++)
	{
		if (!csstrcasecmp(ops[index].name, name))
			return index;
	}
	return NONE;
}

/* a line of ops.txt into an OP: FALSE if it is none (a hash of its exact
length, then nothing or a tab and a name) */
static boolean op_parse_line(
	char const *line,
	struct server_op *op)
{
	size_t length = strspn(line, "0123456789abcdef");

	if (length != OP_CODE_HASH_SIZE - 1 || (line[length] && line[length] != '\t'))
		return FALSE;
	snprintf(op->code_hash, sizeof(op->code_hash), "%.*s", (int)length, line);
	snprintf(op->name, sizeof(op->name), "%s", line[length] ? line + length + 1 : "");
	return TRUE;
}

/* a new code, of OP_CODE_LENGTH of OP_CODE_LETTERS (none that looks like
another), from random bytes; each letter from a byte below the largest
multiple of the letters' count, so that none comes up more often */
static void op_code_make(
	char *code,
	unsigned char const *(*next_byte)(void))
{
	long letters = (long)sizeof(OP_CODE_LETTERS) - 1;
	long limit = 256 - 256 % letters;
	long index;

	for (index = 0; index < OP_CODE_LENGTH; index++)
	{
		unsigned char byte;

		do
			byte = *next_byte();
		while (byte >= limit);
		code[index] = OP_CODE_LETTERS[byte % letters];
	}
	code[OP_CODE_LENGTH] = 0;
}

/* a code's hash, as ops.txt keeps it: in lower case, spaces round it gone
(it is said as typed); empty for what is no code */
static void op_code_hash(
	char const *code,
	char *hash)
{
	char kept[OP_CODE_LENGTH + 1];
	unsigned char digest[CONTENT_SHA256_SIZE];
	long length = 0;
	long index;

	while (*code == ' ')
		code++;
	while (code[length] && code[length] != ' ' && length < OP_CODE_LENGTH)
	{
		kept[length] = (char)tolower((unsigned char)code[length]);
		length++;
	}
	/* (a code of the wrong length, or more after it, is no code: no hash) */
	if (length != OP_CODE_LENGTH || (code[length] && code[length] != ' '))
	{
		hash[0] = 0;
		return;
	}
	for (index = length; code[index] == ' '; index++)
	{
	}
	if (code[index])
	{
		hash[0] = 0;
		return;
	}
	kept[length] = 0;
	content_sha256(kept, (size_t)length, digest);
	for (index = 0; index < 32; index++)
		snprintf(hash + 2 * index, 3, "%02x", digest[index]);
}

/* whether a line is "!op", in either case, alone or with what follows it;
the rest after it in code */
static boolean op_login_line(
	char const *text,
	char const **code)
{
	if (tolower((unsigned char)text[0]) != '!' || tolower((unsigned char)text[1]) != 'o' ||
		tolower((unsigned char)text[2]) != 'p' || (text[3] && text[3] != ' '))
	{
		return FALSE;
	}
	*code = text + 3;
	return TRUE;
}

/* the server's command an OP's chat line asks for, into line: FALSE if the
text is none of chat_words' (a word of its own, in either case: "!kicker"
is not "!kick"). The rest of the text only ever follows the command's name */
static boolean op_chat_line(
	char const *text,
	char *line,
	long size)
{
	static struct
	{
		char const *word;
		char const *command;
	} const chat_words[] =
	{
		{ "!kick", "sv_kick" },
		{ "!ban", "sv_ban" },
		{ "!mute", "sv_mute" },
		{ "!unmute", "sv_unmute" },
	};
	long index;

	for (index = 0; index < (long)(sizeof(chat_words) / sizeof(chat_words[0])); index++)
	{
		char const *word = chat_words[index].word;
		long length = 0;

		while (word[length] && tolower((unsigned char)text[length]) == word[length])
			length++;
		if (!word[length] && (!text[length] || text[length] == ' '))
		{
			snprintf(line, (size_t)size, "%s%s", chat_words[index].command, text + length);
			return TRUE;
		}
	}
	return FALSE;
}

/* whether a line claims to be an OP's: "[OP]" first, in either case (spaces
before it too) */
static boolean op_claimed(
	char const *text,
	long length)
{
	long start = 0;

	while (start < length && text[start] == ' ')
		start++;
	return length - start >= 4 && text[start] == '[' && tolower((unsigned char)text[start + 1]) == 'o' &&
		tolower((unsigned char)text[start + 2]) == 'p' && text[start + 3] == ']';
}

static void server_ops_load(
	void)
{
	FILE *file;
	char line[128];

	if (server_ops.loaded)
		return;
	server_ops.loaded = TRUE;
	server_ops.count = 0;
	file = fopen(OPS_FILE, "r");
	if (!file)
		return;
	while (server_ops.count < MAXIMUM_OPS && fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (op_parse_line(line, &server_ops.list[server_ops.count]))
			server_ops.count++;
	}
	fclose(file);
}

/* ops.txt written whole into a new file, then put in place of the old: a
save that fails leaves the old list as it was. The file is its owner's alone
to read */
static boolean server_ops_save(
	void)
{
	FILE *file;
	long index;
	boolean ok;

	remove(OPS_FILE_NEW);
	file = fopen(OPS_FILE_NEW, "wb");
	if (!file)
		return FALSE;
	/* (read by the account the server runs as alone, as its roles and bans
	files are; on Windows a file's access is its folder's) */
	posix_stream_owner_only(file);
	ok = TRUE;
	for (index = 0; index < server_ops.count; index++)
	{
		if (fprintf(file, "%s\t%s\n", server_ops.list[index].code_hash, server_ops.list[index].name) < 0)
			ok = FALSE;
	}
	if (fflush(file) || ferror(file))
		ok = FALSE;
	if (fclose(file))
		ok = FALSE;
	if (ok && rename(OPS_FILE_NEW, OPS_FILE))
	{
#ifdef _WIN32
		/* (Windows' rename does not replace a file) */
		ok = !remove(OPS_FILE) && !rename(OPS_FILE_NEW, OPS_FILE);
#else
		ok = FALSE;
#endif
	}
	if (!ok)
		remove(OPS_FILE_NEW);
	return ok;
}

/* the OP a player slot is signed in as, NONE if none */
static long server_ops_slot_op(
	long slot)
{
	if (!VALID_INDEX(slot, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) || !server_ops.logins[slot].code_hash[0])
		return NONE;
	server_ops_load();
	return op_find(server_ops.list, server_ops.count, server_ops.logins[slot].code_hash);
}

static void server_ops_login(
	long slot,
	long machine_index,
	char const *code_hash)
{
	server_ops.logins[slot].machine_index = machine_index;
	snprintf(server_ops.logins[slot].code_hash, OP_CODE_HASH_SIZE, "%s", code_hash);
}

static unsigned char const *op_random_byte(
	void)
{
	static unsigned char byte;

	posix_random_bytes(&byte, 1);
	return &byte;
}

/* a notice to one machine's player (a Chupathingy game's server line, an
OpenCE game's host notice) */
static void op_notice(
	long machine_index,
	char const *text)
{
#ifdef HALO_GAME_BROWSER
	(void)chat_host_notice((int)machine_index, text);
#else
	(void)machine_index;
	(void)text;
#endif
}

/* sv_op: a player made an OP, with a new code; or an OP given a new code,
the old one no more. The code is said in the answer to the admin who asked,
from the web page or the control API alone, whose answers no log keeps, and
to no player: the admin gives it to them. The audit keeps that it was done,
never the code */
static boolean command_op(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	struct server_op op;
	char code[OP_CODE_LENGTH + 1];
	long slot;
	long found;
	boolean again;

	(void)json;
#ifndef HALO_SERVER
	(void)line;
	command_output_printf(output, "sv_op: the server program's alone\n");
	return FALSE;
#else
	if (!server_command_running.actor || (strcmp(server_command_running.actor->via, "web") &&
		strcmp(server_command_running.actor->via, "api")))
	{
		command_output_printf(output, "sv_op: from the control panel or its API alone (a code said here would be "
			"kept in the log)\n");
		return FALSE;
	}
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	slot = player.number - 1;
	snprintf(op.name, sizeof(op.name), "%s", player.name);
	note_target(op.name, NULL);
	server_ops_load();
	/* (the OP they signed in as, or one of their name: a new code for them) */
	found = server_ops_slot_op(slot);
	again = found != NONE;
	if (!again)
		found = op_find_name(server_ops.list, server_ops.count, op.name);
	if (found == NONE && server_ops.count == MAXIMUM_OPS)
	{
		command_output_printf(output, "sv_op: %d OPs at most (sv_ops lists them)\n", MAXIMUM_OPS);
		return FALSE;
	}
	op_code_make(code, op_random_byte);
	op_code_hash(code, op.code_hash);
	if (found == NONE)
		found = server_ops.count++;
	server_ops.list[found] = op;
	if (!server_ops_save())
	{
		/* (the list as ops.txt still has it, the old code with it) */
		server_ops.loaded = FALSE;
		command_output_printf(output, "sv_op: could not write ops.txt\n");
		return FALSE;
	}
	server_ops_login(slot, player.machine_index, op.code_hash);
	platform_log("%s %s", op.name, again ? "has a new OP code" : "is an OP now");
	if (!again)
		op_notice(player.machine_index, OP_COMMANDS_TEXT);
	/* (the code in the answer alone: the audit gets none of it) */
	server_command_running.secret = TRUE;
	command_output_printf(output, "%s %s. Their code is %s: they say !op %s in the chat after joining.\n", op.name,
		again ? "has a new code, the old one no more" : "is an OP", code, code);
	return TRUE;
#endif
}

/* sv_deop: an OP by #number (sv_ops) or name in the list, else a player in
the game by number or name */
static boolean command_deop(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char name[sizeof(server_ops.list[0].name)];
	long found = NONE;
	long index;

	(void)json;
	server_ops_load();
	if (line->words[1][0] == '#')
	{
		long number;

		if (command_line_integer(line->words[1] + 1, 0, server_ops.count - 1, &number))
			found = number;
	}
	else
	{
		found = op_find_name(server_ops.list, server_ops.count, line->words[1]);
		if (found == NONE && hosting())
		{
			struct server_player player;
			struct command_output quiet;
			char quiet_text[256];

			command_output_begin(&quiet, quiet_text, sizeof(quiet_text));
			if (find_player(line->words[1], &player, &quiet))
				found = server_ops_slot_op(player.number - 1);
		}
	}
	if (found == NONE)
	{
		command_output_printf(output, "sv_deop: %s is not an OP (sv_ops lists them)\n", line->words[1]);
		return FALSE;
	}
	snprintf(name, sizeof(name), "%s", server_ops.list[found].name);
	note_target(name, NULL);
	for (index = found; index + 1 < server_ops.count; index++)
		server_ops.list[index] = server_ops.list[index + 1];
	server_ops.count--;
	if (!server_ops_save())
	{
		server_ops.loaded = FALSE;
		command_output_printf(output, "sv_deop: could not write ops.txt\n");
		return FALSE;
	}
	platform_log("%s is no OP now", name);
	command_output_printf(output, "%s is no OP now\n", name);
	return TRUE;
}

static boolean command_ops(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	long index;
	long slot;

	(void)line;
	(void)json;
	server_ops_load();
	if (!server_ops.count)
		command_output_printf(output, "no OPs (sv_op <player> makes one)\n");
	for (index = 0; index < server_ops.count; index++)
	{
		boolean playing = FALSE;

		for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
		{
			if (server_ops_slot_op(slot) == index)
				playing = TRUE;
		}
		command_output_printf(output, "#%ld %s%s\n", index, server_ops.list[index].name,
			playing ? " (signed in)" : "");
	}
	return TRUE;
}

/* "!op <code>" from a player slot: the right code signs them in until they
leave; after a wrong one, the machine's next is not heard for
OP_REFUSED_SECONDS. Never said, never logged (the code is in it) */
static void server_ops_login_line(
	long machine_index,
	long slot,
	char const *name,
	char const *code)
{
	char hash[OP_CODE_HASH_SIZE];
	unsigned long now = system_milliseconds();
	long found;

	if (!VALID_INDEX(machine_index, OP_MACHINES))
		return;
	if (server_ops.refused_time[machine_index] &&
		now - server_ops.refused_time[machine_index] < OP_REFUSED_SECONDS * 1000UL)
	{
		op_notice(machine_index, "Wait a few seconds before saying a code again");
		return;
	}
	server_ops_load();
	op_code_hash(code, hash);
	found = op_find(server_ops.list, server_ops.count, hash);
	if (found == NONE)
	{
		server_ops.refused_time[machine_index] = now ? now : 1;
		platform_log("%s said an OP code that is none", name);
		op_notice(machine_index, "That is no OP code of this server's");
		return;
	}
	server_ops_login(slot, machine_index, hash);
	server_ops.refused_time[machine_index] = 0;
	platform_log("%s is the OP %s", name, server_ops.list[found].name);
	server_audit("chat", name, SERVER_ROLE_MODERATOR, "op_sign_in", server_ops.list[found].name, NULL, TRUE, NULL);
	op_notice(machine_index, OP_COMMANDS_TEXT);
}

/* (chat.c, as the host hears a player's line, before anything else sees it:
chat_set_op_check) what the line is to the OPs: CHAT_OP_LINE_TAKEN for
"!op <code>" or an OP's command (said to nobody), CHAT_OP_LINE_TAGGED for an
OP's other lines, CHAT_OP_LINE_REFUSED for a line that claims "[OP]" from
someone who is none, else CHAT_OP_LINE_PLAIN */
static int server_ops_chat_check(
	int machine_index,
	int slot,
	char const *text,
	int length)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	char copy[COMMAND_LINE_MAXIMUM_LENGTH + 1];
	char name[32];
	char line[COMMAND_LINE_MAXIMUM_LENGTH + 1];
	char const *code;
	long character;

	if (!game || !VALID_INDEX(slot, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ||
		!network_player_is_valid(&game->players[slot]) || game->players[slot].machine_index != machine_index)
	{
		return CHAT_OP_LINE_PLAIN;
	}
	snprintf(copy, sizeof(copy), "%.*s", length, text);
	for (character = 0; character < (long)NUMBEROF(game->players[slot].name) && game->players[slot].name[character] &&
		character < (long)sizeof(name) - 1; character++)
	{
		name[character] = player_name_character_ascii(game->players[slot].name[character]);
	}
	name[character] = 0;
	if (op_login_line(copy, &code))
	{
		server_ops_login_line(machine_index, slot, name, code);
		return CHAT_OP_LINE_TAKEN;
	}
#ifdef HALO_SERVER
	/* (the chat votes: !kick from someone who is no OP starts a vote; an
	OP's !kick stays their own command) */
	if ((server_ops_slot_op(slot) == NONE || !op_chat_line(copy, line, sizeof(line))) &&
		server_votes_chat_line(machine_index, slot, name, copy))
	{
		return CHAT_OP_LINE_TAKEN;
	}
#endif
	if (op_chat_line(copy, line, sizeof(line)))
	{
		/* (the OP's own: not another player's on their machine) */
		if (server_ops_slot_op(slot) == NONE)
		{
			op_notice(machine_index, "That command is for this server's OPs");
			return CHAT_OP_LINE_TAKEN;
		}
		if (server_ops.pending_count == MAXIMUM_OP_LINES_PENDING)
		{
			op_notice(machine_index, "Too many commands at once: say it again");
			return CHAT_OP_LINE_TAKEN;
		}
		server_ops.pending[server_ops.pending_count].slot = slot;
		snprintf(server_ops.pending[server_ops.pending_count].name, sizeof(server_ops.pending[0].name), "%s", name);
		snprintf(server_ops.pending[server_ops.pending_count].line, sizeof(server_ops.pending[0].line), "%s", line);
		server_ops.pending_count++;
		return CHAT_OP_LINE_TAKEN;
	}
	if (server_ops_slot_op(slot) != NONE)
		return CHAT_OP_LINE_TAGGED;
	return op_claimed(copy, (long)strlen(copy)) ? CHAT_OP_LINE_REFUSED : CHAT_OP_LINE_PLAIN;
}

/* each frame: the sign-ins of players who left forgotten (one who left and
another in their slot is not them), and the OPs' commands heard run with a
moderator's role, the answer told to the OP who asked */
static void server_ops_update(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long index;
	long pending_count = server_ops.pending_count;

	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		if (server_ops.logins[index].code_hash[0] && (!game || !network_player_is_valid(&game->players[index]) ||
			game->players[index].machine_index != server_ops.logins[index].machine_index))
		{
			server_ops.logins[index].code_hash[0] = 0;
		}
	}
	for (index = 0; index < pending_count; index++)
	{
		long slot = server_ops.pending[index].slot;
		long machine_index = server_ops.logins[slot].machine_index;
		char who[64];
		char result[512];
		boolean ok;

		/* (still in the game, and still an OP) */
		if (server_ops_slot_op(slot) == NONE)
			continue;
		snprintf(who, sizeof(who), "%s (OP)", server_ops.pending[index].name);
#ifdef HALO_SERVER
		ok = server_commands_run_as(server_ops.pending[index].line, "chat", who, SERVER_ROLE_MODERATOR,
			server_role_permissions(SERVER_ROLE_MODERATOR), result, sizeof(result));
#else
		ok = FALSE;
		snprintf(result, sizeof(result), "OPs need the server program");
#endif
		result[strcspn(result, "\n")] = 0;
		if (server_ops_slot_op(slot) != NONE)
			op_notice(machine_index, result[0] ? result : ok ? "Done" : "That did not work");
	}
	server_ops.pending_count = 0;
}

/* an admin's move of a player to a team (team_change.c's team_change_move:
nobody's kill, no penalty; never the last of a team, which would end the
game) */
static boolean command_team(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct server_player player;
	char text[96];
	short team;
	int result;

	(void)json;
	if (!find_player(line->words[1], &player, output))
		return FALSE;
	if (!_stricmp(line->words[2], "red") || !strcmp(line->words[2], "0"))
		team = 0;
	else if (!_stricmp(line->words[2], "blue") || !strcmp(line->words[2], "1"))
		team = 1;
	else
	{
		command_output_printf(output, "the team is red or blue\n");
		return FALSE;
	}
	result = team_change_move(player.number - 1, team, text, sizeof(text));
	command_output_printf(output, "player %ld (%s): %s\n", player.number, player.name, text);
	/* (0: changed, 1: at their next respawn) */
	if (result != 0 && result != 1)
		return FALSE;
	note_target(player.name, NULL);
	platform_log("moved player %ld to the %s team", player.number, team ? "blue" : "red");
	server_moderation_notice(player.machine_index, FALSE, NULL, team ? "An admin moved you to Blue Team" :
		"An admin moved you to Red Team");
	return TRUE;
}

#ifdef HALO_SERVER
/* everyone with a role here: the moderators file's, the control panel's
accounts and the site's (server_roles_list_text) */
static boolean command_mod_list(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static char text[OUTPUT_SIZE];

	(void)line;
	server_roles_list_text(json ? 1 : 0, text, sizeof(text));
	command_output_printf(output, "%s", text);
	return TRUE;
}

static boolean command_mod_add(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	unsigned char key[32];
	unsigned char account[16];
	char problem[160];
	char name[40];
	int role = server_role_parse(line->words[2]);
	boolean by_account = FALSE;

	(void)json;
	if (role <= 0)
	{
		command_output_printf(output, "%s is not a role: moderator, admin or owner\n", line->words[2]);
		return FALSE;
	}
	name[0] = 0;
	if (line->count == 4)
		snprintf(name, sizeof(name), "%s", line->words[3]);
	/* a key given whole (64 hex digits), a Delta account (32: docs/delta/peer.md,
	"Verified names"), else a player of the game whose game proved a key, or
	proved their profile */
	if (strlen(line->words[1]) == 32)
	{
		char padded[72];

		snprintf(padded, sizeof(padded), "%s00000000000000000000000000000000", line->words[1]);
		by_account = server_key_parse(padded, key);
		if (by_account)
			csmemcpy(account, key, sizeof(account));
	}
	if (!by_account && !server_key_parse(line->words[1], key))
	{
		struct server_player player;
		char handle[32];

		if (!find_player(line->words[1], &player, output))
			return FALSE;
		if (!server_moderation_machine_key(player.machine_index, key))
		{
			if (!server_moderation_machine_account(player.machine_index, player.controller_index, account, handle,
				(int)sizeof(handle)))
			{
				command_output_printf(output, "%s's game has proved neither a moderator key nor their Delta profile: "
					"they sign in from the game's Moderation screen (a ChupathingyCE game; Delta Peer), or give the key "
					"itself\n", player.name);
				return FALSE;
			}
			by_account = TRUE;
			if (!name[0] && handle[0])
				snprintf(name, sizeof(name), "%s", handle);
		}
		if (!name[0])
			snprintf(name, sizeof(name), "%s", player.name);
	}
	note_target(name[0] ? name : line->words[1], NULL);
	if (by_account ? !server_roles_account_set(role, account, name, problem, sizeof(problem)) :
		!server_roles_moderator_set(role, key, name, problem, sizeof(problem)))
	{
		command_output_printf(output, "%s\n", problem);
		return FALSE;
	}
	server_moderation_roles_changed();
	command_output_printf(output, "%s is %s (moderators.txt)\n", name[0] ? name : line->words[1],
		server_role_name(role));
	return TRUE;
}

static boolean command_mod_remove(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char problem[160];
	char found[64];

	(void)json;
	note_target(line->words[1], NULL);
	if (!server_roles_moderator_remove(line->words[1], found, sizeof(found), problem, sizeof(problem)))
	{
		command_output_printf(output, "%s\n", problem);
		return FALSE;
	}
	server_moderation_roles_changed();
	command_output_printf(output, "%s taken out of moderators.txt\n", found);
	return TRUE;
}

static boolean command_link(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;
	char text[512];
	int ok;

	(void)line;
	(void)json;
	dedicated_server_get_status(&status);
	ok = server_link_start(status.name, updater_version(), text, sizeof(text));
	command_output_printf(output, "%s\n", text);
	return ok ? TRUE : FALSE;
}

static boolean command_unlink(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char text[256];
	int ok;

	(void)line;
	(void)json;
	ok = server_link_stop(text, sizeof(text));
	command_output_printf(output, "%s\n", text);
	return ok ? TRUE : FALSE;
}

static boolean command_link_status(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char text[4096];
	struct command_actor const *actor = server_command_running.actor;

	(void)line;
	server_link_status(json ? 1 : 0, actor && (actor->permissions & SERVER_PERMISSION_ROLES) ? 1 : 0, text,
		sizeof(text));
	command_output_printf(output, "%s%s", text, json ? "" : "\n");
	return TRUE;
}

#endif

static boolean command_console_only(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)json;
	command_output_printf(output, "%s is the server's console's only (its token is printed there)\n", line->words[0]);
	return FALSE;
}

/* the permission a command needs, by its name (for refusals) */
static char const *permission_name(
	unsigned int permission)
{
	switch (permission)
	{
	case SERVER_PERMISSION_VIEW: return "view (any role)";
	case SERVER_PERMISSION_WARN: return "warn (moderator)";
	case SERVER_PERMISSION_KICK: return "kick (moderator)";
	case SERVER_PERMISSION_BAN_TIMED: return "ban for a while (moderator)";
	case SERVER_PERMISSION_BAN: return "ban for longer, or for ever (admin)";
	case SERVER_PERMISSION_UNBAN: return "unban (admin)";
	case SERVER_PERMISSION_MAP: return "map and playlist (admin)";
	case SERVER_PERMISSION_SETTINGS: return "settings (admin)";
	case SERVER_PERMISSION_ROLES: return "roles (owner)";
	default: return "console";
	}
}

/* a command line run for someone: its output (text, or JSON for the reads
when json) in output; whether it did what it was asked. Refused if they
lack its permission (server/docs/moderation.md), or have made too many
changes lately; a change is written to the audit file whether it was done
or not */
static boolean execute(
	char const *text,
	boolean json,
	struct command_output *output,
	struct command_actor const *actor)
{
	struct command_line line;
	char problem[96];
	long index;
	int changes = 0;
	unsigned int needed;
	boolean ok;

	if (!command_line_parse(text, &line, problem, sizeof(problem)))
	{
		command_output_printf(output, "%s\n", problem);
		return FALSE;
	}
	if (!line.count)
		return TRUE;
#if defined(HALO_LUA) && defined(HALO_SERVER)
	/* the server's Lua scripts' EVENT_COMMAND (port/linux/game/lua_sapp.c),
	which may block it: every command but their own and the control panel's
	reads */
	if (strcmp(actor->via, "lua") && !json &&
		!lua_sapp_command_event(text, !strcmp(actor->via, "console") || !strcmp(actor->via, "startup") ?
			LUA_SAPP_FROM_CONSOLE : LUA_SAPP_FROM_RCON, 0))
	{
		command_output_printf(output, "a script blocked it\n");
		return FALSE;
	}
#endif
	for (index = 0; index < (long)NUMBEROF(server_commands); index++)
	{
		struct server_command const *command = &server_commands[index];

		if (strcmp(command->name, line.words[0]))
			continue;
		needed = server_command_permission(text, &changes);
		if (needed && !(actor->permissions & needed))
		{
			command_output_printf(output, "%s needs the %s permission, which %s does not have. %s\n",
				line.words[0], permission_name(needed), actor->name[0] ? actor->name : actor->via,
				!strcmp(permission_name(needed), "console") ?
				"Type it on the server's own console instead." :
				"Someone with a higher role can do it, or give you one (sv_mod_add).");
			if (changes)
			{
				server_audit(actor->via, actor->name, actor->role, line.words[0], NULL, "refused: no permission",
					FALSE, output->text);
			}
			return FALSE;
		}
		if (line.count < command->minimum_words || line.count > command->maximum_words)
		{
			command_output_printf(output, "usage: %s (help %s says more)\n", command->usage, command->name);
			return FALSE;
		}
		if (command->needs_game && !hosting())
		{
			command_output_printf(output, "the server is not hosting a game yet: try again once its map has loaded "
				"(sv_status says what it is doing)\n");
			return FALSE;
		}
		/* (the console's and the startup commands' are the owner's own, and
		not limited) */
		if (changes && strcmp(actor->via, "console") && strcmp(actor->via, "startup"))
		{
			char who[COMMAND_LINE_MAXIMUM_LENGTH];
			int retry_after = 0;

			snprintf(who, sizeof(who), "%s %s", actor->via, actor->name);
			if (!server_roles_actor_allowed(who, &retry_after))
			{
				command_output_printf(output, "too many changes in a short while: try again in %d seconds\n",
					retry_after);
				server_audit(actor->via, actor->name, actor->role, line.words[0], NULL, "refused: rate limit",
					FALSE, NULL);
				return FALSE;
			}
		}
		server_command_running.actor = actor;
		server_command_running.target[0] = 0;
		server_command_running.reason[0] = 0;
		server_command_running.secret = FALSE;
		ok = command->execute(&line, json, output);
		if (changes)
		{
			server_audit(actor->via, actor->name, actor->role, line.words[0], server_command_running.target[0] ?
				server_command_running.target : NULL, server_command_running.reason[0] ?
				server_command_running.reason : NULL, ok, server_command_running.secret ? NULL : output->text);
		}
		server_command_running.secret = FALSE;
		server_command_running.actor = NULL;
		return ok;
	}
#if defined(HALO_LUA) && defined(HALO_SERVER)
	/* SAPP's commands, for the scripts (lua_load, lua_unload, k, st, ...:
	port/linux/game/lua_sapp.c), an admin's or the console's */
	if (!strcmp(actor->via, "console") || !strcmp(actor->via, "startup") || !strcmp(actor->via, "lua") ||
		(actor->permissions & SERVER_PERMISSION_SETTINGS))
	{
		static char sapp_output[2048];
		int result = lua_sapp_command(text, 0, sapp_output, (long)sizeof(sapp_output));

		if (result != LUA_SAPP_COMMAND_NOT_OURS)
		{
			command_output_printf(output, "%s", sapp_output);
			return result == LUA_SAPP_COMMAND_DONE;
		}
	}
#endif
	command_output_printf(output, "no command %s (help lists them)\n", line.words[0]);
	return FALSE;
}

#if defined(HALO_LUA) && defined(HALO_SERVER)
/* (lua_sapp.c's) a command a server Lua script runs (execute_command), as
the server's owner: its output in result */
boolean server_commands_execute_lua(
	char const *text,
	char *result,
	long result_size)
{
	static struct command_actor const lua_actor = { "lua", "script", SERVER_ROLE_OWNER, SERVER_PERMISSION_ALL };
	static char lua_output[OUTPUT_SIZE];
	struct command_output output;
	struct command_actor const *was = server_command_running.actor;
	boolean ok;

	command_output_begin(&output, lua_output, sizeof(lua_output));
	ok = execute(text, FALSE, &output, &lua_actor);
	server_command_running.actor = was;
	snprintf(result, (size_t)result_size, "%s", lua_output);
	return ok;
}
#endif

/* ---------- the running command's */

/* whom it is done to, and why (the audit file's) */
static void note_target(
	char const *target,
	char const *reason)
{
	snprintf(server_command_running.target, sizeof(server_command_running.target), "%s", target ? target : "");
	snprintf(server_command_running.reason, sizeof(server_command_running.reason), "%s", reason ? reason : "");
}

/* who runs it, as a player reads it: "the server", or "Odb718
(moderator)" (a source's name is "<name> <id>": the id is the log's) */
static char const *actor_display(
	void)
{
	static char text[96];
	struct command_actor const *actor = server_command_running.actor;
	char name[48];
	char *space;

	if (!actor || !strcmp(actor->via, "console") || !strcmp(actor->via, "startup") || !strcmp(actor->via, "api"))
		return "the server";
	snprintf(name, sizeof(name), "%s", actor->name);
	space = strchr(name, ' ');
	if (space)
		*space = 0;
	snprintf(text, sizeof(text), "%s (%s)", name, server_role_name(actor->role));
	return text;
}

char const *server_commands_payload(
	void)
{
	return server_command_running.payload;
}

/* the game's own (server_moderation.c, Delta Peer): an action a moderator's
game asked for, run as a command of theirs */
boolean server_commands_run_as(
	char const *text,
	char const *via,
	char const *name,
	int role,
	unsigned int permissions,
	char *result,
	long result_size)
{
	struct command_actor actor;
	struct command_output output;
	boolean ok;

	actor.via = via;
	actor.name = name;
	actor.role = role;
	actor.permissions = permissions;
	error(_error_silent, "control: %s %s: %s", via, name, text);
	command_output_begin(&output, server_command_output, sizeof(server_command_output));
	ok = execute(text, FALSE, &output, &actor);
	log_output(server_command_output);
	snprintf(result, (size_t)result_size, "%s", server_command_output);
	return ok;
}


/* the startup commands (HALO_DEDICATED_COMMANDS, a file in the data folder,
as the playlist is), read as the server starts */
static void load_startup_commands(
	void)
{
	char const *name = getenv("HALO_DEDICATED_COMMANDS");
	char path[256];
	char line[COMMAND_LINE_MAXIMUM_LENGTH + 2];
	char *cursor;
	FILE *file;

	if (!name || !name[0])
		return;
	snprintf(path, sizeof(path), "d:\\%s", name);
	for (cursor = path; *cursor; cursor++)
	{
		if (*cursor == '/')
			*cursor = '\\';
	}
	file = fopen(path, "r");
	if (!file)
	{
		platform_log("cannot read the startup commands %s", path);
		return;
	}
	while (fgets(line, sizeof(line), file))
	{
		long length = (long)strlen(line);
		boolean whole = length > 0 && line[length - 1] == '\n';

		while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r'))
			line[--length] = 0;
		/* (a line too long for a command: the rest of it skipped too) */
		if (!whole && !feof(file))
		{
			int character;

			platform_log("a startup command longer than %d characters, skipped",
				(int)COMMAND_LINE_MAXIMUM_LENGTH);
			while ((character = fgetc(file)) != EOF && character != '\n')
				;
			continue;
		}
		if (!length || line[strspn(line, " \t")] == '#' || !line[strspn(line, " \t")])
			continue;
		if (server_commands_globals.startup_count >= MAXIMUM_STARTUP_COMMANDS)
		{
			platform_log("more than %d startup commands; the rest skipped",
				(int)MAXIMUM_STARTUP_COMMANDS);
			break;
		}
		snprintf(server_commands_globals.startup[server_commands_globals.startup_count++],
			sizeof(server_commands_globals.startup[0]), "%s", line);
	}
	fclose(file);
	platform_log("%ld startup commands from %s", server_commands_globals.startup_count, path);
}

/* a command's output in the log, a line at a time */
/* ---------- the Steam link and Workshop downloads (steam_bridge_pipe.c) */

enum { STEAM_WATCHED = 8 };

static struct
{
	boolean linking;
	char qr[256];
	char watched[STEAM_WATCHED][24];
	long watched_count;
	long percent[STEAM_WATCHED];
	boolean startup_done;
} steam_server;

static boolean command_steam_link(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char persona[64];

	(void)json;
	if (!steam_link_available())
	{
		command_output_printf(output, "This build has no Steam download.\n");
		return FALSE;
	}
	if (line->count == 2 && !strcmp(line->words[1], "cancel"))
	{
		steam_link_cancel();
		steam_server.linking = FALSE;
		command_output_printf(output, "Linking stopped.\n");
		return TRUE;
	}
	if (steam_link_linked(persona, sizeof(persona)))
	{
		/* (the account's name is the operator's to see here, never sent anywhere) */
		command_output_printf(output, "Already linked. sv_steam_unlink first to link another account.\n");
		return TRUE;
	}
	steam_link_start();
	steam_server.linking = TRUE;
	steam_server.qr[0] = 0;
	command_output_printf(output, "Getting a code from Steam; the QR code shows on the server's terminal.\n");
	return TRUE;
}

static boolean command_steam_unlink(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	(void)line;
	(void)json;
	steam_link_cancel();
	steam_server.linking = FALSE;
	if (!steam_link_linked(NULL, 0))
	{
		command_output_printf(output, "Not linked.\n");
		return TRUE;
	}
	steam_link_unlink();
	command_output_printf(output, "Unlinked: the sign-in is deleted here, and Steam is asked to revoke it. "
		"Downloaded maps keep working.\n");
	return TRUE;
}

static void steam_watch(
	char const *id)
{
	long index;

	for (index = 0; index < steam_server.watched_count; index++)
	{
		if (!strcmp(steam_server.watched[index], id))
		{
			steam_server.percent[index] = -1;
			return;
		}
	}
	if (steam_server.watched_count < STEAM_WATCHED)
	{
		snprintf(steam_server.watched[steam_server.watched_count], sizeof(steam_server.watched[0]), "%s", id);
		steam_server.percent[steam_server.watched_count++] = -1;
	}
}

static boolean command_workshop_get(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	char const *id = line->words[1];
	long length = (long)strlen(id), index;

	(void)json;
	for (index = 0; index < length; index++)
	{
		if (id[index] < '0' || id[index] > '9')
			break;
	}
	if (!length || index < length || length > 20)
	{
		command_output_printf(output, "usage: sv_workshop_get <item id> (digits, from the item's Steam page)\n");
		return FALSE;
	}
	if (!steam_link_linked(NULL, 0))
	{
		command_output_printf(output, "Link Steam first: sv_steam_link.\n");
		return FALSE;
	}
	if (!steam_link_get(id))
	{
		command_output_printf(output, "The download could not start.\n");
		return FALSE;
	}
	steam_watch(id);
	command_output_printf(output, "Downloading Workshop item %s; its progress follows in the log.\n", id);
	return TRUE;
}

/* each frame: the QR shown as it comes (and again when Steam changes it),
the link's end, the downloads' progress; and once, --workshop-get's items */
static void steam_update(
	void)
{
	long index;

	if (!steam_server.startup_done)
	{
		char const *wanted = getenv("HALO_WORKSHOP_GET");
		char result[256];

		steam_server.startup_done = TRUE;
		while (wanted && *wanted)
		{
			char id[24];
			long length = (long)strcspn(wanted, ", ");

			if (length > 0 && length < (long)sizeof(id))
			{
				char text[64];

				memcpy(id, wanted, (size_t)length);
				id[length] = 0;
				snprintf(text, sizeof(text), "sv_workshop_get %s", id);
				result[0] = 0;
				server_commands_run_as(text, "startup", "--workshop-get", SERVER_ROLE_OWNER, SERVER_PERMISSION_ALL,
					result, sizeof(result));
				result[strcspn(result, "\n")] = 0;
				platform_log("--workshop-get %s: %s", id, result);
			}
			wanted += length;
			while (*wanted == ',' || *wanted == ' ')
				wanted++;
		}
	}
	if (steam_server.linking)
	{
		char qr[256], error_word[24];
		int state = steam_link_poll(qr, sizeof(qr), error_word, sizeof(error_word));

		if ((state == STEAM_LINK_WAITING || state == STEAM_LINK_SCANNED) && qr[0] && strcmp(qr, steam_server.qr))
		{
			static char lines[16 * 1024];

			snprintf(steam_server.qr, sizeof(steam_server.qr), "%s", qr);
			/* (on the terminal only, never the log file or the control panel's
			log: the code signs whoever scans it in to the server's Steam link) */
			if (steam_link_qr_text(qr, lines, sizeof(lines)))
			{
				char *line = lines, *next;

				for (; *line; line = next)
				{
					next = strchr(line, '\n');
					if (next)
						*next++ = 0;
					else
						next = line + strlen(line);
					fprintf(stderr, "  %s\n", line);
				}
			}
			fprintf(stderr, "scan the QR code above with the Steam app (Steam Guard), or open %s "
				"on a phone signed in to Steam; it changes every so often\n", qr);
			fflush(stderr);
			platform_log("Steam link: a QR code is on the server's terminal");
		}
		else if (state == STEAM_LINK_DONE)
		{
			steam_server.linking = FALSE;
			platform_log("Steam linked; sv_workshop_get <item id> downloads Workshop items");
		}
		else if (state == STEAM_LINK_FAILED)
		{
			steam_server.linking = FALSE;
			platform_log("Steam link: %s", error_word[0] ? error_word : "Failed");
		}
	}
	for (index = 0; index < steam_server.watched_count; index++)
	{
		unsigned long long done = 0, total = 0;
		char error_word[24];
		int state = steam_link_progress(steam_server.watched[index], &done, &total, error_word, sizeof(error_word));
		long percent = total ? (long)(done * 100 / total) : 0;

		if (state == STEAM_BRIDGE_ITEM_INSTALLED)
		{
			platform_log("Workshop item %s installed; sv_maps lists its maps",
				steam_server.watched[index]);
			mcc_maps_rescan();
		}
		else if (state == STEAM_BRIDGE_ITEM_FAILED)
			platform_log("Workshop item %s: %s", steam_server.watched[index], error_word);
		else
		{
			/* (every tenth of the way) */
			if (state == STEAM_BRIDGE_ITEM_DOWNLOADING && percent / 10 != steam_server.percent[index] / 10)
			{
				steam_server.percent[index] = percent;
				platform_log("Workshop item %s: %ld%%", steam_server.watched[index], percent);
			}
			continue;
		}
		/* (done: no longer watched) */
		memmove(&steam_server.watched[index], &steam_server.watched[index + 1],
			sizeof(steam_server.watched[0]) * (size_t)(steam_server.watched_count - index - 1));
		memmove(&steam_server.percent[index], &steam_server.percent[index + 1],
			sizeof(steam_server.percent[0]) * (size_t)(steam_server.watched_count - index - 1));
		steam_server.watched_count--;
		index--;
	}
}

static void log_output(
	char const *output)
{
	while (*output)
	{
		char const *end = strchr(output, '\n');
		long length = end ? (long)(end - output) : (long)strlen(output);

		error(_error_silent, "dedicated:   %.*s", (int)length, output);
		output += length + (end ? 1 : 0);
	}
}

#ifdef HALO_SERVER
/* the server's state for the site (Delta Control's link): sv_status's, and
the players' numbers, names, teams and scores, and whether each has proved
a moderator key; never an address or a hardware id */
static void link_status(
	void)
{
	/* (at most the link's status: control_link.c's STATUS_SIZE) */
	static char text[24 * 1024];
	static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	struct command_output output;
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	boolean teams = game_has_teams(game);
	long count = get_players(players, NUMBEROF(players));
	long index;

	struct dedicated_status status;

	dedicated_server_get_status(&status);
	command_output_begin(&output, text, sizeof(text));
	command_output_printf(&output, "{\"name\": ");
	command_output_json_string(&output, status.name);
	command_output_printf(&output, ", \"version\": ");
	command_output_json_string(&output, updater_version());
	command_output_printf(&output, ", \"state\": \"%s\", \"map\": ", state_name(status.state, TRUE));
	command_output_json_string(&output, map_display_name(status.map));
	command_output_printf(&output, ", \"game_type\": ");
	command_output_json_string(&output, status.variant);
	command_output_printf(&output, ", \"playlist\": ");
	command_output_json_string(&output, status.playlist);
	command_output_printf(&output, ", \"player_count\": %ld, \"maximum_players\": %ld, \"uptime_seconds\": %lu, "
		"\"locked\": %s, \"late_join_hold\": %s, \"players\": [", count, status.maximum_players, status.uptime_seconds,
		host_rules_joins_locked() ? "true" : "false", host_rules_host_late_join_hold() ? "true" : "false");
	for (index = 0; index < count; index++)
	{
		struct server_player const *player = &players[index];
		char const *team = !teams ? NULL : player->team_index == 0 ? "red" : player->team_index == 1 ? "blue" : NULL;
		unsigned char key[32];

		command_output_printf(&output, "%s{\"number\": %ld, \"name\": ", index ? ", " : "", player->number);
		command_output_json_string(&output, player->name);
		command_output_printf(&output, ", \"team\": %s%s%s, \"score\": ", team ? "\"" : "", team ? team : "null",
			team ? "\"" : "");
		if (player->scored)
			command_output_printf(&output, "%ld", player->score);
		else
			command_output_printf(&output, "null");
		command_output_printf(&output, ", \"moderator_key_verified\": %s}",
			server_moderation_machine_key(player->machine_index, key) ? "true" : "false");
	}
	command_output_printf(&output, "]");
	/* (a matchmaking server's state: server_matchmaking.c) */
	{
		static char match[18 * 1024];

		if (server_matchmaking_status_json(match, sizeof(match)) > 0)
			command_output_printf(&output, ", %s", match);
	}
	command_output_printf(&output, "}");
	if (!output.truncated)
		server_link_set_status(text);
	(void)game;
}
#endif

/* ---------- blocked names (sv_name_filter) */

#define NAMES_MESSAGE "That name isn't allowed here. Pick another and rejoin."

/* the list file (blocked_names.txt in the data folder) read again; a file
that is not there leaves the list empty, and the filter does nothing */
static void names_load(
	void)
{
	static char text[NAMES_FILE_SIZE + 1];
	FILE *file = fopen("d:\\" SERVER_NAMES_FILE, "rb");
	size_t length;

	server_names_globals.loaded = TRUE;
	csmemset(server_names_globals.slots, 0, sizeof(server_names_globals.slots));
	if (!file)
	{
		server_names_clear();
		error(_error_silent, "dedicated: no %s in the data folder: the name filter blocks nothing", SERVER_NAMES_FILE);
		return;
	}
	length = fread(text, 1, NAMES_FILE_SIZE, file);
	fclose(file);
	text[length] = 0;
	error(_error_silent, "dedicated: %d blocked names from %s", server_names_parse(text, length), SERVER_NAMES_FILE);
}

/* the players' names looked at (a player who joined, or whose name
changed): one with a blocked name is warned, then kicked a few seconds on,
through sv_kick's own way (network_game_server_drop_machine). Their name is
never logged, nor their address */
static void names_update(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	struct dedicated_status status;
	unsigned long now = system_milliseconds();
	long index;

	if (now - server_names_globals.check_time < NAMES_CHECK_MILLISECONDS && server_names_globals.check_time)
		return;
	server_names_globals.check_time = now;
	dedicated_server_get_status(&status);
	if (!status.name_filter || !game)
	{
		csmemset(server_names_globals.slots, 0, sizeof(server_names_globals.slots));
		return;
	}
	if (!server_names_globals.loaded)
		names_load();
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *network_player = &game->players[index];
		unsigned int name[32];
		long length;
		boolean same;

		if (!network_player_is_valid(network_player))
		{
			server_names_globals.slots[index].checked = FALSE;
			server_names_globals.slots[index].kick_time = 0;
			continue;
		}
		for (length = 0; length < (long)NUMBEROF(network_player->name) && length < (long)NUMBEROF(name) &&
			network_player->name[length]; length++)
		{
			name[length] = (unsigned short)network_player->name[length];
		}
		same = server_names_globals.slots[index].checked &&
			server_names_globals.slots[index].machine_index == network_player->machine_index &&
			server_names_globals.slots[index].name_length == length &&
			!memcmp(server_names_globals.slots[index].name, name, (size_t)length * sizeof(name[0]));
		if (!same)
		{
			server_names_globals.slots[index].checked = TRUE;
			server_names_globals.slots[index].machine_index = network_player->machine_index;
			server_names_globals.slots[index].name_length = length;
			csmemcpy(server_names_globals.slots[index].name, name, (size_t)length * sizeof(name[0]));
			server_names_globals.slots[index].kick_time = 0;
			if (server_names_blocked(name, (int)length))
			{
				/* (a game that cannot show the warning is kicked at once) */
				boolean shown = server_moderation_notice(network_player->machine_index, TRUE, NULL, NAMES_MESSAGE);

				error(_error_silent, "dedicated: player %ld has a blocked name: warned, kicked in %d seconds", index + 1,
					shown ? (int)(NAMES_KICK_DELAY_MILLISECONDS / 1000) : 0);
				server_names_globals.slots[index].kick_time = shown ? now + NAMES_KICK_DELAY_MILLISECONDS : now;
				if (!server_names_globals.slots[index].kick_time)
					server_names_globals.slots[index].kick_time = 1;
			}
		}
		if (server_names_globals.slots[index].kick_time && (long)(now - server_names_globals.slots[index].kick_time) >= 0)
		{
			char target[96];
			char kicked_names[64];
			boolean ok;

			/* (the private audit file names them: who was kicked, for a
			moderator to find again) */
			machine_names(network_player->machine_index, kicked_names, sizeof(kicked_names));
			server_moderation_notice(network_player->machine_index, TRUE, "Kicked", NAMES_MESSAGE);
			ok = network_game_server_drop_machine(network_player->machine_index, _rejection_code_game_is_closed);
			/* (a machine that has not joined yet: tried again in a second) */
			server_names_globals.slots[index].kick_time = ok ? 0 : now + 1000;
			if (ok)
			{
				snprintf(target, sizeof(target), "player %ld (%s)", index + 1, kicked_names);
				server_audit("server", "name filter", SERVER_ROLE_OWNER, "sv_kick", target, "blocked name", TRUE, NULL);
				error(_error_silent, "dedicated: kicked player %ld: blocked name", index + 1);
			}
		}
	}
}

/* ---------- reserved names */

#define RESERVED_NAMES_FILE "reserved_names.txt"
#define RESERVED_NAMES_MESSAGE "That name is kept for the server and its bots. Pick another and rejoin."

/* the names the Red vs Blue bots module plays (rvb-server's cast): kept on
a server built with the bots, so no one passes for one of them */
static char const *const reserved_bot_names[] =
{
	"Sarge", "Grif", "Simmons", "Donut", "Church", "Tucker", "Caboose", "Tex", "Lopez", "Doc", "Sister",
	"Washington", "Carolina", "Meta", "York", "N. Dakota", "S. Dakota", "Wyoming", "Sheila",
};

/* reserved_names.txt (in the data folder) read again: a name a line, "#"
a comment; no file, no names of its own */
static void reserved_names_load(
	void)
{
	static char text[RESERVED_NAMES_FILE_SIZE + 1];
	FILE *file = fopen("d:\\" RESERVED_NAMES_FILE, "rb");
	size_t length;
	char *line;

	server_reserved_names.loaded = TRUE;
	server_reserved_names.count = 0;
	if (!file)
		return;
	length = fread(text, 1, RESERVED_NAMES_FILE_SIZE, file);
	fclose(file);
	text[length] = 0;
	for (line = strtok(text, "\r\n"); line && server_reserved_names.count < RESERVED_NAMES_KEPT;
		line = strtok(NULL, "\r\n"))
	{
		while (*line == ' ' || *line == '\t')
			line++;
		if (!*line || *line == '#')
			continue;
		snprintf(server_reserved_names.names[server_reserved_names.count++], sizeof(server_reserved_names.names[0]),
			"%s", line);
	}
	error(_error_silent, "dedicated: %d reserved names from %s", server_reserved_names.count, RESERVED_NAMES_FILE);
}

/* why a name passes for the server's (for the log), or NULL: BOT or SERVER
a word of it, a bot's (one of this game's, or the bots module's cast), the
server's own name, or reserved_names.txt's; a whole name matches as a
bans.txt name rule does (server_names_rule_matches: case, spaces and
look-alikes aside) */
static char const *reserved_name_reason(
	unsigned int const *name,
	long length,
	long machine_index,
	struct network_game const *game)
{
	struct dedicated_status status;
	long index;

	if (server_names_has_word(name, (int)length, "bot") || server_names_has_word(name, (int)length, "bots"))
		return "bot word";
	if (server_names_has_word(name, (int)length, "server"))
		return "server word";
	dedicated_server_get_status(&status);
	if (status.name[0] && server_names_rule_matches(status.name, name, (int)length))
		return "the server's name";
	if (SERVER_BOTS_ELSE(1, 0))
	{
		for (index = 0; index < (long)NUMBEROF(reserved_bot_names); index++)
		{
			if (server_names_rule_matches(reserved_bot_names[index], name, (int)length))
				return "a bot's name";
		}
	}
	/* (a bot of this game's, by whatever module: its name as it plays) */
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *other = &game->players[index];
		char text[64];
		long character;

		if (!network_player_is_valid(other) || other->machine_index == machine_index ||
			!SERVER_BOTS_ELSE(server_bots_machine_is_bot(other->machine_index), 0))
		{
			continue;
		}
		for (character = 0; character < (long)NUMBEROF(other->name) && character < (long)sizeof(text) - 1 &&
			other->name[character]; character++)
		{
			text[character] = other->name[character] < 0x80 ? (char)other->name[character] : '?';
		}
		text[character] = 0;
		if (text[0] && server_names_rule_matches(text, name, (int)length))
			return "a bot's name";
	}
	if (!server_reserved_names.loaded)
		reserved_names_load();
	for (index = 0; index < server_reserved_names.count; index++)
	{
		if (server_names_rule_matches(server_reserved_names.names[index], name, (int)length))
			return RESERVED_NAMES_FILE;
	}
	return NULL;
}

static boolean reserved_name_tell(
	struct network_player const *network_player)
{
	char line[128];

	snprintf(line, sizeof(line), "Server warning: %s", RESERVED_NAMES_MESSAGE);
#ifdef HALO_SERVER
	if (server_ce_player(network_player->machine_index, network_player->controller_index, NULL))
		return server_ce_tell(network_player->machine_index, network_player->controller_index, line);
#endif
	if (server_moderation_notice(network_player->machine_index, TRUE, NULL, RESERVED_NAMES_MESSAGE))
		return TRUE;
#ifdef HALO_GAME_BROWSER
	return chat_host_notice((int)network_player->machine_index, line) != 0;
#else
	return FALSE;
#endif
}

/* the players' names looked at against the reserved names (a player who
joined, or whose name changed), unless the setting is off: one whose name
passes for the server's is told why and kicked a few seconds on, as the
name filter kicks (never a bot of the server's own). The log names the
slot and the rule; the private audit file names the player */
static void reserved_names_update(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	unsigned long now = system_milliseconds();
	long index;

	if (now - server_reserved_names.check_time < NAMES_CHECK_MILLISECONDS && server_reserved_names.check_time)
		return;
	server_reserved_names.check_time = now;
	if (server_reserved_names.off || !game)
	{
		csmemset(server_reserved_names.slots, 0, sizeof(server_reserved_names.slots));
		return;
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *network_player = &game->players[index];
		unsigned int name[32];
		long length;
		boolean same;

		if (!network_player_is_valid(network_player) ||
			SERVER_BOTS_ELSE(server_bots_machine_is_bot(network_player->machine_index), 0) ||
			network_game_server_port_machine_is_virtual(network_player->machine_index))
		{
			server_reserved_names.slots[index].checked = FALSE;
			server_reserved_names.slots[index].kick_time = 0;
			continue;
		}
		for (length = 0; length < (long)NUMBEROF(network_player->name) && length < (long)NUMBEROF(name) &&
			network_player->name[length]; length++)
		{
			name[length] = (unsigned short)network_player->name[length];
		}
		same = server_reserved_names.slots[index].checked &&
			server_reserved_names.slots[index].machine_index == network_player->machine_index &&
			server_reserved_names.slots[index].name_length == length &&
			!memcmp(server_reserved_names.slots[index].name, name, (size_t)length * sizeof(name[0]));
		if (!same)
		{
			char const *reason = reserved_name_reason(name, length, network_player->machine_index, game);

			server_reserved_names.slots[index].checked = TRUE;
			server_reserved_names.slots[index].machine_index = network_player->machine_index;
			server_reserved_names.slots[index].name_length = length;
			csmemcpy(server_reserved_names.slots[index].name, name, (size_t)length * sizeof(name[0]));
			server_reserved_names.slots[index].kick_time = 0;
			if (reason)
			{
				/* (told as the conduct limits tell: a Custom Edition player in
				their chat by their own client, a Chupathingy game's notice, an
				OpenCE game's chat; a game told nothing is kicked at once) */
				boolean shown = reserved_name_tell(network_player);

				error(_error_silent, "dedicated: player %ld has a reserved name (%s): warned, kicked in %d seconds",
					index + 1, reason, shown ? (int)(NAMES_KICK_DELAY_MILLISECONDS / 1000) : 0);
				server_reserved_names.slots[index].kick_time = shown ? now + NAMES_KICK_DELAY_MILLISECONDS : now;
				if (!server_reserved_names.slots[index].kick_time)
					server_reserved_names.slots[index].kick_time = 1;
			}
		}
		if (server_reserved_names.slots[index].kick_time &&
			(long)(now - server_reserved_names.slots[index].kick_time) >= 0)
		{
			char target[96];
			char kicked_names[64];
			boolean ok;

			machine_names(network_player->machine_index, kicked_names, sizeof(kicked_names));
			server_moderation_notice(network_player->machine_index, TRUE, "Kicked", RESERVED_NAMES_MESSAGE);
#ifdef HALO_SERVER
			/* (a Custom Edition player: their client alone, never the server
			machine whose player they are) */
			if (server_ce_kick(network_player->machine_index, network_player->controller_index, NULL))
				ok = TRUE;
			else
#endif
			ok = network_game_server_drop_machine(network_player->machine_index, _rejection_code_game_is_closed);
			server_reserved_names.slots[index].kick_time = ok ? 0 : now + 1000;
			if (ok)
			{
				snprintf(target, sizeof(target), "player %ld (%s)", index + 1, kicked_names);
				server_audit("server", "reserved names", SERVER_ROLE_OWNER, "sv_kick", target, "reserved name", TRUE,
					NULL);
				error(_error_silent, "dedicated: kicked player %ld: reserved name", index + 1);
			}
		}
	}
}

void server_commands_set_reserved_names(
	boolean on)
{
	server_reserved_names.off = !on;
	/* (the file read again as it is turned on: an edited file is taken) */
	if (on)
		reserved_names_load();
}

boolean server_commands_reserved_names(
	void)
{
	return !server_reserved_names.off;
}

/* the players' names looked at against bans.txt's name rules (name=; a
player who joined, or whose name changed): one a rule names is banned as
sv_ban bans, told as sv_ban tells them, their machine refused with the
game's own ban refusal, and the machine's own line added to bans.txt
under a comment naming the rule, by its hardware id and address, so it
stays out whatever name it comes back under. Its address goes in bans.txt
alone, never the log */
static void name_bans_update(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	unsigned long now = system_milliseconds();
	long index;

	if (now - server_name_bans_globals.check_time < NAMES_CHECK_MILLISECONDS && server_name_bans_globals.check_time)
		return;
	server_name_bans_globals.check_time = now;
	if (!game)
	{
		csmemset(server_name_bans_globals.slots, 0, sizeof(server_name_bans_globals.slots));
		return;
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *network_player = &game->players[index];
		unsigned int name[32];
		char rule[96];
		long length;
		boolean same;
		boolean retry;
		boolean shared;

		if (!network_player_is_valid(network_player))
		{
			server_name_bans_globals.slots[index].checked = FALSE;
			server_name_bans_globals.slots[index].ban_waiting = FALSE;
			continue;
		}
		for (length = 0; length < (long)NUMBEROF(network_player->name) && length < (long)NUMBEROF(name) &&
			network_player->name[length]; length++)
		{
			name[length] = (unsigned short)network_player->name[length];
		}
		same = server_name_bans_globals.slots[index].checked &&
			server_name_bans_globals.slots[index].machine_index == network_player->machine_index &&
			server_name_bans_globals.slots[index].name_length == length &&
			!memcmp(server_name_bans_globals.slots[index].name, name, (size_t)length * sizeof(name[0]));
		if (same && !server_name_bans_globals.slots[index].ban_waiting)
			continue;
		retry = same;
		server_name_bans_globals.slots[index].checked = TRUE;
		server_name_bans_globals.slots[index].machine_index = network_player->machine_index;
		server_name_bans_globals.slots[index].name_length = length;
		csmemcpy(server_name_bans_globals.slots[index].name, name, (size_t)length * sizeof(name[0]));
		server_name_bans_globals.slots[index].ban_waiting = FALSE;
		shared = FALSE;
		if (!network_distributed_name_banned(name, (int)length, rule, sizeof(rule)))
		{
#ifdef HALO_SERVER
			/* (the shared bans file's name rules: the machine banned in it,
			for every server reading it) */
			shared = server_shared_bans_name_banned(name, (int)length, rule, sizeof(rule));
#endif
			if (!shared)
				continue;
		}
		{
			static struct server_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
			struct server_player const *player = NULL;
			long count = get_players(players, NUMBEROF(players));
			long other;
			char names[96];
			char reason[160];
			char comment[256];
			char target[96];
			char when[32] = "";
			time_t clock = time(NULL);
			struct tm *local = localtime(&clock);

			for (other = 0; other < count && !player; other++)
			{
				if (players[other].number == index + 1)
					player = &players[other];
			}
			if (!player)
				continue;
			if (local)
				strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
			machine_names(player->machine_index, names, sizeof(names));
			snprintf(reason, sizeof(reason), "banned by the server: %sname rule %s", shared ? "shared " : "", rule);
			snprintf(comment, sizeof(comment), "%s %sname rule name=%s matched \"%s\": their machine is banned on the "
				"next line", when, shared ? "shared bans file's " : "", rule, player->name);
			snprintf(target, sizeof(target), "player %ld (%s)", index + 1, player->name);
#ifdef HALO_SERVER
			/* (a Custom Edition player: by their address, which their next
			join is checked against, as sv_ban bans them) */
			{
				unsigned long address = 0;

				if (server_ce_kick(player->machine_index, player->controller_index, &address))
				{
					network_distributed_ban_comment(comment);
					network_distributed_ban_until(NONE, address, player->name, reason, 0);
					if (shared)
						server_shared_bans_ban_machine(NONE, address, player->name, reason, 0, NULL, 0);
					server_audit("server", "name rule", SERVER_ROLE_OWNER, shared ? "sv_ban_shared" : "sv_ban", target,
						reason, TRUE, NULL);
					platform_log("banned %s (Custom Edition, a bans.txt name rule)", player->name);
					continue;
				}
			}
#endif
			/* (told once, not each time a drop is tried again) */
			if (!retry)
				server_moderation_notice(player->machine_index, TRUE, "Banned", "forever");
#ifdef HALO_SERVER
			/* (before the drop, while the machine's proofs are its own; once,
			the machine's address told: it has joined) */
			if (shared && network_game_server_machine_address(player->machine_index))
			{
				server_shared_bans_ban_machine(player->machine_index,
					network_game_server_machine_address(player->machine_index), names, reason, 0, NULL, 0);
			}
#endif
			if (!network_game_server_drop_machine(player->machine_index, _rejection_code_blacklisted_machine))
			{
				/* (a machine that has not joined yet: tried again) */
				server_name_bans_globals.slots[index].ban_waiting = TRUE;
				continue;
			}
			network_distributed_ban_comment(comment);
			network_distributed_ban_until(player->machine_index,
				network_game_server_machine_address(player->machine_index), names, reason, 0);
			server_audit("server", "name rule", SERVER_ROLE_OWNER, shared ? "sv_ban_shared" : "sv_ban", target, reason,
				TRUE, NULL);
			platform_log("banned %s (a %s name rule)", names, shared ? "shared bans file" : "bans.txt");
		}
	}
}

void server_commands_set_name_filter(
	boolean name_filter)
{
	dedicated_server_set_name_filter(name_filter);
	/* (the list read again as it is turned on: an edited file is taken) */
	if (name_filter)
		names_load();
}

static boolean command_name_filter(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	struct dedicated_status status;
	struct command_line set_line;
	char problem[96];
	char set_text[64];
	boolean on;

	dedicated_server_get_status(&status);
	if (line->count == 1)
	{
		if (!server_names_globals.loaded)
			names_load();
		command_output_printf(output, "%d (%d blocked names in %s)\n", status.name_filter ? 1 : 0, server_names_count(),
			SERVER_NAMES_FILE);
		return TRUE;
	}
	if (!strcmp(line->words[1], "1") || !_stricmp(line->words[1], "on") || !_stricmp(line->words[1], "true"))
		on = TRUE;
	else if (!strcmp(line->words[1], "0") || !_stricmp(line->words[1], "off") || !_stricmp(line->words[1], "false"))
		on = FALSE;
	else
	{
		command_output_printf(output, "sv_name_filter is 0 or 1\n");
		return FALSE;
	}
	/* (the environment's wins over the settings file: then until a restart) */
	if (getenv("HALO_DEDICATED_NAME_FILTER") && getenv("HALO_DEDICATED_NAME_FILTER")[0])
	{
		server_commands_set_name_filter(on);
		error(_error_silent, "dedicated: a command turns the name filter %s", on ? "on" : "off");
		command_output_printf(output, "the name filter is %s until a restart (HALO_DEDICATED_NAME_FILTER is set in "
			"the server's environment)\n", on ? "on" : "off");
		return TRUE;
	}
	/* (else as sv_set name_filter, saved in the settings file) */
	snprintf(set_text, sizeof(set_text), "sv_set name_filter %s", on ? "true" : "false");
	if (!command_line_parse(set_text, &set_line, problem, sizeof(problem)))
		return FALSE;
	return server_admin_set(&set_line, json, output);
}

/* ---------- public code */

void server_commands_update(
	void)
{
	static struct command_actor const startup_actor = { "startup", "", SERVER_ROLE_OWNER, SERVER_PERMISSION_ALL };
	struct command_output output;

	if (!server_commands_globals.started)
	{
		server_commands_globals.started = TRUE;
		server_roles_start();
		load_startup_commands();
		names_load();
#ifdef HALO_SERVER
		server_control_start();
		server_link_begin();
#endif
	}
	server_moderation_update();
#ifdef HALO_SERVER
	/* the OPs (sv_op): their sign-ins and chat commands */
	chat_set_op_check(server_ops_chat_check);
#else
	(void)server_ops_chat_check;
#endif
	server_ops_update();
	/* the server's Lua scripts (port/linux/game/lua_sapp.c): sapp/init.txt,
	timers, joins and leaves */
	lua_sapp_update();
	names_update();
	reserved_names_update();
	name_bans_update();
	steam_update();
	server_conduct_update();
#ifdef HALO_SERVER
	/* the combat log (server_combat.h): aim, minutes, flags' actions */
	server_combat_update();
	/* the chat votes (server_votes.h) */
	server_votes_update();
	server_gamespy_update();
	server_ce_update();
	server_identity_update();
	server_delta_only_update();
#endif
#ifdef HALO_SERVER
	/* the console's and the control API's, as they came */
	for (;;)
	{
		char line[COMMAND_LINE_MAXIMUM_LENGTH + 1];
		char source[96];
		int flags = 0;
		unsigned int permissions = 0;
		int role = 0;
		int ticket = server_control_next(line, sizeof(line), source, sizeof(source), &flags, &permissions, &role);
		struct command_actor actor;
		char *space;
		boolean ok;

		if (!ticket)
			break;
		if (flags & CONTROL_NOTICE)
		{
			error(_error_silent, "control: %s", line);
			continue;
		}
		if (!(flags & CONTROL_QUIET))
			error(_error_silent, "control: %s: %s", source, line);
		/* (the source: "console", "api <name> <id>", "web <name> <id>",
		"site <handle>") */
		space = strchr(source, ' ');
		if (space)
			*space = 0;
		actor.via = source;
		actor.name = space ? space + 1 : "";
		actor.role = role;
		actor.permissions = permissions;
		server_command_running.payload = server_control_payload(ticket);
		command_output_begin(&output, server_command_output, sizeof(server_command_output));
		ok = execute(line, (flags & CONTROL_JSON) ? TRUE : FALSE, &output, &actor);
		server_command_running.payload = NULL;
		/* (JSON cut short is no JSON) */
		if ((flags & CONTROL_JSON) && output.truncated)
		{
			command_output_begin(&output, server_command_output, sizeof(server_command_output));
			command_output_printf(&output, "{\"error\": \"the output is too long\"}");
			ok = FALSE;
		}
		else if (output.truncated)
			csstrcpy(output.text + output.size - 5, "...\n");
		server_control_finish(ticket, ok, server_command_output);
	}
#endif
#ifdef HALO_SERVER
	/* the site's (Delta Control's link), one a frame: run as the site's
	account, with the role this server's copy of the site's list gives it */
	{
		char line[COMMAND_LINE_MAXIMUM_LENGTH + 1];
		char handle[48];
		unsigned int id;

		if (server_link_next_command(line, sizeof(line), handle, sizeof(handle), &id))
		{
			struct command_actor actor;
			boolean ok;

			actor.via = "site";
			actor.name = handle;
			actor.role = server_roles_site_handle_role(handle);
			actor.permissions = server_role_permissions(actor.role);
			error(_error_silent, "control: site %s: %s", handle, line);
			command_output_begin(&output, server_command_output, sizeof(server_command_output));
			if (!actor.role)
			{
				command_output_printf(&output, "%s has no role on this server\n", handle);
				server_audit("site", handle, 0, line, NULL, "refused: no role", FALSE, NULL);
				ok = FALSE;
			}
			else
				ok = execute(line, FALSE, &output, &actor);
			log_output(server_command_output);
			server_link_finish_command(id, ok ? 1 : 0, server_command_output);
		}
		/* the server's state, for the site, every few seconds */
		if (system_milliseconds() - server_commands_globals.link_status_time >= 5000 ||
			!server_commands_globals.link_status_time || server_matchmaking_status_changed())
		{
			server_commands_globals.link_status_time = system_milliseconds();
			link_status();
		}
	}
#endif
	/* the startup commands, once the server first hosts */
	if (!server_commands_globals.startup_run && hosting())
	{
		long index;

		server_commands_globals.startup_run = TRUE;
		for (index = 0; index < server_commands_globals.startup_count; index++)
		{
			char const *line = server_commands_globals.startup[index];

			error(_error_silent, "dedicated: startup: %s", line);
			command_output_begin(&output, server_command_output, sizeof(server_command_output));
			execute(line, FALSE, &output, &startup_actor);
			log_output(server_command_output);
		}
	}
}

#endif
