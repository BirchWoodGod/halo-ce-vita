/*
H2_NET_STAMP.C

(Halo 2 and Halo 3 modes) The build stamp a host of those modes tells each
machine that joins its game, and a joiner's check of it.

Halo 2 and Halo 3 hosts advertise Halo 1's network version with the closed
bit (titles.h), and a join checks the map's files (halo2_mode_map_identity),
not the build. But in these modes the build is part of what the machines
must share: each one makes the level's objects from the map as it loads
(h2_level.c, h3_level.c), at the same indices as the host's, and reads the
modes' own message kinds by their layouts. Two builds that differ in either
joined each other and disagreed without a word: props that never move,
weapons and vehicles where the other machine has something else.

H2_NET_BUILD_STAMP is one number for both: raise it with any change to what
the level builders make (objects, their order, their tags) and with any
change to the layout or meaning of a Halo 2 or Halo 3 mode's message kind.
The host sends it to a machine when that machine has loaded
(_distributed_message_h2_build_stamp, reliably: a version byte, the title,
the stamp as 16 bits little endian, four bytes of 0). A joiner whose stamp
is another leaves the game and says why. A build before this one drops the
message as a kind it does not know and plays on as it did; a host before
this one sends none and is checked for nothing. Halo 1 games never carry it
(h2_net_kinds.c).

HALO_H2_BUILD_STAMP_TEST=<number>: this copy's stamp, for a test of the
refusal with one build.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "networking/network_game_globals.h"

#include "network_distributed.h"
#include "halo2_mode.h"
#include "halo_join_reasons.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* raise with the level builders' output and the modes' message layouts */
#define H2_NET_BUILD_STAMP 1

enum
{
	H2_NET_STAMP_VERSION = 1,
	H2_NET_STAMP_ENTRY_SIZE = 8,
};

struct h2_net_stamp_message
{
	struct distributed_message_header header;
	unsigned char entry[H2_NET_STAMP_ENTRY_SIZE];
};

void platform_log(char const *format, ...);
void platform_show_message(char const *title, char const *text);
boolean h2_net_kinds_on(void);
void h2_menu_join_refused(char const *text);

static struct
{
	/* (a joiner) its host's stamp was another: the game is left at the next look */
	boolean refused;
	/* (a joiner) the last host's stamp said in the log */
	long said;
} h2_net_stamp;

static unsigned int h2_net_stamp_own(void)
{
	static long own = -1;

	if (own < 0)
	{
		char const *test = getenv("HALO_H2_BUILD_STAMP_TEST");

		own = test && atoi(test) > 0 ? atoi(test) & 0xFFFF : H2_NET_BUILD_STAMP;
	}
	return (unsigned int)own;
}

unsigned short h2_net_stamp_entry_size(void)
{
	return H2_NET_STAMP_ENTRY_SIZE;
}

/* (network_distributed.c, the host: a machine has loaded) */
void h2_net_stamp_send(long machine_index)
{
	struct h2_net_stamp_message message;
	unsigned int stamp = h2_net_stamp_own();

	if (!h2_net_kinds_on() || machine_index == NONE || !global_network_game_server_get())
		return;
	memset(&message, 0, sizeof(message));
	message.entry[0] = H2_NET_STAMP_VERSION;
	message.entry[1] = (unsigned char)halo2_mode_game();
	message.entry[2] = (unsigned char)(stamp & 0xFF);
	message.entry[3] = (unsigned char)(stamp >> 8);
	distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_h2_build_stamp, 1,
		(word)sizeof(message));
}

/* (network_distributed.c, a joiner: the host's stamp) */
void h2_net_stamp_handle(void const *entries, short count, long machine_index)
{
	unsigned char const *entry = (unsigned char const *)entries;
	unsigned int theirs, mine = h2_net_stamp_own();
	char text[160];

	if (machine_index != NONE || count < 1 || !h2_net_kinds_on() || global_network_game_server_get() ||
		entry[0] != H2_NET_STAMP_VERSION)
	{
		return;
	}
	theirs = (unsigned int)entry[2] | (unsigned int)entry[3] << 8;
	if (theirs == mine)
	{
		if (h2_net_stamp.said != (long)theirs)
			platform_log("halo2: the host's build stamp is ours (%u)", theirs);
		h2_net_stamp.said = (long)theirs;
		return;
	}
	h2_net_stamp.said = 0;
	if (h2_net_stamp.refused)
		return;
	h2_net_stamp.refused = TRUE;
	snprintf(text, sizeof(text), theirs > mine ?
		"This server runs a newer build of the game than yours. Update the game to join it." :
		"This server runs an older build of the game than yours. Ask its host to update.");
	platform_log("halo2: leaving the game: the host's build stamp is %u, ours %u", theirs, mine);
	if (halo2_mode_game() == 2)
	{
		platform_log("%s: %s", JOIN_FAILED_TITLE, text);
		h2_menu_join_refused(text);
	}
	else
		platform_show_message(JOIN_FAILED_TITLE, text);
}

/* (network_client_manager.c, each look of a joiner in a game) TRUE once:
the host's build is another, and the game is left */
boolean h2_net_stamp_refused(void)
{
	boolean refused = h2_net_stamp.refused;

	h2_net_stamp.refused = FALSE;
	return refused;
}
