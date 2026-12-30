/*
H2_BETRAYAL.C

Halo 2's betrayal boot in a network game (h2_betrayal.h), by the rules in
h2_betrayal_rules.h: on in every Halo 2 network game, with no setting, as
the Xbox had it (Milenko, #4206). The host keeps every player's score for
the game (the one change from the original, which trusted the betrayer's
own console to keep it between games), and a betrayed player whose betrayer
is at the limit may boot the betrayer's machine for 10 seconds.

This first part is the host's: the scores, each player's prompt, and the
boot itself (h2_betrayal_boot). Still to come: the prompt on the HUD with
the betrayer's name (src/player_hint_drawing.cpp in Kirk's Halo 2 decomp),
holding the action button to ask (src/player_lifecycle.cpp), and a client's
request to its host, on distributed kind 59, _distributed_message_h2_boot_request
(held in network_distributed.h; simulation_event_request_player_boot in the
original).

HALO_H2_BETRAYAL_LOG=1: a line for each betrayal, prompt and boot.
*/

#include "cseries.h"
#include "halo_port_limits.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_server_manager.h"
#include "units/units.h"

#include "h2_betrayal.h"
#include "h2_betrayal_rules.h"
#include "h2_rules.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

/* ---------- globals */

enum
{
	H2_BETRAYAL_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H2_BETRAYAL_MACHINES = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
};

static struct
{
	/* a Halo 2 level's network game, hosted here */
	boolean hosting;
	/* each player's score and prompt, by absolute index, and the player
	last seen in each slot (another one there starts from nothing) */
	struct h2_betrayal_score scores[H2_BETRAYAL_PLAYERS];
	struct h2_betrayal_prompt prompts[H2_BETRAYAL_PLAYERS];
	long players[H2_BETRAYAL_PLAYERS];
	/* each machine's boots asked for */
	struct h2_betrayal_boots boots[H2_BETRAYAL_MACHINES];
} h2_betrayal;

/* ---------- private code */

static boolean h2_betrayal_logging(void)
{
	return getenv("HALO_H2_BETRAYAL_LOG") != NULL;
}

static long h2_betrayal_slot(long player_index)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute >= 0 && absolute < H2_BETRAYAL_PLAYERS ? absolute : NONE;
}

static void h2_betrayal_slot_clear(long slot)
{
	memset(&h2_betrayal.scores[slot], 0, sizeof(h2_betrayal.scores[slot]));
	h2_betrayal_prompt_reset(&h2_betrayal.prompts[slot]);
}

/* ---------- public code */

void h2_betrayal_game_start(void)
{
	long slot;

	memset(&h2_betrayal, 0, sizeof(h2_betrayal));
	for (slot = 0; slot < H2_BETRAYAL_PLAYERS; slot++)
	{
		h2_betrayal_prompt_reset(&h2_betrayal.prompts[slot]);
		h2_betrayal.players[slot] = NONE;
	}
	h2_betrayal.hosting = h2_rules_level() && game_engine != NULL && global_network_game_server_get() != NULL;
	if (h2_betrayal.hosting && h2_betrayal_logging())
		platform_log("h2 betrayal: a Halo 2 network game hosted here: betrayal boot on");
}

void h2_betrayal_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long now = system_milliseconds();
	long slot;

	if (!h2_betrayal.hosting)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		boolean alive = unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

		slot = h2_betrayal_slot(iterator.datum_index);
		if (slot == NONE)
			continue;
		if (h2_betrayal.players[slot] != iterator.datum_index)
		{
			h2_betrayal_slot_clear(slot);
			h2_betrayal.players[slot] = iterator.datum_index;
		}
		h2_betrayal_score_update(&h2_betrayal.scores[slot], now);
		/* (a respawn ends the prompt, and the next betrayer may be asked about) */
		if (alive && h2_betrayal.prompts[slot].betrayer != -1)
			h2_betrayal_prompt_reset(&h2_betrayal.prompts[slot]);
	}
	for (slot = 0; slot < H2_BETRAYAL_MACHINES; slot++)
		h2_betrayal_boots_update(&h2_betrayal.boots[slot], now);
}

void h2_betrayal_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire)
{
	unsigned long now = system_milliseconds();
	long killer, dead;

	if (!h2_betrayal.hosting || !friendly_fire || killing_player_index == NONE || dead_player_index == NONE ||
		killing_player_index == dead_player_index)
	{
		return;
	}
	killer = h2_betrayal_slot(killing_player_index);
	dead = h2_betrayal_slot(dead_player_index);
	if (killer == NONE || dead == NONE)
		return;
	h2_betrayal_kill(&h2_betrayal.scores[killer], now);
	if (h2_betrayal_logging())
	{
		platform_log("h2 betrayal: player %ld betrayed player %ld: score %d%s", killer, dead,
			(int)h2_betrayal.scores[killer].level, h2_betrayal.scores[killer].reached ? " (at the limit)" : "");
	}
	if (h2_betrayal_prompt_betrayed(&h2_betrayal.prompts[dead], killing_player_index, &h2_betrayal.scores[killer], now) &&
		h2_betrayal_logging())
	{
		platform_log("h2 betrayal: player %ld may boot player %ld for 10 seconds", dead, killer);
	}
}

long h2_betrayal_prompt_betrayer(long player_index)
{
	long slot = h2_betrayal_slot(player_index);

	if (!h2_betrayal.hosting || slot == NONE || !h2_betrayal_prompt_shown(&h2_betrayal.prompts[slot], system_milliseconds()))
		return NONE;
	return h2_betrayal.prompts[slot].betrayer;
}

boolean h2_betrayal_boot(long player_index)
{
	unsigned long now = system_milliseconds();
	long slot = h2_betrayal_slot(player_index);
	long betrayer_index = h2_betrayal_prompt_betrayer(player_index);
	struct player_datum *asker = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct player_datum *betrayer = betrayer_index != NONE ? player_try_and_get(betrayer_index) : NULL;
	long asker_machine, betrayer_machine;

	if (slot == NONE || !asker || !betrayer)
		return FALSE;
	asker_machine = asker->network_player_data.machine_index;
	betrayer_machine = betrayer->network_player_data.machine_index;
	if (asker_machine < 0 || asker_machine >= H2_BETRAYAL_MACHINES || !h2_betrayal_can_boot(&h2_betrayal.boots[asker_machine]))
		return FALSE;
	/* (asked once: the prompt is spent whatever comes of it) */
	h2_betrayal_prompt_reset(&h2_betrayal.prompts[slot]);
	h2_betrayal_boot_asked(&h2_betrayal.boots[asker_machine], now);
	/* (the host's own machine is never booted from its own game) */
	if (!network_game_server_host_kick_machine(betrayer_machine, "Booted for betraying teammates"))
		return FALSE;
	if (h2_betrayal_logging())
		platform_log("h2 betrayal: player %ld booted machine %ld", slot, betrayer_machine);
	return TRUE;
}
