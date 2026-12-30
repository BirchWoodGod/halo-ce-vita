"""Runs the disc image reader (port/common/content/host/xiso.c) on small Xbox disc
images made here (XDVDFS, at each place a disc puts its game partition:
an xiso's 0, the original Xbox's XGD1, the Xbox 360's XGD2 and XGD3), through
port/linux/tests/xiso_tool.c: Halo's import as it was, Halo 2's and Halo 3's
discs told apart and their maps folder copied whole, and damaged images
(cut short, a directory that holds itself, a table that loops, names that
would leave the folder, Windows device names) refused without writing
outside the destination, and the copy's .partial folder: one left from
before cleared, a link there never followed, a failed copy's taken away.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SOURCES = [ROOT / "port" / "common" / "content" / "host" / "xiso.c", SRC / "posix_files.c", ROOT / "port" / "linux" / "tests" / "xiso_tool.c"]

SECTOR = 2048
XGD1, XGD2, XGD3 = 0x18300000, 0x0FD90000, 0x02080000
GAME_NONE, GAME_HALO, GAME_HALO2, GAME_HALO3 = 0, 1, 2, 3


@pytest.fixture(scope="module")
def tool(tmp_path_factory):
    if sys.platform == "win32":
        pytest.skip("built against the POSIX file layer")
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path_factory.mktemp("xiso") / "xiso_tool"
    flags = ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-DHALO_EXTRACTOR_STANDALONE"]
    build = subprocess.run([cc, *flags, "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            *map(str, SOURCES), "-o", str(binary)], capture_output=True, text=True)
    if build.returncode != 0:
        build = subprocess.run([cc, *flags, *map(str, SOURCES), "-o", str(binary)], capture_output=True, text=True)
    assert build.returncode == 0, build.stdout + build.stderr
    return binary


def run(tool, *arguments, timeout=60):
    result = subprocess.run([str(tool), *map(str, arguments)], capture_output=True, text=True, timeout=timeout)
    assert "runtime error" not in result.stderr and "AddressSanitizer" not in result.stderr, result.stderr
    return result.stdout.strip()


# ---------- images

def halo2_header(size=0x800):
    header = bytearray(size)
    struct.pack_into("<II", header, 0, 0x68656164, 8)
    struct.pack_into("<I", header, 0x7FC, 0x666F6F74)
    return bytes(header)


def halo3_header(size=0x3000):
    header = bytearray(size)
    struct.pack_into(">II", header, 0, 0x68656164, 11)
    struct.pack_into(">I", header, 0x2FFC, 0x666F6F74)
    return bytes(header)


class Image:
    """An XDVDFS image of a tree of dicts (folders) and bytes (files), its
    partition at offset. Each entry's place is kept (entries[path]: the
    file offset of its 14-byte header in the image, and its table's) so a
    test can damage it."""

    def __init__(self, tree, offset=0):
        self.offset = offset
        self.data = {}
        self.entries = {}
        # (the tables first, then the files' data, so a cut-short image
        # loses files, as a copy that stopped does)
        self.next_table = 33
        self.next = 33 + 64
        self.root = self.folder(tree, "")
        assert self.next_table <= 33 + 64

    def allocate(self, size, table=False):
        sectors = max(1, (size + SECTOR - 1) // SECTOR)
        if table:
            self.next_table += sectors
            return self.next_table - sectors
        self.next += sectors
        return self.next - sectors

    def folder(self, tree, path):
        names = sorted(tree, key=lambda name: name.upper())
        places = {}
        for name in names:
            value = tree[name]
            child = f"{path}/{name}" if path else name
            if isinstance(value, dict):
                places[name] = self.folder(value, child) + (0x10,)
            else:
                sector = self.allocate(len(value)) if value else 0
                if value:
                    self.data[sector] = value
                places[name] = (sector, len(value), 0x20)
        if not names:
            return (0, 0)

        # (a balanced tree, its root first: the table's first entry)
        order = []

        def place(low, high):
            if low > high:
                return None
            middle = (low + high) // 2
            node = {"name": names[middle]}
            order.append(node)
            node["left"] = place(low, middle - 1)
            node["right"] = place(middle + 1, high)
            return node

        place(0, len(names) - 1)
        at = 0
        for node in order:
            length = (14 + len(node["name"].encode()) + 3) & ~3
            if at // SECTOR != (at + length - 1) // SECTOR:
                at = (at // SECTOR + 1) * SECTOR
            node["at"] = at
            at += length
        table = bytearray(b"\xff" * ((at + SECTOR - 1) // SECTOR * SECTOR))
        sector = self.allocate(len(table), table=True)
        for node in order:
            name = node["name"].encode()
            child_sector, child_size, attributes = places[node["name"]]
            struct.pack_into("<HHIIBB", table, node["at"], node["left"]["at"] // 4 if node["left"] else 0,
                             node["right"]["at"] // 4 if node["right"] else 0, child_sector, child_size, attributes,
                             len(name))
            table[node["at"] + 14:node["at"] + 14 + len(name)] = name
            child = f"{path}/{node['name']}" if path else node["name"]
            self.entries[child] = (self.offset + sector * SECTOR + node["at"], sector)
        self.data[sector] = bytes(table)
        return (sector, at)

    def write(self, path):
        with open(path, "wb") as file:
            descriptor = bytearray(SECTOR)
            descriptor[0:20] = b"MICROSOFT*XBOX*MEDIA"
            struct.pack_into("<II", descriptor, 20, *self.root)
            descriptor[0x7EC:0x800] = b"MICROSOFT*XBOX*MEDIA"
            file.seek(self.offset + 32 * SECTOR)
            file.write(descriptor)
            for sector, data in self.data.items():
                file.seek(self.offset + sector * SECTOR)
                file.write(data)
            file.truncate(self.offset + self.next * SECTOR)
        return path

    def patch(self, path, entry, field, value):
        """sets an entry's field: left, right (16 bits), sector, size (32), length (8)"""
        at = {"left": (0, "<H"), "right": (2, "<H"), "sector": (4, "<I"), "size": (8, "<I"),
              "length": (13, "<B")}[field]
        with open(path, "r+b") as file:
            file.seek(self.entries[entry][0] + at[0])
            file.write(struct.pack(at[1], value))


def halo_tree():
    return {
        "default.xbe": b"x" * 100,
        "maps": {"ui.map": b"u" * 5000, "bloodgulch.map": b"b" * 70000, "loading.tga": b"t" * 300,
                 "levels": {"a10.map": b"a" * 2049}},
        "bink": {"intro.bik": b"i" * 4000, "notes.txt": b"n"},
    }


def halo2_tree():
    return {
        "default.xbe": b"x" * 100,
        "maps": {"shared.map": halo2_header(9000), "mainmenu.map": b"m" * 3000, "lockout.map": b"l" * 4097,
                 "fonts": {"conduit-12": b"f" * 777}},
    }


def halo3_tree():
    return {
        "default.xex": b"x" * 100,
        "maps": {"shared.map": halo3_header(), "mainmenu.map": b"m" * 3000, "guardian.map": b"g" * 5000,
                 "info": {"guardian.mapinfo": b"i" * 30}, "images": {"guardian.jpg": b"j" * 60},
                 "fonts": {"font_package.bin": b"f" * 90}},
    }


def files_of(folder):
    folder = Path(folder)
    return {str(path.relative_to(folder)): path.read_bytes() for path in sorted(folder.rglob("*")) if path.is_file()}


def flatten(tree, prefix=""):
    found = {}
    for name, value in tree.items():
        path = f"{prefix}{name}"
        if isinstance(value, dict):
            found.update(flatten(value, path + "/"))
        else:
            found[path] = value
    return found


# ---------- the games

@pytest.mark.parametrize("offset", [0, XGD1, XGD2, XGD3])
def test_games_told_apart(tool, tmp_path, offset):
    """Each disc's game, wherever its partition is."""
    assert run(tool, "game", Image(halo_tree(), offset).write(tmp_path / "halo.iso")) == str(GAME_HALO)
    assert run(tool, "game", Image(halo2_tree(), offset).write(tmp_path / "halo2.iso")) == str(GAME_HALO2)
    assert run(tool, "game", Image(halo3_tree(), offset).write(tmp_path / "halo3.iso")) == str(GAME_HALO3)


def test_not_these_games(tool, tmp_path):
    """A shared.map of the other game's kind, Halo 3's without one of its
    own levels, or without mainmenu.map, is neither."""
    tree = halo2_tree()
    tree["maps"]["shared.map"] = halo3_header()
    assert run(tool, "game", Image(tree).write(tmp_path / "a.iso")) == str(GAME_NONE)
    tree = halo3_tree()
    del tree["maps"]["guardian.map"]
    assert run(tool, "game", Image(tree).write(tmp_path / "b.iso")) == str(GAME_NONE)
    tree = halo3_tree()
    del tree["maps"]["mainmenu.map"]
    assert run(tool, "game", Image(tree).write(tmp_path / "c.iso")) == str(GAME_NONE)
    (tmp_path / "d.iso").write_bytes(b"\0" * 100000)
    assert run(tool, "game", tmp_path / "d.iso") == str(GAME_NONE)


@pytest.mark.parametrize("tree,offset", [(halo2_tree, 0), (halo3_tree, XGD2), (halo3_tree, XGD3)])
def test_maps_folder_copied_whole(tool, tmp_path, tree, offset):
    """The maps folder and every folder in it, byte for byte, and no
    .partial left."""
    image = Image(tree(), offset).write(tmp_path / "disc.iso")
    destination = tmp_path / "root" / "maps_game"
    destination.parent.mkdir()
    assert run(tool, "copy", image, "maps", destination) == "ok"
    assert files_of(destination) == flatten(tree()["maps"])
    assert not (tmp_path / "root" / "maps_game.partial").exists()


def test_over_an_empty_folder(tool, tmp_path):
    image = Image(halo2_tree()).write(tmp_path / "disc.iso")
    destination = tmp_path / "maps_halo2_xbox"
    destination.mkdir()
    assert run(tool, "copy", image, "maps", destination) == "ok"
    assert "shared.map" in files_of(destination)


def test_never_over_files(tool, tmp_path):
    """A folder with files in it is left as it is."""
    image = Image(halo2_tree()).write(tmp_path / "disc.iso")
    destination = tmp_path / "maps_halo2_xbox"
    destination.mkdir()
    (destination / "shared.map").write_bytes(b"mine")
    result = run(tool, "copy", image, "maps", destination)
    assert result.startswith("failed: maps_halo2_xbox already has files"), result
    assert files_of(destination) == {"shared.map": b"mine"}
    assert not (tmp_path / "maps_halo2_xbox.partial").exists()


# ---------- Halo's import as it was

def test_halo_import(tool, tmp_path):
    """Halo's maps into assets_halo/maps (loading.tga as xbox_loading.tga),
    its movies into assets_halo/bink."""
    image = Image(halo_tree(), XGD1).write(tmp_path / "halo.iso")
    assert run(tool, "halo", image, tmp_path / "root") == "ok"
    maps = files_of(tmp_path / "root" / "assets_halo" / "maps")
    expected = flatten(halo_tree()["maps"])
    expected["xbox_loading.tga"] = expected.pop("loading.tga")
    assert maps == expected
    assert files_of(tmp_path / "root" / "assets_halo" / "bink") == {"intro.bik": b"i" * 4000}


# ---------- damaged images

def test_cut_short(tool, tmp_path):
    """An image that stops part way through a file fails before anything is
    written."""
    image = Image(halo3_tree(), XGD2)
    path = image.write(tmp_path / "disc.iso")
    with open(path, "r+b") as file:
        file.truncate(os.path.getsize(path) - 3 * SECTOR)
    destination = tmp_path / "maps_halo3_xbox360"
    result = run(tool, "copy", path, "maps", destination)
    assert result.startswith("failed: The disc image stops short of"), result
    assert not destination.exists() and not (tmp_path / "maps_halo3_xbox360.partial").exists()


def test_size_past_the_end(tool, tmp_path):
    image = Image(halo2_tree())
    path = image.write(tmp_path / "disc.iso")
    image.patch(path, "maps/lockout.map", "size", 0xFFFFFFFF)
    result = run(tool, "copy", path, "maps", tmp_path / "out")
    assert result.startswith("failed: The disc image stops short of lockout.map"), result
    assert not (tmp_path / "out").exists()


def test_folder_holding_itself(tool, tmp_path):
    """A folder whose entry points back at its own table (and the maps
    folder's at the root's) ends, as damaged."""
    image = Image(halo2_tree())
    path = image.write(tmp_path / "disc.iso")
    maps_table = image.entries["maps/fonts"][1]
    image.patch(path, "maps/fonts", "sector", maps_table)
    image.patch(path, "maps/fonts", "size", SECTOR)
    result = run(tool, "copy", path, "maps", tmp_path / "out", timeout=20)
    assert result.startswith("failed: The disc image's maps folder is damaged"), result
    assert not (tmp_path / "out").exists()
    assert run(tool, "game", path, timeout=20) == str(GAME_HALO2)

    image = Image(halo_tree())
    path = image.write(tmp_path / "halo.iso")
    image.patch(path, "maps/levels", "sector", image.entries["maps/levels"][1])
    image.patch(path, "maps/levels", "size", SECTOR)
    result = run(tool, "halo", path, tmp_path / "root", timeout=20)
    assert result.startswith("failed: The disc image's maps folder is damaged"), result


def test_table_that_loops(tool, tmp_path):
    """An entry whose subtrees point back up the table, or both at one
    entry over and over, ends."""
    image = Image(halo2_tree())
    path = image.write(tmp_path / "disc.iso")
    maps = sorted((at, name) for name, (at, _) in image.entries.items() if name.startswith("maps/") and
                  name.count("/") == 1)
    # (the root's left subtree, its left its own self)
    image.patch(path, maps[1][1], "left", (maps[1][0] - maps[0][0]) // 4)
    result = run(tool, "copy", path, "maps", tmp_path / "out", timeout=20)
    assert result.startswith("failed: The disc image's maps folder is damaged"), result

    # (every entry's subtrees both the next one, its name unwritable: 2^n
    # walks of it, were the walk not bounded)
    names = {f"n{index:02d}": b"z" for index in range(40)}
    image = Image({"maps": names})
    path = image.write(tmp_path / "dag.iso")
    order = sorted((item for item in image.entries.items() if item[0].startswith("maps/")),
                   key=lambda item: item[1][0])
    table_start = order[0][1][0]
    with open(path, "r+b") as file:
        for index, (name, (at, _)) in enumerate(order):
            following = order[index + 1][1][0] if index + 1 < len(order) else None
            file.seek(at)
            offset = (following - table_start) // 4 if following else 0
            file.write(struct.pack("<HH", offset, offset))
            file.seek(at + 14)
            file.write(b"/")
    result = run(tool, "copy", path, "maps", tmp_path / "out2", timeout=20)
    assert result.startswith("failed: The disc image's maps folder is damaged"), result
    result = run(tool, "halo", path, tmp_path / "root", timeout=20)
    assert result.startswith("failed: The disc image's maps folder is damaged"), result


def test_entry_past_its_table(tool, tmp_path):
    image = Image(halo2_tree())
    path = image.write(tmp_path / "disc.iso")
    image.patch(path, "maps/shared.map", "right", 0xFFFF)
    assert run(tool, "copy", path, "maps", tmp_path / "out").startswith("failed: The disc image's maps folder")
    image = Image(halo2_tree())
    path = image.write(tmp_path / "disc2.iso")
    image.patch(path, "maps/shared.map", "length", 255)
    assert run(tool, "copy", path, "maps", tmp_path / "out").startswith("failed:")
    assert not (tmp_path / "out").exists()


def test_names_that_leave_the_folder(tool, tmp_path):
    """Names with a path in them, or . and .., are left out: nothing is
    written outside the destination."""
    tree = halo2_tree()
    tree["maps"].update({"..": b"up", "AAAA": b"a", "BBBB": b"b", "CCCC": b"c"})
    image = Image(tree)
    path = image.write(tmp_path / "disc.iso")
    with open(path, "r+b") as file:
        file.seek(image.entries["maps/AAAA"][0] + 14)
        file.write(b"../x")
        file.seek(image.entries["maps/BBBB"][0] + 14)
        file.write(b"a\\.b")
        file.seek(image.entries["maps/CCCC"][0] + 14)
        file.write(b"/etc")
    outside = tmp_path / "work"
    outside.mkdir()
    destination = outside / "maps_halo2_xbox"
    assert run(tool, "copy", path, "maps", destination) == "ok"
    assert files_of(destination) == flatten(halo2_tree()["maps"])
    assert sorted(path.name for path in outside.iterdir()) == ["maps_halo2_xbox"]


# ---------- the copy's .partial folder

def test_stale_partial_removed(tool, tmp_path):
    """A .partial left by an earlier copy is cleared first, never merged."""
    image = Image(halo2_tree()).write(tmp_path / "disc.iso")
    destination = tmp_path / "maps_halo2_xbox"
    stale = tmp_path / "maps_halo2_xbox.partial"
    (stale / "fonts").mkdir(parents=True)
    (stale / "extra.map").write_bytes(b"old")
    (stale / "fonts" / "old-font").write_bytes(b"old")
    assert run(tool, "copy", image, "maps", destination) == "ok"
    assert files_of(destination) == flatten(halo2_tree()["maps"])
    assert not stale.exists()

    image = Image(halo_tree()).write(tmp_path / "halo.iso")
    stale = tmp_path / "root" / "assets_halo" / "maps.partial"
    stale.mkdir(parents=True)
    (stale / "extra.map").write_bytes(b"old")
    assert run(tool, "halo", image, tmp_path / "root") == "ok"
    assert "extra.map" not in files_of(tmp_path / "root" / "assets_halo" / "maps")
    assert not stale.exists()


@pytest.mark.parametrize("kind", ["copy", "halo"])
def test_partial_link_not_followed(tool, tmp_path, kind):
    """A .partial that is a link is taken away; what it reaches is left as
    it is."""
    target = tmp_path / "elsewhere"
    (target / "inside").mkdir(parents=True)
    (target / "keep.txt").write_bytes(b"keep")
    (target / "inside" / "keep2.txt").write_bytes(b"keep2")
    before = files_of(target)
    if kind == "copy":
        image = Image(halo2_tree()).write(tmp_path / "disc.iso")
        destination = tmp_path / "maps_halo2_xbox"
        link = tmp_path / "maps_halo2_xbox.partial"
        link.symlink_to(target, target_is_directory=True)
        assert run(tool, "copy", image, "maps", destination) == "ok"
        assert files_of(destination) == flatten(halo2_tree()["maps"])
    else:
        image = Image(halo_tree()).write(tmp_path / "halo.iso")
        (tmp_path / "root" / "assets_halo").mkdir(parents=True)
        link = tmp_path / "root" / "assets_halo" / "maps.partial"
        link.symlink_to(target, target_is_directory=True)
        assert run(tool, "halo", image, tmp_path / "root") == "ok"
        assert "ui.map" in files_of(tmp_path / "root" / "assets_halo" / "maps")
    assert not link.exists() and not link.is_symlink()
    assert files_of(target) == before


def test_failed_copy_leaves_no_partial(tool, tmp_path):
    """A copy that stops part way takes its .partial away."""
    # (Halo's import reads as it goes: a cut-short image fails at ui.map)
    image = Image(halo_tree())
    path = image.write(tmp_path / "halo.iso")
    with open(path, "r+b") as file:
        file.truncate(os.path.getsize(path) - 2 * SECTOR)
    result = run(tool, "halo", path, tmp_path / "root")
    assert result.startswith("failed: Could not read ui.map"), result
    assert not (tmp_path / "root" / "assets_halo" / "maps.partial").exists()
    assert not files_of(tmp_path / "root" / "assets_halo" / "maps")

    # (a file named as a folder already copied: its write fails)
    tree = halo2_tree()
    tree["maps"]["fontz"] = b"z" * 10
    image = Image(tree)
    path = image.write(tmp_path / "disc.iso")
    with open(path, "r+b") as file:
        file.seek(image.entries["maps/fontz"][0] + 14)
        file.write(b"fonts")
    destination = tmp_path / "maps_halo2_xbox"
    result = run(tool, "copy", path, "maps", destination)
    assert result.startswith("failed: Could not write"), result
    assert not destination.exists() and not (tmp_path / "maps_halo2_xbox.partial").exists()


def test_windows_device_names_left_out(tool, tmp_path):
    """CON, NUL.txt, com3.map, LPT9 and names ending in '.' or ' ' are never
    written, on any system."""
    tree = halo2_tree()
    refused = ["CON", "nul.txt", "com3.map", "LPT9", "Aux.Map.x", "prn", "trail.", "space "]
    tree["maps"].update({name: b"d" for name in refused})
    tree["maps"]["fonts"]["CON"] = b"d"
    tree["maps"].update({"COM0": b"k", "console.map": b"k", "lpt10": b"k"})
    image = Image(tree).write(tmp_path / "disc.iso")
    destination = tmp_path / "maps_halo2_xbox"
    assert run(tool, "copy", image, "maps", destination) == "ok"
    expected = flatten(halo2_tree()["maps"])
    expected.update({"COM0": b"k", "console.map": b"k", "lpt10": b"k"})
    assert files_of(destination) == expected
