/*
TEAM_CHANGE_ROUTE.H

Whether the pause menu offers CHANGE TEAMS, and how the ask goes
(team_change.c), from what the game knows of its host; on its own, with
nothing of the game's, for port/linux/tests/team_change_route_test.c.

- **This machine hosts:** its own rule.
- **A Chupathingy host** (one that speaks Delta): its rule from HOST_RULES;
  an older one that says no rules but takes team changes over Delta Peer is
  asked as before.
- **An OpenCE host** (one that speaks no Delta) moves a player who asks in a
  team game on a Custom Edition or MCC map whose game type has auto team
  balance off (not Infection), as OpenCE's own CHOOSE TEAM asks it: the
  stock player settings message, the player's record with the other team.
  Nothing new on the wire.
- **A Halo Custom Edition 1.0.10 server** (ce_session.c): not yet.
*/

#ifndef __TEAM_CHANGE_ROUTE_H
#define __TEAM_CHANGE_ROUTE_H

enum team_change_route
{
	/* not offered */
	_team_change_route_none = 0,
	/* this machine's own rule decides, or its host's over Delta Peer */
	_team_change_route_delta,
	/* the stock player settings message, to a host that speaks no Delta */
	_team_change_route_settings,
};

struct team_change_facts
{
	/* this machine hosts the game, and its own rule allows changes */
	int hosting;
	int own_rule_allows;
	/* (a client) its host's HOST_RULES heard, and whether they allow changes */
	int rules_heard;
	int rules_allow;
	/* (a client) its host takes team changes over Delta Peer */
	int delta_team_ready;
	/* (a client) its host speaks Delta (the game list's or the join's word) */
	int host_speaks_delta;
	/* (a client) the game is a Custom Edition 1.0.10 server's */
	int custom_edition_server;
	/* the game's: teams, the game type's auto team balance, Infection, and
	whether the map is a Custom Edition (Halo PC) or MCC one */
	int teams;
	int auto_team_balance;
	int infection;
	int custom_edition_or_mcc_map;
};

static inline enum team_change_route team_change_route_of(struct team_change_facts const *facts)
{
	if (!facts->teams)
		return _team_change_route_none;
	if (facts->hosting)
		return facts->own_rule_allows ? _team_change_route_delta : _team_change_route_none;
	if (facts->custom_edition_server)
		return _team_change_route_none;
	if (facts->rules_heard)
		return facts->rules_allow ? _team_change_route_delta : _team_change_route_none;
	if (facts->delta_team_ready)
		return _team_change_route_delta;
	/* (an OpenCE host's own rule: its CHOOSE TEAM's) */
	if (!facts->host_speaks_delta && facts->custom_edition_or_mcc_map && !facts->auto_team_balance &&
		!facts->infection)
	{
		return _team_change_route_settings;
	}
	return _team_change_route_none;
}

#endif
