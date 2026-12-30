/* party_voice_rules.h's rules (tools/test_party_voice_rules.py) */

#include "party_voice_rules.h"

#include <stdio.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	/* (a pair's link) */
	CHECK(party_voice_link_next(_party_voice_link_none, 0, 0, 0, 0) == _party_voice_link_trying_direct, "direct first");
	CHECK(party_voice_link_next(_party_voice_link_none, 0, 0, 1, 0) == _party_voice_link_relayed, "strict: the relay");
	CHECK(party_voice_link_next(_party_voice_link_trying_direct, 1, 500, 0, 0) == _party_voice_link_direct, "answered");
	CHECK(party_voice_link_next(_party_voice_link_trying_direct, 0, 2999, 0, 0) == _party_voice_link_trying_direct,
		"still trying");
	CHECK(party_voice_link_next(_party_voice_link_trying_direct, 0, 3000, 0, 0) == _party_voice_link_relayed,
		"no answer: the relay");
	CHECK(party_voice_link_next(_party_voice_link_relayed, 0, 0, 0, 59999) == _party_voice_link_relayed, "relayed");
	CHECK(party_voice_link_next(_party_voice_link_relayed, 0, 0, 0, 60000) == _party_voice_link_trying_direct,
		"direct again later");
	CHECK(party_voice_link_next(_party_voice_link_relayed, 0, 0, 1, 600000) == _party_voice_link_relayed,
		"strict stays relayed");
	CHECK(party_voice_link_next(_party_voice_link_direct, 0, 0, 0, 0) == _party_voice_link_direct, "direct stays");

	/* (the mesh) */
	CHECK(party_voice_links(0, 1, 2, 1) && party_voice_links(1, 0, 2, 1), "a pair, both ways");
	CHECK(!party_voice_links(0, 0, 2, 1), "not to itself");
	CHECK(!party_voice_links(0, 1, 2, 0), "not to one not listening");
	CHECK(!party_voice_links(0, 1, 1, 1) && !party_voice_links(0, 2, 2, 1), "members only");
	CHECK(!party_voice_links(0, 1, PARTY_VOICE_MEMBERS + 1, 1), "no bigger party than the squad");

	/* (the game's PARTY channel wins) */
	CHECK(party_voice_paused(2, 2, 1), "everyone talking is in the game: paused");
	CHECK(!party_voice_paused(2, 1, 1), "one elsewhere: on");
	CHECK(!party_voice_paused(2, 2, 0), "a host that doesn't relay party: on");
	CHECK(!party_voice_paused(0, 0, 1), "nobody talks: nothing to pause");

	/* (bitrates and talkers) */
	CHECK(party_voice_kbps(4, 3) == 24, "a small party: full");
	CHECK(party_voice_kbps(8, 7) == 16, "a big one: lower");
	CHECK(party_voice_kbps(16, 15) * 15 <= PARTY_VOICE_UPLOAD_BUDGET && party_voice_kbps(16, 15) >= PARTY_VOICE_LOWEST_KBPS,
		"the squad: under the budget");
	CHECK(party_voice_kbps(4, 0) == 0, "nobody listens: nothing sent");
	CHECK(party_voice_talkers_most(4) == 4 && party_voice_talkers_most(12) == PARTY_VOICE_BIG_TALKERS, "talkers");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
