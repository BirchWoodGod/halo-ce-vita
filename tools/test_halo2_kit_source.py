"""Halo 2 and Halo 3 modes' kit (h2kit.pack) is made from Halo 1's
bloodgulch.map: the Xbox map first, else Halo Custom Edition's, else MCC's
own Halo 1 map (port/linux/game/halo2/h2_level.c, kit_open). The Custom
Edition and MCC maps go through the kit reader (scene_pack_ce.c) and the
readers under it (h2_ce_map.c: a Custom Edition map's tags from the game's
own check, ce_map_checks.c's ce_map_tags_read; MCC's from the game's MCC
reader, mcc_cache_load), which are built in, not stubs; and the setup
screen's readiness (halo2_files_kit_source) counts the same folders kit_open
reads, in the same order.

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"
LEVEL = HALO2 / "h2_level.c"
FILES = ROOT / "port" / "linux" / "src" / "halo2_files.c"
MODULES = ROOT / "tools" / "modules.txt"

READER_UNITS = ("scene_pack_ce.c", "h2_ce_map.c", "h2_ce_convert.c", "h2_ce_hud.c", "h2_ce_mcc_sounds.c",
                "h2_ce_pause_lists.c", "ogg_sound.c", "h2_ce_check.c")
CHECKS = ROOT / "port" / "common" / "content" / "game" / "ce_map_checks.c"
READER_ENTRY_POINTS = (
    "scene_pack_ce_source_check",
    "scene_pack_ce_open",
    "scene_pack_ce_close",
    "scene_pack_ce_tags",
    "scene_pack_ce_tag_name",
    "scene_pack_ce_bitmap_write",
    "scene_pack_ce_permutation_write",
    "scene_pack_custom_edition_builder_version",
)


def read(path):
    return path.read_text(encoding="latin-1")


def defines(text, name):
    """whether text defines the function name (its name at a line's start,
    or after its return type, followed by its parameters)"""
    return re.search(r"^(?:[A-Za-z_][\w \t*]*[\s*])?" + re.escape(name) + r"\s*\(", text, re.M) is not None and \
        re.search(re.escape(name) + r"\s*\([^;]*\)\s*\{", text, re.S) is not None


def test_the_reader_is_built_in_for_the_halo2_build():
    listed = {line.split()[0]: line.split()[1:] for line in read(MODULES).splitlines()
              if line.strip() and not line.startswith("#")}
    for unit in READER_UNITS:
        path = "port/linux/game/halo2/" + unit
        assert path in listed, unit + " is not in tools/modules.txt"
        assert "halo2" in listed[path], unit + " is not in the halo2 set"
        assert (HALO2 / unit).exists()


def test_no_stub_stands_in_for_the_reader():
    reader = read(HALO2 / "scene_pack_ce.c")
    for unit in sorted(HALO2.glob("*.c")):
        if unit.name in READER_UNITS:
            continue
        text = read(unit)
        for name in READER_ENTRY_POINTS:
            assert not defines(text, name), "%s stands in for %s" % (unit.name, name)
    for name in READER_ENTRY_POINTS:
        assert defines(reader, name), "scene_pack_ce.c has no " + name


def test_custom_edition_tags_come_from_the_games_own_check():
    reader = read(HALO2 / "h2_ce_map.c")
    assert "ce_map_tags_read(" in reader and "mcc_cache_load(" in reader
    checks = read(CHECKS)
    assert defines(checks, "ce_map_tags_read")
    # (the check's own path: ce_map_check_one, as the game's open runs it)
    body = checks[checks.index("int ce_map_tags_read("):]
    assert "ce_map_check_one(" in body.split("\n}\n")[0]


def test_the_old_loader_is_gone():
    assert not (HALO2 / "cache_file_formats.c").exists()
    for unit in sorted(HALO2.glob("*.c")):
        text = read(unit)
        for name in ("loaded_block_get", "struct load_state", "custom_edition_cache_load_tags",
                     "custom_edition_cache_convert("):
            assert name not in text, "%s still has %s" % (unit.name, name)


def kit_open_folders():
    text = read(LEVEL)
    match = re.search(r"static char const \*const folders\[3\] = \{ NULL, \"([^\"]+)\", (\w+) \};", text)
    assert match, "kit_open's folders are not where this test reads them"
    header = read(HALO2 / "mcc_content.h")
    mcc = re.search(r"#define " + match.group(2) + r" \"([^\"]+)\"", header)
    assert mcc
    # (NULL: the maps folder, the Xbox's)
    return ["d:\\\\maps", match.group(1).rstrip("\\"), mcc.group(1).rstrip("\\")]


def test_kit_open_reads_xbox_then_custom_edition_then_mcc():
    assert kit_open_folders() == ["d:\\\\maps", "d:\\\\maps_ce", "d:\\\\mcc\\\\halo1\\\\maps"]


def kit_source_body():
    text = read(FILES)
    start = text.index("int halo2_files_kit_source(void)")
    return text[start:text.index("\n}\n", start)]


def test_the_readiness_counts_the_folders_kit_open_reads():
    body = kit_source_body()
    match = re.search(r"folders\[\] = \{([^}]*)\}", body)
    assert match, "halo2_files_kit_source's folders are not where this test reads them"
    folders = re.findall(r"\"([^\"]+)\"", match.group(1))
    assert folders == kit_open_folders()


def test_the_readiness_counts_mccs_own_install():
    # (d:\mcc\halo1\maps is MCC's install in a Steam library where the data
    # root has no mcc folder: xbox_files.c's translate_mcc_install)
    body = kit_source_body()
    assert "halo2_files_mcc_install" in body and "/halo1/maps" in body


def test_the_mcc_install_is_read_in_both_modes():
    text = read(ROOT / "port" / "linux" / "src" / "xbox_files.c")
    start = text.index("static void translate_mcc_install(")
    body = text[start:text.index("\n}\n", start)]
    # (any Halo 2 or Halo 3 pick, either set: halo2_files_pick says 2 or 3)
    assert "!halo2_files_pick(pack, NULL)" in body and "!= 2" not in body


def test_the_readiness_asks_each_maps_header_as_kit_open_does():
    # (a file named bloodgulch.map that is no map the kit is made of - a
    # Halo PC retail map, a compressed one - is not counted)
    text = read(FILES)
    start = text.index("static int kit_map_usable(")
    usable = text[start:text.index("\n}\n", start)]
    assert "content_map_probe" in usable and "info.compressed" in usable
    for family in ("CONTENT_MAP_FAMILY_XBOX", "CONTENT_MAP_FAMILY_CUSTOM_EDITION", "CONTENT_MAP_FAMILY_MCC"):
        assert family in usable
    assert "CONTENT_MAP_FAMILY_HALO_PC" not in usable
    assert kit_source_body().count("kit_map_usable(") == 2
    level = read(LEVEL)
    assert "info.family != CONTENT_MAP_FAMILY_CUSTOM_EDITION" in level and "info.compressed" in level
