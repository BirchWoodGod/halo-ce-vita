"""Appear Offline (port/linux/src/delta_services/delta_social.c, Halo 2's
Edit Profile > Xbox Live row in port/linux/game/halo2/h2_menu.c):

- the friends state's "you.appear_offline" is what the row says;
- a choice goes to the profile's privacy ("appear_offline", the same
  setting as the Guide's switch) and reads as made until a state says it,
  or a few states later when the site said no;
- no profile here: nothing is asked;
- Halo 2's row opens the dialog with Halo 2's two rows, Appear Offline
  first, the focus on the one in effect.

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
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const ONLINE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\", \"appear_offline\": false},"
	" \"friends\": [], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"a\"}";
static const char *const OFFLINE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\", \"appear_offline\": true},"
	" \"friends\": [], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [], \"cursor\": \"b\"}";

static struct social_state parsed;
static int serial = 1, is_linked = 1, asks, asked_value = -1;
static char asked_field[32];

static int title(void) { return 2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return is_linked; }
static int state(struct social_state *out, int *read) { *out = parsed; *read = serial; return DELTA_SERVICE_OK; }
static int privacy(const char *field, int value)
{
	asks++;
	snprintf(asked_field, sizeof(asked_field), "%s", field);
	asked_value = value;
	return 1;
}

static struct delta_services_backend backend;

int main(void)
{
	int k;

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	backend.privacy_set = privacy;
	delta_services_use(&backend);

	CHECK(delta_profile_parse_social(ONLINE, &parsed) == 1, "the state read");
	CHECK(delta_social_appear_offline() == 0, "online");
	CHECK(delta_social_set_appear_offline(1) == DELTA_SERVICE_WAITING, "asked");
	CHECK(asks == 1 && !strcmp(asked_field, "appear_offline") && asked_value == 1, "the profile's privacy setting");
	CHECK(delta_social_appear_offline() == 1, "the choice reads as made before the state says it");
	serial++;
	CHECK(delta_social_appear_offline() == 1, "still, a state later");
	CHECK(delta_profile_parse_social(OFFLINE, &parsed) == 1, "the next state read");
	serial++;
	CHECK(delta_social_appear_offline() == 1, "the state says it");
	CHECK(delta_social_set_appear_offline(0) == DELTA_SERVICE_WAITING && asked_value == 0, "online again asked");
	CHECK(delta_social_appear_offline() == 0, "reads as made");
	/* (the site said no: the state keeps saying offline) */
	for (k = 0; k < 5; k++)
	{
		serial++;
		delta_social_appear_offline();
	}
	CHECK(delta_social_appear_offline() == 1, "a few states later the site's word stands");

	is_linked = 0;
	asks = 0;
	CHECK(delta_social_appear_offline() == DELTA_SERVICE_OFFLINE, "no profile here");
	CHECK(delta_social_set_appear_offline(1) == DELTA_SERVICE_OFFLINE && asks == 0, "nothing asked without one");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [SERVICES / "delta_services.c", SERVICES / "delta_social.c", SERVICES / "delta_presence.c", SERVICES / "delta_titles.c",
           SERVICES / "delta_identity.c", SRC / "social.c", SRC / "discord_activity.c", SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_appear_offline(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "appear_offline_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "appear_offline_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_row_opens_appear_offline():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    # (the row is offered again, and opens the dialog)
    unavailable = menu[menu.index("static boolean h2_menu_item_unavailable("):]
    unavailable = unavailable[:unavailable.index("\n}\n")]
    assert '"xbox_live_settings"' not in unavailable
    opened = menu[menu.index('!strcmp(id, "xbox_live_settings")'):]
    opened = opened[:opened.index("return;")]
    assert "_h2_menu_dialog_appear_offline" in opened and "delta_social_appear_offline() == 0 ? 1 : 0" in opened
    # (Halo 2's two rows, Appear Offline first)
    fill = menu[menu.index("h2_menu_dialog == _h2_menu_dialog_appear_offline)\n\t{\n\t\t/* (Halo 2's own two rows"):]
    assert fill.index('"appear:offline"') < fill.index('"appear:online"')
    assert "delta_social_set_appear_offline(" in menu
    # (the live backend asks the profile's privacy, as the Guide's switch does)
    adapter = (SERVICES / "adapters" / "halo_ce.c").read_text(encoding="utf-8")
    assert "browser_profile_privacy(field, value);" in adapter and "backend->privacy_set = live_privacy_set;" in adapter
