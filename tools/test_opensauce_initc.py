"""OpenSauce's initc.txt (port/common/modes/opensauce/game/opensauce_initc.c) runs as the
player's own init.txt does, so nothing the game fetches or imports may write
one: a host, a map repository or a pack someone hands a player must never
put commands in it.

- Only the two places that run it (spv3_initc.c, opensauce_initc.c) and
  SPV3's installer, which writes SPV3's own from its release by a fixed table
  of sizes and checksums (spv3_installer.c), name the file in the code.
- A downloaded archive gives up its <name>.map alone (map_archive.c).
- The Android importer takes .map, .yelo and .lua files alone
  (MapImporter.java).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

ALLOWED = {
    "port/common/modes/spv3/game/spv3_initc.c",
    "port/common/modes/opensauce/game/opensauce_initc.c",
    "port/common/modes/spv3/host/spv3_installer.c",
}
LITERAL = re.compile(r'"[^"\n]*initc\.txt[^"\n]*"', re.IGNORECASE)


def sources():
    for folder in ("port", "source", "server"):
        base = ROOT / folder
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.suffix.lower() in (".c", ".h", ".cpp", ".inl", ".java", ".kt", ".m", ".mm") and path.is_file():
                yield path


def test_only_its_runners_name_initc():
    named = set()
    for path in sources():
        if LITERAL.search(path.read_text(errors="replace")):
            named.add(path.relative_to(ROOT).as_posix())
    assert named <= ALLOWED, sorted(named - ALLOWED)
    assert {"port/common/modes/spv3/game/spv3_initc.c", "port/common/modes/opensauce/game/opensauce_initc.c"} <= named


def test_installer_writes_only_spv3s_own():
    text = (ROOT / "port/common/modes/spv3/host/spv3_installer.c").read_text()
    lines = [line for line in text.splitlines() if LITERAL.search(line)]
    assert len(lines) == 1 and 'SPV3_FOLDER "initc.txt"' in lines[0], lines


def test_downloads_unpack_the_map_alone():
    text = (ROOT / "port/linux/src/map_archive.c").read_text()
    assert 'snprintf(wanted, sizeof(wanted), "%s.map", name);' in text


def test_android_import_takes_maps_and_scripts_alone():
    text = (ROOT / "port/android/app/src/main/java/com/halo/decomp/MapImporter.java").read_text()
    endings = set(re.findall(r'endsWith\(\w+, "([^"]+)"\)', text))
    # (.dat: the files beside Halo 2's maps; .iso and .xiso: disc images,
    # whose maps folder alone is copied out - XisoExtractor)
    assert endings and endings <= {".map", ".yelo", ".lua", ".zip", ".dat", ".iso", ".xiso"}, endings
    # (and Halo 2's and Halo 3's files beside their maps are never a .txt,
    # Halo2Files.Import.beside)
    halo = (ROOT / "port/android/app/src/main/java/com/halo/decomp/Halo2Files.java").read_text()
    assert '!lower.endsWith(".txt")' in halo
