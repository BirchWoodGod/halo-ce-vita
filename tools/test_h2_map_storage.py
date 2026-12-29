"""How an MCC Halo 2 map's file is read (port/linux/game/halo2/h2_map_storage.h)
and how MCC Workshop levels are named and find their shared files
(h2_workshop_maps.c): stored whole or in chunks by the header alone, a
stale chunk table on a whole map never read, zlib chunks without an end
taken, damaged ones refused; <file>@<item id> names; an item's own
shared.map in MCC's layout, then h2_maps_win64_dx11, then maps; Halo 3's
own shared.map and campaign.map in halo3\\maps, then maps. Builds
port/linux/tests/h2_map_storage_test.c with the port's zlib, on streams and
item folders made here. No game assets.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import random
import shutil
import subprocess
import zlib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
ZLIB = ROOT / "port" / "third_party" / "zlib"


def streams(folder):
    """a chunk's bytes, and its zlib stream three ways: whole, without its
    end (flushed, never finished, as some Workshop maps' are), damaged"""
    rng = random.Random(13)
    plain = bytes(rng.choice(b"halo2 workshop map ") for _ in range(0x40000))
    (folder / "plain.bin").write_bytes(plain)
    (folder / "ended.bin").write_bytes(zlib.compress(plain, 6))
    stream = zlib.compressobj(6)
    (folder / "open.bin").write_bytes(stream.compress(plain) + stream.flush(zlib.Z_SYNC_FLUSH))
    damaged = bytearray(zlib.compress(plain, 6))
    damaged[2] = 0xFF
    damaged[3:40] = bytes(37)
    (folder / "damaged.bin").write_bytes(bytes(damaged))


def items(folder):
    """item folders under the game's names for them (a POSIX file name may
    hold backslashes): 200 in MCC's layout and maps, 300 h2_maps_win64_dx11
    alone, 400 maps alone, 500 textures.dat alone"""
    files = [
        "200\\halo2\\h2_maps_win64_dx11\\shared.map", "200\\halo2\\h2_maps_win64_dx11\\textures.dat",
        "200\\maps\\shared.map", "300\\h2_maps_win64_dx11\\shared.map", "400\\maps\\shared.map",
        "500\\maps\\textures.dat",
    ]
    for name in files:
        (folder / ("d:\\maps_halo2_workshop\\" + name)).write_bytes(b"x")
    # (Halo 3's: 600 its own shared.map and campaign.map in MCC's layout and
    # a stray maps\shared.map, 700 shared.map alone in maps, 800 textures.dat)
    for name in ["600\\halo3\\maps\\shared.map", "600\\halo3\\maps\\campaign.map", "600\\maps\\shared.map",
                 "700\\maps\\shared.map", "800\\maps\\textures.dat"]:
        (folder / ("d:\\maps_halo3_workshop\\" + name)).write_bytes(b"x")


def test_h2_map_storage(tmp_path):
    if os.name == "nt":
        pytest.skip("the item folders are file names with backslashes")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    streams(tmp_path)
    items(tmp_path)
    binary = tmp_path / "h2_map_storage_test"
    build = subprocess.run(
        [cc, "-std=c11", "-D_DEFAULT_SOURCE", "-D_XOPEN_SOURCE=700", "-Wall", "-Wextra", "-Werror", "-O1",
         "-fsanitize=address,undefined", "-DZ_PREFIX", f"-I{ZLIB}",
         str(ROOT / "port" / "linux" / "tests" / "h2_map_storage_test.c"),
         str(ROOT / "port" / "linux" / "game" / "halo2" / "h2_workshop_maps.c"),
         *(str(ZLIB / f"{name}.c") for name in ("adler32", "crc32", "inffast", "inflate", "inftrees", "zutil")),
         "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary), str(tmp_path)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr


def test_readers_share_the_rules():
    """the game's reader and the harness's include the one header, and the
    Halo 2 mode refuses what it can't read with one line"""
    halo2 = ROOT / "port" / "linux" / "game" / "halo2"
    cache = (halo2 / "h2_cache.c").read_text(encoding="latin-1")
    assert '#include "h2_map_storage.h"' in cache
    assert "h2_map_storage(cache->header_bytes" in cache
    assert "h2_map_storage_inflate(" in cache
    mode = (ROOT / "port" / "linux" / "game" / "halo2_mode.c").read_text(encoding="latin-1")
    assert "workshop_browser_opted_out(id)" in mode
    assert "_h2_map_stored_none" in mode
