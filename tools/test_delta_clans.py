"""Clans (port/linux/src/delta_services/delta_clans.c, social.c's clan
names, browser.c's /v1/game/clan, Halo 2's h2_menu_clans.inc).

- the roster the backend reads is the title's: names cut to its length,
  ranks by the site's words, a member's line in plain letters;
- what each rank is offered: the leader promotes, demotes, hands over and
  kicks anyone; an officer recruits and kicks members; a member leaves;
  no one acts on the leader;
- a new clan's name and tag are checked as the site's rules have them
  before anything is sent; acts name a handle (or a clan's ID), and go to
  the backend by the site's action words;
- the browser sends create's name and tag, and a rank, to /v1/game/clan;
- Halo 2's XBOX LIVE CLAN row is Delta's, its dialogs in their own file,
  and the lobby shows a player's tag before their name.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
GAME = ROOT / "port" / "linux" / "game"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_clans.h"
#include "social.h"
#include "titles.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static int roster_answer = DELTA_SERVICE_WAITING;
static int act_answer = DELTA_SERVICE_WAITING;
static char sent_action[16], sent_handle[32], sent_value[48];
static int sent_clan, sent_count;

static int fake_roster(struct delta_clans_roster *roster)
{
	if (roster_answer != DELTA_SERVICE_OK)
		return roster_answer;
	roster->in_clan = 1;
	roster->id = 4;
	snprintf(roster->name, sizeof(roster->name), "%s", "Blood Gulch Blues");
	snprintf(roster->tag, sizeof(roster->tag), "%s", "BGB");
	roster->rank = DELTA_CLANS_LEADER;
	roster->count = 3;
	roster->member_count = 3;
	snprintf(roster->members[0].handle, sizeof(roster->members[0].handle), "%s", "church");
	snprintf(roster->members[0].display, sizeof(roster->members[0].display), "%s", "Church");
	roster->members[0].rank = DELTA_CLANS_LEADER;
	roster->members[0].you = 1;
	snprintf(roster->members[1].handle, sizeof(roster->members[1].handle), "%s", "tucker");
	snprintf(roster->members[1].display, sizeof(roster->members[1].display), "%s", "Tucker");
	roster->members[1].rank = DELTA_CLANS_OFFICER;
	roster->members[1].online = 1;
	snprintf(roster->members[2].handle, sizeof(roster->members[2].handle), "%s", "caboose");
	snprintf(roster->members[2].display, sizeof(roster->members[2].display), "%s", "Private Michael J. Caboose");
	roster->members[2].rank = DELTA_CLANS_MEMBER;
	roster->members[2].playing = 1;
	roster->members[2].online = 1;
	/* (a backend saying more than fits: cut) */
	roster->recruited_count = 99;
	return DELTA_SERVICE_OK;
}

static int fake_act(const char *action, const char *handle, const char *value, int clan)
{
	snprintf(sent_action, sizeof(sent_action), "%s", action);
	snprintf(sent_handle, sizeof(sent_handle), "%s", handle);
	snprintf(sent_value, sizeof(sent_value), "%s", value);
	sent_clan = clan;
	sent_count++;
	return 1;
}

static int fake_act_answer(char *line, int line_size)
{
	if (act_answer == DELTA_SERVICE_REFUSED && line && line_size > 0)
		snprintf(line, (size_t)line_size, "%s", "A clan has that tag.");
	return act_answer;
}

int main(void)
{
	static struct delta_clans_roster roster;
	struct delta_services_backend backend;
	char line[128];
	int count;

	/* (no backend: offline, nothing sent) */
	delta_services_use(NULL);
	CHECK(delta_clans_roster(TITLE_HALO2, &roster) == DELTA_SERVICE_OFFLINE && !roster.in_clan, "no backend: offline");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_LEAVE, "", "", line, sizeof(line)) == DELTA_SERVICE_OFFLINE, "no backend: no act");

	memset(&backend, 0, sizeof(backend));
	backend.clan_roster = fake_roster;
	backend.clan_act = fake_act;
	backend.clan_act_answer = fake_act_answer;
	delta_services_use(&backend);
	CHECK(delta_clans_roster(TITLE_HALO2, &roster) == DELTA_SERVICE_WAITING && !roster.in_clan, "not loaded yet");
	roster_answer = DELTA_SERVICE_OK;
	CHECK(delta_clans_roster(TITLE_HALO2, &roster) == DELTA_SERVICE_OK && roster.in_clan && !strcmp(roster.tag, "BGB"),
		"the roster");
	CHECK(roster.recruited_count == DELTA_CLANS_MEMBERS, "a count past the list cut");
	CHECK(!strcmp(roster.members[0].status, "You - Leader"), "your own line");
	CHECK(!strcmp(roster.members[1].status, "Officer - Online"), "an officer online");
	CHECK(!strcmp(roster.members[2].status, "Member - In a game"), "a member in a game");
	/* (Halo 2's names: its 15 letters at most) */
	CHECK(strlen(roster.members[2].name) <= 15 && roster.members[2].name[0], "a long name cut to the title's");

	/* (ranks) */
	CHECK(delta_clans_rank("officer") == DELTA_CLANS_OFFICER && delta_clans_rank("boss") == DELTA_CLANS_NO_RANK, "words");
	CHECK(!strcmp(delta_clans_rank_name(DELTA_CLANS_LEADER), "Leader"), "a rank's name");
	CHECK(delta_clans_can(DELTA_CLANS_LEADER, DELTA_CLANS_ACT_PROMOTE, DELTA_CLANS_MEMBER) &&
		!delta_clans_can(DELTA_CLANS_LEADER, DELTA_CLANS_ACT_PROMOTE, DELTA_CLANS_OFFICER), "the leader promotes members");
	CHECK(delta_clans_can(DELTA_CLANS_LEADER, DELTA_CLANS_ACT_DEMOTE, DELTA_CLANS_OFFICER) &&
		!delta_clans_can(DELTA_CLANS_OFFICER, DELTA_CLANS_ACT_DEMOTE, DELTA_CLANS_OFFICER), "only the leader demotes");
	CHECK(delta_clans_can(DELTA_CLANS_OFFICER, DELTA_CLANS_ACT_KICK, DELTA_CLANS_MEMBER) &&
		!delta_clans_can(DELTA_CLANS_OFFICER, DELTA_CLANS_ACT_KICK, DELTA_CLANS_OFFICER) &&
		!delta_clans_can(DELTA_CLANS_LEADER, DELTA_CLANS_ACT_KICK, DELTA_CLANS_LEADER), "kicks");
	CHECK(delta_clans_can(DELTA_CLANS_OFFICER, DELTA_CLANS_ACT_RECRUIT, 0) &&
		!delta_clans_can(DELTA_CLANS_MEMBER, DELTA_CLANS_ACT_RECRUIT, 0), "officers recruit, members don't");
	CHECK(delta_clans_can(DELTA_CLANS_MEMBER, DELTA_CLANS_ACT_LEAVE, 0) &&
		!delta_clans_can(DELTA_CLANS_NO_RANK, DELTA_CLANS_ACT_LEAVE, 0) &&
		delta_clans_can(DELTA_CLANS_NO_RANK, DELTA_CLANS_ACT_CREATE, 0) &&
		!delta_clans_can(DELTA_CLANS_MEMBER, DELTA_CLANS_ACT_CREATE, 0), "leave, create");

	/* (a new clan: the site's rules first, nothing sent for a bad one) */
	CHECK(social_clan_name_valid("Blood Gulch Blues") && social_clan_name_valid("Red & Blue's") &&
		!social_clan_name_valid("B") && !social_clan_name_valid(" Leading space") &&
		!social_clan_name_valid("Bad\"quote") && !social_clan_name_valid("123456789012345678901234567890123"), "names");
	CHECK(social_clan_tag_valid("BGB") && !social_clan_tag_valid("B") && !social_clan_tag_valid("TOOLONGTAG") &&
		!social_clan_tag_valid("B G"), "tags");
	count = sent_count;
	CHECK(delta_clans_act(DELTA_CLANS_ACT_CREATE, "B G", "Blood Gulch Blues", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		sent_count == count && strstr(line, "Tags"), "a bad tag");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_CREATE, "BGB", "x\"}", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		sent_count == count && strstr(line, "names"), "a bad name");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_CREATE, "BGB", "Blood Gulch Blues", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "create") && !strcmp(sent_handle, "BGB") && !strcmp(sent_value, "Blood Gulch Blues"), "create");
	/* (one at a time) */
	CHECK(delta_clans_act(DELTA_CLANS_ACT_LEAVE, "", "", line, sizeof(line)) == DELTA_SERVICE_REFUSED, "one out already");
	CHECK(delta_clans_act_answer(line, sizeof(line)) == DELTA_SERVICE_WAITING, "waiting");
	act_answer = DELTA_SERVICE_REFUSED;
	CHECK(delta_clans_act_answer(line, sizeof(line)) == DELTA_SERVICE_REFUSED && !strcmp(line, "A clan has that tag."),
		"the site's words");

	/* (acts by the site's words) */
	act_answer = DELTA_SERVICE_OK;
	CHECK(delta_clans_act(DELTA_CLANS_ACT_PROMOTE, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "rank") && !strcmp(sent_handle, "tucker") && !strcmp(sent_value, "officer"), "promote");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_DEMOTE, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "rank") && !strcmp(sent_value, "member"), "demote");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_RECRUIT, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "invite"), "recruit");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_TRANSFER, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "transfer"), "hand over");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_LEAVE, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "leave") && !sent_handle[0], "leave names no one");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_ACCEPT, "7", "", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		!strcmp(sent_action, "accept") && sent_clan == 7, "a recruit answered by its clan");
	count = sent_count;
	CHECK(delta_clans_act(DELTA_CLANS_ACT_ACCEPT, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		sent_count == count, "not a clan's ID");
	CHECK(delta_clans_act(DELTA_CLANS_ACT_KICK, "tucker\", \"rank", "", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		sent_count == count, "not a handle");
	CHECK(delta_clans_act(NUMBER_OF_DELTA_CLANS_ACTS, "tucker", "", line, sizeof(line)) == DELTA_SERVICE_BAD, "no such act");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [SERVICES / "delta_services.c", SERVICES / "delta_titles.c", SERVICES / "delta_identity.c", SERVICES / "delta_clans.c",
           SERVICES / "delta_social.c", SERVICES / "delta_presence.c", SRC / "social.c", SRC / "discord_activity.c",
           SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_clans(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "clans_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "clans_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_the_browser_sends_clan_changes():
    browser = (SRC / "browser.c").read_text(encoding="utf-8")
    assert '"\\"action\\": \\"create\\", \\"name\\": \\"%s\\", \\"tag\\": \\"%s\\""' in browser
    assert '\\"rank\\": \\"%s\\"' in browser
    # (a name or tag the site's rules wouldn't take is never sent: no quotes to escape)
    assert "if (!social_clan_name_valid(name) || !social_clan_tag_valid(tag))" in browser
    adapter = (SERVICES / "adapters" / "halo_ce.c").read_text(encoding="utf-8")
    assert "backend->clan_roster = live_clan_roster;" in adapter
    assert "browser_profile_clan_rank(handle, value)" in adapter


def test_halo2_live_has_its_clan():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    clans = (GAME / "halo2" / "h2_menu_clans.inc").read_text(encoding="utf-8")
    assert '#include "h2_menu_clans.inc"' in menu
    assert 'if (!strcmp(id, "clan"))' in menu
    # (CLAN no longer greyed off XBOX LIVE)
    assert '{ H2_MENU_SCREEN_LIVE, "clan" }' not in menu
    # (the lobby's names, with the tag)
    assert "h2_menu_clans_lobby_name(row, name, sizeof(name));" in menu
    assert '"clanm:%s"' in clans and '"clan_create"' in clans and '"clan_recruit"' in clans
    for act in ("DELTA_CLANS_ACT_PROMOTE", "DELTA_CLANS_ACT_DEMOTE", "DELTA_CLANS_ACT_KICK", "DELTA_CLANS_ACT_LEAVE",
                "DELTA_CLANS_ACT_CREATE", "DELTA_CLANS_ACT_RECRUIT", "DELTA_CLANS_ACT_TRANSFER"):
        assert act in clans
