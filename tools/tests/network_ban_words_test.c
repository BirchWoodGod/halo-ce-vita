/* tools/test_network_ban_words.py's program: port/linux/src/
network_ban_words.h, checked; prints "ok" or the failures. */

#include <stdio.h>
#include <string.h>

#include "network_ban_words.h"

static int failures;

#define SAME(got, want) \
	do \
	{ \
		if (strcmp((got), (want))) \
		{ \
			fprintf(stderr, "%s:%d: \"%s\", not \"%s\"\n", __FILE__, __LINE__, (got), (want)); \
			failures++; \
		} \
	} while (0)

int main(void)
{
	char text[96];

	SAME(network_ban_words_kind("play"), "Banned from Delta games");
	SAME(network_ban_words_kind("lock"), "Profile locked");
	SAME(network_ban_words_kind("later"), "Banned");
	network_ban_words_end(text, sizeof(text), 1, 0, 100);
	SAME(text, "For good");
	network_ban_words_end(text, sizeof(text), 0, 100 + 86400, 100);
	SAME(text, "Ends in 1 day");
	network_ban_words_end(text, sizeof(text), 0, 100 + 86401, 100);
	SAME(text, "Ends in 2 days");
	network_ban_words_end(text, sizeof(text), 0, 100 + 7200, 100);
	SAME(text, "Ends in 2 hours");
	network_ban_words_end(text, sizeof(text), 0, 100 + 61, 100);
	SAME(text, "Ends in 2 minutes");
	network_ban_words_end(text, sizeof(text), 0, 100, 100);
	SAME(text, "Ends in 1 minute");
	network_ban_words_appeal(text, sizeof(text), "ABCD-EFGH", 1, 0, NULL, 100);
	SAME(text, "Appeal at chupathingy.org with code ABCD-EFGH");
	network_ban_words_appeal(text, sizeof(text), "ABCD-EFGH", 0, 100 + 30 * 86400, "", 100);
	SAME(text, "You can appeal in 30 days");
	network_ban_words_appeal(text, sizeof(text), "ABCD-EFGH", 0, 0, "A-12", 100);
	SAME(text, "Your appeal A-12 is waiting");
	network_ban_words_appeal(text, sizeof(text), "ABCD-EFGH", 0, 50, NULL, 100);
	SAME(text, "");
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
