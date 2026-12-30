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
the stamp as 16 bits little endian, a byte of the host's physics - bit 0:
its vehicles' hulls on Rukus, halo2.physics_engine "rukus", which the
joiner then plays with too (h2_jolt_hull.c) - and three bytes of the
digest of what the host's level plays by, little endian (h2_tag_map_digest;
0 none: a build before it sent 0 there, as it did the physics byte, classic).
A joiner on the other set of the map's files (an Xbox one on MCC's, let in
for a map measured to play the same: halo2_mode.c's join check) whose own
digest is another leaves and says so. A joiner whose stamp
is another leaves the game and says why. The site's matchmaking keeps them
apart before that: a pool server's status and a copy's search both say the
stamp (h2_net_stamp_build), and a match goes only to a server of its
players' stamp (12-29: a Halo 2 pool server three days older than its
0.9.3a joiner, stamp 1 against 4, was given the match, and the joiner left
as the game started). A build before this one drops the
message as a kind it does not know and plays on as it did. A host before
this one sends none: its joiner, H2_NET_STAMP_WAIT after its game has
started with no stamp heard, leaves too and says why (12-22: a Halo 2
server a day older than its joiner built another set of the kit's tags, and
the joiner never saw its own player - only the sky - with nothing said).
Halo 1 games never carry it (h2_net_kinds.c).

HALO_H2_BUILD_STAMP_TEST=<number>: this copy's stamp, for a test of the
refusal with one build.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "networking/network_game_globals.h"

#include "network_distributed.h"
#include "halo2_mode.h"
#include "halo_join_reasons.h"
#include "h2_jolt_hull.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* raise with the level builders' output and the modes' message layouts
(2: 0.9.3a, 12-28 - a 0.9.3 server and a 0.9.3a joiner disagreed on
Halo 2's level objects and the joiner never spawned, with stamp 1 on both;
3: 0.9.4 - the tags a message names go as their keys, h2_tag_map.c;
4: 0.9.3a, 12-28 - a Halo 3 server, with no frame pass, made other effects'
sheets than its joiner: 72 more tags on Guardian, h3_effects.inc;
5: Halo 3's equipment message carries the host's grenade detonations, whose
things every machine throws and only the host's damage, h3_grenades.c) */
#define H2_NET_BUILD_STAMP 5

enum
{
	H2_NET_STAMP_VERSION = 1,
	H2_NET_STAMP_ENTRY_SIZE = 8,
	/* (a joiner: how long a started game may go without the host's stamp) */
	H2_NET_STAMP_WAIT = 20000,
	/* (a joiner: a pause this long between looks is a stall of this machine,
	or a new map's load when the map changed meanwhile) */
	H2_NET_STAMP_LOAD_GAP = 3000,
};

struct h2_net_stamp_message
{
	struct distributed_message_header header;
	unsigned char entry[H2_NET_STAMP_ENTRY_SIZE];
};

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
void platform_show_message(char const *title, char const *text);
boolean h2_net_kinds_on(void);
void h2_menu_join_refused(char const *text);
unsigned long h2_tag_map_digest(void);
boolean h2_tag_map_other_set(void);

/* (the maps loaded: halo2_mode_map_loaded. Not halo_map_generation, which a Halo 3 mission made in parts also moves
at each structure BSP put in - h3_level_parts.inc) */
extern unsigned long halo_scenario_generation;

static struct
{
	/* (a joiner) its host's stamp was another: the game is left at the next look */
	boolean refused;
	/* (a joiner) the last host's stamp said in the log */
	long said;
	/* (a joiner) when the host's stamp last came, when this game was last
	looked at, when the current stretch of looks began (after a load) and
	when its started game was first seen; 0: not yet */
	unsigned long heard_at, looked_at, looks_since, started_at;
	/* (a joiner) the map loads counted at the last look */
	unsigned long looked_generation;
	/* (a joiner) this stretch's game was left for its missing stamp */
	boolean gave_up;
	/* (a joiner) the host's physics byte, -1 none heard yet (each host that
	keeps a joiner tells its stamp after each load, so it is never stale) */
	int host_physics;
} h2_net_stamp = { FALSE, 0, 0, 0, 0, 0, 0, FALSE, -1 };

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

/* (the site's matchmaking: a pool server's status says it, server_matchmaking.c,
and a copy's search does, browser.c, so the site puts a copy only with a server
of its own stamp; this copy's, HALO_H2_BUILD_STAMP_TEST's too) */
unsigned int h2_net_stamp_build(void)
{
	return h2_net_stamp_own();
}

int h2_net_stamp_host_physics(void)
{
	return h2_net_stamp.host_physics;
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
	message.entry[4] = h2_jolt_hull_engine_rukus() ? H2_NET_STAMP_PHYSICS_RUKUS : 0;
	{
		unsigned long digest = h2_tag_map_digest();

		message.entry[5] = (unsigned char)digest;
		message.entry[6] = (unsigned char)(digest >> 8);
		message.entry[7] = (unsigned char)(digest >> 16);
	}
	distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_h2_build_stamp, 1,
		(word)sizeof(message));
}

static void h2_net_stamp_say_text(char const *text);

/* (a joiner) why it leaves: the host's build newer than this one, or older
(or one from before the stamp) */
static void h2_net_stamp_say(boolean newer)
{
	char const *title = halo2_mode_game() == 3 ? "Halo 3" : "Halo 2";
	char text[160];

#ifdef HALO_CONSOLE_STAMP_WORDS
	/* (a console build that knows its builds and the PCs' differ for now: its own words, newer or older alike) */
	(void)newer;
	(void)title;
	snprintf(text, sizeof(text), "%s", HALO_CONSOLE_STAMP_WORDS);
#else
	if (newer)
		snprintf(text, sizeof(text), "This server runs a newer version of %s for Chupathingy. Update the game to join it.", title);
	else
		snprintf(text, sizeof(text), "This server runs an older version of %s for Chupathingy. Pick another game.", title);
#endif
	h2_net_stamp_say_text(text);
}

/* (the line said as the game is left) */
static void h2_net_stamp_say_text(char const *text)
{
	if (halo2_mode_game() == 2)
	{
		platform_log("%s: %s", JOIN_FAILED_TITLE, text);
		h2_menu_join_refused(text);
	}
	/* (Halo 3's front end: its own dialog; without the front end, the message box) */
	else if (!halo2_mode_join_message(text))
		platform_show_message(JOIN_FAILED_TITLE, text);
}

/* (network_distributed.c, a joiner: the host's stamp) */
void h2_net_stamp_handle(void const *entries, short count, long machine_index)
{
	unsigned char const *entry = (unsigned char const *)entries;
	unsigned int theirs, mine = h2_net_stamp_own();

	if (machine_index != NONE || count < 1 || !h2_net_kinds_on() || global_network_game_server_get() ||
		entry[0] != H2_NET_STAMP_VERSION)
	{
		return;
	}
	theirs = (unsigned int)entry[2] | (unsigned int)entry[3] << 8;
	h2_net_stamp.heard_at = system_milliseconds() | 1;
	if (h2_net_stamp.host_physics != (int)entry[4])
		platform_log("halo2: the host plays its vehicles on %s", (entry[4] & H2_NET_STAMP_PHYSICS_RUKUS) ? "Rukus" : "the classic physics");
	h2_net_stamp.host_physics = (int)entry[4];
	/* (a joiner on the other set of the map's files: the host's level must
	play as this one does) */
	if (theirs == mine && h2_tag_map_other_set())
	{
		unsigned long host_digest = (unsigned long)entry[5] | (unsigned long)entry[6] << 8 | (unsigned long)entry[7] << 16;
		unsigned long digest = h2_tag_map_digest();

		if (host_digest && digest && host_digest != digest)
		{
			char text[160];

			if (h2_net_stamp.refused)
				return;
			h2_net_stamp.refused = TRUE;
			h2_net_stamp.said = 0;
			platform_log("halo%d: leaving the game: the host's level plays by %06lx, ours by %06lx (the other set of files)",
				halo2_mode_game(), host_digest, digest);
			snprintf(text, sizeof(text), "This server's map plays differently from your files. Pick another game.");
			h2_net_stamp_say_text(text);
			return;
		}
		if (h2_net_stamp.said != (long)theirs)
			platform_log("halo%d: the host's level plays by %06lx, as ours does (the other set of files)", halo2_mode_game(),
				host_digest);
	}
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
	platform_log("halo2: leaving the game: the host's build stamp is %u, ours %u", theirs, mine);
	h2_net_stamp_say(theirs > mine);
}

/* (network_client_manager.c, each look of a joiner in a game; started: the
host has started it) TRUE once: the host's build is another, or it said
nothing of its build H2_NET_STAMP_WAIT into the game (a host from before
the stamp), and the game is left */
boolean h2_net_stamp_refused(boolean started)
{
	unsigned long now = system_milliseconds() | 1;
	boolean refused = h2_net_stamp.refused;

	h2_net_stamp.refused = FALSE;
	/* (a pause between looks with another map loaded meanwhile: the host
	tells the stamp again once this machine has loaded it. A pause on the
	same map - a stall of this machine a few seconds long after the stamp
	came - is no load: the stamp heard stays heard, or the game was left
	H2_NET_STAMP_WAIT later as an older host's. Counted by the maps loaded: a Halo 3 co-op joiner that waited 3 s or
	more for a structure BSP's part as it switched to it took that for a load, and left its host's game 20 s later
	as "an older version") */
	if (!h2_net_stamp.looked_at ||
		(now - h2_net_stamp.looked_at >= H2_NET_STAMP_LOAD_GAP && h2_net_stamp.looked_generation != halo_scenario_generation))
	{
		h2_net_stamp.looks_since = h2_net_stamp.looked_at ? h2_net_stamp.looked_at : now;
		h2_net_stamp.started_at = 0;
		h2_net_stamp.gave_up = FALSE;
	}
	/* (a stall of this machine in the game - its first frames drawn on a slow
	machine: nothing read meanwhile, so the stamp the host sent may still be
	waiting to be read - is not counted in the wait: H2_NET_STAMP_WAIT is
	the time this machine was looking) */
	else if (h2_net_stamp.started_at && now - h2_net_stamp.looked_at >= H2_NET_STAMP_LOAD_GAP)
		h2_net_stamp.started_at += now - h2_net_stamp.looked_at;
	h2_net_stamp.looked_at = now;
	h2_net_stamp.looked_generation = halo_scenario_generation;
	if (refused || !h2_net_kinds_on() || global_network_game_server_get() || network_game_is_splitscreen_local())
		return refused;
	if (!started)
		return FALSE;
	if (!h2_net_stamp.started_at)
		h2_net_stamp.started_at = now;
	/* (heard since this stretch's load: a host of the stamp) */
	if (h2_net_stamp.heard_at && (long)(h2_net_stamp.heard_at - h2_net_stamp.looks_since) >= 0)
		return FALSE;
	if (h2_net_stamp.gave_up || now - h2_net_stamp.started_at < H2_NET_STAMP_WAIT)
		return FALSE;
	h2_net_stamp.gave_up = TRUE;
	platform_log("halo2: leaving the game: the host told no build stamp in %d s (a build from before the stamp)",
		(int)(H2_NET_STAMP_WAIT / 1000));
	h2_net_stamp_say(FALSE);
	return TRUE;
}
