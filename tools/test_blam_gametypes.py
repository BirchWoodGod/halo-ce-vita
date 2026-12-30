"""Halo PC's, Custom Edition's and the Mac's game type files (a folder with
a blam.lst) made game type files (#2110): server_gametype_from_blam
(port/common/server/host/server_config.c) reads each kind's record, and the game's
import (port/common/content/game/gametype_files.c) makes each a file once.

The records here are built from the format's facts (nocti1's HaloCE
Gametype Editor, GPL-3.0, which credits Kybo_Ren, ZiON and Thomas K), the
way each game writes them: Halo PC's little-endian, the Mac's big-endian
with one-byte booleans, Custom Edition's with its game settings at 0x9C."""

import shutil
import struct
import subprocess
import zlib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HOST = ROOT / "port" / "linux" / "host"
# (the server's units; their headers are still in HOST)
HOST_UNITS = ROOT / "port" / "common" / "server" / "host"
GAMETYPE_FILES = ROOT / "port" / "common" / "content" / "game" / "gametype_files.c"

DRIVER = r"""
#include "server_config.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	static unsigned char bytes[8192];
	static char text[SERVER_GAMETYPE_TEXT_SIZE];
	struct server_gametype gametype, check;
	char notes[320], error[SERVER_CONFIG_ERROR_SIZE];
	FILE *file = fopen(argv[1], "rb");
	size_t size;

	if (argc < 2 || !file)
		return 2;
	size = fread(bytes, 1, sizeof(bytes), file);
	fclose(file);
	if (!server_gametype_from_blam(bytes, size, &gametype, notes, sizeof(notes), error, sizeof(error)))
	{
		printf("error: %s\n", error);
		return 1;
	}
	if (server_gametype_format(&gametype, "test", text, sizeof(text)) < 0 ||
		!server_gametype_parse(text, strlen(text), &check, error, sizeof(error)))
	{
		printf("unparsed: %s\n", error);
		return 3;
	}
	printf("notes: %s\n%s", notes, text);
	return 0;
}
"""


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


@pytest.fixture(scope="module")
def reader(tmp_path_factory):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("blam")
    driver = folder / "driver.c"
    driver.write_text(DRIVER.replace('#include <stdlib.h>', '#include <stdlib.h>\n#include <string.h>'),
                      encoding="utf-8")
    binary = folder / "blam_reader"
    result = subprocess.run(
        [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", f"-I{HOST}", str(driver),
         str(HOST_UNITS / "server_config.c"), str(HOST_UNITS / "command_line.c"), "-o", str(binary)],
        capture_output=True, text=True)
    assert result.returncode == 0, result.stderr

    def read(record):
        path = folder / "blam.lst"
        path.write_bytes(record)
        run = subprocess.run([str(binary), str(path)], capture_output=True, text=True)
        return run.returncode, run.stdout

    return read


def record(kind="pc", name="Rockets Race", game=5, teams=1, flags=0x23, objectives=1, odd_man_out=0,
           growth=0, respawn=150, suicide=300, lives=0, health=1.5, score=10, weapon_set=11,
           red=0x80C8, blue=0x0002, vehicle_respawn=900, friendly_fire=0, penalty=450, balance=1,
           time_limit=18000, settings=b""):
    """A game type's record as kind ("pc", "mac", "ce") writes it, padded to
    8192 bytes as the games pad theirs."""
    order = ">" if kind == "mac" else "<"
    body = bytearray(0xDC)
    body[0:48] = name.encode("utf-16-be" if kind == "mac" else "utf-16-le")[:46].ljust(48, b"\0")

    def put(offset, value, fmt="I"):
        struct.pack_into(order + fmt, body, offset, value)

    put(0x30, game)
    # (the Mac's booleans one byte, at the field's start)
    body[0x34] = teams
    put(0x38, flags)
    put(0x3C, objectives)
    body[0x40] = odd_man_out
    put(0x44, growth)
    put(0x48, respawn)
    put(0x4C, suicide)
    put(0x50, lives)
    put(0x54, health, "f")
    put(0x58, score)
    put(0x5C, weapon_set)
    put(0x60, red)
    put(0x64, blue)
    put(0x68, vehicle_respawn)
    body[0x6C] = friendly_fire
    put(0x70, penalty)
    body[0x74] = balance
    put(0x78, time_limit)
    at = 0x9C if kind == "ce" else 0x7C
    body[at:at + len(settings)] = settings
    if kind == "ce":
        put(0xD8, ~zlib.crc32(bytes(body[:0xD8])) & 0xFFFFFFFF)
    else:
        struct.pack_into(order + "I", body, 0x98, ~zlib.crc32(bytes(body[:0x98])) & 0xFFFFFFFF)
    return bytes(body).ljust(8192, b"\0")


def race_settings(order, race_type=2, scoring=2):
    return struct.pack(order + "II", race_type, scoring)


@pytest.mark.parametrize("kind", ["pc", "mac", "ce"])
def test_each_kind_reads_the_same(reader, kind):
    code, out = reader(record(kind, settings=race_settings(">" if kind == "mac" else "<")))
    assert code == 0, out
    for line in [
        'name = "Rockets Rac"', 'base = "team_race"', "teams = true", "score_limit = 10", "time_limit = 10",
        "health = 150", "respawn_time = 5", "suicide_penalty = 10", 'weapon_set = "classic"',
        'objectives = "nav_points"', 'players_on_radar = "all"', "friends_on_screen = true",
        "infinite_grenades = false", 'starting_equipment = "generic"', 'friendly_fire = "off"',
        "friendly_fire_penalty = 15", "auto_balance = true",
        "respawn_time = 30", 'red = "custom"', "red_warthog = 4", "red_ghost = 1", "red_rocket_warthog = 4",
        'blue = "warthog"', 'type = "rally"', 'team_scoring = "sum"']:
        assert line in out, (line, out)
    assert "the name cut to 11 characters" in out


def test_a_wrong_checksum_is_refused(reader):
    broken = bytearray(record("pc"))
    broken[0x58] ^= 1
    code, out = reader(bytes(broken))
    assert code == 1 and "checksum" in out


def test_halo_pcs_weapon_sets_skip_no_grenades(reader):
    # (Halo PC: 9 human, 10 covenant, 11 classic, 12 heavy; ours has No
    # Grenades at 10)
    for pc, ours in ((9, "human"), (10, "covenant"), (11, "classic"), (12, "heavy")):
        code, out = reader(record("pc", game=2, teams=0, weapon_set=pc))
        assert code == 0 and f'weapon_set = "{ours}"\n' in out, (pc, out)


def test_slayer_and_the_default_vehicles(reader):
    # (Slayer's no death bonus and no kill penalty bytes; vehicle set 0,
    # Halo PC's default, is every vehicle the map places)
    code, out = reader(record("mac", name="Phantoms", game=2, teams=0, flags=0x32, red=0x40,
                              settings=b"\x01\x00\x01"))
    assert code == 0, out
    for line in ['name = "Phantoms"', 'base = "slayer"', "teams = false", 'players_on_radar = "none"',
                 "invisible = true", 'starting_equipment = "generic"', 'red = "pc"', "death_bonus = false",
                 "kill_penalty = true", "kill_in_order = true"]:
        assert line in out, (line, out)
    assert "blue =" not in out
    assert "notes: \n" in out


def test_oddball_and_values_brought_in_range(reader):
    settings = struct.pack("<BBxxIIIII", 1, 0, 2, 1, 3, 2, 20)
    code, out = reader(record("pc", name="Stalker", game=3, teams=0, lives=200, settings=settings))
    assert code == 0, out
    for line in ['base = "oddball"', "random_start = true", 'speed_with_ball = "fast"', 'trait_with_ball = "invisible"',
                 'trait_without_ball = "damage_resistant"', 'ball_type = "juggernaut"', "balls = 16", "lives = 99"]:
        assert line in out, (line, out)
    assert "Lives 200, brought in range" in out and "Balls 20, brought in range" in out


def test_ctf_is_a_team_game(reader):
    settings = struct.pack("<BBBBI", 1, 0, 0, 1, 1800)
    code, out = reader(record("ce", name="CTF", game=1, teams=0, settings=settings))
    assert code == 0, out
    for line in ['base = "ctf"', "teams = true", "assault = true", "flag_at_home_to_score = true",
                 "single_flag_time = 60"]:
        assert line in out, (line, out)


def test_the_game_imports_each_once_and_never_writes_the_blam_file():
    source = GAMETYPE_FILES.read_text(encoding="utf-8")
    start = source.index("static void blam_import(")
    body = source[start:source.index("\nvoid gametype_files_import(", start)]
    assert body.index("gametype_folder_blam_done(folder(), line)") < body.index("server_gametype_from_blam(")
    assert body.index("file_write(&gametype, name)") < body.index("gametype_folder_blam_mark(folder(), line)")
    importer = source[source.index("\nvoid gametype_files_import("):]
    assert importer.index("blam_import();") < importer.index("gametype_folder_list(folder()")
    folder = (ROOT / "port" / "common" / "content" / "host" / "gametype_folder.c").read_text(encoding="utf-8")
    reading = folder[folder.index("int gametype_folder_read_blam("):]
    reading = reading[:reading.index("\n}\n")]
    assert 'fopen(path, "rb")' in reading and '"w' not in reading and '"a' not in reading
