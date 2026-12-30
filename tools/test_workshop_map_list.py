"""Halo 2 and Halo 3 Workshop maps in the games' map pickers
(port/linux/game/halo2/workshop_map_list.c): which rows there are and in
what order, an opted-out item's none, a refused map's kept with its line.
Builds the unit with port/linux/tests/workshop_map_list_test.c and runs it
on scratch Steam libraries laid out as Workshop items. No game assets.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import json
import os
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    # (raw UTF-8, as the items' files are: json_reader.h takes no \u escape past ASCII)
    path.write_text(json.dumps(value, indent="\t", ensure_ascii=False), encoding="utf-8")


def item(library, item_id, engine, maps=(), title=None, description=None, maps_folder="maps", campaign=None,
         campaign_info=None, files=()):
    """a Workshop item: ModInfo.json; for each (file stem, map json or None)
    multiplayer/<stem>.json and <maps_folder>/<stem>.map; campaign: the
    (stem, json) of CampaignInfo.json's levels, their maps in maps_folder"""
    folder = library / item_id
    contents = {"HasSharedFiles": False, "HasCampaign": campaign is not None,
                "MultiplayerMaps": [f"multiplayer/{stem}.json" for stem, _ in maps]}
    info = {"ModIdentifier": {"HostedModIds": {"SteamWorkshopId": int(item_id)}},
            "Engine": engine, "InheritSharedFiles": "FromMCC", "GameModContents": contents}
    if title:
        info["Title"] = {"Neutral": title}
    if description:
        info["Description"] = {"Neutral": description}
    write_json(folder / "ModInfo.json", info)
    for stem, fields in maps:
        write_json(folder / "multiplayer" / f"{stem}.json", fields if fields is not None else {"ScenarioFile": stem})
        (folder / maps_folder).mkdir(parents=True, exist_ok=True)
        (folder / maps_folder / f"{stem}.map").write_bytes(b"map")
    if campaign is not None:
        for stem, fields in campaign:
            write_json(folder / "campaign" / f"{stem}.json", fields)
            if not stem.startswith("all"):
                (folder / maps_folder).mkdir(parents=True, exist_ok=True)
                (folder / maps_folder / f"{stem}.map").write_bytes(b"map")
        if campaign_info is not None:
            campaign_info = dict(campaign_info)
            campaign_info["CampaignMaps"] = [f"campaign/{stem}.json" for stem, _ in campaign]
            write_json(folder / "CampaignInfo.json", campaign_info)
    for relative in files:
        (folder / relative).parent.mkdir(parents=True, exist_ok=True)
        (folder / relative).write_bytes(b"\x89PNG picture")
    return folder


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    if os.name == "nt":
        pytest.skip("the test reads folders with opendir")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    out = tmp_path_factory.mktemp("build") / "workshop_map_list_test"
    build = subprocess.run(
        [cc, "-std=c11", "-D_DEFAULT_SOURCE", "-D_XOPEN_SOURCE=700", "-Wall", "-Wextra", "-Werror", "-O1",
         "-fsanitize=address,undefined",
         str(ROOT / "port" / "linux" / "tests" / "workshop_map_list_test.c"),
         str(ROOT / "port" / "linux" / "game" / "halo2" / "workshop_map_list.c"),
         str(ROOT / "port" / "linux" / "game" / "halo2" / "mcc_custom_map.c"),
         str(ROOT / "port" / "common" / "content" / "game" / "content_sha256.c"),
         "-o", str(out)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    return out


@pytest.fixture(scope="module")
def libraries(tmp_path_factory):
    root = tmp_path_factory.mktemp("libraries")
    first, second = root / "first" / "976730", root / "second" / "976730"
    first.mkdir(parents=True)
    second.mkdir(parents=True)
    # (Halo 2 multiplayer: names sort the rows, whatever the ids or files)
    item(first, "1002", "Halo2", [
        ("zulu", {"ScenarioFile": "scenarios\\multi\\zulu\\zulu", "Title": {"Neutral": "Alpine"},
                  "Description": {"Neutral": "Snow.", "Spanish": "Nieve."},
                  "Images": {"Large": "images\\large.png", "Thumbnail": "images\\missing.png",
                             "LoadingScreen": "images/loading.png"}}),
        ("Beta", {"ScenarioFile": "Beta", "Title": {"Neutral": "Canyon", "Spanish": "Cañón"}}),
    ], title="Two Maps", description="The item's own words.", files=("images/large.png", "images/loading.png"))
    item(first, "1001", "Halo2", [("ascent", {"ScenarioFile": "ascent", "Title": {"Neutral": "Bastion"}})],
         maps_folder="Maps")
    # (no map JSON title: the item's title; no description: the item's)
    item(first, "1003", "Halo2", [("untitled", {"ScenarioFile": "untitled"})], title="Delta Item",
         description="From the item.")
    # (the author asked: never listed)
    item(first, "2000", "Halo2", [("hidden", {"ScenarioFile": "hidden", "Title": {"Neutral": "Hidden"}})])
    # (refused by the game's checks: kept, with its line)
    item(first, "3000", "Halo2", [("broken", {"ScenarioFile": "broken", "Title": {"Neutral": "Echo"}})])
    # (its JSON names a map the item lacks)
    lost = item(first, "3001", "Halo2", [("lost", {"ScenarioFile": "lost", "Title": {"Neutral": "Foxtrot"}})])
    (lost / "maps" / "lost.map").unlink()
    # (a file name a level can't hold)
    item(first, "3002", "Halo2", [("two words", {"ScenarioFile": "two words", "Title": {"Neutral": "Golf"}})])
    # (a long file name: cut to fit the level's 31 letters)
    item(first, "3003", "Halo2", [("a_very_long_map_file_name_indeed", {"ScenarioFile": "a_very_long_map_file_name_indeed",
                                                                        "Title": {"Neutral": "Hotel"}})])
    # (other games' items)
    item(first, "4000", "Halo3", [("coldsnap", {"ScenarioFile": "coldsnap", "Title": {"Neutral": "Coldsnap"}})],
         files=("images/coldsnap.png",))
    item(first, "4001", "Halo2A", [("h2a", {"ScenarioFile": "h2a", "Title": {"Neutral": "Anniversary"}})])
    item(first, "4002", "Halo3ODST", [("odst", {"ScenarioFile": "odst", "Title": {"Neutral": "ODST"}})])
    # (Halo 2 campaigns: one row each, its first level in the campaign's order)
    item(first, "5000", "Halo2", title="Third Person", description="Item words.", maps_folder="halo2", campaign=[
        ("03a_oldmombasa", {"ScenarioFile": "03a_oldmombasa", "Images": {"Large": "assets\\outskirts.png"}}),
        ("01b_spacestation", {"ScenarioFile": "01b_spacestation"}),
    ], campaign_info={"Title": {"Neutral": "Third Person Campaign"}, "Description": {"Neutral": "Over the shoulder."}},
         files=("assets/outskirts.png",))
    item(first, "5001", "Halo2", title="All Missions", campaign=[("all", {"ScenarioFile": "all"})],
         campaign_info={"Title": {"Neutral": "3-8"}}, files=("maps/04a_gasgiant.map", "maps/03b_newmombasa.map"))
    # (the same item in a second library: the first library's)
    item(second, "1001", "Halo2", [("ascent", {"ScenarioFile": "ascent", "Title": {"Neutral": "Second Copy"}})])
    item(second, "6000", "Halo2", [("india", {"ScenarioFile": "india", "Title": {"Neutral": "India"}})])
    (first / "not_an_item").mkdir()
    return first, second


def rows(binary, title, libraries, language="", most=64):
    result = subprocess.run([str(binary), str(title), str(most), language, *map(str, libraries)],
                            capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    lines = result.stdout.splitlines()
    header = lines[0].split()
    listed = [line.split("|") for line in lines[1:] if "|" in line]
    return int(header[1]), int(header[3]), listed, [line for line in lines if line.startswith("read ")]


def test_halo2_rows_order_opt_out_refused(binary, libraries):
    count, opted_out, listed, read = rows(binary, 2, libraries)
    assert count == len(listed)
    assert opted_out == 1
    levels = [row[0] for row in listed]
    names = [row[3] for row in listed]
    # (multiplayer by name, then the campaigns by name)
    assert names == ["Alpine", "Bastion", "Canyon", "Delta Item", "Echo", "Foxtrot", "Golf", "Hotel", "India",
                     "3-8", "Third Person Campaign"]
    assert [row[1] for row in listed] == ["0"] * 9 + ["1", "1"]
    # (the levels the game plays: <file>@<id>, the file as it is spelled)
    assert levels[:4] == ["zulu@1002", "ascent@1001", "Beta@1002", "untitled@1003"]
    # (never the opted-out item's, another game's, or a second copy)
    assert not any(row[7] in ("2000", "4000", "4001", "4002") for row in listed)
    assert "Second Copy" not in names
    # (a long name cut to 31 letters)
    hotel = listed[names.index("Hotel")]
    assert hotel[0] == "a_very_long_map_file_name_@3003" and len(hotel[0]) == 31 and hotel[2] == "0"
    # (refused: kept with their one line)
    refused = {row[3]: row[5] for row in listed if row[2] == "1"}
    assert refused == {
        "Echo": "It was made for a different shared.map (Halo 2).",
        "Foxtrot": "Workshop item 3001 has no map named lost.",
        "Golf": "Its file name has characters a level name can't have.",
    }
    # (texts: the map's, else the item's)
    alpine, delta = listed[0], listed[names.index("Delta Item")]
    assert alpine[4] == "Snow." and delta[4] == "From the item."
    # (pictures that are there: Large, Thumbnail (missing), LoadingScreen)
    assert alpine[6] == "large.png,,loading.png"
    assert read == ["read zulu@1002 12"]


def test_halo2_campaign_rows(binary, libraries):
    _, _, listed, _ = rows(binary, 2, libraries)
    campaigns = {row[3]: row for row in listed if row[1] == "1"}
    third = campaigns["Third Person Campaign"]
    # (its first level in the campaign's order, its texts, its first level's picture with one)
    assert third[0] == "01b_spacestation@5000"
    assert third[4] == "Over the shoulder."
    assert third[6] == "outskirts.png,,"
    # (its JSON names no level that is there: its maps by their files)
    assert campaigns["3-8"][0] == "03b_newmombasa@5001"


def test_halo3_rows(binary, libraries):
    _, opted_out, listed, _ = rows(binary, 3, libraries)
    assert opted_out == 0
    assert [(row[0], row[3]) for row in listed] == [("coldsnap@4000", "Coldsnap")]


def test_language_and_limit(binary, libraries):
    _, _, listed, _ = rows(binary, 2, libraries, language="es-MX")
    names = [row[3] for row in listed]
    assert "Cañón" in names and listed[0][4] == "Nieve."
    # (a full list stops; the rows it has are still in order)
    _, _, few, _ = rows(binary, 2, libraries, most=3)
    assert len(few) == 3
    assert [row[3] for row in few] == sorted((row[3] for row in few), key=str.lower)


def test_pickers_use_the_list():
    """each picker builds its Workshop rows from the list and leaves refused rows out"""
    game = ROOT / "port" / "linux" / "game"
    mode = (game / "halo2_mode.c").read_text(encoding="latin-1")
    assert "workshop_map_list_build(" in mode
    for name in ("halo2/h2_menu_make.c", "halo2/h3_menu.c", "halo2/h3_menu_basic.c"):
        text = (game / name).read_text(encoding="latin-1")
        assert "halo2_mode_workshop_maps(" in text, name
