"""File Share's rules in the game (port/linux/src/delta_services/
delta_file_share_rules.h), the same as the site's: 24 slots (48 with Pro)
and 100 MB a profile, the kinds each title shares and their largest
sizes, names cleaned as the site keeps them, the check before a share and
its words, the slots and space line, and a screenshot's share name from
its file's name.

The header is compiled with the system's C compiler and its rules run."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SERVICES = ROOT / "port" / "linux" / "src" / "delta_services"

PROGRAM = r"""
#include <stdio.h>
#include "delta_file_share_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

int main(void)
{
	int failed = 0;
	struct delta_file_share share;
	char text[128], name[64], map[64];

	/* the limits (Milenko 12-29) */
	delta_file_share_limits(0, &share);
	CHECK(share.slots == 24 && share.used == 0 && share.quota_bytes == 100LL * 1024 * 1024);
	delta_file_share_limits(1, &share);
	CHECK(share.slots == 48 && share.quota_bytes == 100LL * 1024 * 1024);

	/* kinds: the site's words, both ways */
	CHECK(!strcmp(delta_file_share_kind_word(DELTA_FILE_SCREENSHOT), "screenshot"));
	CHECK(!strcmp(delta_file_share_kind_word(DELTA_FILE_GAME_VARIANT), "gametype"));
	CHECK(!strcmp(delta_file_share_kind_word(DELTA_FILE_FORGE_LAYOUT), "map"));
	CHECK(!strcmp(delta_file_share_kind_word(DELTA_FILE_MAP_VARIANT), "map"));
	CHECK(!delta_file_share_kind_word(0) && !delta_file_share_kind_word(99));
	CHECK(delta_file_share_kind_of("film") == DELTA_FILE_FILM);
	CHECK(delta_file_share_kind_of("gametype") == DELTA_FILE_GAME_VARIANT);
	CHECK(delta_file_share_kind_of("map") == DELTA_FILE_MAP_VARIANT);
	CHECK(!delta_file_share_kind_of("program") && !delta_file_share_kind_of(NULL));
	CHECK(!strcmp(delta_file_share_kind_name(DELTA_FILE_FORGE_LAYOUT), "Forge map"));

	/* each title's kinds */
	CHECK(delta_file_share_title_kind(1, DELTA_FILE_FORGE_LAYOUT));
	CHECK(delta_file_share_title_kind(1, DELTA_FILE_GAME_VARIANT));
	CHECK(delta_file_share_title_kind(1, DELTA_FILE_SCREENSHOT));
	CHECK(!delta_file_share_title_kind(1, DELTA_FILE_FILM));
	CHECK(!delta_file_share_title_kind(1, DELTA_FILE_CLIP));
	CHECK(delta_file_share_title_kind(2, DELTA_FILE_GAME_VARIANT));
	CHECK(delta_file_share_title_kind(2, DELTA_FILE_SCREENSHOT));
	CHECK(!delta_file_share_title_kind(2, DELTA_FILE_FORGE_LAYOUT));
	CHECK(!delta_file_share_title_kind(2, DELTA_FILE_FILM));
	CHECK(delta_file_share_title_kind(3, DELTA_FILE_FILM) && delta_file_share_title_kind(6, DELTA_FILE_MAP_VARIANT));
	CHECK(!delta_file_share_title_kind(4, DELTA_FILE_SCREENSHOT));

	/* names */
	CHECK(delta_file_share_name_clean("  Lockout,   no   snipers ", name, sizeof(name)) && !strcmp(name, "Lockout, no snipers"));
	CHECK(delta_file_share_name_clean("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", name, sizeof(name)) == 32);
	CHECK(!delta_file_share_name_clean("   ", name, sizeof(name)) && !name[0]);
	CHECK(!delta_file_share_name_clean(NULL, name, sizeof(name)));
	/* (a whole character at the cut, and no control characters) */
	CHECK(delta_file_share_name_clean("\xC3\xA9t\xC3\xA9\x01!", name, sizeof(name)) && !strcmp(name, "\xC3\xA9t\xC3\xA9!"));
	CHECK(delta_file_share_name_clean("abc\xC3", name, sizeof(name)) && !strcmp(name, "abc"));
	CHECK(delta_file_share_name_clean("Blood Gulch", name, 6) && !strcmp(name, "Blood"));
	CHECK(delta_file_share_map_valid("bloodgulch") && delta_file_share_map_valid("") && delta_file_share_map_valid("dangercanyon-1.0"));
	CHECK(!delta_file_share_map_valid("Blood Gulch") && !delta_file_share_map_valid("<b>") && !delta_file_share_map_valid(NULL));

	/* the check before a share */
	delta_file_share_limits(0, &share);
	CHECK(delta_file_share_check(&share, 0, 1, DELTA_FILE_FORGE_LAYOUT, 20000, "Rat race") == DELTA_FILE_SHARE_CAN);
	CHECK(delta_file_share_check(&share, 0, 2, DELTA_FILE_FORGE_LAYOUT, 20000, "Rat race") == DELTA_FILE_SHARE_NOT_THIS_GAME);
	CHECK(delta_file_share_check(&share, 0, 1, DELTA_FILE_SCREENSHOT, 2 * 1024 * 1024 + 1, "Shot") == DELTA_FILE_SHARE_TOO_LARGE);
	CHECK(delta_file_share_check(&share, 0, 1, DELTA_FILE_SCREENSHOT, 0, "Shot") == DELTA_FILE_SHARE_TOO_LARGE);
	CHECK(delta_file_share_check(&share, 0, 2, DELTA_FILE_GAME_VARIANT, 16 * 1024 + 1, "Swat") == DELTA_FILE_SHARE_TOO_LARGE);
	CHECK(delta_file_share_check(&share, 0, 2, DELTA_FILE_GAME_VARIANT, 5000, "Swat") == DELTA_FILE_SHARE_CAN);
	CHECK(delta_file_share_check(&share, 0, 2, DELTA_FILE_GAME_VARIANT, 5000, "  ") == DELTA_FILE_SHARE_NO_NAME);
	share.used = 24;
	CHECK(delta_file_share_check(&share, 0, 2, DELTA_FILE_GAME_VARIANT, 5000, "Swat") == DELTA_FILE_SHARE_NO_SLOT);
	share.used = 3;
	CHECK(delta_file_share_check(&share, 100LL * 1024 * 1024 - 4999, 2, DELTA_FILE_GAME_VARIANT, 5000, "Swat") ==
		DELTA_FILE_SHARE_NO_SPACE);
	CHECK(delta_file_share_check(&share, 100LL * 1024 * 1024 - 5000, 2, DELTA_FILE_GAME_VARIANT, 5000, "Swat") ==
		DELTA_FILE_SHARE_CAN);
	CHECK(!delta_file_share_check_text(DELTA_FILE_SHARE_CAN)[0]);
	CHECK(!strcmp(delta_file_share_check_text(DELTA_FILE_SHARE_NO_SLOT), "Every slot is in use. Delete a file first."));

	/* the slots and space line */
	delta_file_share_usage_line(&share, 0, text, sizeof(text));
	CHECK(!strcmp(text, "3 of 24 slots, 0 of 100 MB"));
	delta_file_share_usage_line(&share, 5000, text, sizeof(text));
	CHECK(!strcmp(text, "3 of 24 slots, 0.1 of 100 MB"));
	delta_file_share_usage_line(&share, 13107200 / 10 * 4, text, sizeof(text));
	CHECK(!strcmp(text, "3 of 24 slots, 5.0 of 100 MB"));
	delta_file_share_usage_line(&share, 50LL * 1024 * 1024, text, sizeof(text));
	CHECK(!strcmp(text, "3 of 24 slots, 50 of 100 MB"));

	/* a screenshot's share name (capture.c's file names) */
	CHECK(delta_file_share_screenshot_name("screenshots/bloodgulch_2026-12-29_14-03-07.png", name, sizeof(name), map, sizeof(map)));
	CHECK(!strcmp(name, "bloodgulch 2026-12-29") && !strcmp(map, "bloodgulch"));
	CHECK(delta_file_share_screenshot_name("C:\\data\\screenshots\\Lockout_2026-01-02_00-00-00.png", name, sizeof(name), map, sizeof(map)));
	CHECK(!strcmp(name, "lockout 2026-01-02") && !strcmp(map, "lockout"));
	CHECK(!delta_file_share_screenshot_name("renderer_gate.png", name, sizeof(name), map, sizeof(map)) && !name[0] && !map[0]);
	CHECK(!delta_file_share_screenshot_name("bloodgulch_2026-12-29_14-03-07.jpg", name, sizeof(name), map, sizeof(map)));
	CHECK(!delta_file_share_screenshot_name("_2026-12-29_14-03-07.png", name, sizeof(name), map, sizeof(map)));
	CHECK(!delta_file_share_screenshot_name("blood gulch!_2026-12-29_14-03-07.png", name, sizeof(name), map, sizeof(map)));
	CHECK(!delta_file_share_screenshot_name("bloodgulch_2026-12-29-14-03-07.png", name, sizeof(name), map, sizeof(map)));
	return failed != 0;
}
"""


def test_file_share_rules(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "rules.c"
    source.write_text(PROGRAM, encoding="utf-8")
    program = tmp_path / "rules"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(SERVICES), str(source), "-o", str(program)],
                   check=True)
    result = subprocess.run([str(program)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_the_capture_names_match():
    # (capture.c's screenshot names are the shape the share name reads)
    capture = (ROOT / "port" / "linux" / "src" / "capture.c").read_text(encoding="utf-8")
    assert '"%Y-%m-%d_%H-%M-%S"' in capture
