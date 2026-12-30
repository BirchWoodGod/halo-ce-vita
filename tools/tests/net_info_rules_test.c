/* tools/test_net_info_rules.py's program: port/linux/game/net_info_rules.h's
numbers, printed one to a line.

	net_info_rules_test ticks <tick>...      heard and skipped of those ticks
	net_info_rules_test loss <heard> <skipped>
	net_info_rules_test kbits <bytes> <milliseconds>
	net_info_rules_test nat <forwarded> <strict> <settled> <answers> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net_info_rules.h"

int main(int argc, char **argv)
{
	if (argc >= 2 && !strcmp(argv[1], "ticks"))
	{
		struct net_info_ticks ticks;
		int index;

		net_info_ticks_reset(&ticks);
		for (index = 2; index < argc; index++)
			net_info_tick_heard(&ticks, atol(argv[index]));
		printf("%ld %ld %ld\n", ticks.heard, ticks.skipped, net_info_loss_percent(ticks.heard, ticks.skipped));
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "loss"))
	{
		printf("%ld\n", net_info_loss_percent(atol(argv[2]), atol(argv[3])));
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "kbits"))
	{
		printf("%ld\n", net_info_kbits(strtoul(argv[2], NULL, 10), strtoul(argv[3], NULL, 10)));
		return 0;
	}
	if (argc == 6 && !strcmp(argv[1], "nat"))
	{
		printf("%s\n", net_info_nat_word(net_info_nat(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]))));
		return 0;
	}
	fprintf(stderr, "usage: see the top of this file\n");
	return 1;
}
