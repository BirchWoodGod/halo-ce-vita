"""Halo 2 mode's map loaders (port/linux/game/halo2/map_loaders.c): a map's
format told from its header alone (content_map_kind_of,
port/linux/game/content_map_header.h), and what its loader says it is.

map_loaders.c is compiled against stand-ins for the engine's headers and the
level makers, and run on made-up headers (no game file): Halo 1's (Xbox and
MCC), Halo 2's (Xbox, version 8; MCC, version 13 with a 0x380 byte header:
its name at 0xB0, its scenario at 0xD0), Halo 3's MCC (version 13,
little-endian, 0x4000 bytes) and the Xbox 360 disc's (version 11,
big-endian, 0x3000 bytes: its name at 0x18C, its scenario at 0x1B0). A
truncated or damaged header is no format, nor is a version 13 map of
another MCC game (no 'foot' where these games' headers end).

The same headers through content_map_kind_of itself, and the Halo 1 MCC
reader's question (mcc_cache_other_game: which other game's map it is)."""
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
HALO2 = GAME / "halo2"

STUB_CSERIES = r"""
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#ifndef _stricmp
#define _stricmp strcasecmp
#endif
#include <strings.h>
"""
STUB_LEVELS = r"""
struct h2_level_build_result { char why[160]; };
#define H2_LEVEL_NO_TEXTURES "no textures"
#define H2_MAPS_FOLDER "d:\\maps_halo2\\"
boolean h2_level_direct_enabled(void);
boolean h2_level_direct_prepare(char const *, char const *, char *, long, char *, long);
boolean h2_level_cache_path(char const *, char const *, char *, long, struct h2_level_build_result *);
boolean h2_level_first_start(char const *, char const *);
boolean h2_level_name_plain(char const *);
boolean h2_level_textures_missing(void);
boolean h3_level_direct_enabled(void);
boolean h3_level_direct_prepare(char const *, char const *, char *, long, char *, long);
"""
HARNESS = r"""
#include "cseries.h"
#include "map_loaders.h"
#include "h2_level.h"
boolean h2_level_direct_enabled(void) { return FALSE; }
boolean h2_level_direct_prepare(char const *a, char const *b, char *c, long d, char *e, long f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return FALSE; }
boolean h2_level_cache_path(char const *a, char const *b, char *c, long d, struct h2_level_build_result *e)
{ (void)a; (void)b; (void)c; (void)d; (void)e; return FALSE; }
boolean h2_level_first_start(char const *a, char const *b) { (void)a; (void)b; return FALSE; }
boolean h2_level_name_plain(char const *a) { (void)a; return TRUE; }
boolean h2_level_textures_missing(void) { return FALSE; }
boolean h3_level_direct_enabled(void) { return FALSE; }
boolean h3_level_direct_prepare(char const *a, char const *b, char *c, long d, char *e, long f)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return FALSE; }
int main(int count, char **paths)
{
	int index;
	/* ("-t" first: each file's scenario type alone) */
	int types = count > 1 && !strcmp(paths[1], "-t");
	for (index = 1 + types; index < count; index++)
	{
		struct map_loader_entry entry;
		struct map_loader const *loader = map_loader_for_file(paths[index], &entry);
		if (types)
			printf("%d\n", loader ? entry.scenario_type : -100);
		else
			printf("%d %s|%s|%s\n", map_format_of_file(paths[index]), loader ? loader->label : "-",
				loader ? entry.name : "", loader ? entry.scenario : "");
	}
	return 0;
}
"""


def header_x360(name=b"guardian", scenario=b"levels\\multi\\guardian\\guardian", size=0x3000, foot=True, kind=1):
    data = bytearray(size)
    data[0:8] = b"head" + struct.pack(">I", 11)
    if size >= 0x13E:
        data[0x13C:0x13E] = struct.pack(">h", kind)
    data[0x18C:0x18C + len(name)] = name
    data[0x1B0:0x1B0 + len(scenario)] = scenario
    if foot and size >= 0x3000:
        data[0x2FFC:0x3000] = b"foot"
    return bytes(data)


def header_mcc3(name=b"guardian", scenario=b"levels\\multi\\guardian\\guardian", kind=1):
    data = bytearray(0x4000)
    data[0:8] = b"daeh" + struct.pack("<I", 13)
    data[0x18:0x1A] = struct.pack("<h", kind)
    data[0xC0:0xC0 + len(name)] = name
    data[0xE0:0xE0 + len(scenario)] = scenario
    data[0x3FFC:0x4000] = b"toof"
    return bytes(data)


def header_halo1(version=5):
    data = bytearray(0x800)
    data[0:8] = b"daeh" + struct.pack("<I", version)
    data[0x7FC:0x800] = b"toof"
    return bytes(data)


def header_halo2_xbox(name=b"coagulation", scenario=b"scenarios\\multi\\coagulation\\coagulation"):
    data = bytearray(0x800)
    data[0:8] = b"daeh" + struct.pack("<I", 8)
    data[0x198:0x198 + len(name)] = name
    data[0x1BC:0x1BC + len(scenario)] = scenario
    data[0x7FC:0x800] = b"toof"
    return bytes(data)


def header_mcc2(name=b"coagulation", scenario=b"scenarios\\multi\\coagulation\\coagulation", size=0x800):
    """MCC's Halo 2: version 13, 'foot' at 0x37C, the file's bytes after it"""
    data = bytearray(size)
    data[0:8] = b"daeh" + struct.pack("<I", 13)
    data[0xB0:0xB0 + len(name)] = name
    data[0xD0:0xD0 + len(scenario)] = scenario
    data[0x37C:0x380] = b"toof"
    return bytes(data)


def header_mcc_other():
    """version 13 with no 'foot' where Halo 1's, 2's or 3's header ends (MCC's
    Reach or Halo 2 Anniversary multiplayer)"""
    data = bytearray(0x4000)
    data[0:8] = b"daeh" + struct.pack("<I", 13)
    return bytes(data)


@pytest.fixture(scope="module")
def program(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    top = tmp_path_factory.mktemp("map_formats")
    work = top / "halo2"
    work.mkdir()
    shutil.copy(HALO2 / "map_loaders.c", work / "map_loaders.c")
    shutil.copy(HALO2 / "map_loaders.h", work / "map_loaders.h")
    shutil.copy(HALO2 / "h2_map_storage.h", work / "h2_map_storage.h")
    shutil.copy(GAME / "content_map_header.h", top / "content_map_header.h")
    shutil.copy(GAME / "content_bytes.h", top / "content_bytes.h")
    (work / "cseries.h").write_text(STUB_CSERIES)
    (work / "cseries_windows.h").write_text("")
    (work / "h2_level.h").write_text(STUB_LEVELS)
    (work / "h3_level.h").write_text("")
    (work / "harness.c").write_text(HARNESS)
    binary = work / "harness"
    subprocess.run([compiler, "-std=gnu11", "-w", "-o", str(binary), str(work / "harness.c"),
                    str(work / "map_loaders.c")], check=True)
    return binary


KINDS_HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include "content_map_header.h"
int main(int count, char **paths)
{
	int index;
	for (index = 1; index < count; index++)
	{
		static unsigned char header[CONTENT_MAP_KIND_HEADER_SIZE];
		FILE *file = fopen(paths[index], "rb");
		size_t got = file ? fread(header, 1, sizeof(header), file) : 0;
		int kind = content_map_kind_of(header, got, NULL);
		const char *game = content_map_kind_game(kind);
		/* (Halo 1's reader asks the first 0x800 bytes first) */
		int early = content_map_kind_of(header, got < 0x800 ? got : 0x800, NULL);
		if (file)
			fclose(file);
		printf("%d %s %d\n", kind, game ? game : "-", early);
	}
	return 0;
}
"""


@pytest.fixture(scope="module")
def kinds(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    work = tmp_path_factory.mktemp("map_kinds")
    shutil.copy(GAME / "content_map_header.h", work / "content_map_header.h")
    shutil.copy(GAME / "content_bytes.h", work / "content_bytes.h")
    (work / "kinds.c").write_text(KINDS_HARNESS)
    binary = work / "kinds"
    subprocess.run([compiler, "-std=c89", "-pedantic", "-Wall", "-Werror", "-Wno-long-long", "-o", str(binary),
                    str(work / "kinds.c")], check=True)
    return binary


def formats(program, tmp_path, **files):
    paths = []
    for name, data in files.items():
        path = tmp_path / f"{name}.map"
        path.write_bytes(data)
        paths.append(str(path))
    lines = subprocess.run([str(program), *paths], capture_output=True, text=True, check=True).stdout.splitlines()
    return dict(zip(files, lines))


def test_the_360_discs_maps(program, tmp_path):
    result = formats(program, tmp_path, guardian=header_x360())
    assert result["guardian"].split(" ", 1)[1] == "Halo 3 (Xbox 360)|guardian|levels\\multi\\guardian\\guardian"


def test_mccs_halo_3_and_halo_1_maps_unchanged(program, tmp_path):
    result = formats(program, tmp_path, mcc=header_mcc3(), halo1=header_halo1())
    assert result["mcc"].split(" ", 1)[1] == "Halo 3|guardian|levels\\multi\\guardian\\guardian"
    assert result["halo1"].split(" ", 1)[1].startswith("Halo|")


def test_a_short_or_damaged_360_header_is_no_format(program, tmp_path):
    result = formats(program, tmp_path, short=header_x360(size=0x2000), nofoot=header_x360(foot=False),
                     version=b"head" + struct.pack(">I", 12) + bytes(0x3000 - 8))
    for name in ("short", "nofoot", "version"):
        assert result[name] == "0 -||", (name, result[name])


def test_mccs_halo_2_maps(program, tmp_path):
    result = formats(program, tmp_path, coagulation=header_mcc2())
    assert result["coagulation"].split(" ", 1)[1] == "Halo 2|coagulation|scenarios\\multi\\coagulation\\coagulation"


def test_the_xboxs_halo_2_maps(program, tmp_path):
    result = formats(program, tmp_path, coagulation=header_halo2_xbox())
    assert result["coagulation"].split(" ", 1)[1] == \
        "Halo 2 (Xbox)|coagulation|scenarios\\multi\\coagulation\\coagulation"


def test_mccs_halo_1_maps_stay_halo_1(program, tmp_path):
    result = formats(program, tmp_path, mcc1=header_halo1(13), ce=header_halo1(609))
    assert result["mcc1"].split(" ", 1)[1].startswith("Halo|")
    assert result["ce"].split(" ", 1)[1].startswith("Halo|")


def test_other_mcc_games_and_compressed_maps_are_no_format(program, tmp_path):
    result = formats(program, tmp_path, other=header_mcc_other(), compressed=header_halo1(0x861A0000 | 609),
                     short3=header_mcc3()[:0x3000])
    for name in ("other", "compressed", "short3"):
        assert result[name] == "0 -||", (name, result[name])


def types_of(program, tmp_path, **files):
    paths = []
    for name, data in files.items():
        path = tmp_path / f"{name}.map"
        path.write_bytes(data)
        paths.append(str(path))
    lines = subprocess.run([str(program), "-t", *paths], capture_output=True, text=True, check=True).stdout.splitlines()
    return {name: int(line) for name, line in zip(files, lines)}


def test_halo_3s_scenario_type_from_the_header(program, tmp_path):
    """Halo 3's multiplayer test is the scenario's own type (the header's
    copy: MCC's at 0x18, the 360's at 0x13C, big-endian), not its path: an
    Editing Kit map's scenario may be under neither levels\\multi nor
    levels\\dlc. The others' headers hold none (-1)"""
    result = types_of(program, tmp_path,
                      mcc_multi=header_mcc3(),
                      mcc_mod=header_mcc3(b"koi", b"levels\\mod_levels\\koi\\koi"),
                      mcc_solo=header_mcc3(b"010_jungle", b"levels\\solo\\010_jungle\\010_jungle", kind=0),
                      mcc_shared=header_mcc3(b"shared", b"maps\\shared.map", kind=3),
                      x360_multi=header_x360(),
                      x360_menu=header_x360(b"mainmenu", b"levels\\ui\\mainmenu\\mainmenu", kind=2),
                      x360_solo=header_x360(b"010_jungle", b"levels\\solo\\010_jungle\\010_jungle", kind=0),
                      halo2=header_mcc2(), halo1=header_halo1())
    assert result == {"mcc_multi": 1, "mcc_mod": 1, "mcc_solo": 0, "mcc_shared": 3,
                      "x360_multi": 1, "x360_menu": 2, "x360_solo": 0, "halo2": -1, "halo1": -1}


def test_the_multiplayer_test_reads_the_type():
    """halo2_mode.c's Halo 3 multiplayer test: the scenario's type, not a
    path under levels\\multi or levels\\dlc"""
    mode = (ROOT / "port/linux/game/halo2_mode.c").read_text()
    start = mode.index("static boolean halo2_mode_title_files_multiplayer_map(")
    body = mode[start:mode.index("\n}\n", start)]
    assert "entry.scenario_type == _map_loader_scenario_multiplayer" in body
    assert '"\\\\dlc\\\\"' not in body


def kinds_of(kinds, tmp_path, **files):
    paths = []
    for name, data in files.items():
        path = tmp_path / f"{name}.map"
        path.write_bytes(data)
        paths.append(str(path))
    lines = subprocess.run([str(kinds), *paths], capture_output=True, text=True, check=True).stdout.splitlines()
    return dict(zip(files, lines))


def test_content_map_kind_of(kinds, tmp_path):
    # (content_map_kind: 0 unknown, 1 Halo 1, 2 Halo 2 Xbox, 3 Halo 2 MCC,
    # 4 Halo 3 MCC, 5 Halo 3 Xbox 360; then its game, and the kind of its first
    # 0x800 bytes)
    result = kinds_of(kinds, tmp_path, xbox1=header_halo1(5), mcc1=header_halo1(13), xbox2=header_halo2_xbox(),
                      mcc2=header_mcc2(), mcc3=header_mcc3(), x360=header_x360(), other=header_mcc_other(),
                      nofoot=header_x360(foot=False))
    assert result == {
        "xbox1": "1 Halo 1", "mcc1": "1 Halo 1", "xbox2": "2 Halo 2 2", "mcc2": "3 Halo 2 3",
        "mcc3": "4 Halo 3 0", "x360": "5 Halo 3 0", "other": "0 - 0", "nofoot": "0 - 0",
    }
