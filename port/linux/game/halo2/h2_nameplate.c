/*
H2_NAMEPLATE.C

(Halo 2 and Halo 3 modes) The plate behind each player's name in the
pregame lobby, granted on Delta (docs/delta/link.md, "Nameplates").

Halo 2 keeps a level byte per player, its Bungie.net account level, which
reached every machine in the player's network record (3 bits on the wire,
0 to 7, 1 for everyone); the lobby's and matchmaking's rows draw the image
`level > 1 ? level - 1 : 0` of the pregame lobby's item_background over
their player's colour (h2_menu.c). Halo 3's 360 roster drew one of four
bars the same way (h3_menu.c). Here that byte comes from Delta alone:

- A local player's level is its grant's: a CPLT the site signed with the
  issuer that signs its device certificates, for the account its Halo
  profile proves as, that came with the certificate (browser.c).
- A joiner tells the lobby's host its players' grants and the issuer's
  certificate, on the connection streams as the lobby's emblems are
  (h2_emblem_net.c, kind 54): kind 58.
- The host takes a plate only when the grant checks against the home
  network's root keys, is for this title, in date, and names the account
  the player proved with a bound proof (delta_peer_game_nameplate_check:
  the verified-name rules). Anything else is the plain plate (Halo 2's
  1, Halo 3's 0): a grant changed by a byte, another account's grant, a
  player not on Delta.
- Halo 3's level is its own grant's (a grant per title): its roster bar,
  0 plain, 1 Seventh Column, 2 Pro, 3 Bungie (h2_nameplate.h).
- The host tells every machine the level of each player, kind 58 too;
  a joiner takes it only from the host. Plates are an internet game's
  alone, whose proofs are bound to its host: on system link, offline, off
  Delta or in a crossplay game everyone is plain, the host's own players
  too.

Halo 3's joiners also tell the host their players' Halo 3 grants (CGRT)
and the issuer's certificate, kind 58 too, direction 2, so the host can
let a joiner wear the armor its grant opens (h3_armor.c). The host keeps
each one past the lobby, for the game, and checks it as it checks a plate:
against the home network's root keys, in date, for Halo 3 and for the
account of the player's checked card (bound in an internet game, as the
account marks are). A grant that doesn't check opens nothing. An all-zero
grant takes a player's back (it signed out, or its grant ended). A host
without this drops direction 2 and puts base in place of granted pieces,
as before.

Looks only: the level is no game state. Halo 2 also gated hidden playlists
on the same byte (a hopper's required_level): OPTIMATCH does, from the
local player's own checked grant (h2_match.c), and the site refuses a party
with a member under it. A build
without this drops kind 58 as a kind it does not know and draws the plain
plate for everyone, as before.
*/

#include "cseries.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "bungie_net/common/message_header.h"

#include "h2_nameplate.h"
#include "h3_armor.h"
#include "network_distributed.h"
#include "network_wire.h"
#include "halo2_mode.h"
#include "../../src/delta_peer.h"
#include "../../src/identity.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean dedicated_server_active(void);
boolean network_distributed_client_send_reliably(void *message, word size);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);
boolean h2_net_kinds_on(void);

enum
{
	H2_NAMEPLATE_KIND = 58,
	H2_NAMEPLATE_UNKNOWN = 0xFF,
	H2_NAMEPLATE_VERSION = 1,
	H2_NAMEPLATE_MACHINES = 128,
#if defined(HALO_VITA)
	/* (the Vita: its joiners' grants, which only a host keeps, by its own machines' numbers - 113 KB of its static
	memory for 128) */
	H2_NAMEPLATE_GRANT_MACHINES = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
#else
	H2_NAMEPLATE_GRANT_MACHINES = H2_NAMEPLATE_MACHINES,
#endif
	H2_NAMEPLATE_PLAYERS = 4,
	H2_NAMEPLATE_ENTRIES = 32,
	/* (told again this often: a joiner that came in after, a host that
	started a new table) */
	H2_NAMEPLATE_RESEND_MS = 2000,
	/* (a grant checked again this often: a proof that came after it) */
	H2_NAMEPLATE_CHECK_MS = 1000,
	/* (network_game_globals.c's client states: searching, joining, pregame) */
	H2_NAMEPLATE_CLIENT_PREGAME = 2,
};

/* a joiner's grant for one of its players, to the host */
struct h2_nameplate_grant_message
{
	struct distributed_message_header header;
	byte version;
	byte direction;   /* 0: a grant, to the host */
	byte controller;
	byte title;
	byte grant[IDENTITY_NAMEPLATE_SIZE];
	byte issuer[IDENTITY_ISSUER_SIZE];
};

/* a joiner's Halo 3 grant (CGRT) for one of its players, to the host (an
all-zero grant and issuer: none, its last taken back) */
struct h3_grant_message
{
	struct distributed_message_header header;
	byte version;
	byte direction;   /* 2: a Halo 3 grant, to the host */
	byte controller;
	byte title;       /* 3 */
	byte grant[IDENTITY_GRANT_SIZE];
	byte issuer[IDENTITY_ISSUER_SIZE];
};

/* the host's levels, to a joiner */
struct h2_nameplate_table_message
{
	struct distributed_message_header header;
	byte version;
	byte direction;   /* 1: the host's table */
	byte count;
	byte title;
	struct
	{
		byte machine, controller, level, unused;
	} entries[H2_NAMEPLATE_ENTRIES];
};

static struct
{
	/* every machine's players' levels (H2_NAMEPLATE_UNKNOWN: not known,
	drawn plain) as the host has them, the host's or the joiner's own table */
	byte levels[H2_NAMEPLATE_MACHINES][H2_NAMEPLATE_PLAYERS];
	/* (the host) the grants its joiners told it, and when each was checked */
	struct
	{
		boolean have;
		byte grant[IDENTITY_NAMEPLATE_SIZE];
		byte issuer[IDENTITY_ISSUER_SIZE];
		unsigned long checked_at;
	} grants[H2_NAMEPLATE_GRANT_MACHINES][H2_NAMEPLATE_PLAYERS];
	unsigned long changed, told_changed;
	unsigned long told_at, own_checked_at;
	int title;
	boolean on;
	/* (a joiner) which of its players' Halo 3 grants it told its host */
	boolean grant_told[H2_NAMEPLATE_PLAYERS];
	/* (a host) it kept a joiner's Halo 3 grant (h3_armor.c) */
	boolean grants_kept;
} h2_nameplate;

static boolean h2_nameplate_log(void)
{
	return getenv("HALO_NAMEPLATE_LOG") != NULL;
}

static int h2_nameplate_title(void)
{
	int game = halo2_mode_game();

	return game == 2 || game == 3 ? game : 0;
}

/* (a machine's lobby: its client - the host has one too - in the pregame
state; a dedicated server has no client of its own) */
static boolean h2_nameplate_lobby(void)
{
	struct network_game_client *client = global_network_game_client_get();

	if (!h2_nameplate_title() || !h2_net_kinds_on() || network_wire_crossplay() || !network_game_get_game())
		return FALSE;
	if (dedicated_server_active() && global_network_game_server_get())
		return TRUE;
	return client && network_game_client_get_state(client, NULL) == H2_NAMEPLATE_CLIENT_PREGAME;
}

static void h2_nameplate_reset(void)
{
	memset(h2_nameplate.levels, H2_NAMEPLATE_UNKNOWN, sizeof(h2_nameplate.levels));
	memset(h2_nameplate.grants, 0, sizeof(h2_nameplate.grants));
	h2_nameplate.changed = h2_nameplate.told_changed = 0;
	h2_nameplate.told_at = h2_nameplate.own_checked_at = 0;
	memset(h2_nameplate.grant_told, 0, sizeof(h2_nameplate.grant_told));
}

static void h2_nameplate_set(int machine, int controller, int level)
{
	if (machine < 0 || machine >= H2_NAMEPLATE_MACHINES || controller < 0 || controller >= H2_NAMEPLATE_PLAYERS)
		return;
	if (h2_nameplate.levels[machine][controller] == (byte)level)
		return;
	h2_nameplate.levels[machine][controller] = (byte)level;
	h2_nameplate.changed++;
	if (h2_nameplate_log())
		platform_log("nameplate: machine %d player %d: level %d", machine, controller, level);
}

/* the plain plate's level: Halo 2's 1 (everyone's), Halo 3's bar 0 */
static int h2_nameplate_plain(void)
{
	return h2_nameplate_title() == 3 ? 0 : 1;
}

int h2_nameplate_level(long machine_index, short controller)
{
	int level;

	if (!h2_nameplate.on || machine_index < 0 || machine_index >= H2_NAMEPLATE_MACHINES || controller < 0 ||
		controller >= H2_NAMEPLATE_PLAYERS || !delta_peer_game_on_delta())
	{
		return h2_nameplate_plain();
	}
	level = h2_nameplate.levels[machine_index][controller];
	return level != H2_NAMEPLATE_UNKNOWN ? level : h2_nameplate_plain();
}

static void h2_nameplate_send(long machine_index, void *message, int size)
{
	byte wide[sizeof(struct h3_grant_message) + sizeof(struct h2_nameplate_table_message) + 64];
	struct distributed_message_header *header = (struct distributed_message_header *)message;
	word built = 0;
	int wide_size;

	build_message_header(&built, (word)size, 2, 0);
	memcpy(&header->header, &built, sizeof(built));
	header->type = H2_NAMEPLATE_KIND;
	header->count = 1;
	header->game_time = 0;
	wide_size = network_distributed_share_widen(machine_index != NONE, message, size, wide, (int)sizeof(wide));
	if (!wide_size)
		return;
	if (machine_index == NONE)
		network_distributed_client_send_reliably(wide, (word)wide_size);
	else
		network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
}

/* (the host) every player's level: its own players' grants, its joiners' as
told, each checked; a player with none, or one that doesn't check, is 1 */
static void h2_nameplate_host_check(struct network_game *game, short own, unsigned long now)
{
	boolean own_due = !h2_nameplate.own_checked_at || now - h2_nameplate.own_checked_at >= H2_NAMEPLATE_CHECK_MS;
	short k;

	for (k = 0; k < game->player_count; k++)
	{
		struct network_player const *player = &game->players[k];
		int machine = player->machine_index, controller = player->controller_index, plate = -1;

		if (machine < 0 || machine >= H2_NAMEPLATE_MACHINES || controller < 0 || controller >= H2_NAMEPLATE_PLAYERS)
			continue;
		if (machine == own)
		{
			byte grant[IDENTITY_NAMEPLATE_SIZE], issuer[IDENTITY_ISSUER_SIZE];

			if (!own_due && h2_nameplate.levels[machine][controller] != H2_NAMEPLATE_UNKNOWN)
			{
				continue;
			}
			if (delta_peer_game_local_nameplate(controller, h2_nameplate.title, grant, issuer))
				plate = delta_peer_game_nameplate_check(machine, controller, TRUE, h2_nameplate.title, grant, issuer);
		}
		else
		{
#if defined(HALO_VITA)
			if (machine >= H2_NAMEPLATE_GRANT_MACHINES)
			{
				h2_nameplate_set(machine, controller, h2_nameplate_plain());
				continue;
			}
#endif
			if (h2_nameplate.grants[machine][controller].checked_at &&
				now - h2_nameplate.grants[machine][controller].checked_at < H2_NAMEPLATE_CHECK_MS &&
				h2_nameplate.levels[machine][controller] != H2_NAMEPLATE_UNKNOWN)
			{
				continue;
			}
			h2_nameplate.grants[machine][controller].checked_at = now;
			if (h2_nameplate.grants[machine][controller].have)
				plate = delta_peer_game_nameplate_check(machine, controller, FALSE, h2_nameplate.title,
					h2_nameplate.grants[machine][controller].grant, h2_nameplate.grants[machine][controller].issuer);
		}
		h2_nameplate_set(machine, controller, plate >= 0 ? plate : h2_nameplate_plain());
	}
	if (own >= 0 && own_due)
		h2_nameplate.own_checked_at = now;
}

/* (the host) the table to every other machine of the lobby, when it changed
and every so often */
static void h2_nameplate_host_tell(struct network_game *game, short own, unsigned long now)
{
	struct h2_nameplate_table_message message;
	short k;

	if (h2_nameplate.changed == h2_nameplate.told_changed && h2_nameplate.told_at &&
		now - h2_nameplate.told_at < H2_NAMEPLATE_RESEND_MS)
	{
		return;
	}
	h2_nameplate.told_at = now;
	h2_nameplate.told_changed = h2_nameplate.changed;
	memset(&message, 0, sizeof(message));
	message.version = H2_NAMEPLATE_VERSION;
	message.direction = 1;
	message.title = (byte)h2_nameplate.title;
	for (k = 0; k < game->player_count && message.count < H2_NAMEPLATE_ENTRIES; k++)
	{
		struct network_player const *player = &game->players[k];

		if (player->machine_index < 0 || player->machine_index >= H2_NAMEPLATE_MACHINES || player->controller_index < 0 ||
			player->controller_index >= H2_NAMEPLATE_PLAYERS)
		{
			continue;
		}
		message.entries[message.count].machine = (byte)player->machine_index;
		message.entries[message.count].controller = (byte)player->controller_index;
		message.entries[message.count].level =
			h2_nameplate.levels[player->machine_index][player->controller_index] != H2_NAMEPLATE_UNKNOWN ?
			h2_nameplate.levels[player->machine_index][player->controller_index] : (byte)h2_nameplate_plain();
		message.count++;
	}
	for (k = 0; k < game->machine_count; k++)
	{
		long machine_index = game->machines[k].machine_index;

		if (machine_index != own && machine_index >= 0 && !(dedicated_server_active() && machine_index == 0))
			h2_nameplate_send(machine_index, &message, (int)sizeof(message));
	}
}

/* (a joiner, Halo 3) its players' Halo 3 grants to the host, as often as
its plates; a player's taken back once when it has none now */
static void h3_grant_joiner_tell(short own)
{
	struct h3_grant_message message;
	short controller;

	for (controller = 0; controller < H2_NAMEPLATE_PLAYERS; controller++)
	{
		boolean have;

		memset(&message, 0, sizeof(message));
		have = delta_peer_game_local_grant_record(controller, 3, message.grant, message.issuer) != 0;
		if (!have)
		{
			memset(message.grant, 0, sizeof(message.grant));
			memset(message.issuer, 0, sizeof(message.issuer));
			if (!h2_nameplate.grant_told[controller])
				continue;
		}
		message.version = H2_NAMEPLATE_VERSION;
		message.direction = 2;
		message.controller = (byte)controller;
		message.title = 3;
		h2_nameplate_send(NONE, &message, (int)sizeof(message));
		if (h2_nameplate_log() && have != h2_nameplate.grant_told[controller])
		{
			platform_log("nameplate: player %d's Halo 3 grant %s the host (machine %d)", (int)controller,
				have ? "told" : "taken back from", (int)own);
		}
		h2_nameplate.grant_told[controller] = have;
	}
}

/* (a joiner) its players' grants to the host, every so often */
static void h2_nameplate_joiner_tell(short own, unsigned long now)
{
	struct h2_nameplate_grant_message message;
	short controller;

	if (h2_nameplate.told_at && now - h2_nameplate.told_at < H2_NAMEPLATE_RESEND_MS)
		return;
	h2_nameplate.told_at = now;
	for (controller = 0; controller < H2_NAMEPLATE_PLAYERS; controller++)
	{
		memset(&message, 0, sizeof(message));
		if (!delta_peer_game_local_nameplate(controller, h2_nameplate.title, message.grant, message.issuer))
			continue;
		message.version = H2_NAMEPLATE_VERSION;
		message.direction = 0;
		message.controller = (byte)controller;
		message.title = (byte)h2_nameplate.title;
		h2_nameplate_send(NONE, &message, (int)sizeof(message));
		if (h2_nameplate_log())
			platform_log("nameplate: player %d's grant told the host (machine %d)", (int)controller, (int)own);
	}
	if (h2_nameplate.title == 3)
		h3_grant_joiner_tell(own);
}

void h2_nameplate_lobby_tick(void)
{
	struct network_game *game = network_game_get_game();
	struct network_game_client *client = global_network_game_client_get();
	boolean host = global_network_game_server_get() != NULL;
	unsigned long now = system_milliseconds();
	short own;

	/* (the joiners' Halo 3 grants a host kept: forgotten when it hosts no game) */
	if (!host && h2_nameplate.grants_kept)
	{
		h3_armor_grants_forget();
		h2_nameplate.grants_kept = FALSE;
	}
	if (!h2_nameplate_lobby() || !delta_peer_game_on_delta())
	{
		if (h2_nameplate.on)
			h2_nameplate_reset();
		h2_nameplate.on = FALSE;
		return;
	}
	if (!h2_nameplate.on || h2_nameplate.title != h2_nameplate_title())
	{
		h2_nameplate_reset();
		h2_nameplate.title = h2_nameplate_title();
	}
	h2_nameplate.on = TRUE;
	own = client ? network_game_client_get_machine_index(client) : NONE;
	if (host)
	{
		h2_nameplate_host_check(game, own, now);
		h2_nameplate_host_tell(game, own, now);
	}
	else if (own >= 0)
		h2_nameplate_joiner_tell(own, now);
}

boolean h2_nameplate_lobby_message(long machine_index, void const *message, long size)
{
	byte narrow[sizeof(struct h3_grant_message) + sizeof(struct h2_nameplate_table_message) + 64];
	struct distributed_message_header const *header;
	boolean host = global_network_game_server_get() != NULL;
	int narrow_size;

	if (!h2_nameplate_title() || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	if (header->type != H2_NAMEPLATE_KIND)
		return FALSE;
	/* (a dedicated server has no menus to tick its lobby: ticked here) */
	if (machine_index != NONE && dedicated_server_active())
		h2_nameplate_lobby_tick();
	/* (a joiner's Halo 3 grant: kept for the game past the lobby, so taken
	whenever this machine hosts a Halo 3 game on Delta; checked against the
	player's card when its armor is - h3_armor.c) */
	if (machine_index != NONE && narrow_size >= (int)sizeof(*header) + 4 && narrow[sizeof(*header) + 1] == 2)
	{
		struct h3_grant_message told;

		if (!host || halo2_mode_game() != 3 || network_wire_crossplay() || !delta_peer_game_on_delta() ||
			narrow_size < (int)sizeof(told) || machine_index < 0 || machine_index >= H2_NAMEPLATE_MACHINES ||
			narrow[sizeof(*header)] != H2_NAMEPLATE_VERSION || narrow[sizeof(*header) + 3] != 3)
		{
			return TRUE;
		}
		memcpy(&told, narrow, sizeof(told));
		if (told.controller >= H2_NAMEPLATE_PLAYERS)
			return TRUE;
		h3_armor_grant_told(machine_index, told.controller, told.grant, told.issuer);
		h2_nameplate.grants_kept = TRUE;
		return TRUE;
	}
	/* (dropped: not in a lobby on Delta, another version or title) */
	if (!h2_nameplate.on || narrow_size < (int)sizeof(*header) + 4 || narrow[sizeof(*header)] != H2_NAMEPLATE_VERSION ||
		narrow[sizeof(*header) + 3] != (byte)h2_nameplate.title)
	{
		return TRUE;
	}
	if (machine_index != NONE)
	{
		struct h2_nameplate_grant_message told;

		/* (a joiner's grant: its own player's, its machine as this host has
		it; checked at the next tick) */
		if (!host || narrow_size < (int)sizeof(told) || machine_index < 0 || machine_index >= H2_NAMEPLATE_GRANT_MACHINES)
			return TRUE;
		memcpy(&told, narrow, sizeof(told));
		if (told.direction != 0 || told.controller >= H2_NAMEPLATE_PLAYERS)
			return TRUE;
		if (!h2_nameplate.grants[machine_index][told.controller].have ||
			memcmp(h2_nameplate.grants[machine_index][told.controller].grant, told.grant, sizeof(told.grant)) ||
			memcmp(h2_nameplate.grants[machine_index][told.controller].issuer, told.issuer, sizeof(told.issuer)))
		{
			h2_nameplate.grants[machine_index][told.controller].have = TRUE;
			memcpy(h2_nameplate.grants[machine_index][told.controller].grant, told.grant, sizeof(told.grant));
			memcpy(h2_nameplate.grants[machine_index][told.controller].issuer, told.issuer, sizeof(told.issuer));
			h2_nameplate.grants[machine_index][told.controller].checked_at = 0;
			h2_nameplate.levels[machine_index][told.controller] = H2_NAMEPLATE_UNKNOWN;
		}
		/* (a dedicated server has no menus to tick its lobby: checked and
		told as its joiners tell it) */
		if (dedicated_server_active())
		{
			unsigned long now = system_milliseconds();

			h2_nameplate_host_check(network_game_get_game(), NONE, now);
			h2_nameplate_host_tell(network_game_get_game(), NONE, now);
		}
		return TRUE;
	}
	if (!host)
	{
		struct h2_nameplate_table_message told;
		int k;

		/* (the host's word, for every machine) */
		if (narrow_size < (int)(sizeof(told) - sizeof(told.entries)))
			return TRUE;
		memset(&told, 0, sizeof(told));
		memcpy(&told, narrow, (size_t)MIN(narrow_size, (int)sizeof(told)));
		if (told.direction != 1 || told.count > H2_NAMEPLATE_ENTRIES ||
			narrow_size < (int)(sizeof(told) - sizeof(told.entries) + told.count * sizeof(told.entries[0])))
		{
			return TRUE;
		}
		for (k = 0; k < told.count; k++)
		{
			if (told.entries[k].level <= 7)
				h2_nameplate_set(told.entries[k].machine, told.entries[k].controller, told.entries[k].level);
		}
	}
	return TRUE;
}
