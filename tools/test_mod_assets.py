"""A mod's replacements of the game's own files, the medals' icons first
(port/common/content/host/port_assets.c over port_mods.c; docs/mod-assets.md),
through port/linux/tests/mod_assets_test.c: an icon written over its cell,
the others kept, a bad file logged and the game's kept, the load order
deciding, a scan again following the files, game.mods false using none,
and the tags' lookup kept apart. Then the overlay's side (ui_overlay.c, the
bgfx upload) and the docs' key list against medals.json.
"""
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "port" / "linux" / "tests"
SOURCES = [TESTS / "mod_assets_test.c", ROOT / "port" / "common" / "content" / "host" / "port_mods.c",
           ROOT / "port" / "common" / "content" / "host" / "port_assets.c",
           ROOT / "port" / "third_party" / "tomlc17" / "tomlc17.c"]
OVERLAY = (ROOT / "port" / "linux" / "src" / "ui_overlay.c").read_text(encoding="utf-8")
BGFX = (ROOT / "port" / "linux" / "src" / "d3d8_bgfx.inl").read_text(encoding="utf-8")
DOCS = (ROOT / "docs" / "mod-assets.md").read_text(encoding="utf-8")
MEDALS = json.loads((ROOT / "port" / "assets" / "medals" / "medals.json").read_text(encoding="utf-8"))


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


def test_mod_assets_harness(tmp_path):
    if sys.platform == "win32":
        pytest.skip("the harness stands in for the POSIX file calls")
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    harness = tmp_path / "mod_assets_test"
    # (platform.h's XDK side left out: the harness declares what it stands in for)
    subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-function", "-O1", "-g", "-DHALO_MODS", "-DHALO_GAME_BROWSER",
                    "-D__HALO_LINUX_PLATFORM_H", "-include", str(TESTS / "mod_assets_platform.h"),
                    "-I", str(TESTS / "mod_assets_sdl"), "-I", str(ROOT / "port" / "third_party" / "tomlc17"),
                    "-I", str(ROOT / "port" / "third_party" / "stb"),
                    "-o", str(harness), *map(str, SOURCES), "-lm"], check=True)
    root = tmp_path / "data"
    root.mkdir()
    result = subprocess.run([str(harness), str(root)], capture_output=True, text=True, timeout=120)
    print(result.stdout)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "FAIL" not in result.stdout
    assert "PASSED" in result.stdout


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_the_overlay_makes_the_atlas_again_when_the_mods_change():
    medal = function(OVERLAY, "ui_overlay_medal")
    assert "port_assets_generation()" in medal
    assert "overlay.medals_uploaded = 0;" in medal and "overlay.medals_serial++;" in medal
    texels = function(OVERLAY, "medal_texels")
    assert "port_assets_atlas(to, ui_medal_atlas_width, ui_medal_atlas_height, ui_medal_atlas_cell" in texels
    assert '"medals", medal_key' in texels
    # (only the builds with mods ask for them)
    assert texels.index("#ifdef HALO_MODS") < texels.index("port_assets_atlas(")
    # (bgfx sends the atlas again when its serial changes)
    assert "bg.overlay_medals_serial != medals_serial" in BGFX
    assert "overlay.medals_serial," in OVERLAY


def test_the_docs_list_every_medal_key():
    keys = [medal["key"] for medal in MEDALS["medals"]]
    listed = re.findall(r"^\| `([a-z0-9_]+)` \|", DOCS, re.M)
    assert listed == keys, "docs/mod-assets.md's key list is stale: python3 tools/medal_pack.py --docs"


def test_medal_pack_names(tmp_path):
    sys.path.insert(0, str(ROOT / "tools"))
    import medal_pack  # noqa: E402
    keys = medal_pack.medal_keys()
    assert medal_pack.key_for("Double Kill", keys) == "double_kill"
    assert medal_pack.key_for("double-kill", keys) == "double_kill"
    assert medal_pack.key_for("KILLJOY", keys) == "killjoy"
    assert medal_pack.key_for("dubble_kill", keys) is None
