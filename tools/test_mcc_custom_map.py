"""Halo 2 and Halo 3 custom maps' identity
(port/linux/game/halo2/mcc_custom_map.c): a map is its package and its
file's stem, never its header's name or its scenario's path. Builds the
unit with port/linux/tests/mcc_custom_map_test.c and runs it on a scratch
folder laid out as Workshop items, the set folder's files links into them
(as a player's are). No game assets.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import hashlib
import json
import os
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def item(root, item_id, engine, maps, title=None, version=(1, 0, 0), with_id=True):
    """a Workshop item's folder: ModInfo.json, multiplayer/<stem>.json and
    maps/<stem>.map for each (file stem, json fields)"""
    folder = root / "items" / item_id
    (folder / "maps").mkdir(parents=True)
    (folder / "multiplayer").mkdir()
    info = {
        "ModVersion": {"Major": version[0], "Minor": version[1], "Patch": version[2]},
        "Engine": engine,
        "InheritSharedFiles": "FromMCC",
        "GameModContents": {"HasSharedFiles": False,
                            "MultiplayerMaps": [f"multiplayer/{stem}.json" for stem, _ in maps]},
    }
    if with_id:
        info["ModIdentifier"] = {"ModGuid": "00000000-0000-0000-0000-000000000000",
                                 "HostedModIds": {"SteamWorkshopId": int(item_id)}}
    if title:
        info["Title"] = {"Neutral": title}
    (folder / "ModInfo.json").write_text(json.dumps(info, indent="\t"), encoding="utf-8")
    for stem, fields in maps:
        (folder / "multiplayer" / f"{stem}.json").write_text(json.dumps(fields, indent=2), encoding="utf-8")
        (folder / "maps" / f"{stem}.map").write_bytes(b"head" + stem.encode() * 64)
    return folder


def test_mcc_custom_map(tmp_path):
    if os.name == "nt":
        pytest.skip("the test links files")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    coldsnap = item(tmp_path, "3837531017", "Halo3", [("coldsnap", {
        "ScenarioFile": "coldsnap",
        "Title": {"Neutral": "Coldsnap", "Spanish": "Coldsnap (es)"},
        "Description": {"Neutral": "A frozen plateau."},
        "Images": {"Large": "images\\large.png", "Thumbnail": "images\\thumbnail.png",
                   "LoadingScreen": "images\\loading.png", "TopDown": ""},
    })], version=(1, 0, 1))
    koi = item(tmp_path, "3853849156", "Halo3", [("koi_swamp", {
        "ScenarioFile": "levels/mod_levels/koi_r9_walk/koi_swamp",
    })], title="Koi Swamp Item", with_id=False)
    packaged = item(tmp_path, "1234", "Halo3", [("snowbound", {"ScenarioFile": "snowbound"})])
    escape = item(tmp_path, "5678", "Halo3", [("escape", {"ScenarioFile": "escape"})])
    info = json.loads((escape / "ModInfo.json").read_text())
    info["GameModContents"]["MultiplayerMaps"] = ["../1234/multiplayer/snowbound.json"]
    (escape / "ModInfo.json").write_text(json.dumps(info))
    # (the set folder: links into the items, as the player's are)
    set_folder = tmp_path / "set"
    set_folder.mkdir()
    for folder, stem in ((coldsnap, "coldsnap"), (koi, "koi_swamp"), (packaged, "snowbound"), (escape, "escape")):
        (set_folder / f"{stem}.map").symlink_to(folder / "maps" / f"{stem}.map")
    stock = tmp_path / "stock"
    stock.mkdir()
    (stock / "snowbound.map").write_bytes(b"stock")
    (stock / "loose.map").write_bytes(b"loose")
    # (an item whose map is itself a link out of it, as a test's item is: the
    # first package on the way counts; the set folder's link names it otherwise)
    chained = item(tmp_path, "999000001", "Halo3", [("wstest", {"ScenarioFile": "wstest"})])
    (chained / "maps" / "wstest.map").unlink()
    (chained / "maps" / "wstest.map").symlink_to(stock / "loose.map")
    (set_folder / "linked.map").symlink_to(chained / "maps" / "wstest.map")

    binary = tmp_path / "mcc_custom_map_test"
    build = subprocess.run(
        [cc, "-std=c11", "-D_DEFAULT_SOURCE", "-D_XOPEN_SOURCE=700", "-Wall", "-Wextra", "-Werror", "-O1",
         "-fsanitize=address,undefined",
         str(ROOT / "port" / "linux" / "tests" / "mcc_custom_map_test.c"),
         str(ROOT / "port" / "linux" / "game" / "halo2" / "mcc_custom_map.c"),
         str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c"),
         "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary), str(tmp_path)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    # (the digests, made here as docs/mcc.md says)
    expected = {
        "set/coldsnap.map": (coldsnap / "maps" / "coldsnap.map", coldsnap, "multiplayer/coldsnap.json"),
        "stock/loose.map": (stock / "loose.map", None, None),
        "set/linked.map": (stock / "loose.map", chained, "multiplayer/wstest.json"),
    }
    lines = [line.split() for line in result.stdout.splitlines() if line.startswith("digest ")]
    assert len(lines) == 3
    for _, name, metadata, digest in lines:
        file, package, map_json = expected[name]
        want = bytes(32)
        if package:
            files = sorted([("modinfo.json", (package / "ModInfo.json").read_bytes()),
                            (map_json.lower(), (package / map_json).read_bytes())])
            sha = hashlib.sha256(b"MCC package metadata 1")
            for path, data in files:
                sha.update(path.encode() + b"\0" + struct.pack("<I", len(data)) + data)
            want = sha.digest()
        assert metadata == want.hex(), name
        data = file.read_bytes()
        whole = hashlib.sha256(b"MCC custom map 1" + struct.pack("<Q", len(data)) + data + want).hexdigest()
        assert digest == whole, name


def test_stock_keyed_places_ask():
    """the places that key on a stock map's name or scenario ask whether the
    map is custom first (halo2_mode_map_custom, halo2_mode_loaded_map_custom)"""
    game = ROOT / "port" / "linux" / "game"
    asks = {
        "halo2/h3_spec_vehicles.c": ("halo2_mode_loaded_map_custom()", 3),
        "halo2/h3_campaign.c": ("halo2_mode_loaded_map_custom()", 1),
        "halo2/h3_menu_basic_look.c": ("look_map_stock(name)", 2),
        "halo2/h3_menu.c": ("!halo2_mode_map_custom(h3m_maps[map])", 1),
        "halo2/h3_menu_basic.c": ("halo2_mode_custom_map_text(map->file", 1),
    }
    for name, (text, count) in asks.items():
        found = (game / name).read_text(encoding="latin-1").count(text)
        assert found == count, f"{name}: {text} {found} times, not {count}"
    mode = (game / "halo2_mode.c").read_text(encoding="latin-1")
    # (the titles, and the multiplayer test giving way to the package's list)
    assert mode.count("halo2_mode_custom_map_title(") == 3
    assert mode.count("custom.custom && custom.map_json[0]") == 2
