/*
SHADOWRUN_NETWORK.C

The Shadowrun prototype's game type in a network game, in Shadowrun mode
only (include/shadowrun_network.h). The host sends its state ten times a
second to each client that agreed to shadowrun (SHADOWRUN_STATE): the
round (its phase and when it began, the rounds won, the teams' lives, the
artifact's taken and capture count) and each player's money, kills, magic
kills, deaths, flags and abilities (what it owns, its tech's levels, the
selected slot, essence, held essence, cooldown, Ghost and Spirit Animal,
and a count of its casts with the last one's slot, so a client plays the
cast's effect). A client sends its players' purchases, gifts, racks and
magic selections (SHADOWRUN_REQUEST), numbered, again every 200 ms until
the host's state says it has taken them; the host checks each as its own
buy menu would and applies it. Both are laid out here, little endian,
version 1 first.

State: version, flags (buy phase 0x01, between rounds 0x02, menus closed
0x04, game over 0x08, artifact taken 0x10, capturing 0x20; 0x40 and 0x80
unused), round (u16),
rounds won red/blue (u16 each), team lives red/blue (u8 each), phase
start and round start (game ticks, i32 each), capture count (i16), the
entries' count, then each entry (SHADOWRUN_NETWORK_ENTRY_SIZE): the
player's absolute index, flags (last defender 0x01, zombie 0x02, ghost
0x04, spirit animal 0x08, has a unit 0x10, gliding 0x20), money (i32), kills (u16),
magic kills (u16), deaths (u8), death round (i16), selected slot (u8),
abilities (u32, a bit each), tech levels (16 x u8), essence (u16, x256),
held essence (u8), cooldown (u8), casts (u8), the last cast's slot (u8),
the player's last request taken (u16). After the entries, added later
and read only when there, two tails in this order:
- each entry's race (u8 each, the entries' order; every race is below
  0x53, 'S');
- the host's options (shadowrun_mode.c, SHADOWRUN_OPTIONS_SIZE bytes,
  starting 'S', 'O', 1): its HUD, wheel and buy menu styles, its option
  flags and numbers, and its version (shadowrun.version), which a client
  plays from its next map (the only place the version is said; the state's
  flags 0x40 and 0x80 are unused, zero).
A reader that knows neither checks only that the entries fit and passes
the rest over; one that knows the races alone reads its count of bytes
after the entries and passes the options over; one that knows the options
alone looks for 'S', 'O' right after the entries and, finding a race
there, goes without them (with no entries it finds and reads them). The options
also come alone, as the whole datagram, once a second from a host's
lobby, so a joining player has them before the map loads.

The spells' scenery (Strangle's thorns, Tree of Life's trees: scenery,
which the netcode does not send) comes in its own datagrams on the same
message with the state, from the host's places for them
(shadowrun_abilities.h): 'S', 'W', 1, the first place and the place after
the last that it speaks for (u8 each), its count (u8), then each standing
(SHADOWRUN_NETWORK_SCENERY_SIZE): its place (u8), definition (i32), x y z,
its forward's i and j and its scale (f32 each). A client makes, moves,
sizes and deletes its own copies to match, every place in the range not
named having none; a reader that knows none of it finds no version 1 and
passes it over, as it does the options alone.

Request: version, count, then each (8 bytes): number (u16), the player's
absolute index (u8), kind (u8: shadowrun_network.h), argument (i32: a
buy menu item's index, a teammate's absolute index, a slot).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_network.h"
#include "shadowrun_abilities.h"
#include "shadowrun_buy_menu.h"
#include "shadowrun_content.h"
#include "interface/hud_messaging.h"

#include <stdio.h>
#ifdef HALO_GAME_BROWSER
#include "../../../../linux/src/delta_wire.h"
#include "../../../../linux/src/delta_peer.h"
#include "shadowrun_console_link.h"
#endif

#include <string.h>

boolean network_game_distributed_client(void);
unsigned long system_milliseconds(void);
boolean game_engine_running(void);

enum
{
	SHADOWRUN_NETWORK_VERSION = 1,
	SHADOWRUN_NETWORK_HEADER_SIZE = 21,
	SHADOWRUN_NETWORK_ENTRY_SIZE = 42,
	SHADOWRUN_NETWORK_REQUEST_SIZE = 8,
	SHADOWRUN_NETWORK_SCENERY_HEADER_SIZE = 6,
	SHADOWRUN_NETWORK_SCENERY_SIZE = 29,
	/* (the most of either a datagram holds) */
	SHADOWRUN_NETWORK_PAYLOAD = 1188,
	SHADOWRUN_NETWORK_STATE_TICKS = 3,
	SHADOWRUN_NETWORK_RESEND_TICKS = 6,
	MAXIMUM_SHADOWRUN_PENDING_REQUESTS = 32,
	MAXIMUM_SHADOWRUN_NETWORK_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
};

static struct
{
	/* (the host) each player's last request taken */
	word taken[MAXIMUM_SHADOWRUN_NETWORK_PLAYERS];
	boolean taken_any[MAXIMUM_SHADOWRUN_NETWORK_PLAYERS];
	/* (a client) its requests not yet seen taken */
	struct
	{
		boolean used;
		word number;
		byte player;
		byte kind;
		long argument;
	} pending[MAXIMUM_SHADOWRUN_PENDING_REQUESTS];
	word next_number;
	long last_send_time;
	/* (a client) the host's state heard (a log line the first time) */
	boolean state_heard;
	long states;
	long requests_taken;
} shadowrun_network;

/* ---------- bytes */

static void put16(byte *at, long value) { at[0] = (byte)value; at[1] = (byte)(value >> 8); }
static void put32(byte *at, long value)
{
	at[0] = (byte)value; at[1] = (byte)(value >> 8); at[2] = (byte)(value >> 16); at[3] = (byte)(value >> 24);
}
static long get16u(byte const *at) { return (long)(at[0] | (at[1] << 8)); }
static long get16s(byte const *at) { return (long)(short)(word)(at[0] | (at[1] << 8)); }
static long get32(byte const *at)
{
	return (long)(int)((unsigned)at[0] | ((unsigned)at[1] << 8) | ((unsigned)at[2] << 16) | ((unsigned)at[3] << 24));
}

/* the player of an absolute index, NONE when none */
static long shadowrun_network_player_index(
	long absolute_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == absolute_index)
			return iterator.datum_index;
	}
	return NONE;
}

/* ---------- the host */

static int shadowrun_network_write_entry(
	byte *at,
	long player_index)
{
	struct shadowrun_network_player round_player;
	struct shadowrun_network_abilities abilities;
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	boolean has_unit;
	byte flags = 0;
	long tech;

	if (!VALID_INDEX(absolute_index, MAXIMUM_SHADOWRUN_NETWORK_PLAYERS) ||
		!game_engine_shadowrun_network_player(player_index, &round_player))
	{
		return 0;
	}
	csmemset(&abilities, 0, sizeof(abilities));
	has_unit = shadowrun_abilities_network(player_index, &abilities);
	if (round_player.last_survivor) flags |= 0x01;
	if (round_player.zombie) flags |= 0x02;
	if (abilities.ghost) flags |= 0x04;
	if (abilities.spirit_animal) flags |= 0x08;
	if (has_unit) flags |= 0x10;
	if (abilities.gliding) flags |= 0x20;
	at[0] = (byte)absolute_index;
	at[1] = flags;
	put32(at + 2, round_player.money);
	put16(at + 6, PIN(round_player.kills, 0, 0xFFFF));
	put16(at + 8, PIN(round_player.magic_kills, 0, 0xFFFF));
	at[10] = (byte)PIN(round_player.deaths, 0, 0xFF);
	put16(at + 11, PIN(round_player.death_round, -32768, 32767));
	at[13] = (byte)PIN(abilities.selected_slot, 0, 0xFF);
	put32(at + 14, (long)abilities.charges);
	for (tech = 0; tech < 16; tech++)
		at[18 + tech] = abilities.tech[tech];
	put16(at + 34, (long)PIN(abilities.essence * 256.0f, 0.0f, 65535.0f));
	at[36] = (byte)PIN(abilities.essence_held, 0, 0xFF);
	at[37] = (byte)PIN(abilities.cooldown, 0, 0xFF);
	at[38] = (byte)abilities.casts;
	at[39] = (byte)PIN(abilities.cast_slot, 0, 0xFF);
	put16(at + 40, shadowrun_network.taken[absolute_index]);
	return SHADOWRUN_NETWORK_ENTRY_SIZE;
}

#ifdef HALO_GAME_BROWSER

/* (a real's bits, little endian) */
static void putreal(byte *at, real value)
{
	unsigned int bits;

	csmemcpy(&bits, &value, sizeof(bits));
	put32(at, (long)bits);
}

static real getreal(byte const *at)
{
	unsigned int bits = (unsigned int)get32(at);
	real value;

	csmemcpy(&value, &bits, sizeof(value));
	return value;
}

/* (the messages' ways: Delta Peer's, or the console link's. A client's
requests go over Delta Peer where its host agreed to shadowrun, else over
the link to a console host (shadowrun_console_link.c); a host's state goes
over Delta Peer, or the link alone in the test of a console host) */
static int shadowrun_network_carry_clients(
	void)
{
	return shadowrun_network_console_host() ? shadowrun_console_link_clients() : delta_peer_game_shadowrun_clients();
}

static int shadowrun_network_carry_state(
	byte const *bytes,
	int size)
{
	return shadowrun_network_console_host() ? shadowrun_console_link_send_state(bytes, size) :
		delta_peer_game_send_shadowrun_state(-1, bytes, size);
}

static int shadowrun_network_carry_request(
	byte const *bytes,
	int size)
{
	return delta_peer_game_shadowrun_ready() ? delta_peer_game_send_shadowrun_request(bytes, size) :
		shadowrun_console_link_send_request(bytes, size);
}

/* after a state's entries: each entry's race, then the host's options */
static int shadowrun_network_write_tails(
	byte *at,
	byte const *races,
	int count)
{
	csmemcpy(at, races, count);
	return count + shadowrun_mode_host_options_write(at + count);
}

static void shadowrun_network_send_state(
	void)
{
	struct shadowrun_network_round round;
	byte message[SHADOWRUN_NETWORK_PAYLOAD];
	byte races[SHADOWRUN_NETWORK_PAYLOAD / SHADOWRUN_NETWORK_ENTRY_SIZE + 1];
	struct data_iterator iterator;
	struct player_datum *player;
	int size, count = 0;
	byte flags = 0;

	if (!player_data || !shadowrun_network_carry_clients())
		return;
	game_engine_shadowrun_network_round(&round);
	if (round.buy_phase) flags |= 0x01;
	if (round.between_rounds) flags |= 0x02;
	if (round.buy_menus_closed) flags |= 0x04;
	if (round.game_over) flags |= 0x08;
	if (round.artifact_taken) flags |= 0x10;
	if (round.capturing) flags |= 0x20;
	message[0] = SHADOWRUN_NETWORK_VERSION;
	message[1] = flags;
	put16(message + 2, PIN(round.round, 0, 0xFFFF));
	put16(message + 4, PIN(round.team_rounds[0], 0, 0xFFFF));
	put16(message + 6, PIN(round.team_rounds[1], 0, 0xFFFF));
	message[8] = (byte)PIN(round.team_lives[0], 0, 0xFF);
	message[9] = (byte)PIN(round.team_lives[1], 0, 0xFF);
	put32(message + 10, round.phase_start_time);
	put32(message + 14, round.round_start_time);
	put16(message + 18, PIN(round.capture_ticks, -32768, 32767));
	size = SHADOWRUN_NETWORK_HEADER_SIZE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		int written;

		/* (room for the entry, every entry's race and the host's options
		after them) */
		if (size + SHADOWRUN_NETWORK_ENTRY_SIZE + count + 1 + shadowrun_mode_host_options_size() >
			SHADOWRUN_NETWORK_PAYLOAD)
		{
			/* (a full datagram: the rest in the next, with the same round;
			each with the host's options after its entries) */
			message[20] = (byte)count;
			size += shadowrun_network_write_tails(message + size, races, count);
			shadowrun_network_carry_state(message, size);
			size = SHADOWRUN_NETWORK_HEADER_SIZE;
			count = 0;
		}
		written = shadowrun_network_write_entry(message + size, iterator.datum_index);
		if (written)
		{
			size += written;
			races[count] = (byte)PIN(shadowrun_abilities_race(iterator.datum_index), 0, 0xFF);
			count++;
		}
	}
	message[20] = (byte)count;
	size += shadowrun_network_write_tails(message + size, races, count);
	shadowrun_network_carry_state(message, size);
}

/* the spells' scenery standing, by its places, as many datagrams as it
takes, each speaking for its range of places */
static void shadowrun_network_send_scenery(
	void)
{
	byte message[SHADOWRUN_NETWORK_PAYLOAD];
	long index = 0;

	if (!shadowrun_network_carry_clients())
		return;
	while (index < MAXIMUM_SHADOWRUN_SPELL_SCENERY)
	{
		int size = SHADOWRUN_NETWORK_SCENERY_HEADER_SIZE;
		long first = index, count = 0;

		for (; index < MAXIMUM_SHADOWRUN_SPELL_SCENERY && size + SHADOWRUN_NETWORK_SCENERY_SIZE <= SHADOWRUN_NETWORK_PAYLOAD &&
			count < 0xFF; index++)
		{
			struct shadowrun_spell_scenery scenery;
			byte *at = message + size;

			if (!shadowrun_abilities_spell_scenery(index, &scenery))
				continue;
			at[0] = (byte)index;
			put32(at + 1, scenery.definition_index);
			putreal(at + 5, scenery.position.x);
			putreal(at + 9, scenery.position.y);
			putreal(at + 13, scenery.position.z);
			putreal(at + 17, scenery.forward_i);
			putreal(at + 21, scenery.forward_j);
			putreal(at + 25, scenery.scale);
			size += SHADOWRUN_NETWORK_SCENERY_SIZE;
			count++;
		}
		message[0] = 'S';
		message[1] = 'W';
		message[2] = 1;
		message[3] = (byte)first;
		message[4] = (byte)index;
		message[5] = (byte)count;
		shadowrun_network_carry_state(message, size);
	}
}

/* (a client) the host's word on a range of the spells' scenery */
static void shadowrun_network_client_scenery(
	unsigned char const *bytes,
	int size)
{
	boolean named[MAXIMUM_SHADOWRUN_SPELL_SCENERY];
	long first, end, count, entry, index;

	if (size < SHADOWRUN_NETWORK_SCENERY_HEADER_SIZE || bytes[2] != 1)
		return;
	first = bytes[3];
	end = bytes[4];
	count = bytes[5];
	if (first >= end || end > MAXIMUM_SHADOWRUN_SPELL_SCENERY ||
		size < SHADOWRUN_NETWORK_SCENERY_HEADER_SIZE + count * SHADOWRUN_NETWORK_SCENERY_SIZE)
	{
		return;
	}
	csmemset(named, 0, sizeof(named));
	for (entry = 0; entry < count; entry++)
	{
		unsigned char const *at = bytes + SHADOWRUN_NETWORK_SCENERY_HEADER_SIZE + entry * SHADOWRUN_NETWORK_SCENERY_SIZE;
		struct shadowrun_spell_scenery scenery;

		index = at[0];
		if (index < first || index >= end)
			continue;
		scenery.definition_index = get32(at + 1);
		scenery.position.x = getreal(at + 5);
		scenery.position.y = getreal(at + 9);
		scenery.position.z = getreal(at + 13);
		scenery.forward_i = getreal(at + 17);
		scenery.forward_j = getreal(at + 21);
		scenery.scale = getreal(at + 25);
		named[index] = TRUE;
		shadowrun_abilities_network_set_spell_scenery(index, &scenery);
	}
	for (index = first; index < end; index++)
	{
		if (!named[index])
			shadowrun_abilities_network_set_spell_scenery(index, NULL);
	}
}

/* a machine's requests: each of its own players' newer than the last
taken, applied as its own menu would */
static void shadowrun_network_host_request(
	void *context,
	int machine_index,
	unsigned char const *bytes,
	int size)
{
	long count, index;

	(void)context;
	if (!shadowrun_mode_active() || network_game_distributed_client() || size < 2 ||
		bytes[0] != SHADOWRUN_NETWORK_VERSION)
	{
		return;
	}
	count = bytes[1];
	if (size < 2 + count * SHADOWRUN_NETWORK_REQUEST_SIZE)
		return;
	for (index = 0; index < count; index++)
	{
		byte const *at = bytes + 2 + index * SHADOWRUN_NETWORK_REQUEST_SIZE;
		word number = (word)get16u(at);
		long absolute_index = at[2];
		long kind = at[3];
		long argument = get32(at + 4);
		long player_index = shadowrun_network_player_index(absolute_index);
		boolean done = FALSE;

		if (player_index == NONE ||
			(long)player_get(player_index)->network_player_data.machine_index != machine_index)
		{
			continue;
		}
		/* (taken already: a request sent again) */
		if (shadowrun_network.taken_any[absolute_index] &&
			(short)(word)(number - shadowrun_network.taken[absolute_index]) <= 0)
		{
			continue;
		}
		shadowrun_network.taken[absolute_index] = number;
		shadowrun_network.taken_any[absolute_index] = TRUE;
		switch (kind)
		{
		case _shadowrun_request_buy:
			done = shadowrun_buy_menu_apply_item(player_index, argument);
			break;
		case _shadowrun_request_gift:
			done = shadowrun_buy_menu_apply_gift(player_index, shadowrun_network_player_index(argument));
			break;
		case _shadowrun_request_rack:
			done = shadowrun_buy_menu_apply_rack(player_index);
			break;
		case _shadowrun_request_select:
			shadowrun_abilities_select(player_index, argument);
			done = shadowrun_abilities_selected(player_index) == argument;
			break;
		case _shadowrun_request_race:
			done = shadowrun_abilities_set_race(player_index, argument);
			break;
		}
		/* (a line a second per machine at most, with how many it held back:
		a datagram may carry many requests) */
		{
			static long last_logged[256];
			static long held_back[256];
			long now = game_time_get();
			long slot = machine_index & 0xFF;

			if (last_logged[slot] > now)
				last_logged[slot] = 0;
			if (!last_logged[slot] || now >= last_logged[slot] + 30)
			{
				shadowrun_mode_log("network: machine %d asks for player %08lX: request %u kind %ld (%ld): %s (%ld more not logged)",
					machine_index, (unsigned long)player_index, (unsigned)number, kind, argument, done ? "done" : "refused",
					held_back[slot]);
				last_logged[slot] = now ? now : 1;
				held_back[slot] = 0;
			}
			else
				held_back[slot]++;
		}
	}
}

/* ---------- a client */

/* the host's version of the game (shadowrun.version, from its options),
played here from the next map on where this machine's differs: the tags
of a map are merged as it loads (shadowrun_content.c). Heard in the
host's lobby, the map loads as the host's already. Said once on the HUD,
when the round is in play: a client first hears the state as the map
loads, before its HUD shows messages */
static wchar_t shadowrun_network_version_message[HUD_MESSAGE_MAXIMUM_LENGTH + 1];

static void shadowrun_network_host_version(
	short version)
{
	static short told = NONE;
	short played = shadowrun_content_version_played();
	char const *name = version == _shadowrun_version_complete ? "Complete" : version == _shadowrun_version_r6 ? "R6" :
		shadowrun_mode_version_name(version);
	char text[HUD_MESSAGE_MAXIMUM_LENGTH + 1];
	int index;

	if (version == NONE)
		return;
	shadowrun_mode_set_host_version(version);
	if (played == NONE || told == version || (played == version && version == shadowrun_mode_own_version()))
		return;
	told = version;
	if (played == version)
	{
		shadowrun_mode_log("network: the host plays version %s (this machine's is %s), as this map loaded",
			shadowrun_mode_version_name(version), shadowrun_mode_version_name(shadowrun_mode_own_version()));
		snprintf(text, sizeof(text), "Host plays Shadowrun %s", name);
	}
	else
	{
		shadowrun_mode_log("network: the host plays version %s, this map loaded as %s: the host's from the next map",
			shadowrun_mode_version_name(version), shadowrun_mode_version_name(played));
		snprintf(text, sizeof(text), "Host plays Shadowrun %s: yours from next map", name);
	}
	for (index = 0; text[index]; index++)
		shadowrun_network_version_message[index] = (wchar_t)(unsigned char)text[index];
	shadowrun_network_version_message[index] = 0;
}

static void shadowrun_network_version_message_show(
	struct shadowrun_network_round const *round)
{
	short local_player_index;

	if (!shadowrun_network_version_message[0] || round->buy_phase || round->between_rounds || round->game_over)
		return;
	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		hud_print_message(local_player_index, shadowrun_network_version_message);
	shadowrun_network_version_message[0] = 0;
	shadowrun_mode_log("network: the host's version told on the screen");
}

static void shadowrun_network_client_state(
	void *context,
	unsigned char const *bytes,
	int size)
{
	struct shadowrun_network_round round;
	unsigned char const *tail;
	unsigned char const *races;
	int tail_size;
	long count, index;

	(void)context;
	/* (the spells' scenery) */
	if (shadowrun_mode_active() && size >= 3 && bytes[0] == 'S' && bytes[1] == 'W')
	{
		if (network_game_distributed_client() && player_data)
			shadowrun_network_client_scenery(bytes, size);
		return;
	}
	/* (the host's options alone, from its lobby: shadowrun_mode.c) */
	if (shadowrun_mode_active() && size >= 2 && bytes[0] == 'S' && bytes[1] == 'O')
	{
		shadowrun_mode_host_options_read(bytes, size);
		shadowrun_network_host_version(shadowrun_mode_host_options_version());
		return;
	}
	if (!shadowrun_mode_active() || !network_game_distributed_client() || !player_data ||
		size < SHADOWRUN_NETWORK_HEADER_SIZE || bytes[0] != SHADOWRUN_NETWORK_VERSION)
	{
		return;
	}
	count = bytes[20];
	if (size < SHADOWRUN_NETWORK_HEADER_SIZE + count * SHADOWRUN_NETWORK_ENTRY_SIZE)
		return;
	csmemset(&round, 0, sizeof(round));
	round.buy_phase = (bytes[1] & 0x01) != 0;
	round.between_rounds = (bytes[1] & 0x02) != 0;
	round.buy_menus_closed = (bytes[1] & 0x04) != 0;
	round.game_over = (bytes[1] & 0x08) != 0;
	round.artifact_taken = (bytes[1] & 0x10) != 0;
	round.capturing = (bytes[1] & 0x20) != 0;
	round.round = get16u(bytes + 2);
	round.team_rounds[0] = get16u(bytes + 4);
	round.team_rounds[1] = get16u(bytes + 6);
	round.team_lives[0] = bytes[8];
	round.team_lives[1] = bytes[9];
	round.phase_start_time = get32(bytes + 10);
	round.round_start_time = get32(bytes + 14);
	round.capture_ticks = get16s(bytes + 18);
	game_engine_shadowrun_network_set_round(&round);
	/* (the tails after the entries, from a host that sends them: the races,
	then the options; a host with the options alone sends them right after
	the entries, and no race is a byte as large as their 'S') */
	tail = bytes + SHADOWRUN_NETWORK_HEADER_SIZE + count * SHADOWRUN_NETWORK_ENTRY_SIZE;
	tail_size = (int)(size - SHADOWRUN_NETWORK_HEADER_SIZE - count * SHADOWRUN_NETWORK_ENTRY_SIZE);
	races = NULL;
	if (tail_size >= 2 && tail[0] == 'S' && tail[1] == 'O')
		shadowrun_mode_host_options_read(tail, tail_size);
	else if (tail_size >= count)
	{
		races = count ? tail : NULL;
		shadowrun_mode_host_options_read(tail + count, tail_size - (int)count);
	}
	shadowrun_network_host_version(shadowrun_mode_host_options_version());
	shadowrun_network_version_message_show(&round);
	for (index = 0; index < count; index++)
	{
		byte const *at = bytes + SHADOWRUN_NETWORK_HEADER_SIZE + index * SHADOWRUN_NETWORK_ENTRY_SIZE;
		long player_index = shadowrun_network_player_index(at[0]);
		struct shadowrun_network_player round_player;
		struct shadowrun_network_abilities abilities;
		word taken = (word)get16u(at + 40);
		boolean selection_pending = FALSE;
		long pending, tech;

		if (player_index == NONE)
			continue;
		/* (its requests the host has taken are done) */
		for (pending = 0; pending < MAXIMUM_SHADOWRUN_PENDING_REQUESTS; pending++)
		{
			if (!shadowrun_network.pending[pending].used || shadowrun_network.pending[pending].player != at[0])
				continue;
			if ((short)(word)(shadowrun_network.pending[pending].number - taken) <= 0)
			{
				shadowrun_network.pending[pending].used = FALSE;
				shadowrun_network.requests_taken++;
			}
			else if (shadowrun_network.pending[pending].kind == _shadowrun_request_select)
				selection_pending = TRUE;
		}
		round_player.last_survivor = (at[1] & 0x01) != 0;
		round_player.zombie = (at[1] & 0x02) != 0;
		round_player.money = get32(at + 2);
		round_player.kills = get16u(at + 6);
		round_player.magic_kills = get16u(at + 8);
		round_player.deaths = at[10];
		round_player.death_round = get16s(at + 11);
		game_engine_shadowrun_network_set_player(player_index, &round_player);
		if (!(at[1] & 0x10))
			continue;
		abilities.ghost = (at[1] & 0x04) != 0;
		abilities.spirit_animal = (at[1] & 0x08) != 0;
		abilities.gliding = (at[1] & 0x20) != 0;
		abilities.selected_slot = at[13];
		abilities.charges = (unsigned long)(unsigned)get32(at + 14);
		for (tech = 0; tech < 16; tech++)
			abilities.tech[tech] = at[18 + tech];
		abilities.essence = (real)get16u(at + 34) / 256.0f;
		abilities.essence_held = at[36];
		abilities.cooldown = at[37];
		abilities.casts = at[38];
		abilities.cast_slot = at[39];
		shadowrun_abilities_network_set(player_index, &abilities, selection_pending);
		/* (its race, when its host sends them) */
		if (races)
			shadowrun_abilities_network_set_race(player_index, races[index]);
	}
	shadowrun_network.states++;
	if (!shadowrun_network.state_heard)
	{
		shadowrun_network.state_heard = TRUE;
		shadowrun_mode_log("network: the host's state heard (round %ld, %ld players)", round.round + 1, count);
	}
}

static void shadowrun_network_send_requests(
	void)
{
	byte message[2 + MAXIMUM_SHADOWRUN_PENDING_REQUESTS * SHADOWRUN_NETWORK_REQUEST_SIZE];
	long order[MAXIMUM_SHADOWRUN_PENDING_REQUESTS];
	long count = 0, index, used = 0;

	/* (in the order they were asked: the host takes a player's newer only) */
	for (index = 0; index < MAXIMUM_SHADOWRUN_PENDING_REQUESTS; index++)
	{
		long at;

		if (!shadowrun_network.pending[index].used)
			continue;
		for (at = used; at > 0 && (short)(word)(shadowrun_network.pending[order[at - 1]].number -
			shadowrun_network.pending[index].number) > 0; at--)
		{
			order[at] = order[at - 1];
		}
		order[at] = index;
		used++;
	}
	for (count = 0; count < used; count++)
	{
		byte *at = message + 2 + count * SHADOWRUN_NETWORK_REQUEST_SIZE;

		index = order[count];
		put16(at, shadowrun_network.pending[index].number);
		at[2] = shadowrun_network.pending[index].player;
		at[3] = shadowrun_network.pending[index].kind;
		put32(at + 4, shadowrun_network.pending[index].argument);
	}
	if (!count)
		return;
	message[0] = SHADOWRUN_NETWORK_VERSION;
	message[1] = (byte)count;
	shadowrun_network_carry_request(message, (int)(2 + count * SHADOWRUN_NETWORK_REQUEST_SIZE));
	shadowrun_network.last_send_time = game_time_get();
}

static struct delta_peer_shadowrun const shadowrun_network_handlers =
{
	NULL, shadowrun_network_client_state, shadowrun_network_host_request
};

static void shadowrun_network_link_state(
	unsigned char const *bytes,
	int size)
{
	shadowrun_network_client_state(NULL, bytes, size);
}

static void shadowrun_network_link_request(
	int machine_index,
	unsigned char const *bytes,
	int size)
{
	shadowrun_network_host_request(NULL, machine_index, bytes, size);
}

static struct shadowrun_console_link_handlers const shadowrun_network_link_handlers =
{
	shadowrun_network_link_state, shadowrun_network_link_request
};
#endif

/* ---------- public code */

void shadowrun_network_register(
	void)
{
#ifdef HALO_GAME_BROWSER
	static boolean registered = FALSE;

	if (registered || !shadowrun_mode_active())
		return;
	registered = TRUE;
	delta_peer_game_set_shadowrun(&shadowrun_network_handlers);
	shadowrun_console_link_set(&shadowrun_network_link_handlers);
	shadowrun_mode_log("network: its Delta Peer messages offered (shadowrun)");
#endif
}

/* the test of a console host (debug.shadowrun_console_host): a desktop host
in Shadowrun mode plays as the Xbox Shadowrun build does, its state and options
over the console link alone and no machine dropped for lacking Delta Peer's
shadowrun. Run it with network.protocol "opence", so its game says nothing
of Delta, as a console's */
boolean shadowrun_network_console_host(
	void)
{
#ifdef HALO_GAME_BROWSER
	boolean config_boolean(char const *name);

	return shadowrun_mode_active() && config_boolean("debug.shadowrun_console_host");
#else
	return FALSE;
#endif
}

/* each frame, a client's: its host's address and its machine's index, while
it is in a game whose host said nothing of Delta. Only in Shadowrun mode: a
host in the mode that speaks no Delta is a console's, so the game type's
messages go over the console link (shadowrun_console_link.c) */
void shadowrun_network_console_link_client_frame(
	boolean joined,
	unsigned long host_address,
	long machine_index)
{
#ifdef HALO_GAME_BROWSER
	static boolean said;
	boolean on = joined && shadowrun_mode_active();

	shadowrun_console_link_client_frame(on, host_address, (int)machine_index);
	if (on && !said && shadowrun_console_link_client_joined())
		shadowrun_mode_log("network: the host speaks no Delta: the console link (port 5161) carries the game type");
	said = on && shadowrun_console_link_client_joined();
#else
	(void)joined;
	(void)host_address;
	(void)machine_index;
#endif
}

/* each frame, the host's in the test of a console host: its joined
machines, by index, with each one's address */
void shadowrun_network_console_link_host_frame(
	unsigned char const *machine_indices,
	unsigned long const *addresses,
	int count)
{
#ifdef HALO_GAME_BROWSER
	if (shadowrun_network_console_host())
		shadowrun_console_link_host_frame(machine_indices, addresses, count);
#else
	(void)machine_indices;
	(void)addresses;
	(void)count;
#endif
}

/* each frame: a host outside its game (its lobby, loading) says its
options to its clients each second, so the map they load next is its
version (in a game they go after its state) */
void shadowrun_network_frame(
	void)
{
#ifdef HALO_GAME_BROWSER
	static unsigned long last_time;
	unsigned long now = system_milliseconds();
	byte message[64];

	if (!shadowrun_mode_active() || !global_network_game_server_get() ||
		(game_in_progress() && game_engine_running()) || now - last_time < 1000)
	{
		return;
	}
	last_time = now;
	{
		static boolean said;
		int sent = 0;

		if (shadowrun_network_carry_clients())
			sent = shadowrun_network_carry_state(message, shadowrun_mode_host_options_write(message));
		if (sent && !said)
		{
			said = TRUE;
			shadowrun_mode_log("network: the host's options said in its lobby (%d clients)", sent);
		}
	}
#endif
}

void shadowrun_network_reset(
	void)
{
	csmemset(&shadowrun_network, 0, sizeof(shadowrun_network));
	shadowrun_network.last_send_time = NONE;
}

boolean shadowrun_network_client(
	void)
{
	return shadowrun_mode_active() && network_game_distributed_client();
}

boolean shadowrun_network_request_pending(
	long player_index,
	long kind)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;
	long index;

	for (index = 0; index < MAXIMUM_SHADOWRUN_PENDING_REQUESTS; index++)
	{
		if (shadowrun_network.pending[index].used && shadowrun_network.pending[index].kind == kind &&
			shadowrun_network.pending[index].player == absolute_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

void shadowrun_network_update(
	void)
{
#ifdef HALO_GAME_BROWSER
	long now = game_time_get();

	if (!shadowrun_mode_active())
		return;
	if (game_connection() == _game_connection_network_server)
	{
		if (now % SHADOWRUN_NETWORK_STATE_TICKS == 0)
		{
			shadowrun_network_send_state();
			shadowrun_network_send_scenery();
		}
	}
	else if (network_game_distributed_client())
	{
		if (shadowrun_network.last_send_time == NONE || now - shadowrun_network.last_send_time >= SHADOWRUN_NETWORK_RESEND_TICKS ||
			now < shadowrun_network.last_send_time)
		{
			shadowrun_network_send_requests();
		}
	}
#endif
}

void shadowrun_network_request(
	long player_index,
	long kind,
	long argument)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;
	long index, free_index = NONE;

	if (!VALID_INDEX(absolute_index, MAXIMUM_SHADOWRUN_NETWORK_PLAYERS) || kind < 1 || kind >= NUMBER_OF_SHADOWRUN_REQUESTS)
		return;
	for (index = 0; index < MAXIMUM_SHADOWRUN_PENDING_REQUESTS; index++)
	{
		/* (a newer selection takes an older one's place) */
		if (shadowrun_network.pending[index].used && kind == _shadowrun_request_select &&
			shadowrun_network.pending[index].kind == kind && shadowrun_network.pending[index].player == absolute_index)
		{
			free_index = index;
			break;
		}
		if (!shadowrun_network.pending[index].used && free_index == NONE)
			free_index = index;
	}
	if (free_index == NONE)
	{
		shadowrun_mode_log("network: too many requests on their way, player %08lX's dropped", (unsigned long)player_index);
		return;
	}
	if (++shadowrun_network.next_number == 0)
		shadowrun_network.next_number = 1;
	shadowrun_network.pending[free_index].used = TRUE;
	shadowrun_network.pending[free_index].number = shadowrun_network.next_number;
	shadowrun_network.pending[free_index].player = (byte)absolute_index;
	shadowrun_network.pending[free_index].kind = (byte)kind;
	shadowrun_network.pending[free_index].argument = argument;
	shadowrun_mode_log("network: player %08lX asks the host: request %u kind %ld (%ld)", (unsigned long)player_index,
		(unsigned)shadowrun_network.next_number, kind, argument);
	/* (sent at once, and again until taken) */
	shadowrun_network.last_send_time = NONE;
#ifdef HALO_GAME_BROWSER
	shadowrun_network_send_requests();
#endif
}
