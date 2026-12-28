/*
H3_ARMOR.C

See h3_armor.h. Halo 3 decided each multiplayer armor piece's unlock in its
player profile (c_player_profile_interface::get_hidden_unlockable_unlocked)
and wore a piece not unlocked as base (get_model_customization_selection).
Here what each piece needs is armor_unlock_rules.h's and what a player
proves is Delta's (delta_peer_game_player_staff: an account mark on a
checked certificate). Nothing is copied from the original.

Looks only: no game state. A host puts base in the place of what a player
can't prove (h3_appearance.c), so the piece reaches no one.
HALO_H3_ARMOR_LOG=1: each piece put back, once.
*/

#include "cseries.h"

#include "h3_armor.h"
#include "../../src/armor_unlock_rules.h"
#include "../../src/delta_peer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

enum
{
	/* (a proof checked again this often) */
	H3_ARMOR_PROOF_MS = 2000,
	H3_ARMOR_MACHINES = 128,
	H3_ARMOR_PLAYERS = 4,
};

static struct
{
	struct
	{
		unsigned long at;
		unsigned proofs;
	} local[H3_ARMOR_PLAYERS], remote[H3_ARMOR_MACHINES][H3_ARMOR_PLAYERS];
} h3_armor;

static boolean h3_armor_log(void)
{
	return getenv("HALO_H3_ARMOR_LOG") != NULL;
}

boolean h3_armor_open(int model, char const *permutation, unsigned proofs)
{
	(void)model;
	return armor_unlock_open(armor_unlock_of(permutation), proofs) != 0;
}

unsigned h3_armor_proofs_local(short local_player_index)
{
	unsigned long now = system_milliseconds();

	if (local_player_index < 0 || local_player_index >= H3_ARMOR_PLAYERS)
		return 0;
	if (!h3_armor.local[local_player_index].at || now - h3_armor.local[local_player_index].at >= H3_ARMOR_PROOF_MS)
	{
		h3_armor.local[local_player_index].at = now ? now : 1;
		h3_armor.local[local_player_index].proofs =
			delta_peer_game_player_staff(NONE, local_player_index, 1) ? ARMOR_UNLOCK_PROOF_STAFF : 0;
	}
	return h3_armor.local[local_player_index].proofs;
}

unsigned h3_armor_proofs_player(long machine_index, short controller)
{
	unsigned long now = system_milliseconds();

	if (machine_index < 0 || machine_index >= H3_ARMOR_MACHINES || controller < 0 || controller >= H3_ARMOR_PLAYERS)
		return 0;
	if (!h3_armor.remote[machine_index][controller].at ||
		now - h3_armor.remote[machine_index][controller].at >= H3_ARMOR_PROOF_MS)
	{
		h3_armor.remote[machine_index][controller].at = now ? now : 1;
		h3_armor.remote[machine_index][controller].proofs =
			delta_peer_game_player_staff((int)machine_index, controller, 0) ? ARMOR_UNLOCK_PROOF_STAFF : 0;
	}
	return h3_armor.remote[machine_index][controller].proofs;
}

boolean h3_armor_gate(struct h3_appearance *appearance, unsigned proofs, char const *who)
{
	boolean changed = FALSE;
	int k;

	for (k = 0; k < H3_APPEARANCE_PARTS; k++)
	{
		if (h3_armor_open(appearance->model, appearance->armor[k], proofs))
			continue;
		if (h3_armor_log())
		{
			/* (said once for each change: a local player's look is asked for every frame) */
			static char said[8][96];
			static int next;
			char line[96];
			int s;

			snprintf(line, sizeof(line), "%s/%s/%u", who ? who : "a player", appearance->armor[k], proofs);
			for (s = 0; s < 8 && strcmp(said[s], line); s++);
			if (s == 8)
			{
				snprintf(said[next], sizeof(said[next]), "%s", line);
				next = (next + 1) % 8;
				platform_log("h3 armor: %s: %s is locked (proofs %u): base", who ? who : "a player", appearance->armor[k], proofs);
			}
		}
		memset(appearance->armor[k], 0, H3_APPEARANCE_NAME_SIZE);
		snprintf(appearance->armor[k], H3_APPEARANCE_NAME_SIZE, "base");
		changed = TRUE;
	}
	return changed;
}
