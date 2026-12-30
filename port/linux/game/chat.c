/*
CHAT.C

Text chat between Chupathingy machines (chat.h; docs/delta/peer.md, Chat), over
Delta Peer (delta_chat_game.h), and bridged to OpenCE's own text chat
(delta_chat_bridge.h), which goes over the game's distributed messages.
OpenCE machines never agree to Delta's chat capability; a host sends them
its lines as OpenCE's chat_down, takes theirs as chat_up and tells them its
settings in chat_config, and a client whose host is OpenCE's says and hears
lines the same way. Each line goes to a machine one way or the other, never
both.

The host (a player's, or a dedicated server) routes. Delta Peer checks a
line's session, sequence, rate, repeat and text, and its machine's mute;
here its speaker is named from the host's own player list, the host's mode
and filter are applied, and the line goes to each machine whose player may
hear it (everyone, or the speaker's team). The host's own player, if it has
one, is a listener and a speaker like any other. Nothing of what is said is
written down.

Each copy shows the lines in the HUD's own font, at the lower left above
the motion tracker: a few at once, each fading after a while, the name in
its team's color. T says a line to everyone and Y to the team (the keys are
config.toml's controls.chat_all and _team); while the line is typed the
keyboard drives nothing else. H (controls.chat_log) shows the recent lines
and the players, where M mutes one for this copy alone. A controller has
quick lines: D-pad up picks the next, D-pad down says it.

Settings: chat.enabled, chat.show, chat.filter (with the blocked names
list built in and the player's own chat.filter_file), chat.streamer_mode
and chat.quick_messages; a player's host network.chat and
network.chat_filter; a dedicated server its own (chat_host_set).

The host decides the bridge for its own game: OpenCE machines may chat when
its chat is on and network.chat_legacy (a dedicated server's chat_legacy)
lets them. A client takes its host's lines only over the host's stream and
says nothing till the host's settings allow it; the player's own chat
settings (chat.enabled, chat.show, the filter, mutes) decide the rest, as for
Delta's lines. An OpenCE machine's line
passes the same checks as a Delta machine's (the budget, the text, the mute,
the host's mode and filter), and a refusal is told it as the host's notice.
Text goes to OpenCE as UTF-8 where the other side takes it (their network
version 45: a client that offered join bit 14, a host whose settings set
their UTF-8 flag), else as printable ASCII (delta_chat_bridge_to_ascii); at
most 63 bytes either way. Their text comes as UTF-8, checked
(delta_chat_bridge_clean_utf8). A message of the wrong size is dropped, said in the log
once.

Between a network game's rounds, in its lobby, OpenCE's builds of
2026-12-14 on chat with three kinds of their own (108 to 110: the same
entries, a line's player its place in the network game's list, over the
sender's stream; network_distributed.c's network_distributed_lobby_*). The
bridge takes them the same way: a host of ours tells its OpenCE machines its
settings there every few seconds and sends them the lobby's lines, and takes
theirs; a client of ours with an OpenCE host says and hears the lobby's lines
once the host's settings came. Written from OpenCE's wire format (chester's
and Guven's, OpenCE PR #904).

debug.chat_test runs a script of lines, for the automated tests.

A console with Delta Peer as a client (HALO_CONSOLE_DELTA) has the client's
part only: the lines heard (an OpenCE host's too, over its stream), the
server's, the quick lines, and a USB
keyboard's T, Y and H (port/xbox/game/xbox_chat_keys.c); it never hosts on
Delta, so the host's routing and its filter are left out, and its log
keeps fewer lines. HALO_CONSOLE_NO_CHAT leaves all of it out.
*/

#ifdef HALO_PORT_CHAT

/* (the host's routing: the desktop builds and the dedicated server) */
#ifdef HALO_GAME_BROWSER
#define CHAT_HOST
#endif

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "input/input.h"
#include "interface/hud_messaging.h"
#include "interface/ui_widget.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/unicode.h"
#include "net_monitor.h"
#include "halo_keyboard.h"
#include "network_coop.h"
#include "network_distributed.h"
#include "networking/opence_wire.h"
#include "opence_welcome.h"
#include "../src/delta_chat.h"
#include "../src/delta_chat_bridge.h"
#include "../src/delta_chat_game.h"
#include "../src/delta_moderation.h"

#include "chat.h"
#include "lua_sapp.h"
#ifdef HALO_GAME_BROWSER
#include "../src/ui_overlay.h"
#include "lobby_screen.h"
#endif
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
#include "halo_profile_screen.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int config_boolean(char const *name);
char const *config_string(char const *name);
unsigned long config_changes(void);
void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	/* the lines kept for the log, and shown over the game at once */
#ifdef CHAT_HOST
	LOG_LINES = 48,
#else
	LOG_LINES = 16,
#endif
	SHOWN_LINES = 4,
	LOG_SHOWN_LINES = 12,
	/* a line shows this long, then fades for this long (milliseconds) */
	LINE_TIME = 6000,
	FADE_TIME = 1000,
	/* a refusal or note of this copy's shows a little shorter */
	NOTE_TIME = 5000,
	/* a line's text and name as kept (UCS-2, as the game's fonts) */
	TEXT_LENGTH = DELTA_WIRE_CHAT_TEXT_SIZE + 1,
	NAME_LENGTH = 24,
	/* the line typed: bytes (ASCII typed; UTF-8 on the wire) */
	INPUT_SIZE = DELTA_WIRE_CHAT_SAY_CHARACTERS + 1,
	MAXIMUM_MUTES = 32,
	MAXIMUM_QUICK = 12,
	QUICK_SIZE = 64,
	/* the quick line picked shows this long before it is put away */
	QUICK_TIME = 4000,
	MACHINES = 128,
#ifdef CHAT_HOST
	PLAYERS = 128,
#else
	/* (a console's log lists the players its game holds) */
	PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
#endif
	NO_TEAM = -1,
	/* the host's settings told each OpenCE machine again this often (as
	OpenCE's host does: one that joined since learns them) */
	BRIDGE_CONFIG_TIME = 3000,
	/* the server's lines kept in the chat, a host's notices and Delta's
	server lines alike: the same line again within this long of its last
	coming (milliseconds) is left out, of the last few (a host that sends
	a line both ways, or a screen of notices sent each second); one the
	host repeats on purpose, further apart, shows each time (game issue
	#1530) */
	NOTICE_REPEAT_TIME = 2000,
	NOTICE_RECENT = 8,
};

/* a line's look: who said it */
enum
{
	_entry_player,
	_entry_moderator,
	_entry_server,
	_entry_system,
	/* this copy's own word (a refusal, a hint): never sent */
	_entry_note,
};

struct chat_entry
{
	unsigned long time;
	short kind;
	short scope;
	short team;
	short machine;
	/* a notice the banner shows already: the log has it, the HUD does not */
	boolean log_only;
	/* its blocked words starred out (chat.filter mask): the stars drawn dim */
	boolean masked;
	wchar_t name[NAME_LENGTH];
	wchar_t text[TEXT_LENGTH];
};

struct chat_mute
{
	short machine;
	wchar_t name[NAME_LENGTH];
};

/* ---------- globals */

static struct
{
	boolean ready;
	/* the log */
	struct chat_entry log[LOG_LINES];
	unsigned long log_count;
	/* the client's: the host's lines read so far, its refusals, the
	server's notices (moderation's banner) */
	unsigned int received_read;
	unsigned int refused_read;
	unsigned int notice_read;
	boolean said_no_host;
	/* the line typed */
	boolean typing;
	short typing_scope;
	char input[INPUT_SIZE];
	short input_length;
	short sent_scope;
	unsigned long actions_held;
	/* the log open, and the player chosen in it */
	boolean log_open;
	short log_choice;
	/* the controller's quick lines: picked, and since when */
	short quick_index;
	unsigned long quick_time;
	boolean quick_shown;
	byte dpad_up, dpad_down;
	/* mutes of this copy's (the game's machine and the name) */
	struct chat_mute mutes[MAXIMUM_MUTES];
	short mute_count;
	/* the filter of what is shown (the built-in list and the player's),
	read again when config.toml changes */
	struct delta_chat_filter filter;
	boolean filter_loaded;
	unsigned long filter_read_at;
	/* the host's */
	boolean host_registered;
	boolean host_set;
	int host_mode;
	int host_filtering;
	/* (whether OpenCE machines may chat; set: a dedicated server's) */
	boolean host_legacy_set;
	boolean host_legacy;
	/* the host repeats the announcer's multi-kills and sprees in the chat
	(set: a dedicated server's chat_announcer; else a player's host's
	network.chat_announcer) */
	boolean host_announcer_set;
	boolean host_announcer;
	/* (seconds a player's chat pauses past the rate; set: a dedicated
	server's) */
	boolean host_cooldown_set;
	int host_cooldown;
	/* each pause twice the last (delta_chat_strikes.h) */
	boolean host_cooldown_grows;
	/* a dedicated server's welcome (empty: none), and the machines sent it
	since their player joined */
	char host_welcome[DELTA_WIRE_CHAT_TEXT_SIZE + 1];
	/* the welcome reaches every player (a dedicated server's
	welcome_everyone): OpenCE players as the host's notice even while their
	chat is off, the OpenCE line's own text in its place when one is set */
	boolean host_welcome_everyone;
#ifdef CHAT_HOST
	boolean welcomed[MACHINES];
	struct delta_chat_filter host_filter;
	/* the line to OpenCE players that this is a Chupathingy game: on (set:
	a dedicated server's; else a player's host's network.opence_welcome),
	its text (empty: the default), and who was sent it */
	boolean opence_welcome_set;
	boolean opence_welcome_on;
	char opence_welcome_text[OPENCE_WELCOME_TEXT_SIZE];
	struct opence_welcome opence_welcome;
#endif
	int (*moderator_check)(int machine_index);
	int (*op_check)(int machine_index, int slot, char const *text, int length);
	/* the part played last frame (a new game starts the log's state again) */
	int role;
	/* debug.chat_test: where its script is, and when it started */
	char const *test_next;
	unsigned long test_start;
	/* OpenCE's chat (delta_chat_bridge.h). A client's: its host's settings
	as last sent (none till they come, in each game). The host's: the
	settings each OpenCE machine was last sent, and when, and its budget.
	A malformed message said in the log once */
	boolean bridge_known;
	int bridge_flags;
#ifdef CHAT_HOST
	boolean bridge_sent[MACHINES];
	int bridge_sent_flags[MACHINES];
	unsigned long bridge_sent_time[MACHINES];
	struct delta_chat_bridge_budget bridge_budgets[MACHINES];
#endif
	boolean bridge_logged;
	/* ... in the lobby between rounds (108 to 110): a client's host's
	settings there (none till they come) and the machine running the game
	(-1 not said); the host's settings each OpenCE machine was last sent
	there, and when */
	boolean lobby_known;
	int lobby_flags;
	int lobby_host_machine;
#ifdef CHAT_HOST
	boolean lobby_sent[MACHINES];
	int lobby_sent_flags[MACHINES];
	unsigned long lobby_sent_time[MACHINES];
#endif
	/* the server's lines put in the chat lately (their fingerprints, and
	when) */
	delta_u32 notice_fingerprints[NOTICE_RECENT];
	unsigned long notice_times[NOTICE_RECENT];
	short notice_next;
} chat;

/* ---------- text */

/* UTF-8 (length bytes) to the game's UCS-2, characters past it as '?' */
static void utf8_to_wide(char const *text, int length, wchar_t *out, int size)
{
	unsigned char const *bytes = (unsigned char const *)text;
	int index = 0, count = 0;

	while (index < length && count < size - 1)
	{
		unsigned long code = bytes[index];
		int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 : 0;
		int step;

		if (more)
			code &= more == 1 ? 0x1F : more == 2 ? 0x0F : 0x07;
		for (step = 1; step <= more && index + step < length; step++)
			code = (code << 6) | (bytes[index + step] & 0x3F);
		index += more + 1;
		out[count++] = code < 0x20 || code > 0xFFFF ? L'?' : (wchar_t)code;
	}
	out[count] = 0;
}

/* the game's UCS-2 to UTF-8: its length */
static int wide_to_utf8(wchar_t const *text, int maximum_characters, char *out, int size)
{
	int length = 0, index;

	for (index = 0; index < maximum_characters && text[index]; index++)
	{
		unsigned long code = (unsigned short)text[index];

		if (code < 0x80)
		{
			if (length + 1 > size - 1)
				break;
			out[length++] = (char)code;
		}
		else if (code < 0x800)
		{
			if (length + 2 > size - 1)
				break;
			out[length++] = (char)(0xC0 | (code >> 6));
			out[length++] = (char)(0x80 | (code & 0x3F));
		}
		else
		{
			if (length + 3 > size - 1 || (code >= 0xD800 && code <= 0xDFFF))
				break;
			out[length++] = (char)(0xE0 | (code >> 12));
			out[length++] = (char)(0x80 | ((code >> 6) & 0x3F));
			out[length++] = (char)(0x80 | (code & 0x3F));
		}
	}
	out[length] = 0;
	return length;
}

static void wide_from_ascii(char const *text, wchar_t *out, int size)
{
	int index;

	for (index = 0; text[index] && index < size - 1; index++)
		out[index] = (wchar_t)(unsigned char)text[index];
	out[index] = 0;
}

static boolean same_wide(wchar_t const *a, wchar_t const *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

/* ---------- the game's players */

static struct network_game *chat_game(void)
{
	return network_game_get_game();
}

/* the part this copy plays (as delta_peer_game_role: 1 a client, 2 the
host, 0 none): Delta's, or, with no Delta session (Delta off, or not
started), the game's own in a network game, for OpenCE's chat */
/* (OpenCE's lobby chat) this copy hosts a network game, or joined one,
between its rounds: in its lobby, or loading the next */
static boolean lobby_hosting(void)
{
	return global_network_game_server_get() != NULL && network_distributed_between_rounds();
}

static boolean lobby_joined(void)
{
	return global_network_game_server_get() == NULL && global_network_game_client_get() != NULL &&
		network_distributed_between_rounds();
}

/* (OpenCE's UTF-8 chat, network version 45) the host's: whether an
OpenCE machine offered it in its join (join bit 14), so its lines go to it as
UTF-8, else as ASCII; a client's: whether its host's settings, the round's or
the lobby's, take it, so its lines go up as UTF-8, else as ASCII */
#ifdef CHAT_HOST
static boolean bridge_machine_utf8(short machine)
{
	return machine >= 0 && opence_wire_host_machine_utf8_chat(machine);
}
#endif

static boolean bridge_host_utf8(void)
{
	return ((lobby_joined() ? chat.lobby_flags : chat.bridge_flags) & DELTA_CHAT_BRIDGE_UTF8) != 0;
}

static int chat_role(void)
{
	int role = delta_peer_game_role();

	if (!role && game_in_progress())
	{
		if (game_connection() == _game_connection_network_server)
			role = 2;
		else if (game_connection() == _game_connection_network_client)
			role = 1;
	}
	/* (and in the lobby, with no Delta session: an OpenCE host's, its chat
	there OpenCE's lobby chat) */
	if (!role && lobby_hosting())
		role = 2;
	else if (!role && lobby_joined())
		role = 1;
	return role;
}

/* whether the game has teams (co-op: everyone is one team) */
static boolean game_teams(struct network_game const *game)
{
	if (network_coop_active())
		return TRUE;
	return game && game->variant.universal_variant.teams;
}

/* a machine's first player (its index in the game's list), or NONE */
static long machine_player(struct network_game const *game, long machine_index)
{
	long index;

	if (!game || machine_index < 0)
		return NONE;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		if (network_player_is_valid((struct network_player *)&game->players[index]) &&
			game->players[index].machine_index == machine_index)
		{
			return index;
		}
	}
	return NONE;
}

static short player_team(struct network_game const *game, long player_index)
{
	if (network_coop_active())
		return 0;
	if (!game || player_index < 0 || player_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
		!network_player_is_valid((struct network_player *)&game->players[player_index]))
	{
		return NO_TEAM;
	}
	return game->players[player_index].team_index;
}

/* ---------- the log */

static struct chat_entry *log_add(short kind, short scope, short team, short machine, wchar_t const *name,
	wchar_t const *text)
{
	struct chat_entry *entry = &chat.log[chat.log_count % LOG_LINES];

	csmemset(entry, 0, sizeof(*entry));
	entry->time = system_milliseconds();
	entry->kind = kind;
	entry->scope = scope;
	entry->team = team;
	entry->machine = machine;
	if (name)
		ustrncpy(entry->name, name, NAME_LENGTH - 1);
	ustrncpy(entry->text, text, TEXT_LENGTH - 1);
	chat.log_count++;
	return entry;
}

static void note(char const *text)
{
	wchar_t wide[TEXT_LENGTH];

	wide_from_ascii(text, wide, TEXT_LENGTH);
	log_add(_entry_note, 0, NO_TEAM, NONE, NULL, wide);
}

/* the log's last lines, newest last, as UTF-8 "name: text" (a notice's
text alone), for a second screen (second_screen.c): their count */
int chat_recent_lines(char lines[][160], int maximum)
{
	long index, first = (long)chat.log_count - LOG_LINES;
	int count = 0;

	if (first < (long)chat.log_count - maximum)
		first = (long)chat.log_count - maximum;
	if (first < 0)
		first = 0;
	for (index = first; index < (long)chat.log_count && count < maximum; index++)
	{
		struct chat_entry const *entry = &chat.log[index % LOG_LINES];
		int length = 0;

		if (entry->name[0])
		{
			length = wide_to_utf8(entry->name, NAME_LENGTH, lines[count], 160);
			length += snprintf(lines[count] + length, (size_t)(160 - length), ": ");
		}
		wide_to_utf8(entry->text, TEXT_LENGTH, lines[count] + length, 160 - length);
		count++;
	}
	return count;
}

void chat_note(char const *text)
{
	if (text && text[0])
		note(text);
}

static boolean muted(short machine, wchar_t const *name)
{
	short index;

	for (index = 0; index < chat.mute_count; index++)
	{
		if (chat.mutes[index].machine == machine && same_wide(chat.mutes[index].name, name))
			return TRUE;
	}
	return FALSE;
}

/* the filter of what is shown: the built-in list, and the player's file */
static void filter_read(void)
{
#ifdef CHAT_HOST
	char const *file = config_string("chat.filter_file");
	static char text[32768];
	int length;
#endif

	if (chat.filter_loaded && chat.filter_read_at == config_changes())
		return;
	chat.filter_loaded = TRUE;
	chat.filter_read_at = config_changes();
	delta_chat_filter_clear(&chat.filter);
	delta_chat_filter_add(&chat.filter, delta_chat_blocked_words, (int)strlen(delta_chat_blocked_words), TRUE);
#ifdef CHAT_HOST
	/* (a console has the built-in list alone: no 32 KB for a file) */
	length = delta_peer_game_read_save_file(file, text, (int)sizeof(text));
	if (length > 0)
	{
		platform_log("chat: %d words of your own blocked (%s)", delta_chat_filter_add(&chat.filter, text, length,
			FALSE), file);
	}
#endif
}

/* whether the server's line came within NOTICE_REPEAT_TIME of its last
coming (its text, spaces at either end left out): a burst of the same line
shows once, however long it goes on; either way, it is noted as come now */
static boolean server_line_repeated(char const *text, int length)
{
	unsigned long now = system_milliseconds();
	delta_u32 fingerprint;
	int index;

	while (length > 0 && *text == ' ')
	{
		text++;
		length--;
	}
	while (length > 0 && text[length - 1] == ' ')
		length--;
	fingerprint = delta_chat_fingerprint(text, length);
	for (index = 0; index < NOTICE_RECENT; index++)
	{
		if (chat.notice_times[index] && chat.notice_fingerprints[index] == fingerprint &&
			now - chat.notice_times[index] < NOTICE_REPEAT_TIME)
		{
			chat.notice_times[index] = now ? now : 1;
			return TRUE;
		}
	}
	chat.notice_fingerprints[chat.notice_next] = fingerprint;
	chat.notice_times[chat.notice_next] = now ? now : 1;
	chat.notice_next = (short)((chat.notice_next + 1) % NOTICE_RECENT);
	return FALSE;
}

/* a player's or the server's line heard (or the host's own): kept, as the
player's settings say */
static void line_heard(struct delta_wire_chat_line const *line)
{
	struct network_game *game = chat_game();
	char const *filter_mode = config_string("chat.filter");
	char const *show = config_string("chat.show");
	boolean streamer = config_boolean("chat.streamer_mode");
	boolean server = line->kind == _delta_chat_kind_server || line->kind == _delta_chat_kind_system;
	char masked[DELTA_WIRE_CHAT_TEXT_SIZE + 1];
	wchar_t name[NAME_LENGTH], text[TEXT_LENGTH];
	short team = NO_TEAM;
	short machine = line->speaker_machine == DELTA_WIRE_NO_MACHINE ? NONE : line->speaker_machine;
	int blocked;

	/* (debug.chat_test, the automated tests' alone: each line heard said in
	the log, where it was heard; nothing said is written down otherwise) */
	{
		char const *script = config_string("debug.chat_test");

		if (script && script[0])
		{
			platform_log("chat test: heard %s%.*s: %.*s", network_distributed_between_rounds() ? "(lobby) " : "",
				(int)line->name_length, line->name, (int)line->length, line->text);
		}
	}
	/* (the server monitor counts every line heard, and keeps the server's) */
	net_monitor_chat(!server ? 0 : line->kind == _delta_chat_kind_server ? 1 : 2, line->length,
		server ? line->text : NULL);
	if (server)
	{
		if (!config_boolean("display.server_messages") || server_line_repeated(line->text, line->length))
			return;
	}
	else
	{
		long local = local_player_get_player_index(local_player_get_next(NONE));
		short own_team = NO_TEAM;

		if (!config_boolean("chat.enabled") || !strcmp(show, "off"))
			return;
		team = player_team(game, line->speaker_player == 255 ? NONE : line->speaker_player);
		if (local != NONE)
			own_team = (short)player_get(local)->team_index;
		if (!strcmp(show, "team") && (!game_teams(game) || team != own_team) &&
			machine != network_game_client_get_local_machine_index())
		{
			return;
		}
	}
	utf8_to_wide(line->name, line->name_length, name, NAME_LENGTH);
	if (!server && machine != NONE && muted(machine, name))
		return;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	/* (the speaker as the scoreboard shows them: a verified player by their
	Delta name, an impersonation masked, a faked @ taken off) */
	if (!server && line->speaker_player != 255)
	{
		wchar_t shown[NAME_LENGTH];

		if (profile_names_player(line->speaker_player, shown, NAME_LENGTH))
		{
			ustrncpy(name, shown, NAME_LENGTH - 1);
			name[NAME_LENGTH - 1] = 0;
		}
	}
#endif
	filter_read();
	blocked = delta_chat_filter_check(&chat.filter, line->text, line->length, masked, (int)sizeof(masked));
	if (blocked && !server)
	{
		if (!strcmp(filter_mode, "hide"))
			return;
		if (!strcmp(filter_mode, "show") && !streamer)
			snprintf(masked, sizeof(masked), "%.*s", line->length, line->text);
	}
	else
		snprintf(masked, sizeof(masked), "%.*s", line->length, line->text);
	utf8_to_wide(masked, (int)strlen(masked), text, TEXT_LENGTH);
	/* (a streamer shows a player's team, never their name) */
	if (streamer && !server && machine != network_game_client_get_local_machine_index())
	{
		wide_from_ascii(team == 0 && game_teams(game) ? "Red" : team == 1 && game_teams(game) ? "Blue" : "Player",
			name, NAME_LENGTH);
	}
	log_add(server ? (line->kind == _delta_chat_kind_server ? _entry_server : _entry_system) :
		line->kind == _delta_chat_kind_moderator ? _entry_moderator : _entry_player, line->scope, team, machine, name,
		text)->masked = blocked && !server && (strlen(masked) != (size_t)line->length ||
		memcmp(masked, line->text, (size_t)line->length) != 0);
}

/* ---------- OpenCE's chat: sending */

/* a message of OpenCE's chat: the distributed header and one entry */
struct bridge_message
{
	struct distributed_message_header header;
	unsigned char entry[DELTA_CHAT_BRIDGE_LINE_SIZE];
};

#ifdef CHAT_HOST
/* (the host's side of OpenCE's chat: a console never hosts on Delta) */

static boolean bridge_hosting(void)
{
	return game_connection() == _game_connection_network_server && game_in_progress();
}

/* (the host) whether a machine takes its lines as OpenCE's: one without a
Delta session that takes them */
static boolean bridge_machine(short machine)
{
	return machine >= 0 && machine < MACHINES && machine != network_game_client_get_local_machine_index() &&
		!delta_peer_game_chat_capable(machine, _delta_chat_kind_player) &&
		!delta_peer_game_chat_capable(machine, _delta_chat_kind_server);
}

/* (the host) its settings for OpenCE machines: its chat's, unless it keeps
them out of it (network.chat_legacy) or the legacy table's kill switch has
Delta's chat off */
static int bridge_host_flags(void)
{
	if (delta_capability_disabled(_delta_capability_chat))
		return 0;
	return delta_chat_bridge_host_config(chat.host_mode, chat_host_legacy());
}

/* (the host) a line (or a notice) to one machine, reliably */
static void bridge_send(short machine, struct delta_chat_bridge_line const *line)
{
	struct bridge_message message;

	csmemset(&message, 0, sizeof(message));
	delta_chat_bridge_write_line(message.entry, line);
	distributed_send_to_machine_reliably(machine, &message, _distributed_message_chat_down, 1,
		(word)sizeof(message));
}

static void bridge_lobby_send(short machine, struct delta_chat_bridge_line const *line);

/* (the host) its notice to an OpenCE machine: the text alone */
static void bridge_notice(short machine, char const *text)
{
	struct delta_chat_bridge_line line;

	csmemset(&line, 0, sizeof(line));
	line.flags = DELTA_CHAT_BRIDGE_NOTICE;
	if (!delta_chat_bridge_text_for(text, (int)strlen(text), bridge_machine_utf8(machine), line.text))
		return;
	if (lobby_hosting())
		bridge_lobby_send(machine, &line);
	else
		bridge_send(machine, &line);
}

/* (the host) a player's line (the game's player list's index) as OpenCE's:
the player's absolute index, NONE for none */
static short bridge_player(long list_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (list_index < 0)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game && player->network_player_data.player_list_index == list_index)
			return (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
	}
	return NONE;
}

/* (the host) a line routed to a machine that takes OpenCE's: a player's
line from their player, the host's own (server, system) as its notice;
nothing while its chat is off for OpenCE */
static boolean bridge_lobby_line(short machine, struct delta_wire_chat_line const *line);

static boolean bridge_line(short machine, struct delta_wire_chat_line const *line)
{
	struct delta_chat_bridge_line out;
	boolean server = line->kind == _delta_chat_kind_server || line->kind == _delta_chat_kind_system;
	short player;

	if (lobby_hosting())
		return bridge_lobby_line(machine, line);
	if (!bridge_hosting() || !bridge_machine(machine) || !(bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
		return FALSE;
	csmemset(&out, 0, sizeof(out));
	if (server)
		out.flags = DELTA_CHAT_BRIDGE_NOTICE;
	else
	{
		player = bridge_player(line->speaker_player == 255 ? NONE : line->speaker_player);
		if (player == NONE)
			return FALSE;
		out.player = (unsigned char)player;
		out.flags = (unsigned char)delta_chat_bridge_flags(line->scope);
	}
	if (!delta_chat_bridge_text_for(line->text, line->length, bridge_machine_utf8(machine), out.text))
		return FALSE;
	bridge_send(machine, &out);
	return TRUE;
}

/* (the host, each frame of a game) its settings told each OpenCE machine
as they change and each BRIDGE_CONFIG_TIME; a machine gone forgotten, its
budget too */
static void bridge_host_frame(void)
{
	long machines[MACHINES];
	short count = bridge_hosting() ? distributed_client_machines(machines, MACHINES) : 0;
	boolean present[MACHINES];
	int flags = bridge_host_flags();
	unsigned long now = system_milliseconds();
	short index;

	csmemset(present, 0, sizeof(present));
	for (index = 0; index < count; index++)
	{
		short machine = (short)machines[index];
		struct bridge_message message;

		if (!bridge_machine(machine))
			continue;
		present[machine] = TRUE;
		if (chat.bridge_sent[machine] && chat.bridge_sent_flags[machine] == flags &&
			now - chat.bridge_sent_time[machine] < BRIDGE_CONFIG_TIME)
		{
			continue;
		}
		chat.bridge_sent[machine] = TRUE;
		chat.bridge_sent_flags[machine] = flags;
		chat.bridge_sent_time[machine] = now;
		csmemset(&message, 0, sizeof(message));
		delta_chat_bridge_write_config(message.entry, flags);
		distributed_send_to_machine_reliably(machine, &message, _distributed_message_chat_config, 1,
			(word)(sizeof(message.header) + DELTA_CHAT_BRIDGE_CONFIG_SIZE));
	}
	for (index = 0; index < MACHINES; index++)
	{
		if (!present[index])
		{
			chat.bridge_sent[index] = FALSE;
			csmemset(&chat.bridge_budgets[index], 0, sizeof(chat.bridge_budgets[index]));
		}
	}
}

/* ---------- the host's side of OpenCE's lobby chat (108 to 110) */

/* (the host, in the lobby) a line to one machine as OpenCE's lobby line */
static void bridge_lobby_send(short machine, struct delta_chat_bridge_line const *line)
{
	unsigned char entry[DELTA_CHAT_BRIDGE_LINE_SIZE];

	delta_chat_bridge_write_line(entry, line);
	network_distributed_lobby_send(machine, DELTA_CHAT_BRIDGE_LOBBY_DOWN, entry, (int)sizeof(entry));
}

/* (the host, in the lobby) a line routed to an OpenCE machine there: a
player's from their place in the network game's list (the speaker's own,
in Delta's line), marked as the host's player's when it plays here; the
host's own as its notice */
static boolean bridge_lobby_line(short machine, struct delta_wire_chat_line const *line)
{
	struct delta_chat_bridge_line out;
	boolean server = line->kind == _delta_chat_kind_server || line->kind == _delta_chat_kind_system;

	if (!bridge_machine(machine) || !(bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
		return FALSE;
	csmemset(&out, 0, sizeof(out));
	if (server)
		out.flags = DELTA_CHAT_BRIDGE_NOTICE;
	else
	{
		if (line->speaker_player == 255 || line->speaker_player >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			return FALSE;
		out.player = line->speaker_player;
		out.flags = (unsigned char)delta_chat_bridge_flags(line->scope);
		if (line->speaker_machine == network_game_client_get_local_machine_index())
			out.flags |= DELTA_CHAT_BRIDGE_HOST;
	}
	if (!delta_chat_bridge_text_for(line->text, line->length, bridge_machine_utf8(machine), out.text))
		return FALSE;
	bridge_lobby_send(machine, &out);
	return TRUE;
}

/* (the host, each frame in the lobby) its settings told each OpenCE
machine of the network game as they change and each
DELTA_CHAT_BRIDGE_LOBBY_CONFIG_TIME, with the machine it plays on; a machine
gone forgotten */
static void bridge_lobby_host_frame(void)
{
	struct network_game *game = lobby_hosting() ? chat_game() : NULL;
	boolean present[MACHINES];
	int flags = bridge_host_flags();
	unsigned long now = system_milliseconds();
	short local = network_game_client_get_local_machine_index();
	long index;

	csmemset(present, 0, sizeof(present));
	for (index = 0; game && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		short machine = game->players[index].machine_index;
		unsigned char entry[DELTA_CHAT_BRIDGE_CONFIG_SIZE];

		if (!network_player_is_valid(&game->players[index]) || machine < 0 || machine >= MACHINES ||
			present[machine] || !bridge_machine(machine))
		{
			continue;
		}
		present[machine] = TRUE;
		if (chat.lobby_sent[machine] && chat.lobby_sent_flags[machine] == flags &&
			now - chat.lobby_sent_time[machine] < DELTA_CHAT_BRIDGE_LOBBY_CONFIG_TIME)
		{
			continue;
		}
		chat.lobby_sent[machine] = TRUE;
		chat.lobby_sent_flags[machine] = flags;
		chat.lobby_sent_time[machine] = now;
		delta_chat_bridge_write_config_host(entry, flags, local);
		network_distributed_lobby_send(machine, DELTA_CHAT_BRIDGE_LOBBY_CONFIG, entry, (int)sizeof(entry));
	}
	for (index = 0; index < MACHINES; index++)
	{
		if (!present[index])
			chat.lobby_sent[index] = FALSE;
	}
}

/* ---------- the host's */

/* every machine of the game that may hear a line, sent it (over Delta, or
as OpenCE's); the host's own player shown it */
static int route(struct delta_wire_chat_line const *line, short speaker_team, boolean teams)
{
	struct network_game *game = chat_game();
	short local = network_game_client_get_local_machine_index();
	boolean seen[MACHINES];
	int sent = 0;
	long index;

	if (!game)
		return 0;
	csmemset(seen, 0, sizeof(seen));
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = &game->players[index];
		short machine = player->machine_index;
		boolean server = line->kind == _delta_chat_kind_server || line->kind == _delta_chat_kind_system;

		if (!network_player_is_valid((struct network_player *)player) || machine < 0 || machine >= MACHINES ||
			seen[machine])
		{
			continue;
		}
		seen[machine] = TRUE;
		if (!server && !delta_chat_hears(line->scope, teams, speaker_team, player_team(game, index)))
			continue;
		if (machine == local)
		{
			line_heard(line);
			sent++;
		}
		else if (delta_peer_game_chat_line(machine, line) || bridge_line(machine, line))
			sent++;
	}
	return sent;
}

/* the host's word on a line of a machine's player (speaker: the one of its
players who said it, by their place in the network game's list, as OpenCE's
lines name a split screen's speaker; NONE, or not one of the machine's: its
first player), and the line sent on */
static int host_line(int machine_index, long speaker, int scope, char const *text, int length)
{
	struct network_game *game = chat_game();
	long player = game && speaker >= 0 && speaker < HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
		network_player_is_valid(&game->players[speaker]) && game->players[speaker].machine_index == machine_index ?
		speaker : machine_player(game, machine_index);
	boolean teams = game_teams(game);
	struct delta_wire_chat_line line;
	int blocked = 0, reason;
	int op = CHAT_OP_LINE_PLAIN;

	if (player == NONE)
		return _delta_chat_refused_off;
	/* a dedicated server's OPs (server_commands.c): "!op <code>" and their
	commands, which nobody hears (not even the scripts), and their tag */
	if (chat.op_check)
		op = chat.op_check(machine_index, (int)player, text, length);
	if (op == CHAT_OP_LINE_TAKEN)
		return _delta_chat_refused_none;
	if (op == CHAT_OP_LINE_REFUSED)
		return _delta_chat_refused_blocked;
	/* the dedicated server's Lua scripts' EVENT_CHAT, and their commands (a
	line beginning with a slash or a backslash, which nobody hears): lua_sapp.c */
	if (!lua_sapp_chat(player, scope, text, length))
		return _delta_chat_refused_none;
	if (chat.host_filtering)
		blocked = delta_chat_filter_check(&chat.host_filter, text, length, NULL, 0) > 0;
	reason = delta_chat_host_decide(chat.host_mode, scope, teams, FALSE, blocked);
	if (reason)
		return reason;
	csmemset(&line, 0, sizeof(line));
	line.kind = chat.moderator_check && chat.moderator_check(machine_index) ? _delta_chat_kind_moderator :
		_delta_chat_kind_player;
	line.scope = (unsigned char)scope;
	line.speaker_machine = (unsigned char)machine_index;
	line.speaker_player = (unsigned char)player;
	line.name_length = wide_to_utf8(game->players[player].name, NUMBEROF(game->players[player].name), line.name,
		(int)sizeof(line.name));
	if (op == CHAT_OP_LINE_TAGGED)
	{
		static char const tag[] = "[OP] ";
		int tag_length = (int)sizeof(tag) - 1;

		csmemcpy(line.text, tag, tag_length);
		line.length = MIN(length, DELTA_WIRE_CHAT_TEXT_SIZE - tag_length);
		csmemcpy(line.text + tag_length, text, line.length);
		line.length += tag_length;
	}
	else
	{
		line.length = MIN(length, DELTA_WIRE_CHAT_TEXT_SIZE);
		csmemcpy(line.text, text, line.length);
	}
	route(&line, player_team(game, player), teams);
	return _delta_chat_refused_none;
}

static int hook_say(void *context, int machine_index, int scope, char const *text, int length)
{
	(void)context;
	return host_line(machine_index, NONE, scope, text, length);
}

static struct delta_peer_chat_host const chat_host = { NULL, hook_say };

static void host_settings(void)
{
	int mode = chat.host_mode;
	int filtering = chat.host_filtering;

#ifndef HALO_SERVER
	if (!chat.host_set)
	{
		char const *text = config_string("network.chat");

		mode = !strcmp(text, "off") ? _delta_chat_mode_off : !strcmp(text, "team") ? _delta_chat_mode_team :
			_delta_chat_mode_on;
		filtering = config_boolean("network.chat_filter");
	}
#endif
	chat.host_mode = mode;
	chat.host_filtering = filtering;
	delta_peer_game_set_chat_mode(mode, filtering ? DELTA_CHAT_CONFIG_FILTERED : 0);
	delta_peer_game_set_chat_cooldown(chat.host_cooldown_set ? chat.host_cooldown : DELTA_PEER_CHAT_COOLDOWN / 1000);
	delta_peer_game_set_chat_grows(chat.host_cooldown_grows);
}

/* the welcome, sent once to each machine whose player joined since (a
Chupathingy machine that agreed to server_messages; an OpenCE one never
does); a machine whose players have all left forgotten */
static void host_welcome(void)
{
	struct network_game *game = chat_game();
	short local = network_game_client_get_local_machine_index();
	boolean present[MACHINES];
	struct delta_wire_chat_line line;
	long index;

	csmemset(present, 0, sizeof(present));
	if (game)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			short machine = game->players[index].machine_index;

			if (network_player_is_valid(&game->players[index]) && machine >= 0 && machine < MACHINES)
				present[machine] = TRUE;
		}
	}
	csmemset(&line, 0, sizeof(line));
	line.kind = _delta_chat_kind_server;
	line.speaker_machine = DELTA_WIRE_NO_MACHINE;
	line.speaker_player = 255;
	line.length = (int)strlen(chat.host_welcome);
	csmemcpy(line.text, chat.host_welcome, line.length);
	for (index = 0; index < MACHINES; index++)
	{
		if (!present[index])
			chat.welcomed[index] = FALSE;
		else if (!chat.welcomed[index] && index != local)
		{
			/* (with no welcome, those here now are not sent one set later) */
			if (!line.length)
				chat.welcomed[index] = TRUE;
			else if (delta_peer_game_chat_capable((int)index, _delta_chat_kind_server))
				chat.welcomed[index] = delta_peer_game_chat_line((int)index, &line) != 0;
			/* (an OpenCE machine: as the host's notice, once its game has
			started, unless its chat is off) */
			else if (bridge_hosting() && bridge_machine((short)index))
			{
				if (!chat.host_welcome_everyone)
				{
					if (bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED)
						bridge_notice((short)index, chat.host_welcome);
				}
				/* (welcome_everyone: the OpenCE line's text, when set, in
				place of the welcome; none here when that line goes anyway,
				host_opence_welcome) */
				else if (!chat.opence_welcome_text[0])
					bridge_notice((short)index, chat.host_welcome);
				else if (!chat_host_opence_welcome())
					bridge_notice((short)index, chat.opence_welcome_text);
				chat.welcomed[index] = TRUE;
			}
		}
	}
}

/* the line to each OpenCE machine (one with no Delta session once its
handshake's window is over) that this is a Chupathingy game, once a join, a
few seconds after its player first spawns (opence_welcome.h), as the game's
notice (OpenCE's servers' server messages: their client shows it in its
chat whatever its chat's own state); a Delta machine never. With it off,
who is here is still followed, so turning it on tells those who come next
and those here now. */
static void host_opence_welcome(void)
{
	struct network_game *game = chat_game();
	short local = network_game_client_get_local_machine_index();
	boolean present[MACHINES], spawned[MACHINES];
	boolean on = (boolean)chat_host_opence_welcome();
	unsigned long now = system_milliseconds();
	struct data_iterator iterator;
	struct player_datum *player;
	long index;

	csmemset(present, 0, sizeof(present));
	csmemset(spawned, 0, sizeof(spawned));
	if (game)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			short machine = game->players[index].machine_index;

			if (network_player_is_valid(&game->players[index]) && machine >= 0 && machine < MACHINES &&
				machine != local)
			{
				present[machine] = TRUE;
			}
		}
	}
	if (game_in_progress() && player_data)
	{
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			short machine = player->network_player_data.machine_index;

			if (!player->quit_out_of_game && player->unit_index != NONE && machine >= 0 && machine < MACHINES)
				spawned[machine] = TRUE;
		}
	}
	for (index = 0; index < MACHINES; index++)
	{
		int session = present[index] ? delta_peer_game_machine_session((int)index) : -1;
		int kind = !on || session < 0 ? _opence_welcome_unknown : session ? _opence_welcome_delta :
			_opence_welcome_opence;

		if (opence_welcome_due(&chat.opence_welcome, (int)index, present[index], kind, spawned[index], now))
		{
			distributed_send_notice_to_machine(index, chat_host_opence_welcome_text());
			platform_log("chat: the OpenCE welcome sent to machine %ld", index);
		}
	}
}

void chat_host_set(int mode, int filter)
{
	chat.host_set = TRUE;
	chat.host_mode = mode < _delta_chat_mode_off || mode > _delta_chat_mode_on ? _delta_chat_mode_on : mode;
	chat.host_filtering = filter != 0;
	delta_peer_game_set_chat_mode(chat.host_mode, chat.host_filtering ? DELTA_CHAT_CONFIG_FILTERED : 0);
}

void chat_host_set_cooldown(int seconds)
{
	chat.host_cooldown_set = TRUE;
	chat.host_cooldown = seconds < 0 ? 0 : seconds;
	delta_peer_game_set_chat_cooldown(chat.host_cooldown);
}

void chat_host_set_cooldown_grows(int grows)
{
	chat.host_cooldown_grows = grows ? TRUE : FALSE;
	delta_peer_game_set_chat_grows(chat.host_cooldown_grows);
}

int chat_host_cooldown_grows(void)
{
	return chat.host_cooldown_grows;
}

int chat_host_cooldown(void)
{
	return chat.host_cooldown_set ? chat.host_cooldown : DELTA_PEER_CHAT_COOLDOWN / 1000;
}

void chat_host_set_welcome(char const *text)
{
	int length = text ? (int)strlen(text) : 0;

	while (length > 0 && text[length - 1] == ' ')
		length--;
	if (length > DELTA_WIRE_CHAT_TEXT_SIZE)
		length = DELTA_WIRE_CHAT_TEXT_SIZE;
	if (length && delta_wire_chat_text_valid(text, length, 0) < 0)
		length = 0;
	if (length)
		csmemcpy(chat.host_welcome, text, length);
	chat.host_welcome[length] = 0;
}

char const *chat_host_welcome(void)
{
	return chat.host_welcome;
}

void chat_host_set_welcome_everyone(int everyone)
{
	chat.host_welcome_everyone = everyone != 0;
}

int chat_host_welcome_everyone(void)
{
	return chat.host_welcome_everyone;
}

void chat_host_set_opence_welcome(int on, char const *text)
{
	char copy[sizeof(chat.opence_welcome_text)];

	/* text may be chat_host_opence_welcome_text() itself: copy it before
	clearing */
	copy[0] = 0;
	if (text && opence_welcome_text_valid(text))
		snprintf(copy, sizeof(copy), "%s", text);
	chat.opence_welcome_set = TRUE;
	chat.opence_welcome_on = on != 0;
	memcpy(chat.opence_welcome_text, copy, sizeof(copy));
}

int chat_host_opence_welcome(void)
{
	if (chat.opence_welcome_set)
		return chat.opence_welcome_on;
#ifndef HALO_SERVER
	return config_boolean("network.opence_welcome");
#else
	return 0;
#endif
}

char const *chat_host_opence_welcome_text(void)
{
	return chat.opence_welcome_text[0] ? chat.opence_welcome_text : opence_welcome_default_text;
}

void chat_host_set_legacy(int legacy)
{
	chat.host_legacy_set = TRUE;
	chat.host_legacy = legacy != 0;
}

int chat_host_legacy(void)
{
	if (chat.host_legacy_set)
		return chat.host_legacy;
#ifndef HALO_SERVER
	return config_boolean("network.chat_legacy");
#else
	return TRUE;
#endif
}

void chat_host_set_announcer(int on)
{
	chat.host_announcer_set = TRUE;
	chat.host_announcer = on != 0;
}

int chat_host_announcer(void)
{
	if (chat.host_announcer_set)
		return chat.host_announcer;
#ifndef HALO_SERVER
	return config_boolean("network.chat_announcer");
#else
	return FALSE;
#endif
}

int chat_host_mode(void)
{
	return chat.host_set || delta_peer_game_role() == 2 ? chat.host_mode : _delta_chat_mode_on;
}

int chat_host_filter(void)
{
	return chat.host_set || delta_peer_game_role() == 2 ? chat.host_filtering : TRUE;
}

void chat_set_op_check(int (*check)(int machine_index, int slot, char const *text, int length))
{
	chat.op_check = check;
}

void chat_set_moderator_check(int (*check)(int machine_index))
{
	chat.moderator_check = check;
}

int chat_server_say(char const *text)
{
	struct delta_wire_chat_line line;
	int length;

	if (!text || delta_peer_game_role() != 2)
		return 0;
	csmemset(&line, 0, sizeof(line));
	line.kind = _delta_chat_kind_server;
	line.speaker_machine = DELTA_WIRE_NO_MACHINE;
	line.speaker_player = 255;
	length = (int)strlen(text);
	while (length > 0 && text[length - 1] == ' ')
		length--;
	line.length = MIN(length, DELTA_WIRE_CHAT_TEXT_SIZE);
	csmemcpy(line.text, text, line.length);
	if (delta_wire_chat_text_valid(line.text, line.length, 0) < 0)
		return 0;
	return route(&line, NO_TEAM, FALSE);
}

int chat_host_notice_to_machine(short machine, char const *text)
{
	if (!bridge_hosting() || !bridge_machine(machine) || !(bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
		return 0;
	bridge_notice(machine, text);
	return 1;
}

/* (the host) a server message to one machine alone: a Chupathingy game's
chat as the server's line, an OpenCE game's (while its chat is bridged) as
the host's notice. 1 if it went, 0 if that game cannot be told */
int chat_host_notice(int machine_index, char const *text)
{
	struct delta_wire_chat_line line;
	int length;

	if (!text || machine_index < 0 || machine_index >= MACHINES ||
		machine_index == network_game_client_get_local_machine_index())
	{
		return 0;
	}
	if (delta_peer_game_chat_capable(machine_index, _delta_chat_kind_server))
	{
		csmemset(&line, 0, sizeof(line));
		line.kind = _delta_chat_kind_server;
		line.speaker_machine = DELTA_WIRE_NO_MACHINE;
		line.speaker_player = 255;
		length = (int)strlen(text);
		line.length = MIN(length, DELTA_WIRE_CHAT_TEXT_SIZE);
		csmemcpy(line.text, text, line.length);
		if (delta_wire_chat_text_valid(line.text, line.length, 0) < 0)
			return 0;
		return delta_peer_game_chat_line(machine_index, &line) != 0;
	}
	if (bridge_hosting() && bridge_machine((short)machine_index) && (bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
	{
		bridge_notice((short)machine_index, text);
		return 1;
	}
	return 0;
}

/* (the host) the server's line to every Chupathingy machine of the game
and this one's own player, and the host's notice to each OpenCE machine
with a player in it (once a machine). 1 if anyone was told */
int chat_host_say_everyone(char const *text)
{
	boolean told[MACHINES];
	struct data_iterator iterator;
	struct player_datum *player;
	int said;

	if (!text || game_connection() != _game_connection_network_server || !player_data)
		return 0;
	said = chat_server_say(text);
	csmemset(told, 0, sizeof(told));
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short machine = player->network_player_data.machine_index;

		if (machine >= 0 && machine < MACHINES && !told[machine])
		{
			told[machine] = TRUE;
			if (chat_host_notice_to_machine(machine, text))
				said = 1;
		}
	}
	return said;
}

int chat_host_announce(char const *text)
{
	return chat_host_announcer() ? chat_host_say_everyone(text) : 0;
}

#else
/* (a console never hosts on Delta: its lines go to the host, and a
dedicated server's settings are not its) */
int chat_server_say(char const *text)
{
	(void)text;
	return 0;
}

int chat_host_say_everyone(char const *text)
{
	(void)text;
	return 0;
}

int chat_host_announce(char const *text)
{
	(void)text;
	return 0;
}

int chat_host_notice_to_machine(short machine, char const *text)
{
	(void)machine;
	(void)text;
	return 0;
}

int chat_host_notice(int machine_index, char const *text)
{
	(void)machine_index;
	(void)text;
	return 0;
}
#endif

/* ---------- this copy's player */

static char const *refusal_text(int reason, int scope, int paused_seconds)
{
	static char paused[48];

	/* (a host of 0.8.0 on says how long the player's chat is paused) */
	if (reason == _delta_chat_refused_too_fast && paused_seconds > 0)
	{
		snprintf(paused, sizeof(paused), "Chat paused for %d second%s", paused_seconds, paused_seconds == 1 ? "" : "s");
		return paused;
	}
	switch (reason)
	{
	case _delta_chat_refused_off: return "Chat is off in this game";
	case _delta_chat_refused_scope: return scope == _delta_chat_scope_team ? "No teams in this game" :
		"Team chat only in this game";
	case _delta_chat_refused_muted: return "You are muted";
	case _delta_chat_refused_too_fast: return "Not sent: slow down";
	case _delta_chat_refused_blocked: return "Not sent: blocked words";
	case _delta_chat_refused_bad_text: return "Not sent: unsupported text";
	default: return "Not sent";
	}
}

/* ---------- OpenCE's chat: receiving */

/* a malformed message (or one from a machine that could not send it), said
in the log once (no address: the machine's index alone) */
static void bridge_malformed(long machine_index, int type)
{
	if (chat.bridge_logged)
		return;
	chat.bridge_logged = TRUE;
	platform_log("chat: OpenCE chat message %d from machine %ld dropped (malformed); further ones are not logged",
		type, machine_index);
}

#ifdef CHAT_HOST
/* (the host) an OpenCE machine's line: checked as a Delta machine's is,
then routed as the host's own lines are; a refusal told it as a notice */
static void bridge_up(long machine_index, void const *entry, int size)
{
	struct network_game *game = chat_game();
	struct delta_chat_bridge_line line;
	unsigned long now = system_milliseconds();
	short machine = (short)machine_index;
	int length, scope, reason, paused = 0;

	if (!bridge_hosting() || machine_index < 0 || machine_index >= MACHINES)
		return;
	/* (a Chupathingy machine says its lines over Delta) */
	if (!bridge_machine(machine))
		return;
	if (!delta_chat_bridge_read_line((unsigned char const *)entry, size, &line))
		return;
	if (!distributed_machine_has_player(machine_index, line.player))
	{
		bridge_malformed(machine_index, _distributed_message_chat_up);
		return;
	}
	length = (int)strlen(line.text);
	scope = delta_chat_bridge_scope(line.flags);
	/* (OpenCE's team line in a game without teams is everyone's) */
	if (scope == _delta_chat_scope_team && !game_teams(game))
		scope = _delta_chat_scope_all;
	if (!(bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
		reason = _delta_chat_refused_off;
	else if (delta_peer_game_chat_muted(machine))
		reason = _delta_chat_refused_muted;
	else if (delta_wire_chat_text_valid(line.text, length, DELTA_WIRE_CHAT_SAY_CHARACTERS) < 0)
		reason = _delta_chat_refused_bad_text;
	else
	{
		reason = delta_chat_bridge_take_grows(&chat.bridge_budgets[machine], now,
			(delta_u32)chat_host_cooldown() * 1000u, chat.host_cooldown_grows, line.text, length, &paused);
		if (!reason)
		{
			struct player_datum *speaker = distributed_player((short)line.player);

			reason = host_line(machine, speaker ? speaker->network_player_data.player_list_index : NONE, scope,
				line.text, length);
		}
	}
	if (reason)
	{
		bridge_notice(machine, refusal_text(reason, scope, paused));
		return;
	}
	delta_chat_bridge_said(&chat.bridge_budgets[machine], now, line.text, length);
}
#endif

/* (a client) whether this copy's chat is OpenCE's: a host without Delta's
chat, and its settings allowing it */
static boolean bridge_client(void)
{
	if (lobby_joined())
	{
		return !delta_peer_game_chat_ready() && !delta_capability_disabled(_delta_capability_chat) &&
			delta_chat_bridge_client_allowed(chat.lobby_known, chat.lobby_flags);
	}
	return game_connection() == _game_connection_network_client && game_in_progress() &&
		!delta_peer_game_chat_ready() && !delta_capability_disabled(_delta_capability_chat) &&
		delta_chat_bridge_client_allowed(chat.bridge_known, chat.bridge_flags);
}

/* (a client) the host's line, or its notice, heard as Delta's */
static void bridge_down(void const *entry, int size)
{
	struct delta_chat_bridge_line in;
	struct delta_wire_chat_line line;

	/* (Delta carries the lines of a host that has it) */
	if (game_connection() != _game_connection_network_client || delta_peer_game_chat_ready() ||
		delta_capability_disabled(_delta_capability_chat) ||
		!delta_chat_bridge_read_line((unsigned char const *)entry, size, &in))
	{
		return;
	}
	csmemset(&line, 0, sizeof(line));
	line.speaker_machine = DELTA_WIRE_NO_MACHINE;
	line.speaker_player = 255;
	if (in.flags & DELTA_CHAT_BRIDGE_NOTICE)
		line.kind = _delta_chat_kind_system;
	else
	{
		long player_index = distributed_player_from_byte(in.player);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;

		if (!player)
			return;
		line.kind = _delta_chat_kind_player;
		line.scope = (unsigned char)delta_chat_bridge_scope(in.flags);
		if (player->network_player_data.machine_index >= 0)
			line.speaker_machine = (unsigned char)player->network_player_data.machine_index;
		if (player->network_player_data.player_list_index >= 0)
			line.speaker_player = (unsigned char)player->network_player_data.player_list_index;
		line.name_length = wide_to_utf8(player->name, NUMBEROF(player->name), line.name, (int)sizeof(line.name));
	}
	line.length = (int)strlen(in.text);
	csmemcpy(line.text, in.text, line.length);
	line_heard(&line);
}

void chat_bridge_message(long machine_index, int type, void const *entry, int size, int from_stream)
{
	if (!entry || !size)
	{
		bridge_malformed(machine_index, type);
		return;
	}
	/* (a datagram could be anyone's: the streams alone) */
	if (!from_stream)
		return;
	switch (type)
	{
#ifdef CHAT_HOST
	case _distributed_message_chat_up:
		bridge_up(machine_index, entry, size);
		break;
#endif
	case _distributed_message_chat_down:
		bridge_down(entry, size);
		break;
	case _distributed_message_chat_config:
		if (game_connection() == _game_connection_network_client)
		{
			int flags = delta_chat_bridge_read_config((unsigned char const *)entry, size);

			if (flags >= 0)
			{
				if (!chat.bridge_known || flags != chat.bridge_flags)
					platform_log("chat: the host's OpenCE text chat is %s", flags & DELTA_CHAT_BRIDGE_ALLOWED ? "on" :
						"off");
				chat.bridge_known = TRUE;
				chat.bridge_flags = flags;
			}
		}
		break;
	default:
		break;
	}
}

#ifdef CHAT_HOST
/* (the host, in the lobby) an OpenCE machine's lobby line: its player, by
their place in the network game's list, one of that machine's; then checked
and routed as its round's lines are (bridge_up) */
static void bridge_lobby_up(long machine_index, void const *entry, int size)
{
	struct network_game *game = chat_game();
	struct delta_chat_bridge_line line;
	unsigned long now = system_milliseconds();
	short machine = (short)machine_index;
	int length, scope, reason, paused = 0;

	if (!lobby_hosting() || !game || machine_index < 0 || machine_index >= MACHINES || !bridge_machine(machine))
		return;
	if (!delta_chat_bridge_read_line((unsigned char const *)entry, size, &line))
		return;
	if (line.player >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS || !network_player_is_valid(&game->players[line.player]) ||
		game->players[line.player].machine_index != machine_index)
	{
		bridge_malformed(machine_index, DELTA_CHAT_BRIDGE_LOBBY_UP);
		return;
	}
	length = (int)strlen(line.text);
	scope = delta_chat_bridge_scope(line.flags);
	if (scope == _delta_chat_scope_team && !game_teams(game))
		scope = _delta_chat_scope_all;
	if (!(bridge_host_flags() & DELTA_CHAT_BRIDGE_ALLOWED))
		reason = _delta_chat_refused_off;
	else if (delta_peer_game_chat_muted(machine))
		reason = _delta_chat_refused_muted;
	else if (delta_wire_chat_text_valid(line.text, length, DELTA_WIRE_CHAT_SAY_CHARACTERS) < 0)
		reason = _delta_chat_refused_bad_text;
	else
	{
		reason = delta_chat_bridge_take_grows(&chat.bridge_budgets[machine], now,
			(delta_u32)chat_host_cooldown() * 1000u, chat.host_cooldown_grows, line.text, length, &paused);
		if (!reason)
			reason = host_line(machine, line.player, scope, line.text, length);
	}
	if (reason)
	{
		bridge_notice(machine, refusal_text(reason, scope, paused));
		return;
	}
	delta_chat_bridge_said(&chat.bridge_budgets[machine], now, line.text, length);
}
#endif

/* (a client, in the lobby) the host's lobby line, or its notice, heard as
Delta's: its speaker from the network game's list, by their place in it */
static void bridge_lobby_down(void const *entry, int size)
{
	struct network_game *game = chat_game();
	struct delta_chat_bridge_line in;
	struct delta_wire_chat_line line;

	if (!lobby_joined() || !game || delta_peer_game_chat_ready() || delta_capability_disabled(_delta_capability_chat) ||
		!delta_chat_bridge_read_line((unsigned char const *)entry, size, &in))
	{
		return;
	}
	csmemset(&line, 0, sizeof(line));
	line.speaker_machine = DELTA_WIRE_NO_MACHINE;
	line.speaker_player = 255;
	if (in.flags & DELTA_CHAT_BRIDGE_NOTICE)
		line.kind = _delta_chat_kind_system;
	else
	{
		struct network_player const *player;

		if (in.player >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS || !network_player_is_valid(&game->players[in.player]))
			return;
		player = &game->players[in.player];
		line.kind = _delta_chat_kind_player;
		line.scope = (unsigned char)delta_chat_bridge_scope(in.flags);
		if (player->machine_index >= 0 && player->machine_index < MACHINES)
			line.speaker_machine = (unsigned char)player->machine_index;
		line.speaker_player = in.player;
		line.name_length = wide_to_utf8(player->name, NUMBEROF(player->name), line.name, (int)sizeof(line.name));
	}
	line.length = (int)strlen(in.text);
	csmemcpy(line.text, in.text, line.length);
	line_heard(&line);
}

void chat_bridge_lobby_message(long machine_index, int type, void const *entry, int size)
{
	switch (type)
	{
#ifdef CHAT_HOST
	case DELTA_CHAT_BRIDGE_LOBBY_UP:
		if (machine_index != NONE)
			bridge_lobby_up(machine_index, entry, size);
		break;
#endif
	case DELTA_CHAT_BRIDGE_LOBBY_DOWN:
		if (machine_index == NONE)
			bridge_lobby_down(entry, size);
		break;
	case DELTA_CHAT_BRIDGE_LOBBY_CONFIG:
		if (machine_index == NONE && lobby_joined())
		{
			int flags = delta_chat_bridge_read_config((unsigned char const *)entry, size);

			if (flags >= 0)
			{
				if (!chat.lobby_known || flags != chat.lobby_flags)
					platform_log("chat: the host's OpenCE lobby chat is %s", flags & DELTA_CHAT_BRIDGE_ALLOWED ? "on" :
						"off");
				chat.lobby_known = TRUE;
				chat.lobby_flags = flags;
				chat.lobby_host_machine = delta_chat_bridge_read_config_host((unsigned char const *)entry, size);
			}
		}
		break;
	default:
		break;
	}
}

/* (a client) the host's console notice as a system line too, as an OpenCE
host's own players see it in their chat: any host's, one with Delta's chat
too (a dedicated server of ours, or one built on it, may send its welcome
and its announcements this way). Blank lines are left out, and a line put
in the chat within NOTICE_REPEAT_TIME, either way (line_heard) */
void chat_host_console_notice(char const *text)
{
	struct delta_wire_chat_line line;
	int length;

	if (!text || game_connection() != _game_connection_network_client ||
		delta_capability_disabled(_delta_capability_chat))
	{
		return;
	}
	while (*text == ' ')
		text++;
	length = (int)strlen(text);
	while (length > 0 && text[length - 1] == ' ')
		length--;
	if (length <= 0)
		return;
	if (length > DELTA_WIRE_CHAT_TEXT_SIZE)
		length = DELTA_WIRE_CHAT_TEXT_SIZE;
	csmemset(&line, 0, sizeof(line));
	line.kind = _delta_chat_kind_system;
	line.speaker_machine = DELTA_WIRE_NO_MACHINE;
	line.speaker_player = 255;
	line.length = length;
	csmemcpy(line.text, text, length);
	line_heard(&line);
}

/* (a client) the player's line said as OpenCE's: to the host as chat_up,
from this copy's first player; FALSE if there was none to say */
static boolean bridge_say(short scope, char const *text, int length)
{
	struct bridge_message message;
	struct delta_chat_bridge_line line;
	long player;

	/* (in the lobby: OpenCE's lobby line, from this machine's first player
	of the network game's list, by their place in it) */
	if (lobby_joined())
	{
		unsigned char entry[DELTA_CHAT_BRIDGE_LINE_SIZE];

		player = machine_player(chat_game(), network_game_client_get_local_machine_index());
		if (player == NONE || player > 255)
			return FALSE;
		csmemset(&line, 0, sizeof(line));
		line.player = (unsigned char)player;
		line.flags = (unsigned char)delta_chat_bridge_flags(scope);
		if (!delta_chat_bridge_text_for(text, length, bridge_host_utf8(), line.text))
			return FALSE;
		delta_chat_bridge_write_line(entry, &line);
		return network_distributed_lobby_send(NONE, DELTA_CHAT_BRIDGE_LOBBY_UP, entry, (int)sizeof(entry)) > 0;
	}
	player = local_player_get_player_index(local_player_get_next(NONE));

	if (player == NONE)
		return FALSE;
	csmemset(&line, 0, sizeof(line));
	line.player = distributed_player_to_byte(player);
	line.flags = (unsigned char)delta_chat_bridge_flags(scope);
	if (!delta_chat_bridge_text_for(text, length, bridge_host_utf8(), line.text))
		return FALSE;
	csmemset(&message, 0, sizeof(message));
	delta_chat_bridge_write_line(message.entry, &line);
	distributed_send(&message, _distributed_message_chat_up, 1, (word)sizeof(message), _distributed_to_host_reliably);
	return TRUE;
}

/* ---------- the host's commands: "/mute <player> [minutes]" and "/unmute
<player>", typed as lines, as OpenCE's hosts take them. Never said as a line
(an OpenCE host shows a client's to everyone): a client is told that only
the host mutes, and that the log mutes a player for this copy */

static char ascii_lower(char c)
{
	return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

/* whether the line begins with the word (a command's: ASCII's case aside),
then a space or its end */
static boolean command_word(char const *text, int length, char const *word)
{
	int size = (int)strlen(word);
	int index;

	if (length < size)
		return FALSE;
	for (index = 0; index < size; index++)
	{
		if (ascii_lower(text[index]) != word[index])
			return FALSE;
	}
	return length == size || text[size] == ' ';
}

#ifdef CHAT_HOST
/* (the host) the machine of the player named (ASCII's case aside), or of the
only player whose name begins so; its name in found. NONE: none, or more
than one, or this copy's own */
static short command_machine(char const *name, int length, char *found, int found_size)
{
	struct network_game *game = chat_game();
	short local = network_game_client_get_local_machine_index();
	short exact = NONE, prefix = NONE;
	int prefixes = 0;
	long index;

	if (!game || length <= 0)
		return NONE;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		char utf8[NAME_LENGTH * 3 + 1];
		short machine = game->players[index].machine_index;
		int size, at;

		if (!network_player_is_valid(&game->players[index]) || machine < 0 || machine >= MACHINES ||
			machine == local)
		{
			continue;
		}
		size = wide_to_utf8(game->players[index].name, NUMBEROF(game->players[index].name), utf8, (int)sizeof(utf8));
		if (size < length)
			continue;
		for (at = 0; at < length && ascii_lower(utf8[at]) == ascii_lower(name[at]); at++)
		{
		}
		if (at < length)
			continue;
		if (size == length)
		{
			if (exact == NONE)
				snprintf(found, (size_t)found_size, "%s", utf8);
			exact = exact == NONE || exact == machine ? machine : (short)-2;
		}
		else if (prefix != machine)
		{
			if (!prefixes)
				snprintf(found, (size_t)found_size, "%s", utf8);
			prefix = machine;
			prefixes++;
		}
	}
	if (exact >= 0)
		return exact;
	return exact == NONE && prefixes == 1 ? prefix : NONE;
}
#endif

/* the line as a command, if it is one (TRUE: done with, never said) */
static boolean command(char const *text, int length, int role)
{
	boolean mute = command_word(text, length, "/mute");
#ifdef CHAT_HOST
	char argument[INPUT_SIZE], found[NAME_LENGTH * 3 + 1], said[96];
	int argument_length, minutes = 0;
	char *last;
	short machine;
#endif

	if (!mute && !command_word(text, length, "/unmute"))
		return FALSE;
#ifdef CHAT_HOST
	if (role == 2)
	{
		argument_length = length - (mute ? 5 : 7);
		snprintf(argument, sizeof(argument), "%.*s", argument_length, text + (mute ? 5 : 7));
		argument_length = delta_chat_trim(argument, (int)strlen(argument));
		machine = command_machine(argument, argument_length, found, (int)sizeof(found));
		/* ("/mute <player> <minutes>": a name that ends in a number is the
		name first) */
		last = strrchr(argument, ' ');
		if (mute && machine == NONE && last && last[1] >= '0' && last[1] <= '9')
		{
			minutes = atoi(last + 1);
			*last = 0;
			argument_length = delta_chat_trim(argument, (int)strlen(argument));
			machine = command_machine(argument, argument_length, found, (int)sizeof(found));
		}
		if (!argument_length)
			note(mute ? "/mute <player> [minutes]" : "/unmute <player>");
		else if (machine == NONE)
			note("No one here by that name");
		else if (delta_peer_game_role() != 2)
			note("Can't mute in this game");
		else
		{
			if (minutes > 24 * 60)
				minutes = 24 * 60;
			delta_peer_game_chat_mute(machine, mute, mute ? minutes : 0);
			/* (an OpenCE machine is told now; a Delta one by its chat's settings) */
			chat_host_notice_to_machine(machine, mute ? "You are muted" : "You are unmuted");
			if (!mute)
				snprintf(said, sizeof(said), "%.40s unmuted", found);
			else if (minutes > 0)
				snprintf(said, sizeof(said), "%.40s muted for %d minute%s", found, minutes, minutes == 1 ? "" : "s");
			else
				snprintf(said, sizeof(said), "%.40s muted until they leave", found);
			note(said);
		}
		return TRUE;
	}
#endif
	(void)role;
	note("Only the host can do that.");
	return TRUE;
}

/* the player's line said: to the host, or (hosting) routed here */
static void say(short scope, char const *text, int length)
{
	int role = chat_role();

	length = delta_chat_trim((char *)text, length);
	if (length <= 0)
		return;
	if (delta_wire_chat_text_valid(text, length, DELTA_WIRE_CHAT_SAY_CHARACTERS) < 0)
	{
		note(refusal_text(_delta_chat_refused_bad_text, scope, 0));
		return;
	}
	if (command(text, length, role))
		return;
	chat.sent_scope = scope;
#ifdef CHAT_HOST
	if (role == 2)
	{
		int reason = host_line(network_game_client_get_local_machine_index(), NONE, scope, text, length);

		if (reason)
			note(refusal_text(reason, scope, 0));
	}
	else
#else
	(void)role;
#endif
	if (delta_peer_game_chat_ready())
	{
		if (!delta_peer_game_chat_say(scope, text, length))
			note("Not sent");
	}
	else if (!bridge_client() || !bridge_say(scope, text, length))
		note("No text chat with this host");
}

/* whether the player may open the line now: the host takes it, its mode
lets them */
static boolean may_talk(short scope)
{
	struct delta_wire_chat_config config;
	int role = chat_role();

	if (!config_boolean("chat.enabled"))
		return FALSE;
	if (role == 1 && !delta_peer_game_chat_ready())
	{
		/* (an OpenCE host's chat: as its settings say) */
		if (bridge_client())
			return TRUE;
		if (chat.bridge_known && game_connection() == _game_connection_network_client && game_in_progress())
			note(refusal_text(_delta_chat_refused_off, scope, 0));
		else if (!chat.said_no_host)
			note("No text chat with this host");
		chat.said_no_host = TRUE;
		return FALSE;
	}
	if (role == 1 && delta_peer_game_chat_config(&config))
	{
		if (config.flags & DELTA_CHAT_CONFIG_MUTED)
		{
			note("You are muted");
			return FALSE;
		}
		if (config.mode == _delta_chat_mode_off || (config.mode == _delta_chat_mode_team &&
			scope == _delta_chat_scope_all))
		{
			note(refusal_text(config.mode == _delta_chat_mode_off ? _delta_chat_refused_off :
				_delta_chat_refused_scope, scope, 0));
			return FALSE;
		}
	}
	return role != 0;
}

static void typing_begin(short scope)
{
	struct key_stroke key;

	chat.typing = TRUE;
	chat.typing_scope = scope;
	chat.input[0] = 0;
	chat.input_length = 0;
	chat.log_open = FALSE;
	/* (the key that opened it typed nothing) */
	while (input_get_key(&key))
		;
	platform_chat_typing(TRUE);
}

static void typing_end(void)
{
	chat.typing = FALSE;
	chat.input[0] = 0;
	chat.input_length = 0;
	platform_chat_typing(chat.log_open);
}

static void typing_keys(void)
{
	struct key_stroke key;

	while (chat.typing && input_get_key(&key))
	{
		if (key.key_code == _key_escape)
			typing_end();
		else if (key.key_code == _key_return)
		{
			char text[INPUT_SIZE];

			csmemcpy(text, chat.input, chat.input_length + 1);
			typing_end();
			say(chat.typing_scope, text, (int)strlen(text));
		}
		else if (key.key_code == _key_backspace)
		{
			if (chat.input_length)
				chat.input[--chat.input_length] = 0;
		}
		else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~' &&
			chat.input_length < INPUT_SIZE - 1)
		{
			chat.input[chat.input_length++] = key.ascii_code;
			chat.input[chat.input_length] = 0;
		}
	}
}

/* the players the log lists (this copy's own left out): their machines and
names */
static short log_players(short *machines, wchar_t (*names)[NAME_LENGTH], short maximum)
{
	struct network_game *game = chat_game();
	short local = network_game_client_get_local_machine_index();
	short count = 0;
	long index;

	if (!game)
		return 0;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && count < maximum; index++)
	{
		struct network_player const *player = &game->players[index];

		if (!network_player_is_valid((struct network_player *)player) || player->machine_index == local)
			continue;
		machines[count] = player->machine_index;
		ustrncpy(names[count], player->name, MIN(NAME_LENGTH - 1, (long)NUMBEROF(player->name)));
		names[count][MIN(NAME_LENGTH - 1, (long)NUMBEROF(player->name))] = 0;
		count++;
	}
	return count;
}

static void mute_toggle(short machine, wchar_t const *name)
{
	short index;

	for (index = 0; index < chat.mute_count; index++)
	{
		if (chat.mutes[index].machine == machine && same_wide(chat.mutes[index].name, name))
		{
			chat.mutes[index] = chat.mutes[--chat.mute_count];
			return;
		}
	}
	if (chat.mute_count < MAXIMUM_MUTES)
	{
		chat.mutes[chat.mute_count].machine = machine;
		ustrncpy(chat.mutes[chat.mute_count].name, name, NAME_LENGTH - 1);
		chat.mute_count++;
	}
}

/* ---------- this copy's mutes, as the Guide's Players here sets them
(guide.c): the chat log's own */

boolean chat_local_muted(short machine, wchar_t const *name)
{
	short index;

	if (machine != NONE && name)
		return muted(machine, name);
	/* (by name on any machine, or anyone on the machine) */
	for (index = 0; index < chat.mute_count; index++)
	{
		if ((machine == NONE || chat.mutes[index].machine == machine) &&
			(!name || same_wide(chat.mutes[index].name, name)))
		{
			return TRUE;
		}
	}
	return FALSE;
}

void chat_local_mute(short machine, wchar_t const *name, boolean mute)
{
	if (muted(machine, name) != (mute != FALSE))
		mute_toggle(machine, name);
}

static void log_keys(void)
{
	struct key_stroke key;
	short machines[PLAYERS];
	static wchar_t names[PLAYERS][NAME_LENGTH];
	short count = log_players(machines, names, PLAYERS);

	while (chat.log_open && input_get_key(&key))
	{
		if (key.key_code == _key_escape || key.key_code == _key_return)
		{
			chat.log_open = FALSE;
			platform_chat_typing(FALSE);
		}
		else if (key.key_code == _key_up_arrow && chat.log_choice > 0)
			chat.log_choice--;
		else if (key.key_code == _key_down_arrow && chat.log_choice < count - 1)
			chat.log_choice++;
		else if ((key.ascii_code == 'm' || key.ascii_code == 'M') && chat.log_choice < count)
			mute_toggle(machines[chat.log_choice], names[chat.log_choice]);
		else if (key.ascii_code == 'h' || key.ascii_code == 'H')
		{
			chat.log_open = FALSE;
			platform_chat_typing(FALSE);
		}
	}
	if (chat.log_choice >= count)
		chat.log_choice = (short)MAX(0, count - 1);
}

/* the controller's quick lines: chat.quick_messages, split at '|' */
static short quick_lines(char lines[MAXIMUM_QUICK][QUICK_SIZE])
{
	char const *text = config_string("chat.quick_messages");
	short count = 0;

	while (text && *text && count < MAXIMUM_QUICK)
	{
		size_t length = strcspn(text, "|");

		snprintf(lines[count], QUICK_SIZE, "%.*s", (int)MIN(length, (size_t)QUICK_SIZE - 1), text);
		if (delta_chat_trim(lines[count], (int)strlen(lines[count])) > 0)
			count++;
		text += length;
		if (*text == '|')
			text++;
	}
	return count;
}

/* whether the Shadowrun prototype's buy menu or item wheel is up for the
first player: the chat's keys and the d-pad are its (shadowrun_buy_menu.c) */
static boolean chat_shadowrun_menu_up(void)
{
#if defined(HALO_MAP_LIST) && (!defined(HALO_CONSOLE_NO_STUBBS) || defined(HALO_SHADOWRUN_XBOX))
	extern boolean shadowrun_buy_menu_takes_input(short local_player_index);

	return shadowrun_buy_menu_takes_input(0);
#else
	return FALSE;
#endif
}

/* whether Halo 2's or Halo 3's own menus are up for the first player (a
pause, its screens and dialogs, a lobby, a postgame report): their rows are
moved through with the d-pad (halo2_mode.c). Never in Halo 1 */
static boolean chat_title_menu_up(void)
{
#ifdef HALO_HALO2
	extern int halo2_mode_menu_takes_pad(void);

	return halo2_mode_menu_takes_pad() != 0;
#else
	return FALSE;
#endif
}

/* the button chat.quick_all_button names, held as D-pad down sends a
quick line in a team game to send it to everyone (#1339): NONE when it is
"off" (the default) or names none. Back shows the scores as it is held,
White and Black do their own as they are pressed */
static short quick_all_button(void)
{
	char const *name = config_string("chat.quick_all_button");

	if (!name)
		return NONE;
	if (!strcmp(name, "back"))
		return _gamepad_binary_button_back;
	if (!strcmp(name, "white"))
		return _gamepad_analog_button_white;
	if (!strcmp(name, "black"))
		return _gamepad_analog_button_black;
	return NONE;
}

/* whom a quick line goes to: a team game's team, unless the button that
sends it to everyone (quick_all_button) is held; everyone otherwise */
static short quick_scope(
	boolean teams,
	short all_button,
	struct gamepad_state const *pad)
{
	if (!teams)
		return _delta_chat_scope_all;
	if (all_button != NONE && pad && pad->buttons[all_button])
		return _delta_chat_scope_all;
	return _delta_chat_scope_team;
}

/* the quick line's hint: how to send it, and to whom */
static char const *quick_hint(void)
{
	if (!game_teams(chat_game()))
		return "D-pad down: send";
	switch (quick_all_button())
	{
	case _gamepad_binary_button_back: return "D-pad down: team, with Back: all";
	case _gamepad_analog_button_white: return "D-pad down: team, with White: all";
	case _gamepad_analog_button_black: return "D-pad down: team, with Black: all";
	}
	return "D-pad down: team";
}

static void quick_buttons(void)
{
	struct gamepad_state const *pad;
	char lines[MAXIMUM_QUICK][QUICK_SIZE];
	short count;
	boolean up, down;
	short controller = 0;

	if (!input_has_gamepad(controller) || !(pad = input_get_gamepad_state(controller)))
		return;
	up = pad->buttons[_gamepad_binary_button_dpad_up] == 1;
#ifndef HALO_CONSOLE_NO_FORGE
	/* (a Forge session's player's d-pad up is its monitor and Spartan
	button: forge.c) */
	{
		extern boolean forge_takes_dpad_up(short gamepad_index);

		if (forge_takes_dpad_up(controller))
			up = FALSE;
	}
#endif
	down = pad->buttons[_gamepad_binary_button_dpad_down] == 1;
#if defined(HALO_MAP_LIST) && (!defined(HALO_CONSOLE_NO_STUBBS) || defined(HALO_SHADOWRUN_XBOX))
	/* (the Shadowrun prototype's buy menu and item wheel take the d-pad:
	shadowrun_buy_menu.c) */
	{
		extern boolean shadowrun_buy_menu_takes_input(short local_player_index);

		if (shadowrun_buy_menu_takes_input(controller))
		{
			up = down = FALSE;
			chat.quick_shown = FALSE;
		}
	}
#endif
	if (chat.quick_shown && system_milliseconds() - chat.quick_time > QUICK_TIME)
		chat.quick_shown = FALSE;
	if (!up && !down)
		return;
	count = quick_lines(lines);
	if (!count)
		return;
	if (up)
	{
		chat.quick_index = chat.quick_shown ? (short)((chat.quick_index + 1) % count) :
			(short)MIN(chat.quick_index, count - 1);
		chat.quick_shown = TRUE;
		chat.quick_time = system_milliseconds();
	}
	else if (chat.quick_shown)
	{
		short scope = quick_scope(game_teams(chat_game()), quick_all_button(), pad);

		chat.quick_shown = FALSE;
		if (may_talk(scope))
			say(scope, lines[MIN(chat.quick_index, count - 1)], (int)strlen(lines[MIN(chat.quick_index, count - 1)]));
	}
}

/* ---------- debug.chat_test: "<seconds>:<what>[:<text>]" steps, separated
by ';', from when this copy joins a game: all and team say a line, server
says one as the host's server, mute and unmute mute a machine as a moderator
does (the host), localmute one for this copy alone, log and close the log */

static void test_step(void)
{
	char const *script = config_string("debug.chat_test");
	char step[256];
	char const *end;
	unsigned long at;
	char *what, *text;

	if (!script || !script[0])
		return;
	if (!chat.test_next)
	{
		chat.test_next = script;
		chat.test_start = system_milliseconds();
	}
	if (!*chat.test_next)
		return;
	at = (unsigned long)(atof(chat.test_next) * 1000.0);
	if (system_milliseconds() - chat.test_start < at)
		return;
	end = strchr(chat.test_next, ';');
	snprintf(step, sizeof(step), "%.*s", (int)(end ? end - chat.test_next : (long)strlen(chat.test_next)),
		chat.test_next);
	chat.test_next = end ? end + 1 : chat.test_next + strlen(chat.test_next);
	what = strchr(step, ':');
	if (!what)
		return;
	what++;
	text = strchr(what, ':');
	if (text)
		*text++ = 0;
	else
		text = "";
	platform_log("chat test: %s", what);
	if (!strcmp(what, "all") || !strcmp(what, "team"))
	{
		short scope = !strcmp(what, "team") ? _delta_chat_scope_team : _delta_chat_scope_all;

		if (may_talk(scope))
			say(scope, text, (int)strlen(text));
	}
	else if (!strcmp(what, "server"))
		chat_server_say(text);
	else if (!strcmp(what, "mute") || !strcmp(what, "unmute"))
		delta_peer_game_chat_mute(atoi(text), !strcmp(what, "mute"), 0);
	else if (!strcmp(what, "localmute"))
	{
		struct network_game *game = chat_game();
		long player = machine_player(game, atoi(text));

		if (player != NONE)
			mute_toggle((short)atoi(text), game->players[player].name);
	}
	else if (!strcmp(what, "log"))
	{
		chat.log_open = TRUE;
		platform_chat_typing(TRUE);
	}
	else if (!strcmp(what, "close"))
	{
		chat.log_open = FALSE;
		platform_chat_typing(FALSE);
	}
	else if (!strcmp(what, "type"))
	{
		typing_begin(_delta_chat_scope_all);
		snprintf(chat.input, sizeof(chat.input), "%s", text);
		chat.input_length = (short)strlen(chat.input);
	}
}

/* ---------- each frame */

/* (network_test.c's HALO_NETWORK_TEST_SAY: a test's player says a line to
everyone, as typed) */
void chat_test_say(char const *text)
{
	say(_delta_chat_scope_all, text, (int)strlen(text));
}

void chat_update(void)
{
	int role = chat_role();

	if (!chat.ready)
	{
		chat.ready = TRUE;
		chat.quick_index = 0;
		if (!chat.host_set)
		{
			chat.host_mode = _delta_chat_mode_on;
			chat.host_filtering = TRUE;
		}
		filter_read();
#ifdef CHAT_HOST
		delta_chat_filter_clear(&chat.host_filter);
		delta_chat_filter_add(&chat.host_filter, delta_chat_blocked_words, (int)strlen(delta_chat_blocked_words),
			TRUE);
#endif
	}
#ifdef CHAT_HOST
	if (!chat.host_registered)
	{
		chat.host_registered = TRUE;
		delta_peer_game_set_chat_host(&chat_host);
	}
#endif
	if (role != chat.role)
	{
		/* (a new game, or none: what was typed and muted goes) */
		chat.role = role;
		chat.received_read = delta_peer_game_chat_received();
		chat.refused_read = delta_peer_game_chat_refused(NULL);
		chat.said_no_host = FALSE;
#ifdef CHAT_HOST
		csmemset(chat.welcomed, 0, sizeof(chat.welcomed));
		opence_welcome_reset(&chat.opence_welcome);
#endif
		chat.mute_count = 0;
		chat.test_next = NULL;
		if (chat.typing)
			typing_end();
		if (chat.log_open)
		{
			chat.log_open = FALSE;
			platform_chat_typing(FALSE);
		}
	}
	/* (a client's OpenCE host tells its settings again in each game) */
	if (game_connection() != _game_connection_network_client || !game_in_progress())
		chat.bridge_known = FALSE;
	/* (and its lobby's settings in each lobby) */
	if (!lobby_joined())
	{
		chat.lobby_known = FALSE;
		chat.lobby_host_machine = -1;
	}
#ifdef CHAT_HOST
	if (role == 2)
	{
		host_settings();
		host_welcome();
		host_opence_welcome();
		bridge_host_frame();
		bridge_lobby_host_frame();
	}
#endif
	if (role == 1)
	{
		struct delta_peer_game_moderation moderation;
		unsigned int received = delta_peer_game_chat_received();
		struct delta_wire_chat_refused refused;
		unsigned int refusals = delta_peer_game_chat_refused(&refused);

		/* (a new host: counted from 0 again) */
		if (received < chat.received_read)
			chat.received_read = 0;
		for (; chat.received_read < received; chat.received_read++)
		{
			struct delta_wire_chat_line line;

			if (delta_peer_game_chat_get(chat.received_read, &line))
				line_heard(&line);
		}
		if (refusals < chat.refused_read)
			chat.refused_read = 0;
		if (refusals != chat.refused_read)
		{
			chat.refused_read = refusals;
			note(refusal_text(refused.reason, chat.sent_scope, refused.paused_seconds));
		}
		/* (the server's warnings and notices: the banner shows them; the log
		keeps them) */
		delta_peer_game_client_moderation(&moderation);
		if (moderation.notice_count != chat.notice_read)
		{
			if (moderation.notice_count > chat.notice_read && moderation.notice[0])
			{
				wchar_t text[TEXT_LENGTH];
				wchar_t name[NAME_LENGTH];

				utf8_to_wide(moderation.notice, (int)strlen(moderation.notice), text, TEXT_LENGTH);
				wide_from_ascii(moderation.notice_kind == _delta_moderation_notice_warning ? "Server warning" : "Server",
					name, NAME_LENGTH);
#ifdef HALO_GAME_BROWSER
				log_add(_entry_server, 0, NO_TEAM, NONE, name, text)->log_only = TRUE;
#else
				/* (a console has no banner: the lines show them) */
				log_add(_entry_server, 0, NO_TEAM, NONE, name, text);
#endif
			}
			chat.notice_read = moderation.notice_count;
		}
	}
	if (role && local_player_get_next(NONE) != NONE)
	{
		unsigned long held = halo_keyboard_actions(0);
		unsigned long pressed = held & ~chat.actions_held;

		chat.actions_held = held;
		/* (escape always closes the line or the log) */
		if (platform_chat_escape() && (chat.typing || chat.log_open))
		{
			struct key_stroke key;

			chat.log_open = FALSE;
			if (chat.typing)
				typing_end();
			else
				platform_chat_typing(FALSE);
			while (input_get_key(&key))
				;
		}
		if (chat.typing)
			typing_keys();
		else if (chat.log_open)
			log_keys();
		else if (ui_widgets_take_input() || chat_shadowrun_menu_up() || chat_title_menu_up())
		{
			/* (a menu's input: the pause menu's and Game Setup's rows are
			moved through with the d-pad and the arrow keys, the quick
			lines' buttons, and a name is typed with the chat's keys) */
			chat.quick_shown = FALSE;
		}
		else
		{
			if (pressed & (1UL << HALO_KEYBOARD_CHAT_ALL) && may_talk(_delta_chat_scope_all))
				typing_begin(_delta_chat_scope_all);
			else if (pressed & (1UL << HALO_KEYBOARD_CHAT_TEAM) && may_talk(_delta_chat_scope_team))
				typing_begin(_delta_chat_scope_team);
			else if (pressed & (1UL << HALO_KEYBOARD_CHAT_LOG))
			{
				struct key_stroke key;

				chat.log_open = TRUE;
				chat.log_choice = 0;
				while (input_get_key(&key))
					;
				platform_chat_typing(TRUE);
			}
			if (config_boolean("chat.enabled") && !chat.typing)
				quick_buttons();
		}
		test_step();
	}
	else
	{
		chat.actions_held = 0;
		if (chat.typing)
			typing_end();
		if (chat.log_open)
		{
			chat.log_open = FALSE;
			platform_chat_typing(FALSE);
		}
	}
}

/* ---------- drawing */

/* The lines are drawn as the HUD's messages are: its message font, in its
message tint, a size smaller than its messages (so that they keep out of the
way and break into fewer lines) and with a heavier shadow than the font's own,
as Halo PC's chat has, to read over bright ground. They sit at
the lower left, anchored to the screen's lower left corner as the motion
sensor is, a little above it, and keep to the left half of the screen;
the HUD's units are the same at every aspect ratio and with the high-res
HUD's bitmaps, so the lines keep their place beside it. */

enum
{
	/* the lines' left edge, and their bottom above the screen's bottom (in
	the HUD's units: the motion sensor's left edge, and above its top) */
	CHAT_LEFT = 4,
	/* over the carnage report: below its rule (its prompt's line starts at
	410), from its left to short of its prompt, up from the window's
	bottom */
	CHAT_REPORT_LEFT = 24,
	CHAT_REPORT_RIGHT = 300,
	CHAT_REPORT_GAP = 12,
	CHAT_REPORT_TOP = 410,
	CHAT_REPORT_ABOVE_BOTTOM = 8,
	CHAT_ABOVE_BOTTOM = 92,
	/* the lines end this short of the screen's middle */
	CHAT_SHORT_OF_MIDDLE = 32,
};

/* the lines' size, against the HUD's messages' */
#define CHAT_SCALE 0.8f
/* the heavier shadow: the line again, in black this much as solid, a unit
down and right of it (under the font's own shadow, a unit further) */
#define CHAT_SHADOW_ALPHA 0.6f

/* the HUD's message tint (the state messages': "Hold BACK for score") */
static real_argb_color hud_tint(void)
{
	real_argb_color tint;

	hud_get_text_color(&tint);
	/* (a map without one: a pale steel blue, as the stock HUD's) */
	if (tint.alpha <= 0.0f)
	{
		tint.alpha = 0.85f;
		tint.red = 0.62f;
		tint.green = 0.74f;
		tint.blue = 0.86f;
	}
	/* (a little more solid than the HUD's own messages: lines are read) */
	tint.alpha = MAX(tint.alpha, 0.8f);
	return tint;
}

/* the tint with this color in it (a name's, a server line's), as bright */
static real_argb_color tinted(real_argb_color tint, real red, real green, real blue, real amount)
{
	tint.red = tint.red * (1.0f - amount) + red * amount;
	tint.green = tint.green * (1.0f - amount) + green * amount;
	tint.blue = tint.blue * (1.0f - amount) + blue * amount;
	return tint;
}

static void entry_colors(struct chat_entry const *entry, real_argb_color *name, real_argb_color *text)
{
	real_argb_color const tint = hud_tint();
	boolean teams = game_teams(chat_game());

	/* (the words: the tint paled, as the HUD's numbers; names stand out) */
	*text = tinted(tint, 0.92f, 0.95f, 1.0f, 0.5f);
	switch (entry->kind)
	{
	case _entry_server:
		/* (a muted amber, the HUD's warnings') */
		*name = tinted(tint, 0.92f, 0.72f, 0.36f, 0.8f);
		*text = tinted(tint, 0.92f, 0.78f, 0.50f, 0.6f);
		break;
	case _entry_system:
	case _entry_note:
		*name = tint;
		*text = tint;
		name->alpha *= 0.75f;
		text->alpha *= 0.75f;
		break;
	default:
		/* (the team's color, muted toward the tint; no team, the tint a
		little brighter) */
		if (teams && entry->team == 0)
			*name = tinted(tint, 0.95f, 0.40f, 0.36f, 0.85f);
		else if (teams && entry->team == 1)
			*name = tinted(tint, 0.32f, 0.52f, 1.0f, 0.85f);
		else if (entry->kind == _entry_moderator)
			*name = tinted(tint, 0.50f, 0.84f, 0.54f, 0.8f);
		else
			*name = tint;
		break;
	}
}

/* an entry's words: its name part ("Name: ", "[Team] Name: ") and its text */
static void entry_words(struct chat_entry const *entry, wchar_t *name, int size)
{
	wchar_t prefix[16] = { 0 };
	int length = 0;

	if (entry->kind == _entry_note || (!entry->name[0] && entry->kind != _entry_server))
	{
		name[0] = 0;
		return;
	}
	if (entry->scope == _delta_chat_scope_team && entry->kind != _entry_server)
		wide_from_ascii("[Team] ", prefix, NUMBEROF(prefix));
	while (prefix[length] && length < size - 1)
	{
		name[length] = prefix[length];
		length++;
	}
	{
		wchar_t const *who = entry->kind == _entry_server && !entry->name[0] ? L"Server" : entry->name;
		int index;

		for (index = 0; who[index] && length < size - 1; index++)
			name[length++] = who[index];
	}
	if (entry->kind == _entry_moderator && length < size - 6)
	{
		static wchar_t const tag[] = L" (mod)";
		int index;

		for (index = 0; tag[index]; index++)
			name[length++] = tag[index];
	}
	if (length < size - 2)
	{
		name[length++] = L':';
		name[length++] = L' ';
	}
	name[length] = 0;
}

/* ---------- Quake colors (#2974)

Chimera's color codes in names and lines, as its players write them: "^"
and a character, "^1" red to "^9" grey (Quake III Arena's), then Enemy
Territory's and Halo's own and a 52-color palette on the letters; "^;" back
to the line's own color, "^^" a "^". A code lasts to the next or the end of
the name or the line. With chat.colors off they are drawn in the line's own
colors, and the codes are left out either way; a player of a game that
doesn't read them sees them as they were written. The codes and their
colors are Chimera's (src/chimera/output/color_codes, GPL-3.0), by
SnowyMouse and Aerocatia. */

static struct
{
	char code;
	unsigned long rgb;
} const quake_colors[] =
{
	{ '0', 0x000000 }, { '1', 0xFF0000 }, { '2', 0x00FF00 }, { '3', 0xFFFF00 }, { '4', 0x0000FF }, { '5', 0x00FFFF },
	{ '6', 0xFF00FF }, { '7', 0xFFFFFF }, { '8', 0xFF7F00 }, { '9', 0x7F7F7F }, { ')', 0xFF0033 }, { '!', 0xFF9919 },
	{ '@', 0x7F3F00 }, { '#', 0x7F007F }, { '$', 0x007FFF }, { '%', 0x7F00FF }, { '&', 0x3399CC }, { '*', 0xB21919 },
	{ '(', 0x006633 }, { '-', 0x999933 }, { '_', 0xCC9933 }, { '=', 0x007F7F }, { '+', 0xFFFF7F }, { '|', 0x7F0000 }, { '\\', 0xCCFFCC },
	{ ':', 0x00007F }, { '[', 0x2895FF }, { '{', 0x0D3667 }, { ']', 0xCCCCCC }, { '}', 0x45494F }, { '\'', 0xB2B2B2 },
	{ '"', 0xFF4CFF }, { '<', 0x994C4C }, { ',', 0xFFB2B2 }, { '>', 0x4C4C99 }, { '.', 0xB2B2FF }, { '?', 0x75BAFF },
	{ '/', 0xDBFFFF }, { 'Q', 0x7C7C7C }, { 'q', 0xBCBCBC }, { 'W', 0x0000FC }, { 'w', 0x0078F8 }, { 'E', 0x0000BC },
	{ 'e', 0x0058F8 }, { 'R', 0x4428BC }, { 'r', 0x6844FC }, { 'T', 0x940084 }, { 't', 0xD800CC }, { 'Y', 0xA80020 },
	{ 'y', 0xE40058 }, { 'U', 0xA81000 }, { 'u', 0xF83800 }, { 'I', 0x881400 }, { 'i', 0xE45C10 }, { 'O', 0x503000 },
	{ 'o', 0xAC7C00 }, { 'P', 0x007800 }, { 'p', 0x00B800 }, { 'A', 0x006800 }, { 'a', 0x00A800 }, { 'S', 0x005800 },
	{ 's', 0x00A844 }, { 'D', 0x004058 }, { 'd', 0x008888 }, { 'F', 0x3CBCFC }, { 'f', 0xA4E4FC }, { 'G', 0x6888FC },
	{ 'g', 0xB8B8F8 }, { 'H', 0x9878F8 }, { 'h', 0xD8B8F8 }, { 'J', 0xF878F8 }, { 'j', 0xF8B8F8 }, { 'K', 0xF85898 },
	{ 'k', 0xF8A4C0 }, { 'L', 0xF87858 }, { 'l', 0xF0D0B0 }, { 'Z', 0xFCA044 }, { 'z', 0xFCE0A8 }, { 'X', 0xF8B800 },
	{ 'x', 0xF8D878 }, { 'C', 0xB8F818 }, { 'c', 0xD8F878 }, { 'V', 0x58D854 }, { 'v', 0xB8F8B8 }, { 'B', 0x58F898 },
	{ 'b', 0xB8F8D8 }, { 'N', 0x00E8D8 }, { 'n', 0x00FCFC }, { 'M', 0x787878 }, { 'm', 0xF8D8F8 },
};

/* a code's color (its alpha the line's): FALSE for "^;" and a character
that isn't one, which draw in the line's own */
static boolean quake_color(byte code, real alpha, real_argb_color *color)
{
	short index;

	for (index = 0; code && index < (short)NUMBEROF(quake_colors); index++)
	{
		if ((byte)quake_colors[index].code == code)
		{
			color->alpha = alpha;
			color->red = (real)((quake_colors[index].rgb >> 16) & 0xFF) / 255.0f;
			color->green = (real)((quake_colors[index].rgb >> 8) & 0xFF) / 255.0f;
			color->blue = (real)(quake_colors[index].rgb & 0xFF) / 255.0f;
			return TRUE;
		}
	}
	return FALSE;
}

/* a name part's colors (colored_text's): its " (mod)" and ": " after the
name in the line's own */
static void name_suffix_plain(wchar_t const *name, byte *codes, long length)
{
	static wchar_t const *const suffixes[] = { L": ", L" (mod)" };
	short index;

	for (index = 0; index < (short)NUMBEROF(suffixes); index++)
	{
		long count = 0, at;

		while (suffixes[index][count])
			count++;
		for (at = 0; at < count && length >= count && name[length - count + at] == suffixes[index][at]; at++)
			;
		if (at < count)
			continue;
		for (at = length - count; at < length; at++)
			codes[at] = 0;
		length -= count;
	}
}

/* text without its color codes into out (size of it, ended), and the code
each of its characters is drawn in into codes (0: the line's own; all 0 with
chat.colors off). Its length */
static long colored_text(wchar_t const *text, wchar_t *out, byte *codes, long size)
{
	boolean colors = config_boolean("chat.colors");
	byte code = 0;
	long length = 0;

	for (; text && *text && length < size - 1; text++)
	{
		if (text[0] == L'^' && text[1] == L'^')
			text++;
		else if (text[0] == L'^' && text[1])
		{
			text++;
			code = *text == L';' || *text > 0x7E ? 0 : (byte)*text;
			continue;
		}
		out[length] = *text;
		if (codes)
			codes[length] = colors ? code : 0;
		length++;
	}
	out[length] = 0;
	return length;
}

/* (#2974) a name without its color codes, as chat shows it: the lobby's,
the scoreboard's and the kill feed's. Its length */
long chat_plain_name(wchar_t const *name, wchar_t *out, long size)
{
	return colored_text(name, out, NULL, size);
}

/* the parts of an entry's line, each in its own color */
enum
{
	_part_name,
	_part_text,
	_part_stars,
	_part_caret,
	NUMBER_OF_PARTS
};

enum
{
	/* a line as drawn: its name part, its text and the caret */
	WHOLE_LENGTH = NAME_LENGTH + 16 + TEXT_LENGTH + 2,
};

/* the width of a line's characters from first, count of them, in the font
set (the game's Unicode strings never wrap: the lines are broken here) */
static short text_width(wchar_t const *text, long first, long count)
{
	wchar_t buffer[WHOLE_LENGTH];
	rectangle2d bounds, text_bounds, cursor;

	count = MIN(count, (long)NUMBEROF(buffer) - 1);
	csmemcpy(buffer, text + first, count * sizeof(wchar_t));
	buffer[count] = 0;
	if (!count)
		return 0;
	bounds.x0 = 0;
	bounds.y0 = 0;
	bounds.x1 = SHORT_MAX / 2;
	bounds.y1 = SHORT_MAX / 2;
	draw_string_set_indents(0, 0);
	draw_unicode_string_compute_bounds(&bounds, buffer, &text_bounds, &cursor);
	return cursor.x0;
}

/* (#2974) whether a name has a color to draw (chat.colors on, and a code
in it that names one) */
boolean chat_name_colored(wchar_t const *name)
{
	wchar_t plain[WHOLE_LENGTH];
	byte codes[NUMBEROF(plain)];
	long count = colored_text(name, plain, codes, NUMBEROF(plain)), index;
	real_argb_color color;

	for (index = 0; index < count; index++)
	{
		if (quake_color(codes[index], 1.0f, &color))
			return TRUE;
	}
	return FALSE;
}

/* (#2974) a name with its codes drawn from bounds' left (centered: in its
middle) in the font set
(draw_string_set_draw_mode's, the line's), each run in its color and the
rest in color - as chat draws its lines' runs */
void chat_draw_name(rectangle2d const *bounds, long font_index, real_argb_color const *color, wchar_t const *name,
	boolean centered)
{
	wchar_t plain[WHOLE_LENGTH];
	byte codes[NUMBEROF(plain)];
	long count = colored_text(name, plain, codes, NUMBEROF(plain)), index, run;
	short lead, left = bounds->x0;

	draw_string_set_draw_mode(font_index, NONE, 0, 0, color);
	lead = (short)(2 * text_width(L"aa", 0, 1) - text_width(L"aa", 0, 2));
	/* (centered: its middle at the bounds' middle) */
	if (centered)
		left = (short)((bounds->x0 + bounds->x1) / 2 - text_width(plain, 0, count) / 2);
	for (index = 0; index < count; index = run)
	{
		wchar_t buffer[NUMBEROF(plain)];
		rectangle2d drawn = *bounds;
		real_argb_color shown = *color;

		for (run = index; run < count && codes[run] == codes[index]; run++)
			;
		quake_color(codes[index], color->alpha, &shown);
		csmemcpy(buffer, plain + index, (run - index) * sizeof(wchar_t));
		buffer[run - index] = 0;
		drawn.x0 = (short)(left + MAX(0, text_width(plain, 0, index) - (index ? lead : 0)));
		drawn.x1 = (short)MAX(bounds->x1, drawn.x0 + 1);
		draw_string_set_draw_mode(font_index, NONE, 0, 0, &shown);
		rasterizer_draw_unicode_string(&drawn, NULL, NULL, 0, buffer);
	}
	draw_string_set_draw_mode(font_index, NONE, 0, 0, color);
}

/* where the line from first breaks to fit width: past its last whole word
that fits (a word too long for a line alone, where it reaches the edge) */
static long line_break(wchar_t const *text, long first, long length, short width)
{
	long end = first, fits = first;

	while (end < length)
	{
		long next = end;

		while (next < length && text[next] == L' ')
			next++;
		while (next < length && text[next] != L' ')
			next++;
		if (text_width(text, first, next - first) > width)
			break;
		fits = end = next;
	}
	if (fits == first)
	{
		/* (one long word: as many of its characters as fit, at least one) */
		for (fits = first + 1; fits < length && text_width(text, first, fits + 1 - first) <= width; fits++)
			;
	}
	return fits;
}

/* one entry, its bottom at bottom: its top. Its name part in the name's
color, its text in the text's (a masked line's stars dimmer), broken into
lines that fit the area; the caret, when typing, after the text. */
static short draw_entry(long font_index, short line_height, struct chat_entry const *entry, rectangle2d const *area,
	short bottom, real alpha, boolean caret)
{
	wchar_t name[NAME_LENGTH + 16];
	wchar_t whole[WHOLE_LENGTH];
	wchar_t plain[WHOLE_LENGTH];
	byte part[WHOLE_LENGTH];
	/* (each character's Quake color code: colored_text) */
	byte code[WHOLE_LENGTH];
	byte plain_codes[WHOLE_LENGTH];
	long breaks[16];
	real_argb_color colors[NUMBER_OF_PARTS];
	short width = (short)(area->x1 - area->x0);
	short line_count = 0, line, top, pass, lead;
	long index, count, length = 0;

	entry_words(entry, name, NUMBEROF(name));
	count = colored_text(name, plain, plain_codes, NUMBEROF(plain));
	name_suffix_plain(plain, plain_codes, count);
	for (index = 0; index < count && length < WHOLE_LENGTH - 2; index++)
	{
		part[length] = _part_name;
		code[length] = plain_codes[index];
		whole[length++] = plain[index];
	}
	/* (the line being typed as it is typed, its codes shown) */
	if (caret)
	{
		for (count = 0; entry->text[count] && count < (long)NUMBEROF(plain) - 1; count++)
		{
			plain[count] = entry->text[count];
			plain_codes[count] = 0;
		}
	}
	else
		count = colored_text(entry->text, plain, plain_codes, NUMBEROF(plain));
	for (index = 0; index < count && length < WHOLE_LENGTH - 2; index++)
	{
		part[length] = entry->masked && plain[index] == L'*' ? _part_stars : _part_text;
		code[length] = plain_codes[index];
		whole[length++] = plain[index];
	}
	if (caret)
	{
		part[length] = _part_caret;
		code[length] = 0;
		whole[length++] = L'_';
	}
	whole[length] = 0;
	if (!length)
		return bottom;

	entry_colors(entry, &colors[_part_name], &colors[_part_text]);
	colors[_part_name].alpha *= alpha;
	colors[_part_text].alpha *= alpha;
	colors[_part_stars] = colors[_part_text];
	colors[_part_stars].alpha *= 0.55f;
	colors[_part_caret] = colors[_part_name];
	colors[_part_caret].alpha *= (system_milliseconds() / 500) % 2 ? 1.0f : 0.2f;

	/* (its lines: where each starts) */
	draw_string_set_draw_mode(font_index, NONE, 0, 0, &colors[_part_text]);
	/* (the font's leading width: the room a string drawn starts with, which
	a measured width counts once) */
	lead = (short)(2 * text_width(L"aa", 0, 1) - text_width(L"aa", 0, 2));
	for (index = 0; index < length && line_count < (short)NUMBEROF(breaks); )
	{
		breaks[line_count++] = index;
		index = line_break(whole, index, length, width);
		while (index < length && whole[index] == L' ')
			index++;
	}
	top = (short)(bottom - line_count * line_height);
	/* (the shadow first, all of it, so that no run's falls over another's
	letters; then the letters) */
	for (pass = 0; pass < 2; pass++)
	for (line = 0; line < line_count; line++)
	{
		long end = line + 1 < line_count ? breaks[line + 1] : length;
		long run;

		for (index = breaks[line]; index < end; index = run)
		{
			wchar_t buffer[WHOLE_LENGTH];
			rectangle2d bounds = *area;
			real_argb_color color = colors[part[index]];

			for (run = index; run < end && part[run] == part[index] && code[run] == code[index]; run++)
				;
			quake_color(code[index], color.alpha, &color);
			csmemcpy(buffer, whole + index, (run - index) * sizeof(wchar_t));
			buffer[run - index] = 0;
			/* (each run drawn starts its own leading: the run's place is
			the width before it less the line's own) */
			bounds.x0 = (short)(area->x0 + MAX(0, text_width(whole, breaks[line], index - breaks[line]) -
				(index > breaks[line] ? lead : 0)));
			bounds.x1 = (short)MAX(area->x1, bounds.x0 + 1);
			bounds.y0 = (short)(top + line * line_height);
			bounds.y1 = (short)(bounds.y0 + line_height);
			if (!pass)
			{
				real_argb_color shadow = *global_real_argb_black;

				shadow.alpha = color.alpha * CHAT_SHADOW_ALPHA;
				bounds.x0++;
				bounds.x1++;
				bounds.y0++;
				bounds.y1++;
				draw_string_set_draw_mode(font_index, NONE, 0, 0, &shadow);
			}
			else
				draw_string_set_draw_mode(font_index, NONE, 0, 0, &color);
			draw_string_set_indents(0, 0);
			rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, buffer);
		}
	}
	return top;
}

/* whether the carnage report is up: the scores coming up, then shown
(game_engine_post_rasterize_post_game draws it over the HUD) */
static boolean carnage_report_up(void)
{
	return game_engine_running() && game_engine_postgame_mode() >= 2;
}

static void draw_lines(short local_player_index, boolean report);

void chat_draw(short local_player_index)
{
	/* (the carnage report covers the HUD: chat_draw_report draws them over
	it instead) */
	if (!carnage_report_up())
		draw_lines(local_player_index, FALSE);
}

void chat_draw_report(void)
{
	if (carnage_report_up())
		draw_lines(local_player_get_next(NONE), TRUE);
}

/* the lines over the HUD (the lower left, above the motion sensor, short of
the middle), or over the carnage report (below its rule, left of its
prompt, where it draws nothing) */
static void draw_lines(short local_player_index, boolean report)
{
	long font_index = hud_get_font_index();
	struct font_header *font;
	rectangle2d const window = render.camera.window_bounds;
	rectangle2d area = window;
	unsigned long now = system_milliseconds();
	short line_height, bottom;
	long shown = 0, index;
	real anchor_x, anchor_y;

	/* (not over a menu: the pause menu, the pregame's; nor under the
	lobby, which draws them over itself, chat_draw_overlay) */
	if (local_player_index == NONE || local_player_index != local_player_get_next(NONE) || font_index == NONE ||
		!chat_role() || (!report && ui_widgets_active_for_local_player(local_player_index)))
	{
		return;
	}
#ifdef HALO_GAME_BROWSER
	if (lobby_screen_active())
		return;
#endif
	font = font_definition_get(font_index);
	line_height = (short)(font->ascending_height + font->descending_height + font->leading_height);
	/* (the lower left, above the motion sensor, short of the middle) */
	area.x0 = (short)(window.x0 - render.camera.viewport_bounds.x0 + CHAT_LEFT);
	area.x1 = (short)((window.x0 + window.x1) / 2 - render.camera.viewport_bounds.x0 - CHAT_SHORT_OF_MIDDLE);
	area.y0 = (short)(window.y0 - render.camera.viewport_bounds.y0);
	area.y1 = (short)(window.y1 - render.camera.viewport_bounds.y0);
	bottom = (short)(area.y1 - CHAT_ABOVE_BOTTOM);
	if (report)
	{
		short top, prompt_bottom, prompt_left, prompt_right, split;

		/* (the report's own units, the menus' 640 by 480: it is drawn
		in the window past the players', render_nonplayer_frame) */
		area.x0 = CHAT_REPORT_LEFT;
		area.x1 = CHAT_REPORT_RIGHT;
		if (game_engine_postgame_prompt(&top, &prompt_bottom, &prompt_left, &prompt_right, &split))
			area.x1 = (short)MIN(area.x1, prompt_left - CHAT_REPORT_GAP);
		area.y0 = CHAT_REPORT_TOP;
		area.y1 = 480;
		bottom = (short)(area.y1 - CHAT_REPORT_ABOVE_BOTTOM);
	}
	/* (network co-op draws them through cinematics, hud_draw_screen: kept
	above the letterbox's bottom bar, an eighth of the view at its fullest,
	which is drawn over the HUD) */
	if (cinematic_in_progress() && cinematic_globals && cinematic_globals->letterbox_amount > 0.f)
	{
		real viewport_height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		short above_bar = (short)(viewport_height - cinematic_globals->letterbox_amount * 0.125f * viewport_height - 1.f);

		if (bottom > above_bar)
			bottom = above_bar;
	}
	/* (drawn CHAT_SCALE times the size about the lines' lower left: laid
	out over the area as it is before the scale) */
	anchor_x = (real)area.x0;
	anchor_y = (real)bottom;
	area.x1 = (short)(area.x0 + (area.x1 - area.x0) / CHAT_SCALE);
	area.y0 = (short)(bottom - (bottom - area.y0) / CHAT_SCALE);
	rasterizer_text_set_scale(CHAT_SCALE, anchor_x, anchor_y);

	/* the line typed (Halo PC's "Say:"), or the quick line picked */
	if (chat.typing || chat.quick_shown)
	{
		struct chat_entry entry;
		char lines[MAXIMUM_QUICK][QUICK_SIZE];
		char text[INPUT_SIZE + QUICK_SIZE + 32];

		csmemset(&entry, 0, sizeof(entry));
		entry.kind = _entry_player;
		entry.team = NO_TEAM;
		if (chat.typing)
		{
			wide_from_ascii(chat.typing_scope == _delta_chat_scope_team ? "Say to team" : "Say", entry.name,
				NAME_LENGTH);
			snprintf(text, sizeof(text), "%s", chat.input);
		}
		else
		{
			short count = quick_lines(lines);

			wide_from_ascii("Quick", entry.name, NAME_LENGTH);
			snprintf(text, sizeof(text), "%s   %s", count ? lines[MIN(chat.quick_index, count - 1)] : "",
				quick_hint());
		}
		utf8_to_wide(text, (int)strlen(text), entry.text, TEXT_LENGTH);
		bottom = draw_entry(font_index, line_height, &entry, &area, bottom, 1.0f, chat.typing);
		bottom = (short)(bottom - line_height / 3);
	}

	/* the log: its recent lines, then its players and their mutes */
	if (chat.log_open)
	{
		short machines[PLAYERS];
		static wchar_t names[PLAYERS][NAME_LENGTH];
		short count = log_players(machines, names, PLAYERS);
		short row;
		struct chat_entry entry;

		csmemset(&entry, 0, sizeof(entry));
		entry.kind = _entry_note;
		wide_from_ascii("M: mute or unmute   H: close", entry.text,
			TEXT_LENGTH);
		bottom = draw_entry(font_index, line_height, &entry, &area, bottom, 1.0f, FALSE);
		for (row = (short)MIN(count, 8) - 1; row >= 0; row--)
		{
			short player = (short)(MAX(0, chat.log_choice - 7) + row);
			wchar_t text[TEXT_LENGTH];
			char prefix[8];

			if (player >= count)
				continue;
			csmemset(&entry, 0, sizeof(entry));
			entry.kind = player == chat.log_choice ? _entry_player : _entry_system;
			entry.team = NO_TEAM;
			snprintf(prefix, sizeof(prefix), "%s", player == chat.log_choice ? "> " : "  ");
			wide_from_ascii(prefix, text, TEXT_LENGTH);
			ustrncpy(text + 2, names[player], NAME_LENGTH - 1);
			if (muted(machines[player], names[player]))
			{
				wchar_t const *suffix = L"   (muted)";
				long end = ustrlen(text);

				ustrncpy(text + end, suffix, TEXT_LENGTH - end - 1);
			}
			ustrncpy(entry.text, text, TEXT_LENGTH - 1);
			bottom = draw_entry(font_index, line_height, &entry, &area, bottom, 1.0f, FALSE);
		}
		if (!count)
		{
			csmemset(&entry, 0, sizeof(entry));
			entry.kind = _entry_note;
			wide_from_ascii("No other players", entry.text, TEXT_LENGTH);
			bottom = draw_entry(font_index, line_height, &entry, &area, bottom, 1.0f, FALSE);
		}
		bottom = (short)(bottom - line_height / 2);
	}

	for (index = (long)chat.log_count - 1; index >= 0 && index >= (long)chat.log_count - LOG_LINES; index--)
	{
		struct chat_entry const *entry = &chat.log[index % LOG_LINES];
		unsigned long age = now - entry->time;
		unsigned long time = entry->kind == _entry_note ? NOTE_TIME : LINE_TIME;
		real alpha = 1.0f;

		if (chat.log_open || chat.typing)
		{
			if (shown >= LOG_SHOWN_LINES)
				break;
		}
		else
		{
			if (shown >= SHOWN_LINES || age >= time + FADE_TIME)
				break;
			if (entry->log_only)
				continue;
			if (age > time)
				alpha = 1.0f - (real)(age - time) / (real)FADE_TIME;
		}
		/* (the report's space below its rule holds a few lines: none drawn
		past its top) */
		if (report && bottom - line_height < area.y0)
			break;
		bottom = draw_entry(font_index, line_height, entry, &area, bottom, alpha, FALSE);
		shown++;
		if (!report && bottom < area.y0 + line_height * 4)
			break;
	}
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

#ifdef HALO_GAME_BROWSER
/* ---------- over the lobby (lobby_screen.c)

The lobby's screens are the overlay's, drawn over the game's whole picture
when the frame is presented, so the lines chat_draw puts on the game's
picture would be under them (it leaves them out over menus). There the same
lines are drawn in the overlay instead: the line being typed (or the quick
line), the recent lines fading as they do over the HUD, and more of them
while a line is typed or the log is open. The menus' face, a size smaller
than the lobby's rows, the name part in its color over the HUD, each entry
on a dark backing so that it reads over the lobby's rows. */

#define OVERLAY_TEXT_SIZE 8.5f
#define OVERLAY_LINE_HEIGHT 11.0f
#define OVERLAY_ENTRY_GAP 2.0f
#define OVERLAY_PADDING 4.0f
#define OVERLAY_BACKING 0x000814A0u
/* (a line's bytes as UTF-8: the name part and the text, and a caret) */
#define OVERLAY_TEXT_BYTES (3 * (NAME_LENGTH + 16 + TEXT_LENGTH) + 8)
#define OVERLAY_MAXIMUM_LINES 8

static unsigned int overlay_color(real_argb_color color, real alpha)
{
	unsigned int red = (unsigned int)(PIN(color.red, 0.0f, 1.0f) * 255.0f + 0.5f);
	unsigned int green = (unsigned int)(PIN(color.green, 0.0f, 1.0f) * 255.0f + 0.5f);
	unsigned int blue = (unsigned int)(PIN(color.blue, 0.0f, 1.0f) * 255.0f + 0.5f);
	unsigned int opacity = (unsigned int)(PIN(color.alpha * alpha, 0.0f, 1.0f) * 255.0f + 0.5f);

	return (red << 24) | (green << 16) | (blue << 8) | opacity;
}

/* the width of the first length bytes of text */
static float overlay_width(char const *text, int length)
{
	char piece[OVERLAY_TEXT_BYTES];

	length = MIN(length, (int)sizeof(piece) - 1);
	memcpy(piece, text, (size_t)length);
	piece[length] = 0;
	return length > 0 ? ui_overlay_text_width(UI_FONT_MENU, OVERLAY_TEXT_SIZE, piece) : 0.0f;
}

/* the bytes of text (length of them) that fit width: past its last whole
word that does, or as many characters as fit (one at least) */
static int overlay_break(char const *text, int length, float width)
{
	int end = 0, fits = 0;

	while (end < length)
	{
		int next = end;

		while (next < length && text[next] == ' ')
			next++;
		while (next < length && text[next] != ' ')
			next++;
		if (overlay_width(text, next) > width)
			break;
		fits = end = next;
	}
	if (!fits)
	{
		int index = 0;

		while (index < length)
		{
			int step = 1;

			while (index + step < length && ((unsigned char)text[index + step] & 0xC0) == 0x80)
				step++;
			if (index && overlay_width(text, index + step) > width)
				break;
			index += step;
		}
		fits = index;
	}
	return fits;
}

/* an entry's lines: where each begins in text and how long it is; the
first follows the name part (name_width wide). Their count */
static int overlay_lines(char const *text, int length, float name_width, float width, int *starts, int *lengths)
{
	int count = 0, at = 0;

	while (at < length && count < OVERLAY_MAXIMUM_LINES)
	{
		float room = count ? width : width - name_width;
		int fits;

		/* (a name too wide for any words after it: they begin below it) */
		if (!count && room < width * 0.25f)
		{
			starts[count] = at;
			lengths[count++] = 0;
			continue;
		}
		fits = overlay_break(text + at, length - at, room);
		starts[count] = at;
		lengths[count++] = fits;
		at += fits;
		while (at < length && text[at] == ' ')
			at++;
	}
	if (!count)
	{
		starts[0] = 0;
		lengths[0] = 0;
		count = 1;
	}
	return count;
}

/* text as UTF-8 into out (size bytes, ended), its color codes left out
unless typed (the line being typed) and each byte's code in codes (Quake
colors): its length */
static int overlay_colored(wchar_t const *text, boolean typed, char *out, byte *codes, int size)
{
	wchar_t plain[TEXT_LENGTH + NAME_LENGTH + 16];
	byte plain_codes[NUMBEROF(plain)];
	long count, index;
	int length = 0;

	out[0] = 0;
	if (typed)
	{
		for (count = 0; text[count] && count < (long)NUMBEROF(plain) - 1; count++)
		{
			plain[count] = text[count];
			plain_codes[count] = 0;
		}
		plain[count] = 0;
	}
	else
		count = colored_text(text, plain, plain_codes, NUMBEROF(plain));
	for (index = 0; index < count; index++)
	{
		wchar_t one[2];
		char bytes[8];
		int added, byte_index;

		one[0] = plain[index];
		one[1] = 0;
		added = wide_to_utf8(one, 2, bytes, sizeof(bytes));
		if (added <= 0 || length + added >= size)
			break;
		for (byte_index = 0; byte_index < added; byte_index++)
		{
			codes[length] = plain_codes[index];
			out[length++] = bytes[byte_index];
		}
	}
	out[length] = 0;
	return length;
}

/* the overlay's name part's colors: its " (mod)" and ": " in the line's
own (name_suffix_plain) */
static void overlay_name_suffix_plain(char const *name, byte *codes)
{
	static char const *const suffixes[] = { ": ", " (mod)" };
	size_t length = strlen(name);
	short index;

	for (index = 0; index < (short)NUMBEROF(suffixes); index++)
	{
		size_t count = strlen(suffixes[index]);

		if (length < count || strncmp(name + length - count, suffixes[index], count))
			continue;
		memset(codes + length - count, 0, count);
		length -= count;
	}
}

/* text's bytes from start, length of them, at x and y: each run of one
Quake color code in its color, the rest in color */
static void overlay_runs(char const *text, byte const *codes, int start, int length, float x, float y,
	real_argb_color color, real alpha)
{
	char run[OVERLAY_TEXT_BYTES];
	int at = start, end = start + length;

	while (at < end)
	{
		real_argb_color shown = color;
		int next = at;

		while (next < end && codes[next] == codes[at])
			next++;
		memcpy(run, text + at, (size_t)(next - at));
		run[next - at] = 0;
		quake_color(codes[at], color.alpha, &shown);
		ui_overlay_text(UI_FONT_MENU, OVERLAY_TEXT_SIZE, x, y, UI_ALIGN_LEFT, overlay_color(shown, alpha), run);
		x += ui_overlay_text_width(UI_FONT_MENU, OVERLAY_TEXT_SIZE, run);
		at = next;
	}
}

/* (#2974) a name for the overlay: UTF-8 without its color codes into out
(size bytes) and each byte's code into codes (all 0 with chat.colors off).
Its length */
int chat_overlay_name(wchar_t const *name, char *out, byte *codes, int size)
{
	return overlay_colored(name, FALSE, out, codes, size);
}

/* (#2974) a name chat_overlay_name made, drawn at x and y as
ui_overlay_text_glow draws it, each run of one code in its color and the
rest in color: its width */
float chat_overlay_name_draw(int font, float size, float x, float y, unsigned int color, char const *text,
	byte const *codes)
{
	char run[OVERLAY_TEXT_BYTES];
	real_argb_color base;
	float start = x;
	int at = 0, end = (int)strlen(text);

	base.red = (real)((color >> 24) & 0xFF) / 255.0f;
	base.green = (real)((color >> 16) & 0xFF) / 255.0f;
	base.blue = (real)((color >> 8) & 0xFF) / 255.0f;
	base.alpha = (real)(color & 0xFF) / 255.0f;
	while (at < end)
	{
		real_argb_color shown = base;
		int next = at;

		while (next < end && codes[next] == codes[at])
			next++;
		if (next - at >= (int)sizeof(run))
			next = at + (int)sizeof(run) - 1;
		memcpy(run, text + at, (size_t)(next - at));
		run[next - at] = 0;
		x += ui_overlay_text_glow(font, size, x, y, UI_ALIGN_LEFT,
			quake_color(codes[at], base.alpha, &shown) ? overlay_color(shown, 1.0f) : color, 0, run);
		at = next;
	}
	return x - start;
}

/* one entry, its bottom at bottom, in the area left to right, no higher
than top: its top, or bottom itself if it did not fit */
static float overlay_entry(struct chat_entry const *entry, float left, float right, float top, float bottom,
	real alpha, boolean caret)
{
	wchar_t name_wide[NAME_LENGTH + 16];
	char name[OVERLAY_TEXT_BYTES], text[OVERLAY_TEXT_BYTES];
	/* (each byte's Quake color code: colored_text) */
	byte name_codes[OVERLAY_TEXT_BYTES], text_codes[OVERLAY_TEXT_BYTES];
	int starts[OVERLAY_MAXIMUM_LINES], lengths[OVERLAY_MAXIMUM_LINES];
	real_argb_color name_color, text_color;
	float width = right - left - 2 * OVERLAY_PADDING, name_width, height, y;
	int length, count, index;

	entry_words(entry, name_wide, NUMBEROF(name_wide));
	overlay_colored(name_wide, FALSE, name, name_codes, sizeof(name));
	overlay_name_suffix_plain(name, name_codes);
	/* (the line being typed as it is typed, its codes shown) */
	length = overlay_colored(entry->text, caret, text, text_codes, sizeof(text) - 2);
	if (caret)
	{
		text_codes[length] = 0;
		text[length++] = '_';
		text[length] = 0;
	}
	entry_colors(entry, &name_color, &text_color);
	name_width = name[0] ? ui_overlay_text_width(UI_FONT_MENU, OVERLAY_TEXT_SIZE, name) : 0.0f;
	count = overlay_lines(text, length, name_width, width, starts, lengths);
	height = count * OVERLAY_LINE_HEIGHT + 2 * OVERLAY_PADDING - (OVERLAY_LINE_HEIGHT - OVERLAY_TEXT_SIZE);
	if (bottom - height < top)
		return bottom;
	y = bottom - height;
	ui_overlay_rect(left, y, right - left, height, 3, (OVERLAY_BACKING & 0xFFFFFF00u) |
		(unsigned int)((OVERLAY_BACKING & 0xFF) * PIN(alpha, 0.0f, 1.0f)));
	if (name[0])
		overlay_runs(name, name_codes, 0, (int)strlen(name), left + OVERLAY_PADDING, y + OVERLAY_PADDING, name_color,
			alpha);
	for (index = 0; index < count; index++)
	{
		if (!lengths[index])
			continue;
		overlay_runs(text, text_codes, starts[index], lengths[index], left + OVERLAY_PADDING + (index ? 0.0f : name_width),
			y + OVERLAY_PADDING + index * OVERLAY_LINE_HEIGHT, text_color, alpha);
	}
	return y;
}

void chat_draw_overlay(float left, float top, float right, float bottom)
{
	unsigned long now = system_milliseconds();
	long shown = 0, index;

	if (!chat_role() || right - left < 4 * OVERLAY_PADDING || bottom - top < OVERLAY_LINE_HEIGHT)
		return;
	/* the line typed, or the quick line picked */
	if (chat.typing || chat.quick_shown)
	{
		struct chat_entry entry;
		char lines[MAXIMUM_QUICK][QUICK_SIZE];
		char text[INPUT_SIZE + QUICK_SIZE + 32];
		float entry_top;

		csmemset(&entry, 0, sizeof(entry));
		entry.kind = _entry_player;
		entry.team = NO_TEAM;
		if (chat.typing)
		{
			wide_from_ascii(chat.typing_scope == _delta_chat_scope_team ? "Say to team" : "Say", entry.name,
				NAME_LENGTH);
			snprintf(text, sizeof(text), "%s", chat.input);
		}
		else
		{
			short count = quick_lines(lines);

			wide_from_ascii("Quick", entry.name, NAME_LENGTH);
			snprintf(text, sizeof(text), "%s   %s", count ? lines[MIN(chat.quick_index, count - 1)] : "",
				quick_hint());
		}
		utf8_to_wide(text, (int)strlen(text), entry.text, TEXT_LENGTH);
		entry_top = overlay_entry(&entry, left, right, top, bottom, 1.0f, chat.typing);
		if (entry_top >= bottom)
			return;
		bottom = entry_top - OVERLAY_ENTRY_GAP * 2;
	}
	/* the recent lines, as chat_draw shows them */
	for (index = (long)chat.log_count - 1; index >= 0 && index >= (long)chat.log_count - LOG_LINES; index--)
	{
		struct chat_entry const *entry = &chat.log[index % LOG_LINES];
		unsigned long age = now - entry->time;
		unsigned long time = entry->kind == _entry_note ? NOTE_TIME : LINE_TIME;
		real alpha = 1.0f;
		float entry_top;

		if (chat.log_open || chat.typing)
		{
			if (shown >= LOG_SHOWN_LINES)
				break;
		}
		else
		{
			if (shown >= SHOWN_LINES || age >= time + FADE_TIME)
				break;
			if (entry->log_only)
				continue;
			if (age > time)
				alpha = 1.0f - (real)(age - time) / (real)FADE_TIME;
		}
		entry_top = overlay_entry(entry, left, right, top, bottom, alpha, FALSE);
		if (entry_top >= bottom)
			break;
		bottom = entry_top - OVERLAY_ENTRY_GAP;
		shown++;
	}
}
#endif

#if defined(HALO_SERVER_BOTS) && defined(CHAT_HOST)
/* (a dedicated server's bots, server_bots_hooks.h) a line said by the one
player of one of the host's virtual machines, to everyone, as its own line
goes (every Delta machine, and OpenCE's while its chat is bridged, shows it
as that player's). The server's own: not the players' filter or the Lua
scripts' chat event, which are for what people say. 1 if it went */
int chat_virtual_player_say(int machine_index, char const *text)
{
	struct network_game *game = chat_game();
	long player = game ? machine_player(game, machine_index) : NONE;
	boolean teams = game_teams(game);
	struct delta_wire_chat_line line;
	int length;

	if (player == NONE || !text || delta_peer_game_role() != 2 ||
		delta_chat_host_decide(chat.host_mode, _delta_chat_scope_all, teams, FALSE, 0))
	{
		return 0;
	}
	csmemset(&line, 0, sizeof(line));
	line.kind = _delta_chat_kind_player;
	line.scope = _delta_chat_scope_all;
	line.speaker_machine = (unsigned char)machine_index;
	line.speaker_player = (unsigned char)player;
	line.name_length = wide_to_utf8(game->players[player].name, NUMBEROF(game->players[player].name), line.name,
		(int)sizeof(line.name));
	length = (int)strlen(text);
	line.length = MIN(length, DELTA_WIRE_CHAT_TEXT_SIZE);
	csmemcpy(line.text, text, line.length);
	if (delta_wire_chat_text_valid(line.text, line.length, 0) < 0)
		return 0;
	return route(&line, player_team(game, player), teams) > 0;
}
#endif

#endif
