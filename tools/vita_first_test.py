#!/usr/bin/env python3
"""The first start's YOUR GAMES and old saves screens (port/vita/setup/
setup_first.c) on Linux: the setup's harness (port/vita/tests/setup_test.c,
built as tools/vita_setup_test.py builds it) run through each case over a
made-up memory card, its pictures kept as PNG files.

    python3 tools/vita_first_test.py WORK SHOTS

WORK is a new scratch folder of the test's own: each case makes its card
there, and nothing is deleted (look at it, or remove it, afterwards). SHOTS
gets the pictures (linux-first-<case>-<name>.png).

The cards hold no game file: a level's map is a few made-up bytes with the
fields the screens read (a size, a name), and so is its compiled folder.

Cases, YOUR GAMES: no Halo 2 or Halo 3 level (the steps for the PC, Wi-Fi
connected and not); levels ready, with their names from the maps' own
files; levels made by another version; a level whose map is gone or is
another copy; a long list scrolled; a build without the two modes; nobody
at the buttons.

Cases, CHOOSE A GAME (port/vita/setup/setup_pick.c): all three games ready;
the bar on the game played last; YOUR GAMES opened from it; no level; levels
not ready; a test version with one of the two games; Halo's program alone;
Halo CE's maps gone; circle confirms.

Cases, the old saves (the folders tools/test_vita_saves.py makes): profiles
of two apps found and copied, one name Warthog has, one damaged; a name
clash picked; not now; nobody there; nothing found, at a start and from the
settings; the card full.
"""

import argparse
import os
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import vita_setup_test  # noqa: E402
import vita_test_xiso  # noqa: E402

FAILURES = []
# a build's maker versions (Halo 3's BSP, bitmaps, light, tags; Halo 2's make, format)
VERSIONS = (7, 5, 3, 9, 12, 2)


def check(condition, what):
    print(("ok    " if condition else "FAIL  ") + what)
    if not condition:
        FAILURES.append(what)


def halo3_map(data: Path, level: str, name: str, size: int = 4096, folder: str = "maps_halo3_xbox360"):
    """a Halo 3 map of `size` bytes and its info file with the level's name"""
    maps = data / folder
    (maps / "info").mkdir(parents=True, exist_ok=True)
    (maps / f"{level}.map").write_bytes(b"\0" * size)
    info = bytearray(0x84)
    info[0x30:0x34] = b"levl"
    text = name.encode("utf-16-be")[:62]
    info[0x44:0x44 + len(text)] = text
    (maps / "info" / f"{level}.mapinfo").write_bytes(bytes(info))


def halo2_map(data: Path, level: str, name: str, folder: str = "maps_halo2_xbox") -> int:
    """a Halo 2 Xbox map with the scenario's level name where the game keeps it; its size"""
    base = 0x80061000
    tags = bytearray(0x600)
    struct.pack_into("<II", tags, 0x398, 1, base + 0x400)
    struct.pack_into("<II", tags, 0x410, 1, base + 0x500)
    text = name.encode("utf-16-le")[:62]
    tags[0x50C:0x50C + len(text)] = text
    index = bytearray(0x30)
    struct.pack_into("<I", index, 8, base + 0x20)
    struct.pack_into("<I", index, 12, 0xE1740000)
    index[0x1C:0x20] = b"sgat"
    struct.pack_into("<4sIII", index, 0x20, b"rncs", 0xE1740000, base, len(tags))
    header = bytearray(0x800)
    header[0:4] = b"daeh"
    struct.pack_into("<IIII", header, 0x10, len(header), len(index), len(tags), len(tags))
    maps = data / folder
    maps.mkdir(parents=True, exist_ok=True)
    whole = bytes(header) + bytes(index) + bytes(tags)
    (maps / f"{level}.map").write_bytes(whole)
    return len(whole)


def halo3_level(data: Path, level: str, source_size: int = 4096, versions=VERSIONS, image: bool = True,
                set_name: str = "xbox360"):
    """a compiled Halo 3 level's folder: its manifest and its tag image's head"""
    folder = data / "vitamaps" / "halo3" / level
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "manifest.txt").write_text(
        f"# a made-up level\nformat 4\ntitle halo3\nlevel {level}\nsource_map {level}.map\nsource_size {source_size}\n"
        f"source_check 00000000\nset {set_name}\n")
    if image:
        head = bytearray(256)
        struct.pack_into("<II", head, 0, 0x6C766C33, 4)
        struct.pack_into("<I", head, 168, 4)
        for module in range(4):
            struct.pack_into("<II", head, 172 + module * 16, module, versions[module])
        (folder / f"{level}.h3level").write_bytes(bytes(head))


def halo2_level(data: Path, level: str, source_size: int, versions=VERSIONS):
    folder = data / "vitamaps" / "halo2" / level
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "manifest.txt").write_text(
        f"# a made-up level\nformat {versions[5]}\ntitle halo2\nlevel {level}\nsource_map {level}.map\n"
        f"source_size {source_size}\nsource_check 00000000\nset xbox\nmake_version {versions[4]}\n")


class Card:
    """a case's memory card: the app's data folder, with Halo CE's maps"""

    def __init__(self, program: Path, work: Path, shots: Path, name: str, halo: bool = True):
        self.program = program
        self.shots = shots
        self.name = name
        self.folder = work / name
        self.data = self.folder / "warthog-vita"
        (self.data / "maps").mkdir(parents=True)
        if halo:
            (self.data / "maps" / "ui.map").write_bytes(vita_test_xiso.fake_map("ui"))

    def tree(self):
        return sorted((str(path.relative_to(self.folder)), path.stat().st_size if path.is_file() else -1)
                      for path in self.folder.rglob("*") if "shots" not in path.relative_to(self.folder).parts)

    def games(self, script: str, versions=VERSIONS, wifi: str = None, timeout: int = 0, pick: int = None,
              first: int = None):
        shots = self.folder / "shots"
        shots.mkdir(exist_ok=True)
        command = [str(self.program), "games", str(self.data), str(shots), script, "--halo-maps", str(self.data / "maps")]
        if versions:
            command += ["--versions", ",".join(str(version) for version in versions)]
        if wifi:
            command += ["--wifi", wifi]
        if timeout:
            command += ["--timeout", str(timeout)]
        if pick is not None:
            command += ["--pick", str(pick)]
        if first is not None:
            command += ["--first", str(first)]
        before = self.tree()
        result = subprocess.run(command, capture_output=True, text=True, timeout=120)
        check(result.returncode == 0, f"{self.name}: the screen ran")
        check(self.tree() == before, f"{self.name}: nothing written to the card")
        self.log = result.stderr
        (self.folder / "log.txt").write_text(result.stderr)
        for picture in shots.glob("*.png"):
            (self.shots / f"linux-first-{self.name}-{picture.name}").write_bytes(picture.read_bytes())
        lines = result.stdout.splitlines()
        self.levels = {tuple(line.split(" ", 4)[1:3]): line.split(" ", 4)[3:] for line in lines if line.startswith("level")}
        return dict(line.split(" ", 1) for line in lines if " " in line and not line.startswith("level"))


def games_cases(program: Path, work: Path, shots: Path):
    # no Halo 2 or Halo 3 level: the steps for the PC, Wi-Fi connected
    card = Card(program, work, shots, "none-wifi")
    result = card.games("wait:150,shot:games,press:cross", wifi="192.168.1.23")
    check(result.get("halo") == "ready" and not card.levels, "none: Halo CE ready, no levels")
    check("Wi-Fi 192.168.1.23" in card.log, "none: the Wi-Fi address said")
    # ... and not connected; Triangle looks again and finds a level sent meanwhile
    card = Card(program, work, shots, "none-no-wifi")
    result = card.games("wait:150,shot:games,press:triangle,wait:100,press:circle")
    check("Wi-Fi not connected" in card.log and "looking again" in card.log, "none, no Wi-Fi: said, looked again")

    # levels ready: their names from the player's files
    card = Card(program, work, shots, "ready")
    halo3_map(card.data, "guardian", "Guardian")
    halo3_level(card.data, "guardian")
    halo3_map(card.data, "chill", "Narrows", folder="maps_halo3_mcc")
    halo3_level(card.data, "chill", set_name="mcc")
    halo2_level(card.data, "lockout", halo2_map(card.data, "lockout", "Lockout"))
    halo2_level(card.data, "03a_oldmombasa", halo2_map(card.data, "03a_oldmombasa", ""))
    # (its tags alone another version's: the Vita makes them itself, so it is ready)
    halo3_map(card.data, "riverworld", "Valhalla")
    halo3_level(card.data, "riverworld", versions=VERSIONS[:3] + (VERSIONS[3] + 1,) + VERSIONS[4:])
    # (a folder that is no level, and a level's set-aside copy: not listed)
    (card.data / "vitamaps" / "halo3" / "guardian.old").mkdir()
    (card.data / "vitamaps" / "halo3" / "notes").mkdir()
    result = card.games("wait:150,shot:games,press:cross", wifi="10.0.0.7")
    check(card.levels == {("halo2", "03a_oldmombasa"): ["ready", "03a_oldmombasa"], ("halo2", "lockout"): ["ready", "Lockout"],
                          ("halo3", "chill"): ["ready", "Narrows"], ("halo3", "guardian"): ["ready", "Guardian"],
                          ("halo3", "riverworld"): ["ready", "Valhalla"]},
          "ready: five levels, by their own names, Halo 2's first")

    # levels made by another version, and one whose map is gone or another copy
    card = Card(program, work, shots, "stale")
    halo3_map(card.data, "guardian", "Guardian")
    halo3_level(card.data, "guardian", versions=(VERSIONS[0] + 1,) + VERSIONS[1:])
    halo3_map(card.data, "chill", "Narrows")
    halo3_level(card.data, "chill", image=False)
    halo3_map(card.data, "riverworld", "Valhalla")
    halo3_level(card.data, "riverworld")
    halo2_level(card.data, "lockout", halo2_map(card.data, "lockout", "Lockout"), versions=VERSIONS[:4] + (VERSIONS[4] - 1, VERSIONS[5]))
    result = card.games("wait:150,shot:games,press:cross")
    check(card.levels == {("halo2", "lockout"): ["send-again", "Lockout"], ("halo3", "chill"): ["send-again", "Narrows"],
                          ("halo3", "guardian"): ["send-again", "Guardian"], ("halo3", "riverworld"): ["ready", "Valhalla"]},
          "stale: another version's BSP, a folder with no tag image and another make version are sent again")
    card = Card(program, work, shots, "no-map")
    halo3_level(card.data, "guardian")
    halo3_map(card.data, "chill", "Narrows", size=5000)
    halo3_level(card.data, "chill")
    halo2_level(card.data, "lockout", 123456)
    halo3_map(card.data, "riverworld", "Valhalla")
    halo3_level(card.data, "riverworld")
    result = card.games("wait:150,shot:games,press:cross", wifi="192.168.1.23")
    check(card.levels == {("halo2", "lockout"): ["no-map", "lockout"], ("halo3", "chill"): ["no-map", "Narrows"],
                          ("halo3", "guardian"): ["no-map", "guardian"], ("halo3", "riverworld"): ["ready", "Valhalla"]},
          "no map: a level without its map, or with another copy of it, is said so")

    # a long list, scrolled
    card = Card(program, work, shots, "many")
    for number in range(9):
        halo3_map(card.data, f"level{number}", f"Level {number}")
        halo3_level(card.data, f"level{number}")
    result = card.games("wait:150,shot:top,press:down,press:down,press:down,press:down,press:down,wait:100,shot:bottom,"
                        "press:up,wait:100,press:cross")
    check(len(card.levels) == 9 and result.get("steps") == "12 of 12", "many: nine levels, the list scrolled")

    # a build without the Halo 2 and Halo 3 modes; Halo CE's maps gone (from Settings)
    card = Card(program, work, shots, "no-modes")
    halo3_map(card.data, "guardian", "Guardian")
    halo3_level(card.data, "guardian")
    result = card.games("wait:150,shot:games,press:cross", versions=None)
    check("a build without their modes" in card.log, "no modes: said for both games")
    card = Card(program, work, shots, "no-halo", halo=False)
    result = card.games("wait:150,shot:games,press:cross")
    check(result.get("halo") == "missing", "no Halo CE maps: said")

    # nobody at the buttons: the screen goes on by itself
    card = Card(program, work, shots, "nobody")
    result = card.games("wait:1200", timeout=500)
    check("nobody at the buttons" in card.log, "nobody: the screen goes on after its time")

    # Japan's buttons: circle confirms
    card = Card(program, work, shots, "circle")
    os.environ["SETUP_TEST_CIRCLE_CONFIRMS"] = "1"
    result = card.games("wait:150,shot:games,press:circle")
    del os.environ["SETUP_TEST_CIRCLE_CONFIRMS"]
    check(result.get("steps") == "3 of 3", "circle confirms: the screen left with circle")


def pick_cases(program: Path, work: Path, shots: Path):
    """CHOOSE A GAME: the three games, which can be started, why the others cannot"""
    ALL, HALO2_TEST, HALO3_TEST = 7, 3, 5

    def ready_card(name):
        card = Card(program, work, shots, name)
        halo3_map(card.data, "guardian", "Guardian")
        halo3_level(card.data, "guardian")
        halo2_level(card.data, "lockout", halo2_map(card.data, "lockout", "Lockout"))
        return card

    # every game ready: the bar starts on Halo: Combat Evolved; down twice, Halo 3 chosen
    card = ready_card("pick-all")
    result = card.games("wait:150,shot:halo,press:down,wait:100,shot:halo2,press:down,wait:100,shot:halo3,press:cross", pick=ALL)
    check(result.get("startable") == "1 1 1" and result.get("picked") == "2", "pick: all three can be started, Halo 3 chosen")
    check("Halo 3: 1 level ready (can be started)" in card.log, "pick: Halo 3's line says its level is ready")
    # the game played last is where the bar starts
    card = ready_card("pick-last")
    result = card.games("wait:150,shot:first,press:cross", pick=ALL, first=1)
    check(result.get("picked") == "1", "pick: the bar starts on the game played last")
    # Triangle opens YOUR GAMES and comes back
    card = ready_card("pick-your-games")
    result = card.games("wait:150,press:triangle,wait:150,shot:your-games,press:cross,wait:150,shot:back,press:cross", pick=ALL)
    check(result.get("picked") == "0" and result.get("steps") == "8 of 8", "pick: Your Games opened and closed, Halo chosen")

    # no Halo 2 or Halo 3 level: both dimmed with what to do, and cross on them does nothing
    card = Card(program, work, shots, "pick-none")
    result = card.games("wait:150,press:down,wait:100,shot:halo2,press:cross,wait:100,press:down,wait:100,shot:halo3,"
                        "press:cross,wait:100,press:up,press:up,wait:100,press:cross", pick=ALL)
    check(result.get("startable") == "1 0 0" and result.get("picked") == "0", "pick, no levels: only Halo can be started")
    check("Halo 2: No levels on this Vita yet (cannot be started)" in card.log, "pick, no levels: said of Halo 2")

    # levels to send again and without their map: not ready, said with the counts
    card = Card(program, work, shots, "pick-stale")
    halo3_map(card.data, "guardian", "Guardian")
    halo3_level(card.data, "guardian", versions=(VERSIONS[0] + 1,) + VERSIONS[1:])
    halo3_level(card.data, "chill")
    halo2_level(card.data, "lockout", halo2_map(card.data, "lockout", "Lockout"))
    result = card.games("wait:150,press:down,press:down,wait:100,shot:halo3,press:cross,wait:100,press:up,wait:100,press:cross",
                        pick=ALL)
    check(result.get("startable") == "1 1 0" and result.get("picked") == "1", "pick, stale: Halo 3 cannot be started, Halo 2 can")
    check("Halo 3: 1 to send again, 1 without the original map (cannot be started)" in card.log,
          "pick, stale: Halo 3's line counts what is wrong")

    # a test version that holds one of the two games: the other says so
    card = ready_card("pick-halo3-test")
    result = card.games("wait:150,press:down,wait:100,shot:halo2,press:cross,wait:100,press:down,wait:100,press:cross",
                        pick=HALO3_TEST)
    check(result.get("startable") == "1 0 1" and result.get("picked") == "2", "pick, Halo 3's test version: Halo 2 not in it")
    card = ready_card("pick-halo2-test")
    result = card.games("wait:150,press:down,press:down,wait:100,shot:halo3,press:up,wait:100,press:cross", pick=HALO2_TEST)
    check(result.get("startable") == "1 1 0" and result.get("picked") == "1", "pick, Halo 2's test version: Halo 3 not in it")
    # a build without the two modes and no program for them
    card = ready_card("pick-halo-only")
    result = card.games("wait:150,press:down,wait:100,shot:halo2,press:up,wait:100,press:cross", pick=1, versions=None)
    check(result.get("startable") == "1 0 0", "pick, Halo's program alone: the others not in the app")

    # Halo CE's maps gone: said, the others still chosen
    card = Card(program, work, shots, "pick-no-halo", halo=False)
    halo3_map(card.data, "guardian", "Guardian")
    halo3_level(card.data, "guardian")
    result = card.games("wait:150,shot:halo3-first,press:up,press:up,wait:100,shot:halo,press:cross,wait:100,press:down,"
                        "press:down,wait:100,press:cross", pick=ALL)
    check(result.get("startable") == "0 0 1" and result.get("picked") == "2", "pick, no Halo CE maps: Halo 3 chosen")

    # Japan's buttons: circle confirms
    card = ready_card("pick-circle")
    os.environ["SETUP_TEST_CIRCLE_CONFIRMS"] = "1"
    result = card.games("wait:150,press:cross,wait:100,shot:still,press:circle", pick=ALL)
    del os.environ["SETUP_TEST_CIRCLE_CONFIRMS"]
    check(result.get("picked") == "0" and result.get("steps") == "5 of 5", "pick, circle confirms: cross does nothing")


def saves_cases(program: Path, work: Path, shots: Path):
    import test_vita_saves as saves

    def run(name, card, script, *options, sources=None):
        folder = work / name
        pictures = folder / "shots"
        pictures.mkdir(parents=True, exist_ok=True)
        data = card / "warthog-vita"
        sources = sources or [(card / "project-ark", "Project Ark"), (card / "haloce-vita", "Halo CE Vita")]
        command = [str(program), "saves", str(data), str(pictures), script, *[str(option) for option in options]]
        command += [f"{source}={app}" for source, app in sources]
        result = subprocess.run(command, capture_output=True, text=True, timeout=120)
        check(result.returncode == 0, f"{name}: the screens ran")
        (folder / "log.txt").write_text(result.stderr)
        for picture in pictures.glob("*.png"):
            (shots / f"linux-first-{name}-{picture.name}").write_bytes(picture.read_bytes())
        values = dict(line.split(" ", 1) for line in result.stdout.splitlines() if " " in line)
        values["log"] = result.stderr
        return values

    # found: two apps' profiles, one name Warthog has, one damaged; copied
    card = work / "saves-found" / "card"
    card.mkdir(parents=True)
    ark = saves.ark_folder(card)
    saves.write(ark / "settings.txt", saves.settings_text(saves.OLD_SETTINGS))
    saves.add_profile(card / "haloce-vita", "Johnson")
    saves.add_profile(card / "haloce-vita", "Chief")
    bad = saves.add_profile(card / "haloce-vita", "Keyes")
    (bad / "blam.sav").write_bytes(bytes(512))
    saves.add_profile(card / "warthog-vita", "Arbiter")
    before = saves.tree_hash(ark), saves.tree_hash(card / "haloce-vita")
    result = run("saves-found", card, "wait:150,shot:question,press:down,press:down,press:down,press:down,wait:100,"
                 "shot:question-more,press:cross,wait:300,shot:copied,press:cross")
    check(result.get("answered") == "1" and result.get("copied") == "2", "saves found: copied the two ticked, answered")
    check("busy 1" in result["log"] and "busy 0" in result["log"], "saves found: the system held awake for the copy only")
    check((saves.tree_hash(ark), saves.tree_hash(card / "haloce-vita")) == before, "saves found: the old folders untouched")
    check(saves.profile_valid(card / "warthog-vita/saves/u/UDATA" / saves.folder_id("Chief")), "saves found: Chief is whole")

    # a name clash picked: Warthog's own goes to the backup folder
    card = work / "saves-clash" / "card"
    card.mkdir(parents=True)
    saves.add_profile(card / "project-ark", "Chief", levels=bytes([1] * 10))
    saves.add_profile(card / "warthog-vita", "Chief")
    result = run("saves-clash", card, "wait:150,shot:question,press:cross,wait:100,shot:nothing-ticked,press:square,"
                 "wait:100,shot:ticked,press:cross,wait:300,shot:copied,press:cross")
    check(result.get("copied") == "1" and result.get("replaced") == "1", "saves clash: nothing ticked is said; picked, it is copied")
    check(len(list((card / "warthog-vita/saves-replaced").iterdir())) == 1, "saves clash: Warthog's own kept in the backup folder")

    # not now
    card = work / "saves-not-now" / "card"
    card.mkdir(parents=True)
    saves.add_profile(card / "project-ark", "Chief")
    result = run("saves-not-now", card, "wait:150,press:circle,wait:150,shot:not-now,press:cross")
    check(result.get("answered") == "1" and result.get("copied") == "0" and not (card / "warthog-vita").exists(),
          "saves not now: answered, nothing written")
    # nobody at the buttons: asked again at the next start
    result = run("saves-nobody", card, "wait:1200", "--timeout", 500)
    check(result.get("answered") == "0", "saves, nobody there: not answered")

    # nothing found: no screen at a start; said when opened from the settings
    card = work / "saves-none" / "card"
    card.mkdir(parents=True)
    result = run("saves-none", card, "")
    check(result.get("answered") == "0" and result.get("steps") == "0 of 0", "saves none: no screen")
    result = run("saves-none-asked", card, "wait:150,shot:none,press:cross", "--asked")
    check(result.get("steps") == "3 of 3", "saves none, from the settings: said")

    # the card full
    card = work / "saves-full" / "card"
    card.mkdir(parents=True)
    saves.add_profile(card / "project-ark", "Chief")
    result = run("saves-full", card, "wait:150,press:cross,wait:200,shot:full,press:cross", "--free", 1000)
    check(result.get("answered") == "0" and not (card / "warthog-vita").exists(), "saves, card full: said, nothing written")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("work", type=Path)
    parser.add_argument("shots", type=Path)
    arguments = parser.parse_args()
    work = arguments.work.resolve()
    shots = arguments.shots.resolve()
    if work.exists() and any(work.iterdir()):
        sys.exit(f"{work}: not empty (a new folder each run: nothing is deleted)")
    shots.mkdir(parents=True, exist_ok=True)
    program = vita_setup_test.build(work)
    games_cases(program, work, shots)
    pick_cases(program, work, shots)
    saves_cases(program, work, shots)
    print(f"{len(FAILURES)} failed" if FAILURES else "all passed")
    sys.exit(1 if FAILURES else 0)


if __name__ == "__main__":
    main()
