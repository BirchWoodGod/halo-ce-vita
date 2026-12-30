"""Delta parties for a title's own screens (port/linux/src/delta_services/
delta_party.c; Halo 2's squad, port/linux/game/halo2/h2_party.c).

- the party, its invites and a friend's party read from the site's answer
  (delta_profile.c) and made into plain rows, with titles;
- the actions are only what /v1/party takes: a friend's party joined by
  their handle, who can join, kicks and leads by member ID;
- a Halo 1 copy's party asks are byte for byte as they were; another
  title's add its title;
- a member follows the leader's go into the same title's game, says why
  not otherwise, and never acts on a go twice;
- Halo 2's menus have the PARTY dialog, follow through Halo 2's own invite
  join, and tell the Guide not to offer the same go.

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
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_titles.h"
#include "delta_party.h"
#include "social.h"
#include "delta_profile.h"
#include "titles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

#define INVITE "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

static const char *answer =
	"{\"you\": {\"handle\": \"tucker\", \"display\": \"Tucker\", \"online\": true},"
	" \"party\": {\"id\": \"00112233aabbccdd\", \"code\": \"RVB234\", \"link\": \"halo://party/RVB234\","
	" \"leader\": false, \"has_leader\": true, \"who_can_join\": \"invite\", \"largest\": 8,"
	" \"members\": [{\"id\": \"0a0b0c0d\", \"name\": \"Church\", \"handle\": \"church\", \"verified\": true,"
	" \"platform\": \"pc_macos\", \"leader\": true, \"you\": false},"
	" {\"id\": \"1a1b1c1d\", \"name\": \"Tucker\", \"handle\": \"tucker\", \"verified\": true,"
	" \"platform\": \"pc_linux\", \"leader\": false, \"you\": true}],"
	" \"tag\": \"0011223344556677\", \"title\": \"halo2\","
	" \"go\": {\"serial\": 3, \"time\": 100, \"game\": null, \"join\": \"halo://join/" INVITE "\", \"title\": \"halo2\"}},"
	" \"party_invites\": [{\"party\": \"ffeeddccbbaa0011\", \"from\": \"sarge\", \"display\": \"Sarge\", \"size\": 2,"
	" \"time\": 1, \"expires\": 2, \"title\": \"halo2\", \"title_name\": \"Halo 2\"}],"
	" \"friends\": [{\"handle\": \"sarge\", \"display\": \"Sarge\", \"online\": true,"
	" \"party\": {\"size\": 2, \"largest\": 8, \"title\": \"halo2\", \"with_you\": false, \"joinable\": true}},"
	" {\"handle\": \"church\", \"display\": \"Church\", \"online\": true,"
	" \"party\": {\"size\": 2, \"largest\": 8, \"title\": \"halo2\", \"with_you\": true, \"joinable\": false}},"
	" {\"handle\": \"grif\", \"display\": \"Grif\", \"online\": true, \"party\": null}], \"cursor\": \"0123456789abcdef\"}";

static struct social_state site;
static int asked_serial;
static char asked_action[16], asked_value[96], told[160];

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "tucker"); return 1; }
static int state(struct social_state *out, int *serial) { *out = site; *serial = 1; return DELTA_SERVICE_OK; }
static void party_get(struct social_party *party, int *serial) { *party = site.party; *serial = 1; }
static int party_act(const char *action, const char *value)
{
	snprintf(asked_action, sizeof(asked_action), "%s", action);
	snprintf(asked_value, sizeof(asked_value), "%s", value);
	return ++asked_serial;
}
static int party_answer(int serial, char *line, int size)
{
	if (serial != asked_serial)
		return DELTA_SERVICE_REFUSED;
	snprintf(line, (size_t)size, "%s", "That party isn't available.");
	return DELTA_SERVICE_REFUSED;
}
static void party_go(const char *invite) { snprintf(told, sizeof(told), "%s", invite); }

static const struct delta_services_backend backend =
	{ .title = title, .profile_linked = linked, .social_state = state, .party_get = party_get,
	  .party_act = party_act, .party_answer = party_answer, .party_go = party_go };

int main(void)
{
	struct delta_party party;
	struct delta_party_presence presence;
	char a[512], b[512], link[192], line[96];

	/* ---------- the site's answer read */
	CHECK(delta_profile_parse_social(answer, &site), "the answer reads");
	CHECK(site.party.has && site.party.title == TITLE_HALO2, "the party's title");
	CHECK(site.party.go.title == TITLE_HALO2, "the go's title");
	CHECK(site.party_invite_count == 1 && site.party_invites[0].title == TITLE_HALO2, "an invite's title");
	CHECK(site.friend_count == 3 && site.friends[0].party_size == 2 && site.friends[0].party_joinable &&
		!site.friends[0].party_with_you && site.friends[0].party_title == TITLE_HALO2, "a friend's party");
	CHECK(site.friends[2].party_size == 0, "a friend in no party");

	/* ---------- no backend: offline */
	CHECK(delta_party_get(&party) == DELTA_SERVICE_OFFLINE && !party.has, "no backend: offline");
	delta_services_use(&backend);
	CHECK(delta_party_get(&party) == DELTA_SERVICE_OK, "the party read");
	CHECK(party.has && !party.leader && party.has_leader && party.count == 2 && party.title == TITLE_HALO2,
		"its shape");
	CHECK(party.rule == DELTA_PARTY_INVITE_ONLY && !strcmp(delta_party_rule_key(party.rule), "invite"), "its rule");
	CHECK(!strcmp(party.members[0].name, "Church") && party.members[0].leader && party.members[1].you, "its members");
	CHECK(party.go_serial == 3 && !strncmp(party.go_join, "halo://join/", 12) && party.go_title == TITLE_HALO2, "its go");
	CHECK(party.invite_count == 1 && !strcmp(party.invites[0].name, "Sarge") && party.invites[0].size == 2,
		"an invite to another party");
	CHECK(delta_party_of_friend("sarge", &presence) && presence.size == 2 && presence.joinable, "sarge's party");
	CHECK(delta_party_of_friend("church", &presence) && presence.with_you, "church's party is this one");
	CHECK(!delta_party_of_friend("grif", &presence) && !presence.size, "grif's none");
	CHECK(!delta_party_of_friend("nobody", &presence), "no such friend");

	/* ---------- the actions: only what the site takes */
	CHECK(delta_party_join_friend("sarge") == DELTA_SERVICE_WAITING && !strcmp(asked_action, "join_friend") &&
		!strcmp(asked_value, "sarge"), "a friend's party joined by handle");
	CHECK(delta_party_answer(line, sizeof(line)) == DELTA_SERVICE_REFUSED && !strcmp(line, "That party isn't available."),
		"its refusal's line");
	CHECK(delta_party_join_friend("not a handle!") == DELTA_SERVICE_BAD, "a bad handle: nothing asked");
	CHECK(delta_party_set_rule(DELTA_PARTY_ANYONE) == DELTA_SERVICE_WAITING && !strcmp(asked_value, "anyone"), "rule");
	CHECK(delta_party_kick("0a0b0c0d") == DELTA_SERVICE_WAITING && !strcmp(asked_action, "kick"), "kick");
	CHECK(delta_party_kick("church") == DELTA_SERVICE_BAD, "a kick names a member ID");
	CHECK(delta_party_accept("ffeeddccbbaa0011") == DELTA_SERVICE_WAITING, "accept");
	CHECK(delta_party_accept("RVB234") == DELTA_SERVICE_BAD, "accept names a party ID");
	CHECK(delta_party_create() == DELTA_SERVICE_WAITING && delta_party_leave() == DELTA_SERVICE_WAITING, "create, leave");
	CHECK(social_party_fields(a, sizeof(a), "join_friend", "sarge", "", "pc_macos") > 0 &&
		!strcmp(a, "\"action\": \"join\", \"friend\": \"sarge\", \"platform\": \"pc_macos\""), "join_friend's fields");
	/* (Halo 1's asks: as they were; another title's add it) */
	CHECK(social_party_fields(a, sizeof(a), "create", "", "", "pc_macos") > 0, "create's fields");
	snprintf(b, sizeof(b), "%s", a);
	CHECK(delta_title_append_field(b, sizeof(b), TITLE_HALO1) == (int)strlen(a) && !strcmp(a, b), "Halo 1's create");
	CHECK(delta_title_append_field(b, sizeof(b), TITLE_HALO2) > (int)strlen(a) &&
		!strcmp(b + strlen(a), ", \"title\": \"halo2\""), "Halo 2's create names its title");
	delta_party_go("halo://join/" INVITE);
	CHECK(!strcmp(told, "halo://join/" INVITE), "the leader's game told");

	/* ---------- following the leader */
	CHECK(delta_party_follow(&party, TITLE_HALO2, 0, "", 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_GO && !strcmp(link, party.go_join), "a member follows into Halo 2's lobby");
	CHECK(delta_party_follow(&party, TITLE_HALO2, 3, "", 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_NONE, "never the same go twice");
	CHECK(delta_party_follow(&party, TITLE_HALO2, 0, INVITE, 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_THERE, "already there");
	CHECK(delta_party_follow(&party, TITLE_HALO2, 0, "", 1, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_CANT && !strcmp(line, "Can't follow: you're hosting a game."), "hosting others");
	CHECK(delta_party_follow(&party, TITLE_HALO1, 0, "", 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_OTHER_TITLE && strstr(line, "Halo 2") && !link[0], "another title's game is named");
	party.go_join[0] = 0;
	snprintf(party.go_error, sizeof(party.go_error), "%s", "Can't follow: the game is full.");
	CHECK(delta_party_follow(&party, TITLE_HALO2, 0, "", 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_CANT && !strcmp(line, "Can't follow: the game is full."), "the site's reason");
	party.leader = 1;
	CHECK(delta_party_follow(&party, TITLE_HALO2, 0, "", 0, link, sizeof(link), line, sizeof(line)) ==
		DELTA_PARTY_FOLLOW_NONE, "the leader never follows");
	CHECK(!delta_party_title_following(), "the Guide follows until a title says it does");
	delta_party_title_follows(1);
	CHECK(delta_party_title_following(), "a title's menus follow");

	/* ---------- one profile on two machines: the seat read (/v1/social/seat) */
	{
		char platform[SOCIAL_SEAT_PLATFORM_SIZE];
		int seat, busy;

		CHECK(delta_profile_parse_seat("{\"seat\": \"elsewhere\", \"platform\": \"pc_windows\", \"since\": 5, \"busy\": true}",
			&seat, &busy, platform, (int)sizeof(platform)) && seat == SOCIAL_SEAT_ELSEWHERE && busy &&
			!strcmp(platform, "pc_windows"), "the seat on the other machine, busy there");
		CHECK(delta_profile_parse_seat("{\"seat\": \"here\", \"busy\": false, \"platform\": \"pc_linux\"}",
			&seat, &busy, platform, (int)sizeof(platform)) && seat == SOCIAL_SEAT_HERE && !busy && !platform[0],
			"the seat here: no other machine named");
		CHECK(delta_profile_parse_seat("{\"seat\": \"free\", \"busy\": false}", &seat, &busy, platform,
			(int)sizeof(platform)) && seat == SOCIAL_SEAT_FREE, "a free seat");
		CHECK(!delta_profile_parse_seat("{\"error\": \"Not found.\"}", &seat, &busy, platform, (int)sizeof(platform)) &&
			seat == SOCIAL_SEAT_UNKNOWN && !busy, "no seat on this site");
		CHECK(!delta_profile_parse_seat("{\"seat\": \"under the table\"}", &seat, &busy, platform, (int)sizeof(platform)),
			"a seat word it doesn't know");
		CHECK(!delta_profile_parse_seat("not json", &seat, &busy, platform, (int)sizeof(platform)), "not JSON");
	}

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = sorted(SERVICES.glob("*.c")) + [SERVICES / "adapters" / "halo2_core_stubs.c",
                                          SERVICES / "adapters" / "halo3_core_stubs.c",
                                          SRC / "social.c", SRC / "discord_activity.c", SRC / "game_files.c",
                                          ROOT / "port" / "common" / "content" / "game" / "content_sha256.c",
                                          ROOT / "port" / "third_party" / "monocypher" / "monocypher.c",
                                          ROOT / "port" / "third_party" / "monocypher" / "monocypher-ed25519.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_party(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "party_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "party_check"
    monocypher = ROOT / "port" / "third_party" / "monocypher"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    # (delta_profile.c is the game list's: HALO_GAME_BROWSER)
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", f"-I{monocypher}", "-o", str(binary), str(source),
                    str(SRC / "delta_profile.c")] + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_menus_use_the_party():
    menu = (HALO2 / "h2_menu.c").read_text(encoding="utf-8")
    party = (HALO2 / "h2_party.c").read_text(encoding="utf-8")
    # (FRIENDS' PARTY row, the dialog, the update each frame)
    assert '"party"' in menu and "_h2_menu_dialog_party" in menu
    assert "h2_party_update(" in menu and "h2_party_fill(shown)" in menu
    # (members follow through Halo 2's own invite join, and the Guide is told)
    assert "halo2_mode_join_invite(link, 0)" in party
    assert "delta_party_title_follows(1)" in party
    guide = (ROOT / "port" / "common" / "ui" / "game" / "guide.c").read_text(encoding="utf-8")
    assert "delta_party_title_following()" in guide
    # (lobby privacy's words map onto the party's rules)
    for words in ("Open to Public", "Friends Only", "Invite Only"):
        assert words in party


def test_party_text_is_public_safe():
    for path in (HALO2 / "h2_party.c", SERVICES / "delta_party.c", SERVICES / "delta_party.h"):
        text = path.read_text(encoding="utf-8")
        for word in ("/Volumes", "NVMe", "puma", "owner", "Claude"):
            assert word not in text, (path.name, word)
