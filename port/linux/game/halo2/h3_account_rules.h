/*
H3_ACCOUNT_RULES.H

(Halo 3 mode) The rules of h3_account.c without the engine's state, so a
test can run them (tools/test_h3_account_rules.py).

Halo 3 kept, for each signed-in player, what its user file said at sign-in:
the ban types in force (1 << type: 1 matchmaking, 7 voice in matchmaking),
eight hopper access bits (a playlist naming access bit 0 to 7 takes only a
player who has it; one naming none takes anyone) and the Bungie.net user
flags. Here the same record is filled from Delta: the account's grant
(CGRT) for Halo 3 - its unlock bits, which are the armor proofs of
armor_unlock_rules.h for the staff chest (0x1, or an account mark) and
Recon (0x2), and one bit for each piece held for achievements, opened by
its own bit alone -, the account's roles (its title 0 grant), and the
matchmaking ban Delta's bans service answers.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_ACCOUNT_RULES_H
#define H3_ACCOUNT_RULES_H

#include "../../src/armor_unlock_rules.h"

#include <string.h>

/* Halo 3's ban types, as bits */
#define H3_ACCOUNT_BAN_MATCHMAKING (1UL << 1)
#define H3_ACCOUNT_BAN_VOICE (1UL << 7)

/* the grant's unlock bits: the staff chest and Recon (the proofs' own), and the pieces held for achievements */
#define H3_ACCOUNT_UNLOCK_PROOFS (ARMOR_UNLOCK_PROOF_STAFF | ARMOR_UNLOCK_PROOF_GRANT)
#define H3_ACCOUNT_UNLOCK_PIECES 0xFF00UL

struct h3_account
{
	/* a grant checked for Halo 3 and for the account's roles */
	int granted, roled;
	unsigned long unlocks, roles;
	/* an account mark on the player's checked certificate */
	int staff;
	/* Halo 3's: eight hopper access bits (no Delta record sets them yet: 0), the ban types in force */
	unsigned char hopper_access;
	unsigned long ban_flags;
};

/* the bit of the grant that opens a piece held for achievements, by its permutation's name (with or without "mp_",
MCC's and the Xbox 360's); 0 for any other piece */
static inline unsigned long h3_account_piece_bit(char const *permutation)
{
	static const struct
	{
		const char *name;
		unsigned long bit;
	} pieces[] =
	{
		{ "security", 0x100 }, { "marathon", 0x100 }, { "katana", 0x200 }, { "mark_v", 0x400 }, { "markv", 0x400 },
		{ "odst", 0x800 }, { "rogue", 0x1000 }, { "scout", 0x2000 }, { "scythe", 0x4000 }, { "predator", 0x8000 },
	};
	unsigned long i;

	if (!permutation)
		return 0;
	if (!strncmp(permutation, "mp_", 3))
		permutation += 3;
	for (i = 0; i < sizeof(pieces) / sizeof(pieces[0]); i++)
	{
		if (!strcmp(permutation, pieces[i].name))
			return pieces[i].bit;
	}
	return 0;
}

/* the armor proofs a record gives (ARMOR_UNLOCK_PROOF_* and the grant's piece bits) */
static inline unsigned h3_account_proofs(struct h3_account const *account)
{
	unsigned proofs = account->staff ? ARMOR_UNLOCK_PROOF_STAFF : 0;

	if (account->granted)
		proofs |= (unsigned)(account->unlocks & (H3_ACCOUNT_UNLOCK_PROOFS | H3_ACCOUNT_UNLOCK_PIECES));
	return proofs;
}

/* whether proofs open a piece: what it needs (armor_unlock_rules.h), or, held for achievements, its own bit */
static inline int h3_account_piece_open(char const *permutation, unsigned proofs)
{
	int unlock = armor_unlock_of(permutation);

	if (armor_unlock_open(unlock, proofs))
		return 1;
	return unlock == ARMOR_UNLOCK_ACHIEVEMENT && (proofs & h3_account_piece_bit(permutation)) != 0;
}

static inline int h3_account_matchmaking_banned(struct h3_account const *account)
{
	return (account->ban_flags & H3_ACCOUNT_BAN_MATCHMAKING) != 0;
}

/* whether the player may talk: in matchmaking, not with the voice ban */
static inline int h3_account_voice_allowed(struct h3_account const *account, int matchmaking)
{
	return !matchmaking || !(account->ban_flags & H3_ACCOUNT_BAN_VOICE);
}

#endif
