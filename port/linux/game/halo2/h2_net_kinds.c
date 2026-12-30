/*
H2_NET_KINDS.C

(Halo 2 and Halo 3 modes) The distributed message kinds that only those
modes' games carry: the props' places (50), the medals (52), the emblems
(53), dual wielding (55), the host's build stamp (57), Halo 3's appearances
(60), its equipment (62), its host migration (63) and its Forge edits (92). (The lobby's own on the connection streams, 54,
56 and 61, ask h2_net_kinds_on() where they are sent and read.)

A Halo 1 game never has them, whichever build plays it: its other machines
may be older builds of this project or other projects' clients and hosts,
and what those make of a kind they do not know is theirs to say. So a copy
that is not in Halo 2 or Halo 3 mode sends none of them and reads none of
them: network_distributed.c asks here before a message of such a kind goes
out (it does not) and when one comes in (a kind it does not know, as in a
build without the mode), and each module's own test asks h2_net_kinds_on().

HALO_NET_KIND_LOG=1: a line every ten seconds of how many messages of each
kind this copy has sent in the game so far, and a line for the first of
these kinds held back, for a test's proof.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "networking/network_game_globals.h"

#include "network_distributed.h"
#include "halo2_mode.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

enum
{
	H2_NET_KIND_LOG_MS = 10000,
};

static struct
{
	unsigned long sent[256];
	unsigned long held_back[256];
	unsigned long logged_at;
	unsigned long generation;
} h2_net_kinds;

static boolean h2_net_kind_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_NET_KIND_LOG") != NULL && atoi(getenv("HALO_NET_KIND_LOG")) != 0;
	return on != 0;
}

boolean h2_net_kinds_on(void)
{
	return halo2_mode_active();
}

boolean h2_net_kind(int type)
{
	switch (type)
	{
	case _distributed_message_props_states:
	case _distributed_message_h2_medals:
	case _distributed_message_h2_emblems:
	case _distributed_message_h2_dual_wield:
	case _distributed_message_h2_build_stamp:
	case _distributed_message_h2_boot_request:
	case _distributed_message_h3_appearance:
	case _distributed_message_h3_equipment:
	case _distributed_message_h3_host_migration:
	case _distributed_message_h3_forge_edits:
		return TRUE;
	}
	return FALSE;
}

/* (network_distributed.c, before a message goes out) TRUE: not sent, a
Halo 2 or Halo 3 mode's kind in a game that is neither's */
boolean h2_net_kind_held_back(int type)
{
	if (!h2_net_kind(type) || h2_net_kinds_on())
		return FALSE;
	if (type >= 0 && type < 256 && !h2_net_kinds.held_back[type]++ && h2_net_kind_log())
		platform_log("network kinds: kind %d is not sent in this game (not a Halo 2 or Halo 3 mode's)", type);
	return TRUE;
}

/* (network_distributed.c) whether this copy reads the kind now */
boolean h2_net_kind_known(int type)
{
	return h2_net_kind(type) && h2_net_kinds_on();
}

/* (network_distributed.c, each message as its header is filled) */
void h2_net_kind_sent(int type, int size)
{
	extern unsigned long halo_map_generation;
	unsigned long now;
	char text[1024];
	int at = 0, kind;

	(void)size;
	if (!h2_net_kind_log() || type < 0 || type >= 256)
		return;
	if (h2_net_kinds.generation != halo_map_generation)
	{
		memset(h2_net_kinds.sent, 0, sizeof(h2_net_kinds.sent));
		memset(h2_net_kinds.held_back, 0, sizeof(h2_net_kinds.held_back));
		h2_net_kinds.generation = halo_map_generation;
	}
	h2_net_kinds.sent[type]++;
	now = system_milliseconds();
	if (h2_net_kinds.logged_at && now - h2_net_kinds.logged_at < H2_NET_KIND_LOG_MS)
		return;
	h2_net_kinds.logged_at = now;
	text[0] = 0;
	for (kind = 0; kind < 256 && at < (int)sizeof(text) - 24; kind++)
	{
		if (h2_net_kinds.sent[kind])
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d:%lu", kind, h2_net_kinds.sent[kind]);
	}
	platform_log("network kinds: sent so far, kind:messages -%s", text);
}
