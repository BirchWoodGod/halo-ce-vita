#!/usr/bin/env python3
"""The older apps' saves copied into Warthog's (port/vita/setup/save_import.c
and save_settings.c), run on a PC: the test program (port/vita/tests/
save_import_test.c) built for 64 and 32 bits, over data folders made here as
Halo CE Vita, Project Ark and Warthog write them.

    python3 -m pytest tools/test_vita_saves.py --basetemp WORK

No real save is used: a profile is its 48 bytes signed by the game's rule,
made here.
"""

import hashlib
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SETUP = ROOT / "port" / "vita" / "setup"
SOURCES = [SETUP / "save_import.c", SETUP / "save_settings.c", ROOT / "port" / "vita" / "tests" / "save_import_test.c"]
PORT_CONFIG = ROOT / "port" / "vita" / "overrides" / "port" / "linux" / "src" / "port_config.c"
KEY = b"halo-linux content signature\0"
OK, NO_SPACE, READ_FAILED, WRITE_FAILED, CHECK_FAILED = range(5)


def build(work: Path, bits: int):
    binary = work / f"save_import_test_{bits}"
    command = [shutil.which("cc") or shutil.which("gcc") or "clang", f"-m{bits}", "-std=gnu11", "-O1", "-g", "-Wall",
               "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-format-truncation", f"-I{SETUP}",
               *[str(source) for source in SOURCES], "-o", str(binary)]
    done = subprocess.run(command, capture_output=True, text=True)
    if done.returncode:
        if bits == 32 and "-Werror" not in done.stderr and ("cannot find" in done.stderr or "bits/" in done.stderr):
            return None
        raise AssertionError(done.stderr[-3000:])
    return binary


@pytest.fixture(scope="session")
def programs(tmp_path_factory):
    work = tmp_path_factory.mktemp("build")
    built = {bits: build(work, bits) for bits in (64, 32)}
    assert built[64]
    return built


@pytest.fixture(params=[64, 32])
def program(request, programs):
    if not programs[request.param]:
        pytest.skip("no 32-bit compiler here")
    return programs[request.param]


# ---------- the folders the apps write

def folder_id(name: str) -> str:
    value = 1469598103934665603
    data = name.encode("utf-16-le")
    for index in range(0, len(data), 2):
        value ^= data[index] | data[index + 1] << 8
        value = value * 1099511628211 & 0xFFFFFFFFFFFFFFFF
    return "%012X" % (value & 0xFFFFFFFFFFFF)


def signed(data: bytes) -> bytes:
    return (data + hashlib.sha1(KEY + data).digest()).ljust(512, b"\0")


def profile_bytes(name: str, levels: bytes = bytes(10), old_style: bool = False) -> bytes:
    data = name.encode("utf-16-le").ljust(24, b"\0") + struct.pack("<hH", -1, 0) + levels + struct.pack("<h", 0)
    data += bytes([0, 0, 3, 0, 0, 0, 0, 0])
    assert len(data) == 48
    if old_style:
        crc = 0xFFFFFFFF
        for byte in data:
            crc ^= byte
            for _ in range(8):
                crc = crc >> 1 ^ (0xEDB88320 if crc & 1 else 0)
        return (data + struct.pack("<I", crc)).ljust(512, b"\0")
    return signed(data)


def profile_valid(folder: Path) -> bool:
    data = (folder / "blam.sav").read_bytes()
    name = (folder / "SaveMeta.xbx").read_bytes().decode("utf-16-le")
    return (len(data) == 512 and hashlib.sha1(KEY + data[:48]).digest() == data[48:68] and folder.name == folder_id(name)
            and data[:24].decode("utf-16-le").rstrip("\0") == name)


def add_profile(data: Path, name: str, levels: bytes = bytes(10), extra=(), **how) -> Path:
    folder = data / "saves" / "u" / "UDATA" / folder_id(name)
    folder.mkdir(parents=True)
    (folder / "SaveMeta.xbx").write_bytes(name.encode("utf-16-le"))
    (folder / "blam.sav").write_bytes(profile_bytes(name, levels, **how))
    for file_name, content in extra:
        (folder / file_name).write_bytes(content)
    return folder


def add_variant(data: Path, name: str) -> Path:
    folder = data / "saves" / "u" / "UDATA" / folder_id(name)
    folder.mkdir(parents=True)
    (folder / "SaveMeta.xbx").write_bytes(name.encode("utf-16-le"))
    (folder / "blam.lst").write_bytes(signed(name.encode("utf-16-le").ljust(104, b"\x05")))
    return folder


def forge_layout(version: int, flags: int = 0) -> bytes:
    return struct.pack("<4sHHI32s", b"HFRG", version, 64, flags, b"bloodgulch") + bytes(20) + b"records"


def write(path: Path, content: bytes):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(content)


# what an old app's folder holds that must never come across
NEVER = [
    "saves/u/UDATA/{id}/savegame.bin", "saves/u/UDATA/{id}/savegame.chk", "saves/u/UDATA/{id}/savegame_h2.bin",
    "saves/u/UDATA/{id}/savegame_h2.chk", "saves/u/UDATA/{id}/savegame_custom.bin", "saves/u/UDATA/{id}/delta_account.txt",
    "saves/u/UDATA/{id}/blam.sav.bak", "saves/u/UDATA/{id}/blam.sav.tmp", "saves/u/UDATA/{id}/notes.txt",
    "saves/game_list_player.key", "saves/delta_device.key", "saves/delta_device.cert", "saves/delta_device.out",
    "saves/game_list_profile.txt", "saves/delta_revoked.bin", "saves/delta_legacy.signed", "saves/direct_ip.txt",
    "saves/private/invites_declined.txt", "saves/z/savegame.bin", "saves/z/cache000.map", "saves/z/last_language.dat",
    "saves/z/saved/hdmu.map", "saves/z/saved/player_profiles/default_profile/00.sav", "saves/gametypes/delta_device.toml",
    "friends/identity.dat", "friends/friends.dat", "friends/marks.dat", "chief.hfb", "host_invite.txt", "join_link.txt",
    "maps/bloodgulch.map", "data/config.toml", "halo.log", "forge/bloodgulch/savegame.hmv", "forge/readme.txt",
]


def ark_folder(card: Path) -> Path:
    """a Project Ark data folder: two profiles, a game type, Forge layouts, and everything that stays behind"""
    ark = card / "project-ark"
    chief = add_profile(ark, "Chief", levels=bytes([1, 3, 15, 0, 0, 0, 0, 0, 0, 0]),
                        extra=[("campaign_h2.txt", b"completed 7\ndifficulty 1\nlast 3\n")])
    add_profile(ark, "Arbiter")
    add_variant(ark, "Rockets Only")
    for name in NEVER:
        write(ark / name.format(id=chief.name), b"never copied: " + name.encode())
    write(ark / "saves" / "t" / "player_models.txt", f"{chief.name} bloodgulch 10 0000abcd\n".encode())
    write(ark / "saves" / "z" / "lastprof.txt", f"u:\\UDATA\\{chief.name}\\".encode().ljust(256, b"\0"))
    write(ark / "saves" / "z" / "lastmpvr.txt", f"u:\\UDATA\\{folder_id('Rockets Only')}\\".encode().ljust(256, b"\0"))
    write(ark / "saves" / "z" / "lastmpmp.txt", b"levels\\test\\bloodgulch\\bloodgulch".ljust(256, b"\0"))
    write(ark / "saves" / "z" / "last_solo.txt", b"levels\\a30\\a30\0")
    write(ark / "forge" / "bloodgulch" / "base.hmv", forge_layout(7))
    write(ark / "forge" / "bloodgulch" / "canvas.hmv", forge_layout(11, 4))
    write(ark / "forge" / "bloodgulch" / "ctf-arena.hmv", forge_layout(9, 2))
    write(ark / "forge" / "bloodgulch" / "mode.hmv", forge_layout(11, 2))
    write(ark / "forge" / "wizard" / "newer.hmv", forge_layout(17))
    return ark


ARK_COPIED = {
    "saves/t/player_models.txt", "saves/z/lastprof.txt", "saves/z/lastmpvr.txt", "saves/z/lastmpmp.txt",
    "saves/z/last_solo.txt", "saves/forge/bloodgulch/base.hmv", "saves/forge/bloodgulch/canvas.hmv",
} | {f"saves/u/UDATA/{folder_id(name)}/{file}" for name, files in (
    ("Chief", ("SaveMeta.xbx", "blam.sav", "campaign_h2.txt")), ("Arbiter", ("SaveMeta.xbx", "blam.sav")),
    ("Rockets Only", ("SaveMeta.xbx", "blam.lst"))) for file in files}


def files_of(folder: Path) -> set:
    return {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()}


def tree_hash(folder: Path) -> str:
    """every file and folder of an old app's folder: names, bytes, times, modes"""
    digest = hashlib.sha256()
    for path in sorted(folder.rglob("*")):
        status = path.stat()
        digest.update(f"{path.relative_to(folder)} {status.st_mode} {status.st_mtime_ns}".encode())
        if path.is_file():
            digest.update(path.read_bytes())
    return digest.hexdigest()


class Run:
    def __init__(self, program, command, data, sources, *options, check=True):
        arguments = [str(program), command, str(data), *[str(option) for option in options]]
        arguments += [f"{folder}={app}" for folder, app in sources]
        done = subprocess.run(arguments, capture_output=True, text=True, timeout=60)
        self.status = done.returncode
        self.log = done.stderr
        self.values = {}
        self.profiles = []
        for line in done.stdout.splitlines():
            key, _, rest = line.partition(" ")
            if key == "profile":
                fields, _, name = rest.partition(" name=")
                profile = dict(field.split("=", 1) for field in fields.split(" ")[1:])
                profile["name"] = name
                self.profiles.append(profile)
            else:
                self.values[key] = rest
        if check:
            assert self.status == 0, done.stdout + done.stderr

    def number(self, key):
        return int(self.values[key])


def sources_of(card: Path):
    return [(card / "project-ark", "Ark"), (card / "haloce-vita", "HaloCE")]


# ---------- found, none, what is copied and what never is

def test_nothing_found(program, tmp_path):
    data = tmp_path / "warthog-vita"
    run = Run(program, "scan", data, sources_of(tmp_path))
    assert run.number("found") == 0 and not data.exists()
    # (an old app's folder with maps but no saves is nothing either)
    write(tmp_path / "haloce-vita" / "maps" / "ui.map", b"a map")
    assert Run(program, "scan", data, sources_of(tmp_path)).number("found") == 0


def test_found_and_copied(program, tmp_path):
    ark = ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    before = tree_hash(ark)
    scan = Run(program, "scan", data, sources_of(tmp_path))
    assert [(profile["name"], profile["app"], profile["valid"], profile["ticked"]) for profile in scan.profiles] == [
        ("Arbiter", "Ark", "1", "1"), ("Chief", "Ark", "1", "1")]
    assert not data.exists() and tree_hash(ark) == before
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert run.number("result") == OK and run.number("copied") == 2 and run.number("replaced") == 0
    # only the list's files, each the old one's bytes; the old folder as it was
    assert files_of(data) == ARK_COPIED
    assert tree_hash(ark) == before
    for name in ARK_COPIED:
        source = name.replace("saves/forge/", "forge/") if name.startswith("saves/forge/") else name
        assert (data / name).read_bytes() == (ark / source).read_bytes(), name
    for name in ("Chief", "Arbiter"):
        assert profile_valid(data / "saves" / "u" / "UDATA" / folder_id(name))
    # Halo CE's finished levels are in the profile
    assert (data / "saves/u/UDATA" / folder_id("Chief") / "blam.sav").read_bytes()[28:31] == bytes([1, 3, 15])
    # Project Ark's game-mode layouts and a newer version's are said, not copied
    assert run.number("forge_left") == 3
    assert not (data / "saves" / "import.tmp").exists()
    # a second time: every profile is Warthog's now, nothing ticked, nothing changes
    after = tree_hash(data)
    again = Run(program, "copy", data, sources_of(tmp_path))
    assert again.number("copied") == 0 and all(profile["clash"] == "1" and profile["ticked"] == "0" for profile in again.profiles)
    assert tree_hash(data) == after and tree_hash(ark) == before


def test_old_folder_read_only(program, tmp_path):
    """the copy works from a folder it cannot write to at all"""
    ark = ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    before = tree_hash(ark)
    for path in sorted(ark.rglob("*"), reverse=True):
        path.chmod(0o555 if path.is_dir() else 0o444)
    ark.chmod(0o555)
    locked = tree_hash(ark)
    try:
        run = Run(program, "copy", data, sources_of(tmp_path))
        assert run.number("copied") == 2 and files_of(data) == ARK_COPIED and tree_hash(ark) == locked
    finally:
        ark.chmod(0o755)
        for path in ark.rglob("*"):
            path.chmod(0o755 if path.is_dir() else 0o644)
    assert tree_hash(ark) == before


def test_halo_ce_vita_and_old_checksum(program, tmp_path):
    old = tmp_path / "haloce-vita"
    add_profile(old, "Johnson", levels=bytes([2] * 10), extra=[("savegame.bin", bytes(4096)), ("savegame.chk", b"chk")])
    add_profile(old, "Keyes", old_style=True)
    write(old / "forge" / "bloodgulch" / "mine.hmv", forge_layout(7))
    write(old / "settings.txt", b"HALO_SETTINGS_BUILD=1.1.2\nHALO_BRIGHTNESS=5\nHALO_SETTINGS_END=1\n")
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert run.number("copied") == 2 and run.number("forge_left") == 0
    assert files_of(data) == {"saves/forge/bloodgulch/mine.hmv"} | {
        f"saves/u/UDATA/{folder_id(name)}/{file}" for name in ("Johnson", "Keyes") for file in ("SaveMeta.xbx", "blam.sav")}
    assert profile_valid(data / "saves/u/UDATA" / folder_id("Johnson"))


def test_damaged_profile_not_offered(program, tmp_path):
    ark = tmp_path / "project-ark"
    folder = add_profile(ark, "Chief")
    bad = bytearray((folder / "blam.sav").read_bytes())
    bad[30] ^= 1
    (folder / "blam.sav").write_bytes(bytes(bad))
    add_profile(ark, "Arbiter")
    # (a folder whose name file is gone is no profile)
    (add_profile(ark, "Nobody") / "SaveMeta.xbx").unlink()
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path), "--tick", 1)
    assert [(profile["name"], profile["valid"], profile["ticked"]) for profile in run.profiles] == [
        ("Arbiter", "1", "1"), ("Chief", "0", "0")]
    assert run.number("copied") == 1 and not (data / "saves/u/UDATA" / folder_id("Chief")).exists()


# ---------- a name Warthog has already

def test_name_clash_kept_then_picked(program, tmp_path):
    ark = ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    own = add_profile(data, "Chief", levels=bytes([9] * 10), extra=[("titles.txt", b"2 name Chief\n")])
    own_bytes = (own / "blam.sav").read_bytes()
    before = tree_hash(ark)
    run = Run(program, "copy", data, sources_of(tmp_path))
    chief = [profile for profile in run.profiles if profile["name"] == "Chief"][0]
    assert chief["clash"] == "1" and chief["ticked"] == "0" and chief["result"] == "0"
    assert run.number("copied") == 1 and (own / "blam.sav").read_bytes() == own_bytes and (own / "titles.txt").exists()
    # picked: the old app's takes its place, Warthog's own is kept aside whole
    index = run.profiles.index(chief)
    run = Run(program, "copy", data, sources_of(tmp_path), "--tick", index, "--today", "20270102")
    assert run.number("copied") == 1 and run.number("replaced") == 1
    assert (own / "blam.sav").read_bytes() == (ark / "saves/u/UDATA" / own.name / "blam.sav").read_bytes()
    assert not (own / "titles.txt").exists() and (own / "campaign_h2.txt").exists()
    aside = data / "saves-replaced" / f"{own.name}-20270102"
    assert (aside / "blam.sav").read_bytes() == own_bytes and (aside / "titles.txt").read_bytes() == b"2 name Chief\n"
    # ... and once more the same day: a second folder, the first untouched
    (own / "blam.sav").write_bytes(own_bytes)
    run = Run(program, "copy", data, sources_of(tmp_path), "--tick", index, "--today", "20270102")
    assert (data / "saves-replaced" / f"{own.name}-20270102-1" / "blam.sav").read_bytes() == own_bytes
    assert (aside / "blam.sav").read_bytes() == own_bytes and tree_hash(ark) == before


def test_warthog_files_never_replaced(program, tmp_path):
    ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    mine = {"saves/z/lastprof.txt": b"u:\\UDATA\\000000000000\\", "saves/t/player_models.txt": b"mine\n",
            "saves/forge/bloodgulch/base.hmv": forge_layout(12), "saves/game_list_player.key": b"k" * 32}
    for name, content in mine.items():
        write(data / name, content)
    Run(program, "copy", data, sources_of(tmp_path))
    for name, content in mine.items():
        assert (data / name).read_bytes() == content, name
    assert (data / "saves/forge/bloodgulch/canvas.hmv").exists()


def test_same_name_in_two_apps(program, tmp_path):
    add_profile(tmp_path / "project-ark", "Chief", levels=bytes([1] * 10))
    add_profile(tmp_path / "haloce-vita", "Chief", levels=bytes([2] * 10))
    add_profile(tmp_path / "haloce-vita", "Keyes")
    write(tmp_path / "project-ark" / "saves/z/last_solo.txt", b"ark\0")
    write(tmp_path / "haloce-vita" / "saves/z/last_solo.txt", b"halo ce vita\0")
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert [(profile["app"], profile["name"], profile["twin"], profile["ticked"]) for profile in run.profiles] == [
        ("Ark", "Chief", "-1", "1"), ("HaloCE", "Chief", "0", "0"), ("HaloCE", "Keyes", "-1", "1")]
    assert (data / "saves/u/UDATA" / folder_id("Chief") / "blam.sav").read_bytes()[28] == 1
    assert (data / "saves/z/last_solo.txt").read_bytes() == b"ark\0"
    # the other one picked instead: ticking it unticks the first
    data = tmp_path / "warthog-vita-2"
    run = Run(program, "copy", data, sources_of(tmp_path), "--tick", 1)
    assert [profile["ticked"] for profile in run.profiles] == ["0", "1", "1"] and run.number("copied") == 2
    assert (data / "saves/u/UDATA" / folder_id("Chief") / "blam.sav").read_bytes()[28] == 2


def test_last_profile_only_if_it_came(program, tmp_path):
    ark = ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path), "--untick", 1)
    assert run.number("copied") == 1 and not (data / "saves/z/lastprof.txt").exists()
    assert (data / "saves/z/lastmpvr.txt").exists() and ark.exists()


# ---------- cut short at every step

def state_ok(data: Path):
    """whatever is in the saves is whole: every profile folder a checked profile or game type"""
    udata = data / "saves" / "u" / "UDATA"
    for folder in udata.iterdir() if udata.exists() else []:
        if (folder / "blam.lst").exists():
            assert (folder / "SaveMeta.xbx").exists()
        else:
            assert profile_valid(folder), folder


@pytest.mark.parametrize("clash", [False, True])
def test_cut_at_every_step(program, tmp_path, clash):
    ark = ark_folder(tmp_path)
    write(ark / "settings.txt", b"HALO_SETTINGS_BUILD=1.2.0\nHALO_BRIGHTNESS=8\nHALO_SETTINGS_END=1\n")
    before = tree_hash(ark)
    config = b"config_version = 2\n\n[display]\n# brightness = 5\n"
    own_blam = profile_bytes("Chief", levels=bytes([9] * 10))

    def fresh(name):
        data = tmp_path / name / "warthog-vita"
        write(data / "config.toml", config)
        if clash:
            add_profile(data, "Chief", levels=bytes([9] * 10))
        return data

    options = ["--tick", 1] if clash else []
    whole = fresh("whole")
    run = Run(program, "copy", whole, sources_of(tmp_path), *options)
    steps = run.number("points")
    expected = files_of(whole)
    assert steps > 12 and run.number("settings_converted") == 1 and "saves/import.tmp/ready" not in expected
    untouched = files_of(fresh("untouched"))
    outcomes = set()
    for step in range(1, steps + 1):
        data = fresh(f"cut{step}")
        cut = Run(program, "copy", data, sources_of(tmp_path), *options, "--cut", step, check=False)
        assert cut.status == 3, (step, cut.log)
        # as the power cut left it: no half profile among the saves, Warthog's own profile still somewhere
        state_ok(data)
        if clash:
            places = [data / "saves/u/UDATA" / folder_id("Chief")] + list((data / "saves-replaced").glob("*"))
            assert any((place / "blam.sav").exists() and (place / "blam.sav").read_bytes() == own_blam for place in places), step
        # the next start: finished or cleared, nothing between
        recovered = Run(program, "recover", data, [])
        assert recovered.number("recovered") == 1 or step == 1
        state_ok(data)
        left = files_of(data)
        assert not any(name.startswith("saves/import.tmp") for name in left), step
        assert left in (expected, untouched), (step, sorted(left ^ expected))
        outcomes.add(left == expected)
        assert (data / "config.toml").read_bytes() in (config, (whole / "config.toml").read_bytes())
        # and the copy asked for again ends as the whole one
        if left == untouched:
            Run(program, "copy", data, sources_of(tmp_path), *options)
            assert files_of(data) == expected
        for name in expected:
            assert (data / name).read_bytes() == (whole / name).read_bytes(), (step, name)
        assert tree_hash(ark) == before
    assert outcomes == {True, False}


def test_cut_during_recovery(program, tmp_path):
    ark_folder(tmp_path)
    whole = tmp_path / "whole" / "warthog-vita"
    whole.parent.mkdir()
    steps = Run(program, "copy", whole, sources_of(tmp_path)).number("points")
    # the copy cut once everything is checked, at its first profile's last step
    placing = None
    for step in range(1, steps + 1):
        (tmp_path / f"find{step}").mkdir()
        cut = Run(program, "copy", tmp_path / f"find{step}" / "warthog-vita", sources_of(tmp_path), "--cut", step, check=False)
        if cut.values["cut"].endswith(" place"):
            placing = step
            break
    assert placing
    # then the recovery itself cut at each of its steps, and done again
    finished = 0
    for step in range(1, 40):
        data = tmp_path / f"r{step}" / "warthog-vita"
        data.parent.mkdir()
        Run(program, "copy", data, sources_of(tmp_path), "--cut", placing, check=False)
        cut = Run(program, "recover", data, [], "--cut", step, check=False)
        state_ok(data)
        if cut.status == 0:
            finished = step
            break
        assert Run(program, "recover", data, []).number("recovered") == 1
        state_ok(data)
        assert files_of(data) == files_of(whole)
    assert finished > 5


# ---------- failures leave nothing

def test_no_space(program, tmp_path):
    ark = ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    add_profile(data, "Own")
    before = (tree_hash(ark), tree_hash(data))
    run = Run(program, "copy", data, sources_of(tmp_path), "--free", 100000, check=False)
    assert run.number("result") == NO_SPACE and (tree_hash(ark), tree_hash(data)) == before
    assert Run(program, "copy", data, sources_of(tmp_path), "--free", 100000000).number("copied") == 2


def test_cannot_write(program, tmp_path):
    ark_folder(tmp_path)
    data = tmp_path / "warthog-vita"
    add_profile(data, "Own")
    # (a file where the staging folder would go)
    write(data / "saves" / "import.tmp", b"in the way")
    run = Run(program, "copy", data, sources_of(tmp_path), check=False)
    assert run.number("result") == WRITE_FAILED and run.number("copied") == 0
    assert files_of(data) == {"saves/import.tmp"} | {f"saves/u/UDATA/{folder_id('Own')}/{name}" for name in ("SaveMeta.xbx", "blam.sav")}


# ---------- the old settings

OLD_SETTINGS = {
    "HALO_SETTINGS_BUILD": "1.2.0", "HALO_PROFILE": "balanced", "HALO_RENDER_SCALE": "0.75", "HALO_BRIGHTNESS": "7",
    "HALO_FIELD_OF_VIEW": "90", "HALO_VOLUME": "0.8", "HALO_MUSIC_VOLUME": "1.0", "HALO_EFFECTS_VOLUME": "0.5",
    "HALO_TOUCH_REAR_GUARD": "strong", "HALO_TOUCH_TOP_LEFT": "black", "HALO_TOUCH_TOP_RIGHT": "off",
    "HALO_TOUCH_LEFT_EDGE": "off", "HALO_TOUCH_RIGHT_EDGE": "off", "HALO_TOUCH_REAR_LEFT": "lt",
    "HALO_TOUCH_REAR_RIGHT": "off", "HALO_GYRO": "zoomed", "HALO_GYRO_SENS": "200", "HALO_GYRO_INVERT_Y": "1",
    "HALO_GYRO_BUTTON": "r", "HALO_GYRO_TURN": "roll", "HALO_GYRO_ASSIST": "0", "HALO_CHAT": "0", "HALO_CHAT_FILTER": "0", "HALO_NET_HOST_PUBLIC": "false", "HALO_NET_COOP_PUBLIC": "true",
    "HALO_NET_BLOCK_MOUSE_AIM_ASSIST": "true", "HALO_XBOX_A": "cross", "HALO_XBOX_B": "r", "HALO_XBOX_X": "square",
    "HALO_CROUCH_TOGGLE": "0", "HALO_NET_LOBBY_NAME": "my game", "HALO_SETTINGS_END": "1",
}
CONVERTED = {
    "display.brightness": "7", "display.field_of_view": "90.00", "audio.volume": "0.80", "audio.effects_volume": "0.50",
    "input.rear_touch_guard": '"strong"', "input.touch_top_left": '"black"', "input.touch_rear_left": '"lt"',
    "input.gyro_aim": '"zoom"', "input.gyro_sensitivity_horizontal": "2.00", "input.gyro_invert_vertical": "true",
    "input.gyro_button": '"r"', "input.gyro_horizontal_axis": '"roll"', "input.gyro_aim_assist": "false",
    "chat.enabled": "false", "chat.filter": '"show"', "network.host_public": "false", "network.coop_public": "true",
    "network.block_mouse_aim_assist": "true", "vita_buttons_halo.melee": '"r"', "input.crouch_toggle": "false",
}
WARTHOG_CONFIG = """# Chupathingy settings
config_version = 2

[display]
# The field of view.
# field_of_view = 70.0
# brightness of the 3D picture, 0 to 10
# brightness = 5

[audio]
# volume = 1.0
music_volume = 0.3
# effects_volume = 1.0

[input]
touch_controls = "on"
# rear_touch_guard = "normal"
# touch_top_left = "off"
touch_rear_left = "rt"
# gyro_aim = "false"
# gyro_sensitivity_horizontal = 1.0
# gyro_invert_vertical = false

[chat]
# enabled = true
# filter = "mask"

[game]
# language = ""
"""


def settings_text(values: dict) -> bytes:
    return "".join(f"{name}={value}\n" for name, value in values.items()).encode()


def live_settings(text: str) -> dict:
    found, section = {}, ""
    for line in text.splitlines():
        if line.startswith("["):
            section = line[1:line.index("]")]
        elif line and not line.startswith("#") and "=" in line and section:
            key, _, value = line.partition("=")
            found[f"{section}.{key.strip()}"] = value.strip()
    return found


def test_settings_table_names_warthog_settings():
    """every setting the conversion writes is one Warthog's settings declare"""
    declared = PORT_CONFIG.read_text()
    source = (SETUP / "save_settings.c").read_text()
    table = source[source.index("} settings[] ="):source.index("/* rows that are no setting")]
    rows = [line.split('"') for line in table.splitlines() if line.strip().startswith(('{ "HALO_', '{ "XV_'))]
    assert len(rows) == 45
    for row in rows:
        assert f'"{row[5]}.{row[7]}"' in declared, f"{row[5]}.{row[7]}"


def test_settings_converted(program, tmp_path):
    ark = tmp_path / "project-ark"
    add_profile(ark, "Chief")
    write(ark / "settings.txt", settings_text(OLD_SETTINGS))
    data = tmp_path / "warthog-vita"
    write(data / "config.toml", WARTHOG_CONFIG.encode())
    run = Run(program, "copy", data, sources_of(tmp_path))
    # (two the player set in Warthog already: music_volume is at the old default anyway, touch_rear_left is kept)
    assert run.number("settings_converted") == len(CONVERTED) - 1 and run.number("settings_kept") == 1
    assert run.number("buttons_left") == 0 and run.number("settings_left") == 2
    wanted = dict(CONVERTED, **{"input.touch_rear_left": '"rt"', "audio.music_volume": "0.3", "input.touch_controls": '"on"'})
    text = (data / "config.toml").read_text()
    assert live_settings(text) == wanted
    # nothing else of the file changed: its notes, its version line, the defaults left commented
    assert "# The field of view.\nfield_of_view = 90.00\n# brightness of the 3D picture, 0 to 10\nbrightness = 7\n" in text and "config_version = 2\n" in text
    assert '# language = ""\n' in text and text.count("\n") == WARTHOG_CONFIG.count("\n") + 10
    assert (data / "config.toml.before-import").read_text() == WARTHOG_CONFIG
    assert (ark / "settings.txt").read_bytes() == settings_text(OLD_SETTINGS)


def test_settings_first_start_no_config(program, tmp_path):
    ark = tmp_path / "project-ark"
    add_profile(ark, "Chief")
    write(ark / "settings.txt", settings_text(OLD_SETTINGS))
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert run.number("settings_converted") == len(CONVERTED)
    assert live_settings((data / "config.toml").read_text()) == CONVERTED
    assert not (data / "config.toml.before-import").exists()


def test_settings_defaults_and_bad_values_left(program, tmp_path):
    ark = tmp_path / "project-ark"
    add_profile(ark, "Chief")
    values = {"HALO_SETTINGS_BUILD": "1.1.2", "HALO_BRIGHTNESS": "5", "HALO_FIELD_OF_VIEW": "70", "HALO_CHAT": "1",
              "HALO_GYRO": "tilt", "HALO_GYRO_SENS": "150", "HALO_TOUCH_TOP_LEFT": "sideways", "HALO_VOLUME": "loud",
              "HALO_NET_HOST_PUBLIC": "true", "HALO_XBOX_A": "cross", "HALO_SETTINGS_END": "1"}
    write(ark / "settings.txt", settings_text(values))
    data = tmp_path / "warthog-vita"
    write(data / "config.toml", WARTHOG_CONFIG.encode())
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert run.number("settings_converted") == 0 and run.number("buttons_left") == 0 and run.number("settings_left") == 3
    assert (data / "config.toml").read_text() == WARTHOG_CONFIG and not (data / "config.toml.before-import").exists()


def test_settings_vita_setup_rows(program, tmp_path):
    """VITA SETUP's rows the old panel had: the changed ones come across as the page's settings; the render
    resolution and the fourth core's helpers do not"""
    ark = tmp_path / "project-ark"
    add_profile(ark, "Chief")
    values = {"HALO_SETTINGS_BUILD": "1.1.3", "HALO_RENDER_SCALE": "0.5", "HALO_DYNAMIC_RES_MIN": "0.75",
              "HALO_DISPLAY_WIDTH": "640", "HALO_UPSCALE_FILTER": "1", "HALO_CPU3_AUX": "1", "HALO_FRAMERATE_COUNTER": "1",
              "HALO_DIALOGUE_VOLUME": "0.6", "HALO_AMBIENCE_VOLUME": "1.0", "HALO_MENU_MUSIC": "50", "HALO_SETTINGS_END": "1"}
    write(ark / "settings.txt", settings_text(values))
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert run.number("settings_converted") == 6 and run.number("settings_left") == 2
    assert live_settings((data / "config.toml").read_text()) == {
        "display.dynamic_resolution_minimum": "0.75", "display.aspect": '"4:3"', "display.upscale_filter": '"sharp"',
        "display.fps_counter": '"fps"', "audio.dialogue_volume": "0.60", "audio.menu_music_volume": "0.50"}
    # (the old app's untouched values: none is brought)
    untouched = dict(values, HALO_DYNAMIC_RES_MIN="0.625", HALO_DISPLAY_WIDTH="848", HALO_UPSCALE_FILTER="0",
                     HALO_FRAMERATE_COUNTER="0", HALO_DIALOGUE_VOLUME="1.0", HALO_MENU_MUSIC="30")
    write(ark / "settings.txt", settings_text(untouched))
    other = tmp_path / "warthog-vita-2"
    run = Run(program, "copy", other, sources_of(tmp_path))
    assert run.number("settings_converted") == 0 and not (other / "config.toml").exists()


def test_settings_cut_file_uses_the_one_before(program, tmp_path):
    ark = tmp_path / "project-ark"
    add_profile(ark, "Chief")
    write(ark / "settings.txt", b"HALO_SETTINGS_BUILD=1.2.0\nHALO_BRIGHTNESS=9\nHALO_FIELD_OF")
    write(ark / "settings.txt.bak", b"HALO_SETTINGS_BUILD=1.2.0\nHALO_BRIGHTNESS=3\nHALO_SETTINGS_END=1\n")
    # (Halo CE Vita's is not read once Project Ark's was)
    write(tmp_path / "haloce-vita" / "settings.txt", b"HALO_SETTINGS_BUILD=1.1.2\nHALO_BRIGHTNESS=1\nHALO_CHAT=0\nHALO_SETTINGS_END=1\n")
    add_profile(tmp_path / "haloce-vita", "Keyes")
    data = tmp_path / "warthog-vita"
    run = Run(program, "copy", data, sources_of(tmp_path))
    assert live_settings((data / "config.toml").read_text()) == {"display.brightness": "3"}
