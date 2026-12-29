"""Messages (port/linux/src/social.c, delta_profile.c, delta_services/
delta_inbox.c, Halo 2's h2_menu_messages.inc).

- the friends state's "messages" and "messages_unread" are read (a site
  from before them sends none: no messages, nothing unread); a message
  of a kind this build can't answer, or with an ID not the site's, is
  left out;
- the inbox lists them for a title's menus (the sender's Delta Tag cut
  to the title's length, the site's line, unread), and the count;
- reading, accepting and declining one name it by its ID
  (DELTA_SOCIAL_ACT_MESSAGE_*), never anything else; the request's
  members are the site's;
- the state asks for messages;
- Halo 2's XBOX LIVE has MESSAGES, its rows by kind and sender, and an
  accepted game invite goes through the invite join.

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
#include "delta_social.h"
#include "delta_inbox.h"
#include "delta_titles.h"
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const STATE =
	"{\"you\": {\"handle\": \"tucker\", \"display\": \"Tucker\"}, \"friends\": [],"
	" \"requests\": {\"incoming\": [{\"handle\": \"church\", \"display\": \"Church\", \"time\": 100}], \"outgoing\": []},"
	" \"invites\": [], \"messages\": ["
	"{\"id\": \"invite:0a1b2c3d4e5f6071\", \"kind\": \"game_invite\", \"from\": \"church\", \"display\": \"Church\","
	" \"time\": 300, \"expires\": 900, \"unread\": true, \"text\": \"Invited you to play Halo 2: Lockout.\","
	" \"invite\": \"0a1b2c3d4e5f6071\", \"title\": \"halo2\", \"title_name\": \"Halo 2\","
	" \"game\": {\"name\": \"Lockout\", \"map\": \"lockout\"}},"
	"{\"id\": \"clan:7:250\", \"kind\": \"clan_invite\", \"from\": \"donut\", \"display\": \"Lieutenant Donut the Great\","
	" \"time\": 250, \"expires\": 9000, \"unread\": false, \"text\": \"Invited you to join Pink Team [PNK].\","
	" \"clan\": {\"id\": 7, \"name\": \"Pink Team\", \"tag\": \"PNK\", \"count\": 3}},"
	"{\"id\": \"friend:church:100\", \"kind\": \"friend_request\", \"from\": \"church\", \"display\": \"Church\","
	" \"time\": 100, \"expires\": 2000, \"unread\": true, \"text\": \"Wants to be your friend.\"},"
	"{\"id\": \"mail:1\", \"kind\": \"friend_request\", \"from\": \"grif\", \"time\": 50, \"unread\": true},"
	"{\"id\": \"party:0123456789abcdef:40\", \"kind\": \"voice_mail\", \"from\": \"grif\", \"time\": 40, \"unread\": true}"
	"], \"messages_unread\": 2, \"cursor\": \"abc\"}";

static const char *const OLD_STATE =
	"{\"you\": {\"handle\": \"tucker\", \"display\": \"Tucker\"}, \"friends\": [],"
	" \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"abc\"}";

static struct social_state parsed;
static int acts, act_which = -1;
static char act_who[64];

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "tucker"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 3; return DELTA_SERVICE_OK; }
static int act(int which, const char *who)
{
	acts++;
	act_which = which;
	snprintf(act_who, sizeof(act_who), "%s", who);
	return 9;
}
static int act_answer(int serial, char *link, int size, char *line, int line_size)
{
	(void)line; (void)line_size;
	if (serial == 9 && act_which == DELTA_SOCIAL_ACT_MESSAGE_ACCEPT)
		snprintf(link, (size_t)size, "%s", "halo://join/0123456789abcdef0123");
	return DELTA_SERVICE_OK;
}

static struct delta_services_backend backend;

int main(void)
{
	struct social_state old;
	struct delta_inbox_message rows[8];
	char fields[256], link[192], line[96];
	int count;

	CHECK(delta_profile_parse_social(STATE, &parsed) == 1, "the state read");
	CHECK(parsed.messages_said && parsed.message_count == 3 && parsed.messages_unread == 2, "three messages, two unread");
	CHECK(parsed.message_count == 3 && parsed.messages[0].kind == SOCIAL_MESSAGE_GAME_INVITE &&
		!strcmp(parsed.messages[0].invite, "0a1b2c3d4e5f6071") && parsed.messages[0].title == TITLE_HALO2 &&
		parsed.messages[0].unread, "a game invite");
	CHECK(parsed.messages[1].kind == SOCIAL_MESSAGE_CLAN_INVITE && !strcmp(parsed.messages[1].clan, "Pink Team") &&
		!strcmp(parsed.messages[1].clan_tag, "PNK") && !parsed.messages[1].unread, "a clan recruit, read");
	CHECK(parsed.messages[2].kind == SOCIAL_MESSAGE_FRIEND_REQUEST && !strcmp(parsed.messages[2].id, "friend:church:100"),
		"a friend request");
	CHECK(parsed.request_count == 1, "the requests as before");
	CHECK(delta_profile_parse_social(OLD_STATE, &old) == 1 && !old.messages_said && !old.message_count &&
		!old.messages_unread, "a site from before messages: none");

	/* (ids and the request's members) */
	CHECK(social_message_id_valid("friend:church:100") && social_message_id_valid("invite:ab12") &&
		social_message_id_valid("party:0123456789abcdef:5") && social_message_id_valid("clan:3:9"), "the site's IDs");
	CHECK(!social_message_id_valid("") && !social_message_id_valid("friend:") && !social_message_id_valid("mail:1") &&
		!social_message_id_valid("friend:Church:1") && !social_message_id_valid("invite:a\"b") &&
		!social_message_id_valid(NULL), "anything else");
	CHECK(social_message_fields(fields, sizeof(fields), "accept", "friend:church:100") > 0 &&
		!strcmp(fields, "\"action\": \"accept\", \"id\": \"friend:church:100\""), "accept's members");
	CHECK(social_message_fields(fields, sizeof(fields), "read", "clan:7:250") > 0, "read");
	CHECK(social_message_fields(fields, sizeof(fields), "delete", "clan:7:250") < 0, "no other action");
	CHECK(social_message_fields(fields, sizeof(fields), "decline", "x\",\"y") < 0, "no other text");
	CHECK(social_state_fields(fields, sizeof(fields), "", 200) > 0 && strstr(fields, "\"messages\": true"),
		"the state asks for messages");
	CHECK(social_state_fields(fields, sizeof(fields), "ab12", 200) > 0 && strstr(fields, "\"messages\": true") &&
		strstr(fields, "\"since\": \"ab12\""), "with a cursor too");

	/* (no backend: offline) */
	CHECK(delta_inbox_messages(TITLE_HALO2, rows, 8) == DELTA_SERVICE_OFFLINE, "no profile: offline");

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	backend.social_act = act;
	backend.social_act_answer = act_answer;
	delta_services_use(&backend);

	count = delta_inbox_messages(TITLE_HALO2, rows, 8);
	CHECK(count == 3, "the inbox's rows");
	CHECK(count == 3 && rows[0].kind == DELTA_INBOX_GAME_INVITE && rows[0].title == TITLE_HALO2 &&
		!strcmp(rows[0].name, "Church") && !strcmp(rows[0].text, "Invited you to play Halo 2: Lockout.") && rows[0].unread,
		"the game invite's row");
	CHECK(count == 3 && strlen(rows[1].name) <= 16 && !strncmp(rows[1].name, "Lieutenant", 10), "a long tag cut to the title's");
	CHECK(count == 3 && !strcmp(rows[2].from, "church") && !strcmp(rows[2].id, "friend:church:100"), "by handle and ID");
	CHECK(delta_inbox_messages(TITLE_HALO2, rows, 1) == 1, "no more than asked");
	CHECK(delta_inbox_unread(TITLE_HALO2) == 2 && delta_social_messages(TITLE_HALO2) == 2, "two unread");
	CHECK(!strcmp(delta_inbox_kind_name(DELTA_INBOX_CLAN_INVITE), "Clan Invite") &&
		!strcmp(delta_inbox_kind_name(DELTA_INBOX_FRIEND_REQUEST), "Friend Request"), "the kinds' names");

	/* (answered by ID) */
	CHECK(delta_social_act(DELTA_SOCIAL_ACT_MESSAGE_READ, "friend:church:100", line, sizeof(line)) == DELTA_SERVICE_WAITING &&
		act_which == DELTA_SOCIAL_ACT_MESSAGE_READ && !strcmp(act_who, "friend:church:100"), "read");
	CHECK(delta_social_act_answer(link, sizeof(link), line, sizeof(line)) == DELTA_SERVICE_OK, "read's answer");
	CHECK(delta_social_act(DELTA_SOCIAL_ACT_MESSAGE_ACCEPT, "invite:0a1b2c3d4e5f6071", line, sizeof(line)) ==
		DELTA_SERVICE_WAITING, "an invite accepted");
	CHECK(delta_social_act_answer(link, sizeof(link), line, sizeof(line)) == DELTA_SERVICE_OK &&
		!strncmp(link, "halo://join/", 12), "its join");
	count = acts;
	CHECK(delta_social_act(DELTA_SOCIAL_ACT_MESSAGE_DECLINE, "church", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		acts == count, "a handle is no message's ID");
	CHECK(delta_social_act(DELTA_SOCIAL_ACT_ACCEPT, "friend:church:100", line, sizeof(line)) == DELTA_SERVICE_BAD &&
		acts == count, "nor a message's ID a handle");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [SERVICES / "delta_services.c", SERVICES / "delta_social.c", SERVICES / "delta_presence.c", SERVICES / "delta_titles.c",
           SERVICES / "delta_identity.c", SERVICES / "delta_inbox.c", SRC / "social.c", SRC / "discord_activity.c",
           SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_messages(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "messages_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "messages_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_the_browser_sends_messages_answers_by_id():
    browser = (SRC / "browser.c").read_text(encoding="utf-8")
    assert '"/v1/social/messages"' in browser
    assert "social_message_fields(" in browser
    # (a message's ID checked as one, as an invite's is)
    assert "social_message_action(action) ? !social_message_id_valid(handle)" in browser
    adapter = (SERVICES / "adapters" / "halo_ce.c").read_text(encoding="utf-8")
    assert "BROWSER_SOCIAL_MESSAGE_READ, BROWSER_SOCIAL_MESSAGE_ACCEPT, BROWSER_SOCIAL_MESSAGE_DECLINE" in adapter


def test_halo2_live_has_messages():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    inbox = (GAME / "halo2" / "h2_menu_messages.inc").read_text(encoding="utf-8")
    assert '#include "h2_menu_messages.inc"' in menu
    assert 'if (!strcmp(id, "ark_messages"))' in menu
    assert "h2_menu_messages_live_addition(&f->screens[H2_MENU_SCREEN_LIVE])" in menu
    # (rows by kind and sender; an accepted game invite through the invite join)
    assert '"msg:%s:%s"' in inbox
    assert "h2_menu_social_join_link(link" in inbox
    # (opening one reads it, on Delta)
    assert "DELTA_SOCIAL_ACT_MESSAGE_READ" in inbox
