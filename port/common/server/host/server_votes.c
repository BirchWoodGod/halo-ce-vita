/*
SERVER_VOTES.C

A dedicated server's votes (server_votes.h).

The vote on the next game (server/docs/playlists.md, Voting on the next
game): as the carnage report shows, the server deals two to six of its
playlist's games (never the one just played while there are others), and
players vote with !1 to !6, or !revote for a fresh set while revotes are
left. A tie goes to the later choice, as in Reach. The winner is said and
shown for a few seconds, then the lobby opens on it, and the playlist goes
on after it. The report waits for the vote. The Xbox original had none (its
host picked): it's off unless set, for Halo 1 and Halo 2 alike.

The chat votes (server/docs/moderation.md, Chat votes). One vote at a time, on vote_rules.h's yes or no vote: the
player who starts it says yes, the player a kick is about can't vote, and it
passes once the share of the players set for it said yes. The players are
the game's Chupathingy players (each with a Delta session, never a bot) when
it starts. Everything goes to everyone as the server's lines, OpenCE players
too as the host's notice, so a vote never needs a new message.

Design reference: ElDorito's vote kick and votes (no code used). #201's rule
holds: players on other builds can be voted on, but can't start or join a
vote, since their lines can't be told from someone else's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef HALO_GAME_BROWSER
#ifdef HALO_SERVER

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_config.h"
#include "../../../linux/host/server_moderation.h"
#include "../../../linux/host/server_roles.h"
#include "../../../linux/host/server_votes.h"
#include "../../../linux/src/delta_peer.h"
#include "../../../linux/src/vote_rules.h"
#include "../../../linux/src/posix.h"
#include "../../../linux/game/team_change.h"
#include "chat.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* (cseries_windows.c's: the game's clock, in milliseconds; the platform
layer's log) */
unsigned long system_milliseconds(void);
void platform_log(const char *format, ...);
/* (network_server_manager_internal.h's) */
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* (browser_screen.c's: a map's name as players know it) */
char const *browser_screen_map_name(char const *map, char *text, long size);

/* ---------- constants */

enum
{
	VOTE_KINDS = 3,
	/* the settings' defaults and limits */
	DEFAULT_SECONDS = 30,
	MINIMUM_SECONDS = 10,
	MAXIMUM_SECONDS = 120,
	DEFAULT_PERCENT = 60,
	DEFAULT_MINIMUM_PLAYERS = 3,
	DEFAULT_COOLDOWN = 60,
	MAXIMUM_COOLDOWN = 3600,
	DEFAULT_KICK_BAN_MINUTES = 5,
	MAXIMUM_KICK_BAN_MINUTES = 1440,
	/* "10 seconds left" said once, this long before the end */
	REMINDER_SECONDS = 10,
	/* the vote on the next game's defaults and limits, and how long its
	winner shows before the lobby */
	DEFAULT_BALLOT_CHOICES = 3,
	DEFAULT_BALLOT_SECONDS = 15,
	MINIMUM_BALLOT_SECONDS = 5,
	MAXIMUM_BALLOT_SECONDS = 60,
	MAXIMUM_BALLOT_REVOTES = 3,
	BALLOT_SHOWN_SECONDS = 4,
	TEXT_SIZE = 128,
	NAME_SIZE = 32,
};

enum vote_kind
{
	_vote_kick = 0,
	_vote_shuffle,
	_vote_end_game
};

/* ---------- globals */

static struct
{
	int kinds;
	int seconds;
	int percent;
	int minimum_players;
	int cooldown;
	int kick_ban_minutes;
	/* the vote, its kind, who started it, and what it's about (a kick's
	player: their slot's machine and name, so a new player in the slot is
	not them) */
	struct vote_rules vote;
	enum vote_kind kind;
	char starter[NAME_SIZE];
	long about_machine;
	char about_name[NAME_SIZE];
	boolean reminded;
	/* each machine's last start (system_milliseconds, 0 none) */
	unsigned long started[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	/* each voter's machine when the vote started */
	long machines[VOTE_RULES_MAXIMUM_VOTERS];

	/* the vote on the next game: its settings, the vote, the playlist's
	entries dealt (the pool's indexes), and each voter's machine */
	struct
	{
		boolean on;
		int choices;
		int seconds;
		int revotes;
		struct vote_rules vote;
		long pool[DEDICATED_MAXIMUM_ENTRIES];
		int pool_count;
		int dealt[VOTE_RULES_MAXIMUM_CHOICES];
		int dealt_count;
		long machines[VOTE_RULES_MAXIMUM_VOTERS];
	} ballot;

	/* matchmaking's veto of its pick (server_matchmaking.c): the vote, the
	pick, and each voter's machine */
	struct
	{
		struct vote_rules vote;
		char map[64];
		char variant[DEDICATED_VARIANT_SIZE];
		long machines[VOTE_RULES_MAXIMUM_VOTERS];
	} veto;
} server_votes =
{
	0, DEFAULT_SECONDS, DEFAULT_PERCENT, DEFAULT_MINIMUM_PLAYERS, DEFAULT_COOLDOWN, DEFAULT_KICK_BAN_MINUTES,
	{ 0 }, 0, { 0 }, NONE, { 0 }, FALSE, { 0 }, { 0 },
	{ FALSE, DEFAULT_BALLOT_CHOICES, DEFAULT_BALLOT_SECONDS, 0 }
};

static char const *const kind_words[VOTE_KINDS] = { "!kick", "!shuffle", "!endgame" };
static int const kind_bits[VOTE_KINDS] = { SERVER_VOTES_KICK, SERVER_VOTES_SHUFFLE, SERVER_VOTES_END_GAME };

/* ---------- private code */

static struct network_game *server_game(
	void)
{
	struct network_game_server *server = global_network_game_server_get();

	return server ? network_game_server_get_game(server) : NULL;
}

/* a slot's player's name, as plain text */
static void slot_name(
	struct network_game const *game,
	long slot,
	char *name,
	long size)
{
	long character;

	for (character = 0; character < (long)NUMBEROF(game->players[slot].name) && game->players[slot].name[character] &&
		character < size - 1; character++)
	{
		name[character] = player_name_character_ascii(game->players[slot].name[character]);
	}
	name[character] = 0;
}

/* whether a slot's player may vote: a Chupathingy machine's (a Delta
session), never a bot's */
static boolean slot_may_vote(
	struct network_game const *game,
	long slot)
{
	long machine;

	if (!VALID_INDEX(slot, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) || slot >= VOTE_RULES_MAXIMUM_VOTERS ||
		!network_player_is_valid(&game->players[slot]))
	{
		return FALSE;
	}
	machine = game->players[slot].machine_index;
	return delta_peer_game_machine_session((int)machine) > 0 && !delta_peer_game_machine_is_bot((int)machine);
}

static void say(
	char const *text)
{
	platform_log("votes: %s", text);
	if (!chat_host_say_everyone(text))
		(void)chat_server_say(text);
}

static void vote_tell(
	long machine_index,
	char const *text)
{
	(void)chat_host_notice((int)machine_index, text);
}

/* the word a line starts with, alone ("!kicker" is not "!kick"); the rest
after it, its spaces skipped */
static boolean line_word(
	char const *text,
	char const *word,
	char const **rest)
{
	long length = 0;

	while (word[length] && tolower((unsigned char)text[length]) == word[length])
		length++;
	if (word[length] || (text[length] && text[length] != ' '))
		return FALSE;
	text += length;
	while (*text == ' ')
		text++;
	*rest = text;
	return TRUE;
}

/* the player a kick names: a number from sv_players, a whole name in either
case, else the one name that starts with it. NONE for none, or for more
than one */
static long find_slot(
	struct network_game const *game,
	char const *text)
{
	char name[NAME_SIZE];
	long slot;
	long found = NONE;
	long length = (long)strlen(text);
	long number = 0;
	long index;

	while (length > 0 && text[length - 1] == ' ')
		length--;
	if (!length)
		return NONE;
	for (index = 0; index < length && isdigit((unsigned char)text[index]); index++)
		number = number * 10 + (text[index] - '0');
	if (index == length && number >= 1 && number <= HALO_PORT_MAXIMUM_NETWORK_PLAYERS &&
		network_player_is_valid(&game->players[number - 1]))
	{
		return number - 1;
	}
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		if (!network_player_is_valid(&game->players[slot]))
			continue;
		slot_name(game, slot, name, sizeof(name));
		if ((long)strlen(name) == length && !_strnicmp(name, text, (size_t)length))
			return slot;
	}
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		if (!network_player_is_valid(&game->players[slot]))
			continue;
		slot_name(game, slot, name, sizeof(name));
		if (!_strnicmp(name, text, (size_t)length))
		{
			if (found != NONE)
				return NONE;
			found = slot;
		}
	}
	return found;
}

static void tally_text(
	char *text,
	long size)
{
	snprintf(text, (size_t)size, "%d of %d yes", vote_rules_count(&server_votes.vote, VOTE_RULES_YES),
		vote_rules_needed(&server_votes.vote));
}

/* the teams evened out at random (team_change_move: no one's death, no
penalty), each player told */
static void shuffle_teams(
	struct network_game *game)
{
	long slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long count = 0;
	long index;

	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		if (network_player_is_valid(&game->players[index]))
			slots[count++] = index;
	}
	/* (a shuffle on the vote's own random numbers, never the game's) */
	for (index = count - 1; index > 0; index--)
	{
		long other = (long)(vote_rules_next_random(&server_votes.vote) % (unsigned long)(index + 1));
		long kept = slots[index];

		slots[index] = slots[other];
		slots[other] = kept;
	}
	for (index = 0; index < count; index++)
	{
		char text[96];
		short team = (short)(index % 2);

		if (game->players[slots[index]].team_index == team)
			continue;
		(void)team_change_move(slots[index], team, text, sizeof(text));
		(void)server_moderation_notice(game->players[slots[index]].machine_index, FALSE, NULL,
			team ? "Teams shuffled: you're on Blue Team" : "Teams shuffled: you're on Red Team");
	}
}

/* what passed, done as an OP's command is, in the log and the audit file */
static void vote_passed(
	void)
{
	struct network_game *game = server_game();
	char line[TEXT_SIZE];
	char result[256];
	char text[TEXT_SIZE];
	long number;

	switch (server_votes.kind)
	{
	case _vote_kick:
		number = server_commands_machine_player(server_votes.about_machine, NULL, 0);
		snprintf(text, sizeof(text), "Vote passed: %s is kicked", server_votes.about_name);
		say(text);
		if (number <= 0)
			break;
		if (server_votes.kick_ban_minutes > 0)
			snprintf(line, sizeof(line), "sv_ban %ld %dm \"Voted out\"", number, server_votes.kick_ban_minutes);
		else
			snprintf(line, sizeof(line), "sv_kick %ld \"Voted out\"", number);
		(void)server_commands_run_as(line, "chat", "vote", SERVER_ROLE_MODERATOR,
			server_role_permissions(SERVER_ROLE_MODERATOR), result, sizeof(result));
		break;
	case _vote_shuffle:
		say("Vote passed: teams shuffled");
		if (game && game->variant.universal_variant.teams)
			shuffle_teams(game);
		break;
	case _vote_end_game:
		say("Vote passed: the game ends");
		(void)server_commands_run_as("sv_end_game", "chat", "vote", SERVER_ROLE_MODERATOR,
			server_role_permissions(SERVER_ROLE_MODERATOR), result, sizeof(result));
		break;
	}
}

static boolean vote_start(
	struct network_game *game,
	long machine_index,
	long slot,
	char const *name,
	enum vote_kind kind,
	char const *rest)
{
	struct vote_rules_settings settings;
	unsigned char may_vote[VOTE_RULES_MAXIMUM_VOTERS];
	unsigned long now = system_milliseconds();
	unsigned long seed = 0;
	char text[TEXT_SIZE];
	long about = NONE;
	long index;

	if (!(server_votes.kinds & kind_bits[kind]))
	{
		vote_tell(machine_index, kind == _vote_kick ? "Vote kicks are off on this server" :
			kind == _vote_shuffle ? "Shuffle votes are off on this server" : "End game votes are off on this server");
		return TRUE;
	}
	if (server_votes.vote.state == _vote_rules_voting)
	{
		vote_tell(machine_index, "A vote is running: say !yes or !no");
		return TRUE;
	}
	if (VALID_INDEX(machine_index, HALO_PORT_MAXIMUM_NETWORK_MACHINES) && server_votes.started[machine_index] &&
		now - server_votes.started[machine_index] < (unsigned long)server_votes.cooldown * 1000UL)
	{
		vote_tell(machine_index, "Wait a bit before starting another vote");
		return TRUE;
	}
	if (kind == _vote_shuffle && !game->variant.universal_variant.teams)
	{
		vote_tell(machine_index, "This game has no teams");
		return TRUE;
	}
	if (kind == _vote_kick)
	{
		about = find_slot(game, rest);
		if (about == NONE)
		{
			vote_tell(machine_index, rest[0] ? "No one by that name, or more than one" : "Say who: !kick <name>");
			return TRUE;
		}
		if (game->players[about].machine_index == machine_index)
		{
			vote_tell(machine_index, "You can't vote yourself out");
			return TRUE;
		}
	}
	csmemset(may_vote, 0, sizeof(may_vote));
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		may_vote[index] = slot_may_vote(game, index) ? 1 : 0;
		server_votes.machines[index] = may_vote[index] ? game->players[index].machine_index : NONE;
	}
	csmemset(&settings, 0, sizeof(settings));
	settings.kind = _vote_rules_yes_no;
	settings.seconds = server_votes.seconds;
	settings.pass_percent = server_votes.percent;
	settings.minimum_players = server_votes.minimum_players;
	posix_random_bytes(&seed, sizeof(seed));
	if (!vote_rules_start(&server_votes.vote, &settings, may_vote, (int)about, seed, now))
	{
		snprintf(text, sizeof(text), "A vote needs %d Chupathingy players", server_votes.minimum_players);
		vote_tell(machine_index, text);
		return TRUE;
	}
	server_votes.kind = kind;
	server_votes.reminded = FALSE;
	snprintf(server_votes.starter, sizeof(server_votes.starter), "%s", name);
	server_votes.about_machine = about != NONE ? game->players[about].machine_index : NONE;
	if (about != NONE)
		slot_name(game, about, server_votes.about_name, sizeof(server_votes.about_name));
	else
		server_votes.about_name[0] = 0;
	if (VALID_INDEX(machine_index, HALO_PORT_MAXIMUM_NETWORK_MACHINES))
		server_votes.started[machine_index] = now ? now : 1;
	(void)vote_rules_cast(&server_votes.vote, (int)slot, VOTE_RULES_YES);
	if (kind == _vote_kick)
	{
		snprintf(text, sizeof(text), "%s wants to kick %s. Say !yes or !no (%ds)", name, server_votes.about_name,
			server_votes.seconds);
	}
	else
	{
		snprintf(text, sizeof(text), "%s wants to %s. Say !yes or !no (%ds)", name,
			kind == _vote_shuffle ? "shuffle the teams" : "end the game", server_votes.seconds);
	}
	say(text);
	server_audit("chat", name, SERVER_ROLE_NONE, "vote_start", kind_words[kind] + 1,
		server_votes.about_name[0] ? server_votes.about_name : NULL, TRUE, NULL);
	return TRUE;
}

/* ---------- the vote on the next game */

/* a game's names as players know them: the map's ("Blood Gulch") and the
game type's ("team_slayer" as "Team Slayer") */
static void game_names(
	char const *map_path,
	char const *name,
	char *map,
	long map_size,
	char *variant,
	long variant_size)
{
	boolean word_start = TRUE;
	long index;

	(void)browser_screen_map_name(map_path, map, map_size);
	if (!_stricmp(name, "ctf"))
		name = "CTF";
	else if (!_stricmp(name, "koth"))
		name = "King of the Hill";
	for (index = 0; name[index] && index < variant_size - 1; index++)
	{
		char character = name[index] == '_' ? ' ' : name[index];

		variant[index] = word_start ? (char)toupper((unsigned char)character) : character;
		word_start = character == ' ';
	}
	variant[index] = 0;
}

/* a playlist game's names (game_names) */
static void entry_names(
	long entry,
	char *map,
	long map_size,
	char *variant,
	long variant_size)
{
	game_names(dedicated_playlist_map(entry), dedicated_playlist_variant(entry), map, map_size, variant, variant_size);
}

/* the choices said to everyone, one line each */
static void ballot_say_choices(
	void)
{
	char text[TEXT_SIZE];
	char map[64];
	char variant[DEDICATED_VARIANT_SIZE];
	int choice;

	snprintf(text, sizeof(text), "Vote for the next game (%ds):", server_votes.ballot.seconds);
	say(text);
	for (choice = 0; choice < server_votes.ballot.dealt_count; choice++)
	{
		entry_names(server_votes.ballot.pool[server_votes.ballot.dealt[choice]], map, sizeof(map), variant,
			sizeof(variant));
		snprintf(text, sizeof(text), "!%d %s, %s", choice + 1, map, variant);
		say(text);
	}
	if (server_votes.ballot.vote.dealt_again < server_votes.ballot.vote.settings.deals_again)
		say("!revote for new choices");
}

/* a fresh set dealt from the pool: none of the last set's while there are
enough others, never the game just played while there are others */
static void ballot_deal(
	int avoid)
{
	int previous[VOTE_RULES_MAXIMUM_CHOICES];
	int previous_count = server_votes.ballot.dealt_count;

	csmemcpy(previous, server_votes.ballot.dealt, sizeof(previous));
	server_votes.ballot.dealt_count = vote_rules_deal(&server_votes.ballot.vote, server_votes.ballot.pool_count, avoid,
		previous, previous_count, server_votes.ballot.dealt, server_votes.ballot.choices);
}

static void ballot_update(
	void)
{
	struct network_game *game = server_game();
	unsigned long now = system_milliseconds();
	enum vote_rules_result result;
	long index;

	if (server_votes.ballot.vote.state == _vote_rules_idle)
		return;
	if (!game)
	{
		vote_rules_stop(&server_votes.ballot.vote);
		return;
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		if (server_votes.ballot.vote.may_vote[index] && (!network_player_is_valid(&game->players[index]) ||
			game->players[index].machine_index != server_votes.ballot.machines[index]))
		{
			(void)vote_rules_leave(&server_votes.ballot.vote, (int)index);
		}
	}
	if (server_votes.ballot.vote.state != _vote_rules_voting)
		return;
	result = vote_rules_update(&server_votes.ballot.vote, now);
	if (result == _vote_rules_deal_again)
	{
		say("Revote: new choices");
		ballot_deal(VOTE_RULES_NONE);
		vote_rules_restart(&server_votes.ballot.vote, now);
		server_votes.ballot.vote.settings.choices = server_votes.ballot.dealt_count;
		ballot_say_choices();
	}
	else if (result == _vote_rules_winner && server_votes.ballot.vote.winner >= 0 &&
		server_votes.ballot.vote.winner < server_votes.ballot.dealt_count)
	{
		long entry = server_votes.ballot.pool[server_votes.ballot.dealt[server_votes.ballot.vote.winner]];
		char text[TEXT_SIZE];
		char map[64];
		char variant[DEDICATED_VARIANT_SIZE];
		int votes = vote_rules_count(&server_votes.ballot.vote, server_votes.ballot.vote.winner);

		entry_names(entry, map, sizeof(map), variant, sizeof(variant));
		snprintf(text, sizeof(text), "Next: %s, %s (%d vote%s)", map, variant, votes, votes == 1 ? "" : "s");
		say(text);
		dedicated_server_vote_next(entry);
	}
}

/* a ballot's chat line: !1 to !6 or !revote. FALSE when it's none */
static boolean ballot_chat_line(
	struct network_game *game,
	long machine_index,
	long slot,
	char const *text)
{
	char const *rest;
	int choice = VOTE_RULES_NONE;
	char said[TEXT_SIZE];

	if (line_word(text, "!revote", &rest))
		choice = VOTE_RULES_REVOTE;
	else if (text[0] == '!' && text[1] >= '1' && text[1] <= '6' && (!text[2] || text[2] == ' '))
		choice = text[1] - '1';
	else
		return FALSE;
	if (server_votes.ballot.vote.state != _vote_rules_voting)
		return FALSE;
	if (!slot_may_vote(game, slot))
	{
		vote_tell(machine_index, "Votes are for Chupathingy players");
		return TRUE;
	}
	/* (a player who came in during the report votes too) */
	if (!server_votes.ballot.vote.may_vote[slot] && vote_rules_join(&server_votes.ballot.vote, (int)slot))
		server_votes.ballot.machines[slot] = machine_index;
	if (choice != VOTE_RULES_REVOTE && choice >= server_votes.ballot.dealt_count)
	{
		vote_tell(machine_index, "That's not one of the choices");
		return TRUE;
	}
	if (!vote_rules_cast(&server_votes.ballot.vote, (int)slot, choice))
	{
		vote_tell(machine_index, choice == VOTE_RULES_REVOTE ? "No revotes left" : "That's not one of the choices");
		return TRUE;
	}
	if (choice == VOTE_RULES_REVOTE)
		snprintf(said, sizeof(said), "Voted to revote");
	else
	{
		char map[64];
		char variant[DEDICATED_VARIANT_SIZE];

		entry_names(server_votes.ballot.pool[server_votes.ballot.dealt[choice]], map, sizeof(map), variant,
			sizeof(variant));
		snprintf(said, sizeof(said), "Voted for %s, %s", map, variant);
	}
	vote_tell(machine_index, said);
	return TRUE;
}

void server_votes_postgame_begin(
	void)
{
	struct network_game *game = server_game();
	struct vote_rules_settings settings;
	unsigned char may_vote[VOTE_RULES_MAXIMUM_VOTERS];
	unsigned long seed = 0;
	long current = dedicated_playlist_entry();
	long count = dedicated_playlist_count();
	int avoid = VOTE_RULES_NONE;
	long entry;
	long index;

	vote_rules_stop(&server_votes.ballot.vote);
	server_votes.ballot.dealt_count = 0;
	if (!server_votes.ballot.on || !game)
		return;
	/* (the pool: the playlist's games the server can play now) */
	server_votes.ballot.pool_count = 0;
	for (entry = 0; entry < count && server_votes.ballot.pool_count < DEDICATED_MAXIMUM_ENTRIES; entry++)
	{
		char reason[160];

		if (!dedicated_server_can_play(dedicated_playlist_map(entry), dedicated_playlist_variant(entry), reason,
			sizeof(reason)))
		{
			continue;
		}
		if (entry == current)
			avoid = server_votes.ballot.pool_count;
		server_votes.ballot.pool[server_votes.ballot.pool_count++] = entry;
	}
	if (server_votes.ballot.pool_count < 2)
		return;
	csmemset(may_vote, 0, sizeof(may_vote));
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		may_vote[index] = slot_may_vote(game, index) ? 1 : 0;
		server_votes.ballot.machines[index] = may_vote[index] ? game->players[index].machine_index : NONE;
	}
	csmemset(&settings, 0, sizeof(settings));
	settings.kind = _vote_rules_ballot;
	settings.choices = server_votes.ballot.choices;
	settings.seconds = server_votes.ballot.seconds;
	settings.shown_seconds = BALLOT_SHOWN_SECONDS;
	settings.deals_again = server_votes.ballot.revotes;
	settings.pass_percent = 50;
	settings.minimum_players = 1;
	posix_random_bytes(&seed, sizeof(seed));
	if (!vote_rules_start(&server_votes.ballot.vote, &settings, may_vote, VOTE_RULES_NONE, seed, system_milliseconds()))
		return;
	ballot_deal(avoid);
	if (server_votes.ballot.dealt_count < 2)
	{
		vote_rules_stop(&server_votes.ballot.vote);
		return;
	}
	server_votes.ballot.vote.settings.choices = server_votes.ballot.dealt_count;
	ballot_say_choices();
}

void server_votes_postgame_end(
	void)
{
	vote_rules_stop(&server_votes.ballot.vote);
}

boolean server_votes_ballot_holds(
	void)
{
	return server_votes.ballot.vote.state == _vote_rules_voting ||
		(server_votes.ballot.vote.state == _vote_rules_decided &&
		!vote_rules_shown(&server_votes.ballot.vote, system_milliseconds()));
}

void server_votes_set_ballot(boolean on) { server_votes.ballot.on = on ? TRUE : FALSE; }
void server_votes_set_ballot_choices(int choices)
{
	server_votes.ballot.choices = PIN(choices, VOTE_RULES_MINIMUM_CHOICES, VOTE_RULES_MAXIMUM_CHOICES);
}
void server_votes_set_ballot_seconds(int seconds)
{
	server_votes.ballot.seconds = PIN(seconds, MINIMUM_BALLOT_SECONDS, MAXIMUM_BALLOT_SECONDS);
}
void server_votes_set_ballot_revotes(int revotes) { server_votes.ballot.revotes = PIN(revotes, 0, MAXIMUM_BALLOT_REVOTES); }
boolean server_votes_ballot(void) { return server_votes.ballot.on; }
int server_votes_ballot_choices(void) { return server_votes.ballot.choices; }
int server_votes_ballot_seconds(void) { return server_votes.ballot.seconds; }
int server_votes_ballot_revotes(void) { return server_votes.ballot.revotes; }

/* ---------- matchmaking's veto

Halo 3's on the 360 (networking/logic/life_cycle/
life_cycle_handler_matchmaking_prepare_map.cpp, request_next_game_and_map,
in the Halo 3 decomp at f0728e3): the hopper picks up to four games; the
first is shown with a countdown (network_configuration.cpp: 10 seconds),
and when more than half the players voted to veto it, the next replaces it;
a veto is offered while there is a next. Here the site sends the pick and
the next ones, the vetoes, the seconds and the share (51%: more than half,
up to 16 players), and a veto passes as soon as enough players voted */

static void veto_say_pick(
	void)
{
	char text[TEXT_SIZE];

	if (server_votes.veto.vote.dealt_again < server_votes.veto.vote.settings.deals_again)
	{
		snprintf(text, sizeof(text), "Next: %s, %s. Say !veto to veto it (%ds)", server_votes.veto.map,
			server_votes.veto.variant, server_votes.veto.vote.settings.seconds);
	}
	else
		snprintf(text, sizeof(text), "Next: %s, %s", server_votes.veto.map, server_votes.veto.variant);
	say(text);
}

static void veto_players(
	struct network_game *game,
	unsigned char *may_vote)
{
	long index;

	csmemset(may_vote, 0, VOTE_RULES_MAXIMUM_VOTERS);
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		may_vote[index] = slot_may_vote(game, index) ? 1 : 0;
		server_votes.veto.machines[index] = may_vote[index] ? game->players[index].machine_index : NONE;
	}
}

boolean server_votes_veto_start(
	char const *map,
	char const *variant,
	int vetoes,
	int seconds,
	int percent)
{
	struct network_game *game = server_game();
	struct vote_rules_settings settings;
	unsigned char may_vote[VOTE_RULES_MAXIMUM_VOTERS];
	unsigned long seed = 0;

	vote_rules_stop(&server_votes.veto.vote);
	if (!game || vetoes < 1)
		return FALSE;
	veto_players(game, may_vote);
	csmemset(&settings, 0, sizeof(settings));
	settings.kind = _vote_rules_veto;
	settings.choices = 1;
	settings.seconds = PIN(seconds, MINIMUM_BALLOT_SECONDS, MAXIMUM_BALLOT_SECONDS);
	settings.shown_seconds = 0;
	settings.deals_again = PIN(vetoes, 1, MAXIMUM_BALLOT_REVOTES);
	settings.pass_percent = PIN(percent, 1, 100);
	settings.minimum_players = 1;
	posix_random_bytes(&seed, sizeof(seed));
	if (!vote_rules_start(&server_votes.veto.vote, &settings, may_vote, VOTE_RULES_NONE, seed, system_milliseconds()))
		return FALSE;
	game_names(map, variant, server_votes.veto.map, sizeof(server_votes.veto.map), server_votes.veto.variant,
		sizeof(server_votes.veto.variant));
	veto_say_pick();
	return TRUE;
}

void server_votes_veto_next(
	char const *map,
	char const *variant)
{
	if (server_votes.veto.vote.state == _vote_rules_idle)
		return;
	game_names(map, variant, server_votes.veto.map, sizeof(server_votes.veto.map), server_votes.veto.variant,
		sizeof(server_votes.veto.variant));
	vote_rules_restart(&server_votes.veto.vote, system_milliseconds());
	veto_say_pick();
}

int server_votes_veto_result(
	void)
{
	struct network_game *game = server_game();
	enum vote_rules_result result;
	long index;

	if (server_votes.veto.vote.state == _vote_rules_idle)
		return SERVER_VOTES_VETO_NONE;
	if (server_votes.veto.vote.state == _vote_rules_voting && game)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
		{
			if (server_votes.veto.vote.may_vote[index] && (!network_player_is_valid(&game->players[index]) ||
				game->players[index].machine_index != server_votes.veto.machines[index]))
			{
				(void)vote_rules_leave(&server_votes.veto.vote, (int)index);
			}
		}
	}
	if (server_votes.veto.vote.state == _vote_rules_decided)
		return server_votes.veto.vote.result == _vote_rules_deal_again ? SERVER_VOTES_VETO_PASSED :
			SERVER_VOTES_VETO_STANDS;
	result = vote_rules_update(&server_votes.veto.vote, system_milliseconds());
	if (result == _vote_rules_deal_again)
	{
		char text[TEXT_SIZE];

		snprintf(text, sizeof(text), "Vetoed: %d of %d", vote_rules_count(&server_votes.veto.vote, VOTE_RULES_VETO),
			vote_rules_voters(&server_votes.veto.vote));
		say(text);
		return SERVER_VOTES_VETO_PASSED;
	}
	return result == _vote_rules_winner ? SERVER_VOTES_VETO_STANDS : SERVER_VOTES_VETO_RUNNING;
}

void server_votes_veto_stop(
	void)
{
	vote_rules_stop(&server_votes.veto.vote);
}

/* a veto's chat line: !veto. FALSE when it's not */
static boolean veto_chat_line(
	struct network_game *game,
	long machine_index,
	long slot,
	char const *text)
{
	char const *rest;
	char said[TEXT_SIZE];

	if (!line_word(text, "!veto", &rest) || server_votes.veto.vote.state != _vote_rules_voting)
		return FALSE;
	if (!slot_may_vote(game, slot))
	{
		vote_tell(machine_index, "Votes are for Chupathingy players");
		return TRUE;
	}
	if (!server_votes.veto.vote.may_vote[slot] && vote_rules_join(&server_votes.veto.vote, (int)slot))
		server_votes.veto.machines[slot] = machine_index;
	if (!vote_rules_cast(&server_votes.veto.vote, (int)slot, VOTE_RULES_VETO))
	{
		vote_tell(machine_index, "No vetoes left");
		return TRUE;
	}
	snprintf(said, sizeof(said), "Voted to veto (%d of %d needed)", vote_rules_count(&server_votes.veto.vote,
		VOTE_RULES_VETO), vote_rules_needed(&server_votes.veto.vote));
	vote_tell(machine_index, said);
	return TRUE;
}

/* ---------- public code */

boolean server_votes_chat_line(
	long machine_index,
	long slot,
	char const *name,
	char const *text)
{
	struct network_game *game = server_game();
	char const *rest;
	long kind;
	int choice;

	while (*text == ' ')
		text++;
	if (!game || text[0] != '!' || !VALID_INDEX(slot, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ||
		slot >= VOTE_RULES_MAXIMUM_VOTERS)
	{
		return FALSE;
	}
	if (ballot_chat_line(game, machine_index, slot, text) || veto_chat_line(game, machine_index, slot, text))
		return TRUE;
	for (kind = 0; kind < VOTE_KINDS; kind++)
	{
		if (line_word(text, kind_words[kind], &rest))
			break;
	}
	if (kind < VOTE_KINDS)
		choice = VOTE_RULES_NONE;
	else if (line_word(text, "!yes", &rest))
		choice = VOTE_RULES_YES;
	else if (line_word(text, "!no", &rest))
		choice = VOTE_RULES_NO;
	else
		return FALSE;
	/* (a vote's words on a server with every kind off are a chat line like
	any other) */
	if (!server_votes.kinds)
		return FALSE;
	if (!slot_may_vote(game, slot))
	{
		vote_tell(machine_index, "Votes are for Chupathingy players");
		return TRUE;
	}
	if (kind < VOTE_KINDS)
		return vote_start(game, machine_index, slot, name, (enum vote_kind)kind, rest);
	if (server_votes.vote.state != _vote_rules_voting)
	{
		vote_tell(machine_index, "No vote is running");
		return TRUE;
	}
	if (!vote_rules_cast(&server_votes.vote, (int)slot, choice))
	{
		vote_tell(machine_index, slot == server_votes.vote.about ? "This vote is about you" :
			"You joined after this vote started");
		return TRUE;
	}
	{
		char tally[48];
		char said[TEXT_SIZE];

		tally_text(tally, sizeof(tally));
		snprintf(said, sizeof(said), "Voted %s: %s", choice == VOTE_RULES_YES ? "yes" : "no", tally);
		vote_tell(machine_index, said);
	}
	return TRUE;
}

void server_votes_update(
	void)
{
	struct network_game *game = server_game();
	unsigned long now = system_milliseconds();
	enum vote_rules_result result;
	char text[TEXT_SIZE];
	char tally[48];
	long index;

	ballot_update();
	if (server_votes.vote.state != _vote_rules_voting)
		return;
	if (!game)
	{
		vote_rules_stop(&server_votes.vote);
		return;
	}
	/* (players who left, or whose slot is someone else's now, take their
	vote with them; a kick ends when its player left) */
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		boolean gone = !network_player_is_valid(&game->players[index]) ||
			(server_votes.machines[index] != NONE && game->players[index].machine_index != server_votes.machines[index]);

		if (index == server_votes.vote.about)
		{
			if (!network_player_is_valid(&game->players[index]) ||
				game->players[index].machine_index != server_votes.about_machine)
			{
				snprintf(text, sizeof(text), "Vote over: %s left", server_votes.about_name);
				say(text);
				vote_rules_stop(&server_votes.vote);
				return;
			}
			continue;
		}
		if (gone && server_votes.vote.may_vote[index])
		{
			(void)vote_rules_leave(&server_votes.vote, (int)index);
			server_votes.machines[index] = NONE;
		}
	}
	result = vote_rules_update(&server_votes.vote, now);
	tally_text(tally, sizeof(tally));
	if (result == _vote_rules_passed)
	{
		vote_passed();
		server_audit("chat", server_votes.starter, SERVER_ROLE_NONE, "vote_passed", kind_words[server_votes.kind] + 1,
			server_votes.about_name[0] ? server_votes.about_name : NULL, TRUE, tally);
		vote_rules_stop(&server_votes.vote);
	}
	else if (result == _vote_rules_failed)
	{
		snprintf(text, sizeof(text), "Vote failed: %s", tally);
		say(text);
		vote_rules_stop(&server_votes.vote);
	}
	else if (!server_votes.reminded && vote_rules_seconds_left(&server_votes.vote, now) <= REMINDER_SECONDS &&
		server_votes.seconds > 2 * REMINDER_SECONDS)
	{
		server_votes.reminded = TRUE;
		snprintf(text, sizeof(text), "%d seconds left to vote: %s", REMINDER_SECONDS, tally);
		say(text);
	}
}

void server_votes_set_kinds(
	int kinds)
{
	server_votes.kinds = kinds & SERVER_VOTES_ALL;
}

void server_votes_set_seconds(
	int seconds)
{
	server_votes.seconds = PIN(seconds, MINIMUM_SECONDS, MAXIMUM_SECONDS);
}

void server_votes_set_percent(
	int percent)
{
	server_votes.percent = PIN(percent, 1, 100);
}

void server_votes_set_minimum_players(
	int players)
{
	server_votes.minimum_players = PIN(players, 2, HALO_PORT_MAXIMUM_NETWORK_PLAYERS);
}

void server_votes_set_cooldown(
	int seconds)
{
	server_votes.cooldown = PIN(seconds, 0, MAXIMUM_COOLDOWN);
}

void server_votes_set_kick_ban_minutes(
	int minutes)
{
	server_votes.kick_ban_minutes = PIN(minutes, 0, MAXIMUM_KICK_BAN_MINUTES);
}

int server_votes_kinds(void) { return server_votes.kinds; }
int server_votes_seconds(void) { return server_votes.seconds; }
int server_votes_percent(void) { return server_votes.percent; }
int server_votes_minimum_players(void) { return server_votes.minimum_players; }
int server_votes_cooldown(void) { return server_votes.cooldown; }
int server_votes_kick_ban_minutes(void) { return server_votes.kick_ban_minutes; }

#endif
#endif
