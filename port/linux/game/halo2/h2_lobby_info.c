/*
H2_LOBBY_INFO.C

(Halo 2 mode, lobby round 6) What a dedicated server's pregame lobby shows
of the server beyond its game settings record: its playlist's title and
which of the playlist's games is next. The record has the server's name,
its next game type and map, its players and seats, but nothing of its
playlist, so Halo 2's lobby card - which names a matchmaking playlist
where a custom game says "Custom Game" - had only the server's name.

The server tells each machine in its lobby every few seconds, on the
connection streams as the lobby's emblems are (h2_emblem_net.c, kind 54):
kind 56, a version byte, the entry (from 1) and the count of entries, and
the title (31 characters at most, ASCII). A build without it drops the
message as a kind it does not know; a host that never sends it leaves the
card as before. The title is the server's HALO_DEDICATED_PLAYLIST_TITLE;
without it none is sent and the card shows the server's name.
*/

#include "cseries.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "networking/network_server_manager.h"
#include "bungie_net/common/message_header.h"

#include "network_distributed.h"
#include "network_wire.h"
#include "halo2_mode.h"
#include "../../host/dedicated.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);
word network_game_server_get_state(struct network_game_server *server, short *substate);

enum
{
	H2_LOBBY_INFO_KIND = 56,
	H2_LOBBY_INFO_VERSION = 1,
	H2_LOBBY_INFO_TITLE_SIZE = 32,
	/* (told again this often: a joiner that came in after) */
	H2_LOBBY_INFO_RESEND_MS = 2000,
	/* (a joiner's: kept this long after it was told) */
	H2_LOBBY_INFO_KEPT_MS = 10000,
	/* (network_server_manager.c's server states: the lobby's) */
	H2_LOBBY_INFO_SERVER_PREGAME = 0,
};

struct h2_lobby_info_message
{
	struct distributed_message_header header;
	byte version;
	byte unused;
	short entry;
	short entry_count;
	char title[H2_LOBBY_INFO_TITLE_SIZE];
};

static struct
{
	/* (a joiner's: what its host told it last, and the game it was for) */
	boolean known;
	struct h2_lobby_info_message told;
	unsigned long told_at_joiner;
	/* (the server's) */
	unsigned long told_at;
	short told_machines;
} h2_lobby_info;

static void h2_lobby_info_title(char *title, size_t size)
{
	char const *setting = getenv("HALO_DEDICATED_PLAYLIST_TITLE");
	size_t n, k;

	title[0] = 0;
	if (!setting)
		return;
	for (n = 0, k = 0; setting[k] && n + 1 < size; k++)
	{
		if (setting[k] >= 0x20 && setting[k] < 0x7F)
			title[n++] = setting[k];
	}
	title[n] = 0;
}

/* (main.c, each frame after the dedicated server's director) a dedicated
server's lobby told its playlist */
void h2_lobby_info_update(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = network_game_get_game();
	struct h2_lobby_info_message message;
	struct dedicated_status status;
	unsigned long now = system_milliseconds();
	byte wide[sizeof(message) + 64];
	int wide_size;
	word header = 0;
	long k;

	if (!halo2_mode_active() || !dedicated_server_active() || !server || !game || network_wire_crossplay() ||
		network_game_server_get_state(server, NULL) != H2_LOBBY_INFO_SERVER_PREGAME)
	{
		return;
	}
	if (h2_lobby_info.told_at && now - h2_lobby_info.told_at < H2_LOBBY_INFO_RESEND_MS)
		return;
	h2_lobby_info.told_at = now;
	memset(&message, 0, sizeof(message));
	h2_lobby_info_title(message.title, sizeof(message.title));
	if (!message.title[0])
		return;
	dedicated_server_get_status(&status);
	message.version = H2_LOBBY_INFO_VERSION;
	message.entry = (short)(status.entry_count > 0 ? status.entry + 1 : 0);
	message.entry_count = (short)status.entry_count;
	build_message_header(&header, (word)sizeof(message), 2, 0);
	memcpy(&message.header.header, &header, sizeof(header));
	message.header.type = H2_LOBBY_INFO_KIND;
	message.header.count = 1;
	message.header.game_time = 0;
	wide_size = network_distributed_share_widen(TRUE, &message, (int)sizeof(message), wide, (int)sizeof(wide));
	if (!wide_size)
		return;
	for (k = 0; k < game->machine_count; k++)
	{
		long machine_index = game->machines[k].machine_index;

		/* (the server's own machine, #0, has no player) */
		if (machine_index > 0)
			network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
	}
	if (game->machine_count != h2_lobby_info.told_machines)
	{
		h2_lobby_info.told_machines = game->machine_count;
		platform_log("h2 lobby: the playlist \"%s\" (game %d of %d) told the lobby's %d machines", message.title, (int)message.entry,
			(int)message.entry_count, (int)game->machine_count - 1);
	}
}

/* (network_client_message_handler.c) a stream message from the host: TRUE
if it was the lobby's info (taken or dropped) */
boolean h2_lobby_info_message(void const *message, long size)
{
	byte narrow[sizeof(struct h2_lobby_info_message) + 64];
	struct h2_lobby_info_message told;
	int narrow_size;
	struct distributed_message_header const *header;

	if (!halo2_mode_active() || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	narrow_size = network_distributed_share_narrow(FALSE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	if (header->type != H2_LOBBY_INFO_KIND)
		return FALSE;
	if (narrow_size < (int)sizeof(told))
		return TRUE;
	memcpy(&told, narrow, sizeof(told));
	if (told.version != H2_LOBBY_INFO_VERSION)
		return TRUE;
	told.title[H2_LOBBY_INFO_TITLE_SIZE - 1] = 0;
	{
		long k;

		for (k = 0; told.title[k]; k++)
		{
			if (told.title[k] < 0x20 || told.title[k] >= 0x7F)
				told.title[k] = '?';
		}
	}
	if (global_network_game_server_get())
		return TRUE;
	if (!h2_lobby_info.known || strcmp(told.title, h2_lobby_info.told.title) || told.entry != h2_lobby_info.told.entry)
		platform_log("h2 lobby: the server's playlist \"%s\", game %d of %d", told.title, (int)told.entry, (int)told.entry_count);
	h2_lobby_info.told = told;
	h2_lobby_info.known = TRUE;
	h2_lobby_info.told_at_joiner = system_milliseconds();
	return TRUE;
}

/* (h2_menu.c, the lobby's card) the playlist's title the host told this
machine lately - the server tells it every few seconds, so a title from a
server left before is not kept -, or NULL */
char const *h2_lobby_info_playlist_title(void)
{
	if (!h2_lobby_info.known || !global_network_game_client_get() || !h2_lobby_info.told.title[0] ||
		system_milliseconds() - h2_lobby_info.told_at_joiner > H2_LOBBY_INFO_KEPT_MS)
	{
		return NULL;
	}
	return h2_lobby_info.told.title;
}
