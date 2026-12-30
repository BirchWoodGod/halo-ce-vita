/* tools/test_h2_betrayal_rules.py's program: port/linux/game/halo2/
h2_betrayal_rules.h, run through a list of events, a line printed after
each.

	h2_betrayal_rules_test <event>...
	  kill@<ms> assist@<ms> tick@<ms>   the score: "level reached"
	  boot@<ms> boots@<ms>              the boots: "count can_boot"
	  betrayed@<ms> prompt@<ms>         the prompt: "betrayer shown" */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h2_betrayal_rules.h"

int main(int argc, char **argv)
{
	struct h2_betrayal_score score = { 0.0f, 0, 0 };
	struct h2_betrayal_boots boots = { 0, 0 };
	struct h2_betrayal_prompt prompt;
	int index;

	h2_betrayal_prompt_reset(&prompt);
	for (index = 1; index < argc; index++)
	{
		char const *at = strchr(argv[index], '@');
		unsigned long now = at ? strtoul(at + 1, NULL, 10) : 0;
		size_t length = at ? (size_t)(at - argv[index]) : strlen(argv[index]);

		if (!strncmp(argv[index], "kill", length))
			h2_betrayal_kill(&score, now);
		else if (!strncmp(argv[index], "assist", length))
			h2_betrayal_assist(&score, now);
		else if (!strncmp(argv[index], "tick", length))
			h2_betrayal_score_update(&score, now);
		else if (!strncmp(argv[index], "boot", length))
			h2_betrayal_boot_asked(&boots, now);
		else if (!strncmp(argv[index], "boots", length))
			h2_betrayal_boots_update(&boots, now);
		else if (!strncmp(argv[index], "betrayed", length))
			h2_betrayal_prompt_betrayed(&prompt, 7, &score, now);
		else if (!strncmp(argv[index], "respawn", length))
			h2_betrayal_prompt_reset(&prompt);
		if (!strncmp(argv[index], "boot", length) || !strncmp(argv[index], "boots", length))
			printf("%ld %d\n", boots.count, h2_betrayal_can_boot(&boots));
		else if (!strncmp(argv[index], "betrayed", length) || !strncmp(argv[index], "prompt", length) ||
			!strncmp(argv[index], "respawn", length))
			printf("%ld %d\n", prompt.betrayer, h2_betrayal_prompt_shown(&prompt, now));
		else
			printf("%g %d\n", (double)score.level, score.reached);
	}
	return 0;
}
