/*
H2_VOICE.C

(Halo 2 mode) Halo 2's voice rows on Delta voice chat (h2_voice.h).

Halo 2's Xbox Live voice is the behavior map: in a game the living talk to
their team by radio and to anyone near them, the dead only with their
team's dead; in the lobby everyone hears everyone; a muted player is not
heard. The host applies those rules (voice_game.c, delta_peer.c's
delta_peer_voice_game_route); this file is the player's side of them in
Halo 2's own menus:

- VOICE (Edit Profile's Voice Output): VOICE CHAT (Off, Push to Talk, Open
  Mic: audio.voice_chat), TALK TO (Game, or Party when in one), then a row
  for each other player in the game, A to mute or hear them. A mute is
  this copy's alone (chat.c's, the Guide's Players' too) and never sent.
- a lobby row's speaker: only for a player who can talk, as Halo 2's
  voice icon - bright while its player talks, dim while not, red while
  muted here; none while this copy's voice is off.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "h2_voice.h"

#ifdef HALO_PORT_VOICE_AUDIO
#include "../chat.h"
#include "../voice_game.h"
#include "../../src/voice.h"
#include "../../src/delta_wire.h"
#include "../../src/build_identity.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int config_write(char const *name, char const *value);
void platform_log(char const *format, ...);

#ifdef HALO_PORT_VOICE_AUDIO

static void h2_voice_name(char *text, int size, wchar_t const *wide, int length)
{
	int used = 0, k;

	for (k = 0; k < length && wide[k] && used + 4 < size; k++)
	{
		unsigned int c = (unsigned short)wide[k];

		if (c < 0x80)
			text[used++] = (char)c;
		else if (c < 0x800)
		{
			text[used++] = (char)(0xC0 | (c >> 6));
			text[used++] = (char)(0x80 | (c & 0x3F));
		}
		else
		{
			text[used++] = (char)(0xE0 | (c >> 12));
			text[used++] = (char)(0x80 | ((c >> 6) & 0x3F));
			text[used++] = (char)(0x80 | (c & 0x3F));
		}
	}
	text[used] = 0;
}

static long h2_voice_row(struct h2_menu_file_screen *shown, long count, char const *words, char const *id,
	char const *line)
{
	if (count >= H2_MENU_MAXIMUM_ITEMS)
		return count;
	snprintf(shown->items[count], sizeof(shown->items[0]), "%s", words);
	snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", id);
	snprintf(shown->descriptions[count], sizeof(shown->descriptions[0]), "%s", line);
	return count + 1;
}

/* a game's other player (a machine's first) by its row's index, NULL none */
static struct network_player const *h2_voice_player(struct network_game const *game, long index)
{
	struct network_player const *player;
	short local = network_game_client_get_local_machine_index();
	long other;

	if (!game || index < 0 || index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		return NULL;
	player = &game->players[index];
	if (!network_player_is_valid((struct network_player *)player) || player->machine_index == local)
		return NULL;
	for (other = 0; other < index; other++)
	{
		if (network_player_is_valid((struct network_player *)&game->players[other]) &&
			game->players[other].machine_index == player->machine_index)
		{
			return NULL;
		}
	}
	return player;
}

void h2_voice_fill(struct h2_menu_file_screen *shown)
{
	struct network_game *game = network_game_get_game();
	int mode = voice_mode(), channel = voice_game_channel();
	char id[32], name[64];
	long count = 0, index;

	snprintf(shown->header, sizeof(shown->header), "%s", "VOICE");
	count = h2_voice_row(shown, count, mode == _voice_mode_open_mic ? "VOICE CHAT: OPEN MIC" :
		mode == _voice_mode_push_to_talk ? "VOICE CHAT: PUSH TO TALK" : "VOICE CHAT: OFF", "vmode",
		mode == _voice_mode_open_mic ? "Your microphone is on whenever you talk." :
		mode == _voice_mode_push_to_talk ? "Hold V, or the D-pad right, to talk." : "You don't hear or talk to anyone.");
	if (mode != _voice_mode_off)
	{
		boolean party = channel == _delta_voice_channel_party;
		int state = voice_game_channel_state(party ? _delta_voice_channel_party : _delta_voice_channel_game);

		count = h2_voice_row(shown, count, party ? "TALK TO: PARTY" : "TALK TO: GAME", "vtalk",
			state != _voice_channel_open ? voice_game_channel_reason(state) :
			party ? "Your party hears you, wherever they are." : "Your team hears you, and anyone near you.");
	}
	for (index = 0; game && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = h2_voice_player(game, index);
		boolean muted;

		if (!player)
			continue;
		muted = chat_local_muted(player->machine_index, player->name);
		h2_voice_name(name, (int)sizeof(name), player->name, (int)NUMBEROF(player->name));
		snprintf(id, sizeof(id), "vplayer:%ld", index);
		count = h2_voice_row(shown, count, name, id, muted ? "Muted. You don't hear them." :
			voice_game_machine_talking(player->machine_index) ? "Talking." : "You hear them.");
	}
	count = h2_voice_row(shown, count, "BACK", "vback", "");
	shown->item_count = count;
}

int h2_voice_choose(char const *id)
{
	if (!strcmp(id, "vmode"))
	{
		int mode = voice_mode();

		config_write("audio.voice_chat", mode == _voice_mode_off ? "push_to_talk" :
			mode == _voice_mode_push_to_talk ? "open_mic" : "off");
		return 1;
	}
	if (!strcmp(id, "vtalk"))
	{
		int next = voice_game_channel() == _delta_voice_channel_party ? _delta_voice_channel_game :
			_delta_voice_channel_party;

		if (next == _delta_voice_channel_game || voice_game_channel_state(next) == _voice_channel_open)
			voice_game_set_channel(next);
		return 1;
	}
	if (!strncmp(id, "vplayer:", 8))
	{
		struct network_game *game = network_game_get_game();
		struct network_player const *player = h2_voice_player(game, atol(id + 8));

		if (!player)
			return 1;
		chat_local_mute(player->machine_index, player->name, !chat_local_muted(player->machine_index, player->name));
		platform_log("h2 voice: machine %d %s", player->machine_index,
			chat_local_muted(player->machine_index, player->name) ? "muted" : "heard");
		return 1;
	}
	return 0;
}

/* (the machines heard talking this game, kept each frame by
h2_voice_update: a remote player's speaker shows from then on, as no
machine says yet whether it has a microphone) */
static unsigned long long h2_voice_heard;

static void h2_voice_heard_update(void)
{
	struct network_game *game = network_game_get_game();
	long index;

	/* (forgotten when the game is left) */
	if (!game)
	{
		h2_voice_heard = 0;
		return;
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = h2_voice_player(game, index);

		if (player && player->machine_index >= 0 && player->machine_index < 64 && voice_game_machine_talking(player->machine_index))
			h2_voice_heard |= 1ULL << player->machine_index;
	}
}

/* a lobby row's speaker, as Halo 2 shows a player's voice icon
(c_y_menu_recent_players_list::bind_item_row, 0x2b3a9d): muted, speaking,
voice turned off, or able to talk (voice_player_can_talk, 0x53b40: the
player has a communicator and voice on) - and none at all for a player
who can't talk. Here: none while this copy's voice is off; this player's
while voice is on and the microphone isn't missing or refused; another's
once their voice was heard this game, or red while muted here */
int h2_voice_lobby_speaker(struct network_player const *player, float *alpha, float tint[3])
{
	short local = network_game_client_get_local_machine_index();
	boolean you;
	int microphone;

	*alpha = 1.0f;
	tint[0] = tint[1] = tint[2] = 1.0f;
	if (voice_mode() == _voice_mode_off || !player)
		return 0;
	you = player->machine_index == local;
	if (you)
	{
		microphone = voice_microphone();
		if (microphone == _voice_microphone_missing || microphone == _voice_microphone_denied)
			return 0;
	}
	else if (chat_local_muted(player->machine_index, player->name))
	{
		/* (muted here) */
		*alpha = 0.8f;
		tint[1] = tint[2] = 0.25f;
		return 1;
	}
	if (voice_game_machine_talking(player->machine_index))
	{
		/* (talking: a light green) */
		if (player->machine_index >= 0 && player->machine_index < 64)
			h2_voice_heard |= 1ULL << player->machine_index;
		tint[0] = 0.6f;
		tint[2] = 0.6f;
		return 1;
	}
	if (!you && !(player->machine_index >= 0 && player->machine_index < 64 && (h2_voice_heard & (1ULL << player->machine_index))))
		return 0;
	*alpha = 0.35f;
	return 1;
}

void h2_voice_update(void)
{
	static boolean done;
	static unsigned long first_seen;
	struct network_game *game;
	char const *setting;
	char name[64];
	unsigned long after = 0;
	long index;

	h2_voice_heard_update();
	/* (test builds: a player muted by their game name, "<name>[:<seconds>]"
	that long after they are first in the game, for the automated two-copy
	test) */
	if (done || !strcmp(build_identity_channel(), "release") || !(setting = getenv("HALO_TEST_VOICE_MUTE")) ||
		!setting[0] || !(game = network_game_get_game()))
	{
		return;
	}
	snprintf(name, sizeof(name), "%s", setting);
	if (strchr(name, ':'))
	{
		after = (unsigned long)atol(strchr(name, ':') + 1) * 1000UL;
		*strchr(name, ':') = 0;
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = h2_voice_player(game, index);
		char text[64];

		/* (another machine's: copies on one computer share a name) */
		if (!player || player->machine_index == network_game_client_get_local_machine_index())
			continue;
		h2_voice_name(text, (int)sizeof(text), player->name, (int)NUMBEROF(player->name));
		if (!csstrcasecmp(text, name))
		{
			unsigned long now = system_milliseconds();

			if (!first_seen)
				first_seen = now ? now : 1;
			if ((long)(now - first_seen) < (long)after)
				return;
			chat_local_mute(player->machine_index, player->name, TRUE);
			platform_log("h2 voice: test: %s (machine %d) muted", text, player->machine_index);
			done = TRUE;
			return;
		}
	}
}

int h2_voice_on(void)
{
	return voice_mode() != _voice_mode_off;
}

#else

void h2_voice_fill(struct h2_menu_file_screen *shown)
{
	snprintf(shown->header, sizeof(shown->header), "%s", "VOICE");
	snprintf(shown->items[0], sizeof(shown->items[0]), "%s", "BACK");
	snprintf(shown->item_ids[0], sizeof(shown->item_ids[0]), "%s", "vback");
	snprintf(shown->descriptions[0], sizeof(shown->descriptions[0]), "%s", "This build has no voice chat.");
	shown->item_count = 1;
}

int h2_voice_choose(char const *id)
{
	(void)id;
	return 0;
}

int h2_voice_lobby_speaker(struct network_player const *player, float *alpha, float tint[3])
{
	(void)player;
	*alpha = 1.0f;
	tint[0] = tint[1] = tint[2] = 1.0f;
	return 0;
}

void h2_voice_update(void)
{
}

int h2_voice_on(void)
{
	return 0;
}

#endif
