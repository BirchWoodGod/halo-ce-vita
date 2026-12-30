/*
TEAM_CHANGE_ROUTE_TEST.C

port/linux/game/team_change_route.h's rule, case by case
(tools/test_team_change_route.py): where the pause menu offers CHANGE
TEAMS, and whether the ask goes over Delta or as the stock player settings
message an OpenCE host takes.
*/

#include "../game/team_change_route.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(char const *name, struct team_change_facts const *facts, enum team_change_route expected)
{
	enum team_change_route route = team_change_route_of(facts);

	printf("%s %s (%d, expected %d)\n", route == expected ? "ok  " : "FAIL", name, (int)route, (int)expected);
	if (route != expected)
		failures++;
}

/* a client of an OpenCE host, in a team game on a Custom Edition map whose
game type has auto team balance off */
static struct team_change_facts opence_ce_map(void)
{
	struct team_change_facts facts;

	memset(&facts, 0, sizeof(facts));
	facts.teams = 1;
	facts.custom_edition_or_mcc_map = 1;
	return facts;
}

int main(void)
{
	struct team_change_facts facts;

	facts = opence_ce_map();
	check("OpenCE host, Custom Edition map, balance off: the settings message", &facts, _team_change_route_settings);
	facts.auto_team_balance = 1;
	check("OpenCE host, auto team balance on: not offered", &facts, _team_change_route_none);
	facts = opence_ce_map();
	facts.infection = 1;
	check("OpenCE host, Infection: not offered", &facts, _team_change_route_none);
	facts = opence_ce_map();
	facts.custom_edition_or_mcc_map = 0;
	check("OpenCE host, Xbox map: not offered (its host takes none)", &facts, _team_change_route_none);
	facts = opence_ce_map();
	facts.teams = 0;
	check("OpenCE host, free for all: not offered", &facts, _team_change_route_none);
	facts = opence_ce_map();
	facts.custom_edition_server = 1;
	check("Custom Edition 1.0.10 server: not offered", &facts, _team_change_route_none);

	/* a Chupathingy host's */
	facts = opence_ce_map();
	facts.host_speaks_delta = 1;
	check("Chupathingy host, no rules heard yet: not offered", &facts, _team_change_route_none);
	facts.rules_heard = 1;
	check("Chupathingy host, rules say off: not offered", &facts, _team_change_route_none);
	facts.rules_allow = 1;
	check("Chupathingy host, rules allow: over Delta", &facts, _team_change_route_delta);
	facts.rules_allow = 0;
	facts.rules_heard = 0;
	facts.delta_team_ready = 1;
	check("older Chupathingy host, no rules but takes them: over Delta", &facts, _team_change_route_delta);
	facts = opence_ce_map();
	facts.rules_heard = 1;
	check("rules heard say off: never the settings message", &facts, _team_change_route_none);

	/* this machine's own game */
	facts = opence_ce_map();
	facts.hosting = 1;
	check("hosting, own rule off: not offered", &facts, _team_change_route_none);
	facts.own_rule_allows = 1;
	check("hosting, own rule allows: its own", &facts, _team_change_route_delta);
	facts.teams = 0;
	check("hosting, free for all: not offered", &facts, _team_change_route_none);

	printf("%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
