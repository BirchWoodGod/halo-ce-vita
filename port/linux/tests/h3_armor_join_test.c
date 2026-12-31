/*
H3_ARMOR_JOIN_TEST.C

The host's armor check of Halo 3 joiners (port/linux/game/halo2/h3_armor.c)
with the grant a joiner told it (h2_nameplate.c, kind 58 direction 2):
h3_armor.c and identity.c as built, over a fake card table in the place of
Delta Peer's (delta_peer_game_player_staff, delta_peer_game_player_grant).
The grant is checked by identity_check_account_grant, the host's own check,
against a root key, an issuer and grants made here with the test's own keys
(Monocypher's, as the game's), never the network's.

- a joiner whose signed grant opens Hayabusa keeps its four parts;
- a joiner with no grant, a grant with a byte changed, another account's,
  another title's, one past its time, or one whose issuer no root signed,
  is put back to base;
- a grant taken back (all zero) closes the pieces again, and a forgotten
  table opens nothing.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cseries.h"
#include "h3_armor.h"
#include "h3_account.h"
#include "identity.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

static int failed;
static unsigned long fake_now = 1000;
static unsigned char root_seed[32], issuer_seed[32], other_root_seed[32];
static unsigned char root_key[1][IDENTITY_KEY_SIZE];
/* (each fake machine's player 0: the account its checked card proves) */
static unsigned char card_account[4][IDENTITY_ID_SIZE];

/* ---------- what h3_armor.c needs of the engine */

void platform_log(char const *format, ...)
{
	(void)format;
}

unsigned long system_milliseconds(void)
{
	return fake_now;
}

void h3_account_local(short local_player_index, struct h3_account *account)
{
	(void)local_player_index;
	memset(account, 0, sizeof(*account));
}

int delta_peer_game_player_staff(int machine_index, int local_player, int own)
{
	(void)machine_index;
	(void)local_player;
	(void)own;
	return 0;
}

/* (Delta Peer's own, over the fake cards: the card's account, then the same check) */
int delta_peer_game_player_grant(int machine_index, int local_player, int title, const unsigned char *grant_data,
	const unsigned char *issuer_data, unsigned long *unlocks)
{
	struct identity_grant grant;

	*unlocks = 0;
	if (machine_index < 0 || machine_index >= 4 || local_player)
		return 0;
	if (identity_check_account_grant(grant_data, issuer_data, (const unsigned char (*)[IDENTITY_KEY_SIZE])root_key, 1,
			(unsigned long)time(NULL), title, card_account[machine_index], &grant) != IDENTITY_OK)
	{
		return 0;
	}
	*unlocks = grant.unlocks;
	return 1;
}

/* ---------- records made with the test's keys */

static void u32le(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

/* an issuer certificate (CISS) for issuer_seed's key, signed with a root seed */
static void make_issuer(unsigned char *c, const unsigned char *signer, unsigned long from, unsigned long until)
{
	static const char label[] = "chupathingy identity issuer v1\n";
	unsigned char message[128];

	memset(c, 0, IDENTITY_ISSUER_SIZE);
	memcpy(c, "CISS", 4);
	c[4] = 1;
	u32le(c + 8, from);
	u32le(c + 12, until);
	identity_public(issuer_seed, c + 16);
	memcpy(message, label, strlen(label));
	memcpy(message + strlen(label), c, 48);
	identity_sign(signer, message, (int)strlen(label) + 48, c + 48);
}

static void make_grant(unsigned char *g, int title, unsigned long issued, unsigned long expires,
	const unsigned char *account, unsigned long unlocks)
{
	static const char label[] = "chupathingy grant v1\n";
	unsigned char message[128], key[IDENTITY_KEY_SIZE];

	memset(g, 0, IDENTITY_GRANT_SIZE);
	memcpy(g, "CGRT", 4);
	g[4] = 1;
	g[5] = (unsigned char)title;
	u32le(g + 8, issued);
	u32le(g + 12, expires);
	identity_public(issuer_seed, key);
	identity_key_id(key, g + 16);
	memcpy(g + 24, account, IDENTITY_ID_SIZE);
	u32le(g + 40, unlocks);
	memcpy(message, label, strlen(label));
	memcpy(message + strlen(label), g, IDENTITY_GRANT_HEADER);
	identity_sign(issuer_seed, message, (int)strlen(label) + IDENTITY_GRANT_HEADER, g + IDENTITY_GRANT_HEADER);
}

/* a joiner's look as it asks for it: Hayabusa on every part */
static void hayabusa(struct h3_appearance *appearance)
{
	int k;

	memset(appearance, 0, sizeof(*appearance));
	for (k = 0; k < H3_APPEARANCE_PARTS; k++)
		snprintf(appearance->armor[k], H3_APPEARANCE_NAME_SIZE, "mp_hayabusa");
}

/* the host's word on machine's player 0 asking for Hayabusa: how many parts it keeps */
static int kept(long machine)
{
	struct h3_appearance appearance;
	int k, count = 0;

	hayabusa(&appearance);
	/* (each check a new look: past the host's 2 s cache) */
	fake_now += 5000;
	h3_armor_gate(&appearance, h3_armor_proofs_player(machine, 0), "test");
	for (k = 0; k < H3_APPEARANCE_PARTS; k++)
	{
		if (!strcmp(appearance.armor[k], "mp_hayabusa"))
			count++;
		else
			CHECK(!strcmp(appearance.armor[k], "base"));
	}
	return count;
}

int main(void)
{
	unsigned char issuer[IDENTITY_ISSUER_SIZE], rogue_issuer[IDENTITY_ISSUER_SIZE], grant[IDENTITY_GRANT_SIZE];
	unsigned char zero_grant[IDENTITY_GRANT_SIZE], zero_issuer[IDENTITY_ISSUER_SIZE];
	unsigned long now = (unsigned long)time(NULL);
	const unsigned long all_hayabusa = 0xF0000UL;
	int m;

	memset(root_seed, 3, sizeof(root_seed));
	memset(issuer_seed, 7, sizeof(issuer_seed));
	memset(other_root_seed, 11, sizeof(other_root_seed));
	identity_public(root_seed, root_key[0]);
	for (m = 0; m < 4; m++)
		memset(card_account[m], 0x40 + m, IDENTITY_ID_SIZE);
	memset(zero_grant, 0, sizeof(zero_grant));
	memset(zero_issuer, 0, sizeof(zero_issuer));
	make_issuer(issuer, root_seed, now - 86400, now + 86400 * 30);
	make_issuer(rogue_issuer, other_root_seed, now - 86400, now + 86400 * 30);

	/* a joiner with a granted Hayabusa keeps it, every part */
	make_grant(grant, 3, now - 60, now + 3600, card_account[1], all_hayabusa);
	h3_armor_grant_told(1, 0, grant, issuer);
	CHECK(kept(1) == 4);
	/* one part alone: that part kept, the rest base */
	make_grant(grant, 3, now - 60, now + 3600, card_account[1], 0x10000UL);
	h3_armor_grant_told(1, 0, grant, issuer);
	CHECK(kept(1) == 1);

	/* a joiner without one keeps base */
	CHECK(kept(2) == 0);

	/* a grant that doesn't check opens nothing */
	make_grant(grant, 3, now - 60, now + 3600, card_account[2], all_hayabusa);
	grant[42] ^= 0x01;   /* (a byte of the unlocks changed, the signature as it was) */
	h3_armor_grant_told(2, 0, grant, issuer);
	CHECK(kept(2) == 0);
	make_grant(grant, 3, now - 60, now + 3600, card_account[1], all_hayabusa);   /* another account's */
	h3_armor_grant_told(2, 0, grant, issuer);
	CHECK(kept(2) == 0);
	make_grant(grant, 2, now - 60, now + 3600, card_account[2], all_hayabusa);   /* another title's */
	h3_armor_grant_told(2, 0, grant, issuer);
	CHECK(kept(2) == 0);
	make_grant(grant, 3, now - 7200, now - IDENTITY_GRACE - 60, card_account[2], all_hayabusa);   /* past its time */
	h3_armor_grant_told(2, 0, grant, issuer);
	CHECK(kept(2) == 0);
	make_grant(grant, 3, now - 60, now + 3600, card_account[2], all_hayabusa);   /* an issuer no root signed */
	h3_armor_grant_told(2, 0, grant, rogue_issuer);
	CHECK(kept(2) == 0);
	/* (the same grant with the network's issuer: it checks) */
	h3_armor_grant_told(2, 0, grant, issuer);
	CHECK(kept(2) == 4);

	/* taken back: base again; forgotten: nothing kept */
	h3_armor_grant_told(2, 0, zero_grant, zero_issuer);
	CHECK(kept(2) == 0);
	h3_armor_grants_forget();
	CHECK(kept(1) == 0);

	/* out of range: ignored */
	h3_armor_grant_told(-1, 0, grant, issuer);
	h3_armor_grant_told(1, 9, grant, issuer);
	CHECK(h3_armor_proofs_player(-1, 0) == 0);

	printf("%s\n", failed ? "FAILED" : "ok");
	return failed != 0;
}
