/*
ARMOR_UNLOCK_RULES.H

Which Halo 3 armor pieces a player may wear on Delta. Header only (no game
or SDL dependency), so a test can build and run it anywhere.

Halo 3 gave each multiplayer piece an unlock, and its player profile decided
it (c_player_profile_interface::get_hidden_unlockable_unlocked): "bungie"
from the account's Bungie.net flags (bit 2), "community" to "community3"
from bits 3 to 5, "achievements_250" to "achievements_1000" from gamerscore,
the three skull tiers, "completed_030_..." and "completed_070_..." from
campaign levels, and any other string as a named achievement. A choice not
unlocked was worn as the first piece, base (get_model_customization_selection).
The retail files keep no unlock on the pieces themselves (the multiplayer
globals' customized characters hold each piece's name, description and
model permutations alone, in the Xbox 360's and MCC's maps alike), so the
pieces are named here, by both files' permutation names, as Halo 3 unlocked
them. Milenko's calls (12-26):

- the staff chest (mp_bungie, with its flame; "bungie"): an account mark -
  developer, tester or owner - on a signed device certificate of this
  build's own network (ARMOR_UNLOCK_PROOF_STAFF);
- Recon (mp_recon, the Xbox 360's mp_ninja; a Bungie.net grant): by hand or
  as an event prize, which nothing signed carries yet: locked for everyone
  until one grant record does (ARMOR_UNLOCK_GRANT);
- the achievement and gamerscore pieces - Security (mp_security, the 360's
  mp_marathon: 250 to 750), Katana (1000), Mark V, ODST, Rogue and Scout,
  and the Elite's Ascetic (mp_scythe) and Commando (mp_predator): locked
  until achievements are tracked (ARMOR_UNLOCK_ACHIEVEMENT), with no local
  progress;
- Hayabusa (mp_hayabusa, the 360's mp_ryu): the original's skull tiers
  (ARMOR_UNLOCK_SKULLS), locked until a grant record carries the part's own
  bit (h3_account_rules.h): one for each of the helmet, the shoulders and
  the chest, since its parts share one name. Skulls aren't tracked yet; the
  site grants it as a prize (12-30);
- the campaign pieces - CQB (mp_cqb, the 360's mp_cobra), EVA (mp_eva,
  mp_intruder), EOD (mp_eod, mp_regulator), the Elite's Combat (mp_raptor)
  and Flight (mp_blades) - and base: open.

Looks only: a piece a player can't prove is worn as base.
*/

#ifndef ARMOR_UNLOCK_RULES_H
#define ARMOR_UNLOCK_RULES_H

#include <string.h>

/* what a piece needs */
enum
{
	ARMOR_UNLOCK_OPEN,
	ARMOR_UNLOCK_STAFF,
	ARMOR_UNLOCK_GRANT,
	ARMOR_UNLOCK_ACHIEVEMENT,
	ARMOR_UNLOCK_SKULLS,
	NUMBER_OF_ARMOR_UNLOCKS
};

/* what a player proves (bits) */
#define ARMOR_UNLOCK_PROOF_STAFF 0x01u
#define ARMOR_UNLOCK_PROOF_GRANT 0x02u
#define ARMOR_UNLOCK_PROOF_ACHIEVEMENT 0x04u

/* (the account marks, identity.h's IDENTITY_MARK_*: developer, tester,
owner) */
#define ARMOR_UNLOCK_MARKS 0x07000000UL

/* what a piece needs, by its permutation's name (with or without "mp_":
MCC's files say "mp_cqb", the Xbox 360's menus "cqb"); anything not named
here is open */
static inline int armor_unlock_of(const char *permutation)
{
	static const struct
	{
		const char *name;
		int unlock;
	} pieces[] =
	{
		{ "bungie", ARMOR_UNLOCK_STAFF },
		{ "recon", ARMOR_UNLOCK_GRANT },
		{ "ninja", ARMOR_UNLOCK_GRANT },
		{ "security", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "marathon", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "katana", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "mark_v", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "markv", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "odst", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "rogue", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "scout", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "scythe", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "predator", ARMOR_UNLOCK_ACHIEVEMENT },
		{ "hayabusa", ARMOR_UNLOCK_SKULLS },
		{ "ryu", ARMOR_UNLOCK_SKULLS },
	};
	unsigned long i;

	if (!permutation)
		return ARMOR_UNLOCK_OPEN;
	if (!strncmp(permutation, "mp_", 3))
		permutation += 3;
	for (i = 0; i < sizeof(pieces) / sizeof(pieces[0]); i++)
	{
		if (!strcmp(permutation, pieces[i].name))
			return pieces[i].unlock;
	}
	return ARMOR_UNLOCK_OPEN;
}

/* whether a player who proves proofs may wear a piece of that unlock (the
achievement and skull pieces open by their own grant bits alone:
h3_account_rules.h) */
static inline int armor_unlock_open(int unlock, unsigned proofs)
{
	switch (unlock)
	{
	case ARMOR_UNLOCK_OPEN:
		return 1;
	case ARMOR_UNLOCK_STAFF:
		return (proofs & ARMOR_UNLOCK_PROOF_STAFF) != 0;
	case ARMOR_UNLOCK_GRANT:
		return (proofs & ARMOR_UNLOCK_PROOF_GRANT) != 0;
	case ARMOR_UNLOCK_ACHIEVEMENT:
		return (proofs & ARMOR_UNLOCK_PROOF_ACHIEVEMENT) != 0;
	default:
		return 0;
	}
}

/* a certificate's capabilities: whether they carry an account mark (the
staff proof; unknown marks and the capabilities' own bits don't count) */
static inline int armor_unlock_marked(unsigned long capabilities)
{
	return (capabilities & ARMOR_UNLOCK_MARKS) != 0;
}

#endif
