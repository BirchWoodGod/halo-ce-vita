"""File Share's answers as the game reads them (port/linux/src/
delta_profile.c, delta_profile_parse_file_share): GET /v2/fileshare/me
(the slots and space, and every file with its state) and a player's
shared files (slots alone), in the site's shapes (#4215).

Needs a C compiler; no game assets."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"

SHA = "ab" * 32

PROGRAM = r"""
#include "social.h"
#include "delta_profile.h"
#include "delta_file_share.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	struct delta_file_share share;
	struct delta_file_slot files[4];
	long long bytes_used = -1;
	int count;

	count = delta_profile_parse_file_share(
		"{\"slots\": 24, \"slots_used\": 3, \"bytes\": 104857600, \"bytes_used\": 5120000, \"items\": ["
		"{\"file_id\": \"f0123456789abcdef\", \"slot\": 1, \"title\": \"halo2\", \"kind\": \"gametype\","
		" \"kind_name\": \"Game type\", \"name\": \"Swat\", \"size\": 4096, \"sha256\": \"@SHA@\","
		" \"created_at\": 1767000000, \"downloads\": 4, \"state\": \"shared\"},"
		"{\"file_id\": \"f00000000000000aa\", \"slot\": 2, \"title\": \"halo1\", \"kind\": \"screenshot\","
		" \"name\": \"bloodgulch 2026-12-29\", \"size\": 400000, \"sha256\": \"@SHA@\", \"map\": \"bloodgulch\","
		" \"state\": \"scanning\"},"
		"{\"file_id\": \"f00000000000000bb\", \"slot\": 3, \"title\": \"halo1\", \"kind\": \"map\","
		" \"name\": \"Rat race\", \"size\": 9000, \"sha256\": \"@SHA@\", \"state\": \"refused\","
		" \"state_reason\": \"Not a layout.\"},"
		"{\"file_id\": \"nope\", \"slot\": 4, \"title\": \"halo1\", \"kind\": \"map\", \"name\": \"x\", \"size\": 1,"
		" \"sha256\": \"@SHA@\"},"
		"{\"file_id\": \"f00000000000000cc\", \"slot\": 5, \"title\": \"halo9\", \"kind\": \"map\", \"name\": \"x\","
		" \"size\": 1, \"sha256\": \"@SHA@\"},"
		"{\"file_id\": \"f00000000000000dd\", \"slot\": 6, \"title\": \"halo1\", \"kind\": \"map\", \"name\": \"x\","
		" \"size\": 1, \"sha256\": \"short\"},"
		"{\"file_id\": \"f00000000000000ee\", \"slot\": 7, \"title\": \"halo1\", \"kind\": \"map\", \"name\": \"x\","
		" \"size\": 1, \"sha256\": \"@SHA@\", \"state\": \"lost\"}]}",
		&share, &bytes_used, files, 4);
	CHECK(count == 3, "three files read, four left out");
	CHECK(share.slots == 24 && share.used == 3 && share.quota_bytes == 104857600LL, "the slots and space");
	CHECK(bytes_used == 5120000, "the space used");
	CHECK(!strcmp(files[0].id, "f0123456789abcdef") && files[0].slot == 1 && files[0].title == 2 &&
		files[0].kind == DELTA_FILE_GAME_VARIANT && !strcmp(files[0].name, "Swat") && files[0].size == 4096 &&
		files[0].time == 1767000000 && files[0].state == DELTA_FILE_SHARED && !strcmp(files[0].sha256, "@SHA@"),
		"a file");
	CHECK(files[1].kind == DELTA_FILE_SCREENSHOT && files[1].state == DELTA_FILE_SCANNING, "scanning");
	CHECK(files[2].kind == DELTA_FILE_MAP_VARIANT && files[2].state == DELTA_FILE_REFUSED, "refused");

	/* (a player's files: slots alone, and states left out are shared) */
	count = delta_profile_parse_file_share("{\"items\": [{\"file_id\": \"f0123456789abcdef\", \"slot\": 9,"
		" \"title\": \"odst\", \"kind\": \"film\", \"name\": \"Run\", \"size\": 10, \"sha256\": \"@SHA@\"}],"
		" \"next\": null, \"slots\": 48}", &share, &bytes_used, files, 4);
	CHECK(count == 1 && files[0].title == 6 && files[0].state == DELTA_FILE_SHARED && share.slots == 48 &&
		!share.used, "a player's files");
	CHECK(delta_profile_parse_file_share("{\"items\": [], \"next\": null, \"hidden\": true}", NULL, NULL, files, 4) == 0,
		"a hidden record");
	CHECK(delta_profile_parse_file_share("{\"error\": {\"code\": \"not_found\"}}", &share, NULL, files, 4) == -1,
		"an error");
	CHECK(delta_profile_parse_file_share("{\"slots\": 5, \"slots_used\": 9, \"items\": []}", &share, NULL, files, 4) == 0 &&
		!share.slots && !share.used, "more used than there are: none");
	CHECK(delta_profile_parse_file_share(NULL, &share, NULL, files, 4) == -1, "nothing");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
""".replace("@SHA@", SHA)

SOURCES = sorted(SERVICES.glob("*.c")) + [SERVICES / "adapters" / "halo2_core_stubs.c",
                                          SERVICES / "adapters" / "halo3_core_stubs.c",
                                          SRC / "social.c", SRC / "discord_activity.c", SRC / "game_files.c",
                                          ROOT / "port" / "common" / "content" / "game" / "content_sha256.c",
                                          MONOCYPHER / "monocypher.c", MONOCYPHER / "monocypher-ed25519.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_file_share_read(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "file_share_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "file_share_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    # (delta_profile.c is the game list's: HALO_GAME_BROWSER)
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", f"-I{MONOCYPHER}", "-o",
                    str(binary), str(source), str(SRC / "delta_profile.c")] + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")
