/*
VOICE_GAME.C

Voice chat in the game (voice_game.h; docs/delta/peer.md, Voice), over Delta
Peer: the host's rules and its view of the game for routing, and this
copy's player talking and hearing.

The host (a player's, or a dedicated server) decides who hears whom. Each
frame it tells Delta Peer its rules (config.toml's network.voice_*, a
dedicated server's own) and where each machine's first player is: in a game
or the lobby, their team, alive or not, and where they stand. Delta Peer
relays each frame to the machines its rules allow, never decoding it.

A player talks on one channel at a time (audio.voice_channel):
- PARTY: their party's members in the game (the party code gives its tag:
  voice_game_set_party);
- TEAM: their team in the game (everyone in co-op);
- PROXIMITY: anyone near them in the game, heard from where they stand
  through the game's 3D sound;
- EVERYONE: everyone in the game, only when the host allows it.
In the lobby and after a game, everyone hears everyone if the host allows
it, whatever the channel. A channel the host turned off can't be talked
on, and the menus show it dimmed with the reason (voice_game_channel_state).
The player hears every channel the host allows, each at its own volume
(audio.voice_volume_*; 0 turns one off, and the host then sends none of it).

Keys: controls.push_to_talk (V) talks while held (audio.voice_chat =
"push_to_talk"), controls.voice_channel (B) switches the channel; a
controller holds the D-pad right to talk and presses the D-pad left to
switch. A player muted in the chat log or the Guide's Players (chat.c's
local mute) isn't heard; a player the host muted (a moderator's, chat's mute)
isn't relayed.

Halo 2 (halo2_mode_game 2) plays by its own rules instead, as its Xbox
Live voice did (the GAME channel, _delta_voice_channel_game: the host
routes it, delta_peer_voice_game_route): in a game the living are heard by
their team by radio and by anyone near from where they stand, an enemy too;
the dead talk only with the dead of their team; in the lobby everyone hears
everyone. There is no channel to pick but PARTY. A player dies out of the
living's hearing a second after their death, as Halo 2's did.

A player this copy's profile blocks (FRIENDS' BLOCKED) is never heard,
whatever the game.

Voice is off unless the player turns it on (audio.voice_chat): retail had
none. Nothing is ever recorded.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "voice_game.h"

#ifdef HALO_PORT_VOICE

#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "objects/objects.h"
#include "halo_keyboard.h"
#include "network_coop.h"
#include "chat.h"
#include "../src/delta_peer.h"
#include "../src/delta_chat_game.h"
#include "../src/social.h"
#include "../src/delta_services/delta_services.h"
#include "halo2_mode.h"
#include "../src/build_identity.h"
#ifdef HALO_PORT_VOICE_AUDIO
#include "../src/voice.h"
#endif
#ifdef HALO_GUIDE
#include "guide.h"
#endif

#include <string.h>

int config_boolean(char const *name);
long config_integer(char const *name);
char const *config_string(char const *name);
int config_write(char const *name, char const *value);
unsigned long config_changes(void);
void platform_log(char const *format, ...);

enum
{
	MACHINES = DELTA_PEER_MAXIMUM_MACHINES,
	/* a speaker's place kept this long after their last frame (ms) */
	PLACE_TIME = 2000,
	/* (Halo 2's) a player still heard by the living this long after they
	died (ms), and its proximity: its motion sensor's range and a
	unit and a half more (tenths of a world unit) */
	HALO2_DEATH_GRACE = 1000,
	HALO2_PROXIMITY = 95,
	/* the blocked list read again this often (ms) */
	BLOCKED_READ_TIME = 1000
};

int delta_peer_game_player_identity(int machine_index, int local_player, struct delta_peer_identity *identity);

static struct
{
	/* the dedicated server's rules (else config.toml's) */
	boolean host_set;
	struct voice_host_rules host;
	/* the party's tag (none: all 0) */
	boolean has_party;
	unsigned char party[DELTA_WIRE_VOICE_PARTY_TAG_SIZE];
	/* this copy's: the channel, the controls, and who was heard */
	boolean ready;
	unsigned long settings_read;
	int channel;
	unsigned long actions_held;
	boolean dpad_left_held;
	int role;
	signed char heard_player[MACHINES];
	unsigned long heard_time[MACHINES];
	/* (the host, Halo 2's rules) each machine's player's death: when, and
	where they fell */
	unsigned long died_time[MACHINES];
	boolean fell[MACHINES];
	real_point3d fell_at[MACHINES];
	/* this profile's blocked handles, as last read */
	unsigned long blocked_read;
	int blocked_serial;
	int blocked_count;
	char blocked[SOCIAL_MAXIMUM_BLOCKED][SOCIAL_HANDLE_SIZE];
} voice_game;

/* whether Halo 2's own rules decide who hears whom (Halo 2 mode) */
static boolean voice_game_rules(void)
{
	return halo2_mode_game() == 2;
}

/* ---------- the host's */

static long clamp_long(long value, long minimum, long maximum)
{
	return value < minimum ? minimum : value > maximum ? maximum : value;
}

void voice_game_host_set(struct voice_host_rules const *rules)
{
	voice_game.host_set = TRUE;
	voice_game.host = *rules;
	voice_game.host.range = clamp_long(rules->range, 5, 100);
	voice_game.host.kbps = clamp_long(rules->kbps, DELTA_WIRE_VOICE_MINIMUM_KBPS, DELTA_WIRE_VOICE_MAXIMUM_KBPS);
}

void voice_game_host_get(struct voice_host_rules *rules)
{
	if (voice_game.host_set)
	{
		*rules = voice_game.host;
		return;
	}
	rules->on = config_boolean("network.voice") ? TRUE : FALSE;
	rules->team = config_boolean("network.voice_team") ? TRUE : FALSE;
	rules->proximity = config_boolean("network.voice_proximity") ? TRUE : FALSE;
	rules->everyone = config_boolean("network.voice_everyone") ? TRUE : FALSE;
	rules->party = config_boolean("network.voice_party") ? TRUE : FALSE;
	rules->lobby = config_boolean("network.voice_lobby") ? TRUE : FALSE;
	rules->range = clamp_long(config_integer("network.voice_range"), 5, 100);
	rules->kbps = clamp_long(config_integer("network.voice_kbps"), DELTA_WIRE_VOICE_MINIMUM_KBPS,
		DELTA_WIRE_VOICE_MAXIMUM_KBPS);
}

/* the host's rules as VOICE_CONFIG carries them: FALSE with voice off */
static boolean host_wire_rules(struct delta_wire_voice_config *config)
{
	struct voice_host_rules rules;

	voice_game_host_get(&rules);
	csmemset(config, 0, sizeof(*config));
	if (!rules.on)
		return FALSE;
	config->channels = (unsigned char)((rules.team ? DELTA_VOICE_TEAM : 0) |
		(rules.proximity ? DELTA_VOICE_PROXIMITY : 0) | (rules.everyone ? DELTA_VOICE_EVERYONE : 0) |
		(rules.party ? DELTA_VOICE_PARTY : 0) | (rules.lobby ? DELTA_VOICE_LOBBY : 0));
	config->kbps = (unsigned char)rules.kbps;
	config->proximity = (unsigned short)(rules.range * 10);
	/* (Halo 2: its own rules, which its players say on GAME, at its own
	proximity; team and proximity are what they are made of) */
	if (voice_game_rules() && (rules.team || rules.proximity))
	{
		config->channels |= DELTA_VOICE_GAME;
		config->proximity = HALO2_PROXIMITY;
	}
	return TRUE;
}

/* whether a game is played now (not the lobby or its postgame) */
static boolean voice_in_game(void)
{
	/* (the pregame lobby has the menus' map running, not a game engine) */
	return game_in_progress() && game_engine_running() && !game_engine_showing_postgame();
}

/* a player of the game's list's unit's place: FALSE if it has none (dead,
or no game) */
static boolean player_place(long list_index, real_point3d *place)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (list_index < 0 || !game_in_progress())
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game && player->network_player_data.player_list_index == list_index)
		{
			if (player->unit_index == NONE)
				return FALSE;
			object_get_origin(player->unit_index, place);
			return TRUE;
		}
	}
	return FALSE;
}

/* (the host, each frame) where each machine's first player is */
static void host_world(void)
{
	static struct delta_peer_voice_world world;
	struct network_game *game = network_game_get_game();
	long index;

	csmemset(&world, 0, sizeof(world));
	world.in_game = voice_in_game() ? 1 : 0;
	world.coop = network_coop_active() ? 1 : 0;
	world.teams = game && game->variant.universal_variant.teams ? 1 : 0;
	for (index = 0; game && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = (struct network_player *)&game->players[index];
		struct delta_peer_voice_member *member;
		real_point3d place;
		long machine = player->machine_index;

		if (!network_player_is_valid(player) || machine < 0 || machine >= MACHINES || world.members[machine].present)
			continue;
		member = &world.members[machine];
		member->present = 1;
		member->player = (unsigned char)index;
		member->team = (unsigned char)player->team_index;
		if (world.in_game && player_place(index, &place))
		{
			member->alive = 1;
			member->placed = 1;
			member->position[0] = place.x;
			member->position[1] = place.y;
			member->position[2] = place.z;
			voice_game.died_time[machine] = 0;
			voice_game.fell[machine] = TRUE;
			voice_game.fell_at[machine] = place;
		}
		else if (world.in_game && voice_game_rules())
		{
			/* (Halo 2's: still among the living a second after dying,
			and heard near from where they fell) */
			unsigned long now = system_milliseconds();

			if (!voice_game.died_time[machine])
				voice_game.died_time[machine] = now ? now : 1;
			member->alive = voice_game.fell[machine] && now - voice_game.died_time[machine] < HALO2_DEATH_GRACE;
			member->placed = voice_game.fell[machine];
			member->position[0] = voice_game.fell_at[machine].x;
			member->position[1] = voice_game.fell_at[machine].y;
			member->position[2] = voice_game.fell_at[machine].z;
		}
		else if (!world.in_game)
		{
			voice_game.died_time[machine] = 0;
			voice_game.fell[machine] = FALSE;
		}
	}
	/* (test builds, debug.voice_test: where the host has each machine's
	player every 2 seconds, for the automated tests' routes) */
	if (voice_game_rules() && world.in_game && config_string("debug.voice_test")[0] &&
		strcmp(build_identity_channel(), "release"))
	{
		static unsigned long logged;
		unsigned long now = system_milliseconds();

		if (!logged || now - logged >= 2000)
		{
			logged = now | 1;
			for (index = 0; index < MACHINES; index++)
			{
				struct delta_peer_voice_member const *member = &world.members[index];

				if (member->present)
				{
					platform_log("voice game: machine %ld team %d %s at %.1f %.1f %.1f", index, member->team,
						member->alive ? "alive" : "dead", member->position[0], member->position[1], member->position[2]);
				}
			}
		}
	}
	delta_peer_game_set_voice_world(&world);
}

/* ---------- this copy's */

#ifdef HALO_PORT_VOICE_AUDIO

static char const *const channel_settings[NUMBER_OF_DELTA_VOICE_CHANNELS] =
{
	"", "team", "proximity", "everyone", "party", "game"
};

char const *voice_game_channel_name(int channel)
{
	switch (channel)
	{
	case _delta_voice_channel_party: return "PARTY";
	case _delta_voice_channel_team: return "TEAM";
	case _delta_voice_channel_proximity: return "NEARBY";
	case _delta_voice_channel_everyone: return "EVERYONE";
	case _delta_voice_channel_game: return "GAME";
	default: return "";
	}
}

static int channel_from_setting(char const *text)
{
	int channel;

	for (channel = 1; channel < NUMBER_OF_DELTA_VOICE_CHANNELS; channel++)
	{
		if (text && !csstrcasecmp(text, channel_settings[channel]))
			return channel;
	}
	return _delta_voice_channel_team;
}

int voice_game_channel(void)
{
	if (!voice_game.ready || config_changes() != voice_game.settings_read)
	{
		voice_game.ready = TRUE;
		voice_game.settings_read = config_changes();
		voice_game.channel = channel_from_setting(config_string("audio.voice_channel"));
	}
	/* (Halo 2: its own rules, or the party; Halo 1's channels the other
	games' - audio.voice_channel keeps Halo 1's pick -) */
	if (voice_game_rules())
		return voice_game.channel == _delta_voice_channel_party ? _delta_voice_channel_party : _delta_voice_channel_game;
	if (voice_game.channel == _delta_voice_channel_game)
		return _delta_voice_channel_team;
	return voice_game.channel;
}

void voice_game_set_channel(int channel)
{
	if (channel <= _delta_voice_channel_none || channel >= NUMBER_OF_DELTA_VOICE_CHANNELS)
		return;
	voice_game.channel = channel;
	config_write("audio.voice_channel", channel_settings[channel]);
	voice_game.settings_read = config_changes();
}

void voice_game_set_party(unsigned char const *tag)
{
	voice_game.has_party = FALSE;
	csmemset(voice_game.party, 0, sizeof(voice_game.party));
	if (tag)
	{
		int index;

		for (index = 0; index < DELTA_WIRE_VOICE_PARTY_TAG_SIZE; index++)
			voice_game.has_party |= tag[index] != 0;
		if (voice_game.has_party)
			csmemcpy(voice_game.party, tag, sizeof(voice_game.party));
	}
}

int voice_game_channel_state(int channel)
{
	struct delta_wire_voice_config config;
	struct network_game *game = network_game_get_game();
	int bit;

	if (voice_mode() == _voice_mode_off)
		return _voice_channel_voice_off;
	if (!delta_peer_game_voice_config(&config))
		return _voice_channel_no_host;
	if (config.flags & DELTA_VOICE_CONFIG_MUTED)
		return _voice_channel_muted;
	switch (channel)
	{
	case _delta_voice_channel_party:
		if (!voice_game.has_party)
			return _voice_channel_no_party;
		return config.channels & DELTA_VOICE_PARTY ? _voice_channel_open : _voice_channel_host_off;
	case _delta_voice_channel_team: bit = DELTA_VOICE_TEAM; break;
	case _delta_voice_channel_proximity: bit = DELTA_VOICE_PROXIMITY; break;
	case _delta_voice_channel_everyone: bit = DELTA_VOICE_EVERYONE; break;
	case _delta_voice_channel_game:
		if (!voice_game_rules())
			return _voice_channel_host_off;
		bit = DELTA_VOICE_GAME;
		break;
	default: return _voice_channel_host_off;
	}
	/* (outside a game the lobby's rule decides, whatever the channel) */
	if (!voice_in_game())
		return config.channels & DELTA_VOICE_LOBBY ? _voice_channel_open : _voice_channel_host_off;
	if (!(config.channels & bit))
		return _voice_channel_host_off;
	if (channel == _delta_voice_channel_game)
		return _voice_channel_open;
	if (channel == _delta_voice_channel_team && !network_coop_active() &&
		!(game && game->variant.universal_variant.teams))
	{
		return _voice_channel_no_teams;
	}
	return _voice_channel_open;
}

char const *voice_game_channel_reason(int state)
{
	switch (state)
	{
	case _voice_channel_voice_off: return "Voice chat is off in your settings.";
	case _voice_channel_no_host: return "This game has no voice chat.";
	case _voice_channel_host_off: return "The host turned this channel off.";
	case _voice_channel_no_party: return "You're not in a party.";
	case _voice_channel_no_teams: return "This game has no teams.";
	case _voice_channel_muted: return "The host muted you.";
	default: return "";
	}
}

int voice_game_next_channel(void)
{
	/* (the order the menus show them) */
	static int const order[] =
	{
		_delta_voice_channel_party, _delta_voice_channel_team, _delta_voice_channel_proximity,
		_delta_voice_channel_everyone
	};
	/* (Halo 2: its own rules, or the party) */
	static int const halo2_order[] = { _delta_voice_channel_game, _delta_voice_channel_party };
	int const *channels = voice_game_rules() ? halo2_order : order;
	int count = voice_game_rules() ? (int)NUMBEROF(halo2_order) : (int)NUMBEROF(order);
	int now = voice_game_channel(), place = 0, step;

	for (step = 0; step < count; step++)
	{
		if (channels[step] == now)
			place = step;
	}
	for (step = 1; step <= count; step++)
	{
		int channel = channels[(place + step) % count];

		if (voice_game_channel_state(channel) == _voice_channel_open)
			return channel;
	}
	return now;
}

boolean voice_game_talking(void)
{
	return voice_talking(system_milliseconds()) ? TRUE : FALSE;
}

/* whether a game's player is one this copy's profile blocks (their
verified handle on FRIENDS' BLOCKED) */
static boolean blocked(short machine, long player)
{
	static struct social_state state;
	struct network_game *game = network_game_get_game();
	struct delta_peer_identity identity;
	unsigned long now = system_milliseconds();
	int index;

	if (!voice_game.blocked_read || now - voice_game.blocked_read >= BLOCKED_READ_TIME)
	{
		struct delta_services_backend const *backend = delta_services_backend();
		int serial = voice_game.blocked_serial, result;

		voice_game.blocked_read = now | 1;
		result = backend->social_state ? backend->social_state(&state, &serial) : DELTA_SERVICE_OFFLINE;
		if (result == DELTA_SERVICE_OK && serial != voice_game.blocked_serial)
		{
			voice_game.blocked_serial = serial;
			voice_game.blocked_count = state.blocked_count < SOCIAL_MAXIMUM_BLOCKED ? state.blocked_count :
				SOCIAL_MAXIMUM_BLOCKED;
			for (index = 0; index < voice_game.blocked_count; index++)
				csmemcpy(voice_game.blocked[index], state.blocked[index], SOCIAL_HANDLE_SIZE);
		}
		else if (result == DELTA_SERVICE_OFFLINE)
			voice_game.blocked_count = 0;
	}
	if (!voice_game.blocked_count || !game || player < 0 || player >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
		!delta_peer_game_player_identity(machine, game->players[player].controller_index, &identity) ||
		!identity.handle[0])
	{
		return FALSE;
	}
	for (index = 0; index < voice_game.blocked_count; index++)
	{
		if (!csstrcasecmp(voice_game.blocked[index], identity.handle))
			return TRUE;
	}
	return FALSE;
}

/* a frame heard: played unless its player is muted here */
static void heard(void *context, struct delta_wire_voice_down const *down, unsigned char const *packet)
{
	struct network_game *game = network_game_get_game();
	short machine = down->speaker_machine;
	long player = down->speaker_player;

	(void)context;
	if (machine < 0 || machine >= MACHINES)
		return;
	if (game && player >= 0 && player < HALO_PORT_MAXIMUM_NETWORK_PLAYERS ?
		chat_local_muted(machine, game->players[player].name) : chat_local_muted(machine, NULL))
	{
		return;
	}
	/* (a player this profile blocks is never heard) */
	if (blocked(machine, player))
		return;
	voice_game.heard_player[machine] = (signed char)(player < HALO_PORT_MAXIMUM_NETWORK_PLAYERS ? player : -1);
	voice_game.heard_time[machine] = system_milliseconds();
	voice_heard(system_milliseconds(), machine, (int)player, down->route, down->channel, down->sequence, packet,
		down->length);
}

static struct delta_peer_voice_client const voice_client = { NULL, heard };

/* push to talk held, and the channel switch pressed, by the first player's
keyboard or controller; none while a menu, the Guide or a chat line has
the input */
static void controls(boolean *push, boolean *next)
{
	unsigned long held = halo_keyboard_actions(0);
	unsigned long pressed = held & ~voice_game.actions_held;
	struct gamepad_state const *pad;
	boolean left = FALSE;

	voice_game.actions_held = held;
	*push = (held & (1UL << HALO_KEYBOARD_PUSH_TO_TALK)) != 0;
	*next = (pressed & (1UL << HALO_KEYBOARD_VOICE_CHANNEL)) != 0;
	if (input_has_gamepad(0) && (pad = input_get_gamepad_state(0)) != NULL)
	{
		*push = *push || pad->buttons[_gamepad_binary_button_dpad_right] > 0;
		left = pad->buttons[_gamepad_binary_button_dpad_left] > 0;
	}
	*next = *next || (left && !voice_game.dpad_left_held);
	voice_game.dpad_left_held = left;
	if (ui_widgets_take_input()
#ifdef HALO_GUIDE
		|| guide_takes_player()
#endif
		)
	{
		*push = FALSE;
		*next = FALSE;
	}
}

#if defined(HALO_HALO2)
boolean halo3_mode_active(void);
boolean h3_account_voice_allowed_now(boolean matchmaking);
boolean h3_match_matchmade(void);
#endif

/* (Halo 3 mode: a player with Halo 3's voice ban is not sent in a matchmade game - halo2/h3_account.c) */
static boolean halo3_voice_allowed(void)
{
#if defined(HALO_HALO2)
	if (halo3_mode_active())
		return h3_account_voice_allowed_now(h3_match_matchmade());
#endif
	return TRUE;
}

/* each frame: talking, hearing, and where the voices heard are */
static void local_update(int role)
{
	struct delta_wire_voice_config config;
	unsigned long now = system_milliseconds();
	boolean push, next, configured;
	int channel, hears;
	struct voice_frame frame;
	short machine;

	/* (out of a game, no voice) */
	if (!role)
	{
		if (voice_game.role)
			voice_reset();
		voice_game.role = 0;
		voice_update(now, FALSE, FALSE, 24);
		return;
	}
	voice_game.role = role;
	delta_peer_game_set_voice_client(&voice_client);
	controls(&push, &next);
	channel = voice_game_channel();
	if (next)
	{
		int changed = voice_game_next_channel();

		if (changed != channel)
		{
			voice_game_set_channel(changed);
			channel = changed;
		}
	}
	configured = delta_peer_game_voice_config(&config) != 0;
	voice_update(now, push, voice_game_channel_state(channel) == _voice_channel_open && halo3_voice_allowed(),
		configured ? config.kbps : 24);
	while (voice_take_frame(&frame))
		delta_peer_game_voice_say(channel, frame.sequence, frame.data, frame.length);
	hears = voice_hears();
	if (!voice_game.has_party)
		hears &= ~DELTA_VOICE_PARTY;
	delta_peer_game_set_voice_hears(hears, voice_game.has_party ? voice_game.party : NULL);
	/* (each voice heard placed where its player is) */
	for (machine = 0; machine < MACHINES; machine++)
	{
		real_point3d place;

		if (!voice_game.heard_time[machine] || now - voice_game.heard_time[machine] > PLACE_TIME)
			continue;
		if (player_place(voice_game.heard_player[machine], &place))
		{
			float position[3];

			position[0] = place.x;
			position[1] = place.y;
			position[2] = place.z;
			voice_place(machine, position, configured ? config.proximity / 10.0f : 15.0f);
		}
		else
			voice_place(machine, NULL, 0.0f);
	}
}

#else

/* (a dedicated server: it relays, and talks on no channel) */
int voice_game_channel(void) { return _delta_voice_channel_none; }
void voice_game_set_channel(int channel) { (void)channel; }
int voice_game_next_channel(void) { return _delta_voice_channel_none; }
int voice_game_channel_state(int channel) { (void)channel; return _voice_channel_no_host; }
char const *voice_game_channel_reason(int state) { (void)state; return ""; }
char const *voice_game_channel_name(int channel) { (void)channel; return ""; }
void voice_game_set_party(unsigned char const *tag) { (void)tag; }
boolean voice_game_talking(void) { return FALSE; }

#endif

boolean voice_game_machine_talking(short machine_index)
{
#ifdef HALO_PORT_VOICE_AUDIO
	if (machine_index == network_game_client_get_local_machine_index())
		return voice_game_talking();
	/* (only a voice this player hears: a frame routed to it and not muted
	here. On a host, a frame it only relays to others, an enemy team's,
	never shows) */
	return voice_speaker_talking(system_milliseconds(), machine_index) ? TRUE : FALSE;
#else
	(void)machine_index;
	return FALSE;
#endif
}

#if defined(HALO_HALO2) && defined(HALO_PORT_VOICE_AUDIO)
void h2_voice_update(void);
#endif

void voice_game_update(void)
{
	struct delta_wire_voice_config rules;
	int role = delta_peer_game_role();

#if defined(HALO_HALO2) && defined(HALO_PORT_VOICE_AUDIO)
	if (voice_game_rules())
		h2_voice_update();
#endif

	/* (the host's rules, offered to the machines that say HELLO from now) */
	delta_peer_game_set_voice_rules(host_wire_rules(&rules) ? &rules : NULL);
	if (role == 2)
		host_world();
#ifdef HALO_PORT_VOICE_AUDIO
	local_update(role);
#endif
}

#else

void voice_game_update(void)
{
}

#endif
