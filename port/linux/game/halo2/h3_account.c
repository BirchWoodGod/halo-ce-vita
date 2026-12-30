/*
H3_ACCOUNT.C

See h3_account.h. Halo 3 fetched each signed-in player's user file at
sign-in and again on a timer (its ban entries in date, its hopper access
and user flags) and put them in the player's configuration, where the
matchmaking start, the playlists' access bits and voice read them (Halo 3's
own code, summers-aaron/halo-3 fd0106503: network_banhammer.cpp,
user_interface_controller.cpp, multiplayer_game_hopper.cpp). Here the
record comes from Delta:

- the unlock bits: the account's checked grant (CGRT) for Halo 3
  (delta_peer_game_local_grant), and staff an account mark on the checked
  certificate (delta_peer_game_player_staff);
- the roles: the account's own grant (title 0);
- the matchmaking ban: Delta's bans service (delta_bans_matchmaking), which
  bans no one yet; no Delta record says a voice ban or hopper access yet, so
  they stay clear.

HALO_H3_ACCOUNT_LOG=1 logs each record as it changes.
*/

#include "cseries.h"

#include "h3_account.h"
#include "titles.h"
#include "../../src/delta_peer.h"
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_bans.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
short local_player_count(void);

enum
{
	/* (a record looked at again this often) */
	H3_ACCOUNT_LOOK_MS = 2000,
	H3_ACCOUNT_PLAYERS = 4,
};

static struct
{
	unsigned long at[H3_ACCOUNT_PLAYERS];
	struct h3_account record[H3_ACCOUNT_PLAYERS];
	char reason[H3_ACCOUNT_PLAYERS][DELTA_BAN_REASON_SIZE];
} h3_account;

static void look(short local_player_index)
{
	struct h3_account record;
	struct delta_ban ban;
	unsigned long ignored;

	memset(&record, 0, sizeof(record));
	record.staff = delta_peer_game_player_staff(NONE, local_player_index, 1) != 0;
	record.granted = delta_peer_game_local_grant(local_player_index, TITLE_HALO3, &record.unlocks, &ignored) != 0;
	record.roled = delta_peer_game_local_grant(local_player_index, 0, &ignored, &record.roles) != 0;
	memset(&ban, 0, sizeof(ban));
	if (delta_bans_matchmaking(TITLE_HALO3, (unsigned long long)local_player_index, &ban) == DELTA_SERVICE_OK && ban.banned)
		record.ban_flags |= H3_ACCOUNT_BAN_MATCHMAKING;
	snprintf(h3_account.reason[local_player_index], sizeof(h3_account.reason[0]), "%s", ban.banned ? ban.reason : "");
#ifdef HALO_IDENTITY_TEST_KEY
	/* (a test's build alone: HALO_TEST_H3_ACCOUNT_BANS, the ban bits of every local player, hex) */
	if (getenv("HALO_TEST_H3_ACCOUNT_BANS"))
		record.ban_flags |= strtoul(getenv("HALO_TEST_H3_ACCOUNT_BANS"), NULL, 16);
#endif
	if (memcmp(&record, &h3_account.record[local_player_index], sizeof(record)) && getenv("HALO_H3_ACCOUNT_LOG"))
	{
		platform_log("h3 account: local player %d: staff %d, grant %s %08lx, roles %s %08lx, hopper access %02x, bans %08lx",
			(int)local_player_index, record.staff, record.granted ? "yes" : "no", record.unlocks, record.roled ? "yes" : "no",
			record.roles, (unsigned)record.hopper_access, record.ban_flags);
	}
	h3_account.record[local_player_index] = record;
}

void h3_account_local(short local_player_index, struct h3_account *account)
{
	unsigned long now = system_milliseconds();

	memset(account, 0, sizeof(*account));
	if (local_player_index < 0 || local_player_index >= H3_ACCOUNT_PLAYERS)
		return;
	if (!h3_account.at[local_player_index] || now - h3_account.at[local_player_index] >= H3_ACCOUNT_LOOK_MS)
	{
		h3_account.at[local_player_index] = now ? now : 1;
		look(local_player_index);
	}
	*account = h3_account.record[local_player_index];
}

boolean h3_account_matchmaking_refused(char *why, int size)
{
	short count = local_player_count(), k;
	struct h3_account account;

	for (k = 0; k < (count > 0 ? count : 1) && k < H3_ACCOUNT_PLAYERS; k++)
	{
		h3_account_local(k, &account);
		if (!h3_account_matchmaking_banned(&account))
			continue;
		/* (Halo 3's: "match_error_player_banned_from_matchmaking") */
		snprintf(why, (size_t)size, "%s banned from matchmaking.%s%s", count > 1 ? "A player is" : "You are",
			h3_account.reason[k][0] ? " " : "", h3_account.reason[k]);
		return TRUE;
	}
	return FALSE;
}

boolean h3_account_voice_allowed_now(boolean matchmaking)
{
	struct h3_account account;

	h3_account_local(0, &account);
	return h3_account_voice_allowed(&account, matchmaking) != 0;
}
