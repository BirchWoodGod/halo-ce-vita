/*
H3_ARMOR.H

(Halo 3 mode) Which armor pieces a player may wear (h3_armor.c): what
each piece needs (port/linux/src/armor_unlock_rules.h) and what a player
proves on Delta.
*/

#ifndef __H3_ARMOR_H
#define __H3_ARMOR_H

#include "h3_appearance.h"

/* what a player proves (ARMOR_UNLOCK_PROOF_* bits): this machine's local
player (0 to 3), or a machine's player (the host's check of a joiner) */
unsigned h3_armor_proofs_local(short local_player_index);
unsigned h3_armor_proofs_player(long machine_index, short controller);
/* (the host's) the Halo 3 grant (CGRT) and its issuer's certificate (CISS)
a joiner's player told it (h2_nameplate.c), kept for its checks until told
again; an all-zero grant, or NULL, takes it back. Forgotten, every machine's,
when this machine hosts no game */
void h3_armor_grant_told(long machine_index, short controller, void const *grant, void const *issuer);
void h3_armor_grants_forget(void);

/* whether a player who proves proofs may wear a model's piece on a part (h3_appearance.h's order: helmet, left
shoulder, right shoulder, chest) */
boolean h3_armor_open(int model, short part, char const *permutation, unsigned proofs);

/* an appearance's pieces the proofs don't open put back to "base": TRUE if
one was (said with HALO_H3_ARMOR_LOG, who for the log) */
boolean h3_armor_gate(struct h3_appearance *appearance, unsigned proofs, char const *who);

#endif
