/* tools/test_network_ban_rules.py's program: port/linux/src/
network_ban_rules.h, checked; prints "ok" or the failures. */

#include <stdio.h>

#include "network_ban_rules.h"

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

int main(void)
{
	struct network_ban bans[4] = {
		{ NETWORK_BAN_KIND_PLAY, "halo2", 2000 },
		{ NETWORK_BAN_KIND_VOICE, "any", 0 },
		{ NETWORK_BAN_KIND_CHAT, "halo1", 500 },
		{ NETWORK_BAN_KIND_MATCHMAKING, "any", 0 },
	};

	CHECK(network_ban_kind_of("play") == NETWORK_BAN_KIND_PLAY);
	CHECK(network_ban_kind_of("lock") == NETWORK_BAN_KIND_LOCK);
	CHECK(network_ban_kind_of("mute") == NETWORK_BAN_KIND_UNKNOWN);
	CHECK(network_ban_kind_of(NULL) == NETWORK_BAN_KIND_UNKNOWN);
	/* (a play ban for Halo 2 refuses there, not in Halo 1; voice mutes everywhere) */
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, bans, 4, "halo2", 1000) == (NETWORK_BAN_REFUSE | NETWORK_BAN_MUTE_VOICE));
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, bans, 4, "halo1", 100) ==
		(NETWORK_BAN_MUTE_VOICE | NETWORK_BAN_MUTE_CHAT));
	/* (ended bans are none; a ban ending exactly now has ended) */
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, bans, 4, "halo2", 2000) == NETWORK_BAN_MUTE_VOICE);
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, bans, 4, "halo1", 500) == NETWORK_BAN_MUTE_VOICE);
	/* (matchmaking bans are matchmaking's) */
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, &bans[3], 1, "halo1", 1) == NETWORK_BAN_ADMIT);
	/* (no identity, or no answer: in) */
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_NO_IDENTITY, bans, 4, "halo2", 1000) == NETWORK_BAN_ADMIT);
	CHECK(network_ban_join(NETWORK_BAN_ANSWER_NONE, bans, 4, "halo2", 1000) == NETWORK_BAN_ADMIT);
	/* (a lock refuses) */
	{
		struct network_ban lock = { NETWORK_BAN_KIND_LOCK, "any", 0 };

		CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, &lock, 1, "halo3", 1) == NETWORK_BAN_REFUSE);
	}
	/* (an unknown kind, from a newer service, changes nothing) */
	{
		struct network_ban later = { NETWORK_BAN_KIND_UNKNOWN, "any", 0 };

		CHECK(network_ban_join(NETWORK_BAN_ANSWER_BANS, &later, 1, "halo1", 1) == NETWORK_BAN_ADMIT);
	}
	/* (an answer kept five minutes) */
	CHECK(network_ban_kept(100, 100));
	CHECK(network_ban_kept(100, 100 + NETWORK_BAN_KEEP_SECONDS - 1));
	CHECK(!network_ban_kept(100, 100 + NETWORK_BAN_KEEP_SECONDS));
	CHECK(!network_ban_kept(0, 5));
	CHECK(!network_ban_kept(100, 50));
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
